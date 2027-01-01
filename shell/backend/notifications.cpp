#include "notifications.h"
#include "dbusarg.h"
#include <algorithm>
#include <QFileInfo>

#include <QDBusArgument>
#include <QDBusConnection>
#include <QDBusConnectionInterface>
#include <QDBusAbstractAdaptor>
#include <QDBusMetaType>
#include <QDir>
#include <QImage>
#include <QRegularExpression>
#include <QStandardPaths>

// ---------------------------------------------------------------- D-Bus adaptor (spec wire format)
class NotificationsAdaptor : public QDBusAbstractAdaptor
{
    Q_OBJECT
    Q_CLASSINFO("D-Bus Interface", "org.freedesktop.Notifications")
public:
    explicit NotificationsAdaptor(NotificationsModel *m)
        : QDBusAbstractAdaptor(m), m_model(m)
    {
        connect(m, &NotificationsModel::notificationClosed, this, &NotificationsAdaptor::NotificationClosed);
        connect(m, &NotificationsModel::actionInvoked, this, &NotificationsAdaptor::ActionInvoked);
        connect(m, &NotificationsModel::replied, this, &NotificationsAdaptor::NotificationReplied);
    }

public Q_SLOTS:
    QStringList GetCapabilities()
    {
        return {QStringLiteral("body"), QStringLiteral("body-markup"), QStringLiteral("actions"), QStringLiteral("icon-static"),
                QStringLiteral("persistence"), QStringLiteral("body-hyperlinks"), QStringLiteral("inline-reply")};
    }
    uint Notify(const QString &app_name, uint replaces_id, const QString &app_icon, const QString &summary,
                const QString &body, const QStringList &actions, const QVariantMap &hints, int expire_timeout)
    {
        return m_model->notify(app_name, replaces_id, app_icon, summary, body, actions, hints, expire_timeout);
    }
    void CloseNotification(uint id) { m_model->close(id, 3); }
    QString GetServerInformation(QString &vendor, QString &version, QString &spec_version)
    {
        vendor = QStringLiteral("Shelf");
        version = QStringLiteral("0.2");
        spec_version = QStringLiteral("1.2");
        return QStringLiteral("shelf-shell");
    }

Q_SIGNALS:
    void NotificationClosed(uint id, uint reason);
    void ActionInvoked(uint id, const QString &action_key);
    void NotificationReplied(uint id, const QString &text);   // KDE's inline-reply extension

private:
    NotificationsModel *m_model;
};

// ---------------------------------------------------------------- model
NotificationsModel::NotificationsModel(QObject *parent)
    : NotificationsModel(true, parent)
{
}

NotificationsModel::NotificationsModel(bool exportOnBus, QObject *parent)
    : QAbstractListModel(parent)
{
    if (!exportOnBus)
        return;
    auto bus = QDBusConnection::sessionBus();
    if (!bus.isConnected() || !bus.interface())
        return;
    new NotificationsAdaptor(this);
    // Don't steal the name from a running Plasma/mako/dunst session (the shell may run nested for development).
    const auto reply = bus.interface()->registerService(QStringLiteral("org.freedesktop.Notifications"),
                                                         QDBusConnectionInterface::DontQueueService,
                                                         QDBusConnectionInterface::DontAllowReplacement);
    m_serverActive = reply.isValid() && reply.value() == QDBusConnectionInterface::ServiceRegistered;
    if (m_serverActive)
        bus.registerObject(QStringLiteral("/org/freedesktop/Notifications"), this);
    else
        qWarning("org.freedesktop.Notifications is owned by another server; Shelf banners disabled");
}

NotificationsModel *NotificationsModel::create(QQmlEngine *, QJSEngine *)
{
    static NotificationsModel *instance = new NotificationsModel(nullptr);
    QJSEngine::setObjectOwnership(instance, QJSEngine::CppOwnership);
    return instance;
}

int NotificationsModel::indexOf(uint id) const
{
    for (int i = 0; i < m_items.size(); ++i)
        if (m_items[i].id == id)
            return i;
    return -1;
}

int NotificationsModel::bannerCount() const
{
    return int(std::count_if(m_items.cbegin(), m_items.cend(), [](const Notification &n) { return n.banner; }));
}

void NotificationsModel::setDoNotDisturb(bool on)
{
    if (m_dnd == on)
        return;
    m_dnd = on;
    Q_EMIT doNotDisturbChanged();
}

void NotificationsModel::setBannersHidden(bool hidden)
{
    if (m_bannersHidden == hidden)
        return;
    m_bannersHidden = hidden;
    if (!hidden)
        return;
    QList<uint> shown;
    for (const Notification &n : std::as_const(m_items))
        if (n.banner)
            shown << n.id;
    for (uint id : std::as_const(shown))
        hideBanner(id);
}

void NotificationsModel::setFocusAllowed(const QStringList &apps)
{
    if (m_focusAllowed == apps)
        return;
    m_focusAllowed = apps;
    Q_EMIT focusAllowedChanged();
}

bool NotificationsModel::focusLetsThrough(const QStringList &allowed, const QString &desktopEntry, const QString &appName)
{
    // Settings stores ids like ShellSettings::notificationAppKey does: no ".desktop", spaces and slashes as '_'
    const auto fold = [](QString s) {
        s = s.trimmed().toLower();
        if (s.endsWith(QStringLiteral(".desktop")))
            s.chop(8);
        for (QChar &c : s)
            if (c.isSpace() || c == u'/' || c == u'\\')
                c = u'_';
        return s;
    };
    const QString entry = fold(desktopEntry), name = fold(appName);
    return std::any_of(allowed.cbegin(), allowed.cend(), [&](const QString &a) {
        const QString k = fold(a);
        return !k.isEmpty() && (k == entry || k == name);
    });
}

QUrl NotificationsModel::imageFromHints(uint id, const QVariantMap &hints) const
{
    for (const char *key : {"image-path", "image_path"}) {
        const QString p = hints.value(QString::fromLatin1(key)).toString();
        if (!p.isEmpty() && !p.contains(u'/'))
            break;   // the name of an icon (notify-send -i), not a picture: it took a picture's room in the card and stayed empty
        if (!p.isEmpty())
            return p.startsWith(u'/') ? QUrl::fromLocalFile(p) : QUrl(p);
    }
    // image-data: (iiibiiay) width, height, rowstride, has_alpha, bits_per_sample, channels, data
    for (const char *key : {"image-data", "image_data", "icon_data"}) {
        const QVariant v = hints.value(QString::fromLatin1(key));
        if (!dbusHolds(v, QLatin1StringView("(iiibiiay)")))
            continue;
        const QDBusArgument arg = v.value<QDBusArgument>();
        int w = 0, h = 0, stride = 0, bps = 0, channels = 0;
        bool alpha = false;
        QByteArray bytes;
        arg.beginStructure();
        arg >> w >> h >> stride >> alpha >> bps >> channels >> bytes;
        arg.endStructure();
        if (w <= 0 || h <= 0 || w > 8192 || h > 8192 || bps != 8 || channels != (alpha ? 4 : 3) || stride < w * channels
            || bytes.size() < qsizetype(stride) * (h - 1) + w * channels)
            continue;
        QImage img(reinterpret_cast<const uchar *>(bytes.constData()), w, h, stride,
                   alpha ? QImage::Format_RGBA8888 : QImage::Format_RGB888);
        const QString dir = QStandardPaths::writableLocation(QStandardPaths::CacheLocation) + QStringLiteral("/notifications");
        QDir().mkpath(dir);
        const QString file = dir + QStringLiteral("/%1.png").arg(id);
        if (img.copy().save(file))
            return QUrl::fromLocalFile(file);
    }
    return {};
}

uint NotificationsModel::notify(const QString &appName, uint replacesId, const QString &appIcon, const QString &summary,
                                const QString &body, const QStringList &actions, const QVariantMap &hints, int expireTimeout)
{
    Notification n;
    n.id = replacesId && indexOf(replacesId) >= 0 ? replacesId : m_nextId++;
    n.appName = appName.isEmpty() ? QStringLiteral("Notification") : appName;
    n.appIcon = appIcon.isEmpty() ? hints.value(QStringLiteral("desktop-entry")).toString() : appIcon;
    n.summary = summary;
    n.body = body;
    n.actions = actions;
    n.urgency = hints.value(QStringLiteral("urgency"), 1).toInt();
    n.resident = hints.value(QStringLiteral("resident")).toBool();
    n.replyPlaceholder = hints.value(QStringLiteral("x-kde-reply-placeholder-text")).toString();
    // Any app can send it, so it says no more than which page to show
    static const QRegularExpression page(QStringLiteral("\\A(app|event:[0-9]{1,18}(@[0-9-]{1,20})?)\\z"));
    if (const QString what = hints.value(QStringLiteral("x-shelf-jarvis")).toString(); page.match(what).hasMatch())
        n.jarvis = what;
    static const QRegularExpression place(QStringLiteral("\\A(messages|phone|downloads|page:https?://[!-~]{1,2048})\\z"));
    if (const QString what = hints.value(QStringLiteral("x-shelf-phone-open")).toString(); place.match(what).hasMatch())
        n.phoneOpen = what;
    const QString phoneApp = hints.value(QStringLiteral("x-shelf-phone")).toString().left(255);
    if (!phoneApp.isEmpty())
        n.phone = hints.value(QStringLiteral("x-shelf-phone-name")).toString().left(64);
    if (!phoneApp.isEmpty() && n.phone.isEmpty())
        n.phone = QStringLiteral("Phone");
    n.timeoutMs = expireTimeout;
    n.image = imageFromHints(n.id, hints);
    n.time = QDateTime::currentDateTime();
    n.groupKey = hints.value(QStringLiteral("desktop-entry")).toString();
    if (n.groupKey.isEmpty())
        n.groupKey = n.appName;
    if (!phoneApp.isEmpty())
        n.groupKey += u':' + phoneApp;   // a stack for each of the phone's apps
    // A Focus (Do Not Disturb or a custom one): straight to Notification Center, except critical ones and its allowed apps
    // (the phone's apps count as one, "Phone": their names come from the phone and mustn't pass for an app of this computer)
    n.banner = !m_dnd || n.urgency == 2 || focusLetsThrough(m_focusAllowed, hints.value(QStringLiteral("desktop-entry")).toString(), phoneApp.isEmpty() ? appName : QString());
    if (hints.value(QStringLiteral("x-shelf-center-only")).toBool())   // old news: the phone just came back
        n.banner = false;
    if (m_bannersHidden)
        n.banner = false;
    // Settings > Notifications > <app>: off = dropped (the id is still returned, as the spec requires); "None" = no
    // banner; "Alerts" = the banner stays; sound / Notification Center / previews per app
    bool soundAllowed = true;
    if (m_policy) {
        const QString key = hints.value(QStringLiteral("desktop-entry")).toString().isEmpty()
            ? n.appName : hints.value(QStringLiteral("desktop-entry")).toString();
        // Settings keeps the app's name: which apps the phone has is written nowhere
        const QVariantMap p = phoneApp.isEmpty() ? m_policy(key, n.appName, n.appIcon) : m_policy(key, QStringLiteral("Phone"), QStringLiteral("phone"));
        const QString style = p.value(QStringLiteral("style"), QStringLiteral("banners")).toString();
        n.keepInCenter = p.value(QStringLiteral("center"), true).toBool();
        n.preview = p.value(QStringLiteral("previews"), true).toBool();
        n.persistent = style == u"alerts";
        soundAllowed = p.value(QStringLiteral("sound"), true).toBool();
        if (style == u"none")
            n.banner = false;
        if (!p.value(QStringLiteral("allow"), true).toBool() || (!n.banner && !n.keepInCenter)) {
            if (const int i = indexOf(n.id); i >= 0)
                close(n.id, 3);   // an update of an allowed one: the old entry goes too
            return n.id;
        }
    }

    if (const int i = indexOf(n.id); i >= 0) {
        m_items[i] = n;
        Q_EMIT dataChanged(index(i), index(i));
    } else {
        beginInsertRows({}, 0, 0);
        m_items.prepend(n);
        endInsertRows();
        Q_EMIT countChanged();
    }
    Q_EMIT bannersChanged();
    Q_EMIT groupsChanged();
    Q_EMIT arrived(n.id, !n.banner);
    // Sound: macOS plays the alert sound with a banner; Shelf does too unless the app asks for silence, it's an
    // in-place update of the same notification, or Do Not Disturb hid the banner. sound-file is honoured.
    const bool replaced = replacesId && n.id == replacesId;
    if (n.banner && soundAllowed && !replaced && !hints.value(QStringLiteral("suppress-sound")).toBool() && n.urgency != 0) {
        const QString file = hints.value(QStringLiteral("sound-file")).toString();
        Q_EMIT soundRequested(file.startsWith(u'/') && QFileInfo::exists(file) ? file : QStringLiteral("notification"));
    }
    // Critical and timeout 0 stay ("Alerts" style); everything else auto-dismisses after 5 s.
    if (n.banner && n.urgency != 2 && expireTimeout != 0 && !n.persistent)
        arm(n.id, expireTimeout > 0 ? expireTimeout : kDefaultTimeoutMs);
    return n.id;
}

void NotificationsModel::arm(uint id, int ms)
{
    QTimer *&t = m_timers[id];
    if (!t) {
        t = new QTimer(this);
        t->setSingleShot(true);
        connect(t, &QTimer::timeout, this, [this, id] {
            const int i = indexOf(id);
            // Spec: an app-set timeout means "expire"; the default timeout only retires the banner.
            if (i >= 0 && m_items[i].timeoutMs > 0)
                close(id, 1);
            else
                hideBanner(id);
        });
    }
    t->start(ms);
}

void NotificationsModel::pauseTimeout(uint id, bool paused)
{
    QTimer *t = m_timers.value(id);
    if (!t)
        return;
    if (paused)
        t->stop();
    else
        t->start(2000);  // short grace after the pointer leaves
}

void NotificationsModel::hideBanner(uint id)
{
    const int i = indexOf(id);
    if (i < 0 || !m_items[i].banner)
        return;
    if (!m_items[i].keepInCenter) {   // the app's notifications don't stay in Notification Center
        close(id, 1);
        return;
    }
    m_items[i].banner = false;
    Q_EMIT dataChanged(index(i), index(i), {BannerRole});
    Q_EMIT bannersChanged();
}

void NotificationsModel::close(uint id, uint reason)
{
    const int i = indexOf(id);
    if (i < 0)
        return;
    const QString removedKey = m_items[i].groupKey;
    beginRemoveRows({}, i, i);
    m_items.removeAt(i);
    endRemoveRows();
    if (QTimer *t = m_timers.take(id))
        t->deleteLater();
    // a group that empties forgets it was expanded (it comes back collapsed)
    const QString key = removedKey;
    if (std::none_of(m_items.cbegin(), m_items.cend(), [&key](const Notification &o) { return o.groupKey == key; }))
        m_expanded.remove(key);
    Q_EMIT countChanged();
    Q_EMIT groupsChanged();
    Q_EMIT bannersChanged();
    Q_EMIT notificationClosed(id, reason);
}

void NotificationsModel::act(const Notification &n, const QString &action)
{
    const QString what = action == u"default" ? n.jarvis : QString(), phone = action == u"default" ? n.phoneOpen : QString();   // `n` may be gone after the first signal
    Q_EMIT actionInvoked(n.id, action);
    if (!what.isEmpty())
        Q_EMIT jarvisWanted(what);
    if (!phone.isEmpty())
        Q_EMIT phoneWanted(phone);
}

void NotificationsModel::invoke(uint id, const QString &action)
{
    const int i = indexOf(id);
    if (i < 0)
        return;
    const bool resident = m_items[i].resident;
    act(m_items[i], action);
    if (!resident)
        close(id, 2);
}

bool NotificationsModel::reply(uint id, const QString &text)
{
    const int i = indexOf(id);
    if (i < 0 || text.trimmed().isEmpty())
        return false;
    const bool resident = m_items[i].resident;
    Q_EMIT replied(id, text);
    return !resident;
}

bool NotificationsModel::trigger(uint id, const QString &action)
{
    const int i = indexOf(id);
    if (i < 0)
        return false;
    const bool resident = m_items[i].resident;
    act(m_items[i], action);
    return !resident;
}

void NotificationsModel::clearAll()
{
    const QList<Notification> items = m_items;
    for (const Notification &n : items)
        close(n.id, 2);
}

QVariantMap NotificationsModel::itemMap(const Notification &n) const
{
    const QModelIndex ix = index(indexOf(n.id));
    return {{QStringLiteral("notificationId"), n.id}, {QStringLiteral("appName"), n.appName},
            {QStringLiteral("appIcon"), n.appIcon}, {QStringLiteral("summary"), n.summary},
            {QStringLiteral("body"), n.body}, {QStringLiteral("actions"), data(ix, ActionsRole)},
            {QStringLiteral("image"), n.image}, {QStringLiteral("time"), n.time}, {QStringLiteral("banner"), n.banner},
            {QStringLiteral("preview"), n.preview}, {QStringLiteral("replyPlaceholder"), n.replyPlaceholder}, {QStringLiteral("phone"), n.phone}};
}

QVariantList NotificationsModel::groups() const
{
    QStringList order;
    QHash<QString, QVariantList> items;
    QHash<QString, const Notification *> newest;
    for (const Notification &n : m_items) {   // newest first, so a group's first item is its newest
        if (!items.contains(n.groupKey)) {
            order << n.groupKey;
            newest.insert(n.groupKey, &n);
        }
        items[n.groupKey] << itemMap(n);
    }
    QVariantList out;
    for (const QString &key : std::as_const(order)) {
        const Notification *top = newest.value(key);
        const QVariantList list = items.value(key);
        out << QVariantMap{{QStringLiteral("key"), key}, {QStringLiteral("appName"), top->appName},
                           {QStringLiteral("appIcon"), top->appIcon}, {QStringLiteral("count"), list.size()},
                           {QStringLiteral("expanded"), list.size() > 1 && m_expanded.contains(key)},
                           // when the group was last expanded/collapsed (ms since epoch): the delegate rebuilt by
                           // that change animates from the old state only if it is this fresh
                           {QStringLiteral("toggledAt"), m_toggledAt.value(key, 0)},
                           {QStringLiteral("items"), list}};
    }
    return out;
}

void NotificationsModel::clearGroup(const QString &key)
{
    QList<uint> ids;
    for (const Notification &n : std::as_const(m_items))
        if (n.groupKey == key)
            ids << n.id;
    for (uint id : std::as_const(ids))
        close(id, 2);
    m_expanded.remove(key);
}

void NotificationsModel::setGroupExpanded(const QString &key, bool expanded)
{
    if (expanded == m_expanded.contains(key))
        return;
    if (expanded)
        m_expanded.insert(key);
    else
        m_expanded.remove(key);
    m_toggledAt.insert(key, QDateTime::currentMSecsSinceEpoch());
    Q_EMIT groupsChanged();
}

void NotificationsModel::collapseAll()
{
    if (m_expanded.isEmpty())
        return;
    m_expanded.clear();
    Q_EMIT groupsChanged();
}

void NotificationsModel::clockJumped(qint64 ms)
{
    if (m_items.isEmpty())
        return;
    for (Notification &n : m_items)
        n.time = n.time.addMSecs(ms);
    Q_EMIT dataChanged(index(0), index(int(m_items.size()) - 1));
    Q_EMIT groupsChanged();
}

QString NotificationsModel::relativeTime(const QDateTime &t) const
{
    const qint64 s = t.secsTo(QDateTime::currentDateTime());
    if (s < 60)
        return QStringLiteral("now");
    if (s < 3600)
        return QStringLiteral("%1m ago").arg(s / 60);
    if (t.date() == QDate::currentDate())
        return QLocale().toString(t.time(), m_clock24h ? QStringLiteral("HH:mm") : QStringLiteral("h:mm AP"));
    return QLocale().toString(t.date(), QStringLiteral("ddd"));
}

int NotificationsModel::rowCount(const QModelIndex &parent) const
{
    return parent.isValid() ? 0 : int(m_items.size());
}

QVariant NotificationsModel::data(const QModelIndex &index, int role) const
{
    if (!index.isValid() || index.row() >= m_items.size())
        return {};
    const Notification &n = m_items[index.row()];
    switch (role) {
    case IdRole: return n.id;
    case AppNameRole: return n.appName;
    case AppIconRole: return n.appIcon;
    case SummaryRole: return n.summary;
    case BodyRole: return n.body;
    case ActionsRole: {
        QVariantList out;  // [{key, label}] without the "default" action, which is the banner click
        for (qsizetype i = 0; i + 1 < n.actions.size(); i += 2)
            if (n.actions[i] != u"default")
                out << QVariantMap{{QStringLiteral("key"), n.actions[i]}, {QStringLiteral("label"), n.actions[i + 1]}};
        return out;
    }
    case ImageRole: return n.image;
    case UrgencyRole: return n.urgency;
    case BannerRole: return n.banner;
    case TimeRole: return n.time;
    case PreviewRole: return n.preview;
    case ReplyPlaceholderRole: return n.replyPlaceholder;
    case GroupKeyRole: return n.groupKey;
    case PhoneRole: return n.phone;
    }
    return {};
}

QHash<int, QByteArray> NotificationsModel::roleNames() const
{
    return {{IdRole, "notificationId"}, {AppNameRole, "appName"}, {AppIconRole, "appIcon"}, {SummaryRole, "summary"},
            {BodyRole, "body"}, {ActionsRole, "actions"}, {ImageRole, "image"}, {UrgencyRole, "urgency"},
            {BannerRole, "banner"}, {TimeRole, "time"}, {PreviewRole, "preview"}, {ReplyPlaceholderRole, "replyPlaceholder"},
            {GroupKeyRole, "groupKey"}, {PhoneRole, "phone"}};
}

#include "notifications.moc"
