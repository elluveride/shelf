#include "aurbackend.h"
#include "packagekit.h"

#include <QDateTime>
#include <QDir>
#include <QJsonDocument>
#include <QJsonObject>
#include <QLocale>
#include <QProcessEnvironment>
#include <QRegularExpression>
#include <QSaveFile>
#include <QStandardPaths>
#include <QStorageInfo>
#include <QThread>
#include <QTimer>

#include <filesystem>
#include <memory>

using namespace Qt::StringLiterals;
using appstore::pkg::parseDep;

namespace appstore
{

namespace
{

constexpr int kMaxBases = 40, kMaxFiles = 400, kLogRows = 20000;
constexpr qint64 kMaxSource = 20 << 20, kNeededSpace = 500ll << 20;

QString arch()
{
    const QString a = QSysInfo::currentCpuArchitecture();
    return a == u"arm64" ? u"aarch64"_s : a;
}

bool isSha(const QString &s)
{
    static const QRegularExpression re(uR"(\A[0-9a-f]{40,64}\z)"_s);
    return re.match(s).hasMatch();
}

// Deletes a build's folder: Go's module folders are read-only, and links in it are removed, never followed
void removeTree(const QString &path)
{
    namespace fs = std::filesystem;
    const fs::path p(QFile::encodeName(path).constData());
    std::error_code e;
    if (fs::is_directory(fs::symlink_status(p, e))) {
        fs::permissions(p, fs::perms::owner_all, fs::perm_options::add, e);
        for (fs::recursive_directory_iterator it(p, fs::directory_options::skip_permission_denied, e), last; !e && it != last; it.increment(e))
            if (it->is_directory(e) && !it->is_symlink(e))
                fs::permissions(it->path(), fs::perms::owner_all, fs::perm_options::add, e);
    }
    fs::remove_all(p, e);
}

QStringList textLines(const QByteArray &data)
{
    QStringList l = QString::fromUtf8(data).split(u'\n');
    if (!l.isEmpty() && l.constLast().isEmpty())
        l.removeLast();
    return l;
}

QJsonObject readState(const QString &dir)
{
    QFile f(dir + u"/installed.json"_s);
    return f.open(QIODevice::ReadOnly) ? QJsonDocument::fromJson(f.readAll()).object() : QJsonObject();
}

QString joined(const QStringList &l) { return l.mid(0, 8).join(u", "_s) + (l.size() > 8 ? u" \u2026"_s : QString()); }

} // namespace

// ---------------------------------------------------------------- the log

QVariant LogModel::data(const QModelIndex &i, int role) const
{
    return i.isValid() && i.row() < m_lines.size() && role == Qt::UserRole ? m_lines[i.row()] : QVariant();
}

void LogModel::open(const QString &path)
{
    beginResetModel();
    m_lines.clear();
    endResetModel();
    m_file.close();
    m_file.setFileName(path);
    if (!m_file.open(QIODevice::WriteOnly | QIODevice::Truncate))
        qWarning("shelf-appstore: %s can't be written", qPrintable(path));
    Q_EMIT countChanged();
}

void LogModel::append(const QStringList &lines)
{
    if (lines.isEmpty())
        return;
    if (m_file.isOpen()) {
        m_file.write((lines.join(u'\n') + u'\n').toUtf8());
        m_file.flush();
    }
    if (const qsizetype over = m_lines.size() + lines.size() - kLogRows; over > 0 && !m_lines.isEmpty()) {
        const qsizetype n = std::min(over, m_lines.size());
        beginRemoveRows({}, 0, int(n) - 1);
        m_lines.remove(0, n);
        endRemoveRows();
    }
    beginInsertRows({}, int(m_lines.size()), int(m_lines.size() + lines.size()) - 1);
    m_lines += lines;
    endInsertRows();
    Q_EMIT countChanged();
}

// ---------------------------------------------------------------- jobs

AurBackend::AurBackend(QObject *parent)
    : PackageBackend(parent)
    , m_pk(new PackageKitBackend(this))
    , m_cache(QStandardPaths::writableLocation(QStandardPaths::GenericCacheLocation) + u"/shelf/aur"_s)
    , m_data(QStandardPaths::writableLocation(QStandardPaths::GenericDataLocation) + u"/shelf/aur"_s)
    , m_pacman(qEnvironmentVariable("SHELF_APPSTORE_PACMAN", u"/usr/bin/pacman"_s))
    , m_pkexec(qEnvironmentVariable("SHELF_APPSTORE_PKEXEC", u"/usr/bin/pkexec"_s))
    , m_db(qEnvironmentVariable("SHELF_APPSTORE_PACMAN_DB", u"/var/lib/pacman"_s))
{
    connect(m_pk, &PackageBackend::question, this, [this](const QString &, const QVariantMap &sheet) { ask(Ask::PackageKit, sheet); });
    connect(m_pk, &PackageBackend::finished, this, [this](const QString &, bool ok, const QString &error) {
        m_ask = Ask::None;
        if (!m_busy || !m_then)
            return;
        const auto then = std::exchange(m_then, nullptr);
        ok ? then() : end(false, error);
    });
}

AurBackend::~AurBackend()
{
    ++m_turn;
    if (m_process) {
        m_process->disconnect(this);
        m_process->kill();
        m_process->waitForFinished(2000);
    }
    if (m_root) {   // it goes on without the store; a QProcess that is deleted would wait for it
        m_root->disconnect(this);
        m_root->setParent(nullptr);
        m_root->terminate();   // ends the question for the password; a pacman that is at work belongs to root and doesn't hear it
    }
}

QString AurBackend::unavailableReason() const
{
    return available() ? QString() : tr("PackageKit is not installed, and packages from the AUR are installed through it.");
}

QString AurBackend::builtMaintainer(const QString &base) const
{
    return readState(m_data).value(base).toObject().value(u"maintainer"_s).toString();
}

void AurBackend::start(Operation op, const QString &id, const QString &package, const QString &)
{
    m_queue.append({op, id, package});
    QTimer::singleShot(0, this, &AurBackend::next);
}

void AurBackend::next()
{
    if (m_busy || m_queue.isEmpty())
        return;
    m_busy = true;
    ++m_turn;
    const Job job = m_queue.constFirst();
    if (!available())
        return end(false, unavailableReason());
    if (job.op == Operation::Uninstall || !pkg::validName(job.package))
        return end(false, tr("It isn\u2019t a package of the AUR."));
    begin();
}

void AurBackend::end(bool ok, const QString &error)
{
    const Job job = m_queue.takeFirst();
    if (ok)
        for (const QString &base : std::as_const(m_order))
            removeTree(folder(base) + u"/work"_s);
    m_busy = false;
    ++m_turn;
    m_then = nullptr;
    if (m_ask == Ask::Review)
        Q_EMIT review(job.id, {});
    m_ask = Ask::None;
    m_nodes.clear();
    m_open.clear();
    m_chosen.clear();
    if (!error.isEmpty() && m_logId == job.id)
        m_log.append({QString(), pkg::visible(error)});
    Q_EMIT finished(job.id, ok, error);
    QTimer::singleShot(0, this, &AurBackend::next);
}

void AurBackend::cancel(const QString &id)
{
    for (qsizetype i = 0; i < m_queue.size(); ++i) {
        if (m_queue[i].id != id)
            continue;
        if (i > 0 || !m_busy) {
            m_queue.removeAt(i);
            Q_EMIT finished(id, false, QString());
        } else if (m_root) {
            m_rootStop = true;        // while the password is asked for; after that it is pacman's, and its end ends the job
            m_root->terminate();
        } else if (m_then) {
            m_pk->cancel(id);         // PackageKit decides whether it can still stop; its answer ends the job
        } else {
            if (m_process) {          // bwrap takes everything that runs in the sandbox with it
                m_process->disconnect(this);
                connect(m_process, &QProcess::finished, m_process, &QObject::deleteLater);
                m_process->kill();
                m_process = nullptr;
            }
            end(false);
        }
        return;
    }
}

void AurBackend::ask(Ask what, const QVariantMap &sheet)
{
    m_ask = what;
    Q_EMIT question(m_queue.constFirst().id, sheet);
}

void AurBackend::answer(const QString &id, bool yes)
{
    if (!m_busy || m_queue.constFirst().id != id || m_ask == Ask::Review)
        return;
    const Ask was = std::exchange(m_ask, Ask::None);
    if (was == Ask::PackageKit)
        return m_pk->answer(id, yes);
    if (was == Ask::None)
        return;
    if (!yes)
        return end(false);
    switch (was) {
    case Ask::Tools:
        withPackages({u"core/base-devel"_s, u"extra/git"_s, u"extra/bubblewrap"_s}, [this] { begin(); });
        break;
    case Ask::Keys:
        fetchKeys(missingKeys());
        break;
    case Ask::Conflicts:
        installFiles(true);
        break;
    default:
        break;
    }
}

void AurBackend::status(const QString &text)
{
    const double steps = 2.0 * std::max<qsizetype>(1, m_order.size()) + 1;
    Q_EMIT progress(m_queue.constFirst().id, m_order.isEmpty() ? 0.0 : std::min(0.98, (2.0 * m_at + 1) / steps), text);
}

void AurBackend::withPackages(const QStringList &repoPackages, std::function<void()> then)
{
    QStringList missing;
    m_installed = pkg::readInstalled(m_db);
    for (const QString &p : repoPackages)
        if (!m_installed.contains(p.section(u'/', 1)))
            missing << p;
    if (missing.isEmpty())
        return then();
    status(tr("Installing what it needs\u2026"));
    m_then = std::move(then);
    m_pk->installPackages(m_queue.constFirst().id, missing);
}

// ---------------------------------------------------------------- programs

void AurBackend::run(const QString &program, const QStringList &args, Done done, const QByteArray &input, bool logged)
{
    auto *p = new QProcess(this);
    m_process = p;
    // Nothing of the user's own configuration, except how to reach the network
    const auto mine = QProcessEnvironment::systemEnvironment();
    QProcessEnvironment env;
    for (const auto &k : {u"PATH"_s, u"http_proxy"_s, u"https_proxy"_s, u"all_proxy"_s, u"no_proxy"_s, u"HTTP_PROXY"_s, u"HTTPS_PROXY"_s, u"ALL_PROXY"_s, u"NO_PROXY"_s})
        if (mine.contains(k))
            env.insert(k, mine.value(k));
    env.insert(u"LC_ALL"_s, u"C.UTF-8"_s);       // messages are parsed
    env.insert(u"GIT_CONFIG_NOSYSTEM"_s, u"1"_s);
    env.insert(u"GIT_CONFIG_GLOBAL"_s, u"/dev/null"_s);
    env.insert(u"GIT_TERMINAL_PROMPT"_s, u"0"_s);
    env.insert(u"GIT_ALLOW_PROTOCOL"_s, AurClient::server().scheme());
    p->setProcessEnvironment(env);
    p->setWorkingDirectory(u"/"_s);
    if (input.isEmpty())
        p->setStandardInputFile(QProcess::nullDevice());
    if (logged) {
        p->setProcessChannelMode(QProcess::MergedChannels);
        m_rest.clear();
        connect(p, &QProcess::readyRead, this, [this] { logOutput(false); });
    }
    connect(p, &QProcess::finished, this, [this, p, done, logged, turn = m_turn](int code, QProcess::ExitStatus s) {
        if (logged && m_process == p)
            logOutput(true);
        if (m_process == p)
            m_process = nullptr;
        p->deleteLater();
        if (turn == m_turn)
            done(s == QProcess::NormalExit ? code : -1, logged ? QByteArray() : p->readAllStandardOutput(), logged ? QByteArray() : p->readAllStandardError());
    });
    connect(p, &QProcess::errorOccurred, this, [this, p, done, turn = m_turn](QProcess::ProcessError e) {
        if (e != QProcess::FailedToStart)
            return;
        m_process = nullptr;
        p->deleteLater();
        if (turn == m_turn)
            done(-1, {}, {});
    });
    p->start(program, args);
    if (!input.isEmpty()) {
        p->write(input);
        p->closeWriteChannel();
    }
}

void AurBackend::git(const QString &base, const QStringList &args, Done done, const QByteArray &input)
{
    run(u"git"_s, QStringList{u"--git-dir="_s + folder(base) + u"/git"_s, u"-c"_s, u"core.hooksPath=/dev/null"_s, u"-c"_s, u"gc.auto=0"_s} + args, std::move(done), input);
}

void AurBackend::logOutput(bool all)
{
    static const QRegularExpression escape(u"\x1b(\\[[0-9;?]*[A-Za-z]|\\][^\x07]*\x07|[()][A-Z0-9])"_s);
    m_rest += m_process->readAll();
    qsizetype cut = all ? m_rest.size() : m_rest.lastIndexOf('\n') + 1;
    if (!all && cut == 0 && m_rest.size() > 65536)
        cut = m_rest.size();
    QStringList lines = textLines(m_rest.left(cut));
    m_rest.remove(0, cut);
    for (QString &l : lines) {
        l.remove(escape);
        while (l.endsWith(u'\r'))
            l.chop(1);
        l = pkg::visible(l.mid(l.lastIndexOf(u'\r') + 1));     // a progress bar: how it ended
        if (l.startsWith(u"==> Retrieving sources"))
            status(tr("Downloading the sources\u2026"));
        else if (l.startsWith(u"==> Starting ") || l.startsWith(u"==> Extracting"))
            status(tr("Building\u2026"));
        else if (l.startsWith(u"==> Creating package"))
            status(tr("Packing\u2026"));
    }
    m_log.append(lines);
}

// ---------------------------------------------------------------- what belongs to it

void AurBackend::begin()
{
    m_nodes.clear();
    m_open.clear();
    m_order.clear();
    m_repo.clear();
    m_options.clear();
    m_files.clear();
    m_built.clear();
    m_builtNames.clear();
    m_at = 0;
    m_installed = pkg::readInstalled(m_db);
    if (m_installed.isEmpty())
        return end(false, tr("The list of installed packages can\u2019t be read."));
    QStringList tools;
    for (const auto &t : {u"base-devel"_s, u"git"_s, u"bubblewrap"_s})
        if (!m_installed.contains(t))
            tools << t;
    if (!tools.isEmpty())
        return ask(Ask::Tools, {{u"title"_s, tr("Building packages from the AUR needs more software.")},
                                {u"info"_s, tr("Not installed yet: %1. Install it from Arch\u2019s repositories first?").arg(tools.join(u", "_s))},
                                {u"action"_s, tr("Install")}, {u"destructive"_s, false}});
    status(tr("Looking it up\u2026"));
    m_client.info({m_queue.constFirst().package}, [this, turn = m_turn](const QList<AurPackage> &list, const QString &error) {
        if (turn != m_turn)
            return;
        if (!error.isEmpty() || list.isEmpty())
            return end(false, error.isEmpty() ? tr("It is no longer in the AUR.") : error);
        fetch(list.constFirst(), {list.constFirst().name, {}, false});
    });
}

QString AurBackend::listsHint() const
{
    QDateTime newest;
    for (const QFileInfo &f : QDir(m_db + u"/sync"_s).entryInfoList({u"*.db"_s}, QDir::Files))
        if (!newest.isValid() || f.lastModified() > newest)
            newest = f.lastModified();
    if (!newest.isValid())
        return tr("There are no package lists of Arch\u2019s repositories yet. Update Arch Linux first (Updates).");
    if (newest.daysTo(QDateTime::currentDateTime()) < 7)
        return {};
    return tr("The package lists of Arch\u2019s repositories are from %1; update Arch Linux first (Updates).").arg(QLocale().toString(newest.date(), QLocale::ShortFormat));
}

void AurBackend::resolve()
{
    while (!m_open.isEmpty()) {
        const Need n = m_open.takeFirst();
        if (pkg::installedSatisfies(m_installed, n.dep))
            continue;
        bool planned = false;
        for (Node &node : m_nodes)
            if (take(node, n)) {
                planned = true;
                break;
            }
        if (!planned)
            return askRepositories(n);
    }
    // what is needed first comes first
    m_order.clear();
    QStringList open;
    std::function<bool(const QString &)> visit = [&](const QString &base) {
        if (m_order.contains(base))
            return true;
        if (open.contains(base))
            return false;
        open << base;
        const Node &n = m_nodes[base];
        for (const QString &b : n.build + n.after)
            if (b != base && !visit(b))
                return false;
        open.removeAll(base);
        m_order << base;
        return true;
    };
    for (const QString &base : m_nodes.keys())
        if (!visit(base))
            return end(false, tr("Its packages need each other (%1), so none of them can be built first.").arg(joined(open)));
    showReview();
}

// The package of this base that answers the need, if there is one: it is installed too
bool AurBackend::take(Node &node, const Need &n)
{
    const auto dep = parseDep(n.dep);
    const pkg::Package *hit = nullptr;
    for (const auto &p : node.info.packages) {
        // the version of a -git package in the AUR is only the one it had when somebody last touched it
        const auto d = pkg::isVcs(p.name) ? pkg::Dep{dep.name, {}, {}, dep.valid} : dep;
        if (p.name == dep.name && pkg::satisfies(p.name, p.version, p.provides, d)) {
            hit = &p;
            break;
        }
        if (!hit && pkg::satisfies(p.name, p.version, p.provides, d))
            hit = &p;
    }
    if (!hit)
        return false;
    if (!n.base.isEmpty() && n.base != node.meta.base) {
        QStringList &l = n.build ? m_nodes[n.base].build : m_nodes[n.base].after;
        if (!l.contains(node.meta.base))
            l << node.meta.base;
    }
    want(node, QString(hit->name));
    return true;
}

void AurBackend::want(Node &node, const QString &name)
{
    if (node.want.contains(name))
        return;
    node.want << name;
    for (const QString &d : node.info.find(name)->depends)
        m_open.append({d, node.meta.base, false});
}

void AurBackend::askRepositories(const Need &n)
{
    if (!parseDep(n.dep).valid)
        return end(false, tr("Its list of needed packages has an entry that can\u2019t be read: %1").arg(pkg::visible(n.dep.left(80))));
    run(m_pacman, {u"-Sddp"_s, u"--noconfirm"_s, u"--print-format"_s, u"%r/%n"_s, u"--"_s, n.dep}, [this, n](int code, const QByteArray &out, const QByteArray &err) {
        const QString hit = QString::fromUtf8(out).section(u'\n', 0, 0).trimmed();
        if (code == 0 && pkg::validName(hit.section(u'/', 1))) {
            if (!m_repo.contains(hit))
                m_repo << hit;
            return resolve();
        }
        if (err.contains("does not exist (use"))     // no lists at all
            return end(false, listsHint());
        if (!err.contains("target not found"))       // pacman couldn't tell: then a stranger's package must not take its place
            return end(false, tr("pacman couldn\u2019t say whether Arch\u2019s repositories have \u201c%1\u201d: %2").arg(n.dep, pkg::visible(QString::fromUtf8(err.left(200)).simplified())));
        askAur(n);
    });
}

void AurBackend::askAur(const Need &n)
{
    const QString name = parseDep(n.dep).name;
    const auto lookup = [this, n](const QString &package, std::function<void()> otherwise) {
        m_client.info({package}, [this, n, otherwise, turn = m_turn](const QList<AurPackage> &list, const QString &error) {
            if (turn != m_turn)
                return;
            if (!error.isEmpty())
                return end(false, error);
            list.isEmpty() ? otherwise() : fetch(list.constFirst(), n);
        });
    };
    const auto none = [this, n] {
        end(false, tr("It needs \u201c%1\u201d, which is neither in Arch\u2019s repositories nor in the AUR.").arg(n.dep) + (listsHint().isEmpty() ? QString() : u' ' + listsHint()));
    };
    if (m_chosen.contains(name))
        return lookup(m_chosen[name], none);
    lookup(name, [this, n, name, none, lookup] {
        m_client.providers(name, [this, name, none, lookup, turn = m_turn](QList<AurPackage> list, const QString &error) {
            if (turn != m_turn)
                return;
            if (!error.isEmpty())
                return end(false, error);
            if (list.isEmpty())
                return none();
            std::stable_sort(list.begin(), list.end(), [](const AurPackage &a, const AurPackage &b) { return a.popularity > b.popularity; });
            QStringList names;
            for (const auto &p : std::as_const(list).first(std::min<qsizetype>(list.size(), 12)))
                names << p.name;
            if (names.size() > 1)
                m_options.insert(name, names);
            m_chosen.insert(name, names.constFirst());
            lookup(names.constFirst(), none);
        });
    });
}

// ---------------------------------------------------------------- the build files, as text

void AurBackend::fetch(const AurPackage &meta, const Need &n)
{
    if (m_nodes.contains(meta.base)) {    // it is there, and still doesn't answer the need
        return end(false, tr("It needs \u201c%1\u201d, but the AUR has version %2 of \u201c%3\u201d.").arg(n.dep, m_nodes[meta.base].info.version, meta.name));
    }
    if (m_nodes.size() >= kMaxBases)
        return end(false, tr("It needs more than %1 other packages from the AUR.").arg(kMaxBases));
    status(tr("Fetching the build files of \u201c%1\u201d\u2026").arg(meta.base));
    const QString dir = folder(meta.base);
    if (!QDir().mkpath(dir))
        return end(false, tr("The folder %1 can\u2019t be written.").arg(dir));
    auto get = [this, meta, n] {
        const QString url = AurClient::server().toString(QUrl::StripTrailingSlash) + u'/' + QString::fromLatin1(QUrl::toPercentEncoding(meta.base)) + u".git"_s;
        git(meta.base, {u"fetch"_s, u"-q"_s, u"--no-tags"_s, u"--no-recurse-submodules"_s, u"--"_s, url, u"+refs/heads/master:refs/heads/aur"_s}, [this, meta, n](int code, const QByteArray &, const QByteArray &err) {
            if (code != 0)
                return end(false, err.contains("No space left") ? tr("There isn\u2019t enough free space.")
                                                                : tr("The build files of \u201c%1\u201d couldn\u2019t be fetched from the AUR. Check your internet connection and try again.").arg(meta.base));
            git(meta.base, {u"rev-parse"_s, u"--verify"_s, u"refs/heads/aur^{commit}"_s}, [this, meta, n](int code, const QByteArray &out, const QByteArray &) {
                Node node;
                node.meta = meta;
                node.commit = QString::fromLatin1(out).trimmed();
                if (code != 0 || !isSha(node.commit))
                    return end(false, tr("The build files of \u201c%1\u201d can\u2019t be read.").arg(meta.base));
                readTree(std::move(node), n);
            });
        });
    };
    if (QFile::exists(dir + u"/git/HEAD"_s))
        return get();
    run(u"git"_s, {u"init"_s, u"-q"_s, u"--bare"_s, u"--template="_s, dir + u"/git"_s}, [this, get, dir](int code, const QByteArray &, const QByteArray &err) {
        code == 0 ? get() : end(false, err.contains("No space left") ? tr("There isn\u2019t enough free space.") : tr("The folder %1 can\u2019t be written.").arg(dir));
    });
}

// Never a checkout: .gitattributes could make the files on the disk differ from the ones that were shown
void AurBackend::readTree(Node node, const Need &n)
{
    const QString base = node.meta.base;
    git(base, {u"ls-tree"_s, u"-r"_s, u"-z"_s, u"--long"_s, node.commit}, [this, node, n, base](int code, const QByteArray &out, const QByteArray &) mutable {
        const QString unreadable = tr("The build files of \u201c%1\u201d can\u2019t be read.").arg(base);
        if (code != 0)
            return end(false, unreadable);
        QByteArray wanted;
        QStringList paths;
        qint64 total = 0;
        for (const QByteArray &entry : out.split('\0')) {
            if (entry.isEmpty())
                continue;
            const QList<QByteArray> f = entry.left(entry.indexOf('\t')).simplified().split(' ');     // mode type sha size
            const QString path = QString::fromUtf8(entry.mid(entry.indexOf('\t') + 1));
            if (f.size() != 4 || f[1] != "blob" || (f[0] != "100644" && f[0] != "100755") || path.split(u'/').contains(u".."_s) || path.startsWith(u'/'))
                return end(false, tr("\u201c%1\u201d has a link or another repository among its build files. Shelf doesn\u2019t build such packages.").arg(base));
            total += f[3].toLongLong();
            paths << path;
            node.files.insert(path, {{}, QString::fromLatin1(f[2]), f[0] == "100755"});
            wanted += f[2] + '\n';
        }
        if (paths.size() > kMaxFiles || total > kMaxSource)
            return end(false, tr("\u201c%1\u201d has too many build files to show.").arg(base));
        if (!paths.contains(u"PKGBUILD"_s) || !paths.contains(u".SRCINFO"_s))
            return end(false, tr("\u201c%1\u201d has no build files.").arg(base));
        git(base, {u"cat-file"_s, u"--batch"_s}, [this, node, n, paths, unreadable](int code, const QByteArray &out, const QByteArray &) mutable {
            qsizetype at = 0;
            for (const QString &path : paths) {      // "<sha> blob <size>\n<data>\n"
                const qsizetype eol = out.indexOf('\n', at);
                const QList<QByteArray> head = out.mid(at, eol - at).split(' ');
                if (code != 0 || eol < 0 || head.size() != 3 || head[0] != node.files[path].sha.toLatin1())
                    return end(false, unreadable);
                node.files[path].data = out.mid(eol + 1, head[2].toLongLong());
                at = eol + 1 + head[2].toLongLong() + 1;
            }
            const QString base = node.meta.base;
            node.info = pkg::parseSrcinfo(QString::fromUtf8(node.files[u".SRCINFO"_s].data), arch());
            if (node.info.base != base || node.info.packages.isEmpty())
                return end(false, unreadable);
            for (const auto &p : node.info.packages)
                if (!pkg::validName(p.name))
                    return end(false, unreadable);
            if (!node.info.arch.contains(u"any"_s) && !node.info.arch.contains(arch()))
                return end(false, tr("\u201c%1\u201d isn\u2019t made for this computer\u2019s processor.").arg(base));
            compare(std::move(node), n);
        }, wanted);
    });
}

void AurBackend::compare(Node node, const Need &n)
{
    const QString old = readState(m_data).value(node.meta.base).toObject().value(u"commit"_s).toString();
    if (!isSha(old))
        return added(node, n);
    git(node.meta.base, {u"ls-tree"_s, u"-r"_s, u"-z"_s, old}, [this, node, n](int code, const QByteArray &out, const QByteArray &) mutable {
        if (code != 0)       // its history was replaced: everything is shown again
            return added(node, n);
        node.known = true;
        QMap<QString, QString> before;
        for (const QByteArray &entry : out.split('\0'))
            if (const qsizetype tab = entry.indexOf('\t'); tab > 0)
                before.insert(QString::fromUtf8(entry.mid(tab + 1)), QString::fromLatin1(entry.left(tab).split(' ').value(2)));
        QStringList changed;
        for (auto it = node.files.cbegin(); it != node.files.cend(); ++it)
            if (before.value(it.key()) != it->sha)
                changed << it.key();
        for (const QString &path : before.keys())
            if (!node.files.contains(path))
                node.removed << path;
        diffNext(std::make_shared<Node>(std::move(node)), changed, before, n);
    });
}

void AurBackend::diffNext(std::shared_ptr<Node> node, QStringList paths, QMap<QString, QString> old, const Need &n)
{
    if (paths.isEmpty())
        return added(*node, n);
    const QString path = paths.takeFirst(), before = old.value(path);
    if (!isSha(before)) {
        QStringList all;
        for (const QString &l : textLines(node->files[path].data))
            all << u'+' + l;
        node->diffs.insert(path, all);
        return diffNext(node, paths, old, n);
    }
    // two blobs, so that no attribute of the repository can hide a change (-diff, textconv)
    git(node->meta.base, {u"diff"_s, u"--text"_s, u"--no-color"_s, u"--no-ext-diff"_s, u"--no-textconv"_s, before, node->files[path].sha}, [this, node, paths, old, n, path](int code, const QByteArray &out, const QByteArray &) {
        if (code != 0)
            return end(false, tr("The build files of \u201c%1\u201d can\u2019t be read.").arg(node->meta.base));
        QStringList lines = textLines(out);
        while (!lines.isEmpty() && !lines.constFirst().startsWith(u"@@"))
            lines.removeFirst();
        node->diffs.insert(path, lines);
        diffNext(node, paths, old, n);
    });
}

void AurBackend::added(const Node &fresh, const Need &n)
{
    Node &node = m_nodes[fresh.meta.base] = fresh;
    for (const QString &d : node.info.buildDepends)
        m_open.append({d, node.meta.base, true});
    if (!take(node, n))
        return end(false, tr("It needs \u201c%1\u201d, but the AUR has version %2 of \u201c%3\u201d.").arg(n.dep, node.info.version, node.meta.name));
    resolve();
}

// ---------------------------------------------------------------- the user decides

void AurBackend::showReview()
{
    const Job job = m_queue.constFirst();
    QVariantList bases;
    QStringList order = m_order;      // the package itself first, then what it needs
    std::reverse(order.begin(), order.end());
    for (const QString &base : std::as_const(order)) {
        const Node &n = m_nodes[base];
        QStringList paths = n.files.keys();
        const auto rank = [](const QString &p) { return p == u"PKGBUILD" ? 0 : p.endsWith(u".install") ? 1 : p == u".SRCINFO" ? 3 : 2; };
        std::stable_sort(paths.begin(), paths.end(), [&](const QString &a, const QString &b) { return rank(a) < rank(b); });
        QVariantList files;
        const auto shown = [](const QStringList &lines) {
            QStringList out;
            for (const QString &l : lines)
                out << l.left(1) + pkg::visible(l.mid(1));
            return out;
        };
        for (const QString &path : std::as_const(paths)) {
            const File &f = n.files[path];
            const bool binary = f.data.contains('\0');
            QStringList lines;
            if (!binary)
                for (const QString &l : textLines(f.data))
                    lines << u' ' + l;
            files.append(QVariantMap{{u"name"_s, pkg::visible(path)},
                                     {u"state"_s, !n.known ? QString() : n.diffs.contains(path) ? u"changed"_s : u"same"_s},
                                     {u"note"_s, binary ? tr("Not a text file (%1)").arg(QLocale().formattedDataSize(f.data.size())) : f.data.isEmpty() ? tr("Empty") : QString()},
                                     {u"lines"_s, shown(lines)},
                                     {u"diff"_s, binary ? QStringList() : shown(n.diffs.value(path))}});
        }
        for (const QString &path : n.removed)
            files.append(QVariantMap{{u"name"_s, pkg::visible(path)}, {u"state"_s, u"removed"_s}, {u"note"_s, tr("No longer part of it")}, {u"lines"_s, QStringList()}, {u"diff"_s, QStringList()}});
        QStringList warnings = AurClient::warnings(n.meta);
        if (const QString was = builtMaintainer(base); n.known && was != n.meta.maintainer)
            warnings << u"maintainer"_s;
        bases.append(QVariantMap{{u"base"_s, base}, {u"names"_s, n.want}, {u"version"_s, pkg::visible(n.info.version)}, {u"maintainer"_s, n.meta.maintainer},
                                 {u"dependency"_s, !n.want.contains(job.package)}, {u"warnings"_s, warnings}, {u"known"_s, n.known}, {u"files"_s, files}});
    }
    QVariantList choices;
    for (auto it = m_options.cbegin(); it != m_options.cend(); ++it)
        choices.append(QVariantMap{{u"dep"_s, it.key()}, {u"options"_s, *it}, {u"chosen"_s, m_chosen.value(it.key())}});
    QStringList repo;
    for (const QString &r : std::as_const(m_repo))
        repo << r.section(u'/', 1);
    m_ask = Ask::Review;
    Q_EMIT review(job.id, {{u"id"_s, job.id}, {u"package"_s, job.package}, {u"update"_s, job.op == Operation::Update}, {u"repo"_s, repo}, {u"choices"_s, choices}, {u"bases"_s, bases}});
}

void AurBackend::choose(const QString &id, const QString &dep, const QString &package)
{
    if (!m_busy || m_queue.constFirst().id != id || m_ask != Ask::Review || !m_options.value(dep).contains(package))
        return;
    m_ask = Ask::None;
    const auto options = m_options;
    m_chosen[dep] = package;
    begin();
    m_options = options;      // still to be chosen from
}

void AurBackend::consent(const QString &id, bool yes)
{
    if (!m_busy || m_queue.constFirst().id != id || m_ask != Ask::Review)
        return;
    m_ask = Ask::None;
    Q_EMIT review(id, {});
    m_chosen.clear();
    if (!yes)
        return end(false);
    m_logId = id;
    QDir().mkpath(folder(m_nodes[m_order.constLast()].meta.base));
    m_log.open(folder(m_order.constLast()) + u"/build.log"_s);
    keys();
}

// ---------------------------------------------------------------- keys: fetched only after a question of their own

QStringList AurBackend::missingKeys() const
{
    static const QRegularExpression fingerprint(uR"(\A[0-9A-F]{40}\z)"_s), signature(uR"((\.(sig|sign|asc)\}?$|\?signed))"_s);
    QStringList out;
    for (const Node &n : m_nodes) {
        if (!std::any_of(n.info.sources.begin(), n.info.sources.end(), [](const QString &s) { return signature.match(s).hasMatch(); }))
            continue;
        for (const QString &k : n.info.keys)
            if (fingerprint.match(k).hasMatch() && !out.contains(k) && !QFile::exists(m_data + u"/keys/"_s + k + u".asc"_s))
                out << k;
    }
    return out;
}

void AurBackend::keys()
{
    const QStringList missing = missingKeys();
    if (missing.isEmpty())
        return repositories();
    ask(Ask::Keys, {{u"title"_s, missing.size() == 1 ? tr("Fetch the key that signs the sources of \u201c{app}\u201d?") : tr("Fetch the keys that sign the sources of \u201c{app}\u201d?")},
                    {u"info"_s, tr("The build checks with it that the sources come from their author. The build files name this fingerprint; compare it with the author\u2019s website if you can:\n%1\nIt comes from keyserver.ubuntu.com and is only used for AUR builds.").arg(missing.join(u'\n'))},
                    {u"action"_s, tr("Fetch")}, {u"destructive"_s, false}});
}

void AurBackend::fetchKeys(QStringList missing)
{
    if (missing.isEmpty())
        return repositories();
    status(tr("Fetching a key\u2026"));
    const QString k = missing.takeFirst();
    m_client.key(k, [this, k, missing, turn = m_turn](const QByteArray &armored, const QString &error) {
        if (turn != m_turn)
            return;
        if (!error.isEmpty())
            return end(false, error);
        QDir().mkpath(m_data + u"/keys"_s);
        QSaveFile f(m_data + u"/keys/"_s + k + u".asc"_s);
        if (!f.open(QIODevice::WriteOnly) || f.write(armored) != armored.size() || !f.commit())
            return end(false, tr("The folder %1 can\u2019t be written.").arg(m_data));
        fetchKeys(missing);
    });
}

void AurBackend::repositories()
{
    withPackages(m_repo, [this] { build(0); });
}

// ---------------------------------------------------------------- the build

// Everything a build may see: the system read-only, the network, and its own folder as /build. Not the home folder, not the desktop's
// sockets (/run, D-Bus, Wayland), not other processes. makepkg refuses to run as root, and this runs as the user.
QStringList AurBackend::sandbox(const QString &work, const QStringList &command, bool network)
{
    QStringList a{u"--unshare-all"_s};
    if (network)
        a << u"--share-net"_s;
    a << u"--die-with-parent"_s << u"--new-session"_s << u"--clearenv"_s
      << u"--ro-bind"_s << u"/usr"_s << u"/usr"_s << u"--ro-bind-try"_s << u"/opt"_s << u"/opt"_s << u"--ro-bind"_s << u"/etc"_s << u"/etc"_s;
    for (const auto &l : {u"bin"_s, u"sbin"_s, u"lib"_s, u"lib64"_s})
        a << u"--symlink"_s << (l.startsWith(u"lib") ? u"usr/lib"_s : u"usr/bin"_s) << u'/' + l;
    const QString db = qEnvironmentVariable("SHELF_APPSTORE_PACMAN_DB", u"/var/lib/pacman"_s);
    a << u"--ro-bind"_s << db << u"/var/lib/pacman"_s << u"--proc"_s << u"/proc"_s << u"--dev"_s << u"/dev"_s << u"--tmpfs"_s << u"/run"_s
      << u"--bind"_s << work << u"/build"_s << u"--bind"_s << work + u"/tmp"_s << u"/tmp"_s << u"--bind"_s << work + u"/tmp"_s << u"/var/tmp"_s;
    if (const QString dns = QFileInfo(u"/etc/resolv.conf"_s).canonicalFilePath(); network && dns.startsWith(u"/run/"))
        a << u"--ro-bind"_s << dns << dns;
    if (const QString fake = qEnvironmentVariable("SHELF_APPSTORE_MAKEPKG"); !fake.isEmpty())     // tests
        a << u"--ro-bind"_s << fake << u"/usr/bin/makepkg"_s;
    const auto set = [&a](const QString &k, const QString &v) { a << u"--setenv"_s << k << v; };
    set(u"PATH"_s, u"/usr/local/bin:/usr/bin:/usr/bin/site_perl:/usr/bin/vendor_perl:/usr/bin/core_perl"_s);
    set(u"HOME"_s, u"/build/home"_s);
    set(u"GNUPGHOME"_s, u"/build/gnupg"_s);
    set(u"USER"_s, u"builder"_s);
    set(u"LOGNAME"_s, u"builder"_s);
    set(u"LANG"_s, u"C.UTF-8"_s);
    set(u"TERM"_s, u"dumb"_s);
    set(u"SHELL"_s, u"/bin/bash"_s);
    set(u"PKGDEST"_s, u"/build/pkg"_s);
    set(u"SRCDEST"_s, u"/build/sources"_s);
    set(u"PKGEXT"_s, u".pkg.tar.gz"_s);      // PackageKit's alpm backend takes only .gz and .xz files (1.4.1), not Arch's usual .zst
    set(u"PACKAGER"_s, u"Built on this computer <aur@localhost.localdomain>"_s);
    set(u"FAKEROOTDONTTRYCHOWN"_s, u"1"_s);  // the sandbox knows only this user, and fakeroot takes "no such user" for a real failure
    for (const auto &k : {"http_proxy", "https_proxy", "all_proxy", "no_proxy", "HTTP_PROXY", "HTTPS_PROXY", "ALL_PROXY", "NO_PROXY"})
        if (network && qEnvironmentVariableIsSet(k))
            set(QString::fromLatin1(k), qEnvironmentVariable(k));
    QFile conf(u"/etc/makepkg.conf"_s);      // Arch's own leaves this out, and make then uses a single core
    static const QRegularExpression flags(u"^\\s*MAKEFLAGS="_s, QRegularExpression::MultilineOption);
    if (conf.open(QIODevice::ReadOnly) && !flags.match(QString::fromUtf8(conf.readAll())).hasMatch())
        set(u"MAKEFLAGS"_s, u"-j%1"_s.arg(QThread::idealThreadCount()));
    a << u"--chdir"_s << u"/build/files"_s << u"--"_s;
    return a + command;
}

void AurBackend::build(int index)
{
    m_at = index;
    const Node &n = m_nodes[m_order[index]];
    const QString work = folder(n.meta.base) + u"/work"_s;
    status(tr("Building\u2026"));
    if (QStorageInfo(m_cache).bytesAvailable() < kNeededSpace)
        return end(false, tr("There isn\u2019t enough free space to build it."));
    // downloads of a build that failed are used again; everything else starts anew
    const QString keep = folder(n.meta.base) + u"/sources"_s;
    removeTree(keep);
    if (const QFileInfo s(work + u"/sources"_s); s.isDir() && !s.isSymLink())
        QDir().rename(s.filePath(), keep);
    removeTree(work);
    bool ok = QDir().mkpath(work);
    if (QFileInfo::exists(keep))
        ok &= QDir().rename(keep, work + u"/sources"_s);
    for (const auto &d : {u"files"_s, u"pkg"_s, u"home"_s, u"tmp"_s, u"sources"_s, u"gnupg"_s, u"keys"_s})
        ok &= QDir().mkpath(work + u'/' + d);
    QFile::setPermissions(work + u"/gnupg"_s, QFileDevice::ReadOwner | QFileDevice::WriteOwner | QFileDevice::ExeOwner);
    for (auto it = n.files.cbegin(); ok && it != n.files.cend(); ++it) {
        const QString path = work + u"/files/"_s + it.key();
        ok = QDir().mkpath(QFileInfo(path).path());
        QFile f(path);
        ok = ok && f.open(QIODevice::WriteOnly) && f.write(it->data) == it->data.size();
        f.close();
        ok = ok && f.error() == QFileDevice::NoError;
        if (ok && it->exec)
            f.setPermissions(f.permissions() | QFileDevice::ExeOwner);
    }
    if (!ok)
        return end(false, tr("The folder %1 can\u2019t be written. Is the disk full?").arg(work));
    m_log.append({u"==> %1 %2 (%3)"_s.arg(n.meta.base, pkg::visible(n.info.version), n.commit.left(12))});
    QStringList keyFiles;
    for (const QString &k : n.info.keys)
        if (QFile::copy(m_data + u"/keys/"_s + k + u".asc"_s, work + u"/keys/"_s + k + u".asc"_s))
            keyFiles << u"/build/keys/"_s + k + u".asc"_s;
    if (keyFiles.isEmpty())
        return makepkg(index);
    run(u"bwrap"_s, sandbox(work, QStringList{u"gpg"_s, u"--batch"_s, u"--import"_s} + keyFiles, false), [this, index](int, const QByteArray &, const QByteArray &) { makepkg(index); }, {}, true);
}

void AurBackend::makepkg(int index)
{
    const QString work = folder(m_order[index]) + u"/work"_s;
    // no --syncdeps: it would call sudo. What is needed is installed already; if the PKGBUILD wants more than .SRCINFO says, makepkg stops
    const QStringList args = sandbox(work, {u"makepkg"_s, u"--nocolor"_s, u"--noconfirm"_s, u"--nocheck"_s, u"--nosign"_s, u"--force"_s});
    run(u"nice"_s, QStringList{u"-n"_s, u"10"_s, u"bwrap"_s} + args, [this, index, work](int code, const QByteArray &, const QByteArray &) {
        if (code != 0)
            return end(false, explain(m_log.lines()));
        // the build could put anything there, but it is over: only plain files with plain names count
        static const QRegularExpression plain(uR"(\A[a-zA-Z0-9@_+][a-zA-Z0-9@._+:~-]*\.pkg\.tar\.gz\z)"_s);
        QStringList files;
        if (!QFileInfo(work + u"/pkg"_s).isSymLink())
            for (const QFileInfo &f : QDir(work + u"/pkg"_s).entryInfoList(QDir::Files | QDir::NoSymLinks, QDir::Name))
                if (plain.match(f.fileName()).hasMatch())
                    files << f.fileName();
        collect(index, files);
    }, {}, true);
}

void AurBackend::collect(int index, QStringList files)
{
    const Node &n = m_nodes[m_order[index]];
    const QString work = folder(n.meta.base) + u"/work"_s, out = folder(n.meta.base) + u"/packages"_s;
    if (files.isEmpty()) {
        for (const QString &w : n.want)
            if (!m_builtNames.contains(w))
                return end(false, tr("The build didn\u2019t produce the package \u201c%1\u201d.").arg(w));
        const QString after = m_order.value(index + 1);
        bool now = after.isEmpty();
        // the next one needs something that is built but not installed yet (by itself or through what that needs)
        if (!now) {
            const QStringList &needs = m_nodes[after].build;
            now = std::any_of(needs.begin(), needs.end(), [&](const QString &b) {
                const QStringList &w = m_nodes[b].want;
                return std::any_of(w.begin(), w.end(), [&](const QString &name) { return std::any_of(m_built.begin(), m_built.end(), [&](const pkg::Package &p) { return p.name == name; }); });
            });
        }
        return now ? install() : build(index + 1);
    }
    const QString file = files.takeFirst();
    run(u"bwrap"_s, sandbox(work, {u"bsdtar"_s, u"-xOqf"_s, u"/build/pkg/"_s + file, u".PKGINFO"_s}, false), [this, index, files, file, work, out, want = n.want](int code, const QByteArray &text, const QByteArray &) {
        const pkg::Package p = pkg::parsePkginfo(QString::fromUtf8(text));
        if (code == 0 && want.contains(p.name) && !m_builtNames.contains(p.name)) {     // not the other halves of a split package, not -debug
            QDir().mkpath(out);
            QFile::remove(out + u'/' + file);
            if (!QFile::rename(work + u"/pkg/"_s + file, out + u'/' + file))
                return end(false, tr("The folder %1 can\u2019t be written.").arg(out));
            m_files << out + u'/' + file;
            m_builtNames << p.name;
            m_built << p;
        }
        collect(index, files);
    });
}

QString AurBackend::explain(const QStringList &log)
{
    const auto has = [&log](std::initializer_list<QLatin1StringView> what) {
        for (qsizetype i = log.size() - 1; i >= std::max<qsizetype>(0, log.size() - 400); --i)
            for (const auto &w : what)
                if (log[i].contains(w))
                    return true;
        return false;
    };
    if (has({"No space left on device"_L1, "Disk quota exceeded"_L1}))
        return tr("The disk is full, so it couldn\u2019t be built.");
    if (has({"One or more PGP signatures could not be verified"_L1}))
        return tr("The signature of its sources couldn\u2019t be verified, so it wasn\u2019t built.");
    if (has({"did not pass the validity check"_L1}))
        return tr("A downloaded file isn\u2019t the one the build files expect, so it wasn\u2019t built. The package may be out of date.");
    if (has({"Could not resolve all dependencies"_L1, "Missing dependencies"_L1}))
        return tr("Its build files need packages that they don\u2019t name in the AUR. The log says which.");
    if (has({"Failure while downloading"_L1, "Could not download sources"_L1, "Failure while creating working copy"_L1, "Failure while cloning"_L1, "Could not resolve host"_L1}))
        return tr("A source file couldn\u2019t be downloaded. Its server may be down; try again later.");
    return tr("The build failed. The log says why.");
}

// ---------------------------------------------------------------- the finished packages

void AurBackend::install()
{
    status(tr("Installing\u2026"));
    m_installed = pkg::readInstalled(m_db);
    if (m_queue.constFirst().op == Operation::Update
        && std::all_of(m_built.begin(), m_built.end(), [this](const pkg::Package &p) { return m_installed.value(p.name).version == p.version; })) {
        m_log.append({tr("This version is installed already.")});
        return installed();
    }
    // pacman's dry run: would it still fetch something? Then that comes first, with the system up to date
    run(m_pacman, QStringList{u"-U"_s, u"--print"_s, u"--print-format"_s, u"%r/%n"_s, u"--noconfirm"_s, u"--"_s} + m_files, [this](int code, const QByteArray &out, const QByteArray &err) {
        if (code != 0) {
            m_log.append(textLines(err));
            static const QRegularExpression missing(u"unable to satisfy dependency '([^']+)' required by (\\S+)"_s);
            if (const auto m = missing.match(QString::fromUtf8(err)); m.hasMatch())
                return end(false, tr("\u201c%2\u201d needs \u201c%1\u201d, which its build files don\u2019t name in the AUR.").arg(pkg::visible(m.captured(1)), pkg::visible(m.captured(2))));
            if (err.contains("missing required signature"))
                return end(false, tr("pacman.conf only allows signed packages (LocalFileSigLevel), and a package built here has no signature."));
            return end(false, tr("pacman can\u2019t install the finished package. The log says why."));
        }
        QStringList more;
        for (const QString &l : QString::fromUtf8(out).split(u'\n', Qt::SkipEmptyParts))
            if (const QString name = l.section(u'/', 1).trimmed(); pkg::validName(name) && !m_builtNames.contains(name))
                more << l.trimmed();
        more.isEmpty() ? conflicts() : withPackages(more, [this] { conflicts(); });
    });
}

void AurBackend::conflicts()
{
    m_installed = pkg::readInstalled(m_db);
    const QStringList gone = pkg::conflictsWith(m_built, m_installed);
    if (gone.isEmpty())
        return installFiles();
    for (const QString &g : gone)
        if (!PackageKitBackend::canRemove(g))
            return end(false, tr("It can\u2019t be installed beside \u201c%1\u201d, which is part of Shelf.").arg(g));
    ask(Ask::Conflicts, {{u"title"_s, tr("Installing \u201c{app}\u201d removes other packages.")},
                         {u"info"_s, tr("They can\u2019t be installed at the same time: %1.").arg(joined(gone))}, {u"action"_s, tr("Replace")}, {u"destructive"_s, true}});
}

// pacman itself, as root through polkit, and not PackageKit's InstallFiles: that goes by SigLevel (Arch: Required) where pacman goes by
// LocalFileSigLevel (Arch: Optional), so it refuses every package that was built here (PackageKit 1.4.1, pk-alpm-config.c)
void AurBackend::installFiles(bool replace)
{
    QStringList args{u"--disable-internal-agent"_s, u"/usr/bin/pacman"_s, u"-U"_s, u"--noconfirm"_s, u"--noprogressbar"_s};
    if (replace)
        args << u"--ask=4"_s;   // "remove what conflicts?" is answered with yes; without it --noconfirm says no and nothing happens
    args << u"--"_s << m_files;
    auto *p = new QProcess(this);
    m_root = p;
    m_rootStop = false;
    QProcessEnvironment env;
    env.insert(u"PATH"_s, u"/usr/bin"_s);
    env.insert(u"LC_ALL"_s, u"C.UTF-8"_s);
    p->setProcessEnvironment(env);
    p->setWorkingDirectory(u"/"_s);
    p->setStandardInputFile(QProcess::nullDevice());
    // into a file: a pipe would break under pacman's hands when the store is quit
    const QString said = folder(m_nodes[m_order[m_at]].meta.base) + u"/pacman.log"_s;
    QFile::remove(said);
    p->setProcessChannelMode(QProcess::MergedChannels);
    p->setStandardOutputFile(said);
    const auto over = [this, p, said](int code) {
        m_root = nullptr;
        p->deleteLater();
        QFile f(said);
        const QByteArray out = f.open(QIODevice::ReadOnly) ? f.read(1 << 20) : QByteArray();
        f.remove();
        m_log.append(textLines(out));
        if (code == 0)
            return installed();
        if (m_rootStop || code == 126)   // stopped, or the password sheet was closed
            return end(false);
        if (code == 127)
            return end(false, tr("It wasn\u2019t installed: the administrator password is needed for that."));
        if (out.contains("unable to lock database"))
            return end(false, packagekit::errorText(26, {}));
        if (out.contains("exists in filesystem"))
            return end(false, tr("Files of this package are on this computer already, and no package owns them. The log says which."));
        if (out.contains("missing required signature"))
            return end(false, tr("pacman.conf only allows signed packages (LocalFileSigLevel), and a package built here has no signature."));
        end(false, tr("pacman can\u2019t install the finished package. The log says why."));
    };
    connect(p, &QProcess::finished, this, [over](int code, QProcess::ExitStatus s) { over(s == QProcess::NormalExit ? code : -1); });
    connect(p, &QProcess::errorOccurred, this, [over](QProcess::ProcessError e) { if (e == QProcess::FailedToStart) over(127); });
    p->start(m_pkexec, args);
}

void AurBackend::installed()
{
    QJsonObject state = readState(m_data);
    for (int i = 0; i <= m_at; ++i) {
        const Node &n = m_nodes[m_order[i]];
        state.insert(n.meta.base, QJsonObject{{u"commit"_s, n.commit}, {u"maintainer"_s, n.meta.maintainer}, {u"version"_s, n.info.version}});
    }
    QDir().mkpath(m_data);
    QSaveFile f(m_data + u"/installed.json"_s);
    if (!f.open(QIODevice::WriteOnly) || f.write(QJsonDocument(state).toJson()) < 0 || !f.commit())
        qWarning("shelf-appstore: %s can't be written", qPrintable(f.fileName()));
    for (const QString &file : std::as_const(m_files))
        QFile::remove(file);
    m_files.clear();
    m_built.clear();
    m_installed = pkg::readInstalled(m_db);
    m_at + 1 < m_order.size() ? build(m_at + 1) : end(true);
}

} // namespace appstore
