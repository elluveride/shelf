// glcontexts.cpp in front of a stand-in for EGL (fake-egl.c): what is refused, what isn't, and what is left behind.
#include "glcontexts.h"

#include <EGL/egl.h>

#include <QTest>

#include <atomic>
#include <thread>
#include <vector>

extern "C" {
extern long fake_made;
extern int fake_fail, fake_threads_off;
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
