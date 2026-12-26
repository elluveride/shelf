#pragma once
#include <QQuickItem>
#include <QTimer>

class QScreen;

// Can anybody see this part of the desktop? shelf-glass says when windows cover it, the display is off or the session is
// locked (AreaSeen, kwin/effects/glass/areawatch.h); a client can't tell. For widgets that would redraw the whole desktop
// for nobody. Without the effect, and on any other surface, `seen` is simply whether the item's window is shown.
//   SeenArea { id: spot; anchors.fill: parent; onDesktop: true }
class SeenArea : public QQuickItem
{
    Q_OBJECT
    QML_ELEMENT
    Q_PROPERTY(bool seen READ seen NOTIFY seenChanged)
    Q_PROPERTY(bool onDesktop MEMBER m_onDesktop NOTIFY changed)   // the surface fills its display and windows lie over it

public:
    explicit SeenArea(QQuickItem *parent = nullptr);
    ~SeenArea() override;
    bool seen() const { return m_seen; }

Q_SIGNALS:
    void seenChanged();
    void changed();

protected:
    void itemChange(ItemChange change, const ItemChangeData &data) override;
    void geometryChange(const QRectF &now, const QRectF &old) override;

private Q_SLOTS:
    void onAreaSeen(const QString &id, bool seen);

private:
    QString id() const { return QStringLiteral("seen-%1").arg(quintptr(this), 0, 16); }
    void later();
    void followScreen(QScreen *s);
    void update_();
    void ask(const QRectF &area);   // global coordinates; empty: no longer
    void setSeen(bool uncovered);
    QRectF m_area;
    QTimer m_again;   // the effect may have been loaded anew and know nothing of us
    QMetaObject::Connection m_shown, m_screen, m_moved;
    bool m_onDesktop = false, m_listening = false, m_uncovered = true, m_seen = false, m_pending = false, m_askAgain = false;
};
