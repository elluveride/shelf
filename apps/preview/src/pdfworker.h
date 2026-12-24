#pragma once
// A PDF's slow work, away from the window: draws pages ahead of the reader and looks for words. It has a Poppler document of
// its own over the same bytes (Poppler's documents mustn't be shared between threads), so it knows the pages as the file has
// them; pages with form fields filled in here are drawn by Document itself.
// Pages that are asked for go before the search, and the search goes on page by page between them.
#include <QByteArray>
#include <QImage>
#include <QList>
#include <QMutex>
#include <QRectF>
#include <QSet>
#include <QThread>
#include <QWaitCondition>

class PdfWorker : public QThread
{
    Q_OBJECT
public:
    struct Drawing { quint64 name = 0; int source = 0, rotation = 0; QSize size; double dpi = 144; };
    struct Hit {
        int source = -1, count = 0;
        QString before, match, after;       // the first one, with some words around it
        QList<QRectF> rects;                // all of them, in points on the page as the file shows it
    };

    PdfWorker(const QByteArray &bytes, const QByteArray &password, QObject *parent = nullptr);
    ~PdfWorker() override;
    void draw(const QList<Drawing> &wanted);         // the most urgent first; replaces what hasn't begun
    void search(const QString &query, const QList<int> &order);   // order: source pages; replaces the search that runs
    void stopSearch() { search({}, {}); }

Q_SIGNALS:
    void drawn(quint64 name, const QImage &image);
    void found(const QString &query, const PdfWorker::Hit &hit);
    void searched(const QString &query);             // all pages are done

protected:
    void run() override;

private:
    QByteArray m_bytes, m_password;
    QMutex m_lock;
    QWaitCondition m_wake;
    QList<Drawing> m_wanted;
    QString m_query;
    QList<int> m_order;
    bool m_quit = false, m_searching = false;
};
Q_DECLARE_METATYPE(PdfWorker::Hit)
