#include "musicsetup.h"

#include "backend.h"
#include "inifile.h"
#include "musicservice.h"
#include "settings.h"
#ifdef SHELF_HAVE_FLATPAK
#include "flatpakbackend.h"
#endif

#include <QDBusConnection>
#include <QDBusMessage>
#include <QDir>
#include <QFileInfo>
#include <QGuiApplication>
#include <QStandardPaths>

using namespace Qt::StringLiterals;

namespace
{
struct App {
    QString id;            // on Flathub
    QStringList commands;  // of packages that do as well
    QString name;
};

App appOf(const QString &service)
{
    if (service == u"spotify")
        return {u"com.spotify.Client"_s, {u"spotify-launcher"_s, u"spotify"_s}, u"Spotify"_s};
    if (service == u"youtube" || service == u"apple")
        return {u"app.zen_browser.zen"_s, {u"zen-browser"_s, u"zen"_s}, u"Zen Browser"_s};
    return {};
}

QString envOr(const char *var, const QString &fallback)
{
    const QString v = qEnvironmentVariable(var);
    return v.isEmpty() ? fallback : v;
}
} // namespace

std::function<appstore::PackageBackend *(QObject *)> MusicSetup::makeBackend = [](QObject *parent) -> appstore::PackageBackend * {
#ifdef SHELF_HAVE_FLATPAK
    return new appstore::FlatpakBackend(parent);
#else
    Q_UNUSED(parent)
    return nullptr;
#endif
};

MusicSetup::MusicSetup(QObject *parent)
    : QObject(parent)
{
}

bool MusicSetup::installed(const QString &service)
{
    const App app = appOf(service);
    if (app.id.isEmpty())
        return true;   // "none"
    // the variables libflatpak goes by
    const QString user = envOr("FLATPAK_USER_DIR", QStandardPaths::writableLocation(QStandardPaths::GenericDataLocation) + u"/flatpak"_s);
    for (const QString &dir : {user, envOr("FLATPAK_SYSTEM_DIR", u"/var/lib/flatpak"_s)})
        if (QFileInfo::exists(dir + u"/app/"_s + app.id + u"/current/active"_s))
            return true;
    for (const QString &c : app.commands)
        if (!QStandardPaths::findExecutable(c).isEmpty())
            return true;
    return false;
}

bool MusicSetup::offersApple()
{
    const QString conf = QStandardPaths::writableLocation(QStandardPaths::GenericConfigLocation) + u"/shelf/shell.conf"_s;
    const IniFile file(conf);
    return file.value(u"Music/offerApple"_s).toBool() || file.value(u"Music/service"_s).toString() == u"apple";
}

QVariantMap MusicSetup::app() const
{
    const App app = appOf(m_wanted);
    if (app.id.isEmpty())
        return {};
    const QString about = m_wanted == u"spotify"
        ? tr("Spotify\u2019s own app, unchanged. It comes from Flathub, where volunteers package it: Spotify makes the app but doesn\u2019t "
             "check this package. About 160 MB to download. It isn\u2019t open source, and the App Store keeps it up to date.")
        : tr("An open-source browser from Flathub. Shelf shows the player in a window of it, with a profile of its own. "
             "The App Store keeps it up to date.");
    return {{u"name"_s, app.name}, {u"title"_s, tr("%1 needs to be installed").arg(app.name)}, {u"about"_s, about}};
}

void MusicSetup::set(const QString &service)
{
    ShellSettings::create(nullptr, nullptr)->setMusicService(service);   // the one the window's QML has
}

bool MusicSetup::choose(const QString &service)
{
    if (m_busy || !MusicService::kAll.contains(service))
        return false;
    m_error.clear();
    if (installed(service)) {
        m_wanted.clear();
        set(service);
    } else {
        m_wanted = service;
    }
    Q_EMIT changed();
    return true;
}

void MusicSetup::install()
{
    const App app = appOf(m_wanted);
    if (m_busy || app.id.isEmpty())
        return;
    m_error.clear();
    if (!m_backend && (m_backend = makeBackend(this))) {
        connect(m_backend, &appstore::PackageBackend::progress, this, [this](const QString &, double fraction, const QString &) {
            m_progress = fraction;
            Q_EMIT progressChanged();
        });
        connect(m_backend, &appstore::PackageBackend::finished, this, [this](const QString &, bool ok, const QString &error) { done(ok, error); });
    }
    if (!m_backend || !m_backend->available()) {
        m_error = tr("Flatpak isn\u2019t installed, so nothing can be loaded from Flathub.");
        Q_EMIT changed();
        return;
    }
    m_busy = true;
    m_cancelled = false;
    m_progress = 0;
    Q_EMIT progressChanged();
    Q_EMIT changed();
    m_backend->start(appstore::PackageBackend::Operation::Install, app.id, u"app/%1/%2/stable"_s.arg(app.id, QSysInfo::currentCpuArchitecture() == u"arm64" ? u"aarch64"_s : QSysInfo::currentCpuArchitecture()),
                     u"flathub"_s);
}

void MusicSetup::cancel()
{
    if (m_busy) {
        m_cancelled = true;
        m_backend->cancel(appOf(m_wanted).id);   // done() follows
        return;
    }
    m_wanted.clear();
    m_error.clear();
    Q_EMIT changed();
}

void MusicSetup::done(bool ok, const QString &error)
{
    if (!m_busy)
        return;
    m_busy = false;
    const QString name = appOf(m_wanted).name;
    if (ok)
        set(m_wanted);
    if (ok || m_cancelled)
        m_wanted.clear();
    else
        m_error = error.isEmpty() ? tr("%1 couldn\u2019t be installed.").arg(name) : tr("%1 couldn\u2019t be installed: %2").arg(name, error);
    if (m_hidden) {
        if (!ok) {
            QDBusMessage m = QDBusMessage::createMethodCall(u"org.freedesktop.Notifications"_s, u"/org/freedesktop/Notifications"_s,
                                                            u"org.freedesktop.Notifications"_s, u"Notify"_s);
            m << u"Music"_s << 0u << MusicService::kApp << tr("%1 couldn\u2019t be installed").arg(name)
              << tr("Choose it again in System Settings > Desktop & Dock > Music.") << QStringList() << QVariantMap{{u"desktop-entry"_s, MusicService::kApp}} << -1;
            QDBusConnection::sessionBus().call(m, QDBus::Block, 2000);
        }
        QCoreApplication::quit();
    }
    Q_EMIT changed();
}

bool MusicSetup::finishHidden()
{
    if (!m_busy)
        return false;
    m_hidden = true;
    QGuiApplication::setQuitOnLastWindowClosed(false);
    return true;
}
