#include "finderutil.h"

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

} // namespace FinderUtil
