#include "flatpakbackend.h"

#include <QDir>
#include <QFile>
#include <QMutexLocker>
#include <QProcess>
#include <QStandardPaths>

// glib's headers use `signals` as an identifier
#undef signals
#include <flatpak.h>
#define signals Q_SIGNALS

#include <memory>

using namespace Qt::StringLiterals;

namespace appstore
{

namespace
{

template<typename T>
struct GObjectDeleter {
    void operator()(T *p) const
    {
        if (p)
            g_object_unref(p);
    }
};
template<typename T>
using GPtr = std::unique_ptr<T, GObjectDeleter<T>>;

struct GErrorHolder {
    GError *e = nullptr;
    ~GErrorHolder() { g_clear_error(&e); }
    QString message() const { return e ? QString::fromUtf8(e->message) : QString(); }
    bool cancelled() const { return e && g_error_matches(e, G_IO_ERROR, G_IO_ERROR_CANCELLED); }
};

QString fileToPath(GFile *f)
{
    if (!f)
        return {};
    char *p = g_file_get_path(f);
    QString s = QString::fromUtf8(p);
    g_free(p);
    return s;
}

QString installationPath(FlatpakInstallation *inst)
{
    GPtr<GFile> f(flatpak_installation_get_path(inst));
    return fileToPath(f.get());
}

QString refString(FlatpakRef *ref)
{
    char *s = flatpak_ref_format_ref(ref);
    QString out = QString::fromUtf8(s);
    g_free(s);
    return out;
}

// Every installation libflatpak knows (honours FLATPAK_USER_DIR / FLATPAK_SYSTEM_DIR, so tests can point both at
// temporary directories). The user installation comes first: installs go there when it has the remote.
struct Installation {
    GPtr<FlatpakInstallation> inst;
    QString kind;   // "user" / "system"
};

std::vector<Installation> openInstallations()
{
    std::vector<Installation> out;
    GErrorHolder err;
    if (FlatpakInstallation *u = flatpak_installation_new_user(nullptr, &err.e))
        out.push_back({GPtr<FlatpakInstallation>(u), u"user"_s});
    GErrorHolder err2;
    if (GPtrArray *sys = flatpak_get_system_installations(nullptr, &err2.e)) {
        for (guint i = 0; i < sys->len; ++i) {
            auto *s = FLATPAK_INSTALLATION(g_ptr_array_index(sys, i));
            out.push_back({GPtr<FlatpakInstallation>(FLATPAK_INSTALLATION(g_object_ref(s))), u"system"_s});
        }
        g_ptr_array_unref(sys);
    }
    return out;
}

bool hasRemote(FlatpakInstallation *inst, const QString &remote)
{
    GErrorHolder err;
    GPtr<FlatpakRemote> r(flatpak_installation_get_remote_by_name(inst, remote.toUtf8().constData(), nullptr, &err.e));
    return r && !flatpak_remote_get_disabled(r.get());
}

} // namespace

// Lives on the backend's worker thread: every libflatpak call (they block, some on the network) happens here.
class FlatpakWorker : public QObject
{
    Q_OBJECT
public:
    QString metadataDir;
    QMutex mutex;
    QSet<QString> cancelled;     // queued ids the user cancelled
    QString runningId;
    GCancellable *running = nullptr;

public Q_SLOTS:
    void listInstalled()
    {
        QList<InstalledApp> apps;
        for (auto &i : openInstallations()) {
            QSet<QString> updatable;
            GErrorHolder uerr;
            if (GPtrArray *u = flatpak_installation_list_installed_refs_for_update(i.inst.get(), nullptr, &uerr.e)) {
                for (guint k = 0; k < u->len; ++k)
                    updatable.insert(refString(FLATPAK_REF(g_ptr_array_index(u, k))));
                g_ptr_array_unref(u);
            }
            GErrorHolder err;
            GPtrArray *refs = flatpak_installation_list_installed_refs_by_kind(i.inst.get(), FLATPAK_REF_KIND_APP,
                                                                               nullptr, &err.e);
            if (!refs)
                continue;
            for (guint k = 0; k < refs->len; ++k) {
                auto *r = FLATPAK_INSTALLED_REF(g_ptr_array_index(refs, k));
                InstalledApp a;
                a.id = QString::fromUtf8(flatpak_ref_get_name(FLATPAK_REF(r)));
                a.ref = refString(FLATPAK_REF(r));
                a.origin = QString::fromUtf8(flatpak_installed_ref_get_origin(r));
                a.installation = i.kind;
                a.version = QString::fromUtf8(flatpak_installed_ref_get_appdata_version(r));
                a.installedSize = flatpak_installed_ref_get_installed_size(r);
                a.updateAvailable = updatable.contains(a.ref);
                apps.append(a);
            }
            g_ptr_array_unref(refs);
        }
        Q_EMIT installedListed(apps);
    }

    void run(int op, const QString &id, const QString &ref, const QString &remote)
    {
        {
            QMutexLocker lock(&mutex);
            if (cancelled.remove(id)) {
                Q_EMIT finished(id, false, QString());
                return;
            }
        }
        auto installations = openInstallations();
        FlatpakInstallation *target = nullptr;
        if (op == int(PackageBackend::Operation::Install)) {
            // user installation by default; the system one only when it alone has the remote (flatpak's system
            // helper then asks polkit for permission)
            for (auto &i : installations) {
                if (hasRemote(i.inst.get(), remote)) {
                    target = i.inst.get();
                    break;
                }
            }
            if (!target) {
                Q_EMIT finished(id, false, tr("No Flatpak installation has the remote “%1”.").arg(remote));
                return;
            }
        } else {
            // the ref's own arch/branch: get_installed_ref() defaults a NULL branch to "master"
            const QStringList parts = ref.split(u'/');
            const QByteArray arch = parts.value(2).toUtf8(), branch = parts.value(3).toUtf8();
            for (auto &i : installations) {
                GErrorHolder err;
                GPtr<FlatpakInstalledRef> r(flatpak_installation_get_installed_ref(
                    i.inst.get(), FLATPAK_REF_KIND_APP, id.toUtf8().constData(), arch.isEmpty() ? nullptr : arch.constData(),
                    branch.isEmpty() ? nullptr : branch.constData(), nullptr, &err.e));
                if (r) {
                    target = i.inst.get();
                    break;
                }
            }
            if (!target) {
                Q_EMIT finished(id, false, tr("%1 is not installed.").arg(id));
                return;
            }
        }

        GPtr<GCancellable> cancellable(g_cancellable_new());
        {
            QMutexLocker lock(&mutex);
            running = cancellable.get();
            runningId = id;
        }
        GErrorHolder err;
        GPtr<FlatpakTransaction> t(flatpak_transaction_new_for_installation(target, cancellable.get(), &err.e));
        bool ok = t != nullptr;
        if (ok) {
            flatpak_transaction_set_no_interaction(t.get(), TRUE);
            const QByteArray r = ref.toUtf8();
            switch (PackageBackend::Operation(op)) {
            case PackageBackend::Operation::Install:
                ok = flatpak_transaction_add_install(t.get(), remote.toUtf8().constData(), r.constData(), nullptr,
                                                     &err.e);
                break;
            case PackageBackend::Operation::Update:
                ok = flatpak_transaction_add_update(t.get(), r.constData(), nullptr, nullptr, &err.e);
                break;
            case PackageBackend::Operation::Uninstall:
                ok = flatpak_transaction_add_uninstall(t.get(), r.constData(), &err.e);
                break;
            }
        }
        if (ok) {
            Job job{this, id, t.get(), 0, QString()};
            g_signal_connect(t.get(), "new-operation", G_CALLBACK(&FlatpakWorker::onNewOperation), &job);
            g_signal_connect(t.get(), "operation-done", G_CALLBACK(&FlatpakWorker::onOperationDone), &job);
            g_signal_connect(t.get(), "operation-error", G_CALLBACK(&FlatpakWorker::onOperationError), &job);
            g_signal_connect(t.get(), "add-new-remote", G_CALLBACK(&FlatpakWorker::onAddNewRemote), nullptr);
            g_signal_connect(t.get(), "choose-remote-for-ref", G_CALLBACK(&FlatpakWorker::onChooseRemote), nullptr);
            Q_EMIT progress(id, 0.0, tr("Preparing"));
            ok = flatpak_transaction_run(t.get(), cancellable.get(), &err.e);
            if (!ok && job.error.isEmpty())
                job.error = err.cancelled() ? QString() : err.message();
            else if (ok)
                job.error.clear();
            {
                QMutexLocker lock(&mutex);
                running = nullptr;
                runningId.clear();
            }
            Q_EMIT finished(id, ok, job.error);
            return;
        }
        {
            QMutexLocker lock(&mutex);
            running = nullptr;
            runningId.clear();
        }
        Q_EMIT finished(id, false, err.cancelled() ? QString() : err.message());
    }

    void refreshMetadata()
    {
        // Remotes of every installation. A remote whose installation we may write (the user one) is refreshed in
        // place; remotes of the system installation are mirrored into the private metadata installation so the
        // store never touches system state (an appstream refresh of /var/lib/flatpak goes through polkit).
        auto installations = openInstallations();
        QStringList userRemotes;
        struct Mirror {
            QString name, url, keyring;
        };
        QList<Mirror> mirrors;
        bool changedAny = false;
        QStringList errors;
        for (auto &i : installations) {
            GErrorHolder err;
            GPtrArray *remotes = flatpak_installation_list_remotes(i.inst.get(), nullptr, &err.e);
            if (!remotes)
                continue;
            for (guint k = 0; k < remotes->len; ++k) {
                auto *r = FLATPAK_REMOTE(g_ptr_array_index(remotes, k));
                if (flatpak_remote_get_disabled(r) || flatpak_remote_get_noenumerate(r))
                    continue;
                const QString name = QString::fromUtf8(flatpak_remote_get_name(r));
                if (i.kind == u"user") {
                    userRemotes << name;
                    gboolean changed = FALSE;
                    GErrorHolder uerr;
                    if (flatpak_installation_update_appstream_full_sync(i.inst.get(), name.toUtf8().constData(),
                                                                        nullptr, nullptr, nullptr, &changed,
                                                                        nullptr, &uerr.e))
                        changedAny |= changed;
                    else
                        errors << uerr.message();
                } else if (!userRemotes.contains(name)) {
                    char *url = flatpak_remote_get_url(r);
                    Mirror m{name, QString::fromUtf8(url),
                             installationPath(i.inst.get()) + u"/repo/"_s + name + u".trustedkeys.gpg"_s};
                    g_free(url);
                    if (!m.url.startsWith(u"file:"))
                        mirrors << m;
                }
            }
            g_ptr_array_unref(remotes);
        }
        if (!mirrors.isEmpty()) {
            QDir().mkpath(metadataDir);
            GErrorHolder err;
            GPtr<GFile> dir(g_file_new_for_path(metadataDir.toUtf8().constData()));
            GPtr<FlatpakInstallation> mirror(flatpak_installation_new_for_path(dir.get(), TRUE, nullptr, &err.e));
            for (const Mirror &m : std::as_const(mirrors)) {
                if (!mirror)
                    break;
                if (!hasRemote(mirror.get(), m.name)) {
                    GPtr<FlatpakRemote> r(flatpak_remote_new(m.name.toUtf8().constData()));
                    flatpak_remote_set_url(r.get(), m.url.toUtf8().constData());
                    QFile key(m.keyring);
                    if (key.open(QIODevice::ReadOnly)) {
                        const QByteArray k = key.readAll();
                        GBytes *bytes = g_bytes_new(k.constData(), k.size());
                        flatpak_remote_set_gpg_key(r.get(), bytes);
                        g_bytes_unref(bytes);
                        flatpak_remote_set_gpg_verify(r.get(), TRUE);
                    } else {
                        // no keyring to copy: the remote can't be verified, so don't mirror it
                        errors << tr("No signing key for remote “%1”.").arg(m.name);
                        continue;
                    }
                    GErrorHolder aerr;
                    if (!flatpak_installation_modify_remote(mirror.get(), r.get(), nullptr, &aerr.e)) {
                        errors << aerr.message();
                        continue;
                    }
                }
                gboolean changed = FALSE;
                GErrorHolder uerr;
                if (flatpak_installation_update_appstream_full_sync(mirror.get(), m.name.toUtf8().constData(), nullptr,
                                                                    nullptr, nullptr, &changed, nullptr, &uerr.e))
                    changedAny |= changed;
                else
                    errors << uerr.message();
            }
        }
        Q_EMIT metadataRefreshed(changedAny, errors.join(u'\n'));
    }

Q_SIGNALS:
    void installedListed(const QList<appstore::InstalledApp> &apps);
    void progress(const QString &id, double fraction, const QString &status);
    void finished(const QString &id, bool ok, const QString &error);
    void metadataRefreshed(bool changed, const QString &error);

private:
    struct Job {
        FlatpakWorker *self;
        QString id;
        FlatpakTransaction *t;
        int done = 0;
        QString error;
    };
    struct OpProgress {
        Job *job;
    };

    static double overall(Job *job, double opFraction)
    {
        GList *ops = flatpak_transaction_get_operations(job->t);
        const int n = std::max(1, int(g_list_length(ops)));
        g_list_free_full(ops, g_object_unref);
        return std::clamp((job->done + opFraction) / n, 0.0, 1.0);
    }

    static void onProgressChanged(FlatpakTransactionProgress *p, gpointer data)
    {
        auto *job = static_cast<Job *>(data);
        char *status = flatpak_transaction_progress_get_status(p);
        const QString s = QString::fromUtf8(status);
        g_free(status);
        Q_EMIT job->self->progress(job->id, overall(job, flatpak_transaction_progress_get_progress(p) / 100.0), s);
    }

    static void onNewOperation(FlatpakTransaction *, FlatpakTransactionOperation *, FlatpakTransactionProgress *p,
                               gpointer data)
    {
        flatpak_transaction_progress_set_update_frequency(p, 150);
        g_signal_connect(p, "changed", G_CALLBACK(&FlatpakWorker::onProgressChanged), data);
    }

    static void onOperationDone(FlatpakTransaction *, FlatpakTransactionOperation *, const char *,
                                FlatpakTransactionResult, gpointer data)
    {
        auto *job = static_cast<Job *>(data);
        ++job->done;
        Q_EMIT job->self->progress(job->id, overall(job, 0.0), QString());
    }

    static gboolean onOperationError(FlatpakTransaction *, FlatpakTransactionOperation *, GError *error,
                                     FlatpakTransactionErrorDetails, gpointer data)
    {
        auto *job = static_cast<Job *>(data);
        if (error && !g_error_matches(error, G_IO_ERROR, G_IO_ERROR_CANCELLED))
            job->error = QString::fromUtf8(error->message);
        return FALSE;   // stop the transaction
    }

    static gboolean onAddNewRemote(FlatpakTransaction *, FlatpakTransactionRemoteReason, const char *, const char *,
                                   const char *, gpointer)
    {
        return FALSE;   // never add remotes behind the user's back
    }

    static int onChooseRemote(FlatpakTransaction *, const char *, const char *, const char *const *, gpointer)
    {
        return 0;
    }
};

FlatpakBackend::FlatpakBackend(QObject *parent, const QString &metadataDir)
    : PackageBackend(parent)
    , m_metadataDir(metadataDir.isEmpty() ? defaultMetadataDir() : metadataDir)
{
    qRegisterMetaType<QList<appstore::InstalledApp>>();
    m_roots = defaultAppstreamRoots(m_metadataDir);

    m_worker = new FlatpakWorker;
    m_worker->metadataDir = m_metadataDir;
    m_worker->moveToThread(&m_thread);
    connect(&m_thread, &QThread::finished, m_worker, &QObject::deleteLater);
    connect(m_worker, &FlatpakWorker::installedListed, this, &PackageBackend::installedListed);
    connect(m_worker, &FlatpakWorker::progress, this, &PackageBackend::progress);
    connect(m_worker, &FlatpakWorker::finished, this, &PackageBackend::finished);
    connect(m_worker, &FlatpakWorker::metadataRefreshed, this, &PackageBackend::metadataRefreshed);
    m_thread.setObjectName(u"flatpak-worker"_s);
    m_thread.start();
}

FlatpakBackend::~FlatpakBackend()
{
    {
        QMutexLocker lock(&m_worker->mutex);
        if (m_worker->running)
            g_cancellable_cancel(m_worker->running);
    }
    m_thread.quit();
    m_thread.wait();
}

QStringList FlatpakBackend::defaultAppstreamRoots(const QString &metadataDir)
{
    QStringList roots;
    for (auto &i : openInstallations())
        roots << installationPath(i.inst.get());
    roots << (metadataDir.isEmpty() ? defaultMetadataDir() : metadataDir);
    return roots;
}

QString FlatpakBackend::defaultMetadataDir()
{
    const QString env = qEnvironmentVariable("SHELF_APPSTORE_METADATA_DIR");
    if (!env.isEmpty())
        return env;
    return QStandardPaths::writableLocation(QStandardPaths::GenericCacheLocation) + u"/shelf/appstore/metadata"_s;
}

void FlatpakBackend::listInstalled()
{
    QMetaObject::invokeMethod(m_worker, &FlatpakWorker::listInstalled, Qt::QueuedConnection);
}

void FlatpakBackend::start(Operation op, const QString &id, const QString &ref, const QString &remote)
{
    {
        QMutexLocker lock(&m_worker->mutex);
        m_worker->cancelled.remove(id);
    }
    QMetaObject::invokeMethod(m_worker, &FlatpakWorker::run, Qt::QueuedConnection, int(op), id, ref, remote);
}

void FlatpakBackend::cancel(const QString &id)
{
    QMutexLocker lock(&m_worker->mutex);
    if (m_worker->runningId == id && m_worker->running)
        g_cancellable_cancel(m_worker->running);
    else
        m_worker->cancelled.insert(id);
}

bool FlatpakBackend::launch(const QString &id)
{
    return QProcess::startDetached(u"flatpak"_s, {u"run"_s, id});
}

void FlatpakBackend::refreshMetadata()
{
    QMetaObject::invokeMethod(m_worker, &FlatpakWorker::refreshMetadata, Qt::QueuedConnection);
}

QStringList FlatpakBackend::appstreamRoots() const
{
    return m_roots;
}

} // namespace appstore

#include "flatpakbackend.moc"
