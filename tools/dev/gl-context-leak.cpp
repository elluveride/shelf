// Mesa bug, not Shelf's: opens and destroys a Qt Quick window 80 times next to <others> that stay, and prints how much
// heap each one leaves behind. Mesa 26.3.1, zink on NVK: about 150 KB with one other window, 8 without.
//   g++ -std=c++20 -O1 -fPIC tools/dev/gl-context-leak.cpp -o /tmp/leak $(pkg-config --cflags --libs Qt6Quick)
//   QT_QPA_PLATFORM=wayland /tmp/leak <file.qml with a Text and an Image> <others>        (in a nested KWin)
#include <QGuiApplication>
#include <QQuickView>
#include <QTimer>
#include <cstdio>
#include <malloc.h>

static double heapKb()
{
    const auto m = mallinfo2();
    return double(m.uordblks + m.hblkhd) / 1024;
}

int main(int argc, char **argv)
{
    QGuiApplication app(argc, argv);
    if (argc < 3)
        return 2;
    const auto make = [&] {
        auto *w = new QQuickView;
        w->setSource(QUrl::fromLocalFile(QString::fromLocal8Bit(argv[1])));
        w->resize(300, 200);
        w->show();
        return w;
    };
    for (int i = 0; i < atoi(argv[2]); ++i)
        make();
    QQuickView *w = nullptr;
    int n = 0;
    double start = 0;
    QTimer t;
    QObject::connect(&t, &QTimer::timeout, [&] {
        if (!w) {
            w = make();
            return;
        }
        delete w;
        w = nullptr;
        if (++n == 20)
            start = heapKb();
        if (n == 80) {
            std::printf("%.1f KB per window\n", (heapKb() - start) / 60);
            QCoreApplication::quit();
        }
    });
    t.start(250);
    return app.exec();
}
