#include "networksetup.h"

#include <QFileInfo>
#include <QProcess>

#include <algorithm>

NetworkSetup::NetworkSetup(QObject *parent)
    : QObject(parent)
{
    const QByteArray env = qgetenv("SHELF_NMCLI");
    const QString candidate = env.isEmpty() ? QStringLiteral("/usr/bin/nmcli") : QString::fromLocal8Bit(env);
    if (QFileInfo(candidate).isExecutable())
        m_program = candidate;
}

QStringList NetworkSetup::splitTerse(const QString &line)
{
    QStringList out;
    QString cur;
    for (qsizetype i = 0; i < line.size(); ++i) {
        const QChar c = line.at(i);
        if (c == u'\\' && i + 1 < line.size()) {
            cur += line.at(++i);
        } else if (c == u':') {
            out << cur;
            cur.clear();
        } else {
            cur += c;
        }
    }
    out << cur;
    return out;
}

QVariantMap NetworkSetup::parseDevices(const QString &out)
{
    bool wired = false, wifi = false;
    for (const QString &line : out.split(u'\n', Qt::SkipEmptyParts)) {
        const QStringList f = splitTerse(line);
        if (f.size() < 3)
            continue;
        if (f[1] == u"ethernet" && f[2].startsWith(u"connected"))
            wired = true;
        if (f[1] == u"wifi" && f[2] != u"unmanaged" && f[2] != u"unavailable")
            wifi = true;
    }
    return {{QStringLiteral("wired"), wired}, {QStringLiteral("wifi"), wifi}};
}

QVariantList NetworkSetup::parseWifiList(const QString &out)
{
    struct Net {
        QString ssid;
        int signal = 0;
        bool secure = false, enterprise = false, active = false;
    };
    QList<Net> nets;
    for (const QString &line : out.split(u'\n', Qt::SkipEmptyParts)) {
        const QStringList f = splitTerse(line);
        if (f.size() < 4 || f[1].isEmpty())
            continue;   // hidden networks have no SSID
        const QString sec = f[3].trimmed();
        Net n{f[1], f[2].toInt(), !sec.isEmpty() && sec != u"--", sec.contains(u"802.1X"), f[0].trimmed() == u"*"};
        auto it = std::find_if(nets.begin(), nets.end(), [&](const Net &o) { return o.ssid == n.ssid; });
        if (it == nets.end()) {
            nets.append(n);
        } else {
            it->signal = std::max(it->signal, n.signal);
            it->active = it->active || n.active;
            it->secure = it->secure || n.secure;
            it->enterprise = it->enterprise || n.enterprise;
        }
    }
    std::stable_sort(nets.begin(), nets.end(), [](const Net &a, const Net &b) {
        return a.active != b.active ? a.active : a.signal > b.signal;
    });
    QVariantList list;
    for (const Net &n : std::as_const(nets))
        list.append(QVariantMap{{QStringLiteral("ssid"), n.ssid}, {QStringLiteral("signal"), n.signal},
                                {QStringLiteral("secure"), n.secure}, {QStringLiteral("enterprise"), n.enterprise},
                                {QStringLiteral("active"), n.active}});
    return list;
}

void NetworkSetup::run(const QStringList &args, std::function<void(int, const QString &, const QString &)> done)
{
    auto *p = new QProcess(this);
    p->setStandardInputFile(QProcess::nullDevice());   // never wait on stdin
    QProcessEnvironment env = QProcessEnvironment::systemEnvironment();
    env.remove(QStringLiteral("LC_ALL"));
    env.insert(QStringLiteral("LC_MESSAGES"), QStringLiteral("C"));   // states are parsed, so keep them untranslated
    p->setProcessEnvironment(env);
    connect(p, &QProcess::finished, this, [p, done](int code, QProcess::ExitStatus st) {
        done(st == QProcess::NormalExit ? code : -1, QString::fromUtf8(p->readAllStandardOutput()),
             QString::fromLocal8Bit(p->readAllStandardError()));
        p->deleteLater();
    });
    connect(p, &QProcess::errorOccurred, this, [p, done](QProcess::ProcessError e) {
        if (e != QProcess::FailedToStart)
            return;
        done(-1, QString(), p->errorString());
        p->deleteLater();
    });
    p->start(m_program, args);
}

void NetworkSetup::refresh()
{
    if (!available())
        return;
    m_pending += 2;
    Q_EMIT changed();
    run({QStringLiteral("-t"), QStringLiteral("-f"), QStringLiteral("DEVICE,TYPE,STATE"), QStringLiteral("dev")},
        [this](int code, const QString &out, const QString &) {
            const QVariantMap d = code == 0 ? parseDevices(out) : QVariantMap();
            m_wired = d.value(QStringLiteral("wired")).toBool();
            m_hasWifi = d.value(QStringLiteral("wifi")).toBool();
            --m_pending;
            Q_EMIT changed();
        });
    run({QStringLiteral("-t"), QStringLiteral("-f"), QStringLiteral("IN-USE,SSID,SIGNAL,SECURITY"), QStringLiteral("dev"),
         QStringLiteral("wifi"), QStringLiteral("list"), QStringLiteral("--rescan"), QStringLiteral("auto")},
        [this](int code, const QString &out, const QString &) {
            const QVariantList nets = code == 0 ? parseWifiList(out) : QVariantList();
            --m_pending;
            if (nets != m_networks) {
                m_networks = nets;
                Q_EMIT networksChanged();
            }
            Q_EMIT changed();
        });
}

void NetworkSetup::connectTo(const QString &ssid, const QString &password)
{
    if (!available() || busy() || ssid.isEmpty())
        return;
    m_joining = ssid;
    m_error.clear();
    Q_EMIT changed();
    // nmcli's documented form. The password is on nmcli's command line for the few seconds it runs.
    QStringList args{QStringLiteral("-w"), QStringLiteral("45"), QStringLiteral("dev"), QStringLiteral("wifi"),
                     QStringLiteral("connect"), ssid};
    if (!password.isEmpty())
        args << QStringLiteral("password") << password;
    run(args, [this](int code, const QString &, const QString &err) {
        const bool ok = code == 0;
        QString msg = err.trimmed();
        if (msg.startsWith(QStringLiteral("Error: ")))
            msg = msg.mid(7);
        m_error = ok ? QString() : (msg.isEmpty() ? tr("Couldn't join the network.") : msg);
        m_joining.clear();
        Q_EMIT changed();
        Q_EMIT connectFinished(ok, m_error);
        if (ok)
            refresh();
    });
}
