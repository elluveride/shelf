#include "nightshift.h"
#include "kdeconfig.h"
#include "nightuntil.h"

#include <QDBusConnection>
#include <QDBusMessage>
#include <QDBusVariant>
#include <QDBusArgument>
#include <QTime>

#include <algorithm>
#include <cmath>

using namespace Qt::StringLiterals;

static QVariantMap kwinNightLight(const QString &method, const QVariantList &args)
{
    const QString service = u"org.kde.KWin"_s, path = u"/org/kde/KWin/NightLight"_s, iface = u"org.kde.KWin.NightLight"_s;
    QDBusMessage msg;
    if (method == u"GetAll") {
        msg = QDBusMessage::createMethodCall(service, path, u"org.freedesktop.DBus.Properties"_s, u"GetAll"_s);
        msg << iface;
    } else {
        msg = QDBusMessage::createMethodCall(service, path, iface, method);
        for (const QVariant &a : args)
            msg << a;
    }
    const QDBusMessage r = QDBusConnection::sessionBus().call(msg, QDBus::Block, 1500);
    if (r.type() != QDBusMessage::ReplyMessage)
        return {};
    if (method == u"GetAll")
        return r.arguments().isEmpty() ? QVariantMap() : qdbus_cast<QVariantMap>(r.arguments().constFirst());
    return {{u"ok"_s, true}};
}

NightShiftBackend::NightShiftBackend(QObject *parent)
    : NightShiftBackend(kwinNightLight, true, parent)
{
}

NightShiftBackend::NightShiftBackend(Call call, bool notify, QObject *parent)
    : QObject(parent), m_call(std::move(call)), m_notify(notify)
{
    refresh();
}

NightShiftBackend *NightShiftBackend::create(QQmlEngine *, QJSEngine *)
{
    static auto *instance = new NightShiftBackend(nullptr);
    QJSEngine::setObjectOwnership(instance, QJSEngine::CppOwnership);
    return instance;
}

void NightShiftBackend::refresh()
{
    m_live = m_call ? m_call(u"GetAll"_s, {}) : QVariantMap();
    Q_EMIT changed();
}

QString NightShiftBackend::schedule() const
{
    NightUntil::Before now{KdeConfig::read(u"kwinrc"_s, u"NightColor"_s, u"Active"_s, u"false"_s) == u"true",
                           KdeConfig::read(u"kwinrc"_s, u"NightColor"_s, u"Mode"_s, u"DarkLight"_s)};
    if (untilTomorrow())   // the schedule is what comes back
        now = NightUntil::before();
    if (!now.active)
        return u"off"_s;
    if (now.mode == u"Constant")
        return u"always"_s;
    return KdeConfig::read(u"knighttimerc"_s, u"General"_s, u"Source"_s, u"Location"_s) == u"Times" ? u"custom"_s : u"sunset"_s;
}

bool NightShiftBackend::untilTomorrow() const { return NightUntil::at().isValid(); }

QDateTime NightShiftBackend::until() const
{
    const QDateTime at = NightUntil::at();
    return at.isValid() ? at : NightUntil::next(QTime::fromString(to(), u"HH:mm"_s), QDateTime::currentDateTime());
}

void NightShiftBackend::setUntilTomorrow(bool on)
{
    if (on == untilTomorrow())
        return;
    if (on)
        NightUntil::start(until(), m_notify);
    else
        NightUntil::stop(true, m_notify);
    refresh();
}

static QString hhmm(const QString &stored, const QString &fallback)
{
    QTime t = QTime::fromString(stored, u"HH:mm:ss"_s);
    if (!t.isValid())
        t = QTime::fromString(stored, u"HH:mm"_s);
    return t.isValid() ? t.toString(u"HH:mm"_s) : fallback;
}

QString NightShiftBackend::from() const { return hhmm(KdeConfig::read(u"knighttimerc"_s, u"Times"_s, u"SunsetStart"_s), u"22:00"_s); }
QString NightShiftBackend::to() const { return hhmm(KdeConfig::read(u"knighttimerc"_s, u"Times"_s, u"SunriseStart"_s), u"07:00"_s); }

int NightShiftBackend::temperature() const
{
    const int k = KdeConfig::read(u"kwinrc"_s, u"NightColor"_s, u"NightTemperature"_s, u"4500"_s).toInt();
    return k > 0 ? std::clamp(k, warmest(), coolest()) : 4500;
}

void NightShiftBackend::setSchedule(const QString &s)
{
    if (s == schedule() || !(s == u"off" || s == u"sunset" || s == u"custom" || s == u"always"))
        return;
    NightUntil::stop(false, m_notify);   // a schedule that is chosen counts from now on
    if (s == u"off") {
        KdeConfig::write(u"kwinrc"_s, u"NightColor"_s, u"Active"_s, false, m_notify);
    } else {
        if (s == u"sunset" || s == u"custom") {
            KdeConfig::write(u"knighttimerc"_s, u"General"_s, u"Source"_s, s == u"custom" ? u"Times"_s : u"Location"_s, m_notify);
            if (s == u"custom") {   // make the default window explicit, so knighttimed and this pane agree
                KdeConfig::write(u"knighttimerc"_s, u"Times"_s, u"SunsetStart"_s, QString(from() + u":00"_s), m_notify);
                KdeConfig::write(u"knighttimerc"_s, u"Times"_s, u"SunriseStart"_s, QString(to() + u":00"_s), m_notify);
            }
        }
        KdeConfig::write(u"kwinrc"_s, u"NightColor"_s, u"Mode"_s, s == u"always" ? u"Constant"_s : u"DarkLight"_s, m_notify);
        KdeConfig::write(u"kwinrc"_s, u"NightColor"_s, u"Active"_s, true, m_notify);
    }
    refresh();
}

static bool validHhMm(const QString &s) { return s.size() == 5 && QTime::fromString(s, u"HH:mm"_s).isValid(); }

void NightShiftBackend::setFrom(const QString &t)
{
    if (!validHhMm(t) || t == from())
        return;
    KdeConfig::write(u"knighttimerc"_s, u"Times"_s, u"SunsetStart"_s, QString(t + u":00"_s), m_notify);
    refresh();
}

void NightShiftBackend::setTo(const QString &t)
{
    if (!validHhMm(t) || t == to())
        return;
    KdeConfig::write(u"knighttimerc"_s, u"Times"_s, u"SunriseStart"_s, QString(t + u":00"_s), m_notify);
    refresh();
}

void NightShiftBackend::setTemperature(int k)
{
    k = int(std::lround(std::clamp(k, warmest(), coolest()) / 100.0) * 100);
    if (k == temperature())
        return;
    KdeConfig::write(u"kwinrc"_s, u"NightColor"_s, u"NightTemperature"_s, k, m_notify);
    refresh();
}

void NightShiftBackend::preview(int k)
{
    if (live() && m_call)
        m_call(u"preview"_s, {QVariant::fromValue(uint(std::clamp(k, warmest(), coolest())))});
}

void NightShiftBackend::stopPreview()
{
    if (live() && m_call)
        m_call(u"stopPreview"_s, {});
}
