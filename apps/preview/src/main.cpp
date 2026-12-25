// shelf-preview: Shelf's Preview (images and PDFs, Markup). `shelf-preview [file]` opens the file.
#include "launch.h"
#include "previewwindow.h"
#include "widgetaccess.h"

#include <QApplication>

using namespace Qt::StringLiterals;

int main(int argc, char **argv)
{
    QApplication app(argc, argv);
    shelfui::installWidgetAccess();
    QApplication::setApplicationName(u"shelf-preview"_s);
    QApplication::setApplicationDisplayName(u"Preview"_s);
    QGuiApplication::setDesktopFileName(u"org.shelf.preview"_s);
    PreviewWindow window;
    // like macOS: a file that can't be opened brings only the alert (the app quits with it), not an empty window
    if (openFromArguments(window, QCoreApplication::arguments()))
        window.show();
    return app.exec();
}
