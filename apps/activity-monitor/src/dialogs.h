// Windows besides the main one: the Quit confirmation alert, the process inspector (i) and GPU History.
#pragma once

#include <QDialog>
#include <QHash>
#include <QWidget>

class QLabel;
class QPushButton;
class Sampler;

namespace am {

// "Are you sure you want to quit this process?" with Cancel / Force Quit / Quit, like Activity Monitor's alert.
class QuitDialog : public QDialog
{
    Q_OBJECT
public:
    enum Choice { Cancel, Quit, ForceQuit };

    explicit QuitDialog(const QString &processName, QWidget *parent = nullptr);
    Choice choice() const { return m_choice; }
    QPushButton *button(Choice c) const;   // objectNames "cancel", "forceQuit", "quit"

protected:
    void paintEvent(QPaintEvent *) override;

private:
    Choice m_choice = Cancel;
    QHash<int, QPushButton *> m_buttons;
};

// Inspector (toolbar i): parent process, user, % CPU, memory, threads, CPU time and the command line of one
// process, refreshed with every sample.
class InspectorWindow : public QWidget
{
    Q_OBJECT
public:
    InspectorWindow(Sampler *sampler, qint64 pid, QWidget *parent = nullptr);
    qint64 pid() const { return m_pid; }
    QString field(const QString &key) const;   // keys: parent, group, user, cpu, memory, threads, cpuTime, command

Q_SIGNALS:
    void quitRequested(qint64 pid);

private:
    void refresh();

    Sampler *m_sampler;
    qint64 m_pid;
    QLabel *m_heading = nullptr;
    QHash<QString, QLabel *> m_values;
};

// Window > GPU History: there is no GPU telemetry source here, so it says so instead of drawing a fake graph.
class GpuHistoryWindow : public QWidget
{
    Q_OBJECT
public:
    explicit GpuHistoryWindow(QWidget *parent = nullptr);
};

} // namespace am
