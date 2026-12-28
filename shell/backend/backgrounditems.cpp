#include "backgrounditems.h"

#include <QDateTime>
#include <QDir>
#include <QFileInfo>
#include <QFileSystemWatcher>
#include <QJsonDocument>
#include <QJsonObject>
#include <QSaveFile>
#include <QSet>
#include <QStandardPaths>

#include <algorithm>

using namespace Qt::StringLiterals;

namespace
{
constexpr qint64 RememberSecs = 30 * 24 * 3600;
constexpr qsizetype LongestName = 40;

QHash<QByteArray, QByteArray> keysOf(const QString &file, const QByteArray &group)
{
    QHash<QByteArray, QByteArray> out;
    QFile f(file);
    if (!f.open(QIODevice::ReadOnly))
        return out;
    bool in = false;
    for (const QByteArray &raw : f.read(256 * 1024).split('\n')) {
        const QByteArray l = raw.trimmed();
        if (l.startsWith('['))
            in = l == '[' + group + ']';
        else if (const qsizetype eq = l.indexOf('='); in && eq > 0 && !out.contains(l.left(eq).trimmed()))
            out.insert(l.left(eq).trimmed(), l.mid(eq + 1).trimmed());
    }
    return out;
}

bool isShelf(const QString &id) { return id.startsWith(u"shelf-"_s) || id.startsWith(u"org.shelf."_s); }

// Plasma's and GNOME's own session parts say in which phase of the start they belong; programs of the user's don't
bool isDesktopPart(const QString &id, const QHash<QByteArray, QByteArray> &k)
{
    return id.startsWith(u"org.kde.plasma"_s) || k.contains("X-KDE-autostart-phase") || k.contains("X-GNOME-Autostart-Phase");
}

bool shownHere(const QHash<QByteArray, QByteArray> &k)
{
    // apps see Shelf as KDE (startshelf)
    const QByteArray only = k.value("OnlyShowIn");
    return (only.isEmpty() || only.split(';').contains("KDE")) && !k.value("NotShowIn").split(';').contains("KDE");
}

QString unitName(const QString &unit, const QString &file, const QStringList &dirs)
{
    QString text = file;
    for (qsizetype i = 0; !QFileInfo::exists(text) && i < dirs.size(); ++i)
        text = dirs.at(i) + u'/' + unit;
    const QString d = QString::fromUtf8(keysOf(text, "Unit").value("Description"));
    return d.isEmpty() || d.size() > LongestName || d.contains(u'%') ? unit.section(u'.', 0, -2) : d;
}
}

BackgroundItems::Dirs BackgroundItems::Dirs::standard()
{
    Dirs d;
    const QString config = QStandardPaths::writableLocation(QStandardPaths::GenericConfigLocation);
    for (const QString &c : QStandardPaths::standardLocations(QStandardPaths::GenericConfigLocation))
        d.autostart << c + u"/autostart"_s;
    // not /etc/systemd/user: what packages enable for everybody are parts of the system (sound, keys)
    d.units = {config + u"/systemd/user"_s};
    d.unitFiles = {config + u"/systemd/user"_s, u"/etc/systemd/user"_s};
    for (const QString &c : QStandardPaths::standardLocations(QStandardPaths::GenericDataLocation))
        d.unitFiles << c + u"/systemd/user"_s;
    d.unitFiles << u"/usr/lib/systemd/user"_s;
    return d;
}

QList<BackgroundItem> BackgroundItems::scan(const Dirs &dirs)
{
    QList<BackgroundItem> out;
    QSet<QString> seen;
    for (qsizetype i = 0; i < dirs.autostart.size(); ++i)
        for (const QFileInfo &fi : QDir(dirs.autostart.at(i)).entryInfoList({u"*.desktop"_s}, QDir::Files, QDir::Name)) {
            const QString id = fi.completeBaseName();
            if (seen.contains(id))
                continue;   // the user's own copy counts
            seen.insert(id);
            const auto k = keysOf(fi.filePath(), "Desktop Entry");
            if (k.isEmpty() || !shownHere(k))
                continue;
            BackgroundItem b;
            b.key = u"app:"_s + id;
            b.id = id;
            b.name = QString::fromUtf8(k.value("Name", id.toUtf8()));
            b.file = fi.filePath();
            b.system = i > 0;
            b.enabled = k.value("Hidden") != "true" && k.value("X-GNOME-Autostart-enabled") != "false";
            b.own = isShelf(id) || isDesktopPart(id, k) || k.value("X-Shelf-OpenAtLogin") == "true";
            out << b;
        }
    seen.clear();
    for (qsizetype i = 0; i < dirs.units.size(); ++i)
        for (const QFileInfo &wants : QDir(dirs.units.at(i)).entryInfoList({u"*.wants"_s, u"*.requires"_s}, QDir::Dirs, QDir::Name))
            for (const QFileInfo &fi : QDir(wants.filePath()).entryInfoList(QDir::Files | QDir::System, QDir::Name)) {
                const QString unit = fi.fileName();
                static const QStringList kinds{u"service"_s, u"timer"_s, u"socket"_s, u"path"_s};
                if (seen.contains(unit) || !kinds.contains(fi.suffix()))
                    continue;
                seen.insert(unit);
                BackgroundItem b;
                b.key = u"unit:"_s + unit;
                b.id = unit;
                b.file = fi.symLinkTarget().isEmpty() ? fi.filePath() : fi.symLinkTarget();
                b.name = unitName(unit, b.file, dirs.unitFiles);
                b.unit = true;
                b.system = i > 0;
                b.own = isShelf(unit) || unit.startsWith(u"plasma-"_s);
                out << b;
            }
    return out;
}

BackgroundWatch::BackgroundWatch(BackgroundItems::Dirs dirs, const QString &stateFile, QObject *parent)
    : QObject(parent), m_dirs(std::move(dirs)), m_file(stateFile)
{
    m_settle.setSingleShot(true);
    m_settle.setInterval(2000);   // an installer writes several, and a file is there before its text
    connect(&m_settle, &QTimer::timeout, this, &BackgroundWatch::look);
}

void BackgroundWatch::start()
{
    if (m_watcher)
        return;
    // Both are standard folders. Without them ~/.config itself would have to be watched, where something is written all the time.
    for (const QStringList &l : {m_dirs.autostart, m_dirs.units})
        if (!l.isEmpty())
            QDir().mkpath(l.first());
    m_watcher = new QFileSystemWatcher(this);
    connect(m_watcher, &QFileSystemWatcher::directoryChanged, this, [this] { m_settle.start(); });
    look();
}

void BackgroundWatch::watch()
{
    QStringList want = m_dirs.autostart + m_dirs.units;
    for (const QString &d : std::as_const(m_dirs.units))
        for (const QFileInfo &fi : QDir(d).entryInfoList({u"*.wants"_s, u"*.requires"_s}, QDir::Dirs))
            want << fi.filePath();
    const QStringList have = m_watcher->directories();
    want.removeIf([&have](const QString &d) { return have.contains(d) || !QFileInfo(d).isDir(); });
    if (!want.isEmpty())
        m_watcher->addPaths(want);
}

void BackgroundWatch::look()
{
    watch();   // before reading: what comes while we read is an event
    QFile f(m_file);
    QJsonObject known;
    bool first = true;
    if (f.open(QIODevice::ReadOnly)) {
        const QJsonDocument d = QJsonDocument::fromJson(f.readAll());
        first = !d.isObject();   // unreadable: better quiet than a banner for everything
        known = d.object();
        f.close();
    }
    const qint64 now = QDateTime::currentSecsSinceEpoch();
    QStringList names;
    bool dirty = first;
    QSet<QString> here;
    for (const BackgroundItem &b : BackgroundItems::scan(m_dirs)) {
        here.insert(b.key);
        const qint64 last = qint64(known.value(b.key).toDouble());
        if (last > 0) {
            if (now - last > 24 * 3600 || last > now) {
                known.insert(b.key, double(now));
                dirty = true;
            }
            continue;
        }
        known.insert(b.key, double(now));
        dirty = true;
        if (!first && !b.own && b.enabled && !names.contains(b.name))
            names << b.name;
    }
    for (const QString &key : known.keys())
        if (!here.contains(key) && now - qint64(known.value(key).toDouble()) > RememberSecs) {
            known.remove(key);
            dirty = true;
        }
    if (dirty) {
        QDir().mkpath(QFileInfo(m_file).path());
        QSaveFile out(m_file);
        if (!out.open(QIODevice::WriteOnly) || out.write(QJsonDocument(known).toJson(QJsonDocument::Compact)) < 0 || !out.commit())
            qWarning("background items: %s can't be written", qPrintable(m_file));
    }
    if (!names.isEmpty())
        Q_EMIT added(names);
}
