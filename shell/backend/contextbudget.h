#pragma once
#include <QByteArray>
#include <QHash>

// How often a closed surface's OpenGL context may be destroyed (SurfaceMemory). Giving it up frees 4 to 11 MB, more with some drivers;
// but Mesa's zink on NVK keeps 0.15-0.2 MB of every one (docs/mesa-context-leak.md), so there it ends after `always` times per kind of
// window. Nobody knows what other drivers keep. So it is measured here: what the heap has grown by from one time to the next, with the
// same windows closed. As long as that stays small, contexts go on being given up.
class ContextBudget
{
public:
    static constexpr int always = 3;
    static constexpr qint64 leakBytes = 48 * 1024;   // zink on NVK: 140 KB and more; llvmpipe: none

    void setDriver(const QByteArray &renderer) { m_knownLeak = renderer.startsWith("zink"); }
    bool mayGo(const QByteArray &kind) const
    {
        const Kind k = m_kinds.value(kind);
        if (k.gone < always)
            return true;
        return !m_knownLeak && k.last >= 0 && (k.last - k.first) / (k.gone - 1) < leakBytes;
    }
    // the heap in use after it went; -1: not measured (the window itself was destroyed)
    void went(const QByteArray &kind, qint64 heap = -1)
    {
        Kind &k = m_kinds[kind];
        ++k.gone;
        if (heap < 0)
            return;
        if (k.first < 0)
            k.first = heap;
        else
            k.last = heap;
    }

private:
    struct Kind { int gone = 0; qint64 first = -1, last = -1; };
    QHash<QByteArray, Kind> m_kinds;
    bool m_knownLeak = false;
};
