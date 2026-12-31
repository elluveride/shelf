// The AUR's web interface (aur.archlinux.org/rpc/v5). Names that aren't package names are dropped here, so nothing further on has to
// expect them; every other text is somebody else's and is only ever shown as plain text.
#pragma once

#include <QDateTime>
#include <QNetworkAccessManager>
#include <QObject>
#include <QStringList>
#include <QUrl>
#include <functional>

namespace appstore
{

struct AurPackage {
    QString name, base, version, description, url, maintainer;   // no maintainer: orphaned
    QStringList licenses, depends;
    int votes = 0;
    double popularity = 0;
    QDateTime submitted, modified, outOfDate;                    // outOfDate: when somebody flagged it
};

class AurClient : public QObject
{
    Q_OBJECT
public:
    using Answer = std::function<void(const QList<AurPackage> &packages, const QString &error)>;
    explicit AurClient(QObject *parent = nullptr);

    static QUrl server();                 // SHELF_APPSTORE_AUR: a stand-in on this computer (tests)
    static bool offline();                // tests without a stand-in never reach the real one
    void search(const QString &text, Answer done);
    void providers(const QString &name, Answer done);
    void info(const QStringList &names, Answer done);
    // An author's public key, only ever after the user agreed
    void key(const QString &fingerprint, std::function<void(const QByteArray &armored, const QString &error)> done);

    static QList<AurPackage> parse(const QByteArray &json, QString *error);
    // What a careful user would want to know first: {"orphaned", "outofdate", "new", "unused"}
    static QStringList warnings(const AurPackage &p, const QDateTime &now = QDateTime::currentDateTimeUtc());

private:
    void get(const QUrl &url, std::function<void(const QByteArray &body, const QString &error)> done);
    void rpc(const QString &path, Answer done);
    QNetworkAccessManager m_net;
};

} // namespace appstore
