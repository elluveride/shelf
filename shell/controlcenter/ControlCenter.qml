import QtQuick
import QtQuick.Window
import ShelfKit
import ShelfShell

// Control Center (IDEA.md 5.3). Golden Gate: no container panel; every module is its own clear-glass tile
// floating under the menu bar (ref 02, 04). Grid 4 x 62 pt cells, 12.5 pt gaps (measured from ref 04 @2x).
// One full-screen "shelf-cc" surface below the menu bar: shelf-glass draws a rounded glass tile for every
// separate rect of its blur region, and clicks outside the tiles close it.
Window {
    id: cc
    width: screen ? screen.width : 1440
    height: screen ? screen.height - Tokens.menuBarHeight : 876
    color: "transparent"
    title: "shelf-cc"
    visible: false
    readonly property color ink: Tokens.dark ? Qt.rgba(1, 1, 1, 0.95) : Qt.rgba(0, 0, 0, 0.85)
    readonly property color ink2: Tokens.dark ? Qt.rgba(1, 1, 1, 0.6) : Qt.rgba(0, 0, 0, 0.5)

    Component.onCompleted: {
        LayerShell.configure(cc, "shelf-cc", ["top", "bottom", "left", "right"], 0, "overlay", "exclusive")
        visible = Qt.binding(() => ShellState.controlCenterOpen)
    }
    onVisibleChanged: if (visible) { syncBlur(); keys.forceActiveFocus(); appear.restart() }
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
        Keys.onEscapePressed: ShellState.controlCenterOpen = false
    }

    Item {
        id: grid
        readonly property real step: Tokens.controlCenterCell + Tokens.controlCenterGap
        width: Tokens.controlCenterColumns * step - Tokens.controlCenterGap
        height: 7 * step
        x: cc.width - width - Tokens.controlCenterRightMargin
        y: Tokens.controlCenterTopGap
        // the glass itself can't fade (compositor-side); content fades/scales in over it
        ParallelAnimation {
            id: appear
            NumberAnimation { target: grid; property: "opacity"; from: 0; to: 1; duration: Tokens.popoverDuration; easing.type: Easing.OutCubic }
            NumberAnimation { target: grid; property: "scale"; from: Tokens.popoverScaleFrom; to: 1; duration: Tokens.popoverDuration; easing.type: Easing.OutCubic }
        }

        CCTile {
            col: 0; row: 1; cols: 2
            CCWide {
                symbol: "bluetooth"; title: "Bluetooth"; subtitle: SystemStatus.bluetoothOn ? "On" : "Off"
                on: SystemStatus.bluetoothOn; ink: cc.ink; ink2: cc.ink2
                onToggled: SystemStatus.setBluetoothOn(!SystemStatus.bluetoothOn)
            }
        }
        CCTile {
            col: 0; row: 0; cols: 2
            CCWide {
                symbol: SystemStatus.wifiEnabled || ShellState.demo ? "wifi" : "wifi.slash"; title: "Wi-Fi"
                subtitle: SystemStatus.wifiSsid || (ShellState.demo ? "Campbell-5G" : (SystemStatus.wifiEnabled ? "Not Connected" : "Off"))
                on: SystemStatus.wifiEnabled || ShellState.demo; ink: cc.ink; ink2: cc.ink2
                onToggled: SystemStatus.setWifiEnabled(!SystemStatus.wifiEnabled)
            }
        }
        CCTile {
            col: 2; row: 0; cols: 2; rows: 2
            NowPlaying { ink: cc.ink; ink2: cc.ink2 }
        }
        CCTile {
            col: 0; row: 2; cols: 2
            CCWide { symbol: "airdrop"; title: "AirDrop"; subtitle: "Contacts Only"; on: true; ink: cc.ink; ink2: cc.ink2 }
        }
        CCTile { col: 2; row: 2; CCCircle { symbol: "sidebar.left"; ink: cc.ink } }
        CCTile { col: 3; row: 2; CCCircle { symbol: "rectangle.on.rectangle"; ink: cc.ink } }
        CCTile {
            col: 0; row: 3
            CCCircle { symbol: "circle.lefthalf.filled"; ink: cc.ink; on: Tokens.dark; onToggled: ShellState.dark = !ShellState.dark }
        }
        CCTile { col: 1; row: 3; CCCircle { symbol: "menubar.dock.rectangle"; ink: cc.ink } }
        CCTile {
            col: 2; row: 3; cols: 2
            CCWide { symbol: "moon.fill"; title: "Focus"; on: false; ink: cc.ink; ink2: cc.ink2 }
        }
        CCTile {
            col: 0; row: 4; cols: 4
            CCSlider {
                title: "Display"; leading: "sun.min"; trailing: "sun.max"; ink: cc.ink; ink2: cc.ink2
                value: SystemStatus.brightness; onMoved: (v) => SystemStatus.setBrightness(v)
            }
        }
        CCTile {
            col: 0; row: 5; cols: 4
            CCSlider {
                title: "Sound"; leading: "speaker.fill"; trailing: "speaker.wave.3.fill"; button: "airplayaudio"
                ink: cc.ink; ink2: cc.ink2
                value: SystemStatus.volume; onMoved: (v) => SystemStatus.setVolume(v)
            }
        }
        CCTile {
            col: 1; row: 6; cols: 2; fixedHeight: Tokens.controlCenterEditButtonHeight
            widthOverride: editText.implicitWidth + 24
            Text { id: editText; anchors.centerIn: parent; text: "Edit Controls"; font: Tokens.subheadlineStyleEmphasizedFont; color: cc.ink }
        }
    }
}
