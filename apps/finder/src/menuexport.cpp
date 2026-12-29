#include "menuexport.h"

#include <QDBusAbstractAdaptor>
#include <QDBusArgument>
#include <QDBusConnection>
#include <QDBusMetaType>
#include <QDBusVariant>
#include <QGuiApplication>
#include <QTimer>
#include <QWindow>
#include <QtWaylandClient/QWaylandClientExtension>
#include <qpa/qplatformwindow_p.h>

#include "qwayland-appmenu.h"

static const QString kPath = QStringLiteral("/MenuBar");

// ---------------------------------------------------------------- marshalling
QDBusArgument &operator<<(QDBusArgument &arg, const FinderMenuNode &n)
{
    arg.beginStructure();
    arg << n.id << n.properties;
    arg.beginArray(qMetaTypeId<QDBusVariant>());
    for (const FinderMenuNode &c : n.children)
        arg << QDBusVariant(QVariant::fromValue(c));
    arg.endArray();
    arg.endStructure();
    return arg;
}

const QDBusArgument &operator>>(const QDBusArgument &arg, FinderMenuNode &n)
{
    arg.beginStructure();
    arg >> n.id >> n.properties;
    arg.beginArray();
    n.children.clear();
    while (!arg.atEnd()) {
        QDBusVariant v;
        arg >> v;
        FinderMenuNode c;
        v.variant().value<QDBusArgument>() >> c;
        n.children.append(c);
    }
    arg.endArray();
    arg.endStructure();
    return arg;
}

// a(ia{sv}) entries of GetGroupProperties
struct FinderMenuProps {
    int id = 0;
    QVariantMap properties;
};
Q_DECLARE_METATYPE(FinderMenuProps)
QDBusArgument &operator<<(QDBusArgument &arg, const FinderMenuProps &p)
{
    arg.beginStructure();
    arg << p.id << p.properties;
    arg.endStructure();
    return arg;
}
const QDBusArgument &operator>>(const QDBusArgument &arg, FinderMenuProps &p)
{
    arg.beginStructure();
    arg >> p.id >> p.properties;
    arg.endStructure();
    return arg;
}

// ---------------------------------------------------------------- com.canonical.dbusmenu
class DBusMenuAdaptor : public QDBusAbstractAdaptor
{
    Q_OBJECT
    Q_CLASSINFO("D-Bus Interface", "com.canonical.dbusmenu")
    Q_PROPERTY(uint Version READ version)
    Q_PROPERTY(QString TextDirection READ textDirection)
    Q_PROPERTY(QString Status READ status)
    Q_PROPERTY(QStringList IconThemePath READ iconThemePath)

public:
    explicit DBusMenuAdaptor(MenuExport *menu)
        : QDBusAbstractAdaptor(menu), m_menu(menu)
    {
        connect(menu, &MenuExport::layoutUpdated, this, &DBusMenuAdaptor::LayoutUpdated);
    }
    uint version() const { return 3; }
    QString textDirection() const { return QStringLiteral("ltr"); }
    QString status() const { return QStringLiteral("normal"); }
    QStringList iconThemePath() const { return {}; }

public Q_SLOTS:
    uint GetLayout(int parentId, int recursionDepth, const QStringList &, FinderMenuNode &layout)
    {
        layout = m_menu->layout(parentId, recursionDepth);
        return m_menu->revision();
    }
    QList<FinderMenuProps> GetGroupProperties(const QList<int> &ids, const QStringList &)
    {
        QList<FinderMenuProps> out;
        for (int id : ids) {
            const FinderMenuNode n = m_menu->layout(id, 0);
            if (n.id == id)
                out.append({id, n.properties});
        }
        return out;
    }
    QDBusVariant GetProperty(int id, const QString &name)
    {
        return QDBusVariant(m_menu->layout(id, 0).properties.value(name));
    }
    void Event(int id, const QString &eventId, const QDBusVariant &, uint) { m_menu->event(id, eventId); }
    bool AboutToShow(int id) { return m_menu->aboutToShow(id); }
    QList<int> AboutToShowGroup(const QList<int> &ids, QList<int> &idErrors)
    {
        idErrors.clear();
        QList<int> updates;
        for (int id : ids)
            if (m_menu->aboutToShow(id))
                updates.append(id);
        return updates;
    }

Q_SIGNALS:
    void LayoutUpdated(uint revision, int parent);
    void ItemActivationRequested(int id, uint timestamp);

private:
    MenuExport *m_menu;
};

// ---------------------------------------------------------------- KWin appmenu protocol
class MenuExport::Manager : public QWaylandClientExtensionTemplate<Manager>, public QtWayland::org_kde_kwin_appmenu_manager
{
public:
    Manager()
        : QWaylandClientExtensionTemplate<Manager>(1)
    {
        initialize();
    }
    ~Manager() override
    {
        for (QtWayland::org_kde_kwin_appmenu *m : std::as_const(menus))
            m->release();
        qDeleteAll(menus);
        if (isActive())
            wl_proxy_destroy(reinterpret_cast<wl_proxy *>(object()));
    }
    QHash<QWindow *, QtWayland::org_kde_kwin_appmenu *> menus;
};

// ---------------------------------------------------------------- MenuExport
MenuExport::MenuExport(QObject *parent)
    : QObject(parent)
{
    qDBusRegisterMetaType<FinderMenuNode>();
    qDBusRegisterMetaType<FinderMenuProps>();
    qDBusRegisterMetaType<QList<FinderMenuProps>>();
    qDBusRegisterMetaType<QList<QStringList>>();
    qDBusRegisterMetaType<QList<int>>();
    new DBusMenuAdaptor(this);
    m_registered = QDBusConnection::sessionBus().registerObject(kPath, this, QDBusConnection::ExportAdaptors);
    m_root.properties.insert(QStringLiteral("children-display"), QStringLiteral("submenu"));
    if (QGuiApplication::platformName().startsWith(u"wayland")) {
        m_manager = new Manager;
        connect(m_manager, &Manager::activeChanged, this, [this] {
            if (!m_manager->isActive())
                return;
            const auto pending = std::exchange(m_pending, {});
            for (const QPointer<QWindow> &w : pending)
                if (w)
                    announce(w);
        });
    }
}

MenuExport::~MenuExport()
{
    delete m_manager;
    if (m_registered)
        QDBusConnection::sessionBus().unregisterObject(kPath);
}

QString MenuExport::objectPath() const
{
    return kPath;
}

void MenuExport::attach(QObject *window)
{
    auto *w = qobject_cast<QWindow *>(window);
    if (!w || !m_manager || !m_registered)
        return;
    w->create();
    auto *wl = w->nativeInterface<QNativeInterface::Private::QWaylandWindow>();
    if (!wl)
        return;
    QPointer<QWindow> guard(w);
    connect(wl, &QNativeInterface::Private::QWaylandWindow::surfaceCreated, this, [this, guard] {
        if (guard)
            announce(guard);
    });
    connect(wl, &QNativeInterface::Private::QWaylandWindow::surfaceDestroyed, this, [this, guard] {
        if (auto *m = m_manager->menus.take(guard.data())) {
            m->release();
            delete m;
        }
    });
    connect(w, &QObject::destroyed, this, [this, w] {
        if (auto *m = m_manager->menus.take(w)) {
            m->release();
            delete m;
        }
    });
    if (wl->surface())
        announce(w);
}

void MenuExport::announce(QWindow *w)
{
    if (!m_manager->isActive()) {
        m_pending.append(w);
        return;
    }
    auto *wl = w->nativeInterface<QNativeInterface::Private::QWaylandWindow>();
    ::wl_surface *surface = wl ? wl->surface() : nullptr;
    if (!surface || m_manager->menus.contains(w))
        return;
    auto *menu = new QtWayland::org_kde_kwin_appmenu(m_manager->create(surface));
    menu->set_address(QDBusConnection::sessionBus().baseService(), kPath);
    m_manager->menus.insert(w, menu);
}

QStringList MenuExport::chord(const QString &shortcut)
{
    static const QHash<QChar, QString> mods{{QChar(0x2318), QStringLiteral("Control")},   // ⌘ (keyd sends Cmd as Ctrl)
                                            {QChar(0x21E7), QStringLiteral("Shift")},     // ⇧
                                            {QChar(0x2325), QStringLiteral("Alt")},       // ⌥
                                            {QChar(0x2303), QStringLiteral("Super")}};    // ⌃
    static const QHash<QString, QString> keys{{QStringLiteral("\u232B"), QStringLiteral("BackSpace")},
                                              {QStringLiteral("\u2326"), QStringLiteral("Delete")},
                                              {QStringLiteral("\u2191"), QStringLiteral("Up")},
                                              {QStringLiteral("\u2193"), QStringLiteral("Down")},
                                              {QStringLiteral("\u2190"), QStringLiteral("Left")},
                                              {QStringLiteral("\u2192"), QStringLiteral("Right")},
                                              {QStringLiteral("\u21E5"), QStringLiteral("Tab")},
                                              {QStringLiteral("\u21A9"), QStringLiteral("Return")},
                                              {QStringLiteral("\u238B"), QStringLiteral("Escape")},
                                              {QStringLiteral("Space"), QStringLiteral("space")}};
    QStringList out;
    int i = 0;
    while (i < shortcut.size() && mods.contains(shortcut.at(i)))
        out.append(mods.value(shortcut.at(i++)));
    const QString key = shortcut.mid(i);
    if (key.isEmpty())
        return {};
    if (!out.contains(u"Control"))   // ⌃ without ⌘ (Ctrl+Tab): as every Qt app exports it. Super says "besides ⌘"
        out.replaceInStrings(QStringLiteral("Super"), QStringLiteral("Control"));
    // dbusmenu order: modifiers first, Control before Shift/Alt like Qt's exporter
    std::sort(out.begin(), out.end(), [](const QString &a, const QString &b) {
        static const QStringList order{QStringLiteral("Control"), QStringLiteral("Alt"), QStringLiteral("Shift"), QStringLiteral("Super")};
        return order.indexOf(a) < order.indexOf(b);
    });
    out.append(keys.value(key, key));
    return out;
}

FinderMenuNode MenuExport::build(const QVariantMap &item, const QString &key)
{
    FinderMenuNode n;
    auto it = m_ids.constFind(key);
    n.id = it != m_ids.constEnd() ? *it : (m_ids[key] = m_nextId++);
    QVariantMap &p = n.properties;
    if (item.value(QStringLiteral("separator")).toBool()) {
        p.insert(QStringLiteral("type"), QStringLiteral("separator"));
        return n;
    }
    QString label = item.value(QStringLiteral("text")).toString();
    label.replace(u'_', QStringLiteral("__"));   // '_' marks a mnemonic in dbusmenu labels
    p.insert(QStringLiteral("label"), label);
    p.insert(QStringLiteral("enabled"), item.value(QStringLiteral("enabled"), true).toBool());
    p.insert(QStringLiteral("visible"), item.value(QStringLiteral("visible"), true).toBool());
    if (item.contains(QStringLiteral("checked"))) {
        p.insert(QStringLiteral("toggle-type"), item.value(QStringLiteral("radio")).toBool() ? QStringLiteral("radio") : QStringLiteral("checkmark"));
        p.insert(QStringLiteral("toggle-state"), item.value(QStringLiteral("checked")).toBool() ? 1 : 0);
    }
    if (item.contains(QStringLiteral("symbol")))   // our own menu bar draws it; not icon-name, which means an icon theme's
        p.insert(QStringLiteral("x-shelf-symbol"), item.value(QStringLiteral("symbol")));
    const QStringList c = chord(item.value(QStringLiteral("shortcut")).toString());
    if (!c.isEmpty())
        p.insert(QStringLiteral("shortcut"), QVariant::fromValue(QList<QStringList>{c}));
    const QString command = item.value(QStringLiteral("command")).toString();
    if (!command.isEmpty())
        m_commands.insert(n.id, command);
    const QVariantList kids = item.value(QStringLiteral("children")).toList();
    if (item.contains(QStringLiteral("children"))) {
        p.insert(QStringLiteral("children-display"), QStringLiteral("submenu"));
        for (int i = 0; i < kids.size(); ++i) {
            const QVariantMap k = kids.at(i).toMap();
            const QString part = k.value(QStringLiteral("separator")).toBool() ? QStringLiteral("#%1").arg(i)
                               : k.value(QStringLiteral("command")).toString().isEmpty() ? k.value(QStringLiteral("text")).toString()
                                                                                         : k.value(QStringLiteral("command")).toString();
            n.children.append(build(k, key + u'/' + part));
        }
    }
    return n;
}

void MenuExport::setMenu(const QVariantList &menu)
{
    m_menu = menu;
    m_commands.clear();
    FinderMenuNode root;
    root.properties.insert(QStringLiteral("children-display"), QStringLiteral("submenu"));
    QStringList titles;
    for (const QVariant &v : menu) {
        const QVariantMap m = v.toMap();
        titles.append(m.value(QStringLiteral("text")).toString());
        root.children.append(build(m, m.value(QStringLiteral("text")).toString()));
    }
    m_root = root;
    ++m_revision;
    Q_EMIT menuChanged();
    // Only a new top-level structure needs the shell to re-read everything; enabled states are re-read with
    // AboutToShow each time a menu opens.
    if (titles != m_topTitles && !m_inAboutToShow) {
        m_topTitles = titles;
        Q_EMIT layoutUpdated(m_revision, 0);
    }
}

const FinderMenuNode *MenuExport::find(const FinderMenuNode &from, int id) const
{
    if (from.id == id)
        return &from;
    for (const FinderMenuNode &c : from.children)
        if (const FinderMenuNode *hit = find(c, id))
            return hit;
    return nullptr;
}

FinderMenuNode MenuExport::trimmed(const FinderMenuNode &n, int depth)
{
    FinderMenuNode out{n.id, n.properties, {}};
    if (depth != 0)
        for (const FinderMenuNode &c : n.children)
            out.children.append(trimmed(c, depth < 0 ? -1 : depth - 1));
    return out;
}

FinderMenuNode MenuExport::layout(int parentId, int depth) const
{
    const FinderMenuNode *n = find(m_root, parentId);
    return n ? trimmed(*n, depth) : FinderMenuNode{-1, {}, {}};
}

int MenuExport::idFor(const QString &command) const
{
    for (auto it = m_commands.constBegin(); it != m_commands.constEnd(); ++it)
        if (it.value() == command)
            return it.key();
    return -1;
}

bool MenuExport::aboutToShow(int id)
{
    Q_UNUSED(id)
    m_inAboutToShow = true;
    Q_EMIT aboutToShowRequested();   // QML rebuilds the tree now (direct connection)
    m_inAboutToShow = false;
    return false;   // the caller re-reads the subtree anyway
}

void MenuExport::event(int id, const QString &eventId)
{
    if (eventId != u"clicked")
        return;
    const QString command = m_commands.value(id);
    if (command.isEmpty())
        return;
    // after the D-Bus reply: a command may open windows or alerts
    QTimer::singleShot(0, this, [this, command] { Q_EMIT triggered(command); });
}

#include "menuexport.moc"
