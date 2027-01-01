// The pictures in front of the process names, from Shelf's icon resolver (docs/icons.md). Drawing one takes a moment, so it happens
// on a thread of its own: pixmap() gives nothing the first time and ready() says when it is there.
#pragma once

#include "appindex.h"

#include <QHash>
#include <QObject>
#include <QPixmap>
#include <QSet>
#include <QThreadPool>

namespace am {

class AppIcons : public QObject
{
    Q_OBJECT
public:
    static AppIcons *instance();
    QPixmap pixmap(ProcessIcon kind, const QString &iconName, const QString &appId, int px);

Q_SIGNALS:
    void ready();

private:
    AppIcons();
    ~AppIcons() override;
    void forget();

    QHash<QString, QPixmap> m_pixmaps;
    QSet<QString> m_waiting;
    QThreadPool m_pool;
    int m_round = 0;   // pictures asked for before the icons changed are thrown away
};

QPixmap brick(int px);   // Shelf's own drawing for an app's helpers, in the theme's colours

} // namespace am
