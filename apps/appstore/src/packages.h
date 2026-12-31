// Arch packages as plain data (IDEA2.0 6.7): versions, dependencies, .SRCINFO, pacman's own list of what is installed. Everything here
// only reads text: a PKGBUILD is a shell script and is never sourced, not even for its version.
#pragma once

#include <QHash>
#include <QList>
#include <QString>
#include <QStringList>

namespace appstore::pkg
{

int compareVersions(const QString &a, const QString &b);      // like pacman's vercmp: <0, 0, >0
bool validName(const QString &name);                          // of a package; anything else never reaches a command line or a URL
bool isVcs(const QString &name);                              // foo-git: the version in the AUR says nothing about what is new

struct Dep {
    QString name, op, version;                                // foo >= 1.2
    bool valid = false;
};
Dep parseDep(const QString &text);
// `provides` as in a package: "foo", "libfoo.so=1-64"
bool satisfies(const QString &name, const QString &version, const QStringList &provides, const Dep &dep);

struct Package {
    QString name, version, arch;
    QStringList depends, provides, conflicts;
};
// <dir>/local/*/desc, what pacman has installed
QHash<QString, Package> readInstalled(const QString &dbDir);
bool installedSatisfies(const QHash<QString, Package> &installed, const QString &dep);
// Installed packages that can't stay beside `fresh` (one of the two names the other as a conflict)
QStringList conflictsWith(const QList<Package> &fresh, const QHash<QString, Package> &installed);
Package parsePkginfo(const QString &text);                    // .PKGINFO of a finished package

struct Srcinfo {
    QString base, version;
    QStringList arch, sources, keys;
    QStringList buildDepends;                                 // depends + makedepends: there before the build. Tests aren't run
    QList<Package> packages;                                  // `depends` = there when it is installed
    const Package *find(const QString &name) const;
};
Srcinfo parseSrcinfo(const QString &text, const QString &arch);

struct RepoPackage {
    QString name, repo, version, description;
};
QList<RepoPackage> parseSearch(const QString &out);           // pacman -Ss
QHash<QString, QString> parseInfo(const QString &out);        // pacman -Si / -Qi, the first package; folded lines joined

// A line of somebody else's text as it really is: characters that hide or reorder text and long runs of blanks are written out
QString visible(const QString &line);

} // namespace appstore::pkg
