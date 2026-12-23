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
    // the bar over a full-screen app (FullScreenBar.qml): glass behind it, above everything, slides in and out
    property bool overlay: false
    property bool tinted: overlay
    property bool covered: false      // a full-screen app is in front (Main.qml): draw nothing
    onCoveredChanged: bar.contentItem.visible = !covered
    property bool down: true          // overlay: slid into view
    property real p: overlay ? 0 : 1  // 0 above the screen .. 1 in place
    onDownChanged: if (overlay) { slide.to = down ? 1 : 0; slide.restart() }
    onPChanged: if (overlay) placeGlass()
    function placeGlass() {   // never an empty rect: a glass surface without one is glass all over
        LayerShell.setBlurRect(bar, 0, 0, bar.width, Math.max(1, Math.round(bar.p * bar.height)))
    }
    MotionAnimation { id: slide; target: bar; property: "p"; role: bar.down ? "panel" : "appear"; curve: bar.down ? "spring" : "easeIn" }
    Translate { id: slideOffset; y: (bar.p - 1) * bar.height }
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
        LayerShell.configure(bar, tinted ? "shelf-menubar-tinted" : "shelf-menubar", ["top", "left", "right"],
                             overlay ? -1 : height, overlay ? "overlay" : "top", "none")
        if (overlay) {
            bar.contentItem.transform = [slideOffset]
            placeGlass()
            visible = Qt.binding(() => bar.down || bar.p > 0)
        } else visible = true
    }

    Rectangle { anchors.fill: parent; visible: bar.tinted; color: Tokens.reduceTransparency ? Tokens.menuReducedFill : Tokens.dark ? Tokens.menuVeil : Tokens.glassTint }

    // Volume/brightness HUD (SPEC-dark.md 4): while it shows, its source item gets a white pill. Volume hangs under
    // the Sound item (shown only while active, like macOS's "Show When Active"); brightness has no item, so a
    // Display glyph takes Control Center's spot meanwhile. Same lifetime as the HUD (Hud.qml).
    property string hudKind: ""
    readonly property string hudShown: ShellState.controlCenterOpen ? "" : hudKind
    Connections {
        target: ShellState
        function onHudChanged() { bar.hudKind = ShellState.hudKind === "brightness" ? "brightness" : "volume"; hudTimer.restart() }
    }
    Timer { id: hudTimer; interval: Tokens.hudDurationMs; onTriggered: bar.hudKind = "" }
    // screen x of the item the HUD centres under (the bar spans the screen from x 0)
    // of the two bars a screen can have, the one in view walks the menus
    property bool answersKeys: true
    function hudAnchorX(kind) {
        const it = kind === "brightness" ? ccItem : soundItem
        return it.mapToItem(null, it.width / 2, 0).x
    }

    // Left/Right in an open menu walks the titles (5.1 keyboard navigation); only the primary screen's bar answers.
    Connections {
        target: ShellState
        enabled: !!bar.screen && bar.screen.name === MainScreen.name && bar.answersKeys
        function titleItems() {
            const titles = []
            for (let i = 0; i < left.children.length; ++i)
                if (left.children[i].menu !== undefined && left.children[i].visible) titles.push(left.children[i])
            return titles
        }
        function onMenuAtRequested(i) {
            const t = titleItems()[i]
            if (!t) return
            ShellState.menuX = t.mapToItem(null, 0, 0).x
            ShellState.openMenu = t.menu
        }
        function onMenuStepRequested(d) {
            const titles = []
            for (let i = 0; i < left.children.length; ++i)
                if (left.children[i].menu !== undefined && left.children[i].visible) titles.push(left.children[i])
            const cur = titles.findIndex((t) => t.open)
            if (cur < 0) return
            const next = titles[(cur + d + titles.length) % titles.length]
            ShellState.menuX = next.mapToItem(null, 0, 0).x
            ShellState.openMenu = next.menu
        }
    }

    function openModule(kind) {   // Control Center with one module opened up; again = close
        if (ShellState.controlCenterOpen && ControlDetails.open === kind) { ShellState.controlCenterOpen = false; return }
        ShellState.CloseAll()
        ShellState.controlCenterOpen = true
        ControlDetails.open = kind
    }

    // ---- left: logo, app name, menus
    Row {
        id: left
        anchors { left: parent.left; leftMargin: Tokens.menuBarSideMargin; top: parent.top; bottom: parent.bottom }
        spacing: Tokens.menuBarItemSpacing - 16

        MenuTitle {
            id: logo
            menu: "apple"
            host: bar
            Image {
                id: logoImg
                anchors.centerIn: parent
                height: 15; fillMode: Image.PreserveAspectFit
                sourceSize.height: height * Screen.devicePixelRatio * 2   // the SVG's own size is 814 x 1000 (3 MB per bar)
                source: bar.sfPro ? "" : AssetPaths.branding("apple-logo")   // a black SVG: no match for light labels
                visible: status === Image.Ready
            }
            Loader {  // SF Pro carries the logo at U+F8FF: drawn in the labels' colour
                anchors.centerIn: parent
                anchors.verticalCenterOffset: -1
                active: bar.sfPro
                sourceComponent: Text {
                    text: "\uF8FF"
                    font.family: Tokens.fontFamily
                    font.pixelSize: Tokens.menuBarLogoSize
                    color: bar.ink
                }
            }
            Rectangle {  // FOSS stand-in
                anchors.centerIn: parent
                visible: !logoImg.visible && !bar.sfPro
                width: 12; height: 12; radius: 6
                color: bar.ink
            }
            implicitWidth: Tokens.menuBarLogoItemWidth
        }
        MenuTitle { menu: "app"; host: bar; label: ShellState.activeApp; bold: true }
        Repeater {
            // Real menus when the frontmost app exports one (DBusMenu via KWin appmenu), else the fallbacks (5.1).
            // The app's own first menu usually duplicates our synthesized app-name menu; Golden Gate shows it once.
            model: AppMenu.valid
                   ? AppMenu.topLevel.filter((m) => !m.separator && m.text).map((m) => ({ menu: "dbus:" + m.id, label: m.text }))
                   : Menus.titlesFor(ShellState.activeApp, WindowTracker.activeMenuKind).map((t) => ({ menu: t, label: t }))
            MenuTitle { required property var modelData; menu: modelData.menu; host: bar; label: modelData.label }
        }
    }

    // ---- right: status items, Control Center, clock
    StatusButton {   // Sound: anchored (not in the Row) so its position is valid before it becomes visible
        id: soundItem
        host: bar
        anchors { right: status.left; rightMargin: status.spacing; top: parent.top; bottom: parent.bottom }
        implicitWidth: Tokens.hudMenuItemWidth
        visible: bar.hudShown === "volume"
        active: visible
        fill: Tokens.hudMenuPill
        SFSymbol {
            anchors.centerIn: parent
            color: bar.ink; pointSize: 13
            name: ShellState.hudKind === "mute" || ShellState.hudValue <= 0 ? "speaker.slash.fill"
                  : ShellState.hudValue <= 1 / 3 ? "speaker.wave.1.fill"
                  : ShellState.hudValue <= 2 / 3 ? "speaker.wave.2.fill" : "speaker.wave.3.fill"
        }
    }
    Row {
        id: status
        anchors { right: parent.right; rightMargin: Tokens.menuBarSideMargin - 6; top: parent.top; bottom: parent.bottom }
        spacing: Tokens.menuBarStatusSpacing - 12

        // Settings > Menu Bar > Menu Bar Controls: unticked items are in ShellSettings.menuBarHidden
        // other apps' menu bar extras (StatusNotifierItem), left of Shelf's own; past the limit they fold behind a chevron
        StatusButton {
            id: more
            host: bar
            property bool expanded: false
            visible: StatusItems.items.length > Tokens.menuBarStatusItemsMax
            implicitWidth: Tokens.menuBarStatusItemWidth
            onClicked: expanded = !expanded
            SFSymbol { anchors.centerIn: parent; name: more.expanded ? "chevron.right" : "chevron.left"; color: bar.ink; pointSize: 11 }
        }
        Repeater {
            model: more.visible && !more.expanded ? StatusItems.items.slice(0, Tokens.menuBarStatusItemsMax) : StatusItems.items
            StatusItem { host: bar }
        }
        StatusButton {   // a screen recording is running (Cmd+Shift+5): stop it
            objectName: "stopRecording"
            host: bar
            visible: Recording.active
            onClicked: Recording.stop()
            SFSymbol { anchors.centerIn: parent; name: "stop.circle"; color: bar.ink; pointSize: 14 }
        }
        StatusButton {   // Focus: the glyph of the mode that is on ("Show When Active"); opens the list of modes
            objectName: "focusItem"
            host: bar
            visible: ShellSettings.activeFocusId !== "" && !ShellSettings.menuBarHidden.includes("focus")
            active: ShellState.controlCenterOpen && ControlDetails.open === "focus"
            onClicked: bar.openModule("focus")
            SFSymbol { anchors.centerIn: parent; name: ShellSettings.activeFocus.icon || "moon.fill"; color: bar.ink; pointSize: 13 }
        }
        StatusButton {
            host: bar
            visible: (SystemStatus.hasBattery || ShellState.demo) && !ShellSettings.menuBarHidden.includes("battery")
            BatteryGlyph {
                anchors.centerIn: parent
                percent: SystemStatus.hasBattery ? SystemStatus.batteryPercent : 69
                showPercent: ShellSettings.batteryPercentage
                charging: SystemStatus.charging
                ink: bar.ink
            }
            implicitWidth: 27 + 12
        }
        StatusButton {
            host: bar
            visible: !ShellSettings.menuBarHidden.includes("wifi")
            // macOS: the Wi-Fi menu (networks + Wi-Fi Settings…) = Control Center's Wi-Fi module opened up
            active: ShellState.controlCenterOpen && ControlDetails.open === "wifi"
            onClicked: bar.openModule("wifi")
            SFSymbol {
                anchors.centerIn: parent
                name: SystemStatus.ethernet && !SystemStatus.wifiSsid ? "cable.connector"
                      : SystemStatus.wifiEnabled ? "wifi" : "wifi.slash"
                color: bar.ink; pointSize: 13
            }
        }
        StatusButton {
            host: bar
            visible: !ShellSettings.menuBarHidden.includes("spotlight")
            onClicked: ShellState.ToggleSpotlight()
            active: ShellState.spotlightOpen
            SFSymbol { anchors.centerIn: parent; name: "magnifyingglass"; color: bar.ink; pointSize: 12.5 }
        }
        StatusButton {
            id: ccItem
            host: bar
            readonly property bool display: bar.hudShown === "brightness"
            onClicked: ShellState.ToggleControlCenter()
            active: ShellState.controlCenterOpen || display
            fill: display ? Tokens.hudMenuPill : bar.highlight
            SFSymbol { anchors.centerIn: parent; name: ccItem.display ? "display" : "switch.2"; color: bar.ink; pointSize: 13 }
        }
        StatusButton {   // Jarvis (Siri's spot): the answer card under the Spotlight pill, in Ask mode
            host: bar
            visible: !ShellSettings.menuBarHidden.includes("jarvis")
            onClicked: {
                if (Jarvis.cardOpen && ShellState.spotlightOpen) { ShellState.spotlightOpen = false; return }
                Jarvis.openCard()
                ShellState.ShowSpotlight("")
            }
            active: Jarvis.cardOpen && ShellState.spotlightOpen
            SFSymbol { anchors.centerIn: parent; name: "jarvis"; color: bar.ink; pointSize: 13 }
        }
        StatusButton {
            host: bar
            onClicked: ShellState.ToggleNotificationCenter()
            active: ShellState.notificationCenterOpen
            Text {
                id: clock
                anchors.centerIn: parent
                font: Tokens.bodyFont
                color: bar.ink
                text: Qt.formatDateTime(MinuteClock.now, "ddd MMM d") + "  " + Qt.formatTime(MinuteClock.now, "h:mm AP")
            }
            implicitWidth: clock.implicitWidth + 12
        }
    }
}
