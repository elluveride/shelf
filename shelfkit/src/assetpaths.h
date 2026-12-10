#pragma once
#include "shelfkit_export.h"
#include <QColor>
#include <QObject>
#include <QQmlEngine>
#include <QString>
#include <QUrl>
#include <QVariantList>

// Resolves files from the owner's local Apple asset pack (IDEA.md 4.1), then generated FOSS placeholders
// (tools/placeholders.py), so a missing pack never breaks the UI. Exposed to QML as the `AssetPaths` singleton.
class SHELFKIT_EXPORT AssetPaths : public QObject
{
    Q_OBJECT
    QML_ELEMENT
    QML_SINGLETON
    Q_PROPERTY(QString packRoot READ packRoot CONSTANT)
    Q_PROPERTY(bool packPresent READ packPresent CONSTANT)

public:
    explicit AssetPaths(QObject *parent = nullptr);

    QString packRoot() const { return m_root; }
    QString placeholdersRoot() const { return m_placeholders; }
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
    // Local file for a Shelf app icon at roughly `size` px, or empty if neither pack nor placeholder has it.
    QString appIconFile(const QString &name, int size) const;
    // Not an asset, but shared by every Shelf app's frameless chrome (WindowDragArea): Settings > Desktop & Dock >
    // "Window title bar double-click action", i.e. kwinrc [Windows] TitlebarDoubleClickCommand, so client-side title
    // bars do what KWin's server-side ones do. "zoom" (Maximize, KWin's default) | "minimize" | "none".
    Q_INVOKABLE QString titlebarDoubleClick() const;
    // Sound file for a Shelf sound id (pack sound theme, then placeholder).
    Q_INVOKABLE QUrl sound(const QString &id) const;

private:
    QString m_root;
    QString m_placeholders;
};
