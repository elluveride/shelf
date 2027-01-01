#include "systeminfo.h"
#include "hardware.h"

#include <QDesktopServices>
#include <QDir>
#include <QFile>
#include <QFileInfo>
#include <QLocale>
#include <QProcess>
#include <QTimer>
#include <QRegularExpression>
#include <QStandardPaths>
#include <QStorageInfo>
#include <QSysInfo>
#include <QTimeZone>

#include <cmath>
#include <pwd.h>
#include <unistd.h>

static QString readFile(const QString &path)
{
    QFile f(path);
    if (!f.open(QIODevice::ReadOnly))
        return {};
    return QString::fromUtf8(f.readAll());
}

SystemInfo::SystemInfo(QObject *parent)
    : QObject(parent)
{
    QString osr = readFile(QStringLiteral("/etc/os-release"));
    if (osr.isEmpty())
        osr = readFile(QStringLiteral("/usr/lib/os-release"));
    m_osName = parseOsRelease(osr, QStringLiteral("NAME"));
    if (m_osName.isEmpty())
        m_osName = QSysInfo::prettyProductName();
    m_osVersion = parseOsRelease(osr, QStringLiteral("VERSION"));
    if (m_osVersion.isEmpty())
        m_osVersion = parseOsRelease(osr, QStringLiteral("VERSION_ID"));
    if (m_osVersion.isEmpty() && parseOsRelease(osr, QStringLiteral("BUILD_ID")) == u"rolling")
        m_osVersion = QStringLiteral("Rolling release");
    m_kernel = QSysInfo::kernelType() == u"linux" ? QStringLiteral("Linux ") + QSysInfo::kernelVersion() : QSysInfo::kernelVersion();
    m_arch = QSysInfo::currentCpuArchitecture();
    m_cpu = parseCpuModel(readFile(QStringLiteral("/proc/cpuinfo")));
    m_memory = formatMemory(parseMemTotal(readFile(QStringLiteral("/proc/meminfo"))));
    // DMI: "Gawfolk GF240A"; blank or "To Be Filled By O.E.M." boards fall back to the vendor only
    const QString dmi = QStringLiteral("/sys/devices/virtual/dmi/id/");
    const QString vendor = shortVendor(readFile(dmi + QStringLiteral("sys_vendor")).trimmed());
    const QString product = readFile(dmi + QStringLiteral("product_name")).trimmed();
    const auto junk = [](const QString &s) { return s.isEmpty() || s.contains(u"O.E.M", Qt::CaseInsensitive) || s == u"System Product Name"; };
    m_model = junk(product) ? (junk(vendor) ? QString() : vendor) : (junk(vendor) || product.startsWith(vendor) ? product : vendor + u' ' + product);
    m_serial = readFile(dmi + QStringLiteral("product_serial")).trimmed();   // root-only on most systems: then empty
    if (hasProgram(QStringLiteral("lspci")))
        run(QStringLiteral("lspci"), {QStringLiteral("-mm")}, QJSValue());
}

QString SystemInfo::parseOsRelease(const QString &text, const QString &key)
{
    const QStringList lines = text.split(u'\n');
    for (const QString &raw : lines) {
        const QString line = raw.trimmed();
        if (!line.startsWith(key + u'='))
            continue;
        QString v = line.mid(key.size() + 1).trimmed();
        if (v.size() >= 2 && (v.startsWith(u'"') || v.startsWith(u'\'')) && v.endsWith(v.front()))
            v = v.mid(1, v.size() - 2);
        return v;
    }
    return {};
}

QString SystemInfo::parseCpuModel(const QString &cpuinfo)
{
    QString model;
    int threads = 0;
    const QStringList lines = cpuinfo.split(u'\n');
    for (const QString &line : lines) {
        const QString key = line.section(u':', 0, 0).trimmed();
        if (key == u"processor")
            ++threads;
        else if (model.isEmpty() && (key == u"model name" || key == u"Model" || key == u"Hardware"))
            model = line.section(u':', 1).trimmed();
    }
    model.remove(QStringLiteral("(R)")).remove(QStringLiteral("(TM)")).remove(QStringLiteral("(tm)"));
    model.replace(QRegularExpression(QStringLiteral("\\s+")), QStringLiteral(" "));
    model = model.trimmed();
    if (model.isEmpty())
        return {};
    return threads > 1 ? QStringLiteral("%1 (%2 threads)").arg(model).arg(threads) : model;
}

QString SystemInfo::shortVendor(const QString &vendor)
{
    static const QRegularExpression legal(QStringLiteral("[\\s,]*\\b(Technology|Computer|International|Co|Ltd|Inc|Corp|Corporation|Limited|GmbH)\\b[.,]*$"),
                                          QRegularExpression::CaseInsensitiveOption);
    QString s = vendor;
    for (auto m = legal.match(s); m.hasMatch() && m.capturedStart() > 0; m = legal.match(s))
        s.truncate(m.capturedStart());
    return s;
}

qint64 SystemInfo::parseMemTotal(const QString &meminfo)
{
    static const QRegularExpression re(QStringLiteral("^MemTotal:\\s+(\\d+)\\s*kB"), QRegularExpression::MultilineOption);
    const auto m = re.match(meminfo);
    return m.hasMatch() ? m.captured(1).toLongLong() * 1024 : 0;
}

QString SystemInfo::parseGraphics(const QString &lspciMm)
{
    // lspci -mm: 01:00.0 "VGA compatible controller" "NVIDIA Corporation" "GA106 [GeForce RTX 3060]" -ra1 "..." "..."
    static const QRegularExpression quoted(QStringLiteral("\"([^\"]*)\""));
    const QStringList lines = lspciMm.split(u'\n');
    for (const QString &line : lines) {
        QStringList f;
        for (auto it = quoted.globalMatch(line); it.hasNext();)
            f << it.next().captured(1);
        if (f.size() < 3)
            continue;
        if (!f[0].contains(u"VGA") && !f[0].startsWith(u"3D") && !f[0].startsWith(u"Display"))
            continue;
        QString vendor = f[1];
        for (const QString &suffix : {QStringLiteral(" Corporation"), QStringLiteral(", Inc."), QStringLiteral(" Inc."),
                                      QStringLiteral(" Corp."), QStringLiteral(" Co., Ltd.")})
            if (vendor.endsWith(suffix))
                vendor.chop(suffix.size());
        if (vendor.contains(u"[AMD/ATI]") || vendor.startsWith(u"Advanced Micro Devices"))
            vendor = QStringLiteral("AMD");
        QString device = f[2];
        const qsizetype open = device.indexOf(u'['), close = device.lastIndexOf(u']');
        if (open >= 0 && close > open)
            device = device.mid(open + 1, close - open - 1);   // marketing name
        return device.startsWith(vendor) ? device : vendor + u' ' + device;
    }
    return {};
}

QString SystemInfo::formatBytes(qint64 bytes)
{
    // decimal units, like macOS Finder and Storage
    if (bytes < 1000)
        return QStringLiteral("%1 bytes").arg(bytes);
    static const char *units[] = {"KB", "MB", "GB", "TB", "PB"};
    double v = bytes;
    int u = -1;
    while (v >= 1000 && u < 4) {
        v /= 1000;
        ++u;
    }
    QString n = QString::number(v, 'f', v >= 100 ? 1 : 2);
    while (n.contains(u'.') && (n.endsWith(u'0') || n.endsWith(u'.')))
        n.chop(1);
    return n + u' ' + QLatin1String(units[u]);
}

QString SystemInfo::formatMemory(qint64 bytes)
{
    if (bytes <= 0)
        return {};
    // MemTotal is the installed RAM minus firmware/kernel reservations: round up to whole GB like About This Mac
    const double gib = bytes / (1024.0 * 1024.0 * 1024.0);
    if (gib < 1)
        return QStringLiteral("%1 MB").arg(qRound(bytes / (1024.0 * 1024.0)));
    return QStringLiteral("%1 GB").arg(int(std::ceil(gib - 0.05)));
}

QString SystemInfo::zoneFromLocaltimeLink(const QString &target)
{
    const qsizetype i = target.indexOf(QStringLiteral("zoneinfo/"));
    return i < 0 ? QString() : target.mid(i + 9);
}

QString SystemInfo::hostName() const { return QSysInfo::machineHostName(); }

QString SystemInfo::loginName() const
{
    if (const passwd *pw = getpwuid(getuid()))
        return QString::fromLocal8Bit(pw->pw_name);
    return qEnvironmentVariable("USER");
}

QString SystemInfo::userName() const
{
    if (const passwd *pw = getpwuid(getuid())) {
        const QString gecos = QString::fromLocal8Bit(pw->pw_gecos).section(u',', 0, 0).trimmed();
        if (!gecos.isEmpty())
            return gecos;
    }
    return loginName();
}

QUrl SystemInfo::avatar() const
{
    const QStringList candidates{QDir::homePath() + QStringLiteral("/.face.icon"), QDir::homePath() + QStringLiteral("/.face"),
                                 QStringLiteral("/var/lib/AccountsService/icons/") + loginName()};
    for (const QString &c : candidates)
        if (QFileInfo(c).isFile() && QFileInfo(c).size() > 0)
            return QUrl::fromLocalFile(c);
    return {};
}

bool SystemInfo::hasBattery() const { return !Hardware::batteries().isEmpty(); }

QVariantMap SystemInfo::charge() const
{
    const Hardware::Charge c = Hardware::charge();
    return {{QStringLiteral("level"), c.present ? c.percent : -1}, {QStringLiteral("state"), c.state}};
}

QStringList SystemInfo::absent() const
{
    QStringList out;
    if (!Hardware::hasWifi())
        out << QStringLiteral("wifi");
    if (!Hardware::hasBluetooth())
        out << QStringLiteral("bluetooth");
    return out;
}

QString SystemInfo::timeZone() const
{
    const QString z = zoneFromLocaltimeLink(QFileInfo(QStringLiteral("/etc/localtime")).symLinkTarget());
    if (!z.isEmpty())
        return z;
    return QString::fromLatin1(QTimeZone::systemTimeZoneId());
}

QString SystemInfo::shelfVersion() const
{
#ifdef SHELF_VERSION
    return QStringLiteral(SHELF_VERSION);
#else
    return {};
#endif
}

QVariantMap SystemInfo::storage(const QString &path) const
{
    const QStorageInfo s(path);
    if (!s.isValid() || s.bytesTotal() <= 0)
        return {};
    const qint64 total = s.bytesTotal(), avail = s.bytesAvailable();
    QString name = s.displayName();
    if (name == u"/")
        name = QStringLiteral("System");
    return {{QStringLiteral("name"), name},
            {QStringLiteral("device"), QString::fromLocal8Bit(s.device())},
            {QStringLiteral("fileSystem"), QString::fromLocal8Bit(s.fileSystemType())},
            {QStringLiteral("total"), formatBytes(total)},
            {QStringLiteral("available"), formatBytes(avail)},
            {QStringLiteral("used"), formatBytes(total - avail)},
            {QStringLiteral("fraction"), double(total - avail) / double(total)}};
}

QVariantMap SystemInfo::locale() const
{
    const QLocale l;
    const QDateTime now = QDateTime::currentDateTime();
    return {{QStringLiteral("language"), QLocale::languageToString(l.language())},
            {QStringLiteral("nativeLanguage"), l.nativeLanguageName()},
            {QStringLiteral("region"), QLocale::territoryToString(l.territory())},
            {QStringLiteral("name"), l.name()},
            {QStringLiteral("timeFormat"), l.timeFormat(QLocale::ShortFormat).contains(u'a', Qt::CaseInsensitive)
                                                 ? QStringLiteral("12-hour") : QStringLiteral("24-hour")},
            {QStringLiteral("dateExample"), l.toString(now, QLocale::LongFormat)},
            {QStringLiteral("numberExample"), l.toString(1234567.89, 'f', 2)},
            {QStringLiteral("currency"), l.currencySymbol(QLocale::CurrencyIsoCode)},
            {QStringLiteral("measurement"), l.measurementSystem() == QLocale::MetricSystem ? QStringLiteral("Metric") : QStringLiteral("US")},
            {QStringLiteral("firstDay"), l.dayName(int(l.firstDayOfWeek()))}};
}

bool SystemInfo::hasProgram(const QString &name) const
{
    if (auto it = m_programs.constFind(name); it != m_programs.constEnd())
        return *it;
    bool found = false;
    for (const char *dir : {"/usr/local/bin", "/usr/bin", "/bin", "/usr/local/sbin", "/usr/sbin"}) {
        const QFileInfo fi(QLatin1String(dir) + u'/' + name);
        if (fi.isFile() && fi.isExecutable()) {
            found = true;
            break;
        }
    }
    m_programs.insert(name, found);
    return found;
}

void SystemInfo::run(const QString &program, const QStringList &args, const QJSValue &callback)
{
    auto *p = new QProcess(this);
    p->setProcessChannelMode(QProcess::SeparateChannels);
    p->setStandardInputFile(QProcess::nullDevice());   // interactive CLIs (bluetoothctl) would wait on an open stdin forever
    auto *watchdog = new QTimer(p);   // a hung tool (PipeWire, NetworkManager stuck) is killed; its callback gets -1
    watchdog->setSingleShot(true);
    connect(watchdog, &QTimer::timeout, p, [p] { p->kill(); });
    watchdog->start(15000);
    QJSValue cb = callback;
    const bool graphicsProbe = program == u"lspci" && callback.isUndefined();
    connect(p, &QProcess::finished, this, [this, p, cb, graphicsProbe](int code, QProcess::ExitStatus st) mutable {
        const QString out = QString::fromUtf8(p->readAllStandardOutput());
        if (graphicsProbe) {
            m_graphics = parseGraphics(out);
            Q_EMIT graphicsChanged();
        } else if (cb.isCallable()) {
            cb.call({st == QProcess::NormalExit ? code : -1, out});
        }
        p->deleteLater();
    });
    connect(p, &QProcess::errorOccurred, this, [p, cb](QProcess::ProcessError e) mutable {
        if (e == QProcess::FailedToStart) {
            if (cb.isCallable())
                cb.call({-1, QString()});
            p->deleteLater();
        }
    });
    p->start(program, args);
}

void SystemInfo::openPhone() const { QProcess::startDetached(QStringLiteral("shelf-phone"), {}); }

void SystemInfo::openUrl(const QUrl &url) const { QDesktopServices::openUrl(url); }
