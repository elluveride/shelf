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
#include <QSet>

// One Terminal profile: Terminal.app's own set, plus what the user makes (~/.config/shelf/terminal.conf).
// The colours are profile data, not design tokens.
struct TermProfile {
    QString name;
    bool builtIn = false;
    bool followsAppearance = false;                // Basic: Shelf's window and label colours, light or dark
    QColor text, background, cursor;
    QString family;                                // empty = Settings > Appearance > Fixed-width font (SF Mono)
    int size = 11;
    int cursorShape = 0;                           // Konsole's: 0 block, 1 vertical bar, 2 underline
    bool blink = false;
    int columns = 80, lines = 24;
    int opacity = 100;                             // of the background, percent; text stays as it is
    bool blur = true;                              // what shows through is blurred, by KWin
    bool operator==(const TermProfile &) const = default;
};

class Profile : public QObject
{
    Q_OBJECT
public:
    static Profile *instance();

    bool dark() const { return m_dark; }
    QList<TermProfile> profiles() const;                     // Terminal.app's first, then the user's
    TermProfile profile(const QString &name) const;          // resolved (colours filled in); unknown = the default
    QString defaultName() const;
    void setDefault(const QString &name);
    void save(const TermProfile &p);                         // new, or changed
    void remove(const QString &name);                        // the user's: gone; a built-in one: as it was
    QString unusedName(const QString &base) const;
    // absolute path of the Konsole .profile for this one, written when it isn't there. Another look is another path.
    // smoothLines: Konsole smooths the edges of the block and box characters it draws. At 125 or 150 % a cell doesn't end on a
    // whole pixel, and both neighbours' smoothed edges let the background through as a seam: false draws them to the pixel.
    QString konsoleProfile(const QString &name, bool smoothLines = true);
    static QFont terminalFont(const TermProfile &p);         // SF Mono 11 (token familyMono, fallback when missing)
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
    static constexpr int kScrollBarWidth = 15;

Q_SIGNALS:
    void changed();

private:
    Profile();
    void readAppearance();
    void prepareDirs();
    QString configFile() const;                    // terminal.conf
    void load();

    bool m_dark = true;
    QString m_configFile;
    QString m_dir;        // ~/.cache/shelf/terminal
    QString m_origDataDirs;
    QList<TermProfile> m_saved;                    // new and changed ones
    QString m_default;
    QFileSystemWatcher m_watcher;
};
