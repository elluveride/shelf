// macOS-style window tab bar: equal-width tabs filling the row, the close button shows on the hovered tab's
// left edge, "+" at the right end. Only shown while the window has more than one tab.
#pragma once

#include <QAbstractButton>
#include <QTabBar>

class GlyphButton : public QAbstractButton
{
    Q_OBJECT
public:
    enum Glyph { Close, Plus };
    GlyphButton(Glyph glyph, QWidget *parent = nullptr);
    QSize sizeHint() const override;

protected:
    void paintEvent(QPaintEvent *) override;
    void enterEvent(QEnterEvent *) override { update(); }
    void leaveEvent(QEvent *) override { update(); }

private:
    Glyph m_glyph;
};

class TabBar : public QTabBar
{
    Q_OBJECT
public:
    explicit TabBar(QWidget *parent = nullptr);
    void applyProfile();
    void addCloseButton(int index);

Q_SIGNALS:
    void closeClicked(int index);

protected:
    QSize tabSizeHint(int index) const override;
    QSize minimumTabSizeHint(int index) const override;
    void mouseMoveEvent(QMouseEvent *e) override;
    void leaveEvent(QEvent *e) override;
    void tabLayoutChange() override;
    void paintEvent(QPaintEvent *e) override;

private:
    void updateHover(int index);
    int m_hover = -1;
};
