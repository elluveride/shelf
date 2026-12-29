// shelf-jarvis: the Jarvis app (IDEA.md 7.3). Conversations live in the shelf-agent daemon; this window lists them
// (search, pins), shows one, and asks. Finder's "Ask Jarvis" starts it with --ask-files <paths>: the files are attached
// to the next question (their contents go along as data and mark the conversation as holding outside content).
#include <QApplication>
#include <QCommandLineParser>
#include <QDBusConnection>
#include <QDBusMessage>
#include <QFileInfo>
#include <QMimeDatabase>
#include <QQmlApplicationEngine>
#include <QQmlContext>
#include <QQuickStyle>
#include <QQuickWindow>
#include <QTimer>
#include <QUrl>
#include <QtQml/QQmlExtensionPlugin>

#include <algorithm>

#include "agent.h"
#include "picture.h"
#include "providers.h"
#include "windowshadow.h"

Q_IMPORT_QML_PLUGIN(ShelfJarvisPlugin)

using namespace Qt::StringLiterals;

namespace
{
// One Jarvis window per session: a second launch (Dock, Finder's Ask Jarvis) hands its files to the running one.
class JarvisService : public QObject
{
    Q_OBJECT
    Q_CLASSINFO("D-Bus Interface", "org.shelf.Jarvis")
public:
    using QObject::QObject;
    QWindow *window = nullptr;
    Agent *agent = nullptr;
public Q_SLOTS:
    Q_SCRIPTABLE void Activate()
    {
        if (!window)
            return;
        window->show();
        window->raise();
        window->requestActivate();
        if (agent)
            agent->comeForward();
    }
    Q_SCRIPTABLE void AttachFiles(const QStringList &paths)
    {
        if (agent && !paths.isEmpty()) {
            agent->newConversation();
            agent->attach(paths);
        }
        Activate();
    }
    Q_SCRIPTABLE void OpenCalendarFiles(const QStringList &paths)
    {
        if (agent && !paths.isEmpty())
            agent->openCalendarFiles(paths);
        Activate();
    }
    Q_SCRIPTABLE void OpenEvent(const QString &key)
    {
        if (agent)
            agent->openEvent(key);
        Activate();
    }
    Q_SCRIPTABLE void OpenConversation(const QString &id)
    {
        if (agent)
            agent->open(id);
        Activate();
    }
};

bool isCalendar(const QString &path)
{
    return QMimeDatabase().mimeTypeForFile(path, QMimeDatabase::MatchExtension).inherits(u"text/calendar"_s);
}
} // namespace

int main(int argc, char *argv[])
{
    if (argc == 3 && qstrcmp(argv[1], "--picture") == 0) {   // the daemon's helper: no window, no display
        QCoreApplication core(argc, argv);
        const QByteArray data = pictureForJarvis(core.arguments().at(2));
        return !data.isEmpty() && fwrite(data.constData(), 1, size_t(data.size()), stdout) == size_t(data.size()) && fflush(stdout) == 0 ? 0 : 1;
    }
    QApplication app(argc, argv);   // KDE's platform theme hands only these the portal's file panel ("+" > Attach File)
    QGuiApplication::setApplicationName(u"shelf-jarvis"_s);
    QGuiApplication::setApplicationDisplayName(u"Jarvis"_s);
    QGuiApplication::setOrganizationDomain(u"shelf.org"_s);
    QGuiApplication::setDesktopFileName(u"org.shelf.jarvis"_s);
    QQuickStyle::setStyle(u"Basic"_s);

    QCommandLineParser p;
    p.setApplicationDescription(u"Jarvis: conversations with Shelf's assistant"_s);
    p.addHelpOption();
    QCommandLineOption askFiles(u"ask-files"_s, u"Attach these files to a new question (Finder's Ask Jarvis)"_s);
    QCommandLineOption openId(u"open"_s, u"Open a conversation by id"_s, u"id"_s);
    QCommandLineOption event(u"event"_s, u"Show an event of the calendar (the Calendar widget)"_s, u"key"_s);
    QCommandLineOption ask(u"ask"_s, u"Ask this at start (testing, screenshots)"_s, u"text"_s);
    QCommandLineOption grab(u"grab"_s, u"Save the window to this PNG after the first answer (or 8 s), then quit"_s, u"png"_s);
    p.addOption(askFiles);
    p.addOption(openId);
    p.addOption(event);
    p.addOption(ask);
    p.addOption(grab);
    p.addPositionalArgument(u"files"_s, u"Files to ask about (with --ask-files)"_s);
    p.process(app);
    QStringList files = p.positionalArguments();
    // --ask-files a b, or plain `shelf-jarvis a b` (Open With): both attach
    for (QString &f : files)
        if (f.startsWith(u"file://"_s))
            f = QUrl(f).toLocalFile();
    // opened, not asked about: a calendar file shows its events
    QStringList calendars;
    for (QString &f : files)
        f = QFileInfo(f).absoluteFilePath();   // whoever reads it runs in another folder
    if (!p.isSet(askFiles)) {
        const auto split = std::stable_partition(files.begin(), files.end(), [](const QString &f) { return !isCalendar(f); });
        calendars = QStringList(split, files.end());
        files.erase(split, files.end());
    }

    auto bus = QDBusConnection::sessionBus();
    auto *service = new JarvisService(&app);
    if (!p.isSet(grab) && bus.isConnected() && !bus.registerService(u"org.shelf.Jarvis"_s)) {
        auto msg = QDBusMessage::createMethodCall(u"org.shelf.Jarvis"_s, u"/Jarvis"_s, u"org.shelf.Jarvis"_s,
                                                  !calendars.isEmpty() ? u"OpenCalendarFiles"_s
                                                  : !files.isEmpty() ? u"AttachFiles"_s : p.isSet(event) ? u"OpenEvent"_s
                                                  : p.isSet(openId) ? u"OpenConversation"_s : u"Activate"_s);
        if (!calendars.isEmpty())
            msg << calendars;
        else if (!files.isEmpty())
            msg << files;
        else if (p.isSet(event))
            msg << p.value(event);
        else if (p.isSet(openId))
            msg << p.value(openId);
        bus.call(msg, QDBus::Block, 2000);
        if (!calendars.isEmpty() && !files.isEmpty()) {   // opened together with others: those are attached
            auto rest = QDBusMessage::createMethodCall(msg.service(), msg.path(), msg.interface(), u"AttachFiles"_s);
            rest << files;
            bus.call(rest, QDBus::Block, 2000);
        }
        return 0;
    }
    bus.registerObject(u"/Jarvis"_s, service, QDBusConnection::ExportScriptableSlots);

    QQmlApplicationEngine engine;
    ShelfKit::registerImageProviders(&engine);
    engine.addImageProvider(QStringLiteral("attached"), new AttachedPictures);
    QObject::connect(&engine, &QQmlApplicationEngine::objectCreationFailed, &app,
                     [] { QCoreApplication::exit(1); }, Qt::QueuedConnection);
    engine.loadFromModule(u"ShelfJarvis"_s, u"Main"_s);
    if (engine.rootObjects().isEmpty())
        return 1;
    auto *agent = engine.singletonInstance<Agent *>(u"ShelfJarvis"_s, u"Agent"_s);
    service->agent = agent;
    auto *w = qobject_cast<QQuickWindow *>(engine.rootObjects().constFirst());
    if (w) {
        service->window = w;
        new shelfapp::WindowShadow(w);
    }
    if (agent && !files.isEmpty())
        agent->attach(files);
    if (agent && p.isSet(openId))
        agent->open(p.value(openId));
    if (agent && !calendars.isEmpty())
        agent->openCalendarFiles(calendars);
    if (agent && p.isSet(event))
        agent->openEvent(p.value(event));
    if (agent && p.isSet(ask))
        QTimer::singleShot(300, agent, [agent, text = p.value(ask)] { agent->send(text); });
    if (w && p.isSet(grab)) {
        const QString out = p.value(grab);
        auto save = [w, out] {
            w->grabWindow().save(out);
            fprintf(stderr, "shelf-jarvis: saved %s\n", qPrintable(out));
            QCoreApplication::quit();
        };
        QObject::connect(agent, &Agent::finished, w, [save] { QTimer::singleShot(600, save); });
        QTimer::singleShot(8000, w, save);
    }
    return app.exec();
}

#include "main.moc"
