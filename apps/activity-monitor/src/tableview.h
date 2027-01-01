// The process / interface table in Activity Monitor style: flat header with short column separators and a sort chevron, icons beside
// the names, 24 pt alternating rows that go on below the last one, the selection across the whole width, numbers at the right.
// With scroll bars that are always there (a mouse is plugged in) macOS 27 rounds the stripes and keeps them clear of the bar.
#pragma once

#include <QCache>
#include <QHeaderView>
#include <QStaticText>
#include <QStyledItemDelegate>
#include <QTreeView>

namespace am {

class TableHeader : public QHeaderView
{
    Q_OBJECT
public:
    explicit TableHeader(QWidget *parent = nullptr);
    QSize sizeHint() const override;

protected:
    void paintSection(QPainter *painter, const QRect &rect, int logicalIndex) const override;
    void paintEvent(QPaintEvent *e) override;
};

class CellDelegate : public QStyledItemDelegate
{
    Q_OBJECT
public:
    using QStyledItemDelegate::QStyledItemDelegate;
    void paint(QPainter *painter, const QStyleOptionViewItem &option, const QModelIndex &index) const override;
    QSize sizeHint(const QStyleOptionViewItem &option, const QModelIndex &index) const override;

private:
    mutable QCache<QString, QStaticText> m_texts{2000};
    mutable QFont m_font;
};

class TableView : public QTreeView
{
    Q_OBJECT
public:
    explicit TableView(QWidget *parent = nullptr);
    void applyTheme();
    void fitColumns();   // the name takes the room the others leave
    void setColumnShown(int logical, bool on);

    QModelIndex indexAt(const QPoint &p) const override;
    QRect visualRect(const QModelIndex &index) const override;
    void scrollTo(const QModelIndex &index, ScrollHint hint = EnsureVisible) override;

Q_SIGNALS:
    void expandToggled(const QModelIndex &name, bool on);

protected:
    void drawRow(QPainter *painter, const QStyleOptionViewItem &option, const QModelIndex &index) const override;
    void paintEvent(QPaintEvent *e) override;
    void resizeEvent(QResizeEvent *e) override;
    void mousePressEvent(QMouseEvent *e) override;
    void mouseDoubleClickEvent(QMouseEvent *e) override;
    void keyPressEvent(QKeyEvent *e) override;
    void updateGeometries() override;

private:
    void sectionResized(int logical, int before, int now);
    bool hitsTriangle(const QPoint &at, const QModelIndex &index) const;
    QRectF rowRect(int top) const;
    bool m_fitting = false;
};

} // namespace am
