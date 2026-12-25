// glcontexts.cpp in front of a stand-in for EGL (fake-egl.c): what is refused, what isn't, and what is left behind.
#include "glcontexts.h"

#include <EGL/egl.h>

#include <QTest>

#include <atomic>
#include <thread>
#include <vector>

extern "C" {
extern long fake_made;
extern int fake_fail, fake_threads_off, fake_destroyed, fake_lost, fake_finished;
}

static EGLContext make(EGLContext share = EGL_NO_CONTEXT) { return eglCreateContext(nullptr, nullptr, share, nullptr); }

class TestGlContexts : public QObject
{
    Q_OBJECT
    const bool m_off = qgetenv("SHELF_MEMORY_SAVERS") == "0" || qgetenv("SHELF_GL_CONTEXTS") == "0";

private Q_SLOTS:
    void init() { fake_fail = 0; make(); fake_made = 100; }

    void onlyTheTitleBarsIsRefused()
    {
        const EGLContext window = make();
        QVERIFY(window != EGL_NO_CONTEXT);
        QCOMPARE(make(window) != EGL_NO_CONTEXT, m_off);
        // anybody else's that shares with it is a real one
        QVERIFY(make(window) != EGL_NO_CONTEXT);
        QVERIFY(make(window) != EGL_NO_CONTEXT);
        const EGLContext next = make();
        QVERIFY(make(window) != EGL_NO_CONTEXT);
        QVERIFY(make(next) != EGL_NO_CONTEXT);
    }
    void failurePassesThrough()
    {
        fake_fail = 1;
        QCOMPARE(make(), EGL_NO_CONTEXT);
        QCOMPARE(make(), EGL_NO_CONTEXT);
        fake_fail = 0;
        QVERIFY(make() != EGL_NO_CONTEXT);   // Qt tries again without sharing
    }
    void nothingStaysInTheEnvironment()
    {
        make();
        QCOMPARE(bool(fake_threads_off), !m_off);
        QVERIFY(!qEnvironmentVariableIsSet("mesa_glthread"));
        QVERIFY(!qEnvironmentVariableIsSet("GALLIUM_THREAD"));
        qputenv("mesa_glthread", "true");    // somebody's own setting wins and stays
        make();
        QVERIFY(!fake_threads_off);
        QCOMPARE(qgetenv("mesa_glthread"), QByteArray("true"));
        qunsetenv("mesa_glthread");
    }
    void appsStartedMeanwhile()
    {
        QProcessEnvironment env;
        env.insert(QStringLiteral("HOME"), QStringLiteral("/x"));
        env.insert(QStringLiteral("GALLIUM_THREAD"), QString::fromLatin1(GlContexts::kNoThread));
        env.insert(QStringLiteral("mesa_glthread"), QStringLiteral("false"));
        GlContexts::cleanForApps(env);
        QCOMPARE(env.keys(), QStringList{QStringLiteral("HOME")});
        env.insert(QStringLiteral("GALLIUM_THREAD"), QStringLiteral("0"));   // the user's
        env.insert(QStringLiteral("mesa_glthread"), QStringLiteral("false"));
        GlContexts::cleanForApps(env);
        QCOMPARE(env.keys().size(), 3);
    }
    void closedOnesAreUsedAgain()
    {
        const EGLContext a = make();
        fake_destroyed = fake_finished = 0;
        eglMakeCurrent(nullptr, nullptr, nullptr, a);   // Qt may still have it current
        QVERIFY(eglDestroyContext(nullptr, a));
        QCOMPARE(fake_destroyed, m_off ? 1 : 0);
        if (m_off)
            return;
        QCOMPARE(eglGetCurrentContext(), EGL_NO_CONTEXT);
        QVERIFY(fake_finished > 0);   // before Qt destroys the window: its last frame is out
        const EGLint other[] = {EGL_CONTEXT_MAJOR_VERSION, 3, EGL_NONE};
        QVERIFY(eglCreateContext(nullptr, nullptr, EGL_NO_CONTEXT, other) != a);
        QVERIFY(eglCreateContext(nullptr, reinterpret_cast<EGLConfig>(1), EGL_NO_CONTEXT, nullptr) != a);
        QCOMPARE(make(), a);
        QCOMPARE(make(a), EGL_NO_CONTEXT);   // still no title bar for it
        QVERIFY(make() != a);
    }
    void notMoreThanAFew()
    {
        std::vector<EGLContext> open;
        for (int i = 0; i < 20; ++i)
            open.push_back(make());
        fake_destroyed = 0;
        for (const EGLContext c : open)
            QVERIFY(eglDestroyContext(nullptr, c));
        QCOMPARE(fake_destroyed, m_off ? 20 : 20 - int(GlContexts::kKeep));
        for (size_t i = 0; i < GlContexts::kKeep; ++i)
            make();   // empties it for the next test
    }
    void aLostOneIsGone()
    {
        const EGLContext a = make();
        eglDestroyContext(nullptr, a);
        fake_destroyed = 0;
        fake_lost = 1;   // the graphics card was reset while it lay there
        const EGLContext b = make();
        QVERIFY(b != EGL_NO_CONTEXT);
        QVERIFY(b != a);
        QCOMPARE(fake_destroyed, m_off ? 0 : 1);
        eglDestroyContext(nullptr, b);   // and one that is lost when it goes isn't kept
        QCOMPARE(fake_destroyed, m_off ? 1 : 2);
        fake_lost = 0;
        QVERIFY(make() != b);
    }
    void sharedOnesAreNot()
    {
        const EGLContext a = make();
        make(a);
        QVERIFY(make(a) != EGL_NO_CONTEXT);
        fake_destroyed = 0;
        eglDestroyContext(nullptr, a);
        QCOMPARE(fake_destroyed, 1);
        QVERIFY(make() != a);
    }
    void manyThreads()
    {
        std::atomic<int> bad = 0;
        std::vector<std::thread> threads;
        for (int t = 0; t < 8; ++t)
            threads.emplace_back([&] {
                for (int i = 0; i < 300; ++i) {
                    const EGLContext c = make();
                    if (c == EGL_NO_CONTEXT || (make(c) == EGL_NO_CONTEXT) == m_off || make(c) == EGL_NO_CONTEXT)
                        ++bad;
                    const EGLContext mine = make();
                    eglMakeCurrent(nullptr, nullptr, nullptr, mine);
                    std::this_thread::yield();
                    bad += eglGetCurrentContext() != mine;   // nobody else got it meanwhile
                    eglDestroyContext(nullptr, mine);
                }
            });
        for (auto &t : threads)
            t.join();
        QCOMPARE(bad.load(), 0);
        QVERIFY(!qEnvironmentVariableIsSet("mesa_glthread") && !qEnvironmentVariableIsSet("GALLIUM_THREAD"));
    }
};

QTEST_GUILESS_MAIN(TestGlContexts)
#include "tst_glcontexts.moc"
