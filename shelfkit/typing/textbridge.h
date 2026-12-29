#pragma once
// The Emoji & Symbols viewer is the shell's. What is chosen there goes into the field of this app that had the keyboard last:
// the shell says so over D-Bus (org.shelf.Emoji, shell/backend/emojipicker.h) and hears how it went. Listens from the moment
// a text field is used for the first time.
#include <QObject>

class TextBridge : public QObject
{
    Q_OBJECT
public:
    enum Result { Inserted, NoField, Secret };   // also on D-Bus
    explicit TextBridge(QObject *parent);
    static Result insert(QObject *field, const QString &text);
    static void writeWithJarvis(const QString &text);   // the shell's panel, with this text (never from a secret field)

private Q_SLOTS:
    void onInsert(uint pid, uint id, qlonglong stamp, const QString &text);
};
