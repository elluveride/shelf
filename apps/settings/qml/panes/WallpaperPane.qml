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
    readonly property var all: AssetPaths.wallpapers()
    readonly property var currentSet: {
        for (let i = 0; i < all.length; ++i)
            if (all[i].name === ShellSettings.wallpaper)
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
                        text: pane.currentSet && !pane.currentSet.dynamic ? qsTr("Still")
                            : ({ auto: qsTr("Automatic"), light: qsTr("Light"), dark: qsTr("Dark") })[ShellSettings.wallpaperVariant] || qsTr("Automatic")
                        onActivated: (v) => ShellSettings.wallpaperVariant = v
                    }
                }
                TipRow {
                    label: qsTr("Show on all Spaces")
                    reason: qsTr("Shelf draws one wallpaper behind every virtual desktop.")
                    Switch { checked: true }
                }
            }
            Row {
                anchors.right: parent.right
                spacing: 8
                // Shelf's screen saver is the lock screen: its idle timing lives in Lock Screen
                PushButton { text: qsTr("Screen Saver…"); onClicked: pane.navigate("lock-screen") }
                PushButton { text: qsTr("Clock Appearance…"); onClicked: pane.navigate("wallpaper/clock") }
            }
        }
    }
    Rectangle { x: -Tokens.settingsContentMargin; width: parent.width + 2 * Tokens.settingsContentMargin; height: 1; color: Tokens.separator }

    Repeater {
        model: [{ title: qsTr("Dynamic Wallpapers"), dynamic: true }, { title: qsTr("Pictures"), dynamic: false }]
        Column {
            id: section
            required property var modelData
            readonly property var items: pane.all.filter(w => w.dynamic === modelData.dynamic)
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
                        readonly property bool selected: modelData.name === ShellSettings.wallpaper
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
                            TapHandler { onTapped: ShellSettings.wallpaper = cell.modelData.name }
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
    Text {
        width: parent.width
        visible: !AssetPaths.packPresent
        text: qsTr("Only the built-in placeholder is installed. Run shelf-assets to add the macOS wallpapers from your own Mac.")
        font: Tokens.subheadlineStyleFont; color: Tokens.labelSecondary; wrapMode: Text.WordWrap
    }
}
