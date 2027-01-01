#pragma once
// The text area: one widget for plain text (QPlainTextEdit copes with big files), one for rich text, one face for both.
#include <QPlainTextEdit>
#include <QTextEdit>
#include <QTextBlock>
#include <QTextListFormat>
#include <QWidget>

class QTextTable;

class Document;

class PlainEdit : public QPlainTextEdit
{
    Q_OBJECT
public:
    using QPlainTextEdit::QPlainTextEdit;
protected:
    void keyPressEvent(QKeyEvent *e) override;
};

// Takes in only what TextEdit can save: text with its styles, lists, tables and pictures
class RichEdit : public QTextEdit
{
    Q_OBJECT
public:
    using QTextEdit::QTextEdit;
    void pasteMatchingStyle();
    void insertPicture(const QTextImageFormat &f);     // in place of the selection
    static qreal widestPicture();
    void setList(QTextListFormat::Style style, const QString &suffix);   // of the selected paragraphs; ListStyleUndefined: none
    void insertTable(int rows, int columns);
    void addRows(bool below);                          // and the next ones: of the table the cursor is in
    void addColumns(bool after);
    void removeRows();
    void removeColumns();
    void removeTable();
    void mergeCells();
    void splitCell();
protected:
    void keyPressEvent(QKeyEvent *e) override;
    bool canInsertFromMimeData(const QMimeData *source) const override;
    void insertFromMimeData(const QMimeData *source) override;
    QMimeData *createMimeDataFromSelection() const override;
private:
    QList<QTextBlock> selectedBlocks() const;
    void moveItems(int by);                            // one level in or out
    bool stepCell(int by);
    struct Cells { int row, rows, column, columns; };
    Cells selectedCells(const QTextTable *t) const;
};

class Editor : public QWidget
{
    Q_OBJECT
public:
    explicit Editor(QWidget *parent = nullptr);
    void setDocument(Document *doc);
    static bool isProse(const Document &doc);
    QAbstractScrollArea *area() const;
    RichEdit *rich() const { return m_isRich ? m_rich : nullptr; }
    PlainEdit *plain() const { return m_isRich ? nullptr : m_plain; }
    QTextCursor cursor() const;
    void setCursor(const QTextCursor &c);          // and scroll to it
    void setReadOnly(bool on);
    void setWrap(bool on);
    bool wrap() const { return m_wrap; }
    void setPlainSize(qreal px);
    qreal plainSize() const { return m_size; }
    void applyTheme();
    void undo();
    void redo();
    void cut();
    void copy();
    void paste();
    void pasteMatchingStyle();
    void selectAll();

    // find: marks every match in view
    enum FindFlag { MatchCase = 1, WholeWords = 2, Backward = 4 };
    void setHighlighted(const QString &text, int flags);
    bool find(const QString &text, int flags, bool fromStart = false);
    int replaceAll(const QString &text, const QString &with, int flags);

Q_SIGNALS:
    void cursorMoved();
    void editRefused();                            // typing in a locked document

protected:
    bool eventFilter(QObject *o, QEvent *e) override;

private:
    void markMatches();
    void updateProse();
    Document *m_doc = nullptr;
    PlainEdit *m_plain;
    RichEdit *m_rich;
    bool m_isRich = false, m_wrap = true, m_readOnly = false;
    qreal m_size;
    QString m_find;
    int m_findFlags = 0;
};
