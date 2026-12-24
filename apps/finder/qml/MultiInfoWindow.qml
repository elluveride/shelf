import QtQuick
import QtQuick.Window
import ShelfKit
import ShelfFinder

// Get Summary Info (Ctrl+Cmd+I, and Cmd+I for more than ten items): what several items have in common and take up together.
Window {
    id: w
    required property var urls
    property var infos: urls.map(u => FileOps.info(u))
    readonly property int folders: infos.filter(i => i.isDir).length
    readonly property bool local: urls.every(u => u.startsWith("file:"))
    property var tags: common()
    property string size: "Calculating\u2026"
    readonly property bool allLocked: infos.every(i => i.locked)
    function common() { const each = urls.map(u => FileOps.tags(u)); return each.length ? each[0].filter(t => each.every(l => l.indexOf(t) >= 0)) : [] }
    function counted(n, one, many) { return n + " " + (n === 1 ? one : many) }
    readonly property string what: [infos.length - folders ? counted(infos.length - folders, "document", "documents") : "",
                                    folders ? counted(folders, "folder", "folders") : ""].filter(s => s !== "").join(", ")
    readonly property string key: "summary:" + urls.length + ":" + urls[0]
    width: Tokens.finderInfoWidth
    height: col.implicitHeight + Tokens.titleBandPlain + 8
    flags: Qt.Window | Qt.FramelessWindowHint
    color: "transparent"
    title: "Multiple Item Info"
    x: 40; y: 60
    Component.onCompleted: FileOps.sizeOfAll(urls, key)
    Connections {
        target: FileOps
        function onTagsChanged() { w.tags = w.common() }
        function onFolderSizeReady(k, bytes, files) {
            if (k === w.key) w.size = Number(bytes).toLocaleString(Qt.locale("en_US"), "f", 0) + " bytes for " + w.counted(files, "file", "files")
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
        WindowDragArea { window: w; zoomOnDoubleClick: false; width: parent.width; height: Tokens.titleBandPlain }
        TrafficLights {
            x: 0
            y: Tokens.trafficLightCenterY - Tokens.trafficLightDiameter / 2
            active: w.active
            onCloseClicked: w.close()
            onMinimizeClicked: w.showMinimized()
        }
        Text {
            x: Tokens.titleTextX; width: parent.width - x - 12; height: Tokens.titleBandPlain
            verticalAlignment: Text.AlignVCenter
            text: w.title; font: Tokens.emphasizedFont
            color: w.active ? Tokens.titleTextActive : Tokens.labelTertiary
            elide: Text.ElideMiddle
        }
        Rectangle { y: Tokens.titleBandPlain; width: parent.width; height: 1; color: Tokens.separator }
        Column {
            id: col
            y: Tokens.titleBandPlain + 1
            width: parent.width
            Item {
                width: parent.width; height: Tokens.finderInfoHeaderHeight
                Text { x: 12; y: 12; text: w.counted(w.urls.length, "item", "items"); font: Tokens.headlineStyleFont; color: Tokens.labelPrimary }
                Text { x: 12; y: 32; width: parent.width - 24; elide: Text.ElideRight; text: w.what; font: Tokens.subheadlineStyleFont; color: Tokens.labelSecondary }
            }
            TagRow { x: 12; visible: w.local; tags: w.tags; onPicked: (tag, on) => FileOps.setTag(w.urls, tag, on) }
            Item { width: 1; height: 4 }
            InfoSection {
                title: "General:"
                expanded: true
                rows: [["Kind:", w.what], ["Size:", w.size], ["Where:", w.infos.every(i => i.where === w.infos[0].where) ? w.infos[0].where : "Several places"]]
                checks: [["Locked", w.allLocked, w.local ? () => {
                    const on = !w.allLocked
                    for (const u of w.urls) FileOps.setLocked(u, on)
                    w.infos = w.urls.map(u => FileOps.info(u))
                } : null]]
            }
            Item { width: 1; height: 8 }
        }
    }
}
