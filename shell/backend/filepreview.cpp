#include "filepreview.h"

#include <QDirIterator>
#include <QFile>
#include <QFileInfo>
#include <QImageReader>
#include <QPointer>

#include <algorithm>

#include "../../apps/quicklook/src/previewinfo.h"
#include "filethumb.h"
#include "icons.h"
#include "shelf_tokens.h"

using namespace Qt::StringLiterals;

namespace
{
constexpr qint64 kTextBytes = 16 * 1024;
constexpr int kTextLines = 60;
constexpr int kEntriesRead = 5000;             // a folder of a million files must not keep the thread
constexpr qint64 kImageBytes = 128LL << 20;    // bigger pictures keep their icon: the shell would hold them decoded

QString homely(const QString &dir)
{
    const QString home = QDir::homePath();
    if (dir == home)
        return u"Home"_s;
    return dir.startsWith(home + u'/') ? dir.mid(home.size() + 1).replace(u"/"_s, u" \u203a "_s) : dir;
}
}

FilePreview::FilePreview(QObject *parent)
    : QObject(parent)
{
    m_pool.setMaxThreadCount(1);
    m_rest.setSingleShot(true);
    m_rest.setInterval(int(shelf::tokens::fileSearch_previewRestMs));
    connect(&m_rest, &QTimer::timeout, this, &FilePreview::load);
}

FilePreview::~FilePreview() { m_pool.clear(); }

void FilePreview::setUrl(const QUrl &url)
{
    if (url == m_url)
        return;
    m_url = url;
    ++m_turn;
    m_pool.clear();   // reads that haven't begun
    if (url.isEmpty())
        m_rest.stop();
    else
        m_rest.start();
    Q_EMIT urlChanged();
}

void FilePreview::load()
{
    QPointer<FilePreview> self(this);
    m_pool.start([self, turn = m_turn, url = m_url] {
        const QVariantMap info = read(url);
        if (FilePreview *p = self)   // the destructor waits for this thread
            QMetaObject::invokeMethod(p, [p, turn, info] {
                if (turn != p->m_turn)
                    return;
                p->m_info = info;
                Q_EMIT p->infoChanged();
            }, Qt::QueuedConnection);
    });
}

QVariantMap FilePreview::read(const QUrl &url)
{
    using namespace QuickLookInfo;
    const Info i = inspect(url, false);
    QVariantMap out{{u"url"_s, url.toString()}, {u"name"_s, i.fileName}, {u"kindText"_s, i.kindText},
                    {u"where"_s, homely(QFileInfo(i.path).absolutePath())}, {u"modified"_s, modifiedText(i.modified)},
                    {u"size"_s, sizeText(i.size)}, {u"kind"_s, u"icon"_s}};
    if (!i.exists) {
        out[u"kind"_s] = u"missing"_s;
        out[u"modified"_s] = QString();
        return out;
    }
    if (i.kind == Kind::Folder) {
        out[u"kind"_s] = u"folder"_s;
        QFileInfoList all;
        QDirIterator it(i.path, QDir::AllEntries | QDir::NoDotAndDotDot);
        while (it.hasNext() && all.size() < kEntriesRead)
            all << it.nextFileInfo();
        const bool cut = it.hasNext();
        std::sort(all.begin(), all.end(), [](const QFileInfo &a, const QFileInfo &b) {
            return a.fileName().localeAwareCompare(b.fileName()) < 0;
        });
        QVariantList rows;
        const auto shown = std::min<qsizetype>(all.size(), qsizetype(shelf::tokens::fileSearch_previewEntries));
        for (qsizetype n = 0; n < shown; ++n)
            rows << QVariantMap{{u"name"_s, all[n].fileName()}, {u"folder"_s, all[n].isDir()},
                                {u"url"_s, QUrl::fromLocalFile(all[n].filePath()).toString()}};
        out[u"entries"_s] = rows;
        const QString count = QLocale(QLocale::English).toString(all.size());
        out[u"size"_s] = cut ? u"More than %1 items"_s.arg(count) : all.size() == 1 ? u"1 item"_s : u"%1 items"_s.arg(count);
        out[u"more"_s] = int(all.size() - shown);
        return out;
    }
    if (!QFileInfo(i.path).isFile())
        return out;   // a pipe or a device: reading it could wait forever
    if (i.kind == Kind::Image && !ShelfKit::Icons::safePicture(i.path))
        return out;   // every picture of the shell is read by one thread: this one would keep it for ever
    if (i.kind == Kind::Image) {
        const QSize s = QImageReader(i.path).size();
        if (s.isValid())
            out[u"dimensions"_s] = u"%1 \u00d7 %2"_s.arg(s.width()).arg(s.height());
        if (i.size <= kImageBytes)
            out[u"kind"_s] = u"image"_s;
    } else if (ShelfKit::FileThumb::canShow(i.mimeType)) {
        out[u"kind"_s] = u"picture"_s;
    } else if (i.kind == Kind::Text || i.kind == Kind::Markdown) {
        QFile f(i.path);
        if (f.open(QIODevice::ReadOnly) && looksLikeText(i.path)) {
            QString text = QString::fromUtf8(f.read(kTextBytes));
            if (text.endsWith(QChar::ReplacementCharacter))
                text.chop(1);   // a letter cut in half at the end
            const QStringList lines = text.split(u'\n');
            out[u"text"_s] = lines.mid(0, kTextLines).join(u'\n');
            out[u"kind"_s] = lines.join(QString()).trimmed().isEmpty() ? u"icon"_s : u"text"_s;
        }
    }
    return out;
}
