import QtQuick
import QtQuick.Window
import ShelfKit
import ShelfShell

// Control Center (IDEA.md 5.3). Golden Gate: no container panel; every module is its own clear-glass tile
// floating under the menu bar. Grid 4 x 64 pt cells, 12 pt gaps, 14.5 pt right margin (SPEC-cc-menus-switcher.md 1).
// White ink in both appearances. "Edit Controls" toggles edit mode: remove badges + two rows of empty slots.
// One full-screen "shelf-cc" surface below the menu bar: shelf-glass draws a rounded glass tile for every
// separate rect of its blur region, and clicks outside the tiles close it.
Window {
    id: cc
    width: screen ? screen.width : 1440
    height: screen ? screen.height - Tokens.menuBarHeight : 876
    color: "transparent"
    title: "shelf-cc"
    visible: false
    readonly property color ink: Tokens.ccLabel
    readonly property color ink2: Tokens.ccLabel   // subtitles are full white too
    property bool editing: false
    onEditingChanged: Qt.callLater(syncBlur)

    Component.onCompleted: {
        LayerShell.configure(cc, "shelf-cc", ["top", "bottom", "left", "right"], 0, "overlay", "exclusive")
        visible = Qt.binding(() => ShellState.controlCenterOpen)
    }
    onVisibleChanged: if (visible) { syncBlur(); keys.forceActiveFocus(); appear.restart() } else editing = false
    function syncBlur() {
        const rects = []
        for (let i = 0; i < grid.children.length; ++i) {
            const t = grid.children[i]
            if (t.isTile && t.visible) rects.push(Qt.rect(grid.x + t.x, grid.y + t.y, t.width, t.height))
        }
        LayerShell.setBlurRects(cc, rects)
    }

    MouseArea { anchors.fill: parent; onPressed: ShellState.controlCenterOpen = false }
    Item {
        id: keys
        focus: true
        Keys.onEscapePressed: if (cc.editing) cc.editing = false; else ShellState.controlCenterOpen = false
    }

    Item {
        id: grid
        readonly property real step: Tokens.controlCenterCell + Tokens.controlCenterGap
        width: Tokens.controlCenterColumns * step - Tokens.controlCenterGap
        height: 9 * step
        x: cc.width - width - Tokens.controlCenterRightMargin
        y: Tokens.controlCenterTopGap
        // the glass itself can't fade (compositor-side); content fades/scales in over it
        ParallelAnimation {
            id: appear
            NumberAnimation { target: grid; property: "opacity"; from: 0; to: 1; duration: Tokens.popoverDuration; easing.type: Easing.OutCubic }
            NumberAnimation { target: grid; property: "scale"; from: Tokens.popoverScaleFrom; to: 1; duration: Tokens.popoverDuration; easing.type: Easing.OutCubic }
        }

        CCTile {
            editing: cc.editing
            col: 0; row: 1; cols: 2
            CCWide {
                symbol: "bluetooth"; title: "Bluetooth"; subtitle: SystemStatus.bluetoothOn ? "On" : "Off"
                on: SystemStatus.bluetoothOn; ink: cc.ink; ink2: cc.ink2
                onToggled: SystemStatus.setBluetoothOn(!SystemStatus.bluetoothOn)
            }
        }
        CCTile {
            editing: cc.editing
            col: 0; row: 0; cols: 2
            CCWide {
                symbol: SystemStatus.wifiEnabled ? "wifi" : "wifi.slash"; title: "Wi-Fi"
                subtitle: SystemStatus.wifiSsid || (SystemStatus.wifiEnabled ? "Not Connected" : "Off")
                on: SystemStatus.wifiEnabled; ink: cc.ink; ink2: cc.ink2
                onToggled: SystemStatus.setWifiEnabled(!SystemStatus.wifiEnabled)
            }
        }
        CCTile {
            editing: cc.editing
            col: 2; row: 0; cols: 2; rows: 2; radius: Tokens.controlCenterNowPlayingRadius
            NowPlaying { ink: cc.ink }
        }
        CCTile {
            editing: cc.editing
            col: 0; row: 2; cols: 2
            CCWide { symbol: "airdrop"; title: "AirDrop"; subtitle: "Contacts Only"; on: true; ink: cc.ink; ink2: cc.ink2 }
        }
        CCTile { editing: cc.editing; col: 2; row: 2; CCCircle { symbol: "sidebar.left"; ink: cc.ink } }
        CCTile { editing: cc.editing; col: 3; row: 2; CCCircle { symbol: "rectangle.on.rectangle"; ink: cc.ink } }
        CCTile {
            editing: cc.editing
            col: 0; row: 3
            CCCircle { symbol: "circle.lefthalf.filled"; ink: cc.ink; on: Tokens.dark; onToggled: ShellState.dark = !ShellState.dark }
        }
        CCTile { editing: cc.editing; col: 1; row: 3; CCCircle { symbol: "menubar.dock.rectangle"; ink: cc.ink } }
        CCTile {
            editing: cc.editing
            col: 2; row: 3; cols: 2
            CCWide { symbol: "moon.fill"; title: "Focus"; on: false; ink: cc.ink; ink2: cc.ink2 }
        }
        CCTile {
            editing: cc.editing
            col: 0; row: 4; cols: 4; radius: Tokens.controlCenterSliderRadius
            CCSlider {
                title: "Display"; leading: "sun.min"; trailing: "sun.max"; ink: cc.ink
                value: SystemStatus.brightness; onMoved: (v) => SystemStatus.setBrightness(v)
            }
        }
        CCTile {
            id: soundTile
            editing: cc.editing
            col: 0; row: 5; cols: 4; radius: Tokens.controlCenterSliderRadius
            CCSlider {
                title: "Sound"; leading: "speaker.fill"; trailing: "speaker.wave.3.fill"; button: "airplayaudio"
                ink: cc.ink
                value: SystemStatus.volume; onMoved: (v) => SystemStatus.setVolume(v)
            }
        }
        Repeater {   // edit mode: two more rows of empty 64 pt slots on the same pitch
            model: cc.editing ? Tokens.controlCenterEditEmptyRows * Tokens.controlCenterColumns : 0
            CCTile {
                required property int index
                col: index % Tokens.controlCenterColumns; row: 6 + Math.floor(index / Tokens.controlCenterColumns)
                hollow: true
                Component.onCompleted: Qt.callLater(cc.syncBlur)
                Component.onDestruction: Qt.callLater(cc.syncBlur)
            }
        }
        CCTile {
            editing: cc.editing
            fixedHeight: Tokens.controlCenterEditButtonHeight; widthOverride: Tokens.controlCenterEditButtonWidth
            removable: false
            yOverride: (cc.editing ? (6 + Tokens.controlCenterEditEmptyRows) * step - Tokens.controlCenterGap
                                   : soundTile.y + soundTile.height) + Tokens.controlCenterEditButtonGap
            onYChanged: Qt.callLater(cc.syncBlur)
            Text { anchors.centerIn: parent; text: cc.editing ? "Done" : "Edit Controls"; font: Tokens.bodyStyleEmphasizedFont; color: cc.ink }
            MouseArea { anchors.fill: parent; onClicked: cc.editing = !cc.editing }
        }
    }
}
