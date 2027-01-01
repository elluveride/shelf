#pragma once
// The ruler over rich text (27-Golden-Gate-TextEdit.png): indents and tab stops of the paragraph with the cursor. Drag one to move
// it, pull a tab stop down off the ruler to take it away, click in the row of marks for a new one; its menu changes its kind.
#include <QTextOption>
#include <QWidget>

class Ruler : public QWidget
{
    Q_OBJECT
public:
    explicit Ruler(QWidget *parent = nullptr);
    struct Marks {                     // points from the text's left edge
        qreal first = 0, left = 0, right = 0;      // right: from the right edge
        QList<QTextOption::Tab> tabs;              // empty: Qt's own, every half inch
        bool operator==(const Marks &) const = default;
    };
    void show(const Marks &m, qreal origin, qreal width);   // where the text begins in this widget, and how wide it is
    const Marks &marks() const { return m_marks; }
    static constexpr qreal kStep = 36;                      // between two tab stops nobody has set

Q_SIGNALS:
    void changed(const Ruler::Marks &marks);

protected:
    void paintEvent(QPaintEvent *) override;
    void mousePressEvent(QMouseEvent *e) override;
    void mouseMoveEvent(QMouseEvent *e) override;
    void mouseReleaseEvent(QMouseEvent *e) override;
    void contextMenuEvent(QContextMenuEvent *e) override;

private:
    enum Kind { None, First, Left, Right, TabStop };
    struct Hit { Kind kind = None; int tab = -1; };
    Hit at(const QPointF &p) const;
    QList<QTextOption::Tab> tabs() const;
    qreal snapped(qreal x) const;
    void commit(const Marks &m);
    static bool metric();
    Marks m_marks, m_before;
    qreal m_origin = 0, m_width = 0;
    Hit m_drag;
    bool m_off = false;                // pulled off the ruler
};
