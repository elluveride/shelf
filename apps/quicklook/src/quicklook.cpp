#include "quicklook.h"

#include <QClipboard>
#include <QDesktopServices>
#include <QFile>
#include <QGuiApplication>
#include <QImageReader>
#include <QMimeData>
#include <QQuickTextDocument>
#include <QStringDecoder>
#include <QTextDocument>

#include <algorithm>

#ifdef SHELF_QL_HAVE_KSERVICE
#include <KApplicationTrader>
#include <KService>
#endif
#ifdef SHELF_QL_HAVE_SYNTAX
#include <KSyntaxHighlighting/Definition>
#include <KSyntaxHighlighting/Repository>
#include <KSyntaxHighlighting/SyntaxHighlighter>
#include <KSyntaxHighlighting/Theme>
#endif

using namespace Qt::StringLiterals;

QuickLook::QuickLook(QObject *parent)
    : QObject(parent)
{
}

bool QuickLook::hasPdf()
{
#ifdef SHELF_QL_HAVE_PDF
    return true;
#else
    return false;
#endif
}

bool QuickLook::hasMultimedia()
{
#ifdef SHELF_QL_HAVE_MULTIMEDIA
    return true;
#else
    return false;
#endif
}

bool QuickLook::hasThumbnailer()
{
#ifdef SHELF_QL_HAVE_KIO
    return true;
#else
    return false;
#endif
}

bool QuickLook::hasHighlighter()
{
#ifdef SHELF_QL_HAVE_SYNTAX
    return true;
#else
    return false;
#endif
}

QStringList QuickLook::uris() const
{
    QStringList out;
    for (const auto &u : m_urls)
        out << u.toString();
    return out;
}

void QuickLook::setIndex(int i)
{
    if (m_urls.isEmpty())
        return;
    i = std::clamp(i, 0, int(m_urls.size()) - 1);
    if (i == m_index)
        return;
    m_index = i;
    load();
}

void QuickLook::show(const QStringList &uris, int index)
{
    QList<QUrl> urls;
    for (const auto &s : uris)
        if (!s.trimmed().isEmpty())
            urls << QuickLookInfo::toUrl(s.trimmed());
    if (urls.isEmpty()) {
        hide();
        return;
    }
    const bool sameList = urls == m_urls;
    m_urls = urls;
    if (!sameList)
        Q_EMIT itemsChanged();
    const int i = std::clamp(index, 0, int(m_urls.size()) - 1);
    if (!sameList || i != m_index) {
        m_index = i;
        load();
    }
    if (!m_visible) {
        m_visible = true;
        Q_EMIT visibleChanged();
    }
}

void QuickLook::hide()
{
    if (m_visible) {
        m_visible = false;
        Q_EMIT visibleChanged();
    }
}

void QuickLook::toggle(const QStringList &uris, int index)
{
    if (m_visible)
        hide();
    else
        show(uris, index);
}

void QuickLook::next()
{
    setIndex(m_index + 1);
}

void QuickLook::previous()
{
    setIndex(m_index - 1);
}

void QuickLook::load()
{
    m_info = QuickLookInfo::inspect(m_urls.value(m_index));
    m_text.clear();
    m_truncated = false;
    m_imageSize = {};
    using K = QuickLookInfo::Kind;
    if (m_info.kind == K::Image && !m_info.path.isEmpty()) {
        QImageReader r(m_info.path);
        m_imageSize = r.size();
        if (m_imageSize.isValid() && (r.transformation() & QImageIOHandler::TransformationRotate90))
            m_imageSize.transpose();
    }
    if ((m_info.kind == K::Text || m_info.kind == K::Markdown) && !m_info.path.isEmpty()) {
        QFile f(m_info.path);
        if (f.open(QIODevice::ReadOnly)) {
            QByteArray data = f.read(m_textLimit);
            m_truncated = !f.atEnd();
            if (m_truncated) {   // don't cut a UTF-8 sequence in half
                while (!data.isEmpty() && (uchar(data.back()) & 0xC0) == 0x80)
                    data.chop(1);
                if (!data.isEmpty() && (uchar(data.back()) & 0x80))
                    data.chop(1);
            }
            QStringDecoder dec(QStringDecoder::Utf8);
            m_text = dec(data);
            if (dec.hasError())
                m_text = QString::fromLatin1(data);
        }
    }
    m_appName.clear();
#ifdef SHELF_QL_HAVE_KSERVICE
    if (!m_info.mimeType.isEmpty())
        if (const KService::Ptr svc = KApplicationTrader::preferredService(m_info.mimeType))
            m_appName = svc->name();
#endif
    Q_EMIT currentChanged();
}

void QuickLook::openDefault()
{
    if (m_info.url.isValid())
        QDesktopServices::openUrl(m_info.url);
}

void QuickLook::copyFile() const
{
    if (!m_info.url.isValid())
        return;
    auto *mime = new QMimeData;
    mime->setUrls({m_info.url});
    mime->setText(m_info.path.isEmpty() ? m_info.url.toString() : m_info.path);
    QGuiApplication::clipboard()->setMimeData(mime);
}

void QuickLook::highlight(QQuickTextDocument *doc, bool dark)
{
#ifdef SHELF_QL_HAVE_SYNTAX
    if (!doc || !doc->textDocument())
        return;
    static KSyntaxHighlighting::Repository repo;
    QTextDocument *td = doc->textDocument();
    auto *hl = td->findChild<KSyntaxHighlighting::SyntaxHighlighter *>();
    if (!hl)
        hl = new KSyntaxHighlighting::SyntaxHighlighter(td);
    auto def = repo.definitionForFileName(m_info.fileName);
    if (!def.isValid())
        def = repo.definitionForMimeType(m_info.mimeType);
    hl->setTheme(repo.defaultTheme(dark ? KSyntaxHighlighting::Repository::DarkTheme : KSyntaxHighlighting::Repository::LightTheme));
    hl->setDefinition(def);   // invalid = no highlighting (plain text)
    hl->rehighlight();
#else
    Q_UNUSED(doc)
    Q_UNUSED(dark)
#endif
}

QuickLookAdaptor::QuickLookAdaptor(QuickLook *ql)
    : QDBusAbstractAdaptor(ql), m_ql(ql)
{
    connect(ql, &QuickLook::visibleChanged, this, [this] { Q_EMIT VisibilityChanged(m_ql->isVisible()); });
    connect(ql, &QuickLook::currentChanged, this, [this] { Q_EMIT CurrentChanged(m_ql->currentUri(), m_ql->index()); });
}
