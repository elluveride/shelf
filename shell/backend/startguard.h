#pragma once
#include <QByteArray>
#include <QFile>

#include <unistd.h>
#include <utility>

// How many starts in a row ended before the desktop was on screen. systemd gives up on the shell after five crashes in a minute,
// and a login without menu bar and Dock is the worst there is, so a start that follows such an end leaves out what may be at
// fault: first the driver thread (prewarm.h), from the fourth on the graphics card (Qt Quick draws in software: no shadows and
// blurs, but a menu bar and a Dock). A start that hangs (a driver that never answers) is ended and counts as well. The note lies in $XDG_RUNTIME_DIR and goes when the desktop shows.
class StartGuard
{
public:
    static constexpr int SoftwareAfter = 3;
    static constexpr unsigned HangSecs = 60;   // from cold, a slow disk takes ten

    explicit StartGuard(const QByteArray &dir = qgetenv("XDG_RUNTIME_DIR"))
        : m_file(dir.isEmpty() ? QString() : QFile::decodeName(dir) + QStringLiteral("/shelf-shell-starting"))
    {
    }
    // before anything that can crash
    void begin()
    {
        QFile f(m_file);
        if (!m_file.isEmpty() && f.open(QIODevice::ReadOnly))
            m_before = f.read(64);
        note("s");
    }
    // SIGALRM ends the process if nobody calls shown() in time; systemd starts it again
    void watch(unsigned secs = HangSecs)
    {
        m_watching = true;
        alarm(secs);
    }
    // KWin answered: a crash from here on isn't one of KWin's
    void connected() { note("k"); }
    void shown()
    {
        if (std::exchange(m_watching, false))   // kwinwatch.h uses the same clock later on
            alarm(0);
        if (!m_file.isEmpty())
            QFile::remove(m_file);
    }
    bool careful() const { return !m_before.isEmpty(); }
    bool software() const { return m_before.count('k') >= SoftwareAfter; }

private:
    void note(const char *what)
    {
        QFile f(m_file);
        if (!m_file.isEmpty() && f.open(QIODevice::WriteOnly | QIODevice::Append))
            f.write(what);
    }
    const QString m_file;
    QByteArray m_before;
    bool m_watching = false;
};
