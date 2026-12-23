#pragma once
#include <QDBusMessage>
#include <QDBusObjectPath>
#include <QDBusVariant>
#include <QObject>
#include <QQmlEngine>
#include <QTimer>
#include <QVariantMap>

// One node of a com.canonical.dbusmenu layout: (ia{sv}av)
struct DBusMenuLayoutItem {
    int id = 0;
    QVariantMap properties;
    QList<DBusMenuLayoutItem> children;
};
Q_DECLARE_METATYPE(DBusMenuLayoutItem)

// Client for an application's exported DBusMenu (IDEA.md 5.1). Address comes from KWin's appmenu protocol via
// WindowTracker; shelf-shell also owns com.canonical.AppMenu.Registrar so Qt/KDE apps decide to export at all.
// Items are handed to QML as plain maps in the same shape as the static fallback menus (menubar/Menus.js):
// { id, text, shortcut, disabled, separator, submenu, checked, toggle }.
class AppMenu : public QObject
{
    Q_OBJECT
    QML_ELEMENT
    QML_SINGLETON
    Q_PROPERTY(bool valid READ valid NOTIFY changed)
    Q_PROPERTY(QVariantList topLevel READ topLevel NOTIFY changed)

public:
    explicit AppMenu(QObject *parent = nullptr);
    static AppMenu *create(QQmlEngine *, QJSEngine *);

    bool answered() const { return m_answered; }   // did the app answer the last items()
    bool valid() const { return !m_service.isEmpty() && !m_root.children.isEmpty(); }
    QVariantList topLevel() const;

    // Points the client at a menu; empty service = no exported menu (fallback menus are used).
    Q_INVOKABLE void setAddress(const QString &service, const QString &path);
    // Children of an item; sends AboutToShow first (apps fill menus lazily) and re-reads that subtree.
    Q_INVOKABLE QVariantList items(int id);
    Q_INVOKABLE void activate(int id);
    // Every leaf item as {id, text, path} for Help-menu search (5.1).
    Q_INVOKABLE QVariantList searchAll(const QString &query) const;

    // Pure helpers, public for tests.
    static QString cleanLabel(QString label);                 // strips _ / & mnemonics, keeps escaped "__"
    static QString shortcutText(const QVariant &shortcut);   // aas [["Control","Shift","S"]] -> "⇧⌘S"
    static QVariantMap toMap(const DBusMenuLayoutItem &item);
    static QVariantList tidySeparators(const QVariantList &items);

Q_SIGNALS:
    void changed();

private Q_SLOTS:
    void layoutUpdated();
    void reload();

private:
    bool fetch(int parentId, DBusMenuLayoutItem *out);
    bool read(const QDBusMessage &reply, int parentId, DBusMenuLayoutItem *out);
    QDBusMessage layoutCall(int parentId) const;
    void failed();
    const DBusMenuLayoutItem *find(const DBusMenuLayoutItem &from, int id) const;
    DBusMenuLayoutItem *find(DBusMenuLayoutItem &from, int id);

    QString m_service, m_path;
    QTimer m_timer;           // the one pending look at the menu
    int m_failures = 0;       // in a row; the address can arrive before the app registers the object
    bool m_gone = false, m_warned = false, m_answered = false;
    DBusMenuLayoutItem m_root;
};

// com.canonical.AppMenu.Registrar stub: Qt's QDBusMenuBar / the KDE platform theme only export a global menu when
// this name is on the bus. On Wayland the address travels through KWin's appmenu protocol, so the calls are no-ops.
class AppMenuRegistrar : public QObject
{
    Q_OBJECT
    Q_CLASSINFO("D-Bus Interface", "com.canonical.AppMenu.Registrar")
public:
    explicit AppMenuRegistrar(QObject *parent = nullptr);
public Q_SLOTS:
    Q_SCRIPTABLE void RegisterWindow(uint windowId, const QDBusObjectPath &menuObjectPath);
    Q_SCRIPTABLE void UnregisterWindow(uint windowId);
    Q_SCRIPTABLE QString GetMenuForWindow(uint windowId, QDBusObjectPath &menuObjectPath);
};
