#include "fileops.h"
#include "icons.h"
#include "apps.h"
#include "finderutil.h"
#include "foldermodel.h"
#include "jobui.h"
#include "../../common/fileurls.h"
#include "../../common/phonestate.h"
#include "../../common/undolink.h"   // (not on the include path: apps/common has a windowshadow.h of its own)

#include <K7Zip>
#include <KApplicationTrader>
#include <KFileItem>
#include <KIO/ApplicationLauncherJob>
#include <KIO/CopyJob>
#include <KIO/DeleteJob>
#include <KIO/SimpleJob>
#include <KIO/StatJob>
#include <KRecentDocument>
#include <KService>
#include <KTar>
#include <KZip>
#include <KIO/DirectorySizeJob>
#include <KIO/EmptyTrashJob>
#include <KIO/ListJob>
#include <KIO/MkdirJob>
#include <KIO/OpenUrlJob>
#include <KIO/Global>
#include <QClipboard>
#include <QDataStream>
#include <QDBusConnection>
#include <QDBusMessage>
#include <QDBusPendingCall>
#include <QDir>
#include <QDirIterator>
#include <QDragMoveEvent>
#include <QJsonDocument>
#include <QJsonObject>
#include <QTimer>
#include <QUuid>
#include <QWindow>
#include <QFile>
#include <QFileInfo>
#include <QFileSystemWatcher>
#include <QGuiApplication>
#include <QLocale>
#include <QMetaMethod>
#include <QMimeData>
#include <QProcess>
#include <QStandardPaths>
#include <QStorageInfo>
#include <QPointer>
#include <QThreadPool>
#include <algorithm>
#include <cerrno>
#include <cstdio>
#include <cstring>
#include <fcntl.h>
#include <sys/file.h>
#include <sys/xattr.h>
#include <unistd.h>
#include <utility>

static QString trashFilesDir()
{
    return QStandardPaths::writableLocation(QStandardPaths::GenericDataLocation) + QStringLiteral("/Trash/files");
}

static bool present(const QString &path)   // a dangling link is a file too
{
    const QFileInfo fi(path);
    return fi.exists() || fi.isSymLink();
}

// Where the item came from that is in the Trash as `trashed` (<trash>/files/x), as its x.trashinfo has it; "" = unknown
static QString trashedFrom(const QString &trashed)
{
    const QFileInfo item(trashed);
    const QString trash = QFileInfo(item.absolutePath()).absolutePath();
    QFile info(trash + QStringLiteral("/info/") + item.fileName() + QStringLiteral(".trashinfo"));
    if (!info.open(QIODevice::ReadOnly))
        return {};
    for (const QByteArray &line : info.read(1 << 16).split('\n')) {
        if (!line.startsWith("Path="))
            continue;
        const QString was = QFile::decodeName(QByteArray::fromPercentEncoding(line.mid(5)));
        if (was.startsWith(u'/'))
            return was;
        QString top = QFileInfo(trash).absolutePath();   // <top>/.Trash-1000 or <top>/.Trash/1000: relative to <top>
        if (QFileInfo(top).fileName() == u".Trash")
            top = QFileInfo(top).absolutePath();
        return QDir(top).filePath(was);
    }
    return {};
}

static bool samePlace(const QString &a, const QString &b)   // whatever links lead to the folder
{
    const auto real = [](const QString &path) {
        const QFileInfo fi(QDir::cleanPath(path));
        const QString dir = QFileInfo(fi.absolutePath()).canonicalFilePath();
        return QDir(dir.isEmpty() ? fi.absolutePath() : dir).filePath(fi.fileName());
    };
    return a == b || real(a) == real(b);
}

// out of the Trash (any volume's: <trash>/files/x + <trash>/info/x.trashinfo) to where it was, never over something else.
// The Trash may have been emptied since `trashed` was written down, and another item have got that name in it: that one stays.
static bool untrash(const QString &trashed, const QString &to)
{
    if (const QString from = trashedFrom(trashed); from.isEmpty() || !samePlace(from, to))
        return false;
    const QByteArray a = QFile::encodeName(trashed), b = QFile::encodeName(to);
    if (::renameat2(AT_FDCWD, a.constData(), AT_FDCWD, b.constData(), RENAME_NOREPLACE) != 0
        && !((errno == EINVAL || errno == ENOSYS) && !present(to) && ::rename(a.constData(), b.constData()) == 0))
        return false;
    const QFileInfo fi(trashed);
    QFile::remove(QFileInfo(fi.absolutePath()).absolutePath() + QStringLiteral("/info/") + fi.fileName() + QStringLiteral(".trashinfo"));
    return true;
}

// ---------------------------------------------------------------- the journal of "Replace"
// Between "the old one is in the Trash" and "the new one is there" only Finder knows that they belong together. If it is
// ended in between (logout, crash), the next Finder reads here what to put back. One file per makeRoom(), locked as long as
// its process lives: first what is going to be moved, then where each item went.
class ReplaceJournal
{
public:
    static QString dir() { return QStandardPaths::writableLocation(QStandardPaths::GenericStateLocation) + QStringLiteral("/shelf/finder-replace"); }
    explicit ReplaceJournal(const QStringList &paths)
    {
        QDir().mkpath(dir());
        const QString name = dir() + u'/' + QUuid::createUuid().toString(QUuid::WithoutBraces);
        m_name = name + QStringLiteral(".new");
        m_file.setFileName(m_name);
        if (!m_file.open(QIODevice::WriteOnly | QIODevice::NewOnly, QFile::ReadOwner | QFile::WriteOwner))
            return;
        ::flock(m_file.handle(), LOCK_EX | LOCK_NB);
        const qint64 now = QDateTime::currentMSecsSinceEpoch();
        for (const QString &p : paths)
            write({{QStringLiteral("path"), p}, {QStringLiteral("since"), now}});
        m_file.flush();
        ::fsync(m_file.handle());
        // not QFile::rename(): that closes the file, and with it go the lock and everything moved() has to say
        if (::rename(QFile::encodeName(m_name).constData(), QFile::encodeName(name + QStringLiteral(".json")).constData()) == 0)
            m_name = name + QStringLiteral(".json");
    }
    void moved(const QString &path, const QString &trashed)
    {
        write({{QStringLiteral("path"), path}, {QStringLiteral("trash"), trashed}});
        m_file.flush();
    }
    void done()
    {
        if (m_file.isOpen())
            QFile::remove(m_name);
        m_file.close();
    }

private:
    void write(const QJsonObject &o)
    {
        if (m_file.isOpen())
            m_file.write(QJsonDocument(o).toJson(QJsonDocument::Compact) + '\n');
    }
    QFile m_file;
    QString m_name;
};

// Where in the Trash (this home's or the disk's own) the item is that was at `path` until `since`.
static QString findInTrash(const QString &path, qint64 since)
{
    const QString mount = QStorageInfo(QFileInfo(path).absolutePath()).rootPath(), uid = QString::number(::getuid());
    const QString top = mount.endsWith(u'/') ? mount : mount + u'/';
    const QString home = QFileInfo(trashFilesDir()).absolutePath();
    for (const QString &trash : QStringList{home, top + QStringLiteral(".Trash-") + uid, top + QStringLiteral(".Trash/") + uid}) {
        for (const QFileInfo &info : QDir(trash + QStringLiteral("/info")).entryInfoList({QStringLiteral("*.trashinfo")}, QDir::Files | QDir::Hidden, QDir::Time)) {
            if (info.lastModified().toMSecsSinceEpoch() < since - 2000)
                break;   // newest first
            const QString item = trash + QStringLiteral("/files/") + info.completeBaseName();
            if (const QString was = trashedFrom(item); !was.isEmpty() && samePlace(was, path) && present(item))
                return item;
        }
    }
    return {};
}

void FileOps::recoverInterrupted()
{
    QStringList back;
    for (const QFileInfo &fi : QDir(ReplaceJournal::dir()).entryInfoList({QStringLiteral("*.new")}, QDir::Files)) {
        QFile f(fi.filePath());   // ended while it was written: nothing had been moved yet
        if (f.open(QIODevice::ReadOnly) && ::flock(f.handle(), LOCK_EX | LOCK_NB) == 0)
            f.remove();
    }
    for (const QFileInfo &fi : QDir(ReplaceJournal::dir()).entryInfoList({QStringLiteral("*.json")}, QDir::Files)) {
        QFile f(fi.filePath());
        if (!f.open(QIODevice::ReadOnly) || ::flock(f.handle(), LOCK_EX | LOCK_NB) != 0)
            continue;   // a running copy's
        QList<QPair<QString, qint64>> planned;
        QHash<QString, QString> moved;
        for (const QByteArray &line : f.readAll().split('\n')) {
            const QJsonObject o = QJsonDocument::fromJson(line).object();
            const QString path = o.value(QStringLiteral("path")).toString();
            if (path.isEmpty())
                continue;
            if (o.contains(QStringLiteral("trash")))
                moved.insert(path, o.value(QStringLiteral("trash")).toString());
            else
                planned.append({path, qint64(o.value(QStringLiteral("since")).toDouble())});
        }
        bool later = false, last = false;
        for (const auto &[path, since] : std::as_const(planned)) {
            // They go one after the other: the first without a note of where it went may just have been on its way, those
            // after it were never touched (if one is gone, it was the user's doing).
            const bool noted = moved.contains(path);
            if (last && !noted)
                continue;
            last = last || !noted;
            if (present(path))   // never touched, or the new one is there
                continue;
            const QString trashed = noted ? moved.value(path) : findInTrash(path, since);
            if (trashed.isEmpty())
                continue;
            if (!QFileInfo::exists(QFileInfo(trashed).absolutePath())) {
                later = true;    // that disk isn't connected
                continue;
            }
            QDir().mkpath(QFileInfo(path).absolutePath());
            if (untrash(trashed, path))
                back.append(QFileInfo(path).fileName());
        }
        if (!later || fi.lastModified().daysTo(QDateTime::currentDateTime()) > 30)
            f.remove();
    }
    if (back.isEmpty())
        return;
    Q_EMIT trashChanged();
    Q_EMIT failed(back.size() == 1
                      ? QStringLiteral("Finder was closed while \u201c%1\u201d was being replaced. The old item is back in its place.").arg(back.constFirst())
                      : QStringLiteral("Finder was closed while %1 items were being replaced. The old items are back in their places.").arg(back.size()));
}

// Quit waits for what is being copied, moved or replaced. (Archive Utility goes on by itself.)
void FileOps::leaveWhenDone()
{
    if (!m_quitLater || m_busy > m_tools)
        return;
    QTimer::singleShot(0, this, [this] {
        if (!m_quitLater || m_busy > m_tools)
            return;
        m_quitLater = false;
        for (const QWindow *w : QGuiApplication::topLevelWindows())
            if (w->isVisible())
                return;   // an alert says what went wrong: closing it ends Finder
        QCoreApplication::quit();
    });
}

FileOps::FileOps(QObject *parent)
    : QObject(parent)
{
    qApp->installEventFilter(this);   // repeatDragMove(), Quit
    connect(this, &FileOps::busyChanged, this, &FileOps::leaveWhenDone);
    auto *w = new QFileSystemWatcher(this);
    const QString base = QFileInfo(trashFilesDir()).absolutePath();
    QDir().mkpath(trashFilesDir());
    w->addPath(trashFilesDir());
    w->addPath(base);
    connect(w, &QFileSystemWatcher::directoryChanged, this, &FileOps::trashChanged);
    if (auto *cb = QGuiApplication::clipboard())
        connect(cb, &QClipboard::dataChanged, this, &FileOps::clipboardChanged);
    auto bus = QDBusConnection::sessionBus();
    const QString ql = QStringLiteral("org.shelf.QuickLook1");
    bus.connect(ql, QStringLiteral("/QuickLook"), ql, QStringLiteral("CurrentChanged"), this, SLOT(onQuickLookCurrent(QString, int)));
    bus.connect(ql, QStringLiteral("/QuickLook"), ql, QStringLiteral("VisibilityChanged"), this, SIGNAL(quickLookVisible(bool)));
}

bool FileOps::trashFull() const
{
    return !QDir(trashFilesDir()).isEmpty(QDir::AllEntries | QDir::NoDotAndDotDot | QDir::Hidden | QDir::System);
}

bool FileOps::canPaste() const
{
    const QMimeData *m = QGuiApplication::clipboard() ? QGuiApplication::clipboard()->mimeData() : nullptr;
    return m && m->hasUrls();
}

void FileOps::attachUi(KJob *job, FileOps *ops)
{
    // Not "when it has none": once anything in this process has loaded KIOWidgets (a platform theme, a plugin), every KIO job is
    // born with KDE's delegate, and its dialogs are widgets, which abort a program without a QApplication.
    if (job && !qobject_cast<FinderJobUi *>(job->uiDelegate()))
        job->setUiDelegate(new FinderJobUi(ops));
}

void FileOps::ask(KJob *job, const QString &kind, QVariantMap prompt, Reply reply)
{
    if (job && job == m_stepJob && kind == u"skip") {   // an undo that can't be done asks once, about the whole command (unfinished())
        m_stepWhy = prompt.value(QStringLiteral("info")).toString();
        reply(QStringLiteral("stop"), false);
        return;
    }
    if (job) {
        const auto remembered = m_applyAll.value(job).value(kind);
        if (!remembered.isEmpty()) {
            reply(remembered, true);
            return;
        }
    }
    if (!isSignalConnected(QMetaMethod::fromSignal(&FileOps::askUser))) {
        // nobody can show an alert (a FileOps without Finder's QML, e.g. tests or a portal view): never leave the
        // job waiting forever: answer with its cancel button (Stop / Cancel / OK), never a destructive one
        QString cancel = QStringLiteral("stop");
        for (const QVariant &b : prompt.value(QStringLiteral("buttons")).toList())
            if (b.toMap().value(QStringLiteral("cancel")).toBool())
                cancel = b.toMap().value(QStringLiteral("id")).toString();
        reply(cancel, false);
        return;
    }
    const int id = m_nextPrompt++;
    m_pending.insert(id, Pending{job, kind, std::move(reply)});
    prompt.insert(QStringLiteral("id"), id);
    prompt.insert(QStringLiteral("kind"), kind);
    Q_EMIT askUser(prompt);
}

void FileOps::answer(int id, const QString &choice, bool applyToAll)
{
    const Pending p = m_pending.take(id);
    if (!p.reply)
        return;
    if (applyToAll && p.job && choice != u"stop" && choice != u"cancel") {
        remember(p.job.data(), p.kind, choice);
    }
    p.reply(choice, applyToAll);
}

void FileOps::remember(KJob *job, const QString &kind, const QString &choice)
{
    if (!m_applyAll.contains(job))
        connect(job, &QObject::destroyed, this, [this, job] { m_applyAll.remove(job); });
    m_applyAll[job].insert(kind, choice);
}

void FileOps::noApplication(const QString &name)
{
    Q_EMIT failed(QStringLiteral("There is no application set to open the document \u201c%1\u201d.").arg(name));
}

void FileOps::track(KJob *job, const QString &what, const QString &url)
{
    attachUi(job, this);   // conflicts, skips and worker questions come back as askUser() alerts (src/jobui.cpp)
    ++m_busy;
    Q_EMIT busyChanged();
    connect(job, &KJob::result, this, [this, what, url](KJob *j) {
        settle(j);   // a job without an undo entry (record() has done it for the others)
        --m_busy;
        Q_EMIT busyChanged();
        if (j->error() == KIO::ERR_USER_CANCELED || j->error() == KJob::KilledJobError) {
            // Stop / Cancel in one of our alerts: nothing more to say
        } else if (j->error() && j == m_stepJob) {
            // unfinished() says it
        } else if (j->error()) {
            qWarning("shelf-finder: %s failed: %s", qPrintable(what), qPrintable(j->errorString()));
            Q_EMIT failed(j->errorString());
        } else {
            Q_EMIT finished(what, url);
        }
        if (what == u"trash" || what == u"emptytrash")
            Q_EMIT trashChanged();
    });
}

void FileOps::open(const QString &url)
{
    const QUrl u(url);
    if (FolderModel::isVirtualApps(u)) {
        FolderModel::apps()->launch(u.path().section(u'/', -1));
        return;
    }
    auto *job = new KIO::OpenUrlJob(u);
    job->setRunExecutables(false);
    noteRecent(u);
    track(job, QStringLiteral("open"), url);
    job->start();
}

void FileOps::noteRecent(const QUrl &url, const QString &appDesktopName)
{
    if (!url.isLocalFile() || QFileInfo(url.toLocalFile()).isDir())
        return;
    if (appDesktopName.isEmpty())
        KRecentDocument::add(url);
    else
        KRecentDocument::add(url, appDesktopName);
}

QString FileOps::rename(const QString &url, const QString &newName)
{
    const QUrl src(url);
    if (!FinderUtil::validFileName(newName) || src.fileName() == newName.trimmed())
        return {};
    QUrl dest = src.adjusted(QUrl::RemoveFilename);
    dest.setPath(dest.path() + newName.trimmed());
    if (dest.isLocalFile() && QFileInfo::exists(dest.toLocalFile())) {
        Q_EMIT failed(QStringLiteral("The name \u201c%1\u201d is already taken. Please choose a different name.").arg(newName.trimmed()));
        return {};
    }
    auto *job = KIO::moveAs(src, dest, KIO::HideProgressInfo);
    auto op = newOp(UndoOp::Rename, QStringLiteral("Undo Rename"), 1);
    op->pairs.append({src, dest});
    begin(op);
    connect(job, &KJob::result, this, [this, op](KJob *j) { j->error() ? end(op, false) : push(op); });
    track(job, QStringLiteral("rename"), dest.toString());
    return dest.toString();
}

static bool renameFresh(const QString &from, const QString &to)   // never over something that is there
{
    const QByteArray a = QFile::encodeName(from), b = QFile::encodeName(to);
    return ::renameat2(AT_FDCWD, a.constData(), AT_FDCWD, b.constData(), RENAME_NOREPLACE) == 0
        || ((errno == EINVAL || errno == ENOSYS) && !present(to) && ::rename(a.constData(), b.constData()) == 0);
}

// All or nothing. Items whose new name another one of them still has wait for that one; only names that go round in a circle
// need a step in between, and that step keeps the old name readable should Finder be ended right there.
// A folder and things inside it at once (search results): every path names the folders above it as they were before. So what is
// deepest goes first; on the way back (`back`) the folder does, all of a level before the next one.
static QString renameAll(QList<QPair<QString, QString>> wanted, bool back = false)
{
    const auto taken = [](const QString &path) {
        return QStringLiteral("The name \u201c%1\u201d is already taken. Please choose a different name.").arg(QFileInfo(path).fileName());
    };
    QSet<QString> to;
    for (const auto &[a, b] : std::as_const(wanted)) {
        if (to.contains(b))
            return taken(b);
        to.insert(b);
    }
    const auto depth = [](const QPair<QString, QString> &p) { return p.first.count(u'/'); };
    std::stable_sort(wanted.begin(), wanted.end(), [&](const auto &p, const auto &q) { return back ? depth(p) < depth(q) : depth(p) > depth(q); });
    QList<QPair<QString, QString>> done;
    const auto step = [&done](const QString &a, const QString &b) {
        if (!renameFresh(a, b))
            return false;
        done.append({a, b});
        return true;
    };
    const auto undoAll = [&done](const QString &name, const QString &why) {
        for (auto it = done.crbegin(); it != done.crend(); ++it)
            if (!renameFresh(it->second, it->first))
                return QStringLiteral("\u201c%1\u201d couldn\u2019t be renamed, and \u201c%2\u201d couldn\u2019t get its old name back.").arg(name, QFileInfo(it->second).fileName());
        return why;
    };
    const auto failed = [&undoAll](const QString &path, int error) {
        const QString name = QFileInfo(path).fileName();
        return undoAll(name, QStringLiteral("\u201c%1\u201d couldn\u2019t be renamed: %2. No item was renamed.").arg(name, QString::fromLocal8Bit(std::strerror(error))));
    };
    for (qsizetype begin = 0, end; begin < wanted.size(); begin = end) {
        QList<QPair<QString, QString>> left;
        QSet<QString> from;
        for (end = begin; end < wanted.size() && depth(wanted.at(end)) == depth(wanted.at(begin)); ++end) {
            from.insert(wanted.at(end).first);
            if (wanted.at(end).first != wanted.at(end).second)
                left.append(wanted.at(end));
        }
        for (const auto &[a, b] : std::as_const(left))
            if (!from.contains(b) && present(b))
                return undoAll(QFileInfo(a).fileName(), taken(b));
        while (!left.isEmpty()) {
            QSet<QString> held;
            for (const auto &p : std::as_const(left))
                held.insert(p.first);
            const qsizetype before = left.size();
            for (qsizetype i = 0; i < left.size();) {
                const auto [a, b] = left.at(i);
                if (held.contains(b)) {
                    ++i;
                    continue;
                }
                if (!step(a, b))
                    return failed(a, errno);
                held.remove(a);
                left.removeAt(i);
            }
            if (left.size() == before) {   // a circle: one steps aside
                QString aside = left.constFirst().first + QStringLiteral(" (renaming)");
                for (int n = 2; present(aside); ++n)
                    aside = left.constFirst().first + QStringLiteral(" (renaming %1)").arg(n);
                if (!step(left.constFirst().first, aside))
                    return failed(left.constFirst().first, errno);
                left.first().first = aside;
            }
        }
    }
    return {};
}

// Where `path` is while the folders above it have other names (`renamed`: old path -> new path, as renameAll() takes them)
static QString underNewNames(const QString &path, const QHash<QString, QString> &renamed)
{
    const qsizetype slash = path.lastIndexOf(u'/');
    if (slash <= 0)
        return path;
    const QString dir = path.left(slash);
    return underNewNames(renamed.value(dir, dir), renamed) + path.mid(slash);
}

QStringList FileOps::batchNames(const QStringList &names, const QVariantList &folders, const QVariantMap &options) const
{
    QList<bool> dirs;
    for (const QVariant &v : folders)
        dirs.append(v.toBool());
    return FinderUtil::batchNames(names, dirs, options);
}

QString FileOps::batchRename(const QStringList &urls, const QStringList &names)
{
    if (urls.size() != names.size() || urls.isEmpty())
        return QStringLiteral("There is nothing to rename.");
    auto op = newOp(UndoOp::BatchRename, QStringLiteral("Undo Rename of %1 Items").arg(urls.size()), 0);
    QList<QPair<QString, QString>> wanted;
    for (qsizetype i = 0; i < urls.size(); ++i) {
        const QUrl u = QUrl(urls.at(i)).adjusted(QUrl::StripTrailingSlash);
        if (!u.isLocalFile())
            return QStringLiteral("Only items on this computer can be renamed together.");
        const bool same = names.at(i) == u.fileName();   // stays to the letter, spaces around it included
        const QString name = same ? names.at(i) : names.at(i).trimmed();
        if (!same && !FinderUtil::validFileName(name))
            return name.isEmpty() ? QStringLiteral("A name can\u2019t be empty.") : QStringLiteral("The name \u201c%1\u201d can\u2019t be used.").arg(name);
        const QString a = u.toLocalFile(), b = QFileInfo(a).absolutePath() + (QFileInfo(a).absolutePath().endsWith(u'/') ? u"" : u"/") + name;
        wanted.append({a, b});
        if (a != b)
            op->pairs.append({u, QUrl::fromLocalFile(b)});
    }
    if (const QString why = renameAll(wanted); !why.isEmpty())
        return why;
    push(op);
    if (!op->pairs.isEmpty())
        Q_EMIT finished(QStringLiteral("rename"), op->pairs.constFirst().second.toString());
    return {};
}

QString FileOps::newFolderWith(const QStringList &urls, const QString &dir)
{
    const QUrl d(dir);
    if (!d.isLocalFile() || urls.isEmpty())
        return {};
    const QString stem = d.toLocalFile() + QStringLiteral("/New Folder With Items");
    QString path = stem;
    for (int n = 2; present(path); ++n)
        path = stem + u' ' + QString::number(n);
    if (!QDir().mkdir(path)) {
        Q_EMIT failed(QStringLiteral("A folder couldn\u2019t be made in \u201c%1\u201d.").arg(displayName(dir)));
        return {};
    }
    QList<QUrl> list;
    for (const QString &s : urls)
        list.append(QUrl(s));
    const QUrl dest = QUrl::fromLocalFile(path);
    auto op = newOp(UndoOp::Move, QStringLiteral("Undo New Folder with Selection"), 0);
    op->made = {path};
    transfer(list, dest, true, op, QStringLiteral("folderwith"), dest.toString(),
             [path](KJob *j) { if (j->error()) QDir().rmdir(path); });   // only if nothing got there
    return dest.toString();
}

QStringList FileOps::makeAlias(const QStringList &urls)
{
    QStringList out;
    auto op = newOp(UndoOp::Copy, QStringLiteral("Undo Make Alias"), 0);
    for (const QString &s : urls) {
        const QUrl u = QUrl(s).adjusted(QUrl::StripTrailingSlash);
        if (!u.isLocalFile())
            continue;
        const QString stem = u.toLocalFile() + QStringLiteral(" alias");
        QString path = stem;
        for (int n = 2; present(path); ++n)
            path = stem + u' ' + QString::number(n);
        if (!QFile::link(u.toLocalFile(), path)) {
            Q_EMIT failed(QStringLiteral("An alias of \u201c%1\u201d couldn\u2019t be made here.").arg(u.fileName()));
            break;
        }
        op->pairs.append({u, QUrl::fromLocalFile(path)});
        out.append(op->pairs.constLast().second.toString());
    }
    push(op);
    return out;
}

QString FileOps::original(const QString &url) const
{
    const QUrl u(url);
    const QString to = u.isLocalFile() ? QFileInfo(u.toLocalFile()).canonicalFilePath() : QString();
    return to.isEmpty() ? QString() : QUrl::fromLocalFile(to).toString();
}

void FileOps::deleteNow(const QStringList &urls)
{
    QList<QUrl> list;
    for (const QString &s : urls)
        list.append(QUrl(s));
    if (list.isEmpty())
        return;
    auto *job = KIO::del(list, KIO::HideProgressInfo);
    auto op = newOp(UndoOp::Trash, {}, 0);
    op->final = true;
    begin(op);
    connect(job, &KJob::result, this, [this, op, list](KJob *j) {
        end(op, !j->error() || std::any_of(list.cbegin(), list.cend(), [](const QUrl &u) { return u.isLocalFile() && !present(u.toLocalFile()); }));
    });
    track(job, QStringLiteral("delete"), urls.constFirst());
}

void FileOps::sizeOfAll(const QStringList &urls, const QString &key)
{
    KFileItemList items;
    for (const QString &s : urls)
        items.append(KFileItem(QUrl(s)));
    auto *job = KIO::directorySize(items);
    connect(job, &KJob::result, this, [this, job, key] {
        if (!job->error())
            Q_EMIT folderSizeReady(key, qint64(job->totalSize()), qint64(job->totalFiles()));
    });
}

void FileOps::trash(const QStringList &urls)
{
    QList<QUrl> list;
    for (const QString &s : urls)
        list.append(QUrl(s));
    if (list.isEmpty())
        return;
    auto *job = KIO::trash(list, KIO::HideProgressInfo);
    record(job, newOp(UndoOp::Trash, QStringLiteral("Undo Move to Trash"), 1));
    track(job, QStringLiteral("trash"), urls.constFirst());
}

void FileOps::emptyTrash()
{
    auto *job = KIO::emptyTrash();
    auto op = newOp(UndoOp::Trash, {}, 0);
    op->final = true;
    begin(op);
    connect(job, &KJob::result, this, [this, op](KJob *j) { end(op, !j->error()); });
    track(job, QStringLiteral("emptytrash"), QStringLiteral("trash:/"));
}

QString FileOps::newFolder(const QString &dir, const QStringList &existingNames)
{
    QUrl d(dir);
    QStringList names = existingNames;
    if (d.isLocalFile())   // the model may not have seen very recent changes
        names += QDir(d.toLocalFile()).entryList(QDir::AllEntries | QDir::Hidden | QDir::NoDotAndDotDot);
    const QString name = FinderUtil::newFolderName(names);
    QUrl target = d.adjusted(QUrl::StripTrailingSlash);
    target.setPath(target.path() + u'/' + name);
    auto *job = KIO::mkdir(target);
    auto op = newOp(UndoOp::Mkdir, QStringLiteral("Undo New Folder"), 1);
    op->pairs.append({QUrl(), target});
    begin(op);
    connect(job, &KJob::result, this, [this, op](KJob *j) { j->error() ? end(op, false) : push(op); });
    track(job, QStringLiteral("mkdir"), target.toString());
    return target.toString();
}

void FileOps::copy(const QStringList &urls)
{
    auto *m = new QMimeData;
    QList<QUrl> list;
    for (const QString &s : urls)
        list.append(QUrl(s));
    FileUrls::set(m, list);
    QGuiApplication::clipboard()->setMimeData(m);
}

void FileOps::paste(const QString &dir, const QStringList &existingNames, bool move)
{
    const QMimeData *m = QGuiApplication::clipboard()->mimeData();
    if (!m || !m->hasUrls())
        return;
    const QUrl d = QUrl(dir).adjusted(QUrl::StripTrailingSlash);
    QStringList names = existingNames;
    const QList<QUrl> srcs = FileUrls::read(m);
    auto op = newOp(move ? UndoOp::Move : UndoOp::Copy, move ? QStringLiteral("Undo Move") : QStringLiteral("Undo Copy"), 0);
    QList<QUrl> elsewhere;   // from other folders: one job, so name conflicts ask one at a time (Skip, Apply to All)
    for (const QUrl &src : srcs) {
        const QString name = src.fileName();
        const bool sameDir = src.adjusted(QUrl::RemoveFilename | QUrl::StripTrailingSlash) == d;
        if (move && sameDir)
            continue;
        if (!sameDir) {
            elsewhere.append(src);
            continue;
        }
        // pasting next to the original: "a copy.txt" (macOS)
        const QString destName = FinderUtil::copyName(name, names);
        names.append(destName);
        QUrl dest = d;
        dest.setPath(dest.path() + u'/' + destName);
        KIO::CopyJob *job = KIO::copyAs(src, dest, KIO::HideProgressInfo);
        ++op->pending;
        record(job, op);
        track(job, QStringLiteral("copy"), dest.toString());
    }
    if (!elsewhere.isEmpty()) {
        // a name already in the folder: KIO asks through src/jobui.cpp (An item named ... already exists,
        // Keep Both / Stop / Replace)
        QUrl first = d;
        first.setPath(first.path() + u'/' + elsewhere.constFirst().fileName());
        transfer(elsewhere, d, move, op, move ? QStringLiteral("move") : QStringLiteral("copy"), first.toString());
    }
}


// Copies or moves into `dest`. KIO remembers by its new path what was to be replaced and asks no second time: of two items
// of one name (search results from different folders) the second went over the first, which had only just been moved there,
// and that one was gone. So no job gets a name twice: the next one starts when the one before it is done.
KJob *FileOps::transfer(const QList<QUrl> &items, const QUrl &dest, bool move, const std::shared_ptr<UndoOp> &op, const QString &what, const QString &url,
                       const std::function<void(KJob *)> &ended)
{
    QList<QUrl> now, later;
    QSet<QString> names;
    for (const QUrl &u : items) {
        const QString name = u.adjusted(QUrl::StripTrailingSlash).fileName().toCaseFolded();   // some disks take "A" for "a"
        (names.contains(name) ? later : now).append(u);
        names.insert(name);
    }
    KIO::CopyJob *job = move ? KIO::move(now, dest, KIO::HideProgressInfo) : KIO::copy(now, dest, KIO::HideProgressInfo);
    ++op->pending;
    connect(job, &KJob::result, this, [=, this](KJob *j) {   // before record() and track() are told: it is one command
        if (!later.isEmpty() && !j->error()) {
            const auto choices = m_applyAll.value(j);   // "Apply to All" was meant for all of them
            KJob *next = transfer(later, dest, move, op, what, url, ended);
            for (auto it = choices.cbegin(); it != choices.cend(); ++it)
                remember(next, it.key(), it.value());
        }
        if (ended)
            ended(j);
    });
    record(job, op);
    track(job, what, url);
    return job;
}

bool FileOps::dropMoves(const QUrl &src, const QUrl &destDir, int modifiers)
{
    if (modifiers & Qt::AltModifier)
        return false;
    if (modifiers & (Qt::MetaModifier | Qt::ControlModifier))
        return true;
    if (src.isLocalFile() && destDir.isLocalFile()) {
        const QStorageInfo a(QFileInfo(src.toLocalFile()).absolutePath()), b(destDir.toLocalFile());
        return a.rootPath() == b.rootPath();
    }
    return src.scheme() == destDir.scheme() && src.host() == destDir.host();
}

QVariantMap FileOps::dragData(const QStringList &urls) const
{
    QVariantMap data{{QStringLiteral("text/uri-list"), QString(urls.join(QStringLiteral("\r\n")) + QStringLiteral("\r\n"))},
                     {FileUrls::format(), QString(urls.join(QStringLiteral("\r\n")) + QStringLiteral("\r\n"))}};
    if (!(QGuiApplication::keyboardModifiers() & (Qt::AltModifier | Qt::ControlModifier)))
        data.insert(QStringLiteral("application/x-shelf-move"), QStringLiteral("1"));
    return data;
}

QStringList FileOps::dropUrls(const QList<QUrl> &urls, const QString &own) const { return FileUrls::dropped(urls, own); }

bool FileOps::dropCopies(int proposedAction, const QStringList &formats) const
{
    return m_dragging ? proposedAction == Qt::CopyAction : !formats.contains(QStringLiteral("application/x-shelf-move"));
}

bool FileOps::eventFilter(QObject *o, QEvent *e)
{
    if (e->type() == QEvent::Quit && o == qApp && m_busy > m_tools) {
        e->ignore();
        if (!m_quitLater) {
            m_quitLater = true;
            Q_EMIT quitDelayed();
        }
        return true;
    }
    if (!m_repeating && o->isWindowType()) {
        if (e->type() == QEvent::DragEnter || e->type() == QEvent::DragMove) {
            auto *d = static_cast<QDragMoveEvent *>(e);
            m_drag = {o, d->position().toPoint(), d->possibleActions(), d->mimeData(), d->modifiers()};
        } else if (e->type() == QEvent::DragLeave || e->type() == QEvent::Drop) {
            m_drag = {};
        }
    }
    return QObject::eventFilter(o, e);
}

void FileOps::repeatDragMove()
{
    if (!m_drag.window || !m_drag.data)
        return;
    m_repeating = true;
    QDragMoveEvent move(m_drag.pos, m_drag.actions, m_drag.data, Qt::LeftButton, m_drag.modifiers);
    QCoreApplication::sendEvent(m_drag.window, &move);
    m_repeating = false;
}

void FileOps::drop(const QStringList &urls, const QString &dir, int modifiers)
{
    const QUrl d(dir);
    QList<QUrl> moves, copies;
    for (const QString &s : urls) {
        const QUrl u(s);
        if (u.isEmpty() || u == d || u.adjusted(QUrl::RemoveFilename | QUrl::StripTrailingSlash) == d.adjusted(QUrl::StripTrailingSlash))
            continue;   // onto itself or into the folder it's already in
        if (u.isParentOf(d))
            continue;   // a folder into its own subfolder
        (dropMoves(u, d, modifiers) ? moves : copies).append(u);
    }
    if (d.scheme() == u"trash") {
        if (!moves.isEmpty() || !copies.isEmpty())
            trash([&] { QStringList l; for (const QUrl &u : moves + copies) l.append(u.toString()); return l; }());
        return;
    }
    if (!moves.isEmpty()) {
        transfer(moves, d, true, newOp(UndoOp::Move, QStringLiteral("Undo Move"), 0), QStringLiteral("move"), dir);
    }
    if (!copies.isEmpty()) {
        transfer(copies, d, false, newOp(UndoOp::Copy, QStringLiteral("Undo Copy"), 0), QStringLiteral("copy"), dir);
    }
}

// ---------------------------------------------------------------- undo
QString FileOps::undoText() const
{
    const auto op = latest();
    if (m_link && m_link->peer().undo > (op ? op->seq : 0))
        return m_link->peer().undoText;
    return op ? op->label : QString();
}

QString FileOps::redoText() const
{
    if (m_link && m_link->peer().redo > (m_redo.isEmpty() ? 0 : m_redo.constLast()->undone))
        return m_link->peer().redoText;
    return m_redo.isEmpty() ? QString() : QStringLiteral("Redo") + m_redo.constLast()->label.mid(4);   // "Undo Rename"
}

std::shared_ptr<FileOps::UndoOp> FileOps::latest() const
{
    const auto done = m_undo.isEmpty() ? nullptr : m_undo.constLast(), runs = m_running.isEmpty() ? nullptr : m_running.constLast();
    return !done || (runs && runs->seq > done->seq) ? runs : done;
}

void FileOps::begin(const std::shared_ptr<UndoOp> &op)
{
    op->seq = UndoLink::now();
    if (op->again)
        return;   // Redo: m_stepping is set until it is done
    m_began = op->seq;
    op->command = ++m_commands;
    op->steps = m_stepping ? -1 : m_steps;
    op->redo = std::exchange(m_redo, {});
    m_running.append(op);
    m_waiting.clear();      // those keys were about what came before
    m_waitsFor.reset();
    changed();
}

void FileOps::end(const std::shared_ptr<UndoOp> &op, bool did)
{
    m_running.removeOne(op);
    if (did && op->final)
        dropOlder(op->seq);
    else if (!did && op->command == m_commands && op->steps == m_steps && !m_stepping)
        m_redo = op->redo;
    op->redo.clear();
    if (m_waitsFor == op) {
        m_waitsFor.reset();
        if (did && !op->final) {
            m_waiting.append(true);
            QTimer::singleShot(0, this, &FileOps::takeSteps);
        }
    }
    changed();
}

void FileOps::insert(const std::shared_ptr<UndoOp> &op)
{
    auto at = m_undo.size();
    while (at > 0 && m_undo.at(at - 1)->seq > op->seq)
        --at;
    m_undo.insert(at, op);
}

// Nothing given before `wall` is undone any more
void FileOps::dropOlder(qint64 wall)
{
    if (wall <= m_wall)
        return;
    m_wall = wall;
    m_undo.removeIf([wall](const auto &op) { return op->seq < wall; });
}

void FileOps::changed()
{
    if (m_link) {
        const auto op = latest();
        m_link->publish({op ? op->seq : 0, m_redo.isEmpty() ? 0 : m_redo.constLast()->undone, op ? op->label : QString(),
                         m_redo.isEmpty() ? QString() : QStringLiteral("Redo") + m_redo.constLast()->label.mid(4), m_began, m_wall});
    }
    Q_EMIT undoChanged();
}

void FileOps::setPeer(const QString &service)
{
    m_link = new UndoLink(service, this);
    connect(m_link, &UndoLink::peerChanged, this, &FileOps::peerChanged);
    connect(m_link, &UndoLink::wanted, this, [this](bool undo) { m_stepping ? m_waiting.append(undo) : stepHere(undo); });
    changed();
}

void FileOps::peerChanged()
{
    if (m_link->peer().began > m_peerBegan) {   // a command was given there: as if it had been here
        m_peerBegan = m_link->peer().began;
        if (m_peerBegan > m_began) {
            ++m_commands;
            m_waiting.clear();
            m_waitsFor.reset();
        }
        m_redo.removeIf([this](const auto &op) { return op->undone < m_peerBegan; });
    }
    dropOlder(m_link->peer().wall);
    changed();
}

std::shared_ptr<FileOps::UndoOp> FileOps::newOp(UndoOp::Kind kind, const QString &label, int jobs)
{
    auto op = std::make_shared<UndoOp>();
    op->kind = kind;
    op->label = label;
    op->pending = jobs;
    return op;
}

void FileOps::push(const std::shared_ptr<UndoOp> &op)
{
    if (op->pairs.isEmpty() && op->replaced.isEmpty() && op->twice.isEmpty() && !op->apply) {
        if (op->seq && !op->again)
            end(op, false);
        return;
    }
    if (!op->seq)
        begin(op);   // done in one go
    if (op->seq > m_wall)
        insert(op);
    while (m_undo.size() > 50)
        m_undo.removeFirst();
    op->again ? changed() : end(op, true);
}

// A move to another disk that stopped halfway: a folder is on both sides, some of its files here and some there. Undone is what
// has gone over, file by file; what is there twice (the original couldn't be deleted) leaves the new place.
void FileOps::halfMoved(UndoOp &op)
{
    QList<QPair<QUrl, QUrl>> pairs;
    for (const auto &p : std::as_const(op.pairs)) {
        const QString from = p.first.isLocalFile() ? QDir::cleanPath(p.first.toLocalFile()) : QString(), to = QDir::cleanPath(p.second.toLocalFile());
        if (from.isEmpty() || !p.second.isLocalFile() || !present(from) || !present(to) || samePlace(from, to)) {
            pairs.append(p);
            continue;
        }
        const auto folder = [](const QString &path) { const QFileInfo fi(path); return fi.isDir() && !fi.isSymLink(); };
        if (!folder(to) || !folder(from)) {
            op.twice.append(to);
            continue;
        }
        op.made.append(to);
        QDirIterator it(to, QDir::AllEntries | QDir::Hidden | QDir::System | QDir::NoDotAndDotDot, QDirIterator::Subdirectories);
        while (it.hasNext()) {
            const QString path = it.next(), was = from + path.mid(to.size());
            if (folder(path))
                op.made.append(path);
            else if (present(was))
                op.twice.append(path);
            else
                pairs.append({QUrl::fromLocalFile(was), QUrl::fromLocalFile(path)});
        }
    }
    op.pairs = pairs;
}

// Copies of one command that landed on or in each other (two items of one name from different folders, "Replace" or "Merge"):
// undoing it takes away the last one and what is around it. An earlier copy that was replaced is no item of the user's to
// bring back.
static void forgetOwn(FileOps::UndoOp &op)
{
    const auto path = [](const QUrl &u) { return u.adjusted(QUrl::StripTrailingSlash).path(); };
    QHash<QString, int> last;
    for (int i = 0; i < op.pairs.size(); ++i)
        last.insert(path(op.pairs.at(i).second), i);
    const auto inside = [&last](const QString &p) {
        for (auto slash = p.lastIndexOf(u'/'); slash > 0; slash = p.lastIndexOf(u'/', slash - 1))
            if (last.contains(p.left(slash)))
                return true;
        return false;
    };
    QList<QPair<QUrl, QUrl>> pairs;
    for (int i = 0; i < op.pairs.size(); ++i) {
        const QString p = path(op.pairs.at(i).second);
        if (inside(p))
            continue;
        if (last.value(p) == i) {
            pairs.append(op.pairs.at(i));
            continue;
        }
        for (auto r = op.replaced.size() - 1; r >= 0; --r)
            if (op.replaced.at(r).first == p) {
                op.replaced.removeAt(r);
                break;
            }
    }
    op.replaced.removeIf([&](const auto &r) { return inside(r.first); });
    op.pairs = pairs;
}

void FileOps::record(KIO::CopyJob *job, const std::shared_ptr<UndoOp> &op)
{
    // Only the items the user acted on: a recursive copy also reports every file inside a copied folder. In a folder that
    // was merged into an existing one those are the items put into it, not the folder: undo must leave the others there.
    const QList<QUrl> top = job->srcUrls();
    if (!op->seq)
        begin(op);
    auto add = [this, job, op, top](const QUrl &from, const QUrl &to) {
        const auto aside = m_aside.constFind(job);
        const bool merges = aside != m_aside.constEnd() && !aside->merged.isEmpty();
        const auto isMerged = [&](const QUrl &u) { return merges && aside->merged.contains(u.adjusted(QUrl::StripTrailingSlash)); };
        if ((top.contains(from) || isMerged(from.adjusted(QUrl::RemoveFilename))) && !isMerged(from))
            op->pairs.append({from, to});
    };
    connect(job, &KIO::CopyJob::copyingDone, this,
            [add](KIO::Job *, const QUrl &from, const QUrl &to, const QDateTime &, bool, bool) { add(from, to); });
    connect(job, &KIO::CopyJob::copyingLinkDone, this,
            [add](KIO::Job *, const QUrl &from, const QString &, const QUrl &to) { add(from, to); });
    connect(job, &KJob::result, this, [this, op](KJob *j) {
        if (op->kind == UndoOp::Move)
            for (const QUrl &u : m_aside.value(j).merged)
                if (u.isLocalFile() && !present(u.toLocalFile()))
                    op->merged.append(u.toLocalFile());
        QStringList returned;   // the job reported these as done and put nothing there: they are the user's own again
        op->replaced += settle(j, &returned);
        if (!returned.isEmpty())
            op->pairs.removeIf([&returned](const auto &p) { return returned.contains(p.second.adjusted(QUrl::StripTrailingSlash).toLocalFile()); });
        if (op->kind == UndoOp::Move && j->error())
            halfMoved(*op);
        if (--op->pending > 0)
            return;
        if (op->kind == UndoOp::Copy)
            forgetOwn(*op);
        push(op);
    });
}

void FileOps::undo()
{
    step(true);
}

void FileOps::redo()
{
    step(false);
}

void FileOps::step(bool undo)
{
    if (m_stepping) {
        m_waiting.append(undo);
        return;
    }
    const auto last = latest();
    if (m_link && (undo ? m_link->peer().undo > (last ? last->seq : 0) : m_link->peer().redo > (m_redo.isEmpty() ? 0 : m_redo.constLast()->undone)))
        m_link->ask(undo);
    else
        stepHere(undo);
}

void FileOps::stepHere(bool undo)
{
    if (undo && !m_running.isEmpty() && latest() == m_running.constLast()) {
        if (!latest()->final)
            m_waitsFor = latest();
        return;
    }
    auto &from = undo ? m_undo : m_redo;
    if (from.isEmpty())
        return;
    if (from.constLast() == m_asking)
        return;   // its alert is open
    const std::shared_ptr<UndoOp> op = from.takeLast();
    m_stepping = true;
    ++m_steps;
    m_stepWhy.clear();
    m_stepStopped = false;
    ++m_busy;   // until all of it is done: Quit doesn't come between two items
    Q_EMIT busyChanged();
    changed();
    undo ? stepUndo(op) : stepRedo(op);
}

void FileOps::stepped(bool complete)
{
    m_stepping = false;
    if (!complete)
        m_waiting.clear();   // the keys pressed meanwhile would only ask and fail again
    --m_busy;
    Q_EMIT busyChanged();
    changed();
    if (!m_waiting.isEmpty())
        QTimer::singleShot(0, this, &FileOps::takeSteps);
}

void FileOps::takeSteps()
{
    while (!m_stepping && !m_waiting.isEmpty())   // (nothing left to undo: the next one)
        step(m_waiting.takeFirst());
}

void FileOps::noteStep(KJob *job)
{
    if (job->error() == KIO::ERR_USER_CANCELED || job->error() == KJob::KilledJobError)
        m_stepStopped = true;
    else if (job->error())
        m_stepWhy = job->errorString();
}

// The end of an Undo or Redo. `rest`: what of it couldn't be done and is on top of its list again (null = nothing). Left there
// for good it would keep everything before it from being undone, so the user is told why and can leave it as it is: that only
// takes it off the list, no file is touched. Someone who pressed Stop knows why, and is asked from the second time on.
void FileOps::unfinished(const std::shared_ptr<UndoOp> &rest, bool undo)
{
    const QString why = std::exchange(m_stepWhy, {});
    m_stepJob = nullptr;
    if (!rest) {
        if (!why.isEmpty())
            Q_EMIT failed(why);
        return;
    }
    if (why.isEmpty() && m_stepStopped && ++rest->stops < 2)
        return;
    const QString what = rest->label.mid(5);   // "Undo Rename"
    const qsizetype n = rest->pairs.size();
    const QUrl &first = undo ? rest->pairs.constFirst().second : rest->pairs.constFirst().first;
    QString info = why.isEmpty() ? QString() : why + (why.endsWith(u'.') ? QStringLiteral("\n\n") : QStringLiteral(".\n\n"));
    info += (n == 1 ? QStringLiteral("\u201c%1\u201d is still where it was. ").arg(first.fileName()) : QStringLiteral("%1 items are still where they were. ").arg(n));
    if (!rest->replaced.isEmpty())
        info += QStringLiteral("What they had replaced is in the Trash. ");
    info += undo ? QStringLiteral("Leave it as it is to undo what you did before it.") : QStringLiteral("Leave it as it is to redo what comes after it.");
    const QVariantList buttons{
        QVariantMap{{QStringLiteral("id"), QStringLiteral("leave")}, {QStringLiteral("text"), QStringLiteral("Leave As Is")}, {QStringLiteral("default"), true}},
        QVariantMap{{QStringLiteral("id"), QStringLiteral("retry")}, {QStringLiteral("text"), QStringLiteral("Try Again")}},
        QVariantMap{{QStringLiteral("id"), QStringLiteral("cancel")}, {QStringLiteral("text"), QStringLiteral("Cancel")}, {QStringLiteral("cancel"), true}}};
    if (!isSignalConnected(QMetaMethod::fromSignal(&FileOps::askUser))) {
        Q_EMIT failed(why.isEmpty() ? info : why);
        return;
    }
    m_asking = rest;
    ask(nullptr, undo ? QStringLiteral("undo") : QStringLiteral("redo"),
        QVariantMap{{QStringLiteral("title"), (undo ? QStringLiteral("Finder couldn\u2019t undo \u201c%1\u201d.") : QStringLiteral("Finder couldn\u2019t redo \u201c%1\u201d.")).arg(what)},
                    {QStringLiteral("info"), info}, {QStringLiteral("icon"), QStringLiteral("finder")}, {QStringLiteral("buttons"), buttons}},
        [this, rest, undo](const QString &choice, bool) {
            m_asking.reset();
            auto &list = undo ? m_undo : m_redo;
            if (choice == u"leave" && list.removeOne(rest))
                changed();
            else if (choice == u"retry" && !list.isEmpty() && list.constLast() == rest)
                step(undo);
        });
}

// Folders that are missing above `path`, made; which ones, the outermost first
static QStringList makeFoldersFor(const QString &path)
{
    QStringList missing;
    for (QString dir = QFileInfo(path).absolutePath(); !present(dir); dir = QFileInfo(dir).absolutePath())
        missing.prepend(dir);
    QStringList made;
    for (const QString &dir : std::as_const(missing)) {
        if (!QDir().mkdir(dir))
            break;
        made.append(dir);
    }
    return made;
}

static void removeEmpty(QStringList &made)   // the innermost first; what somebody put something into stays
{
    for (auto i = made.size() - 1; i >= 0; --i)
        if (QDir().rmdir(made.at(i)))
            made.removeAt(i);
}

// One item after the other, so that each finds the names and folders the ones before it have left
void FileOps::moveNext(const std::shared_ptr<Moves> &m)
{
    if (m->next == m->list.size()) {
        if (!m->gone.isEmpty()) {
            const QString gone = m->gone.size() == 1 ? QStringLiteral("\u201c%1\u201d can\u2019t be found any more.").arg(m->gone.constFirst())
                                                     : QStringLiteral("%1 items can\u2019t be found any more.").arg(m->gone.size());
            m_stepWhy = m->stayed.isEmpty() || m_stepWhy.isEmpty() ? gone : m_stepWhy + u' ' + gone;
        }
        removeEmpty(m->made);
        std::sort(m->stayed.begin(), m->stayed.end());
        m->done(*m);
        return;
    }
    const Moves::Item item = m->list.at(m->next++);
    const auto next = [this, m] { QMetaObject::invokeMethod(this, [this, m] { moveNext(m); }, Qt::QueuedConnection); };
    if (m->stopped) {
        m->stayed.append(item.pair);
        next();
        return;
    }
    if (item.from.isLocalFile() && !present(item.from.toLocalFile())) {
        m->gone.append(item.from.fileName());
        next();
        return;
    }
    const auto go = [this, m, item, next] {
        KIO::CopyJob *job = KIO::moveAs(item.from, item.to, KIO::HideProgressInfo);
        auto where = std::make_shared<QUrl>();   // "Keep Both" gives it another name
        const auto arrived = [where, item](const QUrl &f, const QUrl &t) { if (f == item.from) *where = t; };
        connect(job, &KIO::CopyJob::copyingDone, this, [arrived](KIO::Job *, const QUrl &f, const QUrl &t, const QDateTime &, bool, bool) { arrived(f, t); });
        connect(job, &KIO::CopyJob::copyingLinkDone, this, [arrived](KIO::Job *, const QUrl &f, const QString &, const QUrl &t) { arrived(f, t); });
        m_stepJob = job;
        connect(job, &KJob::result, this, [this, m, item, where, next](KJob *j) {
            noteStep(j);
            m->replaced += settle(j);
            if (!j->error() && (!where->isEmpty() || !item.from.isLocalFile() || !present(item.from.toLocalFile()))) {
                m->landed.insert(item.pair, where->isEmpty() ? item.to : *where);
                // what this one had replaced can be an item that goes back next: two of one name, both moved to one folder
                for (auto r = m->op->replaced.size() - 1; item.from.isLocalFile() && r >= 0; --r)
                    if (m->op->replaced.at(r).first == item.from.toLocalFile() && untrash(m->op->replaced.at(r).second, item.from.toLocalFile())) {
                        m->op->replaced.removeAt(r);
                        break;
                    }
            } else
                m->stayed.append(item.pair);
            m->stopped = j->error() == KIO::ERR_USER_CANCELED;
            next();
        });
        track(job, QStringLiteral("undo"), item.to.toString());
    };
    if (item.from.scheme() != u"trash" || !item.to.isLocalFile()) {
        if (item.to.isLocalFile())
            m->made += makeFoldersFor(item.to.toLocalFile());
        go();
        return;
    }
    // The Trash may have been emptied since, and something else have got that name in it: that one isn't ours
    auto *stat = KIO::stat(item.from, KIO::StatJob::SourceSide, KIO::StatDefaultDetails, KIO::HideProgressInfo);
    connect(stat, &KJob::result, this, [this, m, item, go, next, stat] {
        if (stat->error()) {
            if (stat->error() == KIO::ERR_DOES_NOT_EXIST)
                m->gone.append(item.to.fileName());
            else {
                m->stayed.append(item.pair);
                m_stepWhy = stat->errorString();
            }
            next();
            return;
        }
        const QString was = stat->statResult().stringValue(KIO::UDSEntry::UDS_EXTRA), to = item.to.toLocalFile();
        QStringList made = makeFoldersFor(to);
        if (!was.isEmpty() && !samePlace(was, to)) {
            removeEmpty(made);
            m->gone.append(item.to.fileName());
            next();
            return;
        }
        m->made += made;
        go();
    });
}

// `replaced` comes back where its place is free by now; what still waits for that is returned
QList<QPair<QString, QString>> FileOps::giveBack(const QList<QPair<QString, QString>> &replaced, bool all)
{
    QList<QPair<QString, QString>> free, waits;
    for (const auto &r : replaced)
        (!all && present(r.first) ? waits : free).append(r);
    putBackReplaced(free);
    return waits;
}

void FileOps::stepUndo(const std::shared_ptr<UndoOp> &op)
{
    const int commands = m_commands;
    auto back = newOp(op->kind, op->label, 0);   // for Redo: only what is really undone
    back->again = true;
    // what couldn't be undone: stays the next thing to undo, until the user leaves it as it is
    const auto finish = [this, op, back, commands](const QList<QPair<QUrl, QUrl>> &stayed) {
        for (const QString &path : std::exchange(op->twice, {}))
            if (present(path) && QFile::moveToTrash(path))
                Q_EMIT trashChanged();
        const auto waits = giveBack(op->replaced, stayed.isEmpty());
        removeEmpty(op->made);
        std::shared_ptr<UndoOp> rest;
        if (!stayed.isEmpty() && op->seq > m_wall) {
            rest = std::make_shared<UndoOp>(*op);
            rest->pairs = stayed;
            rest->replaced = waits;
            insert(rest);
        }
        if ((!back->pairs.isEmpty() || back->apply) && commands == m_commands) {
            back->undone = UndoLink::now();
            m_redo.append(back);
        }
        stepped(stayed.isEmpty());
        unfinished(rest, true);
    };
    if (op->apply) {
        op->apply(true);
        back->apply = op->apply;
        finish({});
        return;
    }
    if (op->kind == UndoOp::BatchRename) {
        QHash<QString, QString> renamed;
        for (const auto &[before, after] : std::as_const(op->pairs))
            renamed.insert(before.toLocalFile(), after.toLocalFile());
        QList<QPair<QString, QString>> names;
        for (const auto &p : std::as_const(op->pairs))
            if (present(underNewNames(p.second.toLocalFile(), renamed))) {   // one that is gone doesn't keep the others
                names.append({p.second.toLocalFile(), p.first.toLocalFile()});
                back->pairs.append(p);
            }
        const QString why = renameAll(names, true);
        const auto stayed = why.isEmpty() ? QList<QPair<QUrl, QUrl>>() : std::exchange(back->pairs, {});
        m_stepWhy = why;
        finish(stayed);
        return;
    }
    if (op->kind == UndoOp::Mkdir || op->kind == UndoOp::Copy) {   // macOS moves what the command created to the Trash
        QList<QUrl> created;
        for (const auto &p : std::as_const(op->pairs))
            if (!p.second.isLocalFile() || present(p.second.toLocalFile()))
                created.append(p.second);
        if (created.isEmpty()) {
            finish({});
            return;
        }
        KIO::CopyJob *job = KIO::trash(created, KIO::HideProgressInfo);
        const auto gone = [back, op](const QUrl &from, const QUrl &to) {
            for (const auto &p : std::as_const(op->pairs))
                if (p.second == from) {
                    back->pairs.append(p);
                    back->inTrash.insert(from, to);
                }
        };
        connect(job, &KIO::CopyJob::copyingDone, this, [gone](KIO::Job *, const QUrl &from, const QUrl &to, const QDateTime &, bool, bool) { gone(from, to); });
        connect(job, &KIO::CopyJob::copyingLinkDone, this, [gone](KIO::Job *, const QUrl &from, const QString &, const QUrl &to) { gone(from, to); });
        m_stepJob = job;
        connect(job, &KJob::result, this, [this, op, back, finish](KJob *j) {
            noteStep(j);
            QList<QPair<QUrl, QUrl>> stayed;
            for (const auto &p : std::as_const(op->pairs))
                if (!back->inTrash.contains(p.second) && p.second.isLocalFile() && present(p.second.toLocalFile()))
                    stayed.append(p);
            finish(stayed);
        });
        track(job, QStringLiteral("trash"), created.constFirst().toString());
        return;
    }
    auto moves = std::make_shared<Moves>();
    moves->op = op;
    for (int i = int(op->pairs.size()) - 1; i >= 0; --i)   // the way back: a folder that went last is there first again
        moves->list.append({i, op->pairs.at(i).second, op->pairs.at(i).first});
    moves->done = [op, back, finish](const Moves &m) {
        for (auto it = m.landed.cbegin(); it != m.landed.cend(); ++it)
            back->pairs.append({it.value(), op->pairs.at(it.key()).second});
        back->made = m.made;
        if (!back->pairs.isEmpty())
            for (const QString &dir : std::as_const(op->merged))
                back->made += makeFoldersFor(dir + u'/');
        back->replaced = m.replaced;
        QList<QPair<QUrl, QUrl>> stayed;
        for (int i : m.stayed)
            stayed.append(op->pairs.at(i));
        finish(stayed);
    };
    moveNext(moves);
}

// `op`: (where it is now, where the command had put it), or for copies where each is in the Trash.
void FileOps::stepRedo(const std::shared_ptr<UndoOp> &op)
{
    const int commands = m_commands;
    auto again = newOp(op->kind, op->label, 0);
    again->again = true;
    begin(again);
    const auto finish = [this, op, commands](const QList<QPair<QUrl, QUrl>> &stayed) {
        const auto waits = giveBack(op->replaced, stayed.isEmpty());
        removeEmpty(op->made);
        std::shared_ptr<UndoOp> rest;
        if (!stayed.isEmpty() && commands == m_commands) {
            rest = std::make_shared<UndoOp>(*op);
            rest->pairs = stayed;
            rest->replaced = waits;
            m_redo.append(rest);
        }
        stepped(stayed.isEmpty());
        unfinished(rest, false);
    };
    if (op->apply) {
        op->apply(false);
        again->apply = op->apply;
        push(again);
        finish({});
        return;
    }
    if (op->kind == UndoOp::BatchRename) {
        QList<QPair<QString, QString>> names;
        for (const auto &p : std::as_const(op->pairs))
            if (present(p.first.toLocalFile())) {
                names.append({p.first.toLocalFile(), p.second.toLocalFile()});
                again->pairs.append(p);
            }
        const QString why = renameAll(names);
        const auto stayed = why.isEmpty() ? QList<QPair<QUrl, QUrl>>() : std::exchange(again->pairs, {});
        m_stepWhy = why;
        push(again);
        finish(stayed);
        return;
    }
    if (op->kind == UndoOp::Trash) {
        QList<QUrl> list;
        for (const auto &p : std::as_const(op->pairs))
            if (!p.first.isLocalFile() || present(p.first.toLocalFile()))
                list.append(p.first);
        if (list.isEmpty()) {
            finish({});
            return;
        }
        KIO::CopyJob *job = KIO::trash(list, KIO::HideProgressInfo);
        again->pending = 1;
        m_stepJob = job;
        record(job, again);
        connect(job, &KJob::result, this, [this, op, finish](KJob *j) {
            noteStep(j);
            QList<QPair<QUrl, QUrl>> stayed;
            if (j->error())
                for (const auto &p : std::as_const(op->pairs))
                    if (p.first.isLocalFile() && present(p.first.toLocalFile()))
                        stayed.append(p);
            finish(stayed);
        });
        track(job, QStringLiteral("trash"), list.constFirst().toString());
        return;
    }
    const bool made = op->kind == UndoOp::Copy || op->kind == UndoOp::Mkdir;
    auto moves = std::make_shared<Moves>();
    moves->op = op;
    for (int i = 0; i < op->pairs.size(); ++i)
        moves->list.append({i, made ? op->inTrash.value(op->pairs.at(i).second) : op->pairs.at(i).first, op->pairs.at(i).second});
    moves->done = [this, op, again, finish](const Moves &m) {
        for (auto it = m.landed.cbegin(); it != m.landed.cend(); ++it)
            again->pairs.append({op->pairs.at(it.key()).first, it.value()});
        again->made = m.made;
        again->merged = op->made;
        removeEmpty(op->made);
        again->merged.removeIf([](const QString &dir) { return present(dir); });
        again->replaced = m.replaced;
        push(again);
        QList<QPair<QUrl, QUrl>> stayed;
        for (int i : m.stayed)
            stayed.append(op->pairs.at(i));
        finish(stayed);
    };
    moveNext(moves);
}

// ---------------------------------------------------------------- replace
void FileOps::makeRoom(KJob *job, const QUrl &src, const QUrl &dest, bool merge, std::function<void(bool)> done)
{
    struct Item { QString path; bool folder; };   // relative to both folders; "" = the item itself
    QPointer<KJob> j(job);
    const QString to = QDir::cleanPath(dest.toLocalFile());
    const QUrl from = src.adjusted(QUrl::StripTrailingSlash);
    auto trashAll = [this, j, from, to, done](const QList<Item> &items) {
        QThreadPool::globalInstance()->start([this, j, from, to, done, items] {   // thousands of items in a big merge
            Aside aside;
            QString stuck;
            QStringList leaving;
            for (const Item &it : items)
                if (const QString path = it.path.isEmpty() ? to : to + u'/' + it.path; present(path) && !(it.folder && QFileInfo(path).isDir()))
                    leaving.append(path);
            if (!leaving.isEmpty())
                aside.journals.append(std::make_shared<ReplaceJournal>(leaving));
            const QString source = from.isLocalFile() ? QFileInfo(from.toLocalFile()).canonicalFilePath() : QString();
            for (const Item &it : items) {
                const QString path = it.path.isEmpty() ? to : to + u'/' + it.path;
                if (!present(path))
                    continue;
                // the way to it leads (through a linked folder) back into what is being copied or moved: "the existing item"
                // is the source's own, and a merge of a folder with itself would throw all of it away
                const QString where = QFileInfo(path).canonicalFilePath();
                if (!source.isEmpty() && !QFileInfo(path).isSymLink() && (where == source || where.startsWith(source + u'/'))) {
                    stuck = QFileInfo(path).fileName();
                    break;
                }
                if (it.folder && QFileInfo(path).isDir()) {
                    QUrl u = from;
                    if (!it.path.isEmpty())
                        u.setPath(u.path() + u'/' + it.path);
                    aside.merged.insert(u);
                    continue;
                }
                const QString real = QFileInfo(path).isSymLink() ? path : QFileInfo(path).canonicalFilePath();
                QString inTrash;
                // an item that is, or holds, what is being moved would go to the Trash together with it
                if ((!source.isEmpty() && (source == real || source.startsWith(real + u'/'))) || !QFile::moveToTrash(path, &inTrash)
                    || inTrash.isEmpty()) {
                    stuck = QFileInfo(path).fileName();
                    break;
                }
                aside.replaced.append({path, inTrash});
                if (!aside.journals.isEmpty())
                    aside.journals.constFirst()->moved(path, inTrash);
            }
            QMetaObject::invokeMethod(this, [this, j, done, aside, stuck] {
                Q_EMIT trashChanged();
                if (!j) {   // cancelled meanwhile
                    putBackReplaced(aside.replaced);
                    for (const auto &journal : aside.journals)
                        journal->done();
                    return;
                }
                Aside &a = m_aside[j.data()];
                a.replaced += aside.replaced;
                a.merged += aside.merged;
                a.journals += aside.journals;
                if (!stuck.isEmpty())
                    Q_EMIT failed(QStringLiteral("\u201c%1\u201d couldn\u2019t be replaced. The existing item can\u2019t be moved to the Trash.").arg(stuck));
                done(stuck.isEmpty());
            }, Qt::QueuedConnection);
        });
    };
    if (!merge) {
        trashAll({{QString(), false}});
        return;
    }
    auto items = std::make_shared<QList<Item>>(QList<Item>{{QString(), true}});
    auto *list = KIO::listRecursive(from, KIO::HideProgressInfo, KIO::ListJob::ListFlag::IncludeHidden);
    connect(list, &KIO::ListJob::entries, this, [items](KIO::Job *, const KIO::UDSEntryList &entries) {
        for (const KIO::UDSEntry &e : entries) {
            const QString name = e.stringValue(KIO::UDSEntry::UDS_NAME);
            if (name != u"." && name != u".." && !name.endsWith(u"/.") && !name.endsWith(u"/.."))
                items->append({name, e.isDir() && !e.isLink()});
        }
    });
    connect(list, &KJob::result, this, [this, items, trashAll, done](KJob *l) {
        if (l->error()) {
            Q_EMIT failed(l->errorString());
            done(false);
            return;
        }
        trashAll(*items);
    });
}

bool FileOps::merges(KJob *job, const QUrl &src) const
{
    const auto it = m_aside.constFind(job);
    return it != m_aside.constEnd() && it->merged.contains(src.adjusted(QUrl::StripTrailingSlash));
}

QList<QPair<QString, QString>> FileOps::settle(KJob *job, QStringList *returned)
{
    QList<QPair<QString, QString>> kept, back;
    const Aside aside = m_aside.take(job);
    for (const auto &r : aside.replaced)
        (present(r.first) ? kept : back).append(r);
    putBackReplaced(back);
    if (returned)
        for (const auto &r : std::as_const(back))
            returned->append(r.first);
    for (const auto &journal : aside.journals)
        journal->done();
    return kept;
}

void FileOps::putBackReplaced(const QList<QPair<QString, QString>> &replaced)
{
    if (replaced.isEmpty())
        return;
    QString lost;
    for (auto it = replaced.crbegin(); it != replaced.crend(); ++it) {
        QDir().mkpath(QFileInfo(it->first).absolutePath());   // its folder may be gone by now
        if (!untrash(it->second, it->first))
            lost = QFileInfo(it->first).fileName();
    }
    Q_EMIT trashChanged();
    if (!lost.isEmpty())
        Q_EMIT failed(QStringLiteral("\u201c%1\u201d couldn\u2019t be put back. Another item has its name now, or it is no longer in the Trash.").arg(lost));
}

// ---------------------------------------------------------------- duplicate, put back, paths
QStringList FileOps::duplicate(const QStringList &urls, const QStringList &existingNames)
{
    QStringList out;
    if (urls.isEmpty())
        return out;
    QStringList names = existingNames;
    auto op = newOp(UndoOp::Copy, QStringLiteral("Undo Duplicate"), 0);
    for (const QString &s : urls) {
        const QUrl src(s);
        const QUrl dir = src.adjusted(QUrl::RemoveFilename | QUrl::StripTrailingSlash);
        if (dir.isLocalFile())
            names += QDir(dir.toLocalFile()).entryList(QDir::AllEntries | QDir::Hidden | QDir::NoDotAndDotDot);
        const QString destName = FinderUtil::copyName(src.fileName(), names);
        names.append(destName);
        QUrl dest = dir;
        dest.setPath(dest.path() + u'/' + destName);
        KIO::CopyJob *job = KIO::copyAs(src, dest, KIO::HideProgressInfo);
        ++op->pending;
        record(job, op);
        track(job, QStringLiteral("copy"), dest.toString());
        out.append(dest.toString());
    }
    return out;
}

void FileOps::putBack(const QStringList &trashUrls)
{
    auto op = newOp(UndoOp::Copy, QStringLiteral("Undo Put Back"), 0);   // undone, they go to the Trash again
    for (const QString &s : trashUrls)
        op->pending += QUrl(s).scheme() == u"trash";
    if (!op->pending)
        return;
    begin(op);
    for (const QString &s : trashUrls) {
        const QUrl u(s);
        if (u.scheme() != u"trash")
            continue;
        ++m_busy;
        Q_EMIT busyChanged();
        auto *stat = KIO::stat(u, KIO::StatJob::SourceSide, KIO::StatDefaultDetails, KIO::HideProgressInfo);
        connect(stat, &KJob::result, this, [this, op, stat, u, s] {
            const QString to = stat->error() ? QString() : stat->statResult().stringValue(KIO::UDSEntry::UDS_EXTRA);
            // kio_trash special command 3 = restore to the original location (from its .trashinfo)
            QByteArray packed;
            QDataStream stream(&packed, QIODevice::WriteOnly);
            stream << int(3) << u;
            auto *job = KIO::special(u, packed, KIO::HideProgressInfo);
            connect(job, &KJob::result, this, [this, op, to](KJob *j) {
                if (!j->error() && to.startsWith(u'/') && present(to))
                    op->pairs.append({QUrl(), QUrl::fromLocalFile(to)});
                if (--op->pending == 0)
                    push(op);
            });
            track(job, QStringLiteral("putback"), s);
            --m_busy;
            Q_EMIT busyChanged();
        });
    }
}

void FileOps::copyPaths(const QStringList &urls)
{
    QStringList lines;
    for (const QString &s : urls) {
        const QUrl u(s);
        lines.append(u.isLocalFile() ? u.toLocalFile() : u.toDisplayString());
    }
    if (!lines.isEmpty())
        QGuiApplication::clipboard()->setText(lines.join(u'\n'));
}

bool FileOps::askJarvis(const QStringList &urls)
{
    QStringList paths;
    for (const QString &s : urls) {
        const QUrl u(s);
        if (u.isLocalFile())
            paths.append(u.toLocalFile());
    }
    if (paths.isEmpty())
        return false;
    // a running Jarvis takes them over D-Bus (org.shelf.Jarvis.AttachFiles); otherwise start it with them
    auto msg = QDBusMessage::createMethodCall(QStringLiteral("org.shelf.Jarvis"), QStringLiteral("/Jarvis"),
                                              QStringLiteral("org.shelf.Jarvis"), QStringLiteral("AttachFiles"));
    msg << paths;
    const QDBusMessage reply = QDBusConnection::sessionBus().call(msg, QDBus::Block, 1500);
    if (reply.type() == QDBusMessage::ReplyMessage)
        return true;
    return QProcess::startDetached(QStringLiteral("shelf-jarvis"), QStringList{QStringLiteral("--ask-files")} + paths);
}

void FileOps::setPhone(PhoneState *phone)
{
    m_phone = phone;
    connect(phone, &PhoneState::changed, this, &FileOps::phoneChanged);
    Q_EMIT phoneChanged();
}

QString FileOps::phone() const
{
    return m_phone && m_phone->able(QStringLiteral("files")) ? m_phone->name() : QString();
}

void FileOps::sendToPhone(const QStringList &urls)
{
    QStringList paths;
    for (const QString &s : urls) {
        const QUrl u(s);
        if (!u.isLocalFile())
            continue;
        if (QFileInfo(u.toLocalFile()).isDir()) {
            Q_EMIT failed(QStringLiteral("\u201c%1\u201d is a folder. Compress it first, then send the archive.").arg(displayName(s)));
            return;
        }
        paths.append(u.toLocalFile());
    }
    if (paths.isEmpty() || !m_phone)
        return;
    const QString name = m_phone->name();
    m_phone->call(QStringLiteral("SendFiles"), {paths}, [this, name](const QString &, const QString &why) {
        if (why.isEmpty())
            return;
        Q_EMIT failed(why == u"many" ? QStringLiteral("At most 100 files can be sent at a time.")
                      : why == u"busy" ? QStringLiteral("Other files are still on their way to \u201c%1\u201d. Try again when they are through.").arg(name)
                      : why == u"unreadable" ? QStringLiteral("One of these files can\u2019t be read.")
                      : QStringLiteral("The files couldn\u2019t be sent, because \u201c%1\u201d isn\u2019t connected.").arg(name));
    });
}

// ---------------------------------------------------------------- compress / extract
static QString freeName(const QString &dir, const QString &stem, const QString &ext)
{
    QString name = stem + ext;
    for (int n = 2; QFileInfo::exists(dir + u'/' + name); ++n)
        name = stem + u' ' + QString::number(n) + ext;
    return dir + u'/' + name;
}

static bool addToArchive(KArchive &ar, const QString &path, const QString &name)
{
    const QFileInfo fi(path);
    if (fi.isDir() && !fi.isSymLink())
        return ar.addLocalDirectory(path, name);
    return ar.addLocalFile(path, name);
}

// Archive Utility does the work, with a progress window, passwords and its own alerts. Without it (Finder alone is installed)
// the simple versions below do.
bool FileOps::archiveUtility(const QStringList &args, const QString &what, const QString &undo)
{
    const QString tool = m_archiveTool.isNull() ? QStandardPaths::findExecutable(QStringLiteral("shelf-archive-utility")) : m_archiveTool;
    if (tool.isEmpty())
        return false;
    auto *p = new QProcess;   // no parent: closing Finder doesn't stop it
    p->setProcessChannelMode(QProcess::ForwardedErrorChannel);
    const QPointer<FileOps> self(this);
    auto op = newOp(UndoOp::Copy, undo, 0);
    begin(op);
    connect(p, &QProcess::finished, p, [self, p, what, op] {
        p->deleteLater();
        if (!self)
            return;
        --self->m_busy;
        --self->m_tools;
        Q_EMIT self->busyChanged();
        QString last;
        for (const QByteArray &line : p->readAllStandardOutput().split('\n'))
            if (line.startsWith("made\t")) {
                last = QUrl::fromEncoded(line.mid(5)).toString();
                op->pairs.append({QUrl(), QUrl(last)});
            }
        self->push(op);
        if (last.isEmpty())
            return;   // cancelled, or it has said what was wrong
        Q_EMIT self->finished(what, last);
    });
    connect(p, &QProcess::errorOccurred, p, [self, p, op](QProcess::ProcessError e) {
        if (e != QProcess::FailedToStart)
            return;
        p->deleteLater();
        if (self) {
            --self->m_busy;
            --self->m_tools;
            Q_EMIT self->busyChanged();
            self->end(op, false);
            Q_EMIT self->failed(QStringLiteral("Archive Utility couldn\u2019t be opened."));
        }
    });
    ++m_busy;
    ++m_tools;
    Q_EMIT busyChanged();
    p->start(tool, args);
    return true;
}

QString FileOps::compress(const QStringList &urls, const QString &dir)
{
    QStringList paths;
    for (const QString &s : urls)
        if (QUrl(s).isLocalFile())
            paths.append(QUrl(s).toLocalFile());
    const QString d = QUrl(dir).toLocalFile();
    if (paths.isEmpty() || d.isEmpty())
        return {};
    const QString stem = paths.size() == 1 ? QFileInfo(paths.first()).fileName() : QStringLiteral("Archive");
    const QString target = freeName(d, stem, QStringLiteral(".zip"));
    if (archiveUtility(QStringList{QStringLiteral("--compress"), QStringLiteral("--dir"), d, QStringLiteral("--")} + paths, QStringLiteral("compress"), QStringLiteral("Undo Compress")))
        return QUrl::fromLocalFile(target).toString();
    const QString part = target + QStringLiteral(".part");
    auto op = newOp(UndoOp::Copy, QStringLiteral("Undo Compress"), 0);
    begin(op);
    ++m_busy;
    Q_EMIT busyChanged();
    QThreadPool::globalInstance()->start([this, paths, target, part, op] {
        bool ok;
        {
            KZip zip(part);
            ok = zip.open(QIODevice::WriteOnly);
            QStringList names;
            for (const QString &p : paths) {   // items from different folders can have the same name
                QString name = QFileInfo(p).fileName();
                if (names.contains(name))
                    name = FinderUtil::keepBothName(name, names);
                names.append(name);
                ok = ok && addToArchive(zip, p, name);
            }
            ok = zip.close() && ok;
        }
        ok = ok && QFile::rename(part, target);
        if (!ok)
            QFile::remove(part);
        QMetaObject::invokeMethod(this, [this, ok, target, op] {
            --m_busy;
            Q_EMIT busyChanged();
            const QString url = QUrl::fromLocalFile(target).toString();
            if (!ok) {
                end(op, false);
                Q_EMIT failed(QStringLiteral("The archive \u201c%1\u201d couldn\u2019t be created.").arg(QFileInfo(target).fileName()));
                return;
            }
            op->pairs.append({QUrl(), QUrl(url)});
            push(op);
            Q_EMIT finished(QStringLiteral("compress"), url);
        }, Qt::QueuedConnection);
    });
    return QUrl::fromLocalFile(target).toString();
}

static const QStringList &archiveMimes()
{
    static const QStringList simple{QStringLiteral("application/zip"), QStringLiteral("application/x-tar"),
                                    QStringLiteral("application/x-compressed-tar"), QStringLiteral("application/x-bzip-compressed-tar"),
                                    QStringLiteral("application/x-xz-compressed-tar"), QStringLiteral("application/x-zstd-compressed-tar"),
                                    QStringLiteral("application/x-7z-compressed")};
    // Archive Utility knows more (its desktop file's MimeType)
    static const QStringList m = QStandardPaths::findExecutable(QStringLiteral("shelf-archive-utility")).isEmpty() ? simple : simple + QStringList{
        QStringLiteral("application/x-bzip2-compressed-tar"), QStringLiteral("application/x-lz4-compressed-tar"), QStringLiteral("application/x-lzma-compressed-tar"),
        QStringLiteral("application/vnd.rar"), QStringLiteral("application/x-rar"), QStringLiteral("application/x-cpio"), QStringLiteral("application/x-xar"),
        QStringLiteral("application/vnd.ms-cab-compressed"), QStringLiteral("application/x-lha"), QStringLiteral("application/gzip"), QStringLiteral("application/x-bzip"),
        QStringLiteral("application/x-bzip2"), QStringLiteral("application/x-xz"), QStringLiteral("application/zstd"), QStringLiteral("application/x-lz4"), QStringLiteral("application/x-lzma")};
    return m;
}

bool FileOps::isArchive(const QString &mime) const
{
    return archiveMimes().contains(mime);
}

QString FileOps::archiveStem(const QString &fileName)
{
    static const QStringList exts{QStringLiteral(".tar.gz"), QStringLiteral(".tar.bz2"), QStringLiteral(".tar.xz"),
                                  QStringLiteral(".tar.zst"), QStringLiteral(".tgz"), QStringLiteral(".tar"),
                                  QStringLiteral(".zip"), QStringLiteral(".7z")};
    for (const QString &e : exts)
        if (fileName.endsWith(e, Qt::CaseInsensitive) && fileName.size() > e.size())
            return fileName.left(fileName.size() - e.size());
    return fileName;
}

QString FileOps::extract(const QString &url)
{
    const QUrl u(url);
    if (!u.isLocalFile())
        return {};
    const QString path = u.toLocalFile();
    const QFileInfo fi(path);
    const QString target = freeName(fi.absolutePath(), archiveStem(fi.fileName()), QString());
    if (archiveUtility({QStringLiteral("--"), path}, QStringLiteral("extract"), QStringLiteral("Undo Expand")))
        return QUrl::fromLocalFile(target).toString();
    auto op = newOp(UndoOp::Copy, QStringLiteral("Undo Expand"), 0);
    begin(op);
    ++m_busy;
    Q_EMIT busyChanged();
    QThreadPool::globalInstance()->start([this, path, target, op] {
        std::unique_ptr<KArchive> ar;
        if (path.endsWith(QStringLiteral(".zip"), Qt::CaseInsensitive))
            ar = std::make_unique<KZip>(path);
        else if (path.endsWith(QStringLiteral(".7z"), Qt::CaseInsensitive))
            ar = std::make_unique<K7Zip>(path);
        else
            ar = std::make_unique<KTar>(path);   // KTar detects gz/bz2/xz/zstd from the file
        bool ok = ar->open(QIODevice::ReadOnly) && QDir().mkpath(target) && ar->directory()->copyTo(target, true);
        if (ar->isOpen())
            ar->close();
        // an archive of one folder expands to that folder (Archive Utility), not a folder inside a folder
        const QStringList top = QDir(target).entryList(QDir::AllEntries | QDir::Hidden | QDir::NoDotAndDotDot);
        if (ok && top.size() == 1 && QFileInfo(target + u'/' + top.first()).isDir()) {
            const QString tmp = target + QStringLiteral(".expanding");
            ok = QFile::rename(target + u'/' + top.first(), tmp) && QDir().rmdir(target) && QFile::rename(tmp, target);
        }
        QMetaObject::invokeMethod(this, [this, ok, target, op] {
            --m_busy;
            Q_EMIT busyChanged();
            const QString url = QUrl::fromLocalFile(target).toString();
            if (!ok) {
                if (present(target))
                    op->pairs.append({QUrl(), QUrl(url)});   // what did come out of it is there
                push(op);
                Q_EMIT failed(QStringLiteral("Unable to expand \u201c%1\u201d.").arg(QFileInfo(target).fileName()));
                return;
            }
            op->pairs.append({QUrl(), QUrl(url)});
            push(op);
            Q_EMIT finished(QStringLiteral("extract"), url);
        }, Qt::QueuedConnection);
    });
    return QUrl::fromLocalFile(target).toString();
}

// ---------------------------------------------------------------- open with
QVariantList FileOps::openWithApps(const QString &mime) const
{
    QVariantList out;
    if (mime.isEmpty())
        return out;
    const KService::List apps = KApplicationTrader::queryByMimeType(mime);
    QStringList seen;
    for (const KService::Ptr &s : apps) {
        const QString id = s->desktopEntryName();
        if (seen.contains(id) || s->noDisplay())
            continue;
        seen.append(id);
        out.append(QVariantMap{{QStringLiteral("id"), s->storageId()}, {QStringLiteral("name"), s->name()},
                               {QStringLiteral("icon"), ShelfKit::Icons::forApp(id, s->icon())}, {QStringLiteral("isDefault"), out.isEmpty()}});
    }
    return out;
}

void FileOps::openWith(const QStringList &urls, const QString &appId)
{
    KService::Ptr s = KService::serviceByStorageId(appId);
    if (!s) {
        Q_EMIT failed(QStringLiteral("The application can\u2019t be found."));
        return;
    }
    QList<QUrl> list;
    for (const QString &u : urls)
        list.append(QUrl(u));
    auto *job = new KIO::ApplicationLauncherJob(s);
    job->setUrls(list);
    for (const QUrl &u : std::as_const(list))
        noteRecent(u, s->desktopEntryName());
    track(job, QStringLiteral("open"), urls.value(0));
    job->start();
}

QVariantMap FileOps::info(const QString &url) const
{
    const QUrl u(url);
    QVariantMap m;
    if (FolderModel::isVirtualApps(u)) {
        const QVariantMap a = FolderModel::apps()->get(u.path().section(u'/', -1));
        m.insert(QStringLiteral("name"), a.value(QStringLiteral("name")));
        m.insert(QStringLiteral("kind"), QStringLiteral("Application"));
        m.insert(QStringLiteral("appIcon"), a.value(QStringLiteral("icon")));
        m.insert(QStringLiteral("where"), QStringLiteral("Applications"));
        m.insert(QStringLiteral("sizeText"), QStringLiteral("--"));
        return m;
    }
    KFileItem it(u);   // stats local files
    if (u.isLocalFile())
        it.setDelayedMimeTypes(false);
    const QFileInfo fi(u.toLocalFile());
    m.insert(QStringLiteral("name"), it.text());
    m.insert(QStringLiteral("isDir"), it.isDir());
    m.insert(QStringLiteral("kind"), it.isDir() ? QStringLiteral("Folder") : it.mimeComment());
    m.insert(QStringLiteral("mime"), it.mimetype());
    m.insert(QStringLiteral("iconName"), it.iconName());
    m.insert(QStringLiteral("isLink"), it.isLink());
    if (u.isLocalFile() && !it.isDir() && it.text().endsWith(u".desktop"))
        m.insert(QStringLiteral("appIcon"), ShelfKit::Icons::forDesktopFile(u.toLocalFile()));
    m.insert(QStringLiteral("bytes"), qint64(it.size()));
    m.insert(QStringLiteral("sizeText"), it.isDir() ? QString()
             : QStringLiteral("%1 bytes (%2 on disk)").arg(QLocale(QLocale::English).toString(qint64(it.size())), FinderUtil::formatSize(qint64(it.size()))));
    m.insert(QStringLiteral("shortSize"), it.isDir() ? QStringLiteral("--") : FinderUtil::formatSize(qint64(it.size())));
    // "Where": the parent path as Finder prints it, with " ▸ " between components
    QStringList where;
    for (const QUrl &p : FinderUtil::pathChain(u.adjusted(QUrl::RemoveFilename | QUrl::StripTrailingSlash)))
        where.append(p.path() == u"/" ? QStringLiteral("Computer") : p.fileName());
    m.insert(QStringLiteral("where"), u.isLocalFile() ? where.join(QStringLiteral(" \u25B8 ")) : u.adjusted(QUrl::RemoveFilename).toDisplayString());
    m.insert(QStringLiteral("created"), FinderUtil::formatLongDate(it.time(KFileItem::CreationTime).isValid() ? it.time(KFileItem::CreationTime) : fi.birthTime()));
    m.insert(QStringLiteral("modified"), FinderUtil::formatLongDate(it.time(KFileItem::ModificationTime)));
    m.insert(QStringLiteral("locked"), u.isLocalFile() && !fi.isWritable());
    m.insert(QStringLiteral("thumbable"), it.mimetype().startsWith(u"image/") || it.mimetype() == u"application/pdf");
    m.insert(QStringLiteral("url"), url);
    m.insert(QStringLiteral("permissions"), it.permissionsString());
    m.insert(QStringLiteral("owner"), it.user());
    m.insert(QStringLiteral("writable"), u.isLocalFile() && QFileInfo(fi.absolutePath()).isWritable());
    m.insert(QStringLiteral("lastOpened"), fi.exists() ? FinderUtil::formatLongDate(fi.lastRead()) : QString());
    if (!it.isDir()) {
        const KService::Ptr app = KApplicationTrader::preferredService(it.mimetype());
        m.insert(QStringLiteral("defaultApp"), app ? app->name() : QString());
    }
    return m;
}

void FileOps::folderSize(const QString &url)
{
    auto *job = KIO::directorySize(QUrl(url));
    connect(job, &KJob::result, this, [this, job, url] {
        if (!job->error())
            Q_EMIT folderSizeReady(url, qint64(job->totalSize()), qint64(job->totalFiles()));
    });
}

QString FileOps::availableText(const QString &url) const
{
    const QUrl u(url);
    if (!u.isLocalFile())
        return {};
    const QStorageInfo s(u.toLocalFile());
    if (!s.isValid())
        return {};
    return FinderUtil::formatSize(s.bytesAvailable()) + QStringLiteral(" available");
}

bool FileOps::exists(const QString &url) const
{
    const QUrl u(url);
    return u.isLocalFile() ? QFileInfo::exists(u.toLocalFile()) : true;
}

QString FileOps::displayName(const QString &url) const
{
    return FinderUtil::displayName(QUrl(url), QDir::homePath());
}

QVariantList FileOps::pathChain(const QString &url) const
{
    QVariantList out;
    const QString home = QDir::cleanPath(QDir::homePath());
    for (const QUrl &u : FinderUtil::pathChain(QUrl(url))) {
        const bool isHome = u.isLocalFile() && QDir::cleanPath(u.toLocalFile()) == home;
        out.append(QVariantMap{{QStringLiteral("url"), u.toString()},
                               {QStringLiteral("name"), FinderUtil::displayName(u, home)},
                               {QStringLiteral("isHome"), isHome},
                               {QStringLiteral("path"), u.isLocalFile() ? u.toLocalFile() : QString()}});
    }
    return out;
}

QStringList FileOps::completions(const QString &text, const QString &cwd, int limit) const
{
    QStringList out;
    QString t = text.trimmed();
    if (t.isEmpty() || t.contains(QStringLiteral(":/")))
        return out;
    const QString home = QDir::homePath();
    // the folder part as typed ("~/Doc" -> ~/ , "Doc" -> cwd) and the prefix to match
    const qsizetype slash = t.lastIndexOf(u'/');
    const QString dirPart = slash >= 0 ? t.left(slash + 1) : QString();
    const QString prefix = slash >= 0 ? t.mid(slash + 1) : t;
    const QUrl dirUrl = FinderUtil::resolveGoTo(dirPart.isEmpty() ? QStringLiteral(".") : dirPart, QUrl(cwd), home);
    QDir dir(dirUrl.toLocalFile());
    if (!dir.exists())
        return out;
    const auto entries = dir.entryInfoList(QDir::AllEntries | QDir::NoDotAndDotDot, QDir::Name | QDir::IgnoreCase | QDir::DirsFirst);
    for (const QFileInfo &fi : entries) {
        if (fi.fileName().startsWith(prefix, Qt::CaseInsensitive)) {
            QString p = fi.absoluteFilePath();
            if (p.startsWith(home + u'/'))
                p = u'~' + p.mid(home.size());
            out.append(p + (fi.isDir() ? QStringLiteral("/") : QString()));
            if (out.size() >= limit)
                break;
        }
    }
    return out;
}

QString FileOps::resolve(const QString &text, const QString &cwd) const
{
    const QUrl u = FinderUtil::resolveGoTo(text, QUrl(cwd), QDir::homePath());
    if (!u.isValid() || (u.isLocalFile() && !QFileInfo::exists(u.toLocalFile())))
        return {};
    return u.toString();
}

QString FileOps::parentUrl(const QString &url) const
{
    const QUrl u(url);
    if (u.isLocalFile() && QDir::cleanPath(u.toLocalFile()) == u"/")
        return {};
    const QUrl p = u.adjusted(QUrl::StripTrailingSlash).adjusted(QUrl::RemoveFilename | QUrl::StripTrailingSlash);
    if (p.path().isEmpty() && u.isLocalFile())
        return QStringLiteral("file:///");
    if (p == u.adjusted(QUrl::StripTrailingSlash) || (!u.isLocalFile() && u.path().count(u'/') <= 1))
        return {};
    return p.path().isEmpty() ? p.toString() + u'/' : p.toString();
}

void FileOps::quickLook(const QStringList &urls, int index)
{
    if (urls.isEmpty())
        return;
    auto msg = QDBusMessage::createMethodCall(QStringLiteral("org.shelf.QuickLook1"), QStringLiteral("/QuickLook"),
                                              QStringLiteral("org.shelf.QuickLook1"), QStringLiteral("Toggle"));
    msg << urls << std::clamp(index, 0, int(urls.size()) - 1);
    QDBusConnection::sessionBus().asyncCall(msg);
}

void FileOps::hideQuickLook()
{
    auto msg = QDBusMessage::createMethodCall(QStringLiteral("org.shelf.QuickLook1"), QStringLiteral("/QuickLook"),
                                              QStringLiteral("org.shelf.QuickLook1"), QStringLiteral("Hide"));
    msg.setAutoStartService(false);
    QDBusConnection::sessionBus().asyncCall(msg);
}

QString FileOps::serverUrl(const QString &text) const
{
    return FinderUtil::serverUrl(text).toString();
}

void FileOps::quickLookFrom(const QRectF &icon)
{
    auto msg = QDBusMessage::createMethodCall(QStringLiteral("org.kde.KWin"), QStringLiteral("/ShelfGlass"),
                                              QStringLiteral("org.shelf.Glass"), QStringLiteral("SetZoomSource"));
    msg << QStringLiteral("org.shelf.quicklook") << int(QCoreApplication::applicationPid()) << icon.x() << icon.y()
        << icon.width() << icon.height();
    msg.setAutoStartService(false);
    QDBusConnection::sessionBus().call(msg, QDBus::NoBlock);
}

static const char kTagsAttr[] = "user.xdg.tags";
static const char kCommentAttr[] = "user.xdg.comment";

bool FileOps::setLocked(const QString &url, bool locked)
{
    const QUrl u(url);
    if (!u.isLocalFile())
        return false;
    QFile f(u.toLocalFile());
    QFileDevice::Permissions p = f.permissions();
    const auto writeBits = QFileDevice::WriteOwner | QFileDevice::WriteUser | QFileDevice::WriteGroup | QFileDevice::WriteOther;
    if (locked)
        p &= ~writeBits;
    else
        p |= QFileDevice::WriteOwner | QFileDevice::WriteUser;
    if (!f.setPermissions(p)) {
        Q_EMIT failed(QStringLiteral("\u201c%1\u201d couldn\u2019t be %2.").arg(u.fileName(), locked ? QStringLiteral("locked") : QStringLiteral("unlocked")));
        return false;
    }
    return true;
}

QString FileOps::comment(const QString &url) const
{
    const QUrl u(url);
    if (!u.isLocalFile())
        return {};
    const QByteArray path = QFile::encodeName(u.toLocalFile());
    char buf[4096];
    const ssize_t n = getxattr(path.constData(), kCommentAttr, buf, sizeof buf);
    return n > 0 ? QString::fromUtf8(buf, n) : QString();
}

void FileOps::setComment(const QString &url, const QString &text)
{
    const QUrl u(url);
    if (!u.isLocalFile() || text == comment(url))
        return;
    const QByteArray path = QFile::encodeName(u.toLocalFile());
    if (text.isEmpty()) {
        removexattr(path.constData(), kCommentAttr);
        return;
    }
    const QByteArray v = text.toUtf8();
    if (setxattr(path.constData(), kCommentAttr, v.constData(), size_t(v.size()), 0) != 0)
        Q_EMIT failed(QStringLiteral("The comment for \u201c%1\u201d couldn\u2019t be saved.").arg(u.fileName()));
}

QStringList FileOps::tags(const QString &url) const
{
    const QUrl u(url);
    if (!u.isLocalFile())
        return {};
    return FinderUtil::readTags(u.toLocalFile());
}

void FileOps::setTag(const QStringList &urls, const QString &tag, bool on)
{
    struct Tagged { QString path; QStringList before, after; };
    QList<Tagged> done;
    const auto write = [this](const QString &file, const QStringList &t) {
        const QByteArray path = QFile::encodeName(file), v = t.join(u',').toUtf8();
        const bool ok = t.isEmpty() ? removexattr(path.constData(), kTagsAttr) == 0 || errno == ENODATA
                                    : setxattr(path.constData(), kTagsAttr, v.constData(), size_t(v.size()), 0) == 0;
        if (!ok)
            Q_EMIT failed(QStringLiteral("Couldn't tag \u201c%1\u201d.").arg(QFileInfo(file).fileName()));
        return ok;
    };
    for (const QString &url : urls) {
        const QUrl u(url);
        if (!u.isLocalFile())
            continue;
        const QStringList before = tags(url);
        QStringList t = before;
        t.removeAll(tag);
        if (on)
            t.append(tag);
        if (write(u.toLocalFile(), t) && t != before)
            done.append({u.toLocalFile(), before, t});
    }
    if (!done.isEmpty()) {
        auto op = newOp(UndoOp::Rename, on ? QStringLiteral("Undo Add Tag") : QStringLiteral("Undo Remove Tag"), 0);
        op->apply = [this, done, write](bool undo) {
            for (const Tagged &t : done)
                if (present(t.path))
                    write(t.path, undo ? t.before : t.after);
            Q_EMIT tagsChanged();
        };
        push(op);
    }
    Q_EMIT tagsChanged();
}
