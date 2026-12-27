#pragma once
// One TextEdit document: the text, the file it belongs to, and every rule that keeps that file safe. No windows here, so
// tests drive it directly (tests/tst_document.cpp).
#include "safesave.h"
#include "textcodec.h"

#include <QObject>
#include <QStringList>
#include <QTimer>

#include <memory>

class QTextDocument;
class QFileSystemWatcher;

class Document : public QObject
{
    Q_OBJECT
public:
    enum class Kind { Plain, Rich };
    enum class Saved {
        Ok,
        NeedsPath,      // never saved: ask for a name
        Conflict,       // another program changed the file (or deleted it: fileMissing())
        Locked,         // read-only file, or one that can't be written back unchanged
        Encoding,       // a character doesn't fit the file's encoding
        WouldLose,      // rich text with pictures, tables, ...: lost()
        Failed          // reason()
    };

    explicit Document(Kind kind, QObject *parent = nullptr);
    ~Document() override;

    bool open(const QString &path, QString *error);
    Kind kind() const { return m_kind; }
    QTextDocument *text() const { return m_text; }
    QString path() const { return m_path; }
    QString name() const;                          // file name, or "Untitled"
    void setSuggestedName(const QString &name) { m_suggested = name; }
    QString suggestedName() const { return m_suggested; }
    bool edited() const;
    bool isEmpty() const;
    bool loading() const { return m_rest != nullptr; }   // a big file still arriving, slice by slice; read-only until then
    bool locked() const { return !m_lockReason.isEmpty(); }
    QString lockReason() const { return m_lockReason; }
    QStringList lost() const { return m_lost; }
    QString reason() const { return m_reason; }
    bool fileMissing() const;
    TextCodec::Format format() const { return m_format; }
    void setEncoding(TextCodec::Encoding e) { m_format.encoding = e; m_format.bom = false; }

    // Writes over the file it came from. `force`: also when the file changed meanwhile (that version is kept aside
    // first) or when rich text would lose something.
    Saved save(bool force = false);
    // `expected`: what the user agreed to replace there
    Saved saveAs(const QString &path, const SafeSave::Stamp &expected);
    // Another name or folder for its file (SafeSave::move: never onto another file). Unsaved changes stay unsaved changes.
    // Conflict: the file has gone meanwhile
    Saved moveTo(const QString &path);
    void movedTo(const QString &path);             // someone else moved the file there: it is this document's all the same
    // Saves in place when that is safe without asking, else into the recovery folder. Called on a pause in typing, when
    // the window loses focus and before closing.
    void autosave();
    bool savesInPlace() const;                     // autosave writes the file itself
    static void setAutosaveInPlace(bool on);
    static bool autosaveInPlace();

    // the file on disk again: throws the edits away (they are kept aside when `keepEdits`)
    bool reload(QString *error, bool keepEdits);
    bool canRevert() const { return !m_firstVersion.isEmpty(); }
    bool revertToOpened();                         // as one undoable edit

    // crash recovery
    static QStringList recoverable();              // ids left by a process that is gone
    static Document *recover(const QString &id, QObject *parent = nullptr);
    void discardRecovery();
    static QString stateDir();                     // ~/.local/state/shelf/textedit

    static qreal pointScale();                     // Qt points per RTF point (1 pt = 1 logical px)
    static constexpr qint64 kLargeFile = 32 << 20; // bigger ones aren't rewritten at every pause
    static constexpr qreal kMargin = 5;             // around the text, as in the reference
    static constexpr qint64 kSliced = 2 << 20;      // characters; Qt needs about 0.2 s per MB
    static constexpr qint64 kMaxFile = 512ll << 20;

Q_SIGNALS:
    void stateChanged();                           // name, edited, locked, path
    void aboutToReload();
    void reloaded();
    void loaded();                                 // the last slice of a big file is in
    void needsAttention(Document::Saved why);      // an autosave that couldn't: ask the user
    void recoveryFailed(const QString &reason);

private:
    bool readFile(const QString &path, QByteArray *bytes, SafeSave::Stamp *stamp, QString *error) const;
    bool take(const QByteArray &bytes, bool fresh, bool sliced = false);
    void nextSlice();
    void loadedAll(const QByteArray &bytes, const TextCodec::Decoded &d);
    void checkPermission();
    QByteArray contents(Saved *problem);
    bool keepVersion(const QByteArray &bytes);
    QString keepAside(const QByteArray &bytes);
    void watch();
    void checkDisk();
    void writeRecovery();
    void onEdited();
    Saved finish(const SafeSave::Outcome &o, const QString &path);

    Kind m_kind;
    QTextDocument *m_text;
    QString m_path, m_suggested, m_lockReason, m_reason, m_recovery, m_firstVersion;
    TextCodec::Format m_format;
    SafeSave::Stamp m_stamp;
    QStringList m_lost;
    struct Rest { QByteArray bytes; TextCodec::Decoded text; qsizetype at = 0; };
    std::unique_ptr<Rest> m_rest;
    bool m_loading = false, m_asked = false, m_blocked = false;
    QTimer m_pause, m_limit, m_disk;
    QFileSystemWatcher *m_watcher;
};
