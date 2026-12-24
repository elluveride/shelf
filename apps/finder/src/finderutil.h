#pragma once
// Pure helpers behind Finder's text and naming rules (unit-tested in tests/tst_finder.cpp).
#include <QCollator>
#include <QDateTime>
#include <QString>
#include <QStringList>
#include <QUrl>
#include <QVariantMap>

namespace FinderUtil
{

// macOS byte counts: decimal units, one decimal from MB up ("Zero bytes", "512 bytes", "12 KB", "111.6 MB").
QString formatSize(qint64 bytes);
// "Today at 9:41 AM", "Yesterday at 6:52 PM", "14 Jul 2018 at 6:52 PM" (Finder's list/column date style).
QString formatDate(const QDateTime &when, const QDateTime &now = QDateTime::currentDateTime());
// Long Get Info form: "Saturday, 14 July 2018 at 6:52 PM".
QString formatLongDate(const QDateTime &when);
// Copy/paste into the same folder: "a.txt" -> "a copy.txt" -> "a copy 2.txt" (macOS rule), skipping names in use.
QString copyName(const QString &name, const QStringList &existing);
// Keep Both in a name conflict: "a.txt" -> "a 2.txt" -> "a 3.txt" (macOS rule), skipping names in use.
QString keepBothName(const QString &name, const QStringList &existing);
// First free "untitled folder", "untitled folder 2", ... in `existing`.
QString newFolderName(const QStringList &existing);
// Go to Folder: "~", "~/x", "/abs", "x" (relative to cwd), "file:///..", "trash:/" -> URL; invalid URL if empty.
QUrl resolveGoTo(const QString &text, const QUrl &cwd, const QString &home);
// Connect to Server: "nas", "nas/share" and "\\nas\share" mean smb://, http(s):// is WebDAV (as on macOS). Invalid = not
// an address Finder can open. A password in it is dropped: the address is shown and saved.
QUrl serverUrl(const QString &text);
// Window/tab title and path-bar label for a location: home dir -> user name, "/" -> "Computer", trash:/ -> "Trash".
QString displayName(const QUrl &url, const QString &home);
// Why a folder can't be shown, in macOS's words; `error` is a KIO::Error, `fallback` KIO's own text for the rest.
QString folderErrorText(int error, const QUrl &url, const QString &name, const QString &fallback);
// The breadcrumb chain shown by the path bar, root first (for local paths under home it starts at home's parent's
// children like macOS: "/", "home", "<user>", ...).
QList<QUrl> pathChain(const QUrl &url);
// A file name the user typed for Rename: trimmed, non-empty, no '/', not "." or "..".
bool validFileName(const QString &name);
// Natural (numeric-aware, case-insensitive) name order, like Finder: "file 2" < "file 10".
bool naturalLess(const QString &a, const QString &b);
// QCollator for Finder name order ("file 2" < "file 10", case-insensitive). In the C/POSIX locale (cron, ssh, makepkg
// under sudo) Qt's collator ignores numeric mode, so that falls back to English collation.
QCollator nameCollator();

// Finder tags of a local file (xattr user.xdg.tags, comma separated: KDE's and Baloo's key).
QStringList readTags(const QString &path);

// View > Use Groups: which heading an item is under. Headings are shown by rank, then by title.
struct Group {
    int rank = 0;
    QString title;
    bool operator==(const Group &) const = default;
};
Group dateGroup(const QDateTime &when, const QDateTime &now = QDateTime::currentDateTime());
Group sizeGroup(qint64 bytes);                     // < 0 = not known (folders)
Group kindGroup(const QString &mime, bool folder);
Group tagGroup(const QStringList &tags);
Group nameGroup(const QString &name);

// File > Rename Items: the new names, in the order of `names`; extensions stay. `folders` says which ones have none.
// options: mode "replace" {find, with} | "add" {text, before} | "format" {style "index"|"counter"|"date", base, start, before}
QStringList batchNames(const QStringList &names, const QList<bool> &folders, const QVariantMap &options,
                       const QDateTime &now = QDateTime::currentDateTime());

} // namespace FinderUtil
