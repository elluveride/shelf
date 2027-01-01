// Looks at packages of the real AUR and builds nothing: every review is declined, every question answered with no.
//   XDG_CACHE_HOME=<dir> XDG_DATA_HOME=<dir> aurlook <package>...
#include <QCoreApplication>
#include <QElapsedTimer>
#include <QTextStream>

#include "aurbackend.h"

int main(int argc, char **argv)
{
    QCoreApplication app(argc, argv);
    QStringList left = app.arguments().mid(1);
    if (left.isEmpty() || !qEnvironmentVariableIsSet("XDG_CACHE_HOME") || !qEnvironmentVariableIsSet("XDG_DATA_HOME"))
        return 2;   // never in the store's own folders
    QTextStream out(stdout);
    QElapsedTimer t;
    appstore::AurBackend b;
    using B = appstore::AurBackend;
    const auto next = [&] { t.start(); b.start(B::Operation::Install, left.constFirst(), left.constFirst(), {}); };
    QObject::connect(&b, &B::question, &app, [&](const QString &id, const QVariantMap &q) {
        out << "ASK " << q.value(QStringLiteral("title")).toString() << " | " << q.value(QStringLiteral("info")).toString() << Qt::endl;
        b.answer(id, false);
    });
    QObject::connect(&b, &B::review, &app, [&](const QString &id, const QVariantMap &r) {
        if (r.isEmpty())
            return;
        out << "REVIEW " << id << " after " << t.elapsed() << " ms; from Arch: " << r.value(QStringLiteral("repo")).toStringList().join(u' ') << Qt::endl;
        for (const QVariant &v : r.value(QStringLiteral("bases")).toList()) {
            const QVariantMap base = v.toMap();
            out << "  " << base.value(QStringLiteral("base")).toString() << ' ' << base.value(QStringLiteral("version")).toString() << " by "
                << base.value(QStringLiteral("maintainer")).toString() << " [" << base.value(QStringLiteral("warnings")).toStringList().join(u' ') << "]:";
            for (const QVariant &f : base.value(QStringLiteral("files")).toList())
                out << ' ' << f.toMap().value(QStringLiteral("name")).toString() << '(' << f.toMap().value(QStringLiteral("lines")).toStringList().size() << ')';
            out << Qt::endl;
        }
        QMetaObject::invokeMethod(&b, [&b, id] { b.consent(id, false); }, Qt::QueuedConnection);
    });
    QObject::connect(&b, &B::finished, &app, [&](const QString &id, bool ok, const QString &error) {
        out << (ok ? "OK " : "NO ") << id << ' ' << error << Qt::endl;
        left.removeFirst();
        left.isEmpty() ? app.exit(0) : next();
    });
    QMetaObject::invokeMethod(&app, next, Qt::QueuedConnection);
    return app.exec();
}
