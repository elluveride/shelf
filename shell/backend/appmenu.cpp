#include "appmenu.h"
#include "dbusarg.h"

#include <QDBusArgument>
#include <QDBusConnection>
#include <QDBusConnectionInterface>
#include <QDBusInterface>
#include <QDBusMessage>
#include <QDBusMetaType>
#include <QDBusObjectPath>
#include <QDateTime>
#include <QTimer>

// ---------------------------------------------------------------- marshalling (ia{sv}av)
QDBusArgument &operator<<(QDBusArgument &arg, const DBusMenuLayoutItem &item)
{
    arg.beginStructure();
    arg << item.id << item.properties;
    arg.beginArray(qMetaTypeId<QDBusVariant>());
    for (const DBusMenuLayoutItem &child : item.children)
        arg << QDBusVariant(QVariant::fromValue(child));
    arg.endArray();
    arg.endStructure();
    return arg;
}

const QDBusArgument &operator>>(const QDBusArgument &arg, DBusMenuLayoutItem &item)
{
    arg.beginStructure();
    arg >> item.id >> item.properties;
    arg.beginArray();
    item.children.clear();
    while (!arg.atEnd()) {
        QDBusVariant v;
        arg >> v;
        DBusMenuLayoutItem child;
        if (!dbusHolds(v.variant(), QLatin1StringView("(ia{sv}av)")))
            continue;
        v.variant().value<QDBusArgument>() >> child;
        item.children.append(child);
    }
    arg.endArray();
    arg.endStructure();
    return arg;
}

static const QString kIface = QStringLiteral("com.canonical.dbusmenu");

AppMenu::AppMenu(QObject *parent)
    : QObject(parent)
{
    qDBusRegisterMetaType<DBusMenuLayoutItem>();
}

AppMenu *AppMenu::create(QQmlEngine *, QJSEngine *)
{
    static AppMenu *instance = new AppMenu;
    QJSEngine::setObjectOwnership(instance, QJSEngine::CppOwnership);
    return instance;
}

void AppMenu::setAddress(const QString &service, const QString &path)
{
    if (service == m_service && path == m_path)
        return;
    auto bus = QDBusConnection::sessionBus();
    if (!m_service.isEmpty()) {
        bus.disconnect(m_service, m_path, kIface, QStringLiteral("LayoutUpdated"), this, SLOT(reload()));
        bus.disconnect(m_service, m_path, kIface, QStringLiteral("ItemsPropertiesUpdated"), this, SLOT(reload()));
    }
    m_service = service;
    m_path = path;
    m_root = {};
    m_retries = 0;
    if (!m_service.isEmpty()) {
        bus.connect(m_service, m_path, kIface, QStringLiteral("LayoutUpdated"), this, SLOT(reload()));
        bus.connect(m_service, m_path, kIface, QStringLiteral("ItemsPropertiesUpdated"), this, SLOT(reload()));
        reload();
    }
    Q_EMIT changed();
}

void AppMenu::reload()
{
    DBusMenuLayoutItem root;
    if (fetch(0, &root)) {
        m_retries = 0;
        m_root = root;
        Q_EMIT changed();
    } else if (m_retries < 12) {
        // KWin forwards the appmenu address as soon as the client sets it, which is often before the app has
        // exported the object. Retry with backoff (~4 s total) for the same address.
        const QString service = m_service, path = m_path;
        QTimer::singleShot(50 * (1 << std::min(m_retries++, 4)), this, [this, service, path] {
            if (service == m_service && path == m_path)
                reload();
        });
    }
}

bool AppMenu::fetch(int parentId, DBusMenuLayoutItem *out)
{
    if (m_service.isEmpty())
        return false;
    QDBusMessage call = QDBusMessage::createMethodCall(m_service, m_path, kIface, QStringLiteral("GetLayout"));
    call << parentId << -1 << QStringList();
    const QDBusMessage reply = QDBusConnection::sessionBus().call(call, QDBus::Block, 500);
    if (reply.type() != QDBusMessage::ReplyMessage || reply.arguments().size() < 2) {
        if (m_retries >= 11)
            qWarning("dbusmenu GetLayout(%d) on %s%s failed: %s", parentId, qPrintable(m_service), qPrintable(m_path),
                     qPrintable(reply.errorMessage()));
        return false;
    }
    if (!dbusHolds(reply.arguments().at(1), QLatin1StringView("(ia{sv}av)")))
        return false;
    reply.arguments().at(1).value<QDBusArgument>() >> *out;
    return true;
}

const DBusMenuLayoutItem *AppMenu::find(const DBusMenuLayoutItem &from, int id) const
{
    if (from.id == id)
        return &from;
    for (const DBusMenuLayoutItem &c : from.children)
        if (const DBusMenuLayoutItem *hit = find(c, id))
            return hit;
    return nullptr;
}

DBusMenuLayoutItem *AppMenu::find(DBusMenuLayoutItem &from, int id)
{
    return const_cast<DBusMenuLayoutItem *>(std::as_const(*this).find(std::as_const(from), id));
}

QString AppMenu::cleanLabel(QString label)
{
    // dbusmenu uses "_" for mnemonics and "__" for a literal underscore; Qt apps sometimes leak "&".
    label.replace(QStringLiteral("__"), QStringLiteral("\x01"));
    label.remove(u'_');
    label.replace(u'\x01', u'_');
    label.replace(QStringLiteral("&&"), QStringLiteral("\x01"));
    label.remove(u'&');
    label.replace(u'\x01', u'&');
    return label;
}

QString AppMenu::shortcutText(const QVariant &shortcut)
{
    // aas: we show only the first chord. Cmd is physical Alt remapped to emit Ctrl (5.10), so Ctrl reads as ⌘.
    QList<QStringList> chords;
    if (dbusHolds(shortcut, QLatin1StringView("aas"))) {
        const QDBusArgument arg = shortcut.value<QDBusArgument>();
        arg >> chords;
    } else {
        for (const QVariant &v : shortcut.toList())
            chords << v.toStringList();
    }
    if (chords.isEmpty() || chords.first().isEmpty())
        return {};
    QString mods, key;
    const QStringList &c = chords.first();
    bool ctrl = false, shift = false, alt = false, super = false;
    for (const QString &part : c) {
        if (part == u"Control") ctrl = true;
        else if (part == u"Shift") shift = true;
        else if (part == u"Alt") alt = true;
        else if (part == u"Super") super = true;
        else key = part;
    }
    // macOS order: ⌃ ⌥ ⇧ ⌘ (Super shows as ⌃ since physical Super is Option... keep it distinct)
    if (super) mods += u"⌃";
    if (alt) mods += u"⌥";
    if (shift) mods += u"⇧";
    if (ctrl) mods += u"⌘";
    static const QHash<QString, QString> keys = {
        {QStringLiteral("Return"), QStringLiteral("↩")}, {QStringLiteral("Enter"), QStringLiteral("↩")},
        {QStringLiteral("Escape"), QStringLiteral("⎋")}, {QStringLiteral("Delete"), QStringLiteral("⌦")},
        {QStringLiteral("BackSpace"), QStringLiteral("⌫")}, {QStringLiteral("Tab"), QStringLiteral("⇥")},
        {QStringLiteral("Left"), QStringLiteral("←")}, {QStringLiteral("Right"), QStringLiteral("→")},
        {QStringLiteral("Up"), QStringLiteral("↑")}, {QStringLiteral("Down"), QStringLiteral("↓")},
        {QStringLiteral("space"), QStringLiteral("Space")}, {QStringLiteral("plus"), QStringLiteral("+")},
        {QStringLiteral("minus"), QStringLiteral("-")}, {QStringLiteral("comma"), QStringLiteral(",")},
        {QStringLiteral("period"), QStringLiteral(".")}, {QStringLiteral("slash"), QStringLiteral("/")},
        {QStringLiteral("equal"), QStringLiteral("=")}, {QStringLiteral("Page_Up"), QStringLiteral("⇞")},
        {QStringLiteral("Page_Down"), QStringLiteral("⇟")}, {QStringLiteral("Home"), QStringLiteral("↖")},
        {QStringLiteral("End"), QStringLiteral("↘")}, {QStringLiteral("question"), QStringLiteral("?")},
    };
    key = keys.value(key, key.size() == 1 ? key.toUpper() : key);
    return mods + key;
}

QVariantMap AppMenu::toMap(const DBusMenuLayoutItem &item)
{
    const QVariantMap &p = item.properties;
    QVariantMap m;
    m[QStringLiteral("id")] = item.id;
    m[QStringLiteral("dbus")] = true;
    if (p.value(QStringLiteral("type")).toString() == u"separator") {
        m[QStringLiteral("separator")] = true;
        return m;
    }
    m[QStringLiteral("text")] = cleanLabel(p.value(QStringLiteral("label")).toString());
    m[QStringLiteral("disabled")] = !p.value(QStringLiteral("enabled"), true).toBool();
    m[QStringLiteral("submenu")] = p.value(QStringLiteral("children-display")).toString() == u"submenu" || !item.children.isEmpty();
    const QString toggle = p.value(QStringLiteral("toggle-type")).toString();
    if (!toggle.isEmpty()) {
        m[QStringLiteral("toggle")] = toggle;
        m[QStringLiteral("checked")] = p.value(QStringLiteral("toggle-state")).toInt() == 1;
    }
    if (p.contains(QStringLiteral("shortcut")))
        m[QStringLiteral("shortcut")] = shortcutText(p.value(QStringLiteral("shortcut")));
    return m;
}

QVariantList AppMenu::topLevel() const
{
    QVariantList out;
    for (const DBusMenuLayoutItem &c : m_root.children)
        if (c.properties.value(QStringLiteral("visible"), true).toBool())
            out << toMap(c);
    return out;
}

QVariantList AppMenu::items(int id)
{
    if (m_service.isEmpty())
        return {};
    QDBusMessage about = QDBusMessage::createMethodCall(m_service, m_path, kIface, QStringLiteral("AboutToShow"));
    about << id;
    const QDBusMessage r = QDBusConnection::sessionBus().call(about, QDBus::Block, 300);
    // AboutToShow returns needUpdate; refresh the subtree either way (cheap, and apps lie).
    Q_UNUSED(r)
    DBusMenuLayoutItem sub;
    if (fetch(id, &sub)) {
        if (DBusMenuLayoutItem *node = find(m_root, id))
            node->children = sub.children;
    }
    QVariantList out;
    if (const DBusMenuLayoutItem *node = find(m_root, id))
        for (const DBusMenuLayoutItem &c : node->children)
            if (c.properties.value(QStringLiteral("visible"), true).toBool())
                out << toMap(c);
    return tidySeparators(out);
}

QVariantList AppMenu::tidySeparators(const QVariantList &items)
{
    // Hidden items leave separators back to back or at the ends; macOS never shows those.
    QVariantList out;
    for (const QVariant &v : items) {
        const bool sep = v.toMap().value(QStringLiteral("separator")).toBool();
        if (sep && (out.isEmpty() || out.last().toMap().value(QStringLiteral("separator")).toBool()))
            continue;
        out << v;
    }
    while (!out.isEmpty() && out.last().toMap().value(QStringLiteral("separator")).toBool())
        out.removeLast();
    return out;
}

void AppMenu::activate(int id)
{
    if (m_service.isEmpty())
        return;
    QDBusMessage ev = QDBusMessage::createMethodCall(m_service, m_path, kIface, QStringLiteral("Event"));
    ev << id << QStringLiteral("clicked") << QVariant::fromValue(QDBusVariant(QString())) << uint(QDateTime::currentSecsSinceEpoch());
    QDBusConnection::sessionBus().asyncCall(ev);
}

QVariantList AppMenu::searchAll(const QString &query) const
{
    QVariantList out;
    const QString q = query.trimmed();
    if (q.isEmpty())
        return out;
    std::function<void(const DBusMenuLayoutItem &, const QString &)> walk = [&](const DBusMenuLayoutItem &n, const QString &path) {
        for (const DBusMenuLayoutItem &c : n.children) {
            const QString label = cleanLabel(c.properties.value(QStringLiteral("label")).toString());
            const QString here = path.isEmpty() ? label : path + QStringLiteral(" ▸ ") + label;
            if (c.children.isEmpty()) {
                if (label.contains(q, Qt::CaseInsensitive) && c.properties.value(QStringLiteral("enabled"), true).toBool())
                    out << QVariantMap{{QStringLiteral("id"), c.id}, {QStringLiteral("text"), label}, {QStringLiteral("path"), here}};
            } else {
                walk(c, here);
            }
        }
    };
    walk(m_root, {});
    return out;
}

// ---------------------------------------------------------------- registrar stub
AppMenuRegistrar::AppMenuRegistrar(QObject *parent)
    : QObject(parent)
{
    auto bus = QDBusConnection::sessionBus();
    const auto reply = bus.interface()->registerService(QStringLiteral("com.canonical.AppMenu.Registrar"),
                                                         QDBusConnectionInterface::DontQueueService,
                                                         QDBusConnectionInterface::DontAllowReplacement);
    if (reply.isValid() && reply.value() == QDBusConnectionInterface::ServiceRegistered)
        bus.registerObject(QStringLiteral("/com/canonical/AppMenu/Registrar"), this, QDBusConnection::ExportScriptableSlots);
}

void AppMenuRegistrar::RegisterWindow(uint, const QDBusObjectPath &) {}
void AppMenuRegistrar::UnregisterWindow(uint) {}
QString AppMenuRegistrar::GetMenuForWindow(uint, QDBusObjectPath &menuObjectPath)
{
    menuObjectPath = QDBusObjectPath(QStringLiteral("/"));
    return {};
}
