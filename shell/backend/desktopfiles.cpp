#include "desktopfiles.h"

#include <QDBusConnection>
#include <QDBusMessage>
#include <QDBusPendingCall>
#include <QDir>
#include <QFileInfo>
#include <QProcess>
#include <QStandardPaths>
#include <QUrl>

using namespace Qt::StringLiterals;

DesktopFiles::DesktopFiles(QObject *parent)
    : DesktopFiles(QStandardPaths::writableLocation(QStandardPaths::DesktopLocation), parent)
{
}

DesktopFiles::DesktopFiles(const QString &dir, QObject *parent)
    : QObject(parent), m_dir(dir)
{
}

DesktopFiles *DesktopFiles::create(QQmlEngine *, QJSEngine *)
{
    static auto *instance = new DesktopFiles;
    QJSEngine::setObjectOwnership(instance, QJSEngine::CppOwnership);
    return instance;
}

QString DesktopFiles::newFolder()
{
    for (int n = 1; n < 1000; ++n) {
        const QString path = m_dir + u"/"_s + (n == 1 ? tr("untitled folder") : tr("untitled folder %1").arg(n));
        if (!QFileInfo::exists(path))
            return QDir().mkpath(path) ? path : QString();
    }
    return {};
}

bool DesktopFiles::rename(const QString &path, const QString &name)
{
    const QFileInfo from(path);
    const QString to = from.absolutePath() + u'/' + name;
    if (name.trimmed().isEmpty() || name.contains(u'/') || name == u"." || name == u".." || !from.exists())
        return false;
    if (name == from.fileName())
        return true;
    return !QFileInfo::exists(to) && QDir().rename(path, to);
}

QStringList DesktopFiles::bringCommand(const QStringList &urls, bool copy, const QString &dir)
{
    QStringList files;
    for (const QString &u : urls) {
        const QString f = QUrl(u).toLocalFile();
        if (f.isEmpty())
            continue;
        const QFileInfo fi(f);
        const QString self = QDir::cleanPath(f);
        // already here, or a folder that holds the desktop
        if (!fi.exists() || QDir::cleanPath(fi.absolutePath()) == QDir::cleanPath(dir) || QString(QDir::cleanPath(dir) + u'/').startsWith(self + u'/'))
            continue;
        files << self;
    }
    if (files.isEmpty())
        return {};
    return (copy ? QStringList{u"cp"_s, u"-a"_s} : QStringList{u"mv"_s}) + QStringList{u"--no-clobber"_s, u"-t"_s, dir, u"--"_s} + files;
}

void DesktopFiles::bring(const QStringList &urls, bool copy)
{
    QStringList cmd = bringCommand(urls, copy, m_dir);
    if (cmd.isEmpty() || !QDir().mkpath(m_dir))
        return;
    auto *p = new QProcess(this);
    p->setStandardInputFile(QProcess::nullDevice());
    connect(p, &QProcess::finished, this, [this, p](int code) {
        if (code)
            qWarning("desktop drop: %s", p->readAllStandardError().trimmed().constData());
        p->deleteLater();
        Q_EMIT brought(code == 0);
    });
    p->start(cmd.takeFirst(), cmd);
}

void DesktopFiles::quickLook(const QStringList &urls, int index) const
{
    auto m = QDBusMessage::createMethodCall(u"org.shelf.QuickLook1"_s, u"/QuickLook"_s, u"org.shelf.QuickLook1"_s, u"Show"_s);
    m << urls << index;
    QDBusConnection::sessionBus().asyncCall(m);
}

void DesktopFiles::getInfo(const QStringList &urls) const
{
    auto m = QDBusMessage::createMethodCall(u"org.freedesktop.FileManager1"_s, u"/org/freedesktop/FileManager1"_s,
                                            u"org.freedesktop.FileManager1"_s, u"ShowItemProperties"_s);
    m << urls << QString();
    QDBusConnection::sessionBus().asyncCall(m);
}
