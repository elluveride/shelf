import QtQuick
import ShelfKit
import ShelfShell

// The content of one Control Center control, by catalog id (CCLayout.catalog()). Live controls are wired to
// SystemStatus/ShellState; the rest render their catalog glyph and title. `preview` = gallery thumbnail
// (same drawing, no interaction).
Item {
    id: m
    anchors.fill: parent
    property string controlId
    readonly property var info: CCLayout.info(controlId)
    property bool preview: false
    property color ink: Tokens.ccLabel
    property color ink2: Tokens.ccLabelSecondary
    enabled: !preview
    signal detailRequested(string kind)

    Loader {
        anchors.fill: parent
        sourceComponent: {
            switch (m.controlId) {
            case "wifi": return wifi
            case "bluetooth": return bluetooth
            case "airdrop": return airdrop
            case "focus": return focus
            case "nowplaying": return nowPlaying
            case "darkmode": return darkMode
            case "display": return display
            case "sound": return sound
            }
            switch (m.info.kind) {
            case "wide": return wide
            case "big": return big
            case "battery": return battery
            case "slider": return display
            }
            return circle
        }
    }

    Component {
        id: wifi
        CCWide {
            symbol: SystemStatus.wifiEnabled ? "wifi" : "wifi.slash"; title: "Wi-Fi"
            subtitle: !SystemStatus.wifiAvailable ? qsTr("Not Available")
                      : SystemStatus.wifiSsid || (SystemStatus.wifiEnabled ? qsTr("Not Connected") : qsTr("Off"))
            on: SystemStatus.wifiAvailable && SystemStatus.wifiEnabled; ink: m.ink; ink2: m.ink2
            onToggled: if (SystemStatus.wifiAvailable) SystemStatus.setWifiEnabled(!SystemStatus.wifiEnabled)
            hasDetail: !m.preview; onDetailRequested: m.detailRequested("wifi")
        }
    }
    Component {
        id: bluetooth
        CCWide {
            symbol: "bluetooth"; title: "Bluetooth"
            subtitle: !SystemStatus.bluetoothAvailable ? qsTr("Not Available") : SystemStatus.bluetoothOn ? qsTr("On") : qsTr("Off")
            on: SystemStatus.bluetoothAvailable && SystemStatus.bluetoothOn; ink: m.ink; ink2: m.ink2
            onToggled: if (SystemStatus.bluetoothAvailable) SystemStatus.setBluetoothOn(!SystemStatus.bluetoothOn)
            hasDetail: !m.preview; onDetailRequested: m.detailRequested("bluetooth")
        }
    }
    Component {
        id: airdrop
        CCWide { symbol: "airdrop"; title: "AirDrop"; subtitle: "Contacts Only"; on: true; ink: m.ink; ink2: m.ink2 }
    }
    Component {
        id: focus
        // the Focus that is on, else Do Not Disturb; the label opens the list of modes
        CCWide {
            readonly property var mode: ShellSettings.activeFocus
            symbol: mode.icon || "moon.fill"; title: "Focus"; ink: m.ink; ink2: m.ink2
            on: ShellSettings.activeFocusId !== ""
            subtitle: mode.name || ""
            onToggled: ShellSettings.setActiveFocus(on ? "" : "dnd")
            hasDetail: !m.preview; onDetailRequested: m.detailRequested("focus")
        }
    }
    Component {
        id: nowPlaying
        NowPlaying { ink: m.ink }
    }
    Component {
        id: darkMode
        CCCircle { symbol: "circle.lefthalf.filled"; ink: m.ink; on: Tokens.dark; onToggled: ShellState.dark = !ShellState.dark }
    }
    Component {
        id: display
        CCSlider {
            title: "Display"; leading: "sun.min"; trailing: "sun.max"; ink: m.ink
            value: SystemStatus.brightness; onMoved: (v) => SystemStatus.setBrightness(v)
        }
    }
    Component {
        id: sound
        CCSlider {
            title: "Sound"; leading: "speaker.fill"; trailing: "speaker.wave.3.fill"; button: "airplayaudio"; ink: m.ink
            value: SystemStatus.volume; onMoved: (v) => SystemStatus.setVolume(v)
            onButtonClicked: m.detailRequested("sound")
        }
    }
    Component {
        id: circle
        CCCircle {
            // controls with something to run (SystemActions): the rest are drawn, as macOS draws unavailable ones
            readonly property string action: ({ hidedock: "hidedock", screenshot: "screenshot-tools", lockscreen: "lock" })[m.controlId] || ""
            symbol: m.info.symbol || ""; ink: m.ink
            on: action !== "" && !!SystemActions.states[action]
            onToggled: {
                if (action === "") return
                if (action !== "hidedock") ShellState.controlCenterOpen = false
                SystemActions.run(action)
            }
        }
    }
    Component {
        id: wide
        CCWide { symbol: m.info.symbol || ""; title: m.info.title || ""; titleLines: 2; on: false; ink: m.ink; ink2: m.ink2 }
    }
    Component {
        id: big   // 2x2 module: glyph top-left, title bottom-left (Scene or Accessory, Start Screen Saver)
        Item {
            SFSymbol {
                x: Tokens.controlCenterWideIconInset; y: Tokens.controlCenterWideIconInset
                name: m.info.symbol || ""; pointSize: Tokens.controlCenterWideGlyph; color: m.ink
            }
            Text {
                anchors { left: parent.left; right: parent.right; bottom: parent.bottom; margins: Tokens.controlCenterWideIconInset }
                text: m.info.title || ""; font: Tokens.bodyStyleEmphasizedFont; color: m.ink
                wrapMode: Text.Wrap; maximumLineCount: 2; elide: Text.ElideRight
            }
        }
    }
    Component {
        id: battery
        Item {
          Row {
            anchors.centerIn: parent
            spacing: 6
            SFSymbol { anchors.verticalCenter: parent.verticalCenter; name: "battery.100"; pointSize: Tokens.controlCenterWideGlyph; color: m.ink }
            Text {
                anchors.verticalCenter: parent.verticalCenter
                text: (SystemStatus.hasBattery ? SystemStatus.batteryPercent : 100) + "%"
                font: Tokens.bodyStyleEmphasizedFont; color: m.ink
            }
          }
        }
    }
}
