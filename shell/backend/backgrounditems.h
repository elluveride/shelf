#pragma once
#include <QHash>
#include <QList>
#include <QObject>
#include <QString>
#include <QStringList>
#include <QTimer>

class QFileSystemWatcher;

// What starts by itself at login: XDG autostart entries and enabled systemd user units. Shared by the shell's "Background Items
// Added" banner and Settings > General > Login Items & Extensions.
struct BackgroundItem {
    QString key;          // "app:<id>" or "unit:<name>"
    QString id;           // desktop id, or the unit's name
    QString name;         // for people
    QString file;
    bool unit = false;
    bool system = false;  // put there by a package (/etc), not in the user's own folder
    bool enabled = true;
    bool own = false;     // Shelf's own, a part of the desktop, or chosen by the user in Shelf: listed or not, never news
};

namespace BackgroundItems
{
struct Dirs {
    QStringList autostart;   // the user's first
    QStringList units;       // folders with *.wants, the user's first
    QStringList unitFiles;   // where a unit's text may be, besides the link's target
    static Dirs standard();
};
QList<BackgroundItem> scan(const Dirs &dirs);
}

// Says when something new starts by itself. inotify only; nothing runs in between. What is there at the very first start is taken
// as known. An item that comes back within a month isn't news either: some programs take theirs away on quitting and put it back.
class BackgroundWatch : public QObject
{
    Q_OBJECT
public:
    BackgroundWatch(BackgroundItems::Dirs dirs, const QString &stateFile, QObject *parent = nullptr);
    void setSettle(int ms) { m_settle.setInterval(ms); }   // tests
    void start();

Q_SIGNALS:
    void added(const QStringList &names);   // one signal for several

private:
    void look();
    void watch();

    BackgroundItems::Dirs m_dirs;
    QString m_file;
    QFileSystemWatcher *m_watcher = nullptr;
    QTimer m_settle;
};
