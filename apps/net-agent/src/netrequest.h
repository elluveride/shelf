#pragma once
#include <QObject>
#include <QString>

// One question shelf-net-agent puts on screen (qml/NetAlert.qml): a Wi-Fi / VPN secret for NetworkManager, a
// Bluetooth pairing code for BlueZ, or a server login for KIO. The agents build it with one of the factories
// (texts match macOS 27), the alert answers with accept()/reject(); a remote cancel (NM CancelGetSecrets, BlueZ
// Agent1.Cancel, the KIO client going away) calls dismiss(), which closes the alert without answering.
class NetRequest : public QObject
{
    Q_OBJECT
    Q_PROPERTY(QString kind READ kind CONSTANT)              // wifi | 8021x | vpn | bt-confirm | bt-pin | bt-display | bt-authorize | server
    Q_PROPERTY(QString symbol READ symbol CONSTANT)          // SF symbol on the alert's icon
    Q_PROPERTY(QString title READ title CONSTANT)            // bold first line
    Q_PROPERTY(QString message READ message CONSTANT)        // body ("" = none)
    Q_PROPERTY(QString code READ code CONSTANT)              // Bluetooth passkey / PIN to compare or type ("" = none)
    Q_PROPERTY(bool askUser READ askUser CONSTANT)
    Q_PROPERTY(QString user READ user CONSTANT)              // prefilled name
    Q_PROPERTY(bool userReadOnly READ userReadOnly CONSTANT)
    Q_PROPERTY(bool askPassword READ askPassword CONSTANT)
    Q_PROPERTY(QString passwordLabel READ passwordLabel CONSTANT)   // "Password" | "PIN" | "Passkey"
    Q_PROPERTY(bool numeric READ numeric CONSTANT)           // passkey: digits only
    Q_PROPERTY(bool showPasswordToggle READ showPasswordToggle CONSTANT)   // Wi-Fi: "Show password"
    Q_PROPERTY(QString checkLabel READ checkLabel CONSTANT)  // "" = no check box ("Remember this password in my keychain")
    Q_PROPERTY(bool checkDefault READ checkDefault CONSTANT)
    Q_PROPERTY(QString acceptLabel READ acceptLabel CONSTANT)   // "" = only a Cancel button (display a code)
    Q_PROPERTY(QString rejectLabel READ rejectLabel CONSTANT)
    Q_PROPERTY(QString error READ error CONSTANT)            // "The password was incorrect." etc.
    Q_PROPERTY(bool answered READ answered NOTIFY closed)

public:
    explicit NetRequest(const QString &kind, QObject *parent = nullptr);

    // NetworkManager: a Wi-Fi network's password (security = WifiJoin::securityLabel text, e.g. "WPA2"); retry =
    // NM asked again because the last secret failed
    static NetRequest *wifi(const QString &ssid, const QString &security, bool retry, QObject *parent = nullptr);
    static NetRequest *enterprise(const QString &ssid, const QString &identity, bool retry, QObject *parent = nullptr);
    static NetRequest *vpn(const QString &name, const QString &user, bool retry, QObject *parent = nullptr);
    // BlueZ Agent1
    static NetRequest *btConfirm(const QString &device, uint passkey, QObject *parent = nullptr);
    static NetRequest *btPin(const QString &device, bool passkey, QObject *parent = nullptr);
    static NetRequest *btDisplay(const QString &device, const QString &code, QObject *parent = nullptr);
    static NetRequest *btAuthorize(const QString &device, const QString &service, QObject *parent = nullptr);
    // KIO (kpasswdserver): smb/sftp/webdav logins
    static NetRequest *server(const QString &server, const QString &user, bool userReadOnly, bool offerKeychain,
                              const QString &error, QObject *parent = nullptr);

    static QString passkeyText(uint passkey);   // 6 digits, zero-padded ("004821")

    QString kind() const { return m_kind; }
    QString symbol() const { return m_symbol; }
    QString title() const { return m_title; }
    QString message() const { return m_message; }
    QString code() const { return m_code; }
    bool askUser() const { return m_askUser; }
    QString user() const { return m_user; }
    bool userReadOnly() const { return m_userReadOnly; }
    bool askPassword() const { return m_askPassword; }
    QString passwordLabel() const { return m_passwordLabel; }
    bool numeric() const { return m_numeric; }
    bool showPasswordToggle() const { return m_showToggle; }
    QString checkLabel() const { return m_checkLabel; }
    bool checkDefault() const { return m_checkDefault; }
    QString acceptLabel() const { return m_acceptLabel; }
    QString rejectLabel() const { return m_rejectLabel; }
    QString error() const { return m_error; }
    bool answered() const { return m_answered; }

    Q_INVOKABLE void accept(const QString &user, const QString &password, bool checked);
    Q_INVOKABLE void reject();
    void dismiss();

Q_SIGNALS:
    void accepted(const QString &user, const QString &password, bool checked);
    void rejected();
    void closed();   // the alert goes away (answered or dismissed)

private:
    QString m_kind, m_symbol, m_title, m_message, m_code, m_user, m_passwordLabel, m_checkLabel, m_acceptLabel,
        m_rejectLabel, m_error;
    bool m_askUser = false, m_userReadOnly = false, m_askPassword = false, m_numeric = false, m_showToggle = false,
         m_checkDefault = false, m_answered = false;
};
