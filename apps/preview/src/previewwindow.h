#pragma once
#include "document.h"

#include <QAction>
#include <QListWidget>
#include <QMainWindow>
#include <QScrollArea>

#include <functional>

class AdjustSizeDialog;
class Capsule;
class PageCanvas;
class QActionGroup;
class QLineEdit;
class QMenu;
class SizeModel;
class TitleBlock;
class ToolbarButton;

// Shelf Preview (IDEA.md 6.x): macOS 27 Preview layout — frameless window with the sidebar (traffic lights,
// sidebar toggle, page thumbnails) running to the top edge, a unified toolbar (title/subtitle, zoom, highlight,
// rotate, Markup, info/share, search) and the Markup toolbar as a second row.
class PreviewWindow : public QMainWindow {
    Q_OBJECT
public:
    PreviewWindow();
    bool loadDocument(const QString &path, QString *error = nullptr);
    bool exportImage(const QString &path) const;
    const Document &document() const { return doc; }
    void applyAdjustSize(const SizeModel &model);
    bool markupToolbarVisible() const;
    void showMarkup();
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
    void changeEvent(QEvent *event) override;

private:
    void buildActions();
    void buildMenus();
    QWidget *buildToolbar();
    QWidget *buildMarkupBar();
    QMenu *colorMenu(const QString &title, bool allowNone, const std::function<void(const QColor &)> &apply);
    void setZoom(double value);
    void render();
    void refreshThumbnails();
    void refreshTitle();
    void setSidebarVisible(bool visible);
    void setMarkupToolbarVisible(bool visible);
    void cropOrSelect();
    void applyCrop();
    void showAdjustSize();
    void showInspector();
    void search();
    void applyTheme();
    void syncCropActions();
    void syncDocumentActions();
    QWidget *buildEmptyState();

    Document doc;
    PageCanvas *canvas = nullptr;
    QListWidget *pages = nullptr;
    QScrollArea *scroll = nullptr;
    QWidget *empty = nullptr;   // "Open an image or PDF" while there is no document
    QWidget *sidebar = nullptr, *sidebarHeader = nullptr, *leading = nullptr, *toolbar = nullptr, *markupBar = nullptr;
    TitleBlock *titleBlock = nullptr;
    QLineEdit *searchField = nullptr;
    ToolbarButton *borderButton = nullptr, *fillButton = nullptr, *shapesButton = nullptr;
    double factor = 1.0;
    bool fitMode = true;

    QAction *openAction = nullptr, *exportAction = nullptr, *closeAction = nullptr, *deleteAction = nullptr;
    QAction *fitAction = nullptr, *zoomFitAction = nullptr, *actualSizeAction = nullptr, *zoomInAction = nullptr, *zoomOutAction = nullptr;
    QAction *sidebarAction = nullptr, *markupAction = nullptr;
    QAction *rotateAction = nullptr, *rotateLeftAction = nullptr, *rotateRightAction = nullptr;
    QAction *cropAction = nullptr, *applyCropAction = nullptr, *cancelCropAction = nullptr;
    QAction *adjustSizeAction = nullptr, *inspectorAction = nullptr, *signAction = nullptr;
    QAction *selectTool = nullptr, *sketchTool = nullptr, *lineTool = nullptr, *arrowTool = nullptr;
    QAction *rectangleTool = nullptr, *ovalTool = nullptr, *textTool = nullptr, *highlightTool = nullptr;
    QActionGroup *tools = nullptr;
    QAction *lastShape = nullptr;
};
