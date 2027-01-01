// Windows besides the main one: the Quit and Send Signal alerts and the process inspector (i). CPU Usage and the histories: cpuwindows.h
#pragma once

#include <QAbstractButton>
#include <QDialog>
#include <QHash>
#include <QStringList>
#include <QWidget>

#include <optional>

class QLabel;
class QPlainTextEdit;
class QPushButton;
class QStackedWidget;
class Sampler;

namespace am {
class SegmentedControl;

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
    void addAboveButtons(QWidget *w);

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

// A button that shows the chosen entry and opens a menu with the others
class PopUpButton : public QAbstractButton
{
    Q_OBJECT
public:
    PopUpButton(const QStringList &entries, QWidget *parent = nullptr);
    int currentIndex() const { return m_current; }
    void setCurrentIndex(int i);
    QSize sizeHint() const override;

protected:
    void paintEvent(QPaintEvent *) override;
    void keyPressEvent(QKeyEvent *e) override;

private:
    void open();
    QStringList m_entries;
    int m_current = 0;
};

// View > Send Signal to Process
class SignalDialog : public AlertDialog
{
    Q_OBJECT
public:
    SignalDialog(const QString &processName, QWidget *parent = nullptr);
    std::optional<int> chosenSignal() const;   // empty = cancelled

private:
    PopUpButton *m_signal;
};

// Inspector (toolbar i): whose process it is, then Memory, Statistics, and Open Files and Ports; refreshed with every sample.
class InspectorWindow : public QWidget
{
    Q_OBJECT
public:
    InspectorWindow(Sampler *sampler, qint64 pid, QWidget *parent = nullptr);
    qint64 pid() const { return m_pid; }
    QString field(const QString &key) const;   // parent, group, user, kind, cpu, command; real, virtual, shared, private, swapped; threads, cpuTime, switches, faults, pageIns, files

Q_SIGNALS:
    void quitRequested(qint64 pid);
    void sampleRequested(qint64 pid);
    void inspectRequested(qint64 pid);   // the parent's name was clicked

private:
    void refresh();
    void applyTheme();

    Sampler *m_sampler;
    qint64 m_pid;
    quint64 m_startTicks = 0;
    SegmentedControl *m_tabs = nullptr;
    QStackedWidget *m_pages = nullptr;
    QPlainTextEdit *m_files = nullptr;
    QList<QLabel *> m_titles;
    QHash<QString, QLabel *> m_values;
};

} // namespace am
