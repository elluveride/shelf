#include "lockfeed.h"

#include "notifications.h"
#include "nowplaying.h"

#include <QBuffer>
#include <QCryptographicHash>
#include <QDBusConnection>
#include <QDBusMessage>
#include <QDBusPendingCallWatcher>
#include <QDBusPendingReply>
#include <QDir>
#include <QFile>
#include <QImageReader>
#include <QJsonArray>
#include <QJsonDocument>
#include <QNetworkAccessManager>
#include <QNetworkReply>
#include <QPainter>
#include <QPainterPath>
#include <QRegularExpression>
#include <QSaveFile>
#include <QSettings>
#include <QStandardPaths>

using namespace Qt::StringLiterals;

QString LockFeed::defaultDir()
{
    const QString run = QStandardPaths::writableLocation(QStandardPaths::RuntimeLocation);
    return run.isEmpty() ? QString() : run + u"/shelf-lock"_s;
}

LockFeed::LockFeed(NotificationsModel *notes, NowPlaying *player, PrefsFn prefs, IconFn icon, const QString &dir, QObject *parent)
    : QObject(parent), m_notes(notes), m_player(player), m_prefs(std::move(prefs)), m_icon(std::move(icon)), m_dir(dir)
{
    m_write.setSingleShot(true);
    m_write.setInterval(50);
    connect(&m_write, &QTimer::timeout, this, &LockFeed::write);
    if (m_notes) {
        connect(m_notes, &NotificationsModel::arrived, this, [this](uint id, bool quiet) {
            if (!m_locked || quiet)   // Do Not Disturb and "None" stay off the lock screen too
                return;
            m_arrived.insert(id);
            m_write.start();
        });
        connect(m_notes, &NotificationsModel::countChanged, this, [this] { if (m_locked) m_write.start(); });
    }
    if (m_player)
        connect(m_player, &NowPlaying::changed, this, [this] {
            if (!m_locked)
                return;
            updateArt();
            m_write.start();
        });
    if (m_player)
        connect(m_player, &NowPlaying::positionChanged, this, [this] {
            if (!m_locked)
                return;
            const qreal expected = m_position + (m_player->playing() ? (QDateTime::currentMSecsSinceEpoch() - m_positionAt) / 1000.0 : 0);
            if (qAbs(m_player->position() - expected) > 1)   // the greeter counts on itself: only when it would be wrong
                m_write.start();
        });
    connect(&m_watch, &QFileSystemWatcher::directoryChanged, this, &LockFeed::readCommand);
    connect(&m_watch, &QFileSystemWatcher::fileChanged, this, &LockFeed::readCommand);
    removeFiles(true);   // a shell that died while the screen was locked
}

LockFeed::~LockFeed()
{
    removeFiles(true);
}

void LockFeed::watchScreenSaver()
{
    auto bus = QDBusConnection::sessionBus();
    const QString name = u"org.freedesktop.ScreenSaver"_s;
    // KWin emits it on both of its paths
    bus.connect(QString(), u"/ScreenSaver"_s, name, u"ActiveChanged"_s, this, SLOT(setLocked(bool)));
    // restarted while the screen is locked
    QDBusMessage m = QDBusMessage::createMethodCall(name, u"/ScreenSaver"_s, name, u"GetActive"_s);
    m.setAutoStartService(false);
    auto *w = new QDBusPendingCallWatcher(bus.asyncCall(m, 2000), this);
    connect(w, &QDBusPendingCallWatcher::finished, this, [this, w] {
        w->deleteLater();
        const QDBusPendingReply<bool> r = *w;
        if (r.isValid() && r.value())
            setLocked(true);
    });
}

void LockFeed::setLocked(bool locked)
{
    if (locked == m_locked || m_dir.isEmpty())
        return;
    m_locked = locked;
    if (m_player)
        m_player->watchPosition(this, locked, false);
    m_arrived.clear();
    m_write.stop();
    if (!locked) {
        if (!m_watch.directories().isEmpty())
            m_watch.removePaths(m_watch.directories());
        if (!m_watch.files().isEmpty())
            m_watch.removePaths(m_watch.files());
        removeFiles(true);
        return;
    }
    removeFiles(false);   // the greeter may already have counted its start
    if (!QDir().mkpath(m_dir))
        return;
    QFile::setPermissions(m_dir, QFileDevice::ReadOwner | QFileDevice::WriteOwner | QFileDevice::ExeOwner);
    m_lastCommand.clear();
    m_watch.addPath(m_dir);
    updateArt();
    write();
}

void LockFeed::removeFiles(bool guardToo)
{
    m_artSource.clear();
    m_artFile.clear();
    if (m_dir.isEmpty())
        return;
    QDir d(m_dir);
    if (!d.exists())
        return;
    for (const QString &f : d.entryList({u"*.ini"_s, u"*.ini.lock"_s, u"*.png"_s}, QDir::Files | QDir::Hidden))
        if (guardToo || !f.startsWith(u"guard.ini"))
            d.remove(f);
}

QString LockFeed::plain(const QString &markup, int maxLength)
{
    static const QRegularExpression breaks(u"<br\\s*/?>|\\s+"_s, QRegularExpression::CaseInsensitiveOption);
    static const QRegularExpression tags(u"</?[a-zA-Z][^>]*>"_s);
    QString s = markup.left(4 * maxLength);
    s.replace(breaks, u" "_s);
    s.remove(tags);
    s.replace(u"&lt;"_s, u"<"_s).replace(u"&gt;"_s, u">"_s).replace(u"&quot;"_s, u"\""_s).replace(u"&apos;"_s, u"'"_s)
        .replace(u"&#39;"_s, u"'"_s).replace(u"&amp;"_s, u"&"_s);
    s = s.trimmed();
    return s.size() > maxLength ? s.left(maxLength - 1) + QChar(0x2026) : s;
}

QJsonObject LockFeed::feed() const
{
    QJsonObject out;
    if (m_player && m_player->available() && !m_player->title().isEmpty()) {
        m_position = m_player->position();
        m_positionAt = QDateTime::currentMSecsSinceEpoch();
        // titles are plain text already ("I <3 U" is no markup)
        out[u"player"_s] = QJsonObject{{u"title"_s, NowPlaying::oneLine(m_player->title(), 120)}, {u"artist"_s, NowPlaying::oneLine(m_player->artist(), 120)},
                                       {u"art"_s, m_artFile}, {u"playing"_s, m_player->playing()}, {u"toggle"_s, m_player->canPlayPause()},
                                       {u"next"_s, m_player->canNext()}, {u"previous"_s, m_player->canPrevious()},
                                       {u"length"_s, m_player->length()}, {u"position"_s, m_position}, {u"at"_s, m_positionAt},
                                       {u"seek"_s, m_player->canSeek()}};
    }
    QJsonArray notes;
    const QVariantMap prefs = m_prefs ? m_prefs() : QVariantMap();
    if (m_notes && prefs.value(u"show"_s, true).toBool()) {
        const bool previews = prefs.value(u"previews"_s).toString() == u"always";   // "When Unlocked" is the default
        for (int i = 0; i < m_notes->rowCount() && notes.size() < kMaxNotifications; ++i) {
            const auto idx = m_notes->index(i);
            const uint id = idx.data(NotificationsModel::IdRole).toUInt();
            if (!m_arrived.contains(id))
                continue;
            QJsonObject n{{u"app"_s, plain(idx.data(NotificationsModel::AppNameRole).toString(), 60)},
                          {u"time"_s, idx.data(NotificationsModel::TimeRole).toDateTime().toMSecsSinceEpoch()}};
            if (previews && idx.data(NotificationsModel::PreviewRole).toBool()) {
                n[u"title"_s] = plain(idx.data(NotificationsModel::SummaryRole).toString(), 120);
                n[u"body"_s] = plain(idx.data(NotificationsModel::BodyRole).toString(), 240);
            }
            const QString icon = idx.data(NotificationsModel::AppIconRole).toString();
            if (m_icon && !m_dir.isEmpty()) {
                const QString name = u"icon-"_s + QString::fromLatin1(QCryptographicHash::hash(icon.toUtf8(), QCryptographicHash::Sha1).toHex().left(16));
                const QString file = m_dir + u'/' + name + u".png"_s;
                n[u"icon"_s] = QFile::exists(file) ? file : savePicture(m_icon(icon), name);
            }
            notes.append(n);
        }
    }
    out[u"notifications"_s] = notes;
    out[u"dark"_s] = prefs.value(u"dark"_s, true).toBool();
    return out;
}

QString LockFeed::savePicture(const QImage &img, const QString &name) const
{
    if (img.isNull())
        return {};
    const QString file = m_dir + u'/' + name + u".png"_s;
    QSaveFile f(file);
    if (!f.open(QIODevice::WriteOnly))
        return {};
    const QImage small = img.width() > kPicture || img.height() > kPicture
        ? img.scaled(kPicture, kPicture, Qt::KeepAspectRatio, Qt::SmoothTransformation) : img;
    if (!small.save(&f, "PNG") || !f.commit())
        return {};
    return file;
}

void LockFeed::write()
{
    if (!m_locked)
        return;
    QSettings s(m_dir + u"/feed.ini"_s, QSettings::IniFormat);
    s.setValue(u"Lock/feed"_s, QString::fromUtf8(QJsonDocument(feed()).toJson(QJsonDocument::Compact)));
    s.sync();
}

void LockFeed::readCommand()
{
    const QString file = m_dir + u"/command.ini"_s;
    if (!m_locked || !QFile::exists(file))
        return;
    if (!m_watch.files().contains(file))
        m_watch.addPath(file);
    const QString c = QSettings(file, QSettings::IniFormat).value(u"Lock/command"_s).toString();
    if (c.isEmpty() || c == m_lastCommand || !m_player)
        return;
    m_lastCommand = c;
    const QString what = c.section(u':', 1);
    if (what == u"playpause")
        m_player->playPause();
    else if (what == u"next")
        m_player->next();
    else if (what == u"previous")
        m_player->previous();
    else if (what.startsWith(u"seek:")) {
        bool ok = false;
        const double to = what.mid(5).toDouble(&ok);
        if (ok && qIsFinite(to))
            m_player->seek(to);
    }
}

void LockFeed::updateArt()
{
    const QUrl url = m_player ? m_player->artUrl() : QUrl();
    if (url == m_artSource)
        return;
    m_artSource = url;
    m_artFile.clear();
    if (url.isLocalFile()) {
        QImageReader r(url.toLocalFile());
        r.setAutoTransform(true);
        if (const QSize full = r.size(); full.isValid())
            r.setScaledSize(full.scaled(kPicture, kPicture, Qt::KeepAspectRatioByExpanding));
        saveArt(r.read(), url);
    } else if (url.scheme() == u"https" || url.scheme() == u"http") {   // Spotify: the widget loads the same address
        if (!m_net)
            m_net = new QNetworkAccessManager(this);
        QNetworkRequest req(url);
        req.setTransferTimeout(8000);
        QNetworkReply *reply = m_net->get(req);
        constexpr qint64 kMaxArt = 4 * 1024 * 1024;
        connect(reply, &QNetworkReply::downloadProgress, reply, [reply](qint64 got, qint64) { if (got > kMaxArt) reply->abort(); });
        connect(reply, &QNetworkReply::finished, this, [this, reply, url] {
            reply->deleteLater();
            if (reply->error() != QNetworkReply::NoError || url != m_artSource || !m_locked)
                return;
            QByteArray data = reply->readAll();
            QBuffer buffer(&data);
            saveArt(QImageReader(&buffer).read(), url);
            m_write.start();
        });
    }
}

void LockFeed::saveArt(const QImage &img, const QUrl &source)
{
    if (img.isNull())
        return;
    // square with round corners (48 pt with r8 there): the greeter only draws plain images
    const int side = qMin(qMin(img.width(), img.height()), kPicture);
    const QImage fit = img.scaled(side, side, Qt::KeepAspectRatioByExpanding, Qt::SmoothTransformation);
    QImage round(side, side, QImage::Format_ARGB32_Premultiplied);
    round.fill(Qt::transparent);
    QPainter p(&round);
    p.setRenderHint(QPainter::Antialiasing);
    QPainterPath path;
    path.addRoundedRect(QRectF(0, 0, side, side), side / 6.0, side / 6.0);
    p.setClipPath(path);
    p.drawImage((side - fit.width()) / 2, (side - fit.height()) / 2, fit);
    p.end();
    // a new name per picture: the greeter's Image would keep showing a file that changed under the same name
    const QString hash = QString::fromLatin1(QCryptographicHash::hash(source.toEncoded(), QCryptographicHash::Sha1).toHex().left(16));
    m_artFile = savePicture(round, u"art-"_s + hash);
}
