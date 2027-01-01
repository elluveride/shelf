// shelf-phone-link: the PC's end of the phone (docs/phone.md). Runs only while Phone is switched on (Identity::onFile), holds the only
// open port, and gives the phone to Shelf's apps on D-Bus. It opens no window and starts no program.
#include <QCoreApplication>
#include <QDBusConnection>
#include <QFile>

#include <sys/prctl.h>

#include "service.h"

using namespace Qt::StringLiterals;

int main(int argc, char *argv[])
{
    // No core dump (a crash would write texts to the disk), and no other program of the user's looks into its memory
    if (!qEnvironmentVariableIsSet("SHELF_CRASH_TAG"))   // tests want to hear of crashes
        prctl(PR_SET_DUMPABLE, 0);
    QCoreApplication app(argc, argv);
    QCoreApplication::setApplicationName(u"shelf-phone-link"_s);
    if (!QFile::exists(Identity::onFile())) {
        fprintf(stderr, "shelf-phone-link: Phone is switched off\n");
        return 0;
    }
    auto bus = QDBusConnection::sessionBus();
    PhoneService service;
    if (!bus.isConnected() || !bus.registerObject(u"/Phone"_s, &service, QDBusConnection::ExportScriptableContents) || !bus.registerService(u"org.shelf.Phone1"_s)) {
        fprintf(stderr, "shelf-phone-link: no session bus, or it runs already\n");
        return 3;
    }
    if (!service.start()) {
        fprintf(stderr, "shelf-phone-link: its folder can't be read or written\n");
        return 4;
    }
    return app.exec();
}
