#include "protocol.h"

#include <QCryptographicHash>
#include <QFile>
#include <QHostAddress>
#include <QJsonArray>
#include <QJsonDocument>
#include <QMessageAuthenticationCode>
#include <QRandomGenerator>
#include <QRegularExpression>
#include <QtEndian>

#include <algorithm>
#include <cmath>

using namespace Qt::StringLiterals;

namespace phone
{
namespace
{
const QByteArray kTag = "shelf-phone-1";

const QJsonObject &spec()
{
    static const QJsonObject o = [] {
        QFile f(u":/phone/protocol.json"_s);
        if (!f.open(QIODevice::ReadOnly))
            qFatal("protocol.json is missing in this program");
        return QJsonDocument::fromJson(f.readAll()).object();
    }();
    return o;
}

int depth(const QJsonValue &v)
{
    int inner = 0;
    if (v.isArray()) {
        for (const QJsonValue x : v.toArray())
            inner = std::max(inner, depth(x));
    } else if (v.isObject()) {
        for (const QJsonValue x : v.toObject())
            inner = std::max(inner, depth(x));
    } else {
        return 0;
    }
    return inner + 1;
}

// QJsonDocument allows a thousand levels: counted before anything is built from them
bool tooDeep(const QByteArray &json, int most)
{
    int level = 0;
    bool text = false;
    for (qsizetype i = 0; i < json.size(); ++i) {
        const char c = json[i];
        if (text) {
            if (c == '\\')
                ++i;
            else if (c == '"')
                text = false;
        } else if (c == '"') {
            text = true;
        } else if (c == '{' || c == '[') {
            if (++level > most)
                return true;
        } else if (c == '}' || c == ']') {
            --level;
        }
    }
    return false;
}

bool fields(const QJsonObject &may, const QJsonObject &in, QJsonObject &out);

bool number(const QJsonValue &v, double low, double high)
{
    return v.isDouble() && v.toDouble() >= low && v.toDouble() <= high && v.toDouble() == std::floor(v.toDouble());
}

bool value(QStringView kind, const QJsonValue &v, QJsonValue &out)
{
    out = v;
    if (const qsizetype star = kind.indexOf(u'*'); star > 0) {
        if (!v.isArray() || v.toArray().size() > kind.first(star).toInt())
            return false;
        const QStringView inner = kind.sliced(star + 1);
        const QJsonValue shape = spec()[u"shapes"][inner];
        QJsonArray list;
        for (const QJsonValue x : v.toArray()) {
            QJsonValue one;
            if (shape.isObject()) {
                QJsonObject o;
                if (!x.isObject() || !fields(shape.toObject(), x.toObject(), o))
                    return false;
                one = o;
            } else if (!value(inner, x, one)) {
                return false;
            }
            list.append(one);
        }
        out = list;
        return true;
    }
    if (kind == u"b")
        return v.isBool();
    if (kind == u"t")
        return number(v, 0, 9007199254740992.0);
    if (kind.size() > 1 && kind[1].isDigit()) {
        if (kind[0] == u's')
            return v.isString() && v.toString().size() <= kind.sliced(1).toInt();
        const qsizetype dash = kind.indexOf(u'-');
        return number(v, kind.sliced(1, dash - 1).toDouble(), kind.sliced(dash + 1).toDouble());
    }
    return v.isString() && kind.split(u'|').contains(v.toString());
}

bool fields(const QJsonObject &may, const QJsonObject &in, QJsonObject &out)
{
    for (auto it = may.begin(); it != may.end(); ++it) {
        const QString kind = it.value().toString();
        const bool optional = kind.endsWith(u'?');
        const auto found = in.find(it.key());
        if (found == in.end()) {
            if (!optional)
                return false;
            continue;
        }
        QJsonValue v;
        if (!value(QStringView(kind).chopped(optional), found.value(), v))
            return false;
        out.insert(it.key(), v);
    }
    return true;
}

QByteArray sha(const QByteArray &data)
{
    return QCryptographicHash::hash(data, QCryptographicHash::Sha256);
}
} // namespace

const Limits &limits()
{
    static const Limits l = [] {
        const QJsonObject o = spec()[u"limits"].toObject();
        const auto n = [&o](QLatin1StringView k) { return o[k].toInt(); };
        return Limits{spec()[u"version"].toInt(), spec()[u"port"].toInt(), n("frameNew"_L1), n("frame"_L1), n("depth"_L1), n("perSecond"_L1), n("burst"_L1),
                      n("strangers"_L1), n("seconds"_L1), n("pairSeconds"_L1), n("pairTries"_L1)};
    }();
    return l;
}

QByteArray frame(const QByteArray &payload, quint8 kind)
{
    QByteArray out(5, Qt::Uninitialized);
    qToBigEndian(quint32(payload.size() + 1), out.data());
    out[4] = char(kind);
    return out + payload;
}

Taken takeFrame(QByteArray &buffer, int limit)
{
    if (buffer.size() < 4)
        return {};
    const quint32 size = qFromBigEndian<quint32>(buffer.constData());
    if (size < 2 || size > quint32(limit))
        return {Taken::Broken, 0, {}};
    if (buffer.size() < qsizetype(size) + 4)
        return {};
    Taken t{Taken::Frame, quint8(buffer[4]), buffer.sliced(5, size - 1)};
    buffer.remove(0, qsizetype(size) + 4);
    return t;
}

Checked check(Side side, const QByteArray &payload)
{
    if (tooDeep(payload, limits().depth))
        return {};
    QJsonParseError error;
    const QJsonDocument doc = QJsonDocument::fromJson(payload, &error);
    if (error.error != QJsonParseError::NoError || !doc.isObject() || !doc[u"t"].isString() || depth(doc.object()) > limits().depth)
        return {};
    const QString name = doc[u"t"].toString();
    const QJsonValue may = spec()[side == Side::Phone ? u"phone" : u"pc"][name];
    if (!may.isObject())
        return {Checked::Unknown, {}, {}};
    QJsonObject out;
    if (!fields(may.toObject(), doc.object(), out))
        return {};
    return {Checked::Ok, name, out};
}

bool forStrangers(const QString &name)
{
    return spec()[u"stranger"].toArray().contains(name);
}

QByteArray hash(const QByteArray &certificateDer) { return sha(certificateDer); }

QByteArray proof(const QByteArray &secret, const char *who, const QByteArray &pc, const QByteArray &phone)
{
    return QMessageAuthenticationCode::hash(kTag + who + pc + phone, secret, QCryptographicHash::Sha256);
}

QByteArray commitment(const QByteArray &nonce, const QByteArray &pc, const QByteArray &phone) { return sha(kTag + "commit" + nonce + pc + phone); }

QString code(const QByteArray &pc, const QByteArray &phone, const QByteArray &noncePc, const QByteArray &noncePhone)
{
    const QByteArray h = sha(kTag + "code" + pc + phone + noncePc + noncePhone);
    return u"%1"_s.arg(qFromBigEndian<quint64>(h.constData()) % 1000000, 6, 10, u'0');
}

QByteArray random(int bytes)
{
    QByteArray out(bytes, Qt::Uninitialized);
    auto *from = QRandomGenerator::system();
    std::generate(out.begin(), out.end(), [from] { return char(from->bounded(256)); });
    return out;
}

QString text64(const QByteArray &data)
{
    return QString::fromLatin1(data.toBase64(QByteArray::Base64UrlEncoding | QByteArray::OmitTrailingEquals));
}

std::optional<QByteArray> data64(const QString &text, int size)
{
    const auto r = QByteArray::fromBase64Encoding(text.toLatin1(), QByteArray::Base64UrlEncoding | QByteArray::AbortOnBase64DecodingErrors);
    if (!r || r->size() != size || text64(*r) != text)
        return {};
    return *r;
}

bool same(const QByteArray &a, const QByteArray &b)
{
    if (a.size() != b.size())
        return false;
    int differs = 0;
    for (qsizetype i = 0; i < a.size(); ++i)
        differs |= a[i] ^ b[i];
    return differs == 0;
}

bool isPrivate(const QString &address)
{
    static const QRegularExpression four(uR"(\A[0-9]{1,3}(\.[0-9]{1,3}){3}\z)"_s);
    const QHostAddress a(address);
    if (!four.match(address).hasMatch() || a.protocol() != QHostAddress::IPv4Protocol || a.toString() != address)
        return false;
    static const QList<QPair<QHostAddress, int>> home = {QHostAddress::parseSubnet(u"10.0.0.0/8"_s), QHostAddress::parseSubnet(u"172.16.0.0/12"_s),
                                                         QHostAddress::parseSubnet(u"192.168.0.0/16"_s), QHostAddress::parseSubnet(u"169.254.0.0/16"_s)};
    return std::any_of(home.cbegin(), home.cend(), [&a](const auto &net) { return a.isInSubnet(net); });
}

QString linkText(const Link &link)
{
    return u"SHELF-PHONE:1:%1:%2:%3:%4"_s.arg(link.port).arg(text64(link.pc), text64(link.secret), link.addresses.join(u','));
}

std::optional<Link> readLink(const QString &text)
{
    static const QRegularExpression form(uR"(\ASHELF-PHONE:1:([1-9][0-9]{0,4}):([A-Za-z0-9_-]{43}):([A-Za-z0-9_-]{22}):([0-9.,]{7,63})\z)"_s);
    const auto m = form.match(text);
    if (!m.hasMatch())
        return {};
    const auto pc = data64(m.captured(2), 32), secret = data64(m.captured(3), 16);
    Link l{m.captured(1).toInt(), pc.value_or(QByteArray()), secret.value_or(QByteArray()), m.captured(4).split(u',')};
    if (!pc || !secret || l.port > 65535 || l.addresses.size() > 4 || !std::all_of(l.addresses.cbegin(), l.addresses.cend(), isPrivate))
        return {};
    return l;
}

int smsParts(const QString &text)
{
    // GSM 03.38: the basic alphabet, and what takes two places in it. One other character, and the whole text goes as UTF-16
    static const QString basic = u"@£$¥èéùìòÇ\nØø\rÅåΔ_ΦΓΛΩΠΨΣΘΞÆæßÉ !\"#¤%&'()*+,-./0123456789:;<=>?¡ABCDEFGHIJKLMNOPQRSTUVWXYZÄÖÑÜ§¿abcdefghijklmnopqrstuvwxyzäöñüà"_s;
    static const QString twice = u"\f^{}\\[~]|€"_s;
    if (text.isEmpty())
        return 0;
    qsizetype places = 0;
    for (const QChar c : text) {
        if (basic.contains(c))
            places += 1;
        else if (twice.contains(c))
            places += 2;
        else
            return int(text.size() <= 70 ? 1 : (text.size() + 66) / 67);
    }
    return int(places <= 160 ? 1 : (places + 152) / 153);
}

QString oneLine(const QString &text)
{
    QString out;
    for (const QChar c : text) {
        const ushort u = c.unicode();
        if (c.category() == QChar::Other_Control || u == 0x2028 || u == 0x2029)
            out += u' ';
        else if (!(u >= 0x202a && u <= 0x202e) && !(u >= 0x2066 && u <= 0x2069) && u != 0x200e && u != 0x200f && u != 0x061c && u != 0xfeff)
            out += c;
    }
    return out.simplified();
}

} // namespace phone
