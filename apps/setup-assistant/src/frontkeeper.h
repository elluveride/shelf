#pragma once
#include <QEvent>
#include <QTimer>
#include <QWindow>

#include <functional>

// At the first login the assistant isn't the only thing that opens: CachyOS' welcome window comes a moment later and covers it.
// For the first seconds, until somebody touches the assistant, it is brought back in front, a few times at most.
class FrontKeeper : public QObject
{
public:
    FrontKeeper(QWindow *window, std::function<void()> bring, int everyMs = 700, int rounds = 30, int times = 3)
        : QObject(window), m_window(window), m_bring(std::move(bring)), m_rounds(rounds), m_times(times)
    {
        window->installEventFilter(this);
        m_timer.callOnTimeout(this, [this] {
            if (--m_rounds <= 0 || (!m_window->isActive() && m_times-- <= 0))
                m_timer.stop();
            else if (!m_window->isActive())
                m_bring();
        });
        m_timer.start(everyMs);
    }
    bool running() const { return m_timer.isActive(); }

protected:
    bool eventFilter(QObject *, QEvent *e) override
    {
        if (e->type() == QEvent::MouseButtonPress || e->type() == QEvent::TouchBegin || e->type() == QEvent::KeyPress)
            m_timer.stop();
        return false;
    }

private:
    QWindow *m_window;
    std::function<void()> m_bring;
    QTimer m_timer;
    int m_rounds, m_times;
};
