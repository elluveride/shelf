#include "editorwindow.h"
#include "alert.h"
#include "app.h"
#include "bars.h"
#include "editor.h"
#include "theme.h"

#include <QActionGroup>
#include <QCloseEvent>
#include <QFileDialog>
#include <QFileInfo>
#include <QInputDialog>
#include <QMenuBar>
#include <QPainter>
#include <QPdfWriter>
#include <QSaveFile>
#include <QStandardPaths>
#include <QStyleHints>
#include <QTextBlock>
#include <QTextDocumentFragment>
#include <QTimer>
#include <QVBoxLayout>

using namespace Qt::StringLiterals;
using namespace shelfui;
using Saved = Document::Saved;

EditorWindow::EditorWindow(Document *doc) : m_editor(new Editor), m_format(new FormatBar), m_find(new FindBar)
{
    setAttribute(Qt::WA_DeleteOnClose);
    resize(int(t::textedit_windowWidth), int(t::textedit_windowHeight));
    setMinimumSize(int(t::textedit_minWidth), int(t::textedit_minHeight));
    auto *w = new QWidget;
    auto *l = new QVBoxLayout(w);
    l->setContentsMargins(0, 0, 0, 0);
    l->setSpacing(0);
    l->addWidget(m_format);
    l->addWidget(m_find);
    l->addWidget(m_editor, 1);
    m_find->hide();
    setCentralWidget(w);
    buildMenus();

    connect(m_editor, &Editor::cursorMoved, this, &EditorWindow::syncFormat);
    connect(m_editor, &Editor::editRefused, this, &EditorWindow::explainLock);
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
    setDocument(doc);
    applyTheme();
}

void EditorWindow::setDocument(Document *doc)
{
    std::unique_ptr<Document> old = std::move(m_doc);
    m_doc.reset(doc);
    doc->setParent(nullptr);
    m_editor->setDocument(doc);
    connect(doc, &Document::stateChanged, this, &EditorWindow::refresh);
    connect(doc, &Document::aboutToReload, this, [this] { m_caret = m_editor->cursor().position(); });
    connect(doc, &Document::reloaded, this, [this] {
        m_editor->setDocument(m_doc.get());
        QTextCursor c(m_doc->text());
        c.setPosition(std::min(m_caret, m_doc->text()->characterCount() - 1));
        m_editor->setCursor(c);
        refresh();
        syncFormat();
    });
    connect(doc, &Document::needsAttention, this, [this](Saved why) { if (!m_asking) handle(why, {}); });
    connect(doc, &Document::recoveryFailed, this, [this](const QString &reason) {
        if (m_asking) return;
        m_asking = true;
        Alert::ask(this, {tr("Your changes to \u201c%1\u201d can\u2019t be saved automatically.").arg(m_doc->name()), reason + u' ' + tr("Save the document yourself."), {}, false, {}},
                   [this](const QString &, const QString &) { m_asking = false; });
    });
    connect(doc->text(), &QTextDocument::undoAvailable, m_undo, &QAction::setEnabled);
    connect(doc->text(), &QTextDocument::redoAvailable, m_redo, &QAction::setEnabled);
    m_undo->setEnabled(doc->text()->isUndoAvailable());
    m_redo->setEnabled(doc->text()->isRedoAvailable());
    if (old) old->disconnect(this);
    old.reset();
    refresh();
    syncFormat();
    m_editor->setFocus();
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
    add(file, tr("Open\u2026"), cmd(u"O"_s), &EditorWindow::openRequested);
    m_recent = file->addMenu(tr("Open Recent"));
    connect(m_recent, &QMenu::aboutToShow, this, &EditorWindow::fillRecent);
    connect(App::instance(), &App::recentChanged, this, &EditorWindow::fillRecent);
    fillRecent();   // the global menu bar reads it before it is ever shown here
    file->addSeparator();
    add(file, tr("Close"), cmd(u"W"_s), [this] { close(); });
    m_saveAction = add(file, tr("Save"), cmd(u"S"_s), [this] { save(); });
    add(file, tr("Duplicate"), cmd(u"Shift+S"_s), &EditorWindow::duplicate);
    add(file, tr("Save As\u2026"), cmd(u"Alt+Shift+S"_s), [this] { saveAs(); });
    add(file, tr("Export as PDF\u2026"), {}, &EditorWindow::exportPdf);
    QMenu *revert = file->addMenu(tr("Revert To"));
    m_revert = add(revert, tr("Last Opened"), {}, [this] { m_doc->revertToOpened(); });

    QMenu *edit = menuBar()->addMenu(tr("Edit"));
    m_undo = add(edit, tr("Undo"), cmd(u"Z"_s), [this] { m_editor->undo(); });
    m_redo = add(edit, tr("Redo"), cmd(u"Shift+Z"_s), [this] { m_editor->redo(); });
    edit->addSeparator();
    add(edit, tr("Cut"), cmd(u"X"_s), [this] { m_editor->cut(); });
    add(edit, tr("Copy"), cmd(u"C"_s), [this] { m_editor->copy(); });
    add(edit, tr("Paste"), cmd(u"V"_s), [this] { m_editor->paste(); });
    add(edit, tr("Paste and Match Style"), cmd(u"Alt+Shift+V"_s), [this] { m_editor->pasteMatchingStyle(); });
    add(edit, tr("Select All"), cmd(u"A"_s), [this] { m_editor->selectAll(); });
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
    format->addSeparator();
    m_convert = add(format, tr("Make Plain Text"), cmd(u"Shift+T"_s), &EditorWindow::convert);
    m_wrap = add(format, tr("Wrap Lines"), {}, [this] { m_editor->setWrap(m_wrap->isChecked()); });
    m_wrap->setCheckable(true);
    m_wrap->setChecked(true);

    QMenu *view = menuBar()->addMenu(tr("View"));
    m_plainOnly << add(view, tr("Actual Size"), cmd(u"0"_s), [this] { m_editor->setPlainSize(t::textedit_plainSize); });
    m_plainOnly << add(view, tr("Zoom In"), {QKeySequence(u"Ctrl++"_s), QKeySequence(u"Ctrl+="_s)}, [this] { m_editor->setPlainSize(m_editor->plainSize() + 1); });
    m_plainOnly << add(view, tr("Zoom Out"), cmd(u"-"_s), [this] { m_editor->setPlainSize(m_editor->plainSize() - 1); });

    QMenu *window = menuBar()->addMenu(tr("Window"));
    add(window, tr("Minimize"), {}, [this] { showMinimized(); });
    add(window, tr("Zoom"), {}, [this] { isMaximized() ? showNormal() : showMaximized(); });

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
    const bool edited = m_doc->edited(), rich = m_doc->kind() == Document::Kind::Rich;
    QString title = m_doc->name();
    if (m_doc->loading()) title += tr(" \u2014 Opening\u2026");
    else if (m_doc->locked()) title += tr(" \u2014 Locked");
    else if (edited && !isUntouched()) title += tr(" \u2014 Edited");
    setWindowTitle(title);
    m_editor->setReadOnly(m_doc->locked() || m_doc->loading());
    m_format->setVisible(rich);
    m_format->setEnabled(!m_doc->locked());
    m_fontMenu->setEnabled(rich && !m_doc->locked());
    m_textMenu->setEnabled(rich && !m_doc->locked());
    for (QAction *a : std::as_const(m_plainOnly)) a->setEnabled(!rich);
    m_convert->setText(rich ? tr("Make Plain Text") : tr("Make Rich Text"));
    m_convert->setEnabled(!m_doc->loading());
    m_saveAction->setText(m_doc->path().isEmpty() ? tr("Save\u2026") : tr("Save"));
    m_revert->setEnabled(m_doc->canRevert() && !m_doc->locked());
}

void EditorWindow::applyTheme()
{
    QPalette p = palette();
    p.setColor(QPalette::Window, qc(theme().dark ? t::textedit_page_dark : t::textedit_page_light));
    p.setColor(QPalette::WindowText, theme().label);
    setPalette(p);
    m_editor->applyTheme();
    m_find->applyTheme();
    for (QWidget *w : findChildren<QWidget *>()) w->update();
}

void EditorWindow::paintEvent(QPaintEvent *) { QPainter(this).fillRect(rect(), palette().color(QPalette::Window)); }

void EditorWindow::changeEvent(QEvent *e)
{
    QMainWindow::changeEvent(e);
    if (e->type() == QEvent::ActivationChange && !isActiveWindow() && !m_asking && !m_closing) m_doc->autosave();
}

// ---------------------------------------------------------------- format
void EditorWindow::syncFormat()
{
    if (RichEdit *r = m_editor->rich()) {
        const QTextCharFormat f = r->currentCharFormat();
        const qreal points = f.fontPointSize() > 0 ? f.fontPointSize() / Document::pointScale() : t::textedit_richSize;
        m_format->show(f, r->textCursor().blockFormat(), qRound(points * 2) / 2.0);
    }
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
        QString text = m_doc->text()->toRawText();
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
    QInputDialog dialog(this);
    dialog.setWindowTitle(tr("Select Line"));
    dialog.setLabelText(tr("Line:"));
    dialog.setInputMode(QInputDialog::IntInput);
    dialog.setIntRange(1, m_doc->text()->blockCount());
    dialog.setIntValue(m_editor->cursor().blockNumber() + 1);
    if (dialog.exec() != QDialog::Accepted) return;
    QTextCursor c(m_doc->text()->findBlockByNumber(dialog.intValue() - 1));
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

void EditorWindow::exportPdf()
{
    if (m_doc->loading()) return;
    const QString base = QFileInfo(m_doc->name()).completeBaseName();
    const QString path = QFileDialog::getSaveFileName(this, tr("Export as PDF"),
                                                      (m_doc->path().isEmpty() ? QDir::homePath() : QFileInfo(m_doc->path()).absolutePath()) + u'/' + base + u".pdf"_s, tr("PDF (*.pdf)"));
    if (path.isEmpty()) return;
    QSaveFile file(path);
    bool ok = file.open(QIODevice::WriteOnly);
    if (ok) {
        QPdfWriter pdf(&file);
        pdf.setPageSize(QPageSize(QLocale().measurementSystem() == QLocale::MetricSystem ? QPageSize::A4 : QPageSize::Letter));
        pdf.setPageMargins(QMarginsF(72, 72, 72, 72), QPageLayout::Point);
        pdf.setTitle(base);
        std::unique_ptr<QTextDocument> copy(m_doc->text()->clone());
        copy->setDocumentLayout(nullptr);
        copy->print(&pdf);
        ok = file.commit();
    }
    if (!ok) Alert::show(this, tr("The PDF couldn\u2019t be exported."), file.errorString());
}

// ---------------------------------------------------------------- closing
void EditorWindow::closeEvent(QCloseEvent *e)
{
    const auto leave = [this] {
        m_closing = true;
        m_doc->discardRecovery();
        Q_EMIT gone(this);
    };
    if (m_closing || !m_doc->edited() || (m_doc->path().isEmpty() && m_doc->isEmpty())) {
        leave();
        e->accept();
        return;
    }
    e->ignore();
    if (m_asking) return;
    if (m_doc->savesInPlace()) {
        save([this](bool saved) { if (saved) QTimer::singleShot(0, this, &QWidget::close); });
        return;
    }
    const bool untitled = m_doc->path().isEmpty();
    m_asking = true;
    Alert::ask(this,
               {untitled ? tr("Do you want to keep this new document \u201c%1\u201d?").arg(m_doc->name())
                         : tr("Do you want to save the changes you made in the document \u201c%1\u201d?").arg(m_doc->name()),
                untitled ? tr("You can choose to save your changes, or delete this document immediately. You can\u2019t undo this action.")
                         : tr("Your changes will be lost if you don\u2019t save them."),
                {{u"save"_s, untitled ? tr("Save\u2026") : tr("Save"), AlertButton::Default}, {u"delete"_s, untitled ? tr("Delete") : tr("Don\u2019t Save"), AlertButton::Destructive},
                 {u"cancel"_s, tr("Cancel"), AlertButton::Cancel}}, false, {}},
               [this, leave](const QString &id, const QString &) {
                   m_asking = false;
                   if (id == u"save") {
                       save([this](bool saved) { if (saved) QTimer::singleShot(0, this, &QWidget::close); });
                   } else if (id == u"delete") {
                       m_closing = true;
                       QTimer::singleShot(0, this, &QWidget::close);
                   }
               });
}
