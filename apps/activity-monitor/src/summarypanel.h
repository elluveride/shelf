// Bottom summary of each tab: one bordered box with three sections, each either a list of "Label: value" rows
// or a history graph (CPU LOAD, MEMORY PRESSURE, IO ...). Values are set by MainWindow from the Sampler.
#pragma once

#include "proc_metrics.h"

#include <QColor>
#include <QList>
#include <QStringList>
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
    const History *levels = nullptr;   // which of `colors` each sample has (memory pressure: green, yellow, red)
    QList<QColor> colors = {};
};

enum class GraphShape {
    Stacked,    // each series on top of the ones before it (CPU: system, then user above it)
    Single,     // one area, filled more strongly (memory pressure)
    Mirrored,   // the first above a line in the middle, the second below it (reads and writes)
    Lines,      // over each other on one scale
};

class SummaryPanel : public QWidget
{
    Q_OBJECT
public:
    explicit SummaryPanel(QWidget *parent = nullptr);

    enum class Rows { Lined, LinedToTheEnd, Loose };   // a line between the rows, one after the last too, or none (the parts of Memory Used)
    void setStats(int section, const QList<Stat> &rows, Rows look = Rows::Lined);
    // fixedMax 0 = scale to the largest value in the window (rates)
    void setGraph(int section, const QString &title, const QList<GraphSeries> &series, GraphShape shape, double fixedMax,
                  const QString &emptyText = {});
    // The graph's title is a pop-up menu (Disk: IO, Data. Network: Packets, Data)
    void setChoices(int section, const QStringList &choices, int current);
    void setNotch(bool on) { m_notch = on; }   // the right section explains the middle one's second row
    void setMessage(const QString &title, const QString &message);   // the whole box: one title and one text (Energy on a PC without a battery)
    QString statValue(int section, const QString &label) const;
    QString message() const { return m_message; }
    QSize sizeHint() const override;

Q_SIGNALS:
    void chosen(int section, int index);

protected:
    void paintEvent(QPaintEvent *) override;
    void mousePressEvent(QMouseEvent *e) override;
    void keyPressEvent(QKeyEvent *e) override;
    bool event(QEvent *e) override;

private:
    struct Section {
        bool graph = false;
        QList<Stat> stats;
        Rows look = Rows::Lined;
        QString title, emptyText;
        QList<GraphSeries> series;
        GraphShape shape = GraphShape::Stacked;
        double fixedMax = 0;
        QStringList choices;
        int current = 0;
    };
    QRectF boxRect() const;
    QRectF sectionRect(int i) const;
    QRectF titleRect(const QRectF &section) const;
    void openChoices(int section);
    int choosable() const;   // the section with a pop-up menu, -1 = none
    void describe();
    void paintStats(QPainter &p, const QRectF &r, const Section &s, qreal shift) const;
    void paintTitle(QPainter &p, const QRectF &r, const Section &s) const;
    void paintGraph(QPainter &p, const QRectF &r, const Section &s) const;

    Section m_sections[3];
    QString m_messageTitle, m_message;
    bool m_notch = false;
};

// The areas of a graph, also for the Dock's icon. The newest sample is at the right edge, `step` apart.
void paintAreas(QPainter &p, const QRectF &plot, const QList<GraphSeries> &series, GraphShape shape, double fixedMax, qreal step, qreal line = 1.0);

} // namespace am
