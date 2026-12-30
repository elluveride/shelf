// shelf-net-agent (M4 "no KDE UI"): the networking prompts of Shelf sessions, as Golden Gate alerts (qml/NetAlert.qml):
//   * NetworkManager secret agent on the system bus: Wi-Fi / 802.1X / VPN passwords (plasma-nm's job in Plasma)
//   * BlueZ org.bluez.Agent1 on the system bus: pairing codes, PINs, authorisation (bluedevil's job)
//   * kpasswdserver on the session bus (org.kde.kpasswdserver6): smb/sftp/webdav logins for KIO / Finder
// Each part starts when its service is there and re-registers when it restarts; none ever activates a service.
//   shelf-net-agent [--no-nm] [--no-bluez] [--no-kpasswd]
//   shelf-net-agent --demo <kind>   show one alert without any bus (wifi, wifi-retry, 8021x, vpn, bt-confirm, bt-pin,
//                                   bt-display, bt-authorize, server, server-error); prints the answer and quits
// Fail-safe (session/systemd/shelf-net-agent.service): exit 3 = the alert can't load; nothing was registered, so NM
// and BlueZ just have no agent and KIO D-Bus-activates KDE's kpasswdserver (kiod6) as before.
#include <QCommandLineParser>
#include <QDBusConnection>
#include <QGuiApplication>
#include <QQmlApplicationEngine>
#include <QQmlComponent>
#include <QQmlEngineExtensionPlugin>
#include <QQuickStyle>
#include <QQuickWindow>
#include <cstdio>

#include "bluezagent.h"
#include "heap.h"
#include "netrequest.h"
#include "nmsecretagent.h"
#include "passwdserver.h"
#include "providers.h"
#include "secretstore.h"
#include "windowshadow.h"

Q_IMPORT_QML_PLUGIN(ShelfNetAgentPlugin)

using namespace Qt::StringLiterals;

static constexpr int kExitCantShowAlert = 3;

static NetRequest *demoRequest(const QString &kind, QObject *parent)
{
    if (kind == u"wifi" || kind == u"wifi-retry")
        return NetRequest::wifi(u"Birchwood"_s, u"WPA2"_s, kind == u"wifi-retry", parent);
    if (kind == u"8021x")
        return NetRequest::enterprise(u"Campus"_s, u"taylor@school"_s, false, parent);
    if (kind == u"vpn")
        return NetRequest::vpn(u"Home VPN"_s, u"taylor"_s, false, parent);
    if (kind == u"bt-confirm")
        return NetRequest::btConfirm(u"Bose QC45"_s, 123456, parent);
    if (kind == u"bt-pin")
        return NetRequest::btPin(u"Car Stereo"_s, false, parent);
    if (kind == u"bt-display")
        return NetRequest::btDisplay(u"Keyboard K380"_s, NetRequest::passkeyText(4821), parent);
    if (kind == u"bt-authorize")
        return NetRequest::btAuthorize(u"Taylor\u2019s iPhone"_s, u"File Transfer"_s, parent);
    if (kind == u"server" || kind == u"server-error")
        return NetRequest::server(u"nas.local"_s, u"taylor"_s, false, true,
                                  kind == u"server-error" ? u"The user name or password you entered is incorrect."_s
                                                          : QString(), parent);
    return nullptr;
}

int main(int argc, char *argv[])
{
    ShelfKit::Heap::configure();
    QGuiApplication app(argc, argv);
    QGuiApplication::setApplicationName(u"shelf-net-agent"_s);
    QGuiApplication::setApplicationDisplayName(u"Shelf"_s);
    QGuiApplication::setDesktopFileName(u"org.shelf.netagent"_s);
    QGuiApplication::setQuitOnLastWindowClosed(false);
    QQuickStyle::setStyle(u"Basic"_s);

    QCommandLineParser p;
    p.addHelpOption();
    QCommandLineOption demo(u"demo"_s, u"Show one alert without any bus"_s, u"kind"_s);
    QCommandLineOption noNm(u"no-nm"_s, u"Don't register the NetworkManager secret agent"_s);
    QCommandLineOption noBluez(u"no-bluez"_s, u"Don't register the BlueZ pairing agent"_s);
    QCommandLineOption noKpasswd(u"no-kpasswd"_s, u"Don't answer KIO password requests"_s);
    p.addOptions({demo, noNm, noBluez, noKpasswd});
    p.process(app);

    QQmlApplicationEngine engine;
    ShelfKit::registerImageProviders(&engine);
    engine.loadFromModule(u"ShelfNetAgent"_s, u"Appearance"_s);   // binds Tokens to Shelf's appearance

    QQmlComponent alert(&engine, u"ShelfNetAgent"_s, u"NetAlert"_s);
    if (alert.isError()) {   // before registering anything: a broken alert must never swallow requests
        std::fprintf(stderr, "shelf-net-agent: the alert doesn't load, not registering: %s\n", qPrintable(alert.errorString()));
        return kExitCantShowAlert;
    }
    auto show = [&alert](NetRequest *req) {
        QObject *w = alert.createWithInitialProperties({{u"request"_s, QVariant::fromValue<QObject *>(req)}});
        auto *qw = qobject_cast<QQuickWindow *>(w);
        if (!qw) {
            std::fprintf(stderr, "shelf-net-agent: %s\n", qPrintable(alert.errorString()));
            delete w;
            req->reject();   // answer "cancelled" rather than leave the asker waiting
            return;
        }
        new ShelfWindowShadow(qw);
        ShelfKit::Heap::trimAfter(qw);
        QObject::connect(req, &NetRequest::closed, qw, [qw] { qw->deleteLater(); });
        qw->show();
        qw->requestActivate();
    };

    if (p.isSet(demo)) {
        NetRequest *req = demoRequest(p.value(demo), &app);
        if (!req) {
            std::fprintf(stderr, "shelf-net-agent: unknown --demo kind\n");
            return 2;
        }
        QObject::connect(req, &NetRequest::accepted, &app, [](const QString &user, const QString &, bool checked) {
            std::fprintf(stdout, "accepted user=%s checked=%d\n", qPrintable(user), int(checked));   // never the secret
            QCoreApplication::quit();
        });
        QObject::connect(req, &NetRequest::rejected, &app, [] {
            std::fprintf(stdout, "cancelled\n");
            QCoreApplication::quit();
        });
        show(req);
        return app.exec();
    }

    QDBusConnection system = QDBusConnection::systemBus();
    QDBusConnection session = QDBusConnection::sessionBus();
    NmSecretAgent nm(system);
    BluezAgent bluez(system);
    SecretStore keychain(session);
    ShelfPasswdServer passwd(&keychain);
    QObject::connect(&nm, &NmSecretAgent::requested, &app, show);
    QObject::connect(&bluez, &BluezAgent::requested, &app, show);
    passwd.onRequest = show;
    if (!p.isSet(noNm) && !nm.start())
        std::fprintf(stderr, "shelf-net-agent: no system bus for the NetworkManager agent\n");
    if (!p.isSet(noBluez) && !bluez.start())
        std::fprintf(stderr, "shelf-net-agent: no system bus for the BlueZ agent\n");
    if (!p.isSet(noKpasswd) && !passwd.start(session))
        std::fprintf(stderr, "shelf-net-agent: couldn't take org.kde.kpasswdserver6 (KDE's answers KIO)\n");
    std::fprintf(stderr, "shelf-net-agent: running\n");
    return app.exec();
}
