#include "hovertext.h"
#include "speech.h"

#include <QCoreApplication>
#include <QDBusArgument>
#include <QDBusMessage>
#include <QDBusReply>
#include <QDBusServiceWatcher>
#include <QElapsedTimer>
#include <QPoint>
#include <QRect>
#include <QThreadPool>
#include <QTimer>

#include <algorithm>
#include <utility>

using namespace Qt::StringLiterals;

static constexpr int kWait = 400, kSearch = 300, kMost = 400;   // ms for one answer, for the search; characters

// ---------------------------------------------------------------- AT-SPI
namespace
{
struct Ref { QString service, path; bool ok() const { return !service.isEmpty() && !path.isEmpty() && !path.endsWith(u"/null"); } };

QDBusMessage call(const QDBusConnection &bus, const Ref &r, const QString &iface, const QString &method, const QVariantList &args = {})
{
    auto m = QDBusMessage::createMethodCall(r.service, r.path, iface, method);
    m.setArguments(args);
    return bus.call(m, QDBus::Block, kWait);
}

const QString kAccessible = u"org.a11y.atspi.Accessible"_s, kComponent = u"org.a11y.atspi.Component"_s, kText = u"org.a11y.atspi.Text"_s;

QVariant propertyOf(const QDBusConnection &bus, const Ref &r, const QString &iface, const QString &name)
{
    const QDBusMessage m = call(bus, r, u"org.freedesktop.DBus.Properties"_s, u"Get"_s, {iface, name});
    return m.type() == QDBusMessage::ReplyMessage && !m.arguments().isEmpty() ? m.arguments().constFirst().value<QDBusVariant>().variant() : QVariant();
}

Ref ref(const QDBusArgument &a)
{
    QString service;
    QDBusObjectPath path;
    a.beginStructure();
    a >> service >> path;
    a.endStructure();
    return {service, path.path()};
}

QList<Ref> childrenOf(const QDBusConnection &bus, const Ref &r)
{
    QList<Ref> out;
    const QDBusMessage m = call(bus, r, kAccessible, u"GetChildren"_s);
    if (m.signature() != u"a(so)") return out;
    const auto a = m.arguments().constFirst().value<QDBusArgument>();
    a.beginArray();
    while (!a.atEnd() && out.size() < 200) out << ref(a);
    a.endArray();
    return out;
}

QRect boxOf(const QDBusConnection &bus, const Ref &r)
{
    const QDBusMessage m = call(bus, r, kComponent, u"GetExtents"_s, {1u});
    if (m.signature() != u"(iiii)") return {};
    int x = 0, y = 0, w = 0, h = 0;
    const auto a = m.arguments().constFirst().value<QDBusArgument>();
    a.beginStructure();
    a >> x >> y >> w >> h;
    a.endStructure();
    return QRect(x, y, w, h);
}

// Qt often says that nothing is there where there is something, or names an empty thing that lies over the text: then everything
// that is shown there is gathered
struct Hit { Ref ref; qint64 area; };
struct Search { QPoint at; QElapsedTimer clock; QList<Hit> hits; };
void search(const QDBusConnection &bus, const Ref &r, Search &s, int depth = 0)
{
    if (depth > 40) return;
    for (const Ref &c : childrenOf(bus, r)) {
        if (s.clock.elapsed() > kSearch) return;
        const QRect box = boxOf(bus, c);
        if (!box.isEmpty() && !box.contains(s.at)) continue;
        const QDBusMessage m = call(bus, c, kAccessible, u"GetState"_s);   // au: the first word's bit 25 = SHOWING; closed menus aren't
        const QList<uint> state = m.type() == QDBusMessage::ReplyMessage ? qdbus_cast<QList<uint>>(m.arguments().constFirst()) : QList<uint>();
        if (state.isEmpty() || !(state.constFirst() & (1u << 25))) continue;
        if (!box.isEmpty()) s.hits << Hit{c, qint64(box.width()) * box.height()};
        search(bus, c, s, depth + 1);
    }
}

// The character at that point. Qt's GetOffsetAtPoint answers -1 for its own text fields, so then it is looked for by the boxes of
// the characters, which stand in reading order
int offsetAt(const QDBusConnection &bus, const Ref &at, QPoint p, int count)
{
    const QDBusReply<int> offset = call(bus, at, kText, u"GetOffsetAtPoint"_s, {p.x(), p.y(), 1u});
    if (offset.isValid() && offset.value() >= 0) return offset.value();
    const auto box = [&](int i) {
        const QDBusMessage m = call(bus, at, kText, u"GetCharacterExtents"_s, {i, 1u});
        const QVariantList a = m.arguments();
        return m.type() == QDBusMessage::ReplyMessage && a.size() == 4 ? QRect(a[0].toInt(), a[1].toInt(), a[2].toInt(), a[3].toInt()) : QRect();
    };
    int low = 0, high = count - 1;
    while (low < high) {
        const int mid = low + (high - low + 1) / 2;
        const QRect b = box(mid);
        if (b.height() <= 0) return -1;
        if (b.top() > p.y() || (b.bottom() >= p.y() && b.left() > p.x())) high = mid - 1;
        else low = mid;
    }
    const QRect b = box(low);
    return b.height() > 0 && b.top() <= p.y() && b.bottom() >= p.y() ? low : -1;
}

// what one thing says at that point; `secret` = it is a password
QString textOf(const QDBusConnection &bus, const Ref &at, QPoint p, bool &secret, bool *onlyName = nullptr)
{
    const QDBusReply<uint> role = call(bus, at, kAccessible, u"GetRole"_s);
    secret = !role.isValid() || role.value() == 40;           // ATSPI_ROLE_PASSWORD_TEXT; no answer: don't know
    if (secret) return {};
    if (const int count = propertyOf(bus, at, kText, u"CharacterCount"_s).toInt(); count > 0) {
        if (const int offset = offsetAt(bus, at, p, count); offset >= 0) {
            const QDBusMessage line = call(bus, at, kText, u"GetStringAtOffset"_s, {offset, 3u});   // ATSPI_TEXT_GRANULARITY_LINE
            if (line.type() == QDBusMessage::ReplyMessage && !line.arguments().isEmpty())
                if (const QString s = line.arguments().constFirst().toString().trimmed(); !s.isEmpty()) return s.left(kMost);
        }
        if (count <= kMost) {
            const QDBusReply<QString> all = call(bus, at, kText, u"GetText"_s, {0, count});
            const QString s = all.value().trimmed();
            // Qt's text fields say the same height for each of their lines: which one is under the pointer can't be told
            if (!s.isEmpty() && !(role.value() == 61 && s.contains(u'\n'))) return s;   // ATSPI_ROLE_TEXT
        }
        if (role.value() == 61) return {};
    }
    if (onlyName) *onlyName = true;
    return propertyOf(bus, at, kAccessible, u"Name"_s).toString().trimmed().left(kMost);
}

QDBusConnection a11yBus()
{
    const QDBusReply<QString> address = QDBusConnection::sessionBus().call(QDBusMessage::createMethodCall(u"org.a11y.Bus"_s, u"/org/a11y/bus"_s, u"org.a11y.Bus"_s, u"GetAddress"_s), QDBus::Block, 2000);
    return QDBusConnection::connectToBus(address.value(), u"shelf-hovertext"_s);
}
}

QString HoverText::read(const Place &p)
{
    QDBusConnection bus(u"shelf-hovertext"_s);
    if (!bus.isConnected()) bus = a11yBus();
    if (!bus.isConnected()) return {};
    // the window: of that process, with that name or else that size. A Flatpak's process is its proxy's, so then the name decides
    Ref window;
    int best = 0;
    for (const Ref &app : childrenOf(bus, {u"org.a11y.atspi.Registry"_s, u"/org/a11y/atspi/accessible/root"_s})) {
        const QDBusReply<uint> pid = call(bus, {u"org.freedesktop.DBus"_s, u"/org/freedesktop/DBus"_s}, u"org.freedesktop.DBus"_s, u"GetConnectionUnixProcessID"_s, {app.service});
        const bool its = pid.isValid() && int(pid.value()) == p.pid;
        for (const Ref &w : childrenOf(bus, app)) {
            const bool name = !p.caption.isEmpty() && propertyOf(bus, w, kAccessible, u"Name"_s).toString() == p.caption;
            if (!its && !name) continue;
            const QRect s = boxOf(bus, w);
            const bool size = qAbs(s.width() - p.size.width()) < 3 && qAbs(s.height() - p.size.height()) < 3;
            const int score = (its ? 4 : 0) + (name ? 2 : 0) + (size ? 1 : 0);
            if (score > best && (name || size)) { best = score; window = w; }
        }
    }
    if (!window.ok()) return {};
    const int x = int(p.in.x()), y = int(p.in.y());
    Ref at = window;
    for (int depth = 0; depth < 50; ++depth) {
        const QDBusMessage m = call(bus, at, kComponent, u"GetAccessibleAtPoint"_s, {x, y, 1u});
        if (m.signature() != u"(so)") break;
        const Ref next = ref(m.arguments().constFirst().value<QDBusArgument>());
        if (!next.ok() || next.path == at.path) break;
        at = next;
    }
    bool secret = false;
    if (at.path != window.path) {                             // the window's own name is no text in it
        const QString text = textOf(bus, at, {x, y}, secret);
        if (secret || !text.isEmpty()) return text;
    }
    Search all{{x, y}, {}, {}};
    all.clock.start();
    search(bus, window, all);
    std::stable_sort(all.hits.begin(), all.hits.end(), [](const Hit &a, const Hit &b) { return a.area < b.area; });
    QString name;                                             // the smallest that says something; of two alike, the one with text in it
    qint64 named = 0;                                         // (a scroll area and its viewport)
    for (const Hit &h : std::as_const(all.hits)) {
        if (named > 0 && h.area > named * 5 / 4) break;
        bool onlyName = false;
        const QString text = textOf(bus, h.ref, {x, y}, secret, &onlyName);
        if (secret) return {};
        if (text.isEmpty()) continue;
        if (!onlyName) return text;
        if (name.isEmpty()) { name = text; named = h.area; }
    }
    return name;
}

// ---------------------------------------------------------------- the shell's side
static const QString kKWin = u"org.kde.KWin"_s, kGlass = u"/ShelfGlass"_s, kIface = u"org.shelf.Glass"_s;

HoverText::HoverText(QObject *parent)
    : QObject(parent)
{
}

HoverText *HoverText::create(QQmlEngine *, QJSEngine *)
{
    static auto *one = new HoverText(QCoreApplication::instance());
    QJSEngine::setObjectOwnership(one, QJSEngine::CppOwnership);
    return one;
}

void HoverText::tellKWin()
{
    auto m = QDBusMessage::createMethodCall(kKWin, kGlass, kIface, u"SetHoverText"_s);
    m << m_on;
    m.setAutoStartService(false);
    QDBusConnection::sessionBus().call(m, QDBus::NoBlock);
}

void HoverText::setOn(bool on)
{
    if (on == m_on) return;
    m_on = on;
    auto bus = QDBusConnection::sessionBus();
    static QDBusServiceWatcher *kwin = nullptr;
    if (on) {
        bus.connect(kKWin, kGlass, kIface, u"HoverTextAt"_s, this, SLOT(onAt(int,QString,double,double,double,double,QString,double,double)));
        bus.connect(kKWin, kGlass, kIface, u"HoverTextGone"_s, this, SLOT(onGone()));
        Accessibles::publish(u"IsEnabled"_s, true);
        if (!kwin) {
            kwin = new QDBusServiceWatcher(kKWin, bus, QDBusServiceWatcher::WatchForRegistration, this);
            connect(kwin, &QDBusServiceWatcher::serviceRegistered, this, [this] {
                if (m_on) QTimer::singleShot(2000, this, &HoverText::tellKWin);   // its effects come after its name
            });
        }
    } else {
        bus.disconnect(kKWin, kGlass, kIface, u"HoverTextAt"_s, this, SLOT(onAt(int,QString,double,double,double,double,QString,double,double)));
        bus.disconnect(kKWin, kGlass, kIface, u"HoverTextGone"_s, this, SLOT(onGone()));
        onGone();
    }
    tellKWin();
}

void HoverText::onAt(int pid, const QString &caption, double x, double y, double w, double h, const QString &screen, double sx, double sy)
{
    m_held = true;
    m_next = {pid, caption, {x, y}, {w, h}, screen, {sx, sy}};
    if (m_busy) m_again = true;
    else ask(m_next);
}

void HoverText::onGone()
{
    m_held = m_again = false;
    if (m_text.isEmpty()) return;
    m_text.clear();
    Q_EMIT changed();
}

void HoverText::ask(const Place &place)
{
    m_busy = true;
    QThreadPool::globalInstance()->start([this, place] {
        const QString text = read(place);
        QMetaObject::invokeMethod(this, [this, place, text] {
            m_busy = false;
            if (m_held && (text != m_text || place.on != m_at || place.screen != m_screen)) {
                m_text = text;
                m_at = place.on;
                m_screen = place.screen;
                Q_EMIT changed();
            }
            if (std::exchange(m_again, false) && m_held) ask(m_next);
        });
    });
}
