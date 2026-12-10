// libflatpak backend for the App Store. See backend.h for the contract.
#pragma once

#include "backend.h"

#include <QMutex>
#include <QSet>
#include <QThread>

namespace appstore
{

class FlatpakWorker;

class FlatpakBackend : public PackageBackend
{
    Q_OBJECT
public:
    // metadataDir: private installation used only to download AppStream for remotes that live in installations we
    // can't refresh without privileges (default: ~/.cache/shelf/appstore/metadata, env SHELF_APPSTORE_METADATA_DIR).
    explicit FlatpakBackend(QObject *parent = nullptr, const QString &metadataDir = QString());
    ~FlatpakBackend() override;

    QString name() const override { return QStringLiteral("Flatpak"); }
    bool available() const override { return true; }
    void listInstalled() override;
    void start(Operation op, const QString &id, const QString &ref, const QString &remote) override;
    void cancel(const QString &id) override;
    bool launch(const QString &id) override;
    void refreshMetadata() override;
    QStringList appstreamRoots() const override;

    QString metadataDir() const { return m_metadataDir; }
    static QString defaultMetadataDir();
    // installation roots (user, system, metadata mirror) whose appstream/ the catalog reads
    static QStringList defaultAppstreamRoots(const QString &metadataDir = QString());

private:
    QThread m_thread;
    FlatpakWorker *m_worker = nullptr;
    QString m_metadataDir;
    QStringList m_roots;
};

} // namespace appstore
