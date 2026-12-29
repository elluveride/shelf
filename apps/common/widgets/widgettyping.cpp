#include "widgettyping.h"
#include "spellmarks.h"
#include "textbridge.h"
#include "theme.h"
#include "typing.h"

#include <QApplication>
#include <QContextMenuEvent>
#include <QMenu>
#include <QPlainTextEdit>
#include <QScrollBar>
#include <QTextDocumentFragment>
#include <QTextEdit>
#include <QWindow>

using namespace Qt::StringLiterals;

namespace {
template<typename F> auto with(QWidget *w, F f)
{
    if (auto *t = qobject_cast<QTextEdit *>(w))
        return f(t);
    return f(static_cast<QPlainTextEdit *>(w));
}
bool isEdit(const QObject *o) { return qobject_cast<const QTextEdit *>(o) || qobject_cast<const QPlainTextEdit *>(o); }

// Paints the dots after the view has painted its text, in the same pass
class SpellPaint : public QObject
{
public:
    explicit SpellPaint(QAbstractScrollArea *edit) : QObject(edit), m_edit(edit)
    {
        SpellMarks::View v;
        v.document = [edit] { return with(edit, [](auto *e) { return e->document(); }); };
        v.visible = [edit] {
            const QRect r = edit->viewport()->rect();
            return with(edit, [&](auto *e) { return std::pair(e->cursorForPosition(r.topLeft()).position(), e->cursorForPosition(r.bottomRight()).position()); });
        };
        v.caretAt = [edit](int p) {
            return with(edit, [&](auto *e) {
                QTextCursor c(e->document());
                c.setPosition(p);
                const QRectF r = e->cursorRect(c);
                return QRectF(r.left() + (r.width() - 1) / 2, r.top(), 1, r.height());
            });
        };
        v.caret = [edit] { return with(edit, [](auto *e) { return e->textCursor().position(); }); };
        v.wanted = [edit] {
            const QVariant own = edit->property("spellCheck");
            return with(edit, [](auto *e) { return !e->isReadOnly(); }) && (!own.isValid() || own.toBool());
        };
        v.repaint = [edit] { edit->viewport()->update(); };
        m_marks = new SpellMarks(std::move(v), edit);
        with(edit, [this](auto *e) { connect(e, &std::remove_pointer_t<decltype(e)>::cursorPositionChanged, m_marks, &SpellMarks::caretMoved); });
        connect(edit->verticalScrollBar(), &QScrollBar::valueChanged, m_marks, &SpellMarks::viewMoved);
        connect(edit->horizontalScrollBar(), &QScrollBar::valueChanged, m_marks, &SpellMarks::viewMoved);
        edit->viewport()->installEventFilter(this);
        edit->installEventFilter(this);
    }

protected:
    bool eventFilter(QObject *o, QEvent *e) override
    {
        if (o == m_edit->viewport() && e->type() == QEvent::Paint && !m_painting) {
            m_painting = true;
            QCoreApplication::sendEvent(o, e);
            m_painting = false;
            QPainter p(m_edit->viewport());
            p.setClipRegion(static_cast<QPaintEvent *>(e)->region());
            m_marks->paint(&p, shelfui::theme().dark);
            return true;
        }
        if (e->type() == QEvent::Resize || e->type() == QEvent::ReadOnlyChange || e->type() == QEvent::DynamicPropertyChange)
            m_marks->viewMoved();
        return false;
    }

private:
    QAbstractScrollArea *m_edit;
    SpellMarks *m_marks;
    bool m_painting = false;
};

void attach(QObject *o)
{
    if (isEdit(o) && !SpellMarks::of(o))
        new SpellPaint(static_cast<QAbstractScrollArea *>(o));
}

// A form field in Preview has no menu of its own to put suggestions in
class SpellMenu : public QObject
{
public:
    using QObject::QObject;
    bool eventFilter(QObject *o, QEvent *e) override
    {
        if (e->type() != QEvent::ContextMenu || !o->isWidgetType())
            return false;
        auto *edit = static_cast<QWidget *>(o)->parentWidget();
        if (!isEdit(edit) || edit->contextMenuPolicy() != Qt::DefaultContextMenu)
            return false;
        auto *c = static_cast<QContextMenuEvent *>(e);
        QMenu *standard = with(edit, [](auto *t) { return t->createStandardContextMenu(); });
        shelfui::styleMenu(standard);
        shelfui::addSpelling(standard, edit, c->pos());
        shelfui::addJarvis(standard, edit);
        standard->setAttribute(Qt::WA_DeleteOnClose);
        standard->popup(c->globalPos());
        return true;
    }
};
}

void shelfui::installTyping()
{
    Typing::Host h;
    h.document = [](QObject *o) -> QTextDocument * { return isEdit(o) ? with(static_cast<QWidget *>(o), [](auto *e) { return e->document(); }) : nullptr; };
    h.inSight = [](const QObject *o) {
        const auto *w = static_cast<const QWidget *>(o);
        return w->isVisible() && w->isEnabled();
    };
    h.toWindow = [](QObject *o, const QRectF &r) {
        auto *w = static_cast<QWidget *>(o);
        if (auto *a = qobject_cast<QAbstractScrollArea *>(w))
            w = a->viewport();
        return r.translated(w->mapTo(w->window(), QPoint(0, 0)));
    };
    h.dark = [] { return theme().dark; };
    h.accent = [] { return theme().accent; };
    h.font = [] { return uiFont(13, QFont::Normal); };
    h.focused = attach;
    if (Typing *t = Typing::install(h))
        qApp->installEventFilter(new SpellMenu(t));
}

void shelfui::setProse(QWidget *edit, bool smart, bool spelling)
{
    edit->setProperty("smartText", smart);
    edit->setProperty("spellCheck", spelling);
    attach(edit);
    typingDocumentChanged(edit);
}

void shelfui::typingDocumentChanged(QWidget *edit)
{
    if (SpellMarks *m = SpellMarks::of(edit))
        m->documentChanged();
}

// The shell's panel, as from the Edit menu, with the text going along (nothing is copied for it) and a way back into its place.
void shelfui::addJarvis(QMenu *menu, QWidget *edit)
{
    const auto chosen = [edit] { return with(edit, [](auto *t) { return t->textCursor(); }); };
    if (chosen().selection().toPlainText().trimmed().isEmpty())
        return;
    menu->addSeparator();
    QObject::connect(menu->addAction(QObject::tr("Write with Jarvis…")), &QAction::triggered, edit, [edit, chosen] {
        const QTextCursor c = chosen();
        TextBridge::writeFromField(edit, c.selection().toPlainText(), c.selectionStart(), c.selectionEnd());
    });
}

bool shelfui::addSpelling(QMenu *menu, QWidget *edit, const QPoint &pos)
{
    SpellMarks *marks = SpellMarks::of(edit);
    if (!marks)
        return false;
    const QTextCursor at = with(edit, [&](auto *e) { return e->cursorForPosition(pos); });
    const SpellMarks::Word word = marks->wordAt(at.position());
    if (word.position < 0)
        return false;
    QTextCursor c(at.document());
    c.setPosition(word.position);
    const QRect a = with(edit, [&](auto *e) { return e->cursorRect(c); });
    c.setPosition(word.position + word.length, QTextCursor::KeepAnchor);
    const QRect z = with(edit, [&](auto *e) { return e->cursorRect(c); });
    if (pos.y() < a.top() || pos.y() > z.bottom() || (a.top() == z.top() && (pos.x() < a.left() - 2 || pos.x() > z.right() + 2)))   // beside or below the text
        return false;
    with(edit, [&](auto *e) { e->setTextCursor(c); });   // the word is chosen, as on macOS
    QAction *before = menu->actions().value(0);
    const auto add = [&](const QString &text, auto &&slot) {
        QString shown = text;
        auto *act = new QAction(shown.replace(u'&', u"&&"_s), menu);
        QObject::connect(act, &QAction::triggered, marks, slot);
        menu->insertAction(before, act);
        return act;
    };
    const QStringList guesses = Speller::instance()->suggestions(word.text);
    for (const QString &g : guesses)
        add(g, [marks, word, g] { marks->replace(word, g); });
    if (guesses.isEmpty())
        add(QObject::tr("No Guesses Found"), [] {})->setEnabled(false);
    menu->insertSeparator(before);
    add(QObject::tr("Ignore Spelling"), [marks, word] { marks->ignore(word.text); });
    add(QObject::tr("Learn Spelling"), [word] { Speller::instance()->learn(word.text); });
    menu->insertSeparator(before);
    return true;
}
