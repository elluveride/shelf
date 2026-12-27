#pragma once
// A small window with choices beside a piece of text, without taking the keyboard from it: the accents of a held key in a row
// above the letter, or spelling suggestions in a list below the word. One drawing for Qt Quick and Qt Widgets.
#include <QAccessibleObject>
#include <QColor>
#include <QFont>
#include <QRasterWindow>

struct PopoverChoice {
    QString text;
    QString caption;             // the number under an accent
    bool separator = false;      // a line above it
};

class ChoicePopover : public QRasterWindow
{
    Q_OBJECT
public:
    enum Shape { Row, List };
    // `at`: the letter or word, in the coordinates of `over`
    ChoicePopover(Shape shape, const QList<PopoverChoice> &choices, const QFont &font, bool dark, const QColor &accent);
    void showAt(QWindow *over, const QRectF &at);

    Shape shape() const { return m_shape; }
    int count() const { return int(m_choices.size()); }
    QString text(int i) const { return m_choices.value(i).text; }
    int current() const { return m_current; }
    void setCurrent(int i);
    void step(int by);
    QRectF cell(int i) const;            // in the window
    QSize wholeSize() const;
    void render(QPainter *p) const;      // also for the input method, which has no window of Qt's
    QAccessibleInterface *accessibleRoot() const override;

Q_SIGNALS:
    void picked(int i);

protected:
    void paintEvent(QPaintEvent *) override;
    void mouseMoveEvent(QMouseEvent *e) override;
    void mousePressEvent(QMouseEvent *e) override;
    void mouseReleaseEvent(QMouseEvent *e) override;
    bool event(QEvent *e) override;

private:
    int at(const QPointF &p) const;
    QRectF body() const;
    Shape m_shape;
    QList<PopoverChoice> m_choices;
    QFont m_font, m_small;
    bool m_dark;
    QColor m_accent;
    int m_current = -1;
    qreal m_width = 0, m_tail = 0;       // the widest cell; where the tail points
};
