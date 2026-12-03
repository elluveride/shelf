import QtQuick
import QtQuick.Effects
import ShelfKit
import ShelfSettings

// Appearance (Golden Gate): Light/Dark/Auto, Liquid Glass slider with a live preview, theme colour, icon & widget
// style. Every control writes shell.conf through ShellSettings; the running shell follows live.
Column {
    id: pane
    property string paneId
    signal navigate(string target)
    spacing: Tokens.settingsGroupGap
    readonly property real glass: ShellSettings.glassOpacity >= 0 ? ShellSettings.glassOpacity : Tokens.glassOpacity

    component ModeArt: Item {
        id: art
        property bool dark
        // a tiny desktop: swoosh wallpaper, menu bar strip, a window with traffic lights
        Rectangle {
            anchors.fill: parent
            radius: 5
            gradient: Gradient {
                orientation: Gradient.Horizontal
                GradientStop { position: 0; color: art.dark ? "#1B2C8F" : "#9CC4F0" }
                GradientStop { position: 0.55; color: art.dark ? "#2F55D4" : "#4F8FE8" }
                GradientStop { position: 1; color: art.dark ? "#101858" : "#DCE9F8" }
            }
            border.width: 1
            border.color: Qt.rgba(0, 0, 0, 0.12)
        }
        Rectangle {
            x: 4; y: 7; width: parent.width * 0.52; height: 6; radius: 2
            color: art.dark ? "#2C66F0" : "#2F7BF5"
            border.width: 1; border.color: art.dark ? "#1D1D1F" : "white"
        }
        Rectangle {
            x: parent.width * 0.3; y: parent.height * 0.45
            width: parent.width * 0.66; height: parent.height * 0.5; radius: 4
            color: art.dark ? "#1D1D1F" : "white"
            Row {
                x: 6; anchors.verticalCenter: parent.verticalCenter; spacing: 3
                Repeater {
                    model: [Tokens.trafficClose, Tokens.trafficMinimize, Tokens.trafficZoom]
                    Rectangle { required property color modelData; width: 5; height: 5; radius: 2.5; color: modelData }
                }
            }
        }
    }

    Group {
        SettingRow {
            label: qsTr("Appearance")
            alignTop: true
            Repeater {
                model: [{ v: "light", t: qsTr("Light") }, { v: "dark", t: qsTr("Dark") }, { v: "auto", t: qsTr("Auto") }]
                ChoiceTile {
                    id: modeTile
                    required property var modelData
                    width: Tokens.settingsModeTilePitch - 14
                    caption: modelData.t
                    selected: ShellSettings.appearance === modelData.v
                    onClicked: ShellSettings.appearance = modelData.v
                    ModeArt { anchors.fill: parent; dark: modeTile.modelData.v === "dark"; visible: modeTile.modelData.v !== "auto" }
                    Item {   // Auto: light on the left, dark on the right
                        anchors.fill: parent
                        visible: modeTile.modelData.v === "auto"
                        Item { width: parent.width / 2; height: parent.height; clip: true
                            ModeArt { width: modeTile.tileWidth; height: modeTile.tileHeight; dark: false } }
                        Item { x: parent.width / 2; width: parent.width / 2; height: parent.height; clip: true
                            ModeArt { x: -parent.x; width: modeTile.tileWidth; height: modeTile.tileHeight; dark: true } }
                    }
                }
            }
        }
        SettingRow {
            label: qsTr("Liquid Glass")
            alignTop: true
            Column {
                spacing: 10
                Item {
                    id: preview
                    width: Tokens.settingsPreviewWidth; height: Tokens.settingsPreviewHeight
                    Item {
                        id: previewContent
                        anchors.fill: parent
                        visible: false
                        layer.enabled: true
                        Image {
                            width: parent.width; height: parent.height * 0.78
                            source: AssetPaths.wallpaper(ShellSettings.wallpaper, Tokens.dark)
                            sourceSize: Qt.size(width * 2, height * 2)
                            fillMode: Image.PreserveAspectCrop
                            asynchronous: true
                        }
                        Rectangle {
                            y: parent.height * 0.78; width: parent.width; height: parent.height * 0.22
                            color: Tokens.windowBackground
                            Text {
                                x: 16; anchors.verticalCenter: parent.verticalCenter
                                text: qsTr("Welcome to Shelf")
                                font: Tokens.title3StyleEmphasizedFont
                                color: Tokens.labelPrimary
                            }
                        }
                        // glass toolbar pills: their tint follows the slider live (Tokens.glassTint)
                        Row {
                            x: 8; y: 8; spacing: 8
                            Rectangle {
                                width: 72; height: 34; radius: 17
                                color: Tokens.glassTint; border.width: 1; border.color: Qt.rgba(1, 1, 1, 0.35)
                                Row { anchors.centerIn: parent; spacing: 14
                                    SFSymbol { name: "square.and.arrow.up"; pointSize: 12; color: Tokens.labelPrimary }
                                    SFSymbol { name: "ellipsis"; pointSize: 12; color: Tokens.labelPrimary } }
                            }
                            Rectangle {
                                width: 34; height: 34; radius: 17
                                color: Tokens.glassTint; border.width: 1; border.color: Qt.rgba(1, 1, 1, 0.35)
                                SFSymbol { anchors.centerIn: parent; name: "rectangle.on.rectangle"; pointSize: 12; color: Tokens.labelPrimary }
                            }
                            Rectangle {
                                width: 122; height: 34; radius: 17
                                color: Tokens.glassTint; border.width: 1; border.color: Qt.rgba(1, 1, 1, 0.35)
                                Row { x: 12; anchors.verticalCenter: parent.verticalCenter; spacing: 6
                                    SFSymbol { name: "magnifyingglass"; pointSize: 11; color: Tokens.labelPrimary }
                                    Text { text: qsTr("Search"); font: Tokens.bodyFont; color: Tokens.labelPrimary } }
                            }
                        }
                    }
                    Rectangle {
                        id: mask
                        anchors.fill: parent; radius: Tokens.settingsGroupRadius
                        visible: false; layer.enabled: true
                    }
                    MultiEffect {
                        anchors.fill: parent
                        source: previewContent
                        maskEnabled: true
                        maskSource: mask
                    }
                }
                Slider {
                    width: preview.width
                    value: pane.glass
                    ticks: [0, 1]
                    leftIcon: "rectangle.on.rectangle"
                    rightIcon: "rectangle.on.rectangle"
                    onMoved: (v) => ShellSettings.glassOpacity = v
                }
            }
        }
    }

    SectionHeader { text: qsTr("Theme") }
    Group {
        SettingRow {
            label: qsTr("Color")
            alignTop: true
            minHeight: 62
            Row {
                spacing: Tokens.settingsColorDotPitch - Tokens.settingsColorDot
                Repeater {
                    model: ["multicolor", "blue", "purple", "pink", "red", "orange", "yellow", "green", "graphite"]
                    Item {
                        id: dotCell
                        required property string modelData
                        width: Tokens.settingsColorDot; height: Tokens.settingsColorDot
                        ColorDot {
                            name: dotCell.modelData
                            color: Tokens.accentPresets[dotCell.modelData]
                                   ? (Tokens.dark ? Tokens.accentPresets[dotCell.modelData].dark : Tokens.accentPresets[dotCell.modelData].light)
                                   : "transparent"
                            selected: ShellSettings.accentColor === dotCell.modelData
                            onClicked: ShellSettings.accentColor = dotCell.modelData
                        }
                        Text {
                            visible: ShellSettings.accentColor === dotCell.modelData
                            anchors.horizontalCenter: parent.horizontalCenter
                            y: parent.height + 6
                            text: dotCell.modelData.charAt(0).toUpperCase() + dotCell.modelData.slice(1)
                            font: Tokens.subheadlineStyleFont
                            color: Tokens.labelSecondary
                        }
                    }
                }
            }
        }
        SettingRow {
            label: qsTr("Text highlight color")
            enabled: false
            PopupButton { value: qsTr("Automatic"); swatch: Qt.alpha(Tokens.accent, 0.5) }
        }
    }
    Group {
        SettingRow {
            label: qsTr("Icon & widget style")
            alignTop: true
            minHeight: 88
            Row {
                spacing: Tokens.settingsStylePitch - Tokens.settingsStyleTile - 6
                Repeater {
                    // Clear and Tinted need re-rendered icon art Shelf doesn't have yet: shown, but disabled
                    model: [{ v: "default", t: qsTr("Default"), q: "" }, { v: "dark", t: qsTr("Dark"), q: "?dark=1" },
                            { v: "clear", t: qsTr("Clear"), q: "" }, { v: "tinted", t: qsTr("Tinted"), q: "" }]
                    ChoiceTile {
                        id: styleTile
                        required property var modelData
                        tileWidth: Tokens.settingsStyleTile; tileHeight: Tokens.settingsStyleTile
                        ringRadius: Tokens.settingsStyleTile * 0.225
                        caption: modelData.t
                        enabled: modelData.v === "default" || modelData.v === "dark"
                        opacity: enabled ? 1 : 0.45
                        selected: modelData.v === "default" ? ShellSettings.iconStyle === "default"
                                : modelData.v === "dark" && ShellSettings.iconStyle !== "default"
                        onClicked: ShellSettings.iconStyle = modelData.v === "dark" ? "dark-auto" : "default"
                        Image {
                            anchors.fill: parent
                            source: "image://appicon/system-settings" + styleTile.modelData.q
                            sourceSize: Qt.size(width * 2, height * 2)
                            asynchronous: true
                            layer.enabled: styleTile.modelData.v === "clear" || styleTile.modelData.v === "tinted"
                            layer.effect: MultiEffect {
                                saturation: -1
                                colorization: styleTile.modelData.v === "tinted" ? 0.6 : 0
                                colorizationColor: Tokens.accent
                            }
                        }
                    }
                }
            }
        }
        SettingRow {
            visible: ShellSettings.iconStyle !== "default"
            label: qsTr("Dark icons")
            detail: qsTr("Automatic uses dark icons only while the appearance is Dark.")
            PopupButton {
                options: [{ value: "dark-auto", text: qsTr("Automatic") }, { value: "dark-always", text: qsTr("Always") }]
                value: ShellSettings.iconStyle
                onActivated: (v) => ShellSettings.iconStyle = v
            }
        }
        SettingRow {
            label: qsTr("Folder color")
            enabled: false
            PopupButton { value: qsTr("Automatic"); swatch: Tokens.accentPresets.blue.light }
        }
    }

    SectionHeader { text: qsTr("Windows") }
    Group {
        SettingRow {
            label: qsTr("Show scroll bars")
            enabled: false
            PopupButton { value: qsTr("Automatically based on mouse or trackpad") }
        }
        SettingRow {
            label: qsTr("Click in the scroll bar to")
            enabled: false
            PopupButton { value: qsTr("Jump to the next page") }
        }
    }
}
