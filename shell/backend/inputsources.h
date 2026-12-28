#pragma once
#include "keylayouts.h"

#include <QDBusConnection>
#include <QObject>
#include <QQmlEngine>
#include <QVariantList>

// The menu bar's input menu: KWin keeps the layouts and the current one (org.kde.keyboard, /Layouts) and says when either changes.
// Only there with two or more. While the screen is locked, a layout without Latin letters gives way to the first that has them, or the
// password couldn't be typed; afterwards the old one is back.
class InputSources : public QObject
{
    Q_OBJECT
    QML_ELEMENT
    QML_SINGLETON
    Q_PROPERTY(bool available READ available NOTIFY changed)
    Q_PROPERTY(QVariantList sources READ sources NOTIFY changed)   // [{name, badge, current}]
    Q_PROPERTY(QString badge READ badge NOTIFY changed)
    Q_PROPERTY(QString name READ name NOTIFY changed)
public:
    explicit InputSources(QObject *parent) : InputSources(QDBusConnection::sessionBus(), {}, parent) {}
    InputSources(QDBusConnection bus, const QString &kxkbrc, QObject *parent);   // tests
    static InputSources *instance();
    static InputSources *create(QQmlEngine *, QJSEngine *);

    bool available() const { return m_layouts.size() > 1; }
    QVariantList sources() const;
    QString badge() const;
    QString name() const;
    int current() const { return m_current; }
    Q_INVOKABLE void select(int index);
    Q_INVOKABLE void step(int by);   // Ctrl+Space: the one used before; Ctrl+Opt+Space: the next in the menu
    Q_INVOKABLE void previous();

Q_SIGNALS:
    void changed();

public Q_SLOTS:
    void setLocked(bool locked);

private Q_SLOTS:
    void layoutChanged(uint index);
    void refresh();

private:
    struct Entry { KeyLayout layout; QString name; };
    void setCurrent(int index);
    QDBusConnection m_bus;
    QString m_file;
    QList<Entry> m_layouts;
    int m_current = 0, m_before = -1;
    int m_beforeLock = -1;
};
