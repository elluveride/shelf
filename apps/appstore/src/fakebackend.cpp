#include "fakebackend.h"

#include <memory>

namespace appstore
{

FakeBackend::FakeBackend(QObject *parent)
    : PackageBackend(parent)
{
}

void FakeBackend::listInstalled()
{
    QTimer::singleShot(0, this, [this] { Q_EMIT installedListed(m_installed); });
}

void FakeBackend::start(Operation op, const QString &id, const QString &ref, const QString &remote)
{
    const Call c{op, id, ref, remote};
    calls.append(c);
    m_pending.insert(id, c);
    if (m_autoStep <= 0)
        return;
    auto *timer = new QTimer(this);
    auto step = std::make_shared<int>(0);
    connect(timer, &QTimer::timeout, this, [this, timer, step, id] {
        if (!m_pending.contains(id)) {   // cancelled
            timer->deleteLater();
            return;
        }
        *step += 1;
        if (*step <= 10) {
            Q_EMIT progress(id, *step / 10.0, QString());
        } else {
            timer->deleteLater();
            complete(id, true);
        }
    });
    timer->start(m_autoStep);
}

void FakeBackend::cancel(const QString &id)
{
    cancelledIds.append(id);
    if (m_pending.remove(id))
        QTimer::singleShot(0, this, [this, id] { Q_EMIT finished(id, false, QString()); });
}

bool FakeBackend::launch(const QString &id)
{
    launchedIds.append(id);
    return true;
}

void FakeBackend::complete(const QString &id, bool ok, const QString &error)
{
    const auto it = m_pending.constFind(id);
    if (it == m_pending.constEnd())
        return;
    const Call c = *it;
    m_pending.erase(it);
    if (ok) {
        switch (c.op) {
        case Operation::Install: {
            InstalledApp a;
            a.id = c.id;
            a.ref = c.ref;
            a.origin = c.remote;
            a.installation = QStringLiteral("user");
            m_installed.append(a);
            break;
        }
        case Operation::Update:
            for (auto &a : m_installed)
                if (a.id == id)
                    a.updateAvailable = false;
            break;
        case Operation::Uninstall:
            m_installed.removeIf([&id](const InstalledApp &a) { return a.id == id; });
            break;
        }
    }
    Q_EMIT finished(id, ok, error);
}

} // namespace appstore
