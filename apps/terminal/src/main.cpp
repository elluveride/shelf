// shelf-terminal: Shelf's Terminal (IDEA.md 6.6), a macOS Terminal.app look-alike on Konsole's terminal part.
//   shelf-terminal [--workdir DIR] [-e COMMAND [ARGS...]]
#include "profile.h"
#include "terminalview.h"
#include "terminalwindow.h"
#include "widgetaccess.h"

#include <QApplication>
#include <QCommandLineParser>

int main(int argc, char **argv)
{
    // Everything after -e is the command (Konsole/xterm convention, used for Terminal=true .desktop apps).
    QStringList command;
    int qtArgc = argc;
    for (int i = 1; i < argc; ++i)
        if (qstrcmp(argv[i], "-e") == 0 || qstrcmp(argv[i], "--execute") == 0) {
            for (int j = i + 1; j < argc; ++j)
                command << QString::fromLocal8Bit(argv[j]);
            qtArgc = i;
            break;
        }

    QApplication app(qtArgc, argv);
    shelfui::installWidgetAccess();
    QApplication::setApplicationName(QStringLiteral("shelf-terminal"));
    QApplication::setOrganizationName(QStringLiteral("Shelf"));
    QApplication::setApplicationVersion(QStringLiteral(SHELF_VERSION));
    // Wayland app_id / X11 WM class: matches org.shelf.terminal.desktop and keyd's [org-shelf-terminal] section.
    // No applicationDisplayName: Qt would append " — Terminal" to every window title.
    QGuiApplication::setDesktopFileName(QStringLiteral("org.shelf.terminal"));

    QCommandLineParser parser;
    parser.setApplicationDescription(QStringLiteral("Shelf Terminal"));
    parser.addHelpOption();
    parser.addVersionOption();
    QCommandLineOption workdir({QStringLiteral("w"), QStringLiteral("workdir")}, QStringLiteral("Start in DIR."), QStringLiteral("DIR"));
    parser.addOption(workdir);
    QCommandLineOption profile({QStringLiteral("p"), QStringLiteral("profile")}, QStringLiteral("Use the profile NAME."), QStringLiteral("NAME"));
    parser.addOption(profile);
    parser.addOption(QCommandLineOption({QStringLiteral("e"), QStringLiteral("execute")}, QStringLiteral("Run COMMAND [ARGS...] instead of the shell (must be last).")));
    parser.process(app);

    Profile::instance();
    TerminalWindow *w = TerminalWindow::open(parser.value(workdir), command, parser.value(profile));
    if (!w->current() || !w->current()->isValid())
        return 1;   // no konsolepart: TerminalView already said so on stderr
    return app.exec();
}
