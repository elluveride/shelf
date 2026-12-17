// shelf-polkit-agent: the polkit authentication agent of Shelf sessions (M4 "no KDE UI": replaces
// polkit-kde-authentication-agent-1, whose unit session/systemd/plasma-polkit-agent.service.d/shelf.conf skips in
// Shelf logins). Asks in a Golden Gate authentication alert (qml/AuthDialog.qml).
//   shelf-polkit-agent             register for this login session (polkitd allows one agent per session)
//   shelf-polkit-agent --demo [--wrong]   show the dialog without polkit; "wrong" as the password fails once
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
#include "providers.h"
#include "windowshadow.h"

Q_IMPORT_QML_PLUGIN(ShelfPolkitAgentPlugin)

using namespace Qt::StringLiterals;

int main(int argc, char *argv[])
{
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
    p.addOptions({demo, wrong});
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

    ShelfPolkitListener listener(&engine);
    PolkitQt1::UnixSessionSubject session(getpid());
    if (!listener.registerListener(session, u"/org/shelf/PolicyKit1/AuthenticationAgent"_s)) {
        std::fprintf(stderr, "shelf-polkit-agent: could not register (another agent owns this session?)\n");
        return 1;
    }
    std::fprintf(stderr, "shelf-polkit-agent: registered\n");
    return app.exec();
}
