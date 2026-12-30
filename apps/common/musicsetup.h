// Choosing the music service (Setup Assistant > Music, System Settings > Desktop & Dock > Music): what a service still needs on this
// computer, and getting it from Flathub through the App Store's backend. Nothing is installed before install(), which the button
// under the description of the app calls. The choice itself is ShellSettings::musicService and is made once the app is there.
#pragma once
#include <QObject>
#include <QQmlEngine>
#include <QVariantMap>
#include <functional>

namespace appstore { class PackageBackend; }

class MusicSetup : public QObject
{
    Q_OBJECT
    QML_ELEMENT
    QML_SINGLETON
    // The service that was asked for and whose app is missing, "" = none
    Q_PROPERTY(QString wanted READ wanted NOTIFY changed)
    // That app: {name, title, about}
    Q_PROPERTY(QVariantMap app READ app NOTIFY changed)
    Q_PROPERTY(bool busy READ busy NOTIFY changed)
    Q_PROPERTY(double progress READ progress NOTIFY progressChanged)
    Q_PROPERTY(QString error READ error NOTIFY changed)
    // Apple Music isn't offered until somebody with a subscription has heard a full song on Linux (docs/music.md).
    // To try it: shell.conf [Music] offerApple=true. Whoever has chosen it already keeps seeing it.
    Q_PROPERTY(bool offersApple READ offersApple CONSTANT)

public:
    explicit MusicSetup(QObject *parent = nullptr);

    QString wanted() const { return m_wanted; }
    QVariantMap app() const;
    bool busy() const { return m_busy; }
    double progress() const { return m_progress; }
    QString error() const { return m_error; }
    static bool offersApple();

    // The service's app is here: Flathub's in either installation, or one of its commands (Arch's packages)
    static bool installed(const QString &service);

    // Chooses the service if its app is here, otherwise `app` tells what is missing. A running download goes on: false.
    Q_INVOKABLE bool choose(const QString &service);
    Q_INVOKABLE void install();
    // Forgets the question, and stops a download
    Q_INVOKABLE void cancel();
    // The window is closing and a download is running: true = the program stays without a window until it is done, then quits
    Q_INVOKABLE bool finishHidden();

    // Tests: another package source. Made at the first install().
    static std::function<appstore::PackageBackend *(QObject *)> makeBackend;

Q_SIGNALS:
    void changed();
    void progressChanged();

private:
    void done(bool ok, const QString &error);
    static void set(const QString &service);

    appstore::PackageBackend *m_backend = nullptr;
    QString m_wanted, m_error;
    double m_progress = 0;
    bool m_busy = false, m_hidden = false, m_cancelled = false;
};
