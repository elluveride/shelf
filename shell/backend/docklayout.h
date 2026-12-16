#pragma once
#include <QObject>
#include <QQmlEngine>
#include <QRectF>
#include <QStringList>
#include <QVariantList>

// Dock model rules (IDEA.md 5.2) as pure functions, so they are unit-tested (tst_docklayout) and the Dock QML stays a
// view: the recent-apps section, the order of minimized-window tiles, and where a tile sits on the Dock surface
// (the minimize animation target handed to KWin).
class DockLayout : public QObject
{
    Q_OBJECT
    QML_ELEMENT
    QML_SINGLETON
    Q_PROPERTY(int recentLimit READ recentLimit CONSTANT)

public:
    using QObject::QObject;
    static constexpr int RecentLimit = 3;   // macOS: up to three recently used apps
    int recentLimit() const { return RecentLimit; }

    // Recents bookkeeping. `recents` is the persisted list (launch order, oldest first). Apps that started running
    // since `previous` and aren't pinned move to the end; pinned apps drop out; of the apps that aren't running only
    // the newest `limit` are kept (running ones always stay, they show anyway).
    Q_INVOKABLE static QStringList noteRunning(const QStringList &recents, const QStringList &previous,
                                               const QStringList &running, const QStringList &pinned,
                                               int limit = RecentLimit);

    // The Dock's section after the pinned apps. With recents on (macOS default): every running unpinned app plus the
    // newest quit ones until the section holds `limit` apps, in launch order. With recents off: only the running
    // unpinned apps (no separator, they follow the pinned run). Running apps missing from `recents` go last.
    Q_INVOKABLE static QStringList recentSection(const QStringList &recents, const QStringList &running,
                                                 const QStringList &pinned, bool showRecents, int limit = RecentLimit);

    // Minimized tiles, in the order the windows were minimized: `order` is the previous order (uuids), `minimized`
    // the uuids minimized now. Kept windows keep their place, new ones append (macOS adds at the end).
    Q_INVOKABLE static QStringList minimizedOrder(const QStringList &order, const QStringList &minimized);

    // Rect of tile `index` (0-based over all `count` tiles) in Dock-surface coordinates, un-magnified. `edge` is
    // "bottom" | "left" | "right"; the surface is `surfaceW` x `surfaceH` with the Dock centred along that edge.
    // `extra` is the main-axis length that isn't tiles (separators); `extraBefore` the part of it before this tile.
    Q_INVOKABLE static QRectF tileRect(const QString &edge, qreal surfaceW, qreal surfaceH, int count, int index,
                                       qreal iconSize, qreal spacing, qreal padding, qreal extra = 0,
                                       qreal extraBefore = 0);
};
