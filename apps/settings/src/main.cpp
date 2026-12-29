// shelf-settings: Shelf's System Settings (macOS 27 Golden Gate look). QML UI on ShelfKit; see apps/settings/qml.
#include <QApplication>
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
#include <cstdio>

#include <KWindowEffects>
#include <KWindowShadow>
#include <QPainterPath>
#include <QRegion>

#include "iconchooser.h"
#include "providers.h"
#include "windowshadow.h"

using namespace Qt::StringLiterals;
namespace t = shelf::tokens;

namespace
{

// KWin blurs what is behind the sidebar while it lets a little of it through (Sidebar.qml); its left corners are round.
class SidebarBlur : public QObject
{
    Q_OBJECT
public:
    explicit SidebarBlur(QWindow *w)
        : QObject(w), m_window(w)
    {
        connect(w, SIGNAL(sidebarGlassChanged()), this, SLOT(update()));
        connect(w, &QWindow::heightChanged, this, &SidebarBlur::update);
        connect(w, &QWindow::visibleChanged, this, &SidebarBlur::update);
        update();
    }
private Q_SLOTS:
    void update()
    {
        if (!m_window->isVisible())
            return;
        const qreal r = shelf::tokens::windowRadius, width = m_window->property("sidebarWidth").toReal();
        QPainterPath path;
        path.addRoundedRect(QRectF(0, 0, width + 2 * r, m_window->height()), r, r);
        const QRegion shape = QRegion(path.toFillPolygon().toPolygon()) & QRect(0, 0, qRound(width), m_window->height());
        KWindowEffects::enableBlurBehind(m_window, m_window->property("sidebarGlass").toBool(), shape);
    }

private:
    QWindow *m_window;
};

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

int s_warnings = 0;
QtMessageHandler s_previousHandler = nullptr;
void countWarnings(QtMsgType type, const QMessageLogContext &ctx, const QString &msg)
{
    // QML/JS warnings only (binding errors, TypeErrors, failed loads); platform noise from the offscreen run
    // (no KWin shadow, QProcess at quit) doesn't count
    const QLatin1StringView category(ctx.category ? ctx.category : "");
    const bool qml = msg.contains(u".qml"_s) || msg.contains(u"qrc:"_s) || msg.contains(u".js:"_s)
        || category.startsWith(QLatin1StringView("qml")) || category.startsWith(QLatin1StringView("js"))
        || category.startsWith(QLatin1StringView("qt.qml"));
    if (type != QtDebugMsg && type != QtInfoMsg && qml) {
        ++s_warnings;
        fprintf(stderr, "WARNING: %s\n", qPrintable(msg));   // stderr even when Qt would log to the journal
    }
    s_previousHandler(type, ctx, msg);
}

} // namespace

int main(int argc, char *argv[])
{
    if (argc > 1 && qstrcmp(argv[1], "--read-picture") == 0)
        return IconChooser::readPicture(argc, argv);
    QApplication app(argc, argv);   // KDE's platform theme hands only these the portal's file panel (choosing a picture, importing a VPN)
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
    QCommandLineOption tour(u"tour"_s, u"Smoke test: open every pane once, then quit; exit 3 on any QML warning."_s);
    p.addOption(tour);
    p.addPositionalArgument(u"link"_s, u"x-shelf-settings://<pane>[#<setting>]"_s, u"[link]"_s);
    p.process(app);
    const QString link = p.positionalArguments().value(0);
    const bool asked = p.isSet(pane) || !link.isEmpty();
    const bool touring = p.isSet(tour);
    if (touring)
        s_previousHandler = qInstallMessageHandler(countWarnings);
    const QString initialPane = p.isSet(pane) ? p.value(pane) : !link.isEmpty() ? link : u"appearance"_s;

    auto bus = QDBusConnection::sessionBus();
    auto *service = new SettingsService(&app);
    if (!touring && bus.isConnected() && !bus.registerService(u"org.shelf.Settings"_s)) {
        auto msg = QDBusMessage::createMethodCall(u"org.shelf.Settings"_s, u"/Settings"_s, u"org.shelf.Settings"_s, u"ShowPane"_s);
        msg << (asked ? initialPane : QString());
        bus.call(msg, QDBus::Block, 2000);
        return 0;
    }
    bus.registerObject(u"/Settings"_s, service, QDBusConnection::ExportScriptableSlots);

    QQmlApplicationEngine engine;
    ShelfKit::registerImageProviders(&engine);
    engine.rootContext()->setContextProperty(u"initialPane"_s, initialPane);
    engine.rootContext()->setContextProperty(u"tour"_s, touring);
    QObject::connect(&engine, &QQmlApplicationEngine::objectCreationFailed, &app,
                     [] { QCoreApplication::exit(1); }, Qt::QueuedConnection);
    engine.loadFromModule(u"ShelfSettings"_s, u"Main"_s);
    if (engine.rootObjects().isEmpty())
        return 1;
    service->root = engine.rootObjects().constFirst();
    if (auto *w = qobject_cast<QWindow *>(service->root)) {
        new ShelfWindowShadow::WindowShadow(w);
        new SidebarBlur(w);
    }
    const int rc = app.exec();
    if (touring && s_warnings > 0) {
        fprintf(stderr, "shelf-settings --tour: %d warning(s)\n", s_warnings);
        return 3;
    }
    return rc;
}

#include "main.moc"
