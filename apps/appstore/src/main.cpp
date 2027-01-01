// shelf-appstore: Shelf's App Store (macOS 27 Golden Gate layout, IDEA.md 6.7). Flathub through libflatpak, Arch through PackageKit, the AUR;
// catalog, state machine and backends in src/, UI in qml/.
#include <QCommandLineParser>
#include <QDBusConnection>
#include <QDBusMessage>
#include <QGuiApplication>
#include <QQmlApplicationEngine>
#include <QQmlContext>
#include <QQuickStyle>
#include <QQuickWindow>
#include <QTimer>
#include <QtQml/QQmlExtensionPlugin>

#include "aurbackend.h"
#include "fakebackend.h"
#include "flatpakbackend.h"
#include "imagecache.h"
#include "packagekitbackend.h"
#include "providers.h"
#include "store.h"
#include "windowshadow.h"

Q_IMPORT_QML_PLUGIN(ShelfAppStorePlugin)

using namespace Qt::StringLiterals;

namespace
{

// One App Store window per session: a second launch hands its --page to the running one.
class AppStoreService : public QObject
{
    Q_OBJECT
    Q_CLASSINFO("D-Bus Interface", "org.shelf.AppStore")
public:
    using QObject::QObject;
    QObject *root = nullptr;
public Q_SLOTS:
    Q_SCRIPTABLE void ShowPage(const QString &page)
    {
        if (!root)
            return;
        if (!page.isEmpty())
            QMetaObject::invokeMethod(root, "openPage", Q_ARG(QVariant, page));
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
    QGuiApplication::setApplicationName(u"shelf-appstore"_s);
    QGuiApplication::setApplicationDisplayName(u"App Store"_s);
    QGuiApplication::setOrganizationDomain(u"shelf.org"_s);
    QGuiApplication::setDesktopFileName(u"org.shelf.appstore"_s);
    QQuickStyle::setStyle(u"Basic"_s);

    QCommandLineParser p;
    p.setApplicationDescription(u"Shelf App Store"_s);
    p.addHelpOption();
    QCommandLineOption page(u"page"_s,
                            u"Open a page: discover, create, work, play, develop, categories, category:<Name>, arch, aur, updates, "
                            "search:<text>, app:<flatpak id>, app:arch:<package>, app:aur:<package>"_s,
                            u"page"_s);
    QCommandLineOption demo(u"demo"_s, u"In-memory demo backend: nothing is installed or removed (testing)"_s);
    QCommandLineOption offline(u"offline"_s, u"Don't refresh AppStream metadata from the network"_s);
    QCommandLineOption quitAfter(u"quit-after"_s, u"Quit after <ms> (testing)"_s, u"ms"_s);
    QCommandLineOption dark(u"dark"_s, u"Force Dark appearance"_s);
    QCommandLineOption light(u"light"_s, u"Force Light appearance"_s);
    QCommandLineOption standalone(u"standalone"_s, u"Don't hand off to a running App Store (testing)"_s);
    p.addOptions({page, demo, offline, quitAfter, dark, light, standalone});
    p.process(app);
    const QString initialPage = p.isSet(page) ? p.value(page) : u"discover"_s;

    auto bus = QDBusConnection::sessionBus();
    auto *service = new AppStoreService(&app);
    if (!p.isSet(standalone) && bus.isConnected()) {
        if (!bus.registerService(u"org.shelf.AppStore"_s)) {
            auto msg = QDBusMessage::createMethodCall(u"org.shelf.AppStore"_s, u"/AppStore"_s, u"org.shelf.AppStore"_s,
                                                      u"ShowPage"_s);
            msg << (p.isSet(page) ? initialPage : QString());
            bus.call(msg, QDBus::Block, 2000);
            return 0;
        }
        bus.registerObject(u"/AppStore"_s, service, QDBusConnection::ExportScriptableSlots);
    }

    appstore::PackageBackend *backend = nullptr;
    if (p.isSet(demo)) {
        auto *fake = new appstore::FakeBackend(&app);
        fake->setAutoRun(250);
        fake->setAppstreamRoots(appstore::FlatpakBackend::defaultAppstreamRoots());   // real catalog, fake installs
        // a couple of installed apps, one with an update, so Open/Update/Update All have something to show
        fake->setInstalled({{u"org.gimp.GIMP"_s, u"app/org.gimp.GIMP/x86_64/stable"_s, u"flathub"_s, u"user"_s,
                             u"3.0.4"_s, 0, true},
                            {u"org.example.Paint"_s, u"app/org.example.Paint/x86_64/stable"_s, u"flathub"_s, u"user"_s,
                             u"1.0"_s, 0, true},
                            {u"org.mozilla.firefox"_s, u"app/org.mozilla.firefox/x86_64/stable"_s, u"flathub"_s,
                             u"user"_s, QString(), 0, false}});
        backend = fake;
    } else {
        backend = new appstore::FlatpakBackend(&app);
    }
    auto *store = new appstore::Store(backend, &app);
    if (!p.isSet(demo)) {   // the demo must not reach the real package manager
        store->setPackageKit(new appstore::PackageKitBackend(&app));
        store->setAur(new appstore::AurBackend(&app));
    }
    store->loadFeatured(u":/appstore/featured.json"_s);

    QQmlApplicationEngine engine;
    ShelfKit::registerImageProviders(&engine);
    appstore::ImageCacheFactory images;
    engine.setNetworkAccessManagerFactory(&images);
    engine.rootContext()->setContextProperty(u"store"_s, store);
    engine.rootContext()->setContextProperty(u"initialPage"_s, initialPage);
    engine.rootContext()->setContextProperty(u"forcedAppearance"_s,
                                             p.isSet(dark) ? u"dark"_s : p.isSet(light) ? u"light"_s : QString());
    QObject::connect(&engine, &QQmlApplicationEngine::objectCreationFailed, &app,
                     [] { QCoreApplication::exit(1); }, Qt::QueuedConnection);
    engine.loadFromModule(u"ShelfAppStore"_s, u"Main"_s);
    if (engine.rootObjects().isEmpty())
        return 1;
    service->root = engine.rootObjects().constFirst();
    if (auto *w = qobject_cast<QWindow *>(service->root))
        new shelfapp::WindowShadow(w);

    const bool noRefresh = p.isSet(offline) || p.isSet(demo) || qEnvironmentVariableIsSet("SHELF_APPSTORE_OFFLINE");
    store->start(!noRefresh);
    if (p.isSet(quitAfter))
        QTimer::singleShot(p.value(quitAfter).toInt(), &app, &QCoreApplication::quit);
    return app.exec();
}

#include "main.moc"
