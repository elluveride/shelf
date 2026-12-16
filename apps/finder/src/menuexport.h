#pragma once
#include <QHash>
#include <QObject>
#include <QPointer>
#include <QStringList>
#include <QVariantList>
#include <QVariantMap>

class QWindow;

// One node of a com.canonical.dbusmenu layout: (ia{sv}av)
struct FinderMenuNode {
    int id = 0;
    QVariantMap properties;
    QList<FinderMenuNode> children;
};
Q_DECLARE_METATYPE(FinderMenuNode)
class QDBusArgument;
QDBusArgument &operator<<(QDBusArgument &arg, const FinderMenuNode &n);
const QDBusArgument &operator>>(const QDBusArgument &arg, FinderMenuNode &n);

// Finder's menu bar (File, Edit, View, Go, Window, Help) for Shelf's global menu: exports the menu QML builds as
// com.canonical.dbusmenu on the session bus and links each Finder window to it with KWin's appmenu Wayland
// protocol, the same path Qt/KDE apps use, so the shell's AppMenu client shows real, working menus (the shell's
// static fallbacks only sent keystrokes nobody handled).
//
// QML sets `menu` to a tree of plain maps:
//   { text, command, shortcut: "⇧⌘N", enabled, checked, radio, separator, children: [...] }
// The shell asks AboutToShow before every submenu; aboutToShow() lets QML rebuild the tree right then (enabled
// states, Open With apps), so nothing has to be kept live while the menus are closed. Clicking an item emits
// triggered(command). main.cpp registers the one instance as the QML singleton MenuExport (import ShelfFinderMenu).
class MenuExport : public QObject
{
    Q_OBJECT
    Q_PROPERTY(QVariantList menu READ menu WRITE setMenu NOTIFY menuChanged)
    Q_PROPERTY(QString objectPath READ objectPath CONSTANT)

public:
    explicit MenuExport(QObject *parent = nullptr);
    ~MenuExport() override;

    QVariantList menu() const { return m_menu; }
    void setMenu(const QVariantList &menu);
    QString objectPath() const;
    // Announces the menu for `window` (a QWindow) to KWin; safe before the window is shown.
    Q_INVOKABLE void attach(QObject *window);

    // Pure helpers, public for tests.
    // "⇧⌘N" -> ["Shift", "Control", "N"] (dbusmenu chord; the shell shows Control as ⌘, see keyd/base.conf)
    static QStringList chord(const QString &shortcut);
    // the layout below `parentId` (-1 depth = everything), ids stable for the same command/text paths
    FinderMenuNode layout(int parentId, int depth) const;
    QString commandFor(int id) const { return m_commands.value(id); }
    int idFor(const QString &command) const;

    // D-Bus side (com.canonical.dbusmenu), called by the adaptor
    uint revision() const { return m_revision; }
    bool aboutToShow(int id);
    void event(int id, const QString &eventId);

Q_SIGNALS:
    void menuChanged();
    void triggered(const QString &command);
    void aboutToShowRequested();   // QML rebuilds `menu` synchronously
    void layoutUpdated(uint revision, int parent);

private:
    FinderMenuNode build(const QVariantMap &item, const QString &key);
    const FinderMenuNode *find(const FinderMenuNode &from, int id) const;
    static FinderMenuNode trimmed(const FinderMenuNode &n, int depth);

    QVariantList m_menu;
    FinderMenuNode m_root;
    QHash<QString, int> m_ids;        // command/text path -> id (stable across rebuilds)
    QHash<int, QString> m_commands;   // id -> command
    int m_nextId = 1;
    uint m_revision = 1;
    QStringList m_topTitles;
    bool m_registered = false;
    bool m_inAboutToShow = false;
    class Manager;
    Manager *m_manager = nullptr;
    QList<QPointer<QWindow>> m_pending;
    void announce(QWindow *w);
};
