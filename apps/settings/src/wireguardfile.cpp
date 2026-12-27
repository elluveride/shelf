#include "wireguardfile.h"

#include <QCoreApplication>
#include <QDBusArgument>
#include <QHostAddress>
#include <QRegularExpression>
#include <QStringList>
#include <QUuid>

using namespace Qt::StringLiterals;

namespace
{
using Maps = QList<QVariantMap>;
QString tr(const char *s) { return QCoreApplication::translate("WireGuardFile", s); }

bool isKey(const QString &v)
{
    const auto r = QByteArray::fromBase64Encoding(v.toLatin1(), QByteArray::AbortOnBase64DecodingErrors);
    return r && r.decoded.size() == 32;
}

struct Net { QHostAddress address; uint prefix = 0; bool ok = false; };
Net net(const QString &v)
{
    Net n;
    n.address = QHostAddress(v.section(u'/', 0, 0).trimmed());
    if (n.address.isNull())
        return n;
    const uint most = n.address.protocol() == QAbstractSocket::IPv6Protocol ? 128 : 32;
    bool ok = true;
    n.prefix = v.contains(u'/') ? v.section(u'/', 1).trimmed().toUInt(&ok) : most;
    n.ok = ok && n.prefix <= most;
    return n;
}

QStringList listOf(const QString &v)
{
    QStringList out;
    for (const QString &p : v.split(u','))
        if (!p.trimmed().isEmpty())
            out << p.trimmed();
    return out;
}
}

QString WireGuardFile::interfaceName(const QString &name)
{
    QString n = name;
    n.replace(QRegularExpression(u"[^A-Za-z0-9_.=+-]+"_s), u"-"_s);
    n.truncate(15);
    return n.isEmpty() || n == u"." || n == u".." || n == u"all" || n == u"default" || n.startsWith(u'-') ? u"wg0"_s : n;
}

WireGuardFile::Settings WireGuardFile::parse(const QByteArray &text, const QString &name, QString *problem)
{
    const auto fail = [problem](const QString &why) { *problem = why; return Settings(); };
    const QString notOne = tr("This isn\u2019t a WireGuard configuration.");
    problem->clear();
    if (text.size() > 1024 * 1024 || text.contains('\0'))
        return fail(notOne);
    enum { None, Interface, Peer } in = None;
    QVariantMap wg;
    QStringList dns, search;
    Maps v4, v6, peers;
    bool everything = false;
    for (const QString &raw : QString::fromUtf8(text).split(u'\n')) {
        const QString line = raw.section(u'#', 0, 0).trimmed();
        if (line.isEmpty())
            continue;
        if (line.startsWith(u'[')) {
            in = line.compare(u"[Interface]"_s, Qt::CaseInsensitive) == 0 ? Interface : line.compare(u"[Peer]"_s, Qt::CaseInsensitive) == 0 ? Peer : None;
            if (in == None)
                return fail(notOne);
            if (in == Peer)
                peers << QVariantMap();
            continue;
        }
        const QString key = line.section(u'=', 0, 0).trimmed().toLower(), value = line.section(u'=', 1).trimmed();
        const QString bad = tr("The setting \u201c%1\u201d in this file isn\u2019t valid.").arg(line.section(u'=', 0, 0).trimmed().left(40));
        if (in == None || !line.contains(u'='))
            return fail(notOne);
        bool ok = true;
        if (in == Interface) {
            if (key == u"privatekey") {
                ok = isKey(value);
                wg[u"private-key"_s] = value;
            } else if (key == u"listenport") {
                wg[u"listen-port"_s] = value.toUInt(&ok);
                ok = ok && value.toUInt() < 65536;
            } else if (key == u"mtu") {
                wg[u"mtu"_s] = value.toUInt(&ok);
            } else if (key == u"fwmark") {
                wg[u"fwmark"_s] = value == u"off" ? 0u : value.toUInt(&ok, 0);
            } else if (key == u"address") {
                for (const QString &a : listOf(value)) {
                    const Net n = net(a);
                    ok = ok && n.ok;
                    (n.address.protocol() == QAbstractSocket::IPv6Protocol ? v6 : v4) << QVariantMap{{u"address"_s, n.address.toString()}, {u"prefix"_s, n.prefix}};
                }
            } else if (key == u"dns") {
                for (const QString &d : listOf(value))
                    (QHostAddress(d).isNull() ? search : dns) << d;
            } else if (key == u"table") {
                if (value.compare(u"off"_s, Qt::CaseInsensitive) == 0)
                    wg[u"peer-routes"_s] = false;
                else if (value.compare(u"auto"_s, Qt::CaseInsensitive) != 0)
                    return fail(bad);
            } else if (key == u"preup" || key == u"postup" || key == u"predown" || key == u"postdown") {
                // commands for a root shell: never run, and what they were for would be missing without a word
                return fail(tr("This file wants to run commands as the administrator (%1), which Shelf doesn\u2019t do.").arg(line.section(u'=', 0, 0).trimmed()));
            } else if (key != u"saveconfig") {
                return fail(bad);
            }
        } else {
            QVariantMap &p = peers.last();
            if (key == u"publickey") {
                ok = isKey(value);
                p[u"public-key"_s] = value;
            } else if (key == u"presharedkey") {
                ok = isKey(value);
                p[u"preshared-key"_s] = value;
                p[u"preshared-key-flags"_s] = 0u;   // kept by NetworkManager, like the private key
            } else if (key == u"allowedips") {
                QStringList ips = p.value(u"allowed-ips"_s).toStringList();
                for (const QString &a : listOf(value)) {
                    const Net n = net(a);
                    ok = ok && n.ok;
                    everything = everything || (n.ok && n.prefix == 0);
                    ips << n.address.toString() + u'/' + QString::number(n.prefix);
                }
                p[u"allowed-ips"_s] = ips;
            } else if (key == u"endpoint") {
                static const QRegularExpression at(u"^(\\[[0-9A-Fa-f:.%a-z]+\\]|[^\\s:\\[\\]]+):([0-9]{1,5})$"_s);
                const auto m = at.match(value);
                ok = m.hasMatch() && m.capturedView(2).toUInt() < 65536;
                p[u"endpoint"_s] = value;
            } else if (key == u"persistentkeepalive") {
                p[u"persistent-keepalive"_s] = value == u"off" ? 0u : value.toUInt(&ok);
            } else {
                return fail(bad);
            }
        }
        if (!ok)
            return fail(bad);
    }
    if (!wg.contains(u"private-key"_s))
        return fail(wg.isEmpty() && peers.isEmpty() ? notOne : tr("The private key is missing in this file."));
    if (v4.isEmpty() && v6.isEmpty())
        return fail(tr("The address is missing in this file."));
    for (const QVariantMap &p : std::as_const(peers))
        if (!p.contains(u"public-key"_s))
            return fail(tr("A server\u2019s public key is missing in this file."));
    wg[u"private-key-flags"_s] = 0u;
    if (!peers.isEmpty())
        wg[u"peers"_s] = QVariant::fromValue(peers);
    Settings s;
    s[u"connection"_s] = {{u"id"_s, name}, {u"type"_s, u"wireguard"_s}, {u"uuid"_s, QUuid::createUuid().toString(QUuid::WithoutBraces)},
                          {u"interface-name"_s, interfaceName(name)}, {u"autoconnect"_s, false}};
    s[u"wireguard"_s] = wg;
    const auto ip = [&](const Maps &addresses, QAbstractSocket::NetworkLayerProtocol family) {
        QVariantMap m{{u"method"_s, addresses.isEmpty() ? u"disabled"_s : u"manual"_s}};
        if (addresses.isEmpty())
            return m;
        m[u"address-data"_s] = QVariant::fromValue(addresses);
        QStringList own;
        for (const QString &d : std::as_const(dns))
            if (QHostAddress(d).protocol() == family)
                own << d;
        if (!own.isEmpty()) {
            m[u"dns-data"_s] = own;
            // as NetworkManager's importer: with everything going through the tunnel, names are asked there and nowhere else
            if (everything)
                m[u"dns-priority"_s] = -50;
            m[u"dns-search"_s] = search.isEmpty() && everything ? QStringList{u"~"_s} : search;
        }
        return m;
    };
    s[u"ipv4"_s] = ip(v4, QAbstractSocket::IPv4Protocol);
    s[u"ipv6"_s] = ip(v6, QAbstractSocket::IPv6Protocol);
    return s;
}
