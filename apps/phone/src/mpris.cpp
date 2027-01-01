#include "mpris.h"
#include "notes.h"
#include "protocol.h"

#include <QCryptographicHash>
#include <QDBusConnection>
#include <QDBusMessage>
#include <QDir>
#include <QFile>
#include <QJsonArray>
#include <QUrl>

#include <algorithm>

using namespace Qt::StringLiterals;

static const QString kName = u"org.mpris.MediaPlayer2.shelfphone"_s, kPath = u"/org/mpris/MediaPlayer2"_s;

PhonePlayer::PhonePlayer(const QString &folder, QObject *parent)
    : QObject(parent), m_folder(folder)
{
    new MprisRoot(this);
    new MprisPlayer(this);
    QDir(m_folder).removeRecursively();
}

const PhonePlayer::Track *PhonePlayer::now() const
{
    const auto it = m_tracks.constFind(m_current);
    return it == m_tracks.cend() ? nullptr : &*it;
}

bool PhonePlayer::can(QLatin1StringView what) const
{
    const Track *t = now();
    return t && t->f[u"can"].toArray().contains(QString(what));
}

QString PhonePlayer::status() const
{
    const Track *t = now();
    return !t ? u"Stopped"_s : t->f[u"playing"].toBool() ? u"Playing"_s : u"Paused"_s;
}

qlonglong PhonePlayer::position() const
{
    const Track *t = now();
    if (!t)
        return 0;
    const qint64 at = qint64(t->f[u"at"].toDouble()) + (t->f[u"playing"].toBool() ? t->since.elapsed() : 0), length = qint64(t->f[u"length"].toDouble());
    return (length > 0 ? std::min(at, length) : at) * 1000;
}

QVariantMap PhonePlayer::metadata() const
{
    const Track *t = now();
    if (!t)
        return {};
    const auto text = [t](const char16_t *k) { return phone::oneLine(t->f[QStringView(k)].toString()); };
    const QString title = text(u"title"), artist = text(u"artist"), album = text(u"album");
    const QByteArray id = QCryptographicHash::hash(QByteArray((m_current + u'\n' + title + u'\n' + artist + u'\n' + album).toUtf8()), QCryptographicHash::Sha256).first(8).toHex();
    QVariantMap m{{u"mpris:trackid"_s, QVariant::fromValue(QDBusObjectPath(u"/org/shelf/phone/"_s + QString::fromLatin1(id)))}, {u"xesam:title"_s, title},
                  {u"xesam:artist"_s, QStringList{artist}}, {u"xesam:album"_s, album}, {u"mpris:length"_s, qlonglong(t->f[u"length"].toDouble()) * 1000}};
    if (!t->art.isEmpty())
        m[u"mpris:artUrl"_s] = QUrl::fromLocalFile(t->art).toString();
    return m;
}

void PhonePlayer::media(const QJsonObject &f)
{
    const QString id = f[u"id"].toString();
    if (!m_tracks.contains(id) && m_tracks.size() >= 8)
        return;
    Track &t = m_tracks[id];
    const bool started = f[u"playing"].toBool() && !t.f[u"playing"].toBool(), other = f[u"title"] != t.f[u"title"] || f[u"album"] != t.f[u"album"];
    if (other && !t.art.isEmpty())
        QFile::remove(std::exchange(t.art, QString()));
    t.f = f;
    t.since.start();
    if (started || t.nr == 0)
        t.nr = ++m_count;
    const Track *c = now();
    if (!c || (f[u"playing"].toBool() && (started || !c->f[u"playing"].toBool())))
        m_current = id;
    tell();
    if (id == m_current)
        Q_EMIT findChild<MprisPlayer *>()->Seeked(position());
}

void PhonePlayer::art(const QString &id, const QString &png64)
{
    const auto it = m_tracks.find(id);
    if (it == m_tracks.end())
        return;
    const auto data = QByteArray::fromBase64Encoding(png64.toLatin1(), QByteArray::AbortOnBase64DecodingErrors);
    const QByteArray png = data ? Notes::cleanPng(*data, 512) : QByteArray();
    if (png.isEmpty() || !QDir().mkpath(m_folder) || !QFile::setPermissions(m_folder, QFile::ReadOwner | QFile::WriteOwner | QFile::ExeOwner))
        return;
    const QString file = m_folder + u'/' + QString::fromLatin1(QCryptographicHash::hash(QByteArray(id.toUtf8() + png), QCryptographicHash::Sha256).first(16).toHex()) + u".png"_s;
    QFile out(file);
    if (!out.open(QIODevice::WriteOnly) || out.write(png) != png.size())
        return;
    if (!it->art.isEmpty() && it->art != file)
        QFile::remove(it->art);
    it->art = file;
    tell();
}

void PhonePlayer::gone(const QString &id)
{
    const auto it = m_tracks.find(id);
    if (it == m_tracks.end())
        return;
    if (!it->art.isEmpty())
        QFile::remove(it->art);
    m_tracks.erase(it);
    if (id == m_current) {
        m_current.clear();
        quint64 best = 0;
        for (auto t = m_tracks.cbegin(); t != m_tracks.cend(); ++t) {
            const quint64 rank = t->nr + (t->f[u"playing"].toBool() ? 1ULL << 40 : 0);
            if (rank > best) {
                best = rank;
                m_current = t.key();
            }
        }
    }
    tell();
}

void PhonePlayer::clear()
{
    m_tracks.clear();
    m_current.clear();
    QDir(m_folder).removeRecursively();
    tell();
}

void PhonePlayer::ask(const QString &what, qint64 at)
{
    if (!can(QLatin1StringView(what.toLatin1())))
        return;
    QJsonObject o{{u"id"_s, m_current}, {u"what"_s, what}};
    if (what == u"seek") {
        if (at < 0)
            return;
        o[u"at"_s] = std::min<qint64>(at, 604800000);
    }
    Q_EMIT wanted(o);
}

void PhonePlayer::tell()
{
    auto bus = QDBusConnection::sessionBus();
    if (!now()) {
        if (std::exchange(m_named, false)) {
            bus.unregisterService(kName);
            bus.unregisterObject(kPath);
        }
        return;
    }
    if (!m_named) {
        m_named = true;
        bus.registerObject(kPath, this, QDBusConnection::ExportAdaptors);
        bus.registerService(kName);
        return;   // whoever sees the name asks for everything
    }
    auto news = QDBusMessage::createSignal(kPath, u"org.freedesktop.DBus.Properties"_s, u"PropertiesChanged"_s);
    news << u"org.mpris.MediaPlayer2.Player"_s
         << QVariantMap{{u"PlaybackStatus"_s, status()}, {u"Metadata"_s, metadata()}, {u"CanGoNext"_s, can("next"_L1)}, {u"CanGoPrevious"_s, can("previous"_L1)},
                        {u"CanPlay"_s, can("play"_L1)}, {u"CanPause"_s, can("pause"_L1)}, {u"CanSeek"_s, can("seek"_L1)}}
         << QStringList();
    bus.send(news);
}
