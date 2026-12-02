// Terminal's "Basic" profile (macOS Terminal default): SF Mono Regular 11 pt, block cursor, colours that follow
// the Shelf system appearance (dark by default). Window/label/separator colours come from the design tokens;
// the 16 ANSI colours are Terminal.app's own palette (profile data, not design tokens).
#pragma once

#include <QColor>
#include <QFileSystemWatcher>
#include <QFont>
#include <QObject>

class Profile : public QObject
{
    Q_OBJECT
public:
    static Profile *instance();

    bool dark() const { return m_dark; }
    QString colorScheme() const;   // qtermwidget colour scheme name for the current appearance
    QFont terminalFont() const;    // SF Mono 11 (token familyMono, fallback when missing)
    QFont tabFont() const;         // tab titles: caption role in the text family

    // Chrome colours (tab bar), all derived from tokens for the current appearance
    QColor background() const;     // terminal + selected tab
    QColor label() const;          // primary label, flattened over the background
    QColor secondaryLabel() const;
    QColor separator() const;
    QColor inactiveTab() const;    // unselected tabs sit a shade darker than the selected one
    QColor hover() const;          // close/+ button hover fill

    // Cell metrics of terminalFont(), as qtermwidget computes them
    QSize cellSize(const QFont &font) const;

Q_SIGNALS:
    void changed();

private:
    Profile();
    void readAppearance();
    void writeSchemes();

    bool m_dark = true;
    QString m_configFile;
    QString m_schemeDir;
    QFileSystemWatcher m_watcher;
};
