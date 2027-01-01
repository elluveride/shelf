#include "profile.h"
#include "uifont.h"

#include "shelf_tokens.h"

#include <KConfig>
#include <KConfigGroup>
#include <KShell>

#include <QCoreApplication>
#include <QCryptographicHash>
#include <QDateTime>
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

// Terminal.app's profiles
TermProfile builtIn(const char *name, QRgb text, QRgb background, QRgb cursor)
{
    TermProfile p;
    p.name = QLatin1String(name);
    p.builtIn = true;
    p.text = QColor::fromRgb(text);
    p.background = QColor::fromRgb(background);
    p.cursor = QColor::fromRgb(cursor);
    return p;
}

const QList<TermProfile> &builtIns()
{
    static const QList<TermProfile> list = [] {
        TermProfile basic;
        basic.name = QStringLiteral("Basic");
        basic.builtIn = basic.followsAppearance = true;
        return QList<TermProfile>{basic,
                                  builtIn("Grass", 0xfff0a5, 0x13773d, 0x8e2800),
                                  builtIn("Homebrew", 0x28fe14, 0x000000, 0x38fe27),
                                  builtIn("Man Page", 0x000000, 0xfef49c, 0x7f7f7f),
                                  builtIn("Novel", 0x3b2322, 0xdfdbc3, 0x73635a),
                                  builtIn("Ocean", 0xffffff, 0x224fbc, 0x7f7f7f),
                                  builtIn("Pro", 0xf4f4f4, 0x000000, 0x606060),
                                  builtIn("Red Sands", 0xd7c9a7, 0x7a251e, 0xffffff),
                                  builtIn("Silver Aerogel", 0x000000, 0x929292, 0xe0e0e0)};
    }();
    return list;
}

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
    // fish where it is installed; otherwise the login shell from $SHELL, then passwd, then sh.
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
    prepareDirs();
    readAppearance();
    load();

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
        const auto saved = m_saved;
        const QString standard = m_default;
        readAppearance();
        load();   // another Terminal window's settings
        if (was != m_dark || saved != m_saved || standard != m_default)
            Q_EMIT changed();
    };
    connect(&m_watcher, &QFileSystemWatcher::directoryChanged, this, recheck);
    connect(&m_watcher, &QFileSystemWatcher::fileChanged, this, recheck);
    connect(ShelfKit::UiFont::instance(), &ShelfKit::UiFont::changed, this, &Profile::changed);
}

void Profile::readAppearance()
{
    QString mode = qEnvironmentVariable("SHELF_TERMINAL_APPEARANCE"); // dev/test override
    if (mode.isEmpty())
        mode = QSettings(m_configFile, QSettings::IniFormat).value(QStringLiteral("Appearance/mode"), QStringLiteral("dark")).toString();
    m_dark = mode.trimmed().toLower() != QStringLiteral("light");
}

// ---------------------------------------------------------------- the user's profiles
QString Profile::configFile() const { return QFileInfo(m_configFile).absolutePath() + QStringLiteral("/terminal.conf"); }

void Profile::load()
{
    QSettings s(configFile(), QSettings::IniFormat);
    m_saved.clear();
    m_default = s.value(QStringLiteral("default")).toString();
    const int n = s.beginReadArray(QStringLiteral("profiles"));
    for (int i = 0; i < n; ++i) {
        s.setArrayIndex(i);
        TermProfile p;
        p.name = s.value(QStringLiteral("name")).toString();
        if (p.name.isEmpty())
            continue;
        for (const TermProfile &b : builtIns())
            if (b.name == p.name)
                p = b;
        const auto color = [&](const char *key, QColor &c) {
            if (const QColor v(s.value(QLatin1String(key)).toString()); v.isValid() && !p.followsAppearance)
                c = v;
        };
        color("text", p.text);
        color("background", p.background);
        color("cursor", p.cursor);
        if (!p.followsAppearance && (!p.text.isValid() || !p.background.isValid()))
            p.text = Qt::white, p.background = Qt::black;
        if (!p.cursor.isValid())
            p.cursor = p.text;
        p.family = s.value(QStringLiteral("family")).toString();
        p.size = qBound(6, s.value(QStringLiteral("size"), p.size).toInt(), 72);
        p.cursorShape = qBound(0, s.value(QStringLiteral("cursorShape"), 0).toInt(), 2);
        p.blink = s.value(QStringLiteral("blink"), false).toBool();
        p.columns = qBound(20, s.value(QStringLiteral("columns"), 80).toInt(), 400);
        p.lines = qBound(5, s.value(QStringLiteral("lines"), 24).toInt(), 200);
        p.opacity = qBound(10, s.value(QStringLiteral("opacity"), 100).toInt(), 100);
        p.blur = s.value(QStringLiteral("blur"), true).toBool();
        m_saved << p;
    }
    s.endArray();
}

static void store(const QString &file, const QList<TermProfile> &list, const QString &standard)
{
    QSettings s(file, QSettings::IniFormat);
    s.clear();
    s.setValue(QStringLiteral("default"), standard);
    s.beginWriteArray(QStringLiteral("profiles"), int(list.size()));
    for (int i = 0; i < list.size(); ++i) {
        const TermProfile &p = list.at(i);
        s.setArrayIndex(i);
        s.setValue(QStringLiteral("name"), p.name);
        if (!p.followsAppearance) {
            s.setValue(QStringLiteral("text"), p.text.name());
            s.setValue(QStringLiteral("background"), p.background.name());
            s.setValue(QStringLiteral("cursor"), p.cursor.name());
        }
        s.setValue(QStringLiteral("family"), p.family);
        s.setValue(QStringLiteral("size"), p.size);
        s.setValue(QStringLiteral("cursorShape"), p.cursorShape);
        s.setValue(QStringLiteral("blink"), p.blink);
        s.setValue(QStringLiteral("columns"), p.columns);
        s.setValue(QStringLiteral("lines"), p.lines);
        s.setValue(QStringLiteral("opacity"), p.opacity);
        s.setValue(QStringLiteral("blur"), p.blur);
    }
    s.endArray();
}

QList<TermProfile> Profile::profiles() const
{
    QList<TermProfile> out = builtIns();
    for (const TermProfile &p : m_saved) {
        bool replaced = false;
        for (TermProfile &o : out)
            if (o.name == p.name) {
                o = p;
                replaced = true;
            }
        if (!replaced)
            out << p;
    }
    return out;
}

QString Profile::defaultName() const
{
    for (const TermProfile &p : profiles())
        if (p.name == m_default)
            return m_default;
    return builtIns().first().name;
}

TermProfile Profile::profile(const QString &name) const
{
    const QList<TermProfile> all = profiles();
    TermProfile found = all.first();
    for (const QString &want : {defaultName(), name})
        for (const TermProfile &p : all)
            if (p.name == want)
                found = p;
    if (found.followsAppearance) {
        found.background = background();
        found.text = found.cursor = label();
    }
    return found;
}

void Profile::setDefault(const QString &name)
{
    if (name == defaultName())
        return;
    m_default = name;
    store(configFile(), m_saved, m_default);
    Q_EMIT changed();
}

void Profile::save(const TermProfile &p)
{
    bool known = false;
    for (TermProfile &o : m_saved)
        if (o.name == p.name) {
            if (o == p)
                return;
            o = p;
            known = true;
        }
    if (!known)
        m_saved << p;
    store(configFile(), m_saved, m_default);
    Q_EMIT changed();
}

void Profile::remove(const QString &name)
{
    m_saved.removeIf([&](const TermProfile &p) { return p.name == name; });
    m_default = defaultName();
    store(configFile(), m_saved, m_default);
    Q_EMIT changed();
}

QString Profile::unusedName(const QString &base) const
{
    QStringList taken;
    for (const TermProfile &p : profiles())
        taken << p.name;
    QString name = base;
    for (int i = 2; taken.contains(name, Qt::CaseInsensitive); ++i)
        name = QStringLiteral("%1 %2").arg(base).arg(i);
    return name;
}

// ---------------------------------------------------------------- Konsole's files
void Profile::prepareDirs()
{
    // Colour schemes are looked up by NAME in <data dir>/konsole/, so Shelf's private data dir goes first in
    // XDG_DATA_DIRS for this process only. Shells get the original value back through the profile environment,
    // so nothing started from the terminal sees Shelf's private dir.
    const QString dataDir = m_dir + QStringLiteral("/data");
    QDir().mkpath(dataDir + QStringLiteral("/konsole"));
    QDir().mkpath(m_dir + QStringLiteral("/profiles"));
    m_origDataDirs = qEnvironmentVariable("SHELF_TERMINAL_XDG_DATA_DIRS", qEnvironmentVariable("XDG_DATA_DIRS"));
    if (m_origDataDirs.isEmpty())
        m_origDataDirs = QStringLiteral("/usr/local/share:/usr/share");   // the XDG Base Directory default
    qputenv("SHELF_TERMINAL_XDG_DATA_DIRS", m_origDataDirs.toLocal8Bit());
    if (!m_origDataDirs.split(u':').contains(dataDir))
        qputenv("XDG_DATA_DIRS", (dataDir + u':' + m_origDataDirs).toLocal8Bit());
    // looks nobody has used for a month (Konsole reads a file once, when a session takes the profile)
    for (const QString &sub : {QStringLiteral("/data/konsole"), QStringLiteral("/profiles")})
        for (const QFileInfo &f : QDir(m_dir + sub).entryInfoList({QStringLiteral("Shelf-*")}, QDir::Files))
            if (f.lastModified().daysTo(QDateTime::currentDateTime()) > 30)
                QFile::remove(f.filePath());
}

QString Profile::konsoleProfile(const QString &name, bool smoothLines)
{
    const TermProfile p = profile(name);
    const QFont font = terminalFont(p);
    const QSize cell = cellSize(font);
    const QColor bg = p.background, fg = p.text;
    // Konsole keeps schemes by name and profiles by path for as long as it runs: a changed look needs new ones
    const QString look = QStringList{bg.name(), fg.name(), p.cursor.name(), font.toString(), QString::number(p.cursorShape),
                                     QString::number(p.blink), p.name, m_origDataDirs, smoothLines ? QString() : QStringLiteral("pixels"),
                                     p.opacity < 100 ? QString::number(p.opacity) : QString()}.join(u'|');
    const QString id = QStringLiteral("Shelf-") + QString::fromLatin1(QCryptographicHash::hash(look.toUtf8(), QCryptographicHash::Sha1).toHex().left(16));
    const QString path = m_dir + QStringLiteral("/profiles/") + id + QStringLiteral(".profile");
    // interactive login shell, like Terminal.app; fish reads its own config
    const QString shell = KShell::quoteArg(preferredShell()) + QStringLiteral(" -l");
    {
        QByteArray scheme;
        {
            QTextStream s(&scheme);
            auto entry = [&s](const QString &name, const QColor &c) {
                s << '[' << name << "]\nColor=" << c.red() << ',' << c.green() << ',' << c.blue() << "\n\n";
            };
            s << "[General]\nDescription=" << id << "\nOpacity=" << p.opacity / 100.0 << "\nBlur=false\n\n";   // the window asks for the blur (TerminalWindow)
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
        writeIfChanged(m_dir + QStringLiteral("/data/konsole/") + id + QStringLiteral(".colorscheme"), scheme);

        // The profile: written through KConfig (string lists need its escaping), then swapped in if it changed.
        const QString tmp = path + QStringLiteral(".%1.new").arg(QCoreApplication::applicationPid());
        QFile::remove(tmp);
        {
            KConfig cfg(tmp, KConfig::SimpleConfig);
            KConfigGroup general = cfg.group(QStringLiteral("General"));
            general.writeEntry("Name", id);
            general.writeEntry("Parent", QStringLiteral("FALLBACK/"));
            general.writeEntry("Command", shell);
            general.writeEntry("Environment", QStringList{
                QStringLiteral("TERM=xterm-256color"), QStringLiteral("COLORTERM=truecolor"),
                QStringLiteral("TERM_PROGRAM=Shelf_Terminal"), QStringLiteral("TERM_PROGRAM_VERSION=" SHELF_VERSION),
                QStringLiteral("SHELF_TERMINAL=1"),
                // logical pixels per cell at the default size: the fastfetch greeting sizes its image logo with it
                QStringLiteral("SHELF_TERM_CELL=%1x%2").arg(cell.width()).arg(cell.height()),
                // the image logo's fill: white on Dark; the text colour on Light, where white would vanish
                QStringLiteral("SHELF_TERM_LOGO_COLOR=") + (bg.lightness() < 128 ? QStringLiteral("#ffffff") : fg.name()),
                QStringLiteral("XDG_DATA_DIRS=") + m_origDataDirs});
            general.writeEntry("TerminalMargin", kMargin);
            general.writeEntry("TerminalCenter", false);
            general.writeEntry("ShowTerminalSizeHint", false);   // the size lives in the title bar, as on macOS
            general.writeEntry("SemanticHints", 0);
            general.writeEntry("DimWhenInactive", false);
            general.writeEntry("StartInCurrentSessionDir", true);
            general.writeEntry("InvertSelectionColors", false);
            KConfigGroup look = cfg.group(QStringLiteral("Appearance"));
            look.writeEntry("ColorScheme", id);
            look.writeEntry("Font", font.toString());
            look.writeEntry("AntiAliasFonts", smoothLines);   // the text stays smooth: TerminalView::eventFilter
            look.writeEntry("BoldIntense", true);
            look.writeEntry("UseFontLineChararacters", false);   // (sic) Konsole draws block/box/sextant cells itself
            look.writeEntry("LineSpacing", 0);
            look.writeEntry("BorderWhenActive", false);
            KConfigGroup cursor = cfg.group(QStringLiteral("Cursor Options"));
            cursor.writeEntry("CursorShape", p.cursorShape);
            cursor.writeEntry("UseCustomCursorColor", !p.followsAppearance);
            cursor.writeEntry("CustomCursorColor", p.cursor);
            cursor.writeEntry("CustomCursorTextColor", bg);
            KConfigGroup scroll = cfg.group(QStringLiteral("Scrolling"));
            scroll.writeEntry("HistoryMode", 1);                 // fixed size
            scroll.writeEntry("HistorySize", 10000);
            scroll.writeEntry("ScrollBarPosition", 1);           // right
            scroll.writeEntry("HighlightScrolledLines", false);
            KConfigGroup term = cfg.group(QStringLiteral("Terminal Features"));
            term.writeEntry("BlinkingCursorEnabled", p.blink);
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
    return path;
}

QFont Profile::terminalFont(const TermProfile &p)
{
    QFont f(!p.family.isEmpty() && QFontDatabase::hasFamily(p.family) ? p.family
            : !ShelfKit::UiFont::instance()->fixed().isEmpty() ? ShelfKit::UiFont::instance()->fixed()   // Settings > Appearance > Fixed-width font
            : family(SHELF_TERM_MONO, SHELF_TERM_MONO_FALLBACK, QFontDatabase::FixedFont));
    // Konsole sizes fonts in points (zoom steps are +-1 pt), so the profile's size becomes the matching point size.
    qreal dpi = 96;
    if (QScreen *s = QGuiApplication::primaryScreen())
        dpi = s->logicalDotsPerInchY();
    f.setPointSizeF(p.size * 72.0 / dpi);
    f.setWeight(QFont::Normal);
    f.setStyleHint(QFont::TypeWriter);
    f.setFixedPitch(true);
    f.setKerning(false);
    return f;
}

QFont Profile::tabFont() const
{
    QFont f;
    f.setFamilies(ShelfKit::UiFont::text(family(SHELF_TERM_UI, SHELF_TERM_UI_FALLBACK, QFontDatabase::GeneralFont)));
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
