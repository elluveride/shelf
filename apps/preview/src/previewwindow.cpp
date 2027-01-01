#include "previewwindow.h"
#include "animation.h"
#include "adjustsize.h"
#include "alert.h"
#include "chrome.h"
#include "documenttitle.h"
#include "pagecanvas.h"
#include "pagelist.h"
#include "panelstyle.h"
#include "printsheet.h"
#include "searchresults.h"
#include "signature.h"
#include "symbols.h"
#include "overlayscroll.h"
#include "theme.h"
#include "framelessshadow.h"

#include <QActionGroup>
#include <QApplication>
#include <QCloseEvent>
#include <QDBusConnection>
#include <QDBusMessage>
#include <QDBusPendingCall>
#include <QColorDialog>
#include <QDialog>
#include <QDialogButtonBox>
#include <QFileDialog>
#include <QDir>
#include <QFileInfo>
#include <QFormLayout>
#include <QHBoxLayout>
#include <QLabel>
#include <QLineEdit>
#include <QLocale>
#include <QMenu>
#include <QMenuBar>
#include <QMouseEvent>
#include <QPainter>
#include <QPainterPath>
#include <QPixmap>
#include <QScrollBar>
#include <QStandardPaths>
#include <QStyleHints>
#include <QTemporaryDir>
#include <QTimer>
#include <QVBoxLayout>
#include <QWidgetAction>
#include <QWindow>

#include <algorithm>

using namespace Qt::StringLiterals;
using namespace shelfui;

namespace {
// Paints every background itself (the window is translucent and frameless): sidebar, toolbar band, Markup row,
// page area and the separator, clipped to the window's rounded corners.
class WindowFrame : public QWidget {
public:
    QWidget *sidebar = nullptr, *toolbar = nullptr, *markupBar = nullptr;
    using QWidget::QWidget;
protected:
    void paintEvent(QPaintEvent *) override
    {
        const Theme &th = theme();
        QPainter p(this);
        p.setRenderHint(QPainter::Antialiasing);
        const bool square = window()->isMaximized() || window()->isFullScreen();
        QPainterPath clip;
        clip.addRoundedRect(QRectF(rect()), square ? 0 : t::windowRadius, square ? 0 : t::windowRadius);
        p.setClipPath(clip);
        p.fillRect(rect(), th.canvas);
        const int left = sidebar && sidebar->isVisible() ? sidebar->width() : 0;
        int band = toolbar ? toolbar->height() : 0;
        if (markupBar && markupBar->isVisible()) band += markupBar->height();
        p.fillRect(QRect(left, 0, width() - left, band), th.toolbar);
        p.fillRect(QRect(left, band, width() - left, 1), th.separator);
        if (left) p.fillRect(QRect(0, 0, left, height()), th.sidebar);
    }
};

QWidget *transparent(QWidget *w)
{
    w->setAutoFillBackground(false);
    w->setAttribute(Qt::WA_TranslucentBackground);
    return w;
}
} // namespace

PreviewWindow::PreviewWindow()
{
    setDarkTheme(systemPrefersDark());
    setWindowTitle(tr("Preview"));
    animation = new Animation(this);
    mayPlay = new AnimationSetting(this);
    connect(animation, &Animation::frame, this, [this](const QImage &image) { canvas->showFrame(image); });
    connect(mayPlay, &AnimationSetting::changed, this, &PreviewWindow::playOrStop);
    setWindowFlag(Qt::FramelessWindowHint);
    setAttribute(Qt::WA_TranslucentBackground);
    resize(int(t::preview_windowWidth), int(t::preview_windowHeight));

    buildActions();

    auto *frame = new WindowFrame;
    auto *root = new QHBoxLayout(frame);
    root->setContentsMargins(0, 0, 0, 0);
    root->setSpacing(0);

    // sidebar: traffic lights + sidebar toggle, then page thumbnails
    sidebar = transparent(new QWidget);
    sidebar->setFixedWidth(int(t::preview_sidebarWidth));
    auto *side = new QVBoxLayout(sidebar);
    side->setContentsMargins(0, 0, 0, 0);
    side->setSpacing(0);
    sidebarHeader = transparent(new QWidget);
    sidebarHeader->setFixedHeight(int(t::preview_toolbarHeight));
    auto *headerLayout = new QHBoxLayout(sidebarHeader);
    headerLayout->setContentsMargins(0, 0, 0, 0);
    leading = transparent(new QWidget);
    auto *lead = new QHBoxLayout(leading);
    lead->setContentsMargins(0, 0, int(t::preview_sidebarWidth - t::preview_sidebarToggleX - t::preview_sidebarToggleWidth), 0);
    lead->setSpacing(0);
    auto *lights = new TrafficLights;
    connect(lights, &TrafficLights::closeClicked, this, &QWidget::close);
    connect(lights, &TrafficLights::minimizeClicked, this, &QWidget::showMinimized);
    connect(lights, &TrafficLights::zoomClicked, this, [this] { isMaximized() ? showNormal() : showMaximized(); });
    lead->addWidget(lights);
    lead->addWidget(new TitleBlock, 1);   // empty title: drag handle
    auto *toggleCapsule = new Capsule(nullptr, false);
    auto *toggle = new ToolbarButton(u"sidebar.left"_s);
    toggle->setChevron(true);
    toggle->setFixedSegmentWidth(int(t::preview_sidebarToggleWidth) - 12);
    toggle->setDefaultAction(sidebarAction);
    toggleCapsule->add(toggle);
    lead->addWidget(toggleCapsule, 0, Qt::AlignVCenter);
    leading->setFixedWidth(int(t::preview_sidebarWidth));
    headerLayout->addWidget(leading);
    side->addWidget(sidebarHeader);
    side->addSpacing(int(t::preview_thumbTop - t::preview_toolbarHeight));

    pages = new PageList;
    pages->setObjectName(u"pages"_s);
    installScroll(pages, [] { return theme().dark; });
    thumbTimer = new QTimer(this);
    thumbTimer->setSingleShot(true);
    connect(thumbTimer, &QTimer::timeout, this, &PreviewWindow::drawNextThumbnail);
    connect(pages->verticalScrollBar(), &QScrollBar::valueChanged, this, &PreviewWindow::refreshThumbnails);
    connect(pages->verticalScrollBar(), &QScrollBar::rangeChanged, this, &PreviewWindow::refreshThumbnails);
    // the pages before and after this one, so turning to them doesn't wait
    aheadTimer = new QTimer(this);
    aheadTimer->setSingleShot(true);
    connect(aheadTimer, &QTimer::timeout, this, &PreviewWindow::drawAhead);
    searchTimer = new QTimer(this);
    searchTimer->setSingleShot(true);
    searchTimer->setInterval(200);
    connect(searchTimer, &QTimer::timeout, this, &PreviewWindow::startSearch);
    results = new ResultList;
    results->hide();
    side->addWidget(results, 1);
    connect(results, &ResultList::pageChosen, this, [this](int page) { pages->setCurrentRow(page, QItemSelectionModel::ClearAndSelect); });
    side->addWidget(pages, 1);
    connect(pages, &QListWidget::currentRowChanged, this, &PreviewWindow::updatePage);
    connect(pages, &PageList::filesDropped, this, [this](const QStringList &files, int before) { insertFiles(files, before); });
    connect(pages, &PageList::pagesDropped, this, &PreviewWindow::insertPages);
    pages->copyPages = [this](const QList<int> &rows, QString *error) { canvas->commit(); return doc.copyOfPages(rows, error); };
    connect(pages, &PageList::removeRequested, this, &PreviewWindow::removePages);
    connect(pages, &PageList::moveRequested, this, [this](const QList<int> &rows, int before) {
        canvas->commit();
        if (!doc.movePages(rows, before)) return;
        int first = before;
        for (int r : rows) if (r < before) --first;
        QList<int> now;
        for (int i = 0; i < rows.size(); ++i) now.append(first + i);
        doc.setCurrentPage(now.first());           // the moved page is the one looked at
        refreshPages(now);
    });

    // content: unified toolbar, Markup row, page
    auto *content = transparent(new QWidget);
    auto *column = new QVBoxLayout(content);
    column->setContentsMargins(0, 0, 0, 0);
    column->setSpacing(0);
    toolbar = buildToolbar();
    markupBar = buildMarkupBar();
    markupBar->hide();
    column->addWidget(toolbar);
    column->addWidget(markupBar);
    resultBar = new ResultBar;
    resultBar->hide();
    column->addWidget(resultBar);
    connect(resultBar, &ResultBar::sortChanged, this, [this](bool rank) { results->sort(rank); });
    connect(resultBar, &ResultBar::step, this, &PreviewWindow::searchNext);
    connect(resultBar, &ResultBar::done, this, [this] { searchField->clear(); endSearch(); canvas->setFocus(); });
    column->addSpacing(1);   // separator line

    canvas = new PageCanvas(doc);
    canvas->setAutoFillBackground(false);
    scroll = new QScrollArea;
    scroll->setAccessibleName(tr("Document"));
    installScroll(scroll, [] { return theme().dark; });
    scroll->setWidget(canvas);
    scroll->setWidgetResizable(false);
    scroll->setAlignment(Qt::AlignCenter);
    scroll->setFrameShape(QFrame::NoFrame);
    scroll->setStyleSheet(u"QScrollArea { background: transparent; border: none; }"_s);
    scroll->viewport()->setAutoFillBackground(false);
    column->addWidget(scroll, 1);
    empty = buildEmptyState();
    column->addWidget(empty, 1);

    root->addWidget(sidebar);
    root->addWidget(content, 1);
    frame->sidebar = sidebar;
    frame->toolbar = toolbar;
    frame->markupBar = markupBar;
    setCentralWidget(frame);

    connect(canvas, &PageCanvas::selectionChanged, this, &PreviewWindow::syncCropActions);
    connect(canvas, &PageCanvas::annotationsChanged, this, [this] { refreshThumbnails(); refreshTitle(); });
    connect(canvas, &PageCanvas::fieldChanged, this, [this] { render(); refreshThumbnails(); refreshTitle(); });
    connect(canvas, &PageCanvas::annotationSelected, this, [this](int i) { deleteAction->setEnabled(i >= 0); });
    connect(canvas, &PageCanvas::toolChanged, this, [this](int tool) {
        const QList<QAction *> list = tools->actions();
        if (tool >= 0 && tool < list.size()) list.at(tool)->setChecked(true);
        shapesButton->setChecked(tool >= PageCanvas::Line && tool <= PageCanvas::Oval);
    });

    buildMenus();
    qApp->installEventFilter(this);
    connect(QGuiApplication::styleHints(), &QStyleHints::colorSchemeChanged, this, [this] { applyTheme(); });
    syncCropActions();
    syncDocumentActions();
    refreshTitle();
}

// ---------------------------------------------------------------- actions & menus
void PreviewWindow::buildActions()
{
    auto make = [this](const QString &text, const QKeySequence &key = {}) {
        auto *a = new QAction(text, this);
        if (!key.isEmpty()) a->setShortcut(key);
        addAction(a);   // shortcuts work while the (global) menu bar is hidden
        return a;
    };
    openAction = make(tr("Open…"), QKeySequence::Open);
    connect(openAction, &QAction::triggered, this, &PreviewWindow::openFile);
    exportAction = make(tr("Export…"), QKeySequence(u"Ctrl+Shift+S"_s));
    connect(exportAction, &QAction::triggered, this, &PreviewWindow::saveAs);
    closeAction = make(tr("Close"), QKeySequence::Close);
    connect(closeAction, &QAction::triggered, this, &QWidget::close);
    printAction = make(tr("Print…"), QKeySequence::Print);
    connect(printAction, &QAction::triggered, this, &PreviewWindow::printDocument);
    findAction = make(tr("Find…"), QKeySequence::Find);
    connect(findAction, &QAction::triggered, this, [this] { searchField->setFocus(); searchField->selectAll(); });
    findNextAction = make(tr("Find Next"), QKeySequence(u"Ctrl+G"_s));
    connect(findNextAction, &QAction::triggered, this, [this] { searchNext(1); });
    findPreviousAction = make(tr("Find Previous"), QKeySequence(u"Ctrl+Shift+G"_s));
    connect(findPreviousAction, &QAction::triggered, this, [this] { searchNext(-1); });
    nextPageAction = make(tr("Next Page"), QKeySequence(u"Alt+Down"_s));
    connect(nextPageAction, &QAction::triggered, this, [this] { pages->setCurrentRow(std::min(doc.pageCount() - 1, doc.currentPage() + 1), QItemSelectionModel::ClearAndSelect); });
    previousPageAction = make(tr("Previous Page"), QKeySequence(u"Alt+Up"_s));
    connect(previousPageAction, &QAction::triggered, this, [this] { pages->setCurrentRow(std::max(0, doc.currentPage() - 1), QItemSelectionModel::ClearAndSelect); });
    saveAction = make(tr("Save"), QKeySequence::Save);
    connect(saveAction, &QAction::triggered, this, [this] { save(); });
    saveAsAction = make(tr("Save As…"), QKeySequence(u"Ctrl+Alt+Shift+S"_s));
    connect(saveAsAction, &QAction::triggered, this, [this] { savePdfAs(); });
    renameAction = make(tr("Rename or Move…"), {});
    connect(renameAction, &QAction::triggered, this, [this] { titleClicked(false); });
    undoAction = make(tr("Undo"), QKeySequence::Undo);
    connect(undoAction, &QAction::triggered, this, [this] { stepHistory(true); });
    redoAction = make(tr("Redo"), QKeySequence(u"Ctrl+Shift+Z"_s));
    connect(redoAction, &QAction::triggered, this, [this] { stepHistory(false); });
    deletePageAction = make(tr("Delete Page"));
    connect(deletePageAction, &QAction::triggered, this, [this] { removePages(pages->selectedRows()); });
    insertAction = make(tr("Page from File…"));
    connect(insertAction, &QAction::triggered, this, &PreviewWindow::insertFromFile);
    deleteAction = make(tr("Delete"));
    connect(deleteAction, &QAction::triggered, this, [this] { canvas->deleteSelected(); });
    deleteAction->setEnabled(false);

    fitAction = make(u"Fit"_s);   // toolbar/test handle; the menu item is "Zoom to Fit"
    connect(fitAction, &QAction::triggered, this, &PreviewWindow::fit);
    zoomFitAction = make(tr("Zoom to Fit"), QKeySequence(u"Ctrl+9"_s));
    zoomFitAction->setShortcuts({QKeySequence(u"Ctrl+9"_s), QKeySequence(u"Meta+9"_s)});   // keyd sends Cmd+9 as Meta+9 (it only turns 0-2 into Ctrl)
    connect(zoomFitAction, &QAction::triggered, this, &PreviewWindow::fit);
    actualSizeAction = make(tr("Actual Size"), QKeySequence(u"Ctrl+0"_s));
    actualSizeAction->setToolTip(tr("Actual Size"));
    connect(actualSizeAction, &QAction::triggered, this, [this] { setZoom(1.0); });
    zoomInAction = make(tr("Zoom In"), QKeySequence::ZoomIn);
    connect(zoomInAction, &QAction::triggered, this, [this] { setZoom(factor * 1.25); });
    zoomOutAction = make(tr("Zoom Out"), QKeySequence::ZoomOut);
    connect(zoomOutAction, &QAction::triggered, this, [this] { setZoom(factor / 1.25); });

    sidebarAction = make(tr("Hide Sidebar"), QKeySequence(u"Ctrl+Alt+S"_s));
    sidebarAction->setToolTip(tr("Sidebar"));
    connect(sidebarAction, &QAction::triggered, this, [this] { setSidebarVisible(!sidebar->isVisible()); });
    markupAction = make(tr("Show Markup Toolbar"), QKeySequence(u"Ctrl+Shift+A"_s));
    markupAction->setCheckable(true);
    markupAction->setToolTip(tr("Markup"));
    connect(markupAction, &QAction::toggled, this, &PreviewWindow::setMarkupToolbarVisible);

    rotateAction = make(u"Rotate"_s);
    rotateAction->setToolTip(tr("Rotate Left"));
    connect(rotateAction, &QAction::triggered, this, &PreviewWindow::rotate);
    rotateLeftAction = make(tr("Rotate Left"), QKeySequence(u"Ctrl+L"_s));
    connect(rotateLeftAction, &QAction::triggered, this, &PreviewWindow::rotate);
    rotateRightAction = make(tr("Rotate Right"), QKeySequence(u"Ctrl+R"_s));
    connect(rotateRightAction, &QAction::triggered, this, [this] { turnPages(90); });

    cropAction = make(u"Crop"_s, QKeySequence(u"Ctrl+K"_s));
    cropAction->setToolTip(tr("Crop to the rectangular selection"));
    connect(cropAction, &QAction::triggered, this, &PreviewWindow::cropOrSelect);
    applyCropAction = make(u"Apply Crop"_s);
    connect(applyCropAction, &QAction::triggered, this, &PreviewWindow::applyCrop);
    cancelCropAction = make(u"Cancel Crop"_s);
    connect(cancelCropAction, &QAction::triggered, this, [this] { canvas->clearSelection(); });
    adjustSizeAction = make(tr("Adjust Size…"));
    adjustSizeAction->setToolTip(tr("Adjust Size"));
    connect(adjustSizeAction, &QAction::triggered, this, &PreviewWindow::showAdjustSize);
    inspectorAction = make(tr("Show Inspector"), QKeySequence(u"Ctrl+I"_s));
    inspectorAction->setToolTip(tr("Info"));
    connect(inspectorAction, &QAction::triggered, this, &PreviewWindow::showInspector);

    tools = new QActionGroup(this);
    tools->setExclusive(true);
    auto tool = [this](const QString &text, PageCanvas::Tool kind) {
        auto *a = new QAction(text, this);
        a->setCheckable(true);
        tools->addAction(a);
        connect(a, &QAction::triggered, this, [this, kind, a] {
            canvas->setTool(kind);
            if (kind >= PageCanvas::Line && kind <= PageCanvas::Oval) lastShape = a;
        });
        return a;
    };
    // order matches PageCanvas::Tool
    selectTool = tool(tr("Rectangular Selection"), PageCanvas::Select);
    sketchTool = tool(tr("Sketch"), PageCanvas::Sketch);
    lineTool = tool(tr("Line"), PageCanvas::Line);
    arrowTool = tool(tr("Arrow"), PageCanvas::Arrow);
    rectangleTool = tool(tr("Rectangle"), PageCanvas::Rectangle);
    ovalTool = tool(tr("Oval"), PageCanvas::Oval);
    textTool = tool(tr("Text"), PageCanvas::Text);
    highlightTool = tool(tr("Highlight"), PageCanvas::Highlight);
    selectTool->setChecked(true);
    lastShape = rectangleTool;
    const QList<QPair<QAction *, QString>> icons{{selectTool, u"square.dashed"_s}, {sketchTool, u"scribble"_s},
        {lineTool, u"line.diagonal"_s}, {arrowTool, u"arrow.up.right"_s}, {rectangleTool, u"rectangle"_s},
        {ovalTool, u"circle"_s}, {textTool, u"character.textbox"_s}, {highlightTool, u"highlighter"_s}};
    for (const auto &[action, symbol] : icons)
        action->setIcon(QIcon(symbolPixmap(symbol, theme().label, 16, devicePixelRatioF())));
}

void PreviewWindow::buildMenus()
{
    QMenu *file = menuBar()->addMenu(tr("File"));
    file->addAction(openAction);
    file->addSeparator();
    file->addAction(closeAction);
    file->addAction(saveAction);
    file->addAction(saveAsAction);
    file->addAction(renameAction);
    file->addAction(exportAction);
    file->addSeparator();
    file->addAction(printAction);
    QMenu *edit = menuBar()->addMenu(tr("Edit"));
    edit->addAction(undoAction);
    edit->addAction(redoAction);
    edit->addSeparator();
    edit->addAction(deleteAction);
    edit->addAction(deletePageAction);
    edit->addSeparator();
    edit->addMenu(tr("Insert"))->addAction(insertAction);
    edit->addSeparator();
    QMenu *find = edit->addMenu(tr("Find"));
    for (QAction *a : {findAction, findNextAction, findPreviousAction}) find->addAction(a);
    edit->addSeparator();
    edit->addAction(tr("Emoji && Symbols"), QKeySequence(Qt::META | Qt::CTRL | Qt::Key_Space), this, [] {   // the shell's; its global shortcut comes first
        QDBusConnection::sessionBus().asyncCall(QDBusMessage::createMethodCall(u"org.shelf.Shell"_s, u"/Emoji"_s, u"org.shelf.Emoji"_s, u"Show"_s));
    });
    QMenu *view = menuBar()->addMenu(tr("View"));
    view->addAction(sidebarAction);
    view->addAction(markupAction);
    view->addSeparator();
    view->addAction(actualSizeAction);
    view->addAction(zoomFitAction);
    view->addAction(zoomInAction);
    view->addAction(zoomOutAction);
    QMenu *go = menuBar()->addMenu(tr("Go"));
    go->addAction(previousPageAction);
    go->addAction(nextPageAction);
    QMenu *toolsMenu = menuBar()->addMenu(tr("Tools"));
    toolsMenu->addAction(inspectorAction);
    toolsMenu->addSeparator();
    toolsMenu->addAction(rotateLeftAction);
    toolsMenu->addAction(rotateRightAction);
    toolsMenu->addSeparator();
    toolsMenu->addAction(adjustSizeAction);
    toolsMenu->addAction(cropAction);
    QMenu *annotate = toolsMenu->addMenu(tr("Annotate"));
    for (QAction *a : {rectangleTool, ovalTool, lineTool, arrowTool, textTool, highlightTool, sketchTool}) annotate->addAction(a);
    QMenu *signature = annotate->addMenu(tr("Signature"));
    signature->setObjectName(u"signatureSubmenu"_s);
    fillSignatureMenu(signature, false);
    connect(signature, &QMenu::aboutToShow, this, [this, signature] { fillSignatureMenu(signature, false); });
    // Shelf's menu bar shows it globally (AppMenu); without a global menu it would sit inside the window
    if (!menuBar()->isNativeMenuBar()) menuBar()->hide();
}

QMenu *PreviewWindow::colorMenu(const QString &title, bool allowNone, const std::function<void(const QColor &)> &apply)
{
    auto *menu = new QMenu(title, this);
    auto swatch = [](const QColor &c) {
        QPixmap pm(14, 14);
        pm.fill(Qt::transparent);
        QPainter p(&pm);
        p.setRenderHint(QPainter::Antialiasing);
        p.setPen(QPen(theme().capsuleStroke, 1));
        p.setBrush(c);
        p.drawEllipse(QRectF(0.5, 0.5, 13, 13));
        return QIcon(pm);
    };
    if (allowNone)
        connect(menu->addAction(tr("No Fill")), &QAction::triggered, this, [apply] { apply(QColor(Qt::transparent)); });
    for (const NamedColor &c : markupPalette()) {
        const QColor color = c.color;
        connect(menu->addAction(swatch(color), c.name), &QAction::triggered, this, [apply, color] { apply(color); });
    }
    menu->addSeparator();
    connect(menu->addAction(tr("Show Colors…")), &QAction::triggered, this, [this, apply] {
        const QColor c = QColorDialog::getColor(canvas->strokeColor(), this, tr("Colors"));
        if (c.isValid()) apply(c);
    });
    return menu;
}

// ---------------------------------------------------------------- signatures
void PreviewWindow::fillSignatureMenu(QMenu *menu, bool rows)
{
    menu->clear();
    const QList<Signature> all = SignatureStore::load();
    for (int i = 0; i < all.size(); ++i) {
        const Signature &s = all.at(i);
        const auto place = [this, s] { if (doc.pageCount()) { showMarkup(); canvas->addSignature(s); } };
        if (!rows) {
            connect(menu->addAction(tr("Signature %1").arg(i + 1)), &QAction::triggered, this, place);
            continue;
        }
        auto *row = new SignatureRow(s);
        auto *a = new QWidgetAction(menu);
        a->setDefaultWidget(row);
        menu->addAction(a);
        connect(row, &SignatureRow::chosen, this, [menu, place] { menu->close(); place(); });
        connect(row, &SignatureRow::deleteRequested, this, [this, menu, id = s.id] {
            menu->close();
            QString error;
            if (!SignatureStore::remove(id, &error)) Alert::show(this, tr("The signature couldn’t be deleted."), error);
        });
    }
    if (!all.isEmpty()) menu->addSeparator();
    connect(menu->addAction(tr("Create Signature…")), &QAction::triggered, this, &PreviewWindow::createSignature);
}

void PreviewWindow::createSignature()
{
    auto *d = new SignatureDialog(this);
    d->setAttribute(Qt::WA_DeleteOnClose);
    connect(d, &QDialog::accepted, this, [this, d] {
        const Signature s = d->signature();
        QString error;
        if (!SignatureStore::add(s, &error)) Alert::show(this, tr("The signature couldn’t be kept for next time."), error);
        if (doc.pageCount()) { showMarkup(); canvas->addSignature(s); }
    });
    d->open();
}

// ---------------------------------------------------------------- toolbar rows
QWidget *PreviewWindow::buildToolbar()
{
    auto *bar = transparent(new QWidget);
    bar->setFixedHeight(int(t::preview_toolbarHeight));
    auto *l = new QHBoxLayout(bar);
    l->setContentsMargins(int(t::preview_titleX), 0, int(t::preview_rightInset), 0);
    l->setSpacing(int(t::preview_capsuleGap));
    titleBlock = new TitleBlock;
    l->addWidget(titleBlock, 1);
    connect(titleBlock, &TitleBlock::titleClicked, this, &PreviewWindow::titleClicked);
    connect(titleBlock, &TitleBlock::fileMoved, this, [this](const QString &from, const QString &to) {
        if (doc.path() != from) return;            // another file is shown by now
        doc.movedTo(to);
        refreshTitle();
    });

    auto button = [](const QString &symbol, QAction *action, bool chevron = false) {
        auto *b = new ToolbarButton(symbol);
        if (action) b->setDefaultAction(action);
        b->setChevron(chevron);
        return b;
    };
    auto *zoom = new Capsule;
    zoom->add(button(u"minus.magnifyingglass"_s, zoomOutAction));
    zoom->add(button(u"1.magnifyingglass"_s, actualSizeAction));
    zoom->add(button(u"plus.magnifyingglass"_s, zoomInAction));
    l->addWidget(zoom, 0, Qt::AlignVCenter);

    auto *highlight = new Capsule;
    highlight->add(button(u"highlighter"_s, highlightTool));
    auto *highlightColors = new ToolbarButton(u"chevron.down"_s);
    highlightColors->setFixedSegmentWidth(30);
    highlightColors->setGlyphSize(int(t::preview_markupIconSize) - 5);
    highlightColors->setToolTip(tr("Highlight Color"));
    highlightColors->setPopupMode(QToolButton::InstantPopup);
    auto *hlMenu = new QMenu(this);
    for (const NamedColor &c : highlightPalette()) {
        const QColor color = c.color;
        connect(hlMenu->addAction(c.name), &QAction::triggered, this, [this, color] {
            canvas->setHighlightColor(color);
            highlightTool->trigger();
        });
    }
    highlightColors->setMenu(hlMenu);
    highlight->add(highlightColors);
    l->addWidget(highlight, 0, Qt::AlignVCenter);

    auto *rotate = new Capsule;
    rotate->add(button(u"rotate.left"_s, rotateAction));
    l->addWidget(rotate, 0, Qt::AlignVCenter);

    auto *markup = new Capsule;
    markup->add(button(u"pencil.tip.crop.circle"_s, markupAction));
    l->addWidget(markup, 0, Qt::AlignVCenter);

    auto *infoShare = new Capsule(nullptr, false);
    infoShare->add(button(u"info"_s, inspectorAction));
    auto *share = new ToolbarButton(u"square.and.arrow.up"_s);
    share->setToolTip(tr("Share"));
    share->setPopupMode(QToolButton::InstantPopup);
    auto *shareMenu = new QMenu(this);
    shareMenu->addAction(exportAction);
    share->setMenu(shareMenu);
    infoShare->add(share);
    l->addWidget(infoShare, 0, Qt::AlignVCenter);

    searchField = new QLineEdit;
    searchField->setAccessibleName(tr("Search"));
    searchField->setObjectName(u"search"_s);
    searchField->setPlaceholderText(tr("Search"));
    searchField->setFixedSize(int(t::preview_searchWidth), int(t::preview_capsuleHeight));
    searchField->setFont(uiFont(13, QFont::Normal));
    searchField->setClearButtonEnabled(true);
    connect(searchField, &QLineEdit::textChanged, this, &PreviewWindow::searchTyped);
    connect(searchField, &QLineEdit::returnPressed, this, [this] { searchNext(QGuiApplication::keyboardModifiers() & Qt::ShiftModifier ? -1 : 1); });
    l->addWidget(searchField, 0, Qt::AlignVCenter);
    return bar;
}

QWidget *PreviewWindow::buildMarkupBar()
{
    auto *bar = transparent(new QWidget);
    bar->setObjectName(u"markupBar"_s);
    bar->setFixedHeight(int(t::preview_markupBarHeight));
    auto *l = new QHBoxLayout(bar);
    l->setContentsMargins(int(t::preview_titleX), 0, int(t::preview_rightInset), 0);
    l->setSpacing(2);
    l->addStretch(1);
    auto button = [l](const QString &symbol, QAction *action) {
        auto *b = new ToolbarButton(symbol, ToolbarButton::Markup);
        if (action) b->setDefaultAction(action);
        l->addWidget(b, 0, Qt::AlignVCenter);
        return b;
    };
    auto menuButton = [l](const QString &symbol, const QString &tip, QMenu *menu) {
        auto *b = new ToolbarButton(symbol, ToolbarButton::Markup);
        b->setToolTip(tip);
        b->setChevron(true);
        b->setPopupMode(QToolButton::InstantPopup);
        b->setMenu(menu);
        l->addWidget(b, 0, Qt::AlignVCenter);
        return b;
    };
    auto gap = [l] { l->addSpacing(int(t::preview_capsuleGap) * 2); };

    button(u"square.dashed"_s, selectTool);
    button(u"scribble"_s, sketchTool);
    auto *shapes = new QMenu(this);
    for (QAction *a : {lineTool, arrowTool, rectangleTool, ovalTool}) shapes->addAction(a);
    shapesButton = menuButton(u"square.on.circle"_s, tr("Shapes"), shapes);
    shapesButton->setCheckable(true);
    button(u"character.textbox"_s, textTool);
    auto *signatures = newMenu(this);
    signatures->setObjectName(u"signatureMenu"_s);
    connect(signatures, &QMenu::aboutToShow, this, [this, signatures] { fillSignatureMenu(signatures, true); });
    signButton = menuButton(u"signature"_s, tr("Sign"), signatures);
    button(u"arrow.up.left.and.arrow.down.right"_s, adjustSizeAction);
    gap();

    auto *style = new QMenu(this);
    for (qreal w : {1.0, 2.0, 3.0, 5.0, 8.0, 12.0}) {
        connect(style->addAction(tr("%1 pt").arg(w)), &QAction::triggered, this, [this, w] { canvas->setLineWidth(w); });
    }
    menuButton(u"lineweight"_s, tr("Shape Style"), style);
    borderButton = menuButton(u"square"_s, tr("Border Color"), colorMenu(tr("Border Color"), false, [this](const QColor &c) {
        canvas->setStrokeColor(c);
        borderButton->setTint(c);
    }));
    borderButton->setTint(canvas ? canvas->strokeColor() : Annotation::defaultStroke());
    fillButton = menuButton(u"square.slash"_s, tr("Fill Color"), colorMenu(tr("Fill Color"), true, [this](const QColor &c) {
        canvas->setFillColor(c);
        fillButton->setSymbol(c.alpha() ? u"square.fill"_s : u"square.slash"_s);
        fillButton->setTint(c.alpha() ? c : QColor());
    }));
    auto *textStyle = new QMenu(this);
    for (int size : {12, 18, 24, 36, 48, 64, 96}) {
        connect(textStyle->addAction(tr("%1 pt").arg(size)), &QAction::triggered, this, [this, size] { canvas->setFontSize(size); });
    }
    menuButton(u"textformat"_s, tr("Text Style"), textStyle);
    gap();
    button(u"crop"_s, cropAction);
    l->addStretch(1);
    return bar;
}

// ---------------------------------------------------------------- document
void PreviewWindow::openFile()
{
    const QString p = QFileDialog::getOpenFileName(this, tr("Open"), {},
        tr("Images and PDF (*.png *.jpg *.jpeg *.bmp *.gif *.webp *.tif *.tiff *.pdf);;All files (*)"));
    if (!p.isEmpty()) beforeLeaving([this, p] { openInteractively(p); });
}

void PreviewWindow::openInteractively(const QString &path, bool markup, const QString &complaint)
{
    const QString name = QFileInfo(path).fileName();
    const auto opened = [this, markup] {
        if (markup) showMarkup();
        if (!isVisible()) show();   // started with a locked file: only the question was there
    };
    QString error;
    if (complaint.isEmpty()) {
        if (loadDocument(path, &error)) { opened(); return; }
        if (!doc.needsPassword()) {
            Alert::show(this, tr("The file “%1” couldn’t be opened.").arg(name), error);
            return;
        }
    }
    // between two questions no window is open, and the app must not take that for the end
    QGuiApplication::setQuitOnLastWindowClosed(false);
    const auto settled = [] { QGuiApplication::setQuitOnLastWindowClosed(true); };
    asking = true;
    Alert::ask(this, {tr("“%1” is protected with a password.").arg(name), tr("Enter the password to open this document."),
                      {{u"cancel"_s, tr("Cancel"), AlertButton::Cancel}, {u"open"_s, tr("Open"), AlertButton::Default}}, true, complaint == u" " ? QString() : complaint},
               [this, path, markup, name, opened, settled](const QString &id, const QString &typed) {
                   asking = false;
                   if (id != u"open") {
                       settled();
                       if (doc.pageCount() == 0 && !isVisible()) QTimer::singleShot(0, qApp, &QCoreApplication::quit);
                       return;
                   }
                   QString error, password(typed.constData(), typed.size());
                   const bool ok = loadDocument(path, &error, password);
                   password.fill(u'\0');
                   if (ok) { opened(); settled(); }
                   else if (doc.needsPassword()) QTimer::singleShot(0, this, [this, path, markup, error] { openInteractively(path, markup, error); });
                   else { Alert::show(this, tr("The file “%1” couldn’t be opened.").arg(name), error); settled(); }
               });
}

bool PreviewWindow::loadDocument(const QString &path, QString *error, const QString &password)
{
    QString e;
    if (!doc.open(path, &e, password)) {
        if (error) *error = e;
        return false;
    }
    searchField->clear();
    endSearch();
    startWorker();
    canvas->reset();
    playing = u" "_s;   // also when it is the same file again
    refreshPages();
    syncDocumentActions();
    refreshTitle();
    fitMode = true;
    fit();
    return true;
}

void PreviewWindow::startWorker()
{
    delete worker;                                 // waits for the page it is drawing
    worker = doc.makeWorker(this);
    if (worker) {
        connect(worker, &PdfWorker::found, this, &PreviewWindow::takeHit);
        connect(worker, &PdfWorker::searched, this, [this](const QString &query) {
            if (query != searchingFor) return;
            searchRunning = false;
            resultBar->setFound(results->count(), false);
        });
        connect(worker, &PdfWorker::drawn, this, [this](quint64 name, const QImage &image) {
            doc.keepPicture(name, image);
            if (sketchy && doc.look(doc.currentPage()).first == name) render();
        });
        worker->start(QThread::LowPriority);
    }
}

bool PreviewWindow::exportImage(const QString &path) const
{
    return doc.saveImage(path, QFileInfo(path).suffix().toLatin1());
}

void PreviewWindow::playOrStop()
{
    const bool play = doc.pictures() > 1 && !doc.isPdf() && !doc.edited() && mayPlay->allowed() && isVisible() && !isMinimized();
    const QString file = play ? doc.path() : QString();
    if (file == playing) return;
    playing = file;
    animation->stop();
    canvas->showFrame({});
    if (play) animation->play(file);
}

void PreviewWindow::refreshTitle()
{
    playOrStop();
    undoAction->setEnabled(doc.canUndo());
    redoAction->setEnabled(doc.canRedo());
    saveAction->setEnabled(doc.edited());
    findChild<TrafficLights *>()->setEdited(doc.edited());
    titleBlock->setFile(doc.pageCount() ? doc.path() : QString(), !doc.edited());
    if (doc.pageCount() == 0) {
        titleBlock->setText(tr("Preview"), QString());
        setWindowTitle(tr("Preview"));
        return;
    }
    setWindowTitle(doc.edited() ? tr("%1 — Edited").arg(doc.title()) : doc.title());
    QStringList sub;
    if (doc.pageCount() > 1) sub << tr("Page %1 of %2").arg(doc.currentPage() + 1).arg(doc.pageCount());
    if (doc.edited()) sub << tr("Edited");
    titleBlock->setText(doc.title(), sub.join(u" — "_s));
}

// The title: Cmd+click = the folders the file is in, a click = its name and place
void PreviewWindow::titleClicked(bool pathMenu)
{
    if (asking || leaving || doc.pageCount() == 0) return;
    const QPoint at = titleBlock->mapTo(this, QPoint(0, (titleBlock->height() + int(t::preview_titleSize)) / 2 + int(t::documentTitle_gap)));
    if (pathMenu) {
        documentPathMenu(doc.path(), this)->popup(mapToGlobal(at));
        return;
    }
    auto *p = new DocumentPopover(doc.path(), true, this);
    connect(p, &DocumentPopover::wanted, this, [this, p, file = doc.path()](const QString &path) { if (file == doc.path()) moveFile(path, p); });
    p->showAt(at);
}

void PreviewWindow::moveFile(const QString &path, DocumentPopover *from)
{
    const Document::Saved r = doc.moveTo(path);
    if (r == Document::Saved::Failed && from->isVisible()) {
        from->complain(doc.reason());
        return;
    }
    from->close();
    refreshTitle();
    if (r == Document::Saved::Conflict)
        Alert::show(this, tr("The document “%1” is no longer where it was.").arg(doc.title()), tr("It was moved, renamed or deleted. What you see here is still complete: Save As or Export puts it into a file again."));
    else if (r == Document::Saved::Failed)
        Alert::show(this, tr("The document “%1” couldn’t be moved.").arg(doc.title()), doc.reason());
}

void PreviewWindow::refreshThumbnails() { thumbTimer->start(0); }

// Only what the sidebar shows, and a screenful around it, has pictures; pages scrolled far away give theirs back.
void PreviewWindow::drawNextThumbnail()
{
    const int count = std::min(doc.pageCount(), pages->count());
    if (!count) return;
    const int pitch = ThumbnailDelegate::cellSize().height();
    const int first = std::clamp(-pages->visualItemRect(pages->item(0)).top() / pitch, 0, count - 1);
    const int fits = pages->viewport()->height() / pitch + 2;
    const qreal dpr = devicePixelRatioF();
    const int from = std::max(0, first - fits), to = std::min(count, first + 2 * fits);
    // before the drawing, which may stop halfway: scrolling without a pause must not collect pictures
    for (auto it = pagesWithThumbs.begin(); it != pagesWithThumbs.end();) {
        if (*it >= from - 2 * fits && *it < to + 2 * fits) { ++it; continue; }
        if (QListWidgetItem *item = pages->item(*it))
            for (int role : {0, 1, 2, 3}) item->setData(Qt::UserRole + role, {});
        it = pagesWithThumbs.erase(it);
    }
    // in sight first, then below, then above
    QList<int> order;
    for (int i = first; i < to; ++i) order.append(i);
    for (int i = first - 1; i >= from; --i) order.append(i);
    bool drew = false;
    for (int i : std::as_const(order)) {
        QListWidgetItem *item = pages->item(i);
        const auto look = doc.look(i);
        if (item->data(Qt::UserRole + 1).toULongLong() == look.first && item->data(Qt::UserRole + 2).toULongLong() == look.second
            && item->data(Qt::UserRole + 3).toReal() == dpr) continue;
        QPixmap pm;
        if (const QPixmap *kept = thumbs.object(look); kept && kept->devicePixelRatio() == dpr) pm = *kept;
        else if (drew) { thumbTimer->start(0); return; }   // one drawing per turn: scrolling and typing go on
        else {
            pm = QPixmap::fromImage(doc.smallPage(i, ThumbnailDelegate::thumbnailSize() * dpr));
            pm.setDevicePixelRatio(dpr);
            thumbs.insert(look, new QPixmap(pm));
            drew = true;
        }
        item->setData(Qt::UserRole, pm);
        item->setData(Qt::UserRole + 1, look.first);
        item->setData(Qt::UserRole + 2, look.second);
        item->setData(Qt::UserRole + 3, dpr);
        pagesWithThumbs.insert(i);
    }
}

void PreviewWindow::updatePage(int row)
{
    if (row < 0) return;
    canvas->commit();
    doc.setCurrentPage(row);
    canvas->reset();
    refreshTitle();
    if (!searchingFor.isEmpty()) results->selectPage(row);
    showMatches();
    fitMode = true;
    fit();
}

void PreviewWindow::fit()
{
    const QSize im = doc.pageSize(doc.currentPage());
    if (im.isEmpty()) return;
    const QSize a = scroll->viewport()->size();
    fitMode = true;
    factor = std::max(0.01, std::min(double(a.width()) / im.width(), double(a.height()) / im.height()));
    render();
}

void PreviewWindow::setZoom(double value)
{
    fitMode = false;
    factor = std::clamp(value, 0.05, 16.0);
    render();
}

void PreviewWindow::rotate()
{
    turnPages(-90);   // the toolbar button rotates left, like Preview's
}

void PreviewWindow::render()
{
    const QSize full = doc.pageSize(doc.currentPage());
    if (full.isEmpty()) return;
    const QSize size = (QSizeF(full) * factor).toSize().expandedTo(QSize(1, 1));
    const qreal dpr = devicePixelRatioF();
    // never more pixels than the page picture has: at 16x that would be gigabytes (the canvas scales up what shows)
    const QSize wanted = (size * dpr).boundedTo(full);
    if (doc.look(doc.currentPage()).first != shown.first || shownSize != wanted || canvas->pixmap().isNull()) {
        // A page that isn't drawn yet: its thumbnail, enlarged, until the worker has it. Turning never waits.
        QImage im;
        PdfWorker::Drawing how;
        const auto look = doc.look(doc.currentPage());
        sketchy = worker && worker->isRunning() && !doc.pictureReady(doc.currentPage()) && doc.drawnByFile(doc.currentPage(), &how);
        if (sketchy) {
            if (const QPixmap *thumb = thumbs.object({look.first, 0})) im = thumb->toImage();
            else { im = QImage(8, 8, QImage::Format_RGB32); im.fill(Qt::white); }
        } else {
            im = doc.renderedPage(doc.currentPage());
        }
        if (im.isNull()) return;
        QPixmap p = QPixmap::fromImage(im.size() == wanted ? im : im.scaled(wanted, Qt::IgnoreAspectRatio, Qt::SmoothTransformation));
        p.setDevicePixelRatio(dpr);
        canvas->setPixmap(p);
        shown = sketchy ? QPair<quint64, quint64>() : look;
        shownSize = wanted;
    }
    canvas->resize(size);
    if (sketchy) drawAhead();
    else aheadTimer->start(0);
}

void PreviewWindow::saveAs()
{
    if (doc.pageCount() == 0) return;
    const QString p = QFileDialog::getSaveFileName(this, tr("Export As"), QFileInfo(doc.path()).completeBaseName(),
                                                   tr("PNG (*.png);;JPEG (*.jpg);;TIFF (*.tif);;BMP (*.bmp)"));
    if (!p.isEmpty() && !exportImage(p))
        Alert::show(this, tr("The document “%1” couldn’t be exported.").arg(QFileInfo(p).fileName()),
                    tr("Check that you can write to “%1” and that the disk isn’t full.").arg(QFileInfo(p).dir().dirName()));
}

// ---------------------------------------------------------------- pages of a PDF
void PreviewWindow::refreshPages(const QList<int> &select)
{
    canvas->reset();
    pages->blockSignals(true);
    pages->clear();
    pagesWithThumbs.clear();
    for (int i = 0; i < doc.pageCount(); ++i) pages->addItem(new QListWidgetItem(tr("Page %1").arg(i + 1)));
    pages->setCurrentRow(doc.currentPage());
    for (int i : select)
        if (i >= 0 && i < pages->count()) pages->item(i)->setSelected(true);
    pages->blockSignals(false);
    refreshThumbnails();
    refillResults();
    showMatches();
    syncDocumentActions();
    refreshTitle();
    fit();
}

void PreviewWindow::removePages(const QList<int> &rows)
{
    if (rows.isEmpty() || !doc.isPdf()) return;
    canvas->commit();
    if (rows.size() >= doc.pageCount()) {
        Alert::show(this, tr("A PDF needs at least one page."), tr("Keep one page, or move the whole file to the Trash in Finder."));
        return;
    }
    if (doc.removePages(rows)) refreshPages();
}

void PreviewWindow::insertFromFile()
{
    const QStringList files = QFileDialog::getOpenFileNames(this, tr("Insert Page from File"), QFileInfo(doc.path()).path(),
        tr("Images and PDF (*.png *.jpg *.jpeg *.bmp *.gif *.webp *.tif *.tiff *.pdf);;All files (*)"));
    const QList<int> rows = pages->selectedRows();
    if (!files.isEmpty()) insertFiles(files, (rows.isEmpty() ? doc.currentPage() : rows.last()) + 1);
}

// One after the other, as one undo step; a file that can't be used is named, and the others still go in
void PreviewWindow::insertFiles(QStringList files, int before, bool more, const QString &complaint)
{
    if (files.isEmpty()) return;
    canvas->commit();
    const QString path = files.first(), name = QFileInfo(path).fileName();
    const auto take = [this, files, before, more, name, path](const QString &password) {
        QGuiApplication::setOverrideCursor(Qt::WaitCursor);
        const Document::Inserted in = doc.insertFile(path, before, password, more);
        QGuiApplication::restoreOverrideCursor();
        if (in.needsPassword) {
            insertFiles(files, before, more, password.isEmpty() ? u" "_s : in.reason);
            return;
        }
        if (in.count) inserted(in.count, before);
        const auto rest = [this, files, before, more, n = in.count] { insertFiles(files.mid(1), before + n, more || n > 0); };
        if (in.count) rest();
        else Alert::ask(this, {tr("The pages of “%1” couldn’t be inserted.").arg(name), in.reason, {{u"ok"_s, tr("OK"), AlertButton::Default}}},
                        [this, rest](const QString &, const QString &) { QTimer::singleShot(0, this, rest); });
    };
    if (complaint.isEmpty()) { take({}); return; }
    Alert::ask(this, {tr("“%1” is protected with a password.").arg(name), tr("Enter the password to insert its pages."),
                      {{u"cancel"_s, tr("Cancel"), AlertButton::Cancel}, {u"insert"_s, tr("Insert"), AlertButton::Default}}, true, complaint == u" " ? QString() : complaint},
               [this, take, files, before, more](const QString &id, const QString &typed) {
                   if (id != u"insert") { QTimer::singleShot(0, this, [this, files, before, more] { insertFiles(files.mid(1), before, more); }); return; }
                   QString password(typed.constData(), typed.size());
                   // the question is still closing: another one can't come up under it
                   QTimer::singleShot(0, this, [take, password]() mutable { take(password); password.fill(u'\0'); });
                   password.fill(u'\0');
               });
}

void PreviewWindow::inserted(int count, int before)
{
    startWorker();                                 // the old one knows only the pages from before
    QList<int> now;
    for (int i = 0; i < count; ++i) now.append(before + i);
    refreshPages(now);
    if (!searchingFor.isEmpty()) searchTimer->start();
}

void PreviewWindow::insertPages(const QByteArray &pdf, const QString &error, int before)
{
    canvas->commit();
    Document::Inserted in{0, false, error};
    if (!pdf.isEmpty()) {
        QTemporaryDir dir;                         // 0700, gone when this returns
        QFile f(dir.filePath(u"pages.pdf"_s));
        QGuiApplication::setOverrideCursor(Qt::WaitCursor);
        if (dir.isValid() && f.open(QIODevice::WriteOnly | QIODevice::NewOnly) && f.write(pdf) == pdf.size() && f.flush()) in = doc.insertFile(f.fileName(), before);
        else in.reason = SafeSave::reasonFor(ENOSPC, dir.path());
        QGuiApplication::restoreOverrideCursor();
    }
    if (in.count) inserted(in.count, before);
    else Alert::show(this, tr("The pages couldn’t be inserted."), in.reason);
}

void PreviewWindow::turnPages(int degrees)
{
    canvas->commit();
    const QList<int> rows = doc.isPdf() && pages->selectedRows().size() > 1 ? pages->selectedRows() : QList<int>{doc.currentPage()};
    doc.rotatePages(rows, degrees);
    canvas->reset();
    showMatches();
    refreshThumbnails();
    refreshTitle();
    fit();
}

void PreviewWindow::stepHistory(bool back)
{
    canvas->commit();
    back ? doc.undo() : doc.redo();
    refreshPages();
}

// ---------------------------------------------------------------- saving
void PreviewWindow::save(std::function<void(bool)> then)
{
    canvas->commit();
    if (!doc.edited()) { if (then) then(true); return; }
    handleSave(int(doc.save()), std::move(then));
}

void PreviewWindow::handleSave(int result, std::function<void(bool)> then)
{
    refreshTitle();
    const auto done = [then](bool saved) { if (then) then(saved); };
    if (Document::Saved(result) == Document::Saved::Ok) { done(true); return; }
    const bool conflict = Document::Saved(result) == Document::Saved::Conflict;
    AlertSpec spec{tr("The document “%1” could not be saved.").arg(doc.title()),
                   conflict ? tr("The file has been changed by another application. Save Anyway replaces that version with yours.") : doc.reason(),
                   {{u"as"_s, tr("Save As…"), AlertButton::Normal}, {u"cancel"_s, tr("Cancel"), AlertButton::Default}}, false, {}};
    if (conflict) spec.buttons.prepend({u"anyway"_s, tr("Save Anyway"), AlertButton::Destructive});
    if (!conflict && !doc.cantSave().isEmpty()) spec.buttons[0] = {u"export"_s, tr("Export…"), AlertButton::Normal};
    asking = true;
    Alert::ask(this, spec, [this, then, done](const QString &id, const QString &) {
        asking = false;
        if (id == u"anyway") handleSave(int(doc.save(true)), then);
        else if (id == u"as") savePdfAs(then);
        else { if (id == u"export") saveAs(); done(false); }
    });
}

void PreviewWindow::savePdfAs(std::function<void(bool)> then)
{
    canvas->commit();
    const QString why = doc.cantSave();
    if (!why.isEmpty()) { handleSave(int(doc.save()), std::move(then)); return; }
    const QFileInfo fi(doc.path());
    const QString p = QFileDialog::getSaveFileName(this, tr("Save"), fi.filePath(), tr("%1 (*.%2)").arg(fi.suffix().toUpper(), fi.suffix()));
    if (p.isEmpty()) { if (then) then(false); return; }
    QString target = p;
    if (QFileInfo(p).suffix().compare(fi.suffix(), Qt::CaseInsensitive) != 0) {   // the contents are this kind, whatever it is called
        target += u'.' + fi.suffix();
        if (QFileInfo::exists(target)) {
            Alert::show(this, tr("The document couldn’t be saved."), tr("“%1” already exists. Choose another name.").arg(QFileInfo(target).fileName()));
            if (then) then(false);
            return;
        }
    }
    const Document::Saved r = doc.saveTo(target);
    if (r == Document::Saved::Conflict) {   // somebody wrote there in this very moment. (handleSave()'s Save Anyway means the document's own file)
        Alert::show(this, tr("The document couldn’t be saved."), tr("“%1” was just changed by another application.").arg(QFileInfo(target).fileName()));
        if (then) then(false);
        return;
    }
    handleSave(int(r), std::move(then));
}

void PreviewWindow::beforeLeaving(std::function<void()> go)
{
    canvas->commit();
    if (!doc.edited()) { go(); return; }
    if (asking) return;
    asking = true;
    Alert::ask(this, {tr("Do you want to save the changes you made in the document “%1”?").arg(doc.title()), tr("Your changes will be lost if you don’t save them."),
                      {{u"save"_s, tr("Save"), AlertButton::Default}, {u"delete"_s, tr("Don’t Save"), AlertButton::Destructive}, {u"cancel"_s, tr("Cancel"), AlertButton::Cancel}}, false, {}},
               [this, go](const QString &id, const QString &) {
                   asking = false;
                   if (id == u"save") save([this, go](bool saved) { if (saved) QTimer::singleShot(0, this, go); });
                   else if (id == u"delete") QTimer::singleShot(0, this, go);
               });
}

void PreviewWindow::closeEvent(QCloseEvent *event)
{
    canvas->commit();
    if (leaving || !doc.edited()) { event->accept(); return; }
    event->ignore();
    beforeLeaving([this] { leaving = true; close(); });
}

// ---------------------------------------------------------------- crop / size / inspector / search
void PreviewWindow::syncCropActions()
{
    const bool has = canvas->hasSelection();
    applyCropAction->setEnabled(has);
    cancelCropAction->setEnabled(has);
}

// Without a document only Open…, Close and the sidebar do anything (macOS dims the rest)
void PreviewWindow::syncDocumentActions()
{
    const bool has = doc.pageCount() > 0;
    for (QAction *a : {exportAction, saveAsAction, renameAction, fitAction, zoomFitAction, actualSizeAction, zoomInAction, zoomOutAction, markupAction,
                       rotateAction, rotateLeftAction, rotateRightAction, cropAction, adjustSizeAction, inspectorAction, printAction})
        a->setEnabled(has);
    for (QAction *a : {nextPageAction, previousPageAction}) a->setEnabled(doc.pageCount() > 1);
    tools->setEnabled(has);
    const bool arrange = has && doc.isPdf() && doc.pagesLocked().isEmpty();
    pages->setArrangeable(arrange);
    pages->setToolTip(has && doc.isPdf() && !arrange ? doc.pagesLocked() : QString());
    insertAction->setEnabled(arrange);
    deletePageAction->setEnabled(arrange && doc.pageCount() > 1);
    if (has && doc.isPdf())
        for (QAction *a : {rotateAction, rotateLeftAction, rotateRightAction}) a->setEnabled(arrange);
    for (ToolbarButton *b : toolbar->findChildren<ToolbarButton *>())
        if (!b->defaultAction()) b->setEnabled(has);   // Share, highlight colours
    searchField->setEnabled(has && (doc.pageCount() > 1 || !doc.pageText(0).isEmpty()));
    for (QAction *a : {findAction, findNextAction, findPreviousAction}) a->setEnabled(searchField->isEnabled());
    scroll->setVisible(has);
    empty->setVisible(!has);
}

QWidget *PreviewWindow::buildEmptyState()
{
    // paints with the current theme each time, so a switch of appearance needs no bookkeeping
    class Art : public QWidget {
    public:
        using QWidget::QWidget;
        QSize sizeHint() const override { return {int(t::preview_searchWidth), int(t::preview_emptySymbol + t::preview_emptyGap + 1.5 * t::preview_emptyTitleSize)}; }
        void paintEvent(QPaintEvent *) override
        {
            const int side = int(t::preview_emptySymbol);
            QPainter p(this);
            p.drawPixmap(QPointF((width() - side) / 2.0, 0), symbolPixmap(u"photo"_s, theme().tertiaryLabel, side, devicePixelRatioF()));
            p.setFont(uiFont(t::preview_emptyTitleSize, QFont::DemiBold));
            p.setPen(theme().secondaryLabel);
            p.drawText(rect().adjusted(0, side + int(t::preview_emptyGap), 0, 0), Qt::AlignHCenter | Qt::AlignTop, tr("No Document"));
        }
    };
    auto *w = transparent(new QWidget);
    w->setObjectName(u"emptyState"_s);
    auto *l = new QVBoxLayout(w);
    l->setSpacing(int(t::preview_emptyGap));
    l->addStretch(1);
    l->addWidget(new Art, 0, Qt::AlignHCenter);
    auto *open = new CapsuleButton(tr("Open…"), false);
    open->setObjectName(u"emptyOpen"_s);
    connect(open, &QAbstractButton::clicked, this, &PreviewWindow::openFile);
    l->addWidget(open, 0, Qt::AlignHCenter);
    l->addStretch(1);
    return w;
}

void PreviewWindow::cropOrSelect()
{
    if (doc.pageCount() == 0) return;
    if (canvas->hasSelection()) {
        applyCrop();
        return;
    }
    // Preview: choose the rectangular selection tool, drag, then Crop (⌘K) again
    selectTool->trigger();
    canvas->clearSelection();
    canvas->setCursor(Qt::CrossCursor);
}

void PreviewWindow::applyCrop()
{
    const QRect r = canvas->selectionImageRect();
    if (!r.isValid() || !doc.cropCurrentPage(r)) return;
    refreshTitle();
    canvas->reset();
    canvas->setTool(PageCanvas::Select);
    refreshThumbnails();
    fit();
}

void PreviewWindow::applyAdjustSize(const SizeModel &model)
{
    if (doc.pageCount() == 0) return;
    if (model.resample() && model.pixelSize() != doc.pageSize(doc.currentPage()))
        doc.resizeCurrentPage(model.pixelSize());
    doc.setResolution(model.resolution());
    refreshTitle();
    canvas->reset();
    refreshThumbnails();
    fitMode ? fit() : render();
}

void PreviewWindow::showAdjustSize()
{
    if (doc.pageCount() == 0) return;
    AdjustSizeDialog dialog(doc.pageSize(doc.currentPage()), doc.resolution(), this);
    if (dialog.exec() == QDialog::Accepted) applyAdjustSize(dialog.model());
}

void PreviewWindow::showInspector()
{
    if (doc.pageCount() == 0) return;
    auto *dialog = new QDialog(this);
    dialog->setAttribute(Qt::WA_DeleteOnClose);
    dialog->setWindowTitle(tr("%1 Info").arg(doc.title()));
    auto *form = new QFormLayout(dialog);
    const QSize im = doc.pageSize(doc.currentPage());
    const QFileInfo fi(doc.path());
    stylePanel(dialog);
    form->setHorizontalSpacing(int(t::documentTitle_rowGap));
    form->setLabelAlignment(Qt::AlignRight);
    auto field = [](const QString &text) {
        auto *l = new QLabel(text);
        l->setTextFormat(Qt::PlainText);
        l->setTextInteractionFlags(Qt::TextSelectableByMouse);
        return l;
    };
    form->addRow(tr("Name:"), field(doc.title()));
    form->addRow(tr("Size:"), field(fileSize(fi.size())));
    form->addRow(tr("Dimensions:"), field(tr("%1 × %2 pixels").arg(im.width()).arg(im.height())));
    form->addRow(tr("Resolution:"), field(tr("%1 pixels/inch").arg(qRound(doc.resolution()))));
    form->addRow(tr("Pages:"), field(QString::number(doc.pageCount())));
    dialog->show();
}

// ---------------------------------------------------------------- search: the worker looks, pages come in as they are found
void PreviewWindow::searchTyped()
{
    const QString q = searchField->text().simplified();
    if (q.isEmpty()) { endSearch(); return; }
    if (q.size() > 1) searchTimer->start();        // one letter is on every page; Return still looks for it
}

void PreviewWindow::startSearch()
{
    searchTimer->stop();
    const QString q = searchField->text().simplified();
    if (q.isEmpty() || !worker) return;
    searchingFor = q;
    hits.clear();
    results->clearHits();
    searchRunning = jumpToFirst = true;
    // from the page one is on to the end, then from the start: the first one found is the nearest
    QList<int> order;
    for (int i = 0; i < doc.pageCount(); ++i) order.append(doc.sourceOf((doc.currentPage() + i) % doc.pageCount()));
    worker->search(q, order);
    pages->hide();
    results->show();
    resultBar->show();
    resultBar->setFound(0, true);
    showMatches();
}

void PreviewWindow::endSearch()
{
    searchTimer->stop();
    if (searchingFor.isEmpty()) return;
    searchingFor.clear();
    searchRunning = false;
    if (worker) worker->stopSearch();
    hits.clear();
    results->clearHits();
    results->hide();
    resultBar->hide();
    pages->show();
    refreshThumbnails();
    showMatches();
}

void PreviewWindow::takeHit(const QString &query, const PdfWorker::Hit &hit)
{
    if (query != searchingFor) return;             // on its way when the search was changed
    hits.append(hit);
    const int page = doc.pageOfSource(hit.source);
    if (page < 0) return;
    results->add(hit, page, resultBar->byRank());
    resultBar->setFound(results->count(), searchRunning);
    if (std::exchange(jumpToFirst, false) && page != doc.currentPage()) pages->setCurrentRow(page, QItemSelectionModel::ClearAndSelect);
    if (page == doc.currentPage()) {
        results->selectPage(page);
        showMatches();
    }
}

void PreviewWindow::refillResults()
{
    if (searchingFor.isEmpty()) return;
    results->clearHits();
    for (const PdfWorker::Hit &h : std::as_const(hits))
        if (const int page = doc.pageOfSource(h.source); page >= 0) results->add(h, page, resultBar->byRank());
    results->selectPage(doc.currentPage());
    resultBar->setFound(results->count(), searchRunning);
}

void PreviewWindow::showMatches()
{
    QList<QRectF> rects;
    for (const PdfWorker::Hit &h : std::as_const(hits))
        if (h.source == doc.sourceOf(doc.currentPage()))
            for (const QRectF &r : h.rects) rects.append(doc.fromPoints(doc.currentPage(), r));
    canvas->setMatches(rects);
}

void PreviewWindow::searchNext(int step)
{
    if (searchField->text().simplified() != searchingFor) { startSearch(); return; }
    if (const int page = results->pageAfter(doc.currentPage(), step); page >= 0) pages->setCurrentRow(page, QItemSelectionModel::ClearAndSelect);
}

// ---------------------------------------------------------------- pages ahead, printing
void PreviewWindow::drawAhead()
{
    if (!worker) return;
    QList<PdfWorker::Drawing> list;
    const int now = doc.currentPage();
    // this page if it is still a stand-in; then the way one reads, and one back
    for (int i : {now, now + 1, now - 1, now + 2, now + 3}) {
        PdfWorker::Drawing d;
        if (doc.pictureReady(i) || !doc.drawnByFile(i, &d)) continue;
        if (i != now && qint64(d.size.width()) * d.size.height() >= 6'000'000) continue;   // a poster would push this page out
        list.append(d);
    }
    worker->draw(list);
}

void PreviewWindow::printDocument()
{
    if (!doc.pageCount() || asking) return;
    canvas->commit();
    if (!doc.mayPrint()) {
        Alert::show(this, tr("“%1” can’t be printed.").arg(doc.title()), tr("Its author doesn’t allow printing."));
        return;
    }
    constexpr double kMargin = 18;                 // what printers can't reach
    PrintSource src;
    src.title = doc.title();
    src.folder = QFileInfo(doc.path()).absolutePath();
    auto layout = std::make_shared<PrintLayout>();
    src.layOut = [this, layout](const PrintLayout &l) { *layout = l; return doc.pageCount(); };
    const bool asIs = doc.printsAsItIs();
    src.draw = [this, layout, asIs](QPainter &p, int page) {
        const QSizeF size = doc.pageSize(page);
        const double m = doc.isPdf() ? 0 : kMargin;
        const QSizeF room = layout->page - QSizeF(2 * m, 2 * m);
        // a small picture keeps its own size (72 pixels to the inch), like everything else is made to fit
        QSizeF fit = size.scaled(room, Qt::KeepAspectRatio);
        if (!doc.isPdf() && size.width() < fit.width()) fit = size;
        const QRectF at(QPointF((layout->page.width() - fit.width()) / 2, (layout->page.height() - fit.height()) / 2), fit);
        const QTransform t = p.transform();
        const QSize dots = QSizeF(fit.width() * t.m11() * p.device()->devicePixelRatio(), fit.height() * t.m22() * p.device()->devicePixelRatio()).toSize();
        p.setRenderHint(QPainter::SmoothPixmapTransform);
        p.drawImage(at, asIs ? doc.smallPage(page, dots.expandedTo({1, 1})) : doc.flattenedPage(page));
    };
    if (asIs) src.original = [this](const QString &path, QString *error) { return doc.printable(path, error); };
    asking = true;
    connect(PrintSheet::open(src, this), &QDialog::finished, this, [this] { asking = false; });
}

// ---------------------------------------------------------------- chrome state
bool PreviewWindow::markupToolbarVisible() const { return !markupBar->isHidden(); }
void PreviewWindow::showMarkup() { markupAction->setChecked(true); }
int PreviewWindow::selectedAnnotation() const { return canvas->selectedAnnotation(); }

void PreviewWindow::setMarkupToolbarVisible(bool visible)
{
    markupBar->setVisible(visible);
    markupAction->setText(visible ? tr("Hide Markup Toolbar") : tr("Show Markup Toolbar"));
    if (!visible) selectTool->trigger();
    centralWidget()->layout()->activate();
    centralWidget()->update();
}

void PreviewWindow::setSidebarVisible(bool visible)
{
    // the lights and the toggle live in the sidebar header; with the sidebar hidden they lead the toolbar
    auto *header = static_cast<QHBoxLayout *>(sidebarHeader->layout());
    auto *bar = static_cast<QHBoxLayout *>(toolbar->layout());
    if (visible) {
        bar->removeWidget(leading);
        header->addWidget(leading);
        leading->setFixedWidth(int(t::preview_sidebarWidth));
        bar->setContentsMargins(int(t::preview_titleX), 0, int(t::preview_rightInset), 0);
    } else {
        header->removeWidget(leading);
        bar->insertWidget(0, leading);
        leading->setFixedWidth(TrafficLights().sizeHint().width() + int(t::preview_capsuleGap + t::preview_sidebarToggleWidth));
        bar->setContentsMargins(0, 0, int(t::preview_rightInset), 0);
    }
    sidebar->setVisible(visible);
    sidebarAction->setText(visible ? tr("Hide Sidebar") : tr("Show Sidebar"));
    centralWidget()->layout()->activate();
    centralWidget()->update();
}

void PreviewWindow::applyTheme()
{
    setDarkTheme(systemPrefersDark());
    const Theme &th = theme();
    const QString css = u"QLineEdit#search { background: %1; border: 1px solid %2; border-radius: %3px; padding-left: 10px; color: %4; }"
                        "QLineEdit#search:focus { border: 2px solid %5; }"_s
                            .arg(th.searchField.name(QColor::HexArgb), th.searchStroke.name(QColor::HexArgb))
                            .arg(int(t::preview_capsuleHeight / 2))
                            .arg(th.label.name(QColor::HexArgb), th.accent.name(QColor::HexArgb));
    searchField->setStyleSheet(css);
    resultBar->applyTheme();
    if (searchField->actions().isEmpty())
        searchField->addAction(QIcon(symbolPixmap(u"magnifyingglass"_s, th.secondaryLabel, 14, devicePixelRatioF())), QLineEdit::LeadingPosition)->setText(tr("Search"));
    QPalette pal = palette();
    pal.setColor(QPalette::WindowText, th.label);
    pal.setColor(QPalette::Text, th.label);
    pal.setColor(QPalette::Highlight, th.highlight);
    pal.setColor(QPalette::HighlightedText, th.label);
    setPalette(pal);
    update();
    for (QWidget *w : findChildren<QWidget *>()) w->update();
}

void PreviewWindow::showEvent(QShowEvent *event)
{
    QMainWindow::showEvent(event);
    if (searchField->styleSheet().isEmpty()) applyTheme();
    if (windowHandle() && !windowHandle()->property("shelfShadow").toBool()) {
        windowHandle()->setProperty("shelfShadow", true);
        attachWindowShadow(windowHandle());
    }
    playOrStop();
}

void PreviewWindow::changeEvent(QEvent *event)
{
    QMainWindow::changeEvent(event);
    if (event->type() == QEvent::WindowStateChange && mayPlay) playOrStop();
    if (event->type() == QEvent::ActivationChange || event->type() == QEvent::WindowStateChange)
        for (QWidget *w : findChildren<QWidget *>()) w->update();
}

bool PreviewWindow::eventFilter(QObject *watched, QEvent *event)
{
    if (pages && watched == pages->viewport() && event->type() == QEvent::Resize) refreshThumbnails();
    if (watched == scroll->viewport() && event->type() == QEvent::Resize && fitMode) {
        fit();
        return false;
    }
    // frameless window: a press within a few px of the edge starts a compositor resize
    if (event->type() == QEvent::MouseButtonPress && !isMaximized() && !isFullScreen()) {
        auto *w = qobject_cast<QWidget *>(watched);
        auto *me = static_cast<QMouseEvent *>(event);
        if (w && w->window() == this && me->button() == Qt::LeftButton && windowHandle()) {
            const QPoint p = mapFromGlobal(me->globalPosition().toPoint());
            constexpr int m = 5;
            Qt::Edges edges;
            if (p.x() < m) edges |= Qt::LeftEdge;
            if (p.x() >= width() - m) edges |= Qt::RightEdge;
            if (p.y() < m) edges |= Qt::TopEdge;
            if (p.y() >= height() - m) edges |= Qt::BottomEdge;
            if (edges && windowHandle()->startSystemResize(edges)) return true;
        }
    }
    return QMainWindow::eventFilter(watched, event);
}
