#pragma once
#include "secret.h"

#include <QQuickItem>

// The typing part of controls/SecretField.qml. TextInput keeps what is typed in strings (and an undo history) that nobody can
// overwrite; this one hands each key straight to a Secret and tells QML nothing but the length. No copy, no cut, no undo.
class SecretInput : public QQuickItem, public SecretSource
{
    Q_OBJECT
    Q_INTERFACES(SecretSource)
    QML_ELEMENT
    Q_PROPERTY(int length READ length NOTIFY edited)
    Q_PROPERTY(int cursor READ cursor NOTIFY edited)       // units before the caret
    Q_PROPERTY(bool allSelected READ allSelected NOTIFY edited)
    Q_PROPERTY(int revision READ revision NOTIFY edited)   // counts changes: matches() is worth asking again

public:
    explicit SecretInput(QQuickItem *parent = nullptr);
    int length() const { return m_secret.length(); }
    int cursor() const { return m_cursor; }
    bool allSelected() const { return m_all; }
    int revision() const { return m_revision; }
    QVariant inputMethodQuery(Qt::InputMethodQuery q) const override;
    Secret &secret() override { return m_secret; }
    void wipeSecret() override { clear(); }

    Q_INVOKABLE void clear();
    Q_INVOKABLE bool matches(SecretInput *other) const { return other && m_secret == other->m_secret; }

Q_SIGNALS:
    void edited();
    void accepted();   // Return

protected:
    bool event(QEvent *e) override;
    void keyPressEvent(QKeyEvent *e) override;
    void inputMethodEvent(QInputMethodEvent *e) override;
    void focusOutEvent(QFocusEvent *e) override;

private:
    void type(QStringView text);
    void changed();
    Secret m_secret;
    int m_cursor = 0, m_revision = 0;
    bool m_all = false;
};
