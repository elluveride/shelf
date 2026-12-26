#include "kwinwatch.h"

#include <QCoreApplication>
#include <QLoggingCategory>
#include <QString>

#include <atomic>
#include <unistd.h>

static QtMessageHandler s_next = nullptr;
static void (*s_leaving)() = nullptr;
static std::function<void()> s_renew;
static std::atomic<bool> s_settled{false}, s_waiting{false}, s_back{false};

// Qt has no signal for it, only these words
static void listen(QtMsgType type, const QMessageLogContext &context, const QString &text)
{
    if (s_next)
        s_next(type, context, text);
    if (text.startsWith(QLatin1StringView("The Wayland connection broke"))) {
        if (!s_settled) {
            if (s_leaving)
                s_leaving();
            _exit(1);   // Restart=on-failure
        }
        s_back = false;
        s_waiting = true;
        alarm(KWinWatch::BackSecs);
    } else if (s_waiting && text.startsWith(QLatin1StringView("Attempting wayland reconnect"))) {
        // comes when the event loop turns again: frames before that were still on their way to the old KWin
        QMetaObject::invokeMethod(qApp, [] {
            s_back = true;
            if (s_renew)
                s_renew();
        }, Qt::QueuedConnection);
    }
}

void KWinWatch::install(void (*leaving)())
{
    s_leaving = leaving;
    s_next = qInstallMessageHandler(listen);
}

void KWinWatch::whenBack(std::function<void()> renew) { s_renew = std::move(renew); }

void KWinWatch::settled() { s_settled = true; }

bool KWinWatch::reconnecting() { return s_waiting && !s_back; }

void KWinWatch::drawn()
{
    if (s_back && s_waiting.exchange(false))
        alarm(0);
}
