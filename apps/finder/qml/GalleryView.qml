import QtQuick
import QtQuick.Controls.Basic as C
import ShelfKit
import ShelfFinder

// Gallery view (ref 27-Golden-Gate-Finder-Gallery.png): the selected item large, with a filmstrip of every item
// underneath; left/right walk the strip.
FocusScope {
    id: gv
    required property var browser
    required property var model
    readonly property int current: model.count < 0 ? -1 : model.indexOfUrl(browser.cursorUrl !== "" ? browser.cursorUrl : browser.anchorUrl)
    readonly property var entry: current >= 0 && Object.keys(browser.selection).length > 0 ? model.get(current) : null
    function revealRow(row) { strip.positionViewAtIndex(row, ListView.Center) }
    function iconItem(url) { return gv.entry && gv.entry.url === url ? stageIcon : null }
    Connections {
        target: gv.model
        function onCompleted() { if (gv.model.count > 0 && Object.keys(gv.browser.selection).length === 0) gv.browser.selectRow(0, 0) }
    }
    Component.onCompleted: if (model.count > 0 && Object.keys(browser.selection).length === 0) browser.selectRow(0, 0)

    Item {
        id: stage
        width: parent.width
        height: parent.height - Tokens.finderGalleryStrip
        FileIcon {
            id: stageIcon
            anchors.centerIn: parent
            size: Math.min(stage.width, stage.height) - 40
            visible: !!gv.entry
            url: gv.entry ? gv.entry.url : ""; name: gv.entry ? gv.entry.name : ""; path: gv.entry ? gv.entry.path : ""
            mime: gv.entry ? gv.entry.mime : ""; appIcon: gv.entry ? gv.entry.appIcon : ""
            iconName: gv.entry ? gv.entry.iconName : ""; isLink: gv.entry ? gv.entry.isLink : false
            isDir: gv.entry ? gv.entry.isDir : false; thumbable: gv.entry ? gv.entry.thumbable : false
        }
        EmptyState { browser: gv.browser; model: gv.model }
        TapHandler { onDoubleTapped: gv.browser.openSelection() }
    }
    Rectangle { y: stage.height; width: parent.width; height: 1; color: Tokens.finderDivider }
    ListView {
        id: strip
        y: stage.height + 1
        width: parent.width; height: Tokens.finderGalleryStrip - 1
        orientation: ListView.Horizontal
        clip: true
        focus: true
        spacing: 4
        leftMargin: 12; rightMargin: 12
        boundsBehavior: Flickable.StopAtBounds
        model: gv.model
        reuseItems: true
        readonly property real dpr: Screen.devicePixelRatio
        C.ScrollBar.horizontal: FinderScrollBar {}
        SmoothWheel { flick: strip; horizontal: true }
        delegate: Item {
            id: d
            required property int index
            required property string url
            required property string name
            required property string path
            required property string mime
            required property string appIcon
            required property string iconName
            required property bool isLink
            required property bool isDir
            required property bool thumbable
            width: Tokens.finderGalleryThumb + 8; height: strip.height
            opacity: gv.browser.panel && !isDir && !gv.browser.allows(name, mime, false) ? Tokens.filePanelDimmedOpacity : 1
            Rectangle {
                visible: gv.browser.selection[d.url] === true
                anchors.centerIn: parent
                width: parent.width; height: Tokens.finderGalleryThumb + 8
                radius: 6
                color: "transparent"
                border.width: 3
                border.color: Tokens.accentName === "blue" ? Tokens.finderSelection : Tokens.accent
            }
            FileIcon {
                anchors.centerIn: parent
                size: Tokens.finderGalleryThumb
                dpr: strip.dpr
                url: d.url; name: d.name; path: d.path; mime: d.mime; appIcon: d.appIcon; iconName: d.iconName; isLink: d.isLink; isDir: d.isDir; thumbable: d.thumbable
            }
            TapHandler {
                onTapped: (pt) => gv.browser.select(d.url, pt.modifiers)
                onDoubleTapped: gv.browser.openEntry(gv.model.get(d.index))
            }
        }
        Keys.onPressed: (e) => {
            if (e.key === Qt.Key_Right) gv.browser.selectRow(Math.min(gv.model.count - 1, gv.current + 1), 0)
            else if (e.key === Qt.Key_Left) gv.browser.selectRow(Math.max(0, gv.current - 1), 0)
            else if (e.key === Qt.Key_Home) gv.browser.selectRow(0, 0)
            else if (e.key === Qt.Key_End) gv.browser.selectRow(gv.model.count - 1, 0)
            else if (e.key === Qt.Key_Return || e.key === Qt.Key_Enter) gv.browser.startRename()
            else if (e.key === Qt.Key_Space) gv.browser.quickLook()
            else return
            e.accepted = true
        }
    }
    onActiveFocusChanged: if (activeFocus) strip.forceActiveFocus()
}
