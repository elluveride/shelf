#include "tilemenu.h"
#include "glass.h"

#include "core/output.h"
#include "input.h"
#include "virtualdesktops.h"
#include "pointer_input.h"
#include "window.h"
#include "workspace.h"

#include <QJsonArray>
#include <QJsonDocument>
#include <QJsonObject>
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

bool TileMenu::listed(const Window *w)
{
    return tileable(w) && !w->skipSwitcher() && (w->isShown() || w->isMinimized() || !w->isOnCurrentDesktop());
}

QString TileMenu::list()
{
    QJsonArray out;
    const auto &order = workspace()->stackingOrder();
    for (auto it = order.crbegin(); it != order.crend() && out.size() < 50; ++it) {
        const Window *w = *it;
        if (!listed(w) && !(w->isFullScreen() && w->isNormalWindow() && !w->skipSwitcher()))
            continue;
        QStringList spaces;
        for (const VirtualDesktop *d : w->desktops())
            spaces << d->name();
        out.append(QJsonObject{{QStringLiteral("id"), w->internalId().toString(QUuid::WithoutBraces)},
                               {QStringLiteral("app"), w->desktopFileName().isEmpty() ? w->resourceClass() : w->desktopFileName()},
                               {QStringLiteral("title"), w->caption().left(80)},
                               {QStringLiteral("active"), w == workspace()->activeWindow()},
                               {QStringLiteral("minimized"), w->isMinimized()},
                               {QStringLiteral("fullScreen"), w->isFullScreen()},
                               {QStringLiteral("display"), w->output() ? w->output()->name() : QString()},
                               {QStringLiteral("space"), spaces.join(QStringLiteral(", "))},
                               {QStringLiteral("here"), w->isOnCurrentDesktop()}});
    }
    return QString::fromUtf8(QJsonDocument(out).toJson(QJsonDocument::Compact));
}

static QJsonObject stateOf(const Window *w)
{
    const RectF g = w->maximizeMode() == MaximizeRestore && !w->isFullScreen() ? w->frameGeometry() : w->geometryRestore();
    return {{QStringLiteral("id"), w->internalId().toString(QUuid::WithoutBraces)}, {QStringLiteral("x"), g.x()}, {QStringLiteral("y"), g.y()},
            {QStringLiteral("w"), g.width()}, {QStringLiteral("h"), g.height()}, {QStringLiteral("max"), int(w->maximizeMode())},
            {QStringLiteral("tile"), int(w->quickTileMode())}, {QStringLiteral("min"), w->isMinimized()}, {QStringLiteral("full"), w->isFullScreen()}};
}

QString TileMenu::arrange(const QString &uuid, const QString &action)
{
    Window *w = workspace()->findWindow(QUuid(uuid));
    if (!w || w->isDeleted() || w->skipSwitcher() || !(tileable(w) || w->isFullScreen()))
        return {};
    QList<Window *> touched{w};
    if (action == u"left-right" || action == u"left-quarters" || action == u"quarters")
        touched += neighbours(w).mid(0, action == u"left-right" ? 1 : action == u"quarters" ? 3 : 2);
    QJsonArray before;
    for (const Window *t : std::as_const(touched))
        before.append(stateOf(t));
    if (action == u"front") {
        workspace()->activateWindow(w);   // brings its Space and unminimizes
    } else if (action == u"minimize") {
        if (!w->isMinimizable())
            return {};
        w->setMinimized(true);
    } else if (action == u"restore") {
        w->setMinimized(false);
        if (w->isFullScreen())
            w->setFullScreen(false);
        w->setQuickTileMode(QuickTileMode(QuickTileFlag::None), w->frameGeometry().center());
        w->maximize(MaximizeRestore);
        workspace()->activateWindow(w);
    } else if (action == u"center") {
        if (w->isFullScreen() || !w->output())
            return {};
        w->setMinimized(false);
        w->setQuickTileMode(QuickTileMode(QuickTileFlag::None), w->frameGeometry().center());
        w->maximize(MaximizeRestore);
        const RectF area = workspace()->clientArea(PlacementArea, w);
        const RectF g = w->moveResizeGeometry();
        w->move(QPointF(std::round(area.x() + (area.width() - g.width()) / 2), std::round(area.y() + (area.height() - g.height()) / 2)));
        workspace()->activateWindow(w);
    } else {
        w->setMinimized(false);
        if (!apply(uuid, action))
            return {};
    }
    return QString::fromUtf8(QJsonDocument(before).toJson(QJsonDocument::Compact));
}

bool TileMenu::putBack(const QString &before)
{
    const QJsonArray windows = QJsonDocument::fromJson(before.toUtf8()).array();
    bool any = false;
    for (const QJsonValue &v : windows) {
        const QJsonObject o = v.toObject();
        Window *w = workspace()->findWindow(QUuid(o.value(u"id").toString()));
        if (!w || w->isDeleted() || w->skipSwitcher())
            continue;
        any = true;
        const RectF g(o.value(u"x").toDouble(), o.value(u"y").toDouble(), o.value(u"w").toDouble(), o.value(u"h").toDouble());
        const bool full = o.value(u"full").toBool();
        if (w->isFullScreen() && !full)
            w->setFullScreen(false);
        w->setQuickTileMode(QuickTileMode(QuickTileFlag::None), w->frameGeometry().center());
        if (w->maximizeMode() != MaximizeRestore)
            w->maximize(MaximizeRestore);
        if (g.width() > 0 && g.height() > 0)
            w->moveResize(g);
        if (const int max = o.value(u"max").toInt(); max & MaximizeFull)
            w->maximize(MaximizeMode(max & MaximizeFull));
        else if (const int tile = o.value(u"tile").toInt())
            w->setQuickTileMode(QuickTileMode(QFlag(tile)), g.center());
        if (full && w->isFullScreenable())
            w->setFullScreen(true);
        w->setMinimized(o.value(u"min").toBool());
    }
    return any;
}

bool TileMenu::close(const QString &uuid)
{
    Window *w = workspace()->findWindow(QUuid(uuid));
    if (!w || w->isDeleted() || w->skipSwitcher() || !w->isCloseable())
        return false;
    w->closeWindow();   // the app may still ask about unsaved work
    return true;
}
}
