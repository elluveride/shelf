import QtQuick
import QtQuick.Effects
import QtQuick.Window
import ShelfKit
import ShelfSettings

// Wallpaper > Screen Saver: the wallpaper in a slow drift over the lock screen (docs/screen-saver.md). The times are the
// lock screen's own (kscreenlocker, Power backend); nothing here changes when the session locks or asks for the password.
Column {
    id: pane
    property string paneId
    signal navigate(string target)
    width: parent ? parent.width : 0
    spacing: Tokens.settingsGroupGap

    readonly property var all: AssetPaths.wallpapers()
    readonly property string setName: ShellSettings.screenSaverWallpaper || ShellSettings.wallpaper
    function picture(night) {   // as shell/Main.qml's saverPicture()
        const v = ShellSettings.screenSaverVariant
        const dark = v === "time" ? night : v === "desktop" && ShellSettings.wallpaperVariant !== "auto" && setName === ShellSettings.wallpaper
            ? ShellSettings.wallpaperVariant === "dark" : v === "dark" || (v === "desktop" && Tokens.dark)
        return AssetPaths.wallpaper(setName, dark)
    }
    function minutes(m) {
        if (m === 0) return qsTr("Never")
        if (m < 60) return m === 1 ? qsTr("For 1 minute") : qsTr("For %1 minutes").arg(m)
        return m === 60 ? qsTr("For 1 hour") : qsTr("For %1 hours").arg(m / 60)
    }

    component Saver: SaverPicture {
        light: pane.picture(false); dark: pane.picture(true)
        clockVisible: ShellSettings.screenSaverClock
        clockWeight: ShellSettings.lockScreenClockWeight
        still: ShellSettings.reduceMotion
        chosenFont: ShellSettings.font
    }

    Item {
        width: parent.width
        height: Tokens.settingsWallpaperPreviewHeight
        Rectangle { id: corners; anchors.fill: frame; radius: Tokens.controlRadius; visible: false; layer.enabled: true }
        Item {
            id: frame
            objectName: "saverPreview"
            anchors.horizontalCenter: parent.horizontalCenter
            width: Tokens.settingsWallpaperPreviewWidth; height: parent.height
            opacity: ShellSettings.screenSaverEnabled ? 1 : Tokens.settingsDisabledOpacity
            layer.enabled: true
            layer.effect: MultiEffect { maskEnabled: true; maskSource: corners }
            Accessible.role: Accessible.Graphic
            Accessible.name: qsTr("Screen saver preview")
            Saver {   // a whole display made small: its clock is laid out for one
                width: Screen.width; height: width * frame.height / frame.width
                transformOrigin: Item.TopLeft
                scale: frame.width / width
                playing: frame.Window.active   // only while someone looks at it
            }
        }
    }

    Group {
        SettingRow {
            label: qsTr("Show as screen saver")
            detail: qsTr("The wallpaper moves slowly over the lock screen. Any key or the pointer ends it.")
            Switch {
                objectName: "saverSwitch"
                checked: ShellSettings.screenSaverEnabled
                onToggled: (value) => ShellSettings.screenSaverEnabled = value
            }
        }
        SettingRow {
            label: qsTr("Start when inactive")
            PopupButton {
                options: {
                    const list = Power.screenSaverOptions.slice(), now = Power.screenSaverMinutes
                    if (!list.includes(now)) list.push(now)
                    return list.map((v) => ({ value: v, text: pane.minutes(v) }))
                }
                value: Power.screenSaverMinutes
                onActivated: (v) => Power.setScreenSaverMinutes(v)
            }
        }
    }
    Group {
        SettingRow {
            label: qsTr("Screen saver wallpaper")
            PopupButton {
                options: [{ value: "", text: qsTr("Same as Desktop") }].concat(pane.all.map((w) => ({ value: w.name, text: w.title })))
                value: ShellSettings.screenSaverWallpaper
                onActivated: (v) => ShellSettings.screenSaverWallpaper = v
            }
        }
        SettingRow {
            label: qsTr("Screen saver appearance")
            PopupButton {
                options: [{ value: "desktop", text: qsTr("Automatic") }, { value: "light", text: qsTr("Light") }, { value: "dark", text: qsTr("Dark") },
                          { value: "time", text: qsTr("Time of Day") }]
                value: ShellSettings.screenSaverVariant
                onActivated: (v) => ShellSettings.screenSaverVariant = v
            }
        }
        SettingRow {
            label: qsTr("Show with clock")
            Switch {
                checked: ShellSettings.screenSaverClock
                onToggled: (value) => ShellSettings.screenSaverClock = value
            }
        }
        SettingRow {
            label: qsTr("Show screen saver on")
            detail: ShellSettings.screenSaverDisplays === "main" ? qsTr("The other displays stay black.") : ""
            PopupButton {
                options: [{ value: "all", text: qsTr("All Displays") }, { value: "main", text: qsTr("Main Display") }]
                value: ShellSettings.screenSaverDisplays
                onActivated: (v) => ShellSettings.screenSaverDisplays = v
            }
        }
    }
    Row {
        anchors.right: parent.right
        spacing: 8
        PushButton { text: qsTr("Lock Screen Settings…"); onClicked: pane.navigate("lock-screen") }
        PushButton { objectName: "saverFullPreview"; text: qsTr("Preview"); onClicked: full.open() }
    }
    Text {
        x: Tokens.settingsGroupPadding
        width: parent.width - 2 * x
        text: qsTr("The screen saver is part of the lock screen, so the computer is protected as set in Lock Screen settings. Started from a hot corner or Spotlight, it needs the password at once.")
        font: Tokens.subheadlineStyleFont
        color: Tokens.labelSecondary
        wrapMode: Text.WordWrap
    }

    // Preview: an ordinary full-screen window that locks nothing. A key, the pointer, another window or a minute ends it.
    Window {
        id: full
        objectName: "saverFullWindow"
        property point from: Qt.point(-1, -1)
        function open() { from = Qt.point(-1, -1); settle.restart(); showFullScreen(); requestActivate() }
        title: qsTr("Screen Saver")
        color: "black"
        visible: false
        onActiveChanged: if (!active && !settle.running) close()
        Timer { id: settle; interval: 1000 }
        Timer { interval: 60000; running: full.visible; onTriggered: full.close() }
        Loader {
            anchors.fill: parent
            active: full.visible
            focus: true
            sourceComponent: Saver {
                focus: true
                Keys.onPressed: (e) => { e.accepted = true; full.close() }
                MouseArea {
                    anchors.fill: parent
                    hoverEnabled: true
                    cursorShape: Qt.BlankCursor
                    onPressed: full.close()
                    onPositionChanged: (m) => {
                        if (full.from.x < 0 || settle.running) full.from = Qt.point(m.x, m.y)
                        else if (Math.abs(m.x - full.from.x) + Math.abs(m.y - full.from.y) > 4) full.close()
                    }
                }
            }
        }
    }
}
