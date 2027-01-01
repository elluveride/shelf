// The words of docs/phone.md against tests/vectors.json, which the made-up phone and the Android app read as well
#include <QBuffer>
#include <QDir>
#include <QFile>
#include <QJsonArray>
#include <QJsonDocument>
#include <QImage>
#include <QtEndian>
#include <QTemporaryDir>
#include <QTest>

#include "identity.h"
#include "link.h"
#include "notes.h"
#include "protocol.h"
#include "video.h"

using namespace Qt::StringLiterals;

class TestPhoneProtocol : public QObject
{
    Q_OBJECT
    QJsonObject m_v;
    static QByteArray hex(const QJsonValue &v) { return QByteArray::fromHex(v.toString().toLatin1()); }

private Q_SLOTS:
    void initTestCase()
    {
        QFile f(QStringLiteral(VECTORS));
        QVERIFY(f.open(QIODevice::ReadOnly));
        m_v = QJsonDocument::fromJson(f.readAll()).object();
        // a kind of vector nobody here looks at would pass silently
        const QStringList known = {u"$comment"_s, u"pairing"_s, u"links"_s, u"frames"_s, u"messages"_s, u"smsParts"_s, u"heads"_s, u"headSizes"_s, u"names"_s, u"pages"_s, u"transfers"_s /* test_link.py */, u"films"_s};
        for (const QString &k : m_v.keys())
            QVERIFY2(known.contains(k), qPrintable(k));
    }
    void pairing()
    {
        const QJsonObject p = m_v[u"pairing"].toObject();
        const QByteArray pc = hex(p[u"pc"]), ph = hex(p[u"phone"]), secret = hex(p[u"secret"]), a = hex(p[u"noncePc"]), b = hex(p[u"noncePhone"]);
        QCOMPARE(phone::text64(phone::proof(secret, "phone", pc, ph)), p[u"proofPhone"].toString());
        QCOMPARE(phone::text64(phone::proof(secret, "pc", pc, ph)), p[u"proofPc"].toString());
        QCOMPARE(phone::text64(phone::commitment(a, pc, ph)), p[u"commit"].toString());
        QCOMPARE(phone::code(pc, ph, a, b), p[u"code"].toString());
    }
    void links()
    {
        for (const QJsonValue l : m_v[u"links"].toArray()) {
            const auto got = phone::readLink(l[u"text"].toString());
            QCOMPARE(got.has_value(), !l[u"port"].isUndefined());
            if (got) {
                QCOMPARE(got->port, l[u"port"].toInt());
                QCOMPARE(phone::linkText(*got), l[u"text"].toString());
            }
        }
    }
    void frames()
    {
        for (const QJsonValue f : m_v[u"frames"].toArray()) {
            QByteArray in = hex(f[u"hex"]);
            const phone::Taken t = phone::takeFrame(in, f[u"limit"].toInt());
            const QString needs = f[u"needs"].toString();
            QCOMPARE(int(t.what), int(needs == u"more" ? phone::Taken::Nothing : needs == u"end" ? phone::Taken::Broken : phone::Taken::Frame));
            if (needs.isEmpty()) {
                QCOMPARE(int(t.kind), f[u"kind"].toInt());
                QCOMPARE(t.payload, hex(f[u"payload"]));
                QVERIFY(in.isEmpty());
            }
        }
    }
    void messages()
    {
        int n = 0;
        for (const QJsonValue m : m_v[u"messages"].toArray()) {
            const auto got = phone::check(m[u"side"] == u"pc"_s ? phone::Side::Pc : phone::Side::Phone, hex(m[u"hex"]));
            const QString want = m[u"result"].toString(), have = got.result == phone::Checked::Ok ? u"ok"_s : got.result == phone::Checked::Bad ? u"bad"_s : u"unknown"_s;
            QVERIFY2(have == want, hex(m[u"hex"]).first(std::min<qsizetype>(200, hex(m[u"hex"]).size())).constData());
            if (want == u"ok") {
                QJsonObject o = got.fields;
                o[u"t"_s] = got.name;
                QCOMPARE(o, m[u"message"].toObject());
            }
            ++n;
        }
        QVERIFY(n > 40);
    }
    void smsParts()
    {
        for (const QJsonValue p : m_v[u"smsParts"].toArray())
            QCOMPARE(phone::smsParts(p[u"text"].toString()), p[u"parts"].toInt());
    }
    void names()
    {
        QVERIFY(!m_v[u"names"].toArray().isEmpty());
        for (const QJsonValue n : m_v[u"names"].toArray())
            QCOMPARE(phone::safeName(n[u"in"].toString()), n[u"out"].toString());
        QCOMPARE(phone::safeName(QString(QChar(0xd800)) + u"a.txt"_s), u"a.txt"_s);   // half a pair
    }
    void pages()
    {
        QVERIFY(!m_v[u"pages"].toArray().isEmpty());
        for (const QJsonValue p : m_v[u"pages"].toArray())
            QVERIFY2(phone::goodPage(p[u"url"].toString()) == p[u"ok"].toBool(), qPrintable(p[u"url"].toString()));
    }
    void heads()
    {
        QVERIFY(!m_v[u"heads"].toArray().isEmpty());
        for (const QJsonValue h : m_v[u"heads"].toArray()) {
            const QByteArray in = hex(h[u"payload"]);
            QByteArrayView data;
            const QJsonObject want = h[u"head"].toObject();
            if (h[u"kind"].toInt() == phone::FileFrame) {
                const auto got = phone::takeFileHead(in, data);
                QCOMPARE(got.has_value(), !want.isEmpty());
                if (got) {
                    QCOMPARE(data.toByteArray(), hex(h[u"data"]));
                    QCOMPARE(double(got->offer), want[u"offer"].toDouble());
                    QCOMPARE(int(got->file), want[u"file"].toInt());
                    QCOMPARE(double(got->at), want[u"at"].toDouble());
                    QCOMPARE(phone::fileFrame(*got, data).sliced(5), in);
                }
            } else {
                const auto got = phone::takeVideoHead(in, data);
                QCOMPARE(got.has_value(), !want.isEmpty());
                if (got) {
                    QCOMPARE(data.toByteArray(), hex(h[u"data"]));
                    QCOMPARE(double(got->video), want[u"video"].toDouble());
                    QCOMPARE(double(got->picture), want[u"picture"].toDouble());
                    QCOMPARE(int(got->flags), want[u"flags"].toInt());
                    QCOMPARE(double(got->ms), want[u"ms"].toDouble());
                }
            }
        }
    }
    void films()   // pictures before a decoder sees them
    {
        const QJsonArray all = m_v[u"films"].toArray();
        QVERIFY(all.size() > 5);
        for (const QJsonValue f : all) {
            PictureIn in;
            in.start(quint32(f[u"video"].toInt()));
            const QJsonArray pieces = f[u"pieces"].toArray(), gives = f[u"gives"].toArray();
            bool bad = false;
            for (int i = 0; i < pieces.size() && !bad; ++i) {
                QByteArray p(13, '\0');
                qToBigEndian(quint32(pieces[i][0].toInt()), p.data());
                qToBigEndian(quint32(pieces[i][1].toInt()), p.data() + 4);
                p[8] = char(pieces[i][2].toInt());
                PictureIn::Picture out;
                bad = !in.data(p + QByteArray(pieces[i][3].toInt(), 'v'), &out);
                QCOMPARE(bad, i >= gives.size());
                if (!bad) {
                    QCOMPARE(out.whole, !gives[i].isNull());
                    QCOMPARE(int(out.data.size()), gives[i].toInt());
                }
            }
            QVERIFY2(bad == f[u"bad"].toBool(), qPrintable(f[u"about"].toString()));
        }
    }
    void noise()   // whatever comes in, the answer is ok, unknown or bad, never a crash
    {
        const QByteArray good = R"({"t":"note","key":"k","pkg":"p","app":"A","title":"T","text":"x","when":1,"reply":true})";
        for (int i = 0; i < 20000; ++i) {
            QByteArray b = good;
            const QByteArray r = phone::random(6);
            for (int k = 0; k < 3; ++k)
                b[quint8(r[k]) % b.size()] = r[k + 3];
            phone::check(phone::Side::Phone, b);
            QByteArray buffer = r + b;
            phone::takeFrame(buffer, 2048);
        }
        QCOMPARE(int(phone::check(phone::Side::Phone, QByteArray(400000, '[')).result), int(phone::Checked::Bad));
    }
    void identity()
    {
        QTemporaryDir dir;
        const QString folder = dir.path() + u"/phone"_s;
        Identity a(folder);
        QVERIFY(a.load());
        QVERIFY(!a.paired());
        QCOMPARE(QFile::permissions(folder + u"/pc.pem"_s) & 0x0fff, QFile::Permissions(QFile::ReadOwner | QFile::WriteOwner | QFile::ReadUser | QFile::WriteUser) & 0x0fff);
        QVERIFY(a.pair(QByteArray(32, 'x'), u"S23"_s));
        QVERIFY(QFile::setPermissions(folder + u"/pc.pem"_s, QFile::ReadOwner | QFile::WriteOwner | QFile::ReadGroup | QFile::ReadOther));
        Identity b(folder);
        QVERIFY(b.load());
        QVERIFY(!(QFile::permissions(folder + u"/pc.pem"_s) & (QFile::ReadGroup | QFile::ReadOther)));
        QCOMPARE(b.hash(), a.hash());
        QCOMPARE(b.phone(), QByteArray(32, 'x'));
        QVERIFY(b.unpair());
        Identity c(folder);
        QVERIFY(c.load());
        QVERIFY(!c.paired());
        // a new key knows no phone
        QVERIFY(c.pair(QByteArray(32, 'x'), u"S23"_s));
        QFile::remove(folder + u"/pc.pem"_s);
        Identity d(folder);
        QVERIFY(d.load());
        QVERIFY(!d.paired());
        QVERIFY(d.hash() != a.hash());
    }
    void homeInterfaces()   // by what they are, not by their names
    {
        QTemporaryDir sys;
        QDir d(sys.path());
        for (const char *p : {"eth9/device", "br0/lower_eth9", "docker0/lower_veth1", "veth1", "ztabc", "wg-home", "waydroid0"})
            QVERIFY(d.mkpath(QLatin1StringView(p)));
        for (const auto &[name, home] : {std::pair("eth9", true), {"br0", true}, {"docker0", false}, {"veth1", false}, {"ztabc", false}, {"wg-home", false}, {"waydroid0", false}, {"none", false}})
            QVERIFY2(PhoneLink::isHome(QLatin1StringView(name), sys.path()) == home, name);
    }
    void words()
    {
        QCOMPARE(Notes::plain(u"<img src='http://x/'> & more\n\nsecond\tline"_s), u"&lt;img src='http://x/'&gt; &amp; more<br>second line"_s);
        QCOMPARE(phone::oneLine(u"a\u202eb\nc\u200f"_s), u"ab c"_s);
    }
    void pictures()
    {
        QImage i(300, 200, QImage::Format_ARGB32);
        i.fill(Qt::red);
        i.setText(u"Comment"_s, u"secret"_s);
        QByteArray png;
        QBuffer b(&png);
        b.open(QIODevice::WriteOnly);
        QVERIFY(i.save(&b, "png"));
        const QByteArray clean = Notes::cleanPng(png);
        const QImage back = QImage::fromData(clean, "png");
        QCOMPARE(back.size(), QSize(128, 85));
        QVERIFY(back.textKeys().isEmpty());
        QVERIFY(Notes::cleanPng("no picture").isEmpty());
        QVERIFY(Notes::cleanPng(png.first(40)).isEmpty() || !Notes::cleanPng(png.first(40)).contains("secret"));
        QByteArray jpg;
        QBuffer j(&jpg);
        j.open(QIODevice::WriteOnly);
        if (i.save(&j, "jpg"))
            QVERIFY(Notes::cleanPng(jpg).isEmpty());   // PNG only
        QByteArray huge = png;
        qToBigEndian<quint32>(60000, huge.data() + 16);   // the header promises 60000 x 200
        QVERIFY(Notes::cleanPng(huge).isEmpty());
    }
};

QTEST_GUILESS_MAIN(TestPhoneProtocol)
#include "tst_protocol.moc"
