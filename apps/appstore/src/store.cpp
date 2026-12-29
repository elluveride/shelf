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

void Store::setPackageKit(PackageKitBackend *pk)
{
    m_packageKit = pk;
    if (!pk)
        return;
    connect(pk, &PackageBackend::installedListed, this, [this](const QList<InstalledApp> &apps) {
        m_packages.clear();
        for (const auto &a : apps)
            m_packages.insert(a.id, a.version);
        merge();
    });
    connect(pk, &PackageBackend::progress, this, &Store::onProgress);
    connect(pk, &PackageBackend::finished, this, &Store::onFinished);
    connect(pk, &PackageBackend::question, this, &Store::onQuestion);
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

PackageBackend *Store::backendFor(const QString &id) const
{
    const CatalogEntry *e = m_catalog.find(id);
    if (id == PackageKitBackend::kSystem || (e && !e->package.isEmpty()))
        return m_packageKit;
    return m_backend;
}

void Store::onQuestion(const QString &id, const QVariantMap &sheet)
{
    m_question = sheet;
    m_question.insert(u"id"_s, id);
    if (const CatalogEntry *e = m_catalog.find(id)) {
        m_question.insert(u"icon"_s, iconUrl(*e));
    }
    m_question.insert(u"title"_s, sheet.value(u"title"_s).toString().replace(u"{app}"_s, m_catalog.find(id) ? m_catalog.find(id)->name : id));
    Q_EMIT questionChanged();
}

void Store::answer(bool yes)
{
    const QString id = m_question.value(u"id"_s).toString();
    if (id.isEmpty())
        return;
    m_question.clear();
    Q_EMIT questionChanged();
    if (m_packageKit)
        m_packageKit->answer(id, yes);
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

// One entry per app (Catalog::choose depends on what is installed), and the installed ones of both kinds
void Store::merge()
{
    QSet<QString> flatpaks;
    for (const auto &a : std::as_const(m_flatpaks))
        flatpaks.insert(a.id);
    const QList<CatalogEntry> shown = Catalog::choose(m_all, flatpaks, QSet<QString>(m_packages.keyBegin(), m_packages.keyEnd()));
    QStringList ids;
    for (const auto &e : shown)
        ids << e.id + u'|' + e.package;
    if (ids != m_shown) {
        m_shown = ids;
        m_catalog.setEntries(shown);
        ++m_catalogRevision;
        Q_EMIT catalogChanged();
    }
    m_installed.clear();
    for (const auto &e : m_catalog.entries()) {
        if (e.package.isEmpty() || !m_packages.contains(e.package))
            continue;
        InstalledApp a;
        a.id = e.id;
        a.ref = e.package;
        a.origin = e.remote;
        a.installation = u"arch"_s;
        a.version = m_packages[e.package];
        m_installed.insert(a.id, a);
    }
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
    m_all = std::move(entries);
    m_shown = {QString()};   // new texts and icons count as a change too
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
    if (m_packageKit && m_packageKit->available())
        m_packageKit->listInstalled();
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

Store::State Store::state(const QString &id) const
{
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
    if (auto it = m_installed.constFind(id); it != m_installed.constEnd())
        return it->updateAvailable ? Update : Open;
    const CatalogEntry *e = m_catalog.find(id);
    const PackageBackend *b = backendFor(id);
    return e && !e->ref.isEmpty() && b && b->available() ? Get : Unavailable;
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
    }
    return {};
}

double Store::progress(const QString &id) const
{
    const auto it = m_jobs.constFind(id);
    return it == m_jobs.constEnd() ? 0.0 : it->progress;
}

void Store::activate(const QString &id)
{
    switch (state(id)) {
    case Get:
        install(id);
        break;
    case Update:
        update(id);
        break;
    case Open:
        if (const CatalogEntry *e = m_catalog.find(id); e && !e->package.isEmpty()) {
            if (m_packageKit && m_packageKit->launch(e->launchable))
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

bool Store::install(const QString &id)
{
    if (state(id) != Get)
        return false;
    const CatalogEntry *e = m_catalog.find(id);
    m_jobs.insert(id, Job{PackageBackend::Operation::Install});
    bump(id);
    backendFor(id)->start(PackageBackend::Operation::Install, id, e->ref, e->remote);
    return true;
}

bool Store::update(const QString &id)
{
    if (state(id) != Update)
        return false;
    startOn(id, PackageBackend::Operation::Update, m_installed.value(id));
    return true;
}

bool Store::uninstall(const QString &id)
{
    const State s = state(id);
    if (s != Open && s != Update)
        return false;
    startOn(id, PackageBackend::Operation::Uninstall, m_installed.value(id));
    return true;
}

void Store::startOn(const QString &id, PackageBackend::Operation op, const InstalledApp &a)
{
    PackageBackend *b = a.installation == u"arch" ? static_cast<PackageBackend *>(m_packageKit) : backendFor(id);
    if (!b)
        return;
    m_jobs.insert(id, Job{op, true});
    bump(id);
    b->start(op, id, a.ref, a.origin);
}

void Store::cancel(const QString &id)
{
    if (!m_jobs.contains(id))
        return;
    if (m_question.value(u"id"_s) == id)
        answer(false);
    else if (PackageBackend *b = backendFor(id))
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

void Store::onProgress(const QString &id, double fraction, const QString &)
{
    auto it = m_jobs.find(id);
    if (it == m_jobs.end())
        return;
    it->started = true;
    it->progress = std::clamp(fraction, 0.0, 1.0);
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
    const CatalogEntry *entry = m_catalog.find(id);
    if (ok && (id == PackageKitBackend::kSystem || (entry && !entry->package.isEmpty()))) {
        if (op != PackageBackend::Operation::Uninstall)
            m_system.clear();   // an installation brought everything up to date
        if (entry && op == PackageBackend::Operation::Install)
            m_packages.insert(entry->package, QString());
        else if (entry && op == PackageBackend::Operation::Uninstall)
            m_packages.remove(entry->package);
        merge();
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
        const CatalogEntry *e = m_catalog.find(id);
        setMessage(tr("%1: %2").arg(e ? e->name : id == PackageKitBackend::kSystem ? tr("Arch Linux") : id, error));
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

void Store::setMessage(const QString &m)
{
    if (m == m_message)
        return;
    m_message = m;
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
    return {
        {u"id"_s, e.id},
        {u"name"_s, e.name},
        {u"summary"_s, e.summary},
        {u"icon"_s, iconUrl(e)},
        {u"category"_s, categoryTitle(e.categories)},
        {u"brand"_s, e.brandLight},
        {u"brandDark"_s, e.brandDark},
        {u"screenshot"_s, e.screenshots.isEmpty() ? QString() : e.screenshots.constFirst().thumbnail},
    };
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

QVariantMap Store::app(const QString &id) const
{
    const CatalogEntry *e = m_catalog.find(id);
    if (!e) {
        if (auto it = m_installed.constFind(id); it != m_installed.constEnd())
            return briefInstalled(*it);
        return {};
    }
    QVariantMap m = brief(*e);
    QVariantList shots;
    for (const auto &s : e->screenshots)
        shots.append(QVariantMap{{u"thumbnail"_s, s.thumbnail}, {u"full"_s, s.full}, {u"caption"_s, s.caption}});
    QLocale loc;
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
    if (auto it = m_installed.constFind(id); it != m_installed.constEnd()) {
        m.insert(u"installedVersion"_s, it->version);
        m.insert(u"installedSize"_s, it->installedSize ? loc.formattedDataSize(qint64(it->installedSize), 1, QLocale::DataSizeSIFormat).replace(u"kB"_s, u"KB"_s) : QString());
        m.insert(u"installation"_s, it->installation);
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
    QVariantList out;
    for (const CatalogEntry *e : m_catalog.search(text, limit))
        out.append(brief(*e));
    return out;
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
