#include "docklayout.h"

QStringList DockLayout::noteRunning(const QStringList &recents, const QStringList &previous, const QStringList &running,
                                    const QStringList &pinned, int limit)
{
    QStringList out;
    for (const QString &id : recents)
        if (!id.isEmpty() && !pinned.contains(id) && !out.contains(id))
            out << id;
    for (const QString &id : running) {
        if (id.isEmpty() || pinned.contains(id))
            continue;
        if (!previous.contains(id) || !out.contains(id)) {   // launched (again): newest
            out.removeAll(id);
            out << id;
        }
    }
    // keep every running app; of the others only the newest `limit`
    int quit = 0;
    for (const QString &id : out)
        if (!running.contains(id))
            ++quit;
    QStringList trimmed;
    for (const QString &id : std::as_const(out)) {
        if (!running.contains(id) && quit > limit) {
            --quit;   // oldest first
            continue;
        }
        trimmed << id;
    }
    return trimmed;
}

QStringList DockLayout::recentSection(const QStringList &recents, const QStringList &running, const QStringList &pinned,
                                      bool showRecents, int limit)
{
    QStringList live;
    for (const QString &id : running)
        if (!id.isEmpty() && !pinned.contains(id) && !live.contains(id))
            live << id;
    if (!showRecents) {
        // running unpinned apps in launch order (recents order), unknown ones last
        QStringList out;
        for (const QString &id : recents)
            if (live.contains(id))
                out << id;
        for (const QString &id : std::as_const(live))
            if (!out.contains(id))
                out << id;
        return out;
    }
    // how many quit apps fit: the section shows up to `limit` apps, more only while more are running
    int room = std::max(0, limit - int(live.size()));
    QStringList quitKept;
    for (qsizetype i = recents.size() - 1; i >= 0 && room > 0; --i) {   // newest quit apps first
        const QString &id = recents[i];
        if (id.isEmpty() || pinned.contains(id) || live.contains(id) || quitKept.contains(id))
            continue;
        quitKept << id;
        --room;
    }
    QStringList out;
    for (const QString &id : recents)
        if ((live.contains(id) || quitKept.contains(id)) && !out.contains(id))
            out << id;
    for (const QString &id : std::as_const(live))
        if (!out.contains(id))
            out << id;
    return out;
}

QStringList DockLayout::minimizedOrder(const QStringList &order, const QStringList &minimized)
{
    QStringList out;
    for (const QString &u : order)
        if (minimized.contains(u) && !out.contains(u))
            out << u;
    for (const QString &u : minimized)
        if (!out.contains(u))
            out << u;
    return out;
}

QRectF DockLayout::tileRect(const QString &edge, qreal surfaceW, qreal surfaceH, int count, int index, qreal iconSize,
                            qreal spacing, qreal padding, qreal extra, qreal extraBefore)
{
    const bool vertical = edge == u"left" || edge == u"right";
    const qreal pitch = iconSize + spacing;
    const qreal length = count * pitch - spacing + extra;                 // tiles + separators, no padding
    const qreal along = vertical ? surfaceH : surfaceW;
    const qreal start = (along - length) / 2 + index * pitch + extraBefore;
    if (!vertical)
        return QRectF(start, surfaceH - padding - iconSize, iconSize, iconSize);
    if (edge == u"left")
        return QRectF(padding, start, iconSize, iconSize);
    return QRectF(surfaceW - padding - iconSize, start, iconSize, iconSize);
}
