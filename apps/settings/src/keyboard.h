#pragma once
#include <QObject>
#include <QQmlEngine>
#include <QVariantList>

#include <functional>

// Settings > Keyboard.
//  - Key repeat: kcminputrc [Keyboard] KeyRepeat (repeat | nothing), RepeatRate (keys/s), RepeatDelay (ms). Written
//    with KConfig's change notification (KWin's input config watcher applies it live) plus a KWin reconfigure.
//  - Input sources: kxkbrc [Layout] LayoutList / VariantList, named from xkb's evdev.lst (read-only)
//  - Keyboard Shortcuts…: every active global shortcut in kglobalshortcutsrc, grouped by component (read-only)
class KeyboardBackend : public QObject
{
    Q_OBJECT
    QML_NAMED_ELEMENT(KeyboardSettings)
    QML_SINGLETON
    // slider stops: rate in keys/s (0 = Off), delay in ms (long -> short)
    Q_PROPERTY(QVariantList rateStops READ rateStops CONSTANT)
    Q_PROPERTY(QVariantList delayStops READ delayStops CONSTANT)
    Q_PROPERTY(int rateIndex READ rateIndex NOTIFY changed)
    Q_PROPERTY(int delayIndex READ delayIndex NOTIFY changed)
    Q_PROPERTY(bool repeatEnabled READ repeatEnabled NOTIFY changed)
    Q_PROPERTY(QVariantList inputSources READ inputSources NOTIFY changed)   // [{layout, variant, name}]
    Q_PROPERTY(QString inputSourcesText READ inputSourcesText NOTIFY changed)

public:
    using Reconfigure = std::function<void()>;
    explicit KeyboardBackend(QObject *parent = nullptr);
    KeyboardBackend(Reconfigure reconfigure, bool notify, const QString &xkbRules, QObject *parent);   // tests
    static KeyboardBackend *create(QQmlEngine *, QJSEngine *);

    static QVariantList rateStops() { return {0, 2, 6, 12, 18, 25, 33}; }
    static QVariantList delayStops() { return {2000, 1500, 1000, 600, 400, 250, 150}; }
    // nearest stop for a stored value
    static int nearestIndex(const QVariantList &stops, double value, int from = 0);
    // evdev.lst -> {"us": "English (US)", "de(nodeadkeys)": "German (no dead keys)", ...}
    static QHash<QString, QString> parseXkbNames(const QString &evdevLst);
    // kglobalshortcutsrc text -> [{component, componentName, action, description, shortcut}] (active shortcuts only)
    static QVariantList parseShortcuts(const QString &file);

    int rateIndex() const;
    int delayIndex() const;
    bool repeatEnabled() const;
    QVariantList inputSources() const;
    QString inputSourcesText() const;

    Q_INVOKABLE void setRateIndex(int i);
    Q_INVOKABLE void setDelayIndex(int i);
    Q_INVOKABLE QVariantList shortcuts() const;   // from the user's kglobalshortcutsrc
    Q_INVOKABLE void refresh() { Q_EMIT changed(); }

Q_SIGNALS:
    void changed();

private:
    void applied();
    Reconfigure m_reconfigure;
    bool m_notify = true;
    QString m_xkbRules;
    mutable QHash<QString, QString> m_names;
};
