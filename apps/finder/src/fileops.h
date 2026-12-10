#pragma once
#include <QObject>
#include <QQmlEngine>
#include <QUrl>
#include <QVariantMap>

class KJob;

// Finder's file operations, all through KIO jobs (IDEA.md 6.1): open with the default app, rename, move to
// Trash, empty Trash, new folder, copy/paste through the clipboard (text/uri-list), drag and drop (move on the same
// volume, copy across volumes; Option copies, Command moves), Get Info data and folder sizes.
class FileOps : public QObject
{
    Q_OBJECT
    QML_ELEMENT
    QML_SINGLETON
    Q_PROPERTY(int busy READ busy NOTIFY busyChanged)
    Q_PROPERTY(bool trashFull READ trashFull NOTIFY trashChanged)
    Q_PROPERTY(bool canPaste READ canPaste NOTIFY clipboardChanged)

public:
    explicit FileOps(QObject *parent = nullptr);

    int busy() const { return m_busy; }
    bool trashFull() const;
    bool canPaste() const;

    // Files open in their default app (KIO OpenUrlJob); "applications:/<id>" launches the app.
    Q_INVOKABLE void open(const QString &url);
    // Returns the destination URL ("" if the name is invalid, unchanged or taken).
    Q_INVOKABLE QString rename(const QString &url, const QString &newName);
    Q_INVOKABLE void trash(const QStringList &urls);
    Q_INVOKABLE void emptyTrash();
    // Creates the first free "untitled folder" in `dir`; returns its URL (the view selects it and starts a rename).
    Q_INVOKABLE QString newFolder(const QString &dir, const QStringList &existingNames);
    Q_INVOKABLE void copy(const QStringList &urls);
    // Pastes the clipboard's URLs into `dir`; same-folder copies get "name copy" names. move = Cmd+Option+V.
    Q_INVOKABLE void paste(const QString &dir, const QStringList &existingNames, bool move = false);
    // Drag and drop into `dir`. modifiers: Qt.KeyboardModifiers of the drop.
    Q_INVOKABLE void drop(const QStringList &urls, const QString &dir, int modifiers);
    // Get Info: {name, kind, bytes, sizeText, where, created, modified, mime, isDir, locked, iconName, ...}
    Q_INVOKABLE QVariantMap info(const QString &url) const;
    Q_INVOKABLE void folderSize(const QString &url);   // -> folderSizeReady
    // "123 items, 45.6 GB available" (status bar)
    Q_INVOKABLE QString availableText(const QString &url) const;
    Q_INVOKABLE bool exists(const QString &url) const;
    // Title / path-bar text for a location (FinderUtil::displayName)
    Q_INVOKABLE QString displayName(const QString &url) const;
    // Path bar crumbs, root first: [{url, name, isHome}]
    Q_INVOKABLE QVariantList pathChain(const QString &url) const;
    // Go to Folder completions for what's typed so far: up to `limit` absolute paths of matching folders/files
    Q_INVOKABLE QStringList completions(const QString &text, const QString &cwd, int limit = 8) const;
    // Go to Folder target URL ("" if it doesn't exist)
    Q_INVOKABLE QString resolve(const QString &text, const QString &cwd) const;
    Q_INVOKABLE QString parentUrl(const QString &url) const;
    // Quick Look (Space): toggles shelf-quicklook's panel on `urls`, starting at `index` (async D-Bus call;
    // org.shelf.QuickLook1 is D-Bus activated)
    Q_INVOKABLE void quickLook(const QStringList &urls, int index);
    // Finder tags, stored like KDE/Baloo do (xattr user.xdg.tags, comma separated) so tags:/ lists them.
    Q_INVOKABLE QStringList tags(const QString &url) const;
    Q_INVOKABLE void setTag(const QStringList &urls, const QString &tag, bool on);

    // move (true) or copy for a drop of `src` into `destDir` (macOS rules, see class comment); public for tests
    static bool dropMoves(const QUrl &src, const QUrl &destDir, int modifiers);

Q_SIGNALS:
    void busyChanged();
    void trashChanged();
    void clipboardChanged();
    void failed(const QString &message);
    void folderSizeReady(const QString &url, qint64 bytes, qint64 files);
    void tagsChanged();
    void finished(const QString &what, const QString &url);   // "rename" | "mkdir" | "trash" | "copy" | "move"

private:
    void track(KJob *job, const QString &what, const QString &url);
    int m_busy = 0;
};
