#pragma once
// Window tabs of the widget apps, as macOS draws them: equal widths filling the row, the close button on the left of the
// tab under the pointer, "+" at the right end. The window shows it only while it has more than one tab.
#include <QAbstractButton>
#include <QTabBar>

namespace shelfui {

class TabGlyph : public QAbstractButton
{
    Q_OBJECT
public:
    enum Glyph { Close, Plus };
    explicit TabGlyph(Glyph glyph, QWidget *parent = nullptr);
    QSize sizeHint() const override;
protected:
    void paintEvent(QPaintEvent *) override;
    void enterEvent(QEnterEvent *) override { update(); }
    void leaveEvent(QEvent *) override { update(); }
private:
    Glyph m_glyph;
};

class DocTabs : public QTabBar
{
    Q_OBJECT
public:
    explicit DocTabs(QWidget *parent = nullptr);
    int add(const QString &title);
    void applyTheme();
Q_SIGNALS:
    void closeClicked(int index);
protected:
    QSize tabSizeHint(int) const override;
    QSize minimumTabSizeHint(int index) const override;
    void mousePressEvent(QMouseEvent *e) override;
    void mouseMoveEvent(QMouseEvent *e) override;
    void leaveEvent(QEvent *e) override;
    void tabLayoutChange() override;
    void paintEvent(QPaintEvent *) override;
private:
    void hover(int index);
    int m_hover = -1;
};

} // namespace shelfui
