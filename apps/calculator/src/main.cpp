// shelf-calculator: Shelf's Calculator (macOS 27 Golden Gate). Engines in calcengine.* and progengine.*, UI in qml/.
#include <QCommandLineParser>
#include <QDBusConnection>
#include <QDBusMessage>
#include <QGuiApplication>
#include <QLocale>
#include <QQmlApplicationEngine>
#include <QQmlContext>
#include <QQuickStyle>
#include <QQuickWindow>

#include "providers.h"
#include "windowshadow.h"

using namespace Qt::StringLiterals;

namespace
{

// One Calculator window per session, like macOS: a second launch raises the running one.
class CalculatorService : public QObject
{
    Q_OBJECT
    Q_CLASSINFO("D-Bus Interface", "org.shelf.Calculator")
public:
    using QObject::QObject;
    QWindow *window = nullptr;
public Q_SLOTS:
    Q_SCRIPTABLE void Activate()
    {
        if (!window)
            return;
        window->show();
        window->raise();
        window->requestActivate();
    }
};

} // namespace

int main(int argc, char *argv[])
{
    QGuiApplication app(argc, argv);
    QGuiApplication::setApplicationName(u"shelf-calculator"_s);
    QGuiApplication::setApplicationDisplayName(u"Calculator"_s);
    QGuiApplication::setOrganizationDomain(u"shelf.org"_s);
    QGuiApplication::setDesktopFileName(u"org.shelf.calculator"_s);
    QQuickStyle::setStyle(u"Basic"_s);

    QCommandLineParser p;
    p.setApplicationDescription(u"Shelf Calculator"_s);
    p.addHelpOption();
    QCommandLineOption input(u"input"_s,
                             u"Type a key sequence at startup (testing): see CalcEngine::input and ProgEngine::input"_s,
                             u"keys"_s);
    QCommandLineOption cLocale(u"c-locale"_s, u"Use 1,234.5 separators instead of the system locale's"_s);
    QCommandLineOption mode(u"mode"_s, u"Start as basic, scientific or programmer and don't remember it (testing)"_s, u"mode"_s);
    p.addOption(input);
    p.addOption(mode);
    p.addOption(cLocale);
    p.process(app);

    auto bus = QDBusConnection::sessionBus();
    auto *service = new CalculatorService(&app);
    if (bus.isConnected() && !bus.registerService(u"org.shelf.Calculator"_s)) {
        auto msg = QDBusMessage::createMethodCall(u"org.shelf.Calculator"_s, u"/Calculator"_s, u"org.shelf.Calculator"_s,
                                                  u"Activate"_s);
        bus.call(msg, QDBus::Block, 2000);
        return 0;
    }
    bus.registerObject(u"/Calculator"_s, service, QDBusConnection::ExportScriptableSlots);

    const QLocale loc = p.isSet(cLocale) ? QLocale::c() : QLocale::system();
    // QLocale::c() has no group separator in toString(), but its groupSeparator() is ',' — what Calculator shows
    const QString groupSep = loc.groupSeparator().isEmpty() ? u","_s : loc.groupSeparator();
    const QString decimal = loc.decimalPoint().isEmpty() ? u"."_s : loc.decimalPoint();

    QQmlApplicationEngine engine;
    ShelfKit::registerImageProviders(&engine);
    engine.rootContext()->setContextProperty(u"initialInput"_s, p.value(input));
    engine.rootContext()->setContextProperty(u"initialMode"_s, p.value(mode));
    engine.rootContext()->setContextProperty(u"localeGroup"_s, groupSep);
    engine.rootContext()->setContextProperty(u"localeDecimal"_s, decimal);
    QObject::connect(&engine, &QQmlApplicationEngine::objectCreationFailed, &app,
                     [] { QCoreApplication::exit(1); }, Qt::QueuedConnection);
    engine.loadFromModule(u"ShelfCalculator"_s, u"Main"_s);
    if (engine.rootObjects().isEmpty())
        return 1;
    if (auto *w = qobject_cast<QWindow *>(engine.rootObjects().constFirst())) {
        service->window = w;
        new shelfapp::WindowShadow(w);
    }
    return app.exec();
}

#include "main.moc"
