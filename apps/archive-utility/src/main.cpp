// shelf-archive-utility: expands archives beside themselves.
//   shelf-archive-utility [archive...]               without one: choose in a panel
//   shelf-archive-utility --compress --dir DIR items...
// Prints "made\t<file URL>" for each thing it made (Finder selects it, and can undo it).
#include "alert.h"
#include "archivewindow.h"
#include "theme.h"
#include "widgetaccess.h"

#include <QApplication>
#include <QCommandLineParser>
#include <QDir>
#include <QFileDialog>
#include <QFileInfo>
#include <QSocketNotifier>
#include <QStandardPaths>
#include <QStyleHints>
#include <QUrl>

#include <csignal>
#include <cstdio>
#include <sys/eventfd.h>
#include <unistd.h>

using namespace Qt::StringLiterals;

static int s_signal = -1;

int main(int argc, char **argv)
{
    std::signal(SIGPIPE, SIG_IGN);   // Finder may be gone before we are done
    QApplication app(argc, argv);
    shelfui::installWidgetAccess();
    QApplication::setApplicationName(u"shelf-archive-utility"_s);
    QApplication::setApplicationDisplayName({});
    QGuiApplication::setDesktopFileName(u"org.shelf.archiveutility"_s);
    QApplication::setQuitOnLastWindowClosed(false);
    shelfui::Alert::setAppIcon(u"archive-utility"_s, u"shelf-archive-utility"_s);
    shelfui::setDarkTheme(shelfui::systemPrefersDark());
    QObject::connect(QGuiApplication::styleHints(), &QStyleHints::colorSchemeChanged, &app, [] { shelfui::setDarkTheme(shelfui::systemPrefersDark()); });

    QCommandLineParser parser;
    parser.addHelpOption();
    const QCommandLineOption compress(u"compress"_s, u"Make a zip of the items."_s), dir(u"dir"_s, u"Where the zip goes."_s, u"DIR"_s);
    parser.addOptions({compress, dir});
    parser.addPositionalArgument(u"items"_s, u"Archives, or what to compress."_s);
    parser.process(app);
    QStringList items;
    for (const QString &a : parser.positionalArguments()) {
        const QUrl url(a);
        items << (url.isLocalFile() ? url.toLocalFile() : QFileInfo(QDir::current(), a).absoluteFilePath());
    }
    if (items.isEmpty()) {
        items = QFileDialog::getOpenFileNames(nullptr, QObject::tr("Choose an archive to expand"), QStandardPaths::writableLocation(QStandardPaths::DownloadLocation));
        if (items.isEmpty()) return 0;
    }

    ArchiveWindow w;
    QObject::connect(&w, &ArchiveWindow::made, &app, [](const QString &path) {
        std::printf("made\t%s\n", QUrl::fromLocalFile(path).toEncoded().constData());   // encoded: a name can hold a line break
        std::fflush(stdout);
    });
    QObject::connect(&w, &ArchiveWindow::finished, &app, [&] { app.exit(w.failed() ? 1 : 0); }, Qt::QueuedConnection);
    // logging out: stop and leave nothing half done
    s_signal = ::eventfd(0, EFD_CLOEXEC | EFD_NONBLOCK);
    QSocketNotifier stop(s_signal, QSocketNotifier::Read);
    QObject::connect(&stop, &QSocketNotifier::activated, &app, [&] { stop.setEnabled(false); app.exit(1); });
    for (const int sig : {SIGTERM, SIGINT, SIGHUP})
        std::signal(sig, [](int) { const eventfd_t one = 1; (void)!::write(s_signal, &one, sizeof one); });

    if (parser.isSet(compress)) w.compress(items, parser.isSet(dir) ? QDir(parser.value(dir)).absolutePath() : QFileInfo(items.first()).absolutePath());
    else w.expand(items);
    return app.exec();
}
