#pragma once
// TextEdit's two bars: the format bar over rich text (27-Golden-Gate-TextEdit.png) and the find bar.
#include <QAbstractButton>
#include <QTextBlockFormat>
#include <QTextCharFormat>
#include <QTextListFormat>
#include <QWidget>

class QLineEdit;
class QMenu;
class QCheckBox;

// One control: a cell of a grey rounded group, or a pop-up on its own
class BarButton : public QAbstractButton
{
    Q_OBJECT
public:
    enum Glyph { Label, Bold, Italic, Underline, Strike, Color, Highlight, AlignLeft, AlignCenter, AlignRight, Justify, List, Previous, Next };
    enum Place { Alone, First, Middle, Last };
    BarButton(Glyph glyph, Place place, int width, QWidget *parent = nullptr);
    void setPopup(QMenu *menu);
    void setField() { m_field = true; }             // white, with the chevron on a grey plate: a number to choose
    void setInset(qreal x) { m_inset = x; }        // of a label
    void setColor(const QColor &c) { m_color = c; update(); }
    QSize sizeHint() const override;
protected:
    void paintEvent(QPaintEvent *) override;
private:
    Glyph m_glyph;
    Place m_place;
    int m_width;
    QMenu *m_menu = nullptr;
    qreal m_inset = 5.5;
    bool m_field = false;
    QColor m_color;
};

class FormatBar : public QWidget
{
    Q_OBJECT
public:
    explicit FormatBar(QWidget *parent = nullptr);
    void show(const QTextCharFormat &c, const QTextBlockFormat &b, qreal points);
    struct ListKind { QString name; QTextListFormat::Style style; QString suffix; };
    static const QList<ListKind> &listKinds();             // for the menus; the first one is none
    static QList<std::pair<QString, QFont>> faces(const QString &family);   // Regular, Light Italic ...; weight and slant count
Q_SIGNALS:
    void changeText(const QTextCharFormat &change);        // merge into the selection
    void clearText(int property);                          // back to the default (text colour, highlight)
    void changeSize(qreal points);
    void changeAlignment(Qt::Alignment a);
    void changeSpacing(qreal factor);
    void changeList(int kind);                             // of listKinds()
private:
    BarButton *m_bold, *m_italic, *m_underline, *m_strike, *m_color, *m_highlight, *m_family, *m_face, *m_size, *m_list, *m_spacing;
    BarButton *m_align[4];
    void paintEvent(QPaintEvent *) override;
};

class FindBar : public QWidget
{
    Q_OBJECT
public:
    explicit FindBar(QWidget *parent = nullptr);
    void open(bool replace, const QString &text);
    QString text() const;
    QString replacement() const;
    int flags() const;             // Editor::FindFlag
    void setText(const QString &t);
    void setFound(bool found, const QString &note = {});
    void applyTheme();
Q_SIGNALS:
    void changed();
    void next();
    void previous();
    void replaceOne();
    void replaceAll();
    void closed();
protected:
    bool eventFilter(QObject *o, QEvent *e) override;
    void paintEvent(QPaintEvent *) override;
private:
    QLineEdit *m_find, *m_replace;
    QCheckBox *m_showReplace;
    QWidget *m_second;
    QAction *m_case, *m_words;
    class QLabel *m_note;
};
