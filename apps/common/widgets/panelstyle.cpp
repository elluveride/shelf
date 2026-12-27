#include "panelstyle.h"

#include "alert.h"
#include "symbols.h"
#include "theme.h"

#include <QDialog>
#include <QHBoxLayout>
#include <QLocale>
#include <QPainter>
#include <QShortcut>

using namespace Qt::StringLiterals;

namespace shelfui {

void stylePanel(QWidget *panel)
{
    const Theme &th = theme();
    const auto c = [](const QColor &x) { return x.name(QColor::HexArgb); };
    QColor back = qc(th.dark ? t::portalDialog_background_dark : t::portalDialog_background_light);
    back.setAlpha(255);
    QPalette p = panel->palette();
    p.setColor(QPalette::Window, back);
    p.setColor(QPalette::WindowText, th.label);
    p.setColor(QPalette::Text, th.label);
    p.setColor(QPalette::Highlight, th.accent);
    panel->setPalette(p);
    panel->setAutoFillBackground(true);
    panel->setFont(uiFont(t::preview_alertTextSize, QFont::Normal));
    panel->setStyleSheet(u"QLabel { color: %1; background: transparent; }"
                          "QLineEdit, QAbstractSpinBox { background: %2; border: 1px solid %3; border-radius: %4px; padding: 0 6px; min-height: %5px; color: %1; selection-background-color: %6; }"
                          "QLineEdit:focus, QAbstractSpinBox:focus { border: 2px solid %6; padding: 0 5px; }"
                          "QLineEdit:disabled, QAbstractSpinBox:disabled { color: %7; }"
                          "QAbstractSpinBox::up-button, QAbstractSpinBox::down-button { width: 0; border: none; }"_s
                             .arg(c(th.label), c(th.searchField), c(th.searchStroke)).arg(int(t::controlRadius)).arg(int(t::documentTitle_fieldHeight) - 2)
                             .arg(c(th.accent), c(th.tertiaryLabel)));
}

QWidget *panelButtons(QDialog *panel, const QString &ok, const QString &cancel)
{
    auto *row = new QWidget(panel);
    auto *l = new QHBoxLayout(row);
    l->setContentsMargins(0, int(t::documentTitle_rowGap), 0, 0);
    l->setSpacing(int(t::portalDialog_buttonGap));
    l->addStretch(1);
    auto *no = new CapsuleButton(cancel, false), *yes = new CapsuleButton(ok, true);
    no->setObjectName(u"panelCancel"_s);
    yes->setObjectName(u"panelOk"_s);
    for (CapsuleButton *b : {no, yes}) {
        b->setFixedHeight(int(t::portalDialog_buttonHeight));
        b->setMinimumWidth(int(t::documentTitle_buttonWidth));
        l->addWidget(b);
    }
    QObject::connect(no, &QAbstractButton::clicked, panel, &QDialog::reject);
    const auto accept = [panel] {
        if (QWidget *f = panel->focusWidget()) f->clearFocus();   // a number field counts what was typed when it is left
        panel->accept();
    };
    QObject::connect(yes, &QAbstractButton::clicked, panel, accept);
    for (const int key : {Qt::Key_Return, Qt::Key_Enter}) QObject::connect(new QShortcut(QKeySequence(key), panel), &QShortcut::activated, panel, accept);
    return row;
}

QSize PanelCheck::sizeHint() const
{
    return {int(t::printSheet_radio) + 6 + fontMetrics().horizontalAdvance(text()) + 2, int(t::printSheet_lineHeight)};
}

void PanelCheck::paintEvent(QPaintEvent *)
{
    QPainter p(this);
    p.setRenderHint(QPainter::Antialiasing);
    const Theme &th = theme();
    const qreal d = t::printSheet_radio;
    const QRectF box(0, (height() - d) / 2, d, d);
    if (!isEnabled()) p.setOpacity(0.4);
    p.setPen(Qt::NoPen);
    p.setBrush(isChecked() ? th.accent : th.capsuleActive);
    p.drawRoundedRect(box, d / 4, d / 4);
    if (isChecked()) p.drawPixmap(box.adjusted(2, 2, -2, -2).toRect(), symbolPixmap(u"checkmark"_s, Qt::white, int(d) - 4, devicePixelRatioF()));
    if (hasFocus()) {
        p.setPen(QPen(th.accent.lighter(130), 2));
        p.setBrush(Qt::NoBrush);
        p.drawRoundedRect(box, d / 4, d / 4);
    }
    p.setPen(th.label);
    p.drawText(QRectF(d + 6, 0, width() - d - 6, height()), Qt::AlignVCenter, text());
}

void PanelCombo::paintEvent(QPaintEvent *)
{
    QPainter p(this);
    p.setRenderHint(QPainter::Antialiasing);
    const Theme &th = theme();
    p.setPen(hasFocus() ? QPen(th.accent, 2) : QPen(Qt::NoPen));
    p.setBrush(th.capsuleActive);
    p.drawRoundedRect(QRectF(rect()).adjusted(1, 1, -1, -1), t::controlRadius, t::controlRadius);
    const QPixmap arrows = symbolPixmap(u"chevron.up.chevron.down"_s, th.label, 10, devicePixelRatioF());
    p.drawPixmap(QPointF(width() - 16, (height() - arrows.deviceIndependentSize().height()) / 2), arrows);
    p.setPen(th.label);
    p.drawText(QRect(8, 0, width() - 28, height()), Qt::AlignVCenter, currentText());
}

QString fileSize(qint64 bytes)
{
    QLocale l;
    return l.formattedDataSize(bytes, bytes < 1000000 ? 0 : 1, QLocale::DataSizeSIFormat).replace(u"kB"_s, u"KB"_s);
}

} // namespace shelfui
