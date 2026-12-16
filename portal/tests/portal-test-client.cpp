// A stand-in app for portal tests: a plain window that asks for a file through Qt's xdg-desktop-portal platform
// theme (QT_QPA_PLATFORMTHEME=xdgdesktopportal), i.e. the same path Flatpak/Qt/GTK apps take: the app exports its
// window over xdg-foreign, calls org.freedesktop.portal.FileChooser, and the Shelf backend answers.
//   portal-test-client open|open-multiple|folder|save [--delay ms]
// Prints "selected: <files>" (or "cancelled") and quits.
#include <QApplication>
#include <QFileDialog>
#include <QLabel>
#include <QTimer>
#include <QVBoxLayout>
#include <cstdio>

int main(int argc, char *argv[])
{
    QApplication app(argc, argv);
    QApplication::setApplicationName(QStringLiteral("portal-test-client"));
    QApplication::setDesktopFileName(QStringLiteral("org.shelf.portaltest"));
    const QString mode = argc > 1 ? QString::fromLocal8Bit(argv[1]) : QStringLiteral("open");
    int delay = 1500;
    for (int i = 2; i + 1 < argc; ++i)
        if (qstrcmp(argv[i], "--delay") == 0)
            delay = QString::fromLocal8Bit(argv[i + 1]).toInt();

    QWidget w;
    w.setWindowTitle(QStringLiteral("Untitled \u2014 TextEdit"));
    auto *l = new QVBoxLayout(&w);
    l->addWidget(new QLabel(QStringLiteral("Portal test app: the panel should sit on this window")));
    w.resize(900, 560);
    w.show();

    QTimer::singleShot(delay, &w, [&] {
        QStringList files;
        const QString dir = qEnvironmentVariable("PORTAL_TEST_DIR");   // start folder (current_folder)
        const QString filters = QStringLiteral("Images (*.png *.jpg);;Text (*.txt);;All Files (*)");
        if (mode == QLatin1String("save")) {
            const QString f = QFileDialog::getSaveFileName(&w, QStringLiteral("Export"),
                                                         (dir.isEmpty() ? QString() : dir + u'/') + qEnvironmentVariable("PORTAL_TEST_NAME", QStringLiteral("Untitled.png")), filters);
            if (!f.isEmpty())
                files << f;
        } else if (mode == QLatin1String("folder")) {
            const QString f = QFileDialog::getExistingDirectory(&w, QStringLiteral("Choose a Folder"), dir);
            if (!f.isEmpty())
                files << f;
        } else if (mode == QLatin1String("open-multiple")) {
            files = QFileDialog::getOpenFileNames(&w, QStringLiteral("Open"), dir, filters);
        } else {
            const QString f = QFileDialog::getOpenFileName(&w, QStringLiteral("Open"), dir, filters);
            if (!f.isEmpty())
                files << f;
        }
        std::fprintf(stdout, files.isEmpty() ? "cancelled\n" : "selected: %s\n", qPrintable(files.join(u' ')));
        std::fflush(stdout);
        QTimer::singleShot(0, &app, &QApplication::quit);
    });
    return app.exec();
}
