#pragma once
#include <QByteArray>
#include <QFile>

// How many starts in a row ended before the desktop was on screen. systemd gives up on the shell after five crashes in a minute,
// and a login without menu bar and Dock is the worst there is, so a start that follows such an end leaves out what may be at
// fault: first the driver thread (prewarm.h), from the fourth on the graphics card (Qt Quick draws in software: no shadows and
// blurs, but a menu bar and a Dock). The note lies in $XDG_RUNTIME_DIR and goes when the desktop shows.
class StartGuard
{
public:
    static constexpr int SoftwareAfter = 3;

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
    // KWin answered: a crash from here on isn't one of KWin's
    void connected() { note("k"); }
    void shown()
    {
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
};
