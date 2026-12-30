#include "menukind.h"
#include "musicservice.h"

#include <QFile>
#include <QFileInfo>
#include <QDir>
#include <QRegularExpression>
#include <QStringList>

#include <algorithm>

// what an Electron app's folder has next to its executable: resources/app.asar, or the same unpacked (VS Code)
static bool electronFolder(const QString &dir)
{
    return QFile::exists(dir + u"/resources/app.asar") || QFile::exists(dir + u"/resources/app/package.json");
}

QString MenuKind::classify(const QString &appId, const QByteArray &cmdline, const QStringList &roots)
{
    const QString id = appId.toLower();
    // "app.zen_browser.zen.org.shelf.music" from the Flatpak: KWin gives a sandbox only ids below its own (docs/music.md)
    if (const QString service = MusicService::ofWindow(appId); !service.isEmpty() && (service != u"spotify" || MusicService::chosen() == service))
        return QStringLiteral("music");
    const auto has = [&id](std::initializer_list<const char16_t *> names) {
        return std::any_of(names.begin(), names.end(), [&id](const char16_t *n) { return id.contains(QStringView(n)); });
    };
    if (has({u"zen_browser", u"firefox", u"librewolf", u"waterfox", u"floorp"}) || id == u"zen" || id.startsWith(u"zen-"))
        return QStringLiteral("firefox");
    if (has({u"chromium", u"google-chrome", u"com.google.chrome", u"brave-browser", u"com.brave.browser", u"vivaldi",
             u"microsoft-edge", u"com.microsoft.edge"}))
        return QStringLiteral("chromium");
    // Electron: a system Electron ("/usr/lib/electron44/electron … app.asar"), or a bundled one, whose executable sits
    // next to resources/app.asar
    const QList<QByteArray> args = cmdline.split('\0');
    const QString exe = QString::fromLocal8Bit(args.value(0));
    if (QFileInfo(exe).fileName().startsWith(u"electron"))
        return QStringLiteral("electron");
    for (const QByteArray &a : args)
        if (a.endsWith(".asar"))
            return QStringLiteral("electron");
    if (exe.startsWith(u'/')) {
        const QString dir = QFileInfo(exe).path();
        if (roots.isEmpty() && electronFolder(QFileInfo(exe).canonicalPath()))   // canonical: /usr/bin/code is a link into its folder
            return QStringLiteral("electron");
        for (const QString &root : roots)   // a Flatpak's folder in the installation is what it sees as /app
            if (root.endsWith(u"/files") ? dir.startsWith(u"/app") && electronFolder(root + dir.mid(4)) : electronFolder(root + dir))
                return QStringLiteral("electron");
    }
    return {};
}

// A Flatpak's paths ("/app/extra/slack") mean its own file system: the process shows it, and where the kernel keeps it from us
// the app's folder in the installation, found by the name of its systemd scope, is the same /app.
QStringList MenuKind::rootsOf(qint64 pid, const QString &proc, const QStringList &installations)
{
    const QString p = proc + u'/' + QString::number(pid);
    QFile f(p + u"/cgroup");
    const QString group = pid > 1 && f.open(QIODevice::ReadOnly) ? QString::fromLatin1(f.readAll()) : QString();
    static const QRegularExpression scope(QStringLiteral("/app-flatpak-(.+)-\\d+\\.scope"));
    const auto m = scope.match(group);
    if (!m.hasMatch() && !QFile::exists(p + u"/root/.flatpak-info"))
        return {};
    QStringList roots{p + u"/root"};
    if (m.hasMatch()) {
        QString id = m.captured(1);
        id.replace(QLatin1String("\\x2d"), QLatin1String("-"));
        for (const QString &dir : installations)
            roots << dir + u"/app/" + id + u"/current/active/files";
    }
    return roots;
}

QString MenuKind::forWindow(const QString &appId, qint64 pid)
{
    QByteArray cmdline;
    if (pid > 1) {
        QFile f(QStringLiteral("/proc/%1/cmdline").arg(pid));
        if (f.open(QIODevice::ReadOnly))
            cmdline = f.readAll();
    }
    return classify(appId, cmdline, rootsOf(pid));
}
