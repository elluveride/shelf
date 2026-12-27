#pragma once
// Replacing a file without ever losing it: Shelf's apps save through this (TextEdit, Preview).
// - the new contents are complete and on disk under another name before the old file goes away (temporary file in the same
//   folder, fsync, atomic swap), so a full disk, a crash or a kill leaves either the old file or the new one;
// - a file another program changed since `expected` is never overwritten: the swap hands the old file back, it is compared
//   once more, and swapped back if it isn't the one we knew (no gap between check and write);
// - links are followed (the link stays a link), permissions, owner, ACL and extended attributes (Finder tags) are kept;
// - a read-only file is refused although its folder would allow a rename;
// - what a rename would break (hard links, a folder we can't write to, a file of another owner) is written in place, with
//   a copy of the old contents kept in `backupDir` until the write is known to be good.
#include <QByteArray>
#include <QString>
#include <QStringList>

#include <functional>

class QIODevice;

namespace SafeSave
{

struct Stamp {   // which version of a file this is
    bool exists = false;
    quint64 device = 0, inode = 0;
    qint64 size = 0, mtimeNs = 0;
    bool operator==(const Stamp &) const = default;
};

enum class Result {
    Ok,
    Conflict,   // changed, created or deleted by someone else since `expected`: nothing was written
    Failed,     // `reason` says why; the old file is intact (or restored)
};

struct Outcome {
    Result result = Result::Failed;
    int error = 0;          // errno, 0 = none
    QString reason;         // a sentence for an alert
    Stamp stamp;            // Ok: the file as it is now
    QString backup;         // in-place write that failed and couldn't be undone: where the old contents are (`reason` says so)
    explicit operator bool() const { return result == Result::Ok; }
};

using Producer = std::function<bool(QIODevice &)>;   // writes the new contents; false = failed

Stamp stamp(const QString &path);                    // of what `path` leads to
QString resolve(const QString &path);                // the file behind links, also when it doesn't exist (dangling link)
bool writable(const QString &path);                  // may this existing file be changed? (permissions, read-only mounts)
QString reasonFor(int error, const QString &path);

// Files whose in-place write was cut off by a crash or the power get the contents they were to have (at an app's start). Which ones
QStringList finishInterrupted(const QString &backupDir);

// Another name or folder for a file; `path` may be a link, then the link moves. It never takes the place of anything that is there
// (checked by the kernel in the same step) and never copies. Conflict: the file has gone. Failed: nothing happened.
Outcome move(const QString &path, const QString &to);

Outcome write(const QString &path, const Producer &produce, const Stamp &expected, const QString &backupDir);
Outcome write(const QString &path, const QByteArray &data, const Stamp &expected, const QString &backupDir);

}
