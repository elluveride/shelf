// shelf-finder: Shelf's Finder (IDEA.md 6.1, macOS 27 Golden Gate look). QML UI on ShelfKit (apps/finder/qml),
// KIO for listing, file operations and thumbnails. One process per session: a second launch hands its location
// to the running instance over D-Bus (org.shelf.Finder), which opens it in a new window.
//   shelf-finder [--view icons|list|columns|gallery] [URL|path]
#include <QCommandLineParser>
#include <QDBusConnection>
#include <QDBusMessage>
#include <QDir>
#include <QGuiApplication>
#include <QQmlApplicationEngine>
#include <QQmlEngineExtensionPlugin>
#include <QQmlContext>
#include <QQuickStyle>
#include <QQuickWindow>
#include <KWindowSystem>

#include "fileops.h"
#include "../../common/phonestate.h"
#include "menuexport.h"
#include "providers.h"
#include "thumbnails.h"
#include "windowshadow.h"

Q_IMPORT_QML_PLUGIN(ShelfFinderPlugin)

using namespace Qt::StringLiterals;

namespace
{

QString normalise(const QString &arg)
{
    if (arg.isEmpty())
        return {};
    if (arg.contains(u":/"_s) || arg.endsWith(u':'))
        return arg.endsWith(u':') ? arg + u'/' : arg;   // "trash:" -> "trash:/"
    return QUrl::fromLocalFile(QDir::current().absoluteFilePath(arg)).toString();
}

class FinderService : public QObject
{
    Q_OBJECT
    Q_CLASSINFO("D-Bus Interface", "org.shelf.Finder")
public:
    using QObject::QObject;
    QObject *root = nullptr;
public Q_SLOTS:
    // Opens `url` (empty: home, or just raise the frontmost window if one exists) in `view` (empty: remembered).
    Q_SCRIPTABLE void Open(const QString &url, const QString &view)
    {
        if (root)
            QMetaObject::invokeMethod(root, "open", Q_ARG(QVariant, url), Q_ARG(QVariant, view));
    }
    // Open with the launcher's xdg-activation token (a Dock click hands its token to the second process, which
    // passes it on here): without it KWin may refuse to focus the raised window.
    Q_SCRIPTABLE void OpenActivated(const QString &url, const QString &view, const QString &token)
    {
        if (!token.isEmpty())
            KWindowSystem::setCurrentXdgActivationToken(token);
        Open(url, view);
    }
    // "Show in Finder": opens the containing folder with the item selected.
    Q_SCRIPTABLE void ShowItem(const QString &url)
    {
        if (root)
            QMetaObject::invokeMethod(root, "showItem", Q_ARG(QVariant, url));
    }
    // Help > Finder Help in the menu bar while the desktop is in front
    Q_SCRIPTABLE void Help()
    {
        if (root)
            QMetaObject::invokeMethod(root, "help");
    }
    // Get Info windows only (the desktop's icons)
    Q_SCRIPTABLE void GetInfo(const QStringList &urls)
    {
        for (const QString &u : urls)
            if (root)
                QMetaObject::invokeMethod(root, "getInfo", Q_ARG(QVariant, u));
    }
};

// org.freedesktop.FileManager1: "Show in folder" from other apps (and the Dock stack's Show in Finder) lands here.
class FileManager1 : public QObject
{
    Q_OBJECT
    Q_CLASSINFO("D-Bus Interface", "org.freedesktop.FileManager1")
public:
    explicit FileManager1(FinderService *finder) : QObject(finder), m_finder(finder) {}
public Q_SLOTS:
    Q_SCRIPTABLE void ShowFolders(const QStringList &uris, const QString &)
    {
        for (const QString &u : uris)
            m_finder->Open(u, QString());
    }
    Q_SCRIPTABLE void ShowItems(const QStringList &uris, const QString &)
    {
        for (const QString &u : uris)
            m_finder->ShowItem(u);
    }
    Q_SCRIPTABLE void ShowItemProperties(const QStringList &uris, const QString &)
    {
        for (const QString &u : uris)
            if (m_finder->root)
                QMetaObject::invokeMethod(m_finder->root, "getInfo", Q_ARG(QVariant, u));
    }

private:
    FinderService *m_finder;
};

// QML calls Shadow.attach(window) for each Finder window it creates.
class ShadowHelper : public QObject
{
    Q_OBJECT
public:
    using QObject::QObject;
    Q_INVOKABLE void attach(QObject *window)
    {
        if (auto *w = qobject_cast<QWindow *>(window))
            new ShelfWindowShadow(w);
    }
};

} // namespace

int main(int argc, char *argv[])
{
    QGuiApplication app(argc, argv);
    QGuiApplication::setApplicationName(u"shelf-finder"_s);
    QGuiApplication::setApplicationDisplayName(u"Finder"_s);
    QGuiApplication::setOrganizationDomain(u"shelf.org"_s);
    QGuiApplication::setDesktopFileName(u"org.shelf.finder"_s);
    QGuiApplication::setQuitOnLastWindowClosed(true);
    QQuickStyle::setStyle(u"Basic"_s);

    QCommandLineParser p;
    p.setApplicationDescription(u"Shelf Finder"_s);
    p.addHelpOption();
    QCommandLineOption view(u"view"_s, u"View for the window: icons, list, columns or gallery"_s, u"view"_s);
    QCommandLineOption select(u"select"_s, u"Show the given item selected in its folder (Show in Finder)"_s);
    QCommandLineOption info(u"info"_s, u"Show Get Info for the given items, without a Finder window"_s);
    QCommandLineOption helpWindow(u"show-help"_s, u"Show Finder Help, without a Finder window"_s);
    p.addOption(helpWindow);
    p.addOption(info);
    p.addOption(view);
    p.addOption(select);
    p.addPositionalArgument(u"location"_s, u"Folder path or URL (file, trash:/, applications:/, ...)"_s);
    p.process(app);
    const QString location = normalise(p.positionalArguments().value(0));
    const QString initialView = p.value(view);
    const bool showItem = p.isSet(select) && !location.isEmpty();

    QStringList infoUrls;
    if (p.isSet(info))
        for (const QString &a : p.positionalArguments())
            infoUrls << normalise(a);

    auto bus = QDBusConnection::sessionBus();
    auto *service = new FinderService(&app);
    if (bus.isConnected() && !bus.registerService(u"org.shelf.Finder"_s)) {
        auto msg = p.isSet(helpWindow)
            ? QDBusMessage::createMethodCall(u"org.shelf.Finder"_s, u"/Finder"_s, u"org.shelf.Finder"_s, u"Help"_s)
            : !infoUrls.isEmpty()
            ? QDBusMessage::createMethodCall(u"org.shelf.Finder"_s, u"/Finder"_s, u"org.shelf.Finder"_s, u"GetInfo"_s) << infoUrls
            : showItem
            ? QDBusMessage::createMethodCall(u"org.shelf.Finder"_s, u"/Finder"_s, u"org.shelf.Finder"_s, u"ShowItem"_s) << location
            : QDBusMessage::createMethodCall(u"org.shelf.Finder"_s, u"/Finder"_s, u"org.shelf.Finder"_s, u"OpenActivated"_s)
                  << location << initialView << qEnvironmentVariable("XDG_ACTIVATION_TOKEN");
        bus.call(msg, QDBus::Block, 3000);
        return 0;
    }
    bus.registerObject(u"/Finder"_s, service, QDBusConnection::ExportScriptableSlots);
    // best effort: another file manager may already own the freedesktop name
    bus.registerObject(u"/org/freedesktop/FileManager1"_s, new FileManager1(service), QDBusConnection::ExportScriptableSlots);
    bus.registerService(u"org.freedesktop.FileManager1"_s);

    auto *menuBar = new MenuExport(&app);   // the menu bar for Shelf's global menu (one per process)
    qmlRegisterSingletonInstance("ShelfFinderMenu", 1, 0, "MenuExport", menuBar);   // own URI: ShelfFinder is the compiled module
    ThumbnailManager::instance();   // created on the GUI thread, before the image reader thread asks for it
    QQmlApplicationEngine engine;
    ShelfKit::registerImageProviders(&engine);
    engine.addImageProvider(u"thumb"_s, new ThumbnailProvider);
    ShadowHelper shadow;
    engine.rootContext()->setContextProperty(u"Shadow"_s, &shadow);
    engine.rootContext()->setContextProperty(u"initialLocation"_s, location);
    engine.rootContext()->setContextProperty(u"initialView"_s, initialView);
    engine.rootContext()->setContextProperty(u"initialSelect"_s, showItem);
    engine.rootContext()->setContextProperty(u"initialInfo"_s, infoUrls);
    engine.rootContext()->setContextProperty(u"initialHelp"_s, p.isSet(helpWindow));
    QObject::connect(&engine, &QQmlApplicationEngine::objectCreationFailed, &app,
                     [] { QCoreApplication::exit(1); }, Qt::QueuedConnection);
    engine.loadFromModule(u"ShelfFinder"_s, u"Main"_s);
    if (engine.rootObjects().isEmpty())
        return 1;
    service->root = engine.rootObjects().constFirst();
    // the desktop's files belong to Finder, too: one Undo for both
    if (auto *ops = engine.singletonInstance<FileOps *>(u"ShelfFinder"_s, u"FileOps"_s)) {
        ops->setPeer(u"org.shelf.Shell"_s);
        ops->setPhone(new PhoneState(ops));
    }
    return app.exec();
}

#include "main.moc"
