#pragma once
#include <QDBusContext>
#include <QImage>
#include <QObject>
#include <QQmlEngine>
#include <QQuickImageProvider>
#include <QStringList>
#include <QVariantList>

class AppMenu;
class QDBusServiceWatcher;

// Menu bar extras of other apps (IDEA.md 5.1): the StatusNotifierItems registered with org.kde.StatusNotifierWatcher
// (kded6 runs it), as {key, title, attention, hasMenu, rev}. Their icons are drawn as monochrome templates in the menu
// bar's ink (image://statusitem/<key>/<ink rrggbbaa>/<rev>); their DBusMenus open as ordinary menu bar menus
// (openMenu "status:<key>").
class StatusItems : public QObject, protected QDBusContext
{
    Q_OBJECT
    QML_ELEMENT
    QML_SINGLETON
    Q_PROPERTY(QVariantList items READ items NOTIFY changed)

public:
    struct Item {
        QString key, service, path;   // key: "<service><path>" without characters an image URL would mangle
        QString id, title, status, menu;
        bool itemIsMenu = false;
        QImage icon;
        QString iconName, themePath;
        int rev = 0;
        bool ready = false;
    };
    explicit StatusItems(QObject *parent = nullptr);
    ~StatusItems() override;
    static StatusItems *create(QQmlEngine *, QJSEngine *);

    QVariantList items() const;   // passive ones are left out
    QImage iconFor(const QString &key) const;

    // Selects the item whose menu is on screen and returns its rows ("dbus" rows, as AppMenu's); child menus and
    // clicks go through menuItems / activateMenu
    Q_INVOKABLE QVariantList openMenu(const QString &key);
    Q_INVOKABLE QVariantList menuItems(int id);
    Q_INVOKABLE void activateMenu(int id);
    // the item's own window (no menu) / its secondary action / the wheel over it
    Q_INVOKABLE void activate(const QString &key, int x, int y);
    Q_INVOKABLE void secondaryActivate(const QString &key, int x, int y);
    Q_INVOKABLE void scroll(const QString &key, int delta);

    // "service", "service/path" or ":1.23/org/ayatana/..." as the watcher lists them -> {service, path}
    static QPair<QString, QString> splitAddress(const QString &address);
    static QString keyFor(const QString &service, const QString &path);
    // The icon as the menu bar shows it: single-colour art keeps only its shape, in `ink`; colour art turns grey.
    static QImage templated(const QImage &icon, const QColor &ink);

Q_SIGNALS:
    void changed();
    void menuArrived();   // the selected item's menu has rows, possibly some time after openMenu() found none

private Q_SLOTS:
    void registerHost();
    void add(const QString &address);
    void remove(const QString &address);
    void itemSignal();

private:
    void refresh(const QString &key);
    void call(const QString &key, const QString &method, const QVariantList &args);
    Item *find(const QString &key);
    QList<Item> m_items;
    AppMenu *m_menu = nullptr;
    QString m_open;       // the item m_menu belongs to
    QDBusServiceWatcher *m_watch = nullptr;
    QDBusServiceWatcher *m_owners = nullptr;
};

class StatusItemIconProvider : public QQuickImageProvider
{
public:
    StatusItemIconProvider() : QQuickImageProvider(QQuickImageProvider::Image) {}
    QImage requestImage(const QString &id, QSize *size, const QSize &requestedSize) override;
};
