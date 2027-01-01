// Colours and fonts for the Activity Monitor widgets. Every colour comes from design/tokens.json through
// shelf_tokens.h (color.activityMonitor plus the shared label/separator/accent tokens); sizes come from
// am_metrics.h (metrics.activityMonitor). Appearance follows Shelf's shell.conf [Appearance] mode, as Terminal does.
#pragma once

#include "am_metrics.h"
#include "shelf_tokens.h"

#include <QColor>
#include <QFileSystemWatcher>
#include <QFont>
#include <QObject>
#include <QPalette>

namespace am {

namespace m = am::metrics;

QColor qc(const shelf::tokens::Rgba &c);
QColor flatten(const QColor &top, const QColor &bottom);   // alpha colour composited over an opaque one

struct Colors {
    QColor toolbar, content, alternateRow, capsule, capsuleStroke, segmentSelected, columnSeparator, panelStroke;
    QColor label, secondaryLabel, tertiaryLabel, separator;
    QColor title, subtitle, glyph, glyphDisabled, searchText, headerLine, chevron, panelTitle, rowSelected, rowSelectedInactive;
    QColor capsuleEdge, capsuleInactive, segmentInactive, textInactive;   // the last three: toolbar of a window behind others
    QColor system, user, pressure, pressureWarning, pressureCritical, dataIn, dataOut;
    QColor helperTop, helperLeft, helperRight, helperEdge;                // the building brick of an app's helpers
    QColor coreBack, coreUser, coreSystem, coreGpu, meterFrame, meterOff, meterOn;   // CPU Usage, CPU History, GPU History
    QColor accent, onAccent, windowOutline, windowHighlight;
};

class Theme : public QObject
{
    Q_OBJECT
public:
    static Theme *instance();

    bool dark() const { return m_dark; }
    const Colors &colors() const { return m_colors; }
    QFont font(qreal px, QFont::Weight weight = QFont::Normal) const;
    QPalette palette() const;   // for the stock Qt widgets (table, header, line edit)

    // "dark" (default), "light" or "auto" (light 07:00-19:00), same rule as ShellSettings::darkAt
    static bool darkForMode(const QString &mode, int hour);

Q_SIGNALS:
    void changed();

private:
    Theme();
    void read();

    bool m_dark = true;
    Colors m_colors;
    QString m_configFile;
    QFileSystemWatcher m_watcher;
};

} // namespace am
