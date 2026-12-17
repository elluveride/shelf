#include "controldetails.h"

#include <QDBusConnection>
#include <QDBusConnectionInterface>
#include <QDir>
#include <QJsonArray>
#include <QJsonDocument>
#include <QJsonObject>
#include <QProcess>
#include <QStandardPaths>

#include <algorithm>

#include "shelf_tokens.h"

using namespace Qt::StringLiterals;

ControlDetails::ControlDetails(QObject *parent)
    : QObject(parent)
{
    m_poll.setInterval(int(shelf::tokens::ccDetail_pollMs));
    connect(&m_poll, &QTimer::timeout, this, &ControlDetails::refresh);
}

bool ControlDetails::bluetoothPresent()
{
    const QString sysfs = qEnvironmentVariableIsSet("SHELF_BLUETOOTH_SYSFS") ? qEnvironmentVariable("SHELF_BLUETOOTH_SYSFS")
                                                                            : u"/sys/class/bluetooth"_s;
    if (QDir(sysfs).entryList({u"hci*"_s}, QDir::AllEntries | QDir::System | QDir::NoDotAndDotDot).isEmpty())
        return false;
    auto bus = QDBusConnection::systemBus();
    return bus.isConnected() && bus.interface() && bus.interface()->isServiceRegistered(u"org.bluez"_s).value();
}

void ControlDetails::setOpen(const QString &which)
{
    if (which == m_open)
        return;
    m_open = which;
    Q_EMIT openChanged();
    if (m_open.isEmpty()) {
        m_poll.stop();
        return;
    }
    m_loading = true;
    Q_EMIT listsChanged();
    refresh();
    m_poll.start();
}

void ControlDetails::run(const QString &program, const QStringList &args, std::function<void(bool, const QString &)> done)
{
    if (QStandardPaths::findExecutable(program).isEmpty()) {
        done(false, {});
        return;
    }
    const QString key = program + u' ' + args.join(u' ');
    if (m_running.contains(key))
        return;   // never pile up a second poll behind a hung one
    m_running.insert(key);
    auto *p = new QProcess(this);
    p->setStandardInputFile(QProcess::nullDevice());   // bluetoothctl waits forever on an open stdin
    auto *watchdog = new QTimer(p);
    watchdog->setSingleShot(true);
    connect(watchdog, &QTimer::timeout, p, [p] { p->kill(); });
    watchdog->start(5000);
    connect(p, &QProcess::finished, this, [this, p, key, done](int code, QProcess::ExitStatus st) {
        m_running.remove(key);
        done(st == QProcess::NormalExit && code == 0, QString::fromUtf8(p->readAllStandardOutput()));
        p->deleteLater();
    });
    connect(p, &QProcess::errorOccurred, this, [this, p, key, done](QProcess::ProcessError e) {
        if (e != QProcess::FailedToStart)
            return;
        m_running.remove(key);
        done(false, {});
        p->deleteLater();
    });
    p->start(program, args);
}

void ControlDetails::refresh()
{
    if (m_open == u"wifi") {
        // --rescan no: the list NetworkManager already has (a rescan needs polkit on some setups and takes seconds)
        run(u"nmcli"_s, {u"-t"_s, u"-f"_s, u"NAME,TYPE"_s, u"connection"_s, u"show"_s}, [this](bool, const QString &saved) {
            const QStringList known = parseKnownWifi(saved);
            run(u"nmcli"_s, {u"-t"_s, u"-f"_s, u"IN-USE,SSID,SIGNAL,SECURITY"_s, u"device"_s, u"wifi"_s, u"list"_s,
                             u"--rescan"_s, u"no"_s}, [this, known](bool ok, const QString &out) {
                m_wifi = ok ? parseWifi(out, known) : QVariantList();
                m_loading = false;
                Q_EMIT listsChanged();
            });
        });
    } else if (m_open == u"bluetooth") {
        if (!bluetoothPresent()) {   // no adapter, or bluetooth.service stopped: say so at once
            m_btAvailable = false;
            m_bt.clear();
            m_loading = false;
            Q_EMIT listsChanged();
            return;
        }
        run(u"bluetoothctl"_s, {u"show"_s}, [this](bool ok, const QString &show) {
            m_btAvailable = ok && show.contains(u"Controller"_s) && !show.contains(u"No default controller"_s);
            if (!m_btAvailable) {
                m_bt.clear();
                m_loading = false;
                Q_EMIT listsChanged();
                return;
            }
            run(u"bluetoothctl"_s, {u"devices"_s, u"Connected"_s}, [this](bool, const QString &connected) {
                run(u"bluetoothctl"_s, {u"devices"_s}, [this, connected](bool ok2, const QString &all) {
                    m_bt = ok2 ? parseBluetooth(all, connected) : QVariantList();
                    m_loading = false;
                    Q_EMIT listsChanged();
                });
            });
        });
    } else if (m_open == u"sound") {
        run(u"pactl"_s, {u"get-default-sink"_s}, [this](bool, const QString &def) {
            run(u"pactl"_s, {u"-f"_s, u"json"_s, u"list"_s, u"sinks"_s}, [this, def](bool ok, const QString &out) {
                m_outputs = ok ? parseSinks(out.toUtf8(), def.trimmed()) : QVariantList();
                m_loading = false;
                Q_EMIT listsChanged();
            });
        });
    }
}

void ControlDetails::setDefaultOutput(const QString &sinkName)
{
    if (sinkName.isEmpty() || sinkName.startsWith(u'-') || sinkName.contains(u' '))
        return;
    run(u"pactl"_s, {u"set-default-sink"_s, sinkName}, [this](bool, const QString &) { refresh(); });
}

QStringList ControlDetails::parseKnownWifi(const QString &nmcli)
{
    QStringList out;
    for (const QString &line : nmcli.split(u'\n', Qt::SkipEmptyParts)) {
        const qsizetype colon = line.lastIndexOf(u':');
        if (colon > 0 && line.mid(colon + 1) == u"802-11-wireless")
            out << QString(line.left(colon)).replace(u"\\:"_s, u":"_s);
    }
    return out;
}

static QStringList splitTerse(const QString &line)
{
    QStringList f;
    QString cur;
    for (qsizetype i = 0; i < line.size(); ++i) {
        if (line[i] == u'\\' && i + 1 < line.size()) {
            cur += line[++i];
        } else if (line[i] == u':') {
            f << cur;
            cur.clear();
        } else
            cur += line[i];
    }
    f << cur;
    return f;
}

QVariantList ControlDetails::parseWifi(const QString &nmcli, const QStringList &known)
{
    struct Net { QString ssid; int signal; bool secure; bool active; };
    QList<Net> nets;
    for (const QString &line : nmcli.split(u'\n', Qt::SkipEmptyParts)) {
        const QStringList f = splitTerse(line);
        if (f.size() < 4 || f[1].isEmpty())
            continue;   // hidden networks have no name to show
        Net n{f[1], f[2].toInt(), !f[3].isEmpty() && f[3] != u"--", f[0].trimmed() == u"*"};
        auto it = std::find_if(nets.begin(), nets.end(), [&](const Net &o) { return o.ssid == n.ssid; });
        if (it == nets.end())
            nets << n;
        else {   // the same network on several access points / bands: one row, strongest signal
            it->signal = std::max(it->signal, n.signal);
            it->active = it->active || n.active;
            it->secure = it->secure || n.secure;
        }
    }
    std::stable_sort(nets.begin(), nets.end(), [&](const Net &a, const Net &b) {
        if (a.active != b.active)
            return a.active;
        const bool ka = known.contains(a.ssid), kb = known.contains(b.ssid);
        if (ka != kb)
            return ka;
        return a.signal > b.signal;
    });
    QVariantList out;
    for (const Net &n : std::as_const(nets))
        out << QVariantMap{{u"ssid"_s, n.ssid}, {u"signal"_s, n.signal}, {u"secure"_s, n.secure},
                           {u"active"_s, n.active}, {u"known"_s, known.contains(n.ssid)}};
    return out;
}

QVariantList ControlDetails::parseBluetooth(const QString &devices, const QString &connected)
{
    QSet<QString> conn;
    for (const QString &line : connected.split(u'\n', Qt::SkipEmptyParts))
        if (line.startsWith(u"Device "_s))
            conn.insert(line.section(u' ', 1, 1));
    QVariantList out;
    for (const QString &line : devices.split(u'\n', Qt::SkipEmptyParts)) {
        if (!line.startsWith(u"Device "_s))
            continue;
        const QString addr = line.section(u' ', 1, 1);
        QString name = line.section(u' ', 2).trimmed();
        if (addr.isEmpty())
            continue;
        if (name.isEmpty() || name == QString(addr).replace(u':', u'-'))
            continue;   // unnamed beacons: bluetoothctl prints the address as the name
        out << QVariantMap{{u"name"_s, name}, {u"address"_s, addr}, {u"connected"_s, conn.contains(addr)}};
    }
    std::stable_sort(out.begin(), out.end(), [](const QVariant &a, const QVariant &b) {
        return a.toMap().value(u"connected"_s).toBool() > b.toMap().value(u"connected"_s).toBool();
    });
    return out;
}

QVariantList ControlDetails::parseSinks(const QByteArray &json, const QString &defaultSink)
{
    QVariantList out;
    for (const QJsonValue &v : QJsonDocument::fromJson(json).array()) {
        const QJsonObject d = v.toObject();
        const QString name = d.value(u"name"_s).toString();
        if (name.isEmpty() || name.endsWith(u".monitor"_s))
            continue;
        const QJsonObject props = d.value(u"properties"_s).toObject();
        QString desc = props.value(u"device.description"_s).toString();
        if (desc.isEmpty())
            desc = d.value(u"description"_s).toString();
        const QString port = d.value(u"active_port"_s).toString();
        const QString kind = port.contains(u"hdmi"_s) || name.contains(u"hdmi"_s) ? u"display"_s
                           : port.contains(u"headphone"_s) || props.value(u"device.form_factor"_s).toString() == u"headphone"
                               ? u"headphones"_s
                               : u"speaker"_s;
        out << QVariantMap{{u"name"_s, name}, {u"description"_s, desc.isEmpty() ? name : desc},
                           {u"isDefault"_s, name == defaultSink}, {u"kind"_s, kind}};
    }
    return out;
}
