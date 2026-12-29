#include "typing.h"
#include "accents.h"
#include "choicepopover.h"
#include "shelf_tokens.h"
#include "smarttext.h"
#include "textbridge.h"
#include "textinputsettings.h"

#include <QFontMetricsF>
#include <QGuiApplication>
#include <QInputMethodEvent>
#include <QKeyEvent>
#include <QPoint>
#include <QTextBlock>
#include <QTextCursor>
#include <QWindow>

using namespace Qt::StringLiterals;

namespace {
QPointer<Typing> s_one;
constexpr Qt::KeyboardModifiers kPhysicalCtrl = Qt::ControlModifier | Qt::AltModifier | Qt::MetaModifier;

QVariant ask(QObject *field, Qt::InputMethodQuery q)
{
    QInputMethodQueryEvent e(q);
    QCoreApplication::sendEvent(field, &e);
    return e.value(q);
}

// Puts `text` in place of `length` characters from `from` (seen from the caret): one step to undo
void put(QObject *field, const QString &text, int from = 0, int length = 0)
{
    QInputMethodEvent e;
    e.setCommitString(text, from, length);
    QCoreApplication::sendEvent(field, &e);
}

void select(QObject *field, int start, int length)
{
    QInputMethodEvent e(QString(), {QInputMethodEvent::Attribute(QInputMethodEvent::Selection, start, length)});
    QCoreApplication::sendEvent(field, &e);
}

bool editable(QObject *field) { return !field->property("readOnly").toBool(); }
}

Typing *Typing::install(const Host &host)
{
    if (s_one || !qApp)
        return nullptr;
    s_one = new Typing(host, qApp);
    return s_one;
}

Typing *Typing::instance() { return s_one; }

Typing::Typing(const Host &host, QObject *parent) : QObject(parent), m_host(host)
{
    m_hold.setSingleShot(true);
    m_hold.setInterval(int(shelf::tokens::typing_holdMs));
    connect(&m_hold, &QTimer::timeout, this, &Typing::held);   // when keys don't repeat at all
    connect(qGuiApp, &QGuiApplication::focusObjectChanged, this, [this](QObject *now) {
        if (m_popover && now != m_field)
            closePopover();
        if (now != m_heldField) {
            m_heldKey = 0;
            m_hold.stop();
        }
        m_killing = false;
        if (now)
            m_last = isText(now) ? now : nullptr;
        if (now && isText(now) && !m_bridged) {
            m_bridged = true;
            new TextBridge(this);
        }
        if (now && isText(now) && m_host.focused)
            m_host.focused(now);
    });
    qApp->installEventFilter(this);
}

QObject *Typing::textField() const
{
    QObject *now = QGuiApplication::focusObject();
    return now ? (isText(now) ? now : nullptr) : m_last.data();
}

QRectF Typing::caretInWindow(QObject *field) const { return m_host.toWindow(field, ask(field, Qt::ImCursorRectangle).toRectF()); }

bool Typing::isText(const QObject *o)
{
    for (const char *k : {"QQuickTextInput", "QQuickTextEdit", "QLineEdit", "QTextEdit", "QPlainTextEdit"})
        if (o && o->inherits(k))
            return true;
    return false;
}

bool Typing::isSecret(QObject *field)
{
    const auto hints = Qt::InputMethodHints(ask(field, Qt::ImHints).toInt());
    return hints & (Qt::ImhHiddenText | Qt::ImhSensitiveData) || field->property("echoMode").toInt() != 0;
}

bool Typing::eventFilter(QObject *o, QEvent *e)
{
    switch (e->type()) {
    case QEvent::KeyPress:
    case QEvent::KeyRelease:
    case QEvent::ShortcutOverride:
    case QEvent::MouseButtonPress:
    case QEvent::Wheel:
        break;
    default:
        return false;
    }
    if (m_inside || !o->isWindowType() || o == m_popover)
        return false;
    auto *w = static_cast<QWindow *>(o);
    if (e->type() == QEvent::MouseButtonPress || e->type() == QEvent::Wheel) {
        m_killing = false;
        if (m_popover)
            closePopover();
        return false;
    }
    auto *k = static_cast<QKeyEvent *>(e);
    if (e->type() == QEvent::KeyRelease) {
        if (k->key() != m_heldKey)
            return false;
        if (k->isAutoRepeat())
            return m_swallow;
        m_heldKey = 0;
        m_hold.stop();
        return false;
    }
    if (e->type() == QEvent::ShortcutOverride) {
        // Escape closes the popover, not Spotlight or the sheet under it
        if ((m_popover && popoverKey(k, false)) || ((k->modifiers() & kPhysicalCtrl) == kPhysicalCtrl && isText(QGuiApplication::focusObject()))) {
            e->accept();
            return true;
        }
        return false;
    }
    return press(w, k);
}

bool Typing::press(QWindow *w, QKeyEvent *e)
{
    QObject *field = QGuiApplication::focusObject();
    if (e->isAutoRepeat() && e->key() == m_heldKey && field == m_heldField) {
        if (!m_swallow)
            held();
        if (m_swallow)
            return true;
    }
    if (m_popover) {
        if (popoverKey(e, true))
            return true;
        if (e->key() != Qt::Key_Shift && e->key() != Qt::Key_Control && e->key() != Qt::Key_Alt && e->key() != Qt::Key_Meta && e->key() != Qt::Key_CapsLock)
            closePopover();
    }
    if (!isText(field))
        return false;
    if ((e->modifiers() & kPhysicalCtrl) == kPhysicalCtrl)
        return emacs(w, field, e);
    const QString typed = e->text();
    const bool plain = !(e->modifiers() & ~(Qt::ShiftModifier | Qt::KeypadModifier)) && !typed.isEmpty();
    if (plain || e->key() < Qt::Key_Escape)
        m_killing = false;
    if (!plain || !editable(field))
        return false;
    if (!e->isAutoRepeat()) {
        m_heldKey = 0;
        m_hold.stop();
        if (typed.size() == 1 && TextInputSettings::instance()->on(TextInputSettings::Accents) && !accentsFor(typed.front()).isEmpty() && !isSecret(field)) {
            m_heldKey = e->key();
            m_heldText = typed;
            m_heldField = field;
            m_swallow = false;
            m_hold.start();
        }
    }
    const bool prose = field->property("smartText").toBool();
    const QVariant spelled = field->property("spellCheck");
    const bool own = !TextInputSettings::instance()->replacements().isEmpty()
        && (prose || (field->inherits("QQuickTextEdit") && (!spelled.isValid() || spelled.toBool()) && !isSecret(field)));
    if ((!prose && !own) || typed.size() != 1 || !m_host.document(field))
        return false;
    if (own && (typed.front() == u'\r' || typed.front() == u'\n'))
        replace(field, 0);   // before the key: Return may send the message
    // the key first, as if nobody had looked, then what it means
    const QPointer<QObject> alive(field);
    m_inside = true;
    QCoreApplication::sendEvent(w, e);
    m_inside = false;
    if (alive && own && (typed.front().isSpace() || QStringView(u".,;:!?)]}\"'").contains(typed.front())))
        replace(field, 1);
    if (alive && prose)
        smart(field, typed);
    return true;
}

// The key is still down: the letter it typed stands before the caret, and what it can become over it
void Typing::held()
{
    if (!m_heldKey || !m_heldField || QGuiApplication::focusObject() != m_heldField || m_popover)
        return;
    QObject *field = m_heldField;
    const QString text = ask(field, Qt::ImSurroundingText).toString();
    const int caret = ask(field, Qt::ImCursorPosition).toInt();
    if (caret < 1 || caret > text.size() || text.at(caret - 1) != m_heldText.front() || !ask(field, Qt::ImCurrentSelection).toString().isEmpty())
        return;   // not typed as it is: a field for numbers, or a list that took the key
    m_hold.stop();
    m_swallow = true;
    QList<PopoverChoice> choices;
    for (const QString &a : accentsFor(m_heldText.front()))
        choices.append({a, QString::number(choices.size() + 1), false});
    QRectF at = ask(field, Qt::ImCursorRectangle).toRectF();
    const qreal width = QFontMetricsF(ask(field, Qt::ImFont).value<QFont>()).horizontalAdvance(m_heldText);
    at = QRectF(at.left() - width, at.top(), width, at.height());
    QWindow *over = QGuiApplication::focusWindow();
    if (!over)
        return;
    m_field = field;
    m_picked = [this](int i) {
        const QString now = m_popover->text(i);
        QObject *f = m_field;
        const QString before = ask(f, Qt::ImSurroundingText).toString();
        const int c = ask(f, Qt::ImCursorPosition).toInt();
        closePopover();
        if (c > 0 && c <= before.size() && before.at(c - 1) == m_heldText.front())
            put(f, now, -1, 1);
    };
    m_popover = new ChoicePopover(ChoicePopover::Row, choices, m_host.font(), m_host.dark(), m_host.accent());
    connect(m_popover, &ChoicePopover::picked, this, &Typing::pick, Qt::QueuedConnection);
    m_popover->showAt(over, m_host.toWindow(field, at));
}

void Typing::showList(QWindow *over, const QRectF &word, const QStringList &texts, int separatorBefore, std::function<void(int)> picked, const QString &title)
{
    closePopover();
    QList<PopoverChoice> choices;
    for (const QString &s : texts)
        choices.append({s, {}, choices.size() == separatorBefore});
    m_field = QGuiApplication::focusObject();
    m_picked = [this, picked = std::move(picked)](int i) {
        const auto call = picked;   // closing drops what holds it
        closePopover();
        call(i);
    };
    m_popover = new ChoicePopover(ChoicePopover::List, choices, m_host.font(), m_host.dark(), m_host.accent());
    if (!title.isEmpty())
        m_popover->setTitle(title);
    connect(m_popover, &ChoicePopover::picked, this, &Typing::pick, Qt::QueuedConnection);
    m_popover->showAt(over, word);
}

void Typing::closePopover()
{
    if (!m_popover)
        return;
    m_popover->hide();
    m_popover->deleteLater();
    m_popover = nullptr;
}

void Typing::pick(int i)
{
    if (!m_popover || !m_field || !m_picked || i < 0 || i >= m_popover->count())
        return;
    const auto run = m_picked;
    run(i);
}

// true: the key is the popover's
bool Typing::popoverKey(QKeyEvent *e, bool act)
{
    if (e->modifiers() & ~(Qt::KeypadModifier | Qt::ShiftModifier))
        return false;
    const bool row = m_popover->shape() == ChoicePopover::Row;
    int go = 0;
    switch (e->key()) {
    case Qt::Key_Escape:
        if (act)
            closePopover();
        return true;
    case Qt::Key_Left: go = row ? -1 : 0; break;
    case Qt::Key_Right: go = row ? 1 : 0; break;
    case Qt::Key_Up: go = row ? 0 : -1; break;
    case Qt::Key_Down: go = row ? 0 : 1; break;
    case Qt::Key_Return:
    case Qt::Key_Enter:
    case Qt::Key_Space:
        if (m_popover->current() < 0)
            return false;   // nothing chosen: the key is typed
        if (act)
            pick(m_popover->current());
        return true;
    default:
        if (const int n = e->key() - Qt::Key_1; row && n >= 0 && n < std::min(9, m_popover->count()) && !(e->modifiers() & Qt::ShiftModifier)) {
            if (act)
                pick(n);
            return true;
        }
        return false;
    }
    if (go && act)
        m_popover->step(go);
    return go != 0;
}

void Typing::send(QWindow *w, int key, Qt::KeyboardModifiers mods, const QString &text)
{
    const QPointer<QWindow> alive(w);
    m_inside = true;
    QKeyEvent down(QEvent::KeyPress, key, mods, text);
    QCoreApplication::sendEvent(w, &down);
    if (alive) {
        QKeyEvent up(QEvent::KeyRelease, key, mods, text);
        QCoreApplication::sendEvent(w, &up);
    }
    m_inside = false;
}

bool Typing::emacs(QWindow *w, QObject *field, QKeyEvent *e)
{
    if (e->key() >= Qt::Key_Shift && e->key() <= Qt::Key_ScrollLock)
        return false;   // Ctrl itself: pressed again between two Ctrl+K
    const auto shift = e->modifiers() & Qt::ShiftModifier;
    const bool can = editable(field), secret = isSecret(field), lines = m_host.document(field) != nullptr;
    const QString text = ask(field, Qt::ImSurroundingText).toString();
    const int caret = ask(field, Qt::ImCursorPosition).toInt();
    const QString chosen = ask(field, Qt::ImCurrentSelection).toString();
    const bool killing = std::exchange(m_killing, false);
    const auto toEdge = [&](int to, int key) {
        const bool across = chosen.contains(QChar::ParagraphSeparator) || chosen.contains(u'\n');
        if (!shift)
            select(field, to, 0);
        else if (across)
            send(w, key, Qt::ShiftModifier);
        else if (const int anchor = ask(field, Qt::ImAnchorPosition).toInt(); true)
            select(field, anchor, to - anchor);
    };
    switch (e->key()) {
    case Qt::Key_A: toEdge(0, Qt::Key_Home); return true;
    case Qt::Key_E: toEdge(int(text.size()), Qt::Key_End); return true;
    // as arrows, so that a list under the field moves with them (Spotlight)
    case Qt::Key_F: send(w, Qt::Key_Right, shift); return true;
    case Qt::Key_B: send(w, Qt::Key_Left, shift); return true;
    case Qt::Key_N: send(w, Qt::Key_Down, shift); return true;
    case Qt::Key_P: send(w, Qt::Key_Up, shift); return true;
    case Qt::Key_D: if (can) send(w, Qt::Key_Delete); return true;
    case Qt::Key_H: if (can) send(w, Qt::Key_Backspace); return true;
    case Qt::Key_K: {
        if (!can)
            return true;
        QString gone;
        if (!chosen.isEmpty()) {
            gone = chosen;
            send(w, Qt::Key_Delete);
        } else if (caret < text.size()) {
            gone = text.sliced(caret);
            put(field, {}, 0, int(text.size()) - caret);
        } else if (lines) {
            gone = u"\n"_s;
            send(w, Qt::Key_Delete);
        }
        gone.replace(QChar::ParagraphSeparator, u'\n');
        if (!secret && !gone.isEmpty()) {   // a password is never kept
            m_killed = killing ? m_killed + gone : gone;
            m_killing = true;
        }
        return true;
    }
    case Qt::Key_Y: if (can && !m_killed.isEmpty()) put(field, m_killed); return true;
    case Qt::Key_T: {
        const int at = std::min(caret, int(text.size()) - 1);   // at the end of the line: the two before it
        if (can && !secret && chosen.isEmpty() && at >= 1)
            put(field, QString(text.at(at)) + text.at(at - 1), at - 1 - caret, 2);
        return true;
    }
    default: return false;
    }
}

int Typing::caretBeforeChange(const QTextDocument *doc)
{
    const QVariant v = doc->property("_shelfChange");
    return v.isValid() && v.toPoint().x() == doc->revision() ? v.toPoint().y() : -1;
}

void Typing::change(QTextDocument *doc, int position, int length, const QString &with, int caret)
{
    QTextCursor at(doc);
    at.setPosition(position + 1);
    const QTextCharFormat f = at.charFormat();
    at.setPosition(position);
    at.setPosition(position + length, QTextCursor::KeepAnchor);
    at.beginEditBlock();   // apart from the typing: one Cmd+Z takes it back
    at.insertText(with, f);
    at.endEditBlock();
    doc->setProperty("_shelfChange", QPoint(doc->revision(), caret));
}

// The word that ends `behind` characters before the caret, if it is one of the owner's abbreviations
bool Typing::replace(QObject *field, int behind)
{
    QTextDocument *doc = m_host.document(field);
    if (!doc || !ask(field, Qt::ImCurrentSelection).toString().isEmpty())
        return false;
    const int caret = ask(field, Qt::ImAbsolutePosition).toInt();
    const QTextBlock b = doc->findBlock(caret);
    const int in = caret - b.position() - behind;
    if (!b.isValid() || in <= 0 || in > 20000)
        return false;
    const auto c = SmartText::replacement(QStringView(b.text()).first(in), TextInputSettings::instance()->replacements());
    if (c)
        change(doc, b.position() + int(c->from), int(c->length), c->with, caret);
    return c.has_value();
}

void Typing::smart(QObject *field, const QString &typed)
{
    QTextDocument *doc = m_host.document(field);
    if (!doc)
        return;
    int caret = ask(field, Qt::ImAbsolutePosition).toInt();
    const int before = caret;
    const auto put = [&](const QTextBlock &b, const SmartText::Change &c) {
        change(doc, b.position() + int(c.from), int(c.length), c.with, before);
    };
    const QChar key = typed.front();
    QTextBlock b = doc->findBlock(caret);
    const auto *settings = TextInputSettings::instance();
    if (settings->on(TextInputSettings::Capitals) && (key.isSpace() || key == u'\r' || key == u'\n')) {
        // the word is over: the one before the space, or on the line above after Return
        const bool fresh = key == u'\r' || key == u'\n';
        const QTextBlock of = fresh ? b.previous() : b;
        qsizetype end = fresh ? of.length() - 1 : caret - b.position() - 1;
        if (of.isValid() && end > 0 && end < 20000 && (!fresh || caret == b.position())) {
            const QString text = of.text();
            while (end > 0 && QStringView(u".,:;!?)]\"\u201d").contains(text.at(end - 1)))
                --end;
            if (const auto c = SmartText::capital(QStringView(text).first(end)))
                put(of, *c);
        }
    }
    if (settings->on(TextInputSettings::SmartQuotes)) {
        caret = ask(field, Qt::ImAbsolutePosition).toInt();
        b = doc->findBlock(caret);
        const int in = caret - b.position();
        if (in > 0 && in < 20000)
            if (const QString text = b.text(); text.at(in - 1) == key)
                if (const auto c = SmartText::punctuation(QStringView(text).first(in)))
                    put(b, *c);
    }
}
