import QtQuick
import QtQuick.Window
import ShelfKit
import ShelfShell
import "Widgets.js" as W

// Widget gallery (SPEC-widgets.md, ref 15 / Apple Support mchl52be5da5): a glass bottom sheet over the desktop
// while WidgetsModel.editing. Sidebar = search + All Widgets + one row per widget kind; content = previews of every
// size. Click a preview to add it (desktop: first free cell; NC: appended), or drag it out of the sheet onto the
// desktop (snaps to the grid). Done / Escape ends editing. The surface is full screen so a dragged preview can
// follow the pointer anywhere, but it only takes input inside the sheet (pointer grabs continue outside).
Window {
    id: gal
    width: screen ? screen.width : 1440
    height: screen ? screen.height : 900
    color: "transparent"
    title: "shelf-wgallery"
    visible: false
    readonly property string category: WidgetsModel.galleryCategory   // "" = All Widgets, else a kind
    readonly property string query: search.text.trim().toLowerCase()
    readonly property bool toNc: WidgetsModel.editPlace === "nc"
    readonly property real pitch: Tokens.widgetsSmall + Tokens.widgetsGap
    readonly property real originX: Tokens.widgetsMargin
    readonly property real originY: Tokens.menuBarHeight + Tokens.widgetsTop

    Component.onCompleted: {
        LayerShell.configure(gal, "shelf-wgallery", ["top", "bottom", "left", "right"], -1, "overlay", "ondemand")
        visible = Qt.binding(() => WidgetsModel.editing || sink.running)
    }
    // Done: the sheet sinks back below the screen edge (it rose with the spring); Reduce motion: it just goes
    Connections {
        target: WidgetsModel
        function onEditingChanged() {
            if (WidgetsModel.editing) { sink.stop(); if (gal.visible) { rise.from = lift.y; rise.restart() } }
            else if (!Tokens.reduceMotion) { rise.stop(); sink.restart() }
        }
    }
    onVisibleChanged: {
        if (!visible) { search.text = ""; WidgetsModel.galleryCategory = ""; return }
        keys.forceActiveFocus()
        rise.from = Tokens.reduceMotion ? 0 : Tokens.widgetsGalleryHeight
        rise.restart()
        Qt.callLater(syncShape)
    }
    function syncShape() {
        // the blur region runs past the screen bottom so only the top corners are rounded
        LayerShell.setBlurRects(gal, [Qt.rect(sheet.x, sheet.y + lift.y, sheet.width, sheet.height + Tokens.widgetsGalleryRadius)])
        // input at the sheet's resting place, not per frame of the rise/sink: Qt Wayland commits the surface on
        // each input-region change, and doing that every frame next to the glass region halves the frame rate
        LayerShell.setInputRect(gal, sheet.x, sheet.y, sheet.width, sheet.height)
    }
    function done() { WidgetsModel.editing = false }
    function addWidget(kind, size) { WidgetsModel.add(kind, size, gal.toNc ? "nc" : "desktop") }
    function kindName(kind) {
        const ks = WidgetsModel.kinds()
        for (let i = 0; i < ks.length; ++i) if (ks[i].kind === kind) return ks[i].name
        return kind
    }

    Item {
        id: keys
        focus: true
        Keys.onEscapePressed: gal.done()
    }

    // ---- the sheet
    Item {
        id: sheet
        x: Math.round((gal.width - width) / 2)
        y: gal.height - height
        width: Math.min(Tokens.widgetsGalleryWidth, gal.width)
        height: Math.min(Tokens.widgetsGalleryHeight, gal.height - 2 * Tokens.menuBarHeight)
        transform: Translate { id: lift; onYChanged: gal.syncShape() }
        MotionAnimation { id: rise; target: lift; property: "y"; from: Tokens.reduceMotion ? 0 : Tokens.widgetsGalleryHeight; to: 0
                          role: "panel" }
        MotionAnimation { id: sink; target: lift; property: "y"; to: Tokens.widgetsGalleryHeight; role: "appear"; curve: "easeIn" }

        Rectangle {   // veil over the glass; runs off the bottom edge (square bottom corners off screen)
            width: parent.width
            height: parent.height + Tokens.widgetsGalleryRadius
            radius: Tokens.widgetsGalleryRadius
            color: Tokens.widgetSheetVeil
            border.width: 1
            border.color: Tokens.widgetSheetRim
        }
        MouseArea { anchors.fill: parent; onPressed: keys.forceActiveFocus() }   // swallow clicks on the glass

        // ---- sidebar
        Rectangle {   // search field
            id: searchBox
            x: Tokens.widgetsSearchX; y: Tokens.widgetsSearchY
            width: Tokens.widgetsSearchWidth; height: Tokens.widgetsSearchHeight; radius: height / 2
            color: Tokens.widgetSearch
            border.width: search.activeFocus ? 3 : 0.5
            border.color: search.activeFocus ? Qt.rgba(Tokens.accent.r, Tokens.accent.g, Tokens.accent.b, 0.55) : Tokens.separator
            SFSymbol {
                id: glass
                anchors { left: parent.left; leftMargin: 10; verticalCenter: parent.verticalCenter }
                name: "magnifyingglass"; pointSize: 13; color: Tokens.labelSecondary
            }
            TextInput {
                id: search
                anchors { left: glass.right; leftMargin: 6; right: parent.right; rightMargin: 10; verticalCenter: parent.verticalCenter }
                font: Tokens.bodyStyleFont
                color: Tokens.labelPrimary
                clip: true
                Keys.onEscapePressed: if (text) text = ""; else gal.done()
                Text {
                    visible: !parent.text
                    text: "Search Widgets"
                    font: parent.font
                    color: Tokens.labelSecondary
                }
            }
            TapHandler { onTapped: search.forceActiveFocus() }
        }
        Repeater {
            model: [{ kind: "", name: "All Widgets" }].concat(WidgetsModel.kinds())
            Item {
                required property var modelData
                required property int index
                readonly property bool selected: gal.category === modelData.kind && !gal.query
                x: 0; y: Tokens.widgetsRowTop + index * Tokens.widgetsRowPitch
                width: Tokens.widgetsSidebarWidth; height: Tokens.widgetsRowPitch
                Rectangle {
                    x: Tokens.widgetsRowSelectionX; width: Tokens.widgetsRowSelectionWidth; height: parent.height
                    radius: Tokens.widgetsRowSelectionRadius
                    color: Tokens.widgetSidebarSelection
                    visible: parent.selected
                }
                KindIcon {
                    x: Tokens.widgetsRowIconX; anchors.verticalCenter: parent.verticalCenter
                    kind: modelData.kind
                }
                Text {
                    x: Tokens.widgetsRowLabelX; anchors.verticalCenter: parent.verticalCenter
                    text: modelData.name
                    font: Tokens.bodyStyleFont
                    color: Tokens.labelPrimary
                }
                TapHandler { onTapped: { search.text = ""; WidgetsModel.galleryCategory = modelData.kind; content.contentY = 0 } }
            }
        }
        Rectangle {   // sidebar separator
            x: Tokens.widgetsSidebarWidth; width: 1
            height: parent.height - Tokens.widgetsFooterHeight
            color: Tokens.separator
        }

        // ---- content
        Flickable {
            id: content
            Scroller { of: content }
            x: Tokens.widgetsSidebarWidth + Tokens.widgetsContentGap
            width: parent.width - x - Tokens.widgetsContentRight
            height: parent.height - Tokens.widgetsFooterHeight
            clip: true
            contentHeight: body.height + Tokens.widgetsContentGap
            boundsBehavior: Flickable.StopAtBounds
            Item {
                id: body
                width: content.width
                height: childrenRect.height
                readonly property bool showAll: gal.category === "" && !gal.query

                Rectangle {   // intro card
                    id: intro
                    visible: body.showAll
                    y: Tokens.widgetsIntroY
                    width: parent.width; height: visible ? Tokens.widgetsIntroHeight : 0
                    radius: Tokens.widgetsIntroRadius
                    color: Tokens.widgetIntro
                    Column {
                        x: Tokens.widgetsIntroTextX
                        width: parent.width * 0.52
                        anchors.verticalCenter: parent.verticalCenter
                        spacing: 4
                        Text {
                            text: gal.toNc ? "Widgets in Notification Center" : "Widgets on Desktop"
                            font: Tokens.title3StyleEmphasizedFont; color: Tokens.labelPrimary
                        }
                        Text {
                            width: parent.width
                            wrapMode: Text.Wrap
                            text: gal.toNc ? "Click a widget to add it to Notification Center, or drag it to the top-right corner of the desktop."
                                           : "Place widgets directly on the desktop by dragging them from the widget gallery, or click one to add it."
                            font: Tokens.bodyStyleFont; color: Tokens.labelPrimary
                        }
                    }
                    Item {   // little desktop illustration with widget tiles
                        anchors { right: parent.right; rightMargin: Tokens.widgetsIntroTextX; bottom: parent.bottom }
                        width: parent.height * 1.5; height: parent.height - Tokens.widgetsIntroY - 12
                        clip: true
                        Rectangle {
                            width: parent.width; height: parent.height + 12; radius: 8
                            gradient: Gradient {
                                GradientStop { position: 0; color: Qt.lighter(Tokens.accent, 1.25) }
                                GradientStop { position: 1; color: Qt.darker(Tokens.accent, 1.1) }
                            }
                        }
                        Grid {
                            x: 10; y: 14; columns: 2; spacing: 6
                            Repeater {
                                model: 4
                                Rectangle { width: 30; height: 30; radius: 7; color: Qt.rgba(1, 1, 1, 0.75) }
                            }
                        }
                        Rectangle { x: 10; y: 86; width: 66; height: 30; radius: 7; color: Qt.rgba(1, 1, 1, 0.75) }
                    }
                }
                Text {
                    id: sectionTitle
                    y: body.showAll ? Tokens.widgetsSectionY : Tokens.widgetsIntroY
                    text: body.showAll ? "Suggestions" : gal.query ? "Results" : gal.kindName(gal.category)
                    font: body.showAll ? Tokens.bodyStyleEmphasizedFont : Tokens.title3StyleEmphasizedFont
                    color: body.showAll ? Tokens.labelSecondary : Tokens.labelPrimary
                }

                // All Widgets: every kind x size, packed densely on a preview-cell grid (like ref 15's Suggestions)
                Item {
                    id: packed
                    visible: body.showAll
                    y: Tokens.widgetsGridY
                    width: parent.width
                    readonly property real unit: Tokens.widgetsSmall * Tokens.widgetsPreviewScale
                    readonly property real step: unit + Tokens.widgetsPreviewGap
                    readonly property int columns: Math.max(2, Math.floor((width + Tokens.widgetsPreviewGap) / step))
                    readonly property var layout: {
                        const order = []
                        const ks = WidgetsModel.kinds()
                        for (const s of ["small", "medium", "large", "xlarge"])
                            for (const k of ks) if (k.sizes.indexOf(s) >= 0) order.push({ kind: k.kind, size: s })
                        const taken = []
                        const free = (c, r, w, h) => {
                            if (c + w > columns) return false
                            for (const t of taken)
                                if (c < t.c + t.w && t.c < c + w && r < t.r + t.h && t.r < r + h) return false
                            return true
                        }
                        let rowsUsed = 0
                        const placedItems = []
                        for (const it of order) {
                            const w = W.cols(it.size), h = W.rows(it.size)
                            if (w > columns) continue
                            placed: for (let r = 0; ; ++r)
                                for (let c = 0; c <= columns - w; ++c)
                                    if (free(c, r, w, h)) { taken.push({ c: c, r: r, w: w, h: h }); it.c = c; it.r = r; break placed }
                            rowsUsed = Math.max(rowsUsed, it.r + h)
                            placedItems.push(it)
                        }
                        return { items: placedItems, rows: rowsUsed }
                    }
                    height: visible ? layout.rows * step : 0
                    Repeater {
                        model: packed.layout.items
                        Preview {
                            required property var modelData
                            x: modelData.c * packed.step; y: modelData.r * packed.step
                            kind: modelData.kind; size: modelData.size
                        }
                    }
                }

                // One kind (sidebar) or search results: previews with a title and description underneath
                Flow {
                    visible: !body.showAll
                    y: sectionTitle.y + sectionTitle.height + Tokens.widgetsIntroY
                    width: parent.width
                    spacing: Tokens.widgetsContentGap
                    Repeater {
                        model: {
                            if (body.showAll) return []
                            const out = []
                            for (const k of WidgetsModel.kinds()) {
                                const hit = gal.query ? (k.name + " " + k.description).toLowerCase().indexOf(gal.query) >= 0
                                                      : k.kind === gal.category
                                if (hit) for (const s of k.sizes) out.push({ kind: k.kind, size: s, name: k.name, description: k.description })
                            }
                            return out
                        }
                        Column {
                            required property var modelData
                            spacing: Tokens.widgetsPreviewLabelGap
                            width: Math.max(prev.width, Tokens.widgetsSmall)
                            Preview { id: prev; anchors.horizontalCenter: parent.horizontalCenter; kind: modelData.kind; size: modelData.size }
                            Text {
                                width: parent.width; horizontalAlignment: Text.AlignHCenter
                                text: modelData.name + " \u00b7 " + W.sizeNames[modelData.size]
                                font: Tokens.subheadlineStyleEmphasizedFont; color: Tokens.labelPrimary
                            }
                            Text {
                                width: parent.width; horizontalAlignment: Text.AlignHCenter; wrapMode: Text.Wrap
                                text: modelData.description
                                font: Tokens.subheadlineStyleFont; color: Tokens.labelSecondary
                            }
                        }
                    }
                }
                Text {
                    visible: gal.query !== "" && !WidgetsModel.kinds().some(k => (k.name + " " + k.description).toLowerCase().indexOf(gal.query) >= 0)
                    y: sectionTitle.y + sectionTitle.height + Tokens.widgetsIntroY
                    text: "No Results"
                    font: Tokens.bodyStyleFont; color: Tokens.labelSecondary
                }
            }
        }

        // ---- footer
        Text {
            x: Tokens.widgetsFooterTextX
            anchors.verticalCenter: doneButton.verticalCenter
            text: gal.toNc ? "Click a widget to add it to Notification Center\u2026" : "Drag a widget to place it on the desktop\u2026"
            font: Tokens.bodyStyleEmphasizedFont
            color: Tokens.labelPrimary
        }
        Rectangle {
            id: doneButton
            x: parent.width - width - Tokens.widgetsDoneRight
            y: parent.height - Tokens.widgetsFooterHeight + (Tokens.widgetsFooterHeight - height) / 2
            width: Tokens.widgetsDoneWidth; height: Tokens.widgetsDoneHeight; radius: height / 2
            color: doneTap.pressed ? Qt.darker(Tokens.accent, 1.15) : Tokens.accent
            Text { anchors.centerIn: parent; text: "Done"; font: Tokens.bodyStyleEmphasizedFont; color: "white" }
            TapHandler { id: doneTap; onTapped: gal.done() }
        }
    }

    // ---- drag a preview out onto the desktop
    Rectangle {   // landing cell on the desktop grid
        id: landing
        visible: false
        radius: Tokens.widgetRadius
        color: Tokens.widgetDropTarget
    }
    WidgetCard {
        id: proxy
        visible: false
        preview: true
        opacity: 0.92
        property point grab   // pointer offset inside the full-size card
    }
    function outsideSheet(p) { return p.y < sheet.y || p.x < sheet.x || p.x > sheet.x + sheet.width }
    function landingCell() {
        const c = Qt.point(Math.max(0, Math.round((proxy.x - originX) / pitch)), Math.max(0, Math.round((proxy.y - originY) / pitch)))
        return WidgetsModel.freeSpot(W.cols(proxy.size), W.rows(proxy.size), c.x, c.y)
    }
    function dragMoved(kind, size, scenePos, grab) {
        if (!proxy.visible) { proxy.kind = kind; proxy.size = size; proxy.grab = grab; proxy.visible = true }
        proxy.x = scenePos.x - proxy.grab.x; proxy.y = scenePos.y - proxy.grab.y
        const cell = outsideSheet(scenePos) && !toNc ? landingCell() : Qt.point(-1, -1)
        landing.visible = cell.x >= 0
        if (landing.visible) {
            landing.x = originX + cell.x * pitch; landing.y = originY + cell.y * pitch
            landing.width = proxy.width; landing.height = proxy.height
        }
    }
    function dragEnded(scenePos) {
        if (!proxy.visible) return
        if (outsideSheet(scenePos)) {
            if (toNc) WidgetsModel.add(proxy.kind, proxy.size, "nc")
            else { const cell = landingCell(); if (cell.x >= 0) WidgetsModel.add(proxy.kind, proxy.size, "desktop", cell.x, cell.y) }
        }
        proxy.visible = false
        landing.visible = false
    }

    // a scaled-down widget in the gallery: click adds it, drag places it. The cards are built after the sheet is on
    // screen, a few per frame while it rises, and those further down only when they are scrolled near: all of them at
    // once kept the sheet waiting for 0.2 s.
    component Preview: Item {
        id: pv
        property string kind
        property string size
        readonly property real fullWidth: W.span(W.cols(size), Tokens.widgetsSmall, Tokens.widgetsGap)
        readonly property real fullHeight: W.span(W.rows(size), Tokens.widgetsSmall, Tokens.widgetsGap)
        width: fullWidth * Tokens.widgetsPreviewScale
        height: fullHeight * Tokens.widgetsPreviewScale
        property bool near: false
        function look() { if (!near) near = mapToItem(content, 0, 0).y < content.height + Tokens.widgetsSmall }
        Component.onCompleted: Qt.callLater(look)
        Connections { target: content; enabled: !pv.near; function onContentYChanged() { pv.look() } }
        Connections { target: gal; enabled: !pv.near; function onVisibleChanged() { Qt.callLater(pv.look) } }
        opacity: drag.active ? 0.4 : 1
        scale: tap.pressed && !drag.active ? 0.96 : 1
        Loader {
            id: slot
            asynchronous: true
            active: pv.near && gal.visible
            scale: Tokens.widgetsPreviewScale
            transformOrigin: Item.TopLeft
            opacity: status === Loader.Ready ? 1 : 0
            Behavior on opacity { MotionAnimation { role: "fade"; curve: "easeOut" } }
            sourceComponent: WidgetCard { kind: pv.kind; size: pv.size; preview: true }
        }
        TapHandler { id: tap; onTapped: gal.addWidget(pv.kind, pv.size) }
        DragHandler {
            id: drag
            target: null
            property point start
            onActiveChanged: {
                if (active) start = Qt.point(centroid.pressPosition.x / Tokens.widgetsPreviewScale, centroid.pressPosition.y / Tokens.widgetsPreviewScale)
                else gal.dragEnded(centroid.scenePosition)
            }
            onCentroidChanged: if (active) gal.dragMoved(pv.kind, pv.size, centroid.scenePosition, start)
        }
    }

    // sidebar icon: a small tile per kind (our own drawings; no Apple app icons)
    component KindIcon: Item {
        id: ki
        property string kind
        width: Tokens.widgetsRowIcon; height: width
        readonly property real r: width * 0.2237
        Rectangle {   // All Widgets: two outlined tiles
            visible: ki.kind === ""
            anchors.fill: parent
            color: "transparent"
            SFSymbol { anchors.centerIn: parent; name: "square.grid.2x2"; pointSize: 17; color: Tokens.labelPrimary }
        }
        Rectangle {
            visible: ki.kind === "calendar"
            anchors.fill: parent; radius: ki.r
            color: "white"   // app-icon tiles look the same in both appearances
            border.width: 0.5; border.color: Tokens.separator
            Text { anchors.horizontalCenter: parent.horizontalCenter; y: 1; text: Qt.formatDate(new Date(), "ddd").toUpperCase()
                   font.family: Tokens.fontFamilyText; font.pixelSize: 6; font.weight: Font.DemiBold; color: Tokens.widgetToday }
            Text { anchors.horizontalCenter: parent.horizontalCenter; y: 7; text: new Date().getDate()
                   font.family: Tokens.fontFamilyDisplay; font.pixelSize: 13; color: "black" }
        }
        Rectangle {
            visible: ki.kind === "clock"
            anchors.fill: parent; radius: ki.r
            color: "black"
            Rectangle { anchors.centerIn: parent; width: parent.width - 5; height: width; radius: width / 2; color: "white"
                Rectangle { x: parent.width / 2 - 0.75; y: 3.5; width: 1.5; height: parent.height / 2 - 3.5; color: "black" }
                Rectangle { x: parent.width / 2; y: parent.height / 2 - 0.75; width: parent.width / 2 - 5; height: 1.5; color: "black" }
                Rectangle { x: parent.width / 2 - 0.5; y: parent.height / 2; width: 1; height: parent.height / 2 - 3; color: Tokens.widgetClockSecond }
            }
        }
        AppIcon { visible: ki.kind === "system"; anchors.centerIn: parent; size: parent.width * 1.243; name: "activity-monitor" }
        Rectangle {   // Batteries: green tile, white battery
            visible: ki.kind === "batteries"
            anchors.fill: parent; radius: ki.r
            color: Tokens.widgetBatteryLevel
            SFSymbol { anchors.centerIn: parent; name: "battery.100"; pointSize: 14; color: Tokens.widgetDimInk }
        }
        Rectangle {   // Notes: white tile with a Notes-yellow glyph
            visible: ki.kind === "notes"
            anchors.fill: parent; radius: ki.r
            color: Tokens.widgetCardSolid
            border.width: 0.5; border.color: Tokens.separator
            SFSymbol { anchors.centerIn: parent; name: "note.text"; pointSize: 14; color: Tokens.widgetNotesAccent }
        }
        Rectangle {   // Photos: white tile, sky-blue photo glyph
            visible: ki.kind === "photos"
            anchors.fill: parent; radius: ki.r
            color: Tokens.widgetCardSolid
            border.width: 0.5; border.color: Tokens.separator
            SFSymbol { anchors.centerIn: parent; name: "photo"; pointSize: 14; color: Tokens.widgetRingMemory }
        }
        Rectangle {   // World Clock: black tile, white globe (our drawing, no Clock app icon)
            visible: ki.kind === "worldclock"
            anchors.fill: parent; radius: ki.r
            color: Tokens.widgetClockNightFace
            SFSymbol { anchors.centerIn: parent; name: "globe"; pointSize: 14; color: Tokens.widgetClockNightInk }
        }
        Rectangle {   // Now Playing: a Music-style red tile with a white note
            visible: ki.kind === "nowplaying"
            anchors.fill: parent; radius: ki.r
            gradient: Gradient {
                GradientStop { position: 0; color: Tokens.widgetNowPlayingTileTop }
                GradientStop { position: 1; color: Tokens.widgetNowPlayingTileBottom }
            }
            SFSymbol { anchors.centerIn: parent; name: "music.note"; pointSize: 14; color: Tokens.widgetDimInk }
        }
        Rectangle {
            visible: ki.kind === "weather"
            anchors.fill: parent; radius: ki.r
            gradient: Gradient {
                GradientStop { position: 0; color: Qt.lighter(Tokens.widgetRingMemory, 1.2) }
                GradientStop { position: 1; color: Tokens.widgetRingMemory }
            }
            WeatherGlyph { anchors.centerIn: parent; name: "cloud.sun.fill"; pointSize: 14; color: Tokens.widgetDimInk }
        }
    }
}
