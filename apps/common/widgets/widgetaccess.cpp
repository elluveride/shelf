#include "widgetaccess.h"
#include "shelf_tokens.h"
#include "textinputsettings.h"
#include "widgettyping.h"

#include <QAbstractButton>
#include <QAbstractSlider>
#include <QAbstractSpinBox>
#include <QAccessible>
#include <QAction>
#include <QApplication>
#include <QComboBox>
#include <QKeyEvent>
#include <QLineEdit>
#include <QPainter>
#include <QPalette>
#include <QPointer>
#include <QToolButton>

#include <algorithm>
#include <iterator>

using namespace Qt::StringLiterals;

namespace {

class Ring : public QWidget
{
public:
    explicit Ring(QWidget *parent) : QWidget(parent)
    {
        setAttribute(Qt::WA_TransparentForMouseEvents);
        setAttribute(Qt::WA_NoSystemBackground);
        setFocusPolicy(Qt::NoFocus);
    }

protected:
    void paintEvent(QPaintEvent *) override
    {
        QPainter p(this);
        p.setRenderHint(QPainter::Antialiasing);
        QColor c = palette().color(QPalette::Accent);
        c.setAlphaF(shelf::tokens::settings_focusRingAlpha);
        const qreal w = shelf::tokens::settings_focusRing;
        p.setPen(QPen(c, w));
        const QRectF r = QRectF(rect()).adjusted(w / 2, w / 2, -w / 2, -w / 2);
        p.drawRoundedRect(r, std::min(r.height() / 2, 12.0), std::min(r.height() / 2, 12.0));
    }
};

class WidgetAccess : public QObject
{
public:
    explicit WidgetAccess(QObject *parent) : QObject(parent)
    {
        qApp->installEventFilter(this);
        TextInputSettings::instance()->followNavigation();
        connect(qApp, &QApplication::focusChanged, this, [this](QWidget *, QWidget *now) { moved(now); });
    }

protected:
    bool eventFilter(QObject *o, QEvent *e) override
    {
        switch (e->type()) {
        case QEvent::ToolTipChange:
        case QEvent::Show:
            if (auto *b = qobject_cast<QAbstractButton *>(o); b && b->text().isEmpty() && b->accessibleName().isEmpty()) {
                const auto *tool = qobject_cast<QToolButton *>(b);
                b->setAccessibleName(!b->toolTip().isEmpty() ? b->toolTip() : tool && tool->defaultAction() ? tool->defaultAction()->text() : QString());
            }
            return false;
        case QEvent::MouseButtonPress:
            if (o->isWidgetType()) {
                m_keys = false;
                hideRing();
            }
            return false;
        case QEvent::Resize:
        case QEvent::Move:
            if (m_ring && o == m_on)
                place();
            return false;
        case QEvent::ShortcutOverride:
            if (ours(QApplication::focusWidget()) && isSpace(e)) {
                e->accept();
                return true;
            }
            return false;
        case QEvent::KeyPress:
            return o->isWidgetType() && key(static_cast<QWidget *>(o), static_cast<QKeyEvent *>(e));
        default:
            return false;
        }
    }

private:
    static bool isSpace(QEvent *e)
    {
        auto *k = static_cast<QKeyEvent *>(e);
        return k->key() == Qt::Key_Space && !(k->modifiers() & ~Qt::ShiftModifier);
    }
    static bool ours(const QWidget *w) { return w && w->property("_shelfTabStop").toBool(); }

    // "Keyboard navigation" off: Tab passes buttons, pop-up buttons and sliders by. What they had comes back with it
    static void navigable(QWidget *w, bool all)
    {
        const auto *box = qobject_cast<const QComboBox *>(w);
        if (!qobject_cast<const QAbstractButton *>(w) && !qobject_cast<const QAbstractSlider *>(w) && !(box && !box->isEditable()))
            return;
        const QVariant had = w->property("_shelfPolicy");
        if (!all && !had.isValid() && w->focusPolicy() & Qt::TabFocus) {
            w->setProperty("_shelfPolicy", int(w->focusPolicy()));
            w->setFocusPolicy(w->focusPolicy() & Qt::ClickFocus ? Qt::ClickFocus : Qt::NoFocus);
        } else if (all && had.isValid()) {
            w->setProperty("_shelfPolicy", QVariant());
            w->setFocusPolicy(Qt::FocusPolicy(had.toInt()));
        }
    }

    // The buttons that no key reached so far; Tab then goes through everything in the window in reading order
    QList<QWidget *> prepare(QWidget *window)
    {
        QList<QWidget *> stops;
        bool any = false;
        const bool all = TextInputSettings::instance()->on(TextInputSettings::Navigation);
        for (auto *w : window->findChildren<QWidget *>()) {
            if (w->window() != window)
                continue;
            const QWidget *up = w->parentWidget();
            auto *b = qobject_cast<QAbstractButton *>(w);
            const bool part = qobject_cast<const QLineEdit *>(up) || qobject_cast<const QAbstractSpinBox *>(up) || qobject_cast<const QComboBox *>(up);
            navigable(w, all);
            if (all && b && !part && b->focusPolicy() == Qt::NoFocus) {
                b->setFocusPolicy(Qt::TabFocus);
                b->setProperty("_shelfTabStop", true);
            }
            if (part || !(w->focusPolicy() & Qt::TabFocus) || w->focusProxy() || !w->isVisible() || !w->isEnabled())
                continue;
            any = any || ours(w);
            stops << w;
        }
        if (!any)
            return {};    // a dialog with its own order
        const auto at = [window](const QWidget *w) { return w->mapTo(window, w->rect().center()); };
        std::stable_sort(stops.begin(), stops.end(), [&](const QWidget *a, const QWidget *b) { return at(a).y() < at(b).y(); });
        for (auto from = stops.begin(); from != stops.end();) {    // rows: centres within a few pixels of the first one's
            const int y = at(*from).y();
            const auto to = std::find_if(from, stops.end(), [&](const QWidget *w) { return at(w).y() > y + 12; });
            std::stable_sort(from, to, [&](const QWidget *a, const QWidget *b) { return at(a).x() < at(b).x(); });
            from = to;
        }
        if (stops != m_order) {
            m_order = stops;    // only compared, never followed
            for (qsizetype i = 1; i < stops.size(); ++i)
                QWidget::setTabOrder(stops.at(i - 1), stops.at(i));
        }
        QList<QWidget *> buttons;
        std::copy_if(stops.cbegin(), stops.cend(), std::back_inserter(buttons), ours);
        return buttons;
    }

    bool key(QWidget *w, QKeyEvent *k)
    {
        const auto mods = k->modifiers() & ~(Qt::ShiftModifier | Qt::KeypadModifier);
        QWidget *on = QApplication::focusWidget();
        if (!mods && (k->key() == Qt::Key_Tab || k->key() == Qt::Key_Backtab)) {
            m_keys = true;
            prepare(w->window());
            return false;
        }
        if (mods == Qt::ControlModifier && k->key() == Qt::Key_F5) {
            const auto buttons = prepare(w->window());
            if (buttons.isEmpty())
                return false;
            m_keys = true;
            if (!ours(on))
                m_back = on;
            buttons.first()->setFocus(Qt::TabFocusReason);
            return true;
        }
        if (!ours(on) || on != w)
            return false;
        if (k->key() == Qt::Key_Escape && m_back) {
            m_back->setFocus(Qt::OtherFocusReason);
            return true;
        }
        auto *tool = qobject_cast<QToolButton *>(on);
        if (tool && tool->menu() && tool->popupMode() == QToolButton::InstantPopup && !mods && (k->key() == Qt::Key_Space || k->key() == Qt::Key_Down)) {
            tool->showMenu();   // by itself it only opens for the pointer
            return true;
        }
        return false;
    }

    void moved(QWidget *now)
    {
        if (!m_keys || !ours(now)) {
            hideRing();
            return;
        }
        m_on = now;
        if (!m_ring || m_ring->parentWidget() != now->window()) {
            delete m_ring.data();
            m_ring = new Ring(now->window());
        }
        place();
        m_ring->raise();
        m_ring->show();
    }
    void place()
    {
        const int b = int(shelf::tokens::settings_focusRing);
        m_ring->setGeometry(QRect(m_on->mapTo(m_on->window(), QPoint(0, 0)), m_on->size()).adjusted(-b, -b, b, b) & m_on->window()->rect());
    }
    void hideRing()
    {
        if (m_ring)
            m_ring->hide();
        m_on = nullptr;
    }

    QPointer<QWidget> m_ring, m_on, m_back;
    QList<QWidget *> m_order;
    bool m_keys = false;
};

}

void shelfui::installWidgetAccess()
{
    static QPointer<WidgetAccess> one;
    if (!one)
        one = new WidgetAccess(qApp);
    installTyping();
}
