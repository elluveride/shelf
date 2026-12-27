#include "songbanner.h"

#include "notifications.h"
#include "nowplaying.h"

#include <QRegularExpression>

#include <utility>

using namespace Qt::StringLiterals;

SongBanner::SongBanner(NowPlaying *player, NotificationsModel *notes, std::function<bool()> wanted, QObject *parent)
    : QObject(parent), m_player(player), m_notes(notes), m_wanted(std::move(wanted))
{
    m_wait.setSingleShot(true);
    m_wait.setInterval(1500);
    connect(&m_wait, &QTimer::timeout, this, &SongBanner::show);
    if (!m_player || !m_notes)
        return;
    connect(m_player, &NowPlaying::changed, this, &SongBanner::look);
    connect(m_notes, &NotificationsModel::actionInvoked, this, [this](uint id) {
        if (id && id == m_id)
            Q_EMIT openRequested();
    });
    connect(m_notes, &NotificationsModel::notificationClosed, this, [this](uint id) {
        if (id == m_id)
            m_id = 0;
    });
    look();
}

void SongBanner::look()
{
    const QVariantMap m = m_player->music();
    if (!m.value(u"available"_s).toBool()) {   // Music quit
        m_song.clear();
        m_oldArt.clear();
        m_wait.stop();
        return;
    }
    const QString title = m.value(u"title"_s).toString();
    const QUrl art = m.value(u"artUrl"_s).toUrl();
    if (title.isEmpty() || !m.value(u"playing"_s).toBool())
        return;
    const QString song = title + u'\n' + m.value(u"artist"_s).toString();
    if (song != m_song) {
        const bool first = m_song.isEmpty();
        m_song = song;
        if (first)
            m_oldArt = art;
        else
            m_wait.start();
    }
    if (m_wait.isActive() && !art.isEmpty() && art != m_oldArt) {
        m_wait.stop();
        show();
    }
}

void SongBanner::show()
{
    const QVariantMap m = m_player->music();
    const QUrl art = m.value(u"artUrl"_s).toUrl();
    m_oldArt = art;
    if (!m.value(u"playing"_s).toBool() || !m.value(u"canNext"_s).toBool() || !m_wanted())
        return;
    QVariantMap hints{{u"desktop-entry"_s, NowPlaying::kMusicApp}, {u"suppress-sound"_s, true}};
    if (art.isLocalFile())
        hints[u"image-path"_s] = art.toLocalFile();
    // titles come from web pages, and a notification's body may hold markup
    const QString from = QStringList{m.value(u"artist"_s).toString(), m.value(u"album"_s).toString()}.filter(QRegularExpression(u"."_s)).join(u" \u2014 "_s);
    if (m_id)
        m_notes->close(std::exchange(m_id, 0), 3);   // one at a time, also in Notification Center
    m_id = m_notes->notify(u"Music"_s, 0, u"music"_s, m.value(u"title"_s).toString(), from.toHtmlEscaped(), {u"default"_s, tr("Open")}, hints, -1);
}
