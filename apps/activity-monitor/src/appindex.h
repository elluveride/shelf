// Which app a process belongs to, what it is called there, which icon it gets and what kind of program it is.
// As on macOS an app's own process has the app's icon and name, its helpers and the desktop's own parts a generic one, and plain
// daemons none. What is known comes from the process's cgroup (the scope an app was started in, a Flatpak's sandbox), then from the
// program's name and the installed .desktop files. Reading is the sampler's; the decisions here are pure and tested.
#pragma once

#include <QByteArray>
#include <QHash>
#include <QString>
#include <QStringList>

#include <vector>

struct AppEntry {
    QString id, name, icon, program;   // desktop id without ".desktop"; program = file name of what Exec starts
    bool hidden = false;               // NoDisplay: a part of something, not an app to open
};

class AppIndex
{
public:
    // Folders with .desktop files, the most important one first. Empty = the session's ($XDG_DATA_HOME, $XDG_DATA_DIRS).
    explicit AppIndex(const QStringList &folders = {});
    bool refresh();   // reads them again if one of them changed
    const AppEntry *byId(const QString &id) const;
    const AppEntry *byProgram(const QString &program) const;

    static AppEntry parse(const QString &id, const QByteArray &file);   // no id = not an application

private:
    void read();
    QStringList m_folders;
    QHash<QString, qint64> m_changed;
    std::vector<AppEntry> m_entries;
    QHash<QString, int> m_ids, m_programs;
};

enum class ProcessIcon { None, App, Helper, System };

// What doesn't change while a process lives (until it starts another program)
struct ProcessFacts {
    QByteArray comm;
    quint64 startTicks = 0;
    int looks = 0;            // a new process may still be moved into its scope: looked at again the second time
    QString exe;              // "" = not ours to read
    QString unit;             // last part of the cgroup: "app-flatpak-org.gimp.GIMP-123.scope", "cups.service"
    QString slice;            // "app.slice", "session.slice", "system.slice" ...
    QString kind;             // "x86_64", "32-bit", "Flatpak", "Wine", "Kernel", "" = not known
};

struct ProcessIdentity {
    ProcessIcon icon = ProcessIcon::None;
    QString appId, iconName, name;   // of the app; "" for everything else
};

namespace identity {
// "0::/user.slice/.../app.slice/app-org.kde.kate-812.scope" -> unit and slice
void fromCgroup(const QByteArray &text, ProcessFacts &facts);
// Names the app of a unit may go by, the surest one first; empty = not an app's unit
QStringList unitNames(const QString &unit);
QString kindOf(const ProcessFacts &f, const QByteArray &elfHead, bool kernel);

struct Process {
    qint64 pid, ppid;
    const ProcessFacts *facts;
};
// Decides for all processes together: which one of an app's is the app itself depends on the others.
QHash<qint64, ProcessIdentity> decide(const std::vector<Process> &processes, const AppIndex &apps);
} // namespace identity
