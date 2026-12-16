#pragma once
#include <QObject>
#include <QQmlEngine>
#include <QVariantList>

// Sidebar "Locations" volumes: the system disk (always) plus mounted extra drives and plugged-in removable drives
// from Solid (UDisks2 on a real system; WSL has none). Each entry: {title, url, symbol, ejectable, udi, mounted};
// an unmounted removable drive has url "" until mount() (clicking it) mounts it, like macOS auto-mounting.
class Places : public QObject
{
    Q_OBJECT
    QML_ELEMENT
    QML_SINGLETON
    Q_PROPERTY(QVariantList volumes READ volumes NOTIFY volumesChanged)
    Q_PROPERTY(QString home READ home CONSTANT)
    Q_PROPERTY(QString userName READ userName CONSTANT)
    // Network location: network:/ where kio-extras has that worker, else remote:/ ("" = neither: hidden)
    Q_PROPERTY(QString networkUrl READ networkUrl CONSTANT)

public:
    explicit Places(QObject *parent = nullptr);
    QVariantList volumes() const { return m_volumes; }
    QString home() const;
    QString userName() const;
    // XDG user folders: "desktop" | "documents" | "downloads" | "music" | "pictures" | "videos" | "public"
    Q_INVOKABLE QString folder(const QString &which) const;
    // SF Symbol stand-in drawn on a folder icon for well-known folders (Desktop, Documents, ...); "" otherwise
    Q_INVOKABLE QString folderGlyph(const QString &path) const;
    Q_INVOKABLE void eject(const QString &udi);
    Q_INVOKABLE void mount(const QString &udi);
    QString networkUrl() const;

Q_SIGNALS:
    void volumesChanged();
    void mounted(const QString &udi, const QString &url);
    void mountFailed(const QString &message);

private:
    void refresh();
    QVariantList m_volumes;
    QStringList m_watched;
};
