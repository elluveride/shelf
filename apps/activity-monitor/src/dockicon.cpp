#include "dockicon.h"

#include "sampler.h"
#include "summarypanel.h"
#include "theme.h"

#include <QBuffer>
#include <QDBusConnection>
#include <QDBusMessage>
#include <QPainter>
#include <QPainterPath>

using namespace Qt::StringLiterals;

namespace am {

DockIcon::DockIcon(const Sampler *sampler, QObject *parent)
    : QObject(parent)
    , m_sampler(sampler)
{
}

void DockIcon::setMode(Mode mode)
{
    if (mode == m_mode)
        return;
    m_mode = mode;
    mode == Application ? send({}) : refresh();
}

void DockIcon::refresh()
{
    if (m_mode == Application)
        return;
    QByteArray png;
    QBuffer buffer(&png);
    draw(m_mode, *m_sampler, 256).save(&buffer, "PNG");
    send(png);
}

void DockIcon::send(const QByteArray &png)
{
    auto update = QDBusMessage::createSignal(u"/org/shelf/activitymonitor"_s, u"com.canonical.Unity.LauncherEntry"_s, u"Update"_s);
    update << u"application://org.shelf.activitymonitor.desktop"_s << QVariantMap{{u"shelf-picture"_s, png}};
    QDBusConnection::sessionBus().send(update);
}

QImage DockIcon::draw(Mode mode, const Sampler &sampler, int px)
{
    const Colors &c = Theme::instance()->colors();
    QImage out(px, px, QImage::Format_ARGB32_Premultiplied);
    out.fill(Qt::transparent);
    QPainter p(&out);
    p.setRenderHint(QPainter::Antialiasing);
    p.scale(px / 1024.0, px / 1024.0);   // Apple's icon grid: the tile is 824 of 1024
    const QRectF tile(100, 100, 824, 824);
    QPainterPath shape;
    shape.addRoundedRect(tile, 185, 185);
    p.fillPath(shape, c.coreBack);
    p.setClipPath(shape);
    using S = Sampler::Series;
    const auto graph = [&](S first, QColor a, S second, QColor b, GraphShape look, double max) {
        paintAreas(p, tile.adjusted(40, 90, -40, -90), {{&sampler.history(first), a}, {&sampler.history(second), b}}, look, max, 34, 12);
    };
    switch (mode) {
    case CpuUsage: {   // one meter of 16 segments for all cores together
        constexpr int segments = 16;
        const auto &cpu = sampler.system().cpu;
        const int lit = cpu ? qRound((100 - cpu->idle) / 100 * segments) : 0;
        const QRectF meter = tile.adjusted(232, 70, -232, -70);
        const qreal step = meter.height() / segments;
        for (int i = 0; i < segments; ++i)
            p.fillRect(QRectF(meter.left(), meter.bottom() - (i + 1) * step + 8, meter.width(), step - 12), i < lit ? c.meterOn : c.meterOff);
        break;
    }
    case CpuHistory: graph(S::CpuSystem, c.coreSystem, S::CpuUser, c.coreUser, GraphShape::Stacked, 100); break;
    case Network: graph(S::NetIn, c.dataIn, S::NetOut, c.dataOut, GraphShape::Mirrored, 0); break;
    case Disk: graph(S::DiskRead, c.dataIn, S::DiskWrite, c.dataOut, GraphShape::Mirrored, 0); break;
    case Application: break;
    }
    return out;
}

} // namespace am
