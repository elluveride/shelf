#pragma once
#include "document.h"

#include <QMainWindow>
#include <QTextCharFormat>

#include <functional>
#include <memory>

class Editor;
class FindBar;
class FormatBar;
class QActionGroup;
class QMenu;

// One document in one window (Window tabs aren't offered; macOS's TextEdit opens windows too).
class EditorWindow : public QMainWindow
{
    Q_OBJECT
public:
    explicit EditorWindow(Document *doc);          // takes the document
    Document *document() const { return m_doc.get(); }
    Editor *editor() const { return m_editor; }
    FindBar *findBar() const { return m_find; }
    bool isUntouched() const;                      // an empty untitled window: opening a file takes its place
    void setDocument(Document *doc);
    using Then = std::function<void(bool saved)>;
    void save(Then then = {});
    void saveAs(Then then = {});

Q_SIGNALS:
    void newRequested();
    void openRequested();
    void openPath(const QString &path);
    void openDocument(Document *doc);              // Duplicate
    void settingsRequested();
    void savedTo(const QString &path);
    void gone(EditorWindow *window);

protected:
    void closeEvent(QCloseEvent *e) override;
    void changeEvent(QEvent *e) override;
    void paintEvent(QPaintEvent *e) override;

private:
    void buildMenus();
    void refresh();
    void syncFormat();
    void applyTheme();
    void handle(Document::Saved result, Then then);
    void writeTo(const QString &path, Then then);
    void explainLock();
    void duplicate();
    void convert();
    void exportPdf();
    void selectLine();
    void step(int flags);
    void openFind(bool replace);
    void mergeFormat(const QTextCharFormat &f);
    void changeSizes(const std::function<qreal(qreal)> &f);
    void fillRecent();

    std::unique_ptr<Document> m_doc;
    Editor *m_editor;
    FormatBar *m_format;
    FindBar *m_find;
    QMenu *m_recent = nullptr;
    QAction *m_saveAction = nullptr, *m_revert = nullptr, *m_undo = nullptr, *m_redo = nullptr, *m_convert = nullptr, *m_wrap = nullptr;
    QMenu *m_fontMenu = nullptr, *m_textMenu = nullptr;
    QList<QAction *> m_plainOnly;
    int m_caret = 0;
    bool m_closing = false, m_asking = false;
};
