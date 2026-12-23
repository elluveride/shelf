#pragma once
#include <QHash>
#include <QList>
#include <QObject>
#include <QQmlEngine>
#include <QVariantMap>
#include <functional>

// The shell's own alerts (session/ShellAlert.qml): questions and error messages of surfaces that have no window, like the
// desktop's files and the Apps view. One at a time, in order.
// prompt: { title, info, icon, buttons: [{ id, text, default, cancel, destructive }], applyToAll }
class Alerts : public QObject
{
    Q_OBJECT
    QML_ELEMENT
    QML_SINGLETON
    Q_PROPERTY(QVariantMap current READ current NOTIFY currentChanged)   // empty = none
public:
    using Reply = std::function<void(const QString &choice, bool applyToAll)>;
    // no default constructor: QML would prefer it to create() and end up with an instance of its own
    explicit Alerts(QObject *parent) : QObject(parent) {}
    static Alerts *instance();
    static Alerts *create(QQmlEngine *, QJSEngine *);

    QVariantMap current() const { return m_queue.isEmpty() ? QVariantMap() : m_queue.first().prompt; }
    void ask(const QVariantMap &prompt, Reply reply);
    // one OK button
    Q_INVOKABLE void message(const QString &title, const QString &info = {}, const QString &icon = QStringLiteral("finder"));
    Q_INVOKABLE void answer(const QString &choice, bool applyToAll = false);
    Q_INVOKABLE void cancel();   // Esc: the prompt's cancel button

Q_SIGNALS:
    void currentChanged();

private:
    struct Entry { QVariantMap prompt; Reply reply; };
    QList<Entry> m_queue;
};
