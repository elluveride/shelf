#include "previewinfo.h"

#include <QDir>
#include <QFile>
#include <QFileInfo>
#include <QImageReader>
#include <QLocale>
#include <QMimeDatabase>
#include <QStringDecoder>

using namespace Qt::StringLiterals;

namespace QuickLookInfo
{

QString kindName(Kind k)
{
    switch (k) {
    case Kind::Image: return u"image"_s;
    case Kind::Pdf: return u"pdf"_s;
    case Kind::Text: return u"text"_s;
    case Kind::Markdown: return u"markdown"_s;
    case Kind::Office: return u"office"_s;
    case Kind::Video: return u"video"_s;
    case Kind::Audio: return u"audio"_s;
    case Kind::Folder: return u"folder"_s;
    case Kind::Generic: break;
    }
    return u"generic"_s;
}

QUrl toUrl(const QString &uriOrPath)
{
    if (uriOrPath.contains(u"://"_s) || uriOrPath.startsWith(u"file:"_s))
        return QUrl(uriOrPath);
    return QUrl::fromLocalFile(QFileInfo(uriOrPath).absoluteFilePath());
}

bool looksLikeText(const QString &path)
{
    QFile f(path);
    if (!f.open(QIODevice::ReadOnly))
        return false;
    const QByteArray head = f.read(4096);
    if (head.contains('\0'))
        return false;
    if (head.isEmpty())
        return true;
    QStringDecoder dec(QStringDecoder::Utf8);
    QString s = dec(head);
    // a multi-byte sequence cut at the 4 KB boundary is fine; anything else invalid means binary
    if (dec.hasError()) {
        int cut = head.size();
        while (cut > 0 && head.size() - cut < 4 && (uchar(head[cut - 1]) & 0xC0) == 0x80)
            --cut;
        if (cut > 0 && (uchar(head[cut - 1]) & 0xC0) == 0xC0)
            --cut;
        QStringDecoder again(QStringDecoder::Utf8);
        s = again(head.left(cut));
        if (again.hasError())
            return false;
    }
    return true;
}

// Word, Excel and PowerPoint since 2007, their macro and template variants included (nothing of a macro is ever run)
static bool isOffice(const QMimeType &m, const QString &suffix)
{
    if (m.name().startsWith(u"application/vnd.openxmlformats-officedocument."_s)) return true;
    static const QStringList names = {u"docx"_s, u"docm"_s, u"dotx"_s, u"dotm"_s, u"xlsx"_s, u"xlsm"_s, u"xltx"_s, u"xltm"_s,
                                      u"pptx"_s, u"pptm"_s, u"potx"_s, u"potm"_s, u"ppsx"_s, u"ppsm"_s};
    return names.contains(suffix);
}

static bool isTextMime(const QMimeType &m)
{
    if (m.inherits(u"text/plain"_s))
        return true;
    static const QStringList extra = {u"application/json"_s, u"application/xml"_s, u"application/x-shellscript"_s,
                                      u"application/javascript"_s, u"application/x-yaml"_s, u"application/toml"_s,
                                      u"application/x-desktop"_s, u"application/sql"_s, u"application/x-perl"_s,
                                      u"application/x-ruby"_s, u"application/x-php"_s};
    for (const auto &e : extra)
        if (m.inherits(e))
            return true;
    return false;
}

Info inspect(const QUrl &url, bool countItems)
{
    static QMimeDatabase db;
    Info info;
    info.url = url;
    info.fileName = url.fileName();
    if (!url.isLocalFile()) {
        const QMimeType m = db.mimeTypeForFile(info.fileName, QMimeDatabase::MatchExtension);
        info.mimeType = m.name();
        info.kindText = m.comment();
        info.iconName = m.iconName();
        return info;
    }
    info.path = url.toLocalFile();
    const QFileInfo fi(info.path);
    if (info.fileName.isEmpty())
        info.fileName = fi.fileName().isEmpty() ? info.path : fi.fileName();
    info.exists = fi.exists();
    info.modified = fi.lastModified();
    if (fi.isDir()) {
        info.kind = Kind::Folder;
        info.mimeType = u"inode/directory"_s;
        info.kindText = u"Folder"_s;
        info.iconName = u"folder"_s;
        if (countItems)
            info.itemCount = int(QDir(info.path).entryList(QDir::AllEntries | QDir::NoDotAndDotDot).size());
        return info;
    }
    info.size = info.exists ? fi.size() : -1;
    const QMimeType m = db.mimeTypeForFile(info.path);
    info.mimeType = m.name();
    info.kindText = m.comment();
    if (!info.kindText.isEmpty())
        info.kindText[0] = info.kindText[0].toUpper();
    info.iconName = m.iconName();
    const QString suffix = fi.suffix().toLower();
    if (!info.exists) {
        info.kind = Kind::Generic;
    } else if (m.inherits(u"text/markdown"_s) || suffix == u"md" || suffix == u"markdown") {
        info.kind = Kind::Markdown;
    } else if (isOffice(m, suffix)) {
        info.kind = Kind::Office;
    } else if (m.name() == u"application/pdf") {
        info.kind = Kind::Pdf;
    } else if (m.name().startsWith(u"image/"_s)) {
        // only formats a Qt image plugin can decode (HEIC/AVIF/JXL come from kimageformats when installed)
        info.kind = QImageReader::supportedMimeTypes().contains(m.name().toLatin1()) || QImageReader(info.path).canRead()
            ? Kind::Image : Kind::Generic;
    } else if (m.name().startsWith(u"video/"_s)) {
        info.kind = Kind::Video;
    } else if (m.name().startsWith(u"audio/"_s)) {
        info.kind = Kind::Audio;
    } else if (isTextMime(m) || ((m.isDefault() || m.name() == u"application/x-zerosize") && looksLikeText(info.path))) {
        info.kind = Kind::Text;
        if (m.isDefault() || m.name() == u"application/x-zerosize")
            info.kindText = u"Plain Text Document"_s;
    }
    if (info.iconName.isEmpty())
        info.iconName = m.genericIconName();
    return info;
}

QString sizeText(qint64 bytes)
{
    if (bytes < 0)
        return QString();
    if (bytes == 0)
        return u"Zero bytes"_s;
    if (bytes == 1)
        return u"1 byte"_s;
    if (bytes < 1000)
        return u"%1 bytes"_s.arg(bytes);
    const QLocale c = QLocale::c();
    auto trim = [](QString s) {
        if (s.contains(u'.')) {
            while (s.endsWith(u'0'))
                s.chop(1);
            if (s.endsWith(u'.'))
                s.chop(1);
        }
        return s;
    };
    if (bytes < 999500)
        return u"%1 KB"_s.arg(qRound64(bytes / 1000.0));
    if (bytes < 999950000LL)
        return trim(c.toString(bytes / 1e6, 'f', 1)) + u" MB"_s;
    if (bytes < 999995000000LL)
        return trim(c.toString(bytes / 1e9, 'f', 2)) + u" GB"_s;
    return trim(c.toString(bytes / 1e12, 'f', 2)) + u" TB"_s;
}

QString modifiedText(const QDateTime &when, const QDateTime &now)
{
    if (!when.isValid())
        return QString();
    const QLocale en(QLocale::English, QLocale::UnitedStates);
    const QString time = en.toString(when.time(), u"h:mm AP"_s);
    const qint64 days = when.date().daysTo(now.date());
    if (days == 0)
        return u"Today at "_s + time;
    if (days == 1)
        return u"Yesterday at "_s + time;
    return en.toString(when.date(), u"MMMM d, yyyy"_s) + u" at "_s + time;
}

QString detailText(const Info &info)
{
    if (info.kind == Kind::Folder)
        return info.itemCount == 1 ? u"Folder \u2013 1 item"_s : u"Folder \u2013 %1 items"_s.arg(info.itemCount);
    if (!info.exists && info.url.isLocalFile())
        return u"The file can’t be found."_s;
    const QString size = sizeText(info.size);
    return size.isEmpty() ? info.kindText : info.kindText + u" \u2013 "_s + size;
}

} // namespace QuickLookInfo
