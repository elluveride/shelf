#include "statusitems.h"
#include "icons.h"

#include <QCoreApplication>
#include <QDBusArgument>
#include <QDBusConnection>
#include <QDBusConnectionInterface>
#include <QDBusMessage>
#include <QDBusPendingCallWatcher>
#include <QDBusPendingReply>
#include <QDBusServiceWatcher>
#include <QDir>
#include <QIcon>
#include <QPainter>
#include <QtEndian>

#include <algorithm>
#include <cmath>

#include "appmenu.h"
#include "dbusarg.h"

using namespace Qt::StringLiterals;

namespace
{
const QString kWatcher = u"org.kde.StatusNotifierWatcher"_s;
const QString kWatcherPath = u"/StatusNotifierWatcher"_s;
const QString kItem = u"org.kde.StatusNotifierItem"_s;
constexpr int kIconPx = 64;   // decoded size; the menu bar scales it down
StatusItems *s_instance = nullptr;

// a(iiay): ARGB32 in network byte order, several sizes; the largest that isn't absurd
QImage largestPixmap(const QVariant &v)
{
    if (!dbusHolds(v, "a(iiay)"_L1))
        return {};
    const auto arg = v.value<QDBusArgument>();
    QImage best;
    arg.beginArray();
    while (!arg.atEnd()) {
        int w = 0, h = 0;
        QByteArray data;
        arg.beginStructure();
        arg >> w >> h >> data;
        arg.endStructure();
        if (w <= 0 || h <= 0 || w > 1024 || h > 1024 || data.size() < qsizetype(w) * h * 4 || w <= best.width())
            continue;
        QImage img(w, h, QImage::Format_ARGB32);
        for (int y = 0; y < h; ++y) {
            auto *line = reinterpret_cast<QRgb *>(img.scanLine(y));
            for (int x = 0; x < w; ++x)
                line[x] = qFromBigEndian<quint32>(data.constData() + (qsizetype(y) * w + x) * 4);
        }
        best = img;
    }
    arg.endArray();
    return best;
}

QImage themeIcon(const QString &name, const QString &themePath)
{
    if (name.isEmpty())
        return {};
    if (name.startsWith(u'/'))
        return QImage(name);
    if (!themePath.isEmpty()) {   // the app's own icon folder: flat, or a theme tree below it
        for (const QString &sub : {QString(), u"/hicolor/scalable/apps"_s, u"/hicolor/48x48/apps"_s, u"/hicolor/32x32/apps"_s,
                                   u"/hicolor/24x24/apps"_s, u"/hicolor/22x22/apps"_s, u"/hicolor/16x16/apps"_s})
            for (const char *ext : {".svg", ".png"}) {
                const QString file = themePath + sub + u'/' + name + QString::fromLatin1(ext);
                if (QFile::exists(file))
                    return QIcon(file).pixmap(kIconPx, kIconPx).toImage();
            }
    }
    return QIcon::fromTheme(name).pixmap(kIconPx, kIconPx).toImage();
}
}

StatusItems::StatusItems(QObject *parent)
    : QObject(parent), m_menu(new AppMenu(this))
{
    s_instance = this;
    connect(m_menu, &AppMenu::changed, this, [this] { if (m_menu->valid()) Q_EMIT menuArrived(); });
    auto bus = QDBusConnection::sessionBus();
    if (!bus.isConnected())
        return;
    // the watcher may start after the shell, or restart with kded6
    m_watch = new QDBusServiceWatcher(kWatcher, bus, QDBusServiceWatcher::WatchForOwnerChange, this);
    connect(m_watch, &QDBusServiceWatcher::serviceRegistered, this, &StatusItems::registerHost);
    connect(m_watch, &QDBusServiceWatcher::serviceUnregistered, this, [this] {
        m_items.clear();
        Q_EMIT changed();
    });
    // an app that crashed: some watchers never report its item gone
    m_owners = new QDBusServiceWatcher(this);
    m_owners->setConnection(bus);
    m_owners->setWatchMode(QDBusServiceWatcher::WatchForUnregistration);
    connect(m_owners, &QDBusServiceWatcher::serviceUnregistered, this, [this](const QString &service) {
        m_owners->removeWatchedService(service);
        if (m_items.removeIf([&](const Item &i) { return i.service == service; }))
            Q_EMIT changed();
    });
    bus.connect(kWatcher, kWatcherPath, kWatcher, u"StatusNotifierItemRegistered"_s, this, SLOT(add(QString)));
    bus.connect(kWatcher, kWatcherPath, kWatcher, u"StatusNotifierItemUnregistered"_s, this, SLOT(remove(QString)));
    for (const char *signal : {"NewIcon", "NewAttentionIcon", "NewOverlayIcon", "NewTitle", "NewStatus", "NewToolTip", "NewMenu"})
        bus.connect(QString(), QString(), kItem, QString::fromLatin1(signal), this, SLOT(itemSignal()));
    if (bus.interface()->isServiceRegistered(kWatcher))
        registerHost();
}

StatusItems::~StatusItems()
{
    if (s_instance == this)
        s_instance = nullptr;
}

StatusItems *StatusItems::create(QQmlEngine *, QJSEngine *)
{
    static auto *instance = new StatusItems(nullptr);
    QJSEngine::setObjectOwnership(instance, QJSEngine::CppOwnership);
    return instance;
}

// Apps (Qt, Electron) only show an item while a host is registered.
void StatusItems::registerHost()
{
    auto bus = QDBusConnection::sessionBus();
    const QString host = u"org.kde.StatusNotifierHost-%1"_s.arg(QCoreApplication::applicationPid());
    bus.registerService(host);
    auto m = QDBusMessage::createMethodCall(kWatcher, kWatcherPath, kWatcher, u"RegisterStatusNotifierHost"_s);
    m << host;
    bus.asyncCall(m);
    auto get = QDBusMessage::createMethodCall(kWatcher, kWatcherPath, u"org.freedesktop.DBus.Properties"_s, u"Get"_s);
    get << kWatcher << u"RegisteredStatusNotifierItems"_s;
    auto *w = new QDBusPendingCallWatcher(bus.asyncCall(get), this);
    connect(w, &QDBusPendingCallWatcher::finished, this, [this, w] {
        w->deleteLater();
        const QDBusPendingReply<QDBusVariant> r = *w;
        if (!r.isError())
            for (const QString &a : r.value().variant().toStringList())
                add(a);
    });
}

QPair<QString, QString> StatusItems::splitAddress(const QString &address)
{
    const qsizetype slash = address.indexOf(u'/');
    if (slash < 0)
        return {address, u"/StatusNotifierItem"_s};
    return {address.left(slash), address.mid(slash)};
}

QString StatusItems::keyFor(const QString &service, const QString &path)
{
    QString key = service + path;
    for (QChar &c : key)
        if (!(c.unicode() < 128 && c.isLetterOrNumber()) && c != u'.' && c != u'-')
            c = u'_';
    return key;
}

StatusItems::Item *StatusItems::find(const QString &key)
{
    for (Item &i : m_items)
        if (i.key == key)
            return &i;
    return nullptr;
}

void StatusItems::add(const QString &address)
{
    const auto [service, path] = splitAddress(address);
    const QString key = keyFor(service, path);
    if (service.isEmpty() || find(key))
        return;
    Item i;
    i.key = key;
    i.service = service;
    i.path = path;
    m_items << i;
    m_owners->addWatchedService(service);
    refresh(key);
}

void StatusItems::remove(const QString &address)
{
    const auto [service, path] = splitAddress(address);
    if (m_items.removeIf([&](const Item &i) { return i.key == keyFor(service, path); }))
        Q_EMIT changed();
}

void StatusItems::itemSignal()
{
    // the signal's sender is the unique name; items may be listed by a well-known one
    const QString sender = message().service(), path = message().path();
    QStringList keys;
    for (const Item &i : std::as_const(m_items))
        if (i.path == path && (i.service == sender || !i.service.startsWith(u':')))
            keys << i.key;
    for (const QString &k : std::as_const(keys))
        refresh(k);
}

void StatusItems::refresh(const QString &key)
{
    const Item *it = find(key);
    if (!it)
        return;
    auto m = QDBusMessage::createMethodCall(it->service, it->path, u"org.freedesktop.DBus.Properties"_s, u"GetAll"_s);
    m << kItem;
    auto *w = new QDBusPendingCallWatcher(QDBusConnection::sessionBus().asyncCall(m), this);
    connect(w, &QDBusPendingCallWatcher::finished, this, [this, w, key] {
        w->deleteLater();
        const QDBusPendingReply<QVariantMap> r = *w;
        Item *i = find(key);
        if (!i || r.isError())
            return;
        const QVariantMap p = r.value();
        i->id = p.value(u"Id"_s).toString();
        i->title = p.value(u"Title"_s).toString();
        i->status = p.value(u"Status"_s).toString();
        i->itemIsMenu = p.value(u"ItemIsMenu"_s).toBool();
        i->menu = p.value(u"Menu"_s).value<QDBusObjectPath>().path();
        if (i->menu == u"/" || i->menu == u"/NO_DBUSMENU")
            i->menu.clear();
        const QString themePath = p.value(u"IconThemePath"_s).toString();
        QImage icon;
        if (i->status == u"NeedsAttention") {
            icon = themeIcon(p.value(u"AttentionIconName"_s).toString(), themePath);
            if (icon.isNull())
                icon = largestPixmap(p.value(u"AttentionIconPixmap"_s));
        }
        if (icon.isNull())
            icon = themeIcon(p.value(u"IconName"_s).toString(), themePath);
        if (icon.isNull())
            icon = largestPixmap(p.value(u"IconPixmap"_s));
        if (icon.isNull() && !i->id.isEmpty()) {   // no usable picture: its app's icon, if Shelf knows the app
            const QString app = ShelfKit::Icons::forApp(i->id, p.value(u"IconName"_s).toString());
            if (ShelfKit::Icons::look(app).source != ShelfKit::Icons::Source::Letter)
                icon = ShelfKit::Icons::render(app, kIconPx);
        }
        if (key == m_open && !i->menu.isEmpty())   // its menu moved to another object while it is open
            m_menu->setAddress(i->service, i->menu);
        i->icon = icon;
        i->ready = true;
        ++i->rev;
        Q_EMIT changed();
    });
}

QVariantList StatusItems::items() const
{
    QVariantList out;
    for (const Item &i : m_items)
        if (i.ready && i.status != u"Passive")
            out << QVariantMap{{u"key"_s, i.key}, {u"id"_s, i.id.isEmpty() ? i.title : i.id}, {u"title"_s, i.title.isEmpty() ? i.id : i.title},
                               {u"attention"_s, i.status == u"NeedsAttention"}, {u"hasMenu"_s, !i.menu.isEmpty()},
                               {u"hasIcon"_s, !i.icon.isNull()}, {u"rev"_s, i.rev}};
    return out;
}

QImage StatusItems::iconFor(const QString &key) const
{
    for (const Item &i : m_items)
        if (i.key == key)
            return i.icon;
    return {};
}

QVariantList StatusItems::openMenu(const QString &key)
{
    const Item *i = find(key);
    if (!i || i->menu.isEmpty())
        return {};
    m_open = key;
    m_menu->setAddress(i->service, i->menu);
    const QVariantList rows = m_menu->items(0);
    if (rows.isEmpty() || !m_menu->answered()) {   // rows of a menu that has gone would do nothing when clicked
        refresh(key);   // maybe the app exports it somewhere else by now; menuArrived() follows
        return {};
    }
    return rows;
}

QVariantList StatusItems::menuItems(int id) { return m_menu->items(id); }
void StatusItems::activateMenu(int id) { m_menu->activate(id); }

void StatusItems::call(const QString &key, const QString &method, const QVariantList &args)
{
    const Item *i = find(key);
    if (!i)
        return;
    auto m = QDBusMessage::createMethodCall(i->service, i->path, kItem, method);
    m.setArguments(args);
    QDBusConnection::sessionBus().asyncCall(m);
}

void StatusItems::activate(const QString &key, int x, int y) { call(key, u"Activate"_s, {x, y}); }
void StatusItems::secondaryActivate(const QString &key, int x, int y) { call(key, u"SecondaryActivate"_s, {x, y}); }
void StatusItems::scroll(const QString &key, int delta) { call(key, u"Scroll"_s, {delta, u"vertical"_s}); }

QImage StatusItems::templated(const QImage &icon, const QColor &ink)
{
    if (icon.isNull())
        return {};
    QImage img = icon.convertToFormat(QImage::Format_ARGB32);
    // one colour (whatever it is) = a template image: every opaque pixel within a small distance of the mean
    double r = 0, g = 0, b = 0, n = 0;
    const auto each = [&img](auto &&fn) {
        for (int y = 0; y < img.height(); ++y) {
            auto *line = reinterpret_cast<QRgb *>(img.scanLine(y));
            for (int x = 0; x < img.width(); ++x)
                fn(line[x]);
        }
    };
    each([&](QRgb &p) { const double a = qAlpha(p) / 255.0; r += a * qRed(p); g += a * qGreen(p); b += a * qBlue(p); n += a; });
    if (n <= 0)
        return img;
    r /= n; g /= n; b /= n;
    double spread = 0;
    each([&](QRgb &p) {
        spread += qAlpha(p) / 255.0 * (std::abs(qRed(p) - r) + std::abs(qGreen(p) - g) + std::abs(qBlue(p) - b));
    });
    const bool flat = spread / n < 40;
    const bool lightInk = ink.lightnessF() > 0.5;
    each([&](QRgb &p) {
        const int a = int(std::lround(qAlpha(p) * ink.alphaF()));
        if (flat) {
            p = qRgba(ink.red(), ink.green(), ink.blue(), a);
        } else {   // colour art: grey, lifted towards the ink so it reads on the bar
            const int grey = qGray(p);
            const int v = lightInk ? 90 + grey * 165 / 255 : grey * 165 / 255;
            p = qRgba(v, v, v, a);
        }
    });
    return img;
}

QImage StatusItemIconProvider::requestImage(const QString &id, QSize *size, const QSize &requestedSize)
{
    // <key>/<rrggbbaa>/<rev>
    const QString key = id.section(u'/', 0, 0), ink = id.section(u'/', 1, 1);
    bool ok = false;
    const quint32 v = ink.toUInt(&ok, 16);
    const QColor c = ok ? QColor(int(v >> 24), int(v >> 16 & 255), int(v >> 8 & 255), int(v & 255)) : QColor(Qt::white);
    QImage img = s_instance ? StatusItems::templated(s_instance->iconFor(key), c) : QImage();
    if (img.isNull()) {
        img = QImage(1, 1, QImage::Format_ARGB32);
        img.fill(Qt::transparent);
    }
    if (size)
        *size = img.size();
    if (requestedSize.width() > 0 && requestedSize.height() > 0)
        img = img.scaled(requestedSize, Qt::KeepAspectRatio, Qt::SmoothTransformation);
    return img;
}
