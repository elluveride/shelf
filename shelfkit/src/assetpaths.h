#pragma once
#include <QObject>
#include <QQmlEngine>
#include <QString>
#include <QUrl>

// Resolves files from the owner's local Apple asset pack (IDEA.md 4.1) with FOSS fallbacks,
// so a missing pack never breaks the UI. Exposed to QML as the `AssetPaths` singleton.
class AssetPaths : public QObject
{
    Q_OBJECT
    QML_ELEMENT
    QML_SINGLETON
    Q_PROPERTY(QString packRoot READ packRoot CONSTANT)
    Q_PROPERTY(bool packPresent READ packPresent CONSTANT)

public:
    explicit AssetPaths(QObject *parent = nullptr);

    QString packRoot() const { return m_root; }
    bool packPresent() const;

    // SF Symbol SVG for `name` (e.g. "gearshape.fill"); falls back to a freedesktop icon name URL.
    Q_INVOKABLE QUrl symbol(const QString &name) const;
    // Branding image such as the menu-bar logo; empty URL if absent (callers draw a placeholder).
    Q_INVOKABLE QUrl branding(const QString &name) const;

private:
    QString m_root;
};
