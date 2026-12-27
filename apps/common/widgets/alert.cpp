#include "alert.h"
#include "theme.h"
#include "framelessshadow.h"

#include <QGuiApplication>
#include <QHBoxLayout>
#include <QIcon>
#include <QKeyEvent>
#include <QLabel>
#include <QLineEdit>
#include <QMouseEvent>
#include <QPainter>
#include <QShortcut>
#include <QStandardPaths>
#include <QVBoxLayout>
#include <QWindow>

#include <algorithm>
#include <utility>

using namespace Qt::StringLiterals;

namespace shelfui {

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
    const bool lit = m_primary && inFront(this);
    QColor fill = lit ? th.accent : th.capsuleActive;
    if (isDown()) fill = fill.darker(115);
    p.setPen(Qt::NoPen);
    p.setBrush(fill);
    p.drawRoundedRect(rect(), height() / 2.0, height() / 2.0);
    const QColor red = qc(th.dark ? t::portalDialog_error_dark : t::portalDialog_error_light);
    p.setPen(lit ? QColor(Qt::white) : m_destructive ? red : th.label);
    if (!isEnabled()) p.setOpacity(0.5);
    p.drawText(rect(), Qt::AlignCenter, text());
    if (hasFocus() && !m_primary) {
        p.setPen(QPen(th.accent, 2));
        p.setBrush(Qt::NoBrush);
        p.drawRoundedRect(QRectF(rect()).adjusted(1, 1, -1, -1), height() / 2.0 - 1, height() / 2.0 - 1);
    }
}

void CapsuleButton::keyPressEvent(QKeyEvent *event)
{
    if (event->key() == Qt::Key_Return || event->key() == Qt::Key_Enter) click();
    else QAbstractButton::keyPressEvent(event);
}

static QString s_asset = u"preview"_s, s_themeIcon = u"org.shelf.preview"_s;

void Alert::setAppIcon(const QString &asset, const QString &themeIcon)
{
    s_asset = asset;
    s_themeIcon = themeIcon;
}

Alert::Alert(const AlertSpec &spec, QWidget *parent)
    : QDialog(parent), m_title(spec.title), m_info(spec.info)
{
    setObjectName(u"shelfAlert"_s);
    setWindowTitle(QGuiApplication::applicationDisplayName());
    setWindowFlag(Qt::FramelessWindowHint);
    setAttribute(Qt::WA_TranslucentBackground);

    const int pad = int(t::portalDialog_padding), inset = int(t::portalDialog_iconInset) - pad;
    const int textWidth = int(t::portalDialog_width) - 2 * (pad + inset);
    auto *col = new QVBoxLayout(this);
    col->setContentsMargins(pad, int(t::portalDialog_iconTop), pad, pad);
    col->setSpacing(0);

    const int side = int(t::portalDialog_iconSize);
    auto *icon = new QLabel;
    QString art = QStandardPaths::locate(QStandardPaths::GenericDataLocation, u"shelf/icons/256/"_s + s_asset + u".png"_s);
    if (art.isEmpty())
        art = QStandardPaths::locate(QStandardPaths::GenericDataLocation, u"shelf/apple-assets/raw/icons/"_s + s_asset + u".png"_s);
    const QIcon picture = art.isEmpty() ? QIcon::fromTheme(s_themeIcon, QIcon::fromTheme(u"text-x-generic"_s)) : QIcon(art);
    icon->setPixmap(picture.pixmap(QSize(side, side), devicePixelRatioF()));
    icon->setFixedSize(side + inset, side);   // icon, title and text start at the left, as in 27-Golden-Gate-Finder-Accessory-Permission.png
    icon->setAlignment(Qt::AlignRight);
    col->addWidget(icon);
    col->addSpacing(int(t::portalDialog_titleGap));
    auto line = [&](const QString &text, int weight, const QColor &color) {
        auto *l = new QLabel(text);
        l->setTextFormat(Qt::PlainText);
        l->setFont(uiFont(t::preview_alertTextSize, weight));
        l->setWordWrap(true);
        l->setIndent(0);
        l->setContentsMargins(inset, 0, inset, 0);
        QPalette pal = l->palette();
        pal.setColor(QPalette::WindowText, color);
        l->setPalette(pal);
        l->setFixedWidth(textWidth + 2 * inset);
        l->setMinimumHeight(l->heightForWidth(textWidth + 2 * inset));
        col->addWidget(l);
    };
    const bool dark = theme().dark;
    line(spec.title, QFont::Bold, theme().label);
    if (!spec.info.isEmpty()) {
        col->addSpacing(int(t::portalDialog_bodyGap));
        line(spec.info, QFont::Normal, theme().label);
    }
    if (spec.password) {
        col->addSpacing(int(t::portalDialog_titleGap));
        m_field = new QLineEdit;
        m_field->setObjectName(u"alertPassword"_s);
        m_field->setEchoMode(QLineEdit::Password);
        m_field->setPlaceholderText(tr("Password"));
        m_field->setFont(uiFont(t::preview_alertTextSize, QFont::Normal));
        m_field->setFixedHeight(int(t::portalDialog_buttonHeight));
        // a password is not something to suggest, spell-check or learn
        m_field->setInputMethodHints(Qt::ImhHiddenText | Qt::ImhSensitiveData | Qt::ImhNoPredictiveText | Qt::ImhNoAutoUppercase);
        m_field->setContextMenuPolicy(Qt::NoContextMenu);
        m_field->setStyleSheet(u"QLineEdit { background: %1; border: 1px solid %2; border-radius: %3px; padding: 0 8px; color: %4; }"
                               "QLineEdit:focus { border: 2px solid %5; }"_s
                                   .arg(theme().searchField.name(QColor::HexArgb), theme().searchStroke.name(QColor::HexArgb))
                                   .arg(int(t::controlRadius))
                                   .arg(theme().label.name(QColor::HexArgb), theme().accent.name(QColor::HexArgb)));
        col->addWidget(m_field);
        if (!spec.error.isEmpty()) {
            col->addSpacing(int(t::portalDialog_bodyGap));
            line(spec.error, QFont::Normal, qc(dark ? t::portalDialog_error_dark : t::portalDialog_error_light));
        }
    }
    col->addSpacing(int(t::portalDialog_buttonsTop));

    QList<AlertButton> buttons = spec.buttons;
    if (buttons.isEmpty()) buttons = {{u"ok"_s, tr("OK"), AlertButton::Default}};
    // two short ones share a row (Cancel left, default right), anything else is a stack with the default on top
    QList<CapsuleButton *> made;
    int widest = 0;
    CapsuleButton *primary = nullptr;
    for (const AlertButton &b : std::as_const(buttons)) {
        auto *w = new CapsuleButton(b.text, b.role == AlertButton::Default);
        w->setObjectName(b.id == u"ok" ? u"alertOk"_s : u"alert-"_s + b.id);
        w->setDestructive(b.role == AlertButton::Destructive);
        w->setFixedHeight(int(t::portalDialog_buttonHeight));
        connect(w, &QAbstractButton::clicked, this, [this, id = b.id] { choose(id); });
        if (b.role == AlertButton::Cancel) m_cancel = b.id;
        // macOS: Cmd+D is "Don't Save" where saving is offered (keyd sends Cmd+D as Ctrl+D). No other button that loses
        // something has a key.
        if (b.role == AlertButton::Destructive && b.id == u"delete" && buttons.first().id == u"save")
            for (const QKeySequence &k : {QKeySequence(Qt::CTRL | Qt::Key_D), QKeySequence(Qt::META | Qt::Key_D)})
                connect(new QShortcut(k, this), &QShortcut::activated, w, &QAbstractButton::click);
        if (b.role == AlertButton::Default) primary = w;
        widest = std::max(widest, w->sizeHint().width());
        made.append(w);
    }
    const int inner = int(t::portalDialog_width) - 2 * pad;
    if (made.size() == 2 && 2 * widest + int(t::portalDialog_buttonGap) <= inner) {
        auto *row = new QHBoxLayout;
        row->setSpacing(int(t::portalDialog_buttonGap));
        if (made.first() == primary) made.swapItemsAt(0, 1);
        for (CapsuleButton *b : std::as_const(made)) row->addWidget(b, 1);
        col->addLayout(row);
    } else {
        for (int i = 0; i < made.size(); ++i) {
            if (i) col->addSpacing(int(t::portalDialog_buttonGap));
            col->addWidget(made.at(i));
        }
    }
    setFixedWidth(int(t::portalDialog_width));
    adjustSize();
    if (m_field) {
        if (primary) {
            primary->setEnabled(false);
            connect(m_field, &QLineEdit::textChanged, primary, [primary](const QString &text) { primary->setEnabled(!text.isEmpty()); });
            connect(m_field, &QLineEdit::returnPressed, primary, [primary] { if (primary->isEnabled()) primary->click(); });
        }
        m_field->setFocus();
    } else if (primary) {
        primary->setFocus();
    }
}

void Alert::choose(const QString &id)
{
    m_choice = id;
    accept();
}

void Alert::done(int result)
{
    if (result != QDialog::Accepted) m_choice = m_cancel;   // Esc, the window closed
    QString typed;
    if (m_field) {
        typed = m_field->text();
        m_field->clear();
    }
    const Reply reply = std::exchange(m_reply, nullptr);
    QDialog::done(result);
    if (reply) reply(m_choice, typed);
    typed.fill(u'\0');
}

Alert *Alert::ask(QWidget *parent, const AlertSpec &spec, Reply reply)
{
    auto *a = new Alert(spec, parent && parent->isVisible() ? parent : nullptr);
    a->m_reply = std::move(reply);
    a->setAttribute(Qt::WA_DeleteOnClose);
    a->open();
    return a;
}

Alert *Alert::show(QWidget *parent, const QString &title, const QString &info)
{
    return ask(parent, {title, info, {}, false, {}}, nullptr);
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

} // namespace shelfui
