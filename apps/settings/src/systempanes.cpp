#include "systempanes.h"
#include "icons.h"
#include "apps.h"
#include "commandrunner.h"

#include <QDateTime>
#include <QJsonArray>
#include <QJsonDocument>
#include <QJsonObject>
#include <QDir>
#include <QFile>
#include <QFileInfo>
#include <QLocale>
#include <QProcess>
#include <QRegularExpression>
#include <QSaveFile>
#include <QStandardPaths>
#include <QSysInfo>
#include <algorithm>

using namespace Qt::StringLiterals;

// ---------------------------------------------------------------- Login Items
LoginItems::LoginItems(QObject *parent)
    : LoginItems(BackgroundItems::Dirs::standard(), QStandardPaths::standardLocations(QStandardPaths::ApplicationsLocation),
                 CommandRunner::system(), parent)
{
}

LoginItems::LoginItems(const QString &dir, const QStringList &appDirs, QObject *parent)
    : LoginItems(BackgroundItems::Dirs{{dir}, {}, {}}, appDirs, CommandRunner::system(), parent)
{
}

LoginItems::LoginItems(const BackgroundItems::Dirs &dirs, const QStringList &appDirs, CommandRunner *runner, QObject *parent)
    : QObject(parent), m_dir(dirs.autostart.value(0)), m_appDirs(appDirs), m_dirs(dirs), m_runner(runner)
{
    refresh();
}

void LoginItems::refresh()
{
    m_items.clear();
    m_background.clear();
    const auto isPackaged = [this](const QString &id) {
        return std::any_of(m_dirs.autostart.cbegin() + 1, m_dirs.autostart.cend(), [&id](const QString &d) { return QFileInfo::exists(d + u'/' + id + u".desktop"_s); });
    };
    QMap<QString, QString> off = m_off;
    for (const BackgroundItem &b : BackgroundItems::scan(m_dirs)) {
        if (b.own || (!b.unit && !isPackaged(b.id)))
            continue;
        off.remove(b.id);
        m_background << QVariantMap{{u"id"_s, b.id}, {u"name"_s, b.name}, {u"app"_s, !b.unit}, {u"enabled"_s, b.enabled}};
    }
    for (auto it = off.cbegin(); it != off.cend(); ++it)
        m_background << QVariantMap{{u"id"_s, it.key()}, {u"name"_s, it.value()}, {u"app"_s, false}, {u"enabled"_s, false}};
    std::sort(m_background.begin(), m_background.end(), [](const QVariant &a, const QVariant &b) {
        return a.toMap().value(u"name"_s).toString().localeAwareCompare(b.toMap().value(u"name"_s).toString()) < 0;
    });
    for (const QFileInfo &fi : QDir(m_dir).entryInfoList({u"*.desktop"_s}, QDir::Files, QDir::Name | QDir::IgnoreCase)) {
        const QString id = fi.completeBaseName();
        if (isPackaged(id))
            continue;   // the user's switch for one of the background items
        auto e = AppsModel::parseDesktopFile(fi.absoluteFilePath(), id);
        if (!e)
            e = AppsModel::parseDesktopFile(fi.absoluteFilePath(), id, true);
        // a switched-off entry (Hidden=true) doesn't parse as an app: read its name directly
        QString name = e ? e->name : QString(), icon = e ? e->icon : QString();
        if (name.isEmpty()) {
            QFile f(fi.absoluteFilePath());
            if (f.open(QIODevice::ReadOnly))
                for (const QByteArray &line : f.readAll().split('\n')) {
                    if (name.isEmpty() && line.startsWith("Name="))
                        name = QString::fromUtf8(line.mid(5)).trimmed();
                    if (icon.isEmpty() && line.startsWith("Icon="))
                        icon = QString::fromUtf8(line.mid(5)).trimmed();
                }
        }
        m_items << QVariantMap{{u"id"_s, id}, {u"name"_s, name.isEmpty() ? id : name}, {u"icon"_s, ShelfKit::Icons::forApp(id, icon)},
                               {u"enabled"_s, AppsModel::autostartEnabled(m_dir, id)}};
    }
    Q_EMIT changed();
}

QVariantList LoginItems::apps() const
{
    QVariantList out;
    QStringList seen;
    for (const QVariant &i : m_items)
        seen << i.toMap().value(u"id"_s).toString();
    for (const QString &dir : m_appDirs)
        for (const QFileInfo &fi : QDir(dir).entryInfoList({u"*.desktop"_s}, QDir::Files)) {
            const QString id = fi.completeBaseName();
            if (seen.contains(id))
                continue;
            seen << id;
            if (const auto e = AppsModel::parseDesktopFile(fi.absoluteFilePath(), id))
                out << QVariantMap{{u"id"_s, id}, {u"name"_s, e->name}};
        }
    std::sort(out.begin(), out.end(), [](const QVariant &a, const QVariant &b) {
        return a.toMap().value(u"name"_s).toString().compare(b.toMap().value(u"name"_s).toString(), Qt::CaseInsensitive) < 0;
    });
    return out;
}

bool LoginItems::add(const QString &id)
{
    for (const QString &dir : m_appDirs) {
        const QString file = dir + u'/' + id + u".desktop"_s;
        if (!QFileInfo::exists(file))
            continue;
        const bool ok = AppsModel::writeAutostart(m_dir, id, file, true);
        refresh();
        return ok;
    }
    return false;
}

bool LoginItems::remove(const QString &id)
{
    const bool ok = !id.contains(u'/') && QFile::moveToTrash(path(id));
    refresh();
    return ok;
}

bool LoginItems::setEnabled(const QString &id, bool on)
{
    QFile f(path(id));
    if (id.contains(u'/') || !f.open(QIODevice::ReadOnly))
        return false;
    QByteArrayList lines = f.readAll().split('\n');
    f.close();
    bool main = false;
    qsizetype insertAt = -1;
    for (qsizetype i = 0; i < lines.size();) {
        const QByteArray l = lines.at(i).trimmed();
        if (l.startsWith('['))
            main = l == "[Desktop Entry]";
        if (main && l.startsWith('['))
            insertAt = i + 1;
        if (main && (l.startsWith("Hidden=") || l.startsWith("X-GNOME-Autostart-enabled=")))
            lines.removeAt(i);
        else
            ++i;
    }
    if (insertAt < 0)
        return false;
    if (!on)
        lines.insert(insertAt, "Hidden=true");
    QSaveFile out(path(id));
    const bool ok = out.open(QIODevice::WriteOnly) && out.write(lines.join('\n')) >= 0 && out.commit();
    refresh();
    return ok;
}

bool LoginItems::setBackground(const QString &id, bool app, bool on)
{
    if (id.isEmpty() || id.contains(u'/') || id.startsWith(u'-'))
        return false;
    if (app) {
        // the package's file stays as it is: a copy in the user's folder goes before it
        if (!QFileInfo::exists(path(id))) {
            QDir().mkpath(m_dir);
            bool copied = false;
            for (qsizetype i = 1; i < m_dirs.autostart.size() && !copied; ++i)
                copied = QFile::copy(m_dirs.autostart.at(i) + u'/' + id + u".desktop"_s, path(id));
            if (!copied)
                return false;
        }
        return setEnabled(id, on);
    }
    for (const QVariant &v : std::as_const(m_background))
        if (const QVariantMap m = v.toMap(); m.value(u"id"_s).toString() == id && !m.value(u"app"_s).toBool()) {
            if (on)
                m_off.remove(id);
            else
                m_off.insert(id, m.value(u"name"_s).toString());
            m_runner->run(u"systemctl"_s, {u"--user"_s, on ? u"enable"_s : u"disable"_s, u"--now"_s, u"--"_s, id}, 15000, this, [this](int, const QString &) { refresh(); });
            return true;
        }
    return false;
}

// ---------------------------------------------------------------- Software Update
SoftwareUpdate::SoftwareUpdate(QObject *parent) : SoftwareUpdate(CommandRunner::system(), parent) {}
SoftwareUpdate::SoftwareUpdate(CommandRunner *runner, QObject *parent) : QObject(parent), m_runner(runner) {}

bool SoftwareUpdate::fresh() const { return m_runner->hasProgram(u"checkupdates"_s); }

QVariantList SoftwareUpdate::parsePackages(const QString &out)   // "name 1.0-1 -> 1.1-1"
{
    static const QRegularExpression re(u"^(\\S+) (\\S+) -> (\\S+)(.*)$"_s);
    QVariantList list;
    for (const QString &line : out.split(u'\n', Qt::SkipEmptyParts))
        if (const auto m = re.match(line.trimmed()); m.hasMatch() && !m.captured(4).contains(u"[ignored]"))
            list << QVariantMap{{u"name"_s, m.captured(1)}, {u"from"_s, m.captured(2)}, {u"to"_s, m.captured(3)}};
    return list;
}

void SoftwareUpdate::check()
{
    if (m_pending)
        return;
    m_problem.clear();
    const bool pacman = fresh() || m_runner->hasProgram(u"pacman"_s), flatpak = m_runner->hasProgram(u"flatpak"_s);
    m_pending = int(pacman) + int(flatpak);
    if (!m_pending) {
        m_problem = tr("No package manager was found.");
        m_checked = true;
    }
    Q_EMIT changed();
    if (pacman)
        m_runner->run(fresh() ? u"checkupdates"_s : u"pacman"_s, fresh() ? QStringList{u"--nocolor"_s} : QStringList{u"-Qu"_s}, 120000, this,
                      [this](int code, const QString &out) {
                          m_packages = parsePackages(out);
                          // no updates: checkupdates ends with 2, pacman -Qu with 1
                          if (code != 0 && code != (fresh() ? 2 : 1))
                              m_problem = tr("The Arch package servers couldn\u2019t be reached.");
                          done();
                      });
    if (flatpak)
        m_runner->run(u"flatpak"_s, {u"remote-ls"_s, u"--updates"_s, u"--columns=name,version"_s}, 120000, this, [this](int code, const QString &out) {
            m_flatpaks.clear();
            if (code == 0)
                for (const QString &line : out.split(u'\n', Qt::SkipEmptyParts))
                    m_flatpaks << QVariantMap{{u"name"_s, line.section(u'\t', 0, 0)}, {u"to"_s, line.section(u'\t', 1, 1)}};
            else if (m_problem.isEmpty())
                m_problem = tr("Flathub couldn\u2019t be reached.");
            done();
        });
}

void SoftwareUpdate::done()
{
    if (--m_pending == 0)
        m_checked = true;
    Q_EMIT changed();
}

QString SoftwareUpdate::rebuildFor(const QVariantList &packages)
{
    QStringList out;
    const QList<std::pair<QString, QString>> built{{u"kwin"_s, u"KWin"_s}, {u"qt6-base"_s, u"Qt"_s}};
    for (const auto &[package, name] : built)
        for (const QVariant &v : packages)
            if (const QVariantMap p = v.toMap(); p.value(u"name"_s) == package)
                out << name + u' ' + p.value(u"to"_s).toString().section(u'-', 0, 0).section(u':', -1);
    return out.join(tr(" and "));
}

QStringList SoftwareUpdate::installCommand(bool rebuild)
{
    if (!rebuild)
        return {u"-e"_s, u"sudo"_s, u"pacman"_s, u"-Syu"_s};
    // Terminal closes with its command: what shelf-update says at the end has to be readable
    return {u"-e"_s, u"bash"_s, u"-c"_s, u"shelf-update; echo; read -rp 'Press Return to close this window.'"_s};
}

bool SoftwareUpdate::install(bool rebuild) const { return QProcess::startDetached(u"shelf-terminal"_s, installCommand(rebuild)); }

// ---------------------------------------------------------------- Appearance > Other Apps
AppTheme::AppTheme(QObject *parent) : AppTheme(CommandRunner::system(), parent) {}
AppTheme::AppTheme(CommandRunner *runner, QObject *parent) : QObject(parent), m_runner(runner) { refresh(); }
bool AppTheme::available() const { return m_runner->hasProgram(u"shelf-app-theme"_s); }

void AppTheme::refresh()
{
    if (!available())
        return;
    m_runner->run(u"shelf-app-theme"_s, {u"status"_s}, 15000, this, [this](int code, const QString &out) {
        m_busy = false;
        if (code == 0)
            m_status = QJsonDocument::fromJson(out.toUtf8()).object().toVariantMap();
        Q_EMIT changed();
    });
}

void AppTheme::setEnabled(bool on)
{
    if (m_busy || !available() || on == enabled())
        return;
    m_busy = true;
    m_problem.clear();
    Q_EMIT changed();
    m_runner->run(u"shelf-app-theme"_s, {on ? u"enable"_s : u"disable"_s}, 60000, this, [this, on](int code, const QString &) {
        if (code != 0)
            m_problem = on ? tr("The colors couldn\u2019t be applied. Nothing was changed.") : tr("The colors couldn\u2019t be removed completely.");
        refresh();
    });
}

// ---------------------------------------------------------------- About > Shelf without a crash
UsageRecord::UsageRecord(QObject *parent) : UsageRecord(CommandRunner::system(), parent) {}
UsageRecord::UsageRecord(CommandRunner *runner, QObject *parent) : QObject(parent), m_runner(runner) {}
bool UsageRecord::available() const { return m_runner->hasProgram(u"shelf-record"_s); }

void UsageRecord::refresh()
{
    if (!available())
        return;
    m_runner->run(u"shelf-record"_s, {u"--json"_s}, 60000, this, [this](int code, const QString &out) {
        const QVariantMap got = code == 0 ? QJsonDocument::fromJson(out.toUtf8()).object().toVariantMap() : QVariantMap();
        m_failed = !got.contains(u"streak"_s);
        if (!m_failed)
            m_summary = got;
        Q_EMIT changed();
    });
}

// ---------------------------------------------------------------- About > Last sleep
SleepRecord::SleepRecord(QObject *parent) : SleepRecord(CommandRunner::system(), parent) {}
SleepRecord::SleepRecord(CommandRunner *runner, QObject *parent) : QObject(parent), m_runner(runner) {}
bool SleepRecord::available() const { return m_runner->hasProgram(u"shelf-sleep-check"_s); }

void SleepRecord::refresh()
{
    if (!available())
        return;
    m_runner->run(u"shelf-sleep-check"_s, {u"--json"_s}, 20000, this, [this](int code, const QString &out) {
        const QJsonObject o = code == 0 ? QJsonDocument::fromJson(out.toUtf8()).object() : QJsonObject();
        const QJsonObject last = o.value(u"last"_s).toObject();
        const QString how = last.value(u"how"_s).toString();
        m_result = o.isEmpty() ? tr("The journal couldn\u2019t be read") : how == u"woke" ? tr("Woke up") : how == u"refused" ? tr("Didn\u2019t go to sleep")
            : how == u"lost" ? tr("Didn\u2019t wake up") : how == u"going" ? tr("Unknown") : tr("Never");
        m_detail.clear();
        if (!last.isEmpty()) {
            m_detail = QLocale().toString(QDateTime::fromSecsSinceEpoch(qint64(last.value(u"time"_s).toDouble())), QLocale::ShortFormat);
            if (how == u"refused" || how == u"lost")
                m_detail += last.value(u"why"_s).toString().contains(u"wake up"_s) ? tr(". Something asked it to wake up while it was still going to sleep.") : tr(".");
            const QJsonArray after = last.value(u"after"_s).toArray();
            if (how == u"woke" && !after.isEmpty())
                m_detail += tr(". There was trouble afterwards.");
        }
        const QJsonObject setup = o.value(u"setup"_s).toObject();
        m_advice = !setup.isEmpty() && !setup.value(u"safe"_s).toBool()
            ? tr("If sleep is refused, this computer tries a second kind of sleep that it may not wake up from. shelf-sleep-check in Terminal shows how to turn that off.") : QString();
        Q_EMIT changed();
    });
}

// ---------------------------------------------------------------- Printers
Printers::Printers(QObject *parent) : Printers(CommandRunner::system(), parent) {}
Printers::Printers(CommandRunner *runner, QObject *parent) : QObject(parent), m_runner(runner) {}
bool Printers::available() const { return m_runner->hasProgram(u"lpstat"_s); }

QVariantList Printers::parse(const QString &out, QString *def)
{
    QVariantList list;
    def->clear();
    // LC_ALL isn't ours to set through the runner: rely on the parts of `lpstat -e` / `-d` that aren't translated: -e
    // prints bare names, -d ends in ": NAME"
    const QStringList lines = out.split(u'\n', Qt::SkipEmptyParts);
    QStringList names;
    for (const QString &raw : lines) {
        const QString l = raw.trimmed();
        if (l.contains(u' ')) {
            if (l.contains(u": "_s))
                *def = l.section(u": "_s, -1);
        } else if (!l.isEmpty())
            names << l;
    }
    for (const QString &n : std::as_const(names))
        list << QVariantMap{{u"name"_s, n}, {u"title"_s, QString(n).replace(u'_', u' ')}, {u"isDefault"_s, n == *def}};
    return list;
}

void Printers::refresh()
{
    if (!available())
        return;
    m_runner->run(u"lpstat"_s, {u"-e"_s, u"-d"_s}, 8000, this, [this](int, const QString &out) {
        m_printers = parse(out, &m_default);
        Q_EMIT changed();
    });
}

void Printers::setDefault(const QString &name)
{
    m_runner->run(u"lpoptions"_s, {u"-d"_s, name}, 8000, this, [this](int, const QString &) { refresh(); });
}

// ---------------------------------------------------------------- Sharing, Startup Disk
Sharing::Sharing(QObject *parent) : Sharing(CommandRunner::system(), parent) {}
Sharing::Sharing(CommandRunner *runner, QObject *parent) : QObject(parent), m_runner(runner) {}
QString Sharing::hostName() const { return QSysInfo::machineHostName(); }

static const QList<QPair<QString, QString>> &sharingServices()
{
    static const QList<QPair<QString, QString>> s{{u"files"_s, u"smb.service"_s}, {u"login"_s, u"sshd.service"_s}};
    return s;
}

void Sharing::refresh()
{
    if (!m_runner->hasProgram(u"systemctl"_s))
        return;
    QStringList args{u"show"_s, u"--property=Id,LoadState,ActiveState"_s};
    for (const auto &s : sharingServices())
        args << s.second;
    m_runner->run(u"systemctl"_s, args, 8000, this, [this](int, const QString &out) {
        m_services.clear();
        const QStringList blocks = out.split(u"\n\n"_s, Qt::SkipEmptyParts);
        for (const auto &[id, unit] : sharingServices()) {
            bool installed = false, on = false;
            for (const QString &b : blocks)
                if (b.split(u'\n').contains(u"Id="_s + unit)) {
                    installed = b.contains(u"LoadState=loaded"_s);
                    on = b.contains(u"ActiveState=active"_s);
                }
            m_services << QVariantMap{{u"id"_s, id}, {u"unit"_s, unit}, {u"installed"_s, installed}, {u"on"_s, on}};
        }
        Q_EMIT changed();
    });
}

void Sharing::setService(const QString &unit, bool on)
{
    if (m_busy || !std::any_of(sharingServices().begin(), sharingServices().end(), [&](const auto &s) { return s.second == unit; }))
        return;
    m_busy = true;
    Q_EMIT changed();
    m_runner->run(u"systemctl"_s, {on ? u"enable"_s : u"disable"_s, u"--now"_s, unit}, 120000, this, [this](int, const QString &) {
        m_busy = false;
        refresh();
        Q_EMIT changed();
    });
}

QVariantList Sharing::parseBoot(const QString &out)
{
    static const QRegularExpression entry(u"^Boot([0-9A-Fa-f]{4})(\\*?) ([^\\t]*)"_s);
    QString current;
    QVariantList list;
    for (const QString &line : out.split(u'\n')) {
        if (line.startsWith(u"BootCurrent: "))
            current = line.mid(13).trimmed();
        if (const auto m = entry.match(line); m.hasMatch() && !m.captured(2).isEmpty())   // * = active
            list << QVariantMap{{u"name"_s, m.captured(3).trimmed()}, {u"current"_s, m.captured(1) == current}};
    }
    return list;
}

void Sharing::readBootEntries()
{
    if (!m_runner->hasProgram(u"efibootmgr"_s))
        return;
    m_runner->run(u"efibootmgr"_s, {}, 5000, this, [this](int, const QString &out) {
        m_boot = parseBoot(out);
        Q_EMIT changed();
    });
}
