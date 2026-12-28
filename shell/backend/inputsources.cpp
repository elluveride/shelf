#include "inputsources.h"

#include <QCoreApplication>
#include <QDBusArgument>
#include <QDBusMessage>
#include <QDBusPendingCallWatcher>
#include <QDBusPendingReply>
#include <QDBusServiceWatcher>
#include <QSettings>
#include <QStandardPaths>

using namespace Qt::StringLiterals;

namespace
{
const QString Service = u"org.kde.keyboard"_s, Path = u"/Layouts"_s, Iface = u"org.kde.KeyboardLayouts"_s;
}

InputSources::InputSources(QDBusConnection bus, const QString &kxkbrc, QObject *parent)
    : QObject(parent), m_bus(std::move(bus))
    , m_file(kxkbrc.isEmpty() ? QStandardPaths::writableLocation(QStandardPaths::GenericConfigLocation) + u"/kxkbrc"_s : kxkbrc)
{
    if (!m_bus.isConnected())
        return;
    m_bus.connect(Service, Path, Iface, u"layoutChanged"_s, this, SLOT(layoutChanged(uint)));
    m_bus.connect(Service, Path, Iface, u"layoutListChanged"_s, this, SLOT(refresh()));
    m_bus.connect(QString(), u"/ScreenSaver"_s, u"org.freedesktop.ScreenSaver"_s, u"ActiveChanged"_s, this, SLOT(setLocked(bool)));
    auto *owner = new QDBusServiceWatcher(Service, m_bus, QDBusServiceWatcher::WatchForRegistration, this);
    connect(owner, &QDBusServiceWatcher::serviceRegistered, this, &InputSources::refresh);
    refresh();
}

InputSources *InputSources::instance()
{
    static auto *one = new InputSources(QCoreApplication::instance());
    return one;
}

InputSources *InputSources::create(QQmlEngine *, QJSEngine *)
{
    QJSEngine::setObjectOwnership(instance(), QJSEngine::CppOwnership);
    return instance();
}

void InputSources::refresh()
{
    auto *w = new QDBusPendingCallWatcher(m_bus.asyncCall(QDBusMessage::createMethodCall(Service, Path, Iface, u"getLayoutsList"_s)), this);
    connect(w, &QDBusPendingCallWatcher::finished, this, [this, w] {
        w->deleteLater();
        const QDBusMessage r = w->reply();
        if (r.type() != QDBusMessage::ReplyMessage || r.signature() != u"a(sss)")
            return;
        const QSettings conf(m_file, QSettings::IniFormat);   // KWin names the layout, not its variant
        // a list with commas comes back as one
        const auto text = [&conf](const QString &key) { return conf.value(key).toStringList().join(u','); };
        const QList<KeyLayout> stored = KeyLayouts::parse(text(u"Layout/LayoutList"_s), text(u"Layout/VariantList"_s));
        QList<Entry> list;
        const QDBusArgument a = r.arguments().constFirst().value<QDBusArgument>();
        a.beginArray();
        while (!a.atEnd()) {
            QString code, own, name;
            a.beginStructure();
            a >> code >> own >> name;
            a.endStructure();
            KeyLayout l{code, {}};
            if (const KeyLayout s = stored.value(list.size()); s.layout == code)
                l = s;
            list << Entry{l, l == KeyLayout{u"us"_s, {}} ? u"U.S."_s : name};
        }
        a.endArray();
        m_layouts = list;
        m_before = -1;
        auto *c = new QDBusPendingCallWatcher(m_bus.asyncCall(QDBusMessage::createMethodCall(Service, Path, Iface, u"getLayout"_s)), this);
        connect(c, &QDBusPendingCallWatcher::finished, this, [this, c] {
            c->deleteLater();
            const QDBusPendingReply<uint> i = *c;
            if (!i.isError())
                m_current = int(i.value());
            Q_EMIT changed();
        });
    });
}

QVariantList InputSources::sources() const
{
    QVariantList out;
    for (qsizetype i = 0; i < m_layouts.size(); ++i)
        out << QVariantMap{{u"name"_s, m_layouts.at(i).name}, {u"badge"_s, KeyLayouts::badge(m_layouts.at(i).layout)}, {u"current"_s, i == m_current}};
    return out;
}

QString InputSources::badge() const { return KeyLayouts::badge(m_layouts.value(m_current).layout); }
QString InputSources::name() const { return m_layouts.value(m_current).name; }

void InputSources::setCurrent(int index)
{
    QDBusMessage m = QDBusMessage::createMethodCall(Service, Path, Iface, u"setLayout"_s);
    m << uint(index);
    m_bus.asyncCall(m);   // layoutChanged answers
}

void InputSources::select(int index)
{
    if (index >= 0 && index < m_layouts.size() && index != m_current)
        setCurrent(index);
}

void InputSources::step(int by)
{
    if (const int n = int(m_layouts.size()); n > 1)
        setCurrent(((m_current + by) % n + n) % n);
}

void InputSources::previous()
{
    if (m_before >= 0 && m_before < m_layouts.size() && m_before != m_current)
        setCurrent(m_before);
    else
        step(1);
}

void InputSources::layoutChanged(uint index)
{
    if (int(index) == m_current)
        return;
    m_before = m_current;
    m_current = int(index);
    Q_EMIT changed();
}

void InputSources::setLocked(bool locked)
{
    if (!locked) {
        if (const int old = std::exchange(m_beforeLock, -1); old >= 0)
            select(old);
        return;
    }
    if (m_beforeLock >= 0 || !available() || KeyLayouts::typesLatin(m_layouts.value(m_current).layout))
        return;
    for (int i = 0; i < m_layouts.size(); ++i)
        if (KeyLayouts::typesLatin(m_layouts.at(i).layout)) {
            m_beforeLock = m_current;
            setCurrent(i);
            return;
        }
}
