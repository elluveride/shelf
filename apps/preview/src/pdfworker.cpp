#include "pdfworker.h"

#include <QHash>
#include <QTransform>

#include <memory>
#ifdef SHELF_HAVE_POPPLER
#include <poppler/qt6/poppler-qt6.h>
#endif

using namespace Qt::StringLiterals;

PdfWorker::PdfWorker(const QByteArray &bytes, const QByteArray &password, QObject *parent)
    : QThread(parent), m_bytes(bytes), m_password(password.constData(), password.size())
{
    qRegisterMetaType<PdfWorker::Hit>();
    setObjectName(u"pdf"_s);
}

PdfWorker::~PdfWorker()
{
    {
        QMutexLocker l(&m_lock);
        m_quit = true;
        m_wake.wakeAll();
    }
    wait();
    volatile char *p = m_password.data();
    for (qsizetype i = 0; i < m_password.size(); ++i) p[i] = 0;
}

void PdfWorker::draw(const QList<Drawing> &wanted)
{
    QMutexLocker l(&m_lock);
    m_wanted = wanted;
    m_wake.wakeAll();
}

void PdfWorker::search(const QString &query, const QList<int> &order)
{
    QMutexLocker l(&m_lock);
    m_query = query;
    m_order = order;
    m_searching = !query.isEmpty();
    m_wake.wakeAll();
}

void PdfWorker::run()
{
#ifdef SHELF_HAVE_POPPLER
    const auto doc = Poppler::Document::loadFromData(m_bytes, m_password, m_password);
    if (!doc || doc->isLocked()) return;             // the window's own document still does everything
    doc->setRenderHint(Poppler::Document::Antialiasing);
    doc->setRenderHint(Poppler::Document::TextAntialiasing);
    QHash<int, QString> texts;                       // so the second search only compares
    for (;;) {
        Drawing d;
        QString query;
        int page = -1;
        bool drawing = false, last = false;
        {
            QMutexLocker l(&m_lock);
            while (!m_quit && m_wanted.isEmpty() && !m_searching) m_wake.wait(&m_lock);
            if (m_quit) return;
            if (!m_wanted.isEmpty()) {
                d = m_wanted.takeFirst();
                drawing = true;
            } else {
                query = m_query;
                if (m_order.isEmpty()) { m_searching = false; last = true; }
                else page = m_order.takeFirst();
            }
        }
        if (drawing) {
            const auto p = doc->page(d.source);
            QImage img = p ? p->renderToImage(d.dpi, d.dpi) : QImage();
            if (img.isNull()) continue;
            if (d.rotation) img = img.transformed(QTransform().rotate(d.rotation), Qt::SmoothTransformation);
            if (img.size() != d.size) {
                const int dpm = img.dotsPerMeterX();
                img = img.scaled(d.size, Qt::IgnoreAspectRatio, Qt::SmoothTransformation);
                img.setDotsPerMeterX(dpm);
                img.setDotsPerMeterY(dpm);
            }
            Q_EMIT drawn(d.name, img);
            continue;
        }
        if (last) { Q_EMIT searched(query); continue; }
        std::unique_ptr<Poppler::Page> p;
        if (!texts.contains(page)) {
            p = doc->page(page);
            texts.insert(page, p ? p->text(QRectF()).simplified() : QString());   // a line's end is a space to the reader
        }
        const QString &text = texts[page];
        const qsizetype at = text.indexOf(query, 0, Qt::CaseInsensitive);
        if (at < 0) continue;
        Hit h;
        h.source = page;
        for (qsizetype i = at; i >= 0; i = text.indexOf(query, i + query.size(), Qt::CaseInsensitive)) ++h.count;
        qsizetype from = std::max<qsizetype>(0, at - 24);
        if (from > 0) if (const qsizetype space = text.indexOf(u' ', from); space >= 0 && space < at) from = space + 1;
        h.before = text.mid(from, at - from);
        h.match = text.mid(at, query.size());
        h.after = text.mid(at + query.size(), 60);
        if (!p) p = doc->page(page);
        if (p) h.rects = p->search(query, Poppler::Page::IgnoreCase | Poppler::Page::AcrossLines);
        Q_EMIT found(query, h);
    }
#endif
}
