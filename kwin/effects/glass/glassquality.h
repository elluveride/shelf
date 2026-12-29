// SPDX-License-Identifier: GPL-2.0-or-later
#pragma once
#include <algorithm>

// Which quality level a computer gets (Quality=auto), apart from KWin so that it can be tested (tst_glassquality.cpp).
// Three things decide: who draws, what one full-screen blur costs on this card, and how long a frame lasts on the fastest screen.
namespace GlassQuality
{
enum Level { Off = 0, Reduced = 1, Full = 2 };

inline double wholeFrameMs(int milliHertz)
{
    return 1e6 / std::max(milliHertz, 1000);
}

// What glass may cost per frame. The token (1.5 ms) was chosen at 200 to 240 Hz; on a slower screen a frame has room for more, and
// holding a laptop at 60 Hz to 1.5 of its 16.7 ms would take its glass away for nothing.
inline double budgetMs(double token, int milliHertz)
{
    return std::max(token, 0.3 * wholeFrameMs(milliHertz));
}

// The level to begin with, from two measured full-screen blurs. That is more glass than the desktop ever shows but in Apps, and the
// card may still be waking up: only a card that is clearly too slow starts lower. The running measurement does the fine work.
inline Level start(double fullMs, double reducedMs, double token, int milliHertz)
{
    if (fullMs <= 2 * budgetMs(token, milliHertz))
        return Full;
    return reducedMs <= wholeFrameMs(milliHertz) ? Reduced : Off;
}
}
