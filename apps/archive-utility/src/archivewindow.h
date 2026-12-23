#pragma once
#include "expander.h"

#include <QElapsedTimer>
#include <QTimer>
#include <QWidget>

#include <atomic>

class QThread;

// Works through archives one after the other. The window comes only when one takes longer than a moment; questions and
// errors come as alerts, over it or alone.
class ArchiveWindow : public QWidget
{
    Q_OBJECT
public:
    explicit ArchiveWindow(QWidget *parent = nullptr);
    ~ArchiveWindow() override;
    void expand(const QStringList &archives);
    void compress(const QStringList &paths, const QString &dir);
    void cancel();
    bool failed() const { return m_failed; }

Q_SIGNALS:
    void made(const QString &path);
    void finished();                               // everything is done, and the last alert answered

protected:
    void paintEvent(QPaintEvent *) override;
    void mousePressEvent(QMouseEvent *e) override;
    void mouseMoveEvent(QMouseEvent *e) override;
    void leaveEvent(QEvent *) override;
    void keyPressEvent(QKeyEvent *e) override;
    void closeEvent(QCloseEvent *e) override;

private:
    struct Job { QStringList paths; QString dir; bool compress = false; };   // expand: one path
    void next();
    void run(const Job &job, const QString &password = {});
    void done(const Job &job, const Archive::Result &r);
    void ask(const Job &job, bool wrong);
    void problem(const QString &title, const QString &reason);
    QString name(const Job &job) const;
    QString detail() const;
    QRectF cancelRect() const;

    QList<Job> m_queue;
    Job m_job;
    QThread *m_thread = nullptr;
    std::atomic_bool m_stop = false;
    std::atomic<qint64> m_done = 0, m_total = 0;
    QTimer m_showAfter, m_tick;
    QElapsedTimer m_since;
    bool m_failed = false, m_hover = false;
};
