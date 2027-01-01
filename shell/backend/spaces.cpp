#include "spaces.h"

#include <QDBusArgument>
#include <QDBusConnection>
#include <QDBusMessage>
#include <QDBusPendingCallWatcher>
#include <QDBusPendingReply>
#include <QDBusVariant>

#include <algorithm>

using namespace Qt::StringLiterals;

static const QString kKWin = u"org.kde.KWin"_s, kPath = u"/VirtualDesktopManager"_s, kIface = u"org.kde.KWin.VirtualDesktopManager"_s,
                     kGlassPath = u"/ShelfGlass"_s, kGlass = u"org.shelf.Glass"_s;

void Spaces::setWatching(bool on)
{
    if (on == m_watching) return;
    m_watching = on;
    auto bus = QDBusConnection::sessionBus();
    const auto wire = [&](auto f) {
        for (const auto &name : {u"desktopCreated"_s, u"desktopRemoved"_s, u"desktopDataChanged"_s, u"desktopMoved"_s, u"countChanged"_s})
            (bus.*f)(kKWin, kPath, kIface, name, this, SLOT(refresh()));
        (bus.*f)(kKWin, kPath, kIface, u"currentChanged"_s, this, SLOT(onCurrent(QString)));
        (bus.*f)(kKWin, kGlassPath, kGlass, u"SpacesShown"_s, this, SLOT(onShown(QStringList)));
    };
    using F = bool (QDBusConnection::*)(const QString &, const QString &, const QString &, const QString &, QObject *, const char *);
    wire(on ? static_cast<F>(&QDBusConnection::connect) : static_cast<F>(&QDBusConnection::disconnect));
    if (on) refresh();
    else setList({});
    Q_EMIT watchingChanged();
}

void Spaces::refresh()
{
    const auto get = [this](const QString &path, const QString &iface, const QString &name, auto done) {
        auto m = QDBusMessage::createMethodCall(kKWin, path, u"org.freedesktop.DBus.Properties"_s, u"Get"_s);
        m << iface << name;
        m.setAutoStartService(false);
        auto *w = new QDBusPendingCallWatcher(QDBusConnection::sessionBus().asyncCall(m, 3000), this);
        connect(w, &QDBusPendingCallWatcher::finished, this, [this, w, done] {
            w->deleteLater();
            if (const QDBusPendingReply<QDBusVariant> r = *w; r.isValid() && m_watching) done(r.value().variant());
        });
    };
    get(kPath, kIface, u"desktops"_s, [this](const QVariant &v) {
        QList<Space> list;
        const auto a = v.value<QDBusArgument>();
        a.beginArray();
        while (!a.atEnd()) {
            int position = 0;
            Space s;
            a.beginStructure();
            a >> position >> s.id >> s.name;
            a.endStructure();
            list << s;
        }
        a.endArray();
        setList(list);
    });
    get(kPath, kIface, u"current"_s, [this](const QVariant &v) { onCurrent(v.toString()); });
    get(kGlassPath, kGlass, u"Spaces"_s, [this](const QVariant &v) { onShown(v.toStringList()); });
}

void Spaces::onCurrent(const QString &id)
{
    if (id == m_current) return;
    m_current = id;
    Q_EMIT shownChanged();
}

void Spaces::onShown(const QStringList &list)
{
    QVariantMap now;
    for (const QString &e : list)
        if (const qsizetype at = e.lastIndexOf(u'='); at > 0) now.insert(e.left(at), e.mid(at + 1));
    if (now == m_shown) return;
    m_shown = now;
    Q_EMIT shownChanged();
}

void Spaces::setList(const QList<Space> &list)
{
    const QStringList before = ids();
    const QVariantMap named = names();
    for (qsizetype i = m_list.size() - 1; i >= 0; --i)
        if (std::none_of(list.cbegin(), list.cend(), [&](const Space &s) { return s.id == m_list.at(i).id; })) {
            beginRemoveRows({}, int(i), int(i));
            m_list.removeAt(i);
            endRemoveRows();
        }
    for (qsizetype i = 0; i < list.size(); ++i) {
        const auto has = std::find_if(m_list.cbegin(), m_list.cend(), [&](const Space &s) { return s.id == list.at(i).id; });
        if (has == m_list.cend()) {
            beginInsertRows({}, int(i), int(i));
            m_list.insert(i, list.at(i));
            endInsertRows();
            continue;
        }
        const qsizetype at = has - m_list.cbegin();
        if (at != i) {                                     // everything before i is in place, so it comes from behind
            beginMoveRows({}, int(at), int(at), {}, int(i));
            m_list.move(at, i);
            endMoveRows();
        }
        if (!(m_list.at(i) == list.at(i))) {
            m_list[i] = list.at(i);
            Q_EMIT dataChanged(index(int(i)), index(int(i)));
        }
    }
    if (ids() != before) Q_EMIT idsChanged();
    if (names() != named) Q_EMIT namesChanged();
}

QStringList Spaces::ids() const
{
    QStringList out;
    for (const Space &s : m_list) out << s.id;
    return out;
}

QVariantMap Spaces::names() const
{
    QVariantMap out;
    for (const Space &s : m_list) out.insert(s.id, s.name);
    return out;
}

QVariant Spaces::data(const QModelIndex &index, int role) const
{
    if (index.row() < 0 || index.row() >= m_list.size()) return {};
    const Space &s = m_list.at(index.row());
    return role == SpaceIdRole ? s.id : role == NameRole || role == Qt::DisplayRole ? s.name : QVariant();
}
