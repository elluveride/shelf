#include "fileops.h"
#include "apps.h"
#include "finderutil.h"
#include "foldermodel.h"

#include <KFileItem>
#include <KIO/CopyJob>
#include <KIO/DirectorySizeJob>
#include <KIO/EmptyTrashJob>
#include <KIO/MkdirJob>
#include <KIO/OpenUrlJob>
#include <QClipboard>
#include <QDBusConnection>
#include <QDBusMessage>
#include <QDBusPendingCall>
#include <QDir>
#include <QFile>
#include <QFileInfo>
#include <QFileSystemWatcher>
#include <QGuiApplication>
#include <QLocale>
#include <QMimeData>
#include <QStandardPaths>
#include <QStorageInfo>
#include <algorithm>
#include <sys/xattr.h>

static QString trashFilesDir()
{
    return QStandardPaths::writableLocation(QStandardPaths::GenericDataLocation) + QStringLiteral("/Trash/files");
}

FileOps::FileOps(QObject *parent)
    : QObject(parent)
{
    auto *w = new QFileSystemWatcher(this);
    const QString base = QFileInfo(trashFilesDir()).absolutePath();
    QDir().mkpath(trashFilesDir());
    w->addPath(trashFilesDir());
    w->addPath(base);
    connect(w, &QFileSystemWatcher::directoryChanged, this, &FileOps::trashChanged);
    if (auto *cb = QGuiApplication::clipboard())
        connect(cb, &QClipboard::dataChanged, this, &FileOps::clipboardChanged);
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

void FileOps::track(KJob *job, const QString &what, const QString &url)
{
    ++m_busy;
    Q_EMIT busyChanged();
    connect(job, &KJob::result, this, [this, what, url](KJob *j) {
        --m_busy;
        Q_EMIT busyChanged();
        if (j->error()) {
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
    track(job, QStringLiteral("open"), url);
    job->start();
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
    track(job, QStringLiteral("rename"), dest.toString());
    return dest.toString();
}

void FileOps::trash(const QStringList &urls)
{
    QList<QUrl> list;
    for (const QString &s : urls)
        list.append(QUrl(s));
    if (list.isEmpty())
        return;
    auto *job = KIO::trash(list, KIO::HideProgressInfo);
    track(job, QStringLiteral("trash"), urls.constFirst());
}

void FileOps::emptyTrash()
{
    auto *job = KIO::emptyTrash();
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
    track(job, QStringLiteral("mkdir"), target.toString());
    return target.toString();
}

void FileOps::copy(const QStringList &urls)
{
    auto *m = new QMimeData;
    QList<QUrl> list;
    for (const QString &s : urls)
        list.append(QUrl(s));
    m->setUrls(list);
    QGuiApplication::clipboard()->setMimeData(m);
}

void FileOps::paste(const QString &dir, const QStringList &existingNames, bool move)
{
    const QMimeData *m = QGuiApplication::clipboard()->mimeData();
    if (!m || !m->hasUrls())
        return;
    const QUrl d = QUrl(dir).adjusted(QUrl::StripTrailingSlash);
    QStringList names = existingNames;
    for (const QUrl &src : m->urls()) {
        const QString name = src.fileName();
        const bool sameDir = src.adjusted(QUrl::RemoveFilename | QUrl::StripTrailingSlash) == d;
        if (move && sameDir)
            continue;
        QString destName = name;
        if (names.contains(destName))
            destName = FinderUtil::copyName(name, names);
        names.append(destName);
        QUrl dest = d;
        dest.setPath(dest.path() + u'/' + destName);
        KJob *job = move ? static_cast<KJob *>(KIO::moveAs(src, dest, KIO::HideProgressInfo))
                         : static_cast<KJob *>(KIO::copyAs(src, dest, KIO::HideProgressInfo));
        track(job, move ? QStringLiteral("move") : QStringLiteral("copy"), dest.toString());
    }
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
    if (!moves.isEmpty())
        track(KIO::move(moves, d, KIO::HideProgressInfo), QStringLiteral("move"), dir);
    if (!copies.isEmpty())
        track(KIO::copy(copies, d, KIO::HideProgressInfo), QStringLiteral("copy"), dir);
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

static const char kTagsAttr[] = "user.xdg.tags";

QStringList FileOps::tags(const QString &url) const
{
    const QUrl u(url);
    if (!u.isLocalFile())
        return {};
    const QByteArray path = QFile::encodeName(u.toLocalFile());
    char buf[4096];
    const ssize_t n = getxattr(path.constData(), kTagsAttr, buf, sizeof buf);
    if (n <= 0)
        return {};
    return QString::fromUtf8(buf, n).split(u',', Qt::SkipEmptyParts);
}

void FileOps::setTag(const QStringList &urls, const QString &tag, bool on)
{
    for (const QString &url : urls) {
        const QUrl u(url);
        if (!u.isLocalFile())
            continue;
        QStringList t = tags(url);
        t.removeAll(tag);
        if (on)
            t.append(tag);
        const QByteArray path = QFile::encodeName(u.toLocalFile());
        if (t.isEmpty()) {
            removexattr(path.constData(), kTagsAttr);
        } else {
            const QByteArray v = t.join(u',').toUtf8();
            if (setxattr(path.constData(), kTagsAttr, v.constData(), size_t(v.size()), 0) != 0)
                Q_EMIT failed(QStringLiteral("Couldn't tag \u201c%1\u201d.").arg(u.fileName()));
        }
    }
    Q_EMIT tagsChanged();
}
