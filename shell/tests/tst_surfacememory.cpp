// SurfaceMemory::returnZeroPages(): pages of zeros leave memory, and never a byte is lost, whoever writes meanwhile.
#include "surfacememory.h"

#include <QTest>

#include <atomic>
#include <cstring>
#include <fcntl.h>
#include <sys/mman.h>
#include <sys/sysinfo.h>
#include <thread>
#include <unistd.h>

static constexpr size_t kPage = 4096, kPages = 2048;

static size_t inMemory(const char *from)
{
    const int fd = open("/proc/self/pagemap", O_RDONLY | O_CLOEXEC);
    std::vector<quint64> e(kPages);
    const bool ok = pread(fd, e.data(), kPages * 8, off_t(quintptr(from) / kPage * 8)) == ssize_t(kPages * 8);
    close(fd);
    return ok ? size_t(std::count_if(e.begin(), e.end(), [](quint64 v) { return v >> 63; })) : 0;
}

class TestSurfaceMemory : public QObject
{
    Q_OBJECT
    char *m_block = nullptr;

private Q_SLOTS:
    void init()
    {
        struct sysinfo info;
        if (sysinfo(&info) != 0 || info.totalswap == 0 || info.freeswap < 64 << 20)
            QSKIP("no swap here");
        m_block = static_cast<char *>(mmap(nullptr, kPages * kPage, PROT_READ | PROT_WRITE, MAP_PRIVATE | MAP_ANONYMOUS, -1, 0));
        QVERIFY(m_block != MAP_FAILED);
        madvise(m_block, kPages * kPage, MADV_NOHUGEPAGE);   // like SurfaceMemory::trim()
        for (size_t i = 0; i < kPages; ++i)
            static_cast<volatile char *>(m_block)[i * kPage] = 0;
    }
    void cleanup()
    {
        if (m_block)
            munmap(m_block, kPages * kPage);
        m_block = nullptr;
    }

    void onlyZeros()
    {
        for (size_t i = 0; i < kPages; i += 8)
            m_block[i * kPage + i % kPage] = 'x';   // one byte is enough
        QCOMPARE(inMemory(m_block), kPages);
        QVERIFY(SurfaceMemory::returnZeroPages() >= qsizetype(kPages * kPage / 2));
        const size_t left = inMemory(m_block);
        QVERIFY2(left >= kPages / 8 && left < kPages / 4, qPrintable(QString::number(left)));
        for (size_t i = 0; i < kPages * kPage; ++i)
            if (m_block[i] != (i / kPage % 8 == 0 && i % kPage == i / kPage % kPage ? 'x' : 0))
                QFAIL(qPrintable(QStringLiteral("byte %1").arg(i)));
    }
    void writersMeanwhile()
    {
        std::atomic<bool> stop = false;
        std::atomic<int> wrong = 0;
        std::vector<std::thread> writers;
        for (size_t t = 0; t < 4; ++t)
            writers.emplace_back([&, t] {
                for (unsigned n = 1; !stop; ++n)
                    for (size_t i = t; i < kPages; i += 4) {
                        auto *v = reinterpret_cast<volatile unsigned *>(m_block + i * kPage) + t;
                        const unsigned expected = n % 2 ? 0 : n - 1;   // odd rounds write, even ones clear
                        if (*v != expected)
                            ++wrong;
                        *v = n % 2 ? n : 0;
                    }
            });
        for (int i = 0; i < 60; ++i)
            SurfaceMemory::returnZeroPages();
        stop = true;
        for (auto &w : writers)
            w.join();
        QCOMPARE(wrong.load(), 0);
    }
    void memoryThatGoes()   // unmapped while it is being looked at
    {
        std::atomic<bool> stop = false;
        std::thread other([&] {
            while (!stop) {
                void *p = mmap(nullptr, 64 * kPage, PROT_READ | PROT_WRITE, MAP_PRIVATE | MAP_ANONYMOUS, -1, 0);
                std::memset(p, 0, 64 * kPage);
                munmap(p, 64 * kPage);
            }
        });
        for (int i = 0; i < 60; ++i)
            SurfaceMemory::returnZeroPages();
        stop = true;
        other.join();
    }
};

QTEST_GUILESS_MAIN(TestSurfaceMemory)
#include "tst_surfacememory.moc"
