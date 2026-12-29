#pragma once
// The Emoji & Symbols viewer is the shell's. What is chosen there goes into the field of this app that had the keyboard last:
// the shell says so over D-Bus (org.shelf.Emoji, shell/backend/emojipicker.h) and hears how it went. Listens from the moment
// a text field is used for the first time.
//
// Write with Jarvis from a field's menu: the shell's panel gets the text, this app's name on the bus and an id for the place it came
// from. "Replace" in the panel comes back with that id (org.shelf.Field), from the shell only, and is done only while everything is as it
// was: the field is there and in sight, can be written in, holds no secret, and its whole text is the same.
#include "fieldreply.h"

#include <QByteArray>
#include <QDBusContext>
#include <QObject>
#include <QPointer>

class QTextDocument;

class TextBridge : public QObject, protected QDBusContext
{
    Q_OBJECT
    Q_CLASSINFO("D-Bus Interface", "org.shelf.Field")
public:
    enum Result { Inserted, NoField, Secret };   // also on D-Bus
    explicit TextBridge(QObject *parent);
    static Result insert(QObject *field, const QString &text);
    static void writeWithJarvis(const QString &text);   // the shell's panel, with this text (never from a secret field)
    static QString writeFromField(QObject *field, const QString &text, int start, int end);   // the same, with a way back; its id
    static FieldReply::Replaced canReplace(const QString &id);
    static FieldReply::Replaced replace(const QString &id, const QString &text);                           // one step for Undo

public Q_SLOTS:
    Q_SCRIPTABLE int CanReplace(const QString &id);
    Q_SCRIPTABLE int Replace(const QString &id, const QString &text, qlonglong stamp);

private Q_SLOTS:
    void onInsert(uint pid, uint id, qlonglong stamp, const QString &text);

private:
    bool fromShell() const;
    struct Source {
        QString id;
        QPointer<QObject> field;
        QPointer<QTextDocument> document;      // of a multi-line one
        int start = 0, end = 0;
        QByteArray hash;                       // of all its text
    };
    static Source s_source;                    // the last one: there is one panel
};
