// Signals to processes, with the checks that keep them from reaching the wrong one.
#pragma once

#include <QString>
#include <QtTypes>

namespace am {

enum class QuitMode { Quit, ForceQuit };   // SIGTERM, SIGKILL

// Never to init, to this app or to a process group. startTicks (ProcessRow) says which process was meant: if its pid belongs to
// another one by now, nothing is sent. 0 = not known, only for a pid the caller has just made itself.
bool sendSignal(qint64 pid, int signal, quint64 startTicks, QString *error = nullptr);
bool quitProcess(qint64 pid, QuitMode mode, QString *error = nullptr, quint64 startTicks = 0);

} // namespace am
