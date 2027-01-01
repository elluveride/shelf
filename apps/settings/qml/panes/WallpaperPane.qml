import QtQuick
import QtQuick.Effects
import ShelfKit
import ShelfSettings

// Wallpaper: the sets installed in the asset pack (or the FOSS placeholder). Choosing one changes the running
// shell's desktop at once (shell.conf [Desktop] wallpaper); dynamic sets offer Automatic / Light / Dark.
Column {
    id: pane
    property string paneId
    signal navigate(string target)
    spacing: 14
    // Wallpaper Engine's, read again when the window comes to the front: Steam may have brought new ones
    property var engine: AssetPaths.engineWallpapers()
    readonly property bool front: Window.active
    onFrontChanged: if (front) engine = AssetPaths.engineWallpapers()
    readonly property string playerCommand: "yay -S linux-wallpaperengine-git"
    readonly property bool live: !!currentSet && currentSet.type !== undefined
    readonly property var all: AssetPaths.wallpapers().concat(engine.wallpapers)
    // Show on all Spaces off: what is chosen here is for the Space this window is on
    Binding { target: Spaces; property: "watching"; value: !ShellSettings.wallpaperOnAllSpaces }
    readonly property string space: ShellSettings.wallpaperOnAllSpaces ? "" : (Spaces.shown[Screen.name] || Spaces.current)
    readonly property string chosen: space !== "" && ShellSettings.spaceWallpapers[space] || ShellSettings.wallpaper
    function choose(name) { if (space !== "") ShellSettings.setSpaceWallpaper(space, name); else ShellSettings.wallpaper = name }
    readonly property var currentSet: {
        for (let i = 0; i < all.length; ++i)
            if (all[i].name === chosen)
                return all[i]
        return all.length ? all[0] : null
    }
    function frame(w) {
        if (!w) return ""
        const v = ShellSettings.wallpaperVariant
        return v === "light" ? w.light : v === "dark" ? w.dark : (Tokens.dark ? w.dark : w.light)
    }

    component Thumb: Item {
        id: th
        property url source
        property real radius: 7
        Image {
            id: img
            anchors.fill: parent
            source: th.source
            sourceSize: Qt.size(width * 2, height * 2)
            fillMode: Image.PreserveAspectCrop
            asynchronous: true
            visible: false
        }
        Rectangle { id: thMask; anchors.fill: parent; radius: th.radius; visible: false; layer.enabled: true }
        MultiEffect { anchors.fill: parent; source: img; maskEnabled: true; maskSource: thMask }
        Rectangle { anchors.fill: parent; radius: th.radius; color: "transparent"; border.width: 1; border.color: Qt.rgba(0, 0, 0, 0.1) }
    }

    // current wallpaper + its options
    Item {
        width: parent.width
        height: Tokens.settingsWallpaperPreviewHeight + 44
        Thumb {
            x: -4; y: 2
            width: Tokens.settingsWallpaperPreviewWidth; height: Tokens.settingsWallpaperPreviewHeight
            source: pane.frame(pane.currentSet)
        }
        Column {
            x: Tokens.settingsWallpaperPreviewWidth + 6
            width: parent.width - x + 4
            spacing: 10
            Group {
                SettingRow {
                    label: pane.currentSet ? pane.currentSet.title : ""
                    PopupButton {
                        enabled: !!pane.currentSet && pane.currentSet.dynamic
                        options: [{ value: "auto", text: qsTr("Automatic") }, { value: "light", text: qsTr("Light") },
                                  { value: "dark", text: qsTr("Dark") }]
                        value: pane.currentSet && pane.currentSet.dynamic ? ShellSettings.wallpaperVariant : "auto"
                        text: pane.live ? qsTr("Live") : pane.currentSet && !pane.currentSet.dynamic ? qsTr("Still")
                            : ({ auto: qsTr("Automatic"), light: qsTr("Light"), dark: qsTr("Dark") })[ShellSettings.wallpaperVariant] || qsTr("Automatic")
                        onActivated: (v) => ShellSettings.wallpaperVariant = v
                    }
                }
                SettingRow {
                    label: qsTr("Show on all Spaces")
                    detail: pane.space !== "" ? qsTr("Choosing one below changes %1 only.").arg(Spaces.names[pane.space] || "") : ""
                    Switch {
                        objectName: "allSpaces"
                        checked: ShellSettings.wallpaperOnAllSpaces
                        onToggled: (v) => {
                            if (v) ShellSettings.wallpaper = pane.chosen   // the one that is seen becomes everybody's
                            ShellSettings.wallpaperOnAllSpaces = v
                        }
                    }
                }
            }
            Row {
                anchors.right: parent.right
                spacing: 8
                PushButton { text: qsTr("Screen Saver…"); onClicked: pane.navigate("wallpaper/screen-saver") }
                PushButton { text: qsTr("Clock Appearance…"); onClicked: pane.navigate("wallpaper/clock") }
            }
        }
    }
    Group {
        visible: pane.live
        SettingRow {
            label: qsTr("Frame rate")
            detail: qsTr("A live wallpaper keeps the graphics card busy. Less is easier on it.")
            PopupButton {
                options: [{ value: 15, text: qsTr("15 per second") }, { value: 30, text: qsTr("30 per second") }, { value: 60, text: qsTr("60 per second") }]
                value: ShellSettings.engineFps
                text: qsTr("%1 per second").arg(ShellSettings.engineFps)
                onActivated: (v) => ShellSettings.engineFps = v
            }
        }
        SettingRow {
            label: qsTr("Play the wallpaper's sound")
            Switch { checked: ShellSettings.engineSound; onToggled: ShellSettings.engineSound = !ShellSettings.engineSound }
        }
        SettingRow {
            label: qsTr("Move to music")
            detail: qsTr("Wallpapers made for it react to what your computer plays.")
            Switch { checked: ShellSettings.engineReacts; onToggled: ShellSettings.engineReacts = !ShellSettings.engineReacts }
        }
    }
    Text {
        width: parent.width
        visible: pane.live && pane.space !== ""
        text: qsTr("A live wallpaper shows its picture here. It plays when it is shown on all Spaces.")
        font: Tokens.subheadlineStyleFont; color: Tokens.labelSecondary; wrapMode: Text.WordWrap
    }
    Text {
        width: parent.width
        visible: pane.live && !!pane.currentSet.failed
        text: qsTr("This wallpaper couldn't be played, so its picture is shown instead. %1").arg(pane.currentSet && pane.currentSet.problem || "")
        textFormat: Text.PlainText
        font: Tokens.subheadlineStyleFont; color: Tokens.labelSecondary; wrapMode: Text.Wrap; maximumLineCount: 4; elide: Text.ElideRight
    }
    Rectangle { x: -Tokens.settingsContentMargin; width: parent.width + 2 * Tokens.settingsContentMargin; height: 1; color: Tokens.separator }

    Repeater {
        model: [{ title: qsTr("Dynamic Wallpapers"), dynamic: true }, { title: qsTr("Pictures"), dynamic: false },
                { title: qsTr("Wallpaper Engine"), dynamic: false, engine: true }]
        Column {
            id: section
            required property var modelData
            readonly property var items: pane.all.filter(w => w.dynamic === modelData.dynamic && (w.type !== undefined) === !!modelData.engine)
            visible: items.length > 0
            width: pane.width
            spacing: 10
            Item {
                width: parent.width; height: title.height
                Text { id: title; text: section.modelData.title; font: Tokens.headlineStyleFont; color: Tokens.labelPrimary }
                Text {
                    anchors.right: parent.right; anchors.verticalCenter: title.verticalCenter
                    text: qsTr("%1 installed").arg(section.items.length)
                    font: Tokens.subheadlineStyleFont; color: Tokens.labelSecondary
                }
            }
            Flow {
                width: parent.width
                spacing: Tokens.settingsWallpaperPitch - Tokens.settingsWallpaperThumbWidth
                Repeater {
                    model: section.items
                    Column {
                        id: cell
                        required property var modelData
                        readonly property bool selected: modelData.name === pane.chosen
                        spacing: 6
                        Item {
                            width: Tokens.settingsWallpaperThumbWidth; height: Tokens.settingsWallpaperThumbHeight
                            Rectangle {
                                visible: cell.selected
                                anchors.fill: parent; anchors.margins: -4
                                radius: 10; color: "transparent"
                                border.width: 3; border.color: Window.active ? Tokens.accent : Tokens.controlAccentInactive
                            }
                            Thumb { anchors.fill: parent; source: cell.modelData.dynamic ? cell.modelData.light : pane.frame(cell.modelData) }
                            Item {   // dynamic sets: the dark frame on the right half
                                visible: cell.modelData.dynamic && cell.modelData.dark !== cell.modelData.light
                                x: parent.width / 2; width: parent.width / 2; height: parent.height
                                clip: true
                                Thumb { x: -parent.x; width: Tokens.settingsWallpaperThumbWidth; height: Tokens.settingsWallpaperThumbHeight; source: cell.modelData.dark }
                            }
                            Rectangle {   // dynamic badge (half-filled circle), like macOS
                                visible: cell.modelData.dynamic
                                x: 5; y: parent.height - 19; width: 14; height: 14; radius: 7
                                color: Qt.rgba(0, 0, 0, 0.35)
                                SFSymbol { anchors.centerIn: parent; name: "circle.lefthalf.filled"; pointSize: 8; color: "white" }
                            }
                            TapHandler { onTapped: pane.choose(cell.modelData.name) }
                        }
                        Text {
                            width: Tokens.settingsWallpaperThumbWidth
                            horizontalAlignment: Text.AlignHCenter
                            text: cell.modelData.title
                            font: Tokens.subheadlineStyleFont
                            color: Tokens.labelPrimary
                            elide: Text.ElideRight
                        }
                    }
                }
            }
        }
    }
    // Wallpaper Engine: what is still missing
    Group {
        visible: pane.engine.steam && (!pane.engine.player || !pane.engine.installed || pane.engine.wallpapers.length === 0)
        SettingRow {
            visible: !pane.engine.installed
            label: qsTr("Wallpaper Engine")
            detail: qsTr("Install it in Steam to use its wallpapers here.")
            PushButton { text: qsTr("Open Steam"); onClicked: Qt.openUrlExternally("steam://nav/games/details/431960") }
        }
        SettingRow {
            visible: !pane.engine.player
            label: qsTr("Player for live wallpapers")
            detail: qsTr("Run this in Terminal: %1").arg(pane.playerCommand)
            PushButton { text: qsTr("Copy Command"); onClicked: { clip.selectAll(); clip.copy() } }
        }
        SettingRow {
            visible: pane.engine.installed && pane.engine.wallpapers.length === 0
            label: qsTr("No wallpapers yet")
            detail: qsTr("Subscribe to some in the Workshop. They show up here once Steam has downloaded them.")
            PushButton { text: qsTr("Open Workshop"); onClicked: Qt.openUrlExternally("steam://url/SteamWorkshopPage/431960") }
        }
    }
    TextEdit { id: clip; visible: false; text: pane.playerCommand }
    Text {
        width: parent.width
        visible: pane.engine.windowsOnly > 0
        text: qsTr("%n of your Wallpaper Engine wallpapers are Windows programs and can't run here.", "", pane.engine.windowsOnly)
        font: Tokens.subheadlineStyleFont; color: Tokens.labelSecondary; wrapMode: Text.WordWrap
    }
    Text {
        width: parent.width
        visible: !AssetPaths.packPresent
        text: qsTr("These come with Shelf. Run shelf-assets to add the macOS wallpapers from your own Mac.")
        font: Tokens.subheadlineStyleFont; color: Tokens.labelSecondary; wrapMode: Text.WordWrap
    }
}
