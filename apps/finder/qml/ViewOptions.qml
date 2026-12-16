import QtQuick
import QtQuick.Window
import ShelfKit
import ShelfFinder

// View Options (Cmd+J): a small floating panel titled with the front window's folder, for what Finder's panel
// offers that Shelf's views support: sort key and order, and the path bar / status bar / hidden files toggles.
// Acts on whichever Finder window is frontmost, like Finder's.
Window {
    id: w
    required property var finderWindow
    readonly property var browser: finderWindow ? finderWindow.browser : null
    readonly property var model: browser ? browser.activeModel : null
    width: Tokens.finderInfoWidth
    height: col.implicitHeight + Tokens.titleBandPlain + 12
    flags: Qt.Window | Qt.FramelessWindowHint | Qt.WindowStaysOnTopHint
    color: "transparent"
    title: browser ? browser.title : "View Options"
    Component.onCompleted: {   // beside the window it was opened from, once (it then follows the front window)
        x = finderWindow ? Math.min(finderWindow.x + finderWindow.width + 12, Screen.width - width - 12) : 60
        y = finderWindow ? finderWindow.y : 60
    }

    Shortcut { sequences: ["Meta+W", "Ctrl+W", "Escape", "Meta+J", "Ctrl+J"]; onActivated: w.close() }

    component Choice: Item {
        id: choice
        property string text
        property bool on: false
        property bool round: true
        signal picked()
        width: col.width; height: Tokens.finderInfoRowHeight + 4
        Rectangle {
            id: box
            x: 16; anchors.verticalCenter: parent.verticalCenter
            width: 14; height: 14; radius: choice.round ? 7 : 3.5
            color: choice.on ? Tokens.accent : Tokens.finderField
            border.width: 1; border.color: Tokens.separator
            Rectangle { visible: choice.on && choice.round; anchors.centerIn: parent; width: 6; height: 6; radius: 3; color: "white" }
            SFSymbol { visible: choice.on && !choice.round; anchors.centerIn: parent; name: "checkmark"; pointSize: 8; color: "white" }
        }
        Text {
            x: box.x + box.width + 8; anchors.verticalCenter: parent.verticalCenter
            text: choice.text; font: Tokens.caption1StyleFont; color: Tokens.labelPrimary
        }
        TapHandler { onTapped: choice.picked() }
    }
    component Header: Text {
        x: 12; topPadding: 8; bottomPadding: 2
        font: Tokens.caption1StyleEmphasizedFont; color: Tokens.labelSecondary
    }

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
            x: Tokens.titleTextX
            width: parent.width - x - 12
            height: Tokens.titleBandPlain
            verticalAlignment: Text.AlignVCenter
            text: w.title
            font: Tokens.emphasizedFont
            color: w.active ? Tokens.titleTextActive : Tokens.labelTertiary
            elide: Text.ElideMiddle
        }
        Rectangle { y: Tokens.titleBandPlain; width: parent.width; height: 1; color: Tokens.separator }

        Column {
            id: col
            y: Tokens.titleBandPlain + 4
            width: parent.width
            Header { text: "Sort By" }
            Repeater {
                model: [["name", "Name"], ["kind", "Kind"], ["modified", "Date Modified"], ["size", "Size"]]
                Choice {
                    required property var modelData
                    text: modelData[1]
                    on: !!w.model && w.model.sortRole === modelData[0]
                    onPicked: if (w.model) w.model.sortRole = modelData[0]
                }
            }
            Header { text: "Order" }
            Choice { text: "Ascending"; on: !!w.model && w.model.sortAscending; onPicked: if (w.model) w.model.sortAscending = true }
            Choice { text: "Descending"; on: !!w.model && !w.model.sortAscending; onPicked: if (w.model) w.model.sortAscending = false }
            Header { text: "Show" }
            Choice { round: false; text: "Path Bar"; on: FinderConfig.showPathBar; onPicked: FinderConfig.showPathBar = !FinderConfig.showPathBar }
            Choice { round: false; text: "Status Bar"; on: FinderConfig.showStatusBar; onPicked: FinderConfig.showStatusBar = !FinderConfig.showStatusBar }
            Choice { round: false; text: "Hidden Files"; on: FinderConfig.showHidden; onPicked: FinderConfig.showHidden = !FinderConfig.showHidden }
        }
    }
}
