#pragma once
#include <QDateTime>
#include <QObject>
#include <QPointer>
#include <QQmlEngine>
#include <QStringList>
#include <QTimer>
#include <QVariantList>

class QProcess;

// Spotlight's file results (IDEA.md 5.4) from Baloo's index (`baloosearch6 --scope filename`), ranked like macOS:
// a name that starts with the query beats one that merely contains it, files in the user's folders beat build trees
// and package caches, shallow paths beat deep ones. What has the words inside it comes after what has them in its name.
// Queries are debounced and a newer query kills the older search.
class FileSearch : public QObject
{
    Q_OBJECT
    QML_ELEMENT
    QML_SINGLETON
    Q_PROPERTY(QVariantList results READ results NOTIFY resultsChanged)   // [{url, path, name, folder, isImage, detail, where}]
    Q_PROPERTY(QString query READ query NOTIFY resultsChanged)            // the query `results` answer
    Q_PROPERTY(bool available READ available CONSTANT)

public:
    explicit FileSearch(QObject *parent = nullptr);
    QVariantList results() const { return m_results; }
    QString query() const { return m_resultsQuery; }
    bool available() const;

    Q_INVOKABLE void search(const QString &query);   // "" clears
    Q_INVOKABLE void open(const QString &url) const;
    Q_INVOKABLE void reveal(const QString &url) const;   // Cmd+Return: show in Finder

    // Pure ranking for tests: higher is better; < 0 means "don't show".
    static int score(const QString &path, const QString &query, const QString &home);
    static QStringList rank(const QStringList &paths, const QString &query, const QString &home, int limit);
    // Documents with the words in them, for the places the names left free: never in build trees and caches
    static QStringList rankContents(const QStringList &paths, const QStringList &named, const QString &query, const QString &home, int limit);
    static bool secret(const QString &path);          // keys and passwords: never found by their contents
    static void closeIndex(const QString &dir);       // Baloo's folder: for the user alone
    static QVariantList rows(const QStringList &paths, const QString &query, const QString &home, const QStringList &contents = {});   // reads the disk
    static QVariantMap row(const QString &path, const QString &home, const QDateTime &now);

Q_SIGNALS:
    void resultsChanged();

private:
    void run();
    void ask(const QString &query, const QStringList &named, bool contents);
    QTimer m_debounce;
    QString m_pending, m_resultsQuery;
    QPointer<QProcess> m_proc;
    QVariantList m_results;
    bool m_indexClosed = false;
};
