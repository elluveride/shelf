#pragma once
#include <QColor>
#include <QQuickItem>
#include <QTimeZone>

class QBackingStore;
class HandsWindow;

// A clock's hands on a small surface of their own (a subsurface of the desktop), painted once a second without the scene
// graph. A tick in the scene wakes the GUI, render, driver and Wayland threads about 25 times and re-commits the whole
// desktop with its wallpaper; here it is one timer and one small shared-memory buffer.
// The next tick waits for the compositor to have shown the last one, so nothing runs while the desktop is covered, the
// display is off or another Space is in front; it catches up with the first frame that is shown again.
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

protected:
    void itemChange(ItemChange change, const ItemChangeData &data) override;
    void geometryChange(const QRectF &now, const QRectF &old) override;

private:
    friend class HandsWindow;
    void update_();
    void setShown(bool shown);
    bool m_live = false, m_shown = false;
    QString m_zone;
    QTimeZone m_tz{QTimeZone::LocalTime};
    QColor m_ink = Qt::black, m_second = Qt::red;
    qreal m_hourWidth = 3.5, m_minuteWidth = 2.5, m_capSize = 5;
    HandsWindow *m_window = nullptr;
};
