import QtQuick
import Qt.labs.folderlistmodel

// Who tried to start Shelf and didn't get as far as the desktop: startshelf leaves a file with the user's name for each.
// In a file of its own behind a Loader: without this module there is still a login screen.
FolderListModel {
    readonly property var names: {
        const out = []
        for (let i = 0; i < count; ++i)
            out.push(get(i, "fileName"))
        return out
    }
    folder: "file:///var/lib/shelf/session"
    showDirs: false
    showOnlyReadable: false
}
