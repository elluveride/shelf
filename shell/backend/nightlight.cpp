#include "nightlight.h"

#include <KConfig>
#include <KConfigGroup>

#include <QDBusConnection>
#include <QDBusMessage>
#include <QDBusPendingCallWatcher>
#include <QDBusPendingReply>

using namespace Qt::StringLiterals;

static const QString kService = u"org.kde.KWin"_s, kPath = u"/org/kde/KWin/NightLight"_s, kIface = u"org.kde.KWin.NightLight"_s,
                     kProps = u"org.freedesktop.DBus.Properties"_s;

NightLight::NightLight(QObject *parent)
    : QObject(parent)
{
    QDBusConnection::sessionBus().connect(kService, kPath, kProps, u"PropertiesChanged"_s, this,
                                          SLOT(onPropertiesChanged(QString,QVariantMap,QStringList)));
    refresh();
}

void NightLight::refresh()
{
    auto m = QDBusMessage::createMethodCall(kService, kPath, kProps, u"GetAll"_s);
    m << kIface;
    m.setAutoStartService(false);
    auto *w = new QDBusPendingCallWatcher(QDBusConnection::sessionBus().asyncCall(m, 3000), this);
    connect(w, &QDBusPendingCallWatcher::finished, this, [this, w] {
        w->deleteLater();
        const QDBusPendingReply<QVariantMap> r = *w;
        if (!r.isValid())
            return;
        m_live = r.value();
        Q_EMIT changed();
    });
}

void NightLight::onPropertiesChanged(const QString &iface, const QVariantMap &values, const QStringList &invalidated)
{
    if (iface != kIface)
        return;
    m_live.insert(values);
    if (!invalidated.isEmpty())
        refresh();
    if (m_paused && m_live.value(u"daylight"_s).toBool())   // that night is over: the next one is warm again
        resume();
    Q_EMIT changed();
}

bool NightLight::isOn(const QVariantMap &live)
{
    if (!live.value(u"enabled"_s).toBool() || live.value(u"inhibited"_s).toBool())
        return false;
    // by day KWin calls itself running too: what counts is whether it warms the picture (KWin's NightLightMode: 0 =
    // Constant, 1 = DarkLight)
    return live.value(u"mode"_s, 1u).toUInt() == 0 || !live.value(u"daylight"_s).toBool();
}

NightLight::Step NightLight::next(const QVariantMap &live, const Config &now, const Config &before)
{
    if (isOn(live)) {
        if (!now.constant)
            return {.kind = Step::Pause};
        if (before.active && !before.constant)   // back to the schedule, which may say warm right now
            return {.kind = Step::Write, .config = before, .pause = !live.value(u"daylight"_s).toBool()};
        return {.kind = Step::Write, .config = {.active = false, .constant = before.constant}};
    }
    if (now.active && live.value(u"inhibited"_s).toBool())
        return {.kind = Step::Resume};
    return {.kind = Step::Write, .config = {.active = true, .constant = true}};
}

static NightLight::Config readConfig(const KConfigGroup &g, const char *active, const char *mode)
{
    return {.active = g.readEntry(active, false), .constant = g.readEntry(mode, QString()) == u"Constant"};
}

void NightLight::toggle()
{
    if (!available())
        return;
    KConfig kwin(u"kwinrc"_s, KConfig::FullConfig);
    KConfig own(u"shelf/nightshift"_s, KConfig::SimpleConfig);
    KConfigGroup g = kwin.group(u"NightColor"_s), mine = own.group(u"Before"_s);
    const Config now = readConfig(g, "Active", "Mode"), before = readConfig(mine, "Active", "Mode");
    const Step s = next(m_live, now, before);
    switch (s.kind) {
    case Step::Pause:
        pause();
        break;
    case Step::Resume:
        resume();
        break;
    case Step::Write: {
        const auto mode = [](const Config &c) { return c.constant ? u"Constant"_s : u"DarkLight"_s; };
        if (s.config.active && s.config.constant) {
            mine.writeEntry("Active", now.active);
            mine.writeEntry("Mode", mode(now));
        } else {
            own.deleteGroup(u"Before"_s);
        }
        own.deleteGroup(u"Until"_s);   // "until tomorrow" (nightuntil.h) ends with a click here
        own.sync();
        if (s.pause)
            pause();
        else
            resume();
        g.writeEntry("Mode", mode(s.config), KConfig::Persistent | KConfig::Notify);
        g.writeEntry("Active", s.config.active, KConfig::Persistent | KConfig::Notify);
        kwin.sync();
        break;
    }
    }
}

// KWin drops the inhibition by itself when the shell leaves the bus
void NightLight::pause()
{
    if (m_paused)
        return;
    m_paused = true;
    auto *w = new QDBusPendingCallWatcher(QDBusConnection::sessionBus().asyncCall(
        QDBusMessage::createMethodCall(kService, kPath, kIface, u"inhibit"_s), 3000), this);
    connect(w, &QDBusPendingCallWatcher::finished, this, [this, w] {
        w->deleteLater();
        const QDBusPendingReply<uint> r = *w;
        m_cookie = r.isValid() ? r.value() : 0;
        if (!r.isValid())
            m_paused = false;
        else if (!m_paused) {   // resumed before the answer came
            m_paused = true;
            resume();
        }
    });
}

void NightLight::resume()
{
    if (!m_paused)
        return;
    m_paused = false;
    if (!m_cookie)
        return;
    auto m = QDBusMessage::createMethodCall(kService, kPath, kIface, u"uninhibit"_s);
    m << m_cookie;
    m_cookie = 0;
    QDBusConnection::sessionBus().asyncCall(m);
}
