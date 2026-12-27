#pragma once
// System Settings > Keyboard > Text Input: ~/.config/shelf/textinput.conf. Every app watches the file, so a switch counts in
// apps that are already open.
#include <QFileSystemWatcher>
#include <QObject>
#include <QTimer>

class TextInputSettings : public QObject
{
    Q_OBJECT
public:
    enum Option { Accents, Spelling, SmartQuotes, Capitals };
    static TextInputSettings *instance();
    explicit TextInputSettings(const QString &file, QObject *parent = nullptr);   // tests

    bool on(Option o) const { return m_on[o]; }
    void set(Option o, bool on);

Q_SIGNALS:
    void changed();

private:
    void read();
    void watch();
    QString m_file;
    bool m_on[4];
    QFileSystemWatcher m_watch;
    QTimer m_soon;
};
