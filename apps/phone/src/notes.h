#pragma once
#include <QDBusConnection>
#include <QElapsedTimer>
#include <QHash>
#include <QJsonObject>
#include <QObject>
#include <QStringList>

// The phone's notifications in Shelf's own banners and Notification Center (org.freedesktop.Notifications). What the phone says is
// text and nothing else: no markup, no links, no pictures but the app's icon, and that one is decoded here and written anew.
class Notes : public QObject
{
    Q_OBJECT
public:
    explicit Notes(const QString &folder, QObject *parent = nullptr);   // folder: for the icons, in the runtime directory (never on a disk)
    ~Notes() override;

    void setPhone(const QString &name) { m_phone = name; }
    void icon(const QString &pkg, const QString &png64);
    void show(const QJsonObject &note);
    void gone(const QString &key);
    void clear();                       // all of them, and the icons
    // one of Shelf's own about the phone (a file, a page, a call): `tag` names it, a second one replaces the first
    void tell(const QString &tag, const QString &title, const QString &text, const QStringList &actions = {}, const QString &open = {}, bool stays = false);
    void withdraw(const QString &tag);
    QString iconFile(const QString &pkg) const;

    static QString plain(const QString &text);              // as the body of a notification, which may hold markup
    static QByteArray cleanPng(const QByteArray &png, int most = 128);   // decoded and written anew; empty: not a small PNG
    static constexpr int kMost = 100, kIcons = 300;

Q_SIGNALS:
    void replied(const QString &key, const QString &text);
    void dismissed(const QString &key);
    void chosen(const QString &tag, const QString &action);  // of tell()'s; "" = closed without an answer

private Q_SLOTS:
    void onClosed(uint id, uint reason);
    void onAction(uint id, const QString &action);
    void onReplied(uint id, const QString &text);

private:
    struct Shown { uint id = 0; bool own = false, opened = false; quint64 nr = 0; };
    void send(const QString &key, bool own, const QString &app, const QString &icon, const QString &title, const QString &body,
              const QStringList &actions, const QVariantMap &hints, int timeout);
    void close(uint id);
    QString keyOf(uint id) const;

    QString m_folder, m_phone;
    QDBusConnection m_bus;
    QHash<QString, Shown> m_shown;      // the phone's key, or "\n" + tag for Shelf's own
    QHash<QString, QString> m_icons;    // package -> file
    quint64 m_count = 0;
    double m_banners = 5;               // a flood goes to Notification Center
    QElapsedTimer m_refill;
};
