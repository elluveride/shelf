#include "secretinput.h"

#include <QClipboard>
#include <QGuiApplication>
#include <QInputMethodEvent>
#include <QKeyEvent>

SecretInput::SecretInput(QQuickItem *parent) : QQuickItem(parent)
{
    setFlag(ItemAcceptsInputMethod);   // dead keys and Compose
    setActiveFocusOnTab(true);
}

void SecretInput::changed()
{
    ++m_revision;
    Q_EMIT edited();
}

void SecretInput::clear()
{
    m_secret.clear();
    m_cursor = 0;
    m_all = false;
    changed();
}

void SecretInput::type(QStringView text)
{
    if (text.isEmpty())
        return;
    if (m_all) {
        m_secret.clear();
        m_cursor = 0;
        m_all = false;
    }
    const int before = m_secret.length();
    if (m_secret.insert(m_cursor, text))
        m_cursor += m_secret.length() - before;
    changed();
}

static bool typed(const QKeyEvent *e)
{
    const QString &t = e->text();
    return !t.isEmpty() && t.at(0).isPrint() && !(e->modifiers() & (Qt::ControlModifier | Qt::MetaModifier | Qt::AltModifier));
}

bool SecretInput::event(QEvent *e)
{
    if (e->type() == QEvent::ShortcutOverride) {   // the window's shortcuts don't take these
        auto *k = static_cast<QKeyEvent *>(e);
        if (typed(k) || k->matches(QKeySequence::Paste) || k->matches(QKeySequence::SelectAll) || k->matches(QKeySequence::Copy)
            || k->matches(QKeySequence::Cut) || k->key() == Qt::Key_Left || k->key() == Qt::Key_Right || k->key() == Qt::Key_Backspace) {
            e->accept();
            return true;
        }
    }
    return QQuickItem::event(e);
}

void SecretInput::keyPressEvent(QKeyEvent *e)
{
    const int length = m_secret.length();
    const auto go = [&](int to) {
        m_cursor = to;
        m_all = false;
        Q_EMIT edited();
    };
    const auto erase = [&](int from, int to) {
        if (m_all)
            return clear();
        m_secret.remove(from, to - from);
        m_cursor = from;
        changed();
    };
    e->accept();
    if (e->matches(QKeySequence::Copy) || e->matches(QKeySequence::Cut))
        return;   // a password never goes to the clipboard
    if (e->matches(QKeySequence::Paste)) {   // from a password manager
        QString text = QGuiApplication::clipboard()->text();
        type(text);
        Secret::wipe(text);
        return;
    }
    if (e->matches(QKeySequence::SelectAll)) {
        m_all = length > 0;
        m_cursor = length;
        Q_EMIT edited();
        return;
    }
    const bool line = e->modifiers() & (Qt::ControlModifier | Qt::MetaModifier | Qt::AltModifier);
    switch (e->key()) {
    case Qt::Key_Backspace: return line ? erase(0, m_cursor) : erase(Secret::previous(m_secret, m_cursor), m_cursor);
    case Qt::Key_Delete: return erase(m_cursor, Secret::next(m_secret, m_cursor));
    case Qt::Key_Left: return go(line || m_all ? 0 : Secret::previous(m_secret, m_cursor));
    case Qt::Key_Right: return go(line || m_all ? length : Secret::next(m_secret, m_cursor));
    case Qt::Key_Home: return go(0);
    case Qt::Key_End: return go(length);
    case Qt::Key_Return:
    case Qt::Key_Enter:
        Q_EMIT accepted();
        return;
    }
    if (typed(e))
        type(e->text());
    else
        e->ignore();   // Tab, Esc, the window's shortcuts
}

void SecretInput::inputMethodEvent(QInputMethodEvent *e)
{
    type(e->commitString());   // what is still being composed isn't shown
    e->accept();
}

QVariant SecretInput::inputMethodQuery(Qt::InputMethodQuery q) const
{
    switch (q) {
    case Qt::ImEnabled: return true;
    case Qt::ImHints: return int(Qt::ImhHiddenText | Qt::ImhSensitiveData | Qt::ImhNoPredictiveText | Qt::ImhNoAutoUppercase);
    case Qt::ImSurroundingText:
    case Qt::ImCurrentSelection: return QString();
    case Qt::ImCursorPosition: return 0;
    default: return QQuickItem::inputMethodQuery(q);
    }
}

void SecretInput::focusOutEvent(QFocusEvent *e)
{
    if (m_all) {
        m_all = false;
        Q_EMIT edited();
    }
    QQuickItem::focusOutEvent(e);
}
