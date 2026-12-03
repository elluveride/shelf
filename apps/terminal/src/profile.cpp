#include "profile.h"

#include "shelf_tokens.h"

#include <KConfig>
#include <KConfigGroup>
#include <KShell>

#include <QDir>
#include <QFile>
#include <QFileInfo>
#include <QFontDatabase>
#include <QFontMetrics>
#include <QGuiApplication>
#include <QScreen>
#include <QSettings>
#include <QStandardPaths>
#include <QTextStream>

#include <pwd.h>
#include <unistd.h>

namespace t = shelf::tokens;

namespace {

// macOS Terminal "Basic" profile: SF Mono Regular 11 pt (Shelf maps 1 pt to 1 logical px, as Tokens.qml does).
constexpr int kBasicFontPx = 11;

// Terminal.app's ANSI palette: normal 0-7, then bright 8-15.
constexpr int kAnsi[16][3] = {
    {0, 0, 0},       {194, 54, 33},   {37, 188, 36},   {173, 173, 39},
    {73, 46, 225},   {211, 56, 211},  {51, 187, 200},  {203, 204, 205},
    {129, 131, 131}, {252, 57, 31},   {49, 231, 34},   {234, 236, 35},
    {88, 51, 255},   {249, 53, 248},  {20, 240, 240},  {233, 235, 235},
};

QColor rgba(const t::Rgba &c) { return QColor(c.r, c.g, c.b, qRound(c.a * 255)); }

QColor over(const QColor &top, const QColor &bottom)
{
    const qreal a = top.alphaF();
    return QColor::fromRgbF(top.redF() * a + bottom.redF() * (1 - a), top.greenF() * a + bottom.greenF() * (1 - a),
                            top.blueF() * a + bottom.blueF() * (1 - a));
}

QString family(const char *want, const char *fallback, QFontDatabase::SystemFont sys)
{
    const QStringList fams = QFontDatabase::families();
    for (const char *f : {want, fallback})
        if (fams.contains(QLatin1String(f), Qt::CaseInsensitive))
            return QLatin1String(f);
    return QFontDatabase::systemFont(sys).family();
}

QString schemeName(bool dark) { return dark ? QStringLiteral("ShelfBasicDark") : QStringLiteral("ShelfBasicLight"); }

// Writes only when the content changed, so a running Konsole never sees a half-written file.
void writeIfChanged(const QString &path, const QByteArray &data)
{
    QFile f(path);
    if (f.open(QIODevice::ReadOnly) && f.readAll() == data)
        return;
    f.close();
    QFile out(path + QStringLiteral(".tmp"));
    if (!out.open(QIODevice::WriteOnly | QIODevice::Truncate)) {
        qWarning("shelf-terminal: cannot write %s", qPrintable(path));
        return;
    }
    out.write(data);
    out.close();
    QFile::remove(path);
    out.rename(path);
}

} // namespace

QString Profile::preferredShell()
{
    // The owner wants fish; otherwise the login shell from $SHELL, then passwd, then sh.
    const QString fish = QStringLiteral("/usr/bin/fish");
    if (QFileInfo(fish).isExecutable())
        return fish;
    const QString env = qEnvironmentVariable("SHELL");
    if (!env.isEmpty() && QFileInfo(env).isExecutable())
        return env;
    if (const passwd *pw = getpwuid(getuid()); pw && pw->pw_shell && *pw->pw_shell)
        return QString::fromLocal8Bit(pw->pw_shell);
    return QStringLiteral("/bin/sh");
}

Profile *Profile::instance()
{
    static Profile *p = new Profile;
    return p;
}

Profile::Profile()
{
    // Shelf's appearance lives in shell.conf [Appearance] mode ("dark" unless set to "light"; IDEA.md 4).
    m_configFile = QStandardPaths::writableLocation(QStandardPaths::GenericConfigLocation) + QStringLiteral("/shelf/shell.conf");
    m_dir = QStandardPaths::writableLocation(QStandardPaths::GenericCacheLocation) + QStringLiteral("/shelf/terminal");
    writeKonsoleFiles();
    readAppearance();

    // QSettings replaces the file atomically, so watch the directory as well as the file.
    const QString dir = QFileInfo(m_configFile).absolutePath();
    QDir().mkpath(dir);
    m_watcher.addPath(dir);
    if (QFile::exists(m_configFile))
        m_watcher.addPath(m_configFile);
    auto recheck = [this] {
        if (QFile::exists(m_configFile) && !m_watcher.files().contains(m_configFile))
            m_watcher.addPath(m_configFile);
        const bool was = m_dark;
        readAppearance();
        if (was != m_dark)
            Q_EMIT changed();
    };
    connect(&m_watcher, &QFileSystemWatcher::directoryChanged, this, recheck);
    connect(&m_watcher, &QFileSystemWatcher::fileChanged, this, recheck);
}

void Profile::readAppearance()
{
    QString mode = qEnvironmentVariable("SHELF_TERMINAL_APPEARANCE"); // dev/test override
    if (mode.isEmpty())
        mode = QSettings(m_configFile, QSettings::IniFormat).value(QStringLiteral("Appearance/mode"), QStringLiteral("dark")).toString();
    m_dark = mode.trimmed().toLower() != QStringLiteral("light");
}

QString Profile::konsoleProfile() const
{
    return m_dir + QStringLiteral("/profiles/") + schemeName(m_dark) + QStringLiteral(".profile");
}

void Profile::writeKonsoleFiles()
{
    // Colour schemes are looked up by NAME in <data dir>/konsole/, so Shelf's private data dir goes first in
    // XDG_DATA_DIRS for this process only. Shells get the original value back through the profile environment,
    // so nothing started from the terminal sees Shelf's private dir.
    const QString dataDir = m_dir + QStringLiteral("/data");
    const QString schemeDir = dataDir + QStringLiteral("/konsole");
    const QString profileDir = m_dir + QStringLiteral("/profiles");
    QDir().mkpath(schemeDir);
    QDir().mkpath(profileDir);
    QString origDataDirs = qEnvironmentVariable("SHELF_TERMINAL_XDG_DATA_DIRS", qEnvironmentVariable("XDG_DATA_DIRS"));
    if (origDataDirs.isEmpty())
        origDataDirs = QStringLiteral("/usr/local/share:/usr/share");   // the XDG Base Directory default
    qputenv("SHELF_TERMINAL_XDG_DATA_DIRS", origDataDirs.toLocal8Bit());
    if (!origDataDirs.split(u':').contains(dataDir))
        qputenv("XDG_DATA_DIRS", (dataDir + u':' + origDataDirs).toLocal8Bit());

    const QFont font = terminalFont();
    const QSize cell = cellSize(font);
    // interactive login shell, like Terminal.app; fish reads its own config
    const QString shell = KShell::quoteArg(preferredShell()) + QStringLiteral(" -l");

    for (const bool dark : {true, false}) {
        const QColor bg = rgba(dark ? t::window_background_dark : t::window_background_light);
        const QColor fg = over(rgba(dark ? t::label_primary_dark : t::label_primary_light), bg);

        QByteArray scheme;
        {
            QTextStream s(&scheme);
            auto entry = [&s](const QString &name, const QColor &c) {
                s << '[' << name << "]\nColor=" << c.red() << ',' << c.green() << ',' << c.blue() << "\n\n";
            };
            s << "[General]\nDescription=Shelf Basic (" << (dark ? "Dark" : "Light") << ")\nOpacity=1\nBlur=false\n\n";
            entry(QStringLiteral("Background"), bg);
            entry(QStringLiteral("BackgroundIntense"), bg);
            entry(QStringLiteral("BackgroundFaint"), bg);
            entry(QStringLiteral("Foreground"), fg);
            entry(QStringLiteral("ForegroundIntense"), fg);
            entry(QStringLiteral("ForegroundFaint"), over(QColor(fg.red(), fg.green(), fg.blue(), 160), bg));
            for (int i = 0; i < 8; ++i) {
                const QColor n(kAnsi[i][0], kAnsi[i][1], kAnsi[i][2]);
                entry(QStringLiteral("Color%1").arg(i), n);
                entry(QStringLiteral("Color%1Intense").arg(i), QColor(kAnsi[i + 8][0], kAnsi[i + 8][1], kAnsi[i + 8][2]));
                entry(QStringLiteral("Color%1Faint").arg(i), over(QColor(n.red(), n.green(), n.blue(), 160), bg));
            }
        }
        writeIfChanged(schemeDir + u'/' + schemeName(dark) + QStringLiteral(".colorscheme"), scheme);

        // The profile: written through KConfig (string lists need its escaping), then swapped in if it changed.
        const QString path = profileDir + u'/' + schemeName(dark) + QStringLiteral(".profile");
        const QString tmp = path + QStringLiteral(".new");
        QFile::remove(tmp);
        {
            KConfig cfg(tmp, KConfig::SimpleConfig);
            KConfigGroup general = cfg.group(QStringLiteral("General"));
            general.writeEntry("Name", dark ? QStringLiteral("Shelf Basic (Dark)") : QStringLiteral("Shelf Basic (Light)"));
            general.writeEntry("Parent", QStringLiteral("FALLBACK/"));
            general.writeEntry("Command", shell);
            general.writeEntry("Environment", QStringList{
                QStringLiteral("TERM=xterm-256color"), QStringLiteral("COLORTERM=truecolor"),
                QStringLiteral("TERM_PROGRAM=Shelf_Terminal"), QStringLiteral("TERM_PROGRAM_VERSION=" SHELF_VERSION),
                QStringLiteral("SHELF_TERMINAL=1"),
                // logical pixels per cell at the default size: the fastfetch greeting sizes its image logo with it
                QStringLiteral("SHELF_TERM_CELL=%1x%2").arg(cell.width()).arg(cell.height()),
                // the image logo's fill: white on Dark; the text colour on Light, where white would vanish
                QStringLiteral("SHELF_TERM_LOGO_COLOR=") + (dark ? QStringLiteral("#ffffff") : fg.name()),
                QStringLiteral("XDG_DATA_DIRS=") + origDataDirs});
            general.writeEntry("TerminalMargin", kMargin);
            general.writeEntry("TerminalCenter", false);
            general.writeEntry("ShowTerminalSizeHint", false);   // the size lives in the title bar, as on macOS
            general.writeEntry("SemanticHints", 0);
            general.writeEntry("DimWhenInactive", false);
            general.writeEntry("StartInCurrentSessionDir", true);
            general.writeEntry("InvertSelectionColors", false);
            KConfigGroup look = cfg.group(QStringLiteral("Appearance"));
            look.writeEntry("ColorScheme", schemeName(dark));
            look.writeEntry("Font", font.toString());
            look.writeEntry("AntiAliasFonts", true);
            look.writeEntry("BoldIntense", true);
            look.writeEntry("UseFontLineChararacters", false);   // (sic) Konsole draws block/box/sextant cells itself
            look.writeEntry("LineSpacing", 0);
            look.writeEntry("BorderWhenActive", false);
            KConfigGroup cursor = cfg.group(QStringLiteral("Cursor Options"));
            cursor.writeEntry("CursorShape", 0);                 // block
            cursor.writeEntry("UseCustomCursorColor", false);
            KConfigGroup scroll = cfg.group(QStringLiteral("Scrolling"));
            scroll.writeEntry("HistoryMode", 1);                 // fixed size
            scroll.writeEntry("HistorySize", 10000);
            scroll.writeEntry("ScrollBarPosition", 1);           // right
            scroll.writeEntry("HighlightScrolledLines", false);
            KConfigGroup term = cfg.group(QStringLiteral("Terminal Features"));
            term.writeEntry("BlinkingCursorEnabled", false);
            term.writeEntry("FlowControlEnabled", false);
            term.writeEntry("BellMode", 0);                      // system beep, like Terminal.app's audible bell
            term.writeEntry("UrlHintsModifiers", 0);
            term.writeEntry("LineNumbers", 0);
            KConfigGroup keys = cfg.group(QStringLiteral("Keyboard"));
            keys.writeEntry("KeyBindings", QStringLiteral("default"));
            KConfigGroup interact = cfg.group(QStringLiteral("Interaction Options"));
            interact.writeEntry("CopyTextAsHTML", false);
            interact.writeEntry("UnderlineFilesEnabled", false);
            interact.writeEntry("OpenLinksByDirectClickEnabled", false);
            interact.writeEntry("MouseWheelZoomEnabled", false);
            interact.writeEntry("AutoCopySelectedText", false);
            cfg.sync();
        }
        QFile f(tmp);
        if (f.open(QIODevice::ReadOnly))
            writeIfChanged(path, f.readAll());
        QFile::remove(tmp);
    }
}

QFont Profile::terminalFont() const
{
    QFont f(family(SHELF_TERM_MONO, SHELF_TERM_MONO_FALLBACK, QFontDatabase::FixedFont));
    // Konsole sizes fonts in points (zoom steps are +-1 pt), so the 11 px Basic size becomes the matching point size.
    qreal dpi = 96;
    if (QScreen *s = QGuiApplication::primaryScreen())
        dpi = s->logicalDotsPerInchY();
    f.setPointSizeF(kBasicFontPx * 72.0 / dpi);
    f.setWeight(QFont::Normal);
    f.setStyleHint(QFont::TypeWriter);
    f.setFixedPitch(true);
    f.setKerning(false);
    return f;
}

QFont Profile::tabFont() const
{
    QFont f(family(SHELF_TERM_UI, SHELF_TERM_UI_FALLBACK, QFontDatabase::GeneralFont));
    f.setPixelSize(SHELF_TERM_CAPTION_PX);
    return f;
}

QColor Profile::background() const { return rgba(m_dark ? t::window_background_dark : t::window_background_light); }
QColor Profile::label() const { return over(rgba(m_dark ? t::label_primary_dark : t::label_primary_light), background()); }
QColor Profile::secondaryLabel() const { return over(rgba(m_dark ? t::label_secondary_dark : t::label_secondary_light), background()); }
QColor Profile::separator() const { return rgba(m_dark ? t::separator_dark : t::separator_light); }
QColor Profile::hover() const { return separator(); }

QColor Profile::inactiveTab() const
{
    // A black wash over the selected-tab colour: tertiary-label strength in Dark, separator strength in Light.
    QColor shade(Qt::black);
    shade.setAlphaF(m_dark ? t::label_tertiary_dark.a : t::separator_light.a);
    return over(shade, background());
}

QSize Profile::cellSize(const QFont &font)
{
    // Same formula as Konsole's TerminalFont::fontChange()
    const QFontMetrics fm(font);
    return QSize(qMax(1, fm.horizontalAdvance(QLatin1Char('M'))), fm.height());
}
