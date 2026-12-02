#include "profile.h"

#include "shelf_tokens.h"

#include <QDir>
#include <QFile>
#include <QFileInfo>
#include <QFontDatabase>
#include <QFontMetrics>
#include <QSettings>
#include <QStandardPaths>
#include <QTextStream>

#include <qtermwidget.h>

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

} // namespace

Profile *Profile::instance()
{
    static Profile *p = new Profile;
    return p;
}

Profile::Profile()
{
    // Shelf's appearance lives in shell.conf [Appearance] mode ("dark" unless set to "light"; IDEA.md 4).
    m_configFile = QStandardPaths::writableLocation(QStandardPaths::GenericConfigLocation) + QStringLiteral("/shelf/shell.conf");
    m_schemeDir = QStandardPaths::writableLocation(QStandardPaths::GenericCacheLocation) + QStringLiteral("/shelf/terminal/color-schemes");
    writeSchemes();
    QTermWidget::addCustomColorSchemeDir(m_schemeDir);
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

void Profile::writeSchemes()
{
    QDir().mkpath(m_schemeDir);
    for (const bool dark : {true, false}) {
        const QColor bg = rgba(dark ? t::window_background_dark : t::window_background_light);
        const QColor fg = over(rgba(dark ? t::label_primary_dark : t::label_primary_light), bg);
        QFile f(m_schemeDir + u'/' + (dark ? QStringLiteral("ShelfBasicDark") : QStringLiteral("ShelfBasicLight")) + QStringLiteral(".colorscheme"));
        if (!f.open(QIODevice::WriteOnly | QIODevice::Truncate | QIODevice::Text)) {
            qWarning("shelf-terminal: cannot write %s", qPrintable(f.fileName()));
            continue;
        }
        QTextStream s(&f);
        auto entry = [&s](const QString &name, const QColor &c) {
            s << '[' << name << "]\nColor=" << c.red() << ',' << c.green() << ',' << c.blue() << "\n\n";
        };
        s << "[General]\nDescription=Basic (" << (dark ? "Dark" : "Light") << ")\nOpacity=1\n\n";
        entry(QStringLiteral("Background"), bg);
        entry(QStringLiteral("BackgroundIntense"), bg);
        entry(QStringLiteral("Foreground"), fg);
        entry(QStringLiteral("ForegroundIntense"), fg);
        for (int i = 0; i < 8; ++i) {
            entry(QStringLiteral("Color%1").arg(i), QColor(kAnsi[i][0], kAnsi[i][1], kAnsi[i][2]));
            entry(QStringLiteral("Color%1Intense").arg(i), QColor(kAnsi[i + 8][0], kAnsi[i + 8][1], kAnsi[i + 8][2]));
        }
    }
}

QString Profile::colorScheme() const
{
    return m_dark ? QStringLiteral("ShelfBasicDark") : QStringLiteral("ShelfBasicLight");
}

QFont Profile::terminalFont() const
{
    QFont f(family(SHELF_TERM_MONO, SHELF_TERM_MONO_FALLBACK, QFontDatabase::FixedFont));
    // Block elements (U+2580-259F) come from the generated cell-filling font (main.cpp loads it). It goes FIRST:
    // SF Mono has its own block glyphs, 12px tall in a 13px line, which striped fastfetch logos. The block font
    // holds nothing else (and shares SF Mono's metrics), so every other character falls through to SF Mono.
    if (QFontDatabase::families().contains(QStringLiteral("Shelf Terminal Blocks")))
        f.setFamilies({QStringLiteral("Shelf Terminal Blocks"), f.family()});
    f.setPixelSize(kBasicFontPx);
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

QSize Profile::cellSize(const QFont &font) const
{
    // Same formula as qtermwidget's TerminalDisplay::fontChange()
    static const QString rep = QStringLiteral("ABCDEFGHIJKLMNOPQRSTUVWXYZabcdefgjijklmnopqrstuvwxyz0123456789./+@");
    const QFontMetrics fm(font);
    return QSize(qRound(qreal(fm.horizontalAdvance(rep)) / rep.size()), fm.height());
}
