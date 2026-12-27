// apps.conf matching, that keyd accepts every override, and the service on a private bus with a fake keyd.
#include "appmap.h"

#include <QDBusConnection>
#include <QDBusConnectionInterface>
#include <QDBusMessage>
#include <QFile>
#include <QProcess>
#include <QStandardPaths>
#include <QTemporaryDir>
#include <QTest>

using namespace Qt::StringLiterals;

class TestKeydApps : public QObject
{
    Q_OBJECT
    static QString read(const QString &path)
    {
        QFile f(path);
        return f.open(QIODevice::ReadOnly) ? QString::fromUtf8(f.readAll()) : QString();
    }
    const QString m_dir = QStringLiteral(SHELF_KEYD_DIR);
    AppMap m_map = AppMap::parse(read(m_dir + u"/apps.conf"_s));

private Q_SLOTS:
    void matching()
    {
        QCOMPARE(AppMap::normalised(u"org.kde.Konsole"_s), u"org-kde-konsole"_s);
        const auto has = [this](const char *app, const char *binding) {
            return m_map.bindingsFor(QString::fromLatin1(app)).contains(QString::fromLatin1(binding));
        };
        // Cmd+C must never reach a terminal as Ctrl+C (SIGINT)
        QVERIFY(has("org.shelf.terminal", "cmd.c = M-c"));
        for (const char *t : {"org.kde.konsole", "kitty", "Alacritty", "foot", "org.wezfurlong.wezterm", "com.mitchellh.ghostty"})
            QVERIFY2(has(t, "cmd.c = C-S-c"), t);
        QVERIFY(has("app.zen_browser.zen", "cmd.leftbrace = A-left"));
        QVERIFY(has("steam_app_730", "main.leftalt = layer(alt)"));
        QVERIFY(m_map.bindingsFor(u"org.gnome.Calculator"_s).isEmpty());
        QVERIFY(m_map.bindingsFor(QString()).isEmpty());
        QVERIFY(m_map.bindingsFor(u"*"_s).isEmpty());   // an id is never a pattern
    }

    // every key the cmd layer sends as Ctrl+letter comes back as Cmd in Shelf Terminal
    void terminalCoversTheCmdLayer()
    {
        const QStringList term = m_map.bindingsFor(u"org.shelf.terminal"_s);
        bool inCmd = false;
        int seen = 0;
        for (const QString &line : read(m_dir + u"/base.conf"_s).split(u'\n')) {
            if (line.startsWith(u'['))
                inCmd = line == u"[cmd:M]";
            const QString key = line.section(u" = "_s, 0, 0);
            if (!inCmd || line.section(u" = "_s, 1) != u"C-"_s + key)
                continue;
            ++seen;
            QVERIFY2(term.contains(u"cmd.%1 = M-%1"_s.arg(key)), qPrintable(key));
        }
        QVERIFY(seen > 20);
    }

    // physical Ctrl gets a chord of its own in Shelf's apps; what Cmd sends stays, and Terminal keeps Ctrl+A for the shell
    void emacsKeys()
    {
        for (const char *app : {"org.shelf.textedit", "org.shelf.settings", "org.shelf.finder", "org.shelf.shell"}) {
            const QStringList b = m_map.bindingsFor(QString::fromLatin1(app));
            QCOMPARE(b.size(), 11);
            for (const QString &line : b)
                QVERIFY2(line.startsWith(u"control.") && line.section(u'.', 1).front() == line.back() && line.contains(u" = C-A-M-"), qPrintable(line));
        }
        for (const char *app : {"org.shelf.terminal", "org.shelf.music", "app.zen_browser.zen", "kitty"})
            for (const QString &line : m_map.bindingsFor(QString::fromLatin1(app)))
                QVERIFY2(!line.startsWith(u"control."), qPrintable(line));
    }

    void keydAcceptsEveryOverride()
    {
        const QString keyd = QStandardPaths::findExecutable(u"keyd"_s);
        if (keyd.isEmpty())
            QSKIP("keyd not installed");
        QTemporaryDir tmp;
        QString conf = read(m_dir + u"/base.conf"_s);
        QMap<QString, QString> layers;   // one section per layer: keyd allows only so many
        for (const QString &b : m_map.allBindings())
            layers[b.section(u'.', 0, 0)] += b.section(u'.', 1) + u'\n';
        for (auto it = layers.cbegin(); it != layers.cend(); ++it)
            conf += u"\n["_s + it.key() + u"]\n"_s + it.value();
        QFile f(tmp.filePath(u"all.conf"_s));
        QVERIFY(f.open(QIODevice::WriteOnly));
        f.write(conf.toUtf8());
        f.close();
        QProcess p;
        p.setProcessChannelMode(QProcess::MergedChannels);
        p.start(keyd, {u"check"_s, f.fileName()});
        QVERIFY(p.waitForFinished());
        const QByteArray out = p.readAll();
        QVERIFY2(out.contains("No errors found") && !out.contains("WARNING"), out.constData());
    }

    void service()
    {
        if (qEnvironmentVariableIntValue("SHELF_PRIVATE_BUS") != 1)
            QSKIP("needs dbus-run-session");
        QTemporaryDir tmp;
        const QString log = tmp.filePath(u"log"_s), fake = tmp.filePath(u"keyd"_s);
        QFile f(fake);
        QVERIFY(f.open(QIODevice::WriteOnly));
        f.write("#!/bin/sh\nfor a in \"$@\"; do printf '%s;' \"$a\"; done >> '" + log.toUtf8() + "'\necho >> '" + log.toUtf8() + "'\n");
        f.close();
        f.setPermissions(QFile::ReadOwner | QFile::WriteOwner | QFile::ExeOwner);
        const QString address = qEnvironmentVariable("DBUS_SESSION_BUS_ADDRESS");
        QProcess daemon;
        QProcessEnvironment env = QProcessEnvironment::systemEnvironment();
        env.insert(u"DBUS_SYSTEM_BUS_ADDRESS"_s, address);
        env.insert(u"SHELF_KEYD_BIN"_s, fake);
        env.insert(u"SHELF_KEYD_APPS"_s, m_dir + u"/apps.conf"_s);
        daemon.setProcessEnvironment(env);
        daemon.start(QStringLiteral(SHELF_KEYD_APPD), {});
        auto bus = QDBusConnection::sessionBus();
        QTRY_VERIFY(bus.interface()->isServiceRegistered(u"org.shelf.KeydApps1"_s));
        const auto set = [](const QDBusConnection &c, const QString &app) {
            auto m = QDBusMessage::createMethodCall(u"org.shelf.KeydApps1"_s, u"/KeydApps1"_s, u"org.shelf.KeydApps1"_s, u"SetActiveApp"_s);
            m << app;
            return c.call(m).type() == QDBusMessage::ReplyMessage;
        };
        const auto lines = [&] { return read(log).split(u'\n', Qt::SkipEmptyParts); };
        {
            auto shell = QDBusConnection::connectToBus(address, u"shell"_s);
            QVERIFY(set(shell, u"org.shelf.terminal"_s));
            QCOMPARE(lines().size(), 1);
            QVERIFY(lines().last().startsWith(u"bind;reset;"));
            QVERIFY(lines().last().contains(u";cmd.c = M-c;"));
            QVERIFY(set(shell, u"org.shelf.terminal"_s));
            QCOMPARE(lines().size(), 1);   // unchanged: keyd isn't called again
            QVERIFY(set(shell, u"org.gnome.Calculator"_s));
            QCOMPARE(lines().last(), u"bind;reset;"_s);
            QVERIFY(set(shell, u"kitty"_s));
            QCOMPARE(lines().size(), 3);
        }
        QDBusConnection::disconnectFromBus(u"shell"_s);   // logout: the plain layout returns
        QTRY_COMPARE(lines().size(), 4);
        QCOMPARE(lines().last(), u"bind;reset;"_s);
        daemon.terminate();
        daemon.waitForFinished();
    }
};

QTEST_GUILESS_MAIN(TestKeydApps)
#include "tst_keydapps.moc"
