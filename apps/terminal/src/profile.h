// Terminal's "Basic" profile (macOS Terminal default): SF Mono Regular 11 pt, block cursor, colours that follow
// the Shelf system appearance (dark by default). Window/label/separator colours come from the design tokens;
// the 16 ANSI colours are Terminal.app's own palette (profile data, not design tokens).
//
// The terminal itself is Konsole's KPart. Shelf writes its own Konsole profile + colour scheme per appearance
// into ~/.cache/shelf/terminal and loads the profile by absolute path, so the owner's standalone Konsole
// profiles (~/.local/share/konsole) and konsolerc are never read for the look, nor written.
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
    QString konsoleProfile() const;  // absolute path of the Konsole .profile for the current appearance
    QFont terminalFont() const;      // SF Mono 11 (token familyMono, fallback when missing)
    QFont tabFont() const;           // tab titles: caption role in the text family

    // Chrome colours (tab bar), all derived from tokens for the current appearance
    QColor background() const;       // terminal + selected tab
    QColor label() const;            // primary label, flattened over the background
    QColor secondaryLabel() const;
    QColor separator() const;
    QColor inactiveTab() const;      // unselected tabs sit a shade darker than the selected one
    QColor hover() const;            // close/+ button hover fill

    // Cell metrics of a font, as Konsole computes them (TerminalFonts: advance of 'M' x QFontMetrics::height())
    static QSize cellSize(const QFont &font);
    static QString preferredShell();

    static constexpr int kMargin = 4;          // Konsole TerminalMargin: inset of the text grid
    static constexpr int kScrollBarWidth = 10;

Q_SIGNALS:
    void changed();

private:
    Profile();
    void readAppearance();
    void writeKonsoleFiles();

    bool m_dark = true;
    QString m_configFile;
    QString m_dir;        // ~/.cache/shelf/terminal
    QFileSystemWatcher m_watcher;
};
