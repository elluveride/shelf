#pragma once
#include <QObject>
#include <QQmlEngine>
#include <QStringList>
#include <QVariantMap>
#include <functional>
#include <memory>

class UndoLink;

// File operations behind the desktop's icons (IDEA.md 5.13). The list itself is a FolderStack on ~/Desktop.
// Rules: an existing file is never replaced without a question, "Replace" puts the old one in the Trash, a copy only gets
// its real name once it is complete, and whatever fails says so in an alert.
class DesktopFiles : public QObject
{
    Q_OBJECT
    QML_ELEMENT
    QML_SINGLETON
    // file name -> { col, row }: where the icons sit (columns counted from the right), ~/.config/shelf/desktop-icons.json
    Q_PROPERTY(QVariantMap spots READ spots NOTIFY spotsChanged)
    Q_PROPERTY(QString undoText READ undoText NOTIFY undoChanged)   // "" = nothing to undo
    Q_PROPERTY(QString redoText READ redoText NOTIFY undoChanged)
    // Files dragged from Finder to the desktop or back: Qt proposes Copy for every drag that comes from another process, so
    // Shelf's own drags say in their data whether they move. `dragging` = this process has a drag of its own running, whose
    // proposed action follows the Option key.
    // how the icons lie now, for the menu bar ("none" = where they were put, "" = no icons shown)
    Q_PROPERTY(QString sortBy MEMBER m_sortBy NOTIFY sortByChanged)
    Q_PROPERTY(bool dragging MEMBER m_dragging NOTIFY draggingChanged)
public:
    using Reply = std::function<void(const QString &choice, bool applyToAll)>;
    using Asker = std::function<void(const QVariantMap &prompt, Reply reply)>;
    explicit DesktopFiles(QObject *parent);              // no default: QML would prefer it to create()
    DesktopFiles(const QString &dir, QObject *parent);   // tests
    static DesktopFiles *create(QQmlEngine *, QJSEngine *);
    // who answers questions (tests replace it); messages come as prompts with one "ok" button
    void setAsker(Asker a) { m_ask = std::move(a); }
    void setSpotsFile(const QString &path);

    Q_INVOKABLE QVariantMap dragData(const QStringList &urls) const;                        // for Drag.mimeData
    Q_INVOKABLE QStringList dropUrls(const QList<QUrl> &urls, const QString &own) const;    // drop.urls, drop.getDataAsString("application/x-shelf-files")
    Q_INVOKABLE bool dropCopies(int proposedAction, const QStringList &formats) const;
    Q_INVOKABLE QString newFolder();                                     // "untitled folder[ 2]"; returns its path
    // the new path, or "" (with an alert) when the name is invalid or taken
    Q_INVOKABLE QString rename(const QString &path, const QString &name);
    // Files dropped on the desktop or, with `into`, on a folder there: moved on the same volume, copied from another one
    // or with Option held. Files that are already there and copied get "name copy".
    Q_INVOKABLE void bring(const QStringList &urls, bool copy, const QString &into = {});
    Q_INVOKABLE bool canBring(const QStringList &urls) const;            // any of them is a file
    Q_INVOKABLE bool allHere(const QStringList &urls) const;             // all of them already on the desktop
    Q_INVOKABLE void copy(const QStringList &urls) const;                // clipboard
    Q_INVOKABLE void paste();                                            // always copies
    Q_INVOKABLE void trash(const QStringList &urls);
    // The last thing done with files, here or in Finder (apps/common/undolink.h). While files are still being brought, Undo
    // waits for them and never takes back what was done before; see FileOps::undo().
    Q_INVOKABLE void undo();
    Q_INVOKABLE void redo();
    Q_INVOKABLE void forget();   // the Trash was emptied: nothing before it can be undone
    void setPeer(const QString &service);
    Q_INVOKABLE void quickLook(const QStringList &urls, int index) const;
    Q_INVOKABLE void getInfo(const QStringList &urls) const;
    // Desktop shortcut menu (MenuPopup "desk:<verb>") -> DesktopIcons.qml
    Q_INVOKABLE void menuAction(const QString &verb) { Q_EMIT action(verb); }

    QVariantMap spots() const { return m_spots; }
    Q_INVOKABLE void setSpots(const QVariantMap &changes);   // merged into the saved ones
    QString undoText() const;
    QString redoText() const;

Q_SIGNALS:
    void action(const QString &verb);
    void brought(const QStringList &paths, bool ok);   // where the files went
    void trashed();
    void spotsChanged();
    void undoChanged();
    void draggingChanged();
    void sortByChanged();

private:
    struct Batch;
    struct Step { QString from, to; bool created = false; };   // created: a copy or a new folder; undone, it goes to the Trash
    struct UndoOp { QString label; QList<Step> steps; qint64 seq = 0, undone = 0; };
    qint64 begin(const QString &label);       // what is done last from now on; UndoOp::seq
    void end(qint64 seq);
    void stepHere(bool undo);
    void dropOlder(qint64 wall);
    void changed();
    bool runs() const;                        // the last command is still at work
    qint64 top() const;
    void step(const std::shared_ptr<Batch> &b);
    void next(const std::shared_ptr<Batch> &b);
    void place(const std::shared_ptr<Batch> &b, const QString &from, const QString &to, const QString &replaced = {});
    void finish(const std::shared_ptr<Batch> &b);
    void message(const QString &title, const QString &info = {});
    void push(UndoOp op);
    bool m_dragging = false;
    QString m_sortBy;
    QString m_dir, m_spotsFile;
    QVariantMap m_spots;
    QList<UndoOp> m_undo, m_redo;
    QList<QPair<qint64, QString>> m_running;
    qint64 m_waitsFor = 0, m_began = 0, m_wall = 0;
    UndoLink *m_link = nullptr;
    Asker m_ask;
};
