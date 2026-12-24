// What Quick Look shows for a file: the preview kind and the macOS-style metadata (kind, size, modified).
// Pure functions over the file system, so tests/tst_quicklook.cpp can pin them down without a window.
#pragma once

#include <QDateTime>
#include <QString>
#include <QUrl>

namespace QuickLookInfo
{

enum class Kind { Image, Pdf, Text, Markdown, Office, Video, Audio, Folder, Generic };

struct Info {
    QUrl url;
    QString path;          // local path, empty for non-local URLs
    QString fileName;
    Kind kind = Kind::Generic;
    QString mimeType;
    QString kindText;      // "PNG image", "Folder", ...
    QString iconName;      // freedesktop icon name for the type
    qint64 size = -1;      // bytes; -1 for folders / missing files
    int itemCount = -1;    // folders
    QDateTime modified;
    bool exists = false;
};

QString kindName(Kind k);   // "image", "pdf", "text", "markdown", "office", "video", "audio", "folder", "generic"
QUrl toUrl(const QString &uriOrPath);   // file:// URLs, absolute or relative paths
Info inspect(const QUrl &url, bool countItems = true);   // counting reads the whole folder
// Finder's size text: "Zero bytes", "1 byte", "512 bytes", "12 KB", "1.2 MB", "3.45 GB" (decimal units).
QString sizeText(qint64 bytes);
// "Today at 8:23 PM", "Yesterday at 9:05 AM", "September 9, 2026 at 8:23 PM"
QString modifiedText(const QDateTime &when, const QDateTime &now = QDateTime::currentDateTime());
// One metadata line under the name: "PNG image - 2.4 MB" / "Folder - 12 items"
QString detailText(const Info &info);
bool looksLikeText(const QString &path);   // no NUL bytes and valid UTF-8 in the first 4 KB

} // namespace QuickLookInfo
