#pragma once
#include "ruler.h"
#include "document.h"

#include <QMainWindow>
#include <QTextCharFormat>

#include <functional>
#include <memory>
#include <vector>

class Editor;
class FindBar;
class FormatBar;
class QActionGroup;
class QMenu;

namespace shelfui { class DocTabs; class DocumentPopover; class ProxyHandle; struct PrintSource; }
class QStackedWidget;

// A window of documents, one per tab; most have one, and then there is no tab bar. The bars, the menus, document() and
// editor() belong to the tab in front. While a question is open (m_asking) the tab in front stays where it is, because
// the answer is about its document.
class EditorWindow : public QMainWindow
{
    Q_OBJECT
public:
    explicit EditorWindow(Document *doc);          // takes the document
    ~EditorWindow() override;
    Document *document() const { return m_doc; }
    QList<Document *> documents() const;           // in the order of the tabs
    int tabCount() const { return int(m_pages.size()); }
    int currentTab() const;
    void setCurrentTab(int i);
    void addTab(Document *doc, bool front = true); // takes the document
    void closeTab(int i);                          // asks about its changes; the last one closes the window
    bool asking() const { return m_asking; }
    void moveTabsTo(EditorWindow *other);          // all of them; this window closes
    Editor *editor() const { return m_editor; }
    FindBar *findBar() const { return m_find; }
    bool isUntouched() const;                      // an empty untitled window: opening a file takes its place
    void setDocument(Document *doc);               // in place of the one in front
    using Then = std::function<void(bool saved)>;
    void save(Then then = {});
    void saveAs(Then then = {});
    void titleIcon(QPoint at, bool shown);         // the proxy icon in that frame: lies where, and may it be taken hold of
    void titleClicked(int x, bool pathMenu);       // the frame is KWin's: shelf-decoration tells App, App us. File > Rename as well

Q_SIGNALS:
    void newRequested();
    void newTabRequested();
    void tabToNewWindow(Document *doc);
    void mergeRequested();
    void openRequested();
    void openPath(const QString &path);
    void openDocument(Document *doc);              // Duplicate
    void settingsRequested();
    void savedTo(const QString &path);
    void gone(EditorWindow *window);

protected:
    void closeEvent(QCloseEvent *e) override;
    void changeEvent(QEvent *e) override;
    void resizeEvent(QResizeEvent *e) override;
    void paintEvent(QPaintEvent *e) override;

private:
    struct Page {
        std::unique_ptr<Document> doc;
        Editor *editor = nullptr;
        int caret = 0;
        bool settled = false;                      // while the window closes: saved, or its changes given up
    };
    Page *makePage(Document *doc);
    void attach(Page *page, Document *doc);
    bool activate(Page *page);
    Page *front() const;
    Page *pageOf(const Document *doc) const;
    void drop(Page *page);
    Document *takeDocument(int i);
    void syncTabs();
    void stepTab(int by);
    // may this tab go? Saves, asks, or gives up its changes; `then(false)` = it stays
    void settle(Page *page, std::function<void(bool)> then);
    shelfui::PrintSource printSource() const;
    void printDocument();
    void insertPicture();
    void buildMenus();
    void refresh();
    void syncFormat();
    void syncRuler();
    void setIndents(const Ruler::Marks &m);
    void insertTable();
    void applyTheme();
    void handle(Document::Saved result, Then then);
    void writeTo(const QString &path, Then then);
    void explainLock();
    void moveFile(Document *doc, const QString &path, shelfui::DocumentPopover *from);
    void dragFile();
    bool canDrag() const;                          // what is on disk is, or can be made, what the window shows
    QString m_iconOf;                              // the file the window has the icon of
    bool m_iconDim = false;
    shelfui::ProxyHandle *m_proxy = nullptr;
    void duplicate();
    void convert();
    void exportPdf();
    void selectLine();
    void step(int flags);
    void openFind(bool replace);
    void mergeFormat(const QTextCharFormat &f);
    void changeSizes(const std::function<qreal(qreal)> &f);
    void fillRecent();

    std::vector<std::unique_ptr<Page>> m_pages;
    Document *m_doc = nullptr;                     // of the tab in front, like m_editor
    Editor *m_editor = nullptr;
    QStackedWidget *m_stack;
    QWidget *m_tabRow;
    shelfui::DocTabs *m_tabs;
    bool m_syncing = false;
    FormatBar *m_format;
    Ruler *m_ruler;
    FindBar *m_find;
    QMenu *m_recent = nullptr;
    QAction *m_saveAction = nullptr, *m_revert = nullptr, *m_undo = nullptr, *m_redo = nullptr, *m_convert = nullptr, *m_wrap = nullptr, *m_picture = nullptr, *m_rename = nullptr;
    QMenu *m_fontMenu = nullptr, *m_textMenu = nullptr, *m_tableMenu = nullptr;
    QAction *m_rulerAction = nullptr, *m_insertTable = nullptr, *m_mergeCells = nullptr, *m_splitCell = nullptr;
    QList<QAction *> m_inTable;                    // what needs the cursor in one
    QList<QAction *> m_plainOnly, m_tabActions;
    QAction *m_closeWindow = nullptr;
    bool m_closing = false, m_asking = false;
};
