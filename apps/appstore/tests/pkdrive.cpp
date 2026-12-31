// The App Store's PackageKit backend on the command line, for tools/dev/packagekit (the real daemon in a sandbox):
//   pkdrive install|remove <package> <repo> yes|no      pkdrive system - - yes|no      pkdrive files <a,b> - yes
#include <QCoreApplication>
#include <QTextStream>

#include "packagekitbackend.h"

int main(int argc, char **argv)
{
    QCoreApplication app(argc, argv);
    const QStringList a = app.arguments();
    if (a.size() != 5 || qEnvironmentVariable("DBUS_SYSTEM_BUS_ADDRESS") != QLatin1String("unix:path=/run/bus"))
        return 2;   // only inside the sandbox
    QTextStream out(stdout);
    using B = appstore::PackageKitBackend;
    B b;
    QObject::connect(&b, &B::question, &b, [&](const QString &id, const QVariantMap &q) {
        out << "ASK " << q.value(QStringLiteral("title")).toString() << " | " << q.value(QStringLiteral("info")).toString() << Qt::endl;
        b.answer(id, a[4] == QLatin1String("yes"));
    });
    QObject::connect(&b, &B::finished, &app, [&](const QString &, bool ok, const QString &error) {
        out << (ok ? "OK" : "NO") << " " << error << Qt::endl;
        app.exit(0);
    });
    if (a[1] == QLatin1String("files")) {
        b.installFiles(QStringLiteral("files"), a[2].split(u','));
        return app.exec();
    }
    const bool system = a[1] == QLatin1String("system");
    b.start(a[1] == QLatin1String("remove") ? B::Operation::Uninstall : system ? B::Operation::Update : B::Operation::Install,
            system ? B::kSystem : a[2], system ? QString() : a[2], a[3]);
    return app.exec();
}
