import QtQuick
import QtQuick.Window
import ShelfKit
import ShelfFinder

// View Options (Cmd+J): a small floating panel titled with the front window's folder, for what Finder's panel
// offers that Shelf's views support. Grouping, sorting, icon size and folder sizes belong to the folder (FinderConfig).
// Acts on whichever Finder window is frontmost, like Finder's.
Window {
    id: w
    required property var finderWindow
    readonly property var browser: finderWindow ? finderWindow.browser : null
    readonly property var app: finderWindow ? finderWindow.app : null
    readonly property bool icons: !!browser && browser.effectiveView === "icons"
    readonly property bool list: !!browser && browser.effectiveView === "list"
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
        width: parent ? parent.width : 0; height: Tokens.finderInfoRowHeight + 4
        Rectangle {
            id: box
            x: 16; anchors.verticalCenter: parent.verticalCenter
            width: 14; height: 14; radius: choice.round ? 7 : 3.5
            color: choice.on ? (Window.active ? Tokens.accent : Tokens.controlAccentInactive) : Tokens.finderField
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
            Row {
                width: parent.width
                Column {
                    width: parent.width / 2
                    Header { text: "Group By" }
                    Repeater {
                        model: w.app ? [["", "None"]].concat(w.app.sortKeys) : []
                        Choice {
                            required property var modelData
                            text: modelData[1]
                            on: !!w.browser && w.browser.groupBy === modelData[0]
                            onPicked: if (w.browser) w.browser.setOption("groupBy", modelData[0])
                        }
                    }
                }
                Column {
                    width: parent.width / 2
                    Header { text: "Sort By" }
                    Repeater {
                        model: w.app ? w.app.sortKeys : []
                        Choice {
                            required property var modelData
                            text: modelData[1]
                            on: !!w.browser && w.browser.sortRole === modelData[0]
                            onPicked: if (w.browser) w.browser.setSort(modelData[0])
                        }
                    }
                }
            }
            Header { text: "Order" }
            Choice { text: "Ascending"; on: !!w.browser && w.browser.sortAscending; onPicked: if (w.browser) w.browser.setOption("sortAscending", true) }
            Choice { text: "Descending"; on: !!w.browser && !w.browser.sortAscending; onPicked: if (w.browser) w.browser.setOption("sortAscending", false) }
            Header { visible: w.icons; text: "Icon size: " + (w.browser ? Math.round(w.browser.iconSize) + " \u00d7 " + Math.round(w.browser.iconSize) : "") }
            Item {
                id: slider
                visible: w.icons
                x: 16; width: parent.width - 32; height: 24
                readonly property real knob: Tokens.finderTagDot + 4
                readonly property real value: w.browser ? (w.browser.iconSize - Tokens.finderIconSizeMin) / (Tokens.finderIconSizeMax - Tokens.finderIconSizeMin) : 0
                function pick(x) {
                    const f = Math.max(0, Math.min(1, (x - knob / 2) / (width - knob)))
                    if (w.browser) w.browser.setOption("iconSize", Math.round((Tokens.finderIconSizeMin + f * (Tokens.finderIconSizeMax - Tokens.finderIconSizeMin)) / 4) * 4)
                }
                Rectangle { anchors.verticalCenter: parent.verticalCenter; width: parent.width; height: 4; radius: 2; color: Tokens.separator }
                Rectangle { anchors.verticalCenter: parent.verticalCenter; width: knobItem.x + slider.knob / 2; height: 4; radius: 2; color: Window.active ? Tokens.accent : Tokens.controlAccentInactive }
                Rectangle { id: knobItem; x: slider.value * (slider.width - width); anchors.verticalCenter: parent.verticalCenter; width: slider.knob; height: width; radius: width / 2; color: "white"; border.width: 1; border.color: Tokens.separator }
                MouseArea { anchors.fill: parent; preventStealing: true; onPressed: (m) => slider.pick(m.x); onPositionChanged: (m) => slider.pick(m.x) }
            }
            Header { visible: w.list; text: "List" }
            Choice { visible: w.list; round: false; text: "Calculate all sizes"; on: !!w.browser && w.browser.folderSizes; onPicked: w.browser.setOption("folderSizes", !w.browser.folderSizes) }
            Header { text: "Show" }
            Choice { round: false; text: "Path Bar"; on: FinderConfig.showPathBar; onPicked: FinderConfig.showPathBar = !FinderConfig.showPathBar }
            Choice { round: false; text: "Status Bar"; on: FinderConfig.showStatusBar; onPicked: FinderConfig.showStatusBar = !FinderConfig.showStatusBar }
            Choice { round: false; text: "Hidden Files"; on: FinderConfig.showHidden; onPicked: FinderConfig.showHidden = !FinderConfig.showHidden }
            Choice { round: false; text: "Preview"; on: FinderConfig.showPreview; onPicked: FinderConfig.showPreview = !FinderConfig.showPreview }
            Item {
                width: parent.width; height: Tokens.finderAlertButtonHeight + 12
                Rectangle {
                    anchors.centerIn: parent
                    width: defaults.implicitWidth + 28; height: Tokens.finderAlertButtonHeight; radius: height / 2
                    color: defaultsTap.pressed ? Tokens.finderViewPill : Tokens.settingsControl
                    Text { id: defaults; anchors.centerIn: parent; text: "Use as Defaults"; font: Tokens.bodyFont; color: Tokens.labelPrimary }
                    TapHandler { id: defaultsTap; onTapped: if (w.browser) FinderConfig.useAsDefaults(w.browser.location) }
                }
            }
        }
    }
}
