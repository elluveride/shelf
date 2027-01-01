#pragma once
#include "document.h"

#include <QAction>
#include <QCache>
#include <QListWidget>
#include <QMainWindow>
#include <QScrollArea>
#include <QSet>

#include <functional>

class AdjustSizeDialog;
class Animation;
class AnimationSetting;
class Capsule;
class PageCanvas;
class PageList;
class ResultBar;
class ResultList;
class QActionGroup;
class QLineEdit;
class QTimer;
class QMenu;
class SizeModel;
class TitleBlock;
class ToolbarButton;
namespace shelfui { class DocumentPopover; }

// Shelf Preview (IDEA.md 6.x): macOS 27 Preview layout — frameless window with the sidebar (traffic lights,
// sidebar toggle, page thumbnails) running to the top edge, a unified toolbar (title/subtitle, zoom, highlight,
// rotate, Markup, info/share, search) and the Markup toolbar as a second row.
class PreviewWindow : public QMainWindow {
    Q_OBJECT
public:
    PreviewWindow();
    bool loadDocument(const QString &path, QString *error = nullptr, const QString &password = {});
    // Opens it, asking for a password as often as it takes, and says so when it can't
    void openInteractively(const QString &path, bool markup = false, const QString &complaint = {});
    bool exportImage(const QString &path) const;
    const Document &document() const { return doc; }
    void applyAdjustSize(const SizeModel &model);
    bool markupToolbarVisible() const;
    void showMarkup();
    bool needsPassword() const { return doc.needsPassword(); }
    int selectedAnnotation() const;

private Q_SLOTS:
    void openFile();
    void updatePage(int row);
    void fit();
    void rotate();
    void saveAs();

protected:
    bool eventFilter(QObject *watched, QEvent *event) override;
    void showEvent(QShowEvent *event) override;
    void closeEvent(QCloseEvent *event) override;
    void changeEvent(QEvent *event) override;

private:
    void buildActions();
    void buildMenus();
    QWidget *buildToolbar();
    QWidget *buildMarkupBar();
    void fillSignatureMenu(QMenu *menu, bool rows);   // rows: with their pictures (a menu of the window's own)
    void createSignature();
    QMenu *colorMenu(const QString &title, bool allowNone, const std::function<void(const QColor &)> &apply);
    void setZoom(double value);
    void render();
    void playOrStop();           // an animated picture plays until it is changed here, while the window shows
    void refreshThumbnails();    // those in sight and a few around them are drawn, one per turn of the event loop
    void drawNextThumbnail();
    void refreshTitle();
    void refreshPages(const QList<int> &select = {});   // after pages were moved, removed or brought back
    void save(std::function<void(bool saved)> then = {});
    void savePdfAs(std::function<void(bool saved)> then = {});
    void titleClicked(bool pathMenu);
    void moveFile(const QString &path, shelfui::DocumentPopover *from);
    void handleSave(int result, std::function<void(bool saved)> then);
    void beforeLeaving(std::function<void()> go);       // asks about unsaved changes
    void removePages(const QList<int> &rows);
    void insertFromFile();
    void insertFiles(QStringList files, int before, bool more = false, const QString &complaint = {});
    void insertPages(const QByteArray &pdf, const QString &error, int before);   // from another window
    void inserted(int count, int before);
    void startWorker();
    void turnPages(int degrees);
    void stepHistory(bool back);
    void setSidebarVisible(bool visible);
    void setMarkupToolbarVisible(bool visible);
    void cropOrSelect();
    void applyCrop();
    void showAdjustSize();
    void showInspector();
    void searchTyped();
    void searchNext(int step);       // Return and Cmd+G: the next page with it
    void startSearch();
    void endSearch();
    void takeHit(const QString &query, const PdfWorker::Hit &hit);
    void refillResults();            // after pages were moved or removed
    void showMatches();
    void drawAhead();
    void printDocument();
    void applyTheme();
    void syncCropActions();
    void syncDocumentActions();
    QWidget *buildEmptyState();

    Document doc;
    Animation *animation = nullptr;
    AnimationSetting *mayPlay = nullptr;
    QString playing;             // the file
    PageCanvas *canvas = nullptr;
    PageList *pages = nullptr;
    QScrollArea *scroll = nullptr;
    QWidget *empty = nullptr;   // "Open an image or PDF" while there is no document
    QWidget *sidebar = nullptr, *sidebarHeader = nullptr, *leading = nullptr, *toolbar = nullptr, *markupBar = nullptr;
    TitleBlock *titleBlock = nullptr;
    QLineEdit *searchField = nullptr;
    ToolbarButton *borderButton = nullptr, *fillButton = nullptr, *shapesButton = nullptr, *signButton = nullptr;
    bool leaving = false, asking = false;
    double factor = 1.0;
    QTimer *thumbTimer = nullptr, *aheadTimer = nullptr, *searchTimer = nullptr;
    PdfWorker *worker = nullptr;     // of the PDF that is open
    ResultList *results = nullptr;
    ResultBar *resultBar = nullptr;
    QList<PdfWorker::Hit> hits;
    QString searchingFor;            // empty: no search is shown
    bool searchRunning = false, jumpToFirst = false, sketchy = false;   // sketchy: the canvas shows a stand-in until the page is drawn
    QCache<QPair<quint64, quint64>, QPixmap> thumbs{120};   // by Document::look(), so moved pages and undo find theirs
    QPair<quint64, quint64> shown;   // the page and size on the canvas now
    QSize shownSize;
    QSet<int> pagesWithThumbs;
    bool fitMode = true;

    QAction *printAction = nullptr, *findAction = nullptr, *findNextAction = nullptr, *findPreviousAction = nullptr, *nextPageAction = nullptr, *previousPageAction = nullptr;
    QAction *openAction = nullptr, *exportAction = nullptr, *closeAction = nullptr, *deleteAction = nullptr;
    QAction *saveAction = nullptr, *saveAsAction = nullptr, *renameAction = nullptr, *undoAction = nullptr, *redoAction = nullptr, *deletePageAction = nullptr, *insertAction = nullptr;
    QAction *fitAction = nullptr, *zoomFitAction = nullptr, *actualSizeAction = nullptr, *zoomInAction = nullptr, *zoomOutAction = nullptr;
    QAction *sidebarAction = nullptr, *markupAction = nullptr;
    QAction *rotateAction = nullptr, *rotateLeftAction = nullptr, *rotateRightAction = nullptr;
    QAction *cropAction = nullptr, *applyCropAction = nullptr, *cancelCropAction = nullptr;
    QAction *adjustSizeAction = nullptr, *inspectorAction = nullptr;
    QAction *selectTool = nullptr, *sketchTool = nullptr, *lineTool = nullptr, *arrowTool = nullptr;
    QAction *rectangleTool = nullptr, *ovalTool = nullptr, *textTool = nullptr, *highlightTool = nullptr;
    QActionGroup *tools = nullptr;
    QAction *lastShape = nullptr;
};
