// Quit / Force Quit: SIGTERM lets a process clean up, SIGKILL ends it at once (Activity Monitor's two buttons).
#pragma once

#include <QString>

namespace am {

enum class QuitMode { Quit, ForceQuit };

// Sends SIGTERM (Quit) or SIGKILL (ForceQuit). Refuses PID <= 1 and this process; on failure returns false and
// fills *error with the reason (no such process, not permitted, ...).
bool quitProcess(qint64 pid, QuitMode mode, QString *error = nullptr);

} // namespace am
