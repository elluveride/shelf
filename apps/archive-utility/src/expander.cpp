#include "expander.h"

#include <QCoreApplication>
#include <QDir>
#include <QElapsedTimer>
#include <QFile>
#include <QFileInfo>
#include <QHash>
#include <QProcess>
#include <QSet>
#include <QStandardPaths>

#include <archive.h>
#include <archive_entry.h>

#include <cerrno>
#include <cstdlib>
#include <cstring>
#include <fcntl.h>
#include <iconv.h>
#include <memory>
#include <sched.h>
#include <sys/stat.h>
#include <thread>
#include <unistd.h>

using namespace Qt::StringLiterals;

namespace Archive
{

static QString tr(const char *s) { return QCoreApplication::translate("Archive", s); }

static QString why(int error, const QString &folder)
{
    const QString name = QFileInfo(folder).fileName();
    switch (error) {
    case ENOSPC: return tr("There isn\u2019t enough free space on the disk.");
    case EDQUOT: return tr("Your disk quota is used up.");
    case EACCES: case EPERM: return tr("You don\u2019t have permission to add items to \u201c%1\u201d.").arg(name);
    case EROFS: return tr("\u201c%1\u201d is on a disk that can\u2019t be written to.").arg(name);
    case ENAMETOOLONG: return tr("It holds a name that is too long for this disk.");
    default: return QString::fromLocal8Bit(std::strerror(error)) + u'.';
    }
}

QString stem(const QString &fileName)
{
    static const QStringList exts{u".tar.gz"_s, u".tar.bz2"_s, u".tar.xz"_s, u".tar.zst"_s, u".tar.lz4"_s, u".tar.lzma"_s, u".tar.lz"_s, u".tar.z"_s, u".tgz"_s, u".tbz2"_s,
                                  u".tbz"_s, u".txz"_s, u".tzst"_s, u".tar"_s, u".zip"_s, u".7z"_s, u".rar"_s, u".iso"_s, u".cab"_s, u".xar"_s, u".pkg"_s, u".cpio"_s, u".lzh"_s,
                                  u".lha"_s, u".jar"_s, u".gz"_s, u".bz2"_s, u".xz"_s, u".zst"_s, u".lz4"_s, u".lzma"_s, u".lz"_s, u".z"_s};
    for (const QString &e : exts)
        if (fileName.endsWith(e, Qt::CaseInsensitive) && fileName.size() > e.size()) return fileName.left(fileName.size() - e.size());
    return fileName;
}

// ---------------------------------------------------------------- the private folder
struct Staging {
    QByteArray path;
    int error = 0;
    explicit Staging(const QString &parent, const QString &name)
    {
        path = QFile::encodeName(parent + u"/."_s + name.left(40) + u".expanding-XXXXXX"_s);
        if (!::mkdtemp(path.data())) {   // 0700: nobody else puts anything in
            error = errno;
            path.clear();
        }
    }
    ~Staging() { if (!path.isEmpty()) clear(QFile::decodeName(path)); }
    static void clear(const QString &dir)
    {
        // folders an archive made read-only would keep their contents
        ::chmod(QFile::encodeName(dir).constData(), 0700);
        for (const QFileInfo &f : QDir(dir).entryInfoList(QDir::AllEntries | QDir::Hidden | QDir::System | QDir::NoDotAndDotDot)) {
            if (f.isDir() && !f.isSymLink()) clear(f.filePath());
            else ::unlink(QFile::encodeName(f.filePath()).constData());
        }
        ::rmdir(QFile::encodeName(dir).constData());
    }
};

// Gives `from` the first free of "name.ext", "name 2.ext", ... in `dir`. Never replaces anything, also when another
// program takes the name in this very moment.
static QString settle(const QByteArray &from, const QString &dir, const QString &name, const QString &ext, int *error)
{
    struct stat st;
    const bool folder = ::lstat(from.constData(), &st) == 0 && S_ISDIR(st.st_mode);
    if (folder && !(st.st_mode & S_IWUSR)) ::chmod(from.constData(), st.st_mode | S_IWUSR);   // moving a folder writes its ".."
    QString made;
    for (int n = 1; n < 10000 && made.isEmpty(); ++n) {
        const QString to = dir + u'/' + (n == 1 ? name : name + u' ' + QString::number(n)) + ext;
        const QByteArray raw = QFile::encodeName(to);
        if (::renameat2(AT_FDCWD, from.constData(), AT_FDCWD, raw.constData(), RENAME_NOREPLACE) == 0) { made = to; break; }
        if (errno == EEXIST) continue;
        if (errno != EINVAL && errno != ENOSYS) { *error = errno; break; }
        // a file system that can't promise it: take the name first. A folder only ever replaces our own empty one
        if (folder) {
            if (::mkdir(raw.constData(), 0700) != 0) { if (errno == EEXIST) continue; *error = errno; break; }
            if (::rename(from.constData(), raw.constData()) == 0) { made = to; break; }
            *error = errno;
            ::rmdir(raw.constData());
            break;
        }
        if (::link(from.constData(), raw.constData()) == 0) { ::unlink(from.constData()); made = to; break; }
        if (errno == EEXIST) continue;
        struct stat there;   // FAT has no links either
        if (::lstat(raw.constData(), &there) == 0) continue;
        if (::rename(from.constData(), raw.constData()) == 0) { made = to; break; }
        *error = errno;
        break;
    }
    if (folder && !(st.st_mode & S_IWUSR)) ::chmod(made.isEmpty() ? from.constData() : QFile::encodeName(made).constData(), st.st_mode & 07777);
    return made;
}

// ---------------------------------------------------------------- names
// Old zips carry DOS names; everything newer is UTF-8
static QByteArray utf8(const char *raw)
{
    const QByteArray in(raw ? raw : "");
    if (in.isValidUtf8()) return in;
    QByteArray out(in.size() * 4 + 4, '\0');
    const iconv_t cd = ::iconv_open("UTF-8", "CP437");
    if (cd == iconv_t(-1)) return QString::fromLatin1(in).toUtf8();
    char *from = const_cast<char *>(in.constData()), *to = out.data();
    size_t a = in.size(), b = out.size();
    const bool ok = ::iconv(cd, &from, &a, &to, &b) != size_t(-1);
    ::iconv_close(cd);
    if (!ok) return QString::fromLatin1(in).toUtf8();
    out.truncate(out.size() - qsizetype(b));
    return out;
}

// "a/x.txt" -> "a/x 2.txt"
static QByteArray numbered(const QByteArray &name, int n)
{
    const qsizetype slash = name.lastIndexOf('/'), dot = name.lastIndexOf('.');
    const qsizetype at = dot > slash + 1 ? dot : name.size();
    return name.left(at) + ' ' + QByteArray::number(n) + name.mid(at);
}

// Names on an old disk that aren't UTF-8 (a zip can't hold them): read as Latin-1, which keeps different names different.
// `dir` is the folder on disk; a name another item there has already gets a number.
static QByteArray zipName(const QByteArray &dir, const QByteArray &name)
{
    QByteArray out, real = dir;
    for (const QByteArray &part : name.split('/')) {
        QByteArray p = part;
        if (!p.isValidUtf8()) {
            const QByteArray wanted = QString::fromLatin1(part).toUtf8();
            p = wanted;
            struct stat st;
            for (int n = 2; ::lstat(QByteArray(real + p).constData(), &st) == 0; ++n) p = numbered(wanted, n);
        }
        real += part + '/';
        out += (out.isEmpty() ? QByteArray() : QByteArray("/")) + p;
    }
    return out;
}

// "" = the folder itself; *outside: it wants to be somewhere else
static QByteArray inside(const QByteArray &name, bool *outside)
{
    QByteArrayList parts;
    for (const QByteArray &p : name.split('/')) {
        if (p == "..") *outside = true;
        else if (!p.isEmpty() && p != ".") parts.append(p);
    }
    return parts.join('/');
}

// ---------------------------------------------------------------- expanding
static Result fail(const QString &reason) { return {Result::Failed, {}, reason}; }

static Result finish(Staging &staging, const QString &archive)
{
    const QFileInfo fi(archive);
    const QDir dir(QFile::decodeName(staging.path));
    const QStringList top = dir.entryList(QDir::AllEntries | QDir::Hidden | QDir::System | QDir::NoDotAndDotDot);
    if (top.isEmpty()) return fail(tr("The archive is empty."));
    int error = 0;
    QString made;
    if (top.size() == 1) {   // one thing: itself, not a folder around it
        const QString one = top.first();
        const bool folder = QFileInfo(dir.filePath(one)).isDir() || QFileInfo(dir.filePath(one)).isSymLink();
        const qsizetype dot = folder ? -1 : one.lastIndexOf(u'.');
        made = settle(QFile::encodeName(dir.filePath(one)), fi.absolutePath(), dot > 0 ? one.left(dot) : one, dot > 0 ? one.mid(dot) : QString(), &error);
    } else {
        const mode_t mask = ::umask(022);
        ::umask(mask);
        ::chmod(staging.path.constData(), 0777 & ~mask);
        made = settle(staging.path, fi.absolutePath(), stem(fi.fileName()), {}, &error);
        if (made.isEmpty()) ::chmod(staging.path.constData(), 0700);
        else staging.path.clear();
    }
    if (made.isEmpty()) return fail(why(error, fi.absolutePath()));
    return {Result::Ok, made, {}};
}

// 7z and rar with a password. 7-Zip keeps names inside the folder itself.
static Result with7z(const QString &archive, const QByteArray &password, const Report &report)
{
    const QString tool = QStandardPaths::findExecutable(u"7z"_s);
    if (tool.isEmpty()) return fail(tr("This kind of password-protected archive needs the package \u201c7zip\u201d."));
    if (password.isEmpty()) return {Result::NeedsPassword, {}, {}};
    const QFileInfo fi(archive);
    Staging staging(fi.absolutePath(), stem(fi.fileName()));
    if (staging.error) return fail(why(staging.error, fi.absolutePath()));
    QProcess p;
    p.setProcessChannelMode(QProcess::MergedChannels);
    p.setChildProcessModifier([] { ::setsid(); });   // else it asks the terminal we were started from
    p.start(tool, {u"x"_s, u"-y"_s, u"-bsp0"_s, u"-o"_s + QFile::decodeName(staging.path), u"--"_s, fi.absoluteFilePath()});
    if (!p.waitForStarted()) return fail(tr("7-Zip couldn\u2019t be started."));
    p.write(password + '\n');                        // through the pipe: a command line can be read by every process
    p.closeWriteChannel();
    QByteArray said;
    while (p.state() != QProcess::NotRunning) {
        p.waitForReadyRead(100);
        said = QByteArray(said + p.readAll()).right(1 << 16);
        if (!report({0, 0, {}})) {
            p.kill();
            p.waitForFinished();
            return {Result::Cancelled, {}, {}};
        }
    }
    said += p.readAll();
    if (said.contains("Wrong password")) return {Result::WrongPassword, {}, {}};
    if (p.exitStatus() != QProcess::NormalExit || p.exitCode() != 0) {
        if (said.contains("No space left")) return fail(why(ENOSPC, fi.absolutePath()));
        return fail(tr("The archive is damaged."));
    }
    return finish(staging, archive);
}

static Result expandHere(const QString &path, const QByteArray &password, const Report &report, bool singleFile = false)
{
    const QFileInfo fi(path);
    if (!fi.isFile()) return fail(fi.exists() || fi.isSymLink() ? tr("It isn\u2019t a file.") : tr("It doesn\u2019t exist."));
    if (!fi.isReadable()) return fail(tr("You don\u2019t have permission to open it."));
    const auto closeRead = [](archive *a) { archive_read_free(a); };
    const auto closeDisk = [](archive *a) { archive_write_free(a); };
    std::unique_ptr<archive, decltype(closeRead)> in(archive_read_new(), closeRead);
    archive *a = in.get();
    archive_read_support_filter_all(a);
    for (auto support : {archive_read_support_format_zip, archive_read_support_format_tar, archive_read_support_format_7zip, archive_read_support_format_rar,
                         archive_read_support_format_rar5, archive_read_support_format_iso9660, archive_read_support_format_cab, archive_read_support_format_xar,
                         archive_read_support_format_cpio, archive_read_support_format_lha, archive_read_support_format_ar, archive_read_support_format_empty,
                         archive_read_support_format_raw})
        if (!singleFile || support == archive_read_support_format_raw) support(a);
    if (!password.isEmpty()) archive_read_add_passphrase(a, password.constData());
    const auto said = [](archive *x) { return QByteArray(archive_error_string(x)); };
    // what a libarchive error means for us
    const auto problem = [&](bool encrypted) -> Result {
        const QByteArray s = said(a);
        if (s.contains("ncrypted") && s.contains("not supported")) return with7z(path, password, report);
        if (s.contains("assphrase") || (encrypted && !password.isEmpty())) return {password.isEmpty() ? Result::NeedsPassword : Result::WrongPassword, {}, {}};
        if (s.contains("not supported") || s.contains("Unsupported")) return fail(tr("It uses a kind of compression that Archive Utility doesn\u2019t know."));
        return fail(tr("The archive is damaged or incomplete."));
    };
    if (archive_read_open_filename(a, QFile::encodeName(path).constData(), 1 << 18) != ARCHIVE_OK) {
        if (archive_errno(a) == EACCES) return fail(tr("You don\u2019t have permission to open it."));
        return fail(tr("It isn\u2019t an archive, or it is damaged."));
    }

    Staging staging(fi.absolutePath(), stem(fi.fileName()));
    if (staging.error) return fail(why(staging.error, fi.absolutePath()));
    if (::chdir(staging.path.constData()) != 0) return fail(why(errno, fi.absolutePath()));   // this thread's alone, see expand()
    std::unique_ptr<archive, decltype(closeDisk)> out(archive_write_disk_new(), closeDisk);
    archive *d = out.get();
    archive_write_disk_set_options(d, ARCHIVE_EXTRACT_TIME | ARCHIVE_EXTRACT_SECURE_SYMLINKS | ARCHIVE_EXTRACT_SECURE_NODOTDOT | ARCHIVE_EXTRACT_SECURE_NOABSOLUTEPATHS);
    archive_write_disk_set_standard_lookup(d);

    Progress progress{0, fi.size(), {}};
    QElapsedTimer tick;
    tick.start();
    const auto go = [&](bool now) {
        if (!now && tick.elapsed() < 50) return true;
        tick.restart();
        progress.done = std::min<qint64>(archive_filter_bytes(a, -1), progress.total);
        return report(progress);
    };
    if (!go(true)) return {Result::Cancelled, {}, {}};
    archive_entry *e = nullptr;
    QHash<QByteArray, int> files;   // of a zip: how often each name came
    for (;;) {
        const int r = archive_read_next_header(a, &e);
        if (r == ARCHIVE_EOF) break;
        if (r != ARCHIVE_OK && r != ARCHIVE_WARN) {
            // nothing recognised at all, or broken further on
            if (archive_file_count(a) == 0 && archive_format(a) == 0 && !said(a).contains("ncrypted")) return fail(tr("It isn\u2019t an archive, or it is damaged."));
            return problem(false);
        }
        bool outside = false;
        QByteArray name;
        if (archive_format(a) == ARCHIVE_FORMAT_RAW) {
            // any file at all is "raw": only a compressed one has something to expand
            if (archive_filter_code(a, 0) == ARCHIVE_FILTER_NONE) return fail(tr("It isn\u2019t an archive, or it is damaged."));
            name = QFile::encodeName(stem(fi.fileName()) == fi.fileName() ? fi.fileName() + u".expanded"_s : stem(fi.fileName()));
            archive_entry_set_mode(e, S_IFREG | 0644);
        } else {
            name = inside(utf8(archive_entry_pathname(e)), &outside);
        }
        if (name == "__MACOSX" || name.startsWith("__MACOSX/")) continue;   // Finder's own notes, no use here
        if (const char *h = archive_entry_hardlink(e)) {
            const QByteArray target = inside(utf8(h), &outside);
            archive_entry_set_hardlink(e, target.constData());
        }
        if (outside) return fail(tr("It tries to put items outside its own folder, so it wasn\u2019t expanded. Be careful with where it came from."));
        if (name.isEmpty()) continue;
        const mode_t type = archive_entry_filetype(e);
        if (type != AE_IFREG && type != AE_IFDIR && type != AE_IFLNK && !archive_entry_hardlink(e)) continue;   // devices, pipes
        // two files of one name are two files in a zip (in a tar the later one is a newer version): none may vanish
        if (type == AE_IFREG && (archive_format(a) & ARCHIVE_FORMAT_BASE_MASK) == ARCHIVE_FORMAT_ZIP) {
            const QByteArray first = name;
            while (const int n = files.value(name)) {
                files[name] = n + 1;
                name = numbered(first, n + 1);
            }
            files.insert(name, 1);
        }
        if (type == AE_IFLNK) archive_entry_set_symlink(e, utf8(archive_entry_symlink(e)).constData());
        archive_entry_set_pathname(e, name.constData());
        archive_entry_set_perm(e, (archive_entry_perm(e) & 0777) | (type == AE_IFDIR ? 0700 : 0400));   // no setuid; ours to read
        const bool encrypted = archive_entry_is_data_encrypted(e);
        if (encrypted && password.isEmpty()) {
            const int f = archive_format(a) & ARCHIVE_FORMAT_BASE_MASK;
            return f == ARCHIVE_FORMAT_ZIP ? Result{Result::NeedsPassword, {}, {}} : with7z(path, password, report);
        }
        progress.item = QString::fromUtf8(name);
        if (!go(false)) return {Result::Cancelled, {}, {}};

        const auto diskProblem = [&]() -> Result {
            const QByteArray s = said(d);
            if (s.contains("symlink") || s.contains("Path contains")) return fail(tr("It tries to put items outside its own folder, so it wasn\u2019t expanded. Be careful with where it came from."));
            return fail(why(archive_errno(d), fi.absolutePath()));
        };
        if (archive_write_header(d, e) < ARCHIVE_WARN) return diskProblem();
        if (type == AE_IFREG) {
            const void *block;
            size_t size;
            la_int64_t offset;
            for (;;) {
                const int rd = archive_read_data_block(a, &block, &size, &offset);
                if (rd == ARCHIVE_EOF) break;
                if (rd != ARCHIVE_OK) return problem(encrypted);
                // a write that failed (disk full) is only a warning to libarchive: for us the file is broken
                if (archive_write_data_block(d, block, size, offset) != ARCHIVE_OK) return diskProblem();
                if (!go(false)) return {Result::Cancelled, {}, {}};
            }
        }
        if (archive_write_finish_entry(d) < ARCHIVE_WARN) return diskProblem();
        if (type == AE_IFREG && !archive_entry_hardlink(e) && archive_entry_size_is_set(e)) {   // and it is all there
            struct stat st;
            if (::lstat(name.constData(), &st) != 0 || st.st_size != archive_entry_size(e)) return fail(tr("The archive is damaged or incomplete."));
        }
    }
    // zeros look like a tar with nothing in it: "disk.img.gz" is a compressed file that begins with some
    if (!singleFile && archive_file_count(a) == 0 && archive_filter_code(a, 0) != ARCHIVE_FILTER_NONE && !fi.fileName().contains(u".tar."_s, Qt::CaseInsensitive)
        && !fi.suffix().startsWith(u't', Qt::CaseInsensitive))
        return expandHere(path, password, report, true);
    if (archive_write_close(d) < ARCHIVE_WARN) return fail(why(archive_errno(d), fi.absolutePath()));
    // A zip ends with its list of contents. libarchive also reads one without, file by file: a download cut off between two of
    // them would look complete with some missing.
    if ((archive_format(a) & ARCHIVE_FORMAT_BASE_MASK) == ARCHIVE_FORMAT_ZIP && archive_filter_code(a, 0) == ARCHIVE_FILTER_NONE) {
        QFile zip(path);
        constexpr qint64 kEnd = 22 + 65535;   // the end record and the longest comment after it
        if (zip.open(QIODevice::ReadOnly) && zip.seek(std::max<qint64>(0, zip.size() - kEnd)) && !zip.readAll().contains("PK\5\6"))
            return fail(tr("The archive is damaged or incomplete."));
    }
    if (::chdir("/") != 0) return fail(why(errno, fi.absolutePath()));
    return finish(staging, path);
}

Result expand(const QString &path, const QByteArray &password, const Report &report)
{
    // libarchive's guard against links only works below the current directory, so the work gets a thread with one of its own
    const QString absolute = QFileInfo(path).absoluteFilePath();
    Result result;
    std::thread([&] {
        if (::unshare(CLONE_FS) != 0) result = fail(why(errno, absolute));
        else result = expandHere(absolute, password, report);
    }).join();
    return result;
}

// ---------------------------------------------------------------- compressing
Result compress(const QStringList &items, const QString &dir, const Report &report)
{
    QStringList paths = items;
    paths.removeDuplicates();
    if (paths.isEmpty()) return fail(tr("There is nothing to compress."));
    Progress progress;
    // how much there is, for the bar
    const auto measure = [&](auto &&self, const QFileInfo &f) -> void {
        if (f.isSymLink()) return;
        if (f.isFile()) progress.total += f.size();
        else if (f.isDir())
            for (const QFileInfo &c : QDir(f.filePath()).entryInfoList(QDir::AllEntries | QDir::Hidden | QDir::System | QDir::NoDotAndDotDot)) self(self, c);
    };
    for (const QString &p : paths) measure(measure, QFileInfo(p));

    const QString name = paths.size() == 1 ? QFileInfo(paths.first()).fileName() : tr("Archive");
    QByteArray part = QFile::encodeName(dir + u"/."_s + name.left(40) + u".zip-XXXXXX"_s);
    const int fd = ::mkostemp(part.data(), O_CLOEXEC);
    if (fd < 0) return fail(why(errno, dir));
    struct Cleanup { QByteArray &p; int fd; ~Cleanup() { ::close(fd); if (!p.isEmpty()) ::unlink(p.constData()); } } cleanup{part, fd};

    const auto closeWrite = [](archive *a) { archive_write_free(a); };
    const auto closeRead = [](archive *a) { archive_read_free(a); };
    std::unique_ptr<archive, decltype(closeWrite)> zip(archive_write_new(), closeWrite);
    archive *z = zip.get();
    archive_write_set_format_zip(z);
    archive_write_set_options(z, "hdrcharset=UTF-8");
    if (archive_write_open_fd(z, fd) != ARCHIVE_OK) return fail(why(archive_errno(z), dir));
    QElapsedTimer tick;
    tick.start();
    const auto go = [&](bool now) {
        if (!now && tick.elapsed() < 50) return true;
        tick.restart();
        return report(progress);
    };
    if (!go(true)) return {Result::Cancelled, {}, {}};
    bool any = false;
    QSet<QByteArray> names;
    for (const QString &p : std::as_const(paths)) {
        const QFileInfo top(p);
        // items from different folders can have the same name
        const QByteArray own = QFile::encodeName(top.fileName());
        QByteArray called = own;
        for (int n = 2; names.contains(called); ++n) called = numbered(own, n);
        names.insert(called);
        const QByteArray prefix = QFile::encodeName(top.absolutePath() == u"/" ? u"/"_s : top.absolutePath() + u'/');
        std::unique_ptr<archive, decltype(closeRead)> disk(archive_read_disk_new(), closeRead);
        archive *r = disk.get();
        archive_read_disk_set_symlink_physical(r);
        archive_read_disk_set_behavior(r, ARCHIVE_READDISK_NO_XATTR | ARCHIVE_READDISK_NO_ACL | ARCHIVE_READDISK_NO_FFLAGS);
        const auto unreadable = [&](const QString &what) { return fail(tr("\u201c%1\u201d couldn\u2019t be read. %2").arg(what, archive_errno(r) == EACCES || archive_errno(r) == EPERM ? tr("You don\u2019t have permission to open it.") : QString::fromLocal8Bit(archive_error_string(r))).trimmed()); };
        if (archive_read_disk_open(r, QFile::encodeName(top.absoluteFilePath()).constData()) != ARCHIVE_OK) return unreadable(top.fileName());
        for (;;) {
            std::unique_ptr<archive_entry, decltype(&archive_entry_free)> e(archive_entry_new(), archive_entry_free);
            const int h = archive_read_next_header2(r, e.get());
            if (h == ARCHIVE_EOF) break;
            const QByteArray full = archive_entry_pathname(e.get());
            const QString shown = QFileInfo(QFile::decodeName(full)).fileName();
            if (h < ARCHIVE_WARN || (h == ARCHIVE_WARN && archive_errno(r) == EACCES)) return unreadable(shown.isEmpty() ? top.fileName() : shown);
            archive_read_disk_descend(r);
            const mode_t type = archive_entry_filetype(e.get());
            if (type != AE_IFREG && type != AE_IFDIR && type != AE_IFLNK) continue;
            any = true;
            QByteArray inZip = full.startsWith(prefix) ? full.mid(prefix.size()) : full;
            if (called != own && (inZip == own || inZip.startsWith(QByteArray(own + '/')))) inZip.replace(0, own.size(), called);
            if (!inZip.isValidUtf8()) inZip = zipName(prefix, inZip);
            archive_entry_copy_pathname(e.get(), inZip.constData());
            progress.item = shown;
            const qint64 size = type == AE_IFREG ? archive_entry_size(e.get()) : 0;
            if (archive_write_header(z, e.get()) < ARCHIVE_WARN) return fail(archive_errno(z) == ENOSPC ? why(ENOSPC, dir) : tr("\u201c%1\u201d couldn\u2019t be added.").arg(shown));
            if (type == AE_IFREG && size > 0) {
                const int in = ::open(full.constData(), O_RDONLY | O_CLOEXEC | O_NOFOLLOW);
                if (in < 0) return fail(tr("\u201c%1\u201d couldn\u2019t be read. %2").arg(shown, errno == EACCES ? tr("You don\u2019t have permission to open it.") : QString()).trimmed());
                struct Close { int fd; ~Close() { ::close(fd); } } closer{in};
                QByteArray buffer(1 << 18, Qt::Uninitialized);
                qint64 got = 0;
                for (;;) {
                    const ssize_t n = ::read(in, buffer.data(), buffer.size());
                    if (n < 0) return fail(tr("\u201c%1\u201d couldn\u2019t be read. %2").arg(shown, QString::fromLocal8Bit(std::strerror(errno))));
                    if (n == 0) break;
                    got += n;
                    progress.done += n;
                    if (got > size) break;
                    if (archive_write_data(z, buffer.constData(), n) != n) return fail(why(archive_errno(z) ? archive_errno(z) : ENOSPC, dir));
                    if (!go(false)) return {Result::Cancelled, {}, {}};
                }
                if (got != size) return fail(tr("\u201c%1\u201d changed while it was being compressed. Try again.").arg(shown));
            }
            if (archive_write_finish_entry(z) < ARCHIVE_WARN) return fail(why(archive_errno(z) ? archive_errno(z) : ENOSPC, dir));
        }
    }
    if (!any) return fail(tr("There is nothing to compress."));
    if (archive_write_close(z) != ARCHIVE_OK || ::fsync(fd) != 0) return fail(why(archive_errno(z) ? archive_errno(z) : errno, dir));
    const mode_t mask = ::umask(022);
    ::umask(mask);
    ::fchmod(fd, 0666 & ~mask);
    int error = 0;
    const QString made = settle(part, dir, name, u".zip"_s, &error);
    if (made.isEmpty()) return fail(why(error, dir));
    part.clear();
    return {Result::Ok, made, {}};
}

}
