import QtQuick
import ShelfKit
import ShelfShell

// The content of one Control Center control, by catalog id (CCLayout.catalog()): every one does something, either with a
// component of its own or through `actions`. What can't work on this computer (no Bluetooth adapter, no display that
// can be dimmed) says so or is dimmed. `preview` = gallery thumbnail (same drawing, no interaction).
Item {
    id: m
    anchors.fill: parent
    property string controlId
    readonly property var info: CCLayout.info(controlId)
    property bool preview: false
    property color ink: Tokens.ccLabel
    property color ink2: Tokens.ccLabelSecondary
    enabled: !preview
    Component.onCompleted: if (controlId === "switchuser") UserSwitch.refresh()   // somebody may have been added or deleted
    signal detailRequested(string kind)

    Loader {
        anchors.fill: parent
        sourceComponent: {
            switch (m.controlId) {
            case "wifi": return wifi
            case "bluetooth": return bluetooth
            case "focus": return focus
            case "nowplaying": return nowPlaying
            case "darkmode": return darkMode
            case "display": return display
            case "sound": return sound
            case "keylight": return keyLight
            case "battery": return battery
            }
            return m.info.kind === "wide" ? wide : circle
        }
    }

    // One-click controls. keepOpen: Control Center stays, as for a switch
    readonly property var actions: ({
        hidedock: { run: () => SystemActions.run("hidedock"), on: ShellSettings.dockAutohide, keepOpen: true },
        mute: { run: () => SystemStatus.stepVolume(0), on: SystemStatus.volume <= 0, keepOpen: true },
        nightshift: { run: () => NightLight.toggle(), on: NightLight.on, keepOpen: true, off: !NightLight.available },
        recording: { run: () => Recording.active ? Recording.stop() : SystemActions.run("screenshot-tools"), on: Recording.active },
        screenshot: { run: () => SystemActions.run("screenshot-tools") },
        missioncontrol: { run: () => SystemActions.run("mission-control") },
        showdesktop: { run: () => SystemActions.run("desktop"), on: ShellState.desktopRevealed },
        tilewindows: { run: () => GlassLink.tileWindow(WindowTracker.frontWindowId(), "left-right"), off: WindowTracker.activeAppId === "" },
        lockscreen: { run: () => SystemActions.run("lock") },
        switchuser: { run: () => SystemActions.run("switch-user"), off: !UserSwitch.available },
        sleep: { run: () => SystemActions.run("sleep") }
    })
    readonly property var action: actions[controlId] || ({})
    readonly property bool usable: preview || !action.off
    function act() {
        const a = action
        if (!a.run || a.off) return
        if (!a.keepOpen) ShellState.controlCenterOpen = false
        a.run()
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
        id: focus
        // the Focus that is on, else Do Not Disturb; the label opens the list of modes
        CCWide {
            readonly property var mode: ShellSettings.activeFocus
            symbol: mode.icon || "moon.fill"; glyph: Tokens.controlCenterFocusGlyph; title: "Focus"; ink: m.ink; ink2: m.ink2
            on: ShellSettings.activeFocusId !== ""
            subtitle: mode.name || ""
            onToggled: ShellSettings.setActiveFocus(on ? "" : "dnd")
            hasDetail: !m.preview; onDetailRequested: m.detailRequested("focus")
        }
    }
    Component {
        id: nowPlaying
        NowPlaying { ink: m.ink; onDetailRequested: m.detailRequested("nowplaying") }
    }
    Component {
        id: darkMode
        CCCircle { accessibleName: m.info.title || ""; symbol: "circle.lefthalf.filled"; ink: m.ink; on: Tokens.dark; onToggled: ShellState.dark = !ShellState.dark }
    }
    Component {
        id: display
        CCSlider {
            title: "Display"; leading: "sun.min.fill"; trailing: "sun.max.fill"; ink: m.ink
            enabled: m.preview || SystemStatus.canDim; opacity: enabled ? 1 : Tokens.settingsDisabledOpacity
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
    Component {   // only where the keyboard has a light (CCLayout.extras); the slider is in its detail
        id: keyLight
        CCCircle {
            accessibleName: m.info.title || ""; symbol: SystemStatus.keyLight > 0 || m.preview ? "light.max" : "light.min"; ink: m.ink
            onToggled: m.detailRequested("keylight")
        }
    }
    Component {
        id: circle
        CCCircle {
            accessibleName: m.info.title || ""
            symbol: m.info.symbol || ""; ink: m.ink
            on: !m.preview && !!m.action.on
            opacity: m.usable ? 1 : Tokens.settingsDisabledOpacity
            onToggled: m.act()
        }
    }
    Component {
        id: wide
        CCWide {
            symbol: m.info.symbol || ""; title: m.info.title || ""; titleLines: 2; on: false; ink: m.ink; ink2: m.ink2
            opacity: m.usable ? 1 : Tokens.settingsDisabledOpacity
            hasDetail: true; onToggled: m.act(); onDetailRequested: m.act()   // one button, label included
        }
    }
    Component {   // offered only on a computer with a battery (CCGallery.qml); a click opens its settings
        id: battery
        Item {
            Row {
                anchors.centerIn: parent
                spacing: 6
                SFSymbol { anchors.verticalCenter: parent.verticalCenter; name: "battery.100"; pointSize: Tokens.controlCenterWideGlyph; color: m.ink }
                Text {
                    anchors.verticalCenter: parent.verticalCenter
                    text: SystemStatus.hasBattery ? SystemStatus.batteryPercent + "%" : qsTr("No Battery")
                    font: Tokens.bodyStyleEmphasizedFont; color: m.ink
                }
            }
            MouseArea {
                anchors.fill: parent
                enabled: SystemStatus.hasBattery
                onClicked: { AppsModel.launch("org.shelf.settings", ["--pane", "battery"]); ShellState.controlCenterOpen = false }
            }
        }
    }
}
