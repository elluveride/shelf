#include "keyboardaccess.h"

#include <QAccessible>
#include <QDateTime>
#include <QGuiApplication>
#include <QKeyEvent>
#include <QPointingDevice>
#include <QQmlComponent>
#include <QQmlContext>
#include <QQmlEngine>
#include <QQuickItem>
#include <QQuickWindow>
#include <QRegularExpression>
#include <QSet>

#include <private/qquickaccessibleattached_p.h>
#include <private/qquickitem_p.h>

using namespace Qt::StringLiterals;

namespace
{
constexpr char kMark[] = "_shelfTabStop", kNamed[] = "_shelfNamed";

bool isText(const QObject *i) { return i->inherits("QQuickTextInput") || i->inherits("QQuickTextEdit"); }

bool takesClicks(QQuickItem *i)
{
    if (i->inherits("QQuickMouseArea"))
        return i->property("enabled").toBool() && i->property("acceptedButtons").toInt() & Qt::LeftButton;
    for (const QObject *c : i->children())
        if (c->inherits("QQuickTapHandler") && c->property("enabled").toBool() && c->property("acceptedButtons").toInt() & Qt::LeftButton)
            return true;
    return false;
}

QRectF inScene(const QQuickItem *i) { return i->mapRectToScene(QRectF(0, 0, i->width(), i->height())); }

// what of it isn't cut off by the clips around it
QRectF seenOf(const QQuickItem *i)
{
    QRectF r = inScene(i);
    for (const QQuickItem *p = i->parentItem(); p; p = p->parentItem())
        if (p->clip())
            r = r.intersected(inScene(p));
    return r;
}

struct Found {
    QQuickItem *item;
    QRectF rect;
    bool own, control;
};

// In painting order: what comes later lies on top
void walk(QQuickItem *i, const QRectF &window, bool skip, QList<Found> &out)
{
    if (!i->isVisible() || !i->isEnabled() || i->opacity() < 0.02)
        return;
    skip = skip || i->property("keyboardSkip").toBool();
    // a MouseArea or a handler makes its parent the control only if it is the item itself: the area is the item here
    const bool own = !i->property(kMark).toBool() && (i->activeFocusOnTab() || (isText(i) && !i->property("readOnly").toBool()));
    const bool clicks = own || takesClicks(i);
    if (clicks || i->inherits("QQuickMouseArea")) {
        const QRectF r = seenOf(i) & window;
        const bool drag = QByteArrayView(i->metaObject()->className()).startsWith("WindowDragArea");
        const bool all = r.width() > window.width() * 0.9 && r.height() > window.height() * 0.9 && !own;   // "a click anywhere else closes this"
        if (r.width() >= 4 && r.height() >= 4 && !drag)
            out.append({i, r, own, clicks && !skip && !all});
    }
    // the rows of a view that has the keyboard are the arrows' business
    if (i->inherits("QQuickItemView") && (i->activeFocusOnTab() || i->hasActiveFocus() || i->hasFocus()))
        skip = true;
    for (QQuickItem *c : QQuickItemPrivate::get(i)->paintOrderChildItems())
        walk(c, window, skip, out);
}

bool within(const QQuickItem *i, const QQuickItem *outer)
{
    for (; i; i = i->parentItem())
        if (i == outer)
            return true;
    return false;
}

// SF Symbols say what they show, not what a button with them does
QString symbolName(const QString &s)
{
    static const QHash<QString, QString> k{
        {u"xmark"_s, u"Close"_s}, {u"xmark.circle.fill"_s, u"Clear"_s}, {u"chevron.left"_s, u"Back"_s}, {u"chevron.right"_s, u"Forward"_s},
        {u"chevron.down"_s, u"Show Menu"_s}, {u"chevron.up"_s, u"Hide"_s}, {u"chevron.up.chevron.down"_s, u"Choose"_s}, {u"chevron.right.2"_s, u"More"_s},
        {u"sidebar.left"_s, u"Sidebar"_s}, {u"magnifyingglass"_s, u"Search"_s}, {u"plus"_s, u"Add"_s}, {u"minus"_s, u"Remove"_s},
        {u"plus.magnifyingglass"_s, u"Zoom In"_s}, {u"minus.magnifyingglass"_s, u"Zoom Out"_s}, {u"1.magnifyingglass"_s, u"Actual Size"_s},
        {u"square.and.arrow.up"_s, u"Share"_s}, {u"ellipsis"_s, u"More"_s}, {u"ellipsis.circle"_s, u"More"_s}, {u"trash"_s, u"Move to Trash"_s},
        {u"tag"_s, u"Tags"_s}, {u"eject"_s, u"Eject"_s}, {u"gearshape"_s, u"Options"_s}, {u"info.circle"_s, u"Info"_s}, {u"info"_s, u"Info"_s},
        {u"square.grid.2x2"_s, u"Icons"_s}, {u"list.bullet"_s, u"List"_s}, {u"rectangle.split.3x1"_s, u"Columns"_s}, {u"squares.below.rectangle"_s, u"Gallery"_s},
        {u"arrow.clockwise"_s, u"Reload"_s}, {u"mic"_s, u"Dictate"_s}, {u"mic.fill"_s, u"Dictate"_s}, {u"paperplane"_s, u"Send"_s}, {u"arrow.up"_s, u"Send"_s},
        {u"square.and.pencil"_s, u"New"_s}, {u"calculator"_s, u"Mode"_s}, {u"play.fill"_s, u"Play"_s}, {u"pause.fill"_s, u"Pause"_s},
        {u"forward.fill"_s, u"Next"_s}, {u"backward.fill"_s, u"Previous"_s}, {u"arrow.up.left.and.arrow.down.right"_s, u"Full Screen"_s},
        {u"pencil.tip.crop.circle"_s, u"Markup"_s}, {u"rotate.left"_s, u"Rotate Left"_s}, {u"crop"_s, u"Crop"_s}, {u"printer"_s, u"Print"_s},
        {u"power"_s, u"Shut Down"_s}, {u"lock.fill"_s, u"Lock"_s}, {u"checkmark"_s, u"Done"_s}, {u"stop.fill"_s, u"Stop"_s}, {u"stop.circle"_s, u"Stop"_s},
    };
    if (const QString n = k.value(s); !n.isEmpty())
        return n;
    QString n = s;   // "speaker.wave.2.fill" -> "Speaker wave"
    static const QStringList form{u"fill"_s, u"circle"_s, u"square"_s, u"rectangle"_s, u"badge"_s, u"slash"_s};
    QStringList parts;
    for (const QString &p : n.split(u'.', Qt::SkipEmptyParts))
        if (!form.contains(p) && !p.front().isDigit())
            parts << p;
    n = parts.isEmpty() ? s : parts.join(u' ');
    if (!n.isEmpty())
        n[0] = n[0].toUpper();
    return n;
}

QString textIn(QQuickItem *i, int depth, QString &symbol)
{
    if (!i->isVisible() || depth > 6)
        return {};
    if (i->inherits("QQuickText"))
        return i->property("text").toString();
    if (symbol.isEmpty() && QByteArrayView(i->metaObject()->className()).startsWith("SFSymbol"))
        symbol = i->property("name").toString();
    QStringList parts;
    for (QQuickItem *c : i->childItems())
        if (const QString t = textIn(c, depth + 1, symbol); !t.isEmpty() && parts.size() < 4)
            parts << t;
    return parts.join(u", "_s);
}

QString plain(QString s)
{
    static const QRegularExpression tags(u"<[^>]*>"_s);
    return s.remove(tags).simplified().left(200);
}
}

void KeyboardAccess::install()
{
    static QPointer<KeyboardAccess> one;
    if (!one && qApp)
        one = new KeyboardAccess(qApp);
}

KeyboardAccess::KeyboardAccess(QObject *parent)
    : QObject(parent)
{
    m_soon.setSingleShot(true);
    m_soon.setInterval(200);
    connect(&m_soon, &QTimer::timeout, this, &KeyboardAccess::describe);
    qApp->installEventFilter(this);
}

bool KeyboardAccess::marked(const QQuickItem *item) { return item && item->property(kMark).toBool(); }

QString KeyboardAccess::nameOf(QQuickItem *item)
{
    if (auto *a = qobject_cast<QQuickAccessibleAttached *>(qmlAttachedPropertiesObject<QQuickAccessibleAttached>(item, false)); a && !a->name().isEmpty())
        return a->name();
    QQuickItem *from = item->inherits("QQuickMouseArea") && item->childItems().isEmpty() && item->parentItem() ? item->parentItem() : item;
    for (const char *k : {"accessibleName", "toolTip", "tip"})
        for (const QQuickItem *i : {item, from})
            if (const QVariant v = i->property(k); v.typeId() == QMetaType::QString && !v.toString().isEmpty())
                return plain(v.toString());
    QString symbol;
    if (const QString t = plain(textIn(from, 0, symbol)); !t.isEmpty())
        return t;
    if (!symbol.isEmpty())
        return symbolName(symbol);
    for (const char *k : {"text", "label", "title", "caption", "symbol", "name"})
        if (const QVariant v = from->property(k); v.typeId() == QMetaType::QString && !v.toString().isEmpty())
            return QLatin1StringView(k) == "symbol"_L1 ? symbolName(v.toString()) : plain(v.toString());
    return {};
}

QList<KeyboardAccess::Control> KeyboardAccess::controls(QQuickWindow *window)
{
    QList<Found> found;
    walk(window->contentItem(), QRectF(0, 0, window->width(), window->height()), false, found);
    QList<Control> out;
    for (qsizetype n = 0; n < found.size(); ++n) {
        const Found &f = found.at(n);
        if (!f.control)
            continue;
        // under a sheet or a menu it can't be clicked, so it can't be reached either
        const QPointF middle = f.rect.center();
        bool under = false;
        for (qsizetype m = n + 1; m < found.size() && !under; ++m)
            under = found.at(m).rect.contains(middle) && !within(found.at(m).item, f.item) && found.at(m).rect.width() * found.at(m).rect.height() > f.rect.width() * f.rect.height() * 1.5;
        // a MouseArea laid over the same control twice (hover and click) is one control
        for (qsizetype m = 0; m < out.size() && !under; ++m)
            under = !f.own && out.at(m).item->parentItem() == f.item && inScene(out.at(m).item) == f.rect;
        if (!under)
            out.append({f.item, nameOf(f.item), f.own});
    }
    return out;
}

void KeyboardAccess::prepare(QQuickWindow *window)
{
    QSet<QQuickItem *> now;
    const auto all = controls(window);
    for (const Control &c : all)
        if (!c.own) {
            now.insert(c.item);
            c.item->setProperty(kMark, true);
            c.item->setActiveFocusOnTab(true);
        }
    const auto clear = [&](auto &&self, QQuickItem *i) -> void {
        if (marked(i) && !now.contains(i)) {
            i->setProperty(kMark, false);
            i->setActiveFocusOnTab(false);
        }
        for (QQuickItem *c : i->childItems())
            self(self, c);
    };
    clear(clear, window->contentItem());
}

void KeyboardAccess::click(QQuickItem *item)
{
    QQuickWindow *w = item->window();
    if (!w)
        return;
    const QRectF r = seenOf(item);
    QPointF at = r.center();
    // a switch or a button inside a row that is a control itself: beside it
    for (const QPointF &p : {at, QPointF(r.left() + r.width() * 0.2, at.y()), QPointF(r.left() + 3, at.y())}) {
        QQuickItem *hit = nullptr;
        for (const Control &c : controls(w))
            if (c.item != item && within(c.item, item) && inScene(c.item).contains(p))
                hit = c.item;
        if (!hit) {
            at = p;
            break;
        }
    }
    const QPointF global = w->mapToGlobal(at);
    const QPointer<QQuickWindow> alive(w);
    static ulong stamp = 0;
    stamp = std::max<ulong>(stamp + 1000, QDateTime::currentMSecsSinceEpoch() & 0x7fffffff);   // never a double click
    QMouseEvent press(QEvent::MouseButtonPress, at, at, global, Qt::LeftButton, Qt::LeftButton, Qt::NoModifier, QPointingDevice::primaryPointingDevice());
    press.setTimestamp(stamp);
    QCoreApplication::sendEvent(w, &press);
    if (!alive)
        return;
    QMouseEvent release(QEvent::MouseButtonRelease, at, at, global, Qt::LeftButton, Qt::NoButton, Qt::NoModifier, QPointingDevice::primaryPointingDevice());
    release.setTimestamp(stamp + 60);
    QCoreApplication::sendEvent(w, &release);
}

bool KeyboardAccess::eventFilter(QObject *o, QEvent *e)
{
    const auto type = e->type();
    if (type != QEvent::KeyPress && type != QEvent::KeyRelease && type != QEvent::ShortcutOverride && type != QEvent::MouseButtonPress && type != QEvent::UpdateRequest)
        return false;
    auto *w = qobject_cast<QQuickWindow *>(o);
    if (!w)
        return false;
    if (type == QEvent::UpdateRequest) {
        if (QAccessible::isActive() && !m_soon.isActive())
            m_soon.start();
        return false;
    }
    QQuickItem *on = w->activeFocusItem();
    if (type == QEvent::MouseButtonPress) {
        if (m_clicking)
            return false;
        if (m_ring)
            m_ring->setVisible(false);
        if (marked(on))   // the keyboard goes back to what had it, unless the click gives it to something else
            if (QQuickItem *back = m_before.value(w))
                back->forceActiveFocus(Qt::OtherFocusReason);
        return false;
    }
    auto *k = static_cast<QKeyEvent *>(e);
    const auto mods = k->modifiers() & ~(Qt::ShiftModifier | Qt::KeypadModifier);
    if (mods)
        return false;
    if (k->key() == Qt::Key_Tab || k->key() == Qt::Key_Backtab) {
        if (type != QEvent::KeyPress)
            return false;
        prepare(w);
        if (!marked(on))
            m_before[w] = on;
        if (!w->property(kMark).toBool()) {   // the first Tab in this window
            w->setProperty(kMark, true);
            connect(w, &QQuickWindow::activeFocusItemChanged, this, [this, w] { focusMoved(w); });
            connect(w, &QQuickWindow::afterAnimating, this, [this, w] { if (m_ring && m_ring->isVisible() && m_ring->window() == w) placeRing(); });
            connect(w, &QObject::destroyed, this, [this, w] { m_before.remove(w); });
        }
        return false;
    }
    if (!marked(on))
        return false;
    if (k->key() == Qt::Key_Space) {   // also before a shortcut of the window gets it (Finder's Quick Look)
        if (type == QEvent::ShortcutOverride) {
            e->accept();
            return true;
        }
        if (type == QEvent::KeyPress && !k->isAutoRepeat()) {
            m_clicking = true;
            click(on);
            m_clicking = false;
        }
        return true;
    }
    // typing goes on in the field Tab came from
    if (type == QEvent::KeyPress && !k->text().isEmpty() && k->text().front().isPrint())
        if (QQuickItem *back = m_before.value(w); back && isText(back))
            back->forceActiveFocus(Qt::OtherFocusReason);
    return false;
}

void KeyboardAccess::focusMoved(QQuickWindow *window)
{
    QQuickItem *on = window->activeFocusItem();
    m_on = marked(on) ? on : nullptr;
    if (!m_on) {
        if (m_ring)
            m_ring->setVisible(false);
        return;
    }
    // into sight
    for (QQuickItem *p = on->parentItem(); p; p = p->parentItem()) {
        if (!p->inherits("QQuickFlickable"))
            continue;
        const QRectF at = on->mapRectToItem(p, QRectF(0, 0, on->width(), on->height()));
        for (const auto &[pos, from, to, size, total] : {std::tuple{"contentY", at.top(), at.bottom(), p->height(), p->property("contentHeight").toDouble()},
                                                         std::tuple{"contentX", at.left(), at.right(), p->width(), p->property("contentWidth").toDouble()}})
            if (total > size && (from < 0 || to > size))
                p->setProperty(pos, p->property(pos).toDouble() + (from < 0 ? from - 8 : to - size + 8));
        QMetaObject::invokeMethod(p, "returnToBounds");
    }
    if (!m_ring || m_ring->window() != window) {
        delete m_ring.data();
        QQmlEngine *engine = qmlEngine(on);
        if (!engine)
            return;
        QQmlComponent c(engine);
        c.setData("import QtQuick\nimport ShelfKit\nRectangle { z: 1e6; enabled: false; color: 'transparent'; border.width: Tokens.settingsFocusRing;"
                  " border.color: Qt.rgba(Tokens.accent.r, Tokens.accent.g, Tokens.accent.b, Tokens.settingsFocusRingAlpha) }", QUrl());
        m_ring = qobject_cast<QQuickItem *>(c.create());
        if (!m_ring)
            return;
        m_ring->setObjectName(u"focusRing"_s);
        m_ring->setParent(window->contentItem());
        m_ring->setParentItem(window->contentItem());
        m_ring->setProperty("keyboardSkip", true);
    }
    m_ring->setVisible(true);
    placeRing();
    window->update();
}

void KeyboardAccess::placeRing()
{
    if (!m_ring || !m_on || !m_on->isVisible()) {
        if (m_ring)
            m_ring->setVisible(false);
        return;
    }
    // the shape: its own, or that of the background it draws
    const QSizeF size(m_on->width(), m_on->height());
    qreal radius = 5;
    QQuickItem *shape = m_on->inherits("QQuickMouseArea") && m_on->parentItem() ? m_on->parentItem() : m_on.data();
    QList<QQuickItem *> look{m_on, shape};
    look += m_on->childItems();
    look += shape->childItems();
    for (const QQuickItem *i : std::as_const(look))
        if (const QVariant r = i->property("radius"); r.isValid() && std::abs(i->width() - size.width()) < 13 && std::abs(i->height() - size.height()) < 9) {
            radius = std::min(r.toReal(), i->height() / 2);
            break;
        }
    const qreal b = m_ring->property("border").value<QObject *>() ? m_ring->property("border").value<QObject *>()->property("width").toReal() : 3;
    const QRectF r = inScene(m_on).adjusted(-b, -b, b, b) & QRectF(0, 0, m_on->window()->width(), m_on->window()->height());
    m_ring->setPosition(r.topLeft());
    m_ring->setSize(r.size());
    m_ring->setProperty("radius", radius + b);
}

void KeyboardAccess::describe()
{
    for (QWindow *t : QGuiApplication::topLevelWindows()) {
        auto *w = qobject_cast<QQuickWindow *>(t);
        if (!w || !w->isVisible())
            continue;
        for (const Control &c : controls(w)) {
            QQuickItem *i = c.item;
            if (isText(i))
                continue;
            auto *had = qobject_cast<QQuickAccessibleAttached *>(qmlAttachedPropertiesObject<QQuickAccessibleAttached>(i, false));
            const bool ours = i->property(kNamed).toBool();
            if (had && !ours && had->role() != QAccessible::NoRole && !had->name().isEmpty())
                continue;
            auto *a = had ? had : qobject_cast<QQuickAccessibleAttached *>(qmlAttachedPropertiesObject<QQuickAccessibleAttached>(i, true));
            if (!a)
                continue;
            if (!ours) {
                i->setProperty(kNamed, true);
                connect(a, &QQuickAccessibleAttached::pressAction, this, [this, i] { m_clicking = true; click(i); m_clicking = false; });
            } else {
                a->setName({});   // asked anew: the text may have changed
            }
            const QVariant on = i->property("checked");
            if (a->role() == QAccessible::NoRole)
                a->setRole(on.typeId() == QMetaType::Bool ? QAccessible::CheckBox : QAccessible::Button);
            if (on.typeId() == QMetaType::Bool) {
                a->set_checkable(true);
                a->set_checked(on.toBool());
            }
            a->set_focusable(true);
            a->setName(nameOf(i));
        }
    }
}
