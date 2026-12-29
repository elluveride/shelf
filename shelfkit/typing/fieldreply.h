#pragma once
// What the shell and a field's app say to each other about "Replace" in Write with Jarvis (textbridge.h, shell/backend/jarvis.h).
#include <QtGlobal>

#include <chrono>

namespace FieldReply
{
enum Replaced { Done, Gone, Changed };      // on D-Bus
constexpr int AnswerMs = 3000;              // so long the shell waits; an app that hung meanwhile must not replace anything later
inline qint64 now()                         // the clock all processes share
{
    return std::chrono::duration_cast<std::chrono::milliseconds>(std::chrono::steady_clock::now().time_since_epoch()).count();
}
}
