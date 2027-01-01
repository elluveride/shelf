import QtQuick
import QtQuick.Window
import ShelfKit
import ShelfShell
import "Menus.js" as Menus
import "BarOrder.js" as BarOrder
import "Overflow.js" as Overflow
import "ClockFormat.js" as ClockFormat

// Menu bar (IDEA.md 5.1). Golden Gate default: no background; labels go dark or light by the wallpaper luminance
// under the bar (ref 01, 03, 07). Optional tinted bar = "shelf-menubar-tinted" glass scope.
Window {
    id: bar
    property url wallpaper
    // the bar over a full-screen app (FullScreenBar.qml): glass behind it, above everything, slides in and out
    property bool overlay: false
    property bool tinted: overlay
    property bool covered: false      // a full-screen app is in front (Main.qml): draw nothing
    // Settings > Menu Bar > Automatically hide: Always. Not mapped at all, so windows get its room; FullScreenBar shows the bar.
    property bool away: false
    // Never and On Desktop Only: a full-screen app is in front and begins under the bar. A plain bar, as nothing of the desktop
    // shows there, and labels that don't depend on the wallpaper.
    property bool overFullScreen: false
    property bool reserves: true      // windows make room; not for a bar that is only there with a full-screen app
    onReservesChanged: if (!overlay) LayerShell.setExclusiveZone(bar, reserves ? height : -1)
    // opacity, not visible: a window's root item never becomes visible again once it was hidden (it has no parent)
    onCoveredChanged: bar.contentItem.opacity = covered ? 0 : 1
    property bool down: true          // overlay: slid into view
    property real p: overlay ? 0 : 1  // 0 above the screen .. 1 in place
    onDownChanged: {
        if (!overlay) return
        slide.stop(); slideStart.stop()
        if (Tokens.reduceMotion) { p = down ? 1 : 0; return }
        slide.to = down ? 1 : 0
        if (down && p === 0) slideStart.wait(); else slide.restart()
    }
    FirstFrame { id: slideStart; window: bar; onReady: slide.restart() }   // mapping the surface ate a quarter of the way
    onPChanged: if (overlay) placeGlass()
    function placeGlass() {   // never an empty rect: a glass surface without one is glass all over
        LayerShell.setBlurRect(bar, 0, 0, bar.width, Math.max(1, Math.round(bar.p * bar.height)))
    }
    MotionAnimation { id: slide; target: bar; property: "p"; role: "menuBarSlide"; curve: "linear" }   // constant speed: SPEC-desktop-motion.md 12
    Translate { id: slideOffset; y: (bar.p - 1) * bar.height }
    width: screen ? screen.width : 1440
    height: Tokens.menuBarHeight
    color: "transparent"
    title: "shelf-menubar"
    visible: false
    readonly property bool mirrored: Application.layoutDirection === Qt.RightToLeft   // the system's language is written right to left
    LayoutMirroring.enabled: mirrored
    LayoutMirroring.childrenInherit: true

    readonly property real lum: ShellState.imageLuminance(wallpaper, 0, 0, 1, height / (screen ? screen.height : 900))
    readonly property bool darkLabels: tinted || overFullScreen ? !Tokens.dark : lum > 0.6
    readonly property color ink: darkLabels ? Qt.rgba(0, 0, 0, 0.85) : "white"
    readonly property color highlight: darkLabels ? Qt.rgba(0, 0, 0, 0.10) : Qt.rgba(1, 1, 1, 0.22)
    readonly property bool fine: Screen.width > 0 && Screen.devicePixelRatio >= 2   // its own change isn't told when the scale is set, the width's is
    readonly property bool sfPro: Tokens.fontFamilySymbols.indexOf("SF Pro") === 0

    Component.onCompleted: {
        LayerShell.configure(bar, tinted ? "shelf-menubar-tinted" : "shelf-menubar", ["top", "left", "right"],
                             overlay || !reserves ? -1 : height, overlay ? "overlay" : "top", "none")
        if (overlay) {
            bar.contentItem.transform = [slideOffset]
            placeGlass()
            visible = Qt.binding(() => bar.down || bar.p > 0)
        } else visible = Qt.binding(() => !bar.away)
    }

    Rectangle { objectName: "fullScreenFill"; anchors.fill: parent; visible: bar.overFullScreen; color: Tokens.windowBackground }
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
    // the display whose bar was clicked shows the menus and panels, and its bar the highlights
    readonly property bool popups: !screen || screen.name === (LayerShell.popupScreen || MainScreen.name)
    function hudAnchorX(kind) {
        const it = kind === "brightness" ? ccItem : soundItem
        return it.mapToItem(null, it.width / 2, 0).x
    }

    // Left/Right in an open menu walks the titles (5.1 keyboard navigation); only the bar of the screen the menu is on answers.
    Connections {
        target: ShellState
        enabled: bar.popups && bar.answersKeys
        function onMenuAtRequested(i) {
            const t = bar.titleItems()[i] || (foldTitle.visible ? foldTitle : null)
            if (!t) return
            ShellState.menuX = t.menuLeft()
            ShellState.openMenu = t.menu
        }
        function onMenuStepRequested(d) {
            const titles = bar.titleItems()
            const cur = titles.findIndex((t) => t.open)
            if (cur < 0) return
            const next = titles[(cur + d + titles.length) % titles.length]
            ShellState.menuX = next.menuLeft()
            ShellState.openMenu = next.menu
        }
    }

    function titleItems() {
        const titles = []
        for (let i = 0; i < left.children.length; ++i)
            if (left.children[i].menu !== undefined && left.children[i].visible) titles.push(left.children[i])
        return titles
    }
    // a button went down on a title and is still down: over another title that one's menu opens, below the bar it is the menu's
    function dragMenus(p, released) {
        if (!released && ShellState.openMenu !== "" && p.y >= 0 && p.y < bar.height) {
            const t = titleItems().find((i) => p.x >= left.x + i.x && p.x < left.x + i.x + i.width)
            if (t && !t.open) { ShellState.menuX = t.menuLeft(); ShellState.openMenu = t.menu; return }
        }
        ShellState.dragMenu(p.x, p.y, released)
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
        spacing: bar.sideGap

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
                    font.family: Tokens.fontFamilySymbols
                    font.pixelSize: Tokens.menuBarLogoSize
                    color: bar.ink
                }
            }
            SFSymbol {   // without Apple's files: Shelf's own mark
                anchors.centerIn: parent
                visible: !logoImg.visible && !bar.sfPro
                name: "shelf.mark"; pointSize: Tokens.menuBarMarkSize
                color: bar.ink
            }
            implicitWidth: Tokens.menuBarLogoItemWidth
        }
        MenuTitle { id: appTitle; menu: "app"; host: bar; label: ShellState.activeApp; bold: true }
        Repeater {
            id: titles
            // Real menus when the frontmost app exports one (DBusMenu via KWin appmenu), else the fallbacks (5.1).
            // The app's own first menu usually duplicates our synthesized app-name menu; Golden Gate shows it once.
            model: AppMenu.valid
                   ? AppMenu.topLevel.filter((m) => !m.separator && m.text).map((m) => ({ menu: "dbus:" + m.id, label: m.text }))
                   : Menus.titlesFor(ShellState.activeApp, WindowTracker.activeMenuKind).map((t) => ({ menu: t, label: t }))
            onItemAdded: bar.arrange()
            onItemRemoved: bar.arrange()
            MenuTitle {
                required property var modelData
                required property int index
                menu: modelData.menu; host: bar; label: modelData.label
                visible: index < bar.titlesShown
            }
        }
        MenuTitle {   // the menus there was no room for, each a submenu (MenuPopup reads the names from `menu`)
            id: foldTitle
            objectName: "foldedMenus"
            host: bar
            visible: bar.titlesShown < titles.count
            readonly property var names: visible ? titles.model.slice(bar.titlesShown) : []
            menu: "fold:" + JSON.stringify(names)
            holdsOpen: names.some((t) => t.menu === ShellState.openMenu)
            implicitWidth: Tokens.menuBarStatusItemWidth
            SFSymbol { anchors.centerIn: parent; name: "chevron.right.2"; rotation: bar.mirrored ? 180 : 0; color: bar.ink; pointSize: 11 }
        }
    }

    // ---- right: status items, Control Center, clock
    StatusButton {   // Sound: anchored (not in the Row) so its position is valid before it becomes visible
        id: soundItem
        host: bar
        anchors { top: parent.top; bottom: parent.bottom }
        x: bar.mirrored ? status.x + status.width - status.edge + status.spacing : status.edge - status.spacing - width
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
    // Cmd+drag moves an item, or takes it off the bar (macOS); Settings > Menu Bar brings it back
    property Item dragItem: null
    property real dragAt: 0            // where its centre is wanted, from the end the menus are on
    function alongBar(x) { return mirrored ? status.width - x : x }
    property bool dragOut: false       // off the bar
    property string dragBefore: ""     // the item it would be put in front of
    readonly property bool arranging: dragItem !== null || settling.running
    Timer { id: settling; interval: Tokens.motionDuration("reorder") + 50 }
    Connections { target: ShellSettings; function onChanged() { bar.arrange() } }
    function arrange() { Qt.callLater(placeItems) }
    function statusIds() {
        const ids = []
        for (let i = 0; i < status.children.length; ++i) if (status.children[i].itemId) ids.push(status.children[i].itemId)
        return ids
    }
    // What there is no room for (Overflow.js): status items are hidden (behind the chevron if that is on), the last menus go in the >> menu
    property int titlesShown: 99
    readonly property real sideGap: Tokens.menuBarItemSpacing - 16
    onHudShownChanged: placeItems()
    function fold(ids) {
        const items = [], widths = [], at = {}
        for (let i = 0; i < status.children.length; ++i) {
            const c = status.children[i]
            if (c.itemId && c.wanted && c !== more) at[c.itemId] = c
        }
        for (const id of ids) if (at[id]) items.push({ id: id, w: at[id].implicitWidth })
        for (let i = 0; i < titles.count; ++i) if (titles.itemAt(i)) widths.push(titles.itemAt(i).implicitWidth)
        const fit = Overflow.fit({ width: status.width - Tokens.menuBarSideMargin, logo: logo.implicitWidth, app: appTitle.implicitWidth,
            appMin: Tokens.menuBarAppNameMin, titles: widths, titleGap: sideGap, fold: foldTitle.implicitWidth, items: items,
            itemGap: status.spacing, chevron: ShellSettings.menuBarChevron ? more.implicitWidth : 0, gap: Tokens.menuBarOverflowGap,
            reserve: hudShown === "volume" ? soundItem.implicitWidth + status.spacing : 0,
            max: Tokens.menuBarStatusItemsMax, expanded: more.expanded })
        if (!fit.chevron) more.expanded = false
        titlesShown = fit.titles === widths.length ? 99 : fit.titles
        appTitle.room = fit.app
        more.wanted = fit.chevron
        for (const id in at) at[id].folded = fit.hidden.includes(id)
    }
    // An open chevron that took the menus' room gives it back: soon after the pointer left the bar, or with another app
    readonly property bool menusFolded: more.expanded && titlesShown < 99
    readonly property bool inUse: hover.hovered || dragItem !== null
                                  || popups && (ShellState.openMenu !== "" || ShellState.controlCenterOpen || ShellState.notificationCenterOpen || ShellState.spotlightOpen)
    function foldAgain() { more.expanded = false; placeItems() }
    HoverHandler { id: hover; parent: bar.contentItem }
    Timer { interval: Tokens.menuBarRehideMs; running: bar.menusFolded && !bar.inUse; onTriggered: bar.foldAgain() }
    Connections { target: ShellState; function onActiveAppChanged() { if (bar.menusFolded) bar.foldAgain() } }
    function placeItems() {
        const rows = []
        const ids = BarOrder.order(ShellSettings.menuBarOrder, statusIds())
        if (!dragItem) fold(ids)
        for (const id of ids)
            for (let i = 0; i < status.children.length; ++i) {
                const c = status.children[i]
                if (c.itemId === id && c.wanted && !c.folded && c !== dragItem) rows.push(c)
            }
        let at = -1
        if (dragItem && !dragOut) {   // against the others' places without it, so that making room doesn't move the target
            at = rows.length
            let x = status.width
            for (let i = rows.length - 1; i >= 0; --i) {
                if (!BarOrder.movable(rows[i].itemId)) { if (rows[i].itemId === "clock") at = i }
                else if (x - rows[i].width / 2 > dragAt) at = i
                x -= rows[i].width + status.spacing
            }
            if (at === 0 && rows.length && rows[0].itemId === "more") at = 1
            dragBefore = at < rows.length ? rows[at].itemId : ""
        }
        let x = status.width
        for (let i = rows.length; i >= 0; --i) {
            if (i < rows.length) { x -= rows[i].width; rows[i].x = mirrored ? status.width - x - rows[i].width : x; x -= status.spacing }
            if (i === at) x -= dragItem.width + status.spacing
        }
        status.edge = x + status.spacing
        if (dragItem) dragItem.x = Math.max(0, Math.min(status.width - dragItem.width, alongBar(dragAt) - dragItem.width / 2))
    }
    Item {
        id: status
        anchors { left: parent.left; right: parent.right; rightMargin: Tokens.menuBarSideMargin - 6; top: parent.top; bottom: parent.bottom }
        readonly property real spacing: Tokens.menuBarStatusSpacing - 12
        property real edge: width      // where the items begin, from the end the menus are on
        onChildrenChanged: bar.arrange()
        onWidthChanged: bar.placeItems()

        // Settings > Menu Bar > Menu Bar Controls: unticked items are in ShellSettings.menuBarHidden
        // Off unless Settings > Menu Bar turns it on: then what doesn't fit, and other apps' extras past the limit, wait here
        StatusButton {
            id: more
            objectName: "overflowChevron"
            host: bar; itemId: "more"; label: qsTr("More Menu Bar Items")
            property bool expanded: false
            wanted: false
            implicitWidth: Tokens.menuBarStatusItemWidth
            onClicked: { ShellState.CloseAll(); expanded = !expanded; bar.placeItems() }
            SFSymbol { anchors.centerIn: parent; name: more.expanded !== bar.mirrored ? "chevron.right" : "chevron.left"; color: bar.ink; pointSize: 11 }
        }
        Repeater {   // other apps' menu bar extras (StatusNotifierItem), left of Shelf's own
            model: StatusItems.items
            StatusItem { host: bar }
        }
        StatusButton {   // a screen recording is running (Cmd+Shift+5): stop it
            objectName: "stopRecording"
            host: bar; itemId: "recording"; label: qsTr("Stop Recording")
            wanted: Recording.active
            onClicked: Recording.stop()
            SFSymbol { anchors.centerIn: parent; name: "stop.circle"; color: bar.ink; pointSize: 14 }
        }
        StatusButton {   // Focus: the glyph of the mode that is on ("Show When Active"); opens the list of modes
            objectName: "focusItem"
            host: bar; itemId: "focus"; label: qsTr("Focus")
            wanted: ShellSettings.activeFocusId !== "" && !ShellSettings.menuBarHidden.includes("focus")
            active: bar.popups && ShellState.controlCenterOpen && ControlDetails.open === "focus"
            onClicked: bar.openModule("focus")
            SFSymbol { anchors.centerIn: parent; name: ShellSettings.activeFocus.icon || "moon.fill"; color: bar.ink; pointSize: 13 }
        }
        StatusButton {   // fast user switching: only with a second person on this computer
            id: usersItem
            objectName: "usersItem"
            host: bar; itemId: "users"
            Accessible.role: Accessible.ButtonMenu
            Accessible.name: qsTr("Switch User")
            wanted: UserSwitch.available && !ShellSettings.menuBarHidden.includes("users")
            active: bar.popups && ShellState.openMenu === "users"
            onClicked: {
                if (active) { ShellState.openMenu = ""; return }
                ShellState.menuX = mapToItem(null, bar.mirrored ? width : 0, 0).x
                ShellState.openMenu = "users"
            }
            SFSymbol { anchors.centerIn: parent; name: "person.crop.circle.fill"; color: bar.ink; pointSize: 13 }
        }
        StatusButton {   // input menu: only with two or more keyboard layouts
            objectName: "inputItem"
            host: bar; itemId: "input"
            Accessible.role: Accessible.ButtonMenu
            Accessible.name: qsTr("Input menu, %1").arg(InputSources.name)
            wanted: InputSources.available && !ShellSettings.menuBarHidden.includes("input")
            active: bar.popups && ShellState.openMenu === "input"
            implicitWidth: Tokens.menuBarInputBadgeWidth + 12
            onClicked: {
                if (active) { ShellState.openMenu = ""; return }
                ShellState.menuX = mapToItem(null, bar.mirrored ? width : 0, 0).x
                ShellState.openMenu = "input"
            }
            Rectangle {
                anchors.centerIn: parent
                width: Tokens.menuBarInputBadgeWidth; height: Tokens.menuBarInputBadgeHeight
                radius: Tokens.menuBarInputBadgeRadius
                color: "transparent"
                border.width: 1; border.color: bar.ink
                Text { anchors.centerIn: parent; text: InputSources.badge; font.family: Tokens.fontFamilyText; font.pixelSize: Tokens.menuBarInputBadgeFont; font.weight: Font.DemiBold; color: bar.ink }
            }
        }
        StatusButton {
            host: bar; itemId: "battery"; label: qsTr("Battery")
            wanted: (SystemStatus.hasBattery || ShellState.demo) && !ShellSettings.menuBarHidden.includes("battery")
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
            host: bar; itemId: "wifi"; label: qsTr("Wi-Fi")
            wanted: !ShellSettings.menuBarHidden.includes("wifi")
                    && !(ShellSettings.onlyPresent && SystemStatus.absent.includes("wifi") && !SystemStatus.ethernet)
            // macOS: the Wi-Fi menu (networks + Wi-Fi Settings…) = Control Center's Wi-Fi module opened up
            active: bar.popups && ShellState.controlCenterOpen && ControlDetails.open === "wifi"
            onClicked: bar.openModule("wifi")
            SFSymbol {
                anchors.centerIn: parent
                name: SystemStatus.ethernet && !SystemStatus.wifiSsid ? "cable.connector"
                      : SystemStatus.wifiEnabled ? "wifi" : "wifi.slash"
                color: bar.ink; pointSize: 13
            }
        }
        StatusButton {
            host: bar; itemId: "spotlight"; label: qsTr("Spotlight")
            wanted: !ShellSettings.menuBarHidden.includes("spotlight")
            onClicked: ShellState.ToggleSpotlight()
            active: bar.popups && ShellState.spotlightOpen
            SFSymbol { anchors.centerIn: parent; name: "magnifyingglass"; color: bar.ink; pointSize: 12.5 }
        }
        StatusButton {
            id: ccItem
            host: bar; itemId: "controlcenter"; label: qsTr("Control Center")
            readonly property bool display: bar.hudShown === "brightness"
            onClicked: ShellState.ToggleControlCenter()
            active: bar.popups && ShellState.controlCenterOpen || display
            fill: display ? Tokens.hudMenuPill : bar.highlight
            SFSymbol { anchors.centerIn: parent; name: ccItem.display ? "display" : "switch.2"; color: bar.ink; pointSize: 13 }
        }
        StatusButton {   // Jarvis (Siri's spot): the answer card under the Spotlight pill, in Ask mode
            host: bar; itemId: "jarvis"; label: qsTr("Jarvis")
            wanted: !ShellSettings.menuBarHidden.includes("jarvis")
            onClicked: {
                if (Jarvis.cardOpen && ShellState.spotlightOpen) { ShellState.spotlightOpen = false; return }
                Jarvis.openCard()
                ShellState.ShowSpotlight("")
            }
            active: bar.popups && Jarvis.cardOpen && ShellState.spotlightOpen
            SFSymbol { anchors.centerIn: parent; name: "jarvis"; color: bar.ink; pointSize: 13 }
        }
        StatusButton {
            host: bar; itemId: "clock"; label: clock.text
            onClicked: ShellState.ToggleNotificationCenter()
            active: bar.popups && ShellState.notificationCenterOpen
            Text {
                id: clock
                anchors.centerIn: parent
                anchors.verticalCenterOffset: bar.fine ? Tokens.labelDrop : 0
                readonly property bool seconds: ShellSettings.clockSeconds
                readonly property date now: seconds ? SecondClock.now : MinuteClock.now   // SecondClock runs only then (Main.qml)
                readonly property string dateFormat: ClockFormat.dateFormat(ShellSettings)
                font.family: Tokens.bodyFont.family; font.pixelSize: Tokens.bodyFont.pixelSize
                font.features: seconds ? { "tnum": 1 } : ({})   // digits of one width, or the bar would shift every second
                color: bar.ink
                text: ClockFormat.text(dateFormat ? Qt.formatDateTime(now, dateFormat) : "",
                                       now.getHours(), now.getMinutes(), now.getSeconds(), ShellSettings)
            }
            implicitWidth: clock.implicitWidth + 12
        }
    }
    MouseArea {   // Cmd+drag; every other press goes to the items below
        id: arrangeArea
        x: bar.mirrored ? status.x : status.edge; width: status.width - status.edge; height: parent.height
        property point from
        property var ghost: null
        onPressed: (m) => {
            const at = mapToItem(status, m.x, m.y)
            const c = m.modifiers & Qt.MetaModifier ? status.childAt(at.x, at.y) : null
            if (!c || !c.itemId || !BarOrder.movable(c.itemId)) { m.accepted = false; return }
            from = at
            pressed_ = c
        }
        property Item pressed_: null
        onPositionChanged: (m) => {
            if (!pressed_) return
            const at = mapToItem(status, m.x, m.y)
            if (!bar.dragItem) {
                if (Math.hypot(at.x - from.x, at.y - from.y) < 4) return
                ShellState.CloseAll()
                bar.dragAt = bar.alongBar(pressed_.x + pressed_.width / 2)
                bar.dragItem = pressed_
                pressed_.z = 1
                ghost = ghostComponent.createObject(null, { screen: bar.screen, itemSize: Qt.size(pressed_.width, pressed_.height),
                                                            removes: BarOrder.removable(pressed_.itemId) })
                const g = ghost
                pressed_.grabToImage((r) => { if (g) { g.shot = r; g.picture = r.url } })
            }
            bar.dragAt = bar.alongBar(at.x)
            bar.dragOut = at.y > status.height + Tokens.menuBarDragOff
            bar.dragItem.opacity = bar.dragOut ? 0 : 1
            const s = mapToItem(null, m.x, m.y)
            ghost.at = Qt.point(s.x, s.y); ghost.out = bar.dragOut
            bar.placeItems()
        }
        onReleased: end(true)
        onCanceled: end(false)
        function end(drop) {
            const it = bar.dragItem, id = it ? it.itemId : ""
            pressed_ = null
            if (!it) return
            const off = bar.dragOut, g = ghost
            ghost = null
            settling.restart()
            bar.dragItem = null; bar.dragOut = false
            it.z = 0; it.opacity = 1
            if (drop && off && BarOrder.removable(id)) {
                g.finished.connect(() => g.destroy())
                g.vanish()
                ShellSettings.setMenuBarShown(id, false)
            } else {
                g.destroy()
                if (drop && !off) ShellSettings.menuBarOrder = BarOrder.moved(ShellSettings.menuBarOrder, bar.statusIds(), id, bar.dragBefore)
            }
            bar.placeItems()
        }
    }
    Component { id: ghostComponent; DragGhost { property var shot } }   // shot: keeps the grabbed picture alive
}
