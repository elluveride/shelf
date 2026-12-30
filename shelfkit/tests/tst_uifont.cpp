// Settings > Appearance > Font: what programs read, live, and that going back is the same as never having chosen
#include "providers.h"
#include "uifont.h"

#include <QDir>
#include <QFile>
#include <QFontDatabase>
#include <QQmlComponent>
#include <QQmlEngine>
#include <QSignalSpy>
#include <QStandardPaths>
#include <QTemporaryDir>
#include <QTest>
#include <QTextLayout>
#include <QGlyphRun>

#include <memory>

using namespace Qt::StringLiterals;
using ShelfKit::UiFont;

class TstUiFont : public QObject
{
    Q_OBJECT
    QTemporaryDir m_dir;
    QString m_family, m_code;   // two fonts this computer has

    void choose(const QString &font, const QString &fixed = {})
    {
        QDir().mkpath(m_dir.filePath(u"config/shelf"_s));
        const QString file = m_dir.filePath(u"config/shelf/shell.conf"_s);
        QFile f(file + u".new"_s);
        QVERIFY(f.open(QIODevice::WriteOnly));
        f.write("[Appearance]\nmode=dark\n");
        if (!font.isEmpty())
            f.write("font=" + font.toUtf8() + '\n');
        if (!fixed.isEmpty())
            f.write("fontFixed=" + fixed.toUtf8() + '\n');
        f.close();
        QFile::remove(file);
        QVERIFY(f.rename(file));
    }
    static QVariantMap fonts(QObject *tokens)   // every font and family of Tokens.qml
    {
        QVariantMap out;
        for (int i = 0; i < tokens->metaObject()->propertyCount(); ++i) {
            const QMetaProperty p = tokens->metaObject()->property(i);
            if (const QString name = QString::fromLatin1(p.name()); p.metaType() == QMetaType::fromType<QFont>() || name.startsWith(u"fontFamily"))
                out.insert(name, p.read(tokens));
        }
        return out;
    }

private Q_SLOTS:
    void initTestCase()
    {
        qputenv("XDG_CONFIG_HOME", m_dir.filePath(u"config"_s).toLocal8Bit());
        for (const QString &f : QFontDatabase::families())
            // "Serif" and the like stand for whatever fontconfig chooses: some computers list them, and no font has that name
            if (!QStringList{u"Serif"_s, u"Sans"_s, u"Sans Serif"_s, u"Monospace"_s}.contains(f) && !f.startsWith(u"SF ") && !QFontDatabase::isPrivateFamily(f) && QFontDatabase::writingSystems(f).contains(QFontDatabase::Latin))
                (QFontDatabase::isFixedPitch(f) ? m_code : m_family) = f;
        if (m_family.isEmpty() || m_code.isEmpty())
            QSKIP("needs a proportional and a fixed-width font besides Apple's");
        choose({});
    }

    void tokensFollowAndComeBack()
    {
        QQmlEngine engine;
        ShelfKit::registerImageProviders(&engine);
        auto *tokens = engine.singletonInstance<QObject *>("ShelfKit", "Tokens");
        QVERIFY(tokens);
        const QVariantMap before = fonts(tokens);
        QVERIFY(before.size() > 20);
        if (!QFontDatabase::hasFamily(u"SF Pro Text"_s) && !QFontDatabase::hasFamily(u"SF Pro"_s) && QFontDatabase::hasFamily(u"Inter"_s)) {   // the free version
            for (auto it = before.cbegin(); it != before.cend(); ++it)
                if (it->metaType() == QMetaType::fromType<QFont>()) {
                    QCOMPARE(it->value<QFont>().family(), u"Inter"_s);
                    QVERIFY2(it->value<QFont>().letterSpacing() == 0, qPrintable(it.key()));
                }
        }
        QSignalSpy changed(UiFont::instance(), &UiFont::changed);

        choose(m_family, m_code);
        QVERIFY(changed.wait(3000));
        const QVariantMap now = fonts(tokens);
        for (auto it = now.cbegin(); it != now.cend(); ++it) {
            const bool symbols = it.key() == u"fontFamilySymbols" || it.key() == u"symbolFont";
            if (symbols) {
                QCOMPARE(it.value(), before.value(it.key()));   // the keys in menus stay Apple's
            } else if (it->metaType() == QMetaType::fromType<QFont>()) {
                QCOMPARE(it->value<QFont>().family(), m_family);
                QVERIFY2(it->value<QFont>().letterSpacing() == 0, qPrintable(it.key()));   // measured for SF Pro only
            } else {
                QCOMPARE(it->toString(), it.key() == u"fontFamilyMono" ? m_code : m_family);
            }
        }
        choose({});
        QVERIFY(changed.wait(3000));
        QCOMPARE(fonts(tokens), before);
    }

    void widgetsAndTitles()
    {
        QSignalSpy changed(UiFont::instance(), &UiFont::changed);
        QCOMPARE(UiFont::text(u"SF Pro Text"_s, u"Inter"_s), (QStringList{u"SF Pro Text"_s, u"Inter"_s}));
        const bool apples = QFontDatabase::hasFamily(u"SF Pro Text"_s) || QFontDatabase::hasFamily(u"SF Pro"_s);
        QCOMPARE(UiFont::tracking(-0.1), apples ? -0.1 : 0.0);   // Inter in its place keeps its own spacing
        choose(m_family);
        QVERIFY(changed.wait(3000));
        QCOMPARE(UiFont::text(u"SF Pro Text"_s, u"Inter"_s), (QStringList{m_family, u"SF Pro Text"_s, u"Inter"_s}));
        QCOMPARE(UiFont::code(u"SF Mono"_s), (QStringList{u"SF Mono"_s, u"JetBrains Mono"_s}));   // title bars had none of the two without Apple's fonts
        QCOMPARE(UiFont::tracking(-0.1), 0.0);
        choose({});
        QVERIFY(changed.wait(3000));
    }

    void aFontThatIsGone()
    {
        QSignalSpy changed(UiFont::instance(), &UiFont::changed);
        choose(u"No Such Font 123"_s);
        QVERIFY(!changed.wait(600));
        QCOMPARE(UiFont::instance()->family(), QString());
        choose({});
        QTest::qWait(200);
    }

    void whatItLacksComesFromSfPro()
    {
        if (!QFontDatabase::hasFamily(u"SF Pro Text"_s))
            QSKIP("no SF Pro here");
        QSignalSpy changed(UiFont::instance(), &UiFont::changed);
        choose(m_family);
        QVERIFY(changed.wait(3000));
        QTextLayout l(QString(QChar(0xF8FF)), QFont(m_family));   // the logo: no other font has it
        l.beginLayout();
        l.createLine();
        l.endLayout();
        QCOMPARE(l.glyphRuns().size(), 1);
        QCOMPARE(l.glyphRuns().constFirst().rawFont().familyName().toLower(), u"sf pro text"_s);
        choose({});
        QVERIFY(changed.wait(3000));
    }
};

QTEST_MAIN(TstUiFont)
#include "tst_uifont.moc"
