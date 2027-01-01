#include "displaylink.h"

#include "qwayland-ext-idle-notify-v1.h"

#include <KScreenDpms/Dpms>
#include <QGuiApplication>
#include <QHash>
#include <QScreen>
#include <QWaylandClientExtensionTemplate>
#include <QtGui/qguiapplication_platform.h>

namespace
{
// idle at once, so "resumed" is the first touch of mouse or keyboard after it was made
class Touch : public QtWayland::ext_idle_notification_v1
{
public:
    Touch(::ext_idle_notification_v1 *o, std::function<void()> f) : QtWayland::ext_idle_notification_v1(o), m_f(std::move(f)) {}
    ~Touch() override { destroy(); }
protected:
    void ext_idle_notification_v1_resumed() override { m_f(); }
private:
    std::function<void()> m_f;
};

class Notifier : public QWaylandClientExtensionTemplate<Notifier>, public QtWayland::ext_idle_notifier_v1
{
public:
    Notifier() : QWaylandClientExtensionTemplate<Notifier>(1) { initialize(); }
    ~Notifier() override { if (isActive()) destroy(); }
};
}

struct DisplayLink::Private {
    KScreen::Dpms dpms;
    Notifier idle;
    std::unique_ptr<Touch> touch;
    QHash<QScreen *, bool> off;
    bool asleep = false;
};

DisplayLink::DisplayLink(QObject *parent) : QObject(parent), d(new Private)
{
    const auto look = [this] {
        bool all = !d->off.isEmpty();
        for (QScreen *s : QGuiApplication::screens()) all = all && d->off.value(s, false);
        if (all == d->asleep) return;
        d->asleep = all;
        Q_EMIT asleepChanged(all);
    };
    connect(&d->dpms, &KScreen::Dpms::modeChanged, this, [this, look](KScreen::Dpms::Mode mode, QScreen *screen) {
        d->off.insert(screen, mode != KScreen::Dpms::On);
        look();
    });
    connect(qGuiApp, &QGuiApplication::screenRemoved, this, [this, look](QScreen *s) { d->off.remove(s); look(); });
}

DisplayLink::~DisplayLink() = default;

void DisplayLink::light()
{
    d->dpms.switchMode(KScreen::Dpms::On);
    d->touch.reset();
    const auto *way = qGuiApp->nativeInterface<QNativeInterface::QWaylandApplication>();
    if (way && way->seat() && d->idle.isActive())
        d->touch = std::make_unique<Touch>(d->idle.get_idle_notification(0, way->seat()), [this] { Q_EMIT used(); });
}

void DisplayLink::dark()
{
    // Nobody to ask whether somebody is there: better a display that stays on than one that goes dark under his hands
    if (!d->touch) return;
    d->touch.reset();
    d->dpms.switchMode(KScreen::Dpms::Off);
}
