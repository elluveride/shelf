#pragma once
#include <functional>
#include <QHash>
#include <QMap>
#include <QPointer>
#include <QObject>
#include <QPoint>
#include <QPointer>
#include <QQmlEngine>
#include <QRectF>
#include <QSet>
#include <QUrl>
#include <QVariantMap>
#include <memory>

#include <KJob>
namespace KIO { class CopyJob; }
class ReplaceJournal;
class UndoLink;

// Finder's file operations, all through KIO jobs (IDEA.md 6.1): open with the default app, rename, move to
// Trash, empty Trash, new folder, copy/paste through the clipboard (text/uri-list), drag and drop (move on the same
// volume, copy across volumes; Option copies, Command moves), Get Info data and folder sizes.
class QMimeData;
class PhoneState;
class FileOps : public QObject
{
    Q_OBJECT
    QML_ELEMENT
    QML_SINGLETON
    // Files dragged from Finder to the desktop or back: Qt proposes Copy for every drag that comes from another process, so
    // Shelf's own drags say in their data whether they move. `dragging` = this process has a drag of its own running, whose
    // proposed action follows the Option key.
    Q_PROPERTY(bool dragging MEMBER m_dragging NOTIFY draggingChanged)
    Q_PROPERTY(int busy READ busy NOTIFY busyChanged)
    Q_PROPERTY(bool trashFull READ trashFull NOTIFY trashChanged)
    Q_PROPERTY(bool canPaste READ canPaste NOTIFY clipboardChanged)
    Q_PROPERTY(QString phone READ phone NOTIFY phoneChanged)   // the connected phone that takes files, "" = none
    // Edit > Undo: "Undo Move to Trash", "Undo Rename", ... ("" = nothing to undo)
    Q_PROPERTY(QString undoText READ undoText NOTIFY undoChanged)
    Q_PROPERTY(QString redoText READ redoText NOTIFY undoChanged)   // "Redo Rename"; a new command empties it

public:
    explicit FileOps(QObject *parent = nullptr);

    int busy() const { return m_busy; }
    bool trashFull() const;
    bool canPaste() const;
    QString undoText() const;
    QString redoText() const;

    // Files open in their default app (KIO OpenUrlJob); "applications:/<id>" launches the app.
    Q_INVOKABLE void open(const QString &url);
    // Recents (recentlyused:/files reads the XBEL history): files opened from Finder are added like macOS does
    static void noteRecent(const QUrl &url, const QString &appDesktopName = {});
    // Returns the destination URL ("" if the name is invalid, unchanged or taken).
    Q_INVOKABLE QString rename(const QString &url, const QString &newName);
    // File > Rename Items: urls[i] becomes names[i], all of them or none; never over another file. "" or why not.
    Q_INVOKABLE QString batchRename(const QStringList &urls, const QStringList &names);
    Q_INVOKABLE QStringList batchNames(const QStringList &names, const QVariantList &folders, const QVariantMap &options) const;
    // File > New Folder with Selection: the items move into a new folder beside them; returns its URL
    Q_INVOKABLE QString newFolderWith(const QStringList &urls, const QString &dir);
    // File > Make Alias: "x alias" beside each item; returns the new URLs
    Q_INVOKABLE QStringList makeAlias(const QStringList &urls);
    // File > Show Original: where an alias leads ("" = nowhere any more)
    Q_INVOKABLE QString original(const QString &url) const;
    // File > Delete Immediately, once the user has said yes: there is no way back
    Q_INVOKABLE void deleteNow(const QStringList &urls);
    // what several items take up together -> folderSizeReady(key, ...)
    Q_INVOKABLE void sizeOfAll(const QStringList &urls, const QString &key);
    Q_INVOKABLE void trash(const QStringList &urls);
    Q_INVOKABLE void emptyTrash();
    // Creates the first free "untitled folder" in `dir`; returns its URL (the view selects it and starts a rename).
    Q_INVOKABLE QString newFolder(const QString &dir, const QStringList &existingNames);
    Q_INVOKABLE void copy(const QStringList &urls);
    // Pastes the clipboard's URLs into `dir`; same-folder copies get "name copy" names. move = Cmd+Option+V.
    Q_INVOKABLE void paste(const QString &dir, const QStringList &existingNames, bool move = false);
    // Drag and drop into `dir`. modifiers: Qt.KeyboardModifiers of the drop.
    Q_INVOKABLE QVariantMap dragData(const QStringList &urls) const;                        // for Drag.mimeData
    Q_INVOKABLE QStringList dropUrls(const QList<QUrl> &urls, const QString &own) const;    // drop.urls, drop.getDataAsString("application/x-shelf-files")
    Q_INVOKABLE bool dropCopies(int proposedAction, const QStringList &formats) const;
    // the last drag move once more: Qt looks for drop areas only when the pointer moves, and a folder that sprang open
    // under a resting pointer has new ones
    Q_INVOKABLE void repeatDragMove();
    Q_INVOKABLE void drop(const QStringList &urls, const QString &dir, int modifiers);
    // File > Duplicate (Cmd+D): "name copy.ext" next to each item; returns the new URLs.
    Q_INVOKABLE QStringList duplicate(const QStringList &urls, const QStringList &existingNames);
    // Edit > Undo (Cmd+Z): reverts the last trash/rename/new folder/copy/move/duplicate Finder did (macOS puts
    // undone copies and new folders in the Trash rather than deleting them).
    // Edit > Redo (Shift+Cmd+Z): does it again; copies and new folders come back out of the Trash. Neither ever overwrites:
    // a name that is taken by now asks like any copy does. What couldn't be done stays to be undone (or done) again, until
    // the user leaves it as it is in the alert that says why (askUser "undo" / "redo"): it must not block what came before.
    // One at a time: a second Cmd+Z waits for the first.
    // What the user did last is what was STARTED last. While that is still at work (a long copy, an alert that is open), Undo
    // waits for exactly that command, however often the keys are pressed; if it has done nothing in the end, or something new
    // was started meanwhile, the keys do nothing. They never go on to the command before it.
    Q_INVOKABLE void undo();
    Q_INVOKABLE void redo();
    // Trash > Put Back: returns trash:/ items to where they were deleted from.
    Q_INVOKABLE void putBack(const QStringList &trashUrls);
    // Option+Cmd+C: the items' paths as text, one per line.
    Q_INVOKABLE void copyPaths(const QStringList &urls);
    // Ask Jarvis (IDEA.md 7.3): hand the local files to the Jarvis app, attached to a new question; reading them
    // marks that conversation as holding outside content. Returns false when nothing local was selected.
    Q_INVOKABLE bool askJarvis(const QStringList &urls);
    // Send to <phone> (docs/phone.md): the phone asks its person first; progress is in the app Phone and a notification
    QString phone() const;
    void setPhone(PhoneState *phone);   // only Finder itself: the service takes files from nobody else
    Q_INVOKABLE void sendToPhone(const QStringList &urls);
    // File > Compress: one item -> "name.zip", several -> "Archive.zip" (next to them, first free name);
    // returns the archive URL. Runs on a worker thread; finished("compress", url) when written.
    Q_INVOKABLE QString compress(const QStringList &urls, const QString &dir);
    // Opening an archive (zip, tar.*, 7z) extracts it into a folder beside it, like Archive Utility.
    Q_INVOKABLE bool isArchive(const QString &mime) const;
    Q_INVOKABLE QString extract(const QString &url);
    // Open With: the apps that handle `mime`, default first: [{id, name, icon, isDefault}]
    Q_INVOKABLE QVariantList openWithApps(const QString &mime) const;
    Q_INVOKABLE void openWith(const QStringList &urls, const QString &appId);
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
    Q_INVOKABLE void hideQuickLook();
    // a server address as typed -> url to open, "" = none (FinderUtil::serverUrl)
    Q_INVOKABLE QString serverUrl(const QString &text) const;
    // Where the Quick Look panel zooms out of and back into: the previewed item's icon, in window coordinates
    // (empty = not on screen: the panel fades). Drawn by the compositor, org.shelf.Glass.SetZoomSource.
    Q_INVOKABLE void quickLookFrom(const QRectF &icon);
    // Finder tags, stored like KDE/Baloo do (xattr user.xdg.tags, comma separated) so tags:/ lists them.
    Q_INVOKABLE QStringList tags(const QString &url) const;
    Q_INVOKABLE void setTag(const QStringList &urls, const QString &tag, bool on);
    // Get Info: Locked (no write permission for anyone) and Comments (xattr user.xdg.comment, Baloo's key)
    Q_INVOKABLE bool setLocked(const QString &url, bool locked);
    Q_INVOKABLE QString comment(const QString &url) const;
    Q_INVOKABLE void setComment(const QString &url, const QString &text);
    // A KIO job's question (src/jobui.cpp) answered from the alert QML shows for askUser(): `choice` is one of the
    // prompt's button ids; applyToAll repeats the choice for the rest of that job without asking again.
    Q_INVOKABLE void answer(int id, const QString &choice, bool applyToAll = false);

    // Called once at the start: items a Finder that was ended in the middle of a "Replace" left in the Trash go back.
    Q_INVOKABLE void recoverInterrupted();
    Q_INVOKABLE void stay() { m_quitLater = false; }   // a new window while Finder was only waiting to quit

    // move (true) or copy for a drop of `src` into `destDir` (macOS rules, see class comment); public for tests
    static bool dropMoves(const QUrl &src, const QUrl &destDir, int modifiers);
    void setPeer(const QString &service);   // the desktop, which has a list of its own (apps/common/undolink.h)
    int undoDepth() const { return int(m_undo.size()); }   // tests
    void setArchiveTool(const QString &program) { m_archiveTool = program; }   // tests; empty = Finder's own simple version
    // archive base name rules, public for tests: "a.tar.gz" -> "a", "b.zip" -> "b"
    static QString archiveStem(const QString &fileName);

Q_SIGNALS:
    void busyChanged();
    void trashChanged();
    void clipboardChanged();
    void phoneChanged();
    void quickLookMoved(const QString &uri);      // the panel shows another item (its arrow keys)
    void quickLookVisible(bool visible);
    void failed(const QString &message);
    void folderSizeReady(const QString &url, qint64 bytes, qint64 files);
    void tagsChanged();
    void finished(const QString &what, const QString &url);   // "rename" | "mkdir" | "trash" | "copy" | "move" | ...
    void undoChanged();
    void draggingChanged();
    void quitDelayed();       // Quit was asked for, but something is still being copied: it follows by itself
    // A question for the user ({id, kind, title, info, icon, buttons: [{id, text, default, cancel}], applyToAll});
    // QML shows a Golden Gate alert and calls answer(). kind: conflict | skip | delete | message | ssl
    void askUser(const QVariantMap &prompt);

public:
    // One undoable command: what it did as (before, after) URL pairs.
    struct UndoOp {
        enum Kind { Trash, Rename, Mkdir, Copy, Move, BatchRename };
        Kind kind;
        QString label;
        QList<QPair<QUrl, QUrl>> pairs;
        QStringList made;     // folders made for it (New Folder with Selection, or one that was gone): undoing removes them once empty
        QStringList merged;  // moved folders that went into others of their name: empty ones among them are in no pair
        int pending = 0;   // jobs still running for this command
        qint64 seq = 0;              // when it was given (UndoLink::now()); the lists are in this order
        qint64 undone = 0;           // in the list to redo: when it was undone
        bool final = false;          // Delete Immediately, Empty Trash: there is no way back, and nothing before it is undone instead
        QList<std::shared_ptr<UndoOp>> redo;   // what could be redone when it was given: again so if it does nothing
        int command = 0, steps = 0;
        std::function<void(bool undo)> apply;  // no files moved (tags): this does it
        QStringList twice;           // a move that stopped halfway: what is there and still where it was, too
        QHash<QUrl, QUrl> inTrash;   // undone copies and new folders: where each went, for Redo
        int stops = 0;               // how often its Undo was stopped
        bool again = false;          // done by Redo: the other commands to redo stay
        QList<QPair<QString, QString>> replaced;   // what "Replace" put in the Trash: (where it was, where it is now)
    };

public:
    // for FinderAskUser/FinderOpenWith (src/jobui.h): ask the user about `job` (may be null); `reply` gets the
    // chosen button id. A remembered Apply to All choice for the same job and kind answers at once.
    using Reply = std::function<void(const QString &choice, bool applyToAll)>;
    void ask(KJob *job, const QString &kind, QVariantMap prompt, Reply reply);
    void noApplication(const QString &name);
    // "Replace" / "Merge" in the conflict alert: moves what is in the way at `dest` (local) to the Trash before `job` goes on,
    // so nothing is ever overwritten. merge: `src` and `dest` are folders; only the items both have (and that aren't
    // folders in both) make room. done(false): something couldn't be moved, the job must stop. Whatever the job then
    // doesn't replace (Stop, an error, no space left) is put back when it ends.
    bool merges(KJob *job, const QUrl &src) const;   // a folder inside one the user already chose to merge
    void makeRoom(KJob *job, const QUrl &src, const QUrl &dest, bool merge, std::function<void(bool ok)> done);
    // Attaches Finder's alerts to a job: called for every job FileOps starts; public for the portal's views
    static void attachUi(KJob *job, FileOps *ops);

private Q_SLOTS:
    void onQuickLookCurrent(const QString &uri, int) { Q_EMIT quickLookMoved(uri); }

protected:
    bool eventFilter(QObject *o, QEvent *e) override;

private:
    bool m_dragging = false, m_repeating = false;
    struct { QPointer<QObject> window; QPoint pos; Qt::DropActions actions; const QMimeData *data = nullptr; Qt::KeyboardModifiers modifiers; } m_drag;
    struct Pending {
        QPointer<KJob> job;
        QString kind;
        Reply reply;
    };
    QHash<int, Pending> m_pending;
    QHash<KJob *, QHash<QString, QString>> m_applyAll;   // job -> kind -> remembered choice
    int m_nextPrompt = 1;
    void track(KJob *job, const QString &what, const QString &url);
    // records the top-level (from, to) pairs a copy/move/trash job reports into `op`; pushed once all its jobs end
    void record(KIO::CopyJob *job, const std::shared_ptr<UndoOp> &op);
    void push(const std::shared_ptr<UndoOp> &op);
    void begin(const std::shared_ptr<UndoOp> &op);              // it is what the user did last from now on
    void end(const std::shared_ptr<UndoOp> &op, bool did);      // push() does it for commands that did something
    void insert(const std::shared_ptr<UndoOp> &op);
    std::shared_ptr<UndoOp> latest() const;                     // running or done
    void takeSteps();
    void stepHere(bool undo);
    void dropOlder(qint64 wall);
    void changed();
    void peerChanged();
    void halfMoved(UndoOp &op);
    QList<std::shared_ptr<UndoOp>> m_running;
    std::shared_ptr<UndoOp> m_waitsFor;    // Cmd+Z was pressed while it was at work
    UndoLink *m_link = nullptr;
    qint64 m_began = 0, m_wall = 0, m_peerBegan = 0;
    int m_steps = 0;
    KJob *transfer(const QList<QUrl> &items, const QUrl &dest, bool move, const std::shared_ptr<UndoOp> &op, const QString &what, const QString &url,
                   const std::function<void(KJob *)> &ended = {});
    void remember(KJob *job, const QString &kind, const QString &choice);   // "Apply to All"
    bool archiveUtility(const QStringList &args, const QString &what, const QString &undo);
    QString m_archiveTool;   // null = the installed one
    // a running job's items in the Trash, and the source folders it merges into existing ones
    struct Aside {
        QList<QPair<QString, QString>> replaced;
        QSet<QUrl> merged;
        QList<std::shared_ptr<ReplaceJournal>> journals;
    };
    QHash<KJob *, Aside> m_aside;
    QList<QPair<QString, QString>> settle(KJob *job, QStringList *returned = nullptr);   // the job ended: puts back what it didn't replace (`returned`), returns the rest
    void putBackReplaced(const QList<QPair<QString, QString>> &replaced);
    std::shared_ptr<UndoOp> newOp(UndoOp::Kind kind, const QString &label, int jobs);
    QList<std::shared_ptr<UndoOp>> m_undo, m_redo;
    QList<bool> m_waiting;    // Cmd+Z (true) and Shift+Cmd+Z pressed while one was still at work
    bool m_stepping = false;
    int m_commands = 0;       // counts new commands: one given while something was being undone empties Redo too
    void step(bool undo);
    void stepUndo(const std::shared_ptr<UndoOp> &op);
    void stepRedo(const std::shared_ptr<UndoOp> &op);
    void stepped(bool complete);
    void noteStep(KJob *job);
    void unfinished(const std::shared_ptr<UndoOp> &rest, bool undo);
    QPointer<KJob> m_stepJob;            // the running Undo's or Redo's
    QString m_stepWhy;                   // why it couldn't be done
    bool m_stepStopped = false;          // the user pressed Stop
    std::shared_ptr<UndoOp> m_asking;    // the command whose alert is open
    struct Moves {
        struct Item { int pair; QUrl from, to; };   // pair: which of the command's
        std::shared_ptr<UndoOp> op;
        QList<Item> list;
        qsizetype next = 0;
        bool stopped = false;       // "Stop": the rest stays where it is
        QMap<int, QUrl> landed;     // pair -> where it went
        QList<int> stayed;          // couldn't be moved
        QStringList gone;           // names: no longer there at all
        QStringList made;           // folders that had to be made for them
        QList<QPair<QString, QString>> replaced;
        std::function<void(const Moves &)> done;
    };
    void moveNext(const std::shared_ptr<Moves> &m);
    QList<QPair<QString, QString>> giveBack(const QList<QPair<QString, QString>> &replaced, bool all);
    void leaveWhenDone();
    int m_busy = 0;
    PhoneState *m_phone = nullptr;
    int m_tools = 0;          // of these, Archive Utility's: they go on without Finder
    bool m_quitLater = false;
};
