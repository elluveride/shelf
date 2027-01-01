#include "cpuwindows.h"

#include "format.h"
#include "sampler.h"
#include "theme.h"

#include <QFile>
#include <QGridLayout>
#include <QLabel>
#include <QPainter>
#include <QShortcut>
#include <QVBoxLayout>

#include <algorithm>

using namespace Qt::StringLiterals;

namespace am {

// ---------------------------------------------------------------- HistoryPanel
HistoryPanel::HistoryPanel(const QString &title, QSize least, QWidget *parent)
    : QWidget(parent)
{
    setMinimumSize(least);
    setSizePolicy(QSizePolicy::Expanding, QSizePolicy::Expanding);
    setTitle(title);
}

void HistoryPanel::setTitle(const QString &title)
{
    m_title = title;
    setAccessibleName(title);
    update();
}

void HistoryPanel::paintEvent(QPaintEvent *)
{
    const Colors &c = Theme::instance()->colors();
    QPainter p(this);
    p.fillRect(rect(), c.coreBack);
    const int step = qRound(m::coreGraphStep), dot = step - 1;
    const int left = 3, bottom = height() - 2, columns = (width() - 2 * left) / step, rows = (height() - 4) / step;
    size_t samples = 0;
    for (const GraphSeries &g : m_series)
        samples = std::max(samples, g.history->values().size());
    for (int back = 0; back < columns && size_t(back) < samples; ++back) {
        const int x = width() - left - (back + 1) * step + 1;
        double sum = 0;
        int from = 0;
        for (const GraphSeries &g : m_series) {
            const auto &v = g.history->values();
            if (size_t(back) < v.size())
                sum += v[v.size() - 1 - size_t(back)];
            const int to = std::min(rows, int(std::ceil(sum / 100 * rows - 0.25)));   // a trace of work is a square already
            for (int i = from; i < to; ++i)
                p.fillRect(x, bottom - (i + 1) * step + 1, dot, dot, g.color);
            from = std::max(from, to);
        }
    }
    p.setPen(Qt::white);   // on black in both modes
    p.setFont(Theme::instance()->font(m::textSize, QFont::DemiBold));
    p.drawText(QRect(8, 5, width() - 16, 16), Qt::AlignLeft | Qt::AlignVCenter, p.fontMetrics().elidedText(m_title, Qt::ElideRight, width() - 16));
}

// ---------------------------------------------------------------- MonitorWindow
MonitorWindow::MonitorWindow(const QString &title, Sampler *sampler, QWidget *parent)
    : QWidget(parent, Qt::Window)
    , m_sampler(sampler)
{
    setWindowTitle(title);
    setAttribute(Qt::WA_DeleteOnClose);
    setAutoFillBackground(true);
    for (const auto &keys : {QKeySequence(Qt::CTRL | Qt::Key_W), QKeySequence(Qt::META | Qt::Key_W)})
        connect(new QShortcut(keys, this), &QShortcut::activated, this, &QWidget::close);
}

void MonitorWindow::start()
{
    const auto dress = [this] {
        setPalette(Theme::instance()->palette());
        setFont(Theme::instance()->font(m::textSize));
        refresh();
    };
    connect(Theme::instance(), &Theme::changed, this, dress);
    connect(m_sampler, &Sampler::updated, this, [this] { refresh(); });
    dress();
}

// ---------------------------------------------------------------- CPU Usage
CpuUsageWindow::CpuUsageWindow(Sampler *sampler, QWidget *parent)
    : MonitorWindow(QStringLiteral("CPU Usage"), sampler, parent)
{
    start();
    const int n = std::max<int>(1, int(m_sampler->coreNumbers().size())), rows = (n + perRow() - 1) / perRow(), gap = qRound(m::cpuUsageGap);
    setFixedSize(std::min(n, perRow()) * qRound(m::cpuUsageBarWidth + m::cpuUsageGap) + gap, rows * qRound(m::cpuUsageBarHeight + m::cpuUsageGap) + gap);
}

int CpuUsageWindow::perRow() const { return 16; }

void CpuUsageWindow::refresh()
{
    QStringList said;
    const auto &cores = m_sampler->system().cores;
    for (size_t i = 0; i < cores.size(); ++i)
        said << QStringLiteral("%1: %2%").arg(CpuHistoryWindow::coreName(m_sampler->coreNumbers()[i])).arg(qRound(100 - cores[i].idle));
    setAccessibleDescription(said.join(QStringLiteral(", ")));
    update();
}

void CpuUsageWindow::paintEvent(QPaintEvent *)
{
    const Colors &c = Theme::instance()->colors();
    QPainter p(this);
    p.setRenderHint(QPainter::Antialiasing);
    const auto &cores = m_sampler->system().cores;
    const qreal gap = m::cpuUsageGap, seg = m::cpuUsageSegment;
    for (size_t i = 0; i < cores.size(); ++i) {
        const QRectF frame(gap + int(i % size_t(perRow())) * (m::cpuUsageBarWidth + gap), gap + int(i / size_t(perRow())) * (m::cpuUsageBarHeight + gap), m::cpuUsageBarWidth,
                           m::cpuUsageBarHeight);
        p.setPen(Qt::NoPen);
        p.setBrush(c.meterFrame);
        p.drawRoundedRect(frame, 4, 4);
        const QRectF in = frame.adjusted(4, 4, -4, -4);
        const int segments = int(in.height() / seg), lit = std::clamp(int(std::ceil((100 - cores[i].idle) / 100 * segments - 0.25)), 0, segments);
        for (int s = 0; s < segments; ++s)
            p.fillRect(QRectF(in.left(), in.bottom() - (s + 1) * seg + 1, in.width(), seg - 1), s < lit ? c.meterOn : c.meterOff);
    }
}

// ---------------------------------------------------------------- CPU History
QString CpuHistoryWindow::coreName(int number, const QString &sys)
{
    // "0-7,16" in the lists of a processor that has both kinds
    const auto in = [&](const char *kind) {
        QFile f(sys + u"/devices/"_s + QLatin1StringView(kind) + u"/cpus"_s);
        if (!f.open(QIODevice::ReadOnly))
            return false;
        for (const QByteArray &part : f.readAll().trimmed().split(',')) {
            const int a = part.split('-').first().toInt(), b = part.split('-').last().toInt();
            if (!part.isEmpty() && number >= a && number <= b)
                return true;
        }
        return false;
    };
    const QString name = QStringLiteral("Core %1").arg(number + 1);
    return in("cpu_atom") ? name + u" \u2014 Efficiency"_s : in("cpu_core") ? name + u" \u2014 Performance"_s : name;
}

CpuHistoryWindow::CpuHistoryWindow(Sampler *sampler, QWidget *parent)
    : MonitorWindow(QStringLiteral("CPU History"), sampler, parent)
{
    auto *grid = new QGridLayout(this);
    const int gap = qRound(m::coreGraphGap);
    grid->setContentsMargins(gap, gap, gap, gap);
    grid->setSpacing(gap);
    start();
}

void CpuHistoryWindow::refresh()
{
    const Colors &c = Theme::instance()->colors();
    auto *grid = static_cast<QGridLayout *>(layout());
    if (m_cores != m_sampler->coreNumbers()) {
        m_cores = m_sampler->coreNumbers();
        qDeleteAll(m_panels);
        m_panels.clear();
        const int columns = m_cores.size() > 32 ? 4 : m_cores.size() > 1 ? 2 : 1;
        for (size_t i = 0; i < m_cores.size(); ++i) {
            auto *p = new HistoryPanel(coreName(m_cores[i]), QSize(120, 36), this);
            grid->addWidget(p, int(i) / columns, int(i) % columns);
            m_panels << p;
        }
        const int rows = (int(m_cores.size()) + columns - 1) / columns;
        resize(columns * qRound(m::coreGraphWidth), std::min(rows * qRound(m::coreGraphHeight), 700));
    }
    for (size_t i = 0; i < m_cores.size(); ++i)
        m_panels[qsizetype(i)]->setSeries({{&m_sampler->coreHistory(i, true), c.coreSystem}, {&m_sampler->coreHistory(i, false), c.coreUser}});
}

// ---------------------------------------------------------------- GPU History
GpuHistoryWindow::GpuHistoryWindow(Sampler *sampler, QWidget *parent)
    : MonitorWindow(QStringLiteral("GPU History"), sampler, parent)
    , m_load(new HistoryPanel(QStringLiteral("GPU Load"), QSize(200, 90), this))
    , m_memory(new HistoryPanel(QStringLiteral("GPU Memory in Use"), QSize(200, 90), this))
    , m_note(new QLabel(this))
{
    auto *col = new QVBoxLayout(this);
    const int gap = qRound(m::coreGraphGap);
    col->setContentsMargins(gap, gap, gap, gap);
    col->setSpacing(gap);
    col->addWidget(m_load, 1);
    col->addWidget(m_memory, 1);
    m_note->setObjectName(QStringLiteral("gpuNote"));
    m_note->setAlignment(Qt::AlignCenter);
    m_note->setWordWrap(true);
    m_note->setContentsMargins(qRound(m::panelInset), qRound(m::panelInset / 2), qRound(m::panelInset), qRound(m::panelInset / 2));
    col->addWidget(m_note);
    m_sampler->watchGpu(true);
    start();
    resize(qRound(m::coreGraphWidth * 2), qRound(m::gpuGraphHeight));
}

GpuHistoryWindow::~GpuHistoryWindow() { m_sampler->watchGpu(false); }

void GpuHistoryWindow::refresh()
{
    const Colors &c = Theme::instance()->colors();
    QPalette quiet = palette();
    quiet.setColor(QPalette::WindowText, flatten(c.secondaryLabel, c.content));
    m_note->setPalette(quiet);
    const auto &gpu = m_sampler->system().gpuMemory;
    const bool memory = gpu && gpu->total, load = gpu && gpu->load;
    m_load->setVisible(load);
    m_memory->setVisible(memory);
    m_load->setSeries({{&m_sampler->history(Sampler::Series::GpuLoad), c.coreGpu}});
    m_memory->setSeries({{&m_sampler->history(Sampler::Series::GpuMemory), c.coreGpu}});
    if (gpu && gpu->asleep) {
        m_note->setText(QStringLiteral("The graphics card is asleep.\nIt\u2019s switched off to save power until a program needs it."));
        return;
    }
    const bool intel = gpu && (gpu->driver == u"i915" || gpu->driver == u"xe");
    if (!memory && !load) {
        m_note->setText(intel ? QStringLiteral("Measuring\u2026")
                              : QStringLiteral("GPU history is unavailable.\nThis graphics driver doesn\u2019t report how much of the GPU is in use."));
        return;
    }
    QStringList said;
    if (load)
        said << QStringLiteral("GPU load: %1").arg(formatPercent(*gpu->load));
    if (memory)
        said << QStringLiteral("Memory: %1 of %2 in use (%3)").arg(formatBytes(gpu->used), formatBytes(gpu->total), formatPercent(100.0 * double(gpu->used) / double(gpu->total)));
    else
        said << QStringLiteral("Only your own programs are counted, not what the desktop itself draws. This GPU uses the computer\u2019s memory.");
    if (!load)
        said << (gpu->driver == u"nouveau" ? QStringLiteral("The nouveau driver doesn\u2019t report how busy the GPU is, or what each process uses.")
                                           : QStringLiteral("This graphics driver doesn\u2019t report how busy the GPU is."));
    m_note->setText(said.join(u'\n'));
}

} // namespace am
