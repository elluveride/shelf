#pragma once
// Expanding and making archives, without windows (tests/tst_archive.cpp). libarchive does the work: zip (with passwords),
// tar and everything around it, 7z, rar, iso, cab, xar, cpio, and single compressed files. 7z and rar files with a password
// go to 7-Zip.
//
// - Everything is unpacked into a hidden folder of its own beside the archive and takes its final name only when it is
//   complete. The name is one nobody has ("notes", "notes 2", ...), given in one step that can't replace anything.
// - Nothing lands outside that folder: names with "..", and links that lead somewhere else, are not written through.
// - Failure, Cancel and wrong passwords leave the folder as it was.
#include <QString>
#include <QStringList>

#include <functional>

namespace Archive
{

struct Progress {
    qint64 done = 0, total = 0;     // bytes; total 0 = not known
    QString item;
};
using Report = std::function<bool(const Progress &)>;   // false = stop

struct Result {
    enum Status { Ok, Cancelled, NeedsPassword, WrongPassword, Failed };
    Status status = Failed;
    QString path;                   // Ok: what was made
    QString reason;                 // Failed: a sentence for an alert
};

Result expand(const QString &archive, const QByteArray &password, const Report &report);
// One item: "name.zip", several: "Archive.zip", in `dir`. Links are stored as links.
Result compress(const QStringList &paths, const QString &dir, const Report &report);

QString stem(const QString &fileName);   // "a.tar.gz" -> "a"

}
