#include "undolink.h"

#include <QDBusConnection>
#include <QDBusMessage>
#include <QDBusPendingCallWatcher>
#include <QDBusPendingReply>
#include <QDBusServiceWatcher>
#include <ctime>

using namespace Qt::StringLiterals;

static const QString kPath = u"/FileUndo"_s, kInterface = u"org.shelf.FileUndo1"_s;

static QVariantMap pack(const UndoLink::State &s)
{
    return {{u"undo"_s, qlonglong(s.undo)}, {u"redo"_s, qlonglong(s.redo)}, {u"undoText"_s, s.undoText}, {u"redoText"_s, s.redoText},
            {u"began"_s, qlonglong(s.began)}, {u"wall"_s, qlonglong(s.wall)}};
}

static UndoLink::State unpack(const QVariantMap &m)
{
    return {m.value(u"undo"_s).toLongLong(), m.value(u"redo"_s).toLongLong(), m.value(u"undoText"_s).toString(), m.value(u"redoText"_s).toString(),
            m.value(u"began"_s).toLongLong(), m.value(u"wall"_s).toLongLong()};
}

UndoLink::UndoLink(const QString &peerService, QObject *parent)
    : QObject(parent), m_service(peerService)
{
    auto bus = QDBusConnection::sessionBus();
    bus.registerObject(kPath, this, QDBusConnection::ExportScriptableSlots | QDBusConnection::ExportScriptableSignals);
    bus.connect(m_service, kPath, kInterface, u"Changed"_s, this, SLOT(onChanged(QVariantMap)));
    auto *w = new QDBusServiceWatcher(m_service, bus, QDBusServiceWatcher::WatchForOwnerChange, this);
    connect(w, &QDBusServiceWatcher::serviceOwnerChanged, this, [this](const QString &, const QString &, const QString &owner) {
        if (!owner.isEmpty())
            return fetch();
        // It took its list along. What we did before its last command must not be undone instead of that one.
        State gone;
        gone.wall = qMax(m_peer.wall, m_peer.undo);
        gone.began = qMax(m_peer.began, m_peer.redo);
        if (gone == m_peer)
            return;
        m_peer = gone;
        Q_EMIT peerChanged();
    });
    fetch();
}

qint64 UndoLink::now()
{
    static qint64 last = 0;
    timespec t{};
    clock_gettime(CLOCK_BOOTTIME, &t);
    return last = qMax(last + 1, qint64(t.tv_sec) * 1000000000 + t.tv_nsec);
}

void UndoLink::fetch()
{
    auto *w = new QDBusPendingCallWatcher(QDBusConnection::sessionBus().asyncCall(QDBusMessage::createMethodCall(m_service, kPath, kInterface, u"Top"_s)), this);
    connect(w, &QDBusPendingCallWatcher::finished, this, [this](QDBusPendingCallWatcher *w) {
        w->deleteLater();
        if (const QDBusPendingReply<QVariantMap> r = *w; !r.isError())
            onChanged(r.value());
    });
}

void UndoLink::publish(const State &mine)
{
    if (mine == m_mine)
        return;
    m_mine = mine;
    Q_EMIT Changed(pack(mine));
}

QVariantMap UndoLink::Top() const
{
    return pack(m_mine);
}

void UndoLink::onChanged(const QVariantMap &state)
{
    State s = unpack(state);
    s.wall = qMax(s.wall, m_peer.wall);      // a new Finder doesn't know what the one before it had done
    s.began = qMax(s.began, m_peer.began);
    if (s == m_peer)
        return;
    m_peer = s;
    Q_EMIT peerChanged();
}

void UndoLink::ask(bool undo)
{
    auto msg = QDBusMessage::createMethodCall(m_service, kPath, kInterface, u"Step"_s);
    msg << undo << qlonglong(undo ? m_peer.undo : m_peer.redo);
    msg.setAutoStartService(false);
    QDBusConnection::sessionBus().asyncCall(msg);
}

void UndoLink::Step(bool undo, qlonglong stamp)
{
    if (stamp && stamp == (undo ? m_mine.undo : m_mine.redo))
        Q_EMIT wanted(undo, stamp);
}
