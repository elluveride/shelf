// Windows besides the main one: the Quit confirmation alert, the process inspector (i) and GPU History.
#pragma once

#include <QDialog>
#include <QHash>
#include <QWidget>

class QLabel;
class QPushButton;
class Sampler;

namespace am {
class SummaryPanel;

// A Golden Gate alert: narrow rounded panel, bold title, informative text, full-width capsule buttons stacked with
// the default on top. Every message the app shows goes through this (no QMessageBox: it draws KDE's dialog).
class AlertDialog : public QDialog
{
    Q_OBJECT
public:
    struct Button { int id; const char *name, *text; bool primary; };   // the first primary one is the default
    AlertDialog(const QString &title, const QString &info, const QList<Button> &buttons, QWidget *parent = nullptr);
    int choice() const { return m_choice; }   // the clicked button's id; -1 when dismissed with Escape
    QPushButton *button(int id) const;

protected:
    void paintEvent(QPaintEvent *) override;

private:
    int m_choice = -1;
    QHash<int, QPushButton *> m_buttons;
};

// "Are you sure you want to quit this process?" with Cancel / Force Quit / Quit, like Activity Monitor's alert.
class QuitDialog : public AlertDialog
{
    Q_OBJECT
public:
    enum Choice { Cancel, Quit, ForceQuit };

    explicit QuitDialog(const QString &processName, QWidget *parent = nullptr);
    Choice choice() const { return AlertDialog::choice() < 0 ? Cancel : Choice(AlertDialog::choice()); }
    QPushButton *button(Choice c) const { return AlertDialog::button(c); }   // objectNames "cancel", "forceQuit", "quit"
};

// A one-button (OK) warning alert, e.g. "The process X could not be quit."
class MessageAlert : public AlertDialog
{
    Q_OBJECT
public:
    MessageAlert(const QString &title, const QString &info, QWidget *parent = nullptr);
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

// Window > GPU History: the graphics memory in use (GpuMemory). What the driver doesn't tell, it says so.
class GpuHistoryWindow : public QWidget
{
    Q_OBJECT
public:
    explicit GpuHistoryWindow(Sampler *sampler, QWidget *parent = nullptr);
    ~GpuHistoryWindow() override;
    void refresh();
private:
    Sampler *m_sampler;
    SummaryPanel *m_panel;
    QLabel *m_note;
};

} // namespace am
