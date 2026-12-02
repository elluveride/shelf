#pragma once
#include <QAbstractListModel>
#include <QDateTime>
#include <QQmlEngine>
#include <QTimer>
#include <QUrl>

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
    bool banner = true;   // currently shown as a banner
    QDateTime time;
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
    Q_PROPERTY(bool serverActive READ serverActive CONSTANT)

public:
    enum Role { IdRole = Qt::UserRole + 1, AppNameRole, AppIconRole, SummaryRole, BodyRole, ActionsRole, ImageRole,
                UrgencyRole, BannerRole, TimeRole };
    explicit NotificationsModel(QObject *parent = nullptr);
    static NotificationsModel *create(QQmlEngine *, QJSEngine *);

    int rowCount(const QModelIndex &parent = {}) const override;
    QVariant data(const QModelIndex &index, int role) const override;
    QHash<int, QByteArray> roleNames() const override;

    int bannerCount() const;
    bool doNotDisturb() const { return m_dnd; }
    void setDoNotDisturb(bool on);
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
    Q_INVOKABLE QString relativeTime(const QDateTime &t) const;

    static constexpr int kDefaultTimeoutMs = 5000;  // IDEA.md 5.6

Q_SIGNALS:
    void countChanged();
    void bannersChanged();
    void doNotDisturbChanged();
    void notificationClosed(uint id, uint reason);
    void actionInvoked(uint id, const QString &actionKey);
    // A banner wants a sound: a Shelf sound id ("notification") or an absolute file from the sound-file hint
    void soundRequested(const QString &idOrFile);

private:
    int indexOf(uint id) const;
    void arm(uint id, int ms);
    QUrl imageFromHints(uint id, const QVariantMap &hints) const;

    QList<Notification> m_items;  // newest first
    QHash<uint, QTimer *> m_timers;
    uint m_nextId = 1;
    bool m_dnd = false;
    bool m_serverActive = false;
};
