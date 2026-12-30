// App Store catalog: AppStream metadata of the Flatpak remotes (IDEA.md 6.7).
//
// The parser reads the collection XML that flatpak deploys per remote under
// <installation>/appstream/<remote>/<arch>/active/appstream.xml (+ icons/<size>/), keeps installable apps only
// (desktop/console applications with a flatpak bundle) and picks the strings for the current locale. It is a plain
// QXmlStreamReader pass over the ~50 MB Flathub file (about a second), off the GUI thread; libappstream would parse
// the same file into far more than the dozen fields the store shows.
#pragma once

#include <QDateTime>
#include <QHash>
#include <QList>
#include <QSet>
#include <QString>
#include <QStringList>

class QIODevice;

namespace appstore
{

struct Screenshot {
    QString thumbnail;   // the thumbnail closest to the store's carousel width
    QString full;        // the source image
    QString caption;
};

struct CatalogEntry {
    QString id;          // AppStream id == flatpak app id (org.gimp.GIMP)
    QString ref;         // flatpak bundle ref: app/org.gimp.GIMP/x86_64/stable
    QString remote;      // flatpak remote the metadata came from (flathub), or Arch's repository (extra)
    QString package;     // Arch package (plan9port); empty for a Flatpak
    QString launchable;  // its desktop file's id
    QString name;
    QString summary;
    QString description; // AppStream description markup turned into simple rich text (<p>, <ul><li>)
    QString developer;
    QString license;
    QString homepage;
    QString icon;        // local cached icon (largest available), empty when the remote ships none
    QString iconRemote;  // remote icon URL as a fallback
    QStringList categories;
    QStringList keywords;
    QList<Screenshot> screenshots;
    QString version;     // newest release
    QDateTime released;
    QString releaseNotes; // newest release's description (rich text)
    QString brandLight;   // AppStream branding colours (#rrggbb), may be empty
    QString brandDark;
    bool verified = false;
    bool console = false;
};

// Store sections (the sidebar's Create / Work / Play / Develop) and the Categories grid, mapped from freedesktop
// main categories. Section ids are stable strings used by QML and featured.json.
struct CategoryInfo {
    QString id;          // freedesktop category or section id
    QString title;
    QString symbol;      // SF symbol name for the Categories grid
    QString tint;        // token name suffix for the tile colour (appStoreCategoryXxx)
};

class Catalog
{
public:
    // Parse one remote's appstream.xml. iconDir is the directory holding <w>x<h>/ icon folders (may be empty);
    // locale is a POSIX-style name (de_DE) used to pick xml:lang strings, falling back to untranslated text.
    static QList<CatalogEntry> parse(QIODevice *xml, const QString &remote, const QString &iconDir,
                                     const QString &locale = QString());
    static QList<CatalogEntry> parseFile(const QString &path, const QString &remote, const QString &iconDir,
                                         const QString &locale = QString());

    // AppStream description markup -> Qt rich text subset (<p>, <ul>/<ol>, <li>, <em>, <code>)
    static QString descriptionToRichText(const QString &markup);

    // Section/category tables
    static const QList<CategoryInfo> &sections();
    static const QList<CategoryInfo> &categories();
    static bool inSection(const CatalogEntry &e, const QString &section);

    // One appstream source per remote: the newest active appstream.xml among the given installation roots.
    struct Source {
        QString remote;
        QString xml;
        QString iconDir;
        QDateTime modified;
    };
    static QList<Source> findSources(const QStringList &installationRoots, const QString &arch);
    static QString flatpakArch();
    // Arch's repositories: package archlinux-appstream-data, <dir>/xml/extra.xml.gz and <dir>/icons/archlinux-arch-extra/
    static QList<Source> findArchSources(const QString &dir);
    // The same app from two sources has one of these in common
    static QStringList sameAppKeys(const CatalogEntry &e);
    // How well a search matches, 0 best, -1 not at all
    static int rank(const CatalogEntry &e, const QString &text);

    void setEntries(QList<CatalogEntry> entries);
    const QList<CatalogEntry> &entries() const { return m_entries; }
    const CatalogEntry *find(const QString &id) const;
    // Case-insensitive search over name, summary, keywords and id; name matches rank first.
    QList<const CatalogEntry *> search(const QString &text, int limit = 60) const;
    QList<const CatalogEntry *> inCategory(const QString &category, int limit = -1) const;
    int count() const { return int(m_entries.size()); }

private:
    QList<CatalogEntry> m_entries;
    QHash<QString, qsizetype> m_index;
};

} // namespace appstore
