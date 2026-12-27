#pragma once
// Spelling with Hunspell, in a thread of its own: loading a dictionary takes a tenth of a second and typing never waits for
// it. The dictionary is only in memory while a field that is checked is open. Without one everything counts as right.
// Learned words: ~/.local/share/shelf/spelling/words.txt, one per line.
#include <QFileSystemWatcher>
#include <QObject>
#include <QStringList>
#include <QThread>
#include <QTimer>

#include <functional>

class Hunspell;

struct Misspelling {
    int start = 0, length = 0;
    bool operator==(const Misspelling &) const = default;
};

class Speller : public QObject
{
    Q_OBJECT
public:
    static Speller *instance();
    ~Speller() override;

    static QString dictionary();            // path of the .aff for the user's language, or of en_US; empty: none
    static QString languageName();          // "English (United States)"; empty: no dictionary
    static QString wordsFile();

    using Texts = QList<QPair<int, QString>>;                              // any number the asker knows it by, text
    using Results = QList<QPair<int, QList<Misspelling>>>;
    void check(const Texts &texts, QObject *asker, std::function<void(const Results &)> done);
    QStringList suggestions(const QString &word);                          // waits; for a menu
    void learn(const QString &word);
    static bool learned(const QString &word);

    void use();                             // a checked field is there, or
    void release();                         // gone: the dictionary leaves the memory a while after the last one

Q_SIGNALS:
    void wordsChanged();                    // learned here or in another app: check again

private:
    class Worker;
    Speller();
    QThread m_thread;
    Worker *m_worker;
    QTimer m_idle;
    QFileSystemWatcher m_watch;
    int m_users = 0;
};
