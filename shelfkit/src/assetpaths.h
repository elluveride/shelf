#pragma once
#include "shelfkit_export.h"
#include <QColor>
#include <QObject>
#include <QQmlEngine>
#include <QString>
#include <QUrl>
#include <QVariantList>

// Resolves files from the owner's local Apple asset pack (IDEA.md 4.1), then Shelf's own (shell/backend/ownart.h,
// tools/placeholders.py), so a missing pack never breaks the UI. Exposed to QML as the `AssetPaths` singleton.
class SHELFKIT_EXPORT AssetPaths : public QObject
{
    Q_OBJECT
    QML_ELEMENT
    QML_SINGLETON
    Q_PROPERTY(QString packRoot READ packRoot CONSTANT)
    Q_PROPERTY(bool packPresent READ packPresent CONSTANT)
    Q_PROPERTY(int iconRevision READ iconRevision NOTIFY iconsChanged)

public:
    explicit AssetPaths(QObject *parent = nullptr);

    QString packRoot() const { return m_root; }
    static QString packDir();           // for code off the GUI thread: no object needed
    static QString placeholdersDir();
    bool packPresent() const;

    // image://symbol URL for an SF Symbol name, recoloured.
    Q_INVOKABLE QUrl symbol(const QString &name, const QColor &color = Qt::black) const;
    // multicolour stand-ins: accentColor / accent2Color layers in accent / accent2 (e.g. yellow sun, blue rain)
    Q_INVOKABLE QUrl symbolPalette(const QString &name, const QColor &color, const QColor &accent, const QColor &accent2) const;
    // Branding image such as the menu-bar logo; empty URL if absent (callers draw the SF Pro U+F8FF glyph instead).
    Q_INVOKABLE QUrl branding(const QString &name) const;
    // Desktop wallpaper: asset pack (first frame) or placeholder.
    Q_INVOKABLE QUrl wallpaper(const QString &name, bool dark) const;
    // Every wallpaper set System Settings can offer: [{name, title, dynamic (light+dark frames), light, dark}],
    // asset-pack sets sorted by title, then the FOSS placeholder (name "golden-gate") when the pack has none.
    Q_INVOKABLE QVariantList wallpapers() const;
    // Wallpaper Engine (enginewallpapers.h): {steam, player, installed, windowsOnly, wallpapers: like above plus `type` and
    // `problem`}. Reads the Steam folders each time.
    Q_INVOKABLE QVariantMap engineWallpapers() const;
    // Icons (icons.h). `icon`: an app, folder or place by icon name; the URL changes when icons arrive or change on
    // disk, so what is on screen reloads. `docIcon`: the document icon of a file; files that look alike share one URL.
    Q_INVOKABLE QUrl icon(const QString &name, bool dark = false, bool fullCell = false, bool glass = false) const;
    Q_INVOKABLE QUrl docIcon(const QString &fileName, const QString &mime = {}, bool label = true) const;
    // the same document icon as a name for AppIcon (menus, lists that mix apps and files)
    Q_INVOKABLE QString docIconName(const QString &fileName, const QString &mime = {}) const;
    Q_INVOKABLE QString folderIcon(const QString &path, const QString &iconName = {}) const;
    Q_INVOKABLE QString appIcon(const QString &desktopId, const QString &iconName = {}) const;
    Q_INVOKABLE QString desktopFileIcon(const QString &path) const;
    Q_INVOKABLE bool hasIcon(const QString &name) const;    // false: only a letter could be drawn
    int iconRevision() const;
    // Not an asset, but shared by every Shelf app's frameless chrome (WindowDragArea): Settings > Desktop & Dock >
    // "Window title bar double-click action", i.e. kwinrc [Windows] TitlebarDoubleClickCommand, so client-side title
    // bars do what KWin's server-side ones do. "zoom" (Maximize, KWin's default) | "minimize" | "none".
    Q_INVOKABLE QString titlebarDoubleClick() const;
    // Sound file for a Shelf sound id (pack sound theme, then placeholder).
    Q_INVOKABLE QUrl sound(const QString &id) const;

Q_SIGNALS:
    void iconsChanged();

private:
    QString m_root;
    QString m_placeholders;
};
