// PackageKit backend stub (IDEA.md 6.7: Arch repos through PackageKit, AUR never in the GUI).
// Shelf doesn't depend on PackageKit; until it is installed (and this gets a real implementation on packagekit-qt6)
// the store reports the backend as unavailable and shows only Flatpak apps.
#pragma once

#include "backend.h"

namespace appstore
{

class PackageKitBackend : public PackageBackend
{
    Q_OBJECT
public:
    explicit PackageKitBackend(QObject *parent = nullptr);

    QString name() const override { return QStringLiteral("PackageKit"); }
    bool available() const override { return false; }
    QString unavailableReason() const override { return m_reason; }
    void listInstalled() override;
    void start(Operation op, const QString &id, const QString &ref, const QString &remote) override;
    bool launch(const QString &) override { return false; }

    // Is the PackageKit daemon on the system bus (running or activatable)?
    static bool daemonPresent();

private:
    QString m_reason;
};

} // namespace appstore
