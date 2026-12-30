#include "theme.h"
#include "uifont.h"

#include <QApplication>
#include <QEvent>
#include <QWidget>
#include <QMenu>
#include <QResizeEvent>
#include <QPalette>
#include <QSettings>
#include <QStandardPaths>
#include <QStyleHints>

#include <optional>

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
    th.title = PV(finder_title);                   // 77 77 77 in Finder's and Preview's stills
    th.label = PV(label_primary);
    th.secondaryLabel = PV(label_secondary);
    th.tertiaryLabel = PV(label_tertiary);
    th.separator = PV(separator);
    th.accent = PV(accent_presets_blue);
    th.handle = PV(preview_selectionHandle);
    th.accentInactive = PV(control_accentInactive);
    {
        const QString name = QSettings(QStandardPaths::writableLocation(QStandardPaths::GenericConfigLocation) + u"/shelf/shell.conf"_s, QSettings::IniFormat)
                                 .value("Appearance/highlight").toString();
        const std::pair<const char *, QColor> colors[] = {
            {"purple", PV(accent_presets_purple)}, {"pink", PV(accent_presets_pink)}, {"red", PV(accent_presets_red)}, {"orange", PV(accent_presets_orange)},
            {"yellow", PV(accent_presets_yellow)}, {"green", PV(accent_presets_green)}, {"graphite", PV(accent_presets_graphite)}, {"thisMac", PV(accent_presets_thisMac)}};
        th.highlight = th.accent;
        for (const auto &[key, color] : colors)
            if (name == QLatin1StringView(key))
                th.highlight = color;
        th.highlight.setAlphaF(float(dark ? t::textHighlight_darkAlpha : t::textHighlight_lightAlpha));
    }
    th.searchField = PV(settings_searchField);
    th.searchStroke = PV(settings_searchStroke);
    return th;
}
#undef PV

// Without the KDE platform theme (a shell or service with neither XDG_CURRENT_DESKTOP nor QT_QPA_PLATFORMTHEME) Qt says "light"
// whatever the desktop looks like, and TextEdit showed a white page on a dark desktop. The colours are in kdeglobals then.
static std::optional<bool> darkInSettings()
{
    const QString theme = qEnvironmentVariable("QT_QPA_PLATFORMTHEME");
    if (theme == u"kde" || (theme.isEmpty() && qEnvironmentVariable("XDG_CURRENT_DESKTOP").split(u':').contains(u"KDE"_s)))
        return {};
    for (const QString &file : QStandardPaths::locateAll(QStandardPaths::GenericConfigLocation, u"kdeglobals"_s)) {   // the user's first
        const QStringList rgb = QSettings(file, QSettings::IniFormat).value(u"Colors:Window/BackgroundNormal"_s).toStringList();
        if (rgb.size() >= 3)
            return QColor(rgb.at(0).toInt(), rgb.at(1).toInt(), rgb.at(2).toInt()).lightness() < 128;
    }
    return {};
}

bool systemPrefersDark()
{
    if (const auto dark = darkInSettings())
        return *dark;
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

static QStringList uiFamilies() { return ShelfKit::UiFont::text(QString::fromLatin1(t::fontFamilyText)) + QStringList{QFont().defaultFamily()}; }

// Settings > Appearance > Font while the app runs: every widget that was given the old font gets the new one, and each window lays
// itself out again. What is painted with uiFont() takes it with the repaint.
void followFont()
{
    static bool following = false;
    if (std::exchange(following, true))
        return;
    QObject::connect(ShelfKit::UiFont::instance(), &ShelfKit::UiFont::changed, qApp, [was = uiFamilies()]() mutable {
        const QString old = std::exchange(was, uiFamilies()).constFirst();
        const auto renew = [&](QFont f, auto set) {
            if (f.families().value(0) != old || old == was.constFirst())
                return;
            f.setFamilies(was);
            set(f);
        };
        renew(QApplication::font(), [](const QFont &f) { QApplication::setFont(f); });
        const QWidgetList all = QApplication::allWidgets();
        for (QWidget *w : all)
            if (w->testAttribute(Qt::WA_SetFont))
                renew(w->font(), [w](const QFont &f) { w->setFont(f); });
        for (QWidget *w : all) {
            w->updateGeometry();
            QResizeEvent same(w->size(), w->size());
            QCoreApplication::sendEvent(w, &same);
            w->update();
        }
    });
}

QFont uiFont(qreal pointSize, int weight)
{
    followFont();
    QFont f;
    f.setFamilies(uiFamilies());
    f.setPixelSize(qRound(pointSize));
    f.setWeight(QFont::Weight(weight));
    return f;
}

// Qt repaints on activation only what looks different by its palette, and these colours aren't in one
class Repaint : public QObject
{
public:
    using QObject::QObject;
    bool eventFilter(QObject *o, QEvent *e) override
    {
        if (e->type() == QEvent::WindowActivate || e->type() == QEvent::WindowDeactivate)
            static_cast<QWidget *>(o)->update();
        return false;
    }
};

bool inFront(QWidget *w)
{
    static Repaint *repaint = new Repaint(qApp);
    if (!w->property("shelfRepaints").toBool()) {
        w->setProperty("shelfRepaints", true);
        w->installEventFilter(repaint);
    }
    return w->isActiveWindow();
}

QColor accentIn(QWidget *w) { return inFront(w) ? theme().accent : theme().accentInactive; }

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
