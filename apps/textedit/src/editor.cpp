#include "editor.h"
#include "document.h"
#include "fileurls.h"
#include "rtf.h"
#include "overlayscroll.h"
#include "theme.h"
#include "uifont.h"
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
#include <QTextList>
#include <QTextTable>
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
    const QList<QUrl> urls = FileUrls::read(source);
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

// ---- lists
QList<QTextBlock> RichEdit::selectedBlocks() const
{
    const QTextCursor c = textCursor();
    QList<QTextBlock> out;
    for (QTextBlock b = document()->findBlock(c.selectionStart()); b.isValid() && (out.isEmpty() || b.position() < c.selectionEnd()); b = b.next()) out << b;
    return out;
}

// What belonged to its old place in a list goes: the indents and stops a file had for it
static void plainParagraph(const QTextBlock &b)
{
    QTextBlockFormat f = b.blockFormat();
    f.setIndent(0);
    for (const int p : {int(QTextFormat::ObjectIndex), int(Rtf::ListFirst), int(QTextFormat::TabPositions), int(QTextFormat::BlockLeftMargin), int(QTextFormat::TextIndent)}) f.clearProperty(p);
    QTextCursor(b).setBlockFormat(f);
}

void RichEdit::setList(QTextListFormat::Style style, const QString &suffix)
{
    if (isReadOnly()) return;
    QTextCursor edit = textCursor();
    edit.beginEditBlock();
    QHash<int, QTextList *> made;                      // by level: a list inside the list stays inside
    for (const QTextBlock &b : selectedBlocks()) {
        const int level = b.textList() ? b.textList()->format().indent() : 1;
        plainParagraph(b);
        if (style == QTextListFormat::ListStyleUndefined) continue;
        if (QTextList *l = made.value(level)) { l->add(b); continue; }
        QTextListFormat f;
        f.setStyle(style);
        f.setIndent(level);
        if (!suffix.isEmpty()) f.setNumberSuffix(suffix);
        made.insert(level, QTextCursor(b).createList(f));
    }
    edit.endEditBlock();
}

void RichEdit::moveItems(int by)
{
    QTextCursor edit = textCursor();
    edit.beginEditBlock();
    for (const QTextBlock &b : selectedBlocks()) {
        if (!b.textList()) continue;
        QTextListFormat f = b.textList()->format();
        const int level = f.indent() + by;
        if (level > 9) continue;
        plainParagraph(b);
        if (level < 1) continue;
        QTextList *into = nullptr;                     // the list of that level it follows
        for (QTextBlock above = b.previous(); above.isValid() && above.textList() && above.textList()->format().indent() >= level; above = above.previous())
            if (above.textList()->format().indent() == level) { into = above.textList(); break; }
        if (into) { into->add(b); continue; }
        f.setIndent(level);
        f.setStart(1);
        QTextCursor(b).createList(f);
    }
    edit.endEditBlock();
}

void RichEdit::keyPressEvent(QKeyEvent *e)
{
    const auto mods = e->modifiers() & ~Qt::KeypadModifier;
    const QTextCursor c = textCursor();
    if (!isReadOnly() && !(mods & ~Qt::ShiftModifier)) {
        const int by = e->key() == Qt::Key_Backtab || (e->key() == Qt::Key_Tab && mods) ? -1 : e->key() == Qt::Key_Tab ? 1 : 0;
        if (by && c.currentTable() && stepCell(by)) return;
        if (by && c.currentList() && (c.hasSelection() || c.atBlockStart() || by < 0)) { moveItems(by); return; }
        if ((e->key() == Qt::Key_Return || e->key() == Qt::Key_Enter) && !mods && c.currentList() && c.block().length() == 1) { moveItems(-1); return; }   // Return in an empty item ends its list
    }
    QTextEdit::keyPressEvent(e);
}

// ---- tables
void RichEdit::insertTable(int rows, int columns)
{
    if (isReadOnly() || textCursor().currentTable()) return;   // one in another can't be saved
    QTextCursor c = textCursor();
    Rtf::insertTable(c, rows, columns);
    setTextCursor(c);
    ensureCursorVisible();
}

RichEdit::Cells RichEdit::selectedCells(const QTextTable *t) const
{
    Cells s{0, 0, 0, 0};
    const QTextCursor c = textCursor();
    c.selectedTableCells(&s.row, &s.rows, &s.column, &s.columns);
    if (s.row >= 0 && s.rows > 0) return s;
    const QTextTableCell cell = t->cellAt(c);
    return {cell.row(), cell.rowSpan(), cell.column(), cell.columnSpan()};
}

bool RichEdit::stepCell(int by)
{
    QTextTable *t = textCursor().currentTable();
    QTextTableCell cell = t->cellAt(textCursor());
    int at = cell.row() * t->columns() + cell.column();
    while (true) {
        at += by;
        if (at < 0) return true;
        if (at >= t->rows() * t->columns()) {          // Tab in the last cell: one row more
            const int row = t->rows();
            QTextCursor edit = textCursor();
            edit.beginEditBlock();
            t->appendRows(1);
            Rtf::dressCells(t);
            edit.endEditBlock();
            at = row * t->columns();
        }
        cell = t->cellAt(at / t->columns(), at % t->columns());
        if (cell.row() * t->columns() + cell.column() == at && !cell.format().boolProperty(Rtf::NoCell)) break;
    }
    QTextCursor c = cell.firstCursorPosition();
    c.setPosition(cell.lastPosition(), QTextCursor::KeepAnchor);
    setTextCursor(c);
    ensureCursorVisible();
    return true;
}

void RichEdit::addRows(bool below)
{
    QTextTable *t = textCursor().currentTable();
    if (!t || isReadOnly()) return;
    const Cells s = selectedCells(t);
    QTextCursor edit = textCursor();
    edit.beginEditBlock();
    t->insertRows(below ? s.row + s.rows : s.row, s.rows);
    Rtf::dressCells(t);
    edit.endEditBlock();
}

void RichEdit::addColumns(bool after)
{
    QTextTable *t = textCursor().currentTable();
    if (!t || isReadOnly()) return;
    const Cells s = selectedCells(t);
    QTextCursor edit = textCursor();
    edit.beginEditBlock();
    t->insertColumns(after ? s.column + s.columns : s.column, s.columns);
    Rtf::dressCells(t);
    Rtf::evenColumns(t);
    edit.endEditBlock();
}

void RichEdit::removeRows()
{
    QTextTable *t = textCursor().currentTable();
    if (!t || isReadOnly()) return;
    const Cells s = selectedCells(t);
    const bool all = s.rows >= t->rows();
    t->removeRows(s.row, s.rows);
    if (!all) setTextCursor(t->cellAt(std::min(s.row, t->rows() - 1), s.column).firstCursorPosition());
}

void RichEdit::removeColumns()
{
    QTextTable *t = textCursor().currentTable();
    if (!t || isReadOnly()) return;
    const Cells s = selectedCells(t);
    const bool all = s.columns >= t->columns();
    QTextCursor edit = textCursor();
    edit.beginEditBlock();
    t->removeColumns(s.column, s.columns);
    if (!all) Rtf::evenColumns(t);
    edit.endEditBlock();
    if (!all) setTextCursor(t->cellAt(s.row, std::min(s.column, t->columns() - 1)).firstCursorPosition());
}

void RichEdit::removeTable()
{
    if (QTextTable *t = textCursor().currentTable(); t && !isReadOnly()) t->removeRows(0, t->rows());
}

void RichEdit::mergeCells()
{
    QTextTable *t = textCursor().currentTable();
    if (!t || isReadOnly()) return;
    const Cells s = selectedCells(t);
    t->mergeCells(s.row, s.column, s.rows, s.columns);
}

void RichEdit::splitCell()
{
    QTextTable *t = textCursor().currentTable();
    if (!t || isReadOnly()) return;
    const QTextTableCell c = t->cellAt(textCursor());
    if (c.rowSpan() > 1 || c.columnSpan() > 1) t->splitCell(c.row(), c.column(), 1, 1);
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
    m_plain->setCursorWidth(2);
    m_rich->setCursorWidth(2);
    for (QAbstractScrollArea *a : {static_cast<QAbstractScrollArea *>(m_plain), static_cast<QAbstractScrollArea *>(m_rich)}) {
        installScroll(a);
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
            addJarvis(&menu, a);
            menu.exec(a->mapToGlobal(pos));
        });
        connect(a->verticalScrollBar(), &QScrollBar::valueChanged, this, &Editor::markMatches);
    }
    connect(ShelfKit::UiFont::instance(), &ShelfKit::UiFont::changed, this, [this] { setPlainSize(m_size); });
    connect(m_plain, &QPlainTextEdit::cursorPositionChanged, this, &Editor::cursorMoved);
    connect(m_rich, &QTextEdit::cursorPositionChanged, this, [this] {
        // in an empty cell Qt hands out the cell's looks (padding, background) for the text to come
        if (const QTextCharFormat f = m_rich->currentCharFormat(); f.hasProperty(Rtf::CellWords) || f.hasProperty(Rtf::NoCell)) m_rich->setCurrentCharFormat(Rtf::typing(f));
        Q_EMIT cursorMoved();
    });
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
    f.setFamilies(ShelfKit::UiFont::code(QString::fromLatin1(t::fontFamilyMono)) + QStringList{QFontDatabase::systemFont(QFontDatabase::FixedFont).family()});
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
        p.setColor(QPalette::Highlight, th.highlight);
        p.setColor(QPalette::HighlightedText, th.label);
        p.setColor(QPalette::Accent, th.accent);
        p.setColor(QPalette::Link, th.accent);
        a->setPalette(p);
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
