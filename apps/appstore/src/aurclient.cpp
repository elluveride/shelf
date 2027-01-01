#include "aurclient.h"

#include "packages.h"

#include <QHostAddress>
#include <QJsonArray>
#include <QJsonDocument>
#include <QJsonObject>
#include <QNetworkReply>
#include <QTimeZone>

#include <algorithm>
#include <memory>

using namespace Qt::StringLiterals;

namespace appstore
{

namespace
{
constexpr qint64 kMaxAnswer = 32 << 20;
constexpr int kNamesPerRequest = 60;     // the server's limit is 4443 characters of address

QString encoded(const QString &s) { return QString::fromLatin1(QUrl::toPercentEncoding(s)); }
}

AurClient::AurClient(QObject *parent)
    : QObject(parent)
{
}

QUrl AurClient::server()
{
    const QUrl other(qEnvironmentVariable("SHELF_APPSTORE_AUR"));
    if (other.isValid() && QHostAddress(other.host()).isLoopback())
        return other;
    return QUrl(u"https://aur.archlinux.org"_s);
}

bool AurClient::offline()
{
    return qEnvironmentVariableIsSet("SHELF_APPSTORE_OFFLINE") && !qEnvironmentVariableIsSet("SHELF_APPSTORE_AUR");
}

void AurClient::get(const QUrl &url, std::function<void(const QByteArray &, const QString &)> done)
{
    if (offline())
        return void(QMetaObject::invokeMethod(this, [done] { done({}, tr("The AUR can\u2019t be reached. Check your internet connection and try again.")); }, Qt::QueuedConnection));
    QNetworkRequest r(url);
    r.setHeader(QNetworkRequest::UserAgentHeader, u"Shelf-AppStore/1 (Arch Linux desktop)"_s);
    r.setAttribute(QNetworkRequest::RedirectPolicyAttribute, QNetworkRequest::SameOriginRedirectPolicy);
    r.setAttribute(QNetworkRequest::CookieSaveControlAttribute, QNetworkRequest::Manual);
    r.setTransferTimeout(20000);
    QNetworkReply *reply = m_net.get(r);
    connect(reply, &QNetworkReply::downloadProgress, reply, [reply](qint64 got, qint64) {
        if (got > kMaxAnswer)
            reply->abort();
    });
    connect(reply, &QNetworkReply::finished, this, [reply, done] {
        reply->deleteLater();
        const int status = reply->attribute(QNetworkRequest::HttpStatusCodeAttribute).toInt();
        if (status == 429)
            return done({}, tr("The AUR has had too many requests from this connection today. Try again later."));
        if (status >= 500)
            return done({}, tr("The AUR is out of order at the moment (error %1). Try again later.").arg(status));
        if (reply->error() != QNetworkReply::NoError && status == 0)
            return done({}, tr("The AUR can\u2019t be reached. Check your internet connection and try again."));
        if (status != 200 && status != 400)      // 400 comes with a JSON answer that says why
            return done({}, tr("The AUR didn\u2019t answer as expected (error %1).").arg(status));
        done(reply->readAll(), {});
    });
}

QList<AurPackage> AurClient::parse(const QByteArray &json, QString *error)
{
    const QJsonObject o = QJsonDocument::fromJson(json).object();
    if (!o.value(u"results"_s).isArray()) {
        *error = tr("The AUR\u2019s answer can\u2019t be read.");
        return {};
    }
    if (const QString e = o.value(u"error"_s).toString(); !e.isEmpty()) {
        *error = e.contains(u"too many"_s, Qt::CaseInsensitive) ? tr("Too many packages match. Type more of the name.")
               : e.contains(u"too small"_s)                      ? tr("Type at least two letters.")
                                                                 : tr("The AUR answered: %1").arg(pkg::visible(e.left(200)));
        return {};
    }
    const auto list = [](const QJsonValue &v) {
        QStringList out;
        for (const auto &x : v.toArray())
            out << x.toString();
        return out;
    };
    const auto time = [](const QJsonValue &v) { return v.toDouble() > 0 ? QDateTime::fromSecsSinceEpoch(qint64(v.toDouble()), QTimeZone::UTC) : QDateTime(); };
    QList<AurPackage> out;
    for (const auto &v : o.value(u"results"_s).toArray()) {
        const QJsonObject r = v.toObject();
        AurPackage p;
        p.name = r.value(u"Name"_s).toString();
        p.base = r.value(u"PackageBase"_s).toString();
        if (!pkg::validName(p.name) || !pkg::validName(p.base))
            continue;
        p.version = pkg::visible(r.value(u"Version"_s).toString().left(200));
        p.description = pkg::visible(r.value(u"Description"_s).toString().left(2000));
        p.maintainer = pkg::visible(r.value(u"Maintainer"_s).toString().left(100));
        if (const QUrl u(r.value(u"URL"_s).toString(), QUrl::StrictMode); u.isValid() && (u.scheme() == u"https" || u.scheme() == u"http"))
            p.url = u.toString(QUrl::FullyEncoded);
        for (const QString &l : list(r.value(u"License"_s)))
            p.licenses << pkg::visible(l.left(200));
        for (const QString &d : list(r.value(u"Depends"_s)))
            if (pkg::parseDep(d).valid)
                p.depends << d;
        p.votes = r.value(u"NumVotes"_s).toInt();
        p.popularity = r.value(u"Popularity"_s).toDouble();
        p.submitted = time(r.value(u"FirstSubmitted"_s));
        p.modified = time(r.value(u"LastModified"_s));
        p.outOfDate = time(r.value(u"OutOfDate"_s));
        out.append(p);
    }
    return out;
}

void AurClient::rpc(const QString &path, Answer done)
{
    QUrl u = server();
    get(QUrl(u.toString(QUrl::StripTrailingSlash) + u"/rpc/v5/"_s + path, QUrl::StrictMode), [done](const QByteArray &body, const QString &error) {
        QString e = error;
        const auto list = e.isEmpty() ? parse(body, &e) : QList<AurPackage>();
        done(list, e);
    });
}

void AurClient::search(const QString &text, Answer done)
{
    rpc(u"search/"_s + encoded(text) + u"?by=name-desc"_s, [text, done](QList<AurPackage> list, const QString &error) {
        // the name itself, then names that begin with it, then what people use
        const auto rank = [&text](const AurPackage &p) { return p.name.compare(text, Qt::CaseInsensitive) == 0 ? 0 : p.name.startsWith(text, Qt::CaseInsensitive) ? 1 : 2; };
        std::stable_sort(list.begin(), list.end(), [&](const AurPackage &a, const AurPackage &b) {
            const int x = rank(a), y = rank(b);
            return x != y ? x < y : a.popularity > b.popularity;
        });
        done(list, error);
    });
}

void AurClient::providers(const QString &name, Answer done)
{
    rpc(u"search/"_s + encoded(name) + u"?by=provides"_s, std::move(done));
}

void AurClient::info(const QStringList &names, Answer done)
{
    struct Gather { QList<AurPackage> list; QString error; int open = 0; };
    auto g = std::make_shared<Gather>();
    g->open = int((names.size() + kNamesPerRequest - 1) / kNamesPerRequest);
    if (!g->open)
        return void(QMetaObject::invokeMethod(this, [done] { done({}, {}); }, Qt::QueuedConnection));
    for (qsizetype i = 0; i < names.size(); i += kNamesPerRequest) {
        QStringList q;
        for (const QString &n : names.mid(i, kNamesPerRequest))
            q << u"arg%5B%5D="_s + encoded(n);
        rpc(u"info?"_s + q.join(u'&'), [g, done](const QList<AurPackage> &list, const QString &error) {
            g->list += list;
            if (!error.isEmpty())
                g->error = error;
            if (--g->open == 0)
                done(g->error.isEmpty() ? g->list : QList<AurPackage>(), g->error);
        });
    }
}

void AurClient::key(const QString &fingerprint, std::function<void(const QByteArray &, const QString &)> done)
{
    const QUrl s = server();
    const QString host = s.host() == u"aur.archlinux.org" ? u"https://keyserver.ubuntu.com"_s : s.toString(QUrl::StripTrailingSlash);
    get(QUrl(host + u"/pks/lookup?op=get&options=mr&search=0x"_s + fingerprint), [done](const QByteArray &body, const QString &error) {
        if (!error.isEmpty() || !body.trimmed().startsWith("-----BEGIN PGP PUBLIC KEY BLOCK-----"))
            return done({}, tr("The key couldn\u2019t be fetched from the key server."));
        done(body, {});
    });
}

QStringList AurClient::warnings(const AurPackage &p, const QDateTime &now)
{
    QStringList w;
    if (p.maintainer.isEmpty())
        w << u"orphaned"_s;
    if (p.outOfDate.isValid())
        w << u"outofdate"_s;
    if (p.submitted.isValid() && p.submitted.daysTo(now) < 30)
        w << u"new"_s;
    if (p.votes < 10 && p.popularity < 0.1)
        w << u"unused"_s;
    return w;
}

} // namespace appstore
