#include "alert.h"
#include "theme.h"
#include "windowshadow.h"

#include <QIcon>
#include <QKeyEvent>
#include <QLabel>
#include <QMouseEvent>
#include <QPainter>
#include <QStandardPaths>
#include <QVBoxLayout>
#include <QWindow>

using namespace Qt::StringLiterals;

namespace preview {

CapsuleButton::CapsuleButton(const QString &text, bool primary, QWidget *parent)
    : QAbstractButton(parent), m_primary(primary)
{
    setText(text);
    setFont(uiFont(t::preview_alertTextSize, primary ? QFont::DemiBold : QFont::Normal));
    setFocusPolicy(Qt::StrongFocus);
}

QSize CapsuleButton::sizeHint() const
{
    return {fontMetrics().horizontalAdvance(text()) + int(2 * t::portalDialog_padding), int(t::portalDialog_buttonHeight)};
}

void CapsuleButton::paintEvent(QPaintEvent *)
{
    const Theme &th = theme();
    QPainter p(this);
    p.setRenderHint(QPainter::Antialiasing);
    QColor fill = m_primary ? th.accent : th.capsuleActive;
    if (isDown()) fill = fill.darker(115);
    p.setPen(Qt::NoPen);
    p.setBrush(fill);
    p.drawRoundedRect(rect(), height() / 2.0, height() / 2.0);
    p.setPen(m_primary ? QColor(Qt::white) : th.label);
    p.drawText(rect(), Qt::AlignCenter, text());
}

void CapsuleButton::keyPressEvent(QKeyEvent *event)
{
    if (event->key() == Qt::Key_Return || event->key() == Qt::Key_Enter) click();
    else QAbstractButton::keyPressEvent(event);
}

Alert::Alert(const QString &title, const QString &info, QWidget *parent)
    : QDialog(parent), m_title(title), m_info(info)
{
    setObjectName(u"previewAlert"_s);
    setWindowTitle(tr("Preview"));
    setWindowFlag(Qt::FramelessWindowHint);
    setAttribute(Qt::WA_TranslucentBackground);

    const int pad = int(t::portalDialog_padding), inset = int(t::portalDialog_iconInset) - pad;
    const int textWidth = int(t::portalDialog_width) - 2 * (pad + inset);
    auto *col = new QVBoxLayout(this);
    col->setContentsMargins(pad, int(t::portalDialog_iconTop), pad, pad);
    col->setSpacing(0);

    const int side = int(t::portalDialog_iconSize);
    auto *icon = new QLabel;
    QString art = QStandardPaths::locate(QStandardPaths::GenericDataLocation, u"shelf/icons/256/preview.png"_s);
    if (art.isEmpty())
        art = QStandardPaths::locate(QStandardPaths::GenericDataLocation, u"shelf/apple-assets/raw/icons/preview.png"_s);
    const QIcon picture = art.isEmpty() ? QIcon::fromTheme(u"org.shelf.preview"_s, QIcon::fromTheme(u"image-viewer"_s)) : QIcon(art);
    icon->setPixmap(picture.pixmap(QSize(side, side), devicePixelRatioF()));
    icon->setFixedSize(side + inset, side);
    icon->setAlignment(Qt::AlignRight);
    col->addWidget(icon);
    col->addSpacing(int(t::portalDialog_titleGap));
    auto line = [&](const QString &text, int weight) {
        auto *l = new QLabel(text);
        l->setTextFormat(Qt::PlainText);
        l->setFont(uiFont(t::preview_alertTextSize, weight));
        l->setWordWrap(true);
        l->setIndent(0);
        l->setContentsMargins(inset, 0, inset, 0);
        QPalette pal = l->palette();
        pal.setColor(QPalette::WindowText, theme().label);
        l->setPalette(pal);
        l->setFixedWidth(textWidth + 2 * inset);
        l->setMinimumHeight(l->heightForWidth(textWidth + 2 * inset));
        col->addWidget(l);
    };
    line(title, QFont::Bold);
    if (!info.isEmpty()) {
        col->addSpacing(int(t::portalDialog_bodyGap));
        line(info, QFont::Normal);
    }
    col->addSpacing(int(t::portalDialog_buttonsTop));
    auto *ok = new CapsuleButton(tr("OK"), true);
    ok->setObjectName(u"alertOk"_s);
    ok->setFixedHeight(int(t::portalDialog_buttonHeight));
    connect(ok, &QAbstractButton::clicked, this, &QDialog::accept);
    col->addWidget(ok);
    setFixedWidth(int(t::portalDialog_width));
    adjustSize();
    ok->setFocus();
}

Alert *Alert::show(QWidget *parent, const QString &title, const QString &info)
{
    auto *a = new Alert(title, info, parent && parent->isVisible() ? parent : nullptr);
    a->setAttribute(Qt::WA_DeleteOnClose);
    a->open();
    return a;
}

void Alert::paintEvent(QPaintEvent *)
{
    QPainter p(this);
    p.setRenderHint(QPainter::Antialiasing);
    const QRectF r = QRectF(rect()).adjusted(0.5, 0.5, -0.5, -0.5);
    const bool dark = theme().dark;
    p.setPen(QPen(qc(dark ? t::portalDialog_stroke_dark : t::portalDialog_stroke_light), 1));
    p.setBrush(qc(dark ? t::portalDialog_background_dark : t::portalDialog_background_light));
    p.drawRoundedRect(r, t::portalDialog_radius, t::portalDialog_radius);
}

void Alert::showEvent(QShowEvent *event)
{
    QDialog::showEvent(event);
    if (windowHandle() && !windowHandle()->property("shelfShadow").toBool()) {
        windowHandle()->setProperty("shelfShadow", true);
        attachWindowShadow(windowHandle());
    }
}

void Alert::mousePressEvent(QMouseEvent *event)
{
    if (event->button() == Qt::LeftButton && windowHandle()) windowHandle()->startSystemMove();
}

} // namespace preview
