#include "tilemenu.h"
#include "glass.h"

#include "core/output.h"
#include "input.h"
#include "pointer_input.h"
#include "window.h"
#include "workspace.h"

#include <QUuid>

#include <algorithm>

namespace KWin
{

TileMenu::TileMenu(GlassDBus *dbus, QObject *parent)
    : QObject(parent)
    , m_dbus(dbus)
{
}

bool TileMenu::tileable(const Window *w)
{
    return w && !w->isDeleted() && w->isClient() && (w->isNormalWindow() || w->isDialog()) && !w->isPopupWindow()
        && !w->isSpecialWindow() && !w->inherits("KWin::LayerShellV1Window") && w->isMovable() && w->isResizable();
}

QList<Window *> TileMenu::neighbours(const Window *w)
{
    QList<Window *> out;
    const auto &order = workspace()->stackingOrder();
    for (auto it = order.crbegin(); it != order.crend(); ++it) {
        Window *o = *it;
        if (o != w && tileable(o) && !o->isDialog() && !o->isFullScreen() && o->isShown() && o->isOnCurrentDesktop()
            && o->output() == w->output() && !o->skipSwitcher())
            out << o;
    }
    return out;
}

void TileMenu::request(double x, double y)
{
    Window *w = input()->findToplevel(input()->pointer()->pos());
    // full screen: the window has no tile to go to; the button (if it is shown at all) only leaves full screen
    if (!w || w->isFullScreen() || !w->output() || !(tileable(w) || w->isFullScreenable()))
        return;
    const auto screen = w->output()->geometryF();
    const QPointF p = QPointF(w->frameGeometry().topLeft()) + QPointF(x, y) - QPointF(screen.topLeft());
    QStringList others;
    for (const LogicalOutput *o : workspace()->outputs())
        if (o != w->output() && w->isMovableAcrossScreens())
            others << o->name();
    Q_EMIT m_dbus->TileMenuRequested(w->internalId().toString(), w->output()->name(), p.x(), p.y(), tileable(w),
                                     w->isFullScreenable(), int(neighbours(w).size()), others);
}

bool TileMenu::apply(const QString &uuid, const QString &action)
{
    Window *w = workspace()->findWindow(QUuid(uuid));
    if (!w || w->isDeleted())
        return false;
    if (action == u"fullscreen") {   // the Mission Control effect gives it a Space of its own
        workspace()->activateWindow(w);
        if (w->isFullScreenable())
            w->setFullScreen(!w->isFullScreen());
        return true;
    }
    if (!tileable(w) || w->isFullScreen())
        return false;
    if (action.startsWith(u"screen:")) {
        for (LogicalOutput *o : workspace()->outputs())
            if (o->name() == action.mid(7)) {
                w->sendToOutput(o);
                workspace()->activateWindow(w);
                return true;
            }
        return false;
    }
    if (action == u"fill") {
        w->maximize(MaximizeFull);
        workspace()->activateWindow(w);
        return true;
    }
    const QuickTileMode L = QuickTileFlag::Left, R = QuickTileFlag::Right, T = QuickTileFlag::Top, B = QuickTileFlag::Bottom;
    QList<QuickTileMode> slots_;   // this window first, then the others in the order they were last used
    if (action == u"left") slots_ = {L};
    else if (action == u"right") slots_ = {R};
    else if (action == u"top") slots_ = {T};
    else if (action == u"bottom") slots_ = {B};
    else if (action == u"left-right") slots_ = {L, R};
    else if (action == u"left-quarters") slots_ = {L, R | T, R | B};
    else if (action == u"quarters") slots_ = {L | T, R | T, L | B, R | B};
    else return false;
    const QPointF centre = w->output()->geometryF().center();
    const QList<Window *> others = neighbours(w);
    const auto tile = [&centre](Window *t, QuickTileMode mode) {
        if (t->maximizeMode() != MaximizeRestore)
            t->maximize(MaximizeRestore);
        t->setQuickTileMode(mode, centre);
    };
    for (qsizetype i = std::min(slots_.size() - 1, others.size()); i >= 1; --i) {
        workspace()->raiseWindow(others[i - 1]);
        tile(others[i - 1], slots_[i]);
    }
    tile(w, slots_[0]);
    workspace()->activateWindow(w);
    return true;
}
}
