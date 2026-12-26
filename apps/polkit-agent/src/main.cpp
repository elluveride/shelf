// shelf-polkit-agent: the polkit authentication agent of Shelf sessions (M4 "no KDE UI": replaces
// polkit-kde-authentication-agent-1, whose unit session/systemd/plasma-polkit-agent.service.d/shelf.conf skips in
// Shelf logins). Asks in a Golden Gate authentication alert (qml/AuthDialog.qml).
//   shelf-polkit-agent             register for this login session (polkitd allows one agent per session)
//   shelf-polkit-agent --demo [--wrong]   show the dialog without polkit; "wrong" as the password fails once
//   shelf-polkit-agent --process PID      answer only for that process (tests: pkcheck --process PID -u), like
//                                         pkttyagent --process; leaves the session's own agent alone
// Fail-safe (session/systemd/shelf-polkit-agent.service): exit status 3 = this agent can't show its dialog, and
// systemd then starts KDE's agent (shelf-polkit-fallback.service) at once, so the session never lacks an agent.
#include <PolkitQt1/Subject>
#include <QCommandLineParser>
#include <QGuiApplication>
#include <QQmlApplicationEngine>
#include <QQmlComponent>
#include <QQmlEngineExtensionPlugin>
#include <QQuickStyle>
#include <QQuickWindow>
#include <QTimer>
#include <cstdio>
#include <unistd.h>

#include "agent.h"
#include "heap.h"
#include "providers.h"
#include "windowshadow.h"

Q_IMPORT_QML_PLUGIN(ShelfPolkitAgentPlugin)

using namespace Qt::StringLiterals;

int main(int argc, char *argv[])
{
    ShelfKit::Heap::configure();
    QGuiApplication app(argc, argv);
    QGuiApplication::setApplicationName(u"shelf-polkit-agent"_s);
    QGuiApplication::setApplicationDisplayName(u"Shelf"_s);
    QGuiApplication::setDesktopFileName(u"org.shelf.polkitagent"_s);
    QGuiApplication::setQuitOnLastWindowClosed(false);
    QQuickStyle::setStyle(u"Basic"_s);

    QCommandLineParser p;
    p.addHelpOption();
    QCommandLineOption demo(u"demo"_s, u"Show the dialog without polkit"_s);
    QCommandLineOption wrong(u"wrong"_s, u"--demo: start in the wrong-password state"_s);
    QCommandLineOption process(u"process"_s, u"Register for this process only (tests), not the login session"_s, u"pid"_s);
    p.addOptions({demo, wrong, process});
    p.process(app);

    QQmlApplicationEngine engine;
    ShelfKit::registerImageProviders(&engine);
    engine.loadFromModule(u"ShelfPolkitAgent"_s, u"Appearance"_s);   // binds Tokens to Shelf's appearance

    if (p.isSet(demo)) {
        auto *req = new AuthRequest(u"org.freedesktop.udisks2.filesystem-mount-system"_s,
                                    u"Authentication is required to mount KINGSTON (/dev/sdb1)"_s, u"drive-harddisk"_s,
                                    u"udisks2"_s,
                                    {QVariantMap{{u"id"_s, u"unix-user:me"_s}, {u"name"_s, u"Tanner"_s}},
                                     QVariantMap{{u"id"_s, u"unix-user:root"_s}, {u"name"_s, u"System Administrator"_s}}},
                                    &app);
        req->setPrompt(u"Password:"_s);
        if (p.isSet(wrong))
            req->setError(u"Incorrect password. Try again."_s);
        QObject::connect(req, &AuthRequest::submitted, &app, [req](const QString &secret) {
            QTimer::singleShot(400, req, [req, secret] {
                req->setBusy(false);
                if (secret == u"wrong"_s) {
                    req->setError(u"Incorrect password. Try again."_s);
                    Q_EMIT req->failed();
                    return;
                }
                std::fprintf(stdout, "authorized\n");
                Q_EMIT req->finished();
                QCoreApplication::quit();
            });
        });
        QObject::connect(req, &AuthRequest::cancelled, &app, [] {
            std::fprintf(stdout, "cancelled\n");
            QCoreApplication::quit();
        });
        QQmlComponent c(&engine, u"ShelfPolkitAgent"_s, u"AuthDialog"_s);
        QObject *w = c.createWithInitialProperties({{u"request"_s, QVariant::fromValue<QObject *>(req)}});
        if (!w) {
            std::fprintf(stderr, "%s\n", qPrintable(c.errorString()));
            return 1;
        }
        if (auto *qw = qobject_cast<QQuickWindow *>(w)) {
            new ShelfWindowShadow(qw);
            qw->show();
        }
        return app.exec();
    }

    // Self-check before taking the session: if the dialog can't even compile (broken install, missing ShelfKit
    // module), registering would leave every request unanswered. Exit 3 hands the session to KDE's agent.
    {
        QQmlComponent check(&engine, u"ShelfPolkitAgent"_s, u"AuthDialog"_s);
        if (check.isError()) {
            std::fprintf(stderr, "shelf-polkit-agent: dialog doesn't load, not registering: %s\n", qPrintable(check.errorString()));
            return kExitCantShowDialog;
        }
    }
    ShelfPolkitListener listener(&engine);
    bool registered = false;
    if (p.isSet(process)) {
        bool ok = false;
        const qint64 pid = p.value(process).toLongLong(&ok);
        if (!ok || pid <= 0) {
            std::fprintf(stderr, "shelf-polkit-agent: --process needs a pid\n");
            return 2;
        }
        PolkitQt1::UnixProcessSubject subject(pid);
        registered = listener.registerListener(subject, u"/org/shelf/PolicyKit1/AuthenticationAgent"_s);
    } else {
        PolkitQt1::UnixSessionSubject session(getpid());
        registered = listener.registerListener(session, u"/org/shelf/PolicyKit1/AuthenticationAgent"_s);
    }
    if (!registered) {
        std::fprintf(stderr, "shelf-polkit-agent: could not register (another agent owns this session?)\n");
        return 1;
    }
    std::fprintf(stderr, "shelf-polkit-agent: registered\n");
    return app.exec();
}
