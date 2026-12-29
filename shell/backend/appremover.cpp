#include "appremover.h"
#include "alerts.h"
#include "packagekit.h"

#include <QFile>
#include <QFileInfo>
#include <QProcess>
#include <QProcessEnvironment>
#include <QTimer>

using namespace Qt::StringLiterals;

AppRemover::AppRemover(QObject *parent)
    : QObject(parent), m_helper(qEnvironmentVariable("SHELF_UNINSTALL_HELPER"))
{
    m_tools = qEnvironmentVariable("SHELF_UNINSTALL_TOOLS");
    m_ask = [](const QVariantMap &p, std::function<void(const QString &, bool)> reply) { Alerts::instance()->ask(p, std::move(reply)); };
}

void AppRemover::run(const QString &program, const QStringList &args, int timeoutMs, Done done)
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
    if (timeoutMs > 0)
        QTimer::singleShot(timeoutMs, p, &QProcess::kill);
    p->start(program, args);
}

void AppRemover::inspect(const QString &appId, const QString &file, std::function<void(Plan)> done)
{
    Plan plan;
    plan.file = file;
    const QString real = QFileInfo(file).canonicalFilePath();
    if (appId.startsWith(u"org.shelf.") || real.isEmpty()) {
        plan.kind = real.isEmpty() && !appId.startsWith(u"org.shelf.") ? Plan::Unknown : Plan::Protected;
        return done(plan);
    }
    if (file.contains(u"/flatpak/exports/"_s)) {
        plan.kind = file.startsWith(u"/var/lib/flatpak/"_s) ? Plan::FlatpakSystem : Plan::Flatpak;
        plan.targets = {appId};
        QFile f(real);   // X-Flatpak=<ref>: the entry may be named differently
        if (f.open(QIODevice::ReadOnly))
            for (const QByteArray &line : f.readAll().split('\n'))
                if (line.startsWith("X-Flatpak="))
                    plan.targets = {QString::fromUtf8(line.mid(10)).trimmed()};
        return done(plan);
    }
    const QString pacman = m_tools.isEmpty() ? u"/usr/bin/pacman"_s : m_tools + u"/pacman"_s;
    run(pacman, {u"-Qqo"_s, u"--"_s, real}, 10000, [this, plan, pacman, done](int code, const QString &out, const QString &) mutable {
        const QString package = out.trimmed().section(u'\n', 0, 0);
        if (code != 0 || package.isEmpty()) {
            // no package owns it: only a launcher somebody wrote, if it is ours to delete
            plan.kind = QFileInfo(QFileInfo(plan.file).absolutePath()).isWritable() ? Plan::Launcher : Plan::Unknown;
            return done(plan);
        }
        if (package.startsWith(u"shelf")) {
            plan.kind = Plan::Protected;
            return done(plan);
        }
        // a dry run: what would go (the app and what only it needed)
        run(pacman, {u"-Rs"_s, u"--print"_s, u"--print-format"_s, u"%n"_s, u"--"_s, package}, 20000,
            [plan, package, done](int code, const QString &out, const QString &err) mutable {
                plan.targets = {package};
                if (code != 0) {
                    plan.kind = Plan::Needed;
                    for (const QString &line : QString(err + out).split(u'\n'))   // "removing a breaks dependency 'a' required by b"
                        if (const auto i = line.indexOf(u"required by "_s); i >= 0)
                            plan.neededBy = line.mid(i + 12).trimmed();
                    return done(plan);
                }
                plan.kind = Plan::Pacman;
                for (const QString &n : out.split(u'\n', Qt::SkipEmptyParts))
                    if (n.trimmed() != package)
                        plan.targets << n.trimmed();
                done(plan);
            });
    });
}

QVariantMap AppRemover::promptFor(const Plan &p)
{
    QString info;
    switch (p.kind) {
    case Plan::Launcher:
        info = tr("Only its entry in Apps goes to the Trash. No program is removed.");
        break;
    case Plan::Pacman:
        info = p.targets.size() == 1 ? tr("The package \u201c%1\u201d will be uninstalled for all users.").arg(p.targets.first())
             : tr("The package \u201c%1\u201d will be uninstalled for all users, along with what only it needs: %2.")
                   .arg(p.targets.first(), p.targets.mid(1, 8).join(u", "_s) + (p.targets.size() > 9 ? u" \u2026"_s : QString()));
        break;
    default:
        info = tr("The app will be uninstalled. Your documents and its settings stay.");
    }
    return {{u"title"_s, tr("Are you sure you want to delete the application \u201c%1\u201d?").arg(p.name)}, {u"info"_s, info}, {u"icon"_s, p.icon},
            {u"buttons"_s, QVariantList{QVariantMap{{u"id"_s, u"cancel"_s}, {u"text"_s, tr("Cancel")}, {u"cancel"_s, true}, {u"default"_s, true}},
                                        QVariantMap{{u"id"_s, u"delete"_s}, {u"text"_s, tr("Delete")}, {u"destructive"_s, true}}}}};
}

void AppRemover::say(const QString &title, const QString &info, const QString &icon)
{
    m_ask({{u"title"_s, title}, {u"info"_s, info}, {u"icon"_s, icon},
           {u"buttons"_s, QVariantList{QVariantMap{{u"id"_s, u"ok"_s}, {u"text"_s, tr("OK")}, {u"default"_s, true}, {u"cancel"_s, true}}}}},
          [](const QString &, bool) {});
}

void AppRemover::ask(const QString &appId, const QString &name, const QString &icon, const QString &file, bool running)
{
    if (running)
        return say(tr("The application \u201c%1\u201d can\u2019t be deleted because it\u2019s open.").arg(name), tr("Quit it and try again."), icon);
    inspect(appId, file, [this, appId, name, icon](Plan p) {
        p.name = name;
        p.icon = icon;
        const QString no = tr("\u201c%1\u201d can\u2019t be deleted.").arg(name);
        if (p.kind == Plan::Protected)
            return say(no, tr("It\u2019s part of Shelf."), icon);
        if (p.kind == Plan::Unknown)
            return say(no, tr("Shelf can\u2019t tell how it was installed."), icon);
        if (p.kind == Plan::Needed)
            return say(no, p.neededBy.isEmpty() ? tr("Other software needs it.") : tr("\u201c%1\u201d needs it.").arg(p.neededBy), icon);
        m_ask(promptFor(p), [this, appId, p](const QString &choice, bool) {
            if (choice == u"delete")
                remove(appId, p);
        });
    });
}

void AppRemover::remove(const QString &appId, const Plan &p)
{
    const QString no = tr("\u201c%1\u201d couldn\u2019t be deleted.").arg(p.name);
    if (p.kind == Plan::Launcher) {
        if (QFile::moveToTrash(p.file))
            Q_EMIT removed(appId);
        else
            say(no, tr("Its entry can\u2019t be moved to the Trash."), p.icon);
        return;
    }
    if (m_helper.isEmpty() && m_tools.isEmpty() && p.kind != Plan::Pacman) {
        run(u"/usr/bin/flatpak"_s, {u"uninstall"_s, u"-y"_s, u"--noninteractive"_s, p.kind == Plan::Flatpak ? u"--user"_s : u"--system"_s, u"--"_s, p.targets.first()}, 0,
            [this, appId, p, no](int code, const QString &, const QString &err) {
                if (code == 0)
                    Q_EMIT removed(appId);
                else
                    say(no, err.trimmed().section(u'\n', -1), p.icon);
            });
        return;
    }
    if (m_helper.isEmpty() && m_tools.isEmpty() && packagekit::present()) {
        auto *t = new packagekit::Transaction(this);
        connect(t, &packagekit::Transaction::done, this, [this, appId, p, no](const packagekit::Result &r) {
            if (r.ok)
                Q_EMIT removed(appId);
            else if (!r.cancelled)
                say(no, r.error, p.icon);
        });
        return t->remove(p.targets.first());
    }
    if (m_helper.isEmpty())
        return say(no, p.kind == Plan::Pacman ? tr("Shelf can\u2019t uninstall packages yet. In Terminal: sudo pacman -Rs %1").arg(p.targets.first())
                                              : tr("Shelf can\u2019t uninstall from here yet. Use the App Store."), p.icon);
    const QString how = p.kind == Plan::Pacman ? u"pacman"_s : p.kind == Plan::Flatpak ? u"flatpak-user"_s : u"flatpak-system"_s;
    // only the package itself: the helper repeats the dry run's dependency check at that moment
    run(m_helper, {how, p.targets.first()}, 0, [this, appId, p, no](int code, const QString &, const QString &err) {
        if (code == 0)
            Q_EMIT removed(appId);
        else if (code != 126)   // 126: the password sheet was cancelled (pkexec)
            say(no, err.trimmed().section(u'\n', -1), p.icon);
    });
}
