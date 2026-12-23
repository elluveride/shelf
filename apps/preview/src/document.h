#pragma once
#include "annotation.h"
#include "safesave.h"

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
    int currentPage() const { return m_now.page; }
    void setCurrentPage(int value);
    QImage renderedPage(int index) const;          // page pixels without annotations
    QImage flattenedPage(int index) const;         // page pixels with annotations painted in
    QString pageText(int index) const;             // PDF text layer (empty for images)
    QString title() const { return m_name; }
    QString path() const { return m_file; }
    bool isPdf() const { return m_pdf != nullptr; }

    // ---- changes. Each is one undo step.
    void rotate(int degrees) { rotatePages({currentPage()}, degrees); }
    void rotatePages(const QList<int> &pages, int degrees);
    bool movePages(QList<int> pages, int before);  // to stand before page `before` (pageCount() = at the end)
    bool removePages(const QList<int> &pages);     // never all of them
    QString pagesLocked() const;                   // why this PDF's pages can't be changed; empty = they can
    bool cropCurrentPage(const QRect &rect);
    bool resizeCurrentPage(const QSize &size);     // resample pixels; annotations scale along
    double resolution() const;                     // pixels per inch of the current page
    void setResolution(double ppi);                // metadata only: the pixels stay as they are

    const QVector<Annotation> &annotations(int index) const;
    int addAnnotation(const Annotation &annotation);              // to the current page; returns its index
    bool replaceAnnotation(int index, const Annotation &annotation);   // no undo step of its own (called while dragging)
    bool removeAnnotation(int index);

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
    QString reason() const { return m_reason; }    // of the last save that failed

private:
    struct Page {
        QImage image;
        QVector<Annotation> notes;
        QString text;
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
    QImage renderSource(int source, int rotation) const;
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
};
