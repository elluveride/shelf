#pragma once
// Small panels with a few fields in the Qt Widgets apps (Select Line, Adjust Size, the inspector) in Shelf's look, light and dark,
// whatever the platform style is. Alerts are alert.h, printing printsheet.h.
#include <QCheckBox>
#include <QComboBox>

class QDialog;

namespace shelfui {

void stylePanel(QWidget *panel);                   // background, labels, text and number fields
// OK and Cancel as capsules at the right; Return and Esc press them
QWidget *panelButtons(QDialog *panel, const QString &ok, const QString &cancel);

class PanelCheck : public QCheckBox {
    Q_OBJECT
public:
    using QCheckBox::QCheckBox;
    QSize sizeHint() const override;
protected:
    bool hitButton(const QPoint &) const override { return true; }
    void paintEvent(QPaintEvent *) override;
};

class PanelCombo : public QComboBox {
    Q_OBJECT
public:
    using QComboBox::QComboBox;
protected:
    void paintEvent(QPaintEvent *) override;
};

QString fileSize(qint64 bytes);                    // as Finder counts: 1 KB = 1000 bytes

} // namespace shelfui
