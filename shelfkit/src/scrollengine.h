#pragma once
#include "scrollcore.h"
#include "shelfkit_export.h"

#include <QAbstractAnimation>
#include <QPointer>
#include <QQmlEngine>
#include <QQuickItem>

class QQuickFlickable;

// Scrolls a Flickable (ListView, GridView, TableView) the way scrollcore.h describes. Used through Scroller.qml.
class SHELFKIT_EXPORT ScrollEngine : public QObject
{
    Q_OBJECT
    QML_ELEMENT
    Q_PROPERTY(QQuickItem *flick READ flick WRITE setFlick NOTIFY flickChanged)
    Q_PROPERTY(ShelfScroll::Axis *horizontal READ horizontal CONSTANT)
    Q_PROPERTY(ShelfScroll::Axis *vertical READ vertical CONSTANT)
    Q_PROPERTY(bool always READ always NOTIFY alwaysChanged)   // the bars are always there and need room of their own

public:
    explicit ScrollEngine(QObject *parent = nullptr);
    ~ScrollEngine() override;
    QQuickItem *flick() const;
    void setFlick(QQuickItem *item);   // a Flickable
    ShelfScroll::Axis *horizontal() const { return m_h; }
    ShelfScroll::Axis *vertical() const { return m_v; }
    bool always() const { return ShelfScroll::Prefs::instance()->always(); }

Q_SIGNALS:
    void flickChanged();
    void alwaysChanged();

protected:
    bool eventFilter(QObject *o, QEvent *e) override;

private:
    class Frames;   // the frame-synchronous clock of motion.h
    QPointer<QQuickFlickable> m_flick;
    ShelfScroll::Axis *m_h, *m_v;
    ShelfScroll::Wheel m_wheel;
    Frames *m_frames;
};
