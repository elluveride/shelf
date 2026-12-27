#include "editor.h"
#include "document.h"
#include "rtf.h"
#include "theme.h"
#include "typing.h"
#include "widgettyping.h"

#include <QClipboard>
#include <QFile>
#include <QFileInfo>
#include <QFontDatabase>
#include <QGuiApplication>
#include <QKeyEvent>
#include <QMenu>
#include <QMimeData>
#include <QScrollBar>
#include <QStackedLayout>
#include <QTextBlock>
#include <QTextDocumentFragment>
#include <QUrl>

using namespace Qt::StringLiterals;
using namespace shelfui;

static constexpr qint64 kLargestPicture = 64 << 20;
static const QString kRtfMime = u"text/rtf"_s, kRtfMime2 = u"application/rtf"_s;

void PlainEdit::keyPressEvent(QKeyEvent *e)
{
    // Shift+Return would put U+2028 into the file, which other programs don't take for a new line
    if ((e->key() == Qt::Key_Return || e->key() == Qt::Key_Enter) && e->modifiers() & Qt::ShiftModifier) {
        QKeyEvent plain(e->type(), e->key(), e->modifiers() & ~Qt::ShiftModifier, e->text());
        QPlainTextEdit::keyPressEvent(&plain);
        return;
    }
    QPlainTextEdit::keyPressEvent(e);
}

bool RichEdit::canInsertFromMimeData(const QMimeData *source) const
{
    return source->hasImage() || source->hasText() || source->hasHtml() || source->hasFormat(kRtfMime) || source->hasFormat(kRtfMime2);
}

void RichEdit::insertFromMimeData(const QMimeData *source)
{
    if (isReadOnly()) return;
    // picture files, dropped or copied in Finder; a copied picture that comes without words
    QList<QTextImageFormat> pictures;
    const QList<QUrl> urls = source->urls();
    for (const QUrl &u : urls) {
        const QFileInfo fi(u.toLocalFile());
        QFile f(fi.filePath());
        if (!u.isLocalFile() || !fi.isFile() || fi.size() > kLargestPicture || !f.open(QIODevice::ReadOnly)) break;
        const QTextImageFormat p = Rtf::picture(f.readAll(), widestPicture());
        if (!p.isValid() || p.name().isEmpty()) break;
        pictures.append(p);
    }
    if (pictures.size() != urls.size()) pictures.clear();
    if (urls.isEmpty() && source->hasImage() && !source->hasFormat(kRtfMime) && !source->hasFormat(kRtfMime2) && source->text().trimmed().isEmpty()) {
        QTextImageFormat p;
        if (source->hasFormat(u"image/png"_s)) p = Rtf::picture(source->data(u"image/png"_s), widestPicture());
        if (p.name().isEmpty()) p = Rtf::picture(qvariant_cast<QImage>(source->imageData()), widestPicture());
        if (!p.name().isEmpty()) pictures.append(p);
    }
    if (!pictures.isEmpty()) {
        for (const QTextImageFormat &p : std::as_const(pictures)) insertPicture(p);
        return;
    }
    QTextDocument in;
    const qreal scale = Document::pointScale();
    QByteArray rtf = source->data(source->hasFormat(kRtfMime) ? kRtfMime : kRtfMime2);
    bool ok = Rtf::isRtf(rtf) && Rtf::read(rtf, &in, scale).ok;
    if (!ok && source->hasHtml()) {
        // through RTF: whatever couldn't be saved falls away here, where one sees it, and not in the file later
        QTextDocument html;
        html.setDefaultFont(document()->defaultFont());
        html.setHtml(source->html());
        ok = Rtf::read(Rtf::write(&html, scale), &in, scale).ok;
    }
    QTextCursor c = textCursor();
    if (ok) {
        QTextCursor all(&in);
        all.select(QTextCursor::Document);
        c.insertFragment(all.selection());
    } else {
        c.insertText(source->text(), c.charFormat());
    }
    setTextCursor(c);
    ensureCursorVisible();
}

// what a page is wide between one-inch margins, so a photo isn't cut off in print
qreal RichEdit::widestPicture() { return 468; }

void RichEdit::insertPicture(const QTextImageFormat &f)
{
    QTextCursor c = textCursor();
    const QTextCharFormat text = c.charFormat().isImageFormat() ? QTextCharFormat() : c.charFormat();
    c.beginEditBlock();
    c.insertText(QString(QChar::ObjectReplacementCharacter), f);
    c.endEditBlock();
    setTextCursor(c);
    if (text.isValid()) setCurrentCharFormat(text);   // typing goes on as text, not as part of the picture
    ensureCursorVisible();
}

QMimeData *RichEdit::createMimeDataFromSelection() const
{
    QMimeData *m = QTextEdit::createMimeDataFromSelection();
    QTextDocument out;
    QTextCursor(&out).insertFragment(textCursor().selection());
    m->setData(kRtfMime, Rtf::write(&out, Document::pointScale()));
    return m;
}

void RichEdit::pasteMatchingStyle()
{
    if (const QMimeData *m = QGuiApplication::clipboard()->mimeData(); m && m->hasText() && !isReadOnly()) {
        QTextCursor c = textCursor();
        c.insertText(m->text(), c.charFormat());
        setTextCursor(c);
    }
}

Editor::Editor(QWidget *parent)
    : QWidget(parent), m_plain(new PlainEdit), m_rich(new RichEdit), m_size(t::textedit_plainSize)
{
    auto *l = new QStackedLayout(this);
    l->setContentsMargins(0, 0, 0, 0);
    l->addWidget(m_plain);
    l->addWidget(m_rich);
    m_plain->setObjectName(u"plain"_s);
    m_rich->setObjectName(u"rich"_s);
    m_plain->setFrameShape(QFrame::NoFrame);
    m_rich->setFrameShape(QFrame::NoFrame);
    m_rich->setTabStopDistance(28);
    m_plain->setCursorWidth(2);
    m_rich->setCursorWidth(2);
    for (QAbstractScrollArea *a : {static_cast<QAbstractScrollArea *>(m_plain), static_cast<QAbstractScrollArea *>(m_rich)}) {
        a->installEventFilter(this);
        a->setAccessibleName(tr("Document"));
        a->setContextMenuPolicy(Qt::CustomContextMenu);
        connect(a, &QWidget::customContextMenuRequested, this, [this, a](const QPoint &pos) {
            QMenu menu(this);
            styleMenu(&menu);
            if (!m_readOnly) addSpelling(&menu, a, pos);
            const bool sel = cursor().hasSelection();
            menu.addAction(tr("Cut"), this, &Editor::cut)->setEnabled(sel && !m_readOnly);
            menu.addAction(tr("Copy"), this, &Editor::copy)->setEnabled(sel);
            menu.addAction(tr("Paste"), this, &Editor::paste)->setEnabled(!m_readOnly);
            menu.addSeparator();
            menu.addAction(tr("Select All"), this, &Editor::selectAll);
            menu.exec(a->mapToGlobal(pos));
        });
        connect(a->verticalScrollBar(), &QScrollBar::valueChanged, this, &Editor::markMatches);
    }
    connect(m_plain, &QPlainTextEdit::cursorPositionChanged, this, &Editor::cursorMoved);
    connect(m_rich, &QTextEdit::cursorPositionChanged, this, &Editor::cursorMoved);
    connect(m_plain, &QPlainTextEdit::textChanged, this, &Editor::markMatches);
    connect(m_rich, &QTextEdit::textChanged, this, &Editor::markMatches);
}

void Editor::setDocument(Document *doc)
{
    m_doc = doc;
    m_isRich = doc->kind() == Document::Kind::Rich;
    const bool edited = doc->text()->isModified();
    if (m_isRich) {
        m_rich->setDocument(doc->text());
        if (doc->isEmpty()) {
            QTextCharFormat f;
            f.setFontFamilies({u"Helvetica"_s});
            f.setFontPointSize(t::textedit_richSize * Document::pointScale());
            m_rich->setCurrentCharFormat(f);
        }
    } else {
        m_plain->setDocument(doc->text());
        setPlainSize(m_size);
    }
    static_cast<QStackedLayout *>(layout())->setCurrentWidget(area());
    setFocusProxy(area());
    setWrap(m_wrap);
    applyTheme();
    updateProse();
    connect(doc, &Document::stateChanged, this, &Editor::updateProse, Qt::UniqueConnection);   // saved under another name
    if (doc->text()->isModified() != edited) doc->text()->setModified(edited);   // showing it is not editing it
}

// Letters and notes get curly quotes, capitals and spelling; code and settings must come out as they were typed. So for plain
// text only what is called .txt, or has no name yet, and not the .txt files that programs read.
bool Editor::isProse(const Document &doc)
{
    if (doc.kind() == Document::Kind::Rich) return true;
    const QFileInfo f(doc.path().isEmpty() ? doc.suggestedName() : doc.path());
    if (f.fileName().isEmpty()) return true;
    const QString name = f.fileName().toLower(), ending = f.suffix().toLower();
    if (ending != u"txt" && ending != u"text") return false;
    for (const char *k : {"cmakelists", "requirements", "constraints", "robots", "humans", "security", "ads", "cmdline", "config"})
        if (name.startsWith(QLatin1StringView(k))) return false;
    const QString first = doc.text()->firstBlock().text();
    return !first.startsWith(u"#!") && !first.startsWith(u"<?");
}

void Editor::updateProse()
{
    if (!m_doc) return;
    const bool prose = isProse(*m_doc);
    setProse(area(), prose && m_doc->format().encoding != TextCodec::Encoding::Latin1, prose);   // Latin 1 has no curly quotes
}

QAbstractScrollArea *Editor::area() const { return m_isRich ? static_cast<QAbstractScrollArea *>(m_rich) : m_plain; }
QTextCursor Editor::cursor() const { return m_isRich ? m_rich->textCursor() : m_plain->textCursor(); }

void Editor::setCursor(const QTextCursor &c)
{
    if (m_isRich) {
        m_rich->setTextCursor(c);
        m_rich->ensureCursorVisible();
    } else {
        m_plain->setTextCursor(c);
        m_plain->ensureCursorVisible();
    }
}

void Editor::setReadOnly(bool on)
{
    m_readOnly = on;
    // still selectable and walkable with the keyboard
    const auto flags = on ? Qt::TextSelectableByMouse | Qt::TextSelectableByKeyboard : Qt::TextEditorInteraction;
    m_plain->setTextInteractionFlags(flags);
    m_rich->setTextInteractionFlags(flags);
}

void Editor::setWrap(bool on)
{
    m_wrap = on;
    m_plain->setLineWrapMode(on ? QPlainTextEdit::WidgetWidth : QPlainTextEdit::NoWrap);
    m_rich->setLineWrapMode(on ? QTextEdit::WidgetWidth : QTextEdit::NoWrap);
    m_plain->setWordWrapMode(QTextOption::WrapAtWordBoundaryOrAnywhere);
    m_rich->setWordWrapMode(QTextOption::WrapAtWordBoundaryOrAnywhere);
}

void Editor::setPlainSize(qreal px)
{
    m_size = std::clamp(px, 6.0, 96.0);
    if (m_isRich) return;
    QFont f;
    f.setFamilies({QString::fromLatin1(t::fontFamilyMono), QFontDatabase::systemFont(QFontDatabase::FixedFont).family()});
    f.setPixelSize(qRound(m_size));
    f.setStyleHint(QFont::Monospace);
    m_plain->setFont(f);
    m_plain->document()->setDefaultFont(f);
    m_plain->setTabStopDistance(QFontMetricsF(f).horizontalAdvance(u' ') * 4);
}

void Editor::applyTheme()
{
    const Theme &th = theme();
    const QColor page = qc(th.dark ? t::textedit_page_dark : t::textedit_page_light);
    for (QAbstractScrollArea *a : {static_cast<QAbstractScrollArea *>(m_plain), static_cast<QAbstractScrollArea *>(m_rich)}) {
        QPalette p = a->palette();
        p.setColor(QPalette::Base, page);
        p.setColor(QPalette::Text, th.label);
        QColor sel = th.accent;
        sel.setAlphaF(th.dark ? 0.45f : 0.28f);
        p.setColor(QPalette::Highlight, sel);
        p.setColor(QPalette::HighlightedText, th.label);
        p.setColor(QPalette::Accent, th.accent);
        p.setColor(QPalette::Link, th.accent);
        a->setPalette(p);
        // on the bars only: a new style sheet on the text view brings back an earlier palette, and the page stayed dark in Light Mode
        a->verticalScrollBar()->setStyleSheet(scrollBarCss());
        a->horizontalScrollBar()->setStyleSheet(scrollBarCss());
    }
    markMatches();
}

void Editor::undo()
{
    if (m_readOnly) return;
    const int caret = m_doc ? Typing::caretBeforeChange(m_doc->text()) : -1;
    m_isRich ? m_rich->undo() : m_plain->undo();
    if (caret >= 0 && caret < m_doc->text()->characterCount()) {
        QTextCursor c(m_doc->text());
        c.setPosition(caret);
        setCursor(c);
    }
}
void Editor::redo() { if (!m_readOnly) m_isRich ? m_rich->redo() : m_plain->redo(); }
void Editor::cut() { if (m_readOnly) Q_EMIT editRefused(); else m_isRich ? m_rich->cut() : m_plain->cut(); }
void Editor::copy() { m_isRich ? m_rich->copy() : m_plain->copy(); }
void Editor::paste() { if (m_readOnly) Q_EMIT editRefused(); else m_isRich ? m_rich->paste() : m_plain->paste(); }
void Editor::pasteMatchingStyle() { if (m_readOnly) Q_EMIT editRefused(); else if (m_isRich) m_rich->pasteMatchingStyle(); else m_plain->paste(); }
void Editor::selectAll() { m_isRich ? m_rich->selectAll() : m_plain->selectAll(); }

bool Editor::eventFilter(QObject *o, QEvent *e)
{
    if (m_readOnly && e->type() == QEvent::KeyPress) {
        const auto *k = static_cast<QKeyEvent *>(e);
        const QString text = k->text();
        const bool types = !(k->modifiers() & (Qt::ControlModifier | Qt::MetaModifier | Qt::AltModifier)) && !text.isEmpty()
            && (text.at(0).isPrint() || k->key() == Qt::Key_Return || k->key() == Qt::Key_Enter || k->key() == Qt::Key_Backspace || k->key() == Qt::Key_Delete || k->key() == Qt::Key_Tab);
        if (types) {
            Q_EMIT editRefused();
            return true;
        }
    }
    return QWidget::eventFilter(o, e);
}

// ---------------------------------------------------------------- find and replace
static QTextDocument::FindFlags qtFlags(int f)
{
    QTextDocument::FindFlags out;
    if (f & Editor::MatchCase) out |= QTextDocument::FindCaseSensitively;
    if (f & Editor::WholeWords) out |= QTextDocument::FindWholeWords;
    if (f & Editor::Backward) out |= QTextDocument::FindBackward;
    return out;
}

void Editor::setHighlighted(const QString &text, int flags)
{
    m_find = text;
    m_findFlags = flags & ~Backward;
    markMatches();
}

void Editor::markMatches()
{
    if (!m_doc) return;
    QList<QTextEdit::ExtraSelection> marks;
    if (!m_find.isEmpty()) {
        const QRect r = area()->viewport()->rect();
        const auto at = [&](const QPoint &p) { return m_isRich ? m_rich->cursorForPosition(p) : m_plain->cursorForPosition(p); };
        const int from = at(r.topLeft()).block().position(), to = at(r.bottomRight()).position();
        QTextCursor c(m_doc->text());
        c.setPosition(from);
        const Theme &th = theme();
        QTextCharFormat f;
        f.setBackground(qc(th.dark ? t::textedit_match_dark : t::textedit_match_light));
        while (marks.size() < 2000) {
            c = m_doc->text()->find(m_find, c, qtFlags(m_findFlags));
            if (c.isNull() || c.selectionStart() > to) break;
            marks.append({c, f});
        }
    }
    m_isRich ? m_rich->setExtraSelections(marks) : m_plain->setExtraSelections(marks);
}

bool Editor::find(const QString &text, int flags, bool fromStart)
{
    if (text.isEmpty()) return false;
    QTextCursor c = cursor();
    if (fromStart) c.setPosition(c.selectionStart());
    QTextDocument *d = m_doc->text();
    QTextCursor hit = d->find(text, c, qtFlags(flags));
    if (hit.isNull()) {   // around the end
        QTextCursor edge(d);
        if (flags & Backward) edge.movePosition(QTextCursor::End);
        hit = d->find(text, edge, qtFlags(flags));
    }
    if (hit.isNull()) return false;
    setCursor(hit);
    return true;
}

int Editor::replaceAll(const QString &text, const QString &with, int flags)
{
    if (text.isEmpty() || m_readOnly) return 0;
    QTextDocument *d = m_doc->text();
    int n = 0;
    QTextCursor edit(d);
    edit.beginEditBlock();   // one undo step
    QTextCursor c(d);
    while (!(c = d->find(text, c, qtFlags(flags & ~Backward))).isNull()) {
        c.insertText(with);  // the cursor ends up behind it: replacing "a" with "aa" ends
        ++n;
    }
    edit.endEditBlock();
    return n;
}
