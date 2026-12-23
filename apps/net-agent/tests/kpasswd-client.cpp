// Test helper: one KIO password call through KIO's real KPasswdServerClient (what smb/sftp/webdav workers use),
// printed as JSON (the password included: it only ever sees test values on a private bus).
//   kpasswd-client check <url> [user]
//   kpasswd-client query <url> [user] [error message]
//   kpasswd-client remove <host> <protocol> <user>
#include <KIO/AuthInfo>
#include <KPasswdServerClient>
#include <QCoreApplication>
#include <QJsonDocument>
#include <QJsonObject>
#include <QUrl>
#include <cstdio>

int main(int argc, char *argv[])
{
    QCoreApplication app(argc, argv);
    const QStringList a = app.arguments().mid(1);
    if (a.size() < 2)
        return 2;
    KPasswdServerClient client;
    if (a[0] == QLatin1String("remove")) {
        client.removeAuthInfo(a.value(1), a.value(2), a.value(3));
        std::printf("{}\n");
        return 0;
    }
    KIO::AuthInfo info;
    info.url = QUrl(a[1]);
    info.username = a.value(2);
    QJsonObject out;
    if (a[0] == QLatin1String("check")) {
        out[QStringLiteral("found")] = client.checkAuthInfo(&info, 0, 0);
    } else {
        out[QStringLiteral("result")] = client.queryAuthInfo(&info, a.value(3), 0, 0);
    }
    out[QStringLiteral("user")] = info.username;
    out[QStringLiteral("password")] = info.password;
    out[QStringLiteral("keep")] = info.keepPassword;
    out[QStringLiteral("modified")] = info.isModified();
    std::printf("%s\n", QJsonDocument(out).toJson(QJsonDocument::Compact).constData());
    return 0;
}
