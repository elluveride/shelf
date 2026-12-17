#pragma once
// The pure part of the FileChooser portal: options a{sv} -> a request description, panel answers -> results a{sv},
// plus the filter and file-name rules the panel applies (unit-tested in tests/tst_portal.cpp, no UI involved).
#include <QHash>
#include <QStringList>
#include <QUrl>
#include <QVariantMap>

#include "portaltypes.h"

namespace FileChooser
{

enum class Mode { Open, Save, SaveFiles };

struct Request {
    Mode mode = Mode::Open;
    QString title;
    QString acceptLabel;          // "" = the panel's default (Open / Save / Choose)
    bool modal = true;
    bool multiple = false;        // OpenFile only
    bool directory = false;       // OpenFile only: pick folders
    PortalFilterList filters;
    int currentFilter = -1;       // index into filters; -1 = none (no filters, or all files)
    PortalChoiceList choices;
    QString currentName;          // SaveFile: suggested name
    QUrl currentFolder;           // where to start (Save*, also honoured for Open)
    QUrl currentFile;             // SaveFile: the file being saved again (starts in its folder with its name)
    QStringList files;            // SaveFiles: the names that will be written into the chosen folder
};

// Reads the spec's options (any unknown key is ignored, wrong types are ignored too).
Request parse(Mode mode, const QString &title, const QVariantMap &options);

// The label of the default button when the app didn't give one.
QString defaultAcceptLabel(const Request &r);

// Whether a file passes a filter: glob rules match the name case-insensitively (like GTK), MIME rules match the
// item's MIME type or any type it inherits from ("text/x-c++src" passes "text/plain"). An empty rule list passes all.
bool filterMatches(const PortalFilter &f, const QString &name, const QString &mime);

// The extension a filter saves with: the first "*.ext" glob, else the first MIME rule's preferred suffix; "" for
// catch-all filters ("*", "All Files") and patterns that aren't plain extensions.
QString filterExtension(const PortalFilter &f);

// Save panel, user picked another filter: "photo.png" + JPEG filter -> "photo.jpg"; a name without an extension
// gets the new one; catch-all filters leave the name alone. (macOS swaps the extension the same way.)
QString nameForFilter(const QString &name, const PortalFilter &f);

// Save panel, on Save: the name written to disk. Appends the filter's extension when the name has none (or only a
// trailing dot); keeps whatever extension the user typed otherwise.
QString finalSaveName(const QString &name, const PortalFilter *f);

// The part of a name the Save As field pre-selects: everything before the extension (a known compound one such as
// "tar.gz" counts as one: "a.tar.gz" -> "a").
int baseNameLength(const QString &name);

// SaveFiles: the chosen folder + each requested name.
QList<QUrl> saveFilesUris(const QUrl &folder, const QStringList &names);

// Results a{sv}: uris (as), choices (a(ss), every choice the request offered with its value), current_filter
// ((sa(us)), when the request had filters) and writable (b) for saves.
QVariantMap results(const Request &r, const QList<QUrl> &uris, const QHash<QString, QString> &choiceValues,
                    int filterIndex);

// The initial value of each choice (initial if it is one of the options / "true"/"false" for check boxes).
QHash<QString, QString> initialChoices(const Request &r);

} // namespace FileChooser
