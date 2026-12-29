#pragma once
#include <QListWidget>

#include <functional>

// The sidebar's thumbnails: pages can be selected together, dragged to another place, copied into another Preview window by
// dragging them there, and deleted.
class PageList : public QListWidget {
    Q_OBJECT
public:
    explicit PageList(QWidget *parent = nullptr);
    void setArrangeable(bool on);
    QList<int> selectedRows() const;               // sorted
    int insertionRow(const QPoint &pos) const;     // before which page a drop there lands
    // the pages as a PDF for another window, or empty and why not
    std::function<QByteArray(const QList<int> &rows, QString *error)> copyPages;
    // What crosses over: the PDF with its checksum, so half of it is never taken for all, or the reason there is none
    static QByteArray wrap(const QByteArray &pdf, const QString &error);
    static QByteArray unwrap(const QByteArray &data, QString *error);
Q_SIGNALS:
    void moveRequested(const QList<int> &rows, int before);
    void filesDropped(const QStringList &files, int before);
    void pagesDropped(const QByteArray &pdf, const QString &error, int before);   // from another window
    void removeRequested(const QList<int> &rows);
protected:
    void keyPressEvent(QKeyEvent *e) override;
    void startDrag(Qt::DropActions actions) override;
    void dragEnterEvent(QDragEnterEvent *e) override;
    void dragMoveEvent(QDragMoveEvent *e) override;
    void dragLeaveEvent(QDragLeaveEvent *e) override;
    void dropEvent(QDropEvent *e) override;
    void paintEvent(QPaintEvent *e) override;
private:
    bool ownPages(const QDropEvent *e) const;
    int m_drop = -1;
    QList<int> m_dragged;
    std::function<void()> m_leaving;               // while its pages are dragged: the pointer has left the list
};
