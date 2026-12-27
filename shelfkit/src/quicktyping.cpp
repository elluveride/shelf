#include "quicktyping.h"
#include "spellmarks.h"
#include "textbridge.h"
#include "textinputsettings.h"
#include "typing.h"

#include <QGuiApplication>
#include <QMouseEvent>
#include <QQmlEngine>
#include <QQuickPaintedItem>
#include <QQuickTextDocument>
#include <QQuickWindow>
#include <QStyleHints>

#include <private/qquicktextedit_p.h>

using namespace Qt::StringLiterals;

namespace
{
// ShelfKit's tokens as the field's own engine has them: Spotlight is dark on a light desktop
QObject *tokens()
{
    auto *w = qobject_cast<QQuickWindow *>(QGuiApplication::focusWindow());
    QObject *from = w && w->activeFocusItem() ? w->activeFocusItem() : nullptr;
    QQmlEngine *e = from ? qmlEngine(from) : nullptr;
    return e ? e->singletonInstance<QObject *>("ShelfKit", "Tokens") : nullptr;
}

bool dark()
{
    const QObject *t = tokens();
    return t ? t->property("dark").toBool() : QGuiApplication::styleHints()->colorScheme() == Qt::ColorScheme::Dark;
}

// The dots under misspelt words, over the part of the text in sight. Moves with the text it is in.
class SpellLines : public QQuickPaintedItem
{
public:
    explicit SpellLines(QQuickTextEdit *edit) : QQuickPaintedItem(edit), m_edit(edit)
    {
        setObjectName(u"spellLines"_s);
        SpellMarks::View v;
        v.document = [edit] { return edit->textDocument()->textDocument(); };
        v.visible = [this] {
            const QRectF r = seen();
            return std::pair(m_edit->positionAt(r.left(), r.top()), m_edit->positionAt(r.right(), r.bottom()));
        };
        v.caretAt = [edit](int p) { return edit->positionToRectangle(p); };
        v.caret = [edit] { return edit->cursorPosition(); };
        v.wanted = [edit] {
            const QVariant own = edit->property("spellCheck");
            return edit->isVisible() && !edit->isReadOnly() && !(edit->inputMethodHints() & (Qt::ImhSensitiveData | Qt::ImhHiddenText)) && (!own.isValid() || own.toBool());
        };
        v.repaint = [this] { place(); };
        m_marks = new SpellMarks(std::move(v), edit);
        connect(edit, &QQuickTextEdit::cursorPositionChanged, m_marks, &SpellMarks::caretMoved);
        connect(edit, &QQuickTextEdit::readOnlyChanged, m_marks, &SpellMarks::viewMoved);
        connect(edit, &QQuickTextEdit::contentSizeChanged, m_marks, &SpellMarks::viewMoved);
        connect(edit, &QQuickItem::visibleChanged, m_marks, &SpellMarks::viewMoved);
        connect(edit, &QQuickTextEdit::textChanged, this, &SpellLines::place);
        for (const QQuickItem *p = edit->parentItem(); p; p = p->parentItem())
            if (p->inherits("QQuickFlickable"))
                for (const char *s : {SIGNAL(contentYChanged()), SIGNAL(contentXChanged()), SIGNAL(heightChanged()), SIGNAL(widthChanged())})
                    connect(p, s, &m_moved, SLOT(start()));
        m_moved.setSingleShot(true);   // the signals come before the text has moved
        connect(&m_moved, &QTimer::timeout, this, &SpellLines::place);
        connect(this, &QQuickItem::windowChanged, m_marks, &SpellMarks::viewMoved);
        place();
    }

    void paint(QPainter *p) override
    {
        p->translate(-position());
        m_marks->paint(p, dark());
    }

protected:
    void updatePolish() override
    {
        const QRectF r = seen();
        if (r.isEmpty())
            return;
        if (r != QRectF(position(), size())) {
            setPosition(r.topLeft());
            setSize(r.size());
            m_marks->viewMoved();
        }
    }

private:
    void place()
    {
        polish();
        update();
    }
    QRectF seen() const
    {
        QRectF r = m_edit->mapRectToScene(QRectF(0, 0, m_edit->width(), std::max(m_edit->height(), m_edit->contentHeight())));
        for (const QQuickItem *p = m_edit->parentItem(); p; p = p->parentItem())
            if (p->clip())
                r &= p->mapRectToScene(QRectF(0, 0, p->width(), p->height()));
        if (m_edit->window())
            r &= QRectF(0, 0, m_edit->window()->width(), m_edit->window()->height());
        return m_edit->mapRectFromScene(r).toAlignedRect();
    }
    QQuickTextEdit *m_edit;
    SpellMarks *m_marks;
    QTimer m_moved;
};

// A right click on a misspelt word: what it could be. Other right clicks are the app's.
class SpellMenu : public QObject
{
public:
    using QObject::QObject;
    bool eventFilter(QObject *o, QEvent *e) override
    {
        if (e->type() != QEvent::MouseButtonPress || static_cast<QMouseEvent *>(e)->button() != Qt::RightButton)
            return false;
        auto *w = qobject_cast<QQuickWindow *>(o);
        auto *edit = w ? qobject_cast<QQuickTextEdit *>(w->activeFocusItem()) : nullptr;
        SpellMarks *marks = edit ? SpellMarks::of(edit) : nullptr;
        if (!marks)
            return false;
        const QPointF at = edit->mapFromScene(static_cast<QMouseEvent *>(e)->position());
        if (!edit->contains(at))
            return false;
        const SpellMarks::Word word = marks->wordAt(edit->positionAt(at.x(), at.y()));
        if (word.position < 0)
            return false;
        const QRectF a = edit->positionToRectangle(word.position), z = edit->positionToRectangle(word.position + word.length);
        if (at.x() < a.left() - 2 || at.x() > z.right() + 2 || at.y() < a.top() || at.y() > z.bottom())   // beside or below the text
            return false;
        edit->select(word.position, word.position + word.length);
        QStringList items = Speller::instance()->suggestions(word.text);
        const int guesses = int(items.size());
        if (!guesses)
            items << tr("No Guesses Found");
        const int ignore = int(items.size());
        items << tr("Ignore Spelling") << tr("Learn Spelling");
        Typing::instance()->showList(w, edit->mapRectToScene(a.united(z)), items, ignore, [marks = QPointer(marks), word, items, guesses, ignore](int i) {
            if (!marks)
                return;
            if (i < guesses)
                marks->replace(word, items.at(i));
            else if (i == ignore)
                marks->ignore(word.text);
            else if (i == ignore + 1)
                Speller::instance()->learn(word.text);
        });
        return true;
    }
};
}

void installQuickTyping()
{
    Typing::Host h;
    h.document = [](QObject *o) -> QTextDocument * {
        auto *e = qobject_cast<QQuickTextEdit *>(o);
        return e ? e->textDocument()->textDocument() : nullptr;
    };
    h.toWindow = [](QObject *o, const QRectF &r) {
        auto *i = qobject_cast<QQuickItem *>(o);
        return i ? i->mapRectToScene(r) : r;
    };
    h.dark = dark;
    h.accent = [] {
        const QObject *t = tokens();
        return t ? t->property("accent").value<QColor>() : QColor(0, 122, 255);
    };
    h.font = [] {
        const QObject *t = tokens();
        return t ? t->property("bodyFont").value<QFont>() : QGuiApplication::font();
    };
    h.focused = [](QObject *o) {
        if (auto *e = qobject_cast<QQuickTextEdit *>(o); e && !e->isReadOnly() && !SpellMarks::of(e))
            new SpellLines(e);
    };
    if (Typing *t = Typing::install(h))
        qApp->installEventFilter(new SpellMenu(t));
}

QObject *ShelfKit::textField()
{
    QObject *now = QGuiApplication::focusObject();
    return Typing::isText(now) ? now : nullptr;
}
bool ShelfKit::isSecretField(QObject *field) { return field && Typing::isSecret(field); }
QRectF ShelfKit::caretInWindow(QObject *field) { return field && Typing::instance() ? Typing::instance()->caretInWindow(field) : QRectF(); }
ShelfKit::TextResult ShelfKit::insertText(QObject *field, const QString &text) { return TextResult(TextBridge::insert(field, text)); }

TextBehavior::TextBehavior(QObject *parent) : QObject(parent)
{
    connect(TextInputSettings::instance(), &TextInputSettings::changed, this, &TextBehavior::changed);
}
bool TextBehavior::accents() const { return TextInputSettings::instance()->on(TextInputSettings::Accents); }
bool TextBehavior::spelling() const { return TextInputSettings::instance()->on(TextInputSettings::Spelling); }
bool TextBehavior::smartQuotes() const { return TextInputSettings::instance()->on(TextInputSettings::SmartQuotes); }
bool TextBehavior::capitals() const { return TextInputSettings::instance()->on(TextInputSettings::Capitals); }
QString TextBehavior::spellingLanguage() const { return Speller::languageName(); }
void TextBehavior::setAccents(bool on) { TextInputSettings::instance()->set(TextInputSettings::Accents, on); }
void TextBehavior::setSpelling(bool on) { TextInputSettings::instance()->set(TextInputSettings::Spelling, on); }
void TextBehavior::setSmartQuotes(bool on) { TextInputSettings::instance()->set(TextInputSettings::SmartQuotes, on); }
void TextBehavior::setCapitals(bool on) { TextInputSettings::instance()->set(TextInputSettings::Capitals, on); }
