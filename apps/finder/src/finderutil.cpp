#include "finderutil.h"
#include <QFile>
#include <QMimeDatabase>
#include <sys/xattr.h>
#include <algorithm>

#include <KIO/Global>

#include <QHash>
#include <QCollator>
#include <QDir>
#include <QFileInfo>
#include <QLocale>
#include <QRegularExpression>
#include <QSet>

namespace FinderUtil
{

QString formatSize(qint64 bytes)
{
    if (bytes <= 0)
        return QStringLiteral("Zero bytes");
    if (bytes < 1000)
        return QStringLiteral("%1 bytes").arg(bytes);
    if (bytes < 1000 * 1000)
        return QStringLiteral("%1 KB").arg(qRound(bytes / 1000.0));
    static const char *units[] = {"MB", "GB", "TB", "PB"};
    double v = bytes / 1e6;
    int u = 0;
    while (v >= 1000 && u < 3) {
        v /= 1000;
        ++u;
    }
    return QStringLiteral("%1 %2").arg(QString::number(v, 'f', 1), QLatin1String(units[u]));
}

static QString timeText(const QTime &t)
{
    return QLocale(QLocale::English).toString(t, QStringLiteral("h:mm AP"));
}

QString formatDate(const QDateTime &when, const QDateTime &now)
{
    if (!when.isValid())
        return QStringLiteral("--");
    const qint64 days = when.date().daysTo(now.date());
    if (days == 0)
        return QStringLiteral("Today at ") + timeText(when.time());
    if (days == 1)
        return QStringLiteral("Yesterday at ") + timeText(when.time());
    return QLocale(QLocale::English).toString(when.date(), QStringLiteral("d MMM yyyy")) + QStringLiteral(" at ")
        + timeText(when.time());
}

QString formatLongDate(const QDateTime &when)
{
    if (!when.isValid())
        return QStringLiteral("--");
    return QLocale(QLocale::English).toString(when.date(), QStringLiteral("dddd, d MMMM yyyy")) + QStringLiteral(" at ")
        + timeText(when.time());
}

QString copyName(const QString &name, const QStringList &existing)
{
    const QSet<QString> used(existing.begin(), existing.end());
    // split the extension (not for dotfiles); folders come through without one
    qsizetype dot = name.lastIndexOf(u'.');
    if (dot <= 0)
        dot = name.size();
    QString base = name.left(dot);
    const QString ext = name.mid(dot);
    // copying "a copy" gives "a copy 2", not "a copy copy"
    static const QRegularExpression tail(QStringLiteral(" copy( \\d+)?$"));
    if (const auto m = tail.match(base); m.hasMatch())
        base.chop(m.capturedLength());
    QString cand = base + QStringLiteral(" copy") + ext;
    for (int n = 2; used.contains(cand); ++n)
        cand = base + QStringLiteral(" copy %1").arg(n) + ext;
    return cand;
}

QString keepBothName(const QString &name, const QStringList &existing)
{
    const QSet<QString> used(existing.begin(), existing.end());
    qsizetype dot = name.lastIndexOf(u'.');
    if (dot <= 0)
        dot = name.size();
    QString base = name.left(dot);
    const QString ext = name.mid(dot);
    // keeping both of "a 2.txt" gives "a 3.txt", not "a 2 2.txt"
    static const QRegularExpression tail(QStringLiteral(" (\\d+)$"));
    int n = 2;
    if (const auto m = tail.match(base); m.hasMatch()) {
        n = m.captured(1).toInt() + 1;
        base.chop(m.capturedLength());
    }
    QString cand = base + QStringLiteral(" %1").arg(n) + ext;
    while (used.contains(cand))
        cand = base + QStringLiteral(" %1").arg(++n) + ext;
    return cand;
}

QString newFolderName(const QStringList &existing)
{
    const QSet<QString> used(existing.begin(), existing.end());
    QString cand = QStringLiteral("untitled folder");
    for (int n = 2; used.contains(cand); ++n)
        cand = QStringLiteral("untitled folder %1").arg(n);
    return cand;
}

QUrl resolveGoTo(const QString &text, const QUrl &cwd, const QString &home)
{
    QString t = text.trimmed();
    if (t.isEmpty())
        return {};
    if (t.contains(QStringLiteral(":/")))
        return QUrl(t);
    if (t == u"~")
        t = home;
    else if (t.startsWith(QStringLiteral("~/")))
        t = home + t.mid(1);
    else if (!t.startsWith(u'/')) {
        const QString base = cwd.isLocalFile() ? cwd.toLocalFile() : home;
        t = base + u'/' + t;
    }
    QString clean = QDir::cleanPath(t);
    return QUrl::fromLocalFile(clean);
}

QUrl serverUrl(const QString &text)
{
    QString t = text.trimmed();
    if (t.isEmpty() || t.contains(u' ') || t.startsWith(u'/') || t.startsWith(u'~'))
        return {};
    t.replace(u'\\', u'/');
    if (t.startsWith(QStringLiteral("//")))
        t = t.mid(2);
    if (!t.contains(QStringLiteral("://")))
        t.prepend(QStringLiteral("smb://"));
    QUrl u(t, QUrl::StrictMode);
    static const QHash<QString, QString> schemes{
        {QStringLiteral("smb"), QStringLiteral("smb")},       {QStringLiteral("cifs"), QStringLiteral("smb")},
        {QStringLiteral("sftp"), QStringLiteral("sftp")},     {QStringLiteral("ssh"), QStringLiteral("sftp")},
        {QStringLiteral("ftp"), QStringLiteral("ftp")},       {QStringLiteral("ftps"), QStringLiteral("ftps")},
        {QStringLiteral("nfs"), QStringLiteral("nfs")},       {QStringLiteral("webdav"), QStringLiteral("webdav")},
        {QStringLiteral("webdavs"), QStringLiteral("webdavs")}, {QStringLiteral("http"), QStringLiteral("webdav")},
        {QStringLiteral("https"), QStringLiteral("webdavs")},
    };
    const QString scheme = schemes.value(u.scheme());
    if (!u.isValid() || u.host().isEmpty() || scheme.isEmpty())
        return {};
    u.setScheme(scheme);
    u.setPassword(QString());
    if (u.path().isEmpty())
        u.setPath(QStringLiteral("/"));
    return u;
}

QString displayName(const QUrl &url, const QString &home)
{
    const QString scheme = url.scheme();
    if (scheme == u"trash")
        return QStringLiteral("Trash");
    if (scheme == u"applications")
        return QStringLiteral("Applications");
    if (scheme == u"recentlyused")
        return QStringLiteral("Recents");
    if (scheme == u"network" || (scheme == u"remote" && url.path().size() <= 1))   // remote:/ stands in for network:/
        return QStringLiteral("Network");
    if (scheme == u"tags" && url.path().size() > 1)
        return url.path().mid(1);   // a tag smart folder: "Red"
    if (scheme == u"smart")
        return url.path().mid(1);   // a saved search
    if (scheme == u"filenamesearch")
        return QStringLiteral("Searching");
    if (url.isLocalFile()) {
        const QString p = QDir::cleanPath(url.toLocalFile());
        if (p == u"/")
            return QStringLiteral("Computer");
        if (p == QDir::cleanPath(home))
            return QFileInfo(p).fileName();
        return QFileInfo(p).fileName();
    }
    const QString f = url.fileName();
    return f.isEmpty() ? url.host().isEmpty() ? url.toDisplayString() : url.host() : f;
}

QString folderErrorText(int error, const QUrl &url, const QString &name, const QString &fallback)
{
    switch (error) {
    case KIO::ERR_ACCESS_DENIED:
    case KIO::ERR_CANNOT_ENTER_DIRECTORY:
    case KIO::ERR_CANNOT_OPEN_FOR_READING:
        return QStringLiteral("The folder “%1” can’t be opened because you don’t have permission to see its contents.").arg(name);
    case KIO::ERR_DOES_NOT_EXIST:
        return QStringLiteral("The folder “%1” can’t be found.").arg(name);
    case KIO::ERR_CANNOT_CONNECT:
    case KIO::ERR_CONNECTION_BROKEN:
    case KIO::ERR_SERVER_TIMEOUT:
    case KIO::ERR_UNKNOWN_HOST:
        if (!url.host().isEmpty())
            return QStringLiteral("There was a problem connecting to the server “%1”. Check the server name or IP address and your network connection, then try again.").arg(url.host());
        break;
    default:
        break;
    }
    return fallback;
}

QList<QUrl> pathChain(const QUrl &url)
{
    QList<QUrl> out;
    if (!url.isLocalFile()) {
        out.append(url);
        return out;
    }
    QString p = QDir::cleanPath(url.toLocalFile());
    while (true) {
        out.prepend(QUrl::fromLocalFile(p));
        if (p == u"/" || p.isEmpty())
            break;
        const qsizetype s = p.lastIndexOf(u'/');
        p = s <= 0 ? QStringLiteral("/") : p.left(s);
    }
    return out;
}

bool validFileName(const QString &name)
{
    const QString t = name.trimmed();
    return !t.isEmpty() && !t.contains(u'/') && t != u"." && t != u"..";
}

QCollator nameCollator()
{
    QLocale l;
    if (l.language() == QLocale::C)
        l = QLocale(QLocale::English, QLocale::UnitedStates);
    QCollator k(l);
    k.setNumericMode(true);
    k.setCaseSensitivity(Qt::CaseInsensitive);
    return k;
}

bool naturalLess(const QString &a, const QString &b)
{
    static thread_local QCollator c = nameCollator();
    const int r = c.compare(a, b);
    return r != 0 ? r < 0 : a < b;
}

QStringList readTags(const QString &path)
{
    if (path.isEmpty())
        return {};
    char buf[4096];
    const ssize_t n = getxattr(QFile::encodeName(path).constData(), "user.xdg.tags", buf, sizeof buf);
    return n <= 0 ? QStringList() : QString::fromUtf8(buf, n).split(u',', Qt::SkipEmptyParts);
}

Group dateGroup(const QDateTime &when, const QDateTime &now)
{
    if (!when.isValid())
        return {100000, QStringLiteral("No Date")};
    const QDate d = when.date(), today = now.date();
    const qint64 days = d.daysTo(today);
    if (days <= 0)
        return {0, QStringLiteral("Today")};
    if (days == 1)
        return {1, QStringLiteral("Yesterday")};
    if (days <= 7)
        return {2, QStringLiteral("Previous 7 Days")};
    if (days <= 30)
        return {3, QStringLiteral("Previous 30 Days")};
    if (d.year() == today.year())
        return {20 - d.month(), QLocale(QLocale::English).standaloneMonthName(d.month())};
    return {50000 - d.year(), QString::number(d.year())};
}

Group sizeGroup(qint64 bytes)
{
    if (bytes < 0)
        return {100, QStringLiteral("No Size")};
    static const struct { qint64 from; const char *title; } steps[] = {
        {1'000'000'000, "1 GB or More"}, {100'000'000, "100 MB to 1 GB"}, {10'000'000, "10 MB to 100 MB"},
        {1'000'000, "1 MB to 10 MB"}, {100'000, "100 KB to 1 MB"}, {1, "Under 100 KB"}, {0, "Zero Bytes"}};
    int rank = 0;
    for (const auto &s : steps) {
        if (bytes >= s.from)
            return {rank, QString::fromLatin1(s.title)};
        ++rank;
    }
    return {};
}

Group kindGroup(const QString &mime, bool folder)
{
    if (folder)
        return {0, QStringLiteral("Folders")};
    if (mime == u"application/x-desktop")
        return {1, QStringLiteral("Applications")};
    if (mime.startsWith(u"image/"))
        return {3, QStringLiteral("Images")};
    if (mime == u"application/pdf")
        return {4, QStringLiteral("PDF Documents")};
    if (mime.startsWith(u"video/"))
        return {5, QStringLiteral("Movies")};
    if (mime.startsWith(u"audio/"))
        return {6, QStringLiteral("Music")};
    const QMimeType type = QMimeDatabase().mimeTypeForName(mime);
    static const QStringList archives{QStringLiteral("application/zip"), QStringLiteral("application/x-tar"), QStringLiteral("application/gzip"),
                                      QStringLiteral("application/x-7z-compressed"), QStringLiteral("application/vnd.rar"), QStringLiteral("application/x-xz"),
                                      QStringLiteral("application/zstd"), QStringLiteral("application/x-bzip2"), QStringLiteral("application/x-compressed-tar")};
    if (archives.contains(mime) || mime.endsWith(u"-compressed-tar"))
        return {7, QStringLiteral("Archives")};
    if (mime.contains(u"document") || mime.contains(u"msword") || mime.contains(u"ms-excel") || mime.contains(u"ms-powerpoint")
        || mime.contains(u"rtf") || type.inherits(QStringLiteral("text/plain")))
        return {2, QStringLiteral("Documents")};
    return {8, QStringLiteral("Other")};
}

Group tagGroup(const QStringList &tags)
{
    static const QStringList known{QStringLiteral("Red"), QStringLiteral("Orange"), QStringLiteral("Yellow"), QStringLiteral("Green"),
                                   QStringLiteral("Blue"), QStringLiteral("Purple"), QStringLiteral("Gray")};
    if (tags.isEmpty())
        return {100, QStringLiteral("No Tags")};
    const qsizetype i = known.indexOf(tags.constFirst());
    return {i < 0 ? 50 : int(i), tags.constFirst()};
}

Group nameGroup(const QString &name)
{
    for (const QChar c : name.normalized(QString::NormalizationForm_D)) {
        if (c.isLetter())
            return {1, QString(c.toUpper())};
        if (c.isDigit())
            break;
    }
    return {0, QStringLiteral("#")};
}

static qsizetype stemLength(const QString &name, bool folder)
{
    if (folder)
        return name.size();
    const QString known = QMimeDatabase().suffixForFileName(name);   // "tar.gz"
    qsizetype dot = known.isEmpty() ? name.lastIndexOf(u'.') : name.size() - known.size() - 1;
    return dot > 0 ? dot : name.size();
}

QStringList batchNames(const QStringList &names, const QList<bool> &folders, const QVariantMap &o, const QDateTime &now)
{
    const auto text = [&o](const char *key) { return o.value(QLatin1StringView(key)).toString(); };
    const QString mode = text("mode"), style = text("style");
    const bool before = o.value(QStringLiteral("before")).toBool();
    QStringList out;
    qint64 number = std::max<qint64>(0, o.value(QStringLiteral("start"), 1).toLongLong());
    for (qsizetype i = 0; i < names.size(); ++i) {
        const QString &name = names.at(i);
        const qsizetype cut = stemLength(name, folders.value(i));
        QString stem = name.left(cut);
        const QString ext = name.mid(cut);
        if (mode == u"replace") {
            if (const QString find = text("find"); !find.isEmpty())
                stem.replace(find, text("with"));
        } else if (mode == u"add") {
            stem = before ? QString(text("text") + stem) : QString(stem + text("text"));
        } else if (mode == u"format") {
            const QString base = text("base");
            if (style == u"date") {   // the same for all of them: the second one gets a number
                const QString when = QLocale(QLocale::English).toString(now, QStringLiteral("yyyy-MM-dd 'at' h.mm.ss AP"));
                const QString one = base.isEmpty() ? when : before ? QString(when + u' ' + base) : QString(base + u' ' + when);
                stem = one;
                for (int n = 2; out.contains(stem + ext); ++n)
                    stem = one + u' ' + QString::number(n);
            } else {
                const QString n = style == u"counter" ? QStringLiteral("%1").arg(number, 5, 10, QLatin1Char('0')) : QString::number(number);
                stem = before ? QString(n + base) : QString(base + n);
                ++number;
            }
        }
        out.append(stem + ext);
    }
    return out;
}

} // namespace FinderUtil
