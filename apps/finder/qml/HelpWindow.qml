import QtQuick
import QtQuick.Controls.Basic as C
import QtQuick.Window
import ShelfKit
import ShelfFinder

// Help > Finder Help: what Finder does that isn't plain to see, on one page.
Window {
    id: w
    width: Tokens.finderHelpWidth
    height: Tokens.finderHelpHeight
    minimumWidth: width; maximumWidth: width
    minimumHeight: Tokens.finderMinHeight
    flags: Qt.Window | Qt.FramelessWindowHint
    color: "transparent"
    title: "Finder Help"
    Shortcut { sequences: ["Meta+W", "Ctrl+W", "Escape"]; onActivated: w.close() }
    readonly property var topics: [
        ["Undo and Redo", ["\u2318Z undoes the last thing Finder did with your files, \u21E7\u2318Z does it again: moving, copying, renaming, new folders and the Trash.",
                           "Neither ever writes over a file. If a name is taken by now, Finder asks. An undone copy goes to the Trash, not away."]],
        ["Move files", ["Drag a file to move it, hold \u2325 while dragging to copy it. To move one with the keyboard, copy it with \u2318C, go to the other folder and press \u2325\u2318V.",
                        "Hold a file over a folder for a moment and the folder opens."]],
        ["Arrange icons", ["In icon view, drag an icon anywhere in its folder. View > Clean Up lines the icons up; Clean Up By puts them in order."]],
        ["Search and Smart Folders", ["\u2318F searches names and contents. Narrow it down with type:Image, type:Document, type:Audio, type:Video, or with a date such as modified>2026-01-01.",
                                      "Save keeps a search in the sidebar as a Smart Folder. It always lists what matches now. Right-click it there to delete it; your files stay."]],
        ["Look without opening", ["Space shows a file in Quick Look. \u21E7\u2318P shows a preview beside the list, \u2318I everything Finder knows about it."]],
        ["Go somewhere", ["\u21E7\u2318G goes to any folder by its path. \u2318\u2191 goes to the enclosing folder, \u2318[ back. \u2318K connects to a server."]],
        ["Show and hide", ["\u2303\u2318S the sidebar, \u2325\u2318P the path, \u2318/ the status bar, \u21E7\u2318. hidden files. \u2318J changes how this folder looks."]]]

    Rectangle {
        anchors.fill: parent
        radius: Tokens.windowRadius
        color: Tokens.finderPanel
        border.width: 1
        border.color: Tokens.dark ? Qt.rgba(1, 1, 1, 0.14) : Qt.rgba(0, 0, 0, 0.12)
        WindowDragArea { window: w; zoomOnDoubleClick: false; width: parent.width; height: Tokens.titleBandPlain }
        TrafficLights {
            y: Tokens.trafficLightCenterY - Tokens.trafficLightDiameter / 2
            active: w.active
            zoomEnabled: false
            onCloseClicked: w.close()
            onMinimizeClicked: w.showMinimized()
        }
        Text { anchors.horizontalCenter: parent.horizontalCenter; y: Tokens.trafficLightCenterY - height / 2; text: w.title; font: Tokens.emphasizedFont; color: Tokens.labelPrimary }
        Flickable {
            id: page
            y: Tokens.titleBandPlain
            width: parent.width; height: parent.height - y - 1
            contentHeight: col.height + 2 * Tokens.finderSheetPadding
            clip: true
            boundsBehavior: Flickable.StopAtBounds
            C.ScrollBar.vertical: FinderScrollBar {}
            Column {
                id: col
                x: Tokens.finderSheetPadding; y: Tokens.finderSheetPadding / 2
                width: parent.width - 2 * x
                spacing: Tokens.finderSheetPadding
                Repeater {
                    model: w.topics
                    Column {
                        required property var modelData
                        width: col.width
                        spacing: 4
                        Text { text: parent.modelData[0]; font: Tokens.headlineStyleFont; color: Tokens.labelPrimary }
                        Repeater {
                            model: parent.modelData[1]
                            Text { required property string modelData; width: col.width; wrapMode: Text.WordWrap; text: modelData; font: Tokens.bodyFont; color: Tokens.labelPrimary }
                        }
                    }
                }
            }
        }
    }
}
