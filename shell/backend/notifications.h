#pragma once
#include <QAbstractListModel>
#include <QDateTime>
#include <QQmlEngine>
#include <QSet>
#include <QTimer>
#include <QUrl>
#include <QVariantMap>

#include <functional>

struct Notification {
    uint id = 0;
    QString appName;
    QString appIcon;      // icon name, file path or file:// URL
    QString summary;
    QString body;
    QStringList actions;  // flat [key, label, key, label, ...] as on the wire
    QUrl image;           // hints image-path / image-data (written to a cache PNG)
    int urgency = 1;      // 0 low, 1 normal, 2 critical
    int timeoutMs = -1;   // -1 server default, 0 never
    bool resident = false;
    QString jarvis;       // hint x-shelf-jarvis: what a click opens in Jarvis, "event:<key>" or "app"
    QString phone;        // hints x-shelf-phone(-name): mirrored from this phone (docs/phone.md), "" = not
    QString phoneOpen;    // hint x-shelf-phone-open: what a click opens, "messages", "phone", "downloads" or "page:<https address>"
    QString replyPlaceholder;   // the inline-reply field's hint ("Message")
    bool banner = true;   // currently shown as a banner
    bool keepInCenter = true;   // Settings > Notifications > app: "Show in Notification Center"
    bool preview = true;        // per-app "Show previews" (body shown)
    bool persistent = false;    // per-app alert style "Alerts": the banner stays until dismissed
    QDateTime time;
    QString groupKey;     // the app: desktop-entry hint, else the app name (Notification Center stacks)
};

// org.freedesktop.Notifications server (spec 1.2) plus the model the banners and Notification Center bind to.
// IDEA.md 5.6 names libnotificationmanager; it only ships inside plasma-workspace (all of Plasma), so Shelf
// implements the (small) spec itself. Exported via NotificationsAdaptor on /org/freedesktop/Notifications.
class NotificationsModel : public QAbstractListModel
{
    Q_OBJECT
    QML_ELEMENT
    QML_SINGLETON
    Q_PROPERTY(int count READ rowCount NOTIFY countChanged)
    Q_PROPERTY(int bannerCount READ bannerCount NOTIFY bannersChanged)
    Q_PROPERTY(bool doNotDisturb READ doNotDisturb WRITE setDoNotDisturb NOTIFY doNotDisturbChanged)
    // apps (desktop entry or name) whose banners still show while doNotDisturb is on: the active Focus's allowed apps
    Q_PROPERTY(QStringList focusAllowed READ focusAllowed WRITE setFocusAllowed NOTIFY focusAllowedChanged)
    Q_PROPERTY(bool clock24h MEMBER m_clock24h NOTIFY groupsChanged)   // times as 17:48 (Settings > Date & Time)
    Q_PROPERTY(bool serverActive READ serverActive CONSTANT)
    // Notification Center stacks (macOS): [{key, appName, appIcon, count, expanded, items: [{notificationId, appName,
    // appIcon, summary, body, actions, image, time, banner, preview}]}], groups by their newest notification, items
    // newest first. A group of 2+ shows collapsed as a stack until expanded.
    Q_PROPERTY(QVariantList groups READ groups NOTIFY groupsChanged)

public:
    enum Role { IdRole = Qt::UserRole + 1, AppNameRole, AppIconRole, SummaryRole, BodyRole, ActionsRole, ImageRole,
                UrgencyRole, BannerRole, TimeRole, PreviewRole, GroupKeyRole, ReplyPlaceholderRole, PhoneRole };
    explicit NotificationsModel(QObject *parent);
    // tests: exportOnBus=false never touches the session bus
    NotificationsModel(bool exportOnBus, QObject *parent);

    // Per-app policy (Settings > Notifications): called once per notification with the app's key (desktop-entry hint
    // or app name), display name and icon; answers {allow, style: banners|alerts|none, sound, center, previews}.
    // The shell wires it to ShellSettings (which also records the app). Unset = everything allowed.
    using Policy = std::function<QVariantMap(const QString &key, const QString &name, const QString &icon)>;
    void setPolicy(Policy policy) { m_policy = std::move(policy); }
    static NotificationsModel *create(QQmlEngine *, QJSEngine *);

    int rowCount(const QModelIndex &parent = {}) const override;
    QVariant data(const QModelIndex &index, int role) const override;
    QHash<int, QByteArray> roleNames() const override;

    int bannerCount() const;
    bool doNotDisturb() const { return m_dnd; }
    void setDoNotDisturb(bool on);
    QStringList focusAllowed() const { return m_focusAllowed; }
    void setFocusAllowed(const QStringList &apps);
    // the display is shared or mirrored, and Settings says no banners then: all go straight to Notification Center
    void setBannersHidden(bool hidden);
    static bool focusLetsThrough(const QStringList &allowed, const QString &desktopEntry, const QString &appName);
    bool serverActive() const { return m_serverActive; }

    // Spec operations (called by the adaptor; also usable from tests).
    uint notify(const QString &appName, uint replacesId, const QString &appIcon, const QString &summary, const QString &body,
                const QStringList &actions, const QVariantMap &hints, int expireTimeout);
    void close(uint id, uint reason);  // reason: 1 expired, 2 dismissed, 3 closed by call

    Q_INVOKABLE void dismiss(uint id) { close(id, 2); }
    Q_INVOKABLE void invoke(uint id, const QString &action);
    Q_INVOKABLE void hideBanner(uint id);           // banner times out, entry stays for Notification Center
    Q_INVOKABLE void pauseTimeout(uint id, bool paused);  // hover keeps the banner
    Q_INVOKABLE void clearAll();
    // invoke() without the close: true when the notification should go now (not resident). Notification Center
    // runs the action at once and dismisses the card after its slide-out.
    Q_INVOKABLE bool trigger(uint id, const QString &action);
    // the text typed into the card after its "inline-reply" action; returns like trigger()
    Q_INVOKABLE bool reply(uint id, const QString &text);
    QVariantList groups() const;
    Q_INVOKABLE void clearGroup(const QString &key);
    Q_INVOKABLE void setGroupExpanded(const QString &key, bool expanded);
    Q_INVOKABLE void collapseAll();   // Notification Center closed
    Q_INVOKABLE QString relativeTime(const QDateTime &t) const;
    void clockJumped(qint64 ms);   // the wall clock was set: what arrived a minute ago still did

    static constexpr int kDefaultTimeoutMs = 5000;  // IDEA.md 5.6

Q_SIGNALS:
    void countChanged();
    void bannersChanged();
    void doNotDisturbChanged();
    void focusAllowedChanged();
    void groupsChanged();
    void notificationClosed(uint id, uint reason);
    void arrived(uint id, bool quiet);   // a new or updated notification; quiet = no banner (Do Not Disturb, "None")
    void actionInvoked(uint id, const QString &actionKey);
    void replied(uint id, const QString &text);
    // A click on one of Jarvis' alerts. The shell opens it itself: the daemon that sent it may have been restarted since
    void jarvisWanted(const QString &what);
    void phoneWanted(const QString &what);   // the same for the phone's (Notification::phoneOpen)
    // A banner wants a sound: a Shelf sound id ("notification") or an absolute file from the sound-file hint
    void soundRequested(const QString &idOrFile);

private:
    int indexOf(uint id) const;
    void act(const Notification &n, const QString &action);
    void arm(uint id, int ms);
    QUrl imageFromHints(uint id, const QVariantMap &hints) const;
    QVariantMap itemMap(const Notification &n) const;

    QList<Notification> m_items;  // newest first
    QHash<uint, QTimer *> m_timers;
    QSet<QString> m_expanded;   // expanded group keys
    QHash<QString, qint64> m_toggledAt;   // last expand/collapse per group key (ms since epoch)
    uint m_nextId = 1;
    bool m_dnd = false;
    bool m_bannersHidden = false;
    bool m_clock24h = false;
    QStringList m_focusAllowed;
    bool m_serverActive = false;
    Policy m_policy;
};
