#pragma once
#include <QColor>
#include <QQuickItem>
#include <QTimeZone>
#include <QTimer>

class QBackingStore;
class QScreen;
class HandsWindow;

// A clock's hands on a small surface of their own (a subsurface of the desktop), painted once a second without the scene
// graph. A tick in the scene wakes the GUI, render, driver and Wayland threads about 25 times and re-commits the whole
// desktop with its wallpaper; here it is one timer and one small shared-memory buffer.
// shelf-glass says when a window covers the clock, the display is off or the session is locked (AreaSeen, areawatch.h):
// nothing runs until it can be seen again. Without the effect it just keeps ticking. Every fifth tick also waits for the
// compositor's frame callback, for a surface that isn't shown at all.
//   ClockHands { id: hands; anchors.fill: face; live: ...; inkColor: ...; ... }
//   Item { visible: !hands.shown; /* the same hands in QML: while something moves or fades, and off Wayland */ }
class ClockHands : public QQuickItem
{
    Q_OBJECT
    QML_ELEMENT
    Q_PROPERTY(bool live MEMBER m_live NOTIFY changed)            // wanted (the dial is at rest, on the desktop)
    Q_PROPERTY(bool shown READ shown NOTIFY shownChanged)         // on screen: the QML hands can go
    Q_PROPERTY(QString zone MEMBER m_zone NOTIFY changed)         // IANA time zone, "" = local time
    Q_PROPERTY(QColor inkColor MEMBER m_ink NOTIFY changed)
    Q_PROPERTY(QColor secondColor MEMBER m_second NOTIFY changed)
    Q_PROPERTY(qreal hourWidth MEMBER m_hourWidth NOTIFY changed)
    Q_PROPERTY(qreal minuteWidth MEMBER m_minuteWidth NOTIFY changed)
    Q_PROPERTY(qreal capSize MEMBER m_capSize NOTIFY changed)

public:
    explicit ClockHands(QQuickItem *parent = nullptr);
    ~ClockHands() override;
    bool shown() const { return m_shown; }
    void paint(QPainter *p, qreal size) const;

    // hand angles in degrees from 12 o'clock: hour, minute, second
    struct Angles { qreal hour, minute, second; };
    static Angles anglesAt(const QTime &t);

Q_SIGNALS:
    void changed();
    void shownChanged();

private Q_SLOTS:
    void onAreaSeen(const QString &id, bool seen);

protected:
    void itemChange(ItemChange change, const ItemChangeData &data) override;
    void geometryChange(const QRectF &now, const QRectF &old) override;

private:
    friend class HandsWindow;
    void update_();
    void followScreen(QScreen *s);
    void setShown(bool shown);
    void watchArea(const QRectF &area);   // scene coordinates of the desktop surface; empty = no longer
    void watchGlobal(const QRectF &area);
    void setSeen(bool seen);
    bool m_live = false, m_shown = false;
    QString m_zone;
    QTimeZone m_tz{QTimeZone::LocalTime};
    QColor m_ink = Qt::black, m_second = Qt::red;
    qreal m_hourWidth = 3.5, m_minuteWidth = 2.5, m_capSize = 5;
    HandsWindow *m_window = nullptr;
    QRectF m_area;          // what shelf-glass watches, global
    bool m_seen = true, m_listening = false;
    QMetaObject::Connection m_screen, m_moved;
    QTimer m_again;         // while out of sight: ask again now and then, KWin or the effect may have restarted
};
