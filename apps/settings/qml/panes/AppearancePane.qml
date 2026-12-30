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
    // Automatic, then the accent colours by name
    readonly property var colorOptions: [{ value: "", text: qsTr("Automatic") }].concat(Object.keys(Tokens.accentPresets)
        .map((n) => ({ value: n, text: n === "thisMac" ? qsTr("This Mac") : n.charAt(0).toUpperCase() + n.slice(1) })))
    spacing: Tokens.settingsGroupGap
    readonly property string iconStyle: ShellSettings.iconStyle.split("-")[0]
    readonly property real glass: ShellSettings.glassOpacity >= 0 ? ShellSettings.glassOpacity : Tokens.glassOpacity

    Group {
        SettingRow {
            label: qsTr("Appearance")
            alignTop: true
            Repeater {
                model: [{ v: "light", t: qsTr("Light") }, { v: "dark", t: qsTr("Dark") }, { v: "auto", t: qsTr("Auto") }]
                ChoiceTile {
                    id: modeTile
                    required property var modelData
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
                spacing: 13
                bottomPadding: 1     // Apple's card ends 21 pt under the slider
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
                                color: Qt.rgba(Tokens.glassTint.r, Tokens.glassTint.g, Tokens.glassTint.b, Tokens.glassTintAlpha); border.width: 1; border.color: Qt.rgba(1, 1, 1, 0.35)
                                Row { anchors.centerIn: parent; spacing: 14
                                    SFSymbol { name: "square.and.arrow.up"; pointSize: 12; color: Tokens.labelPrimary }
                                    SFSymbol { name: "ellipsis"; pointSize: 12; color: Tokens.labelPrimary } }
                            }
                            Rectangle {
                                width: 34; height: 34; radius: 17
                                color: Qt.rgba(Tokens.glassTint.r, Tokens.glassTint.g, Tokens.glassTint.b, Tokens.glassTintAlpha); border.width: 1; border.color: Qt.rgba(1, 1, 1, 0.35)
                                SFSymbol { anchors.centerIn: parent; name: "rectangle.on.rectangle"; pointSize: 12; color: Tokens.labelPrimary }
                            }
                            Rectangle {
                                width: 122; height: 34; radius: 17
                                color: Qt.rgba(Tokens.glassTint.r, Tokens.glassTint.g, Tokens.glassTint.b, Tokens.glassTintAlpha); border.width: 1; border.color: Qt.rgba(1, 1, 1, 0.35)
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
                    // macOS 26+: ten colours, the last one ("This Mac") taken from the Golden Gate wallpaper
                    model: ["multicolor", "blue", "purple", "pink", "red", "orange", "yellow", "green", "graphite", "thisMac"]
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
                            // centred under its dot; the last one ("This Mac") ends at the dot's edge so it stays in the row
                            x: dotCell.modelData === "thisMac" ? parent.width - width : (parent.width - width) / 2 + 0.6
                            y: parent.height + 3.5
                            text: dotCell.modelData === "thisMac" ? qsTr("This Mac")
                                  : dotCell.modelData.charAt(0).toUpperCase() + dotCell.modelData.slice(1)
                            font: Tokens.subheadlineStyleFont
                            color: Tokens.labelSecondary
                        }
                    }
                }
            }
        }
        SettingRow {
            label: qsTr("Text highlight color")
            detail: qsTr("In Shelf\u2019s own apps.")
            PopupButton {
                objectName: "highlightColor"
                options: pane.colorOptions
                value: ShellSettings.highlightColor; swatch: Tokens.textHighlight
                onActivated: (v) => ShellSettings.highlightColor = v
            }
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
                    model: [{ v: "default", t: qsTr("Default"), q: "style=default" }, { v: "dark", t: qsTr("Dark"), q: "style=default&dark=1" },
                            { v: "clear", t: qsTr("Clear"), q: "style=clear" }, { v: "tinted", t: qsTr("Tinted"), q: "style=tinted" }]
                    ChoiceTile {
                        id: styleTile
                        required property var modelData
                        objectName: "iconStyle-" + modelData.v
                        tileWidth: Tokens.settingsStyleTile; tileHeight: Tokens.settingsStyleTile
                        ringRadius: Tokens.settingsStyleTile * 0.225; captionGap: Tokens.settingsStyleCaption
                        caption: modelData.t
                        selected: pane.iconStyle === modelData.v
                        onClicked: if (!selected) ShellSettings.iconStyle = modelData.v === "default" ? "default" : modelData.v + "-auto"
                        Image {
                            anchors.fill: parent
                            source: "image://appicon/system-settings?" + styleTile.modelData.q
                                    + (Tokens.darkIcons && (styleTile.modelData.v === "clear" || styleTile.modelData.v === "tinted") ? "&dark=1" : "")
                                    + "&r=" + AssetPaths.iconRevision
                            sourceSize: Qt.size(width * 2, height * 2)
                            asynchronous: true
                            retainWhileLoading: true
                        }
                    }
                }
            }
        }
        SettingRow {
            visible: pane.iconStyle !== "default"
            label: pane.iconStyle === "dark" ? qsTr("Dark icons") : qsTr("Icon brightness")
            detail: pane.iconStyle === "dark" ? qsTr("Automatic uses dark icons only while the appearance is Dark.") : qsTr("Automatic follows the appearance.")
            PopupButton {
                objectName: "iconMode"
                options: pane.iconStyle === "dark"
                         ? [{ value: "dark-auto", text: qsTr("Automatic") }, { value: "dark-always", text: qsTr("Always") }]
                         : [{ value: pane.iconStyle + "-light", text: qsTr("Light") }, { value: pane.iconStyle + "-dark", text: qsTr("Dark") },
                            { value: pane.iconStyle + "-auto", text: qsTr("Automatic") }]
                value: ShellSettings.iconStyle
                onActivated: (v) => ShellSettings.iconStyle = v
            }
        }
        SettingRow {
            label: pane.iconStyle === "tinted" ? qsTr("Icon & folder color") : qsTr("Folder color")
            minHeight: Tokens.settingsItemHeight + 1
            PopupButton {
                objectName: "folderColor"
                options: pane.colorOptions
                value: ShellSettings.folderColor; swatch: Tokens.accentPresets[ShellSettings.folderColor || "blue"].light
                onActivated: (v) => ShellSettings.folderColor = v
            }
        }
        SettingRow {
            label: qsTr("Icon set")
            detail: IconChooser.sets.length > 0 && !IconChooser.sets.some((s) => s.value === ShellSettings.iconSet)
                    ? qsTr("%1 isn\u2019t installed any more. Shelf\u2019s icons are used.").arg(ShellSettings.iconSet)
                    : qsTr("What a set doesn\u2019t have keeps Shelf\u2019s icon.")
            PopupButton {
                objectName: "iconSet"
                options: IconChooser.sets.length > 0 ? IconChooser.sets : [{ value: "", text: qsTr("Shelf (Default)") }]
                value: ShellSettings.iconSet
                onActivated: (v) => ShellSettings.iconSet = v
            }
        }
    }
    FooterButtons {
        PushButton { objectName: "customizeIcons"; text: qsTr("Customize Icons\u2026"); onClicked: { customize.active = true; customize.item.open = true } }
    }
    Loader { id: customize; active: false; sourceComponent: CustomizeIconsSheet { objectName: "customizeIconsSheet" } }   // made when it is asked for
    Component.onCompleted: IconChooser.findSets()

    SectionHeader { text: qsTr("Text") }
    Group {
        SettingRow {
            label: qsTr("Font")
            detail: FontList.installed(ShellSettings.font) ? qsTr("In Shelf and in other apps. Some apps show it when they are opened again. The login screen keeps its own.")
                                                           : qsTr("%1 isn\u2019t installed any more. %2 is used.").arg(ShellSettings.font).arg(FontList.standard(false))
            FontButton {
                objectName: "fontFamily"
                value: ShellSettings.font
                onActivated: (v) => ShellSettings.font = v
            }
        }
        SettingRow {
            label: qsTr("Fixed-width font")
            detail: qsTr("For Terminal and code.")
            FontButton {
                objectName: "fontFixed"
                fixed: true
                value: ShellSettings.fontFixed
                onActivated: (v) => ShellSettings.fontFixed = v
            }
        }
    }

    // GTK, libadwaita and Kvantum apps in Shelf's colours; every file it touches is backed up and put back (shelf-app-theme)
    SectionHeader { text: qsTr("Other Apps") }
    Group {
        SettingRow {
            label: qsTr("Use Shelf\u2019s colors in other apps")
            detail: !AppTheme.available ? qsTr("shelf-app-theme isn\u2019t installed.")
                  : AppTheme.problem !== "" ? AppTheme.problem
                  : AppTheme.enabled ? qsTr("Apps show it when they are opened again. Turning this off restores your own settings.")
                  : qsTr("For GTK%1 apps%2. Your own theme settings are backed up first.").arg(AppTheme.kvantum ? qsTr(" and Qt") : "").arg(AppTheme.flatpak ? qsTr(", Flatpak apps included") : "")
            Switch {
                objectName: "appTheme"
                enabled: AppTheme.available && !AppTheme.busy
                checked: AppTheme.enabled
                onToggled: (v) => AppTheme.setEnabled(v)
            }
        }
    }

    SectionHeader { text: qsTr("Windows") }
    Group {
        SettingRow {
            label: qsTr("Show scroll bars")
            detail: qsTr("In Shelf\u2019s own apps. Other apps draw their own scroll bars.")
            PopupButton {
                objectName: "scrollBars"
                options: [{ value: "auto", text: qsTr("Automatically based on mouse or trackpad") }, { value: "scrolling", text: qsTr("When scrolling") }, { value: "always", text: qsTr("Always") }]
                value: ShellSettings.scrollBars
                onActivated: (v) => ShellSettings.scrollBars = v
            }
        }
        SettingRow {
            label: qsTr("Click in the scroll bar to")
            PopupButton {
                objectName: "scrollClick"
                options: [{ value: "page", text: qsTr("Jump to the next page") }, { value: "spot", text: qsTr("Jump to the spot that\u2019s clicked") }]
                value: ShellSettings.scrollClick
                onActivated: (v) => ShellSettings.scrollClick = v
            }
        }
    }
}
