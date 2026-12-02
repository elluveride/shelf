// shelf-terminal: Shelf's Terminal (IDEA.md 6.6), a macOS Terminal.app look-alike on qtermwidget.
//   shelf-terminal [--workdir DIR] [-e COMMAND [ARGS...]]
#include "profile.h"
#include "terminalwindow.h"

#include <QApplication>
#include <QCommandLineParser>
#include <QFontDatabase>
#include <QStandardPaths>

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
    QApplication::setApplicationName(QStringLiteral("shelf-terminal"));
    QApplication::setOrganizationName(QStringLiteral("Shelf"));
    QApplication::setApplicationVersion(QStringLiteral(SHELF_VERSION));
    // Wayland app_id / X11 WM class: matches org.shelf.terminal.desktop and keyd's [org-shelf-terminal] section.
    // No applicationDisplayName: Qt would append " — Terminal" to every window title.
    QGuiApplication::setDesktopFileName(QStringLiteral("org.shelf.terminal"));

    // Seamless block elements (tools/gen-blockfont.py): Profile::terminalFont() puts this family right after the
    // terminal font, so fastfetch logos and TUI bars tile without seams, as in Terminal.app (which draws them itself).
    const QString blocks = QStandardPaths::locate(QStandardPaths::GenericDataLocation,
                                                  QStringLiteral("shelf-terminal/ShelfTerminalBlocks.ttf"));
    if (!blocks.isEmpty())
        QFontDatabase::addApplicationFont(blocks);

    QCommandLineParser parser;
    parser.setApplicationDescription(QStringLiteral("Shelf Terminal"));
    parser.addHelpOption();
    parser.addVersionOption();
    QCommandLineOption workdir({QStringLiteral("w"), QStringLiteral("workdir")}, QStringLiteral("Start in DIR."), QStringLiteral("DIR"));
    parser.addOption(workdir);
    parser.addOption(QCommandLineOption({QStringLiteral("e"), QStringLiteral("execute")}, QStringLiteral("Run COMMAND [ARGS...] instead of the shell (must be last).")));
    parser.process(app);

    Profile::instance();
    TerminalWindow::open(parser.value(workdir), command);
    return app.exec();
}
