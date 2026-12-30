// Terminal's Settings (Cmd+,): the profiles, how each looks, and which one new windows use. Changes apply at once.
#pragma once

#include "profile.h"

#include <QAbstractButton>
#include <QDialog>

#include <functional>

class QCheckBox;
class QComboBox;
class QLabel;
class QListWidget;
class QSpinBox;
class QToolButton;

class ColorWell : public QAbstractButton
{
    Q_OBJECT
public:
    explicit ColorWell(QWidget *parent = nullptr);
    QColor color() const { return m_color; }
    void setColor(const QColor &c);
    QSize sizeHint() const override { return {44, 22}; }
Q_SIGNALS:
    void picked(const QColor &c);
protected:
    void paintEvent(QPaintEvent *) override;
private:
    QColor m_color;
};

class SettingsWindow : public QDialog
{
    Q_OBJECT
public:
    static SettingsWindow *open(QWidget *from);
    explicit SettingsWindow(QWidget *parent = nullptr);

private:
    void fillList();
    void showProfile();
    void change(const std::function<void(TermProfile &)> &f);
    void applyTheme();
    QString selected() const;

    QListWidget *m_list;
    QToolButton *m_add, *m_remove, *m_default;
    ColorWell *m_text, *m_background, *m_cursor;
    QComboBox *m_family, *m_shape;
    QSpinBox *m_size, *m_columns, *m_lines;
    QCheckBox *m_blink;
    QCheckBox *m_blur = nullptr;
    QSpinBox *m_opacity = nullptr;
    QLabel *m_note;
    bool m_filling = false;
};
