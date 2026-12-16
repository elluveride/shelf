// Portal request/response mapping (FileChooser, Access, AppChooser) and a real D-Bus round trip of the
// FileChooser adaptor on the test's own bus (CTest runs this under dbus-run-session).
#include <QDBusArgument>
#include <QDBusConnection>
#include <QDBusConnectionInterface>
#include <QDBusInterface>
#include <QDBusMetaType>
#include <QDBusPendingCallWatcher>
#include <QDBusReply>
#include <QSignalSpy>
#include <QStandardPaths>
#include <QTemporaryDir>
#include <QTest>

#include "dialogs.h"
#include "filechooser.h"
#include "filechooserrequest.h"
#include "panelrequest.h"
#include "portal.h"
#include "windowparent.h"

using namespace Qt::StringLiterals;
using FileChooser::Mode;

namespace
{
PortalFilter images() { return {u"Images"_s, {{0, u"*.png"_s}, {0, u"*.JPG"_s}, {1, u"image/webp"_s}}}; }
PortalFilter text() { return {u"Text"_s, {{1, u"text/plain"_s}}}; }
PortalFilter all() { return {u"All Files"_s, {{0, u"*"_s}}}; }

// Answers every panel at once with preset URLs (or cancels / waits), no windows.
class FakeHost : public PanelHost
{
public:
    QStringList answer;
    bool wait = false;
    QPointer<PanelRequest> last;
    QString lastParent;
    void showFilePanel(PanelRequest *request, const QString &parentWindow, bool) override
    {
        last = request;
        lastParent = parentWindow;
        if (wait)
            return;
        if (answer.isEmpty())
            request->cancel();
        else
            request->accept(answer);
    }
    QObject *showDialog(const QString &, const QVariantMap &, const QString &, bool) override { return nullptr; }
};
} // namespace

class TestPortal : public QObject
{
    Q_OBJECT
private Q_SLOTS:
    void initTestCase()
    {
        PortalTypes::registerTypes();
        // never write the developer's config (PanelRequest remembers folders in ~/.config/shelf/filepanel.conf)
        QVERIFY2(QStandardPaths::writableLocation(QStandardPaths::GenericConfigLocation).contains(u"test-home"_s),
                 "run through CTest (XDG_CONFIG_HOME points into the build tree)");
    }

    void parseOpen()
    {
        QVariantMap o;
        o[u"multiple"_s] = true;
        o[u"accept_label"_s] = u"_Import"_s;
        o[u"filters"_s] = QVariant::fromValue(PortalFilterList{images(), text()});
        o[u"current_filter"_s] = QVariant::fromValue(text());
        o[u"choices"_s] = QVariant::fromValue(PortalChoiceList{{u"enc"_s, u"Encoding"_s, {{u"a"_s, u"A"_s}, {u"b"_s, u"B"_s}}, u"b"_s}});
        o[u"current_folder"_s] = PortalTypes::pathBytes(u"/tmp/x/../y"_s);
        o[u"current_name"_s] = u"ignored for open"_s;
        const auto r = FileChooser::parse(Mode::Open, u"Pick"_s, o);
        QVERIFY(r.multiple);
        QVERIFY(!r.directory);
        QCOMPARE(r.title, u"Pick"_s);
        QCOMPARE(r.filters.size(), 2);
        QCOMPARE(r.currentFilter, 1);
        QCOMPARE(r.choices.size(), 1);
        QCOMPARE(r.currentFolder, QUrl::fromLocalFile(u"/tmp/y"_s));
        PanelRequest p(r, u"org.test.App"_s);
        QCOMPARE(p.acceptLabel(), u"Import"_s);   // GTK mnemonic stripped
        QCOMPARE(p.mode(), u"open"_s);
    }

    void parseDefaults()
    {
        auto r = FileChooser::parse(Mode::Open, {}, {});
        QCOMPARE(r.currentFilter, -1);
        QCOMPARE(FileChooser::defaultAcceptLabel(r), u"Open"_s);
        r = FileChooser::parse(Mode::Open, {}, {{u"directory"_s, true}});
        QCOMPARE(FileChooser::defaultAcceptLabel(r), u"Choose"_s);
        r = FileChooser::parse(Mode::Save, {}, {{u"filters"_s, QVariant::fromValue(PortalFilterList{images(), all()})}});
        QCOMPARE(r.currentFilter, 0);   // the first filter when none is current
        QCOMPARE(FileChooser::defaultAcceptLabel(r), u"Save"_s);
        // a current_filter outside the list becomes one
        r = FileChooser::parse(Mode::Open, {}, {{u"current_filter"_s, QVariant::fromValue(text())}});
        QCOMPARE(r.filters.size(), 1);
        QCOMPARE(r.currentFilter, 0);
    }

    void parseSave()
    {
        QVariantMap o;
        o[u"current_file"_s] = PortalTypes::pathBytes(u"/home/u/Pictures/cat.png"_s);
        auto r = FileChooser::parse(Mode::Save, {}, o);
        QCOMPARE(r.currentName, u"cat.png"_s);
        QCOMPARE(r.currentFolder, QUrl::fromLocalFile(u"/home/u/Pictures"_s));
        o[u"current_name"_s] = u"dog.png"_s;
        o[u"current_folder"_s] = PortalTypes::pathBytes(u"/srv"_s);
        r = FileChooser::parse(Mode::Save, {}, o);
        QCOMPARE(r.currentName, u"dog.png"_s);   // explicit name and folder win over current_file
        QCOMPARE(r.currentFolder, QUrl::fromLocalFile(u"/srv"_s));
        r = FileChooser::parse(Mode::SaveFiles, {}, {{u"files"_s, QVariant::fromValue(QList<QByteArray>{
            PortalTypes::pathBytes(u"a.txt"_s), PortalTypes::pathBytes(u"/abs/b.txt"_s)})}});
        QCOMPARE(r.files, (QStringList{u"a.txt"_s, u"b.txt"_s}));
        QCOMPARE(FileChooser::saveFilesUris(QUrl::fromLocalFile(u"/d"_s), r.files),
                 (QList<QUrl>{QUrl::fromLocalFile(u"/d/a.txt"_s), QUrl::fromLocalFile(u"/d/b.txt"_s)}));
    }

    void filters()
    {
        QVERIFY(FileChooser::filterMatches(images(), u"a.png"_s, {}));
        QVERIFY(FileChooser::filterMatches(images(), u"A.PNG"_s, {}));       // globs are case-insensitive
        QVERIFY(FileChooser::filterMatches(images(), u"b.jpg"_s, {}));
        QVERIFY(FileChooser::filterMatches(images(), u"c.webp"_s, u"image/webp"_s));
        QVERIFY(!FileChooser::filterMatches(images(), u"d.txt"_s, u"text/plain"_s));
        QVERIFY(FileChooser::filterMatches(text(), u"main.cpp"_s, u"text/x-c++src"_s));   // MIME inheritance
        QVERIFY(FileChooser::filterMatches(text(), u"notes.txt"_s, {}));                   // MIME from the name
        QVERIFY(!FileChooser::filterMatches(text(), u"x.png"_s, u"image/png"_s));
        QVERIFY(FileChooser::filterMatches({u"Pics"_s, {{1, u"image/*"_s}}}, u"x.gif"_s, u"image/gif"_s));
        QVERIFY(FileChooser::filterMatches(all(), u"anything"_s, {}));
        QVERIFY(FileChooser::filterMatches({u"empty"_s, {}}, u"anything"_s, {}));
    }

    void extensions()
    {
        QCOMPARE(FileChooser::filterExtension(images()), u"png"_s);
        QCOMPARE(FileChooser::filterExtension({u"JPEG"_s, {{0, u"*.JPEG"_s}}}), u"jpeg"_s);
        QCOMPARE(FileChooser::filterExtension({u"JPEG"_s, {{1, u"image/jpeg"_s}}}), u"jpg"_s);
        QCOMPARE(FileChooser::filterExtension(all()), QString());
        QCOMPARE(FileChooser::filterExtension({u"Pics"_s, {{1, u"image/*"_s}}}), QString());

        const PortalFilter jpg{u"JPEG"_s, {{0, u"*.jpg"_s}, {0, u"*.jpeg"_s}}};
        QCOMPARE(FileChooser::nameForFilter(u"photo.png"_s, jpg), u"photo.jpg"_s);
        QCOMPARE(FileChooser::nameForFilter(u"photo.jpeg"_s, jpg), u"photo.jpeg"_s);   // already accepted
        QCOMPARE(FileChooser::nameForFilter(u"photo"_s, jpg), u"photo.jpg"_s);
        QCOMPARE(FileChooser::nameForFilter(u"photo.png"_s, all()), u"photo.png"_s);
        QCOMPARE(FileChooser::nameForFilter(u"backup.tar.gz"_s, jpg), u"backup.jpg"_s);

        const PortalFilter pdf{u"PDF"_s, {{0, u"*.pdf"_s}}};
        QCOMPARE(FileChooser::finalSaveName(u"report"_s, &pdf), u"report.pdf"_s);
        QCOMPARE(FileChooser::finalSaveName(u" report. "_s, &pdf), u"report.pdf"_s);
        QCOMPARE(FileChooser::finalSaveName(u"report.txt"_s, &pdf), u"report.txt"_s);   // the user's own extension stays
        QCOMPARE(FileChooser::finalSaveName(u"report"_s, nullptr), u"report"_s);

        QCOMPARE(FileChooser::baseNameLength(u"Untitled.png"_s), 8);
        QCOMPARE(FileChooser::baseNameLength(u"backup.tar.gz"_s), 6);
        QCOMPARE(FileChooser::baseNameLength(u"README"_s), 6);
        QCOMPARE(FileChooser::baseNameLength(u".bashrc"_s), 7);
    }

    void results()
    {
        auto r = FileChooser::parse(Mode::Save, {}, {
            {u"filters"_s, QVariant::fromValue(PortalFilterList{images(), text()})},
            {u"choices"_s, QVariant::fromValue(PortalChoiceList{
                {u"enc"_s, u"Encoding"_s, {{u"a"_s, u"A"_s}, {u"b"_s, u"B"_s}}, u"b"_s},
                {u"strip"_s, u"Strip"_s, {}, u"true"_s},
                {u"other"_s, u"Other"_s, {{u"x"_s, u"X"_s}}, u"missing"_s}})}});
        QHash<QString, QString> picked{{u"enc"_s, u"a"_s}, {u"other"_s, u"bogus"_s}};
        const QVariantMap m = FileChooser::results(r, {QUrl::fromLocalFile(u"/tmp/a b.png"_s)}, picked, 1);
        QCOMPARE(m.value(u"uris"_s).toStringList(), QStringList{u"file:///tmp/a%20b.png"_s});
        const auto chosen = m.value(u"choices"_s).value<PortalChoiceOptionList>();
        QCOMPARE(chosen, (PortalChoiceOptionList{{u"enc"_s, u"a"_s}, {u"strip"_s, u"true"_s}, {u"other"_s, u"x"_s}}));
        QCOMPARE(m.value(u"current_filter"_s).value<PortalFilter>(), text());
        QCOMPARE(m.value(u"writable"_s).toBool(), true);
        const QVariantMap open = FileChooser::results(FileChooser::parse(Mode::Open, {}, {}), {}, {}, -1);
        QVERIFY(!open.contains(u"choices"_s));
        QVERIFY(!open.contains(u"current_filter"_s));
        QVERIFY(!open.contains(u"writable"_s));
    }

    void panelRules()
    {
        auto open = FileChooser::parse(Mode::Open, {}, {{u"filters"_s, QVariant::fromValue(PortalFilterList{images(), all()})}});
        PanelRequest p(open, u"org.test.App"_s);
        QVERIFY(p.allows(u"a.png"_s, u"image/png"_s, false));
        QVERIFY(!p.allows(u"a.txt"_s, u"text/plain"_s, false));
        QVERIFY(!p.allows(u"Folder"_s, u"inode/directory"_s, true));   // folders open, they aren't chosen
        p.setFilterIndex(1);
        QVERIFY(p.allows(u"a.txt"_s, u"text/plain"_s, false));
        PanelRequest dir(FileChooser::parse(Mode::Open, {}, {{u"directory"_s, true}}), {});
        QVERIFY(dir.allows(u"Folder"_s, {}, true));
        QVERIFY(!dir.allows(u"a.png"_s, {}, false));
        PanelRequest save(FileChooser::parse(Mode::Save, {}, {{u"filters"_s, QVariant::fromValue(PortalFilterList{images()})}}), {});
        QVERIFY(!save.allows(u"a.png"_s, {}, false));   // Save panels show files dimmed
        QCOMPARE(save.finalName(u"shot"_s), u"shot.png"_s);
        QCOMPARE(save.nameForFilter(u"shot.txt"_s, 0), u"shot.png"_s);
    }

    void panelAcceptRemembers()
    {
        QTemporaryDir dir;
        auto r = FileChooser::parse(Mode::SaveFiles, {}, {{u"files"_s, QVariant::fromValue(QList<QByteArray>{PortalTypes::pathBytes(u"x.txt"_s)})}});
        PanelRequest p(r, u"org.test.Remember"_s);
        QSignalSpy done(&p, &PanelRequest::done);
        p.accept({QUrl::fromLocalFile(dir.path()).toString()});
        QCOMPARE(done.count(), 1);
        QCOMPARE(done.at(0).at(0).toUInt(), 0u);
        QCOMPARE(done.at(0).at(1).toMap().value(u"uris"_s).toStringList(),
                 QStringList{QUrl::fromLocalFile(dir.path() + u"/x.txt"_s).toString()});
        QCOMPARE(PanelRequest::rememberedFolder(u"org.test.Remember"_s), QUrl::fromLocalFile(dir.path()).toString());
        PanelRequest again(FileChooser::parse(Mode::Open, {}, {}), u"org.test.Remember"_s);
        QCOMPARE(again.startFolder(), QUrl::fromLocalFile(dir.path()).toString());   // the app's last folder
        p.cancel();
        QCOMPARE(done.count(), 1);   // answered once
    }

    void parentHandles()
    {
        QCOMPARE(WindowParent::parse(u"wayland:abc-123"_s), (QPair<QString, QString>{u"wayland"_s, u"abc-123"_s}));
        QCOMPARE(WindowParent::parse(u"x11:4a00007"_s), (QPair<QString, QString>{u"x11"_s, u"4a00007"_s}));
        QCOMPARE(WindowParent::parse(QString()), (QPair<QString, QString>{}));
        QCOMPARE(WindowParent::parse(u"wayland:"_s), (QPair<QString, QString>{}));
        QCOMPARE(WindowParent::parse(u"mir:1"_s), (QPair<QString, QString>{}));
    }

    void accessMapping()
    {
        const QVariantMap props = Dialogs::accessProps(u"org.test.App"_s, u"Allow?"_s, u"Sub"_s, u"Body"_s, {
            {u"grant_label"_s, u"Share"_s},
            {u"choices"_s, QVariant::fromValue(PortalChoiceList{{u"remember"_s, u"Remember"_s, {}, u"true"_s},
                                                                {u"mode"_s, u"Mode"_s, {{u"a"_s, u"A"_s}, {u"b"_s, u"B"_s}}, u"b"_s}})}});
        QCOMPARE(props.value(u"accessTitle"_s).toString(), u"Allow?"_s);
        QCOMPARE(props.value(u"grantLabel"_s).toString(), u"Share"_s);
        const QVariantList choices = props.value(u"choices"_s).toList();
        QCOMPARE(choices.size(), 2);
        QCOMPARE(choices.at(0).toMap().value(u"checkbox"_s).toBool(), true);
        QCOMPARE(choices.at(0).toMap().value(u"value"_s).toString(), u"true"_s);
        QCOMPARE(choices.at(1).toMap().value(u"value"_s).toString(), u"b"_s);
        const QVariantMap res = Dialogs::accessResults({{u"choices"_s, QVariantList{QVariantList{u"remember"_s, u"false"_s}}}});
        QCOMPARE(res.value(u"choices"_s).value<PortalChoiceOptionList>(), (PortalChoiceOptionList{{u"remember"_s, u"false"_s}}));

        const QVariantMap chooser = Dialogs::appChooserProps({}, {u"org.unknown.Thing"_s, u"org.other.App"_s},
                                                             {{u"last_choice"_s, u"org.other.App"_s},
                                                              {u"uri"_s, u"file:///tmp/report.pdf"_s},
                                                              {u"content_type"_s, u"application/pdf"_s}});
        QCOMPARE(chooser.value(u"selectedId"_s).toString(), u"org.other.App"_s);
        QCOMPARE(chooser.value(u"fileName"_s).toString(), u"report.pdf"_s);
        QCOMPARE(chooser.value(u"apps"_s).toList().size(), 2);
        QCOMPARE(chooser.value(u"apps"_s).toList().at(0).toMap().value(u"name"_s).toString(), u"Thing"_s);
        QVERIFY(!chooser.value(u"contentDescription"_s).toString().isEmpty());
    }

    // The adaptor over a real bus: the options arrive as QDBusArguments and the reply must be (u, a{sv}).
    void dbusRoundTrip()
    {
        auto bus = QDBusConnection::sessionBus();
        if (!bus.isConnected())
            QSKIP("no D-Bus session bus (CTest runs this under dbus-run-session)");
        FakeHost host;
        QObject root;
        new FileChooserPortal(&root, &host);
        const QString path = u"/org/shelf/test/portal"_s;
        QVERIFY(bus.registerObject(path, &root, QDBusConnection::ExportAdaptors));
        // a second connection plays xdg-desktop-portal (a connection can't block on calls to itself)
        auto client = QDBusConnection::connectToBus(QDBusConnection::SessionBus, u"tst-portal-client"_s);
        QVERIFY(client.isConnected());
        const QString service = bus.baseService();

        QVariantMap o;
        o[u"filters"_s] = QVariant::fromValue(PortalFilterList{images(), text()});
        o[u"current_filter"_s] = QVariant::fromValue(images());
        o[u"choices"_s] = QVariant::fromValue(PortalChoiceList{{u"strip"_s, u"Strip"_s, {}, u"false"_s}});
        o[u"current_folder"_s] = PortalTypes::pathBytes(u"/tmp"_s);
        host.answer = {u"file:///tmp/a.png"_s};
        // both ends live in this thread: call asynchronously and spin the event loop until the reply arrives
        // (plain messages: QDBusInterface would introspect synchronously, i.e. block on ourselves)
        auto call = [&](const QString &method, const QList<QVariant> &args) {
            QDBusMessage m = QDBusMessage::createMethodCall(service, path, u"org.freedesktop.impl.portal.FileChooser"_s, method);
            m.setArguments(args);
            QDBusPendingCall pc = client.asyncCall(m, 5000);
            QDBusPendingCallWatcher w(pc);
            QSignalSpy spy(&w, &QDBusPendingCallWatcher::finished);
            if (!pc.isFinished())
                spy.wait(5000);
            return pc.reply();
        };
        QDBusMessage reply = call(u"OpenFile"_s, { QVariant::fromValue(QDBusObjectPath(u"/org/shelf/test/request/1"_s)),
                                        u"org.test.App"_s, u"wayland:handle-1"_s, u"Open Image"_s, o});
        QCOMPARE(reply.type(), QDBusMessage::ReplyMessage);
        QCOMPARE(reply.signature(), u"ua{sv}"_s);
        QCOMPARE(reply.arguments().at(0).toUInt(), 0u);
        const QVariantMap results = qdbus_cast<QVariantMap>(reply.arguments().at(1));
        QCOMPARE(results.value(u"uris"_s).toStringList(), QStringList{u"file:///tmp/a.png"_s});
        QCOMPARE(PortalTypes::value<PortalFilter>(results.value(u"current_filter"_s)), images());
        QCOMPARE(PortalTypes::value<PortalChoiceOptionList>(results.value(u"choices"_s)),
                 (PortalChoiceOptionList{{u"strip"_s, u"false"_s}}));
        QCOMPARE(host.lastParent, u"wayland:handle-1"_s);

        host.answer.clear();   // Cancel
        reply = call(u"SaveFile"_s, {QVariant::fromValue(QDBusObjectPath(u"/org/shelf/test/request/2"_s)),
                           u"org.test.App"_s, QString(), u"Save"_s, QVariantMap{{u"current_name"_s, u"x.png"_s}}});
        QCOMPARE(reply.arguments().at(0).toUInt(), 1u);

        // SaveFiles with aay, answered with the folder
        host.answer = {u"file:///srv/out"_s};
        reply = call(u"SaveFiles"_s, {QVariant::fromValue(QDBusObjectPath(u"/org/shelf/test/request/3"_s)),
                           u"org.test.App"_s, QString(), u"Save"_s,
                           QVariantMap{{u"files"_s, QVariant::fromValue(QList<QByteArray>{PortalTypes::pathBytes(u"1.jpg"_s),
                                                                                          PortalTypes::pathBytes(u"2.jpg"_s)})}}});
        QCOMPARE(reply.arguments().at(0).toUInt(), 0u);
        QCOMPARE(qdbus_cast<QVariantMap>(reply.arguments().at(1)).value(u"uris"_s).toStringList(),
                 (QStringList{u"file:///srv/out/1.jpg"_s, u"file:///srv/out/2.jpg"_s}));

        // The app gives up: Request.Close on the handle ends the call with response 2
        host.wait = true;
        const QString handle = u"/org/shelf/test/request/4"_s;
        QDBusMessage open = QDBusMessage::createMethodCall(service, path, u"org.freedesktop.impl.portal.FileChooser"_s, u"OpenFile"_s);
        open.setArguments({QVariant::fromValue(QDBusObjectPath(handle)), u"org.test.App"_s, QString(), u"Open"_s, QVariantMap{}});
        QDBusPendingCall pending = client.asyncCall(open, 5000);
        QTRY_VERIFY(host.last && host.last->request().title == u"Open"_s);
        client.asyncCall(QDBusMessage::createMethodCall(service, handle, u"org.freedesktop.impl.portal.Request"_s, u"Close"_s));
        QTRY_VERIFY(pending.isFinished());
        QVERIFY2(!pending.isError(), qPrintable(pending.error().message()));
        QCOMPARE(pending.reply().arguments().at(0).toUInt(), 2u);
        bus.unregisterObject(path);
    }
};

QTEST_GUILESS_MAIN(TestPortal)
#include "tst_portal.moc"
