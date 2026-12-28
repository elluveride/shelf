#pragma once
#include <QObject>
#include <QString>
#include <QVariantMap>

// Finder and the desktop (part of the shell) are two processes with a list of commands to undo each; for the user they are one
// Finder. Over the session bus each tells the other what is on top of its lists and since when, so that Cmd+Z goes to whoever
// did something last, wherever it is pressed. Times are nanoseconds since the computer started, the same in both.
class UndoLink : public QObject
{
    Q_OBJECT
    Q_CLASSINFO("D-Bus Interface", "org.shelf.FileUndo1")
public:
    struct State {
        qint64 undo = 0, redo = 0;      // when the command on top was given / undone; 0 = none
        QString undoText, redoText;     // "" = it can't be undone (it is being deleted for good)
        qint64 began = 0;               // the last new command: what was undone before it can't be redone any more
        qint64 wall = 0;                // something that has no Undo was done then: nothing older may be undone
        bool operator==(const State &) const = default;
    };
    UndoLink(const QString &peerService, QObject *parent);

    static qint64 now();                // never the same twice in a process
    void publish(const State &mine);
    const State &peer() const { return m_peer; }
    void ask(bool undo);                // the other one does its Undo or Redo, if its top is still the one we know

public Q_SLOTS:
    Q_SCRIPTABLE QVariantMap Top() const;
    Q_SCRIPTABLE void Step(bool undo, qlonglong stamp);

Q_SIGNALS:
    Q_SCRIPTABLE void Changed(const QVariantMap &state);
    void peerChanged();
    void wanted(bool undo, qint64 stamp);

private Q_SLOTS:
    void onChanged(const QVariantMap &state);

private:
    void fetch();
    QString m_service;
    State m_mine, m_peer;
};
