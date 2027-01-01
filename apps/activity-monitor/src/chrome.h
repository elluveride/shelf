// Toolbar and alert controls drawn in the Golden Gate style: traffic lights (ported from shelf-decoration so the
// frameless window matches decorated ones), capsule button groups with circled glyphs, the CPU | Memory | ...
// segmented control, the search capsule, and pill push buttons for alerts.
#pragma once

#include <QAbstractButton>
#include <QLineEdit>
#include <QStringList>
#include <QWidget>

#include "tilemenubutton.h"

namespace am {

class TrafficLights : public QWidget
{
    Q_OBJECT
public:
    explicit TrafficLights(QWidget *parent = nullptr);
    QSize sizeHint() const override;

protected:
    void paintEvent(QPaintEvent *) override;
    void enterEvent(QEnterEvent *) override;
    void leaveEvent(QEvent *) override;
    void mousePressEvent(QMouseEvent *) override;
    void mouseMoveEvent(QMouseEvent *e) override;
    void mouseReleaseEvent(QMouseEvent *) override;

private:
    int lightAt(const QPointF &pos) const;   // 0 close, 1 minimise, 2 zoom, -1 none
    QPointF centre(int light) const;

    bool m_hover = false;
    int m_pressed = -1;
    TileMenuButton m_tileMenu;
};

// A circled glyph (stop: an octagon) inside a toolbar capsule (stop, info, more).
class GlyphButton : public QAbstractButton
{
    Q_OBJECT
public:
    enum Glyph { Stop, Info, More };
    GlyphButton(Glyph glyph, const QString &tip, QWidget *parent = nullptr);
    QSize sizeHint() const override;

protected:
    void paintEvent(QPaintEvent *) override;

private:
    Glyph m_glyph;
};

// Capsule background behind a row of GlyphButtons.
class CapsuleGroup : public QWidget
{
    Q_OBJECT
public:
    explicit CapsuleGroup(QWidget *parent = nullptr);

protected:
    void paintEvent(QPaintEvent *) override;
};

class SegmentedControl : public QWidget
{
    Q_OBJECT
public:
    explicit SegmentedControl(const QStringList &labels, QWidget *parent = nullptr);
    int currentIndex() const { return m_current; }
    void setCurrentIndex(int index);
    void setEven(bool on) { m_even = on; }   // segments fill the control, for long labels
    const QStringList &labels() const { return m_labels; }
    QRectF segmentRect(int index) const;
    QSize sizeHint() const override;

Q_SIGNALS:
    void currentChanged(int index);

protected:
    void paintEvent(QPaintEvent *) override;
    void mousePressEvent(QMouseEvent *) override;
    void keyPressEvent(QKeyEvent *) override;

private:
    QStringList m_labels;
    int m_current = 0;
    bool m_even = false;
};

class SearchField : public QLineEdit
{
    Q_OBJECT
public:
    explicit SearchField(QWidget *parent = nullptr);
    void applyTheme();

protected:
    void paintEvent(QPaintEvent *) override;
};

// Alert button: capsule, accent-filled when default.
class PillButton : public QAbstractButton
{
    Q_OBJECT
public:
    PillButton(const QString &text, bool isDefault, QWidget *parent = nullptr);
    QSize sizeHint() const override;

protected:
    void paintEvent(QPaintEvent *) override;

private:
    bool m_default;
};

void paintCapsule(QPainter &p, const QRectF &r, bool front = true);   // front: its window is the active one

} // namespace am
