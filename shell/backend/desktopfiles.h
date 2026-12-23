#pragma once
#include <QObject>
#include <QQmlEngine>
#include <QStringList>

// File operations behind the desktop's icons (IDEA.md 5.13). The list itself is a FolderStack on ~/Desktop; drops move
// or copy with mv/cp in the background, which never replace an existing file.
class DesktopFiles : public QObject
{
    Q_OBJECT
    QML_ELEMENT
    QML_SINGLETON
public:
    explicit DesktopFiles(QObject *parent = nullptr);
    DesktopFiles(const QString &dir, QObject *parent);   // tests
    static DesktopFiles *create(QQmlEngine *, QJSEngine *);

    Q_INVOKABLE QString newFolder();                                   // "untitled folder[ 2]"; returns its path
    Q_INVOKABLE bool rename(const QString &path, const QString &name);   // false: invalid or taken
    // files dropped on the desktop: moved (macOS on one volume), or copied with Option held
    Q_INVOKABLE void bring(const QStringList &urls, bool copy);
    Q_INVOKABLE void quickLook(const QStringList &urls, int index) const;
    Q_INVOKABLE void getInfo(const QStringList &urls) const;
    // Desktop shortcut menu (MenuPopup "desk:<verb>") -> DesktopIcons.qml
    Q_INVOKABLE void menuAction(const QString &verb) { Q_EMIT action(verb); }

    static QStringList bringCommand(const QStringList &urls, bool copy, const QString &dir);   // {} = nothing to do

Q_SIGNALS:
    void action(const QString &verb);
    void brought(bool ok);

private:
    QString m_dir;
};
