#pragma once
#include "annotation.h"
#include "pdfworker.h"
#include "safesave.h"

#include <QCache>
#include <QImage>
#include <QMap>
#include <QRect>
#include <QString>
#include <QStringList>
#include <QVector>

#include <memory>

// An open image or PDF: page images plus each page's editable Markup annotations.
// A PDF keeps the file as it was read. Saving always starts from those bytes and lets qpdf move, rotate and drop pages, so
// text, links, outline and encryption stay what they were; nothing is made from the pictures shown here. The result is
// opened and compared before it takes the file's place (safesave.h).
class Document {
public:
    Document();
    ~Document();
    Document(const Document &) = delete;
    Document &operator=(const Document &) = delete;

    // needsPassword() afterwards: the file wants one (or this one was wrong). The password stays in memory while the document
    // is open (saving needs it again), is overwritten when it goes, and is never written, logged or put on a command line.
    bool open(const QString &path, QString *error = nullptr, const QString &password = {});
    bool needsPassword() const { return m_needsPassword; }
    // Saves the current page with its annotations flattened in.
    bool saveImage(const QString &path, const QByteArray &format = {}) const;

    int pageCount() const { return m_now.pages.size(); }
    int pictures() const { return m_frames; }      // in the file: more than one may be an animation
    int currentPage() const { return m_now.page; }
    void setCurrentPage(int value);
    QSize pageSize(int index) const;               // of that picture; nothing is drawn for it
    QImage renderedPage(int index) const;          // page pixels without annotations. PDF: drawn when asked for, the last few kept
    // the page with its annotations, no larger than `box`: thumbnails
    QImage smallPage(int index, const QSize &box) const;
    // changes whenever the page looks different (and comes back with undo), so pictures of it can be kept by this name
    QPair<quint64, quint64> look(int index) const;
    QImage flattenedPage(int index) const;         // page pixels with annotations painted in
    QString pageText(int index) const;             // PDF text layer (empty for images)

    // ---- for drawing and searching on another thread (pdfworker.h)
    PdfWorker *makeWorker(QObject *parent) const;  // null for pictures
    bool pictureReady(int index) const;            // renderedPage() won't have to draw
    bool drawnByFile(int index, PdfWorker::Drawing *how) const;   // is it just the file's page? Then: how to draw it
    void keepPicture(quint64 name, const QImage &image);          // drawn elsewhere; one no page has any more is dropped
    int sourceOf(int index) const { return index >= 0 && index < pageCount() ? m_now.pages.at(index).source : -1; }
    int pageOfSource(int source) const;            // -1 = removed
    QRectF fromPoints(int index, const QRectF &points) const;     // on the page as the file shows it -> image pixels here

    // ---- printing
    bool mayPrint() const;                         // the PDF's own permission
    bool printsAsItIs() const;                     // printable() works; else the pages are printed as pictures
    bool printable(const QString &path, QString *error);          // the PDF as it looks now, without its password
    QString title() const { return m_name; }
    QString path() const { return m_file; }
    bool isPdf() const { return m_pdf != nullptr; }

    // ---- changes. Each is one undo step.
    void rotate(int degrees) { rotatePages({currentPage()}, degrees); }
    void rotatePages(const QList<int> &pages, int degrees);
    bool movePages(QList<int> pages, int before);  // to stand before page `before` (pageCount() = at the end)
    bool removePages(const QList<int> &pages);     // never all of them
    // The pages of another PDF, or a picture as a page, before page `before`. All or nothing; the other file is only read.
    // `more`: goes into the undo step of the insertion just before (several files dropped at once).
    struct Inserted { int count = 0; bool needsPassword = false; QString reason; };
    Inserted insertFile(const QString &path, int before, const QString &password = {}, bool more = false);
    // These pages as they look now, as a PDF of their own without a password: for another window. Changes nothing here.
    // Empty = *error says why.
    QByteArray copyOfPages(QList<int> pages, QString *error);
    QString pagesLocked() const;                   // why this PDF's pages can't be changed; empty = they can
    bool cropCurrentPage(const QRect &rect);
    bool resizeCurrentPage(const QSize &size);     // resample pixels; annotations scale along
    double resolution() const;                     // pixels per inch of the current page
    void setResolution(double ppi);                // metadata only: the pixels stay as they are

    const QVector<Annotation> &annotations(int index) const;
    int addAnnotation(const Annotation &annotation);              // to the current page; returns its index
    bool replaceAnnotation(int index, const Annotation &annotation);   // no undo step of its own (called while dragging)
    bool removeAnnotation(int index);
    void rememberForUndo() { step(); }                           // before a drag that calls replaceAnnotation

    bool canUndo() const { return !m_undo.isEmpty(); }
    bool canRedo() const { return !m_redo.isEmpty(); }
    void undo();
    void redo();

    // ---- PDF forms
    struct Field {
        enum Kind { Text, Check, Radio, Choice };
        Kind kind = Text;
        QRectF rect;               // image pixels, as shown (rotation included)
        QString value;             // Text, Choice: the text. Check, Radio: "1" or ""
        QStringList choices;
        bool multiline = false, password = false, readOnly = false;
        int maxLength = -1;
        qreal fontSize = 0;        // image pixels, 0 = fits the field
    };
    QVector<Field> fields(int page) const;
    bool setField(int page, int index, const QString &value);

    // ---- saving
    enum class Saved { Ok, Conflict, Failed };
    bool edited() const { return m_now.id != m_savedId; }
    QString cantSave() const;                      // why Save can't write this back into its own file; empty = it can
    Saved save(bool overConflict = false);
    Saved saveTo(const QString &path);             // a copy; the document then is that file
    void movedTo(const QString &path);             // someone else moved its file there
    Saved moveTo(const QString &path);             // another name or folder for its file, never onto another one; Conflict: it has gone
    QString reason() const { return m_reason; }    // of the last save or move that failed

private:
    struct Page {
        QImage image;              // null while a PDF page is just what the file has: renderedPage() draws it
        QSize size;                // image pixels
        QVector<Annotation> notes;
        quint64 drawn = 0, noted = 0;   // names of the picture and of its annotations
        int source = 0;            // PDF: page number in the file
        int rotation = 0;          // PDF: turned by this much here
        bool pixels = false;       // cropped or resampled: only the picture knows
    };
    using FieldKey = QPair<int, int>;              // source page, field
    struct State {
        QVector<Page> pages;
        QMap<FieldKey, QString> values;            // fields changed here
        int page = 0;
        quint64 id = 0;
    };
    struct Pdf;

    void step();                                   // before a change: remember for undo
    void touch() { m_now.id = ++m_ids; }
    void restore(State to);
    void transformAnnotations(Page &p, const QTransform &matrix, qreal metricScale = 1);
    QImage renderSource(int source, int rotation, double dpi) const;
    QImage lowRes(int index, double dpi) const;    // with annotations
    QImage &materialize(Page &p);                  // from here on the picture itself is what counts
    void noted(Page &p) { p.noted = ++m_ids; }
    void refreshSource(int source);
    bool encodeImage(QByteArray *out);
    bool buildPdf(QByteArray *out);
    bool matches(const QByteArray &pdf);
    Saved writeOut(const QString &path, const SafeSave::Stamp &expected);

    State m_now;
    QVector<State> m_undo, m_redo;
    quint64 m_ids = 0, m_savedId = 0;
    std::unique_ptr<Pdf> m_pdf;
    QString m_name, m_file, m_reason;
    QByteArray m_format;                           // image files: what to write back
    int m_frames = 1;
    SafeSave::Stamp m_stamp;
    bool m_needsPassword = false;
    // PDF pages as pictures, by Page::drawn; the last one asked for stays even if it is too big for the cache
    mutable QCache<quint64, QImage> m_pictures{96 * 1024};   // KB: about 12 letter pages
    mutable quint64 m_lastDrawn = 0;
    mutable QImage m_last;
};
