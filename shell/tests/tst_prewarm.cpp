// Which graphics cards the shell may open before KWin runs (backend/prewarm.h): one it may not is a black desktop.
#include "../backend/prewarm.h"

#include <QtTest>

#include <filesystem>

class TestPrewarm : public QObject
{
    Q_OBJECT
private Q_SLOTS:
    void renderers_data()
    {
        QTest::addColumn<QByteArray>("nodes");   // node=kernel driver, ...
        QTest::addColumn<bool>("safe");
        QTest::newRow("nouveau") << QByteArray("card1=nouveau renderD128=nouveau") << true;
        QTest::newRow("AMD and Intel") << QByteArray("renderD128=i915 renderD129=amdgpu") << true;
        QTest::newRow("virtual machine, has a render node") << QByteArray("card1=virtio-pci renderD128=virtio-pci") << false;
        QTest::newRow("NVIDIA's driver") << QByteArray("card1=nvidia renderD128=nvidia") << false;
        QTest::newRow("laptop with NVIDIA's driver") << QByteArray("renderD128=i915 renderD129=nvidia") << false;
        QTest::newRow("no renderer: standard VGA, QXL") << QByteArray("card0=bochs-drm") << false;
        QTest::newRow("driver unknown") << QByteArray("renderD128=") << false;
        QTest::newRow("no card") << QByteArray("") << false;
    }
    void renderers()
    {
        QFETCH(QByteArray, nodes);
        QFETCH(bool, safe);
        QTemporaryDir drm;
        for (const QByteArray &n : nodes.split(' ')) {
            const qsizetype eq = n.indexOf('=');
            if (eq < 0)
                continue;
            const std::filesystem::path device = std::filesystem::path(drm.path().toStdString()) / n.first(eq).toStdString() / "device";
            std::filesystem::create_directories(device);
            if (const std::string driver = n.sliced(eq + 1).toStdString(); !driver.empty())
                std::filesystem::create_symlink("../../../bus/pci/drivers/" + driver, device / "driver");
        }
        QCOMPARE(Prewarm::hasRenderer(drm.path().toLocal8Bit().constData()), safe);
    }
    void nothingThere() { QVERIFY(!Prewarm::hasRenderer("/nonexistent")); }
};

QTEST_GUILESS_MAIN(TestPrewarm)
#include "tst_prewarm.moc"
