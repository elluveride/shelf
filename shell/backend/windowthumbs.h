#pragma once
#include <QHash>
#include <QSet>
#include <QImage>
#include <QObject>
#include <QQmlEngine>
#include <QQuickImageProvider>

// Minimized-window thumbnails for the Dock (IDEA.md 5.2): KWin renders the window through ScreenShot2.CaptureWindow
// (the shell's desktop file lists that restricted interface), the Dock shows it via image://windowthumb/<uuid>.
// Capture happens while the window is still shown (on deactivation / minimize), so the thumbnail is its last look.
class WindowThumbs : public QObject
{
    Q_OBJECT
    QML_ELEMENT
    QML_SINGLETON
    // bumped on every new image: append it to the image URL so QML re-requests
    Q_PROPERTY(int revision READ revision NOTIFY revisionChanged)

public:
    explicit WindowThumbs(QObject *parent = nullptr);
    ~WindowThumbs() override;
    static WindowThumbs *instance();
    static WindowThumbs *create(QQmlEngine *, QJSEngine *);

    int revision() const { return m_revision; }
    Q_INVOKABLE bool has(const QString &uuid) const { return m_images.contains(uuid); }
    // ask KWin for the window's image (no-op while one is in flight for it)
    Q_INVOKABLE void capture(const QString &uuid);
    Q_INVOKABLE void forget(const QString &uuid);
    // drop every image but these (restored / closed windows)
    Q_INVOKABLE void retain(const QStringList &uuids);
    QImage image(const QString &uuid) const { return m_images.value(uuid); }

    // longest side the thumbnail is scaled to (the Dock tile is at most Tokens.dockIconMax pt, 2x for HiDPI)
    static constexpr int MaxSide = 256;

Q_SIGNALS:
    void revisionChanged();

private:
    QHash<QString, QImage> m_images;
    QSet<QString> m_pending;
    int m_revision = 0;
};

class WindowThumbProvider : public QQuickImageProvider
{
public:
    WindowThumbProvider() : QQuickImageProvider(QQuickImageProvider::Image) {}
    QImage requestImage(const QString &id, QSize *size, const QSize &requestedSize) override;
};
