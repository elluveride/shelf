// shelf-keyd-appd: tells keyd which app is in front, so Cmd+C copies in a terminal instead of interrupting it.
//
// keyd's own keyd-application-mapper needs the user in the "keyd" group, and that group is as good as root (a binding
// may be `command(...)`, which keyd runs as root). This service holds that access instead. It runs on the system bus
// (org.shelf.KeydApps1, started on demand) and takes one thing from the session, the front app's id, which it only
// compares with the globs in the root-owned /usr/share/shelf/keyd/apps.conf: no caller can supply a binding.
// When the shell that set the app leaves the bus (logout, crash) the plain layout comes back.
#include "appmap.h"

#include <QCoreApplication>
#include <QDBusConnection>
#include <QDBusMessage>
#include <QDBusContext>
#include <QDBusServiceWatcher>
#include <QFile>
#include <QProcess>

class KeydApps : public QObject, protected QDBusContext
{
    Q_OBJECT
    Q_CLASSINFO("D-Bus Interface", "org.shelf.KeydApps1")
public:
    KeydApps(AppMap map, QString keyd, QObject *parent)
        : QObject(parent), m_map(std::move(map)), m_keyd(std::move(keyd))
    {
        m_watch.setWatchMode(QDBusServiceWatcher::WatchForUnregistration);
        connect(&m_watch, &QDBusServiceWatcher::serviceUnregistered, this, [this](const QString &name) {
            m_watch.removeWatchedService(name);
            if (name == m_client) {
                m_client.clear();
                apply({});
            }
        });
    }
    void watchOn(const QDBusConnection &bus) { m_watch.setConnection(bus); }

public Q_SLOTS:
    Q_SCRIPTABLE void SetActiveApp(const QString &appId)
    {
        if (appId.size() > 256)
            return;
        if (calledFromDBus() && message().service() != m_client) {
            m_client = message().service();
            m_watch.addWatchedService(m_client);
        }
        apply(m_map.bindingsFor(appId));
    }

private:
    void apply(const QStringList &bindings)
    {
        if (bindings == m_applied)
            return;   // most app switches change nothing
        m_applied = bindings;
        QProcess p;
        p.setStandardInputFile(QProcess::nullDevice());
        p.start(m_keyd, QStringList{QStringLiteral("bind"), QStringLiteral("reset")} + bindings);
        if (!p.waitForFinished(2000) || p.exitCode() != 0) {
            qWarning("keyd bind failed: %s", p.readAllStandardError().trimmed().constData());
            m_applied = {QStringLiteral("?")};   // try again on the next switch
        }
    }
    AppMap m_map;
    QString m_keyd, m_client;
    QStringList m_applied{QStringLiteral("?")};
    QDBusServiceWatcher m_watch;
};

int main(int argc, char **argv)
{
    QCoreApplication app(argc, argv);
    // SHELF_KEYD_*: tests only (private bus, fake keyd). The unit starts it with a clean environment.
    QFile conf(qEnvironmentVariable("SHELF_KEYD_APPS", QStringLiteral("/usr/share/shelf/keyd/apps.conf")));
    if (!conf.open(QIODevice::ReadOnly)) {
        qCritical("cannot read %s", qPrintable(conf.fileName()));
        return 1;
    }
    KeydApps service(AppMap::parse(QString::fromUtf8(conf.readAll())),
                     qEnvironmentVariable("SHELF_KEYD_BIN", QStringLiteral("/usr/bin/keyd")), &app);
    auto bus = QDBusConnection::systemBus();
    service.watchOn(bus);
    if (!bus.registerObject(QStringLiteral("/KeydApps1"), &service, QDBusConnection::ExportScriptableSlots)
        || !bus.registerService(QStringLiteral("org.shelf.KeydApps1"))) {
        qCritical("org.shelf.KeydApps1: %s", qPrintable(bus.lastError().message()));
        return 1;
    }
    return app.exec();
}

#include "main.moc"
