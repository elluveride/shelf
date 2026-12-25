#include "safesave.h"

#include <QCoreApplication>
#include <QDir>
#include <QFile>
#include <QFileInfo>
#include <QUuid>

#include <cerrno>
#include <climits>
#include <cstdio>
#include <cstdlib>
#include <fcntl.h>
#include <sys/stat.h>
#include <sys/xattr.h>
#include <unistd.h>

using namespace Qt::StringLiterals;

namespace SafeSave
{
namespace
{

Stamp fromStat(const struct stat &st)
{
    return {true, quint64(st.st_dev), quint64(st.st_ino), qint64(st.st_size),
            qint64(st.st_mtim.tv_sec) * 1000000000 + st.st_mtim.tv_nsec};
}

Outcome failure(int error, const QString &path)
{
    Outcome o;
    o.error = error;
    o.reason = reasonFor(error, path);
    return o;
}

Outcome conflict()
{
    Outcome o;
    o.result = Result::Conflict;
    o.reason = QCoreApplication::translate("SafeSave", "The file has been changed by another application.");
    return o;
}

// Extended attributes, ACLs included. false: something the file had can't be reproduced on the new one.
bool copyAttributes(const QByteArray &from, int to)
{
    const ssize_t size = ::listxattr(from.constData(), nullptr, 0);
    if (size <= 0) return size == 0 || errno == ENOTSUP;
    QByteArray names(size, '\0');
    const ssize_t got = ::listxattr(from.constData(), names.data(), size_t(names.size()));
    if (got < 0) return false;
    names.truncate(got);
    for (const QByteArray &name : names.split('\0')) {
        if (name.isEmpty()) continue;
        const ssize_t n = ::getxattr(from.constData(), name.constData(), nullptr, 0);
        if (n < 0) return false;
        QByteArray value(n, '\0');
        const ssize_t read = ::getxattr(from.constData(), name.constData(), value.data(), size_t(value.size()));
        if (read < 0) return false;
        if (::fsetxattr(to, name.constData(), value.constData(), size_t(read), 0) != 0
            && !name.startsWith("security.") && !name.startsWith("trusted."))
            return false;
    }
    return true;
}

void syncFolder(const QString &dir)
{
    const int fd = ::open(QFile::encodeName(dir).constData(), O_RDONLY | O_DIRECTORY | O_CLOEXEC);
    if (fd < 0) return;
    ::fsync(fd);
    ::close(fd);
}

// Writes with `produce` and makes sure it is on disk. 0 = good, else errno.
int fill(QFile &file, const Producer &produce)
{
    errno = 0;
    const bool ok = produce(file) && file.flush();
    if (!ok || file.error() != QFileDevice::NoError) return errno ? errno : EIO;
    if (::fsync(file.handle()) != 0) return errno;
    return 0;
}

// The contents of `from` over the existing file `to`, keeping its inode. 0 = good, else errno.
int overwrite(const QString &from, int to)
{
    QFile in(from);
    if (!in.open(QIODevice::ReadOnly)) return EIO;
    if (::lseek(to, 0, SEEK_SET) < 0) return errno;
    qint64 total = 0;
    QByteArray buffer(1 << 20, Qt::Uninitialized);
    while (true) {
        const qint64 n = in.read(buffer.data(), buffer.size());
        if (n < 0) return EIO;
        if (n == 0) break;
        for (qint64 done = 0; done < n;) {
            const ssize_t w = ::write(to, buffer.constData() + done, size_t(n - done));
            if (w < 0 && errno == EINTR) continue;
            if (w <= 0) return w < 0 ? errno : EIO;
            done += w;
        }
        total += n;
    }
    if (::ftruncate(to, total) != 0) return errno;
    return ::fsync(to) == 0 ? 0 : errno;
}

Outcome writeInPlace(const QString &path, const Producer &produce, const Stamp &expected, const QString &backupDir)
{
    QDir().mkpath(backupDir);
    QFile::setPermissions(backupDir, QFile::ReadOwner | QFile::WriteOwner | QFile::ExeOwner);
    const QString id = backupDir + u'/' + QUuid::createUuid().toString(QUuid::WithoutBraces);
    QString name = QFileInfo(path).fileName();   // with the id in front it must still be a name the disk takes
    while (QFile::encodeName(name).size() > 200) name.remove(0, name.at(0).isHighSurrogate() ? 2 : 1);
    const QString next = id + u".new"_s, old = id + u'-' + name;
    const auto keepPrivate = QFile::ReadOwner | QFile::WriteOwner;
    {
        QFile f(next);
        if (!f.open(QIODevice::WriteOnly | QIODevice::NewOnly, keepPrivate)) return failure(errno ? errno : EIO, backupDir);
        if (const int e = fill(f, produce)) {
            f.remove();
            return failure(e, path);
        }
    }
    const int fd = ::open(QFile::encodeName(path).constData(), O_RDWR | O_CLOEXEC | O_NOFOLLOW);
    if (fd < 0) {
        const int e = errno;
        QFile::remove(next);
        return failure(e, path);
    }
    Outcome out;
    int error = 0;
    {
        QFile in, copy(old);
        const bool ok = in.open(::dup(fd), QIODevice::ReadOnly, QFileDevice::AutoCloseHandle)
            && copy.open(QIODevice::WriteOnly | QIODevice::NewOnly, keepPrivate);
        error = !ok ? EIO : fill(copy, [&in](QIODevice &d) {
            while (!in.atEnd()) {
                const QByteArray part = in.read(1 << 20);
                if (part.isEmpty() || d.write(part) != part.size()) return false;
            }
            return true;
        });
    }
    struct stat st;
    if (error) {
        out = failure(error, path);
        QFile::remove(old);
    } else if (::fstat(fd, &st) != 0 || fromStat(st) != expected) {
        out = conflict();
        QFile::remove(old);
    } else if ((error = overwrite(next, fd)) != 0) {
        out = failure(error, path);
        // half written: put the old contents back. They need no more room than they had.
        if (overwrite(old, fd) == 0) QFile::remove(old);
        else out.backup = old;
    } else {
        out.result = Result::Ok;
        if (::fstat(fd, &st) == 0) out.stamp = fromStat(st);
        QFile::remove(old);
    }
    ::close(fd);
    QFile::remove(next);
    return out;
}

} // namespace

Stamp stamp(const QString &path)
{
    struct stat st;
    return ::stat(QFile::encodeName(path).constData(), &st) == 0 ? fromStat(st) : Stamp{};
}

QString resolve(const QString &path)
{
    QByteArray p = QFile::encodeName(QFileInfo(path).absoluteFilePath());
    for (int i = 0; i < 40; ++i) {
        // the folder first: a link's "../x" counts from where the link really is, not from the linked folder it was reached through
        const qsizetype slash = p.lastIndexOf('/');
        char *folder = ::realpath(slash > 0 ? p.left(slash).constData() : "/", nullptr);
        if (!folder) break;
        const QByteArray dir = qstrcmp(folder, "/") ? QByteArray(folder) + '/' : QByteArray("/"), name = p.mid(slash + 1);
        ::free(folder);
        if (name.isEmpty() || name == "." || name == "..") {   // a link to a folder
            char *whole = ::realpath(p.constData(), nullptr);
            const QByteArray w = whole ? QByteArray(whole) : p;
            ::free(whole);
            return QFile::decodeName(w);
        }
        p = dir + name;
        QByteArray target(PATH_MAX, Qt::Uninitialized);
        const ssize_t n = ::readlink(p.constData(), target.data(), size_t(target.size()));
        if (n <= 0) break;                                     // not a link
        target.truncate(n);
        p = target.startsWith('/') ? target : dir + target;
    }
    return QFile::decodeName(p);
}

bool writable(const QString &path)
{
    return ::access(QFile::encodeName(path).constData(), W_OK) == 0;
}

QString reasonFor(int error, const QString &path)
{
    const QString folder = QFileInfo(path).absoluteDir().dirName();
    auto tr = [](const char *s) { return QCoreApplication::translate("SafeSave", s); };
    switch (error) {
    case EACCES:
    case EPERM: return tr("You don\u2019t have permission to change it.");
    case EROFS: return tr("The disk it\u2019s on is read-only.");
    case ENOSPC:
    case EDQUOT: return tr("There isn\u2019t enough free space on the disk.");
    case EFBIG: return tr("It\u2019s larger than this disk allows.");
    case ENOENT:
    case ENOTDIR: return tr("The folder \u201c%1\u201d no longer exists.").arg(folder);
    case EISDIR: return tr("A folder with this name already exists.");
    case ENAMETOOLONG: return tr("The name is too long.");
    case EINVAL: return tr("It isn\u2019t a regular file.");
    default: return tr("The disk reported an error (%1).").arg(QString::fromLocal8Bit(strerror(error ? error : EIO)));
    }
}

Outcome write(const QString &path, const Producer &produce, const Stamp &expected, const QString &backupDir)
{
    const QString real = resolve(path);
    const QByteArray target = QFile::encodeName(real);
    const QString dir = QFileInfo(real).absolutePath();
    struct stat st;
    const bool exists = ::lstat(target.constData(), &st) == 0;
    if (!exists && errno != ENOENT) return failure(errno, real);
    if (exists && S_ISDIR(st.st_mode)) return failure(EISDIR, real);
    if (exists && !S_ISREG(st.st_mode)) return failure(EINVAL, real);
    if ((exists ? fromStat(st) : Stamp{}) != expected) return conflict();
    // a rename would replace a locked file without asking its permissions
    if (exists && ::access(target.constData(), W_OK) != 0) return failure(errno, real);

    if (exists && (st.st_nlink > 1 || ::access(QFile::encodeName(dir).constData(), W_OK | X_OK) != 0))
        return writeInPlace(real, produce, expected, backupDir);

    QByteArray temp = QFile::encodeName(dir + u"/.shelf-save-XXXXXX"_s);
    const int fd = ::mkostemp(temp.data(), O_CLOEXEC);
    if (fd < 0) return failure(errno, real);
    {
        QFile file;
        if (!file.open(fd, QIODevice::WriteOnly, QFileDevice::AutoCloseHandle)) {
            ::close(fd);
            ::unlink(temp.constData());
            return failure(EIO, real);
        }
        if (const int e = fill(file, produce)) {
            ::unlink(temp.constData());
            return failure(e, real);
        }
        bool same = true;
        if (exists) {
            same = ((st.st_uid == ::geteuid() && st.st_gid == ::getegid()) || ::fchown(fd, st.st_uid, st.st_gid) == 0)
                && ::fchmod(fd, st.st_mode & 07777) == 0 && copyAttributes(target, fd);
        } else {
            const mode_t mask = ::umask(0);
            ::umask(mask);
            ::fchmod(fd, 0666 & ~mask);
        }
        if (!same) {
            ::unlink(temp.constData());
            return writeInPlace(real, produce, expected, backupDir);
        }
        if (::fsync(fd) != 0) {
            const int e = errno;
            ::unlink(temp.constData());
            return failure(e, real);
        }
    }
    struct stat written;
    ::stat(temp.constData(), &written);
    if (!exists) {
        if (::renameat2(AT_FDCWD, temp.constData(), AT_FDCWD, target.constData(), RENAME_NOREPLACE) != 0) {
            int e = errno;
            // file systems without the flag (some network and FUSE ones): link() refuses an existing name as well
            if ((e == EINVAL || e == ENOSYS) && ::link(temp.constData(), target.constData()) == 0) e = 0;
            else if (e == EINVAL || e == ENOSYS) e = errno == EEXIST || stamp(real).exists ? EEXIST : ::rename(temp.constData(), target.constData()) == 0 ? 0 : errno;
            if (e) {
                ::unlink(temp.constData());
                return e == EEXIST ? conflict() : failure(e, real);
            }
            ::unlink(temp.constData());
        }
    } else if (::renameat2(AT_FDCWD, temp.constData(), AT_FDCWD, target.constData(), RENAME_EXCHANGE) == 0) {
        // `temp` is now what was there: still the version we knew?
        if (stamp(QFile::decodeName(temp)) != expected) {
            if (::renameat2(AT_FDCWD, temp.constData(), AT_FDCWD, target.constData(), RENAME_EXCHANGE) == 0) ::unlink(temp.constData());
            return conflict();
        }
        ::unlink(temp.constData());
        // The file index (Baloo) takes the swap for "renamed to a hidden name, then deleted", and Spotlight lost every document that
        // was saved. It looks again when a file open for writing is closed; that changes neither the file nor its date.
        if (const int again = ::open(target.constData(), O_WRONLY | O_CLOEXEC | O_NOFOLLOW | O_NONBLOCK); again >= 0) ::close(again);
    } else {
        int e = errno;
        if (e == EINVAL || e == ENOSYS) {
            if (stamp(real) != expected) {
                ::unlink(temp.constData());
                return conflict();
            }
            e = ::rename(temp.constData(), target.constData()) == 0 ? 0 : errno;
        }
        if (e) {
            ::unlink(temp.constData());
            return e == ENOENT ? conflict() : failure(e, real);
        }
    }
    syncFolder(dir);
    Outcome out;
    out.result = Result::Ok;
    out.stamp = fromStat(written);
    return out;
}

Outcome write(const QString &path, const QByteArray &data, const Stamp &expected, const QString &backupDir)
{
    return write(path, [&data](QIODevice &d) { return d.write(data) == data.size(); }, expected, backupDir);
}

} // namespace SafeSave
