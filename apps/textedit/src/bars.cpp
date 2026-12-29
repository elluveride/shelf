#include "bars.h"
#include "editor.h"
#include "alert.h"
#include "theme.h"
#include "uifont.h"
#include "symbols.h"

#include <QCheckBox>
#include <QFontDatabase>
#include <QHBoxLayout>
#include <QKeyEvent>
#include <QLabel>
#include <QLineEdit>
#include <QMenu>
#include <QPainter>
#include <QPainterPath>

using namespace Qt::StringLiterals;
using namespace shelfui;

#define TV(name) (theme().dark ? qc(t::textedit_##name##_dark) : qc(t::textedit_##name##_light))

BarButton::BarButton(Glyph glyph, Place place, int width, QWidget *parent)
    : QAbstractButton(parent), m_glyph(glyph), m_place(place), m_width(width)
{
    setFocusPolicy(Qt::NoFocus);
    setAttribute(Qt::WA_Hover);
    setFixedSize(sizeHint());
}

QSize BarButton::sizeHint() const { return {m_width, int(t::textedit_controlHeight)}; }

void BarButton::setPopup(QMenu *menu)
{
    m_menu = menu;
    connect(this, &QAbstractButton::clicked, this, [this] { m_menu->popup(mapToGlobal(QPoint(0, height() + 2))); });
}

void BarButton::paintEvent(QPaintEvent *)
{
    QPainter p(this);
    p.setRenderHint(QPainter::Antialiasing);
    if (!isEnabled()) p.setOpacity(0.4);
    const qreal r = t::textedit_controlRadius;
    const QRectF box(rect());
    // the cell's part of the group's rounded rectangle
    QPainterPath shape;
    shape.addRoundedRect(box.adjusted(m_place == Middle || m_place == Last ? -2 * r : 0, 0, m_place == Middle || m_place == First ? 2 * r : 0, 0), r, r);
    p.setClipRect(box);
    const bool swatch = m_glyph == Color || m_glyph == Highlight;
    if (swatch) {
        p.setPen(m_glyph == Color ? QPen(Qt::NoPen) : QPen(TV(fieldStroke), 1));   // Apple's black swatch goes to its edge
        p.setBrush(m_glyph == Color ? (m_color.isValid() ? m_color : theme().label) : m_color.isValid() ? m_color : TV(field));
        p.drawRoundedRect(m_glyph == Color ? box : box.adjusted(0.5, 0.5, -0.5, -0.5), r, r);
    } else {
        p.fillPath(shape, isChecked() ? accentIn(this) : TV(control));
        if (isDown()) p.fillPath(shape, TV(controlDivider));
    }
    const QColor ink = isChecked() ? QColor(Qt::white) : TV(controlInk);
    if ((m_place == Middle || m_place == Last) && !isChecked()) p.fillRect(QRectF(0, 4, 1, height() - 8), TV(controlDivider));
    p.setPen(ink);
    QFont f = uiFont(t::textedit_barTextSize, QFont::Medium);
    const QPointF c = box.center();
    const auto chevrons = [&](qreal x) {
        p.setPen(QPen(ink, 1.3, Qt::SolidLine, Qt::RoundCap, Qt::RoundJoin));
        p.drawPolyline(QPolygonF{{x - 2.5, c.y() - 2.5}, {x, c.y() - 5}, {x + 2.5, c.y() - 2.5}});
        p.drawPolyline(QPolygonF{{x - 2.5, c.y() + 2.5}, {x, c.y() + 5}, {x + 2.5, c.y() + 2.5}});
    };
    switch (m_glyph) {
    case Label:
        f.setLetterSpacing(QFont::AbsoluteSpacing, ShelfKit::UiFont::tracking(-0.07));
        p.setFont(f);
        p.drawText(box.adjusted(5.5, 0, -16, 0), Qt::AlignVCenter | Qt::AlignLeft, QFontMetrics(f).elidedText(text(), Qt::ElideRight, width() - 23));
        chevrons(box.right() - 11.5);
        break;
    case Bold: f.setWeight(QFont::Bold); p.setFont(f); p.drawText(box, Qt::AlignCenter, u"B"_s); break;
    case Italic: f.setItalic(true); p.setFont(f); p.drawText(box, Qt::AlignCenter, u"I"_s); break;
    case Underline: f.setUnderline(true); p.setFont(f); p.drawText(box, Qt::AlignCenter, u"U"_s); break;
    case Strike: f.setStrikeOut(true); p.setFont(f); p.drawText(box, Qt::AlignCenter, u"S"_s); break;
    case Color: break;
    case Highlight:
        p.setPen(ink);
        p.setFont(f);
        p.drawText(box, Qt::AlignCenter, u"A"_s);
        if (!m_color.isValid()) {
            p.setPen(QPen(theme().dark ? qc(t::accent_presets_red_dark) : qc(t::accent_presets_red_light), 1.2));
            p.drawLine(box.bottomLeft() + QPointF(4, -4), box.topRight() + QPointF(-4, 4));
        }
        break;
    case AlignLeft: case AlignCenter: case AlignRight: case Justify: {
        p.setPen(QPen(ink, 1.1, Qt::SolidLine, Qt::RoundCap));
        const qreal w = 10, shorter[4] = {10, 7, 10, 7};
        for (int i = 0; i < 4; ++i) {
            const qreal l = m_glyph == Justify ? w : shorter[i], y = c.y() - 4.5 + 3 * i;
            const qreal x = m_glyph == AlignRight ? c.x() + w / 2 - l : m_glyph == AlignCenter ? c.x() - l / 2 : c.x() - w / 2;
            p.drawLine(QPointF(x, y), QPointF(x + l, y));
        }
        break;
    }
    case Previous: case Next: {
        const qreal d = m_glyph == Previous ? -1 : 1;
        p.setPen(QPen(ink, 1.5, Qt::SolidLine, Qt::RoundCap, Qt::RoundJoin));
        p.drawPolyline(QPolygonF{{c.x() - 1.75 * d, c.y() - 3.5}, {c.x() + 1.75 * d, c.y()}, {c.x() - 1.75 * d, c.y() + 3.5}});
        break;
    }
    }
}

// ---------------------------------------------------------------- format bar
FormatBar::FormatBar(QWidget *parent) : QWidget(parent)
{
    setFixedHeight(int(t::textedit_barHeight));
    auto *l = new QHBoxLayout(this);
    l->setContentsMargins(int(t::textedit_barInset), int(t::textedit_barTop), int(t::textedit_barInset), 0);
    l->setAlignment(Qt::AlignTop);
    l->setSpacing(0);
    const int seg = int(t::textedit_segmentWidth), gap = int(t::textedit_controlGap);
    const auto toggle = [&](BarButton::Glyph g, BarButton::Place place, const QString &tip, int width) {
        auto *b = new BarButton(g, place, width);
        b->setCheckable(true);
        b->setToolTip(tip);
        l->addWidget(b);
        return b;
    };
    m_bold = toggle(BarButton::Bold, BarButton::First, tr("Bold"), seg);
    m_italic = toggle(BarButton::Italic, BarButton::Middle, tr("Italic"), seg + 1);
    m_underline = toggle(BarButton::Underline, BarButton::Middle, tr("Underline"), seg);
    m_strike = toggle(BarButton::Strike, BarButton::Last, tr("Strikethrough"), seg + 1);
    connect(m_bold, &QAbstractButton::clicked, this, [this](bool on) { QTextCharFormat f; f.setFontWeight(on ? QFont::Bold : QFont::Normal); Q_EMIT changeText(f); });
    connect(m_italic, &QAbstractButton::clicked, this, [this](bool on) { QTextCharFormat f; f.setFontItalic(on); Q_EMIT changeText(f); });
    connect(m_underline, &QAbstractButton::clicked, this, [this](bool on) { QTextCharFormat f; f.setFontUnderline(on); Q_EMIT changeText(f); });
    connect(m_strike, &QAbstractButton::clicked, this, [this](bool on) { QTextCharFormat f; f.setFontStrikeOut(on); Q_EMIT changeText(f); });
    l->addSpacing(gap);

    const auto swatch = [this](const QColor &c) {
        QPixmap pm(QSize(14, 14) * devicePixelRatioF());
        pm.setDevicePixelRatio(devicePixelRatioF());
        pm.fill(Qt::transparent);
        QPainter p(&pm);
        p.setRenderHint(QPainter::Antialiasing);
        p.setPen(Qt::NoPen);
        p.setBrush(c);
        p.drawEllipse(QRectF(1, 1, 12, 12));
        p.end();
        return QIcon(pm);
    };
    m_color = new BarButton(BarButton::Color, BarButton::Alone, int(t::textedit_controlHeight));
    m_color->setToolTip(tr("Text Color"));
    auto *colors = newMenu(this);
    colors->addAction(tr("Default"), this, [this] { Q_EMIT clearText(QTextFormat::ForegroundBrush); });
    for (const NamedColor &c : markupPalette())
        if (c.name != u"Black")   // black is the default: it follows Dark Mode
            colors->addAction(swatch(c.color), c.name, this, [this, c] { QTextCharFormat f; f.setForeground(c.color); Q_EMIT changeText(f); });
    m_color->setPopup(colors);
    l->addWidget(m_color);
    l->addSpacing(gap);
    m_highlight = new BarButton(BarButton::Highlight, BarButton::Alone, int(t::textedit_controlHeight));
    m_highlight->setToolTip(tr("Highlight Color"));
    auto *marks = newMenu(this);
    marks->addAction(tr("None"), this, [this] { Q_EMIT clearText(QTextFormat::BackgroundBrush); });
    for (const NamedColor &c : highlightPalette())
        marks->addAction(swatch(c.color), c.name, this, [this, c] { QTextCharFormat f; f.setBackground(c.color); Q_EMIT changeText(f); });
    m_highlight->setPopup(marks);
    l->addWidget(m_highlight);
    l->addSpacing(gap);

    m_family = new BarButton(BarButton::Label, BarButton::Alone, int(t::textedit_familyWidth));
    m_family->setToolTip(tr("Font"));
    auto *families = newMenu(this);
    connect(families, &QMenu::aboutToShow, families, [this, families] {   // hundreds: made when first asked for
        if (!families->isEmpty()) return;
        for (const QString &name : QFontDatabase::families())
            if (!QFontDatabase::isPrivateFamily(name))
                families->addAction(name, this, [this, name] { QTextCharFormat f; f.setFontFamilies({name}); Q_EMIT changeText(f); });
    });
    m_family->setPopup(families);
    l->addWidget(m_family);
    l->addSpacing(gap);
    m_size = new BarButton(BarButton::Label, BarButton::Alone, int(t::textedit_sizeWidth));
    m_size->setToolTip(tr("Font Size"));
    auto *sizes = newMenu(this);
    for (int s : {9, 10, 11, 12, 13, 14, 18, 24, 36, 48, 64, 72, 96}) sizes->addAction(QString::number(s), this, [this, s] { Q_EMIT changeSize(s); });
    m_size->setPopup(sizes);
    l->addWidget(m_size);
    l->addSpacing(gap);

    const Qt::Alignment aligns[4] = {Qt::AlignLeft, Qt::AlignHCenter, Qt::AlignRight, Qt::AlignJustify};
    const QString tips[4] = {tr("Align Left"), tr("Center"), tr("Align Right"), tr("Justify")};
    for (int i = 0; i < 4; ++i) {
        m_align[i] = toggle(BarButton::Glyph(BarButton::AlignLeft + i), i == 0 ? BarButton::First : i == 3 ? BarButton::Last : BarButton::Middle, tips[i], seg + 3);
        connect(m_align[i], &QAbstractButton::clicked, this, [this, a = aligns[i]] { Q_EMIT changeAlignment(a); });
    }
    l->addSpacing(gap);
    m_spacing = new BarButton(BarButton::Label, BarButton::Alone, int(t::textedit_spacingWidth));
    m_spacing->setToolTip(tr("Line Spacing"));
    auto *spacing = newMenu(this);
    for (qreal s : {1.0, 1.2, 1.5, 2.0}) spacing->addAction(QString::number(s, 'f', 1), this, [this, s] { Q_EMIT changeSpacing(s); });
    m_spacing->setPopup(spacing);
    l->addWidget(m_spacing);
    l->addStretch(1);
}

void FormatBar::show(const QTextCharFormat &c, const QTextBlockFormat &b, qreal points)
{
    m_bold->setChecked(c.fontWeight() >= QFont::DemiBold);
    m_italic->setChecked(c.fontItalic());
    m_underline->setChecked(c.fontUnderline());
    m_strike->setChecked(c.fontStrikeOut());
    m_color->setColor(c.foreground().style() == Qt::SolidPattern ? c.foreground().color() : QColor());
    m_highlight->setColor(c.background().style() == Qt::SolidPattern ? c.background().color() : QColor());
    m_family->setText(c.fontFamilies().toStringList().value(0, u"Helvetica"_s));
    m_size->setText(QString::number(points, 'g', 4));
    const Qt::Alignment a = b.alignment() & Qt::AlignHorizontal_Mask;
    const int on = a & Qt::AlignHCenter ? 1 : a & Qt::AlignRight ? 2 : a & Qt::AlignJustify ? 3 : 0;
    for (int i = 0; i < 4; ++i) m_align[i]->setChecked(i == on);
    m_spacing->setText(QString::number(b.lineHeightType() == QTextBlockFormat::ProportionalHeight ? b.lineHeight() / 100 : 1.0, 'f', 1));
    for (QWidget *w : {m_family, m_size, m_spacing}) w->update();
}

void FormatBar::paintEvent(QPaintEvent *)
{
    QPainter p(this);
    p.fillRect(rect(), TV(page));
    p.fillRect(QRectF(0, height() - 1, width(), 1 / devicePixelRatioF()), qc(theme().dark ? t::separator_dark : t::separator_light));
}

// ---------------------------------------------------------------- find bar
FindBar::FindBar(QWidget *parent) : QWidget(parent)
{
    auto *rows = new QVBoxLayout(this);
    rows->setContentsMargins(int(t::textedit_barInset), 6, int(t::textedit_barInset), 7);
    rows->setSpacing(6);
    const auto field = [this](const QString &hint, const QString &name) {
        auto *f = new QLineEdit;
        f->setObjectName(name);
        f->setPlaceholderText(hint);
        f->setFont(uiFont(t::textedit_barTextSize, QFont::Normal));
        f->setFixedHeight(int(t::textedit_controlHeight) + 2);
        f->setMinimumWidth(60);
        f->setMaximumWidth(int(t::textedit_findFieldWidth) * 2);
        f->installEventFilter(this);
        return f;
    };
    const auto button = [](const QString &text) {
        auto *b = new CapsuleButton(text, false);
        b->setFont(uiFont(t::textedit_barTextSize, QFont::Medium));
        b->setFixedHeight(int(t::textedit_controlHeight) + 2);
        const auto fit = [b] { b->setFixedWidth(QFontMetrics(b->font()).horizontalAdvance(b->text()) + 22); };
        fit();
        connect(ShelfKit::UiFont::instance(), &ShelfKit::UiFont::changed, b, fit, Qt::QueuedConnection);
        b->setFocusPolicy(Qt::NoFocus);
        return b;
    };
    auto *first = new QHBoxLayout;
    first->setSpacing(int(t::textedit_controlGap));
    m_find = field(tr("Find"), u"find"_s);
    auto *options = newMenu(this);
    m_case = options->addAction(tr("Ignore Case"));
    m_case->setCheckable(true);
    m_case->setChecked(true);
    m_words = options->addAction(tr("Full Words"));
    m_words->setCheckable(true);
    connect(m_case, &QAction::toggled, this, &FindBar::changed);
    connect(m_words, &QAction::toggled, this, &FindBar::changed);
    auto *glass = m_find->addAction(QIcon(symbolPixmap(u"magnifyingglass"_s, theme().secondaryLabel, 13, devicePixelRatioF())), QLineEdit::LeadingPosition);
    glass->setToolTip(tr("Options"));
    connect(glass, &QAction::triggered, this, [this, options] { options->popup(m_find->mapToGlobal(QPoint(0, m_find->height() + 2))); });
    connect(m_find, &QLineEdit::textEdited, this, &FindBar::changed);
    first->addWidget(m_find, 1);
    m_note = new QLabel;
    m_note->setFont(uiFont(t::textedit_barTextSize, QFont::Normal));
    first->addWidget(m_note);
    auto *pair = new QHBoxLayout;
    pair->setSpacing(0);
    auto *prev = new BarButton(BarButton::Previous, BarButton::First, int(t::textedit_segmentWidth) + 4);
    auto *next = new BarButton(BarButton::Next, BarButton::Last, int(t::textedit_segmentWidth) + 4);
    connect(prev, &QAbstractButton::clicked, this, &FindBar::previous);
    connect(next, &QAbstractButton::clicked, this, &FindBar::next);
    pair->addWidget(prev);
    pair->addWidget(next);
    first->addLayout(pair);
    auto *done = button(tr("Done"));
    done->setObjectName(u"findDone"_s);
    connect(done, &QAbstractButton::clicked, this, &FindBar::closed);
    first->addWidget(done);
    m_showReplace = new QCheckBox(tr("Replace"));
    m_showReplace->setFont(uiFont(t::textedit_barTextSize, QFont::Normal));
    m_showReplace->setFocusPolicy(Qt::NoFocus);
    first->addWidget(m_showReplace);
    rows->addLayout(first);

    m_second = new QWidget;
    auto *second = new QHBoxLayout(m_second);
    second->setContentsMargins(0, 0, 0, 0);
    second->setSpacing(int(t::textedit_controlGap));
    m_replace = field(tr("Replace"), u"replace"_s);
    second->addWidget(m_replace, 1);
    auto *one = button(tr("Replace"));
    one->setObjectName(u"replaceOne"_s);
    auto *all = button(tr("All"));
    all->setObjectName(u"replaceAll"_s);
    connect(one, &QAbstractButton::clicked, this, &FindBar::replaceOne);
    connect(all, &QAbstractButton::clicked, this, &FindBar::replaceAll);
    second->addWidget(one);
    second->addWidget(all);
    second->addStretch(0);
    m_second->hide();
    rows->addWidget(m_second);
    connect(m_showReplace, &QCheckBox::toggled, m_second, &QWidget::setVisible);
    applyTheme();
}

void FindBar::applyTheme()
{
    const Theme &th = theme();
    const QString css = u"QLineEdit { background: %1; border: 1px solid %2; border-radius: %3px; padding: 0 6px; color: %4; }"
                         "QLineEdit:focus { border: 2px solid %5; padding: 0 5px; }"_s
                            .arg(TV(field).name(QColor::HexArgb), TV(fieldStroke).name(QColor::HexArgb))
                            .arg(int(t::textedit_controlRadius))
                            .arg(th.label.name(QColor::HexArgb), th.accent.name(QColor::HexArgb));
    m_find->setStyleSheet(css);
    m_replace->setStyleSheet(css);
    QPalette p = palette();
    p.setColor(QPalette::WindowText, th.label);
    p.setColor(QPalette::Text, th.label);
    p.setColor(QPalette::Accent, th.accent);
    p.setColor(QPalette::Highlight, th.accent);
    m_showReplace->setPalette(p);
    p.setColor(QPalette::WindowText, th.secondaryLabel);
    m_note->setPalette(p);
    update();
}

void FindBar::open(bool replace, const QString &text)
{
    if (!text.isEmpty()) m_find->setText(text);
    if (replace) m_showReplace->setChecked(true);
    setFound(true);
    QWidget::show();
    m_find->setFocus();
    m_find->selectAll();
    Q_EMIT changed();
}

QString FindBar::text() const { return m_find->text(); }
QString FindBar::replacement() const { return m_replace->text(); }
void FindBar::setText(const QString &t) { m_find->setText(t); }
int FindBar::flags() const { return (m_case->isChecked() ? 0 : Editor::MatchCase) | (m_words->isChecked() ? Editor::WholeWords : 0); }

void FindBar::setFound(bool found, const QString &note)
{
    m_note->setText(!note.isEmpty() ? note : found || m_find->text().isEmpty() ? QString() : tr("Not found"));
}

bool FindBar::eventFilter(QObject *o, QEvent *e)
{
    if (e->type() == QEvent::KeyPress) {
        const auto *k = static_cast<QKeyEvent *>(e);
        if (k->key() == Qt::Key_Escape) { Q_EMIT closed(); return true; }
        if (k->key() == Qt::Key_Return || k->key() == Qt::Key_Enter) {
            if (o == m_replace) Q_EMIT replaceOne();
            else if (k->modifiers() & Qt::ShiftModifier) Q_EMIT previous();
            else Q_EMIT next();
            return true;
        }
    }
    return QWidget::eventFilter(o, e);
}

void FindBar::paintEvent(QPaintEvent *)
{
    QPainter p(this);
    p.fillRect(rect(), TV(page));
    p.fillRect(QRectF(0, height() - 1, width(), 1 / devicePixelRatioF()), qc(theme().dark ? t::separator_dark : t::separator_light));
}
