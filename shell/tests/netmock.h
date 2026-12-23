#pragma once
// Helpers for tests against tools/dev/netmock (run under tools/dev/netmock/private-system-bus.sh): start a mock
// service on the private stand-in system bus and read back what it was called with.
#include <QDBusConnection>
#include <QDBusConnectionInterface>
#include <QDBusMessage>
#include <QDir>
#include <QFile>
#include <QJsonArray>
#include <QJsonDocument>
#include <QJsonObject>
#include <QProcess>
#include <QTest>
#include <QThread>

namespace netmock {

// true when DBUS_SYSTEM_BUS_ADDRESS is the private bus private-system-bus.sh made (never the real one)
inline bool onPrivateSystemBus()
{
    const QByteArray addr = qgetenv("DBUS_SYSTEM_BUS_ADDRESS");
    return !addr.isEmpty() && addr == qgetenv("NETMOCK_PRIVATE_SYSTEM_BUS") && !addr.contains("/run/dbus/");
}

// starts `python3 $NETMOCK_DIR/<script> --ready F [args]` and waits for it to own its name
inline QProcess *start(const QString &script, const QStringList &args = {}, QObject *parent = nullptr)
{
    const QString dir = qEnvironmentVariable("NETMOCK_DIR");
    const QString ready = QDir::temp().filePath(script + QString::number(QCoreApplication::applicationPid())
                                                + QStringLiteral(".ready"));
    QFile::remove(ready);
    auto *p = new QProcess(parent);
    p->setProcessChannelMode(QProcess::ForwardedChannels);
    p->start(QStringLiteral("python3"), QStringList{dir + u'/' + script, QStringLiteral("--ready"), ready} + args);
    for (int i = 0; i < 100 && !QFile::exists(ready); ++i)
        QTest::qWait(50);
    QFile::remove(ready);
    return p;
}

inline void stop(QProcess *p)
{
    if (!p)
        return;
    p->terminate();
    if (!p->waitForFinished(3000))
        p->kill();
    p->waitForFinished(1000);
    delete p;
}

inline QJsonValue control(const QString &service, const QString &method, const QVariantList &args = {},
                          QDBusConnection bus = QDBusConnection::systemBus())
{
    QDBusMessage m = QDBusMessage::createMethodCall(service, QStringLiteral("/org/shelf/NetMock"),
                                                    QStringLiteral("org.shelf.NetMock"), method);
    m.setArguments(args);
    const QDBusMessage r = bus.call(m, QDBus::Block, 60000);
    if (r.type() != QDBusMessage::ReplyMessage || r.arguments().isEmpty())
        return {};
    const QJsonDocument d = QJsonDocument::fromJson(r.arguments().first().toString().toUtf8());
    return d.isArray() ? QJsonValue(d.array()) : QJsonValue(d.object());
}

// the calls the mock received with this member name, oldest first
inline QJsonArray calls(const QString &service, const QString &member,
                        QDBusConnection bus = QDBusConnection::systemBus())
{
    QJsonArray out;
    for (const QJsonValue &c : control(service, QStringLiteral("Calls"), {}, bus).toArray())
        if (c[u"member"].toString() == member)
            out << c;
    return out;
}

}
