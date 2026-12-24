#pragma once
// The printers CUPS knows, and sending a finished PDF to one, through its own command-line tools (lpstat, lpoptions, lp):
// no library to link, and a test puts fakes in SHELF_PRINT_TOOL_DIR, so no test ever reaches a real printer.
#include <QObject>
#include <QSizeF>
#include <QStringList>

#include <functional>

namespace shelfui {

struct Paper {
    QString key;       // the name CUPS uses ("Letter")
    QString name;      // "US Letter"
    QSizeF points;     // upright
    QString note() const;   // "8.50 by 11.00 inches"
};

struct PrinterOptions {
    QList<Paper> papers;
    QString defaultPaper;     // key
    bool duplex = false;
};

struct PrintJob {
    QString printer, file, title, paper;
    int copies = 1;
    int from = 0, to = 0;     // pages of `file`; 0 = all
    bool duplex = false, shortEdge = false, fit = false;
    QStringList arguments() const;   // for lp
};

class Printers : public QObject
{
    Q_OBJECT
public:
    using QObject::QObject;
    void list(std::function<void(const QStringList &names, const QString &defaultName)> done);
    void options(const QString &printer, std::function<void(const PrinterOptions &)> done);
    void print(const PrintJob &job, std::function<void(bool ok, const QString &error)> done);

    static QList<Paper> commonPapers();
    static QString localPaper();                               // Letter or A4
    static PrinterOptions parseOptions(const QString &lpoptions);
    static QString displayName(const QString &queue) { return QString(queue).replace(u'_', u' '); }

private:
    void run(const QString &tool, const QStringList &args, int timeoutMs, std::function<void(int code, const QString &out, const QString &err)> done);
};

} // namespace shelfui
