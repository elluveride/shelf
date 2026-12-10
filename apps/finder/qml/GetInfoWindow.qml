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
    readonly property var info: FileOps.info(url)
    property string folderSize: ""
    width: Tokens.finderInfoWidth
    height: Math.min(Screen.height - 80, col.implicitHeight + Tokens.titleBandPlain + 8)
    flags: Qt.Window | Qt.FramelessWindowHint
    color: "transparent"
    title: (info.name || "") + " Info"
    x: 40; y: 60

    Component.onCompleted: if (info.isDir) FileOps.folderSize(url)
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
                        text: "Modified: " + (w.info.modified || "--")
                        font: Tokens.subheadlineStyleFont; color: Tokens.labelSecondary
                    }
                }
                Rectangle {   // tags field
                    x: 6; width: parent.width - 12; height: 32
                    color: "transparent"
                    border.width: 1; border.color: Tokens.separator
                    Text { x: 6; y: 6; text: "Add Tags\u2026"; font: Tokens.subheadlineStyleFont; color: Tokens.labelTertiary }
                }
                Item { width: 1; height: 4 }
                InfoSection {
                    title: "General:"
                    expanded: true
                    rows: [["Kind:", w.info.kind], ["Size:", w.info.isDir ? (w.folderSize || "Calculating\u2026") : w.info.sizeText],
                           ["Where:", w.info.where], ["Created:", w.info.created], ["Modified:", w.info.modified]]
                    checks: [["Stationery pad", false], ["Locked", !!w.info.locked]]
                }
                InfoSection { title: "More Info:"; rows: [["Last opened:", "--"]] }
                InfoSection { title: "Name & Extension:"; rows: [["Name:", w.info.name]] }
                InfoSection { title: "Comments:"; rows: [] }
                InfoSection { title: "Open with:"; rows: [["Kind:", w.info.mime]] }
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
