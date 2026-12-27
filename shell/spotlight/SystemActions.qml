pragma Singleton
import QtQuick
import ShelfShell
import "Actions.js" as Actions

// Runs the system actions of Actions.js (Spotlight's Actions scope; Control Center's one-shot controls).
QtObject {
    id: self
    readonly property var states: ({
        darkmode: ShellState.dark, dnd: ShellSettings.doNotDisturbActive, mute: SystemStatus.volume <= 0,
        wifi: SystemStatus.wifiEnabled, bluetooth: SystemStatus.bluetoothOn, hidedock: ShellSettings.dockAutohide })
    readonly property var hidden: [SystemStatus.wifiAvailable ? "" : "wifi", SystemStatus.bluetoothAvailable ? "" : "bluetooth",
                                     UserSwitch.available ? "" : "switch-user"]
    function search(query) { return Actions.search(query, states, hidden) }

    // The caller closes its own surface first. Captures and window effects wait until that has faded out.
    property string pending: ""
    property Timer later: Timer { interval: 350; onTriggered: { const id = self.pending; self.pending = ""; self.now(id) } }
    function run(id) {
        if (["screenshot", "screenshot-area", "mission-control", "desktop"].includes(id)) { pending = id; later.restart() }
        else now(id)
    }
    function now(id) {
        switch (id) {
        case "darkmode": ShellState.dark = !ShellState.dark; break
        case "dnd": ShellSettings.setActiveFocus(ShellSettings.doNotDisturbActive ? "" : "dnd"); break
        case "mute": ShellState.mediaKey("volume-mute"); break
        case "wifi": SystemStatus.setWifiEnabled(!SystemStatus.wifiEnabled); break
        case "bluetooth": SystemStatus.setBluetoothOn(!SystemStatus.bluetoothOn); break
        case "hidedock": ShellSettings.dockAutohide = !ShellSettings.dockAutohide; break
        case "screenshot": ShellState.screenshotRequested(3); break
        case "screenshot-area": ShellState.screenshotRequested(4); break
        case "screenshot-tools": AppsModel.launch("org.shelf.screenshot"); break
        case "mission-control": ShellState.kwinShortcut("Shelf Mission Control"); break
        case "desktop": ShellState.setDesktopRevealed(!ShellState.desktopRevealed); break
        case "edit-widgets": WidgetsModel.openEditor("desktop"); break
        case "forcequit": ShellState.showForceQuit(); break
        case "empty-trash": ShellState.emptyTrash(); break
        case "clear-clipboard": ClipboardHistory.clear(); break
        default: ShellState.sessionAction(id)   // lock, screensaver, switch-user, sleep, restart, shutdown, logout
        }
    }
}
