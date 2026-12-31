#include "store.h"

#include <QDateTime>
#include <QFile>
#include <QFileInfo>
#include <QJsonArray>
#include <QJsonDocument>
#include <QLocale>
#include <QThread>
#include <QUrl>

#include <memory>

using namespace Qt::StringLiterals;

namespace appstore
{

namespace
{

constexpr qint64 kMetadataMaxAgeSecs = 24 * 3600;
constexpr int kAurDelayMs = 500;      // after the last key
const QString kQuit = u"quit"_s;

QString iconUrl(const CatalogEntry &e)
{
    if (!e.icon.isEmpty())
        return QUrl::fromLocalFile(e.icon).toString();
    return e.iconRemote;
}

QString categoryTitle(const QStringList &cats)
{
    for (const auto &c : Catalog::categories())
        if (cats.contains(c.id))
            return c.title;
    return cats.isEmpty() ? QString() : cats.constFirst();
}

} // namespace

Store::Store(PackageBackend *backend, QObject *parent)
    : QObject(parent)
    , m_backend(backend)
{
    qRegisterMetaType<QList<appstore::InstalledApp>>();
    if (m_backend) {
        connect(m_backend, &PackageBackend::installedListed, this, &Store::onInstalled);
        connect(m_backend, &PackageBackend::progress, this, &Store::onProgress);
        connect(m_backend, &PackageBackend::finished, this, &Store::onFinished);
        connect(m_backend, &PackageBackend::metadataRefreshed, this, [this](bool changed, const QString &error) {
            m_refreshing = false;
            Q_EMIT refreshingChanged();
            if (!error.isEmpty())
                qWarning("shelf-appstore: metadata refresh: %s", qPrintable(error));
            if (changed || m_catalog.count() == 0)
                reload();
        });
    }
}

void Store::connectBackend(PackageBackend *b)
{
    connect(b, &PackageBackend::progress, this, &Store::onProgress);
    connect(b, &PackageBackend::finished, this, &Store::onFinished);
    connect(b, &PackageBackend::question, this, [this, b](const QString &id, const QVariantMap &sheet) {
        m_asker = b;
        onQuestion(id, sheet);
    });
}

void Store::setPackageKit(PackageKitBackend *pk)
{
    m_packageKit = pk;
    if (!pk)
        return;
    connectBackend(pk);
    connect(pk, &PackageBackend::installedListed, this, [this](const QList<InstalledApp> &apps) {
        m_packages.clear();
        m_foreign.clear();
        m_chosen.clear();
        for (const auto &a : apps) {
            (a.installation == u"foreign" ? m_foreign : m_packages).insert(a.id, a.version);
            if (a.chosen)
                m_chosen.insert(a.id);
        }
        m_packagesKnown = true;
        bump();
        if (std::exchange(m_aurWanted, false))
            checkAur();
    });
    connect(pk, &PackageKitBackend::launchersListed, this, [this](const QHash<QString, QString> &launchers) {
        m_launchers = launchers;
        bump();
    });
    connect(pk, &PackageKitBackend::repositoriesListed, this, [this](const QList<pkg::RepoPackage> &packages) {
        m_index = packages;
        m_indexOf.clear();
        for (qsizetype i = m_index.size() - 1; i >= 0; --i)    // of the same name in two repositories pacman takes the first
            m_indexOf.insert(m_index[i].name, i);
        ++m_catalogRevision;
        Q_EMIT catalogChanged();
        bump();
    });
    connect(pk, &PackageKitBackend::detailsRead, this, [this](const QString &package, const QHash<QString, QString> &fields) {
        m_details.insert(package, fields);
        bump();
    });
    connect(pk, &PackageKitBackend::updatesListed, this, [this](const QList<packagekit::Update> &updates, const QString &error) {
        m_systemChecking = false;
        m_systemError = error;
        if (error.isEmpty()) {
            m_system = updates;
            m_systemChecked = QDateTime::currentDateTimeUtc();
        }
        bump(PackageKitBackend::kSystem);
    });
}

void Store::setAur(AurBackend *aur)
{
    m_aur = aur;
    if (!aur)
        return;
    connectBackend(aur);
    connect(aur, &AurBackend::review, this, [this](const QString &id, const QVariantMap &sheet) {
        m_review = sheet;
        if (!sheet.isEmpty()) {
            m_review.insert(u"name"_s, nameOf(id));
            m_review.insert(u"installedVersion"_s, m_foreign.value(packageOf(id)));
        }
        Q_EMIT reviewChanged();
    });
    m_aurDelay.setSingleShot(true);
    m_aurDelay.setInterval(kAurDelayMs);
    connect(&m_aurDelay, &QTimer::timeout, this, [this] {
        m_aur->client()->search(m_aurQuery, [this, query = m_aurQuery](const QList<AurPackage> &list, const QString &error) {
            if (query != m_aurQuery)
                return;      // typed on meanwhile
            remember(list);
            m_aurSearching = false;
            m_aurError = error;
            m_aurResults.clear();
            for (const auto &p : list)
                m_aurResults << p.name;
            ++m_aurRevision;
            Q_EMIT aurChanged();
        });
    });
}

// ---------------------------------------------------------------- ids

QString Store::packageOf(const QString &id)
{
    if (id == PackageKitBackend::kSystem)
        return {};
    return id.startsWith(u"arch:") || id.startsWith(u"aur:") ? id.section(u':', 1).section(u'/', 0, 0) : QString();
}

QString Store::canonical(const QString &id) const
{
    if (id == PackageKitBackend::kSystem || isAur(id) || m_catalog.find(id) || m_arch.find(id) || m_installed.contains(id))
        return id;
    if (id.startsWith(u"arch:"))
        return m_archByPackage.value(packageOf(id), id);
    return m_archByApp.value(id, id);
}

const CatalogEntry *Store::entry(const QString &id) const
{
    const CatalogEntry *e = m_catalog.find(id);
    return e ? e : m_arch.find(id);
}

QString Store::nameOf(const QString &id) const
{
    if (id == PackageKitBackend::kSystem)
        return tr("Arch Linux");
    if (const CatalogEntry *e = entry(id))
        return e->name;
    const QString package = packageOf(id);
    return package.isEmpty() ? id : package;
}

QString Store::launcher(const QString &id) const
{
    const CatalogEntry *e = m_arch.find(id);
    return e && !e->launchable.isEmpty() ? e->launchable : m_launchers.value(packageOf(id));
}

bool Store::ownPackage(const QString &foreign) const
{
    return !PackageKitBackend::canRemove(foreign) || (foreign.endsWith(u"-debug") && m_foreign.contains(foreign.chopped(6)));
}

PackageBackend *Store::backendFor(const QString &id) const
{
    if (isAur(id))
        return m_aur;
    if (id == PackageKitBackend::kSystem || !packageOf(id).isEmpty())
        return m_packageKit;
    return m_backend;
}

void Store::onQuestion(const QString &id, const QVariantMap &sheet)
{
    m_question = sheet;
    m_question.insert(u"id"_s, id);
    if (const CatalogEntry *e = entry(id)) {
        m_question.insert(u"icon"_s, iconUrl(*e));
    }
    m_question.insert(u"title"_s, sheet.value(u"title"_s).toString().replace(u"{app}"_s, nameOf(id)));
    Q_EMIT questionChanged();
}

void Store::answer(bool yes)
{
    const QString id = m_question.value(u"id"_s).toString();
    if (id.isEmpty())
        return;
    m_question.clear();
    Q_EMIT questionChanged();
    if (id == kQuit) {
        if (yes)
            Q_EMIT quitConfirmed();
    } else if (m_asker) {
        m_asker->answer(id, yes);
    }
}

bool Store::mayQuit()
{
    for (auto it = m_jobs.cbegin(); it != m_jobs.cend(); ++it) {
        if (it->backend != m_aur || !m_aur)
            continue;
        if (m_question.isEmpty() && m_review.isEmpty())
            onQuestion(kQuit, {{u"title"_s, tr("Quit and stop building \u201c%1\u201d?").arg(nameOf(it.key()))}, {u"info"_s, tr("Nothing is installed then. What was downloaded is kept for the next time.")},
                               {u"action"_s, tr("Quit")}, {u"destructive"_s, true}});
        else if (!m_review.isEmpty())
            return true;      // nothing has started yet
        return false;
    }
    return true;
}

void Store::checkSystem(bool now)
{
    if (!m_packageKit || !m_packageKit->available() || m_systemChecking || !m_jobs.isEmpty())
        return;
    if (!now && m_systemChecked.isValid() && m_systemChecked.secsTo(QDateTime::currentDateTimeUtc()) < 600)
        return;
    m_systemChecking = true;
    bump(PackageKitBackend::kSystem);
    m_packageKit->checkUpdates();
}

QVariantMap Store::systemUpdate() const
{
    if (m_system.isEmpty() && !m_jobs.contains(PackageKitBackend::kSystem))
        return {};
    QStringList names;
    for (const auto &u : m_system)
        names << u.name;
    return {{u"id"_s, PackageKitBackend::kSystem}, {u"name"_s, tr("Arch Linux")}, {u"icon"_s, QString()}, {u"count"_s, int(m_system.size())},
            {u"summary"_s, QString((m_system.size() == 1 ? tr("1 package: ") : tr("%1 packages: ").arg(m_system.size())) + names.mid(0, 6).join(u", "_s) + (names.size() > 6 ? u" \u2026"_s : u""_s))}};
}

// Installed Flatpaks
void Store::merge()
{
    m_installed.clear();
    for (const auto &a : std::as_const(m_flatpaks))
        m_installed.insert(a.id, a);
    bump();
}

Store::~Store()
{
    ++m_loadGeneration;   // drop a parse still in flight
}

bool Store::loadFeatured(const QString &path)
{
    QFile f(path);
    if (!f.open(QIODevice::ReadOnly))
        return false;
    QJsonParseError err;
    const auto doc = QJsonDocument::fromJson(f.readAll(), &err);
    if (err.error != QJsonParseError::NoError || !doc.isObject()) {
        qWarning("shelf-appstore: %s: %s", qPrintable(path), qPrintable(err.errorString()));
        return false;
    }
    m_featured = doc.object();
    Q_EMIT catalogChanged();
    return true;
}

void Store::setEntries(QList<CatalogEntry> entries)
{
    QList<CatalogEntry> flathub, arch;
    m_archByPackage.clear();
    m_archByApp.clear();
    for (CatalogEntry &e : entries) {
        if (e.package.isEmpty()) {
            flathub.append(std::move(e));
            continue;
        }
        const QString app = e.id;
        e.id = u"arch:"_s + e.package + u'/' + app;
        if (!m_archByApp.contains(app))
            m_archByApp.insert(app, e.id);
        // a package with several apps opens with the one that is called like it
        if (!m_archByPackage.contains(e.package) || app.section(u'.', -1).compare(e.package, Qt::CaseInsensitive) == 0)
            m_archByPackage.insert(e.package, e.id);
        arch.append(std::move(e));
    }
    m_catalog.setEntries(std::move(flathub));
    m_arch.setEntries(std::move(arch));
    ++m_catalogRevision;
    Q_EMIT catalogChanged();
    merge();
}

void Store::start(bool refresh)
{
    reload();
    refreshInstalled();
    if (!refresh || !m_backend)
        return;
    const auto sources = Catalog::findSources(m_backend->appstreamRoots(), Catalog::flatpakArch());
    QDateTime newest;
    for (const auto &s : sources)
        if (!newest.isValid() || s.modified > newest)
            newest = s.modified;
    if (!newest.isValid() || newest.secsTo(QDateTime::currentDateTime()) > kMetadataMaxAgeSecs)
        refreshMetadata();
}

void Store::reload()
{
    // SHELF_APPSTORE_APPSTREAM=<appstream.xml> reads one file instead (tests, offline demos); icons next to it.
    QList<Catalog::Source> sources;
    const QString fixture = qEnvironmentVariable("SHELF_APPSTORE_APPSTREAM");
    if (!fixture.isEmpty()) {
        const QFileInfo fi(fixture);
        sources.append({qEnvironmentVariable("SHELF_APPSTORE_REMOTE", u"flathub"_s), fi.absoluteFilePath(),
                        fi.absolutePath() + u"/icons"_s, fi.lastModified()});
    } else if (m_backend) {
        sources = Catalog::findSources(m_backend->appstreamRoots(), Catalog::flatpakArch());
    }
    if (m_packageKit && m_packageKit->available() && (fixture.isEmpty() || qEnvironmentVariableIsSet("SHELF_APPSTORE_ARCH")))
        sources += Catalog::findArchSources(qEnvironmentVariable("SHELF_APPSTORE_ARCH", m_archData));
    const int gen = ++m_loadGeneration;
    m_loading = true;
    Q_EMIT loadingChanged();
    const QString locale = QLocale().name();
    auto result = std::make_shared<QList<CatalogEntry>>();
    QThread *t = QThread::create([sources, locale, result] {
        for (const auto &s : sources)
            result->append(Catalog::parseFile(s.xml, s.remote, s.iconDir, locale));
    });
    connect(t, &QThread::finished, this, [this, t, gen, result] {
        t->deleteLater();
        if (gen != m_loadGeneration)
            return;
        m_loading = false;
        setEntries(std::move(*result));
        Q_EMIT loadingChanged();
    });
    t->start(QThread::LowPriority);
}

void Store::refreshInstalled()
{
    if (m_backend)
        m_backend->listInstalled();
    if (m_packageKit && m_packageKit->available()) {
        m_packageKit->listInstalled();
        m_packageKit->listLaunchers();
        m_packageKit->listRepositories();
    }
}

void Store::refreshMetadata()
{
    if (!m_backend || m_refreshing)
        return;
    m_refreshing = true;
    Q_EMIT refreshingChanged();
    m_backend->refreshMetadata();
}

QString Store::backendName() const
{
    return m_backend ? m_backend->name() : QString();
}

QString Store::packageKitStatus() const
{
    return m_packageKit ? m_packageKit->unavailableReason() : QString();
}

// ---------------------------------------------------------------- state machine

Store::State Store::state(const QString &any) const
{
    const QString id = canonical(any);
    if (auto it = m_jobs.constFind(id); it != m_jobs.constEnd()) {
        switch (it->op) {
        case PackageBackend::Operation::Install:
            return it->started ? Installing : Queued;
        case PackageBackend::Operation::Update:
            return Updating;
        case PackageBackend::Operation::Uninstall:
            return Removing;
        }
    }
    if (id == PackageKitBackend::kSystem)
        return m_system.isEmpty() ? Unavailable : Update;
    if (const QString package = packageOf(id); !package.isEmpty()) {
        const bool aur = isAur(id);
        const auto &have = aur ? m_foreign : m_packages;
        const auto known = m_aurPackages.constFind(package);
        if (const auto it = have.constFind(package); it != have.constEnd()) {
            if (aur && known != m_aurPackages.constEnd() && !it->isEmpty() && !ownPackage(package) && pkg::compareVersions(known->version, *it) > 0)
                return Update;
            return launcher(id).isEmpty() ? Installed : Open;
        }
        const PackageBackend *b = backendFor(id);
        const bool there = aur ? known != m_aurPackages.constEnd() : m_arch.find(id) || m_indexOf.contains(package);
        return there && b && b->available() ? Get : Unavailable;
    }
    if (auto it = m_installed.constFind(id); it != m_installed.constEnd())
        return it->updateAvailable ? Update : Open;
    const CatalogEntry *e = m_catalog.find(id);
    return e && !e->ref.isEmpty() && m_backend && m_backend->available() ? Get : Unavailable;
}

QString Store::stateName(const QString &id) const
{
    switch (state(id)) {
    case Unavailable: return u"unavailable"_s;
    case Get: return u"get"_s;
    case Queued: return u"queued"_s;
    case Installing: return u"installing"_s;
    case Open: return u"open"_s;
    case Update: return u"update"_s;
    case Updating: return u"updating"_s;
    case Removing: return u"removing"_s;
    case Installed: return u"installed"_s;
    }
    return {};
}

double Store::progress(const QString &id) const
{
    const auto it = m_jobs.constFind(canonical(id));
    return it == m_jobs.constEnd() ? 0.0 : it->progress;
}

QString Store::statusText(const QString &id) const
{
    const auto it = m_jobs.constFind(canonical(id));
    return it == m_jobs.constEnd() ? QString() : it->status;
}

void Store::activate(const QString &any)
{
    const QString id = canonical(any);
    switch (state(id)) {
    case Get:
        install(id);
        break;
    case Update:
        update(id);
        break;
    case Open:
        if (!packageOf(id).isEmpty()) {
            if (m_packageKit && m_packageKit->launch(launcher(id)))
                Q_EMIT launched(id);
        } else if (m_backend && m_backend->launch(id)) {
            Q_EMIT launched(id);
        }
        break;
    case Queued:
    case Installing:
    case Updating:
        cancel(id);
        break;
    default:
        break;
    }
}

bool Store::install(const QString &any)
{
    const QString id = canonical(any), package = packageOf(id);
    if (state(id) != Get)
        return false;
    InstalledApp a;
    a.ref = package;
    if (const CatalogEntry *e = entry(id)) {
        a.origin = e->remote;
        if (package.isEmpty())
            a.ref = e->ref;
    }
    if (const auto i = m_indexOf.constFind(package); i != m_indexOf.constEnd() && !isAur(id))
        a.origin = m_index[*i].repo;
    startOn(id, PackageBackend::Operation::Install, a);
    return true;
}

bool Store::update(const QString &any)
{
    const QString id = canonical(any);
    if (state(id) != Update)
        return false;
    InstalledApp a = m_installed.value(id);
    if (isAur(id))
        a.ref = packageOf(id);
    startOn(id, PackageBackend::Operation::Update, a);
    return true;
}

bool Store::rebuild(const QString &id)
{
    const State st = state(id);
    if (!isAur(id) || !m_aurPackages.contains(packageOf(id)) || (st != Open && st != Installed && st != Update))
        return false;
    InstalledApp a;
    a.ref = packageOf(id);
    startOn(id, PackageBackend::Operation::Update, a);
    return true;
}

bool Store::uninstall(const QString &any)
{
    const QString id = canonical(any);
    const State st = state(id);
    if (st != Open && st != Update && st != Installed)
        return false;
    InstalledApp a = m_installed.value(id);
    if (const QString package = packageOf(id); !package.isEmpty())
        a.ref = package;
    startOn(id, PackageBackend::Operation::Uninstall, a);
    return true;
}

void Store::startOn(const QString &id, PackageBackend::Operation op, const InstalledApp &a)
{
    // what is installed goes the same way wherever it came from
    PackageBackend *b = isAur(id) && op == PackageBackend::Operation::Uninstall ? static_cast<PackageBackend *>(m_packageKit) : backendFor(id);
    if (!b)
        return;
    m_jobs.insert(id, Job{op, op != PackageBackend::Operation::Install, 0, b, {}});
    bump(id);
    b->start(op, id, a.ref, a.origin);
}

void Store::cancel(const QString &any)
{
    const QString id = canonical(any);
    if (!m_jobs.contains(id))
        return;
    if (m_question.value(u"id"_s) == id)
        answer(false);
    else if (PackageBackend *b = m_jobs[id].backend)
        b->cancel(id);
}

int Store::updateAll()
{
    int n = 0;
    const QStringList ids = updateIds();
    for (const QString &id : ids)
        n += update(id) ? 1 : 0;
    n += update(PackageKitBackend::kSystem) ? 1 : 0;
    return n;
}

void Store::onInstalled(const QList<InstalledApp> &apps)
{
    m_flatpaks = apps;
    m_installedKnown = true;
    merge();
}

void Store::onProgress(const QString &id, double fraction, const QString &status)
{
    auto it = m_jobs.find(id);
    if (it == m_jobs.end())
        return;
    it->started = true;
    it->progress = std::clamp(fraction, 0.0, 1.0);
    it->status = status;
    bump(id);
}

void Store::onFinished(const QString &id, bool ok, const QString &error)
{
    const auto it = m_jobs.constFind(id);
    if (it == m_jobs.constEnd())
        return;
    const auto op = it->op;
    m_jobs.erase(it);
    if (m_question.value(u"id"_s) == id) {
        m_question.clear();
        Q_EMIT questionChanged();
    }
    const QString package = packageOf(id);
    if (ok && (id == PackageKitBackend::kSystem || !package.isEmpty())) {
        if (op != PackageBackend::Operation::Uninstall && !isAur(id))
            m_system.clear();   // an installation brought everything up to date
        auto &have = isAur(id) ? m_foreign : m_packages;
        if (op == PackageBackend::Operation::Uninstall)
            have.remove(package);
        else if (!package.isEmpty())
            have.insert(package, QString());
        bump();
        refreshInstalled();
    } else if (ok) {
        switch (op) {
        case PackageBackend::Operation::Install:
            if (const CatalogEntry *e = m_catalog.find(id)) {
                InstalledApp a;
                a.id = id;
                a.ref = e->ref;
                a.origin = e->remote;
                a.version = e->version;
                m_installed.insert(id, a);
                m_flatpaks.append(a);
            }
            break;
        case PackageBackend::Operation::Update:
            if (auto i = m_installed.find(id); i != m_installed.end())
                i->updateAvailable = false;
            break;
        case PackageBackend::Operation::Uninstall:
            m_installed.remove(id);
            m_flatpaks.removeIf([&id](const InstalledApp &a) { return a.id == id; });
            break;
        }
        refreshInstalled();   // the backend's word (versions, sizes, related updates) replaces the optimistic state
    } else if (!error.isEmpty()) {
        setMessage(tr("%1: %2").arg(nameOf(id), error), hasLog(id) ? id : QString());
    }
    bump(id);
}

void Store::bump(const QString &id)
{
    ++m_revision;
    if (!id.isEmpty())
        Q_EMIT appStateChanged(id);
    Q_EMIT revisionChanged();
}

void Store::setMessage(const QString &m, const QString &log)
{
    if (m == m_message && log == m_messageLog)
        return;
    m_message = m;
    m_messageLog = log;
    Q_EMIT messageChanged();
}

void Store::clearMessage()
{
    setMessage(QString());
}

QStringList Store::updateIds() const
{
    QStringList ids;
    for (const auto &a : m_installed)
        if (a.updateAvailable || (m_jobs.contains(a.id) && m_jobs[a.id].op == PackageBackend::Operation::Update))
            ids << a.id;
    ids.sort();
    return ids;
}

QStringList Store::installedIds() const
{
    QStringList ids = m_installed.keys();
    ids.sort();
    return ids;
}

// ---------------------------------------------------------------- queries

QVariantMap Store::brief(const CatalogEntry &e) const
{
    const bool arch = !e.package.isEmpty();
    return {
        {u"id"_s, e.id},
        {u"name"_s, e.name},
        {u"summary"_s, e.summary},
        {u"icon"_s, iconUrl(e)},
        {u"category"_s, categoryTitle(e.categories)},
        {u"brand"_s, e.brandLight},
        {u"brandDark"_s, e.brandDark},
        {u"screenshot"_s, e.screenshots.isEmpty() ? QString() : e.screenshots.constFirst().thumbnail},
        {u"source"_s, arch ? u"arch"_s : u"flathub"_s},
        {u"sourceLabel"_s, arch ? tr("Arch") : e.remote == u"flathub" ? tr("Flathub") : e.remote},
    };
}

QVariantMap Store::briefArch(const pkg::RepoPackage &p) const
{
    return {{u"id"_s, QString(u"arch:"_s + p.name)}, {u"name"_s, p.name}, {u"summary"_s, p.description}, {u"icon"_s, QString()}, {u"category"_s, QString()},
            {u"source"_s, u"arch"_s}, {u"sourceLabel"_s, tr("Arch")}};
}

QVariantMap Store::briefAur(const QString &name) const
{
    const auto it = m_aurPackages.constFind(name);
    const bool known = it != m_aurPackages.constEnd();
    return {{u"id"_s, QString(u"aur:"_s + name)}, {u"name"_s, name}, {u"icon"_s, QString()}, {u"category"_s, QString()},
            {u"summary"_s, known ? it->description : m_aurChecked.isValid() ? tr("Not in the AUR (built or installed by hand)") : QString()},
            {u"source"_s, u"aur"_s}, {u"sourceLabel"_s, tr("AUR")}, {u"warnings"_s, known ? AurClient::warnings(*it) : QStringList()}};
}

QVariantMap Store::briefInstalled(const InstalledApp &a) const
{
    if (const CatalogEntry *e = m_catalog.find(a.id)) {
        QVariantMap m = brief(*e);
        m.insert(u"installedVersion"_s, a.version);
        return m;
    }
    // installed from a remote without metadata here: the id's last part is the best name we have
    return {
        {u"id"_s, a.id},
        {u"name"_s, a.id.section(u'.', -1)},
        {u"summary"_s, a.origin},
        {u"icon"_s, QString()},
        {u"category"_s, QString()},
        {u"installedVersion"_s, a.version},
    };
}

QVariantMap Store::app(const QString &any) const
{
    const QString id = canonical(any), package = packageOf(id);
    const CatalogEntry *e = entry(id);
    QLocale loc;
    if (!e && package.isEmpty()) {
        if (auto it = m_installed.constFind(id); it != m_installed.constEnd())
            return briefInstalled(*it);
        return {};
    }
    QVariantMap m;
    if (e) {
        m = brief(*e);
        QVariantList shots;
        for (const auto &s : e->screenshots)
            shots.append(QVariantMap{{u"thumbnail"_s, s.thumbnail}, {u"full"_s, s.full}, {u"caption"_s, s.caption}});
        m.insert(u"description"_s, e->description);
        m.insert(u"developer"_s, e->developer);
        m.insert(u"license"_s, e->license);
        m.insert(u"homepage"_s, e->homepage);
        m.insert(u"remote"_s, e->remote);
        m.insert(u"package"_s, e->package);
        m.insert(u"ref"_s, e->ref);
        m.insert(u"version"_s, e->version);
        m.insert(u"released"_s, e->released.isValid() ? loc.toString(e->released.date(), QLocale::ShortFormat) : QString());
        m.insert(u"releaseNotes"_s, e->releaseNotes);
        m.insert(u"screenshots"_s, shots);
        m.insert(u"categories"_s, e->categories);
        m.insert(u"verified"_s, e->verified);
    }
    if (isAur(id)) {
        const auto it = m_aurPackages.constFind(package);
        if (it == m_aurPackages.constEnd() && !m_foreign.contains(package))
            return {};
        m = briefAur(package);
        m.insert(u"package"_s, package);
        m.insert(u"remote"_s, u"aur"_s);
        if (it != m_aurPackages.constEnd()) {
            const auto day = [&loc](const QDateTime &t) { return t.isValid() ? loc.toString(t.toLocalTime().date(), QLocale::ShortFormat) : QString(); };
            m.insert(u"version"_s, it->version);
            m.insert(u"license"_s, it->licenses.join(u", "_s));
            m.insert(u"homepage"_s, it->url);
            m.insert(u"votes"_s, it->votes);
            m.insert(u"popularity"_s, loc.toString(it->popularity, 'f', 2));
            m.insert(u"maintainer"_s, it->maintainer);
            m.insert(u"modified"_s, day(it->modified));
            m.insert(u"submitted"_s, day(it->submitted));
            m.insert(u"outOfDate"_s, day(it->outOfDate));
            m.insert(u"depends"_s, it->depends.join(u", "_s));
            m.insert(u"page"_s, QString(u"https://aur.archlinux.org/packages/"_s + QString::fromLatin1(QUrl::toPercentEncoding(package))));
            m.insert(u"vcs"_s, pkg::isVcs(package));
        }
    } else if (!package.isEmpty()) {
        const auto i = m_indexOf.constFind(package);
        if (!e) {
            if (i == m_indexOf.constEnd())
                return {};
            m = briefArch(m_index[*i]);
            m.insert(u"package"_s, package);
        }
        if (i != m_indexOf.constEnd()) {     // the version there is, not the newest one the author has written about
            m.insert(u"version"_s, m_index[*i].version);
            m.insert(u"remote"_s, m_index[*i].repo);
        }
        const auto d = m_details.value(package);
        if (!e) {
            m.insert(u"license"_s, d.value(u"Licenses"_s));
            m.insert(u"homepage"_s, d.value(u"URL"_s));
        }
        m.insert(u"depends"_s, d.value(u"Depends On"_s));
        m.insert(u"size"_s, d.value(u"Installed Size"_s));
    }
    if (auto it = m_installed.constFind(id); it != m_installed.constEnd()) {
        m.insert(u"installedVersion"_s, it->version);
        m.insert(u"installedSize"_s, it->installedSize ? loc.formattedDataSize(qint64(it->installedSize), 1, QLocale::DataSizeSIFormat).replace(u"kB"_s, u"KB"_s) : QString());
        m.insert(u"installation"_s, it->installation);
    } else if (const auto &have = isAur(id) ? m_foreign : m_packages; !package.isEmpty() && have.contains(package)) {
        m.insert(u"installedVersion"_s, have.value(package));
        m.insert(u"installation"_s, u"arch"_s);
    }
    return m;
}

QVariantList Store::apps(const QStringList &ids) const
{
    QVariantList out;
    for (const QString &id : ids)
        if (const CatalogEntry *e = m_catalog.find(id))
            out.append(brief(*e));
    return out;
}

QVariantList Store::search(const QString &text, int limit) const
{
    // Flathub's, Arch's and the AUR's each keep their order; between them a better match comes first
    const QString q = text.trimmed();
    QList<std::pair<int, QVariantMap>> hits;
    for (const CatalogEntry *e : m_catalog.search(q, limit))
        hits.append({Catalog::rank(*e, q), brief(*e)});
    for (const QVariant &v : archSearch(q, limit)) {
        const QVariantMap m = v.toMap();
        const QString name = m.value(u"name"_s).toString();
        hits.append({name.startsWith(q, Qt::CaseInsensitive) ? 0 : name.contains(q, Qt::CaseInsensitive) ? 1 : 3, m});
    }
    std::stable_sort(hits.begin(), hits.end(), [](const auto &a, const auto &b) { return a.first < b.first; });
    QVariantList out;
    for (const auto &h : std::as_const(hits))
        if (limit < 0 || out.size() < limit)
            out.append(h.second);
    // strangers' packages last, however well they match
    if (q == m_aurQuery)
        for (const QString &n : m_aurResults.mid(0, 20))
            out.append(briefAur(n));
    return out;
}

QVariantList Store::archSearch(const QString &text, int limit) const
{
    const QString q = text.trimmed();
    if (q.isEmpty())
        return {};
    QList<std::pair<int, QVariantMap>> hits;
    for (const CatalogEntry *e : m_arch.search(q, -1))
        hits.append({e->package.compare(q, Qt::CaseInsensitive) == 0 ? 0 : 1 + Catalog::rank(*e, q), brief(*e)});
    for (const auto &p : m_index) {
        if (m_archByPackage.contains(p.name))
            continue;      // its apps are there already
        const int rank = p.name.compare(q, Qt::CaseInsensitive) == 0 ? 0 : p.name.startsWith(q, Qt::CaseInsensitive) ? 1 : p.name.contains(q, Qt::CaseInsensitive) ? 2
                       : p.description.contains(q, Qt::CaseInsensitive) ? 5 : -1;
        if (rank >= 0)
            hits.append({rank, briefArch(p)});
    }
    std::stable_sort(hits.begin(), hits.end(), [](const auto &a, const auto &b) { return a.first < b.first; });
    QVariantList out;
    for (const auto &h : std::as_const(hits)) {
        if (limit >= 0 && out.size() >= limit)
            break;
        out.append(h.second);
    }
    return out;
}

QVariantList Store::archApps() const
{
    QVariantList out;
    for (const auto &e : m_arch.entries())
        out.append(brief(e));
    return out;
}

QVariantList Store::archInstalled() const
{
    QStringList names;
    for (auto it = m_packages.cbegin(); it != m_packages.cend(); ++it)
        if (m_chosen.contains(it.key()))
            names << it.key();
    names.sort(Qt::CaseInsensitive);
    QVariantList out;
    for (const QString &n : std::as_const(names)) {
        if (const CatalogEntry *e = m_arch.find(m_archByPackage.value(n)))
            out.append(brief(*e));
        else if (const auto i = m_indexOf.constFind(n); i != m_indexOf.constEnd())
            out.append(briefArch(m_index[*i]));
    }
    return out;
}

void Store::loadDetails(const QString &any)
{
    const QString id = canonical(any), package = packageOf(id);
    if (isAur(id)) {
        if (m_aur && pkg::validName(package))
            m_aur->client()->info({package}, [this](const QList<AurPackage> &list, const QString &) {
                remember(list);
                bump();
            });
    } else if (!package.isEmpty() && m_packageKit && !m_details.contains(package)) {
        m_packageKit->details(package);
    }
}

QVariantList Store::otherSources(const QString &any) const
{
    QVariantList out;
    const CatalogEntry *e = entry(canonical(any));
    if (!e)
        return out;
    const QStringList keys = Catalog::sameAppKeys(*e);
    for (const CatalogEntry &o : e->package.isEmpty() ? m_arch.entries() : m_catalog.entries())
        for (const QString &k : Catalog::sameAppKeys(o))
            if (keys.contains(k)) {
                out.append(brief(o));
                break;
            }
    return out;
}

// ---------------------------------------------------------------- the AUR

void Store::remember(const QList<AurPackage> &packages)
{
    for (const auto &p : packages)
        m_aurPackages.insert(p.name, p);
}

void Store::searchAur(const QString &text)
{
    const QString q = text.trimmed();
    if (q == m_aurQuery)
        return;
    m_aurQuery = q;
    m_aurError.clear();
    m_aurResults.clear();
    m_aurDelay.stop();
    m_aurSearching = q.size() >= 2 && m_aur;
    if (m_aurSearching)
        m_aurDelay.start();
    ++m_aurRevision;
    Q_EMIT aurChanged();
}

QVariantList Store::aurResults() const
{
    QVariantList out;
    for (const QString &n : m_aurResults.mid(0, 200))
        out.append(briefAur(n));
    return out;
}

QVariantList Store::aurInstalled() const
{
    QStringList names;
    for (auto it = m_foreign.cbegin(); it != m_foreign.cend(); ++it)
        if (!ownPackage(it.key()))
            names << it.key();
    names.sort(Qt::CaseInsensitive);
    QVariantList out;
    for (const QString &n : std::as_const(names))
        out.append(briefAur(n));
    return out;
}

QStringList Store::aurUpdateIds() const
{
    QStringList ids;
    for (auto it = m_foreign.cbegin(); it != m_foreign.cend(); ++it) {
        const QString id = u"aur:"_s + it.key();
        if (const State st = state(id); st == Update || st == Updating)
            ids << id;
    }
    ids.sort();
    return ids;
}

QVariantList Store::aurUpdates() const
{
    QVariantList out;
    for (const QString &id : aurUpdateIds()) {
        QVariantMap m = briefAur(packageOf(id));
        const QString have = m_foreign.value(packageOf(id)), now = m_aurPackages.value(packageOf(id)).version;
        m.insert(u"summary"_s, have.isEmpty() || have == now ? now : QString(have + u" \u2192 "_s + now));
        out.append(m);
    }
    return out;
}

void Store::checkAur(bool now)
{
    if (!m_aur || !m_aur->available() || m_aurChecking)
        return;
    if (!now && m_aurChecked.isValid() && m_aurChecked.secsTo(QDateTime::currentDateTimeUtc()) < 600)
        return;
    if (!m_packagesKnown) {
        m_aurWanted = true;
        return;
    }
    QStringList names;
    for (auto it = m_foreign.cbegin(); it != m_foreign.cend(); ++it)
        if (!ownPackage(it.key()) && pkg::validName(it.key()))
            names << it.key();
    m_aurChecking = true;
    bump();
    m_aur->client()->info(names, [this](const QList<AurPackage> &list, const QString &error) {
        m_aurChecking = false;
        m_aurCheckError = error;
        if (error.isEmpty()) {
            remember(list);
            m_aurChecked = QDateTime::currentDateTimeUtc();
        }
        bump();
    });
}

void Store::answerReview(bool yes)
{
    if (m_aur && !m_review.isEmpty())
        m_aur->consent(m_review.value(u"id"_s).toString(), yes);
}

void Store::chooseProvider(const QString &dep, const QString &package)
{
    if (m_aur && !m_review.isEmpty())
        m_aur->choose(m_review.value(u"id"_s).toString(), dep, package);
}

bool Store::hasLog(const QString &id) const
{
    return m_aur && m_aur->log()->count() > 0 && m_aur->logId() == id;
}

QVariantList Store::section(const QString &id, int limit) const
{
    // curated picks first (featured.json "sections".<id>.ids), then the rest of the category in catalog order
    QVariantList out;
    QSet<QString> seen;
    const QJsonArray picks = m_featured.value(u"sections"_s).toObject().value(id).toObject().value(u"ids"_s).toArray();
    for (const auto &v : picks) {
        if (limit >= 0 && out.size() >= limit)
            return out;
        if (const CatalogEntry *e = m_catalog.find(v.toString()); e && !seen.contains(e->id)) {
            seen.insert(e->id);
            out.append(brief(*e));
        }
    }
    for (const CatalogEntry *e : m_catalog.inCategory(id)) {
        if (limit >= 0 && out.size() >= limit)
            break;
        if (!seen.contains(e->id))
            out.append(brief(*e));
    }
    return out;
}

QVariantMap Store::sectionInfo(const QString &id) const
{
    for (const auto &s : Catalog::sections())
        if (s.id == id)
            return {{u"id"_s, s.id}, {u"title"_s, s.title}, {u"symbol"_s, s.symbol}, {u"kind"_s, u"section"_s},
                    {u"hero"_s, curated(QJsonObject{{u"heroes"_s, QJsonArray{m_featured.value(u"sections"_s).toObject()
                                                                            .value(id).toObject().value(u"hero"_s)}}})
                                    .value(0)}};
    for (const auto &c : Catalog::categories())
        if (c.id == id)
            return {{u"id"_s, c.id}, {u"title"_s, c.title}, {u"symbol"_s, c.symbol}, {u"kind"_s, u"category"_s}};
    return {};
}

QVariantList Store::categories() const
{
    QVariantList out;
    for (const auto &c : Catalog::categories()) {
        int n = 0;
        for (const auto &e : m_catalog.entries())
            n += e.categories.contains(c.id) ? 1 : 0;
        out.append(QVariantMap{{u"id"_s, c.id}, {u"title"_s, c.title}, {u"symbol"_s, c.symbol}, {u"tint"_s, c.tint},
                               {u"count"_s, n}});
    }
    return out;
}

// featured.json cards: {"id", "eyebrow", "title", "subtitle"} merged with the app's brief; unknown ids are skipped
QVariantList Store::curated(const QJsonObject &o) const
{
    QVariantList out;
    const QJsonArray arr = o.value(u"heroes"_s).toArray();
    for (const auto &v : arr) {
        const QJsonObject card = v.toObject();
        const CatalogEntry *e = m_catalog.find(card.value(u"id"_s).toString());
        if (!e)
            continue;
        QVariantMap m = brief(*e);
        m.insert(u"eyebrow"_s, card.value(u"eyebrow"_s).toString());
        m.insert(u"title"_s, card.value(u"title"_s).toString(e->name));
        m.insert(u"subtitle"_s, card.value(u"subtitle"_s).toString(e->summary));
        out.append(m);
    }
    return out;
}

QVariantMap Store::featured() const
{
    QVariantMap out;
    out.insert(u"heroes"_s, curated(m_featured));
    out.insert(u"stories"_s, curated(QJsonObject{{u"heroes"_s, m_featured.value(u"stories"_s)}}));
    QVariantList shelves;
    const QJsonArray arr = m_featured.value(u"shelves"_s).toArray();
    for (const auto &v : arr) {
        const QJsonObject s = v.toObject();
        QStringList ids;
        for (const auto &id : s.value(u"ids"_s).toArray())
            ids << id.toString();
        const QVariantList list = apps(ids);
        if (!list.isEmpty())
            shelves.append(QVariantMap{{u"title"_s, s.value(u"title"_s).toString()},
                                       {u"section"_s, s.value(u"section"_s).toString()}, {u"apps"_s, list}});
    }
    out.insert(u"shelves"_s, shelves);
    return out;
}

QVariantList Store::updates() const
{
    QVariantList out;
    for (const QString &id : updateIds())
        out.append(briefInstalled(m_installed[id]));
    return out;
}

QVariantList Store::installed() const
{
    QVariantList out;
    for (const QString &id : installedIds())
        out.append(briefInstalled(m_installed[id]));
    std::stable_sort(out.begin(), out.end(), [](const QVariant &a, const QVariant &b) {
        return a.toMap().value(u"name"_s).toString().compare(b.toMap().value(u"name"_s).toString(),
                                                               Qt::CaseInsensitive) < 0;
    });
    return out;
}

} // namespace appstore
