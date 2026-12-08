// shelf-settings: Shelf's System Settings (macOS 27 Golden Gate look). QML UI on ShelfKit; see apps/settings/qml.
#include <QCommandLineParser>
#include <QDBusConnection>
#include <QDBusMessage>
#include <QGuiApplication>
#include <QPainter>
#include <QQmlApplicationEngine>
#include <QQmlContext>
#include <QQuickStyle>
#include <QQuickWindow>
#include <QStyleHints>

#include <cmath>

#include <KWindowShadow>

#include "providers.h"
#include "windowshadow.h"

using namespace Qt::StringLiterals;
namespace t = shelf::tokens;

namespace
{

// One System Settings window per session, like macOS: a second launch hands its --pane to the running one.
class SettingsService : public QObject
{
    Q_OBJECT
    Q_CLASSINFO("D-Bus Interface", "org.shelf.Settings")
public:
    using QObject::QObject;
    QObject *root = nullptr;
public Q_SLOTS:
    Q_SCRIPTABLE void ShowPane(const QString &pane)
    {
        if (!root)
            return;
        if (!pane.isEmpty())
            QMetaObject::invokeMethod(root, "openPane", Q_ARG(QVariant, pane));
        if (auto *w = qobject_cast<QWindow *>(root)) {
            w->show();
            w->raise();
            w->requestActivate();
        }
    }
};

} // namespace

int main(int argc, char *argv[])
{
    QGuiApplication app(argc, argv);
    QGuiApplication::setApplicationName(u"shelf-settings"_s);
    QGuiApplication::setApplicationDisplayName(u"System Settings"_s);
    QGuiApplication::setOrganizationDomain(u"shelf.org"_s);
    QGuiApplication::setDesktopFileName(u"org.shelf.settings"_s);
    QQuickStyle::setStyle(u"Basic"_s);   // popups use QtQuick.Controls.Basic; never an unknown env style

    QCommandLineParser p;
    p.setApplicationDescription(u"Shelf System Settings"_s);
    p.addHelpOption();
    QCommandLineOption pane(u"pane"_s, u"Open a pane: appearance, desktop-dock, wallpaper, general, general/about, displays, sound, wifi, …"_s, u"id"_s);
    p.addOption(pane);
    p.process(app);
    const QString initialPane = p.isSet(pane) ? p.value(pane) : u"appearance"_s;

    auto bus = QDBusConnection::sessionBus();
    auto *service = new SettingsService(&app);
    if (bus.isConnected() && !bus.registerService(u"org.shelf.Settings"_s)) {
        auto msg = QDBusMessage::createMethodCall(u"org.shelf.Settings"_s, u"/Settings"_s, u"org.shelf.Settings"_s, u"ShowPane"_s);
        msg << (p.isSet(pane) ? initialPane : QString());
        bus.call(msg, QDBus::Block, 2000);
        return 0;
    }
    bus.registerObject(u"/Settings"_s, service, QDBusConnection::ExportScriptableSlots);

    QQmlApplicationEngine engine;
    ShelfKit::registerImageProviders(&engine);
    engine.rootContext()->setContextProperty(u"initialPane"_s, initialPane);
    QObject::connect(&engine, &QQmlApplicationEngine::objectCreationFailed, &app,
                     [] { QCoreApplication::exit(1); }, Qt::QueuedConnection);
    engine.loadFromModule(u"ShelfSettings"_s, u"Main"_s);
    if (engine.rootObjects().isEmpty())
        return 1;
    service->root = engine.rootObjects().constFirst();
    if (auto *w = qobject_cast<QWindow *>(service->root))
        new ShelfWindowShadow::WindowShadow(w);
    return app.exec();
}

#include "main.moc"
