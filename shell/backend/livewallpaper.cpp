#include "livewallpaper.h"
#include "enginewallpapers.h"

#include <QDir>
#include <QElapsedTimer>
#include <QFile>
#include <QFileInfo>
#include <QGuiApplication>
#include <QImage>
#include <QSaveFile>
#include <QScreen>
#include <QStandardPaths>

#include <csignal>
#include <sys/prctl.h>

using namespace Qt::StringLiterals;
namespace engine = shelf::engine;

LiveWallpaper::LiveWallpaper(QObject *parent) : QObject(parent)
{
    m_soon.setSingleShot(true);
    connect(&m_soon, &QTimer::timeout, this, &LiveWallpaper::start);
    m_look.setInterval(200);
    connect(&m_look, &QTimer::timeout, this, &LiveWallpaper::lookForFrame);
}

LiveWallpaper::~LiveWallpaper()
{
    if (m_player) {
        m_player->disconnect(this);
        m_player->kill();
        m_player->waitForFinished(500);
    }
}

void LiveWallpaper::play(const QString &wallpaper, const QStringList &screens, int fps, bool sound, bool reacts)
{
    const QString name = engine::isName(wallpaper) && !qEnvironmentVariableIsSet("SHELF_SAFE_MODE") ? wallpaper : QString();
    if (name == m_name && screens == m_screens && fps == m_fps && sound == m_sound && reacts == m_reacts)
        return;
    m_name = name; m_screens = screens; m_fps = fps; m_sound = sound; m_reacts = reacts;
    m_failed = 0;
    stop();
    if (!m_name.isEmpty() && !m_screens.isEmpty())
        m_soon.start(500);   // displays come and go in bursts
    else
        m_soon.stop();
}

QStringList LiveWallpaper::arguments(const QString &dir, const QString &assets, QStringList screens, int fps, bool sound, bool reacts, const QString &shot)
{
    QStringList a{u"--layer"_s, u"background"_s, u"--fps"_s, QString::number(fps), u"--disable-mouse"_s, u"--screenshot"_s, shot, u"--screenshot-delay"_s, u"5"_s};
    if (!sound)
        a << u"--silent"_s;
    if (!reacts)
        a << u"--no-audio-processing"_s;
    if (!assets.isEmpty())
        a << u"--assets-dir"_s << assets;
    for (const QString &s : std::as_const(screens))
        a << u"--screen-root"_s << s << u"--bg"_s << dir << u"--scaling"_s << u"fill"_s;
    return a;
}

void LiveWallpaper::start()
{
    const QString program = engine::player();
    const engine::Wallpaper w = engine::find(m_name);
    if (program.isEmpty() || !w.isValid())
        return;   // Settings says what is missing; the still picture stays
    m_shot = QStandardPaths::writableLocation(QStandardPaths::RuntimeLocation) + u"/shelf-live-wallpaper.png"_s;
    QFile::remove(m_shot);
    m_shotSize = -1;
    m_said.clear();
    m_player = new QProcess(this);
    m_player->setProcessChannelMode(QProcess::MergedChannels);
    // a player that outlives a crashed shell would lie under the next one's
    m_player->setChildProcessModifier([] { ::prctl(PR_SET_PDEATHSIG, SIGKILL); });
    connect(m_player, &QProcess::readyRead, this, [this] { m_said = QString(m_said + QString::fromUtf8(m_player->readAll())).right(2000); });
    connect(m_player, &QProcess::finished, this, &LiveWallpaper::ended);
    connect(m_player, &QProcess::errorOccurred, this, [this](QProcess::ProcessError e) { if (e == QProcess::FailedToStart) ended(); });
    m_player->start(program, arguments(w.dir, engine::library().assets, m_screens, m_fps, m_sound, m_reacts, m_shot), QIODevice::ReadOnly);
    m_look.start();
}

// The picture the player takes of its first frames says that it draws, and is a better still than the author's thumbnail
void LiveWallpaper::lookForFrame()
{
    const qint64 size = QFileInfo(m_shot).size();
    if (size <= 0 || size != std::exchange(m_shotSize, size))
        return;
    QImage all(m_shot);
    if (all.isNull())
        return;   // still being written
    m_look.stop();
    QFile::remove(m_shot);
    QFile::remove(engine::problemFile(m_name));
    // all displays side by side, by name: keep the first one's
    QStringList names = m_screens;
    names.sort();
    for (const QScreen *s : QGuiApplication::screens())
        if (s->name() == names.value(0))
            all = all.copy(QRect(QPoint(), (QSizeF(s->size()) * s->devicePixelRatio()).toSize()) & all.rect());
    const QString still = engine::stillFile(m_name);
    QDir().mkpath(QFileInfo(still).path());
    if (QSaveFile f(still); f.open(QIODevice::WriteOnly) && all.save(&f, "JPG", 92) && f.commit()) {
        ++m_stillRevision;
        Q_EMIT stillChanged();
    }
    setShowing(true);
}

void LiveWallpaper::ended()
{
    if (!m_player)
        return;
    m_player->deleteLater();
    m_player = nullptr;
    m_look.stop();
    setShowing(false);
    qWarning("live wallpaper %s ended: %s", qPrintable(m_name), qPrintable(m_said.right(400).simplified()));
    if (++m_failed < kTries) {
        m_soon.start(2000 * m_failed);
        return;
    }
    const QString file = engine::problemFile(m_name);
    QDir().mkpath(QFileInfo(file).path());
    if (QFile f(file); f.open(QIODevice::WriteOnly))
        f.write(m_said.trimmed().section(u'\n', -1).toUtf8());
}

void LiveWallpaper::stop()
{
    m_look.stop();
    setShowing(false);   // first: the desktop covers the player before it goes
    if (!m_player)
        return;
    QProcess *p = std::exchange(m_player, nullptr);
    p->disconnect(this);
    connect(p, &QProcess::finished, p, &QObject::deleteLater);
    QTimer::singleShot(400, p, [p] {
        p->terminate();
        QTimer::singleShot(1500, p, &QProcess::kill);   // it only looks at the signal after a frame, and a covered one draws none
    });
}

void LiveWallpaper::setShowing(bool on)
{
    if (m_showing == on)
        return;
    m_showing = on;
    Q_EMIT showingChanged();
}
