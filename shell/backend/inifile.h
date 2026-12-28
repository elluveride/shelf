#pragma once
#include "filesaver.h"

#include <QSettings>
#include <QVariantMap>

#include <memory>
#include <optional>

// An .ini file as QSettings has it, held in memory: reading a value never touches the disk, and sync() hands what changed to
// FileSaver, whose thread merges it into the file (System Settings writes the same one). Two QSettings of one process on one file
// share a lock that is held while the disk writes; so the thread opens it by another spelling of its path.
class IniFile
{
public:
    explicit IniFile(const QString &file) : m_file(file), m_unwritten(std::make_shared<Unwritten>()) { read(); }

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
        const QList<Change> mine = std::exchange(m_changed, {});
        {
            const QMutexLocker lock(&m_unwritten->mutex);
            m_unwritten->changes << mine;
        }
        const bool later = FileSaver::running();
        FileSaver::run([file = m_file, mine, later, unwritten = m_unwritten] {
            const QFileInfo info(file);
            QSettings s(later ? info.absolutePath() + u"/./" + info.fileName() : file, QSettings::IniFormat);
            for (const Change &c : mine)
                c.second ? s.setValue(c.first, *c.second) : s.remove(c.first);
            s.sync();
            const QMutexLocker lock(&unwritten->mutex);
            unwritten->changes.remove(0, mine.size());
        });
        if (!later)
            read();
    }

private:
    using Change = std::pair<QString, std::optional<QVariant>>;
    struct Unwritten {
        QMutex mutex;
        QList<Change> changes;
    };
    static void take(QVariantMap &values, const QString &key)
    {
        values.remove(key);
        const QString start = key + u'/';
        for (auto it = values.lowerBound(start); it != values.end() && it.key().startsWith(start);)
            it = values.erase(it);
    }
    static bool same(const QVariant &a, const QVariant &b)   // the file knows strings and lists only
    {
        return a == b || (a.toString() == b.toString() && a.toStringList() == b.toStringList());
    }
    void read()
    {
        QList<Change> mine;
        {
            const QMutexLocker lock(&m_unwritten->mutex);   // before reading: what is written meanwhile is in both, which does no harm
            mine = m_unwritten->changes;
        }
        QSettings s(m_file, QSettings::IniFormat);
        QVariantMap now;
        for (const QString &k : s.allKeys())
            now.insert(k, s.value(k));
        for (const Change &c : std::as_const(mine)) {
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
