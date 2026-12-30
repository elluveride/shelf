#include "packagekitbackend.h"

#include <QDir>
#include <QFile>
#include <QProcess>
#include <QProcessEnvironment>
#include <QTimer>

using namespace Qt::StringLiterals;

namespace appstore
{

PackageKitBackend::PackageKitBackend(QObject *parent)
    : PackageBackend(parent), m_present(packagekit::present())
{
    if (const QString p = qEnvironmentVariable("SHELF_APPSTORE_PACMAN"); !p.isEmpty())
        m_pacman = p;
}

QString PackageKitBackend::unavailableReason() const
{
    return m_present ? QString() : tr("PackageKit is not installed, so only Flatpak apps are available.");
}

void PackageKitBackend::pacman(const QStringList &args, std::function<void(int, const QString &, const QString &)> done)
{
    auto *p = new QProcess(this);
    p->setStandardInputFile(QProcess::nullDevice());
    auto env = QProcessEnvironment::systemEnvironment();
    env.insert(u"LC_ALL"_s, u"C"_s);   // its messages are parsed
    p->setProcessEnvironment(env);
    connect(p, &QProcess::finished, this, [p, done](int code, QProcess::ExitStatus s) {
        p->deleteLater();
        done(s == QProcess::NormalExit ? code : -1, QString::fromUtf8(p->readAllStandardOutput()), QString::fromUtf8(p->readAllStandardError()));
    });
    connect(p, &QProcess::errorOccurred, this, [p, done](QProcess::ProcessError e) {
        if (e != QProcess::FailedToStart)
            return;
        p->deleteLater();
        done(-1, {}, {});
    });
    QTimer::singleShot(20000, p, &QProcess::kill);
    p->start(m_pacman, args);
}

void PackageKitBackend::listInstalled()
{
    pacman({u"-Q"_s}, [this](int code, const QString &out, const QString &) {
        QList<InstalledApp> apps;
        if (code == 0) {
            m_installed.clear();
            for (const QString &line : out.split(u'\n', Qt::SkipEmptyParts)) {
                InstalledApp a;
                a.id = a.ref = line.section(u' ', 0, 0);
                a.version = line.section(u' ', 1, 1);
                a.installation = u"arch"_s;
                m_installed.insert(a.id, a.version);
                apps.append(a);
            }
        }
        // which of them no repository has, and which the user chose (the rest came along as dependencies)
        pacman({u"-Qmq"_s}, [this, apps](int, const QString &foreign, const QString &) {
            pacman({u"-Qeq"_s}, [this, apps, foreign](int, const QString &chosen, const QString &) mutable {
                const QStringList f = foreign.split(u'\n', Qt::SkipEmptyParts), c = chosen.split(u'\n', Qt::SkipEmptyParts);
                const QSet<QString> others(f.begin(), f.end()), picked(c.begin(), c.end());
                for (InstalledApp &a : apps) {
                    if (others.contains(a.id))
                        a.installation = u"foreign"_s;
                    a.chosen = picked.contains(a.id);
                }
                Q_EMIT installedListed(apps);
            });
        });
    });
}

void PackageKitBackend::installPackages(const QString &id, const QStringList &packages)
{
    m_queue.append({Operation::Install, id, {}, {}, packages, {}});
    QTimer::singleShot(0, this, &PackageKitBackend::next);
}

void PackageKitBackend::installFiles(const QString &id, const QStringList &files)
{
    m_queue.append({Operation::Install, id, {}, {}, {}, files});
    QTimer::singleShot(0, this, &PackageKitBackend::next);
}

void PackageKitBackend::listRepositories()
{
    pacman({u"-Ss"_s}, [this](int, const QString &out, const QString &) { Q_EMIT repositoriesListed(pkg::parseSearch(out)); });
}

void PackageKitBackend::details(const QString &package)
{
    if (!pkg::validName(package))
        return;
    pacman({u"-Si"_s, u"--"_s, package}, [this, package](int code, const QString &out, const QString &) {
        if (code == 0)
            return void(Q_EMIT detailsRead(package, pkg::parseInfo(out)));
        pacman({u"-Qi"_s, u"--"_s, package}, [this, package](int, const QString &out, const QString &) { Q_EMIT detailsRead(package, pkg::parseInfo(out)); });
    });
}

void PackageKitBackend::listLaunchers()
{
    const QDir dir(qEnvironmentVariable("SHELF_APPSTORE_APPLICATIONS", u"/usr/share/applications"_s));
    QStringList files;
    for (const QFileInfo &fi : dir.entryInfoList({u"*.desktop"_s}, QDir::Files, QDir::Name)) {
        QFile f(fi.filePath());
        if (!f.open(QIODevice::ReadOnly))
            continue;
        const QByteArray text = f.read(1 << 18);
        if (!text.contains("\nNoDisplay=true") && !text.contains("\nHidden=true"))
            files << fi.absoluteFilePath();
    }
    if (files.isEmpty())
        return void(Q_EMIT launchersListed({}));
    pacman(QStringList{u"-Qo"_s, u"--"_s} + files, [this](int, const QString &out, const QString &) {
        QHash<QString, QString> best;
        for (const QString &line : out.split(u'\n', Qt::SkipEmptyParts)) {
            const qsizetype at = line.lastIndexOf(u" is owned by "_s);
            if (at < 0)
                continue;
            const QString package = line.mid(at + 13).section(u' ', 0, 0), id = QFileInfo(line.left(at)).completeBaseName();
            QString &have = best[package];
            if (have.isEmpty() || (!have.contains(package, Qt::CaseInsensitive) && id.contains(package, Qt::CaseInsensitive)))
                have = id;     // of several the one that is called like the package
        }
        Q_EMIT launchersListed(best);
    });
}

void PackageKitBackend::checkUpdates()
{
    auto *t = new packagekit::Transaction(this);
    connect(t, &packagekit::Transaction::done, this, [this, t](const packagekit::Result &r) { Q_EMIT updatesListed(r.ok ? t->updates() : QList<packagekit::Update>(), r.error); });
    t->getUpdates();
}

void PackageKitBackend::start(Operation op, const QString &id, const QString &package, const QString &repo)
{
    m_queue.append({op, id, package, repo, {}, {}});
    QTimer::singleShot(0, this, &PackageKitBackend::next);
}

void PackageKitBackend::next()
{
    if (m_busy || m_queue.isEmpty())
        return;
    m_busy = true;
    ++m_turn;
    if (!m_present)
        return end(false, unavailableReason());
    if (!m_queue.constFirst().files.isEmpty())
        return run();
    m_queue.constFirst().op == Operation::Uninstall ? prepareRemoval() : prepareInstall();
}

// What else would be updated, first: nothing may surprise, and a new KWin or Qt under Shelf would leave it without its plugins
void PackageKitBackend::prepareInstall()
{
    pacman({u"-Q"_s}, [this, turn = m_turn](int code, const QString &out, const QString &) {
        if (turn != m_turn)
            return;
        if (code != 0)
            return end(false, tr("The list of installed packages can\u2019t be read."));
        m_installed.clear();
        for (const QString &line : out.split(u'\n', Qt::SkipEmptyParts))
            m_installed.insert(line.section(u' ', 0, 0), line.section(u' ', 1, 1));
        auto *t = new packagekit::Transaction(this);
        m_transaction = t;
        connect(t, &packagekit::Transaction::done, this, [this, t, turn](const packagekit::Result &r) {
            if (turn != m_turn)
                return;
            if (!r.ok)
                return end(false, r.error);
            const auto &updates = t->updates();
            if (const QString what = packagekit::wouldBreakShelf(updates, m_installed); !what.isEmpty())
                return end(false, tr("There is a new %1, and Shelf has to be built for it. Run shelf-update in Terminal first.").arg(what == u"kwin" || what == u"kdecoration" ? u"KWin"_s : u"Qt"_s));
            Job &job = m_queue.first();
            if (updates.isEmpty())
                return job.system() ? end(true) : run();   // nothing to tell
            job.asked = true;
            if (job.system()) {   // PackageKit wants a name; whichever it is, everything is updated
                job.package = updates.constFirst().name;
                job.repo = updates.constFirst().repo;
            }
            const int n = int(updates.size());
            QString info = job.system() ? (n == 1 ? tr("1 package will be updated.") : tr("%1 packages will be updated.").arg(n))
                         : n == 1       ? tr("Apps from Arch Linux need an up-to-date system, so 1 other package will be updated along with it.")
                                        : tr("Apps from Arch Linux need an up-to-date system, so %1 other packages will be updated along with it.").arg(n);
            if (packagekit::needsRestart(updates))
                info += u' ' + tr("Restart your computer afterwards.");
            // {app}: the store puts the name there
            Q_EMIT question(job.id, {{u"title"_s, job.system() ? tr("Update the system now?") : tr("Installing \u201c{app}\u201d also updates the system.")}, {u"info"_s, info},
                                     {u"action"_s, job.system() ? tr("Update") : tr("Install")}, {u"destructive"_s, false}});
        });
        t->getUpdates();
    });
}

void PackageKitBackend::prepareRemoval()
{
    const QString package = m_queue.constFirst().package;
    if (!canRemove(package))
        return end(false, tr("It is part of Shelf."));
    // pacman's dry run: PackageKit's asks for the password already
    pacman({u"-Rs"_s, u"--print"_s, u"--print-format"_s, u"%n"_s, u"--"_s, package}, [this, package, turn = m_turn](int code, const QString &out, const QString &err) {
        if (turn != m_turn)
            return;
        if (code != 0) {
            for (const QString &line : QString(err + out).split(u'\n'))
                if (const auto i = line.indexOf(u"required by "_s); i >= 0)
                    return end(false, tr("It can\u2019t be uninstalled because \u201c%1\u201d needs it.").arg(line.mid(i + 12).trimmed()));
            return end(false, tr("It can\u2019t be uninstalled."));
        }
        QStringList others = out.split(u'\n', Qt::SkipEmptyParts);
        others.removeAll(package);
        m_queue.first().asked = true;
        Q_EMIT question(m_queue.constFirst().id,
                        {{u"title"_s, tr("Are you sure you want to uninstall \u201c{app}\u201d?")},
                         {u"info"_s, others.isEmpty() ? tr("The package \u201c%1\u201d will be removed for all users.").arg(package)
                                                      : tr("The package \u201c%1\u201d will be removed for all users, along with what only it needs: %2.")
                                                            .arg(package, others.mid(0, 8).join(u", "_s) + (others.size() > 8 ? u" \u2026"_s : QString()))},
                         {u"action"_s, tr("Uninstall")}, {u"destructive"_s, true}});
    });
}

void PackageKitBackend::answer(const QString &id, bool yes)
{
    if (!m_busy || m_queue.isEmpty() || m_queue.constFirst().id != id || !m_queue.constFirst().asked)
        return;
    m_queue.first().asked = false;   // one answer
    yes ? run() : end(false);
}

void PackageKitBackend::run()
{
    const Job job = m_queue.constFirst();
    auto *t = new packagekit::Transaction(this);
    m_transaction = t;
    connect(t, &packagekit::Transaction::progress, this, [this, id = job.id](double f) { Q_EMIT progress(id, f, QString()); });
    connect(t, &packagekit::Transaction::done, this, [this, turn = m_turn](const packagekit::Result &r) {
        if (turn == m_turn)
            end(r.ok, r.cancelled ? QString() : r.error);
    });
    Q_EMIT progress(job.id, 0, QString());
    if (!job.files.isEmpty())
        t->installFiles(job.files);
    else if (job.op == Operation::Uninstall)
        t->remove(job.package);
    else
        t->installAndUpdate(job.more.isEmpty() ? QStringList{job.repo + u'/' + job.package} : job.more);
}

void PackageKitBackend::end(bool ok, const QString &error)
{
    const Job job = m_queue.takeFirst();
    m_busy = false;
    ++m_turn;
    m_transaction = nullptr;
    Q_EMIT finished(job.id, ok, error);
    QTimer::singleShot(0, this, &PackageKitBackend::next);
}

void PackageKitBackend::cancel(const QString &id)
{
    for (qsizetype i = 0; i < m_queue.size(); ++i) {
        if (m_queue[i].id != id)
            continue;
        if (i > 0 || !m_busy) {
            m_queue.removeAt(i);
            Q_EMIT finished(id, false, QString());
        } else if (m_queue[i].asked) {
            answer(id, false);
        } else if (m_transaction) {
            m_transaction->cancel();   // its done() ends the job: PackageKit decides whether it can still stop
        }
        return;
    }
}

bool PackageKitBackend::launch(const QString &desktopId)
{
    return !desktopId.isEmpty() && QProcess::startDetached(u"gtk-launch"_s, {desktopId});
}

} // namespace appstore
