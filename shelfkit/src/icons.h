#pragma once
#include "shelfkit_export.h"

#include <QColor>
#include <QImage>
#include <QObject>
#include <QString>

class QFileSystemWatcher;
class QTimer;

namespace ShelfKit
{

// What Shelf draws for an app, a folder, a drive or a file (docs/icons.md). icon-map.json gives the name another one
// ("org.kde.dolphin" -> "finder"); then these sources, in this order:
//  1. the picture the user chose for it (Settings > Appearance > Customize Icons…)
//  2. the icon set the user chose (an installed icon theme), for what it has
//  3. Shelf's own art: a PNG of the icon pack, a tile (symbol or logo on a colour) or a folder with a symbol
//  4. the app's icon from its icon theme, fitted to the macOS icon shape with a background taken from its colours
// An app without any icon gets a coloured tile with its first letter. All functions are thread safe.
class SHELFKIT_EXPORT Icons
{
public:
    enum class Source { Pack, Tile, Folder, Theme, Letter, Own, Set };
    // Settings > Appearance > Icon & widget style, for the icons of apps. Dark is another picture, not a style: `dark` below
    enum class Style { Chosen, Default, Clear, Tinted };
    struct Look {
        Source source = Source::Letter;
        QString name;        // Shelf name, or the theme icon's name
        QString file;        // pack or theme file
        int pixels = 0;      // width of the source image; 0 = vector
        QString treatment;   // Theme only: kept, masked, extended, tinted
    };

    // The icon name for an application: by desktop id, Icon= name, StartupWMClass.
    static QString forApp(const QString &desktopId, const QString &icon, const QString &wmClass = {});
    // The icon name for a folder: well-known places by path, then the file manager's icon name for it.
    static QImage tintFolder(const QImage &img, const QColor &to);
    static QString forFolder(const QString &path, const QString &iconName = {});
    // The icon a .desktop file shows for itself (a launcher on the desktop or in a folder).
    static QString forDesktopFile(const QString &path);
    static QString canonical(const QString &name);

    static Look look(const QString &name, bool dark = false);
    // `glass`: it lies on the Dock's glass, so Clear and Tinted let that through
    static QImage render(const QString &name, int px, bool dark = false, bool fullCell = false, Style style = Style::Chosen, bool glass = false);
    static Style style();    // the chosen one

    // ---- the user's own pictures, ~/.local/share/shelf/icons: <name>.png as it is, <name>.fit.png fitted to the shape
    enum class Own { No, Fitted, AsIs };
    static Own own(const QString &name);
    static bool setOwn(const QString &name, const QString &png, bool asIs);   // `png` comes from readPicture()
    static void setAsIs(const QString &name, bool asIs);
    static void forgetOwn(const QString &name);
    // Any file of the user's -> a PNG of at most 1024 px. Runs in a process of its own (IconChooser), never here.
    enum class Picture { Fine, Missing, TooBig, Other, Unsafe, Damaged, Empty };
    static Picture readPicture(const QString &file, const QString &png);

    // ---- installed icon themes. These read many folders: not on the thread that draws
    struct Set {
        QString id, title;
    };
    static QList<Set> sets();
    static QStringList namesOf(const QString &set);                        // its app icons
    static QString fileOf(const QString &set, const QString &name);
    static QImage renderFile(const QString &file, int px, bool dark = false);   // fitted to the shape

    struct DocType {
        QString id, symbol, art, sheet;
        QColor tint;
        bool bare = false;   // the art itself, without a sheet
        bool known = false;  // matched by name, extension or MIME type
    };
    static DocType docType(const QString &fileName, const QString &mime = {});
    static QString docLabel(const QString &fileName, const DocType &type);
    // key "<type>/<LABEL>" of image://docicon, shared by all files that look the same
    static QString docKey(const QString &fileName, const QString &mime, bool label);
    static QImage renderDoc(const QString &key, int px);

    // false: an SVG that would take for ever to draw. Ask this before a file of the user's goes to QImageReader or an Image;
    // the contents count, not the name. Reads the file: not on the thread that draws.
    static bool safePicture(const QString &path);

    static void rescan();    // forget what was found on disk (new icons, new packs)
};

// Notices icons that arrive while a process runs: apps installed or removed, an updated icon pack.
class SHELFKIT_EXPORT IconWatcher : public QObject
{
    Q_OBJECT
public:
    static IconWatcher *instance();
    int revision() const { return m_revision; }
    void touch();            // something changed: rescan once things settle
Q_SIGNALS:
    void changed();
private:
    explicit IconWatcher(QObject *parent);
    void follow();
    void followOwn();
    QFileSystemWatcher *m_watch;
    QFileSystemWatcher *m_own;
    QTimer *m_settle;
    int m_revision = 0;
};

} // namespace ShelfKit
