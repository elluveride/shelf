#pragma once
#include <QJsonObject>
#include <QLocalSocket>
#include <QObject>
#include <QQmlEngine>
#include <QTimer>
#include <QVariantMap>

// The Music app's own state and commands, beside what MPRIS knows (NowPlaying): shuffle, repeat, lyrics, closing its window,
// the MiniPlayer. Music is Zen; its companion (session/music/companion/api.js, Link) listens on a socket in the user's
// runtime folder, the only place a Flatpak shares with the desktop, and this connects to it while Music runs. Lines of JSON:
//   from Music: {state: {signedIn, page, shuffle, repeat, liked, lyrics, upNext, volume, fullPlayer} | null}, {do: close | show | mini}
//   to Music:   {page: command}, {app: command}, {did: "close"}; the app commands "covered" and "seen" let its page sleep
//               while another window lies over it, as it does by itself when the window is closed or minimized
// What it says comes from a web page in the end: only known fields with known values are taken, and nothing of it is an
// address, a path or text that is shown.
class MusicLink : public QObject
{
    Q_OBJECT
    QML_ELEMENT
    QML_SINGLETON
    Q_PROPERTY(bool running READ running WRITE setRunning NOTIFY runningChanged)   // Music has a window (MusicApp.qml)
    Q_PROPERTY(bool connected READ connected NOTIFY changed)
    // {} = unknown: no connection, or not on YouTube Music's page. A field that isn't known is missing.
    Q_PROPERTY(QVariantMap state READ state NOTIFY changed)
    Q_PROPERTY(bool miniActive MEMBER miniActive)   // it has the keyboard: Cmd+Q means Music, not the window behind (ShellState)
    Q_PROPERTY(bool covered READ covered WRITE setCovered NOTIFY coveredChanged)   // nobody can see its window (MusicApp.qml)
    Q_PROPERTY(bool mini READ mini WRITE setMini NOTIFY miniChanged)   // the MiniPlayer stands in for the window

public:
    explicit MusicLink(QObject *parent);
    MusicLink(const QStringList &paths, QObject *parent);   // tests
    ~MusicLink() override { m_socket.disconnect(this); }   // it still says that it closes, when the members below are gone
    static MusicLink *create(QQmlEngine *, QJSEngine *);
    static QStringList defaultPaths();   // of the chosen service; Spotify's app has no such socket
    void setPaths(const QStringList &paths);   // another service
    static QVariantMap parseState(const QJsonObject &o);

    bool running() const { return m_running; }
    void setRunning(bool on);
    bool connected() const { return m_socket.state() == QLocalSocket::ConnectedState; }
    QVariantMap state() const { return m_state; }
    bool mini() const { return m_mini; }
    bool miniActive = false;
    void setMini(bool on);
    bool covered() const { return m_covered; }
    void setCovered(bool on);

    Q_INVOKABLE void page(const QString &command) { send({{QStringLiteral("page"), command}}); }
    Q_INVOKABLE void app(const QString &command) { send({{QStringLiteral("app"), command}}); }
    Q_INVOKABLE void closed() { send({{QStringLiteral("did"), QStringLiteral("close")}}); }   // the answer to closeRequested
    // YouTube Music has one button that steps through off, all, one: pressed again until it is there
    Q_INVOKABLE void setRepeat(const QString &mode);
    Q_INVOKABLE void setShuffle(bool on);
    Q_INVOKABLE void requestClose() { Q_EMIT closeRequested(); }

Q_SIGNALS:
    void runningChanged();
    void changed();
    void miniChanged();
    void coveredChanged();
    void closeRequested();
    void showRequested();
    void miniRequested();
    void quitRequested();

private:
    void init();
    void send(const QJsonObject &message);
    void read();
    void take(const QByteArray &line);
    void setState(const QVariantMap &state);
    void retry();
    static constexpr int kMaxLine = 4096;

    QStringList m_paths;
    QLocalSocket m_socket;
    QByteArray m_text;
    QTimer m_retry, m_repeatLimit;
    int m_tries = 0;
    QVariantMap m_state;
    QString m_repeat;       // where setRepeat is going
    int m_presses = 0;
    bool m_running = false, m_mini = false, m_covered = false;
};
