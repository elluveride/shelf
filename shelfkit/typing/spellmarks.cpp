#include "spellmarks.h"
#include "shelf_tokens.h"
#include "textinputsettings.h"

#include <QImage>
#include <QTextBlock>
#include <QTextCursor>

#include <cmath>

using namespace Qt::StringLiterals;
namespace t = shelf::tokens;

namespace {
constexpr char kIgnored[] = "_shelfIgnoredWords";
constexpr int kWholeBlock = 8000;     // of a longer paragraph only what is in sight is checked
constexpr int kAround = 400;

struct Marks : QTextBlockUserData {
    int revision = -1, from = 0, to = 0;   // what was checked
    QList<Misspelling> found;
};
Marks *marksOf(const QTextBlock &b) { return dynamic_cast<Marks *>(b.userData()); }
}

SpellMarks::SpellMarks(View view, QObject *parent) : QObject(parent), m_view(std::move(view))
{
    m_soon.setSingleShot(true);
    m_soon.setInterval(int(t::typing_checkDelayMs));
    connect(&m_soon, &QTimer::timeout, this, &SpellMarks::check);
    connect(TextInputSettings::instance(), &TextInputSettings::changed, this, [this] { m_view.repaint(); viewMoved(); });
    connect(Speller::instance(), &Speller::wordsChanged, this, [this] {
        if (m_doc)
            for (QTextBlock b = m_doc->begin(); b.isValid(); b = b.next())
                if (Marks *m = marksOf(b))
                    m->revision = -1;
        viewMoved();
    });
    documentChanged();
}

SpellMarks::~SpellMarks()
{
    if (m_using)
        Speller::instance()->release();
}

SpellMarks *SpellMarks::of(const QObject *target) { return target ? target->findChild<SpellMarks *>(Qt::FindDirectChildrenOnly) : nullptr; }

void SpellMarks::documentChanged()
{
    if (QTextDocument *now = m_view.document(); now == m_doc) {
        viewMoved();
        return;
    }
    if (m_doc)
        m_doc->disconnect(this);
    m_doc = m_view.document();
    m_typing = -1;
    if (m_doc)
        connect(m_doc, &QTextDocument::contentsChange, this, &SpellMarks::edited);
    viewMoved();
}

void SpellMarks::viewMoved()
{
    if (!m_soon.isActive())
        m_soon.start();
}

void SpellMarks::caretMoved()
{
    if (m_typing < 0 || !m_doc)
        return;
    const int now = m_view.caret();
    if (now == m_typing)
        return;
    m_typing = -1;
    m_view.repaint();
}

// Until the paragraph is checked again its lines move along with the words; the one that was touched goes
void SpellMarks::edited(int from, int removed, int added)
{
    const QTextBlock b = m_doc->findBlock(from);
    if (Marks *m = marksOf(b)) {
        const int at = from - b.position();
        QList<Misspelling> kept;
        for (Misspelling w : std::as_const(m->found)) {
            if (w.start + w.length < at)
                kept << w;
            else if (w.start > at + removed) {
                w.start += added - removed;
                if (w.start + w.length < b.length())
                    kept << w;
            }
        }
        m->found = kept;
        m->revision = -1;
    }
    m_typing = added > 0 && added < 3 && removed < 3 ? from + added : -1;
    m_soon.start();   // from now: a pause in typing
}

void SpellMarks::check()
{
    const bool want = m_doc && TextInputSettings::instance()->on(TextInputSettings::Spelling) && m_view.wanted();
    if (want != m_using) {
        m_using = want;
        want ? Speller::instance()->use() : Speller::instance()->release();
    }
    if (!want)
        return;
    const auto [first, last] = m_view.visible();
    Speller::Texts ask;
    struct Asked { int number, revision, from, to; };
    QList<Asked> asked;
    for (QTextBlock b = m_doc->findBlock(first); b.isValid() && b.position() <= last; b = b.next()) {
        const int length = b.length() - 1;
        if (length < 2)
            continue;
        int from = 0, to = length;
        if (length > kWholeBlock) {
            const auto space = [&](int p) { return m_doc->characterAt(b.position() + p).isSpace(); };
            from = std::max(0, first - b.position() - kAround);
            to = std::min(length, last - b.position() + kAround);
            for (int n = 0; from > 0 && n < kAround && !space(from); ++n) ++from;
            for (int n = 0; to < length && n < kAround && !space(to); ++n) ++to;
            if (from >= to)
                continue;
        }
        const Marks *m = marksOf(b);
        if (m && m->revision == b.revision() && m->from <= std::max(0, first - b.position()) && m->to >= std::min(length, last - b.position()))
            continue;
        QTextCursor c(m_doc);
        c.setPosition(b.position() + from);
        c.setPosition(b.position() + to, QTextCursor::KeepAnchor);
        ask.append({int(asked.size()), length > kWholeBlock ? c.selectedText() : b.text()});
        asked.append({b.blockNumber(), b.revision(), from, to});
    }
    if (ask.isEmpty())
        return;
    Speller::instance()->check(ask, this, [this, doc = m_doc, asked](const Speller::Results &results) {
        if (!doc || doc != m_doc)
            return;
        for (const auto &[i, found] : results) {
            const Asked &a = asked.at(i);
            QTextBlock b = m_doc->findBlockByNumber(a.number);
            if (!b.isValid() || b.revision() != a.revision || a.to > b.length())
                continue;   // edited meanwhile: the next check is on its way
            Marks *m = marksOf(b);
            if (!m) {
                m = new Marks;
                b.setUserData(m);
            }
            m->revision = a.revision;
            m->from = a.from;
            m->to = a.to;
            m->found = found;
            for (Misspelling &w : m->found)
                w.start += a.from;
        }
        m_view.repaint();
    });
}

QList<SpellMarks::Word> SpellMarks::words() const
{
    QList<Word> out;
    if (!m_doc || !m_using || !TextInputSettings::instance()->on(TextInputSettings::Spelling))
        return out;
    const QStringList ignored = m_doc->property(kIgnored).toStringList();
    const auto [first, last] = m_view.visible();
    for (QTextBlock b = m_doc->findBlock(first); b.isValid() && b.position() <= last; b = b.next())
        if (const Marks *m = marksOf(b))
            for (const Misspelling &w : m->found) {
                const int at = b.position() + w.start;
                if (at + w.length < first || at > last || at + w.length >= m_doc->characterCount())
                    continue;
                if (m_typing >= at && m_typing <= at + w.length)
                    continue;
                QTextCursor c(m_doc);
                c.setPosition(at);
                c.setPosition(at + w.length, QTextCursor::KeepAnchor);
                const QString text = c.selectedText();
                if (!ignored.contains(text))
                    out.append({at, w.length, text});
            }
    return out;
}

QList<QRectF> SpellMarks::underlines() const
{
    QList<QRectF> out;
    for (const Word &w : words()) {
        const QRectF a = m_view.caretAt(w.position), z = m_view.caretAt(w.position + w.length);
        if (std::abs(a.top() - z.top()) < 1) {
            out << QRectF(QPointF(std::min(a.left(), z.left()), a.top()), QPointF(std::max(a.left(), z.left()), a.bottom()));
            continue;
        }
        QRectF line = a;   // broken over two lines: letter by letter
        for (int i = 1; i <= w.length; ++i) {
            const QRectF r = m_view.caretAt(w.position + i);
            if (std::abs(r.top() - line.top()) >= 1) {
                if (line.width() > 2)
                    out << line;
                line = r;
            } else {
                line.setRight(std::max(line.right(), r.left()));
            }
        }
        if (line.width() > 2)
            out << line;
    }
    return out;
}

void SpellMarks::paint(QPainter *p, bool dark) const
{
    const QList<QRectF> lines = underlines();
    if (lines.isEmpty())
        return;
    // a row of dots drawn once: a page full of names is a thousand of them. An image: Qt Quick
    // paints this in its render thread
    static QImage row;
    static bool rowDark = false;
    constexpr int kDots = 48;
    const qreal d = t::typing_dot, pitch = t::typing_dotPitch, dpr = p->device()->devicePixelRatioF();
    if (row.isNull() || rowDark != dark || !qFuzzyCompare(row.devicePixelRatio(), dpr)) {
        const auto &c = dark ? t::typing_spelling_dark : t::typing_spelling_light;
        row = QImage(QSizeF(kDots * pitch * dpr, std::ceil(d + 1) * dpr).toSize(), QImage::Format_ARGB32_Premultiplied);
        row.setDevicePixelRatio(dpr);
        row.fill(Qt::transparent);
        QPainter q(&row);
        q.setRenderHint(QPainter::Antialiasing);
        q.setPen(Qt::NoPen);
        q.setBrush(QColor(c.r, c.g, c.b, qRound(c.a * 255)));
        for (int i = 0; i < kDots; ++i)
            q.drawEllipse(QRectF(i * pitch, 0.5, d, d));
        rowDark = dark;
    }
    const qreal h = row.height() / dpr;
    for (const QRectF &r : lines) {
        const int n = std::max(1, int((r.width() + pitch - d) / pitch));
        qreal x = std::round((r.left() + (r.width() - ((n - 1) * pitch + d)) / 2) * dpr) / dpr;
        const qreal y = std::round((r.bottom() - d - 0.5) * dpr) / dpr;
        for (int left = n; left > 0; left -= kDots, x += kDots * pitch) {
            const qreal w = std::min(left, kDots) * pitch;
            p->drawImage(QRectF(x, y, w, h), row, QRectF(0, 0, w * dpr, h * dpr));
        }
    }
}

SpellMarks::Word SpellMarks::wordAt(int position) const
{
    for (const Word &w : words())
        if (position >= w.position && position <= w.position + w.length)
            return w;
    return {};
}

void SpellMarks::replace(const Word &w, const QString &with)
{
    if (!m_doc || w.position < 0 || w.position + w.length >= m_doc->characterCount())
        return;
    QTextCursor c(m_doc);
    c.setPosition(w.position);
    c.setPosition(w.position + w.length, QTextCursor::KeepAnchor);
    if (c.selectedText() == w.text) {
        QTextCursor first(m_doc);
        first.setPosition(w.position + 1);
        c.insertText(with, first.charFormat());
    }
}

void SpellMarks::ignore(const QString &word)
{
    if (!m_doc)
        return;
    m_doc->setProperty(kIgnored, m_doc->property(kIgnored).toStringList() << word);
    m_view.repaint();
}
