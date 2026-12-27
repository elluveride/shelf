#pragma once
#include <QListWidget>

// The sidebar's thumbnails: pages can be selected together, dragged to another place and deleted.
class PageList : public QListWidget {
    Q_OBJECT
public:
    explicit PageList(QWidget *parent = nullptr);
    void setArrangeable(bool on);
    QList<int> selectedRows() const;               // sorted
    int insertionRow(const QPoint &pos) const;     // before which page a drop there lands
Q_SIGNALS:
    void moveRequested(const QList<int> &rows, int before);
    void filesDropped(const QStringList &files, int before);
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
};
