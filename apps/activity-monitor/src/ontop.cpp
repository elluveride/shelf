#include "ontop.h"

#include <QCoreApplication>
#include <QDBusConnection>
#include <QDBusMessage>
#include <QDBusPendingCallWatcher>
#include <QDBusPendingReply>
#include <QDir>
#include <QFile>
#include <QJsonArray>
#include <QJsonDocument>
#include <QStandardPaths>
#include <QTemporaryFile>

using namespace Qt::StringLiterals;

namespace am {

void keepOnTop(const QStringList &titles, bool on)
{
    auto bus = QDBusConnection::sessionBus();
    const QString folder = QStandardPaths::writableLocation(QStandardPaths::RuntimeLocation);
    if (!bus.isConnected() || folder.isEmpty())
        return;
    auto *file = new QTemporaryFile(folder + u"/shelf-activity-XXXXXX.js"_s, qApp);   // readable for this user only
    if (!file->open()) {
        delete file;
        return;
    }
    const QByteArray names = QJsonDocument(QJsonArray::fromStringList(titles)).toJson(QJsonDocument::Compact);
    file->write("const titles = " + names + ";\nfor (const w of workspace.windowList())\n    if (w.pid === " + QByteArray::number(QCoreApplication::applicationPid())
                + " && titles.includes(w.caption)) w.keepAbove = " + (on ? "true" : "false") + ";\n");
    file->close();
    const QString service = u"org.kde.KWin"_s, interface = u"org.kde.kwin.Scripting"_s, name = QFile(file->fileName()).fileName();
    auto load = QDBusMessage::createMethodCall(service, u"/Scripting"_s, interface, u"loadScript"_s);
    load.setAutoStartService(false);
    load << file->fileName() << name;
    auto *w = new QDBusPendingCallWatcher(bus.asyncCall(load), file);
    QObject::connect(w, &QDBusPendingCallWatcher::finished, file, [=] {
        const QDBusPendingReply<int> id = *w;
        if (id.isError() || id.value() < 0) {
            file->deleteLater();
            return;
        }
        auto bus = QDBusConnection::sessionBus();
        auto *ran = new QDBusPendingCallWatcher(
            bus.asyncCall(QDBusMessage::createMethodCall(service, u"/Scripting/Script%1"_s.arg(id.value()), u"org.kde.kwin.Script"_s, u"run"_s)), file);
        QObject::connect(ran, &QDBusPendingCallWatcher::finished, file, [=] {
            auto unload = QDBusMessage::createMethodCall(service, u"/Scripting"_s, interface, u"unloadScript"_s);
            unload << name;
            QDBusConnection::sessionBus().asyncCall(unload);
            file->deleteLater();
        });
    });
}

} // namespace am
