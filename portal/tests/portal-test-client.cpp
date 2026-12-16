// A stand-in app for portal tests: a plain window that asks for a file through Qt's xdg-desktop-portal platform
// theme (QT_QPA_PLATFORMTHEME=xdgdesktopportal), i.e. the same path Flatpak/Qt/GTK apps take: the app exports its
// window over xdg-foreign, calls org.freedesktop.portal.FileChooser, and the Shelf backend answers.
//   portal-test-client open|open-multiple|folder|save|account|openuri|screenshot|pickcolor [--delay ms]
// The last four call the portal over D-Bus and stay connected until its Response (the frontend closes a request
// whose caller left, so a one-shot `gdbus call` would close the dialog right away).
// Prints "selected: <files>" (or "cancelled") and quits.
#include <QApplication>
#include <QDBusConnection>
#include <QDBusMessage>
#include <QDBusObjectPath>
#include <QDBusReply>
#include <QFileDialog>
#include <QLabel>
#include <QTimer>
#include <QVBoxLayout>
#include <cstdio>

class Receiver : public QObject
{
    Q_OBJECT
public Q_SLOTS:
    void response(uint r, const QVariantMap &results)
    {
        std::fprintf(stdout, "response %u %s\n", r, qPrintable(QStringList(results.keys()).join(u',')));
        for (auto it = results.cbegin(); it != results.cend(); ++it)
            std::fprintf(stdout, "  %s = %s\n", qPrintable(it.key()), qPrintable(it.value().toString()));
        std::fflush(stdout);
        QTimer::singleShot(0, qApp, &QApplication::quit);
    }
};

int main(int argc, char *argv[])
{
    QApplication app(argc, argv);
    QApplication::setApplicationName(QStringLiteral("portal-test-client"));
    QApplication::setDesktopFileName(QStringLiteral("org.shelf.portaltest"));
    const QString mode = argc > 1 ? QString::fromLocal8Bit(argv[1]) : QStringLiteral("open");
    int delay = 1500;
    for (int i = 2; i + 1 < argc; ++i)
        if (qstrcmp(argv[i], "--delay") == 0)
            delay = QString::fromLocal8Bit(argv[i + 1]).toInt();

    QWidget w;
    w.setWindowTitle(QStringLiteral("Untitled \u2014 TextEdit"));
    auto *l = new QVBoxLayout(&w);
    l->addWidget(new QLabel(QStringLiteral("Portal test app: the panel should sit on this window")));
    w.resize(900, 560);
    w.show();

    // portal requests other than files: call, then wait for org.freedesktop.portal.Request.Response
    auto request = [&](const QString &iface, const QString &method, const QVariantList &args) {
        auto bus = QDBusConnection::sessionBus();
        QDBusMessage m = QDBusMessage::createMethodCall(QStringLiteral("org.freedesktop.portal.Desktop"),
                                                        QStringLiteral("/org/freedesktop/portal/desktop"), iface, method);
        m.setArguments(args);
        const QDBusReply<QDBusObjectPath> handle = bus.call(m);
        if (!handle.isValid()) {
            std::fprintf(stdout, "error: %s\n", qPrintable(handle.error().message()));
            std::fflush(stdout);
            QTimer::singleShot(0, &app, &QApplication::quit);
            return;
        }
        auto *rcv = new Receiver;
        bus.connect(QString(), handle.value().path(), QStringLiteral("org.freedesktop.portal.Request"), QStringLiteral("Response"),
                    rcv, SLOT(response(uint, QVariantMap)));
    };
    const QString parent;   // (no xdg-foreign export for these: centred dialogs)
    if (mode == QLatin1String("account") || mode == QLatin1String("openuri") || mode == QLatin1String("screenshot")
        || mode == QLatin1String("pickcolor")) {
        QTimer::singleShot(delay, &w, [&, mode] {
            if (mode == QLatin1String("account"))
                request(QStringLiteral("org.freedesktop.portal.Account"), QStringLiteral("GetUserInformation"),
                        {parent, QVariantMap{{QStringLiteral("reason"), QStringLiteral("Your name is shown on documents you share.")}}});
            else if (mode == QLatin1String("openuri"))
                request(QStringLiteral("org.freedesktop.portal.OpenURI"), QStringLiteral("OpenURI"),
                        {parent, QStringLiteral("https://example.org/report"), QVariantMap{{QStringLiteral("ask"), true}}});
            else if (mode == QLatin1String("screenshot"))
                request(QStringLiteral("org.freedesktop.portal.Screenshot"), QStringLiteral("Screenshot"),
                        {parent, QVariantMap{{QStringLiteral("interactive"), qEnvironmentVariableIntValue("PORTAL_TEST_INTERACTIVE") == 1}}});
            else
                request(QStringLiteral("org.freedesktop.portal.Screenshot"), QStringLiteral("PickColor"), {parent, QVariantMap{}});
        });
        return app.exec();
    }

    QTimer::singleShot(delay, &w, [&] {
        QStringList files;
        const QString dir = qEnvironmentVariable("PORTAL_TEST_DIR");   // start folder (current_folder)
        const QString filters = QStringLiteral("Images (*.png *.jpg);;Text (*.txt);;All Files (*)");
        if (mode == QLatin1String("save")) {
            const QString f = QFileDialog::getSaveFileName(&w, QStringLiteral("Export"),
                                                         (dir.isEmpty() ? QString() : dir + u'/') + qEnvironmentVariable("PORTAL_TEST_NAME", QStringLiteral("Untitled.png")), filters);
            if (!f.isEmpty())
                files << f;
        } else if (mode == QLatin1String("folder")) {
            const QString f = QFileDialog::getExistingDirectory(&w, QStringLiteral("Choose a Folder"), dir);
            if (!f.isEmpty())
                files << f;
        } else if (mode == QLatin1String("open-multiple")) {
            files = QFileDialog::getOpenFileNames(&w, QStringLiteral("Open"), dir, filters);
        } else {
            const QString f = QFileDialog::getOpenFileName(&w, QStringLiteral("Open"), dir, filters);
            if (!f.isEmpty())
                files << f;
        }
        std::fprintf(stdout, files.isEmpty() ? "cancelled\n" : "selected: %s\n", qPrintable(files.join(u' ')));
        std::fflush(stdout);
        QTimer::singleShot(0, &app, &QApplication::quit);
    });
    return app.exec();
}

#include "portal-test-client.moc"
