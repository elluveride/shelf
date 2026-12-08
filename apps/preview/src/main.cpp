// shelf-preview: Shelf's Preview (images and PDFs, Markup). `shelf-preview [file]` opens the file.
#include "launch.h"
#include "previewwindow.h"

#include <QApplication>

using namespace Qt::StringLiterals;

int main(int argc, char **argv)
{
    QApplication app(argc, argv);
    QApplication::setApplicationName(u"shelf-preview"_s);
    QApplication::setApplicationDisplayName(u"Preview"_s);
    QGuiApplication::setDesktopFileName(u"org.shelf.preview"_s);
    PreviewWindow window;
    window.show();
    openFromArguments(window, QCoreApplication::arguments());
    return app.exec();
}
