#pragma once
#include <QObject>
#include <QQmlEngine>
#include <QStringList>

#include <functional>

class QQuickWindow;

// The app menu's "About <app>" panel (about/AboutPanel.qml): icon, name, version, copyright. Version and licence come
// from what is installed: the package that owns the app's desktop file (pacman), `flatpak info`, the AppImage key,
// and the AppStream metainfo for the developer's name. What isn't known stays empty and isn't shown.
class AppInfo : public QObject
{
    Q_OBJECT
    QML_ELEMENT
    QML_SINGLETON
    Q_PROPERTY(bool open READ isOpen NOTIFY changed)
    Q_PROPERTY(QString name READ name NOTIFY changed)
    Q_PROPERTY(QString icon READ icon NOTIFY changed)
    Q_PROPERTY(QString version READ version NOTIFY changed)       // "0.1.0 (r915.4059de2)", "1.25.1b"
    Q_PROPERTY(QString developer READ developer NOTIFY changed)
    Q_PROPERTY(QString license READ license NOTIFY changed)       // SPDX id(s)
    Q_PROPERTY(QString copyright READ copyright NOTIFY changed)   // Shelf's own apps only

public:
    explicit AppInfo(QObject *parent = nullptr) : QObject(parent) {}
    bool isOpen() const { return m_open; }
    QString name() const { return m_name; }
    QString icon() const { return m_icon; }
    QString version() const { return m_facts.version; }
    QString developer() const { return m_facts.developer; }
    QString license() const { return m_facts.license; }
    QString copyright() const { return m_copyright; }

    // desktopFile: the app's .desktop path ("" = unknown); appId: its window's app id
    Q_INVOKABLE void show(const QString &appId, const QString &desktopFile, const QString &name, const QString &icon);
    Q_INVOKABLE void close();
    // the same drop shadow as Shelf's app windows (the panel is an ordinary window, not a layer surface)
    Q_INVOKABLE void addShadow(QQuickWindow *w);

    struct Facts {
        QString version, developer, license;
        bool operator==(const Facts &) const = default;
    };
    static QString displayVersion(const QString &packageVersion);   // "1:2.0-3" -> "2.0"
    static Facts parsePacman(const QString &qi);          // `pacman -Qi`
    static Facts parseFlatpak(const QString &info);       // `flatpak info`
    static Facts parseMetainfo(const QByteArray &xml);    // AppStream
    static QString desktopKey(const QString &file, const QString &key);   // from [Desktop Entry]
    static QStringList metainfoCandidates(const QString &desktopFile);

Q_SIGNALS:
    void changed();
    void shown();   // also when it was open already: come to the front

private:
    void run(const QString &program, const QStringList &args, std::function<void(const QString &out)> done);
    void merge(const Facts &f);   // fills what is still empty
    void askPacman(const QString &file);

    bool m_open = false;
    int m_generation = 0;   // answers for an app shown earlier are dropped
    QString m_name, m_icon, m_copyright;
    Facts m_facts;
};
