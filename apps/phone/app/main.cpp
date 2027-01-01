// shelf-phone: the apps Phone, Messages and Phone Mirroring (docs/phone.md), three windows of one program, each a process of its own.
//   shelf-phone                          connect a phone, see how it is, choose what it may do here
//   shelf-phone --messages [--thread N]  its texts
//   shelf-phone --screen                 its screen (Mirror.qml)
// All only talk to shelf-phone-link, which owns the connection.
#include <QApplication>
#include <QCommandLineParser>
#include <QDBusConnection>
#include <QDBusMessage>
#include <QQmlApplicationEngine>
#include <QQuickImageProvider>
#include <QQuickStyle>
#include <QQuickWindow>
#include <QTimer>
#include <QUrl>
#include <QtQml/QQmlExtensionPlugin>

#include <Prison/Barcode>

#include <sys/prctl.h>

#include "client.h"
#include "providers.h"
#include "texts.h"
#include "windowshadow.h"

Q_IMPORT_QML_PLUGIN(ShelfPhonePlugin)

using namespace Qt::StringLiterals;

namespace
{
class QrCode : public QQuickImageProvider
{
public:
    QrCode() : QQuickImageProvider(QQuickImageProvider::Image) {}
    QImage requestImage(const QString &id, QSize *size, const QSize &wanted) override
    {
        auto code = Prison::Barcode::create(Prison::QRCode);
        code->setData(QUrl::fromPercentEncoding(id.toUtf8()));
        code->setBackgroundColor(Qt::white);
        code->setForegroundColor(Qt::black);
        const QSize s = wanted.isEmpty() ? QSize(440, 440) : wanted;
        const QImage i = code->toImage(s);
        if (size)
            *size = i.size();
        return i;
    }
};

// One window of each kind in a session: a second start brings the first one forward
class Window : public QObject
{
    Q_OBJECT
    Q_CLASSINFO("D-Bus Interface", "org.shelf.PhoneWindow")
public:
    using QObject::QObject;
    QWindow *window = nullptr;
    Texts *texts = nullptr;
public Q_SLOTS:
    Q_SCRIPTABLE void Activate(const QString &thread)
    {
        if (texts && !thread.isEmpty() && thread.size() <= 32)
            texts->open(thread);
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
    if (!qEnvironmentVariableIsSet("SHELF_CRASH_TAG"))
        prctl(PR_SET_DUMPABLE, 0);   // a crash must not write texts to the disk
    QApplication app(argc, argv);    // the portal's file panel needs more than a QGuiApplication
    QGuiApplication::setApplicationName(u"shelf-phone"_s);
    QGuiApplication::setOrganizationDomain(u"shelf.org"_s);
    QCommandLineParser p;
    p.setApplicationDescription(u"Your phone on this computer"_s);
    p.addHelpOption();
    const QCommandLineOption messages(u"messages"_s, u"Show the phone's texts"_s), thread(u"thread"_s, u"Open this conversation"_s, u"id"_s), grab(u"grab"_s, u"Save the window to this PNG and quit (tests)"_s, u"png"_s);
    const QCommandLineOption screen(u"screen"_s, u"Show the phone's screen"_s);
    p.addOptions({messages, thread, screen, grab});
    p.process(app);
    const bool texts = p.isSet(messages), mirror = !texts && p.isSet(screen);
    const QString name = texts ? u"org.shelf.Messages"_s : mirror ? u"org.shelf.PhoneScreen"_s : u"org.shelf.PhoneApp"_s;
    QGuiApplication::setApplicationDisplayName(texts ? u"Messages"_s : mirror ? u"Phone Mirroring"_s : u"Phone"_s);
    QGuiApplication::setDesktopFileName(texts ? u"org.shelf.messages"_s : mirror ? u"org.shelf.phonemirroring"_s : u"org.shelf.phone"_s);
    QQuickStyle::setStyle(u"Basic"_s);

    auto bus = QDBusConnection::sessionBus();
    Window service;
    if (bus.isConnected() && !bus.registerService(name)) {   // shelf-phone-link answers only to this name
        auto call = QDBusMessage::createMethodCall(name, u"/Window"_s, u"org.shelf.PhoneWindow"_s, u"Activate"_s);
        call << p.value(thread);
        bus.call(call, QDBus::Block, 2000);
        return 0;
    }
    bus.registerObject(u"/Window"_s, &service, QDBusConnection::ExportScriptableSlots);

    QQmlApplicationEngine engine;
    ShelfKit::registerImageProviders(&engine);
    engine.addImageProvider(u"qr"_s, new QrCode);
    QObject::connect(&engine, &QQmlApplicationEngine::objectCreationFailed, &app, [] { QCoreApplication::exit(1); }, Qt::QueuedConnection);
    engine.loadFromModule("ShelfPhone", texts ? "Messages" : mirror ? "Mirror" : "Main");
    auto *w = engine.rootObjects().isEmpty() ? nullptr : qobject_cast<QQuickWindow *>(engine.rootObjects().constFirst());
    if (!w)
        return 1;
    service.window = w;
    new shelfapp::WindowShadow(w);
    if (texts) {
        service.texts = engine.singletonInstance<Texts *>("ShelfPhone", "Texts");
        if (service.texts && p.isSet(thread) && p.value(thread).size() <= 32)
            service.texts->open(p.value(thread));
    }
    if (p.isSet(grab))
        QTimer::singleShot(1500, w, [w, file = p.value(grab)] { QCoreApplication::exit(w->grabWindow().save(file) ? 0 : 1); });
    return app.exec();
}

#include "main.moc"
