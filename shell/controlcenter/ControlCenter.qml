import QtQuick
import QtQuick.Window
import ShelfKit
import ShelfShell

// Control Center (IDEA.md 5.3). Golden Gate: no container panel; every module is its own clear-glass tile
// floating under the menu bar (ref 02, 04). Grid 4 x 62 pt cells, 12.5 pt gaps (measured from ref 04 @2x).
// Each tile is a separate layer surface so shelf-glass can give it its own rounded glass.
QtObject {
    id: cc
    property var screen
    readonly property bool open: ShellState.controlCenterOpen
    readonly property color ink: Tokens.dark ? Qt.rgba(1, 1, 1, 0.95) : Qt.rgba(0, 0, 0, 0.85)
    readonly property color ink2: Tokens.dark ? Qt.rgba(1, 1, 1, 0.6) : Qt.rgba(0, 0, 0, 0.5)

    // Outside-click catcher, below the tiles (top layer vs. overlay), clear of the menu bar's exclusive zone.
    property Window catcher: Window {
        id: catcherWin
        screen: cc.screen
        width: screen ? screen.width : 1440
        height: screen ? screen.height : 900
        color: "transparent"
        title: "shelf-cc-catcher"
        visible: false
        Component.onCompleted: {
            LayerShell.configure(catcherWin, "shelf-cc-catcher", ["top", "bottom", "left", "right"], 0, "top", "exclusive")
            visible = Qt.binding(() => cc.open)
        }
        Item {
            anchors.fill: parent
            focus: true
            Keys.onEscapePressed: ShellState.controlCenterOpen = false
            MouseArea { anchors.fill: parent; onPressed: ShellState.controlCenterOpen = false }
        }
    }

    property list<QtObject> tiles: [
        CCTile {
            screen: cc.screen; col: 0; row: 0; cols: 2
            CCWide {
                symbol: SystemStatus.wifiEnabled || ShellState.demo ? "wifi" : "wifi.slash"; title: "Wi-Fi"
                subtitle: SystemStatus.wifiSsid || (ShellState.demo ? "Campbell-5G" : (SystemStatus.wifiEnabled ? "Not Connected" : "Off"))
                on: SystemStatus.wifiEnabled || ShellState.demo; ink: cc.ink; ink2: cc.ink2
                onToggled: SystemStatus.setWifiEnabled(!SystemStatus.wifiEnabled)
            }
        },
        CCTile {
            screen: cc.screen; col: 0; row: 1; cols: 2
            CCWide {
                symbol: "bluetooth"; title: "Bluetooth"; subtitle: SystemStatus.bluetoothOn ? "On" : "Off"
                on: SystemStatus.bluetoothOn; ink: cc.ink; ink2: cc.ink2
                onToggled: SystemStatus.setBluetoothOn(!SystemStatus.bluetoothOn)
            }
        },
        CCTile {
            screen: cc.screen; col: 2; row: 0; cols: 2; rows: 2
            NowPlaying { ink: cc.ink; ink2: cc.ink2 }
        },
        CCTile {
            screen: cc.screen; col: 0; row: 2; cols: 2
            CCWide { symbol: "airdrop"; title: "AirDrop"; subtitle: "Contacts Only"; on: true; ink: cc.ink; ink2: cc.ink2 }
        },
        CCTile { screen: cc.screen; col: 2; row: 2; CCCircle { symbol: "sidebar.left"; ink: cc.ink } },
        CCTile { screen: cc.screen; col: 3; row: 2; CCCircle { symbol: "rectangle.on.rectangle"; ink: cc.ink } },
        CCTile {
            screen: cc.screen; col: 0; row: 3
            CCCircle { symbol: "circle.lefthalf.filled"; ink: cc.ink; on: Tokens.dark; onToggled: ShellState.dark = !ShellState.dark }
        },
        CCTile { screen: cc.screen; col: 1; row: 3; CCCircle { symbol: "menubar.dock.rectangle"; ink: cc.ink } },
        CCTile {
            screen: cc.screen; col: 2; row: 3; cols: 2
            CCWide { symbol: "moon.fill"; title: "Focus"; on: false; ink: cc.ink; ink2: cc.ink2 }
        },
        CCTile {
            screen: cc.screen; col: 0; row: 4; cols: 4
            CCSlider {
                title: "Display"; leading: "sun.min"; trailing: "sun.max"; ink: cc.ink; ink2: cc.ink2
                value: SystemStatus.brightness; onMoved: (v) => SystemStatus.setBrightness(v)
            }
        },
        CCTile {
            screen: cc.screen; col: 0; row: 5; cols: 4
            CCSlider {
                title: "Sound"; leading: "speaker.fill"; trailing: "speaker.wave.3.fill"; button: "airplayaudio"
                ink: cc.ink; ink2: cc.ink2
                value: SystemStatus.volume; onMoved: (v) => SystemStatus.setVolume(v)
            }
        },
        CCTile {
            screen: cc.screen; col: 1; row: 6; cols: 2; fixedHeight: Tokens.controlCenterEditButtonHeight
            widthOverride: editText.implicitWidth + 24
            Text { id: editText; anchors.centerIn: parent; text: "Edit Controls"; font: Tokens.subheadlineStyleEmphasizedFont; color: cc.ink }
        }
    ]
}
