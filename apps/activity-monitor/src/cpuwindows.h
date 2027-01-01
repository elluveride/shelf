// The Window menu's small windows: CPU Usage (a meter per core), CPU History and GPU History (black panels, newest at the right).
#pragma once

#include "summarypanel.h"

#include <vector>

class QLabel;
class Sampler;

namespace am {

// One black panel: a title and columns of small squares
class HistoryPanel : public QWidget
{
    Q_OBJECT
public:
    HistoryPanel(const QString &title, QSize least, QWidget *parent = nullptr);
    void setTitle(const QString &title);
    void setSeries(const QList<GraphSeries> &series) { m_series = series; update(); }   // stacked, in % of the height

protected:
    void paintEvent(QPaintEvent *) override;

private:
    QString m_title;
    QList<GraphSeries> m_series;
};

// What the three have in common: Cmd+W, the theme, a refresh with every sample
class MonitorWindow : public QWidget
{
    Q_OBJECT
public:
    MonitorWindow(const QString &title, Sampler *sampler, QWidget *parent);

protected:
    virtual void refresh() = 0;
    void start();   // at the end of the constructor
    Sampler *m_sampler;
};

class CpuUsageWindow : public MonitorWindow
{
    Q_OBJECT
public:
    explicit CpuUsageWindow(Sampler *sampler, QWidget *parent = nullptr);

protected:
    void refresh() override;
    void paintEvent(QPaintEvent *) override;

private:
    int perRow() const;
};

class CpuHistoryWindow : public MonitorWindow
{
    Q_OBJECT
public:
    explicit CpuHistoryWindow(Sampler *sampler, QWidget *parent = nullptr);
    // "Core 1", and on a processor with two kinds of cores "Core 1 - Efficiency" (/sys/devices/cpu_atom/cpus)
    static QString coreName(int number, const QString &sys = QStringLiteral("/sys"));

protected:
    void refresh() override;

private:
    QList<HistoryPanel *> m_panels;
    std::vector<int> m_cores;
};

// The graphics memory in use and the card's load (GpuMemory). What the driver doesn't tell, it says so.
class GpuHistoryWindow : public MonitorWindow
{
    Q_OBJECT
public:
    explicit GpuHistoryWindow(Sampler *sampler, QWidget *parent = nullptr);
    ~GpuHistoryWindow() override;

protected:
    void refresh() override;

private:
    HistoryPanel *m_load, *m_memory;
    QLabel *m_note;
};

} // namespace am
