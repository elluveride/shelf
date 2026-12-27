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

// What Shelf draws for an app, a folder, a drive or a file (docs/icons.md). Three sources, in this order:
//  1. icon-map.json gives the name another one ("org.kde.dolphin" -> "finder")
//  2. Shelf's own art: a PNG of the icon pack, a tile (symbol or logo on a colour) or a folder with a symbol
//  3. the app's icon from its icon theme, fitted to the macOS icon shape with a background taken from its colours
// An app without any icon gets a coloured tile with its first letter. All functions are thread safe.
class SHELFKIT_EXPORT Icons
{
public:
    enum class Source { Pack, Tile, Folder, Theme, Letter };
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
    static QImage render(const QString &name, int px, bool dark = false, bool fullCell = false);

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
    QFileSystemWatcher *m_watch;
    QTimer *m_settle;
    int m_revision = 0;
};

} // namespace ShelfKit
