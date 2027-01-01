#include "theme.h"
#include "uifont.h"

#include <QDir>
#include <QFileInfo>
#include <QFontDatabase>
#include <QSettings>
#include <QStandardPaths>
#include <QTime>

namespace am {

namespace t = shelf::tokens;

QColor qc(const t::Rgba &c)
{
    return QColor(c.r, c.g, c.b, qRound(c.a * 255));
}

QColor flatten(const QColor &top, const QColor &bottom)
{
    const qreal a = top.alphaF();
    return QColor::fromRgbF(top.redF() * a + bottom.redF() * (1 - a), top.greenF() * a + bottom.greenF() * (1 - a),
                            top.blueF() * a + bottom.blueF() * (1 - a));
}

Theme *Theme::instance()
{
    static Theme *theme = new Theme;
    return theme;
}

bool Theme::darkForMode(const QString &mode, int hour)
{
    const QString m = mode.trimmed().toLower();
    if (m == u"light")
        return false;
    if (m == u"auto")
        return hour < 7 || hour >= 19;
    return true;
}

Theme::Theme()
{
    m_configFile = QStandardPaths::writableLocation(QStandardPaths::GenericConfigLocation) + QStringLiteral("/shelf/shell.conf");
    read();
    // QSettings replaces shell.conf atomically: watch the directory as well as the file
    const QString dir = QFileInfo(m_configFile).absolutePath();
    if (QDir(dir).exists())
        m_watcher.addPath(dir);
    if (QFile::exists(m_configFile))
        m_watcher.addPath(m_configFile);
    auto recheck = [this] {
        if (QFile::exists(m_configFile) && !m_watcher.files().contains(m_configFile))
            m_watcher.addPath(m_configFile);
        const bool was = m_dark;
        read();
        if (was != m_dark)
            Q_EMIT changed();
    };
    connect(&m_watcher, &QFileSystemWatcher::directoryChanged, this, recheck);
    connect(&m_watcher, &QFileSystemWatcher::fileChanged, this, recheck);
}

void Theme::read()
{
    QString mode = qEnvironmentVariable("SHELF_ACTIVITY_MONITOR_APPEARANCE");   // dev/test override
    if (mode.isEmpty())
        mode = QSettings(m_configFile, QSettings::IniFormat).value(QStringLiteral("Appearance/mode"), QStringLiteral("dark")).toString();
    m_dark = darkForMode(mode, QTime::currentTime().hour());

#define AM_PICK(name) qc(m_dark ? t::name##_dark : t::name##_light)
    Colors &c = m_colors;
    c.toolbar = AM_PICK(activityMonitor_toolbar);
    c.content = AM_PICK(activityMonitor_content);
    c.alternateRow = AM_PICK(activityMonitor_alternateRow);
    c.capsule = AM_PICK(activityMonitor_capsule);
    c.capsuleStroke = AM_PICK(activityMonitor_capsuleStroke);
    c.segmentSelected = AM_PICK(activityMonitor_segmentSelected);
    c.columnSeparator = AM_PICK(activityMonitor_columnSeparator);
    c.panelStroke = AM_PICK(activityMonitor_panelStroke);
    c.title = AM_PICK(activityMonitor_title);
    c.subtitle = AM_PICK(activityMonitor_subtitle);
    c.glyph = AM_PICK(activityMonitor_glyph);
    c.glyphDisabled = AM_PICK(activityMonitor_glyphDisabled);
    c.searchText = AM_PICK(activityMonitor_searchText);
    c.headerLine = AM_PICK(activityMonitor_headerLine);
    c.chevron = AM_PICK(activityMonitor_chevron);
    c.panelTitle = AM_PICK(activityMonitor_panelTitle);
    c.rowSelected = AM_PICK(activityMonitor_rowSelected);
    c.rowSelectedInactive = AM_PICK(activityMonitor_rowSelectedInactive);
    c.capsuleEdge = AM_PICK(activityMonitor_capsuleEdge);
    c.capsuleInactive = AM_PICK(activityMonitor_capsuleInactive);
    c.segmentInactive = AM_PICK(activityMonitor_segmentInactive);
    c.textInactive = AM_PICK(activityMonitor_textInactive);
    c.pressureWarning = AM_PICK(activityMonitor_pressureWarning);
    c.pressureCritical = AM_PICK(activityMonitor_pressureCritical);
    c.helperTop = AM_PICK(activityMonitor_helperTop);
    c.helperLeft = AM_PICK(activityMonitor_helperLeft);
    c.helperRight = AM_PICK(activityMonitor_helperRight);
    c.helperEdge = AM_PICK(activityMonitor_helperEdge);
    c.coreBack = AM_PICK(activityMonitor_coreBack);
    c.coreUser = AM_PICK(activityMonitor_coreUser);
    c.coreSystem = AM_PICK(activityMonitor_coreSystem);
    c.coreGpu = AM_PICK(activityMonitor_coreGpu);
    c.meterFrame = AM_PICK(activityMonitor_meterFrame);
    c.meterOff = AM_PICK(activityMonitor_meterOff);
    c.meterOn = AM_PICK(activityMonitor_meterOn);
    c.label = AM_PICK(label_primary);
    c.secondaryLabel = AM_PICK(label_secondary);
    c.tertiaryLabel = AM_PICK(label_tertiary);
    c.separator = AM_PICK(separator);
    c.system = AM_PICK(activityMonitor_system);
    c.user = AM_PICK(activityMonitor_user);
    c.pressure = AM_PICK(activityMonitor_pressure);
    c.dataIn = AM_PICK(activityMonitor_dataIn);
    c.dataOut = AM_PICK(activityMonitor_dataOut);
    c.accent = AM_PICK(accent_presets_blue);
    c.onAccent = Qt::white;
    c.windowOutline = AM_PICK(windowOutline);
    c.windowHighlight = AM_PICK(windowHighlight);
#undef AM_PICK
}

QFont Theme::font(qreal px, QFont::Weight weight) const
{
    // Settings > Appearance > Font, or SF Pro Text (optical text cut) -> SF Pro -> the token fallback (Inter) -> whatever there is
    QFont f;
    f.setFamilies(ShelfKit::UiFont::text(QString::fromLatin1(m::fontText)) + QStringList{QString::fromLatin1(m::fontFamily), QString::fromLatin1(m::fontFallback),
                   QFontDatabase::systemFont(QFontDatabase::GeneralFont).family()});
    f.setPixelSize(qRound(px));   // Shelf maps 1 pt to 1 logical px
    f.setWeight(weight);
    f.setHintingPreference(QFont::PreferNoHinting);   // letters keep their real widths, as in the other apps' rows
    return f;
}

QPalette Theme::palette() const
{
    const Colors &c = m_colors;
    QPalette p;
    for (auto group : {QPalette::Active, QPalette::Inactive, QPalette::Disabled}) {
        p.setColor(group, QPalette::Window, c.content);
        p.setColor(group, QPalette::Base, c.content);
        p.setColor(group, QPalette::AlternateBase, flatten(c.alternateRow, c.content));
        p.setColor(group, QPalette::Button, c.content);
        p.setColor(group, QPalette::WindowText, flatten(c.label, c.content));
        p.setColor(group, QPalette::Text, flatten(c.label, c.content));
        p.setColor(group, QPalette::ButtonText, flatten(c.label, c.content));
        p.setColor(group, QPalette::PlaceholderText, flatten(c.secondaryLabel, c.content));
        p.setColor(group, QPalette::Highlight, group == QPalette::Inactive ? flatten(c.segmentSelected, c.content) : c.accent);
        p.setColor(group, QPalette::HighlightedText, group == QPalette::Inactive ? flatten(c.label, c.content) : c.onAccent);
        p.setColor(group, QPalette::Mid, flatten(c.columnSeparator, c.content));
    }
    p.setColor(QPalette::Disabled, QPalette::Text, flatten(c.tertiaryLabel, c.content));
    p.setColor(QPalette::Disabled, QPalette::WindowText, flatten(c.tertiaryLabel, c.content));
    return p;
}

} // namespace am
