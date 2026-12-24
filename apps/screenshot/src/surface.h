#pragma once
#include <QGuiApplication>
#include <QObject>
#include <QRectF>
#include <QUrl>
#include <QVariantList>

class QWindow;

// Window plumbing QML can't do itself: the toolbar lives in one full-screen transparent window (a Wayland client
// can't place a toplevel at bottom-centre), so input is limited to the visible parts and the blur region (drawn by
// shelf-glass, like any KWin blur client) follows the toolbar's rounded shape.
class ScreenshotSurface : public QObject
{
    Q_OBJECT
    Q_PROPERTY(bool remembers READ remembers CONSTANT)
public:
    using QObject::QObject;
    // The toolbar's mode and options are kept between starts; not when it only renders for a test
    bool remembers() const { return QGuiApplication::platformName().startsWith(QLatin1String("wayland")); }
    // Wayland: turns the (not yet shown) window into an overlay layer surface over the active display. False elsewhere.
    Q_INVOKABLE bool makeOverlay(QWindow *window);
    // rects: list of QRectF (window coordinates). Empty list = whole window takes input.
    Q_INVOKABLE void setInputRects(QWindow *window, const QVariantList &rects);
    // Rounded-rect blur regions; radius < 0 = capsule.
    Q_INVOKABLE void setBlurRects(QWindow *window, const QVariantList &rects, qreal radius);
    // Opens the picture in Preview with the Markup toolbar up. False when Preview isn't installed.
    // `opened` comes once it was started: until then this window has to stay, the activation token hangs on it.
    Q_INVOKABLE bool openMarkup(QWindow *window, const QUrl &file);
    // The Jarvis app with the picture attached (sent only when the user sends the question) / the file in Finder
    Q_INVOKABLE bool askJarvis(QWindow *window, const QUrl &file);
    Q_INVOKABLE bool reveal(QWindow *window, const QUrl &file);
Q_SIGNALS:
    void opened();
private:
    bool openWith(QWindow *window, const QUrl &file, const QString &program, const QString &appId, const QString &option);
};
