#pragma once
// System Settings > Keyboard > Text Input: ~/.config/shelf/textinput.conf. Every app watches the file, so a switch counts in
// apps that are already open.
#include <QFileSystemWatcher>
#include <QList>
#include <QObject>
#include <QTimer>

#include <utility>

class TextInputSettings : public QObject
{
    Q_OBJECT
public:
    enum Option { Accents, Spelling, SmartQuotes, Capitals, Navigation, Count };
    using Replacement = std::pair<QString, QString>;   // what is typed, what stands there instead
    static TextInputSettings *instance();
    explicit TextInputSettings(const QString &file, QObject *parent = nullptr);   // tests

    bool on(Option o) const { return m_on[o]; }
    void set(Option o, bool on);
    const QList<Replacement> &replacements() const { return m_replacements; }
    void setReplacements(const QList<Replacement> &list);
    static bool valid(const Replacement &r);
    // "Keyboard navigation": off, Tab goes to text fields and lists only, in this app and at once
    void followNavigation();

Q_SIGNALS:
    void changed();

private:
    void read();
    void watch();
    QString m_file;
    bool m_on[Count];
    QList<Replacement> m_replacements;
    QFileSystemWatcher m_watch;
    QTimer m_soon;
};
