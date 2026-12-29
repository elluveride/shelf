#include "controldetails.h"
#include "hardware.h"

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
#include "wifijoin.h"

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
                                                                            : Hardware::sys() + u"/class/bluetooth"_s;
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
    if (m_join)
        m_join->setInlineRetry(m_open == u"wifi");
    Q_EMIT openChanged();
    if (m_open.isEmpty()) {
        m_poll.stop();
        setPasswordSsid({});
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
                m_loading = false;
                // while a password is being typed the list stands still: rows must not move under the field
                if (m_passwordSsid.isEmpty() || m_wifi.isEmpty())
                    m_wifi = ok ? parseWifi(out, known) : QVariantList();
                Q_EMIT listsChanged();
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
    struct Net { QString ssid; int signal; bool secure; bool active; bool enterprise; };
    QList<Net> nets;
    for (const QString &line : nmcli.split(u'\n', Qt::SkipEmptyParts)) {
        const QStringList f = splitTerse(line);
        if (f.size() < 4 || f[1].isEmpty())
            continue;   // hidden networks have no name to show
        Net n{f[1], f[2].toInt(), !f[3].isEmpty() && f[3] != u"--", f[0].trimmed() == u"*", f[3].contains(u"802.1X")};
        auto it = std::find_if(nets.begin(), nets.end(), [&](const Net &o) { return o.ssid == n.ssid; });
        if (it == nets.end())
            nets << n;
        else {   // the same network on several access points / bands: one row, strongest signal
            it->signal = std::max(it->signal, n.signal);
            it->active = it->active || n.active;
            it->secure = it->secure || n.secure;
            it->enterprise = it->enterprise || n.enterprise;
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
                           {u"active"_s, n.active}, {u"known"_s, known.contains(n.ssid)},
                           {u"enterprise"_s, n.enterprise}};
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

void ControlDetails::setPasswordSsid(const QString &ssid)
{
    if (ssid == m_passwordSsid && m_joinError.isEmpty())
        return;
    m_passwordSsid = ssid;
    m_joinError.clear();
    m_joinErrorSsid.clear();
    Q_EMIT joinChanged();
}

void ControlDetails::chooseWifi(const QString &ssid)
{
    for (const QVariant &v : std::as_const(m_wifi)) {
        const QVariantMap n = v.toMap();
        if (n.value(u"ssid"_s).toString() != ssid)
            continue;
        if (n.value(u"active"_s).toBool())
            return;
        if (n.value(u"enterprise"_s).toBool() && !n.value(u"known"_s).toBool()) {
            setPasswordSsid({});   // needs a user name too: Settings > Wi-Fi has the form
            m_joinError = joinErrorText(u"enterprise"_s, {});
            m_joinErrorSsid = ssid;
            Q_EMIT joinChanged();
            return;
        }
        if (n.value(u"secure"_s).toBool() && !n.value(u"known"_s).toBool()) {
            setPasswordSsid(m_passwordSsid == ssid ? QString() : ssid);   // a second click folds it again
            return;
        }
        setPasswordSsid({});
        joinWifi(ssid, {});
        return;
    }
}

void ControlDetails::joinWifi(const QString &ssid, const QString &password)
{
    if (ssid.isEmpty() || !m_joiningSsid.isEmpty())
        return;
    if (!m_join) {
        m_join = new WifiJoin(this);
        m_join->setInlineRetry(m_open == u"wifi");
        connect(m_join, &WifiJoin::finished, this, [this](const QString &s, const QString &code, const QString &msg) {
            if (code == u"activating") {   // "Joining..." until WifiJoin::ended
                if (m_passwordSsid == s)
                    m_passwordSsid.clear();
                m_joinError.clear();
                m_joinErrorSsid.clear();
                refresh();
            } else {
                m_joiningSsid.clear();
                if (code == u"needs-password")   // the list said "open" or "saved", NetworkManager knows better
                    m_passwordSsid = s;
                else if (code == u"enterprise")
                    m_passwordSsid.clear();
                m_joinError = joinErrorText(code, msg);
                m_joinErrorSsid = s;
            }
            Q_EMIT joinChanged();
        });
        connect(m_join, &WifiJoin::ended, this, [this](const QString &s, const QString &code) {
            if (m_joiningSsid == s)
                m_joiningSsid.clear();
            if (code == u"agent") {
                Q_EMIT passwordAlertExpected();
            } else if (code == u"connected") {
                m_joinError.clear();
                m_joinErrorSsid.clear();
            } else if (m_open == u"wifi") {
                if (code == u"wrong-password")
                    m_passwordSsid = s;   // ask again, macOS-style
                m_joinError = joinErrorText(code, {});
                m_joinErrorSsid = s;
            }
            Q_EMIT joinChanged();
            refresh();
        });
    }
    m_joiningSsid = ssid;
    m_joinError.clear();
    m_joinErrorSsid.clear();
    Q_EMIT joinChanged();
    m_join->join(ssid, password);
}

QString ControlDetails::joinErrorText(const QString &code, const QString &message)
{
    if (code == u"activating")
        return {};
    if (code == u"no-device")
        return tr("No Wi-Fi hardware installed.");
    if (code == u"not-found")
        return tr("The network can\u2019t be found.");
    if (code == u"needs-password")
        return tr("Enter the network\u2019s password.");
    if (code == u"wrong-password")
        return tr("The password you entered is incorrect.");
    if (code == u"enterprise")
        return tr("This network needs a user name as well. Join it in Wi-Fi Settings.");
    if (code == u"enterprise-certificate")
        return tr("This network needs a certificate, which Shelf can\u2019t set up yet.");
    if (message.contains(u"ServiceUnknown"_s) || message.contains(u"was not provided by any"_s))
        return tr("NetworkManager isn\u2019t running.");
    return tr("Couldn\u2019t join the network.");
}
