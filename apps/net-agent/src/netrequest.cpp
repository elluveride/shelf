#include "netrequest.h"

using namespace Qt::StringLiterals;

NetRequest::NetRequest(const QString &kind, QObject *parent)
    : QObject(parent)
    , m_kind(kind)
    , m_passwordLabel(tr("Password"))
    , m_acceptLabel(tr("OK"))
    , m_rejectLabel(tr("Cancel"))
{
}

static QString quoted(const QString &s)
{
    return u"\u201c"_s + s + u"\u201d"_s;
}

NetRequest *NetRequest::wifi(const QString &ssid, const QString &security, bool retry, QObject *parent)
{
    auto *r = new NetRequest(u"wifi"_s, parent);
    r->m_symbol = u"wifi"_s;
    r->m_title = tr("The Wi-Fi network %1 requires a %2 password.").arg(quoted(ssid), security.isEmpty() ? u"WPA2"_s : security);
    r->m_askPassword = true;
    r->m_showToggle = true;
    r->m_acceptLabel = tr("Join");
    if (retry)
        r->m_error = tr("The password for this network is incorrect.");   // typed or saved: NM doesn't say which
    return r;
}

NetRequest *NetRequest::enterprise(const QString &ssid, const QString &identity, bool retry, QObject *parent)
{
    auto *r = new NetRequest(u"8021x"_s, parent);
    r->m_symbol = u"wifi"_s;
    r->m_title = tr("The Wi-Fi network %1 requires WPA2 enterprise credentials.").arg(quoted(ssid));
    r->m_askUser = true;
    r->m_user = identity;
    r->m_askPassword = true;
    r->m_showToggle = true;
    r->m_acceptLabel = tr("Join");
    if (retry)
        r->m_error = tr("The user name or password you entered is incorrect.");
    return r;
}

NetRequest *NetRequest::vpn(const QString &name, const QString &user, bool retry, QObject *parent)
{
    auto *r = new NetRequest(u"vpn"_s, parent);
    r->m_symbol = u"network"_s;
    r->m_title = tr("VPN Connection");
    r->m_message = tr("Enter the password for the VPN %1.").arg(quoted(name));
    r->m_askUser = !user.isEmpty();
    r->m_user = user;
    r->m_userReadOnly = true;
    r->m_askPassword = true;
    if (retry)
        r->m_error = tr("The password you entered is incorrect.");
    return r;
}

QString NetRequest::passkeyText(uint passkey)
{
    return u"%1"_s.arg(passkey % 1000000u, 6, 10, u'0');
}

NetRequest *NetRequest::btConfirm(const QString &device, uint passkey, QObject *parent)
{
    auto *r = new NetRequest(u"bt-confirm"_s, parent);
    r->m_symbol = u"bluetooth"_s;
    r->m_title = tr("Is this code shown on %1?").arg(quoted(device));
    r->m_message = tr("Make sure the code matches before you pair.");
    r->m_code = passkeyText(passkey);
    r->m_acceptLabel = tr("Pair");
    return r;
}

NetRequest *NetRequest::btPin(const QString &device, bool passkey, QObject *parent)
{
    auto *r = new NetRequest(u"bt-pin"_s, parent);
    r->m_symbol = u"bluetooth"_s;
    r->m_title = tr("Enter the PIN for %1.").arg(quoted(device));
    r->m_message = tr("Enter the code shown on the device or in its manual (often 0000), then click Pair.");
    r->m_askPassword = true;
    r->m_passwordLabel = passkey ? tr("Passkey") : tr("PIN");
    r->m_numeric = passkey;
    r->m_showToggle = false;
    r->m_acceptLabel = tr("Pair");
    return r;
}

NetRequest *NetRequest::btDisplay(const QString &device, const QString &code, QObject *parent)
{
    auto *r = new NetRequest(u"bt-display"_s, parent);
    r->m_symbol = u"bluetooth"_s;
    r->m_title = tr("Pairing with %1").arg(quoted(device));
    r->m_message = tr("Type this code on %1, then press Return or Enter.").arg(quoted(device));
    r->m_code = code;
    r->m_acceptLabel.clear();   // nothing to answer: BlueZ closes it (Agent1.Cancel) when the device is done
    return r;
}

NetRequest *NetRequest::btAuthorize(const QString &device, const QString &service, QObject *parent)
{
    auto *r = new NetRequest(u"bt-authorize"_s, parent);
    r->m_symbol = u"bluetooth"_s;
    if (service.isEmpty()) {
        r->m_title = tr("%1 wants to pair with this computer.").arg(quoted(device));
        r->m_acceptLabel = tr("Pair");
    } else {
        r->m_title = tr("%1 wants to connect to this computer.").arg(quoted(device));
        r->m_message = service;
        r->m_acceptLabel = tr("Allow");
        r->m_rejectLabel = tr("Don\u2019t Allow");
    }
    return r;
}

NetRequest *NetRequest::server(const QString &server, const QString &user, bool userReadOnly, bool offerKeychain,
                               const QString &error, QObject *parent)
{
    auto *r = new NetRequest(u"server"_s, parent);
    r->m_symbol = u"network"_s;
    r->m_title = tr("Enter your name and password for the server %1.").arg(quoted(server));
    r->m_askUser = true;
    r->m_user = user;
    r->m_userReadOnly = userReadOnly;
    r->m_askPassword = true;
    if (offerKeychain)
        r->m_checkLabel = tr("Remember this password in my keychain");
    r->m_acceptLabel = tr("Connect");
    r->m_error = error;
    return r;
}

void NetRequest::accept(const QString &user, const QString &password, bool checked)
{
    if (m_answered)
        return;
    m_answered = true;
    Q_EMIT accepted(user, password, checked);
    Q_EMIT closed();
}

void NetRequest::reject()
{
    if (m_answered)
        return;
    m_answered = true;
    Q_EMIT rejected();
    Q_EMIT closed();
}

void NetRequest::dismiss()
{
    if (m_answered)
        return;
    m_answered = true;
    Q_EMIT closed();
}
