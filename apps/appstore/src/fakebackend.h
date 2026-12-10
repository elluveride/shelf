// A scriptable in-memory backend: the unit tests drive it step by step, `shelf-appstore --demo` runs it on timers so
// the UI (progress ring, Update All) can be exercised without touching any real Flatpak installation.
#pragma once

#include "backend.h"

#include <QHash>
#include <QTimer>

namespace appstore
{

class FakeBackend : public PackageBackend
{
    Q_OBJECT
public:
    struct Call {
        Operation op;
        QString id, ref, remote;
    };

    explicit FakeBackend(QObject *parent = nullptr);

    QString name() const override { return QStringLiteral("Fake"); }
    bool available() const override { return true; }
    void listInstalled() override;
    void start(Operation op, const QString &id, const QString &ref, const QString &remote) override;
    void cancel(const QString &id) override;
    bool launch(const QString &id) override;
    QStringList appstreamRoots() const override { return m_roots; }
    void setAppstreamRoots(const QStringList &roots) { m_roots = roots; }

    // test control
    void setInstalled(const QList<InstalledApp> &apps) { m_installed = apps; }
    QList<InstalledApp> installedApps() const { return m_installed; }
    void emitProgress(const QString &id, double f) { Q_EMIT progress(id, f, QString()); }
    void complete(const QString &id, bool ok, const QString &error = QString());
    QList<Call> calls;
    QStringList launchedIds;
    QStringList cancelledIds;
    // demo mode: every started operation advances on a timer and succeeds
    void setAutoRun(int stepMs) { m_autoStep = stepMs; }

private:
    QList<InstalledApp> m_installed;
    QStringList m_roots;
    QHash<QString, Call> m_pending;
    int m_autoStep = 0;
};

} // namespace appstore
