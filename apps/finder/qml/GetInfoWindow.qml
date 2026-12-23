import QtQuick
import QtQuick.Window
import ShelfKit
import ShelfFinder

// Get Info (Cmd+I; ref 27-Golden-Gate-Finder-Get-Info.png): a narrow plain-title-bar window, "<name> Info", header
// with icon/name/size/modified, a tags field and collapsible sections (General, More Info, Name & Extension,
// Comments, Open with, Preview, Sharing & Permissions).
Window {
    id: w
    required property string url
    required property var app
    property var info: FileOps.info(url)
    property var tags: FileOps.tags(url)
    function refresh() { info = FileOps.info(url); tags = FileOps.tags(url) }
    Connections {
        target: FileOps
        function onTagsChanged() { w.tags = FileOps.tags(w.url) }
        function onFinished(what, u) { if (what === "rename" && u === w.url) w.refresh() }
    }
    property string folderSize: ""
    width: Tokens.finderInfoWidth
    height: Math.min(Screen.height - 80, col.implicitHeight + Tokens.titleBandPlain + 8)
    flags: Qt.Window | Qt.FramelessWindowHint
    color: "transparent"
    title: (info.name || "") + " Info"
    x: 40; y: 60

    Component.onCompleted: if (info.isDir) FileOps.folderSize(url)
    onClosing: if (commentField.activeFocus) FileOps.setComment(url, commentField.text)
    Connections {
        target: FileOps
        function onFolderSizeReady(u, bytes, files) {
            if (u === w.url) w.folderSize = Number(bytes).toLocaleString(Qt.locale("en_US"), "f", 0) + " bytes for " + files + " items"
        }
    }
    Shortcut { sequences: ["Meta+W", "Ctrl+W", "Escape"]; onActivated: w.close() }

    Rectangle {
        anchors.fill: parent
        radius: Tokens.windowRadius
        color: Tokens.finderPanel
        border.width: 1
        border.color: Tokens.dark ? Qt.rgba(1, 1, 1, 0.14) : Qt.rgba(0, 0, 0, 0.12)
        clip: true

        // plain title bar: lights at 16/16, title left-aligned after them (SPEC-window-chrome.md section 4)
        WindowDragArea {
            window: w
            zoomOnDoubleClick: false
            width: parent.width; height: Tokens.titleBandPlain
        }
        TrafficLights {
            x: 0   // TrafficLights puts the first centre at trafficLightFirstCenterX (16) itself
            y: Tokens.trafficLightCenterY - Tokens.trafficLightDiameter / 2
            active: w.active
            onCloseClicked: w.close()
            onMinimizeClicked: w.showMinimized()
        }
        Row {
            x: Tokens.titleTextX
            height: Tokens.titleBandPlain
            spacing: 5
            FileIcon {
                anchors.verticalCenter: parent.verticalCenter
                size: 16
                url: w.url; name: w.info.name || ""; mime: w.info.mime || ""; isDir: !!w.info.isDir; appIcon: w.info.appIcon || ""
                iconName: w.info.iconName || ""; isLink: !!w.info.isLink
                path: w.url.startsWith("file://") ? w.url.slice(7) : ""
            }
            Text {
                anchors.verticalCenter: parent.verticalCenter
                width: Math.min(implicitWidth, w.width - Tokens.titleTextX - 30)
                text: w.title
                font: Tokens.emphasizedFont
                color: w.active ? Tokens.titleTextActive : Tokens.labelTertiary
                elide: Text.ElideMiddle
            }
        }
        Rectangle { y: Tokens.titleBandPlain; width: parent.width; height: 1; color: Tokens.separator }

        Flickable {
            y: Tokens.titleBandPlain + 1
            width: parent.width; height: parent.height - y
            contentHeight: col.implicitHeight
            clip: true
            boundsBehavior: Flickable.StopAtBounds
            Column {
                id: col
                width: parent.width
                // header
                Item {
                    width: parent.width; height: Tokens.finderInfoHeaderHeight
                    FileIcon {
                        id: hicon
                        x: 12; anchors.verticalCenter: parent.verticalCenter
                        size: Tokens.finderInfoIcon
                        url: w.url; name: w.info.name || ""; mime: w.info.mime || ""; isDir: !!w.info.isDir
                        iconName: w.info.iconName || ""; isLink: !!w.info.isLink
                        appIcon: w.info.appIcon || ""; thumbable: !!w.info.thumbable
                        path: w.url.startsWith("file://") ? decodeURIComponent(w.url.slice(7)) : ""
                    }
                    Text {
                        x: hicon.x + hicon.width + 10; y: 14
                        width: parent.width - x - 80
                        text: w.info.name || ""; font: Tokens.headlineStyleFont; color: Tokens.labelPrimary
                        elide: Text.ElideMiddle
                    }
                    Text {
                        anchors.right: parent.right; anchors.rightMargin: 12; y: 14
                        text: w.info.isDir ? "" : (w.info.shortSize || ""); font: Tokens.headlineStyleFont; color: Tokens.labelPrimary
                    }
                    Text {
                        x: hicon.x + hicon.width + 10; y: 32
                        width: parent.width - x - 12
                        elide: Text.ElideRight
                        text: "Modified: " + (w.info.modified || "--")
                        font: Tokens.subheadlineStyleFont; color: Tokens.labelSecondary
                    }
                }
                Row {   // tags: click a colour to add/remove it (xattr user.xdg.tags, like the toolbar Tags menu)
                    x: 12; height: 28; spacing: 8
                    visible: w.url.startsWith("file:")
                    Repeater {
                        model: [["Red", Tokens.finderTagRed], ["Orange", Tokens.finderTagOrange], ["Yellow", Tokens.finderTagYellow],
                                ["Green", Tokens.finderTagGreen], ["Blue", Tokens.finderTagBlue], ["Purple", Tokens.finderTagPurple],
                                ["Gray", Tokens.finderTagGray]]
                        Rectangle {
                            required property var modelData
                            readonly property bool on: w.tags.indexOf(modelData[0]) >= 0
                            anchors.verticalCenter: parent.verticalCenter
                            width: Tokens.finderTagDot + 6; height: width; radius: width / 2
                            color: on ? modelData[1] : "transparent"
                            border.width: 2; border.color: modelData[1]
                            SFSymbol { visible: parent.on; anchors.centerIn: parent; name: "checkmark"; pointSize: 7; color: "white" }
                            TapHandler { onTapped: FileOps.setTag([w.url], parent.modelData[0], !parent.on) }
                        }
                    }
                }
                Item { width: 1; height: 4 }
                InfoSection {
                    title: "General:"
                    expanded: true
                    rows: [["Kind:", w.info.kind], ["Size:", w.info.isDir ? (w.folderSize || "Calculating\u2026") : w.info.sizeText],
                           ["Where:", w.info.where], ["Created:", w.info.created], ["Modified:", w.info.modified]]
                    checks: [["Locked", !!w.info.locked, w.url.startsWith("file:") ? () => { FileOps.setLocked(w.url, !w.info.locked); w.refresh() } : null]]
                }
                InfoSection { title: "More Info:"; rows: [["Last opened:", w.info.lastOpened || "--"]] }
                InfoSection {
                    title: "Name & Extension:"
                    rows: []
                    Rectangle {   // rename here (Return), like Finder's Name & Extension field
                        x: 14; width: parent.width - 28; height: nameField.contentHeight + 8
                        color: Tokens.finderField
                        border.width: 1; border.color: nameField.activeFocus ? Tokens.accent : Tokens.separator
                        radius: 4
                        TextInput {
                            id: nameField
                            anchors.fill: parent; anchors.margins: 4
                            text: w.info.name || ""
                            readOnly: !w.info.writable
                            font: Tokens.caption1StyleFont; color: Tokens.labelPrimary
                            selectionColor: Tokens.accent; selectedTextColor: "white"
                            clip: true
                            onAccepted: {
                                const dest = FileOps.rename(w.url, text)
                                if (dest !== "") w.url = dest
                                else text = w.info.name || ""
                            }
                            Keys.onEscapePressed: { text = w.info.name || ""; focus = false }
                        }
                    }
                    Item { width: 1; height: 6 }
                }
                InfoSection {
                    title: "Comments:"
                    rows: []
                    Rectangle {
                        x: 14; width: parent.width - 28; height: Math.max(44, commentField.contentHeight + 8)
                        color: Tokens.finderField
                        border.width: 1; border.color: commentField.activeFocus ? Tokens.accent : Tokens.separator
                        radius: 4
                        TextEdit {
                            id: commentField
                            anchors.fill: parent; anchors.margins: 4
                            text: FileOps.comment(w.url)
                            readOnly: !w.url.startsWith("file:")
                            wrapMode: TextEdit.Wrap
                            font: Tokens.caption1StyleFont; color: Tokens.labelPrimary
                            selectionColor: Tokens.accent; selectedTextColor: "white"
                            onActiveFocusChanged: if (!activeFocus) FileOps.setComment(w.url, text)
                        }
                    }
                    Item { width: 1; height: 6 }
                }
                InfoSection { title: "Open with:"; visible: !w.info.isDir; rows: [["Default:", w.info.defaultApp || "--"]] }
                InfoSection {
                    title: "Preview:"
                    expanded: !!w.info.thumbable
                    rows: []
                    preview: w.info.thumbable ? w.url : ""
                    previewMime: w.info.mime || ""
                }
                InfoSection { title: "Sharing & Permissions:"; rows: [["Owner:", w.info.owner], ["Permissions:", w.info.permissions]] }
                Item { width: 1; height: 8 }
            }
        }
    }
}
