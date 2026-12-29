#include "appmenu.h"
#include "dbusarg.h"

#include <QDBusArgument>
#include <QDBusConnection>
#include <QDBusConnectionInterface>
#include <QDBusInterface>
#include <QDBusMessage>
#include <QDBusMetaType>
#include <QDBusObjectPath>
#include <QDBusPendingCallWatcher>
#include <QDateTime>

#include <algorithm>
#include <functional>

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

// How often a menu that isn't there is asked for again: quickly at first (KWin forwards the address before the app has
// exported the object), then every two seconds for half a minute.
static int retryDelay(int failures) { return failures <= 8 ? 50 * (1 << std::min(failures - 1, 4)) : failures <= 20 ? 2000 : -1; }

static bool isMissing(QDBusError::ErrorType e)
{
    return e == QDBusError::UnknownObject || e == QDBusError::UnknownInterface || e == QDBusError::UnknownMethod || e == QDBusError::ServiceUnknown;
}

AppMenu::AppMenu(QObject *parent)
    : QObject(parent)
{
    qDBusRegisterMetaType<DBusMenuLayoutItem>();
    m_timer.setSingleShot(true);
    connect(&m_timer, &QTimer::timeout, this, &AppMenu::reload);
}

AppMenu *AppMenu::create(QQmlEngine *, QJSEngine *)
{
    static AppMenu *instance = new AppMenu(nullptr);
    QJSEngine::setObjectOwnership(instance, QJSEngine::CppOwnership);
    return instance;
}

void AppMenu::setAddress(const QString &service, const QString &path)
{
    if (service == m_service && path == m_path) {
        if (!m_service.isEmpty() && !valid() && !m_timer.isActive())   // given up on; its window is in front again
            m_timer.start(0);
        return;
    }
    auto bus = QDBusConnection::sessionBus();
    if (!m_service.isEmpty()) {
        bus.disconnect(m_service, m_path, kIface, QStringLiteral("LayoutUpdated"), this, SLOT(layoutUpdated()));
        bus.disconnect(m_service, m_path, kIface, QStringLiteral("ItemsPropertiesUpdated"), this, SLOT(layoutUpdated()));
    }
    m_timer.stop();
    m_service = service;
    m_path = path;
    m_root = {};
    m_failures = 0;
    m_warned = false;
    if (!m_service.isEmpty()) {
        bus.connect(m_service, m_path, kIface, QStringLiteral("LayoutUpdated"), this, SLOT(layoutUpdated()));
        bus.connect(m_service, m_path, kIface, QStringLiteral("ItemsPropertiesUpdated"), this, SLOT(layoutUpdated()));
        // the first look waits for the answer, so switching apps doesn't flash the fallback menus
        DBusMenuLayoutItem root;
        if (fetch(0, &root)) m_root = root;
        else failed();
    }
    Q_EMIT changed();
}

// Qt sends LayoutUpdated in bursts, and also for a menu bar whose object it has taken off the bus (a window without a
// menu bar of its own): one look per burst, never a chain of retries per signal.
void AppMenu::layoutUpdated()
{
    const int soon = m_failures ? 50 : 0;
    if (!m_timer.isActive() || m_timer.remainingTime() > soon) m_timer.start(soon);
}

void AppMenu::reload()
{
    if (m_service.isEmpty()) return;
    auto *w = new QDBusPendingCallWatcher(QDBusConnection::sessionBus().asyncCall(layoutCall(0), 2000), this);
    connect(w, &QDBusPendingCallWatcher::finished, this, [this, w, service = m_service, path = m_path] {
        w->deleteLater();
        if (service != m_service || path != m_path) return;
        DBusMenuLayoutItem root;
        if (read(w->reply(), 0, &root)) {
            m_failures = 0;
            m_root = root;
            Q_EMIT changed();
        } else failed();
    });
}

void AppMenu::failed()
{
    const int delay = m_gone ? -1 : retryDelay(++m_failures);
    if (delay >= 0) {
        if (!m_timer.isActive()) m_timer.start(delay);
    } else if (!m_root.children.isEmpty()) {   // it went away for good: back to the fallback menus
        m_root = {};
        Q_EMIT changed();
    }
}

QDBusMessage AppMenu::layoutCall(int parentId) const
{
    QDBusMessage call = QDBusMessage::createMethodCall(m_service, m_path, kIface, QStringLiteral("GetLayout"));
    call << parentId << -1 << QStringList();
    return call;
}

bool AppMenu::read(const QDBusMessage &reply, int parentId, DBusMenuLayoutItem *out)
{
    m_gone = false;
    if (reply.type() != QDBusMessage::ReplyMessage || reply.arguments().size() < 2) {
        const QDBusError::ErrorType e = QDBusError(reply).type();
        m_gone = e == QDBusError::ServiceUnknown && m_service.startsWith(u':');   // such a name never comes back
        // a menu that isn't there (yet, or any more) is normal; anything else is worth one line per menu
        if (!isMissing(e) && m_failures >= 8 && !m_warned) {
            m_warned = true;
            qWarning("dbusmenu GetLayout(%d) on %s%s failed: %s", parentId, qPrintable(m_service), qPrintable(m_path),
                     qPrintable(reply.errorMessage()));
        }
        return false;
    }
    if (!dbusHolds(reply.arguments().at(1), QLatin1StringView("(ia{sv}av)")))
        return false;
    reply.arguments().at(1).value<QDBusArgument>() >> *out;
    return true;
}

bool AppMenu::fetch(int parentId, DBusMenuLayoutItem *out)
{
    return !m_service.isEmpty() && read(QDBusConnection::sessionBus().call(layoutCall(parentId), QDBus::Block, 500), parentId, out);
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
    // Qt's export makes "_&" of a "&&"; one with a space behind it is no mnemonic either.
    label.replace(QStringLiteral("__"), QStringLiteral("\x01"));
    label.replace(QStringLiteral("_&"), QStringLiteral("&&"));
    label.remove(u'_');
    label.replace(u'\x01', u'_');
    label.replace(QStringLiteral("&&"), QStringLiteral("\x01"));
    label.replace(QStringLiteral("& "), QStringLiteral("\x01 "));
    label.remove(u'&');
    label.replace(u'\x01', u'&');
    return label;
}

QString AppMenu::shortcutText(const QVariant &shortcut)
{
    // aas: only the first chord shows. keyd sends Cmd as Ctrl for the keys most apps know, and as Meta ("Super") for the rest and
    // for whoever takes Cmd itself (Terminal, where Ctrl+C has to stay the interrupt). So either alone is ⌘ and both together
    // are ⌃⌘. Tab is the exception: Cmd+Tab never reaches an app, an app's Ctrl+Tab is pressed with Ctrl.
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
    const bool plainCtrl = ctrl && !super && (key == u"Tab" || key == u"Backtab");
    // macOS order: ⌃ ⌥ ⇧ ⌘
    if ((super && ctrl) || plainCtrl) mods += u"⌃";
    if (alt) mods += u"⌥";
    if (shift) mods += u"⇧";
    if ((super || ctrl) && !plainCtrl) mods += u"⌘";
    static const QHash<QString, QString> keys = {
        {QStringLiteral("Return"), QStringLiteral("↩")}, {QStringLiteral("Enter"), QStringLiteral("↩")},
        {QStringLiteral("Escape"), QStringLiteral("⎋")}, {QStringLiteral("Delete"), QStringLiteral("⌦")},
        {QStringLiteral("BackSpace"), QStringLiteral("⌫")}, {QStringLiteral("Tab"), QStringLiteral("⇥")}, {QStringLiteral("Backtab"), QStringLiteral("⇥")},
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
    if (const QString s = p.value(QStringLiteral("x-shelf-symbol")).toString(); !s.isEmpty())   // Finder's Go menu
        m[QStringLiteral("icon")] = s;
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
    m_answered = fetch(id, &sub);
    if (m_answered) {
        if (DBusMenuLayoutItem *node = find(m_root, id))
            node->children = sub.children;
        else if (id == 0)
            m_root = sub;
    } else {
        layoutUpdated();   // gone, or not there yet: look again (changed() says when it is)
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
