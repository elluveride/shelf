// ShelfKit's scroll bars and scrolling (shelfkit/src/scrollcore.h) for a Qt Widgets scroll area: bars that lie over the content
// while it moves or have room of their own (Settings > Appearance), a wheel that glides and stops at the ends, a touchpad that
// coasts and stretches.
#pragma once
#include "scrollcore.h"

#include <QPointer>
#include <QScrollBar>
#include <QWidget>

class QAbstractScrollArea;
class QVariantAnimation;

namespace shelfui
{

// One bar, drawn and clicked. dark(): does it lie on something dark?
class ScrollStrip : public QWidget
{
    Q_OBJECT
public:
    ScrollStrip(ShelfScroll::Axis *axis, Qt::Orientation o, std::function<bool()> dark, QWidget *parent);
    void setTrackless(bool on) { m_trackless = on; }   // a track only under the pointer

protected:
    void paintEvent(QPaintEvent *) override;
    void resizeEvent(QResizeEvent *) override;
    void enterEvent(QEnterEvent *) override;
    void leaveEvent(QEvent *) override;
    void mousePressEvent(QMouseEvent *e) override;
    void mouseMoveEvent(QMouseEvent *e) override;
    void mouseReleaseEvent(QMouseEvent *e) override;

private:
    void look();
    double along(const QPointF &p) const;
    ShelfScroll::Axis *m_axis;
    Qt::Orientation m_o;
    QVariantAnimation *m_fade, *m_widen;
    std::function<bool()> m_dark;
    bool m_shown = false, m_wide = false, m_trackless = false;
};

// Where bars lie that are always there. Beside: they have room of their own. Over: on the content, without a track, for a view that
// leaves the room itself (Activity Monitor's table, whose header goes across the whole window as on macOS)
enum class ScrollPlace { Beside, Over };
// Call it before anything is connected to the area's scroll bars: they are replaced.
// Without `dark` it goes by the palette's text colour.
void installScroll(QAbstractScrollArea *area, std::function<bool()> dark = {}, ScrollPlace place = ScrollPlace::Beside);
// A scroll bar that belongs to somebody else's widget (Konsole's) and keeps its place: only the look and the clicks
void dressScrollBar(QScrollBar *bar, std::function<bool()> dark);

} // namespace shelfui
