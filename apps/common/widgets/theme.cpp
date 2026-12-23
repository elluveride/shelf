#include "theme.h"

#include <QGuiApplication>
#include <QMenu>
#include <QPalette>
#include <QStyleHints>

using namespace Qt::StringLiterals;

namespace shelfui {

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

QString scrollBarCss()
{
    QColor handle = theme().label;
    handle.setAlphaF(0.35f);
    return u"QScrollBar:vertical { background: transparent; width: 10px; margin: 0; border: none; }"
            "QScrollBar:horizontal { background: transparent; height: 10px; margin: 0; border: none; }"
            "QScrollBar::handle { background: %1; border-radius: 3px; margin: 2px; }"
            "QScrollBar::handle:vertical { min-height: 24px; } QScrollBar::handle:horizontal { min-width: 24px; }"
            "QScrollBar::add-line, QScrollBar::sub-line { width: 0; height: 0; border: none; background: none; }"
            "QScrollBar::add-page, QScrollBar::sub-page { background: none; }"
            "QAbstractScrollArea::corner { background: transparent; }"_s.arg(handle.name(QColor::HexArgb));
}

void styleMenu(QMenu *menu)
{
    menu->setWindowFlag(Qt::FramelessWindowHint);
    menu->setWindowFlag(Qt::NoDropShadowWindowHint);
    menu->setAttribute(Qt::WA_TranslucentBackground);
    menu->setFont(uiFont(13, QFont::Normal));
    const auto apply = [menu] {
        const Theme &th = theme();
        const auto c = [](const QColor &x) { return x.name(QColor::HexArgb); };
        menu->setStyleSheet(u"QMenu { background: %1; border: 1px solid %2; border-radius: %3px; padding: 5px; color: %4; }"
                             "QMenu::item { padding: 3px 24px 3px 20px; border-radius: 5px; }"
                             "QMenu::item:selected { background: %5; color: white; }"
                             "QMenu::item:disabled { color: %6; background: transparent; }"
                             "QMenu::separator { height: 1px; margin: 5px 10px; background: %2; }"_s
                                .arg(c(th.dark ? QColor(qc(t::portalDialog_background_dark)) : QColor(qc(t::portalDialog_background_light))), c(th.separator))
                                .arg(int(t::menuRadius))
                                .arg(c(th.label), c(th.accent), c(th.tertiaryLabel)));
    };
    QObject::connect(menu, &QMenu::aboutToShow, menu, apply);
}

QMenu *newMenu(QWidget *parent, const QString &title)
{
    auto *m = new QMenu(title, parent);
    styleMenu(m);
    return m;
}

QList<QKeySequence> cmd(const QString &key)
{
    return {QKeySequence(u"Ctrl+"_s + key), QKeySequence(u"Meta+"_s + key)};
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

} // namespace shelfui
