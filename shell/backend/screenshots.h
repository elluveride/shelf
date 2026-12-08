#pragma once
#include <QDateTime>
#include <QImage>
#include <QObject>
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
    explicit Screenshots(QObject *parent = nullptr);
    static Screenshots *create(QQmlEngine *, QJSEngine *);

    bool selecting() const { return m_selecting; }
    QUrl lastFile() const { return m_last; }

    // Cmd+Shift+3: the whole workspace (all screens)
    Q_INVOKABLE void captureScreen();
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

Q_SIGNALS:
    void selectingChanged();
    void aboutToCapture();   // hide transient shell UI (thumbnail, popups) before KWin renders
    void captured(const QUrl &file);
    void failed(const QString &reason);

private:
    void call(const QString &method, const QList<QVariant> &leadingArgs, const QVariantMap &options);
    void save(const QImage &img);
    bool m_selecting = false;
    bool m_hideCaller = false;
    QUrl m_last;
};
