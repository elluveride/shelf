#include "scrollcore.h"
#include "shelf_tokens.h"

#include <QCoreApplication>
#include <QDir>
#include <QEasingCurve>
#include <QFile>
#include <QFileInfo>
#include <QFileSystemWatcher>
#include <QSettings>
#include <QStandardPaths>
#include <QWheelEvent>

#include <algorithm>
#include <cmath>
#include <numbers>

using namespace Qt::StringLiterals;
namespace t = shelf::tokens;

namespace ShelfScroll
{

// ---------------------------------------------------------------- settings
static QString confFile() { return QStandardPaths::writableLocation(QStandardPaths::GenericConfigLocation) + u"/shelf/shell.conf"_s; }

Prefs *Prefs::instance()
{
    static Prefs *one = new Prefs;
    return one;
}

Prefs::Prefs()
    : QObject(QCoreApplication::instance()), m_watch(new QFileSystemWatcher(this))
{
    // QSettings replaces the file on every write, which ends a watch on it: watch the folder too
    m_soon.setSingleShot(true);
    m_soon.setInterval(80);
    connect(&m_soon, &QTimer::timeout, this, &Prefs::reload);
    connect(m_watch, &QFileSystemWatcher::fileChanged, &m_soon, qOverload<>(&QTimer::start));
    connect(m_watch, &QFileSystemWatcher::directoryChanged, &m_soon, qOverload<>(&QTimer::start));
    reload();
}

void Prefs::watch()
{
    const QString file = confFile();
    for (const QString &p : {QFileInfo(file).absolutePath(), file, u"/dev/input"_s})   // the last one: a mouse comes or goes
        if (QFileInfo::exists(p) && !m_watch->files().contains(p) && !m_watch->directories().contains(p))
            m_watch->addPath(p);
}

void Prefs::reload()
{
    watch();
    const QSettings s(confFile(), QSettings::IniFormat);
    const QString bars = s.value("Scroll/bars").toString();
    const bool always = bars == u"always" || (bars != u"scrolling" && hasMouse());
    const bool spot = s.value("Scroll/click").toString() == u"spot";
    if (always == m_always && spot == m_spot)
        return;
    m_always = always;
    m_spot = spot;
    Q_EMIT changed();
}

bool Prefs::hasMouse()
{
    if (const QByteArray fixed = qgetenv("SHELF_POINTING"); !fixed.isEmpty())
        return fixed == "mouse";
    const QDir input(u"/sys/class/input"_s);
    for (const QString &name : input.entryList({u"event*"_s}, QDir::Dirs | QDir::System)) {
        const QString path = input.filePath(name);
        if (QFileInfo(path).canonicalFilePath().contains("/devices/virtual/input/"_L1))
            continue;   // keyd's pointer; a Bluetooth mouse is under virtual/misc/uhid
        QFile dev(path + u"/dev"_s);
        if (!dev.open(QIODevice::ReadOnly))
            continue;
        QFile about(u"/run/udev/data/c"_s + QString::fromLatin1(dev.readAll().trimmed()));
        if (about.open(QIODevice::ReadOnly) && about.readAll().contains("E:ID_INPUT_MOUSE=1"))
            return true;
    }
    return false;
}

// ---------------------------------------------------------------- where the knob is
Knob knob(double track, const Bounds &b, double position)
{
    const double range = b.max - b.min;
    if (track <= 0 || range <= 0)
        return {0, std::max(0.0, track)};
    const double past = std::max({0.0, b.min - position, position - b.max});
    const double whole = std::clamp(track * b.view / (range + b.view), std::min(track, double(t::scroller_minLength)), track);
    const double len = std::max(double(t::scroller_thickness), whole - past);
    const double at = (std::clamp(position, b.min, b.max) - b.min) / range;
    return {at * (track - len), len};
}

double positionAt(double knobStart, double track, const Bounds &b)
{
    const double room = track - knob(track, b, b.min).length;
    return room <= 0 ? b.min : b.min + std::clamp(knobStart / room, 0.0, 1.0) * (b.max - b.min);
}

// how far the content goes for a pull of `x` past an end
static double stretched(double x, double view)
{
    if (view <= 0)
        return 0;
    const double a = std::abs(x);
    return std::copysign((1 - 1 / (a * t::scroller_rubberband / view + 1)) * view, x);
}
static double pulled(double y, double view)   // the other way round
{
    const double a = std::min(std::abs(y), view * 0.99);
    return view <= 0 ? 0 : std::copysign((1 / (1 - a / view) - 1) * view / t::scroller_rubberband, y);
}

// ---------------------------------------------------------------- one direction
Axis::Axis(QObject *parent)
    : QObject(parent)
{
    m_clock.start();
    m_idle.setSingleShot(true);
    m_idle.setInterval(int(t::scroller_idleMs));
    connect(&m_idle, &QTimer::timeout, this, [this] {
        m_active = false;
        Q_EMIT changed();
    });
    connect(&m_repeat, &QTimer::timeout, this, [this] {
        m_repeat.setInterval(int(t::scroller_repeatMs));
        page();
    });
    connect(Prefs::instance(), &Prefs::changed, this, &Axis::changed);
}

bool Axis::shown() const { return m_scrollable && (m_active || m_hovered || m_pressed || Prefs::instance()->always()); }

void Axis::setTrack(double length)
{
    if (length == m_track)
        return;
    m_track = length;
    Q_EMIT changed();
    sync();
}

void Axis::sync()
{
    if (!bounds || !position)
        return;
    const Bounds b = bounds();
    const double pos = position();
    const bool scrollable = b.view > 0 && b.max - b.min > 0.5;
    // somebody else scrolled (a key, the search, a new page): whatever was running is over
    if (moving() && std::abs(pos - m_put) > 1.01)
        m_kind = Kind::Rest;
    const Knob k = knob(m_track, b, pos);
    const bool went = std::abs(pos - m_seen) > 0.5;
    m_seen = pos;
    if (scrollable != m_scrollable) {
        m_scrollable = scrollable;
        if (!scrollable) {
            m_active = m_hovered = false;
            m_pressed = false;
            m_repeat.stop();
        }
        Q_EMIT changed();
    }
    if (went && scrollable && !m_first) {
        const bool was = m_active;
        m_active = true;
        m_idle.start();
        if (!was)
            Q_EMIT changed();
    }
    m_first = false;
    if (k.start != m_knob.start || k.length != m_knob.length) {
        m_knob = k;
        Q_EMIT moved();
    }
}

void Axis::put(double pos)
{
    m_put = pos;
    apply(pos);
    sync();
}

void Axis::start(Kind k)
{
    m_kind = k;
    m_t0 = now();
    m_put = position();
    if (wake)
        wake();
}

void Axis::stop()
{
    if (!moving())
        return;
    const Bounds b = bounds();
    m_kind = Kind::Rest;
    put(std::clamp(position(), b.min, std::max(b.min, b.max)));
}

void Axis::glideTo(double pos)
{
    const Bounds b = bounds();
    m_to = std::clamp(pos, b.min, std::max(b.min, b.max));
    m_from = position();
    if (std::abs(m_to - m_from) < 0.5)
        return;   // at the end: a wheel stops dead there
    start(Kind::Glide);
}

void Axis::notch(double px) { glideTo((m_kind == Kind::Glide ? m_to : position()) - px); }

void Axis::fingersDown()
{
    const Bounds b = bounds();
    const double pos = position(), edge = std::clamp(pos, b.min, std::max(b.min, b.max));
    m_raw = edge + pulled(pos - edge, b.view);   // caught while it was stretched
    m_v = 0;
    m_lastMs = -1;
    m_kind = Kind::Fingers;
    m_put = pos;
}

void Axis::fingersMove(double px, double ms)
{
    if (m_kind != Kind::Fingers)
        fingersDown();
    else if (std::abs(position() - m_put) > 1.01)
        m_raw = position();   // moved meanwhile
    m_raw -= px;
    if (m_lastMs >= 0 && ms > m_lastMs) {
        const double v = -px / (ms - m_lastMs), keep = std::exp(-(ms - m_lastMs) / 30);   // the last 30 ms or so
        m_v = m_v * keep + v * (1 - keep);
    }
    m_lastMs = ms;
    const Bounds b = bounds();
    const double edge = std::clamp(m_raw, b.min, std::max(b.min, b.max));
    put(edge + stretched(m_raw - edge, b.view));
}

void Axis::fingersUp(double ms)
{
    if (m_kind != Kind::Fingers)
        return;
    const Bounds b = bounds();
    const double pos = position(), edge = std::clamp(pos, b.min, std::max(b.min, b.max));
    if (m_lastMs >= 0 && ms - m_lastMs > 80)
        m_v = 0;   // they rested before they let go
    if (pos != edge) {
        bounce(edge, pos - edge, 0);
    } else if (std::abs(m_v) > t::scroller_momentumMin) {
        m_from = pos;
        start(Kind::Coast);
    } else {
        m_kind = Kind::Rest;
    }
}

void Axis::bounce(double edge, double off, double velocity)
{
    const double w = 2 * std::numbers::pi / t::scroller_bounceResponse / 1000, most = bounds().view * 0.25;
    m_to = edge;
    m_from = off;
    m_v = std::clamp(velocity, -most * w * std::numbers::e, most * w * std::numbers::e);
    start(Kind::Bounce);
}

bool Axis::step()
{
    if (!moving())
        return false;
    if (std::abs(position() - m_put) > 1.01) {   // see sync()
        m_kind = Kind::Rest;
        return false;
    }
    const double dt = now() - m_t0;
    const Bounds b = bounds();
    switch (m_kind) {
    case Kind::Glide: {
        const double k = std::min(1.0, dt / t::scroller_wheelMs);
        const double to = std::clamp(m_to, b.min, std::max(b.min, b.max));
        if (k >= 1)
            m_kind = Kind::Rest;
        put(m_from + (to - m_from) * (1 - (1 - k) * (1 - k)));
        break;
    }
    case Kind::Coast: {
        const double fade = std::exp(-dt / t::scroller_momentumTauMs), v = m_v * fade;
        const double pos = m_from + m_v * t::scroller_momentumTauMs * (1 - fade);
        const double edge = std::clamp(pos, b.min, std::max(b.min, b.max));
        if (pos != edge) {
            put(edge);
            bounce(edge, 0, v);
        } else {
            if (std::abs(v) < t::scroller_momentumMin)
                m_kind = Kind::Rest;
            put(pos);
        }
        break;
    }
    case Kind::Bounce: {
        const double w = 2 * std::numbers::pi / t::scroller_bounceResponse / 1000;
        const double off = (m_from + (m_v + w * m_from) * dt) * std::exp(-w * dt);
        const bool done = std::abs(off) < 0.5 && dt > 1 / w;
        if (done)
            m_kind = Kind::Rest;
        put(done ? m_to : m_to + off);
        break;
    }
    case Kind::Fingers:
    case Kind::Rest:
        return false;
    }
    return moving();
}

void Axis::hover(bool in)
{
    if (in == m_hovered || (in && !shown()))
        return;
    m_hovered = in;
    if (!in && m_scrollable) {   // goes a while after the pointer has left
        m_active = true;
        m_idle.start();
    }
    Q_EMIT changed();
}

void Axis::press(double at, bool option)
{
    if (!m_scrollable)
        return;
    m_pressed = true;
    m_at = at;
    m_kind = Kind::Rest;
    if (at >= m_knob.start && at <= m_knob.start + m_knob.length) {
        m_grab = at - m_knob.start;
    } else if (Prefs::instance()->jumpsToSpot(option)) {   // and goes on as a drag
        m_grab = m_knob.length / 2;
        drag(at);
    } else {
        m_grab = -1;
        m_pageBy = at < m_knob.start ? -1 : 1;
        page();
        m_repeat.start(int(t::scroller_holdMs));
    }
    Q_EMIT changed();
}

void Axis::page()   // a screenful, a little of the last one stays in sight; held down until the knob is under the pointer
{
    const Bounds b = bounds();
    const double base = m_kind == Kind::Glide ? m_to : position();
    const Knob k = knob(m_track, b, base);
    if (m_pageBy < 0 ? m_at >= k.start : m_at <= k.start + k.length)
        return;
    glideTo(base + m_pageBy * b.view * 0.9);
}

void Axis::drag(double at)
{
    m_at = at;
    if (m_pressed && m_grab >= 0)
        put(positionAt(at - m_grab, m_track, bounds()));
}

void Axis::release()
{
    m_pressed = false;
    m_repeat.stop();
    m_active = m_scrollable;
    m_idle.start();
    Q_EMIT changed();
}

// ---------------------------------------------------------------- wheel events
bool Wheel::handle(QWheelEvent *e, Axis *h, Axis *v)
{
    const bool canH = h && h->scrollable(), canV = v && v->scrollable();
    const double ms = double(e->timestamp());
    const auto each = [&](auto f) {
        if (canH) f(h);
        if (canV) f(v);
    };
    // Fingers only where their coming and going is told: scrolling from a program (remote control, KDE Connect) calls itself a
    // touchpad and never says when it is over, and the page stayed stretched
    const bool fingers = e->phase() != Qt::NoScrollPhase;
    if (e->modifiers() & (Qt::ControlModifier | Qt::MetaModifier))
        return false;   // zooming
    QPointF d = e->hasPixelDelta() ? QPointF(e->pixelDelta()) : QPointF(e->angleDelta()) / 120 * t::scroller_wheelStep;
    if (!fingers) {
        d = QPointF(e->angleDelta()) / 120 * t::scroller_wheelStep;
        if (canH && qFuzzyIsNull(d.x()) && (!canV || (e->modifiers() & Qt::ShiftModifier)))
            d = {d.y(), 0};   // a strip, or Shift: sideways
        const bool sideways = canH && !qFuzzyIsNull(d.x()), down = canV && !qFuzzyIsNull(d.y());
        if (sideways) h->notch(d.x());
        if (down) v->notch(d.y());
        return sideways || down;
    }
    if (e->phase() == Qt::ScrollBegin || !m_down) {
        m_down = e->phase() != Qt::ScrollEnd;
        m_lock = Lock::Open;
        each([](Axis *a) { a->fingersDown(); });
    }
    if (m_lock == Lock::Open && !d.isNull()) {
        const bool down = std::abs(d.y()) >= std::abs(d.x());
        m_lock = canH && canV ? Lock::Both : down && canV ? Lock::Vertical : !down && canH ? Lock::Horizontal : Lock::Not;
        if (m_lock == Lock::Both && std::abs(d.y()) > 3 * std::abs(d.x())) m_lock = Lock::Vertical;
        else if (m_lock == Lock::Both && std::abs(d.x()) > 3 * std::abs(d.y())) m_lock = Lock::Horizontal;
    }
    if (canH && (m_lock == Lock::Horizontal || m_lock == Lock::Both) && !qFuzzyIsNull(d.x())) h->fingersMove(d.x(), ms);
    if (canV && (m_lock == Lock::Vertical || m_lock == Lock::Both) && !qFuzzyIsNull(d.y())) v->fingersMove(d.y(), ms);
    if (e->phase() == Qt::ScrollEnd) {
        m_down = false;
        each([&](Axis *a) { a->fingersUp(ms); });
        return false;   // a view around this one may be the one that has been moving
    }
    return m_lock != Lock::Open && m_lock != Lock::Not;
}

} // namespace ShelfScroll
