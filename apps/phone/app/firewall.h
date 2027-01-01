#pragma once
#include <QDBusConnection>
#include <QDBusConnectionInterface>
#include <QFile>
#include <QRegularExpression>
#include <QStringList>

// A firewall that drops the phone's packets leaves both sides waiting without a word. Whether one is on can be read without being root, its
// rules can't: so the pairing page says that it may be in the way, with the command that lets phones of the own network in (docs/phone.md)
namespace firewall
{
// "ufw", "firewalld" or nothing
inline QString on(const QString &ufw = qEnvironmentVariable("SHELF_PHONE_UFW", QStringLiteral("/etc/ufw/ufw.conf")))   // tests name their own
{
    QFile f(ufw);
    static const QRegularExpression yes(QStringLiteral("^\\s*ENABLED\\s*=\\s*[\"']?yes\\b"), QRegularExpression::MultilineOption | QRegularExpression::CaseInsensitiveOption);
    if (f.open(QIODevice::ReadOnly) && yes.match(QString::fromUtf8(f.read(65536))).hasMatch())
        return QStringLiteral("ufw");
    const auto bus = QDBusConnection::systemBus();
    return bus.isConnected() && bus.interface()->isServiceRegistered(QStringLiteral("org.fedoraproject.FirewallD1")) ? QStringLiteral("firewalld") : QString();
}

// To be run with sudo, so nothing gets into it but addresses, whoever it was that named them
inline QString command(const QString &which, const QStringList &networks, int port)
{
    static const QRegularExpression network(QStringLiteral("\\A\\d{1,3}(\\.\\d{1,3}){3}/\\d{1,2}\\z"));
    QStringList out;
    for (const QString &n : networks.first(std::min<qsizetype>(4, networks.size()))) {
        if (!network.match(n).hasMatch())
            continue;
        out << (which == QLatin1StringView("ufw") ? QStringLiteral("sudo ufw allow from %1 to any port %2 proto tcp")
                                                  : QStringLiteral("sudo firewall-cmd --permanent --add-rich-rule='rule family=\"ipv4\" source address=\"%1\" port port=\"%2\" protocol=\"tcp\" accept'")).arg(n).arg(port);
    }
    if (which.isEmpty() || out.isEmpty())
        return {};
    if (which == QLatin1StringView("firewalld"))
        out << QStringLiteral("sudo firewall-cmd --reload");
    return out.join(QStringLiteral(" && "));
}
} // namespace firewall
