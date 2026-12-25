// xdg-desktop-portal-shelf: Shelf's xdg-desktop-portal backend (IDEA.md 6.x "Open/Save portal"; M4 gate "no KDE
// UI reachable from any Shelf surface"). D-Bus service org.freedesktop.impl.portal.desktop.shelf, object
// /org/freedesktop/portal/desktop; session/xdg-desktop-portal/KDE-portals.conf (Shelf session only) routes the
// interfaces implemented here to it and leaves the UI-less rest on the kde backend.
//   xdg-desktop-portal-shelf [--replace]
//   xdg-desktop-portal-shelf --demo open|open-multiple|open-folder|save|save-files [--folder DIR] [--name NAME]
//       shows one panel without D-Bus and prints the results (screenshots, smoke tests)
#include <QCommandLineParser>
#include <QDBusConnection>
#include <QDBusConnectionInterface>
#include <QDir>
#include <QGuiApplication>
#include <QQmlEngineExtensionPlugin>
#include <QQuickStyle>
#include <QTimer>
#include <cstdio>

#include "dialogs.h"
#include "filechooser.h"
#include "heap.h"
#include "panelhost.h"
#include "panelrequest.h"

Q_IMPORT_QML_PLUGIN(ShelfFinderPlugin)

using namespace Qt::StringLiterals;

static const QString kService = u"org.freedesktop.impl.portal.desktop.shelf"_s;
static const QString kPath = u"/org/freedesktop/portal/desktop"_s;

static FileChooser::Request demoRequest(const QString &kind, const QString &folder, const QString &name)
{
    FileChooser::Request r;
    r.mode = kind.startsWith(u"save-files"_s) ? FileChooser::Mode::SaveFiles
           : kind.startsWith(u"save"_s)       ? FileChooser::Mode::Save
                                              : FileChooser::Mode::Open;
    r.title = r.mode == FileChooser::Mode::Open ? u"Open"_s : u"Save"_s;
    r.multiple = kind == u"open-multiple"_s;
    r.directory = kind == u"open-folder"_s;
    if (!folder.isEmpty())
        r.currentFolder = QUrl::fromLocalFile(QDir(folder).absolutePath());
    if (r.mode != FileChooser::Mode::SaveFiles && !r.directory) {
        r.filters = {{u"Images"_s, {{0, u"*.png"_s}, {0, u"*.jpg"_s}, {1, u"image/webp"_s}}},
                     {u"Text Documents"_s, {{1, u"text/plain"_s}}},
                     {u"All Files"_s, {{0, u"*"_s}}}};
        r.currentFilter = r.mode == FileChooser::Mode::Save ? 0 : 2;
        r.choices = {{u"encoding"_s, u"Encoding"_s, {{u"utf8"_s, u"Unicode (UTF-8)"_s}, {u"latin1"_s, u"Western (ISO Latin 1)"_s}}, u"utf8"_s},
                     {u"strip"_s, u"Remove location data"_s, {}, u"true"_s}};
    }
    if (r.mode == FileChooser::Mode::Save)
        r.currentName = name.isEmpty() ? u"Untitled.png"_s : name;
    if (r.mode == FileChooser::Mode::SaveFiles)
        r.files = {u"photo-1.jpg"_s, u"photo-2.jpg"_s};
    return r;
}

int main(int argc, char *argv[])
{
    // D-Bus also starts the backend on buses without a display (a test's dbus-run-session, an SSH login). Qt aborts there,
    // one core dump per caller.
    if (!qEnvironmentVariableIsSet("WAYLAND_DISPLAY") && !qEnvironmentVariableIsSet("WAYLAND_SOCKET")
        && !qEnvironmentVariableIsSet("DISPLAY") && !qEnvironmentVariableIsSet("QT_QPA_PLATFORM")) {
        qWarning("xdg-desktop-portal-shelf: no display, not starting");
        return 1;
    }
    ShelfKit::Heap::configure();
    QGuiApplication app(argc, argv);
    QGuiApplication::setApplicationName(u"xdg-desktop-portal-shelf"_s);
    QGuiApplication::setApplicationDisplayName(u"Shelf"_s);
    QGuiApplication::setOrganizationDomain(u"shelf.org"_s);
    QGuiApplication::setDesktopFileName(u"org.shelf.portal"_s);
    QGuiApplication::setQuitOnLastWindowClosed(false);
    QQuickStyle::setStyle(u"Basic"_s);

    QCommandLineParser p;
    p.setApplicationDescription(u"Shelf xdg-desktop-portal backend"_s);
    p.addHelpOption();
    QCommandLineOption replace(u"replace"_s, u"Replace a running instance"_s);
    QCommandLineOption demo(u"demo"_s, u"Show one panel without D-Bus: open, open-multiple, open-folder, save, save-files"_s, u"kind"_s);
    QCommandLineOption folder(u"folder"_s, u"Start folder for --demo"_s, u"dir"_s);
    QCommandLineOption name(u"name"_s, u"Suggested name for --demo save"_s, u"name"_s);
    QCommandLineOption expanded(u"collapsed"_s, u"--demo save: start with the browser collapsed"_s);
    p.addOptions({replace, demo, folder, name, expanded});
    p.process(app);

    QmlPanelHost host;

    if (p.isSet(demo)) {
        if (!host.load())
            return 1;
        auto *request = new PanelRequest(demoRequest(p.value(demo), p.value(folder), p.value(name)), u"org.shelf.portal.demo"_s, &app);
        request->setSaveExpanded(!p.isSet(expanded));
        QObject::connect(request, &PanelRequest::done, &app, [](uint response, const QVariantMap &results) {
            std::fprintf(stdout, "response %u uris %s current_filter %d choices %d\n", response,
                         qPrintable(results.value(u"uris"_s).toStringList().join(u' ')),
                         int(results.contains(u"current_filter"_s)), int(results.contains(u"choices"_s)));
            std::fflush(stdout);
            QTimer::singleShot(0, qApp, &QCoreApplication::quit);
        });
        host.showFilePanel(request, {}, false);
        return app.exec();
    }

    auto bus = QDBusConnection::sessionBus();
    auto *root = new QObject(&app);
    new FileChooserPortal(root, &host);
    Dialogs::install(root, &host);
    if (!bus.registerObject(kPath, root, QDBusConnection::ExportAdaptors)) {
        std::fprintf(stderr, "xdg-desktop-portal-shelf: cannot export %s\n", qPrintable(kPath));
        return 1;
    }
    const auto flags = p.isSet(replace) ? QDBusConnectionInterface::ReplaceExistingService : QDBusConnectionInterface::DontQueueService;
    const auto reply = bus.interface()->registerService(kService, flags, QDBusConnectionInterface::AllowReplacement);
    if (!reply.isValid() || reply.value() != QDBusConnectionInterface::ServiceRegistered) {
        std::fprintf(stderr, "xdg-desktop-portal-shelf: %s is already taken\n", qPrintable(kService));
        return 1;
    }
    QObject::connect(bus.interface(), &QDBusConnectionInterface::serviceUnregistered, &app, [](const QString &s) {
        if (s == kService)
            QCoreApplication::quit();   // replaced
    });
    // the name goes up before the QML loads (D-Bus activation waits on it); calls are only dispatched once the
    // event loop runs, after the load
    if (!host.load()) {
        // 3 = "the panels don't load": systemd doesn't restart us but starts shelf-portal-relay (KDE's dialogs)
        std::fprintf(stderr, "xdg-desktop-portal-shelf: QML failed to load, handing over to shelf-portal-relay\n");
        return 3;
    }
    std::fprintf(stderr, "xdg-desktop-portal-shelf: ready\n");
    return app.exec();
}
