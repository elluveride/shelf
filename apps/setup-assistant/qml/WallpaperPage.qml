import QtQuick
import QtQuick.Effects
import ShelfKit
import ShelfSetup

// Wallpaper: the same sets System Settings > Wallpaper offers (AssetPaths.wallpapers(): the asset pack, else the
// FOSS placeholder); writes shell.conf [Desktop] wallpaper.
SetupPage {
    id: page
    symbol: "photo"
    title: qsTr("Choose a Wallpaper")
    subtitle: AssetPaths.packPresent ? qsTr("Pick a desktop picture. Dynamic wallpapers follow Light and Dark.")
                                     : qsTr("Only Shelf's built-in placeholder is installed. Import the macOS wallpapers later with shelf-assets.")
    readonly property var all: AssetPaths.wallpapers()
    readonly property int columns: Math.max(1, Math.floor((width + Tokens.setupAssistantWallpaperGap) / (Tokens.setupAssistantWallpaperThumbWidth + Tokens.setupAssistantWallpaperGap)))

    component Thumb: Item {
        id: th
        property url source
        Image {
            id: img
            anchors.fill: parent
            source: th.source
            sourceSize: Qt.size(width * 2, height * 2)
            fillMode: Image.PreserveAspectCrop
            asynchronous: true
            visible: false
        }
        Rectangle { id: thMask; anchors.fill: parent; radius: 8; visible: false; layer.enabled: true }
        MultiEffect { anchors.fill: parent; source: img; maskEnabled: true; maskSource: thMask }
        Rectangle { anchors.fill: parent; radius: 8; color: "transparent"; border.width: 1; border.color: Qt.rgba(0, 0, 0, 0.1) }
    }

    Flickable {
        id: scrolled
        Scroller { of: scrolled }
        anchors.fill: parent
        contentHeight: grid.height + 12
        boundsBehavior: Flickable.StopAtBounds
        clip: true
        Grid {
            id: grid
            y: 6   // room for the selection ring
            anchors.horizontalCenter: parent.horizontalCenter
            columns: Math.min(page.columns, Math.max(1, page.all.length))
            spacing: Tokens.setupAssistantWallpaperGap
            Repeater {
                model: page.all
                Column {
                    id: cell
                    required property var modelData
                    readonly property bool selected: modelData.name === ShellSettings.wallpaper
                    spacing: 6
                    Item {
                        objectName: "wallpaper-" + cell.modelData.name
                        width: Tokens.setupAssistantWallpaperThumbWidth; height: Tokens.setupAssistantWallpaperThumbHeight
                        Rectangle {
                            visible: cell.selected
                            anchors.fill: parent; anchors.margins: -4
                            radius: 11; color: "transparent"
                            border.width: 3; border.color: Window.active ? Tokens.accent : Tokens.controlAccentInactive
                        }
                        Thumb { anchors.fill: parent; source: cell.modelData.light }
                        Item {   // dynamic sets: the dark frame on the right half
                            visible: cell.modelData.dynamic && cell.modelData.dark !== cell.modelData.light
                            x: parent.width / 2; width: parent.width / 2; height: parent.height
                            clip: true
                            Thumb { x: -parent.x; width: Tokens.setupAssistantWallpaperThumbWidth; height: Tokens.setupAssistantWallpaperThumbHeight; source: cell.modelData.dark }
                        }
                        TapHandler { onTapped: ShellSettings.wallpaper = cell.modelData.name }
                    }
                    Text {
                        width: Tokens.setupAssistantWallpaperThumbWidth
                        horizontalAlignment: Text.AlignHCenter
                        text: cell.modelData.title
                        font: cell.selected ? Tokens.subheadlineStyleEmphasizedFont : Tokens.subheadlineStyleFont
                        color: cell.selected ? Tokens.labelPrimary : Tokens.labelSecondary
                        elide: Text.ElideRight
                    }
                }
            }
        }
    }
}
