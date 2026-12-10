#pragma once
#include <QMap>
#include <QObject>
#include <QQmlEngine>
#include <QStringList>
#include <QVariantList>

#include <memory>

class CommandRunner;

// xdg-desktop-portal's permission store (org.freedesktop.impl.portal.PermissionStore): per table/id, a map of
// app id -> permission strings. Abstract so tests and screenshots can use an in-memory store.
class PermissionStoreClient
{
public:
    using Permissions = QMap<QString, QStringList>;
    virtual ~PermissionStoreClient() = default;
    virtual bool available() const = 0;
    virtual Permissions lookup(const QString &table, const QString &id) = 0;
    virtual bool setPermission(const QString &table, const QString &id, const QString &app, const QStringList &perms) = 0;
    static std::unique_ptr<PermissionStoreClient> dbus();
};

// Settings > Privacy & Security.
//  - Camera / Microphone / Location / Screen Recording / Background: the apps the portal store has a decision for,
//    each with an Allowed switch (writes the store; sandboxed apps ask again only if the entry is removed)
//  - Disk encryption (FileVault's row): read-only, from `lsblk -J` (is / on a dm-crypt/LUKS device?)
//  - Firewall: read-only, ufw (/etc/ufw/ufw.conf ENABLED + ufw.service) or firewalld (firewalld.service)
class PrivacyBackend : public QObject
{
    Q_OBJECT
    QML_NAMED_ELEMENT(Privacy)
    QML_SINGLETON
    // [{id, title, symbol, tint, count}] in pane order; count = apps with an entry
    Q_PROPERTY(QVariantList categories READ categories NOTIFY changed)
    Q_PROPERTY(bool storeAvailable READ storeAvailable NOTIFY changed)
    Q_PROPERTY(QString encryption READ encryption NOTIFY changed)   // "on" | "off" | "unknown"
    Q_PROPERTY(QString firewall READ firewall NOTIFY changed)       // "on" | "off" | "none" | "unknown"
    Q_PROPERTY(QString firewallTool READ firewallTool NOTIFY changed)

public:
    explicit PrivacyBackend(QObject *parent = nullptr);
    PrivacyBackend(std::unique_ptr<PermissionStoreClient> store, CommandRunner *runner, const QString &ufwConf,
                   QObject *parent);   // tests
    ~PrivacyBackend() override;
    static PrivacyBackend *create(QQmlEngine *, QJSEngine *);

    // pure parsers
    static bool rootIsEncrypted(const QByteArray &lsblkJson, bool *ok = nullptr);
    static bool ufwConfEnabled(const QString &conf);
    static bool allowedValue(const QString &category, const QStringList &perms);
    static QStringList permissionFor(const QString &category, bool allowed);

    QVariantList categories() const;
    bool storeAvailable() const;
    QString encryption() const { return m_encryption; }
    QString firewall() const { return m_firewall; }
    QString firewallTool() const { return m_firewallTool; }

    // [{app, name, allowed}] for one category (camera, microphone, location, screenshot, background)
    Q_INVOKABLE QVariantList apps(const QString &category) const;
    Q_INVOKABLE bool setAllowed(const QString &category, const QString &app, bool allowed);
    Q_INVOKABLE void refresh();
    static QString appName(const QString &appId);

Q_SIGNALS:
    void changed();

private:
    void probeSystem();
    std::unique_ptr<PermissionStoreClient> m_store;
    CommandRunner *m_runner;
    QString m_ufwConf;
    QString m_encryption = QStringLiteral("unknown");
    QString m_firewall = QStringLiteral("unknown");
    QString m_firewallTool;
};
