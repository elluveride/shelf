#include "document.h"

#include <QBuffer>
#include <QCoreApplication>
#include <QDir>
#include <QFile>
#include <QFileInfo>
#include <QImageReader>
#include <QImageWriter>
#include <QPainter>
#include <QPdfWriter>
#include <QProcess>
#include <QSet>
#include <QStandardPaths>
#include <QTemporaryDir>
#include <QTransform>

#include <algorithm>
#include <cmath>
#include <cerrno>
#include <numeric>
#include <optional>
#ifdef SHELF_HAVE_POPPLER
#include <poppler/qt6/poppler-converter.h>
#include <poppler/qt6/poppler-form.h>
#include <poppler/qt6/poppler-qt6.h>
#endif

using namespace Qt::StringLiterals;

static constexpr double kDpi = 144;                // pixels per inch of the page pictures
static constexpr qint64 kMaxPdf = qint64(1) << 30;
static constexpr int kUndoSteps = 100;

static QString tr(const char *s) { return QCoreApplication::translate("Document", s); }

static void wipe(QByteArray &secret)
{
    if (!secret.isEmpty()) {
        volatile char *p = secret.data();
        for (qsizetype i = 0; i < secret.size(); ++i) p[i] = 0;
    }
    secret.clear();
}

struct Document::Pdf {
    QByteArray bytes, password;
#ifdef SHELF_HAVE_POPPLER
    std::unique_ptr<Poppler::Document> doc;
    std::vector<std::unique_ptr<Poppler::Page>> pages;
    struct Extras {                                // read when first needed
        std::optional<std::vector<std::unique_ptr<Poppler::FormField>>> fields;
        std::optional<QString> text;
    };
    std::vector<Extras> extras;
    QMap<FieldKey, QString> originals;             // values as the file has them, once changed here
    bool isSigned = false;

    std::vector<std::unique_ptr<Poppler::FormField>> &fields(int source)
    {
        auto &f = extras.at(source).fields;
        if (!f) f = pages.at(source)->formFields();
        return *f;
    }
    const QString &text(int source)
    {
        auto &t = extras.at(source).text;
        if (!t) t = pages.at(source)->text(QRectF());
        return *t;
    }
    static std::unique_ptr<Poppler::Document> load(const QByteArray &data, const QByteArray &password)
    {
        auto d = Poppler::Document::loadFromData(data, password, password);
        if (d) {
            d->setRenderHint(Poppler::Document::Antialiasing);
            d->setRenderHint(Poppler::Document::TextAntialiasing);
        }
        return d;
    }
#endif
    ~Pdf() { wipe(password); }
};

Document::Document() = default;
Document::~Document() = default;

// what macOS says for any file it can't make sense of
static bool failed(QString *error) {
    if (error) *error = u"It may be damaged or use a file format that Preview doesn’t recognize."_s;
    return false;
}

bool Document::open(const QString &path, QString *error, const QString &password) {
    if (error) error->clear();
    m_needsPassword = false;
    State loaded;
    std::unique_ptr<Pdf> pdf;
    QByteArray format;
    int frames = 1;
    const SafeSave::Stamp stamp = SafeSave::stamp(path);
    if (QFileInfo(path).suffix().compare(u"pdf"_s, Qt::CaseInsensitive) == 0) {
#ifdef SHELF_HAVE_POPPLER
        QFile f(path);
        if (!QFileInfo(path).isFile() || f.size() > kMaxPdf || !f.open(QIODevice::ReadOnly)) return failed(error);
        pdf = std::make_unique<Pdf>();
        pdf->bytes = f.readAll();
        if (f.error() != QFileDevice::NoError || pdf->bytes.size() != f.size()) return failed(error);   // half of it would be repaired, and saved
        // newer files want UTF-8, older ones Latin-1
        for (QByteArray key : {password.toUtf8(), password.toLatin1()}) {
            pdf->doc = Pdf::load(pdf->bytes, key);
            wipe(pdf->password);
            pdf->password = QByteArray(key.constData(), key.size());
            wipe(key);
            if (!pdf->doc || !pdf->doc->isLocked()) break;
        }
        if (!pdf->doc) return failed(error);
        if (pdf->doc->isLocked()) {
            m_needsPassword = true;
            if (error) *error = password.isEmpty() ? tr("It’s protected with a password.") : tr("The password is incorrect.");
            return false;
        }
        pdf->isSigned = !pdf->doc->signatures().empty();
        for (int i = 0; i < pdf->doc->numPages(); ++i) {
            auto p = pdf->doc->page(i);
            if (!p) return failed(error);          // a page we can't read must not vanish from the file later
            Page page;
            page.source = i;
            const QSizeF points = p->pageSizeF();
            page.size = QSize(int(points.width() * kDpi / 72 + 0.5), int(points.height() * kDpi / 72 + 0.5)).expandedTo({1, 1});   // as Splash rounds
            page.drawn = ++m_ids;
            loaded.pages.push_back(page);
            pdf->pages.push_back(std::move(p));
        }
#else
        if (error) *error = u"PDF support requires poppler-qt6"_s;
        return false;
#endif
        if (pdf) pdf->extras.resize(pdf->pages.size());
    } else {
        QImageReader reader(path); reader.setAutoTransform(true);
        reader.setDecideFormatFromContent(true);
        format = reader.format();
        frames = std::max(1, reader.imageCount());
        Page page;
        page.image = reader.read();
        if (page.image.isNull()) return failed(error);
        page.size = page.image.size();
        page.drawn = ++m_ids;
        loaded.pages.push_back(page);
    }
    if (loaded.pages.isEmpty()) return failed(error);
    m_pictures.clear();
    m_last = {};
    m_lastDrawn = 0;
    m_pdf = std::move(pdf);
    m_now = std::move(loaded);
    m_undo.clear();
    m_redo.clear();
    touch();
    m_savedId = m_now.id;
    m_name = QFileInfo(path).fileName();
    m_file = QFileInfo(path).absoluteFilePath();
    m_format = format;
    m_frames = frames;
    m_stamp = stamp;
    return true;
}

bool Document::saveImage(const QString &path, const QByteArray &format) const {
    if (m_now.pages.isEmpty()) return false;
    QByteArray bytes;
    QBuffer buffer(&bytes);
    if (!buffer.open(QIODevice::WriteOnly) || !flattenedPage(m_now.page).save(&buffer, format.isEmpty() ? "PNG" : format.constData())) return false;
    // the picture that is replaced (the panel has asked) stays whole if the disk is full
    return bool(SafeSave::write(path, bytes, SafeSave::stamp(path), QStandardPaths::writableLocation(QStandardPaths::GenericStateLocation) + u"/shelf/preview/versions"_s));
}

void Document::setCurrentPage(int value) { if (pageCount()) m_now.page = qBound(0, value, pageCount() - 1); }
QSize Document::pageSize(int index) const { return index >= 0 && index < pageCount() ? m_now.pages.at(index).size : QSize(); }
QPair<quint64, quint64> Document::look(int index) const
{
    return index >= 0 && index < pageCount() ? qMakePair(m_now.pages.at(index).drawn, m_now.pages.at(index).noted) : QPair<quint64, quint64>();
}

QImage Document::renderedPage(int index) const
{
    if (index < 0 || index >= pageCount()) return {};
    const Page &p = m_now.pages.at(index);
    if (!p.image.isNull()) return p.image;
    if (m_lastDrawn != p.drawn || m_last.isNull()) {
        if (const QImage *kept = m_pictures.object(p.drawn)) m_last = *kept;
        else {
            m_last = renderSource(p.source, p.rotation, kDpi);
            if (!m_last.isNull() && m_last.size() != p.size) {   // an odd page box: positions count in p.size
                const int dpm = m_last.dotsPerMeterX();
                m_last = m_last.scaled(p.size, Qt::IgnoreAspectRatio, Qt::SmoothTransformation);
                m_last.setDotsPerMeterX(dpm);
                m_last.setDotsPerMeterY(dpm);
            }
            m_pictures.insert(p.drawn, new QImage(m_last), std::max<qsizetype>(1, m_last.sizeInBytes() / 1024));
        }
        m_lastDrawn = p.drawn;
    }
    return m_last;
}

QImage Document::flattenedPage(int index) const
{
    return index >= 0 && index < pageCount() ? flattenAnnotations(renderedPage(index), m_now.pages.at(index).notes) : QImage{};
}

QImage Document::lowRes(int index, double dpi) const
{
    const Page &p = m_now.pages.at(index);
    QImage image = renderSource(p.source, p.rotation, dpi);
    if (image.isNull() || p.notes.isEmpty()) return image;
    image = image.convertToFormat(QImage::Format_ARGB32_Premultiplied);
    QPainter painter(&image);
    painter.scale(double(image.width()) / p.size.width(), double(image.height()) / p.size.height());
    for (const Annotation &a : p.notes) a.paint(painter);
    return image;
}

QImage Document::smallPage(int index, const QSize &box) const
{
    if (index < 0 || index >= pageCount()) return {};
    const Page &p = m_now.pages.at(index);
    // twice as fine as needed, then scaled down: hairlines and small text keep their weight
    const double dpi = 2 * kDpi * std::min(double(box.width()) / p.size.width(), double(box.height()) / p.size.height());
    const QImage from = p.image.isNull() && !m_pictures.contains(p.drawn) && dpi < kDpi ? lowRes(index, dpi) : flattenedPage(index);
    return from.isNull() ? QImage() : from.scaled(box, Qt::KeepAspectRatio, Qt::SmoothTransformation);
}

QString Document::pageText(int index) const
{
#ifdef SHELF_HAVE_POPPLER
    if (isPdf() && index >= 0 && index < pageCount()) return m_pdf->text(m_now.pages.at(index).source);
#endif
    Q_UNUSED(index)
    return {};
}

PdfWorker *Document::makeWorker(QObject *parent) const
{
#ifdef SHELF_HAVE_POPPLER
    if (m_pdf) return new PdfWorker(m_pdf->bytes, m_pdf->password, parent);
#endif
    Q_UNUSED(parent)
    return nullptr;
}

bool Document::pictureReady(int index) const
{
    if (index < 0 || index >= pageCount()) return false;
    const Page &p = m_now.pages.at(index);
    return !p.image.isNull() || (m_lastDrawn == p.drawn && !m_last.isNull()) || m_pictures.contains(p.drawn);
}

bool Document::drawnByFile(int index, PdfWorker::Drawing *how) const
{
    if (!isPdf() || index < 0 || index >= pageCount()) return false;
    const Page &p = m_now.pages.at(index);
    if (!p.image.isNull() || p.pixels) return false;
#ifdef SHELF_HAVE_POPPLER
    for (auto it = m_pdf->originals.cbegin(); it != m_pdf->originals.cend(); ++it)
        if (it.key().first == p.source) return false;     // filled in here: the file doesn't know
#endif
    *how = {p.drawn, p.source, p.rotation, p.size, kDpi};
    return true;
}

void Document::keepPicture(quint64 name, const QImage &image)
{
    if (image.isNull() || m_pictures.contains(name)) return;
    const auto &pages = m_now.pages;
    if (std::none_of(pages.cbegin(), pages.cend(), [name](const Page &p) { return p.drawn == name; })) return;
    m_pictures.insert(name, new QImage(image), std::max<qsizetype>(1, image.sizeInBytes() / 1024));
}

int Document::pageOfSource(int source) const
{
    if (source >= 0 && source < pageCount() && m_now.pages.at(source).source == source) return source;
    for (int i = 0; i < pageCount(); ++i) if (m_now.pages.at(i).source == source) return i;
    return -1;
}

QRectF Document::fromPoints(int index, const QRectF &points) const
{
    if (index < 0 || index >= pageCount()) return {};
    const Page &page = m_now.pages.at(index);
    if (page.pixels) return {};                    // cropped or resized: the file's places mean nothing here
    QSizeF upright = page.size;
    if (page.rotation % 180) upright.transpose();
    QTransform turn;
    turn.rotate(page.rotation);
    turn = QImage::trueMatrix(turn, qRound(upright.width()), qRound(upright.height()));
    constexpr double k = kDpi / 72;
    return turn.mapRect(QRectF(points.topLeft() * k, points.size() * k));
}

// ---------------------------------------------------------------- printing
bool Document::mayPrint() const
{
#ifdef SHELF_HAVE_POPPLER
    if (m_pdf) return m_pdf->doc->okToPrint();
#endif
    return pageCount() > 0;
}

bool Document::printsAsItIs() const
{
    return isPdf() && std::none_of(m_now.pages.cbegin(), m_now.pages.cend(), [](const Page &p) { return p.pixels; }) && (cantSave().isEmpty());
}

bool Document::printable(const QString &path, QString *error)
{
    const auto fail = [error](const QString &why) { *error = why; return false; };
#ifdef SHELF_HAVE_POPPLER
    QByteArray bytes;
    const QString before = m_reason;
    const bool built = m_pdf && buildPdf(&bytes);
    const QString why = std::exchange(m_reason, before);
    if (!built) return fail(why);
    const bool locked = m_pdf->doc->isEncrypted();   // a print service has no password to open it with
    const QString first = locked ? path + u".locked"_s : path;
    {
        QFile f(first);
        if (!f.open(QIODevice::WriteOnly | QIODevice::Truncate) || !f.setPermissions(QFile::ReadOwner | QFile::WriteOwner)
            || f.write(bytes) != bytes.size() || !f.flush()) return fail(f.errorString());
    }
    if (!locked) return true;
    QProcess q;
    q.setStandardOutputFile(QProcess::nullDevice());
    q.start(u"qpdf"_s, {u"--password-file=-"_s, u"--decrypt"_s, first, path});
    if (!q.waitForStarted()) { QFile::remove(first); return fail(tr("Printing a protected PDF needs the package “qpdf”.")); }
    q.write(m_pdf->password);
    q.write("\n");
    q.closeWriteChannel();
    const bool ok = q.waitForFinished(60000) && q.exitStatus() == QProcess::NormalExit && (q.exitCode() == 0 || q.exitCode() == 3);
    QFile::remove(first);
    return ok || fail(tr("The PDF’s protection couldn’t be taken off for the printer."));
#else
    Q_UNUSED(path)
    return fail({});
#endif
}

QImage &Document::materialize(Page &p)
{
    if (p.image.isNull()) p.image = renderedPage(int(&p - m_now.pages.constData()));
    p.pixels = true;
    return p.image;
}

// ---------------------------------------------------------------- undo
void Document::step()
{
    m_undo.append(m_now);   // the pictures are shared, not copied
    if (m_undo.size() > kUndoSteps) m_undo.removeFirst();
    m_redo.clear();
}

void Document::undo()
{
    if (m_undo.isEmpty()) return;
    m_redo.append(m_now);
    restore(m_undo.takeLast());
}

void Document::redo()
{
    if (m_redo.isEmpty()) return;
    m_undo.append(m_now);
    restore(m_redo.takeLast());
}

// ---------------------------------------------------------------- pages
void Document::transformAnnotations(Page &p, const QTransform &matrix, qreal metricScale) {
    for (Annotation &a : p.notes) {
        a.transform(matrix);
        if (metricScale != 1) a.scaleMetrics(metricScale);
    }
    p.drawn = ++m_ids;
}

void Document::rotatePages(const QList<int> &pages, int degrees) {
    if (!pageCount() || pages.isEmpty() || (isPdf() && !pagesLocked().isEmpty())) return;
    step();
    QTransform t; t.rotate(degrees);
    for (int i : pages) {
        if (i < 0 || i >= pageCount()) continue;
        Page &p = m_now.pages[i];
        // QImage::transformed moves the result to the origin; trueMatrix is that same mapping for the annotations.
        transformAnnotations(p, QImage::trueMatrix(t, p.size.width(), p.size.height()));
        if (!p.image.isNull()) p.image = p.image.transformed(t, Qt::SmoothTransformation);
        if (degrees % 180) p.size.transpose();
        p.rotation = ((p.rotation + degrees) % 360 + 360) % 360;
    }
    touch();
}

bool Document::movePages(QList<int> rows, int before)
{
    std::sort(rows.begin(), rows.end());
    rows.erase(std::unique(rows.begin(), rows.end()), rows.end());
    if (!pagesLocked().isEmpty() || rows.isEmpty() || rows.first() < 0 || rows.last() >= pageCount() || before < 0 || before > pageCount()) return false;
    QList<int> order;
    for (int i = 0; i <= pageCount(); ++i) {
        if (i == before) order.append(rows);
        if (i < pageCount() && !rows.contains(i)) order.append(i);
    }
    if (std::is_sorted(order.cbegin(), order.cend())) return false;   // dropped where it was
    step();
    QVector<Page> to;
    for (int i : std::as_const(order)) to.append(m_now.pages.at(i));
    m_now.page = order.indexOf(m_now.page);
    m_now.pages = std::move(to);
    touch();
    return true;
}

bool Document::removePages(const QList<int> &rows)
{
    QSet<int> gone;
    for (int i : rows) if (i >= 0 && i < pageCount()) gone.insert(i);
    if (!pagesLocked().isEmpty() || gone.isEmpty() || gone.size() >= pageCount()) return false;
    step();
    QVector<Page> to;
    int page = 0;
    for (int i = 0; i < pageCount(); ++i)
        if (!gone.contains(i)) {
            if (i <= m_now.page) page = to.size();
            to.append(m_now.pages.at(i));
        }
    m_now.pages = std::move(to);
    m_now.page = page;
    touch();
    return true;
}

QString Document::pagesLocked() const
{
    if (!isPdf()) return tr("Only PDF documents have pages to arrange.");
#ifdef SHELF_HAVE_POPPLER
    if (m_pdf->isSigned) return tr("It’s digitally signed, and changing it would break the signature.");
    if (!m_pdf->doc->okToAssemble() && !m_pdf->doc->okToChange()) return tr("Its author doesn’t allow changes to its pages.");
#endif
    if (QStandardPaths::findExecutable(u"qpdf"_s).isEmpty()) return tr("Changing the pages of a PDF needs the package “qpdf”.");
    return {};
}

bool Document::cropCurrentPage(const QRect &rect) {
    if (!pageCount() || !rect.isValid()) return false;
    const Page &now = m_now.pages.at(m_now.page);
    if (!QRect(QPoint(0, 0), now.size).contains(rect)) return false;
    const QImage cropped = renderedPage(m_now.page).copy(rect);
    if (cropped.isNull()) return false;
    step();
    Page &p = m_now.pages[m_now.page];
    p.image = cropped;
    p.size = cropped.size();
    p.pixels = true;
    transformAnnotations(p, QTransform::fromTranslate(-rect.x(), -rect.y()));
    touch();
    return true;
}

bool Document::resizeCurrentPage(const QSize &size) {
    if (!pageCount() || size.width() < 1 || size.height() < 1) return false;
    const QImage src = renderedPage(m_now.page);
    QImage scaled = src.scaled(size, Qt::IgnoreAspectRatio, Qt::SmoothTransformation);
    if (scaled.isNull()) return false;
    scaled.setDotsPerMeterX(src.dotsPerMeterX());
    scaled.setDotsPerMeterY(src.dotsPerMeterY());
    const qreal sx = qreal(size.width()) / src.width(), sy = qreal(size.height()) / src.height();
    step();
    Page &p = m_now.pages[m_now.page];
    p.image = scaled;
    p.size = size;
    p.pixels = true;
    transformAnnotations(p, QTransform::fromScale(sx, sy), std::sqrt(sx * sy));
    touch();
    return true;
}

double Document::resolution() const {
    return pageCount() ? renderedPage(m_now.page).dotsPerMeterX() * 0.0254 : 72.0;
}

void Document::setResolution(double ppi) {
    if (!pageCount() || ppi <= 0) return;
    const int dpm = qRound(ppi / 0.0254);
    if (renderedPage(m_now.page).dotsPerMeterX() == dpm) return;
    step();
    QImage &image = materialize(m_now.pages[m_now.page]);
    image.setDotsPerMeterX(dpm);
    image.setDotsPerMeterY(dpm);
    touch();
}

const QVector<Annotation> &Document::annotations(int index) const {
    static const QVector<Annotation> none;
    return index >= 0 && index < pageCount() ? m_now.pages.at(index).notes : none;
}

int Document::addAnnotation(const Annotation &annotation) {
    if (!pageCount()) return -1;
    step();
    m_now.pages[m_now.page].notes.append(annotation);
    noted(m_now.pages[m_now.page]);
    touch();
    return m_now.pages.at(m_now.page).notes.size() - 1;
}

bool Document::replaceAnnotation(int index, const Annotation &annotation) {
    if (!pageCount() || index < 0 || index >= m_now.pages.at(m_now.page).notes.size()) return false;
    m_now.pages[m_now.page].notes[index] = annotation;
    noted(m_now.pages[m_now.page]);
    touch();
    return true;
}

bool Document::removeAnnotation(int index) {
    if (!pageCount() || index < 0 || index >= m_now.pages.at(m_now.page).notes.size()) return false;
    step();
    m_now.pages[m_now.page].notes.removeAt(index);
    noted(m_now.pages[m_now.page]);
    touch();
    return true;
}

// ---------------------------------------------------------------- forms
#ifdef SHELF_HAVE_POPPLER
static QString valueOf(const Poppler::FormField *f)
{
    switch (f->type()) {
    case Poppler::FormField::FormText: return static_cast<const Poppler::FormFieldText *>(f)->text();
    case Poppler::FormField::FormButton: return static_cast<const Poppler::FormFieldButton *>(f)->state() ? u"1"_s : QString();
    case Poppler::FormField::FormChoice: {
        const auto *c = static_cast<const Poppler::FormFieldChoice *>(f);
        const auto now = c->currentChoices();
        return !now.isEmpty() ? c->choices().value(now.first()) : c->isEditable() ? c->editChoice() : QString();
    }
    default: return {};
    }
}

static void setValue(Poppler::FormField *f, const QString &v)
{
    switch (f->type()) {
    case Poppler::FormField::FormText: static_cast<Poppler::FormFieldText *>(f)->setText(v); break;
    case Poppler::FormField::FormButton: static_cast<Poppler::FormFieldButton *>(f)->setState(!v.isEmpty()); break;
    case Poppler::FormField::FormChoice: {
        auto *c = static_cast<Poppler::FormFieldChoice *>(f);
        const int i = c->choices().indexOf(v);
        if (i >= 0) c->setCurrentChoices({i});
        else if (c->isEditable()) c->setEditChoice(v);
        else c->setCurrentChoices({});
        break;
    }
    default: break;
    }
}

static bool isRadio(const Poppler::FormField *f)
{
    return f->type() == Poppler::FormField::FormButton && static_cast<const Poppler::FormFieldButton *>(f)->buttonType() == Poppler::FormFieldButton::Radio;
}
#endif

QVector<Document::Field> Document::fields(int index) const
{
    QVector<Field> out;
#ifdef SHELF_HAVE_POPPLER
    if (!isPdf() || index < 0 || index >= pageCount()) return out;
    const Page &page = m_now.pages.at(index);
    if (page.pixels) return out;
    const bool locked = m_pdf->isSigned || (!m_pdf->doc->okToFillForm() && !m_pdf->doc->okToChange());
    QSizeF upright = page.size;                    // before it was turned here
    if (page.rotation % 180) upright.transpose();
    QTransform turn; turn.rotate(page.rotation);
    turn = QImage::trueMatrix(turn, qRound(upright.width()), qRound(upright.height()));
    for (const auto &f : m_pdf->fields(page.source)) {
        Field o;
        const QRectF r = f->rect().normalized();   // 0..1 of the page as the file shows it
        o.rect = turn.mapRect(QRectF(r.x() * upright.width(), r.y() * upright.height(), r.width() * upright.width(), r.height() * upright.height()));
        o.readOnly = locked || f->isReadOnly();
        switch (f->type()) {
        case Poppler::FormField::FormText: {
            const auto *t = static_cast<const Poppler::FormFieldText *>(f.get());
            if (t->textType() == Poppler::FormFieldText::FileSelect) o.readOnly = true;
            o.multiline = t->textType() == Poppler::FormFieldText::Multiline;
            o.password = t->isPassword();
            o.maxLength = t->maximumLength();
            o.fontSize = t->getFontSize() * kDpi / 72;
            break;
        }
        case Poppler::FormField::FormButton: {
            const auto type = static_cast<const Poppler::FormFieldButton *>(f.get())->buttonType();
            o.kind = type == Poppler::FormFieldButton::Radio ? Field::Radio : Field::Check;
            if (type == Poppler::FormFieldButton::Push) o.readOnly = true;   // scripts and web forms: not here
            break;
        }
        case Poppler::FormField::FormChoice: {
            const auto *c = static_cast<const Poppler::FormFieldChoice *>(f.get());
            o.kind = Field::Choice;
            o.choices = c->choices();
            if (c->multiSelect()) o.readOnly = true;
            break;
        }
        default: o.readOnly = true;
        }
        o.value = valueOf(f.get());
        if (!f->isVisible()) o.readOnly = true;
        out.append(o);
    }
#else
    Q_UNUSED(index)
#endif
    return out;
}

bool Document::setField(int index, int field, const QString &value)
{
#ifdef SHELF_HAVE_POPPLER
    const QVector<Field> all = fields(index);
    if (field < 0 || field >= all.size() || all.at(field).readOnly || all.at(field).value == value) return false;
    if (all.at(field).kind == Field::Radio && value.isEmpty()) return false;   // a radio button is left by choosing another
    const int source = m_now.pages.at(index).source;
    step();
    auto note = [&](int s, int i) {
        const FieldKey key(s, i);
        if (!m_pdf->originals.contains(key)) m_pdf->originals.insert(key, valueOf(m_pdf->fields(s)[i].get()));
    };
    // a radio button switches its group's others off, on other pages too: all of them are written down
    const bool radio = all.at(field).kind == Field::Radio;
    const auto eachRadio = [&](auto &&f) {
        for (int s = 0; s < int(m_pdf->pages.size()); ++s)
            for (int i = 0; i < int(m_pdf->fields(s).size()); ++i)
                if (isRadio(m_pdf->fields(s)[i].get())) f(s, i);
    };
    if (radio) eachRadio(note);
    note(source, field);
    setValue(m_pdf->fields(source)[field].get(), value);
    m_now.values.insert({source, field}, valueOf(m_pdf->fields(source)[field].get()));
    QSet<int> touched{source};
    if (radio) eachRadio([&](int s, int i) { m_now.values.insert({s, i}, valueOf(m_pdf->fields(s)[i].get())); touched.insert(s); });
    for (int s : std::as_const(touched)) refreshSource(s);
    touch();
    return true;
#else
    Q_UNUSED(index) Q_UNUSED(field) Q_UNUSED(value)
    return false;
#endif
}

void Document::restore(State to)
{
#ifdef SHELF_HAVE_POPPLER
    if (m_pdf) {   // Poppler holds the fields' values: take them along. Off before on, for radio groups
        for (const bool on : {false, true})
            for (auto it = m_pdf->originals.cbegin(); it != m_pdf->originals.cend(); ++it) {
                Poppler::FormField *f = m_pdf->fields(it.key().first)[it.key().second].get();
                const QString v = to.values.value(it.key(), it.value());
                if (v.isEmpty() != on && valueOf(f) != v) setValue(f, v);
            }
    }
#endif
    m_now = std::move(to);   // pictures still kept under its pages' names were made with these values
}

QImage Document::renderSource(int source, int rotation, double dpi) const
{
#ifdef SHELF_HAVE_POPPLER
    const QImage image = m_pdf->pages.at(source)->renderToImage(dpi, dpi);
    return rotation ? image.transformed(QTransform().rotate(rotation), Qt::SmoothTransformation) : image;
#else
    Q_UNUSED(source) Q_UNUSED(rotation) Q_UNUSED(dpi)
    return {};
#endif
}

void Document::refreshSource(int source)
{
    for (Page &p : m_now.pages)
        if (p.source == source && !p.pixels) p.drawn = ++m_ids;
}

// ---------------------------------------------------------------- saving
QString Document::cantSave() const
{
    if (!pageCount()) return tr("There is no document.");
    if (isPdf()) {
        bool arranged = false;
        for (int i = 0; i < pageCount(); ++i) {
            const Page &p = m_now.pages.at(i);
            if (p.pixels) return tr("Cropped or resized PDF pages can only be exported as pictures.");
            if (p.source != i || p.rotation || !p.notes.isEmpty()) arranged = true;
        }
#ifdef SHELF_HAVE_POPPLER
        if (pageCount() != int(m_pdf->pages.size())) arranged = true;
#endif
        return arranged ? pagesLocked() : QString();
    }
    if (m_frames > 1) return tr("It has more than one picture, and saving would keep only this one.");
    if (!QImageWriter::supportedImageFormats().contains(m_format)) return tr("Preview can’t write this kind of picture.");
    return {};
}

bool Document::encodeImage(QByteArray *out)
{
    QBuffer buffer(out);
    buffer.open(QIODevice::WriteOnly);
    QImageWriter writer(&buffer, m_format);
    if (m_format == "jpeg" || m_format == "jpg") writer.setQuality(95);
    if (m_format == "webp") writer.setQuality(100);
    if (!writer.write(flattenedPage(0))) {
        m_reason = writer.errorString();
        return false;
    }
    return true;
}

static QString ranges(const QList<int> &pages)   // 0-based to "1-3,7"
{
    QStringList out;
    for (int i = 0; i < pages.size();) {
        int j = i;
        while (j + 1 < pages.size() && pages.at(j + 1) == pages.at(j) + 1) ++j;
        out << (j > i ? u"%1-%2"_s.arg(pages.at(i) + 1).arg(pages.at(j) + 1) : QString::number(pages.at(i) + 1));
        i = j + 1;
    }
    return out.join(u',');
}

bool Document::buildPdf(QByteArray *out)
{
#ifdef SHELF_HAVE_POPPLER
    const QString general = tr("The PDF couldn’t be put together. The file is unchanged.");
    m_reason = general;
    QByteArray base = m_pdf->bytes;
    bool filled = false;
    for (auto it = m_pdf->originals.cbegin(); it != m_pdf->originals.cend(); ++it)
        if (m_now.values.value(it.key(), it.value()) != it.value()) filled = true;
    if (filled) {
        base.clear();
        QBuffer buffer(&base);
        buffer.open(QIODevice::WriteOnly);
        const auto converter = m_pdf->doc->pdfConverter();
        converter->setOutputDevice(&buffer);
        converter->setPDFOptions(converter->pdfOptions() | Poppler::PDFConverter::WithChanges);
        if (!converter->convert() || base.isEmpty()) return false;
    }

    QList<int> order, noted;
    QMap<int, QList<int>> turned;
    for (int i = 0; i < pageCount(); ++i) {
        const Page &p = m_now.pages.at(i);
        order.append(p.source);
        if (p.rotation) turned[p.rotation].append(i);
        if (!p.notes.isEmpty()) noted.append(i);
    }
    QList<int> same(m_pdf->pages.size());
    std::iota(same.begin(), same.end(), 0);
    if (order == same && turned.isEmpty() && noted.isEmpty()) {
        *out = base;
        return !filled || matches(base);
    }

    const QString qpdf = QStandardPaths::findExecutable(u"qpdf"_s);
    QTemporaryDir dir;                             // 0700, gone when this returns
    if (qpdf.isEmpty() || !dir.isValid()) return false;
    const auto put = [&](const QString &name, const QByteArray &data) {
        QFile f(dir.filePath(name));
        return f.open(QIODevice::WriteOnly | QIODevice::NewOnly) && f.write(data) == data.size() && f.flush();
    };
    if (!put(u"in.pdf"_s, base)) { m_reason = SafeSave::reasonFor(ENOSPC, dir.path()); return false; }
    QStringList args{u"--password-file=-"_s, dir.filePath(u"in.pdf"_s)};
    if (order != same) args << u"--pages"_s << u"."_s << ranges(order) << u"--"_s;
    for (auto it = turned.cbegin(); it != turned.cend(); ++it) args << u"--rotate=+%1:%2"_s.arg(it.key()).arg(ranges(it.value()));
    if (!noted.isEmpty()) {
        // the Markup alone, as a PDF laid over its pages: it stays sharp and the page's own text stays text
        QPdfWriter pdf(dir.filePath(u"markup.pdf"_s));
        pdf.setResolution(int(kDpi));
        QPainter painter;
        for (int n = 0; n < noted.size(); ++n) {
            const Page &p = m_now.pages.at(noted.at(n));
            pdf.setPageLayout(QPageLayout(QPageSize(QSizeF(p.size) * 72 / kDpi, QPageSize::Point, {}, QPageSize::ExactMatch), QPageLayout::Portrait, QMarginsF()));
            if (n == 0 ? !painter.begin(&pdf) : !pdf.newPage()) return false;
            painter.setRenderHint(QPainter::Antialiasing);
            for (const Annotation &a : p.notes) a.paint(painter);
        }
        if (!painter.end()) return false;
        args << u"--overlay"_s << dir.filePath(u"markup.pdf"_s) << u"--to="_s + ranges(noted) << u"--"_s;
    }
    args << dir.filePath(u"out.pdf"_s);
    QProcess p;
    p.setStandardOutputFile(QProcess::nullDevice());
    p.start(qpdf, args);
    if (!p.waitForStarted()) return false;
    p.write(m_pdf->password);                      // through the pipe: a command line can be read by every process
    p.write("\n");
    p.closeWriteChannel();
    if (!p.waitForFinished(120000)) { p.kill(); p.waitForFinished(); return false; }
    // 3: done, with warnings about the original
    if (p.exitStatus() != QProcess::NormalExit || (p.exitCode() != 0 && p.exitCode() != 3)) return false;
    QFile f(dir.filePath(u"out.pdf"_s));
    if (!f.open(QIODevice::ReadOnly)) return false;
    *out = f.readAll();
    if (!matches(*out)) return false;
    m_reason.clear();
    return true;
#else
    Q_UNUSED(out)
    return false;
#endif
}

// Opens what is about to replace the file and looks at it: every page there, in order, showing what it shows here
bool Document::matches(const QByteArray &bytes)
{
#ifdef SHELF_HAVE_POPPLER
    const auto doc = Pdf::load(bytes, m_pdf->password);
    if (!doc || doc->isLocked() || doc->numPages() != pageCount() || doc->isEncrypted() != m_pdf->doc->isEncrypted()) return false;
    const QSize small(64, 64);
    for (int i = 0; i < pageCount(); ++i) {
        const auto page = doc->page(i);
        if (!page) return false;
        const double dpi = 36;
        const QSize size = pageSize(i);
        const QImage got = page->renderToImage(dpi, dpi), want = lowRes(i, dpi);   // cantSave(): no page is just pixels here
        if (qAbs(got.width() * kDpi / dpi - size.width()) > 8 || qAbs(got.height() * kDpi / dpi - size.height()) > 8 || want.isNull()) return false;
        const QImage a = got.scaled(small, Qt::IgnoreAspectRatio, Qt::SmoothTransformation).convertToFormat(QImage::Format_Grayscale8);
        const QImage b = want.scaled(small, Qt::IgnoreAspectRatio, Qt::SmoothTransformation).convertToFormat(QImage::Format_Grayscale8);
        qint64 off = 0;
        for (int y = 0; y < small.height(); ++y)
            for (int x = 0; x < small.width(); ++x) off += qAbs(int(a.constScanLine(y)[x]) - int(b.constScanLine(y)[x])) > 64;
        if (off > small.width() * small.height() / 20) return false;
    }
    return true;
#else
    Q_UNUSED(bytes)
    return false;
#endif
}

Document::Saved Document::writeOut(const QString &path, const SafeSave::Stamp &expected)
{
    m_reason = cantSave();
    if (!m_reason.isEmpty()) return Saved::Failed;
    QByteArray bytes;
    if (!(isPdf() ? buildPdf(&bytes) : encodeImage(&bytes))) return Saved::Failed;
    const QString state = QStandardPaths::writableLocation(QStandardPaths::GenericStateLocation) + u"/shelf/preview/versions"_s;
    const SafeSave::Outcome o = SafeSave::write(path, bytes, expected, state);
    m_reason = o.reason;
    if (o.result == SafeSave::Result::Conflict) return Saved::Conflict;
    if (!o) return Saved::Failed;
    m_stamp = o.stamp;
    m_savedId = m_now.id;
    return Saved::Ok;
}

Document::Saved Document::save(bool overConflict)
{
    return writeOut(m_file, overConflict ? SafeSave::stamp(m_file) : m_stamp);
}

Document::Saved Document::saveTo(const QString &path)
{
    const Saved r = writeOut(path, SafeSave::stamp(path));
    if (r == Saved::Ok) {
        m_file = QFileInfo(path).absoluteFilePath();
        m_name = QFileInfo(path).fileName();
    }
    return r;
}

Document::Saved Document::moveTo(const QString &path)
{
    const bool known = SafeSave::stamp(m_file) == m_stamp;   // else another program's version is there: saving asks about it, as before
    const SafeSave::Outcome o = SafeSave::move(m_file, path);
    m_reason = o.reason;
    if (o.result == SafeSave::Result::Conflict) return Saved::Conflict;
    if (!o) return Saved::Failed;
    movedTo(path);
    if (known) m_stamp = o.stamp;
    return Saved::Ok;
}

void Document::movedTo(const QString &path)
{
    m_file = QFileInfo(path).absoluteFilePath();
    m_name = QFileInfo(path).fileName();
}
