#include "dialogs.h"

#include "chrome.h"
#include "format.h"
#include "openfiles.h"
#include "overlayscroll.h"
#include "sampler.h"
#include "theme.h"
#include "widgetmenu.h"

#include <QGridLayout>
#include <QKeyEvent>
#include <QLabel>
#include <QMenu>
#include <QPainter>
#include <QPlainTextEdit>
#include <QPushButton>
#include <QScrollBar>
#include <QShortcut>
#include <QStackedWidget>
#include <QVBoxLayout>

#include <algorithm>
#include <csignal>

namespace am {

// ---------------------------------------------------------------- QuitDialog
namespace {
// A pill button that is a real QPushButton (so Return/Escape and autoDefault work) but paints like PillButton.
class AlertButton : public QPushButton
{
public:
    AlertButton(const QString &text, bool primary, QWidget *parent)
        : QPushButton(text, parent), m_primary(primary)
    {
        setFont(Theme::instance()->font(m::segmentTextSize, primary ? QFont::DemiBold : QFont::Normal));
        setFixedHeight(qRound(m::segmentPillHeight));
        setCursor(Qt::ArrowCursor);
    }

protected:
    void paintEvent(QPaintEvent *) override
    {
        const Colors &c = Theme::instance()->colors();
        QPainter p(this);
        p.setRenderHint(QPainter::Antialiasing);
        const bool lit = m_primary && isActiveWindow();
        QColor fill = lit ? c.accent : flatten(c.segmentSelected, c.content);
        if (isDown())
            fill = fill.darker(115);
        p.setPen(Qt::NoPen);
        p.setBrush(fill);
        const QRectF r = QRectF(rect()).adjusted(0.5, 0.5, -0.5, -0.5);
        p.drawRoundedRect(r, r.height() / 2, r.height() / 2);
        p.setPen(lit ? c.onAccent : c.label);
        p.drawText(rect(), Qt::AlignCenter, text());
    }

private:
    bool m_primary;
};
} // namespace

AlertDialog::AlertDialog(const QString &titleText, const QString &infoText, const QList<Button> &buttons, QWidget *parent)
    : QDialog(parent)
{
    setWindowFlag(Qt::FramelessWindowHint);
    setAttribute(Qt::WA_TranslucentBackground);
    setModal(true);
    setPalette(Theme::instance()->palette());

    auto *col = new QVBoxLayout(this);
    const int pad = qRound(m::panelInset * 1.5);
    col->setContentsMargins(pad, pad, pad, pad);
    col->setSpacing(qRound(m::capsuleGap / 2));

    auto *title = new QLabel(titleText, this);
    title->setFont(Theme::instance()->font(m::titleSize, QFont::Bold));
    title->setWordWrap(true);
    title->setAlignment(Qt::AlignCenter);
    col->addWidget(title);

    auto *info = new QLabel(infoText, this);
    info->setFont(Theme::instance()->font(m::textSize));
    info->setWordWrap(true);
    info->setAlignment(Qt::AlignCenter);
    col->addWidget(info);
    col->addSpacing(qRound(m::capsuleGap / 4));

    // Golden Gate alerts stack their buttons full width, default on top
    bool haveDefault = false;
    for (const Button &s : buttons) {
        auto *b = new AlertButton(QString::fromLatin1(s.text), s.primary, this);
        b->setObjectName(QString::fromLatin1(s.name));
        const int id = s.id;
        const bool cancel = qstrcmp(s.name, "cancel") == 0;
        connect(b, &QPushButton::clicked, this, [this, id, cancel] {
            m_choice = id;
            cancel ? reject() : accept();
        });
        if (s.primary && !haveDefault) {
            b->setDefault(true);
            haveDefault = true;
        }
        m_buttons.insert(s.id, b);
        col->addWidget(b);
    }
    // a narrow alert, as on macOS; word-wrapped labels need their height for that width
    const int alertWidth = qRound(m::columnName + 2 * m::cellPadding);
    setFixedWidth(alertWidth);
    for (QLabel *l : {title, info})
        l->setMinimumHeight(l->heightForWidth(alertWidth - 2 * pad) + 2);
    adjustSize();
}

QPushButton *AlertDialog::button(int id) const
{
    return m_buttons.value(id);
}

QuitDialog::QuitDialog(const QString &processName, QWidget *parent)
    : AlertDialog(QStringLiteral("Are you sure you want to quit this process?"),
                  QStringLiteral("Do you really want to quit \u201C%1\u201D?").arg(processName),
                  {{Quit, "quit", "Quit", true}, {ForceQuit, "forceQuit", "Force Quit", false}, {Cancel, "cancel", "Cancel", false}},
                  parent)
{
    setWindowTitle(QStringLiteral("Quit Process"));
}

MessageAlert::MessageAlert(const QString &title, const QString &info, QWidget *parent)
    : AlertDialog(title, info, {{0, "ok", "OK", true}}, parent)
{
    setWindowTitle(QStringLiteral("Activity Monitor"));
}

void AlertDialog::paintEvent(QPaintEvent *)
{
    const Colors &c = Theme::instance()->colors();
    QPainter p(this);
    p.setRenderHint(QPainter::Antialiasing);
    const QRectF r = QRectF(rect()).adjusted(0.5, 0.5, -0.5, -0.5);
    p.setPen(QPen(c.windowOutline, 1));
    p.setBrush(c.content);
    p.drawRoundedRect(r, shelf::tokens::windowRadius, shelf::tokens::windowRadius);
    if (c.windowHighlight.alpha() > 0) {
        p.setPen(QPen(c.windowHighlight, 1));
        p.setBrush(Qt::NoBrush);
        p.drawRoundedRect(r.adjusted(1, 1, -1, -1), shelf::tokens::windowRadius - 1, shelf::tokens::windowRadius - 1);
    }
}

void AlertDialog::addAboveButtons(QWidget *w)
{
    auto *col = static_cast<QVBoxLayout *>(layout());
    col->insertWidget(col->count() - int(m_buttons.size()), w);
    adjustSize();
}

// ---------------------------------------------------------------- PopUpButton
PopUpButton::PopUpButton(const QStringList &entries, QWidget *parent)
    : QAbstractButton(parent)
    , m_entries(entries)
{
    setFocusPolicy(Qt::StrongFocus);
    setFont(Theme::instance()->font(m::segmentTextSize));
    setCurrentIndex(0);
    connect(this, &QAbstractButton::pressed, this, &PopUpButton::open);
}

void PopUpButton::setCurrentIndex(int i)
{
    m_current = i;
    setText(m_entries.value(i));
    update();
}

QSize PopUpButton::sizeHint() const
{
    int w = 0;
    for (const QString &e : m_entries)
        w = std::max(w, fontMetrics().horizontalAdvance(e));
    return QSize(w + 48, qRound(m::segmentPillHeight));
}

void PopUpButton::open()
{
    QMenu *menu = newMenu(this);
    menu->setAttribute(Qt::WA_DeleteOnClose);
    for (int i = 0; i < m_entries.size(); ++i) {
        QAction *a = menu->addAction(m_entries[i], this, [this, i] { setCurrentIndex(i); });
        a->setCheckable(true);
        a->setChecked(i == m_current);
    }
    connect(menu, &QMenu::aboutToHide, this, [this] { setDown(false); });
    menu->popup(mapToGlobal(QPoint(0, height() + 2)));
}

void PopUpButton::keyPressEvent(QKeyEvent *e)
{
    if (e->key() == Qt::Key_Down || e->key() == Qt::Key_Up)
        return setCurrentIndex(std::clamp(m_current + (e->key() == Qt::Key_Down ? 1 : -1), 0, int(m_entries.size()) - 1));
    if (e->key() == Qt::Key_Space)
        return open();
    QAbstractButton::keyPressEvent(e);
}

void PopUpButton::paintEvent(QPaintEvent *)
{
    const Colors &c = Theme::instance()->colors();
    QPainter p(this);
    p.setRenderHint(QPainter::Antialiasing);
    const QRectF r = QRectF(rect()).adjusted(1, 1, -1, -1);
    p.setPen(hasFocus() ? QPen(c.accent, 2) : QPen(Qt::NoPen));
    p.setBrush(flatten(c.segmentSelected, c.content));
    p.drawRoundedRect(r, r.height() / 2, r.height() / 2);
    p.setPen(c.label);
    p.drawText(r.adjusted(14, 0, -26, 0), Qt::AlignLeft | Qt::AlignVCenter, text());
    const QPointF at(r.right() - 15, r.center().y());
    p.setPen(QPen(c.label, 1.5, Qt::SolidLine, Qt::RoundCap, Qt::RoundJoin));
    p.drawPolyline(QPolygonF{at + QPointF(-3, -2.5), at + QPointF(0, -5.5), at + QPointF(3, -2.5)});
    p.drawPolyline(QPolygonF{at + QPointF(-3, 2.5), at + QPointF(0, 5.5), at + QPointF(3, 2.5)});
}

// ---------------------------------------------------------------- SignalDialog
namespace {
const QList<std::pair<int, QString>> &signalList()
{
    static const QList<std::pair<int, QString>> all{
        {SIGHUP, QStringLiteral("Hangup (SIGHUP)")}, {SIGINT, QStringLiteral("Interrupt (SIGINT)")}, {SIGQUIT, QStringLiteral("Quit (SIGQUIT)")},
        {SIGABRT, QStringLiteral("Abort (SIGABRT)")}, {SIGKILL, QStringLiteral("Kill (SIGKILL)")}, {SIGALRM, QStringLiteral("Alarm (SIGALRM)")},
        {SIGTERM, QStringLiteral("Terminate (SIGTERM)")}, {SIGSTOP, QStringLiteral("Stop (SIGSTOP)")}, {SIGCONT, QStringLiteral("Continue (SIGCONT)")},
        {SIGUSR1, QStringLiteral("User Defined 1 (SIGUSR1)")}, {SIGUSR2, QStringLiteral("User Defined 2 (SIGUSR2)")}};
    return all;
}
QStringList signalNames()
{
    QStringList names;
    for (const auto &[number, name] : signalList())
        names << name;
    return names;
}
} // namespace

SignalDialog::SignalDialog(const QString &processName, QWidget *parent)
    : AlertDialog(QStringLiteral("Send a signal to \u201C%1\u201D?").arg(processName),
                  QStringLiteral("Most signals end a process that isn\u2019t prepared for them, and what it hasn\u2019t saved is lost."),
                  {{1, "send", "Send", true}, {0, "cancel", "Cancel", false}}, parent)
    , m_signal(new PopUpButton(signalNames(), this))
{
    setWindowTitle(QStringLiteral("Send Signal to Process"));
    m_signal->setObjectName(QStringLiteral("signal"));
    m_signal->setAccessibleName(QStringLiteral("Signal"));
    addAboveButtons(m_signal);
}

std::optional<int> SignalDialog::chosenSignal() const
{
    return choice() == 1 ? std::optional(signalList()[m_signal->currentIndex()].first) : std::nullopt;
}

// ---------------------------------------------------------------- InspectorWindow
namespace {
struct Field { const char *key, *title; };
const QList<Field> kHeadLeft{{"parent", "Parent Process:"}, {"group", "Process Group:"}, {"cpu", "% CPU:"}}, kHeadRight{{"user", "User:"}, {"kind", "Kind:"}},
    kMemory{{"real", "Real Memory Size:"}, {"virtual", "Virtual Memory Size:"}, {"shared", "Shared Memory Size:"}, {"private", "Private Memory Size:"}, {"swapped", "Swapped:"}},
    kStatistics{{"threads", "Threads:"}, {"cpuTime", "CPU Time:"}, {"switches", "Context Switches:"}, {"faults", "Faults:"}, {"pageIns", "Page Ins:"}, {"command", "Command:"}};

// The rounded grey field under the inspector's tabs
class FieldBox : public QStackedWidget
{
public:
    using QStackedWidget::QStackedWidget;

protected:
    void paintEvent(QPaintEvent *) override
    {
        const Colors &c = Theme::instance()->colors();
        QPainter p(this);
        p.setRenderHint(QPainter::Antialiasing);
        p.setPen(QPen(c.panelStroke, 1));
        p.setBrush(c.alternateRow);
        p.drawRoundedRect(QRectF(rect()).adjusted(0.5, 0.5, -0.5, -0.5), 2 * m::panelRadius, 2 * m::panelRadius);
    }
};
} // namespace

InspectorWindow::InspectorWindow(Sampler *sampler, qint64 pid, QWidget *parent)
    : QWidget(parent, Qt::Window)
    , m_sampler(sampler)
    , m_pid(pid)
{
    setAttribute(Qt::WA_DeleteOnClose);
    setAutoFillBackground(true);
    const int pad = qRound(m::panelInset * 1.5);
    const auto grid = [this](const QList<Field> &fields, QWidget *on) {
        auto *g = new QGridLayout;
        g->setHorizontalSpacing(qRound(m::cellPadding / 2));
        g->setVerticalSpacing(qRound(m::panelRowHeight / 4));
        int r = 0;
        for (const auto &[key, title] : fields) {
            auto *label = new QLabel(QString::fromLatin1(title), on);
            label->setAlignment(Qt::AlignRight | Qt::AlignTop);
            m_titles << label;
            auto *value = new QLabel(on);
            value->setTextInteractionFlags(Qt::TextSelectableByMouse);
            value->setTextFormat(Qt::PlainText);
            value->setWordWrap(true);
            label->setBuddy(value);
            g->addWidget(label, r, 0);
            g->addWidget(value, r++, 1);
            m_values.insert(QString::fromLatin1(key), value);
        }
        g->setColumnStretch(1, 1);
        g->setRowStretch(r, 1);
        return g;
    };

    auto *col = new QVBoxLayout(this);
    col->setContentsMargins(pad, pad, pad, pad);
    col->setSpacing(pad * 2 / 3);
    auto *head = new QHBoxLayout;
    head->setSpacing(pad * 2);
    head->addLayout(grid(kHeadLeft, this), 1);
    head->addLayout(grid(kHeadRight, this), 1);
    col->addLayout(head);
    QLabel *up = m_values[QStringLiteral("parent")];   // a link, as on macOS
    up->setTextFormat(Qt::RichText);
    up->setTextInteractionFlags(Qt::LinksAccessibleByMouse | Qt::LinksAccessibleByKeyboard);
    connect(up, &QLabel::linkActivated, this, [this](const QString &to) { Q_EMIT inspectRequested(to.toLongLong()); });

    m_tabs = new SegmentedControl({QStringLiteral("Memory"), QStringLiteral("Statistics"), QStringLiteral("Open Files and Ports")}, this);
    m_tabs->setEven(true);
    m_tabs->setAccessibleName(QStringLiteral("Details"));
    m_tabs->setFixedSize(qRound(m::segmentWidth) + 80, qRound(m::segmentPillHeight) + 4);
    col->addWidget(m_tabs, 0, Qt::AlignHCenter);

    m_pages = new FieldBox(this);
    for (const QList<Field> &fields : {kMemory, kStatistics}) {
        auto *page = new QWidget(m_pages);
        QLayout *g = grid(fields, page);
        g->setContentsMargins(pad, pad, pad, pad);
        page->setLayout(g);
        m_pages->addWidget(page);
    }
    m_files = new QPlainTextEdit(m_pages);
    m_files->setReadOnly(true);
    m_files->setLineWrapMode(QPlainTextEdit::NoWrap);
    m_files->setFrameShape(QFrame::NoFrame);
    m_files->viewport()->setAutoFillBackground(false);
    m_files->setAccessibleName(QStringLiteral("Open Files and Ports"));
    shelfui::installScroll(m_files);
    auto *files = new QWidget(m_pages);
    auto *room = new QVBoxLayout(files);
    room->setContentsMargins(pad / 2, pad / 2, pad / 2, pad / 2);
    room->addWidget(m_files);
    m_pages->addWidget(files);
    col->addWidget(m_pages, 1);
    connect(m_tabs, &SegmentedControl::currentChanged, this, [this](int i) {
        m_pages->setCurrentIndex(i);
        refresh();
    });

    auto *buttons = new QHBoxLayout;
    auto *quit = new PillButton(QStringLiteral("Quit"), false, this);
    quit->setObjectName(QStringLiteral("inspectorQuit"));
    connect(quit, &QAbstractButton::clicked, this, [this] { Q_EMIT quitRequested(m_pid); });
    auto *sample = new PillButton(QStringLiteral("Sample"), false, this);
    sample->setObjectName(QStringLiteral("inspectorSample"));
    connect(sample, &QAbstractButton::clicked, this, [this] { Q_EMIT sampleRequested(m_pid); });
    buttons->addWidget(sample);
    buttons->addWidget(quit);
    buttons->addStretch(1);
    col->addLayout(buttons);

    for (const auto &keys : {QKeySequence(Qt::CTRL | Qt::Key_W), QKeySequence(Qt::META | Qt::Key_W)})
        connect(new QShortcut(keys, this), &QShortcut::activated, this, &QWidget::close);
    connect(m_sampler, &Sampler::updated, this, &InspectorWindow::refresh);
    connect(Theme::instance(), &Theme::changed, this, &InspectorWindow::applyTheme);
    applyTheme();
    refresh();
    resize(qRound(m::panelWidth), qRound(m::panelHeight * 4.2));
}

void InspectorWindow::applyTheme()
{
    const Colors &c = Theme::instance()->colors();
    setPalette(Theme::instance()->palette());
    setFont(Theme::instance()->font(m::textSize));
    QPalette quiet = palette();
    quiet.setColor(QPalette::WindowText, flatten(c.secondaryLabel, c.content));
    for (QLabel *l : std::as_const(m_titles))
        l->setPalette(quiet);
    QPalette link = palette();
    link.setColor(QPalette::Link, c.accent);
    m_values[QStringLiteral("parent")]->setPalette(link);
    QPalette clear = palette();
    clear.setColor(QPalette::Base, Qt::transparent);
    m_files->setPalette(clear);
}

QString InspectorWindow::field(const QString &key) const
{
    if (key == u"files")
        return m_files->toPlainText();
    const QLabel *l = m_values.value(key);
    return l ? l->text() : QString();
}

void InspectorWindow::refresh()
{
    const auto row = m_sampler->process(m_pid);
    if (!row || (m_startTicks && row->startTicks != m_startTicks)) {   // a new process with the old one's pid isn't this one
        setWindowTitle(QStringLiteral("Process %1 has exited").arg(m_pid));
        for (const auto &name : {QStringLiteral("inspectorSample"), QStringLiteral("inspectorQuit")})
            if (auto *b = findChild<QAbstractButton *>(name))
                b->setEnabled(false);
        return;
    }
    m_startTicks = row->startTicks;
    const auto set = [this](const char *key, const QString &text) {
        QLabel *l = m_values[QString::fromLatin1(key)];
        if (l->text() != text)
            l->setText(text);
    };
    const auto named = [](const ProcessRow &r) { return QStringLiteral("%1 (%2)").arg(r.name).arg(r.pid); };
    const QString none = QStringLiteral("\u2013");
    setWindowTitle(named(*row));
    const auto parent = m_sampler->process(row->ppid), group = m_sampler->process(row->pgrp);
    set("parent", parent ? QStringLiteral("<a href=\"%1\">%2</a>").arg(row->ppid).arg(named(*parent).toHtmlEscaped()) : QString::number(row->ppid));
    set("group", group ? named(*group) : QString::number(row->pgrp));
    set("user", QStringLiteral("%1 (%2)").arg(row->user).arg(row->uid));
    set("kind", row->kind.isEmpty() ? none : row->kind);
    set("cpu", row->cpuPercent < 0 ? none : formatPercentColumn(row->cpuPercent));
    set("real", formatBytes(row->memoryBytes));
    set("virtual", formatBytes(row->virtualBytes));
    set("shared", formatBytes(row->sharedBytes));
    set("private", formatBytes(row->privateBytes));
    set("swapped", formatBytes(row->swapBytes));
    set("threads", QString::number(row->threads));
    set("cpuTime", formatCpuTime(row->cpuSeconds));
    set("switches", formatCount(m_sampler->contextSwitches(m_pid)));
    set("faults", formatCount(row->minorFaults + row->majorFaults));
    set("pageIns", formatCount(row->majorFaults));
    const QStringList argv = m_sampler->commandLine(m_pid);
    set("command", argv.isEmpty() ? QStringLiteral("[%1] (kernel thread)").arg(row->name) : argv.join(QLatin1Char(' ')));
    if (m_pages->currentIndex() == 2) {
        const QStringList files = openFiles(m_pid);
        const QString text = files.isEmpty() ? QStringLiteral("Only the files of your own processes can be listed.") : files.join(QLatin1Char('\n'));
        if (text != m_files->toPlainText()) {
            const int at = m_files->verticalScrollBar()->value();
            m_files->setPlainText(text);
            m_files->verticalScrollBar()->setValue(at);
        }
    }
}

} // namespace am
