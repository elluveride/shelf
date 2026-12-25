#include "clipboardhistory.h"

#include <QGuiApplication>
#include <QLocale>
#include <QMimeData>
#include <QUrl>

#include <KSystemClipboard>

#include "shelf_tokens.h"

using namespace Qt::StringLiterals;
namespace t = shelf::tokens;

ClipboardHistory::ClipboardHistory(QObject *parent)
    : ClipboardHistory(true, parent)
{
}

ClipboardHistory::ClipboardHistory(bool follow, QObject *parent)
    : QObject(parent), m_follow(follow)
{
    if (!follow)
        return;
    // the data-control protocol: a shell without keyboard focus never hears about copies through QClipboard
    auto *clip = KSystemClipboard::instance();
    connect(clip, &KSystemClipboard::changed, this, [this, clip](QClipboard::Mode mode) {
        if (mode == QClipboard::Clipboard && m_enabled)
            take(clip->mimeData(mode), QDateTime::currentDateTime());
    });
    m_expiry.setInterval(60'000);
    connect(&m_expiry, &QTimer::timeout, this, [this] { expire(QDateTime::currentDateTime()); });
}

ClipboardHistory *ClipboardHistory::create(QQmlEngine *, QJSEngine *)
{
    static auto *instance = new ClipboardHistory(nullptr);
    QJSEngine::setObjectOwnership(instance, QJSEngine::CppOwnership);
    return instance;
}

QString ClipboardHistory::selectedText()
{
    const QMimeData *mime = KSystemClipboard::instance()->mimeData(QClipboard::Selection);
    return mime && !isSecret(mime) ? mime->text() : QString();
}

void ClipboardHistory::setEnabled(bool on)
{
    if (on == m_enabled)
        return;
    m_enabled = on;
    if (!on)
        clear();
    Q_EMIT enabledChanged();
}

bool ClipboardHistory::isSecret(const QMimeData *mime)
{
    return mime->data(u"x-kde-passwordManagerHint"_s) == "secret";
}

void ClipboardHistory::take(const QMimeData *mime, const QDateTime &now)
{
    if (!mime || !m_enabled || isSecret(mime))
        return;
    Entry e;
    e.time = now;
    if (mime->hasUrls() && !mime->urls().isEmpty() && mime->urls().constFirst().isLocalFile()) {
        e.kind = u"files"_s;
        for (const QUrl &u : mime->urls())
            e.urls << u.toString();
    } else if (mime->hasText()) {
        e.text = mime->text();
        if (e.text.trimmed().isEmpty() || e.text.size() > int(t::clipboardHistory_maxChars))
            return;
        const QString s = e.text.trimmed();
        e.kind = (s.startsWith(u"https://"_s) || s.startsWith(u"http://"_s)) && !s.contains(u' ') && !s.contains(u'\n')
            ? u"link"_s : u"text"_s;
    } else if (mime->hasFormat(u"image/png"_s)) {
        e.kind = u"image"_s;
        e.png = mime->data(u"image/png"_s);
        if (e.png.isEmpty() || e.png.size() > qsizetype(t::clipboardHistory_maxImageMb) * 1024 * 1024)
            return;
    } else {
        return;
    }
    m_entries.removeIf([&e](const Entry &o) { return o.kind == e.kind && o.text == e.text && o.urls == e.urls && o.png == e.png; });
    e.id = m_nextId++;
    m_entries.prepend(e);
    while (m_entries.size() > int(t::clipboardHistory_maxItems))
        m_entries.removeLast();
    if (m_follow && !m_expiry.isActive())
        m_expiry.start();
    touch();
}

void ClipboardHistory::expire(const QDateTime &now)
{
    const QDateTime oldest = now.addSecs(-qint64(t::clipboardHistory_keepHours) * 3600);
    const auto gone = m_entries.removeIf([&oldest](const Entry &e) { return e.time < oldest; });
    if (m_entries.isEmpty())
        m_expiry.stop();
    if (gone)
        touch();
}

void ClipboardHistory::clockJumped(qint64 ms)
{
    for (Entry &e : m_entries)
        e.time = e.time.addMSecs(ms);
    if (!m_entries.isEmpty())
        touch();
}

void ClipboardHistory::clear()
{
    m_expiry.stop();
    if (m_entries.isEmpty())
        return;
    m_entries.clear();
    touch();
}

QVariantList ClipboardHistory::search(const QString &query, int limit) const
{
    const QString q = query.trimmed();
    QVariantList out;
    for (const Entry &e : m_entries) {
        if (out.size() >= limit)
            break;
        QString name, kind, symbol;
        if (e.kind == u"files") {
            const QString first = QUrl(e.urls.constFirst()).fileName();
            name = e.urls.size() == 1 ? first : tr("%1 and %n more", nullptr, int(e.urls.size()) - 1).arg(first);
            kind = e.urls.size() == 1 ? tr("File") : tr("Files");
            symbol = u"doc"_s;
        } else if (e.kind == u"image") {
            name = tr("Image");
            kind = QLocale().formattedDataSize(e.png.size(), 0, QLocale::DataSizeSIFormat);
            symbol = u"photo"_s;
        } else {
            name = e.text.left(400).simplified();
            kind = e.kind == u"link" ? tr("Link") : tr("Text");
            symbol = e.kind == u"link" ? u"globe"_s : u"textformat"_s;
        }
        if (!q.isEmpty() && !name.contains(q, Qt::CaseInsensitive) && !e.text.contains(q, Qt::CaseInsensitive)
            && !e.urls.join(u'\n').contains(q, Qt::CaseInsensitive))
            continue;
        out << QVariantMap{{u"id"_s, e.id}, {u"kind"_s, e.kind}, {u"name"_s, name}, {u"symbol"_s, symbol},
                           {u"detail"_s, QString(kind + u" \u00b7 "_s + QLocale().toString(e.time.time(), QLocale::ShortFormat))}};
    }
    return out;
}

QMimeData *ClipboardHistory::toMime(const Entry &e)
{
    auto *m = new QMimeData;
    if (e.kind == u"files") {
        QList<QUrl> urls;
        for (const QString &u : e.urls)
            urls << QUrl(u);
        m->setUrls(urls);
    } else if (e.kind == u"image") {
        m->setData(u"image/png"_s, e.png);
    } else {
        m->setText(e.text);
    }
    return m;
}

bool ClipboardHistory::use(int id)
{
    for (const Entry &e : std::as_const(m_entries))
        if (e.id == id) {
            KSystemClipboard::instance()->setMimeData(toMime(e), QClipboard::Clipboard);
            return true;
        }
    return false;
}
