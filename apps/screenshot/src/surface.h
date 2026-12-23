#pragma once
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
public:
    using QObject::QObject;
    // Wayland: turns the (not yet shown) window into an overlay layer surface over the active display. False elsewhere.
    Q_INVOKABLE bool makeOverlay(QWindow *window);
    // rects: list of QRectF (window coordinates). Empty list = whole window takes input.
    Q_INVOKABLE void setInputRects(QWindow *window, const QVariantList &rects);
    // Rounded-rect blur regions; radius < 0 = capsule.
    Q_INVOKABLE void setBlurRects(QWindow *window, const QVariantList &rects, qreal radius);
    // Opens the picture in Preview with the Markup toolbar up. False when Preview isn't installed.
    // `opened` comes once it was started: until then this window has to stay, the activation token hangs on it.
    Q_INVOKABLE bool openMarkup(QWindow *window, const QUrl &file);
Q_SIGNALS:
    void opened();
};
