#pragma once
#include "placement.h"

#include <QFutureWatcher>
#include <QImage>
#include <QObject>
#include <QPoint>
#include <QQuickImageProvider>
#include <QTimer>
#include <QUrl>
#include <QVariantMap>

class QQuickWindow;
class QScreen;

// The still that lies over the desktop: which one, where, how strong. Picture.qml draws it in a surface that takes neither the
// pointer nor the keyboard; Panel.qml is the little control panel. Both, and the command line, only change these properties.
class Overlay : public QObject
{
    Q_OBJECT
    Q_CLASSINFO("D-Bus Interface", "org.shelf.Overlay")
    Q_PROPERTY(QStringList stills READ stills NOTIFY changed)
    Q_PROPERTY(QString name READ name NOTIFY changed)
    Q_PROPERTY(QUrl source READ source NOTIFY changed)
    Q_PROPERTY(QRectF rect READ rect NOTIFY changed)         // logical coordinates of the display
    Q_PROPERTY(qreal strength MEMBER m_strength NOTIFY changed)
    Q_PROPERTY(qreal scale READ scale NOTIFY changed)
    Q_PROPERTY(QPoint nudge READ nudge NOTIFY changed)
    Q_PROPERTY(QString anchor READ anchor NOTIFY changed)
    Q_PROPERTY(QString mode READ mode NOTIFY changed)        // blend | difference | blink
    Q_PROPERTY(int gain MEMBER m_gain NOTIFY changed)
    Q_PROPERTY(bool shown MEMBER m_shown NOTIFY changed)
    Q_PROPERTY(bool panel MEMBER m_panel NOTIFY changed)
    Q_PROPERTY(bool keys MEMBER m_keys NOTIFY changed)       // the panel may take the keyboard
    Q_PROPERTY(int corner MEMBER m_corner NOTIFY changed)
    Q_PROPERTY(int frame READ frame NOTIFY differenceChanged)
    Q_PROPERTY(bool captured READ captured NOTIFY differenceChanged)   // false: KWin gives no pictures, the live grey mode stands in
    Q_PROPERTY(QString result READ result NOTIFY differenceChanged)
public:
    explicit Overlay(QObject *parent = nullptr);
    ~Overlay() override;

    static QStringList folders();
    // one command line, from this process or handed over by another one; returns what to print
    QString run(const QStringList &args, const QString &cwd);
    void attach(QQuickWindow *picture, QQuickWindow *panel);
    void setScreen(QScreen *screen);
    QImage differencePicture() const { return m_difference.picture; }

    QStringList stills() const { return m_names; }
    QString name() const { return m_name; }
    QUrl source() const { return m_file.isEmpty() ? QUrl() : QUrl::fromLocalFile(m_file); }
    QRectF rect() const;
    qreal scale() const { return m_scale; }
    QPoint nudge() const { return m_nudge; }
    QString anchor() const { return m_anchor; }
    QString mode() const { return m_mode; }
    int frame() const { return m_frame; }
    bool captured() const { return m_captured; }
    QString result() const;

    Q_INVOKABLE void step(int by);                  // the next or previous still
    Q_INVOKABLE void command(const QString &line) { run(line.split(u' ', Qt::SkipEmptyParts), {}); }
    Q_INVOKABLE void choose(const QString &name);
    Q_INVOKABLE void close();

public Q_SLOTS:
    Q_SCRIPTABLE QString Command(const QStringList &args, const QString &cwd) { return run(args, cwd); }

Q_SIGNALS:
    void changed();
    void differenceChanged();

private:
    bool load(const QString &wanted, const QString &cwd, QString &error);
    QString status() const;
    void keepOnTop();
    void capture();
    void compare(const QImage &live);

    QStringList m_names, m_files;
    QString m_name, m_file, m_anchor = QStringLiteral("top-left"), m_mode = QStringLiteral("blend"), m_script;
    QImage m_still;
    QScreen *m_screen = nullptr;
    qreal m_strength = 0.5, m_scale = 1;
    QPoint m_nudge;
    int m_gain = 4, m_frame = 0, m_corner = 3;
    bool m_shown = true, m_panel = true, m_keys = false, m_captured = true, m_busy = false;
    Placement::Difference m_difference;
    QTimer m_again;
    QFutureWatcher<Placement::Difference> m_work;
};

class DifferenceProvider : public QQuickImageProvider
{
public:
    explicit DifferenceProvider(Overlay *o) : QQuickImageProvider(Image), m_overlay(o) {}
    QImage requestImage(const QString &, QSize *size, const QSize &) override
    {
        const QImage i = m_overlay->differencePicture();
        if (size)
            *size = i.size();
        return i;
    }

private:
    Overlay *m_overlay;
};
