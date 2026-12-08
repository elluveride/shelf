#pragma once
#include <QObject>
#include <QQmlEngine>
#include <QVariantList>

// Sidebar "Locations" volumes: the system disk (always) plus mounted removable/extra drives from Solid
// (UDisks2 on a real system; WSL has none). Each entry: {title, url, symbol, ejectable, udi}.
class Places : public QObject
{
    Q_OBJECT
    QML_ELEMENT
    QML_SINGLETON
    Q_PROPERTY(QVariantList volumes READ volumes NOTIFY volumesChanged)
    Q_PROPERTY(QString home READ home CONSTANT)
    Q_PROPERTY(QString userName READ userName CONSTANT)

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

Q_SIGNALS:
    void volumesChanged();

private:
    void refresh();
    QVariantList m_volumes;
};
