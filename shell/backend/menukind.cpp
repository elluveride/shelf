#include "menukind.h"

#include <QFile>
#include <QFileInfo>
#include <QStringList>

#include <algorithm>

QString MenuKind::classify(const QString &appId, const QByteArray &cmdline)
{
    const QString id = appId.toLower();
    // "app.zen_browser.zen.org.shelf.music" from the Flatpak: KWin gives a sandbox only ids below its own (docs/music.md)
    if (id == u"org.shelf.music" || id.endsWith(u".org.shelf.music"))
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
    if (exe.startsWith(u'/') && QFile::exists(QFileInfo(exe).absolutePath() + QStringLiteral("/resources/app.asar")))
        return QStringLiteral("electron");
    return {};
}

QString MenuKind::forWindow(const QString &appId, qint64 pid)
{
    QByteArray cmdline;
    if (pid > 1) {
        QFile f(QStringLiteral("/proc/%1/cmdline").arg(pid));
        if (f.open(QIODevice::ReadOnly))
            cmdline = f.readAll();
    }
    return classify(appId, cmdline);
}
