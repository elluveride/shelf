#include "appindex.h"

#include <QDir>
#include <QDirIterator>
#include <QFile>
#include <QFileInfo>
#include <QSet>
#include <QStandardPaths>
#include <QSysInfo>

#include <algorithm>

using namespace Qt::StringLiterals;

namespace {
// They start something else: their name in Exec says nothing about the app
bool isLauncher(const QString &program)
{
    static const QSet<QString> names{u"sh"_s, u"bash"_s, u"env"_s, u"flatpak"_s, u"snap"_s, u"perl"_s, u"node"_s, u"java"_s, u"wine"_s, u"gjs"_s, u"pkexec"_s, u"sudo"_s,
                                     u"gtk-launch"_s, u"kioclient"_s, u"xdg-open"_s, u"systemctl"_s, u"systemd-run"_s, u"gapplication"_s, u"dbus-launch"_s, u"qdbus6"_s, u"kcmshell6"_s};
    return names.contains(program) || program.startsWith(u"python") || program.startsWith(u"electron") || program.startsWith(u"ruby");
}

// Shelf names a scope after the program, with '_' for every letter systemd wouldn't take
QString plain(QString s)
{
    for (QChar &c : s)
        if (!(c.unicode() < 128 && (c.isLetterOrNumber() || c == u'_' || c == u'.')))
            c = u'_';
    return s;
}

// Of a sandbox or a script, not of the app
bool isWrapper(const QString &program)
{
    return program == u"bwrap" || program == u"xdg-dbus-proxy" || program == u"sh" || program == u"bash" || program == u"env" || program == u"systemd-run";
}

QString fileName(const QString &path)
{
    QString f = path.section(u'/', -1);
    if (f.endsWith(u" (deleted)"))   // the program was updated while it runs
        f.chop(10);
    return f;
}

QString unescaped(const QString &s)   // systemd writes "-" in a name as "\x2d"
{
    QString out;
    for (qsizetype i = 0; i < s.size(); ++i) {
        bool ok = false;
        if (s[i] == u'\\' && i + 3 < s.size() && s[i + 1] == u'x') {
            const int c = s.mid(i + 2, 2).toInt(&ok, 16);
            if (ok) {
                out += QChar(c);
                i += 3;
                continue;
            }
        }
        out += s[i];
    }
    return out;
}
} // namespace

// ---------------------------------------------------------------- .desktop files
AppIndex::AppIndex(const QStringList &folders)
    : m_folders(folders)
{
    if (m_folders.isEmpty())
        m_folders = QStandardPaths::standardLocations(QStandardPaths::ApplicationsLocation);
    read();
}

bool AppIndex::refresh()
{
    for (const QString &f : std::as_const(m_folders))
        if (QFileInfo(f).lastModified().toMSecsSinceEpoch() != m_changed.value(f)) {
            read();
            return true;
        }
    return false;
}

AppEntry AppIndex::parse(const QString &id, const QByteArray &file)
{
    AppEntry e;
    bool inside = false, app = false, gone = false;
    QString tryExec;
    for (const QByteArray &raw : file.split('\n')) {
        const QByteArray line = raw.trimmed();
        if (line.startsWith('[')) {
            if (inside)
                break;   // the actions after it have Names and Execs too
            inside = line == "[Desktop Entry]";
            continue;
        }
        const auto eq = line.indexOf('=');
        if (!inside || eq < 0)
            continue;
        const QByteArray key = line.left(eq).trimmed();
        const QString value = QString::fromUtf8(line.mid(eq + 1).trimmed());
        if (key == "Type")
            app = value == u"Application";
        else if (key == "Name")
            e.name = value;
        else if (key == "Icon")
            e.icon = value;
        else if (key == "NoDisplay")
            e.hidden = value == u"true";
        else if (key == "Hidden")
            gone = value == u"true";
        else if (key == "Exec") {
            // the first word that isn't "env" or "NAME=value"
            for (QString word : value.split(u' ', Qt::SkipEmptyParts)) {
                word.remove(u'"');
                if (word == u"env" || word.endsWith(u"/env") || (word.contains(u'=') && !word.startsWith(u'/')))
                    continue;
                e.program = fileName(word);
                break;
            }
        }
    }
    if (app && !gone)
        e.id = id;
    return e;
}

void AppIndex::read()
{
    m_entries.clear();
    m_ids.clear();
    m_programs.clear();
    m_changed.clear();
    for (const QString &folder : std::as_const(m_folders)) {
        m_changed.insert(folder, QFileInfo(folder).lastModified().toMSecsSinceEpoch());
        QDirIterator it(folder, {u"*.desktop"_s}, QDir::Files, QDirIterator::Subdirectories | QDirIterator::FollowSymlinks);
        while (it.hasNext()) {
            const QString path = it.next();
            QString id = path.mid(folder.size() + 1).chopped(8);
            id.replace(u'/', u'-');
            if (m_ids.contains(id))
                continue;   // a folder before this one has its own version
            QFile f(path);
            if (!f.open(QIODevice::ReadOnly))
                continue;
            const AppEntry e = parse(id, f.read(256 * 1024));
            m_ids.insert(id, e.id.isEmpty() ? -1 : int(m_entries.size()));
            if (!e.id.isEmpty())
                m_entries.push_back(e);
        }
    }
    // Several entries can start the same program (Steam's games, LibreOffice's parts): the one named after it, then one that is shown
    const auto rank = [](const AppEntry &e) { return (e.id.compare(e.program, Qt::CaseInsensitive) == 0 || e.id.endsWith(u'.' + e.program, Qt::CaseInsensitive) ? 2 : 0) + (e.hidden ? 0 : 1); };
    for (int i = 0; i < int(m_entries.size()); ++i) {
        const AppEntry &e = m_entries[size_t(i)];
        if (e.program.isEmpty() || isLauncher(e.program))
            continue;
        for (const QString &key : {e.program, plain(e.program)}) {
            const auto had = m_programs.constFind(key);
            if (had == m_programs.constEnd() || rank(e) > rank(m_entries[size_t(*had)]))
                m_programs.insert(key, i);
        }
    }
}

const AppEntry *AppIndex::byId(const QString &id) const
{
    const int i = m_ids.value(id, -1);
    return i < 0 ? nullptr : &m_entries[size_t(i)];
}

const AppEntry *AppIndex::byProgram(const QString &program) const
{
    const int i = m_programs.value(program, -1);
    return i < 0 ? nullptr : &m_entries[size_t(i)];
}

// ---------------------------------------------------------------- facts
namespace identity {

void fromCgroup(const QByteArray &text, ProcessFacts &facts)
{
    const auto at = text.indexOf("0::");   // cgroup v2
    const QString path = QString::fromUtf8(at < 0 ? QByteArray() : text.mid(at + 3, text.indexOf('\n', at) - at - 3));
    facts.unit = path.section(u'/', -1);
    facts.slice.clear();
    const QStringList parts = path.split(u'/', Qt::SkipEmptyParts);
    for (const QString &p : parts)
        if (p == u"app.slice" || p == u"session.slice" || p == u"background.slice" || p == u"system.slice")
            facts.slice = p;
}

QStringList unitNames(const QString &unit)
{
    // app[-<launcher>]-<id>-<number>.scope, app[-<launcher>]-<id>[@<number>].service, Shelf's app-shelf-<program>-<pid>-<count>.scope
    if (!unit.startsWith(u"app-"))
        return {};
    QString name = unit.mid(4);
    if (name.endsWith(u".scope"))
        name.chop(6);
    else if (name.endsWith(u".service"))
        name = name.chopped(8).section(u'@', 0, 0);
    else
        return {};
    QStringList words = name.split(u'-');
    const auto isNumber = [](const QString &w) { return !w.isEmpty() && std::all_of(w.begin(), w.end(), [](QChar c) { return c.isDigit(); }); };
    while (words.size() > 1 && isNumber(words.last()))
        words.removeLast();
    QStringList out;
    if (words.size() > 1)
        out << unescaped(words.mid(1).join(u'-'));
    out << unescaped(words.join(u'-'));
    return out;
}

QString kindOf(const ProcessFacts &f, const QByteArray &elfHead, bool kernel)
{
    if (kernel)
        return u"Kernel"_s;
    const QString program = fileName(f.exe);
    if (program.startsWith(u"wine") || f.exe.contains(u"/wine/") || f.exe.contains(u"/Proton", Qt::CaseInsensitive))
        return u"Wine"_s;
    if (f.unit.startsWith(u"app-flatpak-") && !program.isEmpty() && !isWrapper(program))
        return u"Flatpak"_s;
    if (f.exe.startsWith(u"/tmp/.mount_"))
        return u"AppImage"_s;
    if (!elfHead.startsWith("\x7f" "ELF") || elfHead.size() < 5)
        return {};
    return elfHead[4] == 1 ? u"32-bit"_s : QSysInfo::currentCpuArchitecture();
}

QHash<qint64, ProcessIdentity> decide(const std::vector<Process> &processes, const AppIndex &apps)
{
    QHash<qint64, ProcessIdentity> out;
    QHash<QString, std::vector<const Process *>> units;   // the processes of each app's unit
    QHash<qint64, const Process *> all;
    for (const Process &p : processes) {
        all.insert(p.pid, &p);
        if (p.facts->unit.startsWith(u"app-"))
            units[p.facts->unit].push_back(&p);
    }
    const auto be = [&out](const Process &p, const AppEntry &app) { out.insert(p.pid, {ProcessIcon::App, app.id, app.icon.isEmpty() ? app.id : app.icon, app.name}); };

    // 1. units that belong to an app: the first process that isn't a wrapper is the app, others of the same program its helpers
    for (auto it = units.cbegin(); it != units.cend(); ++it) {
        const AppEntry *app = nullptr;
        for (const QString &name : unitNames(it.key()))
            if ((app = apps.byId(name)) || (app = apps.byProgram(name)))
                break;
        if (!app)
            continue;
        const Process *main = nullptr;
        for (const Process *p : it.value()) {
            const QString program = p->facts->exe.isEmpty() ? QString::fromUtf8(p->facts->comm) : fileName(p->facts->exe);
            if (isWrapper(program))
                continue;
            if (!main || p->facts->startTicks < main->facts->startTicks || (p->facts->startTicks == main->facts->startTicks && p->pid < main->pid))
                main = p;
        }
        if (!main)
            continue;
        be(*main, *app);
        const QString folder = main->facts->exe.section(u'/', 0, -2);
        for (const Process *p : it.value())
            if (p != main && !p->facts->exe.isEmpty() && (p->facts->exe == main->facts->exe || (folder.count(u'/') > 2 && p->facts->exe.startsWith(folder + u'/'))))
                out.insert(p->pid, {ProcessIcon::Helper, app->id, {}, {}});   // a shell in Terminal's window is none of Terminal's helpers
    }
    // 2. everything else by the name of its program
    for (const Process &p : processes) {
        if (out.contains(p.pid) || p.facts->kind == u"Kernel")
            continue;
        // the same program as an app above it, in a scope of its own (Electron's children stay behind when the app moves to its own)
        const AppEntry *above = nullptr;
        int steps = 64;   // a pid given away while /proc was read could make two processes each other's parent
        for (const Process *q = all.value(p.ppid); q && !above && steps-- && !p.facts->exe.isEmpty() && q->facts->exe == p.facts->exe; q = all.value(q->ppid))
            if (const auto i = out.constFind(q->pid); i != out.constEnd() && i->icon != ProcessIcon::System)
                above = apps.byId(i->appId);
        if (above) {
            out.insert(p.pid, {ProcessIcon::Helper, above->id, {}, {}});
            continue;
        }
        const QString program = fileName(p.facts->exe);
        const AppEntry *app = program.isEmpty() ? nullptr : apps.byProgram(program);
        if (app && !app->hidden) {
            const Process *parent = all.value(p.ppid);
            if (parent && parent->facts->exe == p.facts->exe)
                out.insert(p.pid, {ProcessIcon::Helper, app->id, {}, {}});
            else
                be(p, *app);
        } else if (p.facts->slice == u"session.slice" && (p.facts->unit.startsWith(u"plasma-") || p.facts->unit.startsWith(u"shelf-") || p.facts->unit.contains(u"desktop-portal"))) {
            out.insert(p.pid, {ProcessIcon::System, {}, {}, {}});   // the desktop itself: window manager, shell, portals
        }
    }
    return out;
}

} // namespace identity
