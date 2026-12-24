#include "filesearch.h"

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

int FileSearch::score(const QString &path, const QString &query, const QString &home)
{
    const QString q = query.trimmed().toLower();
    if (q.isEmpty() || !path.startsWith(home + u'/'))
        return -1;
    const QString rel = path.mid(home.size() + 1);
    const QStringList parts = rel.split(u'/', Qt::SkipEmptyParts);
    if (parts.isEmpty())
        return -1;
    for (const QString &p : parts)
        if (p.startsWith(u'.'))
            return -1;   // hidden trees (caches, dotfiles) never show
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

QVariantList FileSearch::rows(const QStringList &paths, const QString &query, const QString &home)
{
    QVariantList out;
    for (const QString &path : rank(paths, query, home, int(shelf::tokens::fileSearch_shown)))
        if (QFileInfo::exists(path))   // the index lags behind deletes
            out << row(path, home, QDateTime::currentDateTime());
    return out;
}

void FileSearch::run()
{
    if (baloo().isEmpty())
        return;
    if (m_proc) {
        m_proc->disconnect(this);
        m_proc->kill();
        m_proc->deleteLater();
    }
    const QString q = m_pending;
    auto *p = new QProcess(this);
    m_proc = p;
    p->setStandardInputFile(QProcess::nullDevice());
    p->setProgram(baloo());
    p->setArguments({u"--scope"_s, u"filename"_s, u"-l"_s, QString::number(int(shelf::tokens::fileSearch_fetch)), q});
    auto *watchdog = new QTimer(p);
    watchdog->setSingleShot(true);
    connect(watchdog, &QTimer::timeout, p, [p] { p->kill(); });
    watchdog->start(3000);
    connect(p, &QProcess::finished, this, [this, p, q](int code, QProcess::ExitStatus st) {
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
        QThreadPool::globalInstance()->start([self = QPointer<FileSearch>(this), paths, q] {
            const QVariantList out = rows(paths, q, QDir::homePath());
            QMetaObject::invokeMethod(qApp, [self, out, q] {
                if (!self || q != self->m_pending)
                    return;
                self->m_results = out;
                self->m_resultsQuery = q;
                Q_EMIT self->resultsChanged();
            }, Qt::QueuedConnection);
        });
    });
    p->start();
}

void FileSearch::open(const QString &url) const
{
    // folders open in Shelf's Finder (like the Go menu), files in their default app
    if (QFileInfo(QUrl(url).toLocalFile()).isDir() && !QStandardPaths::findExecutable(u"shelf-finder"_s).isEmpty()
        && QProcess::startDetached(u"shelf-finder"_s, {url}))
        return;
    QProcess::startDetached(u"xdg-open"_s, {url});
}

void FileSearch::reveal(const QString &url) const
{
    // Finder selects the item when given the file itself
    if (!QStandardPaths::findExecutable(u"shelf-finder"_s).isEmpty())
        QProcess::startDetached(u"shelf-finder"_s, {u"--select"_s, url});
    else
        QProcess::startDetached(u"xdg-open"_s, {QUrl(url).adjusted(QUrl::RemoveFilename).toString()});
}
