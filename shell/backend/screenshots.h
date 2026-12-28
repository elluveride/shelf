#pragma once
#include <QDateTime>
#include <QImage>
#include <QObject>
#include <functional>
#include <QQmlEngine>
#include <QRect>
#include <QUrl>

// Screenshots (IDEA.md 5.12). Capture goes through KWin's org.kde.KWin.ScreenShot2 D-Bus API (image streamed over a
// pipe); the UI is ours: region selector, floating thumbnail, shutter sound. Files land on the Desktop as
// "Screenshot YYYY-MM-DD at H.MM.SS AM.png".
class Screenshots : public QObject
{
    Q_OBJECT
    QML_ELEMENT
    QML_SINGLETON
    Q_PROPERTY(bool selecting READ selecting NOTIFY selectingChanged)
    Q_PROPERTY(QUrl lastFile READ lastFile NOTIFY captured)

public:
    explicit Screenshots(QObject *parent);
    static Screenshots *create(QQmlEngine *, QJSEngine *);

    bool selecting() const { return m_selecting; }
    QUrl lastFile() const { return m_last; }

    // Cmd+Shift+3: every display, one file each (macOS); captured() is sent for the main one, `main`
    // (an output name)
    Q_INVOKABLE void captureScreen(const QString &main = {});
    // Cmd+Shift+4: show the region selector; captureArea() is called by it with the chosen rect (logical px)
    Q_INVOKABLE void beginSelection();
    Q_INVOKABLE void cancelSelection();
    Q_INVOKABLE void captureArea(qreal x, qreal y, qreal w, qreal h);
    // Space in the selector: the window under the pointer, with its shadow
    Q_INVOKABLE void captureWindowUnderCursor();

    // KWin's hide-caller-windows. Off by default: shelf-shell owns the wallpaper, menu bar and Dock. The standalone
    // Screenshot app turns it on so its toolbar stays out of the picture.
    bool hideCallerWindows() const { return m_hideCaller; }
    void setHideCallerWindows(bool hide) { m_hideCaller = hide; }

    // Pure helpers, public for tests.
    static QString fileNameFor(const QDateTime &t);
    static QString uniquePath(const QString &dir, const QString &fileName);
    static QImage imageFromRaw(const QByteArray &data, const QVariantMap &meta);
    QString write(const QImage &img, const QString &fileName);   // on the Desktop; "" = failed (reported)

Q_SIGNALS:
    void selectingChanged();
    void aboutToCapture();   // hide transient shell UI (thumbnail, popups) before KWin renders
    void captured(const QUrl &file);
    void failed(const QString &reason);
    void cancelled();   // Esc or a mere click in the region selector: no picture will come

private:
    bool endSelection();   // true: it was open
    // `then` gets the picture (null = failed, already reported); without it the picture is saved
    void call(const QString &method, const QList<QVariant> &leadingArgs, const QVariantMap &options,
              std::function<void(const QImage &)> then = {});
    void save(const QImage &img);
    bool m_selecting = false;
    bool m_hideCaller = false;
    QUrl m_last;
};
