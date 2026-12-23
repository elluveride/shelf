#include "dialogs.h"

#include "chrome.h"
#include "format.h"
#include "sampler.h"
#include "theme.h"
#include "windowshadow.h"

#include <QGridLayout>
#include <QLabel>
#include <QPainter>
#include <QPushButton>
#include <QVBoxLayout>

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
        QColor fill = m_primary ? c.accent : flatten(c.segmentSelected, c.content);
        if (isDown())
            fill = fill.darker(115);
        p.setPen(Qt::NoPen);
        p.setBrush(fill);
        const QRectF r = QRectF(rect()).adjusted(0.5, 0.5, -0.5, -0.5);
        p.drawRoundedRect(r, r.height() / 2, r.height() / 2);
        p.setPen(m_primary ? c.onAccent : c.label);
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

// ---------------------------------------------------------------- InspectorWindow
InspectorWindow::InspectorWindow(Sampler *sampler, qint64 pid, QWidget *parent)
    : QWidget(parent, Qt::Window)
    , m_sampler(sampler)
    , m_pid(pid)
{
    setAttribute(Qt::WA_DeleteOnClose);
    setPalette(Theme::instance()->palette());
    setAutoFillBackground(true);
    setFont(Theme::instance()->font(m::textSize));

    auto *col = new QVBoxLayout(this);
    const int pad = qRound(m::panelInset * 1.5);
    col->setContentsMargins(pad, pad, pad, pad);
    m_heading = new QLabel(this);
    m_heading->setFont(Theme::instance()->font(m::titleSize, QFont::Bold));
    col->addWidget(m_heading);

    auto *grid = new QGridLayout;
    grid->setHorizontalSpacing(qRound(m::cellPadding));
    grid->setVerticalSpacing(qRound(m::panelRowHeight / 4));
    const std::pair<const char *, const char *> rows[] = {
        {"parent", "Parent Process:"}, {"group", "Process Group:"}, {"user", "User:"},         {"cpu", "% CPU:"},
        {"memory", "Memory:"},         {"threads", "Threads:"},     {"cpuTime", "CPU Time:"}, {"command", "Command:"},
    };
    int r = 0;
    for (const auto &[key, title] : rows) {
        auto *label = new QLabel(QString::fromLatin1(title), this);
        label->setAlignment(Qt::AlignRight | Qt::AlignTop);
        QPalette pal = label->palette();
        pal.setColor(QPalette::WindowText, flatten(Theme::instance()->colors().secondaryLabel, Theme::instance()->colors().content));
        label->setPalette(pal);
        auto *value = new QLabel(this);
        value->setTextInteractionFlags(Qt::TextSelectableByMouse);
        value->setWordWrap(true);
        grid->addWidget(label, r, 0);
        grid->addWidget(value, r, 1);
        m_values.insert(QString::fromLatin1(key), value);
        ++r;
    }
    grid->setColumnStretch(1, 1);
    col->addLayout(grid);
    col->addStretch(1);

    auto *buttons = new QHBoxLayout;
    auto *quit = new PillButton(QStringLiteral("Quit"), false, this);
    quit->setObjectName(QStringLiteral("inspectorQuit"));
    connect(quit, &QAbstractButton::clicked, this, [this] { Q_EMIT quitRequested(m_pid); });
    buttons->addWidget(quit);
    buttons->addStretch(1);
    col->addLayout(buttons);

    connect(m_sampler, &Sampler::updated, this, &InspectorWindow::refresh);
    refresh();
    resize(qRound(m::columnName * 1.9), qRound(m::panelHeight * 3.4));
}

QString InspectorWindow::field(const QString &key) const
{
    const QLabel *l = m_values.value(key);
    return l ? l->text() : QString();
}

void InspectorWindow::refresh()
{
    const auto row = m_sampler->process(m_pid);
    if (!row) {
        m_heading->setText(QStringLiteral("Process %1 has exited").arg(m_pid));
        if (auto *quit = findChild<QAbstractButton *>(QStringLiteral("inspectorQuit")))
            quit->setEnabled(false);
        return;
    }
    setWindowTitle(QStringLiteral("%1 (%2)").arg(row->name).arg(m_pid));
    m_heading->setText(QStringLiteral("%1 (%2)").arg(row->name).arg(m_pid));
    const auto parent = m_sampler->process(row->ppid);
    m_values[QStringLiteral("parent")]->setText(parent ? QStringLiteral("%1 (%2)").arg(parent->name).arg(row->ppid)
                                                       : QString::number(row->ppid));
    m_values[QStringLiteral("group")]->setText(QString::number(row->pgrp));
    m_values[QStringLiteral("user")]->setText(QStringLiteral("%1 (%2)").arg(row->user).arg(row->uid));
    m_values[QStringLiteral("cpu")]->setText(row->cpuPercent < 0 ? QStringLiteral("\u2013") : formatPercentColumn(row->cpuPercent));
    m_values[QStringLiteral("memory")]->setText(formatBytes(row->memoryBytes));
    m_values[QStringLiteral("threads")]->setText(QString::number(row->threads));
    m_values[QStringLiteral("cpuTime")]->setText(formatCpuTime(row->cpuSeconds));
    const QStringList argv = m_sampler->commandLine(m_pid);
    m_values[QStringLiteral("command")]->setText(argv.isEmpty() ? QStringLiteral("[%1] (kernel thread)").arg(row->name)
                                                                : argv.join(QLatin1Char(' ')));
}

// ---------------------------------------------------------------- GpuHistoryWindow
GpuHistoryWindow::GpuHistoryWindow(QWidget *parent)
    : QWidget(parent, Qt::Window)
{
    setWindowTitle(QStringLiteral("GPU History"));
    setAttribute(Qt::WA_DeleteOnClose);
    setPalette(Theme::instance()->palette());
    setAutoFillBackground(true);
    auto *col = new QVBoxLayout(this);
    auto *label = new QLabel(QStringLiteral("GPU history is unavailable.\nShelf has no GPU usage source on this system."), this);
    label->setFont(Theme::instance()->font(m::textSize));
    label->setAlignment(Qt::AlignCenter);
    QPalette pal = label->palette();
    pal.setColor(QPalette::WindowText, flatten(Theme::instance()->colors().secondaryLabel, Theme::instance()->colors().content));
    label->setPalette(pal);
    col->addWidget(label);
    resize(qRound(m::columnName * 1.6), qRound(m::panelHeight * 1.6));
}

} // namespace am
