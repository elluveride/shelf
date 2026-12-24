#include "printers.h"

#include <QLocale>
#include <QPageSize>
#include <QProcess>
#include <QProcessEnvironment>
#include <QRegularExpression>
#include <QStandardPaths>
#include <QTimer>

using namespace Qt::StringLiterals;

namespace shelfui {

QString Paper::note() const
{
    const bool metric = key.startsWith(u'A') || key.startsWith(u'B');
    const double k = metric ? 25.4 / 72 : 1 / 72.0;
    const int digits = metric ? 0 : 2;
    return QObject::tr("%1 by %2 %3").arg(QString::number(points.width() * k, 'f', digits), QString::number(points.height() * k, 'f', digits),
                                          metric ? QObject::tr("mm") : QObject::tr("inches"));
}

QList<Paper> Printers::commonPapers()
{
    static const QList<Paper> all = [] {
        QList<Paper> out;
        for (const auto &[id, name] : std::initializer_list<std::pair<QPageSize::PageSizeId, QString>>{
                 {QPageSize::Letter, u"US Letter"_s}, {QPageSize::Legal, u"US Legal"_s}, {QPageSize::A4, u"A4"_s}, {QPageSize::A5, u"A5"_s},
                 {QPageSize::A3, u"A3"_s}, {QPageSize::Tabloid, u"Tabloid"_s}, {QPageSize::Executive, u"Executive"_s}, {QPageSize::Statement, u"Statement"_s}})
            out.append({QPageSize::key(id), name, QPageSize::size(id, QPageSize::Point)});
        return out;
    }();
    return all;
}

QString Printers::localPaper() { return QLocale::system().measurementSystem() == QLocale::MetricSystem ? u"A4"_s : u"Letter"_s; }

// "PageSize/Media Size: *Letter A4 Legal", "Duplex/2-Sided Printing: *None DuplexNoTumble"
PrinterOptions Printers::parseOptions(const QString &text)
{
    PrinterOptions out;
    QStringList sizes;
    for (const QString &line : text.split(u'\n')) {
        const qsizetype colon = line.indexOf(u": "_s);
        if (colon < 0) continue;
        const QString key = line.left(colon).section(u'/', 0, 0);
        const QStringList values = line.mid(colon + 2).split(u' ', Qt::SkipEmptyParts);
        if (key == u"PageSize") {
            for (QString v : values) {
                const bool star = v.startsWith(u'*');
                if (star) v.remove(0, 1);
                sizes.append(v);
                if (star) out.defaultPaper = v;
            }
        } else if (key == u"Duplex" || key == u"sides") {
            for (const QString &v : values) out.duplex |= v.contains(u"DuplexNoTumble"_s) || v.contains(u"two-sided"_s);
        }
    }
    for (const Paper &p : commonPapers())
        if (sizes.isEmpty() || sizes.contains(p.key)) out.papers.append(p);
    if (out.papers.isEmpty()) out.papers = commonPapers();   // names we don't know: CUPS fits the page itself
    const auto known = [&](const QString &k) { return std::any_of(out.papers.cbegin(), out.papers.cend(), [&](const Paper &p) { return p.key == k; }); };
    if (!known(out.defaultPaper)) out.defaultPaper = known(localPaper()) ? localPaper() : out.papers.first().key;
    return out;
}

void Printers::run(const QString &tool, const QStringList &args, int timeoutMs, std::function<void(int, const QString &, const QString &)> done)
{
    const QString dir = qEnvironmentVariable("SHELF_PRINT_TOOL_DIR");
    const QString exe = dir.isEmpty() ? QStandardPaths::findExecutable(tool) : QStandardPaths::findExecutable(tool, {dir});
    if (exe.isEmpty()) {
        QTimer::singleShot(0, this, [done] { done(-1, {}, tr("Printing needs the package \u201ccups\u201d.")); });
        return;
    }
    auto *p = new QProcess(this);
    QProcessEnvironment env = QProcessEnvironment::systemEnvironment();
    env.insert(u"LC_ALL"_s, u"C"_s);   // its words are read here
    p->setProcessEnvironment(env);
    p->setStandardInputFile(QProcess::nullDevice());
    auto *limit = new QTimer(p);
    limit->setSingleShot(true);
    connect(limit, &QTimer::timeout, p, [p] { p->kill(); });
    connect(p, &QProcess::finished, this, [p, done](int code, QProcess::ExitStatus status) {
        p->deleteLater();
        const QString err = QString::fromLocal8Bit(p->readAllStandardError()).trimmed();
        done(status == QProcess::NormalExit ? code : -1, QString::fromLocal8Bit(p->readAllStandardOutput()),
             status == QProcess::NormalExit ? err : tr("The print service doesn\u2019t answer."));
    });
    connect(p, &QProcess::errorOccurred, this, [p, done](QProcess::ProcessError e) {
        if (e != QProcess::FailedToStart) return;
        p->deleteLater();
        done(-1, {}, p->errorString());
    });
    p->start(exe, args);
    limit->start(timeoutMs);
}

void Printers::list(std::function<void(const QStringList &, const QString &)> done)
{
    run(u"lpstat"_s, {u"-e"_s}, 8000, [this, done](int code, const QString &out, const QString &) {
        const QStringList names = code == 0 ? out.split(u'\n', Qt::SkipEmptyParts) : QStringList();
        if (names.isEmpty()) { done({}, {}); return; }
        run(u"lpstat"_s, {u"-d"_s}, 8000, [names, done](int, const QString &d, const QString &) {
            const QString name = d.section(u": "_s, 1).trimmed();   // "system default destination: Brother"
            done(names, names.contains(name) ? name : names.first());
        });
    });
}

void Printers::options(const QString &printer, std::function<void(const PrinterOptions &)> done)
{
    run(u"lpoptions"_s, {u"-p"_s, printer, u"-l"_s}, 8000, [done](int, const QString &out, const QString &) { done(parseOptions(out)); });
}

QStringList PrintJob::arguments() const
{
    QStringList a{u"-d"_s, printer, u"-n"_s, QString::number(copies), u"-t"_s, title, u"-o"_s, u"media="_s + paper, u"-o"_s,
                  !duplex ? u"sides=one-sided"_s : shortEdge ? u"sides=two-sided-short-edge"_s : u"sides=two-sided-long-edge"_s};
    if (copies > 1) a << u"-o"_s << u"collate=true"_s;
    if (fit) a << u"-o"_s << u"fit-to-page"_s;
    if (from > 0) a << u"-P"_s << u"%1-%2"_s.arg(from).arg(to);
    return a << u"--"_s << file;
}

void Printers::print(const PrintJob &job, std::function<void(bool, const QString &)> done)
{
    // lp hands the whole file over before it ends, so the caller may delete it then
    run(u"lp"_s, job.arguments(), 120000, [done](int code, const QString &, const QString &err) {
        done(code == 0, code == 0 ? QString() : err.isEmpty() ? tr("The print service refused the document.") : err);
    });
}

} // namespace shelfui
