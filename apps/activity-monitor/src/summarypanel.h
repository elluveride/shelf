// Bottom summary of each tab: one bordered box with three sections, each either a list of "Label: value" rows
// or a history graph (CPU LOAD, MEMORY PRESSURE, DATA). Values are set by MainWindow from the Sampler.
#pragma once

#include "proc_metrics.h"

#include <QColor>
#include <QList>
#include <QWidget>

namespace am {

struct Stat {
    QString label;
    QString value;
    QColor color = {};   // invalid = primary label colour
};

struct GraphSeries {
    const History *history = nullptr;
    QColor color;
};

class SummaryPanel : public QWidget
{
    Q_OBJECT
public:
    explicit SummaryPanel(QWidget *parent = nullptr);

    void setStats(int section, const QList<Stat> &rows);
    // stacked: each series is drawn on top of the previous ones (CPU: system, then user above it);
    // fixedMax 0 = scale to the largest value in the window (rates)
    void setGraph(int section, const QString &title, const QList<GraphSeries> &series, bool stacked, double fixedMax,
                  const QString &emptyText = {});
    void setMessage(const QString &message);   // whole box shows one line (Energy)
    QString statValue(int section, const QString &label) const;
    QSize sizeHint() const override;

protected:
    void paintEvent(QPaintEvent *) override;

private:
    struct Section {
        bool graph = false;
        QList<Stat> stats;
        QString title, emptyText;
        QList<GraphSeries> series;
        bool stacked = false;
        double fixedMax = 0;
    };
    QRectF boxRect() const;
    QRectF sectionRect(int i) const;
    void paintStats(QPainter &p, const QRectF &r, const Section &s) const;
    void paintGraph(QPainter &p, const QRectF &r, const Section &s) const;

    Section m_sections[3];
    QString m_message;
};

} // namespace am
