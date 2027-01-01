#include "appicons.h"

#include "icons.h"
#include "theme.h"

#include <QCoreApplication>
#include <QPainter>

using namespace Qt::StringLiterals;

namespace am {

AppIcons *AppIcons::instance()
{
    static AppIcons *icons = new AppIcons;
    return icons;
}

AppIcons::AppIcons()
{
    m_pool.setMaxThreadCount(1);
    connect(Theme::instance(), &Theme::changed, this, &AppIcons::forget);
    connect(ShelfKit::IconWatcher::instance(), &ShelfKit::IconWatcher::changed, this, &AppIcons::forget);
    connect(qApp, &QCoreApplication::aboutToQuit, this, [this] {
        m_pool.clear();
        m_pool.waitForDone();
    });
}

AppIcons::~AppIcons() = default;

void AppIcons::forget()
{
    ++m_round;
    m_pixmaps.clear();
    m_waiting.clear();
    Q_EMIT ready();
}

QPixmap AppIcons::pixmap(ProcessIcon kind, const QString &iconName, const QString &appId, int px)
{
    if (kind == ProcessIcon::None || px <= 0)
        return {};
    const QString key = QString::number(int(kind)) + u' ' + QString::number(px) + u' ' + (kind == ProcessIcon::App ? appId + u' ' + iconName : QString());
    if (const auto it = m_pixmaps.constFind(key); it != m_pixmaps.constEnd())
        return *it;
    if (kind == ProcessIcon::Helper)
        return *m_pixmaps.insert(key, brick(px));
    if (m_waiting.contains(key))
        return {};
    m_waiting.insert(key);
    const bool dark = Theme::instance()->dark();
    m_pool.start([this, key, kind, iconName, appId, px, dark, round = m_round] {
        const QString name = kind == ProcessIcon::System ? u"generic-app"_s : ShelfKit::Icons::forApp(appId, iconName);
        const QImage image = ShelfKit::Icons::render(name, px, dark);
        QMetaObject::invokeMethod(this, [this, key, image, round] {
            if (round != m_round)
                return;
            m_waiting.remove(key);
            m_pixmaps.insert(key, QPixmap::fromImage(image));
            if (m_waiting.isEmpty())   // one repaint for all of them
                Q_EMIT ready();
        }, Qt::QueuedConnection);
    });
    return {};
}

QPixmap brick(int px)
{
    const Colors &c = Theme::instance()->colors();
    QPixmap out(px, px);
    out.fill(Qt::transparent);
    QPainter p(&out);
    p.setRenderHint(QPainter::Antialiasing);
    p.scale(px / 100.0, px / 100.0);   // drawn on a field of 100 x 100
    p.setPen(QPen(c.helperEdge, 2, Qt::SolidLine, Qt::RoundCap, Qt::RoundJoin));
    const auto face = [&p](const QColor &colour, const QPolygonF &shape) {
        p.setBrush(colour);
        p.drawPolygon(shape);
    };
    face(c.helperTop, {{50, 22}, {88, 36}, {50, 52}, {12, 36}});
    face(c.helperLeft, {{12, 36}, {50, 52}, {50, 90}, {12, 73}});
    face(c.helperRight, {{88, 36}, {50, 52}, {50, 90}, {88, 73}});
    for (const QPointF &at : {QPointF(50, 28), QPointF(32, 35), QPointF(68, 35), QPointF(50, 43)}) {   // the studs, back to front
        p.setBrush(c.helperLeft);
        p.drawRoundedRect(QRectF(at.x() - 8, at.y() - 8, 16, 11), 5, 4);
        p.setBrush(c.helperTop);
        p.drawEllipse(QPointF(at.x(), at.y() - 7), 8, 4);
    }
    return out;
}

} // namespace am
