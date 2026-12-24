import QtQuick
import ShelfKit
import ShelfShell

// The file selected in Spotlight, beside the results: the picture, a PDF's first page, a video frame, the first lines of
// a text or what a folder holds; below it name, kind, size, date and place. Space opens and closes it.
GrowPanel {
    id: pane
    property var row: null                // the selected file row; null hides the pane, which keeps its content meanwhile
    readonly property alias info: file.info
    readonly property real inset: Tokens.spotlightPreviewPadding
    property real room: Tokens.spotlightPanelMaxHeight   // free height below its top edge
    signal openRequested()

    wanted: row !== null
    fullHeight: Math.round(Math.min(Tokens.spotlightPanelMaxHeight, room))

    FilePreview { id: file; url: pane.row ? pane.row.url : "" }
    MouseArea { anchors.fill: parent; onDoubleClicked: pane.openRequested() }

    Item {
        id: stage
        x: pane.inset; y: pane.inset
        width: parent.width - 2 * x
        height: facts.y - Tokens.spotlightPreviewGap - y
        readonly property string kind: file.info.kind || ""
        readonly property bool picture: (kind === "image" || kind === "picture") && pic.status !== Image.Error
        readonly property string path: { const u = String(file.info.url || ""); return u.startsWith("file://") ? decodeURIComponent(u.slice(7)) : "" }

        Image {
            id: pic
            anchors.fill: parent
            source: stage.kind === "image" ? file.info.url
                  : stage.kind === "picture" ? "image://filethumb/" + encodeURIComponent(stage.path) + "?m=" + encodeURIComponent(file.info.modified) : ""
            sourceSize: Qt.size(Math.round(width * Screen.devicePixelRatio), Math.round(height * Screen.devicePixelRatio))
            fillMode: Image.PreserveAspectFit
            asynchronous: true
            autoTransform: true
            cache: false
            visible: status === Image.Ready
        }
        Rectangle {   // a sheet of its own, so the words are readable over any wallpaper
            anchors.fill: parent
            visible: stage.kind === "text"
            radius: Tokens.spotlightPreviewRadius
            color: Qt.rgba(1, 1, 1, Tokens.spotlightHighlightAlpha)
            clip: true
            Text {
                anchors { fill: parent; margins: Tokens.spotlightPreviewGap }
                clip: true
                text: file.info.text || ""
                textFormat: Text.PlainText
                wrapMode: Text.Wrap
                font: Tokens.captionFont
                color: Qt.rgba(1, 1, 1, Tokens.spotlightChipTextAlpha)
            }
        }
        Column {
            anchors { left: parent.left; right: parent.right; top: parent.top }
            visible: stage.kind === "folder" && list.count > 0
            Repeater {
                id: list
                model: file.info.entries || []
                Item {
                    id: entry
                    required property var modelData
                    width: parent.width; height: Tokens.spotlightPreviewEntryHeight
                    FileIcon {
                        id: icon
                        anchors.verticalCenter: parent.verticalCenter
                        size: Tokens.spotlightPreviewEntryIcon
                        url: entry.modelData.url
                        iconName: entry.modelData.folder ? "folder" : ""
                        fileName: entry.modelData.name
                    }
                    Text {
                        anchors { left: icon.right; leftMargin: Tokens.spotlightChipGap; right: parent.right; verticalCenter: parent.verticalCenter }
                        text: entry.modelData.name
                        textFormat: Text.PlainText
                        elide: Text.ElideMiddle
                        font: Tokens.bodyStyleFont
                        color: "white"
                    }
                }
            }
            Text {
                visible: (file.info.more || 0) > 0
                text: qsTr("and %1 more").arg(file.info.more || 0)
                font: Tokens.bodyStyleFont
                color: Qt.rgba(1, 1, 1, Tokens.spotlightSubtitleAlpha)
            }
        }
        FileIcon {   // no preview of its own, or none that could be read
            anchors.centerIn: parent
            visible: stage.kind === "icon" || stage.kind === "missing" || (stage.kind === "folder" && list.count === 0)
                     || ((stage.kind === "image" || stage.kind === "picture") && pic.status === Image.Error)
            size: Tokens.spotlightPreviewIcon
            url: visible ? file.info.url : ""
            iconName: visible && stage.kind === "folder" ? "folder" : ""
            fileName: file.info.name || ""
        }
    }

    Column {
        id: facts
        x: pane.inset
        width: parent.width - 2 * x
        y: parent.height - pane.inset - height
        spacing: Tokens.spotlightPreviewLineGap
        Text {
            width: parent.width
            text: file.info.name || ""
            textFormat: Text.PlainText
            wrapMode: Text.Wrap; maximumLineCount: 2; elide: Text.ElideRight
            font: Tokens.title3StyleEmphasizedFont
            color: "white"
        }
        Repeater {
            model: {
                const i = file.info
                if (i.kind === "missing") return [qsTr("This file is no longer there.")]
                return [[i.kindText, i.size].filter((s) => !!s).join(" \u00b7 "), i.dimensions, i.modified, i.where].filter((s) => !!s)
            }
            Text {
                required property string modelData
                width: facts.width
                text: modelData
                textFormat: Text.PlainText
                elide: Text.ElideMiddle
                font: Tokens.bodyStyleFont
                color: Qt.rgba(1, 1, 1, Tokens.spotlightSubtitleAlpha)
            }
        }
    }
}
