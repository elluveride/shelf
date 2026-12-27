#include "windoworder.h"

#include <algorithm>

namespace WindowOrder
{
QStringList touch(const QStringList &mru, const QString &uuid)
{
    QStringList out = mru;
    out.removeAll(uuid);
    out.prepend(uuid);
    return out;
}

// the app's windows in MRU order (never-activated ones last, in the given order)
static QStringList appOrder(const QStringList &mru, const QStringList &candidates)
{
    QStringList ordered;
    for (const QString &u : mru)
        if (candidates.contains(u) && !ordered.contains(u))
            ordered << u;
    for (const QString &u : candidates)
        if (!ordered.contains(u))
            ordered << u;
    return ordered;
}

Cycle cycle(const QStringList &mru, const QStringList &candidates, bool reverse)
{
    QStringList ordered = appOrder(mru, candidates);
    if (ordered.size() < 2)
        return {QString(), mru};
    // rotate: forward [A,B,C] -> [B,C,A]; reverse [A,B,C] -> [C,A,B]
    if (reverse)
        ordered.prepend(ordered.takeLast());
    else
        ordered.append(ordered.takeFirst());
    // write the app's new order back over its windows' slots in the global MRU; the target goes to the very front
    QStringList out;
    out << ordered.first();
    for (const QString &u : mru)
        if (!candidates.contains(u))
            out << u;
    for (qsizetype i = 1; i < ordered.size(); ++i)
        out << ordered[i];
    return {ordered.first(), out};
}

QStringList unhideOrder(const QStringList &mru, const QStringList &hidden)
{
    QStringList ordered = appOrder(mru, hidden);
    std::reverse(ordered.begin(), ordered.end());
    return ordered;
}

QStringList raiseOrder(const QStringList &mru, const QStringList &shown, const QStringList &minimized)
{
    if (!shown.isEmpty())
        return unhideOrder(mru, shown);
    if (minimized.isEmpty())
        return {};
    return {appOrder(mru, minimized).first()};
}

bool covered(const QStringList &mru, const QHash<QString, Place> &windows, const QString &uuid)
{
    const auto own = windows.constFind(uuid);
    const qsizetype at = mru.indexOf(uuid);
    if (own == windows.cend() || own->rect.isEmpty() || at < 0)
        return false;
    for (qsizetype i = 0; i < at; ++i) {
        const auto w = windows.constFind(mru[i]);
        if (w != windows.cend() && w->rect.contains(own->rect)
            && (w->desktops.isEmpty() || (!own->desktops.isEmpty() && w->desktops.contains(own->desktops))))
            return true;
    }
    return false;
}
}
