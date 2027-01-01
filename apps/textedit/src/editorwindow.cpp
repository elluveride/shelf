#include "editorwindow.h"
#include "alert.h"
#include "app.h"
#include "bars.h"
#include "editor.h"
#include "doctabs.h"
#include "documenttitle.h"
#include "panelstyle.h"
#include "printsheet.h"
#include "rtf.h"
#include "theme.h"

#include <QDBusConnection>
#include <QDBusMessage>
#include <QDBusPendingCall>
#include <QAbstractTextDocumentLayout>
#include <QActionGroup>
#include <QCloseEvent>
#include <QDateTime>
#include <QDir>
#include <QFileDialog>
#include <QFileInfo>
#include <QHBoxLayout>
#include <QFormLayout>
#include <QMenuBar>
#include <QPainter>
#include <QPointer>
#include <QScrollBar>
#include <QSpinBox>
#include <QStackedWidget>
#include <QStandardPaths>
#include <QStyleHints>
#include <QTextBlock>
#include <QTextDocumentFragment>
#include <QTextList>
#include <QTextTable>
#include <QTimer>
#include <QVBoxLayout>

using namespace Qt::StringLiterals;
using namespace shelfui;
using Saved = Document::Saved;

EditorWindow::EditorWindow(Document *doc)
    : m_stack(new QStackedWidget), m_tabRow(new QWidget), m_tabs(new DocTabs), m_format(new FormatBar), m_ruler(new Ruler), m_find(new FindBar)
{
    setAttribute(Qt::WA_DeleteOnClose);
    resize(int(t::textedit_windowWidth), int(t::textedit_windowHeight));
    setMinimumSize(int(t::textedit_minWidth), int(t::textedit_minHeight));
    auto *w = new QWidget;
    auto *l = new QVBoxLayout(w);
    l->setContentsMargins(0, 0, 0, 0);
    l->setSpacing(0);
    auto *tabs = new QHBoxLayout(m_tabRow);
    tabs->setContentsMargins(0, 0, 0, 0);
    tabs->setSpacing(0);
    tabs->addWidget(m_tabs, 1);
    auto *plus = new TabGlyph(TabGlyph::Plus);
    plus->setObjectName(u"newTab"_s);
    connect(plus, &QAbstractButton::clicked, this, &EditorWindow::newTabRequested);
    tabs->addWidget(plus);
    m_tabRow->setFixedHeight(m_tabs->height());
    m_tabRow->hide();
    m_tabRow->setObjectName(u"tabRow"_s);
    l->addWidget(m_tabRow);
    l->addWidget(m_format);
    l->addWidget(m_ruler);
    l->addWidget(m_find);
    l->addWidget(m_stack, 1);
    m_find->hide();
    setCentralWidget(w);
    buildMenus();
    connect(m_tabs, &QTabBar::currentChanged, this, [this](int i) { if (!m_syncing) setCurrentTab(i); });
    connect(m_tabs, &DocTabs::closeClicked, this, &EditorWindow::closeTab);
    connect(m_tabs, &QTabBar::tabMoved, this, [this](int from, int to) {
        auto page = std::move(m_pages[from]);
        m_pages.erase(m_pages.begin() + from);
        m_pages.insert(m_pages.begin() + to, std::move(page));
    });
    connect(m_format, &FormatBar::changeText, this, &EditorWindow::mergeFormat);
    connect(m_format, &FormatBar::changeSize, this, [this](qreal s) { changeSizes([s](qreal) { return s; }); });
    connect(m_format, &FormatBar::clearText, this, [this](int property) {
        RichEdit *r = m_editor->rich();
        if (!r || m_doc->locked()) return;
        // clearing can't be merged: fragment by fragment
        QTextCursor c = r->textCursor();
        if (!c.hasSelection()) {
            QTextCharFormat f = r->currentCharFormat();
            f.clearProperty(property);
            r->setCurrentCharFormat(f);
        } else {
            const int from = c.selectionStart(), to = c.selectionEnd();
            c.beginEditBlock();
            for (int pos = from; pos < to;) {
                QTextCursor at(m_doc->text());
                at.setPosition(pos + 1);
                QTextCharFormat f = at.charFormat();
                int end = pos + 1;
                while (end < to) {
                    at.setPosition(end + 1);
                    if (at.charFormat() != f) break;
                    ++end;
                }
                at.setPosition(pos);
                at.setPosition(end, QTextCursor::KeepAnchor);
                f.clearProperty(property);
                at.setCharFormat(f);
                pos = end;
            }
            c.endEditBlock();
        }
        syncFormat();
        r->setFocus();
    });
    const auto block = [this](const QTextBlockFormat &f) {
        if (RichEdit *r = m_editor->rich(); r && !m_doc->locked()) {
            r->textCursor().mergeBlockFormat(f);
            syncFormat();
            r->setFocus();
        }
    };
    connect(m_format, &FormatBar::changeAlignment, this, [block](Qt::Alignment a) { QTextBlockFormat f; f.setAlignment(a); block(f); });
    connect(m_format, &FormatBar::changeSpacing, this, [block](qreal s) { QTextBlockFormat f; f.setLineHeight(s * 100, QTextBlockFormat::ProportionalHeight); block(f); });

    connect(m_format, &FormatBar::changeList, this, [this](int kind) {
        if (RichEdit *r = m_editor->rich(); r && !m_doc->locked()) {
            r->setList(FormatBar::listKinds().at(kind).style, FormatBar::listKinds().at(kind).suffix);
            syncFormat();
            r->setFocus();
        }
    });
    connect(m_ruler, &Ruler::changed, this, &EditorWindow::setIndents);

    connect(m_find, &FindBar::changed, this, [this] {
        m_editor->setHighlighted(m_find->text(), m_find->flags());
        m_find->setFound(m_editor->find(m_find->text(), m_find->flags(), true));
    });
    connect(m_find, &FindBar::next, this, [this] { step(0); });
    connect(m_find, &FindBar::previous, this, [this] { step(Editor::Backward); });
    connect(m_find, &FindBar::closed, this, [this] {
        m_find->hide();
        m_editor->setHighlighted({}, 0);
        m_editor->setFocus();
    });
    connect(m_find, &FindBar::replaceOne, this, [this] {
        if (m_doc->locked() || m_doc->loading()) { explainLock(); return; }
        QTextCursor c = m_editor->cursor();
        const auto cs = m_find->flags() & Editor::MatchCase ? Qt::CaseSensitive : Qt::CaseInsensitive;
        if (c.hasSelection() && c.selectedText().compare(m_find->text(), cs) == 0) c.insertText(m_find->replacement());
        step(0);
    });
    connect(m_find, &FindBar::replaceAll, this, [this] {
        if (m_doc->locked() || m_doc->loading()) { explainLock(); return; }
        const int n = m_editor->replaceAll(m_find->text(), m_find->replacement(), m_find->flags());
        m_find->setFound(n > 0, n ? tr("%n replaced", nullptr, n) : QString());
    });
    connect(QGuiApplication::styleHints(), &QStyleHints::colorSchemeChanged, this, [this] {
        setDarkTheme(systemPrefersDark());
        applyTheme();
    });
    addTab(doc);
    applyTheme();
}

EditorWindow::~EditorWindow()
{
    // the editors are children and outlive this body: they must not hold documents that are already gone
    for (const auto &page : m_pages) page->doc->disconnect(this);
    for (const auto &page : m_pages) delete page->editor;
}

// ---------------------------------------------------------------- tabs
EditorWindow::Page *EditorWindow::makePage(Document *doc)
{
    auto page = std::make_unique<Page>();
    page->editor = new Editor;
    Page *p = page.get();
    connect(p->editor, &Editor::cursorMoved, this, [this, p] { if (p->editor == m_editor) syncFormat(); });
    connect(p->editor, &Editor::editRefused, this, [this, p] { if (p->editor == m_editor) explainLock(); });
    connect(p->editor->findChild<RichEdit *>()->horizontalScrollBar(), &QScrollBar::valueChanged, this, [this] { syncRuler(); });
    m_stack->addWidget(p->editor);
    m_pages.push_back(std::move(page));
    attach(p, doc);
    return p;
}

// from here on `doc` is this tab's document; the one before it goes
void EditorWindow::attach(Page *page, Document *doc)
{
    std::unique_ptr<Document> old = std::move(page->doc);
    page->doc.reset(doc);
    page->settled = false;
    doc->setParent(nullptr);
    page->editor->setWrap(m_wrap->isChecked());
    page->editor->setDocument(doc);
    page->editor->setReadOnly(doc->locked() || doc->loading());
    connect(doc, &Document::stateChanged, this, &EditorWindow::refresh);
    connect(doc, &Document::aboutToReload, this, [page] { page->caret = page->editor->cursor().position(); });
    connect(doc, &Document::reloaded, this, [this, page] {
        page->editor->setDocument(page->doc.get());
        QTextCursor c(page->doc->text());
        c.setPosition(std::min(page->caret, page->doc->text()->characterCount() - 1));
        page->editor->setCursor(c);
        refresh();
        syncFormat();
    });
    // a question comes with the text it is about in front; while another one is open it waits for the next save
    connect(doc, &Document::needsAttention, this, [this, page](Saved why) {
        if (m_asking || !activate(page)) return;
        handle(why, {});
    });
    connect(doc, &Document::recoveryFailed, this, [this, page](const QString &reason) {
        if (m_asking || !activate(page)) return;
        m_asking = true;
        Alert::ask(this, {tr("Your changes to \u201c%1\u201d can\u2019t be saved automatically.").arg(m_doc->name()), reason + u' ' + tr("Save the document yourself."), {}, false, {}},
                   [this](const QString &, const QString &) { m_asking = false; });
    });
    const auto front = [this, page](QAction *a) { return [this, page, a](bool on) { if (page->doc.get() == m_doc) a->setEnabled(on); }; };
    connect(doc->text(), &QTextDocument::undoAvailable, this, front(m_undo));
    connect(doc->text(), &QTextDocument::redoAvailable, this, front(m_redo));
    if (old) {
        old->disconnect(this);
        old->text()->disconnect(this);
        if (m_doc == old.get()) m_doc = nullptr;
    }
}

// false: the tab in front stays there, with a question
bool EditorWindow::activate(Page *page)
{
    if (m_doc && m_doc != page->doc.get()) {
        const Page *was = front();
        if (m_asking && was && !was->settled) return false;
        if (was && !m_closing && !was->settled) {
            m_doc->autosave();                         // like a window that loses the focus
            if (m_asking) { syncTabs(); return false; }   // the answer goes to m_doc: it must be the one that was asked about
        }
        m_editor->setHighlighted({}, 0);
        if (m_find->isVisible()) m_find->hide();
    }
    m_doc = page->doc.get();
    m_editor = page->editor;
    m_stack->setCurrentWidget(m_editor);
    m_undo->setEnabled(m_doc->text()->isUndoAvailable());
    m_redo->setEnabled(m_doc->text()->isRedoAvailable());
    syncTabs();
    refresh();
    syncFormat();
    m_editor->setFocus();
    return true;
}

EditorWindow::Page *EditorWindow::front() const { return pageOf(m_doc); }

EditorWindow::Page *EditorWindow::pageOf(const Document *doc) const
{
    for (const auto &p : m_pages) if (p->doc.get() == doc) return p.get();
    return nullptr;
}

QList<Document *> EditorWindow::documents() const
{
    QList<Document *> out;
    for (const auto &p : m_pages) out.append(p->doc.get());
    return out;
}

int EditorWindow::currentTab() const
{
    for (size_t i = 0; i < m_pages.size(); ++i) if (m_pages[i]->doc.get() == m_doc) return int(i);
    return -1;
}

void EditorWindow::setCurrentTab(int i)
{
    if (i < 0 || i >= tabCount() || i == currentTab() || m_asking) { syncTabs(); return; }
    activate(m_pages[i].get());
}

void EditorWindow::stepTab(int by) { setCurrentTab((currentTab() + by + tabCount()) % tabCount()); }

void EditorWindow::addTab(Document *doc, bool front)
{
    Page *p = makePage(doc);
    p->editor->applyTheme();
    if (!m_doc || (front && !m_asking)) activate(p);
    else syncTabs();
}

void EditorWindow::setDocument(Document *doc)
{
    Page *p = front();
    attach(p, doc);
    activate(p);
}

// the tab bar follows the pages
void EditorWindow::syncTabs()
{
    m_syncing = true;
    while (m_tabs->count() > tabCount()) m_tabs->removeTab(m_tabs->count() - 1);
    while (m_tabs->count() < tabCount()) m_tabs->add({});
    for (int i = 0; i < tabCount(); ++i) {
        const Document *d = m_pages[i]->doc.get();
        const QString text = (d->edited() && !d->isEmpty() ? u"\u2022 "_s : QString()) + d->name();
        if (m_tabs->tabText(i) != text) m_tabs->setTabText(i, text);
        m_tabs->setTabToolTip(i, d->path());
    }
    m_tabs->setCurrentIndex(currentTab());
    m_tabRow->setVisible(tabCount() > 1);
    for (QAction *a : std::as_const(m_tabActions)) a->setEnabled(tabCount() > 1);
    m_closeWindow->setVisible(tabCount() > 1);
    m_syncing = false;
}

void EditorWindow::drop(Page *page)
{
    const int i = int(std::find_if(m_pages.begin(), m_pages.end(), [page](const auto &p) { return p.get() == page; }) - m_pages.begin());
    if (i >= tabCount() || tabCount() == 1) return;
    page->settled = true;                              // no more autosaves: a deleted draft must not come back
    if (page->doc.get() == m_doc) activate(m_pages[i + 1 < tabCount() ? i + 1 : i - 1].get());
    const std::unique_ptr<Page> gone = std::move(m_pages[i]);
    m_pages.erase(m_pages.begin() + i);
    gone->doc->disconnect(this);
    m_stack->removeWidget(gone->editor);
    delete gone->editor;
    m_syncing = true;
    m_tabs->removeTab(i);
    m_syncing = false;
    syncTabs();
}

void EditorWindow::closeTab(int i)
{
    if (m_asking || i < 0 || i >= tabCount()) return;
    if (tabCount() == 1) { close(); return; }
    Page *p = m_pages[i].get();
    settle(p, [this, p](bool ok) {
        if (!ok) return;
        p->doc->discardRecovery();
        drop(p);
    });
}

Document *EditorWindow::takeDocument(int i)
{
    Page *p = m_pages[i].get();
    Document *d = p->doc.release();
    d->disconnect(this);
    d->text()->disconnect(this);
    p->doc = std::make_unique<Document>(d->kind());   // an empty one in its place until the tab is gone
    p->editor->setDocument(p->doc.get());
    if (m_doc == d) m_doc = p->doc.get();
    drop(p);
    return d;
}

void EditorWindow::moveTabsTo(EditorWindow *other)
{
    const bool empty = isUntouched() && tabCount() == 1;
    while (tabCount() > 1) other->addTab(takeDocument(0), false);
    if (!empty) {
        Document *d = m_pages.front()->doc.release();
        d->disconnect(this);
        d->text()->disconnect(this);
        m_pages.front()->doc = std::make_unique<Document>(d->kind());
        m_doc = m_pages.front()->doc.get();
        m_editor->setDocument(m_doc);
        other->addTab(d, false);
    }
    close();
}

bool EditorWindow::isUntouched() const { return m_doc->path().isEmpty() && m_doc->isEmpty() && !m_doc->edited() && m_doc->suggestedName().isEmpty(); }

// ---------------------------------------------------------------- menus
void EditorWindow::buildMenus()
{
    const auto add = [this](QMenu *m, const QString &text, const QList<QKeySequence> &keys, auto &&slot) {
        QAction *a = m->addAction(text);
        a->setShortcuts(keys);
        connect(a, &QAction::triggered, this, slot);
        addAction(a);   // shortcuts work while the menu bar is Shelf's
        return a;
    };
    QMenu *file = menuBar()->addMenu(tr("File"));
    add(file, tr("New"), cmd(u"N"_s), &EditorWindow::newRequested);
    add(file, tr("New Tab"), cmd(u"T"_s), &EditorWindow::newTabRequested);
    add(file, tr("Open\u2026"), cmd(u"O"_s), &EditorWindow::openRequested);
    m_recent = file->addMenu(tr("Open Recent"));
    connect(m_recent, &QMenu::aboutToShow, this, &EditorWindow::fillRecent);
    connect(App::instance(), &App::recentChanged, this, &EditorWindow::fillRecent);
    fillRecent();   // the global menu bar reads it before it is ever shown here
    file->addSeparator();
    add(file, tr("Close"), cmd(u"W"_s), [this] { closeTab(currentTab()); });
    m_closeWindow = add(file, tr("Close Window"), cmd(u"Shift+W"_s), [this] { close(); });
    m_saveAction = add(file, tr("Save"), cmd(u"S"_s), [this] { save(); });
    add(file, tr("Duplicate"), cmd(u"Shift+S"_s), &EditorWindow::duplicate);
    add(file, tr("Save As\u2026"), cmd(u"Alt+Shift+S"_s), [this] { saveAs(); });
    m_rename = add(file, tr("Rename or Move\u2026"), {}, [this] { titleClicked(int(t::titleTextX), false); });
    add(file, tr("Export as PDF\u2026"), {}, &EditorWindow::exportPdf);
    QMenu *revert = file->addMenu(tr("Revert To"));
    m_revert = add(revert, tr("Last Opened"), {}, [this] { m_doc->revertToOpened(); });
    file->addSeparator();
    add(file, tr("Print\u2026"), cmd(u"P"_s), &EditorWindow::printDocument);

    QMenu *edit = menuBar()->addMenu(tr("Edit"));
    m_undo = add(edit, tr("Undo"), cmd(u"Z"_s), [this] { m_editor->undo(); });
    m_redo = add(edit, tr("Redo"), cmd(u"Shift+Z"_s), [this] { m_editor->redo(); });
    edit->addSeparator();
    add(edit, tr("Cut"), cmd(u"X"_s), [this] { m_editor->cut(); });
    add(edit, tr("Copy"), cmd(u"C"_s), [this] { m_editor->copy(); });
    add(edit, tr("Paste"), cmd(u"V"_s), [this] { m_editor->paste(); });
    add(edit, tr("Paste and Match Style"), cmd(u"Alt+Shift+V"_s), [this] { m_editor->pasteMatchingStyle(); });
    add(edit, tr("Select All"), cmd(u"A"_s), [this] { m_editor->selectAll(); });
    m_picture = add(edit, tr("Insert Picture\u2026"), cmd(u"Shift+A"_s), &EditorWindow::insertPicture);
    edit->addSeparator();
    QMenu *find = edit->addMenu(tr("Find"));
    add(find, tr("Find\u2026"), cmd(u"F"_s), [this] { openFind(false); });
    add(find, tr("Find and Replace\u2026"), cmd(u"Alt+F"_s), [this] { openFind(true); });
    add(find, tr("Find Next"), cmd(u"G"_s), [this] { step(0); });
    add(find, tr("Find Previous"), cmd(u"Shift+G"_s), [this] { step(Editor::Backward); });
    add(find, tr("Use Selection for Find"), cmd(u"E"_s), [this] {
        const QString s = m_editor->cursor().selectedText();
        if (!s.isEmpty() && !s.contains(QChar(0x2029))) m_find->setText(s);
    });
    add(find, tr("Jump to Selection"), cmd(u"J"_s), [this] { m_editor->setCursor(m_editor->cursor()); });
    add(edit, tr("Select Line\u2026"), cmd(u"L"_s), &EditorWindow::selectLine);
    edit->addSeparator();
    add(edit, tr("Emoji && Symbols"), {QKeySequence(Qt::META | Qt::CTRL | Qt::Key_Space)}, [] {   // the shell's; its global shortcut comes first
        QDBusConnection::sessionBus().asyncCall(QDBusMessage::createMethodCall(u"org.shelf.Shell"_s, u"/Emoji"_s, u"org.shelf.Emoji"_s, u"Show"_s));
    });

    QMenu *format = menuBar()->addMenu(tr("Format"));
    m_fontMenu = format->addMenu(tr("Font"));
    const auto toggle = [&](const QString &text, const QString &key, auto change) {
        add(m_fontMenu, text, cmd(key), [this, change] {
            if (RichEdit *r = m_editor->rich()) {
                QTextCharFormat f;
                change(r->currentCharFormat(), &f);
                mergeFormat(f);
            }
        });
    };
    toggle(tr("Bold"), u"B"_s, [](const QTextCharFormat &now, QTextCharFormat *f) { f->setFontWeight(now.fontWeight() >= QFont::DemiBold ? QFont::Normal : QFont::Bold); });
    toggle(tr("Italic"), u"I"_s, [](const QTextCharFormat &now, QTextCharFormat *f) { f->setFontItalic(!now.fontItalic()); });
    toggle(tr("Underline"), u"U"_s, [](const QTextCharFormat &now, QTextCharFormat *f) { f->setFontUnderline(!now.fontUnderline()); });
    m_fontMenu->addSeparator();
    add(m_fontMenu, tr("Bigger"), {}, [this] { changeSizes([](qreal s) { return s + 1; }); });
    add(m_fontMenu, tr("Smaller"), {}, [this] { changeSizes([](qreal s) { return std::max(1.0, s - 1); }); });
    m_textMenu = format->addMenu(tr("Text"));
    const auto align = [&](const QString &text, const QString &key, Qt::Alignment a) {
        add(m_textMenu, text, cmd(key), [this, a] { Q_EMIT m_format->changeAlignment(a); });
    };
    align(tr("Align Left"), u"{"_s, Qt::AlignLeft);
    align(tr("Center"), u"|"_s, Qt::AlignHCenter);
    align(tr("Justify"), {}, Qt::AlignJustify);
    align(tr("Align Right"), u"}"_s, Qt::AlignRight);
    m_textMenu->addSeparator();
    QMenu *list = m_textMenu->addMenu(tr("List"));
    for (int i = 0; i < FormatBar::listKinds().size(); ++i) {
        add(list, FormatBar::listKinds().at(i).name, {}, [this, i] { Q_EMIT m_format->changeList(i); });
        if (i == 0) list->addSeparator();
    }
    m_textMenu->addSeparator();
    m_rulerAction = add(m_textMenu, tr("Hide Ruler"), cmd(u"R"_s), [this] {
        App::instance()->setRulerShown(!m_ruler->isVisibleTo(this));
        m_ruler->setVisible(!m_ruler->isVisibleTo(this));
        m_rulerAction->setText(m_ruler->isVisibleTo(this) ? tr("Hide Ruler") : tr("Show Ruler"));
        syncRuler();
    });
    m_rulerAction->setText(App::instance()->rulerShown() ? tr("Hide Ruler") : tr("Show Ruler"));
    m_tableMenu = format->addMenu(tr("Table"));
    const auto table = [&](const QString &text, auto change) {
        QAction *a = add(m_tableMenu, text, {}, [this, change] {
            if (RichEdit *r = m_editor->rich(); r && !m_doc->locked()) { change(r); syncFormat(); r->setFocus(); }
        });
        m_inTable << a;
        return a;
    };
    m_insertTable = add(m_tableMenu, tr("Insert Table\u2026"), {}, &EditorWindow::insertTable);
    m_tableMenu->addSeparator();
    table(tr("Add Row Above"), [](RichEdit *r) { r->addRows(false); });
    table(tr("Add Row Below"), [](RichEdit *r) { r->addRows(true); });
    table(tr("Add Column Before"), [](RichEdit *r) { r->addColumns(false); });
    table(tr("Add Column After"), [](RichEdit *r) { r->addColumns(true); });
    m_tableMenu->addSeparator();
    m_mergeCells = table(tr("Merge Cells"), [](RichEdit *r) { r->mergeCells(); });
    m_splitCell = table(tr("Split Cell"), [](RichEdit *r) { r->splitCell(); });
    m_tableMenu->addSeparator();
    table(tr("Delete Row"), [](RichEdit *r) { r->removeRows(); });
    table(tr("Delete Column"), [](RichEdit *r) { r->removeColumns(); });
    table(tr("Delete Table"), [](RichEdit *r) { r->removeTable(); });
    format->addSeparator();
    m_convert = add(format, tr("Make Plain Text"), cmd(u"Shift+T"_s), &EditorWindow::convert);
    m_wrap = add(format, tr("Wrap Lines"), {}, [this] { for (const auto &p : m_pages) p->editor->setWrap(m_wrap->isChecked()); });
    m_wrap->setCheckable(true);
    m_wrap->setChecked(true);

    QMenu *view = menuBar()->addMenu(tr("View"));
    m_plainOnly << add(view, tr("Actual Size"), cmd(u"0"_s), [this] { m_editor->setPlainSize(t::textedit_plainSize); });
    m_plainOnly << add(view, tr("Zoom In"), {QKeySequence(u"Ctrl++"_s), QKeySequence(u"Ctrl+="_s)}, [this] { m_editor->setPlainSize(m_editor->plainSize() + 1); });
    m_plainOnly << add(view, tr("Zoom Out"), cmd(u"-"_s), [this] { m_editor->setPlainSize(m_editor->plainSize() - 1); });

    QMenu *window = menuBar()->addMenu(tr("Window"));
    add(window, tr("Minimize"), {}, [this] { showMinimized(); });
    add(window, tr("Zoom"), {}, [this] { isMaximized() ? showNormal() : showMaximized(); });

    window->addSeparator();
    const auto tabAction = [&](const QString &text, const QList<QKeySequence> &keys, auto &&slot) { m_tabActions << add(window, text, keys, slot); };
    tabAction(tr("Show Previous Tab"), {QKeySequence(u"Ctrl+Shift+Tab"_s), QKeySequence(u"Ctrl+Shift+["_s), QKeySequence(u"Meta+Shift+["_s), QKeySequence(u"Ctrl+{"_s), QKeySequence(u"Meta+{"_s)}, [this] { stepTab(-1); });
    tabAction(tr("Show Next Tab"), {QKeySequence(u"Ctrl+Tab"_s), QKeySequence(u"Ctrl+Shift+]"_s), QKeySequence(u"Meta+Shift+]"_s), QKeySequence(u"Ctrl+}"_s), QKeySequence(u"Meta+}"_s)}, [this] { stepTab(1); });
    tabAction(tr("Move Tab to New Window"), {}, [this] { if (!m_asking && tabCount() > 1) Q_EMIT tabToNewWindow(takeDocument(currentTab())); });
    add(window, tr("Merge All Windows"), {}, &EditorWindow::mergeRequested);

    auto *settings = new QAction(tr("Settings\u2026"), this);   // Shelf's app menu presses its chord
    settings->setShortcuts(cmd(u","_s));
    connect(settings, &QAction::triggered, this, &EditorWindow::settingsRequested);
    addAction(settings);
    if (!menuBar()->isNativeMenuBar()) menuBar()->hide();
}

void EditorWindow::fillRecent()
{
    m_recent->clear();
    for (const QString &path : App::instance()->recent())
        connect(m_recent->addAction(QFileInfo(path).fileName().replace(u'&', u"&&"_s)), &QAction::triggered, this, [this, path] { Q_EMIT openPath(path); });
    if (!m_recent->isEmpty()) m_recent->addSeparator();
    QAction *clear = m_recent->addAction(tr("Clear Menu"));
    clear->setEnabled(!App::instance()->recent().isEmpty());
    connect(clear, &QAction::triggered, App::instance(), &App::clearRecent, Qt::QueuedConnection);
}

void EditorWindow::refresh()
{
    if (!m_doc) return;
    for (const auto &p : m_pages) p->editor->setReadOnly(p->doc->locked() || p->doc->loading());
    syncTabs();
    const bool edited = m_doc->edited(), rich = m_doc->kind() == Document::Kind::Rich;
    QString title = m_doc->name();
    if (m_doc->loading()) title += tr(" \u2014 Opening\u2026");
    else if (m_doc->locked()) title += tr(" \u2014 Locked");
    else if (edited && !isUntouched()) title += tr(" \u2014 Edited");
    setWindowTitle(title);
    if (const bool dim = !canDrag(); m_doc->path() != m_iconOf || dim != m_iconDim) {
        m_iconOf = m_doc->path();
        m_iconDim = dim;
        const QIcon icon = m_iconOf.isEmpty() ? QIcon() : documentIcon(m_iconOf);
        setWindowIcon(dim && !icon.isNull() ? dimmed(icon) : icon);   // the proxy icon in the title
    }
    m_rename->setEnabled(!m_doc->path().isEmpty() && !m_doc->loading());
    m_format->setVisible(rich);
    m_format->setEnabled(!m_doc->locked());
    m_ruler->setVisible(rich && App::instance()->rulerShown());
    m_ruler->setEnabled(!m_doc->locked());
    m_tableMenu->setEnabled(rich && !m_doc->locked());
    m_fontMenu->setEnabled(rich && !m_doc->locked());
    m_textMenu->setEnabled(rich && !m_doc->locked());
    for (QAction *a : std::as_const(m_plainOnly)) a->setEnabled(!rich);
    m_convert->setText(rich ? tr("Make Plain Text") : tr("Make Rich Text"));
    m_convert->setEnabled(!m_doc->loading());
    m_picture->setEnabled(rich && !m_doc->locked());
    m_saveAction->setText(m_doc->path().isEmpty() ? tr("Save\u2026") : tr("Save"));
    m_revert->setEnabled(m_doc->canRevert() && !m_doc->locked());
}

void EditorWindow::applyTheme()
{
    QPalette p = palette();
    p.setColor(QPalette::Window, qc(theme().dark ? t::textedit_page_dark : t::textedit_page_light));
    p.setColor(QPalette::WindowText, theme().label);
    setPalette(p);
    for (const auto &page : m_pages) page->editor->applyTheme();
    m_find->applyTheme();
    m_tabs->applyTheme();
    for (QWidget *w : findChildren<QWidget *>()) w->update();
}

void EditorWindow::paintEvent(QPaintEvent *) { QPainter(this).fillRect(rect(), palette().color(QPalette::Window)); }

void EditorWindow::changeEvent(QEvent *e)
{
    QMainWindow::changeEvent(e);
    if (e->type() == QEvent::ActivationChange && !isActiveWindow() && !m_asking && !m_closing) for (const auto &p : m_pages) p->doc->autosave();
}

void EditorWindow::resizeEvent(QResizeEvent *e)
{
    QMainWindow::resizeEvent(e);
    QTimer::singleShot(0, this, &EditorWindow::syncRuler);   // the text has its new width then
}

// ---------------------------------------------------------------- format
void EditorWindow::syncFormat()
{
    if (!m_editor || !m_doc) return;
    if (RichEdit *r = m_editor->rich()) {
        const QTextCharFormat f = r->currentCharFormat();
        const qreal points = f.fontPointSize() > 0 ? f.fontPointSize() / Document::pointScale() : t::textedit_richSize;
        m_format->show(f, r->textCursor().blockFormat(), qRound(points * 2) / 2.0);
        const QTextTable *t = r->textCursor().currentTable();
        const QTextTableCell cell = t ? t->cellAt(r->textCursor()) : QTextTableCell();
        for (QAction *a : std::as_const(m_inTable)) a->setEnabled(t);
        int row = -1, rows = 0, column = 0, columns = 0;
        r->textCursor().selectedTableCells(&row, &rows, &column, &columns);
        m_mergeCells->setEnabled(t && rows * columns > 1);
        m_splitCell->setEnabled(t && (cell.rowSpan() > 1 || cell.columnSpan() > 1));
        m_insertTable->setEnabled(!t);
        syncRuler();
    }
}

static qreal insideList(const QTextBlock &b) { return b.textList() ? Rtf::kIndent * b.textList()->format().indent() : Rtf::kIndent * b.blockFormat().indent(); }

void EditorWindow::syncRuler()
{
    RichEdit *r = m_editor ? m_editor->rich() : nullptr;
    if (!r || !m_ruler->isVisibleTo(this)) return;
    const QTextCursor c = r->textCursor();
    const QTextBlockFormat f = c.blockFormat();
    Ruler::Marks m;
    m.left = f.leftMargin() + insideList(c.block());
    m.first = c.currentList() ? m.left + (f.hasProperty(Rtf::ListFirst) ? f.intProperty(Rtf::ListFirst) / 20.0 : -m.left) : m.left + f.textIndent();
    m.right = f.rightMargin();
    m.tabs = f.tabPositions();
    for (auto &t : m.tabs) t.position += m.left;
    qreal x = Document::kMargin, width = r->viewport()->width() - 2 * Document::kMargin;
    if (QTextTable *t = c.currentTable()) {            // from the cell's own edge
        const QTextTableCell cell = t->cellAt(c);
        const QRectF table = m_doc->text()->documentLayout()->frameBoundingRect(t);
        const QList<QTextLength> w = t->format().columnWidthConstraints();
        qreal before = 0, own = 0, all = 0;
        for (int i = 0; i < w.size(); ++i) {
            all += w.at(i).rawValue();
            if (i < cell.column()) before += w.at(i).rawValue();
            else if (i < cell.column() + cell.columnSpan()) own += w.at(i).rawValue();
        }
        const QTextTableCellFormat look = cell.format().toTableCellFormat();
        x = table.x() + (all > 0 ? before / all * table.width() : 0) + look.leftPadding();
        width = (all > 0 ? own / all * table.width() : table.width()) - look.leftPadding() - look.rightPadding();
    }
    m_ruler->show(m, x - r->horizontalScrollBar()->value(), width);
}

void EditorWindow::setIndents(const Ruler::Marks &m)
{
    RichEdit *r = m_editor->rich();
    if (!r || m_doc->locked()) return;
    const QTextCursor sel = r->textCursor();
    QTextCursor c(sel);
    c.beginEditBlock();
    for (QTextBlock b = m_doc->text()->findBlock(sel.selectionStart()); b.isValid() && b.position() <= sel.selectionEnd(); b = b.next()) {
        if (b.position() == sel.selectionEnd() && sel.hasSelection() && b.position() > sel.selectionStart()) break;
        QTextBlockFormat f = b.blockFormat();
        f.setLeftMargin(m.left - insideList(b));
        f.setRightMargin(m.right);
        if (b.textList()) f.setProperty(Rtf::ListFirst, qRound((m.first - m.left) * 20));
        else f.setTextIndent(m.first - m.left);
        QList<QTextOption::Tab> tabs = m.tabs;
        for (auto &t : tabs) t.position -= m.left;
        if (tabs.isEmpty()) f.clearProperty(QTextFormat::TabPositions);
        else f.setTabPositions(tabs);
        QTextCursor(b).setBlockFormat(f);
    }
    c.endEditBlock();
    syncFormat();
    r->setFocus();
}

void EditorWindow::insertTable()
{
    if (!m_editor->rich() || m_asking) return;
    if (m_doc->locked()) { explainLock(); return; }
    QDialog dialog(this);
    dialog.setWindowTitle(tr("Insert Table"));
    stylePanel(&dialog);
    auto *l = new QFormLayout(&dialog);
    const auto number = [&](const QString &label, const QString &name, int value, int most) {
        auto *n = new QSpinBox;
        n->setObjectName(name);
        n->setAccessibleName(label);
        n->setRange(1, most);
        n->setValue(value);
        l->addRow(label + u':', n);
        return n;
    };
    QSpinBox *rows = number(tr("Rows"), u"tableRows"_s, 2, 200), *columns = number(tr("Columns"), u"tableColumns"_s, 2, 20);
    l->addRow(panelButtons(&dialog, tr("Insert"), tr("Cancel")));
    rows->setFocus();
    rows->selectAll();
    if (dialog.exec() != QDialog::Accepted) return;
    m_editor->rich()->insertTable(rows->value(), columns->value());
    syncFormat();
    m_editor->setFocus();
}

void EditorWindow::mergeFormat(const QTextCharFormat &f)
{
    RichEdit *r = m_editor->rich();
    if (!r || m_doc->locked()) return;
    r->mergeCurrentCharFormat(f);
    syncFormat();
    r->setFocus();
}

void EditorWindow::changeSizes(const std::function<qreal(qreal)> &change)
{
    RichEdit *r = m_editor->rich();
    if (!r || m_doc->locked()) return;
    const qreal scale = Document::pointScale();
    const auto next = [&](const QTextCharFormat &f) {
        QTextCharFormat out;
        out.setFontPointSize(change(f.fontPointSize() > 0 ? f.fontPointSize() / scale : t::textedit_richSize) * scale);
        return out;
    };
    QTextCursor sel = r->textCursor();
    if (!sel.hasSelection()) {
        r->mergeCurrentCharFormat(next(r->currentCharFormat()));
    } else {   // each run from its own size
        const int from = sel.selectionStart(), to = sel.selectionEnd();
        QList<std::tuple<int, int, QTextCharFormat>> runs;
        for (QTextBlock b = m_doc->text()->findBlock(from); b.isValid() && b.position() < to; b = b.next())
            for (auto it = b.begin(); !it.atEnd(); ++it) {
                const QTextFragment f = it.fragment();
                const int a = std::max(from, f.position()), z = std::min(to, f.position() + f.length());
                if (a < z) runs.append({a, z, next(f.charFormat())});
            }
        sel.beginEditBlock();
        for (const auto &[a, z, f] : std::as_const(runs)) {
            QTextCursor c(m_doc->text());
            c.setPosition(a);
            c.setPosition(z, QTextCursor::KeepAnchor);
            c.mergeCharFormat(f);
        }
        sel.endEditBlock();
    }
    syncFormat();
    r->setFocus();
}

// The other kind of document takes this one's place, untitled: the file it came from stays as it is
void EditorWindow::convert()
{
    const bool rich = m_doc->kind() == Document::Kind::Rich;
    const auto go = [this, rich] {
        auto *d = new Document(rich ? Document::Kind::Plain : Document::Kind::Rich);
        QTextCharFormat f;
        if (!rich) {
            f.setFontFamilies({u"Helvetica"_s});
            f.setFontPointSize(t::textedit_richSize * Document::pointScale());
        }
        QString text = rich ? Rtf::plainText(m_doc->text()) : m_doc->text()->toRawText();
        text.remove(QChar(0xFFFC));
        QTextCursor(d->text()).insertText(text, f);
        const QString base = m_doc->path().isEmpty() ? m_doc->suggestedName() : QFileInfo(m_doc->path()).completeBaseName();
        if (!base.isEmpty()) d->setSuggestedName(base + (rich ? u".txt"_s : u".rtf"_s));
        d->text()->setModified(!text.isEmpty());
        if (m_doc->path().isEmpty()) m_doc->discardRecovery();
        else m_doc->autosave();
        setDocument(d);
        d->autosave();
    };
    if (!rich || m_doc->isEmpty()) { go(); return; }
    m_asking = true;
    Alert::ask(this, {tr("Convert this document to plain text?"), tr("Making it plain loses all text styles (such as fonts and colors). %1")
                          .arg(m_doc->path().isEmpty() ? QString() : tr("The original file stays as it is.")),
                      {{u"ok"_s, tr("OK"), AlertButton::Default}, {u"cancel"_s, tr("Cancel"), AlertButton::Cancel}}, false, {}},
               [this, go](const QString &id, const QString &) { m_asking = false; if (id == u"ok") go(); });
}

// ---------------------------------------------------------------- find
void EditorWindow::openFind(bool replace)
{
    const QString s = m_editor->cursor().selectedText();
    m_find->open(replace, s.contains(QChar(0x2029)) || s.size() > 200 ? QString() : s);
}

void EditorWindow::step(int flags)
{
    if (m_find->text().isEmpty()) { openFind(false); return; }
    m_find->setFound(m_editor->find(m_find->text(), m_find->flags() | flags));
}

void EditorWindow::selectLine()
{
    QDialog dialog(this);
    dialog.setWindowTitle(tr("Select Line"));
    stylePanel(&dialog);
    auto *l = new QFormLayout(&dialog);
    auto *line = new QSpinBox;
    line->setObjectName(u"selectLine"_s);
    line->setAccessibleName(tr("Line"));
    line->setRange(1, m_doc->text()->blockCount());
    line->setValue(m_editor->cursor().blockNumber() + 1);
    line->selectAll();
    l->addRow(tr("Line:"), line);
    l->addRow(panelButtons(&dialog, tr("Select"), tr("Cancel")));
    line->setFocus();
    if (dialog.exec() != QDialog::Accepted) return;
    QTextCursor c(m_doc->text()->findBlockByNumber(line->value() - 1));
    c.movePosition(QTextCursor::EndOfBlock, QTextCursor::KeepAnchor);
    m_editor->setCursor(c);
}

// ---------------------------------------------------------------- saving
void EditorWindow::save(Then then) { handle(m_doc->save(), std::move(then)); }

void EditorWindow::handle(Saved result, Then then)
{
    const auto done = [then](bool saved) { if (then) then(saved); };
    const QString name = m_doc->name();
    const auto ask = [this](const AlertSpec &spec, std::function<void(const QString &)> answer) {
        m_asking = true;
        Alert::ask(this, spec, [this, answer](const QString &id, const QString &) {
            m_asking = false;
            answer(id);
        });
    };
    const AlertButton cancel{u"cancel"_s, tr("Cancel"), AlertButton::Cancel};
    switch (result) {
    case Saved::Ok:
        Q_EMIT savedTo(m_doc->path());
        done(true);
        return;
    case Saved::NeedsPath:
        saveAs(then);
        return;
    case Saved::Locked:
        if (!m_doc->edited()) { done(true); return; }
        saveAs(then);
        return;
    case Saved::Conflict:
        if (m_doc->fileMissing()) {
            ask({tr("The document \u201c%1\u201d is no longer where it was.").arg(name), tr("It was moved, renamed or deleted. You can save it there again, or somewhere else."),
                 {{u"again"_s, tr("Save Again"), AlertButton::Default}, {u"as"_s, tr("Save As\u2026"), AlertButton::Normal}, cancel}, false, {}},
                [this, then, done](const QString &id) {
                    if (id == u"again") handle(m_doc->save(true), then);
                    else if (id == u"as") saveAs(then);
                    else done(false);
                });
            return;
        }
        ask({tr("The document \u201c%1\u201d could not be saved.").arg(name),
             tr("The file has been changed by another application. Save Anyway keeps your changes, Revert keeps the other application\u2019s. The version you don\u2019t keep is put aside in %1.")
                 .arg(u"~/.local/state/shelf/textedit/versions"_s),
             {{u"cancel"_s, tr("Cancel"), AlertButton::Cancel}, {u"anyway"_s, tr("Save Anyway"), AlertButton::Normal}, {u"revert"_s, tr("Revert"), AlertButton::Normal}}, false, {}},
            [this, then, done](const QString &id) {
                if (id == u"anyway") {
                    handle(m_doc->save(true), then);
                } else if (id == u"revert") {
                    QString error;
                    if (!m_doc->reload(&error, true)) Alert::show(this, tr("The document couldn\u2019t be reverted."), error);
                    done(false);
                } else {
                    done(false);
                }
            });
        return;
    case Saved::Encoding:
        ask({tr("The document \u201c%1\u201d can no longer be saved using its original %2 encoding.").arg(name, TextCodec::encodingName(m_doc->format().encoding)),
             tr("It has characters now that this encoding doesn\u2019t know. Unicode (UTF-8) knows them all."),
             {{u"utf8"_s, tr("Save as UTF-8"), AlertButton::Default}, cancel}, false, {}},
            [this, then, done](const QString &id) {
                if (id != u"utf8") { done(false); return; }
                m_doc->setEncoding(TextCodec::Encoding::Utf8);
                handle(m_doc->save(), then);
            });
        return;
    case Saved::WouldLose:
        ask({tr("Saving \u201c%1\u201d here would remove its %2.").arg(name, m_doc->lost().join(u", "_s)),
             tr("TextEdit can\u2019t keep them. Save a copy, and the original stays as it is."),
             {{u"copy"_s, tr("Save a Copy\u2026"), AlertButton::Default}, {u"anyway"_s, tr("Save Anyway"), AlertButton::Destructive}, cancel}, false, {}},
            [this, then, done](const QString &id) {
                if (id == u"copy") saveAs(then);
                else if (id == u"anyway") handle(m_doc->save(true), then);
                else done(false);
            });
        return;
    case Saved::Failed:
        ask({tr("The document \u201c%1\u201d could not be saved.").arg(name), m_doc->reason(),
             {{u"as"_s, tr("Save As\u2026"), AlertButton::Normal}, {u"cancel"_s, tr("OK"), AlertButton::Default}}, false, {}},
            [this, then, done](const QString &id) { if (id == u"as") saveAs(then); else done(false); });
        return;
    }
}

void EditorWindow::saveAs(Then then)
{
    if (m_doc->loading()) return;
    const bool rich = m_doc->kind() == Document::Kind::Rich;
    const QString ext = rich ? u".rtf"_s : u".txt"_s;
    QString suggested = m_doc->path();
    if (suggested.isEmpty()) {
        const QString docs = QStandardPaths::writableLocation(QStandardPaths::DocumentsLocation);
        suggested = (QFileInfo(docs).isDir() ? docs : QDir::homePath()) + u'/' + (m_doc->suggestedName().isEmpty() ? tr("Untitled") + ext : m_doc->suggestedName());
    }
    auto *panel = new QFileDialog(this, tr("Save"), QFileInfo(suggested).absolutePath(),
                                  rich ? tr("Rich Text Document (*.rtf)") : tr("Plain Text Document (*.txt);;All Files (*)"));
    panel->setAttribute(Qt::WA_DeleteOnClose);
    panel->setAcceptMode(QFileDialog::AcceptSave);
    panel->selectFile(QFileInfo(suggested).fileName());
    if (!rich && !suggested.endsWith(u".txt"_s)) panel->selectNameFilter(tr("All Files (*)"));
    panel->setWindowModality(Qt::WindowModal);
    m_asking = true;
    auto answered = std::make_shared<bool>(false);
    connect(panel, &QFileDialog::fileSelected, this, [this, then, ext, answered](const QString &chosen) {
        if (chosen.isEmpty()) return;
        *answered = true;
        m_asking = false;
        if (!QFileInfo(chosen).suffix().isEmpty() || QFileInfo::exists(chosen)) {   // the panel asked about replacing
            writeTo(chosen, then);
            return;
        }
        const QString path = chosen + ext;
        if (!QFileInfo::exists(path)) {
            writeTo(path, then);
            return;
        }
        // the ending was added here, so this name hasn't been asked about
        m_asking = true;
        Alert::ask(this, {tr("\u201c%1\u201d already exists. Do you want to replace it?").arg(QFileInfo(path).fileName()), tr("Replacing it will overwrite its current contents."),
                          {{u"cancel"_s, tr("Cancel"), AlertButton::Cancel}, {u"replace"_s, tr("Replace"), AlertButton::Destructive}}, false, {}},
                   [this, path, then](const QString &id, const QString &) {
                       m_asking = false;
                       if (id == u"replace") writeTo(path, then);
                       else if (then) then(false);
                   });
    });
    connect(panel, &QDialog::finished, this, [this, then, answered] {
        QTimer::singleShot(0, this, [this, then, answered] {
            if (*answered) return;
            m_asking = false;
            if (then) then(false);
        });
    });
    panel->open();
}

void EditorWindow::writeTo(const QString &path, Then then)
{
    const Saved r = m_doc->saveAs(path, SafeSave::stamp(path));
    if (r == Saved::Conflict) {   // someone wrote there in this very moment
        Alert::show(this, tr("The document couldn\u2019t be saved."), tr("\u201c%1\u201d was just changed by another application.").arg(QFileInfo(path).fileName()));
        if (then) then(false);
        return;
    }
    handle(r, std::move(then));
}

// ---------------------------------------------------------------- the title
bool EditorWindow::canDrag() const { return !m_doc->path().isEmpty() && !m_doc->loading() && (!m_doc->edited() || m_doc->savesInPlace()); }

void EditorWindow::titleIcon(QPoint at, bool shown)
{
    if (!shown || m_asking || !canDrag()) {
        if (m_proxy) m_proxy->hide();
        return;
    }
    if (!m_proxy) {
        m_proxy = new ProxyHandle(this);
        connect(m_proxy, &ProxyHandle::clicked, this, [this](bool pathMenu) { titleClicked(int(t::titleTextX), pathMenu); });
        connect(m_proxy, &ProxyHandle::doubleClicked, this, [this] { isMaximized() ? showNormal() : showMaximized(); });
        connect(m_proxy, &ProxyHandle::dragged, this, &EditorWindow::dragFile);
    }
    m_proxy->showOver(QRect(at, QSize(int(t::documentTitle_iconSize), int(t::documentTitle_iconSize))));
}

void EditorWindow::dragFile()
{
    if (m_asking || !canDrag()) return;
    if (m_doc->fileMissing()) {
        handle(Saved::Conflict, {});
        return;
    }
    if (m_doc->edited()) {                         // the words on the screen are what is handed over
        if (const Saved r = m_doc->save(); r != Saved::Ok) {
            handle(r, {});
            return;
        }
    }
    dragDocument(m_proxy, m_doc->path(), [this, doc = QPointer<Document>(m_doc)](const QString &path) {
        if (!doc || doc->path() == path) return;
        doc->movedTo(path);
        Q_EMIT savedTo(path);                      // Open Recent
    });
}

void EditorWindow::titleClicked(int x, bool pathMenu)
{
    if (m_asking || m_doc->loading()) return;
    if (m_doc->path().isEmpty()) {
        if (!pathMenu) saveAs();                   // its first name
        return;
    }
    if (m_doc->fileMissing()) {
        handle(Saved::Conflict, {});
        return;
    }
    const QPoint at(x, int(t::documentTitle_gap));
    if (pathMenu) {
        documentPathMenu(m_doc->path(), this)->popup(mapToGlobal(at));
        return;
    }
    // what a rich text file is hangs on its ending
    auto *p = new DocumentPopover(m_doc->path(), m_doc->kind() == Document::Kind::Rich, this);
    connect(p, &DocumentPopover::wanted, this, [this, p, doc = QPointer<Document>(m_doc)](const QString &path) { if (doc) moveFile(doc, path, p); });
    p->showAt(at);
}

void EditorWindow::moveFile(Document *doc, const QString &path, DocumentPopover *from)
{
    const Saved r = doc->moveTo(path);
    if (r == Saved::Failed && from->isVisible()) {
        from->complain(doc->reason());
        return;
    }
    from->close();
    if (r == Saved::Ok) Q_EMIT savedTo(doc->path());
    else if (r == Saved::Conflict && doc == m_doc) handle(r, {});     // it went while the name was typed
    else if (r != Saved::Ok) Alert::show(this, tr("The document \u201c%1\u201d couldn\u2019t be moved.").arg(doc->name()), doc->reason());
}

void EditorWindow::explainLock()
{
    if (m_asking || m_doc->loading()) return;
    m_asking = true;
    Alert::ask(this, {tr("The document \u201c%1\u201d is locked.").arg(m_doc->name()), m_doc->lockReason() + u' ' + tr("To make changes, work on a duplicate."),
                      {{u"cancel"_s, tr("Cancel"), AlertButton::Cancel}, {u"duplicate"_s, tr("Duplicate"), AlertButton::Default}}, false, {}},
               [this](const QString &id, const QString &) {
                   m_asking = false;
                   if (id == u"duplicate") duplicate();
               });
}

void EditorWindow::duplicate()
{
    if (m_doc->loading()) return;
    auto *d = new Document(m_doc->kind());
    QTextCursor all(m_doc->text());
    all.select(QTextCursor::Document);
    if (m_doc->kind() == Document::Kind::Rich) QTextCursor(d->text()).insertFragment(all.selection());
    else QTextCursor(d->text()).insertText(m_doc->text()->toRawText());
    const QFileInfo fi(m_doc->name());
    const QString ext = fi.suffix().isEmpty() ? (m_doc->kind() == Document::Kind::Rich ? u".rtf"_s : u".txt"_s) : u'.' + fi.suffix();
    d->setSuggestedName(fi.completeBaseName() + tr(" copy") + ext);
    d->text()->setModified(true);
    Q_EMIT openDocument(d);
}

// The text as pages. Laid out in points (1 point = 1 logical pixel on the screen), so 12 point text is 12 points on paper.
PrintSource EditorWindow::printSource() const
{
    struct Pages {
        std::unique_ptr<QTextDocument> doc;
        PrintLayout layout;
        int count = 1;
        QString title, date;
    };
    constexpr qreal kInch = 72;
    auto st = std::make_shared<Pages>();
    st->doc.reset(m_doc->text()->clone());
    st->doc->setDocumentLayout(nullptr);           // plain text has one that knows no pages
    st->doc->setUseDesignMetrics(true);
    st->doc->setDocumentMargin(0);
    st->title = m_doc->name();
    st->date = QLocale::system().toString(QDateTime::currentDateTime(), QLocale::ShortFormat);
    PrintSource src;
    src.title = m_doc->name();
    src.app = tr("TextEdit");
    if (!m_doc->path().isEmpty()) src.folder = QFileInfo(m_doc->path()).absolutePath();
    src.layOut = [st](const PrintLayout &l) {
        st->layout = l;
        st->doc->setPageSize(l.page - QSizeF(2 * kInch, 2 * kInch));
        return st->count = std::max(1, st->doc->pageCount());
    };
    src.draw = [st](QPainter &p, int page) {
        const QSizeF area = st->doc->pageSize();
        p.save();
        p.translate(kInch, kInch - page * area.height());
        const QRectF part(0, page * area.height(), area.width(), area.height());
        p.setClipRect(part);
        QAbstractTextDocumentLayout::PaintContext ctx;
        ctx.clip = part;
        ctx.palette.setColor(QPalette::Text, Qt::black);   // also in Dark Mode
        st->doc->documentLayout()->draw(&p, ctx);
        p.restore();
        if (!st->layout.headerFooter) return;
        p.setPen(Qt::black);
        p.setFont(uiFont(t::printSheet_noteSize, QFont::Normal));
        const QRectF head(kInch, kInch / 2, area.width(), kInch / 4), foot(kInch, st->layout.page.height() - 0.75 * kInch, area.width(), kInch / 4);
        p.drawText(head, Qt::AlignLeft | Qt::AlignVCenter, st->title);
        p.drawText(head, Qt::AlignRight | Qt::AlignVCenter, st->date);
        p.drawText(foot, Qt::AlignHCenter | Qt::AlignVCenter, tr("Page %1 of %2").arg(page + 1).arg(st->count));
    };
    return src;
}

void EditorWindow::printDocument()
{
    if (m_doc->loading() || m_asking) return;
    m_asking = true;
    connect(PrintSheet::open(printSource(), this), &QDialog::finished, this, [this] { m_asking = false; });
}

void EditorWindow::insertPicture()
{
    if (!m_editor->rich() || m_asking) return;
    if (m_doc->locked()) { explainLock(); return; }
    m_asking = true;
    const QPointer<EditorWindow> self(this);
    const QString path = QFileDialog::getOpenFileName(this, tr("Insert Picture"), QStandardPaths::writableLocation(QStandardPaths::PicturesLocation),
                                                      tr("Pictures (*.png *.jpg *.jpeg *.webp *.gif *.bmp *.tif *.tiff *.heic *.avif)"));
    if (!self) return;
    m_asking = false;
    if (path.isEmpty()) return;
    QFile f(path);
    const bool read = QFileInfo(path).isFile() && f.open(QIODevice::ReadOnly);
    const QTextImageFormat picture = read ? Rtf::picture(f.readAll(), RichEdit::widestPicture()) : QTextImageFormat();
    if (picture.name().isEmpty())
        Alert::show(this, tr("The picture \u201c%1\u201d couldn\u2019t be inserted.").arg(QFileInfo(path).fileName()), read ? tr("It isn\u2019t a kind of picture TextEdit knows.") : f.errorString());
    else m_editor->rich()->insertPicture(picture);
}

void EditorWindow::exportPdf()
{
    if (m_doc->loading() || m_asking) return;
    m_asking = true;
    const QString base = QFileInfo(m_doc->name()).completeBaseName();
    const QPointer<EditorWindow> self(this);
    const QString path = QFileDialog::getSaveFileName(this, tr("Export as PDF"),
                                                      (m_doc->path().isEmpty() ? QDir::homePath() : QFileInfo(m_doc->path()).absolutePath()) + u'/' + base + u".pdf"_s, tr("PDF (*.pdf)"));
    if (!self) return;
    m_asking = false;
    if (path.isEmpty()) return;
    QString error;
    if (!PrintSheet::savePdfTo(printSource(), PrintSheet::defaultLayout(), path, 0, 0, &error)) Alert::show(this, tr("The PDF couldn\u2019t be exported."), error);
}

// ---------------------------------------------------------------- closing
void EditorWindow::settle(Page *page, std::function<void(bool)> then)
{
    Document *d = page->doc.get();
    if (!d->edited() || (d->path().isEmpty() && d->isEmpty())) { then(true); return; }
    if (d != m_doc && !activate(page)) { then(false); return; }   // the one in front has a question of its own
    if (d->savesInPlace()) { save(then); return; }
    const bool untitled = d->path().isEmpty();
    m_asking = true;
    Alert::ask(this,
               {untitled ? tr("Do you want to keep this new document \u201c%1\u201d?").arg(d->name())
                         : tr("Do you want to save the changes you made in the document \u201c%1\u201d?").arg(d->name()),
                untitled ? tr("You can choose to save your changes, or delete this document immediately. You can\u2019t undo this action.")
                         : tr("Your changes will be lost if you don\u2019t save them."),
                {{u"save"_s, untitled ? tr("Save\u2026") : tr("Save"), AlertButton::Default}, {u"delete"_s, untitled ? tr("Delete") : tr("Don\u2019t Save"), AlertButton::Destructive},
                 {u"cancel"_s, tr("Cancel"), AlertButton::Cancel}}, false, {}},
               [this, then](const QString &id, const QString &) {
                   m_asking = false;
                   if (id == u"save") save(then);
                   else then(id == u"delete");
               });
}

// Every tab is settled before the first one goes: Cancel at the third question leaves all of them open
void EditorWindow::closeEvent(QCloseEvent *e)
{
    if (!m_closing) {
        for (const auto &p : m_pages) {
            if (p->settled) continue;
            Page *page = p.get();
            if (!page->doc->edited() || (page->doc->path().isEmpty() && page->doc->isEmpty())) continue;
            e->ignore();
            if (m_asking) return;
            settle(page, [this, page](bool ok) {
                if (!ok) { for (const auto &q : m_pages) q->settled = false; return; }
                page->settled = true;
                QTimer::singleShot(0, this, &QWidget::close);
            });
            return;
        }
    }
    m_closing = true;
    for (const auto &p : m_pages) p->doc->discardRecovery();
    Q_EMIT gone(this);
    e->accept();
}
