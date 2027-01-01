// shelf-activity-monitor: Shelf's Activity Monitor (macOS 27 look) over Linux /proc. See mainwindow.h for the
// window, sampler.h for where the numbers come from.
#include "mainwindow.h"
#include "sampler.h"
#include "theme.h"
#include "uifont.h"
#include "windowshadow.h"
#include "widgetaccess.h"

#include <QApplication>
#include <QWindow>

namespace shelfui { void setDarkTheme(bool dark); void followFont(); }   // the shared widgets' (accent popover); its theme.h has the name of ours

int main(int argc, char **argv)
{
    QApplication app(argc, argv);
    shelfui::installWidgetAccess();
    QApplication::setApplicationName(QStringLiteral("shelf-activity-monitor"));
    QGuiApplication::setDesktopFileName(QStringLiteral("org.shelf.activitymonitor"));
    QApplication::setStyle(QStringLiteral("Fusion"));   // neutral base; every visible control is drawn from tokens
    QApplication::setFont(am::Theme::instance()->font(am::metrics::textSize));

    const auto dark = [] { shelfui::setDarkTheme(am::Theme::instance()->dark()); };
    dark();
    QObject::connect(am::Theme::instance(), &am::Theme::changed, &app, dark);
    shelfui::followFont();
    QObject::connect(ShelfKit::UiFont::instance(), &ShelfKit::UiFont::changed, am::Theme::instance(), &am::Theme::changed);   // the labels' places

    Sampler sampler;
    am::MainWindow window(&sampler);
    window.winId();
    am::installWindowShadow(window.windowHandle(), shelf::tokens::windowRadius);
    window.show();
    sampler.start(sampler.interval());   // View > Update Frequency, 5 s unless changed
    return app.exec();
}
