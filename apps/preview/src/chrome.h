#pragma once
#include <QIcon>
#include <QStyledItemDelegate>
#include <QTimer>
#include <QToolButton>
#include <QWidget>

#include "tilemenubutton.h"

class QVariantAnimation;

// Golden Gate window chrome drawn by Preview itself: the window is frameless (sidebar and unified toolbar run up to
// the top edge under the traffic lights, like System Settings), so it paints its own lights and toolbar controls.

class TrafficLights : public QWidget {
    Q_OBJECT
public:
    explicit TrafficLights(QWidget *parent = nullptr);
    QSize sizeHint() const override;
    void setEdited(bool on) { if (on != m_edited) { m_edited = on; update(); } }   // a dot in the close light
Q_SIGNALS:
    void closeClicked();
    void minimizeClicked();
    void zoomClicked();
protected:
    void paintEvent(QPaintEvent *) override;
    void mouseMoveEvent(QMouseEvent *) override;
    void mousePressEvent(QMouseEvent *) override;
    void mouseReleaseEvent(QMouseEvent *) override;
    void leaveEvent(QEvent *) override;
    bool event(QEvent *) override;
private:
    int lightAt(const QPointF &pos) const;
    bool m_hover = false, m_edited = false;
    int m_pressed = -1;
    TileMenuButton m_tileMenu;
};

// One segment of a toolbar capsule (or a plain markup-bar button): an SF Symbol, optional dropdown chevron,
// optional tint swatch (border/fill colour buttons).
class ToolbarButton : public QToolButton {
    Q_OBJECT
public:
    enum Style { Segment, Markup };
    ToolbarButton(const QString &symbol, Style style = Segment, QWidget *parent = nullptr);
    void setSymbol(const QString &symbol) { m_symbol = symbol; update(); }
    void setChevron(bool on) { m_chevron = on; updateGeometry(); update(); }
    void setTint(const QColor &tint) { m_tint = tint; update(); }
    void setFixedSegmentWidth(int w) { m_width = w; updateGeometry(); }
    void setGlyphSize(int px) { m_glyph = px; update(); }
    QSize sizeHint() const override;
protected:
    void paintEvent(QPaintEvent *) override;
private:
    QString m_symbol;
    Style m_style;
    bool m_chevron = false;
    QColor m_tint;
    int m_width = 0;
    int m_glyph = 0;
};

// Rounded group of ToolbarButtons with hairline dividers (zoom out | actual size | zoom in, …).
class Capsule : public QWidget {
    Q_OBJECT
public:
    explicit Capsule(QWidget *parent = nullptr, bool dividers = true);
    void add(QWidget *button);
protected:
    void paintEvent(QPaintEvent *) override;
private:
    bool m_dividers;
};

// Document title and subtitle in the toolbar; also the window's drag handle (double-click zooms).
class TitleBlock : public QWidget {
    Q_OBJECT
public:
    explicit TitleBlock(QWidget *parent = nullptr);
    void setText(const QString &title, const QString &subtitle);
    void setFile(const QString &path, bool saved); // proxy icon while the pointer is over the title; empty: no document. Not saved: dimmed, and not to be dragged
Q_SIGNALS:
    void titleClicked(bool pathMenu);              // Cmd+click: the folders it is in
    void fileMoved(const QString &from, const QString &to);   // the icon was dropped in another folder
protected:
    void paintEvent(QPaintEvent *) override;
    void mousePressEvent(QMouseEvent *) override;
    void mouseMoveEvent(QMouseEvent *) override;
    void mouseReleaseEvent(QMouseEvent *) override;
    void mouseDoubleClickEvent(QMouseEvent *) override;
    void leaveEvent(QEvent *) override;
private:
    QRectF titleArea() const;
    void hoverTitle(bool on);
    QString m_title, m_subtitle, m_file;
    QIcon m_icon;
    bool m_hover = false, m_pressed = false, m_onTitle = false, m_onIcon = false, m_saved = true;
    QPoint m_pressedAt;
    qreal m_proxy = 0;                             // how far the proxy icon is out
    QVariantAnimation *m_anim;
    QTimer m_click;                                // a second click zooms the window instead
};

// Sidebar thumbnails: page image with a soft shadow, page number below, accent-tinted rounded selection.
class ThumbnailDelegate : public QStyledItemDelegate {
    Q_OBJECT
public:
    using QStyledItemDelegate::QStyledItemDelegate;
    void paint(QPainter *painter, const QStyleOptionViewItem &option, const QModelIndex &index) const override;
    QSize sizeHint(const QStyleOptionViewItem &option, const QModelIndex &index) const override;
    static QSize thumbnailSize();
    static QSize cellSize();
};
