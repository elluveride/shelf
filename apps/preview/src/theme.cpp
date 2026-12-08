#include "theme.h"

#include <QGuiApplication>
#include <QPalette>
#include <QStyleHints>

using namespace Qt::StringLiterals;

namespace preview {

#define PV(name) (dark ? qc(t::name##_dark) : qc(t::name##_light))
Theme makeTheme(bool dark)
{
    Theme th;
    th.dark = dark;
    th.sidebar = PV(preview_sidebar);
    th.toolbar = PV(preview_toolbar);
    th.canvas = PV(preview_canvas);
    th.thumbSelection = PV(preview_thumbSelection);
    th.thumbSelectionLabel = PV(preview_thumbSelectionLabel);
    th.thumbShadow = PV(preview_thumbShadow);
    th.capsule = PV(preview_capsule);
    th.capsuleStroke = PV(preview_capsuleStroke);
    th.capsuleDivider = PV(preview_capsuleDivider);
    th.capsuleActive = PV(preview_capsuleActive);
    th.glyph = PV(preview_glyph);
    th.label = PV(label_primary);
    th.secondaryLabel = PV(label_secondary);
    th.tertiaryLabel = PV(label_tertiary);
    th.separator = PV(separator);
    th.accent = PV(accent_presets_blue);
    th.handle = PV(preview_selectionHandle);
    th.searchField = PV(settings_searchField);
    th.searchStroke = PV(settings_searchStroke);
    return th;
}
#undef PV

bool systemPrefersDark()
{
    const auto scheme = QGuiApplication::styleHints()->colorScheme();
    if (scheme != Qt::ColorScheme::Unknown)
        return scheme == Qt::ColorScheme::Dark;
    return QGuiApplication::palette().color(QPalette::Window).lightness() < 128;
}

static Theme &current()
{
    static Theme th = makeTheme(false);
    return th;
}

const Theme &theme() { return current(); }
void setDarkTheme(bool dark) { current() = makeTheme(dark); }

QFont uiFont(qreal pointSize, int weight)
{
    QFont f;
    f.setFamilies({QString::fromLatin1(t::fontFamilyText), f.defaultFamily()});
    f.setPixelSize(qRound(pointSize));
    f.setWeight(QFont::Weight(weight));
    return f;
}

QVector<NamedColor> markupPalette()
{
    QVector<NamedColor> out{
        {u"Red"_s, qc(t::accent_presets_red_light)},       {u"Orange"_s, qc(t::accent_presets_orange_light)},
        {u"Yellow"_s, qc(t::accent_presets_yellow_light)}, {u"Green"_s, qc(t::accent_presets_green_light)},
        {u"Blue"_s, qc(t::accent_presets_blue_light)},     {u"Purple"_s, qc(t::accent_presets_purple_light)},
        {u"Pink"_s, qc(t::accent_presets_pink_light)},     {u"Gray"_s, qc(t::accent_presets_graphite_light)},
    };
    QColor black = qc(t::label_primary_light);
    black.setAlpha(255);
    out.append({u"Black"_s, black});
    out.append({u"White"_s, qc(t::titlebar_light)});
    return out;
}

QVector<NamedColor> highlightPalette()
{
    return {{u"Yellow"_s, qc(t::accent_presets_yellow_light)}, {u"Green"_s, qc(t::accent_presets_green_light)},
            {u"Blue"_s, qc(t::accent_presets_blue_light)},     {u"Pink"_s, qc(t::accent_presets_pink_light)},
            {u"Purple"_s, qc(t::accent_presets_purple_light)}};
}

} // namespace preview
