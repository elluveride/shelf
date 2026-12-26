// shelf-textedit: Shelf's TextEdit. `shelf-textedit [file...]`; one process per session, a second launch hands its files
// to the first over D-Bus (org.shelf.TextEdit).
#include "alert.h"
#include "app.h"
#include "document.h"
#include "safesave.h"
#include "theme.h"
#include "widgetaccess.h"

#include <QApplication>
#include <QDBusConnection>
#include <QDBusMessage>
#include <QDir>
#include <QFileInfo>
#include <QLockFile>
#include <QUrl>

using namespace Qt::StringLiterals;

int main(int argc, char **argv)
{
    QApplication app(argc, argv);
    shelfui::installWidgetAccess();
    QApplication::setApplicationName(u"shelf-textedit"_s);
    QApplication::setApplicationDisplayName({});   // Qt would append it to every title
    QGuiApplication::setDesktopFileName(u"org.shelf.textedit"_s);
    shelfui::Alert::setAppIcon(u"textedit"_s, u"shelf-textedit"_s);
    shelfui::setDarkTheme(shelfui::systemPrefersDark());

    QStringList files;
    for (const QString &arg : QCoreApplication::arguments().mid(1)) {
        if (arg == u"--") continue;
        if (arg.startsWith(u"--")) continue;
        const QUrl url(arg);
        files.append(url.isLocalFile() ? url.toLocalFile() : QFileInfo(QDir::current(), arg).absoluteFilePath());
    }
    auto bus = QDBusConnection::sessionBus();
    const QString name = u"org.shelf.TextEdit"_s;
    App textedit;
    if (bus.isConnected()) {
        bus.registerObject(u"/TextEdit"_s, &textedit, QDBusConnection::ExportScriptableSlots);
        if (!bus.registerService(name)) {
            auto msg = QDBusMessage::createMethodCall(name, u"/TextEdit"_s, name, u"Open"_s);
            msg << files << qEnvironmentVariable("XDG_ACTIVATION_TOKEN");
            // never lose the request to a hung instance: then this one opens the files itself
            if (bus.call(msg, QDBus::Block, 5000).type() == QDBusMessage::ReplyMessage) return 0;
        }
    }
    // without a bus two processes can run: only one of them may take over what a crash left
    QDir().mkpath(Document::stateDir());
    QLockFile lock(Document::stateDir() + u"/lock"_s);
    lock.setStaleLockTime(0);
    SafeSave::finishInterrupted(Document::stateDir() + u"/backup"_s);   // before anything opens the file
    if (lock.tryLock(0)) textedit.restore();
    for (const QString &f : std::as_const(files)) textedit.openPath(f);
    if (files.isEmpty() && textedit.windows().isEmpty()) textedit.newWindow();
    return app.exec();
}
