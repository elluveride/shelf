#pragma once
// Found pages in place of the sidebar's thumbnails, and the bar over the page (27-Golden-Gate-Preview-Search.png).
#include "pdfworker.h"

#include <QListWidget>

class Document;
class QAbstractButton;
class QLabel;

class ResultList : public QListWidget
{
    Q_OBJECT
public:
    explicit ResultList(QWidget *parent = nullptr);
    void clearHits();
    void add(const PdfWorker::Hit &hit, int page, bool byRank);
    void sort(bool byRank);
    void selectPage(int page);          // without a signal
    int pageAfter(int page, int step) const;   // by position in the list, round the end; -1 = none
Q_SIGNALS:
    void pageChosen(int page);
};

class ResultBar : public QWidget
{
    Q_OBJECT
public:
    explicit ResultBar(QWidget *parent = nullptr);
    void setFound(int pages, bool running);
    bool byRank() const;
    void applyTheme();
Q_SIGNALS:
    void sortChanged(bool byRank);
    void step(int by);
    void done();
private:
    QAbstractButton *m_rank, *m_order, *m_previous, *m_next;
    QLabel *m_sort, *m_found;
};
