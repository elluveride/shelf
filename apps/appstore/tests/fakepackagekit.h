// A stand-in for PackageKit on a private bus, for tst_packagekit and tst_aur. It never touches a package.
#pragma once

#include <QDBusConnection>
#include <QDBusObjectPath>
#include <QFile>
#include <QObject>
#include <QStringList>
#include <QTimer>
#include <functional>

struct Script {
    QStringList updates;        // package ids
    uint error = 0;
    QString details;
    bool hang = false;          // until Cancel
    bool offline = false;       // like the real one: GetUpdates succeeds and says nothing
    QString cache;
    std::function<void(const QString &what, const QStringList &args)> did;   // changes the made-up system, unless `error` or `hang`
};

class FakeTransaction : public QObject
{
    Q_OBJECT
    Q_CLASSINFO("D-Bus Interface", "org.freedesktop.PackageKit.Transaction")
public:
    FakeTransaction(const Script &s, QStringList *log, QObject *parent) : QObject(parent), s(s), log(log) { }
    Script s;
    QStringList *log;
public Q_SLOTS:
    Q_SCRIPTABLE void SetHints(const QStringList &) { }
    Q_SCRIPTABLE void GetUpdates(qulonglong)
    {
        QTimer::singleShot(0, this, [this] {
            if (s.offline)
                return void(Q_EMIT Finished(1, 1));
            QFile f(s.cache + QStringLiteral("/extra.db.timestamp"));
            f.remove();
            if (f.open(QIODevice::WriteOnly))
                f.close();
            for (const QString &u : s.updates)
                Q_EMIT Package(5, u, QString());
            Q_EMIT Finished(1, 1);
        });
    }
    Q_SCRIPTABLE void UpdatePackages(qulonglong flags, const QStringList &ids) { act(QStringLiteral("update"), QStringLiteral("update %1 %2").arg(flags).arg(ids.join(u',')), ids); }
    Q_SCRIPTABLE void InstallFiles(qulonglong flags, const QStringList &files) { act(QStringLiteral("files"), QStringLiteral("files %1 %2").arg(flags).arg(files.join(u',')), files); }
    Q_SCRIPTABLE void RemovePackages(qulonglong flags, const QStringList &ids, bool deps, bool autoremove)
    {
        act(QStringLiteral("remove"), QStringLiteral("remove %1 %2 %3 %4").arg(flags).arg(ids.join(u',')).arg(deps).arg(autoremove), ids);
    }
    Q_SCRIPTABLE void Cancel() { *log << QStringLiteral("cancel"); Q_EMIT ErrorCode(17, QStringLiteral("cancelled")); Q_EMIT Finished(3, 1); }
Q_SIGNALS:
    Q_SCRIPTABLE void Package(uint info, const QString &id, const QString &summary);
    Q_SCRIPTABLE void ErrorCode(uint code, const QString &details);
    Q_SCRIPTABLE void Finished(uint exit, uint runtime);

private:
    void act(const QString &what, const QString &line, const QStringList &args)
    {
        *log << line;
        if (s.hang)
            return;
        if (s.did && !s.error)
            s.did(what, args);
        QTimer::singleShot(0, this, [this] {
            if (s.error)
                Q_EMIT ErrorCode(s.error, s.details);
            Q_EMIT Finished(s.error ? 2 : 1, 1);
        });
    }
};

class FakeDaemon : public QObject
{
    Q_OBJECT
    Q_CLASSINFO("D-Bus Interface", "org.freedesktop.PackageKit")
public:
    explicit FakeDaemon(const QDBusConnection &b) : bus(b) { }
    QDBusConnection bus;
    Script act;
    struct { QStringList updates; bool offline = false; } check;
    QString cache;
    QStringList log;
    int n = 0;
public Q_SLOTS:
    Q_SCRIPTABLE QDBusObjectPath CreateTransaction()
    {
        const QString path = QStringLiteral("/t%1").arg(++n);
        Script s = act;
        s.updates = check.updates;
        s.offline = check.offline;
        s.cache = cache;
        auto *t = new FakeTransaction(s, &log, this);
        bus.registerObject(path, t, QDBusConnection::ExportScriptableContents);
        return QDBusObjectPath(path);
    }
};
