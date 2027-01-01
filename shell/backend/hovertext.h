#pragma once
#include <QMutex>
#include <QObject>
#include <QPointF>
#include <QQmlEngine>
#include <QSizeF>

// Settings > Accessibility > Zoom > Hover Text. shelf-glass (kwin/effects/glass/hovertext.h) says which window the pointer is
// over while Command is held; this asks that app over AT-SPI what stands there. The questions wait for answers, so they are asked
// on a thread of their own, and only the newest place counts.
class HoverText : public QObject
{
    Q_OBJECT
    QML_ELEMENT
    QML_SINGLETON
    Q_PROPERTY(QString text READ text NOTIFY changed)        // "" = nothing is shown
    Q_PROPERTY(QString screen READ screen NOTIFY changed)
    Q_PROPERTY(QPointF at READ at NOTIFY changed)            // the pointer, on that screen

public:
    struct Place { int pid = 0; QString caption; QPointF in; QSizeF size; QString screen; QPointF on; };
    static HoverText *create(QQmlEngine *, QJSEngine *);
    void setOn(bool on);
    QString text() const { return m_text; }
    QString screen() const { return m_screen; }
    QPointF at() const { return m_at; }
    static QString read(const Place &place);                 // blocks; "" = no text there, or a password

Q_SIGNALS:
    void changed();

private Q_SLOTS:
    void onAt(int pid, const QString &caption, double x, double y, double w, double h, const QString &screen, double sx, double sy);
    void onGone();

private:
    explicit HoverText(QObject *parent);   // private: QML would make one of its own instead of asking create()
    void ask(const Place &place);
    void tellKWin();
    QString m_text, m_screen;
    QPointF m_at;
    Place m_next;
    bool m_on = false, m_held = false, m_busy = false, m_again = false;
};
