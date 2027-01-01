#include "openfiles.h"

#include <QDir>
#include <QFile>
#include <QtEndian>

#include <algorithm>
#include <arpa/inet.h>
#include <unistd.h>

using namespace Qt::StringLiterals;

// "0100007F:0277": the address as 32-bit words in the machine's own byte order, which is how they lie in memory; then the port
static QString address(const QByteArray &hex)
{
    const auto colon = hex.indexOf(':');
    QByteArray raw = QByteArray::fromHex(hex.left(colon));
    for (qsizetype i = 0; i + 3 < raw.size(); i += 4)
        qToUnaligned(qFromBigEndian<quint32>(raw.constData() + i), raw.data() + i);
    bool six = raw.size() == 16;
    if (six && raw.startsWith(QByteArray(QByteArray(10, '\0') + "\xff\xff"))) {   // IPv4 in IPv6's clothes
        raw = raw.last(4);
        six = false;
    }
    char text[INET6_ADDRSTRLEN] = {};
    if ((raw.size() != 4 && !six) || !::inet_ntop(six ? AF_INET6 : AF_INET, raw.constData(), text, sizeof text))
        return {};
    const QString host = raw.count('\0') == raw.size() ? u"*"_s : six ? u'[' + QString::fromLatin1(text) + u']' : QString::fromLatin1(text);
    const int port = hex.mid(colon + 1).toInt(nullptr, 16);
    return host + u':' + (port ? QString::number(port) : u"*"_s);
}

QHash<QByteArray, QString> parseSockets(const QByteArray &table, const QString &protocol)
{
    QHash<QByteArray, QString> out;
    for (const QByteArray &line : table.split('\n')) {
        // sl local_address rem_address st tx:rx tr:tm retrnsmt uid timeout inode ...
        const QList<QByteArray> f = line.simplified().split(' ');
        if (f.size() < 10 || !f[0].endsWith(':'))
            continue;
        const QString local = address(f[1]), remote = address(f[2]);
        out.insert(f[9], protocol + u' ' + local + (f[3] == "0A" ? u" (listening)"_s : remote == u"*:*" ? QString() : u" \u2192 "_s + remote));
    }
    return out;
}

QStringList openFiles(qint64 pid, const QString &proc)
{
    const QString dir = proc + u'/' + QString::number(pid) + u'/';
    const auto target = [](const QString &link) {
        char to[4096];
        const ssize_t n = ::readlink(QFile::encodeName(link).constData(), to, sizeof to);
        return n > 0 ? QByteArray(to, n) : QByteArray();
    };
    const auto read = [&dir](const QString &name) {
        QFile f(dir + name);
        return f.open(QIODevice::ReadOnly) ? f.readAll() : QByteArray();
    };
    QStringList out;
    for (const auto &link : {u"cwd"_s, u"exe"_s})
        if (const QByteArray t = target(dir + link); !t.isEmpty())
            out << QFile::decodeName(t);
    QStringList fds = QDir(dir + u"fd"_s).entryList(QDir::Files | QDir::System | QDir::Dirs | QDir::NoDotAndDotDot);
    std::ranges::sort(fds, [](const QString &a, const QString &b) { return a.toInt() < b.toInt(); });
    QHash<QByteArray, QString> sockets;
    bool asked = false;
    for (const QString &fd : std::as_const(fds)) {
        const QByteArray t = target(dir + u"fd/"_s + fd);
        if (t.isEmpty())
            continue;
        if (!t.startsWith("socket:[")) {
            out << QFile::decodeName(t);
            continue;
        }
        if (!asked) {
            asked = true;
            for (const auto &[file, name] : {std::pair{u"net/tcp"_s, u"TCP"_s}, {u"net/tcp6"_s, u"TCP"_s}, {u"net/udp"_s, u"UDP"_s}, {u"net/udp6"_s, u"UDP"_s}})
                sockets.insert(parseSockets(read(file), name));
        }
        out << sockets.value(t.mid(8).chopped(1), QString::fromLatin1(t));
    }
    return out;
}
