#include "filesearch.h"
#include "launch.h"

#include <QCoreApplication>
#include <QDir>
#include <QFileInfo>
#include <QLocale>
#include <QProcess>
#include <QStandardPaths>
#include <QThreadPool>
#include <QUrl>

#include <algorithm>

#include "../../apps/quicklook/src/previewinfo.h"
#include "icons.h"
#include "shelf_tokens.h"

using namespace Qt::StringLiterals;

namespace {
QString baloo()
{
    static const QString exe = [] {
        for (const char *n : {"baloosearch6", "baloosearch"}) {
            const QString p = QStandardPaths::findExecutable(QString::fromLatin1(n));
            if (!p.isEmpty())
                return p;
        }
        return QString();
    }();
    return exe;
}
}

FileSearch::FileSearch(QObject *parent)
    : QObject(parent)
{
    m_debounce.setSingleShot(true);
    m_debounce.setInterval(int(shelf::tokens::fileSearch_debounceMs));
    connect(&m_debounce, &QTimer::timeout, this, &FileSearch::run);
}

// Its own two threads: one that waits for a dead network folder must not keep the shell's other work or its end waiting, so
// the pool isn't Qt's and is never taken down
static QThreadPool *readers()
{
    static QThreadPool *pool = [] {
        auto *p = new QThreadPool;
        p->setMaxThreadCount(2);
        return p;
    }();
    return pool;
}

bool FileSearch::available() const { return !baloo().isEmpty(); }

void FileSearch::search(const QString &query)
{
    m_pending = query.trimmed();
    if (m_pending.size() < 2) {   // one letter matches half the disk; macOS waits for more too
        m_debounce.stop();
        if (m_proc)
            m_proc->kill();
        if (!m_results.isEmpty() || !m_resultsQuery.isEmpty()) {
            m_results.clear();
            m_resultsQuery.clear();
            Q_EMIT resultsChanged();
        }
        return;
    }
    m_debounce.start();
}

static constexpr int kNever = -1000;   // below any place in the user's folders

int FileSearch::score(const QString &path, const QString &query, const QString &home)
{
    const QString q = query.trimmed().toLower();
    if (q.isEmpty() || !path.startsWith(home + u'/'))
        return kNever;
    const QString rel = path.mid(home.size() + 1);
    const QStringList parts = rel.split(u'/', Qt::SkipEmptyParts);
    if (parts.isEmpty())
        return kNever;
    for (const QString &p : parts)
        if (p.startsWith(u'.'))
            return kNever;   // hidden trees (caches, dotfiles) never show
    // package caches, build output and VCS internals: Spotlight shows what the user made, not what tools made
    static const QStringList noise = {u"node_modules"_s, u"__pycache__"_s, u"build"_s, u"pkg"_s, u"src"_s, u"target"_s,
                                      u"gopath"_s, u"yay"_s, u"vendor"_s, u"site-packages"_s, u"dist"_s, u"CMakeFiles"_s};
    int s = 0;
    for (int i = 0; i + 1 < parts.size(); ++i)
        if (noise.contains(parts[i]))
            s -= 60;
    const QString name = parts.last().toLower();
    const int dot = name.lastIndexOf(u'.');
    const QString stem = dot > 0 ? name.left(dot) : name;
    if (stem == q || name == q)
        s += 100;
    else if (name.startsWith(q))
        s += 70;
    else {
        // word start: "gate" in "golden-gate.png", "Golden Gate.png", "goldenGate"
        bool word = false;
        for (int i = name.indexOf(q); i > 0 && !word; i = name.indexOf(q, i + 1))
            word = !name[i - 1].isLetterOrNumber();
        if (word)
            s += 45;
        else if (name.contains(q))
            s += 20;
        else
            s += 0;   // matched on a stemmed/folded name only
    }
    static const QStringList userDirs = {u"Desktop"_s, u"Documents"_s, u"Downloads"_s, u"Pictures"_s, u"Music"_s,
                                         u"Movies"_s, u"Videos"_s, u"Public"_s};
    if (parts.size() == 1 || userDirs.contains(parts.first()))
        s += 30;
    s -= 3 * int(parts.size() - 1);   // shallow beats deep
    return s;
}

QStringList FileSearch::rank(const QStringList &paths, const QString &query, const QString &home, int limit)
{
    QList<std::pair<int, QString>> scored;
    for (const QString &p : paths) {
        const int s = score(p, query, home);
        if (s > 0)
            scored.append({s, p});
    }
    std::stable_sort(scored.begin(), scored.end(), [](const auto &a, const auto &b) { return a.first > b.first; });
    QStringList out;
    for (const auto &e : std::as_const(scored)) {
        if (out.size() >= limit)
            break;
        if (!out.contains(e.second))
            out << e.second;
    }
    return out;
}

// Key and password files: found by their name only. Somebody who types "password" with others looking on isn't shown where his are.
bool FileSearch::secret(const QString &path)
{
    const QString name = path.section(u'/', -1).toLower();
    static const QStringList endings{u".pem"_s, u".key"_s, u".ppk"_s, u".p8"_s, u".p12"_s, u".pfx"_s, u".jks"_s, u".keystore"_s, u".kdbx"_s, u".kdb"_s, u".kwl"_s,
                                     u".gpg"_s, u".pgp"_s, u".asc"_s, u".ovpn"_s, u".nmconnection"_s, u".env"_s};
    static const QStringList words{u"password"_s, u"passwd"_s, u"passphrase"_s, u"passwort"_s, u"credential"_s, u"secrets"_s, u"client_secret"_s, u"client-secret"_s, u"id_rsa"_s, u"id_ed25519"_s,
                                   u"id_ecdsa"_s, u"id_dsa"_s, u"recovery code"_s, u"recovery-code"_s, u"recovery_code"_s, u"recovery key"_s, u"backup code"_s,
                                   u"backup-code"_s, u"backup_code"_s, u"seed phrase"_s, u"api key"_s, u"apikey"_s, u"api_key"_s, u"api-key"_s};
    const auto has = [&name](const QString &s) { return name.contains(s); };
    return std::any_of(endings.begin(), endings.end(), [&name](const QString &s) { return name.endsWith(s); }) || std::any_of(words.begin(), words.end(), has);
}

// The words of all documents are in Baloo's index, which it leaves readable for everyone who gets into the home folder
void FileSearch::closeIndex(const QString &dir)
{
    const QFileInfo fi(dir);
    constexpr auto others = QFile::ReadGroup | QFile::WriteGroup | QFile::ExeGroup | QFile::ReadOther | QFile::WriteOther | QFile::ExeOther;
    if (fi.isDir() && !fi.isSymLink() && fi.permissions() & others)
        QFile::setPermissions(dir, QFile::ReadOwner | QFile::WriteOwner | QFile::ExeOwner);
}

QStringList FileSearch::rankContents(const QStringList &paths, const QStringList &named, const QString &query, const QString &home, int limit)
{
    QList<std::pair<int, QString>> scored;
    for (const QString &p : paths) {
        const int s = score(p, query, home);   // no word of the name in it: the place alone, build trees and caches below 0
        if (s >= -10 && !named.contains(p) && !secret(p))
            scored.append({s, p});
    }
    std::stable_sort(scored.begin(), scored.end(), [](const auto &a, const auto &b) { return a.first > b.first; });
    QStringList out;
    for (qsizetype i = 0; i < scored.size() && out.size() < limit; ++i)
        if (!out.contains(scored.at(i).second))
            out << scored.at(i).second;
    return out;
}

// "JPEG image · 3.4 MB · Yesterday, 6:27 PM" and the folder it is in, as macOS 27 words it (Spotlight-Search-v2)
QVariantMap FileSearch::row(const QString &path, const QString &home, const QDateTime &now)
{
    const QFileInfo fi(path);
    const QuickLookInfo::Info i = QuickLookInfo::inspect(QUrl::fromLocalFile(path), false);
    const QLocale en(QLocale::English, QLocale::UnitedStates);
    const qint64 days = i.modified.date().daysTo(now.date());
    const QString day = days == 0 ? u"Today"_s : days == 1 ? u"Yesterday"_s : en.toString(i.modified.date(), u"M/d/yy"_s);
    QStringList detail{i.kindText};
    if (!fi.isDir())
        detail << QuickLookInfo::sizeText(i.size);
    detail << day + u", "_s + en.toString(i.modified.time(), u"h:mm AP"_s);
    const QString dir = fi.absolutePath();
    return {{u"url"_s, QUrl::fromLocalFile(path).toString()}, {u"path"_s, path}, {u"name"_s, fi.fileName()}, {u"folder"_s, fi.isDir()},
            {u"isImage"_s, i.mimeType.startsWith(u"image/"_s) && ShelfKit::Icons::safePicture(path)}, {u"detail"_s, detail.join(u" \u00b7 "_s)},
            {u"where"_s, dir == home ? u"Home"_s : dir.startsWith(home + u'/') ? dir.mid(home.size() + 1) : dir}};
}

QVariantList FileSearch::rows(const QStringList &paths, const QString &query, const QString &home, const QStringList &contents)
{
    const int shown = int(shelf::tokens::fileSearch_shown);
    QStringList all = rank(paths, query, home, shown);
    all += rankContents(contents, all, query, home, shown);
    QVariantList out;
    for (const QString &path : std::as_const(all))
        if (out.size() < shown && QFileInfo::exists(path))   // the index lags behind deletes
            out << row(path, home, QDateTime::currentDateTime());
    return out;
}

void FileSearch::run()
{
    if (baloo().isEmpty())
        return;
    if (!std::exchange(m_indexClosed, true))
        closeIndex(QStandardPaths::writableLocation(QStandardPaths::GenericDataLocation) + u"/baloo"_s);
    ask(m_pending, {}, false);
}

// First the names, shown at once; if they leave room, the same words in the contents of files (Baloo reads those too).
void FileSearch::ask(const QString &q, const QStringList &named, bool contents)
{
    if (m_proc) {
        m_proc->disconnect(this);
        m_proc->kill();
        m_proc->deleteLater();
    }
    auto *p = new QProcess(this);
    m_proc = p;
    p->setStandardInputFile(QProcess::nullDevice());
    p->setProgram(baloo());
    QStringList args{u"-l"_s, QString::number(int(shelf::tokens::fileSearch_fetch)), u"--"_s, q};
    if (!contents)
        args = QStringList{u"--scope"_s, u"filename"_s} + args;
    p->setArguments(args);
    auto *watchdog = new QTimer(p);
    watchdog->setSingleShot(true);
    connect(watchdog, &QTimer::timeout, p, [p] { p->kill(); });
    watchdog->start(3000);
    connect(p, &QProcess::finished, this, [this, p, q, named, contents](int code, QProcess::ExitStatus st) {
        p->deleteLater();
        if (m_proc == p)
            m_proc = nullptr;
        if (st != QProcess::NormalExit || code != 0 || q != m_pending)
            return;
        QStringList paths;
        for (const QString &line : QString::fromUtf8(p->readAllStandardOutput()).split(u'\n', Qt::SkipEmptyParts))
            if (line.startsWith(u'/'))
                paths << line;
        // what each file is comes from the disk, which may be asleep or on the network: typing doesn't wait for it
        readers()->clear();   // rows for what was typed before
        readers()->start([self = QPointer<FileSearch>(this), paths, named, contents, q] {
            const QVariantList out = contents ? rows(named, q, QDir::homePath(), paths) : rows(paths, q, QDir::homePath());
            QMetaObject::invokeMethod(qApp, [self, out, paths, contents, q] {
                if (!self || q != self->m_pending)
                    return;
                if (out != self->m_results || q != self->m_resultsQuery) {
                    self->m_results = out;
                    self->m_resultsQuery = q;
                    Q_EMIT self->resultsChanged();
                }
                if (!contents && q.size() > 2 && out.size() < int(shelf::tokens::fileSearch_shown))
                    self->ask(q, paths, true);
            }, Qt::QueuedConnection);
        });
    });
    p->start();
}

void FileSearch::open(const QString &url) const
{
    // folders open in Shelf's Finder (like the Go menu), files in their default app
    if (QFileInfo(QUrl(url).toLocalFile()).isDir() && !QStandardPaths::findExecutable(u"shelf-finder"_s).isEmpty()
        && Launch::detached(u"shelf-finder"_s, {url}))
        return;
    Launch::detached(u"xdg-open"_s, {url});
}

void FileSearch::reveal(const QString &url) const
{
    // Finder selects the item when given the file itself
    if (!QStandardPaths::findExecutable(u"shelf-finder"_s).isEmpty())
        Launch::detached(u"shelf-finder"_s, {u"--select"_s, url});
    else
        Launch::detached(u"xdg-open"_s, {QUrl(url).adjusted(QUrl::RemoveFilename).toString()});
}
