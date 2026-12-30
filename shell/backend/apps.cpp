#include "apps.h"
#include "musicservice.h"
#include "launch.h"
#include "glcontexts.h"
#include "icons.h"
#include <KWaylandExtras>
#include <QEvent>
#include <QGuiApplication>

#include <QDir>
#include <QDirIterator>
#include <QFileSystemWatcher>
#include <QTimer>
#include <QFile>
#include <QFileInfo>
#include <QLocale>
#include <QProcess>
#include <QRegularExpression>
#include <QSet>
#include <QStandardPaths>
#include <QTextStream>

#include <algorithm>
#include <memory>
#include <optional>
#include <utility>

// Shelf first-party apps (IDEA.md 6). Placeholders until each app is built; icon names match tools/placeholders.py.
static const QList<AppEntry> kShelfApps = {
    {QStringLiteral("org.shelf.finder"), QStringLiteral("Finder"), {}, QStringLiteral("Browse files"), QStringLiteral("finder"), QStringLiteral("shelf-finder"), {QStringLiteral("System")}, {QStringLiteral("files")}, false},
    {QStringLiteral("org.shelf.settings"), QStringLiteral("System Settings"), {}, QStringLiteral("Configure Shelf"), QStringLiteral("system-settings"), QStringLiteral("shelf-settings"), {QStringLiteral("Settings")}, {QStringLiteral("preferences")}, false},
    {QStringLiteral("org.shelf.terminal"), QStringLiteral("Terminal"), {}, QString(), QStringLiteral("terminal"), QStringLiteral("shelf-terminal"), {QStringLiteral("System")}, {QStringLiteral("shell")}, false},
    {QStringLiteral("org.shelf.preview"), QStringLiteral("Preview"), {}, QString(), QStringLiteral("preview"), QStringLiteral("shelf-preview"), {QStringLiteral("Graphics")}, {QStringLiteral("pdf")}, false},
    {QStringLiteral("org.shelf.activitymonitor"), QStringLiteral("Activity Monitor"), {}, QString(), QStringLiteral("activity-monitor"), QStringLiteral("shelf-activity-monitor"), {QStringLiteral("System")}, {QStringLiteral("task"), QStringLiteral("process")}, false},
    {QStringLiteral("org.shelf.appstore"), QStringLiteral("App Store"), {}, QString(), QStringLiteral("app-store"), QStringLiteral("shelf-appstore"), {QStringLiteral("System")}, {QStringLiteral("install")}, false},
    {QStringLiteral("org.shelf.calculator"), QStringLiteral("Calculator"), {}, QString(), QStringLiteral("calculator"), QStringLiteral("shelf-calculator"), {QStringLiteral("Utility")}, {}, false},
    {QStringLiteral("org.shelf.textedit"), QStringLiteral("TextEdit"), {}, QString(), QStringLiteral("textedit"), QStringLiteral("shelf-textedit"), {QStringLiteral("Utility")}, {QStringLiteral("editor")}, false},
    {QStringLiteral("org.shelf.screenshot"), QStringLiteral("Screenshot"), {}, QString(), QStringLiteral("screenshot"), QStringLiteral("shelf-screenshot"), {QStringLiteral("Utility")}, {}, false},
    {QStringLiteral("org.shelf.jarvis"), QStringLiteral("Jarvis"), {}, QStringLiteral("Assistant"), QStringLiteral("jarvis"), QStringLiteral("shelf-jarvis"), {QStringLiteral("Utility")}, {QStringLiteral("siri"), QStringLiteral("assistant")}, false},
};

static constexpr int kInstallerNames = 8;   // nobody types that many of Shelf's dependencies into one command

AppsModel::AppsModel(QObject *parent)
    : QAbstractListModel(parent)
{
    // apps installed or removed while the shell runs (pacman, Flatpak, the App Store)
    auto *watch = new QFileSystemWatcher(this);
    auto *settle = new QTimer(this);
    settle->setSingleShot(true);
    settle->setInterval(1000);
    const auto follow = [watch] {
        for (const QString &dir : QStandardPaths::standardLocations(QStandardPaths::ApplicationsLocation)) {
            const QString real = QFileInfo::exists(dir) ? dir : QFileInfo(dir).absolutePath();   // not there yet: its parent
            if (QFileInfo::exists(real) && !watch->directories().contains(real))
                watch->addPath(real);
        }
    };
    follow();
    connect(watch, &QFileSystemWatcher::directoryChanged, settle, qOverload<>(&QTimer::start));
    connect(settle, &QTimer::timeout, this, [this, follow] { follow(); reload(); });
    reload();
    if (qobject_cast<QGuiApplication *>(QCoreApplication::instance()))
        qApp->installEventFilter(this);
}

AppsModel::~AppsModel()
{
    if (m_reader)
        m_reader->wait();
}

void AppsModel::readHelpers()
{
    if (m_reader && !m_reader->isFinished()) {
        m_readAgain = true;
        return;
    }
    auto found = std::make_shared<QSet<QString>>();
    m_reader.reset(QThread::create([found] { *found = cameWithShelf(); }));
    // Nobody waits for it: until it is read, the list from before counts (at the start: none), and then who shows apps asks again
    connect(m_reader.get(), &QThread::finished, this, [this, found] {
        if (*found != m_helpers) {
            m_helpers = *found;
            Q_EMIT countChanged();
        }
        if (std::exchange(m_readAgain, false))
            QTimer::singleShot(0, this, &AppsModel::readHelpers);
    });
    m_reader->start(QThread::LowPriority);
}

bool AppsModel::isHelper(const AppEntry &e) const
{
    return e.system && m_helpers.contains(e.id);
}

QSet<QString> AppsModel::cameWithShelf(const QString &log, const QString &db)
{
    static const auto shelfs = [](QStringView name) { return name.startsWith(u"shelf-") || name == u"shelfkit"; };
    static const auto base = [](const QString &file) { return file.section(u'-', 0, -3); };   // name-version-release
    // what Shelf's packages depend on, optional ones included
    QHash<QString, QString> folder;   // package -> its folder in the database
    QSet<QString> needs;
    for (const QString &d : QDir(db).entryList(QDir::Dirs | QDir::NoDotAndDotDot)) {
        const QString name = base(d);
        folder.insert(name, d);
        QFile desc(db + u'/' + d + u"/desc");
        if (!shelfs(name) || !desc.open(QIODevice::ReadOnly))
            continue;
        bool in = false;
        for (const QByteArray &line : desc.readAll().split('\n')) {
            if (line.startsWith('%'))
                in = line == "%DEPENDS%" || line == "%OPTDEPENDS%";
            else if (in && !line.isEmpty())
                needs.insert(QString::fromUtf8(line.left(std::find_if(line.begin(), line.end(), [](char c) { return c == '<' || c == '>' || c == '=' || c == ':'; }) - line.begin())));
        }
    }
    QFile f(log);
    if (needs.isEmpty() || !f.open(QIODevice::ReadOnly))
        return {};
    QSet<QString> along, asked;
    bool installer = false;
    while (!f.atEnd()) {
        const QByteArray raw = f.readLine();
        if (const qsizetype at = raw.indexOf("[PACMAN] Running '"); at > 0) {
            const QStringList words = QString::fromUtf8(raw.mid(at + 18)).remove(u'\'').split(u' ', Qt::SkipEmptyParts);
            QStringList names;
            bool installs = false, own = false;
            for (const QString &word : words.mid(1)) {
                const QString w = word.trimmed();
                if (w.startsWith(u"-S") || w.startsWith(u"-U") || w == u"--sync" || w == u"--upgrade" || w == u"--asexplicit")
                    installs = true;
                if (w == u"--asdeps")
                    names.clear(), own = true;   // some other package's, says whoever ran it
                if (w.startsWith(u'-'))
                    continue;
                QString n = w.section(u'/', -1);
                if (n.contains(u".pkg.tar"))
                    n = base(n.section(QStringLiteral(".pkg.tar"), 0, 0).section(u'-', 0, -2));   // without the architecture
                names << n;
            }
            const auto count = std::count_if(names.cbegin(), names.cend(), [&needs](const QString &n) { return needs.contains(n); });
            installer = installs && !own && (count >= kInstallerNames || std::any_of(names.cbegin(), names.cend(), [](const QString &n) { return shelfs(n); }));
            if (installs && !installer && !own)
                asked.unite(QSet<QString>(names.cbegin(), names.cend()));
        } else if (raw.contains("[ALPM] transaction completed")) {
            installer = false;   // what comes next without a command of its own isn't pacman's (PackageKit)
        } else if (const qsizetype i = raw.indexOf("[ALPM] installed "); i > 0) {
            const QString name = QString::fromUtf8(raw.mid(i + 17)).section(u' ', 0, 0);
            if (installer)
                along.insert(name);
            else
                along.remove(name);
        } else if (const qsizetype r = raw.indexOf("[ALPM] removed "); r > 0) {
            asked.remove(QString::fromUtf8(raw.mid(r + 15)).section(u' ', 0, 0));
        }
    }
    QSet<QString> ids;
    for (const QString &name : std::as_const(along)) {
        if (asked.contains(name) || shelfs(name) || !folder.contains(name))
            continue;
        QFile files(db + u'/' + folder.value(name) + u"/files");
        if (!files.open(QIODevice::ReadOnly))
            continue;
        while (!files.atEnd()) {
            const QByteArray line = files.readLine().trimmed();
            if (line.startsWith("usr/share/applications/") && line.endsWith(".desktop"))
                ids.insert(QString::fromUtf8(line.mid(23, line.size() - 31)).replace(u'/', u'-'));
        }
    }
    return ids;
}

bool AppsModel::eventFilter(QObject *watched, QEvent *event)
{
    switch (event->type()) {
    case QEvent::MouseButtonPress:
    case QEvent::KeyPress:
    case QEvent::TouchBegin:
    case QEvent::TabletPress:
        if (watched->isWindowType())
            m_inputWindow = static_cast<QWindow *>(watched);
        break;
    default:
        break;
    }
    return false;
}

static QString localized(const QMap<QString, QString> &g, const QString &key)
{
    const QString lang = QLocale().name();             // e.g. en_US
    const QStringList keys{key + u'[' + lang + u']', key + u'[' + lang.section(u'_', 0, 0) + u']', key};
    for (const QString &k : keys)
        if (g.contains(k))
            return g.value(k);
    return {};
}

std::optional<AppEntry> AppsModel::parseDesktopFile(const QString &path, const QString &id, bool hidden)
{
    QFile f(path);
    if (!f.open(QIODevice::ReadOnly | QIODevice::Text))
        return std::nullopt;
    QTextStream in(&f);
    QMap<QString, QString> g;
    bool inMain = false;
    while (!in.atEnd()) {
        const QString line = in.readLine().trimmed();
        if (line.startsWith(u'[')) {
            inMain = (line == u"[Desktop Entry]");
            continue;
        }
        if (!inMain || line.isEmpty() || line.startsWith(u'#'))
            continue;
        const qsizetype eq = line.indexOf(u'=');
        if (eq > 0)
            g.insert(line.left(eq).trimmed(), line.mid(eq + 1).trimmed());
    }
    if (g.value(QStringLiteral("Type")) != u"Application" || (g.value(QStringLiteral("NoDisplay")) == u"true") != hidden
        || g.value(QStringLiteral("Hidden")) == u"true" || g.value(QStringLiteral("Exec")).isEmpty())
        return std::nullopt;
    // OnlyShowIn/NotShowIn: we present as KDE to apps (startshelf), so honour that.
    const QString only = g.value(QStringLiteral("OnlyShowIn"));
    if (!only.isEmpty() && !only.split(u';').contains(QStringLiteral("KDE")))
        return std::nullopt;
    if (g.value(QStringLiteral("NotShowIn")).split(u';').contains(QStringLiteral("KDE")))
        return std::nullopt;
    AppEntry e;
    e.id = id;
    e.name = localized(g, QStringLiteral("Name"));
    e.genericName = localized(g, QStringLiteral("GenericName"));
    e.comment = localized(g, QStringLiteral("Comment"));
    e.exec = g.value(QStringLiteral("Exec"));
    e.categories = g.value(QStringLiteral("Categories")).split(u';', Qt::SkipEmptyParts);
    e.keywords = localized(g, QStringLiteral("Keywords")).split(u';', Qt::SkipEmptyParts);
    e.terminal = g.value(QStringLiteral("Terminal")) == u"true";
    e.wmClass = g.value(QStringLiteral("StartupWMClass"));
    e.icon = ShelfKit::Icons::forApp(id, g.value(QStringLiteral("Icon")), e.wmClass);
    return e;
}

QStringList AppsModel::execArgs(const QString &exec)
{
    // Desktop Entry spec: split on unquoted whitespace, honour "..." with backslash escapes, drop %f %F %u %U ...
    QStringList args;
    QString cur;
    bool quoted = false, any = false;
    for (qsizetype i = 0; i < exec.size(); ++i) {
        const QChar c = exec.at(i);
        if (quoted) {
            if (c == u'\\' && i + 1 < exec.size()) { cur += exec.at(++i); continue; }
            if (c == u'"') { quoted = false; continue; }
            cur += c;
            continue;
        }
        if (c == u'"') { quoted = true; any = true; continue; }
        if (c.isSpace()) {
            if (any || !cur.isEmpty()) args << cur;
            cur.clear(); any = false;
            continue;
        }
        if (c == u'%' && i + 1 < exec.size()) {
            const QChar code = exec.at(++i);
            if (code == u'%') cur += u'%';
            // all other field codes expand to nothing when launched without files
            continue;
        }
        cur += c;
    }
    if (any || !cur.isEmpty())
        args << cur;
    return args;
}

void AppsModel::reload()
{
    readHelpers();
    beginResetModel();
    m_apps = kShelfApps;
    m_hiddenApps.clear();
    QSet<QString> seen;
    for (const auto &a : kShelfApps)
        seen.insert(a.id);
    // Earlier dirs win (user overrides system), per the XDG spec.
    for (const QString &dir : QStandardPaths::standardLocations(QStandardPaths::ApplicationsLocation)) {
        QDirIterator it(dir, {QStringLiteral("*.desktop")}, QDir::Files, QDirIterator::Subdirectories);
        while (it.hasNext()) {
            const QString path = it.next();
            QString id = QDir(dir).relativeFilePath(path);
            id.chop(8);
            id.replace(u'/', u'-');
            if (seen.contains(id))
                continue;
            seen.insert(id);
            if (auto e = parseDesktopFile(path, id)) {
                e->system = dir == u"/usr/share/applications";   // his own entry for the same program shows
                m_apps << *e;
            }
            else if (auto h = parseDesktopFile(path, id, true))
                m_hiddenApps << *h;
        }
    }
    applyMusicService(m_apps, m_hiddenApps, MusicService::chosen());
    std::sort(m_apps.begin(), m_apps.end(), [](const AppEntry &a, const AppEntry &b) {
        return QString::localeAwareCompare(a.name, b.name) < 0;
    });
    endResetModel();
    Q_EMIT countChanged();
}

int AppsModel::rowCount(const QModelIndex &parent) const
{
    return parent.isValid() ? 0 : int(m_apps.size());
}

QVariant AppsModel::data(const QModelIndex &index, int role) const
{
    if (!index.isValid() || index.row() >= m_apps.size())
        return {};
    const AppEntry &e = m_apps.at(index.row());
    switch (role) {
    case IdRole: return e.id;
    case Qt::DisplayRole:
    case NameRole: return e.name;
    case IconRole: return e.icon;
    case CommentRole: return e.comment;
    case CategoriesRole: return e.categories;
    }
    return {};
}

QHash<int, QByteArray> AppsModel::roleNames() const
{
    return {{IdRole, "appId"}, {NameRole, "name"}, {IconRole, "icon"}, {CommentRole, "comment"}, {CategoriesRole, "categories"}};
}

int AppsModel::score(const AppEntry &e, const QString &q)
{
    if (q.isEmpty())
        return 0;
    const QString name = e.name.toLower();
    if (name == q) return 1000;
    if (name.startsWith(q)) return 900 - int(name.size());
    // word prefix: "mon" matches "Activity Monitor"
    const QStringList words = name.split(QRegularExpression(QStringLiteral("[\\s\\-_.]+")), Qt::SkipEmptyParts);
    for (const QString &w : words)
        if (w.startsWith(q)) return 700 - int(name.size());
    // initials: "am" matches "Activity Monitor"
    QString initials;
    for (const QString &w : words) initials += w.at(0);
    if (q.size() >= 2 && initials.startsWith(q)) return 600;
    if (name.contains(q)) return 500;
    for (const QString &k : e.keywords)
        if (k.toLower().startsWith(q)) return 300;
    if (e.genericName.toLower().contains(q)) return 250;
    if (e.comment.toLower().contains(q)) return 100;
    return 0;
}

int AppsModel::usageBoost(qsizetype i)
{
    return i < 0 ? 0 : std::max(10, 90 - 8 * int(i));
}

QVariantList AppsModel::search(const QString &query, int limit, const QStringList &recent) const
{
    const QString q = query.trimmed().toLower();
    QList<QPair<int, const AppEntry *>> hits;
    for (const AppEntry &e : m_apps)
        if (int s = score(e, q); s > 0 && !isHelper(e))
            hits.append({s + usageBoost(recent.indexOf(e.id)), &e});
    std::stable_sort(hits.begin(), hits.end(), [](auto &a, auto &b) { return a.first > b.first; });
    QVariantList out;
    for (const auto &[s, e] : hits) {
        if (out.size() >= limit) break;
        out << QVariantMap{{QStringLiteral("appId"), e->id}, {QStringLiteral("name"), e->name},
                           {QStringLiteral("icon"), e->icon}, {QStringLiteral("comment"), e->comment},
                           {QStringLiteral("category"), categoryFor(e->categories)}, {QStringLiteral("score"), s}};
    }
    return out;
}

bool AppsModel::hasExecutable(const QString &program)
{
    static QHash<QString, bool> cache;
    if (auto it = cache.constFind(program); it != cache.constEnd())
        return *it;
    const bool found = !QStandardPaths::findExecutable(program).isEmpty();
    cache.insert(program, found);
    return found;
}

QString AppsModel::categoryFor(const QStringList &cats)
{
    static const QList<QPair<QString, QStringList>> map = {
        {QStringLiteral("Developer Tools"), {QStringLiteral("Development"), QStringLiteral("IDE"), QStringLiteral("TextEditor")}},
        {QStringLiteral("Games"), {QStringLiteral("Game")}},
        {QStringLiteral("Creativity"), {QStringLiteral("Graphics"), QStringLiteral("2DGraphics"), QStringLiteral("3DGraphics"),
                                       QStringLiteral("Photography"), QStringLiteral("AudioVideoEditing"), QStringLiteral("Music")}},
        {QStringLiteral("Social"), {QStringLiteral("Chat"), QStringLiteral("InstantMessaging"), QStringLiteral("Email"),
                                   QStringLiteral("VideoConference"), QStringLiteral("Telephony")}},
        {QStringLiteral("Entertainment"), {QStringLiteral("AudioVideo"), QStringLiteral("Video"), QStringLiteral("Audio"),
                                          QStringLiteral("Player"), QStringLiteral("TV")}},
        {QStringLiteral("Productivity & Finance"), {QStringLiteral("Office"), QStringLiteral("Finance"), QStringLiteral("Calendar"),
                                                   QStringLiteral("WordProcessor"), QStringLiteral("Spreadsheet"), QStringLiteral("Presentation")}},
        {QStringLiteral("Information & Reading"), {QStringLiteral("WebBrowser"), QStringLiteral("Network"), QStringLiteral("News"),
                                                  QStringLiteral("Viewer"), QStringLiteral("Dictionary"), QStringLiteral("Documentation")}},
        {QStringLiteral("Education"), {QStringLiteral("Education"), QStringLiteral("Science"), QStringLiteral("Math")}},
        {QStringLiteral("Utilities"), {QStringLiteral("Utility"), QStringLiteral("System"), QStringLiteral("Settings"),
                                      QStringLiteral("FileManager"), QStringLiteral("TerminalEmulator"), QStringLiteral("Monitor")}},
    };
    for (const auto &[name, keys] : map)
        for (const QString &c : cats)
            if (keys.contains(c))
                return name;
    return QStringLiteral("Other");
}

QVariantList AppsModel::all() const
{
    QVariantList out;
    for (const AppEntry &e : m_apps) {
        const QStringList args = execArgs(e.exec);
        if (args.isEmpty() || !hasExecutable(args.first()) || isHelper(e))
            continue;
        out << QVariantMap{{QStringLiteral("appId"), e.id}, {QStringLiteral("name"), e.name}, {QStringLiteral("icon"), e.icon},
                           {QStringLiteral("category"), categoryFor(e.categories)}};
    }
    return out;
}

QVariantMap AppsModel::get(const QString &id) const
{
    for (const AppEntry &e : m_apps)
        if (e.id == id)
            return {{QStringLiteral("appId"), e.id}, {QStringLiteral("name"), e.name}, {QStringLiteral("icon"), e.icon}};
    return {};
}

const AppEntry *AppsModel::matchAppId(const QList<AppEntry> &apps, const QString &appId)
{
    if (appId.isEmpty())
        return nullptr;
    QString a = appId;
    if (a.endsWith(QStringLiteral(".desktop")))
        a.chop(8);
    for (const AppEntry &e : apps) if (e.id == a) return &e;
    for (const AppEntry &e : apps) if (e.id.compare(a, Qt::CaseInsensitive) == 0) return &e;
    for (const AppEntry &e : apps) if (e.id.endsWith(u'.' + a, Qt::CaseInsensitive)) return &e;
    for (const AppEntry &e : apps) if (!e.wmClass.isEmpty() && e.wmClass.compare(a, Qt::CaseInsensitive) == 0) return &e;
    for (const AppEntry &e : apps) {
        const QStringList args = execArgs(e.exec);
        if (!args.isEmpty() && QFileInfo(args.first()).fileName().compare(a, Qt::CaseInsensitive) == 0)
            return &e;
    }
    // reverse-DNS Wayland app ids whose desktop file goes by another name (com.nousresearch.hermes ->
    // hermes-desktop.desktop, StartupWMClass=Hermes): match the id's last part against the WM class / executable
    if (const qsizetype dot = a.lastIndexOf(u'.'); dot > 0 && dot < a.size() - 1) {
        const QString tail = a.mid(dot + 1);
        for (const AppEntry &e : apps) if (!e.wmClass.isEmpty() && e.wmClass.compare(tail, Qt::CaseInsensitive) == 0) return &e;
        for (const AppEntry &e : apps) {
            const QStringList args = execArgs(e.exec);
            if (!args.isEmpty() && QFileInfo(args.first()).fileName().compare(tail, Qt::CaseInsensitive) == 0)
                return &e;
        }
    }
    return nullptr;
}

const AppEntry *AppsModel::find(const QList<AppEntry> &apps, const QString &appId) const
{
    // Spotify's ids are the only ones that don't lead to Music's desktop file by themselves
    if (MusicService::chosen() == u"spotify" && MusicService::isSpotifyWindow(appId.endsWith(u".desktop") ? appId.chopped(8) : appId))
        return matchAppId(apps, MusicService::kApp);
    return matchAppId(apps, appId);
}

void AppsModel::applyMusicService(QList<AppEntry> &apps, QList<AppEntry> &hidden, const QString &service)
{
    if (service == u"youtube")
        return;
    const auto at = [&apps](const QString &id) {
        return std::find_if(apps.begin(), apps.end(), [&id](const AppEntry &e) { return e.id.compare(id, Qt::CaseInsensitive) == 0; });
    };
    if (service == u"none") {
        if (const auto it = at(MusicService::kApp); it != apps.end()) {
            hidden << *it;
            apps.erase(it);
        }
        return;
    }
    if (const auto it = at(MusicService::kApp); it != apps.end()) {
        const QString title = MusicService::title(service);
        it->comment = QStringLiteral("Listen to ") + title;
        it->keywords.removeIf([](const QString &k) { return k.compare(u"youtube", Qt::CaseInsensitive) == 0 || k.compare(u"lyrics", Qt::CaseInsensitive) == 0; });
        it->keywords << title;   // "Spotify" in Spotlight finds Music
        it->wmClass = service == u"apple" ? QStringLiteral("app.zen_browser.zen.org.shelf.applemusic") : QString();
    } else {
        return;   // without Music's own entry Spotify stays what it is
    }
    if (service == u"spotify")
        for (const QString &id : MusicService::kSpotifyApps)
            if (const auto it = at(id); it != apps.end())
                apps.erase(it);
}

QVariantMap AppsModel::forAppId(const QString &appId) const
{
    if (const AppEntry *e = find(m_apps, appId))
        return {{QStringLiteral("appId"), e->id}, {QStringLiteral("name"), e->name}, {QStringLiteral("icon"), e->icon}};
    return {};
}

QVariantMap AppsModel::windowApp(const QString &appId) const
{
    if (const QVariantMap m = forAppId(appId); !m.isEmpty())
        return m;
    if (const AppEntry *e = find(m_hiddenApps, appId))
        return {{QStringLiteral("name"), e->name}, {QStringLiteral("icon"), e->icon}};
    return {};
}

QString AppsModel::senderIcon(const QString &icon, const QString &name) const
{
    using ShelfKit::Icons;
    const auto entry = [this](const QString &id) {
        const AppEntry *e = find(m_apps, id);
        return e ? e : find(m_hiddenApps, id);
    };
    const bool plain = icon.isEmpty() || icon.startsWith(u"dialog-");   // no icon, or only "information"/"warning"
    if (!plain) {
        if (const AppEntry *e = entry(icon))
            return e->icon;
        if (Icons::look(icon).source != Icons::Source::Letter)
            return icon;
    }
    if (!name.isEmpty()) {
        for (const QList<AppEntry> &list : {m_apps, m_hiddenApps})
            for (const AppEntry &e : list)
                if (e.name.compare(name, Qt::CaseInsensitive) == 0)
                    return e.icon;
        if (const AppEntry *e = entry(name))
            return e->icon;
        if (Icons::look(name).source != Icons::Source::Letter)
            return name;
    }
    return !icon.isEmpty() ? icon : name;
}

QString AppsModel::desktopFileForAppId(const QString &appId) const
{
    const AppEntry *e = find(m_apps, appId);
    if (!e)
        e = find(m_hiddenApps, appId);
    return e ? desktopFilePath(e->id) : QString();
}

bool AppsModel::launch(const QString &id, const QStringList &extraArgs)
{
    for (const AppEntry &e : std::as_const(m_apps)) {
        if (e.id != id)
            continue;
        QStringList args = execArgs(e.exec);
        if (!args.isEmpty())
            args += extraArgs;
        return launchEntry(e, args);
    }
    return false;
}

QList<QStringList> AppsModel::execWithFiles(const QString &exec, const QStringList &urls)
{
    // hide the file codes from execArgs, which drops every field code
    QString marked = exec;
    for (const QChar c : {u'f', u'F', u'u', u'U'})
        marked.replace(QStringLiteral("%") + c, QChar(1) + QString(c));
    const QStringList args = execArgs(marked);
    if (args.isEmpty() || urls.isEmpty())
        return {};
    const auto shown = [](const QString &url, QChar code) {
        const QUrl u(url);
        return code.toLower() == u'f' && u.isLocalFile() ? u.toLocalFile() : url;
    };
    int at = -1;
    qsizetype pos = -1;
    for (int i = 0; i < args.size() && at < 0; ++i)
        if (pos = args[i].indexOf(QChar(1)); pos >= 0 && pos + 1 < args[i].size())
            at = i;
    if (at < 0) {   // the entry takes no files: hand them over anyway, as most programs accept paths
        QStringList all = args;
        for (const QString &u : urls)
            all << shown(u, u'F');
        return {all};
    }
    const QChar code = args[at][pos + 1];
    QList<QStringList> runs;
    if (code.isUpper() && args[at].size() == 2) {   // %F / %U: every file in one run
        QStringList run = args.mid(0, at);
        for (const QString &u : urls)
            run << shown(u, code);
        runs << run + args.mid(at + 1);
    } else {   // %f / %u: one run per file
        for (const QString &u : urls) {
            QStringList run = args;
            run[at].replace(pos, 2, shown(u, code));
            runs << run;
        }
    }
    return runs;
}

bool AppsModel::openFiles(const QString &id, const QStringList &urls)
{
    for (const AppEntry &e : std::as_const(m_apps)) {
        if (e.id != id)
            continue;
        bool ok = false;
        for (const QStringList &args : execWithFiles(e.exec, urls))
            ok = launchEntry(e, args) || ok;
        return ok;
    }
    return false;
}

bool AppsModel::launchEntry(const AppEntry &e, QStringList args)
{
    const QString id = e.id;
    {
        if (args.isEmpty())
            return false;
        if (!hasExecutable(args.first())) {
            qInfo("launch %s: '%s' not installed yet", qPrintable(id), qPrintable(args.first()));
            return false;
        }
        if (e.terminal) {
            // Terminal=true apps (htop, nvtop, ...) open in Shelf's Terminal, as macOS opens them in Terminal.app
            const QString term = hasExecutable(QStringLiteral("shelf-terminal")) ? QStringLiteral("shelf-terminal")
                                                                                   : QStringLiteral("konsole");
            args = QStringList{term, QStringLiteral("-e")} + args;
        }
        const QString program = args.takeFirst();
        Q_EMIT launched(id);
        // KWin hands out a token only for a surface + input serial it has just seen (the Dock click, Spotlight's
        // Return), so ask with the window that got that input. KWin also lets a window whose desktop file matches
        // the token's app id take focus, which covers apps that drop the variable (D-Bus activated instances).
        QWindow *win = m_inputWindow;
        if (!win || QGuiApplication::platformName() != u"wayland") {
            start(program, args, {});
            return true;
        }
        auto done = std::make_shared<bool>(false);
        auto go = [this, program, args, done](const QString &token) {
            if (std::exchange(*done, true))
                return;
            start(program, args, token);
        };
        KWaylandExtras::xdgActivationToken(win, KWaylandExtras::lastInputSerial(win), id)
            .then(this, [go](const QString &token) { go(token); });
        QTimer::singleShot(500, this, [go] { go({}); });   // no answer from the compositor: launch anyway
        return true;
    }
}

static QString autostartDir()
{
    return QStandardPaths::writableLocation(QStandardPaths::GenericConfigLocation) + QStringLiteral("/autostart");
}

bool AppsModel::autostartEnabled(const QString &dir, const QString &id)
{
    QFile f(dir + u'/' + id + QStringLiteral(".desktop"));
    if (!f.open(QIODevice::ReadOnly))
        return false;
    for (const QByteArray &raw : f.readAll().split('\n')) {
        const QByteArray line = raw.trimmed();
        if (line == "Hidden=true" || line == "X-GNOME-Autostart-enabled=false")
            return false;
    }
    return true;
}

bool AppsModel::writeAutostart(const QString &dir, const QString &id, const QString &desktopFile, bool on)
{
    const QString target = dir + u'/' + id + QStringLiteral(".desktop");
    if (!on) {
        QFile f(target);
        if (!f.open(QIODevice::ReadOnly))
            return true;   // nothing to turn off
        const bool ours = f.readAll().contains("\nX-Shelf-OpenAtLogin=true");
        f.close();
        return ours && QFile::remove(target);   // someone else's login item stays as it is
    }
    if (autostartEnabled(dir, id))
        return true;
    QFile src(desktopFile);
    if (!src.open(QIODevice::ReadOnly) || !QDir().mkpath(dir))
        return false;
    QByteArray data = src.readAll();
    if (!data.endsWith('\n'))
        data += '\n';
    // the key goes into [Desktop Entry] (the first group), before any [Desktop Action ...] group
    const qsizetype action = data.indexOf("\n[Desktop Action");
    const QByteArray mark = "X-Shelf-OpenAtLogin=true\n";
    if (action >= 0)
        data.insert(action + 1, mark);
    else
        data += mark;
    QFile out(target);
    if (QFile::exists(target))
        QFile::remove(target);   // a disabled (Hidden=true) copy: replaced by an enabled one
    return out.open(QIODevice::WriteOnly) && out.write(data) == data.size();
}

QString AppsModel::desktopFilePath(const QString &id) const
{
    return QStandardPaths::locate(QStandardPaths::ApplicationsLocation, id + QStringLiteral(".desktop"));
}

bool AppsModel::opensAtLogin(const QString &id) const { return autostartEnabled(autostartDir(), id); }

bool AppsModel::setOpenAtLogin(const QString &id, bool on)
{
    const QString file = desktopFilePath(id);
    if (on && file.isEmpty())
        return false;
    return writeAutostart(autostartDir(), id, file, on);
}

QProcessEnvironment AppsModel::launchEnvironment(const QProcessEnvironment &base, const QString &token)
{
    QProcessEnvironment env = base;
    env.remove(QStringLiteral("XDG_ACTIVATION_TOKEN"));   // the shell's own (from its launcher) is long spent
    env.remove(QStringLiteral("DESKTOP_STARTUP_ID"));
    GlContexts::cleanForApps(env);
    if (!token.isEmpty())
        env.insert(QStringLiteral("XDG_ACTIVATION_TOKEN"), token);
    return env;
}

// Only the session's shell unit (shelf-shell.service, shelf-shell-dev.service): test shells on a private bus have no
// user manager to ask.
bool AppsModel::runsAsShellService()
{
    QFile f(QStringLiteral("/proc/self/cgroup"));
    return f.open(QIODevice::ReadOnly) && f.readAll().contains("/shelf-shell");
}

QStringList AppsModel::scopedCommand(const QString &program, const QStringList &args, const QString &unique)
{
    QString name = QFileInfo(program).fileName();
    for (QChar &c : name)
        if (!(c.unicode() < 128 && (c.isLetterOrNumber() || c == u'_' || c == u'.')))
            c = u'_';
    // --scope: systemd-run execs the program itself (same pid, environment and activation token); left alone it also fills
    // in $NAME and $$ in the arguments, so a file called "Budget $$5" would open as another one
    return QStringList{QStringLiteral("systemd-run"), QStringLiteral("--user"), QStringLiteral("--scope"), QStringLiteral("--quiet"),
                       QStringLiteral("--collect"), QStringLiteral("--expand-environment=no"), QStringLiteral("--slice=app.slice"),
                       QStringLiteral("--unit=app-shelf-%1-%2.scope").arg(name, unique), QStringLiteral("--"), program} + args;
}

void AppsModel::start(const QString &program, const QStringList &args, const QString &token)
{
    // Each app gets its own systemd scope (as Plasma does). Left in shelf-shell.service's cgroup, systemd killed it
    // with the shell: every shell restart or crash took down the apps opened from the Dock and Spotlight.
    static const bool inShellService = runsAsShellService();
    static int launches = 0;
    const QStringList scoped = inShellService && hasExecutable(QStringLiteral("systemd-run"))
        ? scopedCommand(program, args, QStringLiteral("%1-%2").arg(QCoreApplication::applicationPid()).arg(++launches))
        : QStringList();
    QProcess p;
    p.setProgram(scoped.isEmpty() ? program : scoped.first());
    p.setArguments(scoped.isEmpty() ? args : scoped.mid(1));
    p.setWorkingDirectory(QDir::homePath());
    p.setProcessEnvironment(launchEnvironment(QProcessEnvironment::systemEnvironment(), token));
    p.setStandardInputFile(QProcess::nullDevice());
    p.setChildProcessModifier(Launch::usualLimits);
    if (!p.startDetached())
        qWarning("launch %s failed", qPrintable(program));
    else
        qInfo("launch %s (activation token: %s)", qPrintable(program), token.isEmpty() ? "none" : qPrintable(token));
}
