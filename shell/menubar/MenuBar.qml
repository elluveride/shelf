import QtQuick
import QtQuick.Window
import ShelfKit
import ShelfShell
import "Menus.js" as Menus

// Menu bar (IDEA.md 5.1). Golden Gate default: no background; labels go dark or light by the wallpaper luminance
// under the bar (ref 01, 03, 07). Optional tinted bar = "shelf-menubar-tinted" glass scope.
Window {
    id: bar
    property url wallpaper
    property bool tinted: false
    width: screen ? screen.width : 1440
    height: Tokens.menuBarHeight
    color: "transparent"
    title: "shelf-menubar"
    visible: false

    readonly property real lum: ShellState.imageLuminance(wallpaper, 0, 0, 1, height / (screen ? screen.height : 900))
    readonly property bool darkLabels: tinted ? !Tokens.dark : lum > 0.6
    readonly property color ink: darkLabels ? Qt.rgba(0, 0, 0, 0.85) : Qt.rgba(1, 1, 1, 0.96)
    readonly property color highlight: darkLabels ? Qt.rgba(0, 0, 0, 0.10) : Qt.rgba(1, 1, 1, 0.22)
    readonly property bool sfPro: Tokens.fontFamily.indexOf("SF Pro") === 0

    Component.onCompleted: {
        LayerShell.configure(bar, tinted ? "shelf-menubar-tinted" : "shelf-menubar", ["top", "left", "right"], height, "top", "none")
        visible = true
    }

    Rectangle { anchors.fill: parent; visible: bar.tinted; color: Tokens.glassTint }

    // ---- left: logo, app name, menus
    Row {
        id: left
        anchors { left: parent.left; leftMargin: Tokens.menuBarSideMargin - 8; top: parent.top; bottom: parent.bottom }
        spacing: Tokens.menuBarItemSpacing - 16

        MenuTitle {
            id: logo
            menu: "apple"
            host: bar
            Image {
                id: logoImg
                anchors.centerIn: parent
                height: 15; fillMode: Image.PreserveAspectFit
                source: AssetPaths.branding("apple-logo")
                visible: status === Image.Ready
            }
            Text {  // SF Pro carries the logo at U+F8FF; only used with the owner's fonts installed
                anchors.centerIn: parent
                anchors.verticalCenterOffset: -1
                visible: !logoImg.visible && bar.sfPro
                text: "\uF8FF"
                font.family: Tokens.fontFamily
                font.pixelSize: 16
                color: bar.ink
            }
            Rectangle {  // FOSS stand-in
                anchors.centerIn: parent
                visible: !logoImg.visible && !bar.sfPro
                width: 12; height: 12; radius: 6
                color: bar.ink
            }
            implicitWidth: 16 + 16
        }
        MenuTitle { menu: "app"; host: bar; label: ShellState.activeApp; bold: true }
        Repeater {
            model: Menus.titlesFor(ShellState.activeApp)
            MenuTitle { required property string modelData; menu: modelData; host: bar; label: modelData }
        }
    }

    // ---- right: status items, Control Center, clock
    Row {
        anchors { right: parent.right; rightMargin: Tokens.menuBarSideMargin - 6; top: parent.top; bottom: parent.bottom }
        spacing: Tokens.menuBarStatusSpacing - 12

        StatusButton {
            host: bar
            visible: SystemStatus.hasBattery || ShellState.demo
            BatteryGlyph {
                anchors.centerIn: parent
                percent: SystemStatus.hasBattery ? SystemStatus.batteryPercent : 69
                charging: SystemStatus.charging
                ink: bar.ink
            }
            implicitWidth: 27 + 12
        }
        StatusButton {
            host: bar
            SFSymbol {
                anchors.centerIn: parent
                name: SystemStatus.ethernet && !SystemStatus.wifiSsid ? "cable.connector"
                      : SystemStatus.wifiEnabled || ShellState.demo ? "wifi" : "wifi.slash"
                color: bar.ink; pointSize: 13
            }
        }
        StatusButton {
            host: bar
            onClicked: ShellState.ToggleSpotlight()
            active: ShellState.spotlightOpen
            SFSymbol { anchors.centerIn: parent; name: "magnifyingglass"; color: bar.ink; pointSize: 12.5 }
        }
        StatusButton {
            host: bar
            onClicked: ShellState.ToggleControlCenter()
            active: ShellState.controlCenterOpen
            SFSymbol { anchors.centerIn: parent; name: "switch.2"; color: bar.ink; pointSize: 13 }
        }
        StatusButton {
            host: bar
            onClicked: ShellState.ShowSpotlight("")
            SFSymbol { anchors.centerIn: parent; name: "jarvis"; color: bar.ink; pointSize: 13 }
        }
        StatusButton {
            host: bar
            Text {
                id: clock
                anchors.centerIn: parent
                font: Tokens.bodyFont
                color: bar.ink
                function refresh() {
                    const d = new Date()
                    text = Qt.formatDateTime(d, "ddd MMM d") + "  " + Qt.formatTime(d, "h:mm AP")
                }
                Timer { interval: 1000; running: true; repeat: true; triggeredOnStart: true; onTriggered: clock.refresh() }
            }
            implicitWidth: clock.implicitWidth + 12
        }
    }
}
