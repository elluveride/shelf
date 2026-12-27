#include "printsheet.h"
#include "overlayscroll.h"
#include "alert.h"
#include "framelessshadow.h"
#include "safesave.h"
#include "theme.h"

#include <QApplication>
#include <QCheckBox>
#include <QDir>
#include <QFileDialog>
#include <QFileInfo>
#include <QHBoxLayout>
#include <QIntValidator>
#include <QKeyEvent>
#include <QLabel>
#include <QLineEdit>
#include <QMenu>
#include <QMouseEvent>
#include <QPainter>
#include <QPainterPath>
#include <QPdfWriter>
#include <QPointer>
#include <QProcess>
#include <QScrollArea>
#include <QScrollBar>
#include <QStandardPaths>
#include <QTemporaryDir>
#include <QVBoxLayout>
#include <QWindow>

#include <algorithm>

using namespace Qt::StringLiterals;

namespace shelfui {

namespace {
QColor sheetColor() { return qc(theme().dark ? t::portalDialog_background_dark : t::portalDialog_background_light); }
void chevrons(QPainter &p, QPointF c, const QColor &ink)
{
    p.setPen(QPen(ink, 1.3, Qt::SolidLine, Qt::RoundCap, Qt::RoundJoin));
    p.drawPolyline(QPolygonF{c + QPointF(-2.5, -2.5), c + QPointF(0, -5), c + QPointF(2.5, -2.5)});
    p.drawPolyline(QPolygonF{c + QPointF(-2.5, 2.5), c + QPointF(0, 5), c + QPointF(2.5, 2.5)});
}
QString cssField()
{
    return u"QLineEdit { background: %1; border: 1px solid %2; border-radius: %3px; padding: 0 7px; color: %4; }"
            "QLineEdit:focus { border: 2px solid %5; padding: 0 6px; } QLineEdit:disabled { color: %6; }"_s
        .arg(theme().searchField.name(QColor::HexArgb), theme().searchStroke.name(QColor::HexArgb)).arg(int(t::controlRadius))
        .arg(theme().label.name(QColor::HexArgb), theme().accent.name(QColor::HexArgb), theme().tertiaryLabel.name(QColor::HexArgb));
}
QLabel *label(const QString &text, qreal size = t::printSheet_textSize, bool quiet = false)
{
    auto *l = new QLabel(text);
    l->setTextFormat(Qt::PlainText);
    l->setFont(uiFont(size, QFont::Normal));
    QPalette p = l->palette();
    p.setColor(QPalette::WindowText, quiet ? theme().secondaryLabel : theme().label);
    l->setPalette(p);
    return l;
}
} // namespace

// "Default Settings (^v)": the choice, a quieter note behind it, and the round pop-up mark
class PopupButton : public QAbstractButton
{
public:
    explicit PopupButton(const QString &name)
    {
        setAccessibleName(name);
        setFocusPolicy(Qt::TabFocus);
        setFixedHeight(int(t::printSheet_fieldHeight));
        m_menu = newMenu(this);
        connect(this, &QAbstractButton::clicked, this, [this] { m_menu->popup(mapToGlobal(QPoint(std::max(0, width() - m_menu->sizeHint().width()), height()))); });
    }
    QMenu *menu() const { return m_menu; }
    void show(const QString &text, const QString &note = {})
    {
        setText(text);
        m_note = note;
        updateGeometry();
        update();
    }
    QSize sizeHint() const override
    {
        const int gap = 8;
        return {QFontMetrics(uiFont(t::printSheet_textSize, QFont::Normal)).horizontalAdvance(text()) + int(t::printSheet_disc) + 2 * gap
                    + (m_note.isEmpty() ? 0 : gap + QFontMetrics(uiFont(t::printSheet_noteSize, QFont::Normal)).horizontalAdvance(m_note)),
                int(t::printSheet_fieldHeight)};
    }
protected:
    void paintEvent(QPaintEvent *) override
    {
        QPainter p(this);
        p.setRenderHint(QPainter::Antialiasing);
        const Theme &th = theme();
        const qreal d = t::printSheet_disc;
        const QRectF disc(width() - d, (height() - d) / 2, d, d);
        p.setPen(Qt::NoPen);
        p.setBrush(isDown() ? th.capsuleActive.darker(115) : th.capsuleActive);
        p.drawEllipse(disc);
        chevrons(p, disc.center(), isEnabled() ? th.label : th.tertiaryLabel);
        QRectF r(0, 0, disc.left() - 8, height());
        if (!m_note.isEmpty()) {
            p.setFont(uiFont(t::printSheet_noteSize, QFont::Normal));
            p.setPen(th.secondaryLabel);
            p.drawText(r, Qt::AlignRight | Qt::AlignVCenter, m_note);
            r.setRight(r.right() - p.fontMetrics().horizontalAdvance(m_note) - 8);
        }
        p.setFont(uiFont(t::printSheet_textSize, QFont::Normal));
        p.setPen(isEnabled() ? th.label : th.tertiaryLabel);
        p.drawText(r, Qt::AlignRight | Qt::AlignVCenter, p.fontMetrics().elidedText(text(), Qt::ElideMiddle, int(r.width())));
        if (hasFocus()) {
            p.setPen(QPen(th.accent, 2));
            p.setBrush(Qt::NoBrush);
            p.drawEllipse(disc.adjusted(1, 1, -1, -1));
        }
    }
private:
    QMenu *m_menu;
    QString m_note;
};

class Radio : public QAbstractButton
{
public:
    explicit Radio(const QString &text)
    {
        setText(text);
        setCheckable(true);
        setAutoExclusive(true);
        setFocusPolicy(Qt::TabFocus);
        setFont(uiFont(t::printSheet_textSize, QFont::Normal));
    }
    QSize sizeHint() const override { return {int(t::printSheet_radio) + 6 + fontMetrics().horizontalAdvance(text()) + 2, int(t::printSheet_lineHeight)}; }
protected:
    void paintEvent(QPaintEvent *) override
    {
        QPainter p(this);
        p.setRenderHint(QPainter::Antialiasing);
        const Theme &th = theme();
        const qreal d = t::printSheet_radio;
        const QRectF dot(0, (height() - d) / 2, d, d);
        p.setPen(Qt::NoPen);
        p.setBrush(isChecked() ? accentIn(this) : th.capsuleActive);
        p.drawEllipse(dot);
        if (isChecked()) {
            p.setBrush(Qt::white);
            p.drawEllipse(dot.center(), d * 0.17, d * 0.17);
        }
        if (hasFocus()) {
            p.setPen(QPen(th.accent.lighter(130), 2));
            p.setBrush(Qt::NoBrush);
            p.drawEllipse(dot.adjusted(-0.5, -0.5, 0.5, 0.5));
        }
        p.setPen(th.label);
        p.drawText(QRectF(d + 6, 0, width() - d - 6, height()), Qt::AlignVCenter, text());
    }
};

// up and down beside a number field
class Stepper : public QAbstractButton
{
public:
    Stepper(QLineEdit *field, int max) : m_field(field), m_max(max)
    {
        setFixedSize(int(t::printSheet_disc), int(t::printSheet_fieldHeight));
        setFocusPolicy(Qt::NoFocus);
        setAutoRepeat(true);
    }
protected:
    void mousePressEvent(QMouseEvent *e) override
    {
        m_step = e->position().y() < height() / 2.0 ? 1 : -1;
        QAbstractButton::mousePressEvent(e);
    }
    void mouseReleaseEvent(QMouseEvent *e) override
    {
        QAbstractButton::mouseReleaseEvent(e);
        m_step = 0;
    }
    void nextCheckState() override { m_field->setText(QString::number(std::clamp(m_field->text().toInt() + m_step, 1, m_max))); }
    void paintEvent(QPaintEvent *) override
    {
        QPainter p(this);
        p.setRenderHint(QPainter::Antialiasing);
        p.setPen(Qt::NoPen);
        p.setBrush(theme().capsuleActive);
        p.drawRoundedRect(rect(), t::controlRadius, t::controlRadius);
        p.setPen(QPen(theme().label, 1.5, Qt::SolidLine, Qt::RoundCap, Qt::RoundJoin));
        const qreal x = width() / 2.0, a = height() * 0.3, b = height() * 0.7;
        p.drawPolyline(QPolygonF{{x - 4, a + 2}, {x, a - 2}, {x + 4, a + 2}});
        p.drawPolyline(QPolygonF{{x - 4, b - 2}, {x, b + 2}, {x + 4, b - 2}});
    }
private:
    QLineEdit *m_field;
    int m_max, m_step = 0;
};

// a grey rounded group of rows with hairlines between them
class Card : public QWidget
{
public:
    Card()
    {
        m_rows = new QVBoxLayout(this);
        m_rows->setContentsMargins(int(t::printSheet_cardInset), 0, int(t::printSheet_cardInset), 0);
        m_rows->setSpacing(0);
    }
    QHBoxLayout *row(const QString &name, bool divider = true)
    {
        auto *w = new QWidget;
        w->setFixedHeight(int(t::printSheet_rowHeight));
        auto *l = new QHBoxLayout(w);
        l->setContentsMargins(0, 0, 0, 0);
        l->setSpacing(8);
        l->addWidget(label(name));
        l->addStretch(1);
        add(w, divider);
        return l;
    }
    void add(QWidget *w, bool divider = true)
    {
        m_rows->addWidget(w);
        if (divider && m_rows->count() > 1) m_lines.append(w);
    }
protected:
    void paintEvent(QPaintEvent *) override
    {
        QPainter p(this);
        p.setRenderHint(QPainter::Antialiasing);
        p.setPen(QPen(theme().separator, 1));
        QColor fill = theme().label;
        fill.setAlphaF(0.03f);
        p.setBrush(fill);
        p.drawRoundedRect(QRectF(rect()).adjusted(0.5, 0.5, -0.5, -0.5), t::printSheet_cardRadius, t::printSheet_cardRadius);
        for (QWidget *w : std::as_const(m_lines)) p.fillRect(QRectF(t::printSheet_cardInset, w->y(), width() - 2 * t::printSheet_cardInset, 1), theme().separator);
    }
private:
    QVBoxLayout *m_rows;
    QList<QWidget *> m_lines;
};

// the pages, drawn when they come into sight; a few pictures are kept
class PagesView : public QWidget
{
public:
    PagesView(const PrintSource *source) : m_source(source) {}
    void set(const QSizeF &page, int pages)
    {
        m_page = page;
        m_pages = pages;
        m_cache.clear();
        const qreal w = t::printSheet_paneWidth - 2 * t::printSheet_inset;
        m_scale = w / std::max(1.0, m_page.width());
        m_height = m_page.height() * m_scale;
        setFixedSize(int(t::printSheet_paneWidth), int(2 * 10 + pages * (m_height + t::printSheet_pageGap)));
        update();
    }
    void setRange(int from, int to) { m_from = from; m_to = to; update(); }
protected:
    void paintEvent(QPaintEvent *e) override
    {
        QPainter p(this);
        p.setRenderHint(QPainter::Antialiasing);
        const qreal step = m_height + t::printSheet_pageGap;
        const int first = std::max(0, int((e->rect().top() - 10) / step)), last = std::min(m_pages - 1, int((e->rect().bottom() - 10) / step));
        for (int i = first; i <= last; ++i) {
            const QRectF r(t::printSheet_inset, 10 + i * step, width() - 2 * t::printSheet_inset, m_height);
            const bool in = i + 1 >= m_from && i + 1 <= m_to;
            p.setOpacity(in ? 1 : 0.35);
            p.fillRect(r.adjusted(-1, -1, 1, 1), theme().separator);
            p.drawPixmap(r.topLeft(), picture(i, r.size()));
            const QString text = PrintSheet::tr("Page %1 of %2").arg(i + 1).arg(m_pages);
            p.setFont(uiFont(t::printSheet_textSize, QFont::Normal));
            const qreal w = p.fontMetrics().horizontalAdvance(text) + 40, h = t::printSheet_pillHeight;
            const QRectF pill(r.center().x() - w / 2, r.bottom() - h - 14, w, h);
            p.setPen(Qt::NoPen);
            p.setBrush(QColor(236, 236, 236, 235));   // on white paper in both modes
            p.drawRoundedRect(pill, h / 2, h / 2);
            p.setPen(QColor(0, 0, 0, 216));
            p.drawText(pill, Qt::AlignCenter, text);
        }
        p.setOpacity(1);
    }
private:
    QPixmap picture(int i, const QSizeF &size)
    {
        if (const auto it = m_cache.constFind(i); it != m_cache.constEnd()) return *it;
        if (m_cache.size() > 12) m_cache.clear();
        const qreal dpr = devicePixelRatioF();
        QPixmap pm((size * dpr).toSize());
        pm.setDevicePixelRatio(dpr);
        pm.fill(Qt::white);
        QPainter p(&pm);
        p.setRenderHints(QPainter::Antialiasing | QPainter::TextAntialiasing | QPainter::SmoothPixmapTransform);
        p.scale(m_scale, m_scale);
        m_source->draw(p, i);
        p.end();
        m_cache.insert(i, pm);
        return pm;
    }
    const PrintSource *m_source;
    QSizeF m_page{612, 792};
    int m_pages = 0, m_from = 1, m_to = 1 << 30;
    qreal m_scale = 1, m_height = 1;
    QHash<int, QPixmap> m_cache;
};

PrintLayout PrintSheet::defaultLayout()
{
    for (const Paper &p : Printers::commonPapers())
        if (p.key == Printers::localPaper()) return {p.points, false};
    return {{612, 792}, false};
}

PrintSheet::PrintSheet(PrintSource source, QWidget *parent)
    : QDialog(parent), m_source(std::move(source)), m_printers(new Printers(this))
{
    setObjectName(u"printSheet"_s);
    setWindowTitle(tr("Print"));
    setWindowFlag(Qt::FramelessWindowHint);
    setAttribute(Qt::WA_TranslucentBackground);
    setFixedSize(int(t::printSheet_width), int(t::printSheet_height));
    m_paper = Printers::localPaper();
    m_options.papers = Printers::commonPapers();

    auto *halves = new QHBoxLayout(this);
    halves->setContentsMargins(0, 0, 0, 0);
    halves->setSpacing(0);
    const auto scroller = [](QWidget *w) {
        auto *s = new QScrollArea;
        s->setFrameShape(QFrame::NoFrame);
        s->setWidget(w);
        s->setHorizontalScrollBarPolicy(Qt::ScrollBarAlwaysOff);
        s->setStyleSheet(u"QScrollArea { background: transparent; }"_s);
        installScroll(s, [] { return theme().dark; });
        s->viewport()->setAutoFillBackground(false);
        w->setAutoFillBackground(false);
        return s;
    };
    m_view = new PagesView(&m_source);
    m_view->setObjectName(u"printPages"_s);
    QScrollArea *pages = scroller(m_view);
    pages->setFixedWidth(int(t::printSheet_paneWidth));
    halves->addWidget(pages);

    auto *right = new QVBoxLayout;
    right->setContentsMargins(0, 0, 0, 0);
    right->setSpacing(0);
    halves->addLayout(right, 1);
    auto *form = new QWidget;
    auto *cards = new QVBoxLayout(form);
    cards->setContentsMargins(int(t::printSheet_inset), int(t::printSheet_inset), int(t::printSheet_inset), int(t::printSheet_inset));
    cards->setSpacing(int(t::printSheet_cardGap));
    QScrollArea *formArea = scroller(form);
    formArea->setWidgetResizable(true);
    right->addWidget(formArea, 1);

    auto *first = new Card;
    m_printerButton = new PopupButton(tr("Printer"));
    m_printerButton->setObjectName(u"printPrinter"_s);
    m_printerButton->show(tr("Looking for Printers\u2026"));
    first->row(tr("Printer"))->addWidget(m_printerButton);
    cards->addWidget(first);

    auto *second = new Card;
    const auto number = [this](const QString &name, int max) {
        auto *f = new QLineEdit(u"1"_s);
        f->setObjectName(name);
        f->setValidator(new QIntValidator(1, max, f));
        f->setAlignment(Qt::AlignRight);
        f->setFont(uiFont(t::printSheet_textSize, QFont::Normal));
        f->setFixedSize(int(t::printSheet_fieldWidth), int(t::printSheet_fieldHeight));
        f->setStyleSheet(cssField());
        return f;
    };
    QHBoxLayout *copies = second->row(tr("Copies"));
    m_copies = number(u"printCopies"_s, 999);
    m_copies->setAccessibleName(tr("Copies"));
    copies->addWidget(m_copies);
    copies->addWidget(new Stepper(m_copies, 999));

    auto *range = new QWidget;
    auto *lines = new QVBoxLayout(range);
    lines->setContentsMargins(0, 8, 0, 8);
    lines->setSpacing(0);
    lines->addWidget(label(tr("Pages")));
    m_all = new Radio(tr("All Pages"));
    m_all->setObjectName(u"printAll"_s);
    m_some = new Radio(tr("Range from"));
    m_some->setObjectName(u"printRange"_s);
    m_all->setChecked(true);
    lines->addWidget(m_all, 0, Qt::AlignLeft);
    auto *some = new QHBoxLayout;
    some->setSpacing(8);
    some->addWidget(m_some);
    m_from = number(u"printFrom"_s, 99999);
    m_from->setAccessibleName(tr("First page"));
    m_to = number(u"printTo"_s, 99999);
    m_to->setAccessibleName(tr("Last page"));
    some->addWidget(m_from);
    some->addWidget(label(tr("to")));
    some->addWidget(m_to);
    some->addStretch(1);
    lines->addLayout(some);
    second->add(range);

    m_duplexButton = new PopupButton(tr("Double-sided"));
    m_duplexButton->setObjectName(u"printDuplex"_s);
    m_duplexButton->show(tr("Off"));
    m_duplexButton->setEnabled(false);
    const QStringList sides{tr("Off"), tr("On"), tr("On (Short Edge)")};
    for (int i = 0; i < sides.size(); ++i)
        m_duplexButton->menu()->addAction(sides.at(i), this, [this, i, sides] { m_duplex = i; m_duplexButton->show(sides.at(i)); });
    second->row(tr("Double-sided"))->addWidget(m_duplexButton);
    m_paperButton = new PopupButton(tr("Paper Size"));
    m_paperButton->setObjectName(u"printPaper"_s);
    second->row(tr("Paper Size"))->addWidget(m_paperButton);
    auto *turn = new QWidget;   // its own parent: the radios exclude each other
    auto *turns = new QHBoxLayout(turn);
    turns->setContentsMargins(0, 0, 0, 0);
    turns->setSpacing(12);
    m_upright = new Radio(tr("Portrait"));
    m_upright->setObjectName(u"printPortrait"_s);
    m_wide = new Radio(tr("Landscape"));
    m_wide->setObjectName(u"printLandscape"_s);
    m_upright->setChecked(true);
    turns->addWidget(m_upright);
    turns->addWidget(m_wide);
    second->row(tr("Orientation"))->addWidget(turn);
    cards->addWidget(second);

    if (!m_source.app.isEmpty()) {
        auto *third = new Card;
        QHBoxLayout *row = third->row(m_source.app);
        m_header = new QCheckBox(tr("Print header and footer"));
        m_header->setObjectName(u"printHeader"_s);
        m_header->setFont(uiFont(t::printSheet_textSize, QFont::Normal));
        QPalette p = m_header->palette();
        p.setColor(QPalette::WindowText, theme().label);
        p.setColor(QPalette::Accent, theme().accent);
        p.setColor(QPalette::Highlight, theme().accent);
        m_header->setPalette(p);
        row->addWidget(m_header);
        connect(m_header, &QCheckBox::toggled, this, &PrintSheet::relayout);
        cards->addWidget(third);
    }
    cards->addStretch(1);

    auto *foot = new QWidget;
    foot->setFixedHeight(int(t::printSheet_footerHeight));
    auto *buttons = new QHBoxLayout(foot);
    buttons->setContentsMargins(int(t::printSheet_inset), 0, int(t::printSheet_inset), 0);
    buttons->setSpacing(12);
    const auto button = [](const QString &text, bool primary, const QString &name) {
        auto *b = new CapsuleButton(text, primary);
        b->setObjectName(name);
        b->setFixedHeight(int(t::printSheet_buttonHeight) + 2);
        b->setMinimumWidth(int(t::printSheet_buttonWidth));
        return b;
    };
    m_pdf = button(tr("PDF") + u" \u2304"_s, false, u"printPdf"_s);
    auto *menu = newMenu(this);
    menu->addAction(tr("Open in Preview"), this, &PrintSheet::openInPreview);
    menu->addSeparator();
    menu->addAction(tr("Save as PDF\u2026"), this, &PrintSheet::savePdf);
    connect(m_pdf, &QAbstractButton::clicked, this, [this, menu] { menu->popup(m_pdf->mapToGlobal(QPoint(0, -menu->sizeHint().height()))); });
    buttons->addWidget(m_pdf);
    buttons->addStretch(1);
    auto *cancel = button(tr("Cancel"), false, u"printCancel"_s);
    connect(cancel, &QAbstractButton::clicked, this, &QDialog::reject);
    buttons->addWidget(cancel);
    m_print = button(tr("Print"), true, u"printPrint"_s);
    m_print->setEnabled(false);
    connect(m_print, &QAbstractButton::clicked, this, &PrintSheet::print);
    buttons->addWidget(m_print);
    right->addWidget(foot);

    const auto turned = [this](bool on) { if (on) { m_landscape = m_wide->isChecked(); relayout(); } };
    connect(m_upright, &QAbstractButton::toggled, this, turned);
    connect(m_wide, &QAbstractButton::toggled, this, turned);
    connect(m_all, &QAbstractButton::toggled, this, &PrintSheet::updateRange);
    connect(m_some, &QAbstractButton::toggled, this, &PrintSheet::updateRange);
    for (QLineEdit *f : {m_from, m_to})
        connect(f, &QLineEdit::textEdited, this, [this] { m_some->setChecked(true); updateRange(); });
    connect(m_copies, &QLineEdit::textChanged, this, &PrintSheet::updateRange);

    takeOptions(m_options);
    relayout();
    m_to->setText(QString::number(m_pages));
    m_copies->setFocus();
    m_copies->selectAll();
    m_printers->list([this](const QStringList &names, const QString &standard) {
        QMenu *m = m_printerButton->menu();
        m->clear();
        for (const QString &n : names) m->addAction(Printers::displayName(n).replace(u'&', u"&&"_s), this, [this, n] { takePrinter(n); });
        if (!names.isEmpty()) m->addSeparator();
        m->addAction(tr("Printers & Scanners Settings\u2026").replace(u'&', u"&&"_s), this, [] { QProcess::startDetached(u"shelf-settings"_s, {u"--pane"_s, u"printers"_s}); });
        if (names.isEmpty()) {
            m_printerButton->show(tr("No Printers"));
            m_loaded = true;
            updateRange();
        } else {
            takePrinter(standard);
        }
    });
}

PrintSheet *PrintSheet::open(const PrintSource &source, QWidget *parent)
{
    auto *s = new PrintSheet(source, parent);
    s->setAttribute(Qt::WA_DeleteOnClose);
    s->QDialog::open();
    return s;
}

PrintLayout PrintSheet::layoutNow() const
{
    QSizeF page(612, 792);
    for (const Paper &p : m_options.papers) if (p.key == m_paper) page = p.points;
    return {m_landscape ? page.transposed() : page, m_header && m_header->isChecked()};
}

void PrintSheet::relayout()
{
    QApplication::setOverrideCursor(Qt::WaitCursor);
    const int before = m_pages;
    const PrintLayout l = layoutNow();
    m_pages = std::max(1, m_source.layOut(l));
    m_view->set(l.page, m_pages);
    QApplication::restoreOverrideCursor();
    if (m_to->text().toInt() == before || m_to->text().toInt() > m_pages) m_to->setText(QString::number(m_pages));
    updateRange();
}

void PrintSheet::takePrinter(const QString &name)
{
    m_printer = name;
    m_loaded = false;
    m_printerButton->show(Printers::displayName(name));
    updateRange();
    m_printers->options(name, [this, name](const PrinterOptions &o) {
        if (name != m_printer) return;   // another one was chosen meanwhile
        m_loaded = true;
        takeOptions(o);
        relayout();
    });
}

void PrintSheet::takeOptions(const PrinterOptions &o)
{
    const bool first = m_options.defaultPaper.isEmpty();
    m_options = o;
    QMenu *m = m_paperButton->menu();
    m->clear();
    bool has = false;
    const auto choose = [this](const Paper &p) { m_paper = p.key; m_paperButton->show(p.name, p.note()); };
    for (const Paper &p : m_options.papers) {
        m->addAction(p.name + u"  \u2014  "_s + p.note(), this, [this, choose, p] { choose(p); relayout(); });
        has |= p.key == m_paper;
    }
    if ((!has || first) && !m_options.defaultPaper.isEmpty()) m_paper = m_options.defaultPaper;
    for (const Paper &p : m_options.papers) if (p.key == m_paper) choose(p);
    m_duplexButton->setEnabled(o.duplex);
    if (!o.duplex) { m_duplex = 0; m_duplexButton->show(tr("Off")); }
}

bool PrintSheet::range(int *from, int *to) const
{
    *from = *to = 0;
    if (m_all->isChecked()) return true;
    *from = m_from->text().toInt();
    *to = m_to->text().toInt();
    return *from >= 1 && *to >= *from && *to <= m_pages;
}

void PrintSheet::updateRange()
{
    int from, to;
    const bool ok = range(&from, &to);
    m_view->setRange(from ? from : 1, to ? to : m_pages);
    m_print->setEnabled(ok && !m_busy && m_loaded && !m_printer.isEmpty() && m_copies->hasAcceptableInput());
    m_pdf->setEnabled(ok && !m_busy);
}

bool PrintSheet::writePdf(const PrintSource &source, const PrintLayout &layout, const QString &path, int from, int to, QString *error)
{
    if (source.original) {
        if (from == 0) return source.original(path, error);
        const QString whole = path + u".whole"_s;
        if (!source.original(whole, error)) return false;
        QProcess q;
        q.start(u"qpdf"_s, {whole, u"--pages"_s, u"."_s, u"%1-%2"_s.arg(from).arg(to), u"--"_s, path});
        const bool ok = q.waitForFinished(60000) && q.exitStatus() == QProcess::NormalExit && (q.exitCode() == 0 || q.exitCode() == 3);
        QFile::remove(whole);
        if (!ok) *error = q.error() == QProcess::FailedToStart ? tr("Printing some of a PDF\u2019s pages needs the package \u201cqpdf\u201d.") : QString::fromLocal8Bit(q.readAllStandardError()).trimmed();
        return ok;
    }
    QFile file(path);
    if (!file.open(QIODevice::WriteOnly | QIODevice::Truncate)) { *error = file.errorString(); return false; }
    const int pages = std::max(1, source.layOut(layout));
    {
        QPdfWriter pdf(&file);
        pdf.setCreator(u"Shelf"_s);
        pdf.setTitle(source.title);
        pdf.setResolution(300);
        pdf.setPageLayout(QPageLayout(QPageSize(layout.page, QPageSize::Point, {}, QPageSize::ExactMatch), QPageLayout::Portrait, {}));
        QPainter p;
        if (!p.begin(&pdf)) { *error = tr("The pages couldn\u2019t be drawn."); return false; }
        const int a = from ? from : 1, z = to ? std::min(to, pages) : pages;
        for (int i = a; i <= z; ++i) {
            if (i > a) pdf.newPage();
            p.save();
            p.scale(300 / 72.0, 300 / 72.0);
            source.draw(p, i - 1);
            p.restore();
        }
        p.end();
    }
    // QPdfWriter says nothing about a full disk
    if (!file.flush() || file.error() != QFileDevice::NoError || file.size() < 100) {
        *error = file.error() != QFileDevice::NoError ? file.errorString() : tr("The disk is full.");
        return false;
    }
    file.close();
    QFile back(path);
    if (!back.open(QIODevice::ReadOnly) || !back.seek(std::max<qint64>(0, back.size() - 64)) || !back.readAll().contains("%%EOF")) {
        *error = tr("The PDF is incomplete.");
        return false;
    }
    return true;
}

bool PrintSheet::savePdfTo(const PrintSource &source, const PrintLayout &layout, const QString &path, int from, int to, QString *error)
{
    const SafeSave::Stamp there = SafeSave::stamp(path);   // what the save panel asked about
    QTemporaryDir dir;
    const QString made = dir.filePath(u"out.pdf"_s);
    if (!dir.isValid()) { *error = dir.errorString(); return false; }
    if (!writePdf(source, layout, made, from, to, error)) return false;
    QFile f(made);
    if (!f.open(QIODevice::ReadOnly)) { *error = f.errorString(); return false; }
    const QByteArray bytes = f.readAll();
    const QString backup = QStandardPaths::writableLocation(QStandardPaths::GenericStateLocation) + u"/shelf/backup"_s;
    QDir().mkpath(backup);
    const SafeSave::Outcome o = SafeSave::write(path, bytes, there, backup);
    if (!o) *error = o.result == SafeSave::Result::Conflict ? tr("\u201c%1\u201d was just changed by another application.").arg(QFileInfo(path).fileName()) : o.reason;
    return bool(o);
}

void PrintSheet::setBusy(bool busy)
{
    m_busy = busy;
    m_print->setText(busy ? tr("Printing\u2026") : tr("Print"));
    updateRange();
}

void PrintSheet::fail(const QString &title, const QString &reason) { Alert::show(this, title, reason); }

void PrintSheet::print()
{
    int from, to;
    if (m_busy || m_printer.isEmpty() || !range(&from, &to)) return;
    auto dir = std::make_shared<QTemporaryDir>();   // readable by the user only
    const QString file = dir->filePath(u"print.pdf"_s);
    QString error = dir->errorString();
    const PrintLayout layout = layoutNow();
    QApplication::setOverrideCursor(Qt::WaitCursor);
    const bool ok = dir->isValid() && writePdf(m_source, layout, file, m_source.original ? 0 : from, m_source.original ? 0 : to, &error);
    QApplication::restoreOverrideCursor();
    if (!ok) { fail(tr("The document couldn\u2019t be printed."), error); return; }
    PrintJob job{m_printer, file, m_source.title, m_paper, std::max(1, m_copies->text().toInt())};
    job.duplex = m_duplex > 0;
    job.shortEdge = m_duplex == 2;
    job.fit = bool(m_source.original);
    if (m_source.original) { job.from = from; job.to = to; }
    setBusy(true);
    m_printers->print(job, [this, dir](bool sent, const QString &why) {
        setBusy(false);
        if (!sent) { fail(tr("The document couldn\u2019t be printed."), why); return; }
        Q_EMIT printed();
        accept();
    });
}

void PrintSheet::savePdf()
{
    int from, to;
    if (!range(&from, &to)) return;
    const QString base = QFileInfo(m_source.title).completeBaseName();
    const QPointer<PrintSheet> self(this);
    const QString path = QFileDialog::getSaveFileName(this, tr("Save as PDF"), (m_source.folder.isEmpty() ? QDir::homePath() : m_source.folder) + u'/' + (base.isEmpty() ? tr("Untitled") : base) + u".pdf"_s, tr("PDF (*.pdf)"));
    if (!self || path.isEmpty()) return;
    QString error;
    const bool ok = savePdfTo(m_source, layoutNow(), path, from, to, &error);
    if (!ok) { fail(tr("The PDF couldn\u2019t be saved."), error); return; }
    accept();
}

void PrintSheet::openInPreview()
{
    int from, to;
    if (!range(&from, &to)) return;
    const QString dir = QStandardPaths::writableLocation(QStandardPaths::GenericCacheLocation) + u"/shelf/print"_s;
    QDir().mkpath(dir);
    QFile::setPermissions(dir, QFile::ReadOwner | QFile::WriteOwner | QFile::ExeOwner);
    for (const QFileInfo &old : QDir(dir).entryInfoList({u"*.pdf"_s}, QDir::Files))
        if (old.lastModified().daysTo(QDateTime::currentDateTime()) > 1) QFile::remove(old.filePath());
    QString base = QFileInfo(m_source.title).completeBaseName();
    if (base.isEmpty()) base = tr("Untitled");
    QString path = dir + u'/' + base + u".pdf"_s;
    for (int i = 2; QFileInfo::exists(path); ++i) path = dir + u"/%1 %2.pdf"_s.arg(base).arg(i);
    QString error;
    if (!writePdf(m_source, layoutNow(), path, from, to, &error)) { fail(tr("The PDF couldn\u2019t be made."), error); return; }
    if (!QProcess::startDetached(u"shelf-preview"_s, {path})) { fail(tr("Preview couldn\u2019t be opened."), {}); return; }
    accept();
}

void PrintSheet::paintEvent(QPaintEvent *)
{
    QPainter p(this);
    p.setRenderHint(QPainter::Antialiasing);
    QPainterPath shape;
    shape.addRoundedRect(rect(), t::windowRadius, t::windowRadius);
    p.fillPath(shape, sheetColor());
    p.setClipPath(shape);
    p.fillRect(QRectF(0, 0, t::printSheet_paneWidth, height()), theme().sidebar);
    p.fillRect(QRectF(t::printSheet_paneWidth + t::printSheet_inset, height() - t::printSheet_footerHeight, width(), 1), theme().separator);
}

void PrintSheet::showEvent(QShowEvent *e)
{
    QDialog::showEvent(e);
    if (windowHandle() && !windowHandle()->property("shelfShadow").toBool()) {
        windowHandle()->setProperty("shelfShadow", true);
        attachWindowShadow(windowHandle());
    }
}

void PrintSheet::mousePressEvent(QMouseEvent *e)
{
    if (e->button() == Qt::LeftButton && windowHandle()) windowHandle()->startSystemMove();
}

void PrintSheet::keyPressEvent(QKeyEvent *e)
{
    if (e->key() == Qt::Key_Return || e->key() == Qt::Key_Enter) { if (m_print->isEnabled()) print(); return; }
    if (e->key() == Qt::Key_Escape && m_busy) return;
    QDialog::keyPressEvent(e);
}

} // namespace shelfui
