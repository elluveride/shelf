#pragma once
#include "filesaver.h"

#include <QSettings>
#include <QThread>
#include <QVariantMap>

#include <memory>
#include <optional>

// An .ini file as QSettings has it, held in memory: reading a value never touches the disk, and sync() hands what changed to
// FileSaver, whose thread merges it into the file (System Settings writes the same one). All QSettings of one process on one file
// share one lock, held while the disk writes; so the thread opens the file by another path (/proc/self/root is /), which Qt
// takes for another file. The lock against other processes (<file>.lock) is the same one either way.
// What can't be written (a full disk) stays a change of ours, and every later try writes all of them; but a key that another
// process has changed since the try that failed is theirs: they chose later.
class IniFile
{
public:
    explicit IniFile(const QString &file) : m_file(file), m_unwritten(std::make_shared<Unwritten>()) { read(); }
    ~IniFile()
    {
        if (!m_changed.isEmpty())
            sync();
    }
    Q_DISABLE_COPY_MOVE(IniFile)

    QString fileName() const { return m_file; }
    QVariant value(const QString &key, const QVariant &otherwise = {}) const { return m_values.value(key, otherwise); }
    bool contains(const QString &key) const { return m_values.contains(key); }
    QStringList allKeys() const { return m_values.keys(); }
    QStringList childGroups(const QString &group) const
    {
        QStringList out;
        const QString start = group + u'/';
        for (auto it = m_values.lowerBound(start); it != m_values.cend() && it.key().startsWith(start); ++it)
            if (const qsizetype end = it.key().indexOf(u'/', start.size()); end > 0)
                if (const QString name = it.key().mid(start.size(), end - start.size()); !out.contains(name))
                    out << name;
        return out;
    }
    void setValue(const QString &key, const QVariant &value)
    {
        m_values.insert(key, value);
        m_changed << Change{key, value};
    }
    void remove(const QString &key)   // a key or a whole group
    {
        take(m_values, key);
        m_changed << Change{key, std::nullopt};
    }
    // writes what changed; with nothing to write, reads what another process wrote
    void sync()
    {
        if (m_changed.isEmpty()) {
            read();
            return;
        }
        {
            const QMutexLocker lock(&m_unwritten->mutex);
            for (const Change &c : std::as_const(m_changed))
                m_unwritten->failed.remove(c.first);   // chosen anew: ours is the later one again
            m_unwritten->changes << std::exchange(m_changed, {});
        }
        const bool later = FileSaver::running();
        FileSaver::run([file = later ? otherPath(m_file) : m_file, own = m_file, unwritten = m_unwritten] {
            QList<Change> all;
            QVariantMap failed;
            {
                const QMutexLocker lock(&unwritten->mutex);
                all = unwritten->changes;
                failed = unwritten->failed;
            }
            if (all.isEmpty())
                return true;   // a job before this one took them along
            QVariantMap before;   // what the file really holds: a QSettings that failed keeps what it couldn't write
            if (file != own) {
                const QSettings disk(own, QSettings::IniFormat);
                for (const Change &c : std::as_const(all))
                    before.insert(c.first, disk.value(c.first));
            }
            dropEmptyLock(own);
            QSettings s(file, QSettings::IniFormat);
            for (const Change &c : std::as_const(all))
                c.second ? s.setValue(c.first, *c.second) : s.remove(c.first);
            for (auto it = failed.cbegin(); it != failed.cend(); ++it)
                if (const QVariant theirs = before.value(it.key()); !same(theirs, *it))
                    theirs.isValid() ? s.setValue(it.key(), theirs) : s.remove(it.key());
            s.sync();
            if (s.status() == QSettings::AccessError) {
                qWarning("can't save %s", qPrintable(file));
                const QMutexLocker lock(&unwritten->mutex);
                for (auto it = before.cbegin(); it != before.cend(); ++it)
                    if (!unwritten->failed.contains(it.key()))
                        unwritten->failed.insert(it.key(), *it);
                return false;
            }
            const QMutexLocker lock(&unwritten->mutex);
            unwritten->changes.remove(0, all.size());
            unwritten->failed.clear();
            return true;
        });
        if (!later)
            read();
    }

private:
    using Change = std::pair<QString, std::optional<QVariant>>;
    struct Unwritten {
        QMutex mutex;
        QList<Change> changes;
        QVariantMap failed;   // the keys of a try that failed -> what the file held then
    };
    // A process killed between making <file>.lock and writing its number into it leaves an empty one, and Qt then waits 30 s. The two
    // are microseconds apart in one that lives.
    static void dropEmptyLock(const QString &file)
    {
        const QString lock = file + QStringLiteral(".lock");
        for (int i = 0; i < 20; ++i, QThread::msleep(50))
            if (const QFileInfo info(lock); !info.exists() || info.size() > 0)
                return;
        QFile::remove(lock);
    }
    static QString otherPath(const QString &file)
    {
        const QFileInfo info(file);
        const QString root = QStringLiteral("/proc/self/root");
        QDir().mkpath(info.absolutePath());
        return QFileInfo(root + info.absolutePath()).isWritable() ? root + info.absoluteFilePath() : file;
    }
    static void take(QVariantMap &values, const QString &key)
    {
        values.remove(key);
        const QString start = key + u'/';
        for (auto it = values.lowerBound(start); it != values.end() && it.key().startsWith(start);)
            it = values.erase(it);
    }
    static bool same(const QVariant &a, const QVariant &b)   // the file knows strings and lists only
    {
        const auto plain = [](const QVariant &v) { return v.canConvert<QString>() || v.canConvert<QStringList>(); };
        return a == b || (plain(a) && plain(b) && a.toString() == b.toString() && a.toStringList() == b.toStringList());
    }
    void read()
    {
        QList<Change> mine;
        QVariantMap failed;
        {
            const QMutexLocker lock(&m_unwritten->mutex);   // before reading: what is written meanwhile is in both, which does no harm
            mine = m_unwritten->changes;
            failed = m_unwritten->failed;
        }
        QSettings s(m_file, QSettings::IniFormat);
        QVariantMap now;
        for (const QString &k : s.allKeys())
            now.insert(k, s.value(k));
        const QVariantMap disk = now;
        for (const Change &c : std::as_const(mine)) {
            if (const auto f = failed.constFind(c.first); f != failed.cend() && !same(disk.value(c.first), *f))
                continue;   // theirs
            if (c.second)
                now.insert(c.first, *c.second);
            else
                take(now, c.first);
        }
        for (auto it = now.begin(); it != now.end(); ++it)
            if (const auto old = m_values.constFind(it.key()); old != m_values.cend() && same(*old, *it))
                *it = *old;
        m_values = now;
    }

    QString m_file;
    QVariantMap m_values;
    QList<Change> m_changed;
    std::shared_ptr<Unwritten> m_unwritten;
};
