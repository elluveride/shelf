import QtQuick
import ShelfKit
import ShelfShell

// Control Center edit mode: the controls gallery (27-Golden-Gate-Finder-Control-Center-Edit.png). A frosted panel
// left of the CC grid: search field + category sidebar; on the right "What's New", Suggestions and one section per
// category, each control drawn like its CC tile with a caption; footer hint + Done. Drag a control onto the grid
// (ControlCenter owns the drag proxy and snapping) or click it to add it at the first free spot.
Item {
    id: g
    width: Tokens.controlCenterGalleryWidth
    height: Tokens.controlCenterGalleryHeight
    property string category: "All Controls"
    property string query: ""
    readonly property real step: Tokens.controlCenterCell + Tokens.controlCenterGap
    readonly property real r: Tokens.controlCenterGalleryRadius
    signal done()
    signal addRequested(string id)
    signal dragStarted(string id, real px, real py, real w, real h)
    signal dragMoved(real px, real py)
    signal dragEnded()
    // the search field has focus when the gallery opens (ref: caret in "Search Controls")
    onVisibleChanged: if (visible) { UserSwitch.refresh(); search.forceActiveFocus() } else { query = ""; search.text = ""; category = "All Controls" }

    // what this computer can't do isn't offered
    function offered(ids) { CCLayout.extras; return ids.filter((id) => (id !== "battery" || SystemStatus.hasBattery || ShellState.demo) && (id !== "switchuser" || UserSwitch.available) && !CCLayout.absent.includes(id) && CCLayout.possible(id)) }
    readonly property var categories: CCLayout.categories().filter((c, i) => i === 0 || offered(CCLayout.inCategory(c.name)).length > 0)
    // [{title, ids}] for the current category / search
    readonly property var sections: {
        const q = query.trim().toLowerCase()
        if (q.length) {
            const hits = CCLayout.catalog().filter((c) => offered([c.id]).length && (c.label.toLowerCase().indexOf(q) >= 0 || c.title.toLowerCase().indexOf(q) >= 0))
            return [{ title: hits.length ? "Results" : "No Results", ids: hits.map((c) => c.id) }]
        }
        if (category !== "All Controls") return [{ title: category, ids: offered(CCLayout.inCategory(category)) }]
        // Settings > Menu Bar > "Show suggestions in Control Gallery"
        const out = ShellSettings.controlGallerySuggestions ? [{ title: "Suggestions", ids: CCLayout.suggestions() }] : []
        for (const c of categories.slice(1)) out.push({ title: c.name, ids: offered(CCLayout.inCategory(c.name)) })
        return out
    }
    function tileRadius(cols, rows, h) {
        return cols === 2 && rows === 2 ? Tokens.controlCenterNowPlayingRadius
             : cols === Tokens.controlCenterColumns ? Tokens.controlCenterSliderRadius : Math.min(h / 2, Tokens.controlCenterCell / 2)
    }

    Rectangle {   // 0.5 pt outer hairline
        anchors { fill: parent; margins: -Tokens.controlCenterRimWidth }
        radius: g.r + Tokens.controlCenterRimWidth
        color: "transparent"
        border.width: Tokens.controlCenterRimWidth
        border.color: Tokens.ccGalleryOutline
    }
    Rectangle {   // one shape: sidebar veil | content veil (hard stop), so both follow the corner radius
        anchors.fill: parent
        radius: g.r
        gradient: Gradient {
            orientation: Gradient.Horizontal
            GradientStop { position: 0; color: Tokens.ccGallerySidebar }
            GradientStop { position: Tokens.controlCenterGallerySidebarWidth / g.width - 0.0001; color: Tokens.ccGallerySidebar }
            GradientStop { position: Tokens.controlCenterGallerySidebarWidth / g.width; color: Tokens.ccGalleryContent }
            GradientStop { position: 1; color: Tokens.ccGalleryContent }
        }
    }
    GlassRim {
        anchors.fill: parent
        radius: g.r
        lightX: 0; lightY: -1
        rimWidth: Tokens.controlCenterRimWidth * 2
        glowWidth: 1
        base: 0.35; strength: 0.65; glow: 0
        color: Tokens.menuRim
    }
    Rectangle { x: Tokens.controlCenterGallerySidebarWidth; width: 1; height: parent.height; color: Tokens.separator }
    MouseArea { anchors.fill: parent }   // clicks inside don't close CC

    // ---------------------------------------------------------------- sidebar
    Rectangle {
        id: field
        x: Tokens.controlCenterGallerySearchX; y: Tokens.controlCenterGallerySearchY
        width: Tokens.controlCenterGallerySearchWidth; height: Tokens.controlCenterGallerySearchHeight
        radius: height / 2
        color: Tokens.ccGallerySearch
        Rectangle {   // focus ring
            visible: search.activeFocus
            anchors { fill: parent; margins: -Tokens.controlCenterGallerySearchRing }
            radius: height / 2
            color: "transparent"
            border.width: Tokens.controlCenterGallerySearchRing * 2
            border.color: Qt.rgba(Tokens.accent.r, Tokens.accent.g, Tokens.accent.b, 0.6)
        }
        SFSymbol {
            id: mag
            anchors { left: parent.left; leftMargin: 8; verticalCenter: parent.verticalCenter }
            name: "magnifyingglass"; pointSize: 11; color: Tokens.labelSecondary
        }
        TextInput {
            id: search
            anchors { left: mag.right; leftMargin: 4; right: parent.right; rightMargin: 10; verticalCenter: parent.verticalCenter }
            font: Tokens.bodyFont
            color: Tokens.labelPrimary
            clip: true
            onTextChanged: g.query = text
            Keys.onEscapePressed: if (text.length) text = ""; else g.done()
            Text { visible: !search.text; text: "Search Controls"; font: Tokens.bodyFont; color: Tokens.labelTertiary }
        }
        MouseArea { anchors.fill: parent; onClicked: search.forceActiveFocus(); cursorShape: Qt.IBeamCursor }
    }
    Flickable {
        id: scrolled
        Scroller { of: scrolled }
        x: 0; y: Tokens.controlCenterGalleryRowTop
        width: Tokens.controlCenterGallerySidebarWidth; height: g.height - y
        contentHeight: cats.height + Tokens.controlCenterGalleryRowX
        clip: true
        boundsBehavior: Flickable.StopAtBounds
        Column {
            id: cats
            Repeater {
                model: g.categories
                Item {
                    id: catRow
                    required property var modelData
                    readonly property bool selected: g.category === modelData.name && !g.query
                    width: Tokens.controlCenterGallerySidebarWidth; height: Tokens.controlCenterGalleryRowPitch
                    Rectangle {
                        visible: catRow.selected
                        x: Tokens.controlCenterGalleryRowX; width: Tokens.controlCenterGalleryRowWidth; height: parent.height
                        radius: Tokens.controlCenterGalleryRowRadius
                        color: Tokens.ccGallerySelection
                    }
                    Rectangle {   // category icon: an app-style rounded square (All Controls: bare glyph)
                        x: Tokens.controlCenterGalleryIconX; anchors.verticalCenter: parent.verticalCenter
                        width: Tokens.controlCenterGalleryIconSize; height: width; radius: Tokens.controlCenterGalleryIconRadius
                        readonly property var preset: Tokens.accentPresets[catRow.modelData.color]
                        color: preset ? (Tokens.dark ? preset.dark : preset.light) : "transparent"
                        SFSymbol {
                            anchors.centerIn: parent
                            name: catRow.modelData.symbol
                            pointSize: Tokens.controlCenterGalleryIconGlyph
                            color: parent.preset ? "white" : Tokens.labelPrimary
                        }
                    }
                    Text {
                        x: Tokens.controlCenterGalleryTextX; anchors.verticalCenter: parent.verticalCenter
                        text: catRow.modelData.name; font: Tokens.bodyFont; color: Tokens.labelPrimary
                    }
                    MouseArea { anchors.fill: parent; onClicked: { search.text = ""; g.category = catRow.modelData.name } }
                }
            }
        }
    }

    // ---------------------------------------------------------------- content
    Flickable {
        id: content
        Scroller { of: content }
        x: Tokens.controlCenterGalleryContentX
        width: g.width - x - Tokens.controlCenterGalleryContentRight
        height: g.height - Tokens.controlCenterGalleryFooterHeight
        contentHeight: body.height + Tokens.controlCenterGalleryContentTop
        clip: true
        boundsBehavior: Flickable.StopAtBounds
        Column {
            id: body
            y: Tokens.controlCenterGalleryContentTop
            width: content.width
            Rectangle {   // What's New
                visible: g.category === "All Controls" && !g.query
                width: parent.width; height: Tokens.controlCenterGalleryCardHeight
                radius: Tokens.controlCenterGalleryCardRadius
                color: Tokens.ccGalleryCard
                Column {
                    x: 20; y: 28; width: art.visible ? Tokens.controlCenterGalleryCardImageX - 34 : parent.width - 40
                    spacing: 2
                    Text { text: "What\u2019s New"; font: Tokens.title3StyleEmphasizedFont; color: Tokens.labelPrimary }
                    Text {
                        width: parent.width; wrapMode: Text.Wrap; font: Tokens.calloutStyleFont; color: Tokens.labelPrimary
                        lineHeightMode: Text.FixedHeight; lineHeight: Tokens.controlCenterSubtitleLineHeight + 1.5
                        text: "Control Center is more flexible than ever \u2014 resize and rearrange items to customize and access what matters most to you. Your favorite controls can also be added to the menu bar."
                    }
                }
                Rectangle {   // stand-in artwork: a desktop with a Control Center column
                    id: art
                    visible: x + width <= parent.width
                    x: Tokens.controlCenterGalleryCardImageX; y: 20
                    width: Tokens.controlCenterGalleryCardImageWidth; height: Tokens.controlCenterGalleryCardImageHeight
                    radius: 4
                    clip: true
                    gradient: Gradient {
                        GradientStop { position: 0; color: Tokens.accentPresets.thisMac.light }
                        GradientStop { position: 1; color: Tokens.accentPresets.purple.light }
                    }
                    Grid {
                        x: parent.width - 52; y: 8; columns: 4; spacing: 3
                        Repeater {
                            model: 28
                            Rectangle { width: 9; height: 9; radius: 4.5; color: Qt.rgba(1, 1, 1, 0.55) }
                        }
                    }
                    Rectangle { x: 52; y: 12; width: 88; height: 92; radius: 4; color: Qt.rgba(1, 1, 1, 0.35) }
                }
            }
            Repeater {
                model: g.sections
                Column {
                    id: section
                    required property var modelData
                    required property int index
                    // fewer columns where the display has no room for the whole panel (ControlCenter.qml)
                    readonly property int columns: Math.max(4, Math.min(Tokens.controlCenterGalleryColumns, Math.floor((content.width - Tokens.controlCenterGalleryCellInset + Tokens.controlCenterGap) / g.step)))
                    readonly property var packed: CCLayout.pack(modelData.ids, columns)
                    readonly property int packedRows: packed.reduce((n, p) => Math.max(n, p.row + p.rows), 0)
                    width: body.width
                    Rectangle { visible: section.index > 0; width: parent.width; height: 1; color: Tokens.separator }
                    Item {
                        width: parent.width; height: 45
                        Text {
                            y: 16 - height / 2 + (section.index > 0 ? 4 : 0)
                            text: section.modelData.title
                            font: Tokens.bodyStyleEmphasizedFont
                            color: Tokens.labelSecondary
                        }
                    }
                    Item {
                        width: parent.width; height: section.packedRows * Tokens.controlCenterGalleryRowHeight
                        Repeater {
                            model: section.packed
                            Item {
                                id: entry
                                required property var modelData
                                readonly property real tileH: modelData.rows * g.step - Tokens.controlCenterGap
                                x: Tokens.controlCenterGalleryCellInset + modelData.col * g.step
                                y: modelData.row * Tokens.controlCenterGalleryRowHeight
                                width: modelData.cols * g.step - Tokens.controlCenterGap
                                height: tileH
                                Rectangle {
                                    id: thumb
                                    anchors.fill: parent
                                    radius: g.tileRadius(entry.modelData.cols, entry.modelData.rows, entry.tileH)
                                    color: Tokens.ccGalleryTile
                                    GlassRim {
                                        anchors.fill: parent; radius: thumb.radius
                                        lightX: 0; lightY: -1; rimWidth: Tokens.controlCenterRimWidth * 2; glowWidth: 1
                                        base: 0.0; strength: 1.0; glow: 0.0
                                        color: Tokens.ccRim
                                    }
                                    CCControl { controlId: entry.modelData.id; preview: true }
                                }
                                Text {
                                    anchors { top: parent.bottom; topMargin: Tokens.controlCenterGalleryCaptionGap; horizontalCenter: parent.horizontalCenter }
                                    width: parent.width + 10   // ref: "Quick Note" fits one line, "Voice Memo" wraps
                                    horizontalAlignment: Text.AlignHCenter
                                    text: CCLayout.info(entry.modelData.id).label
                                    font: Tokens.bodyFont; color: Tokens.labelPrimary
                                    wrapMode: Text.WordWrap; maximumLineCount: 2; elide: Text.ElideRight
                                }
                                MouseArea {
                                    anchors.fill: parent
                                    preventStealing: true
                                    property point start
                                    property bool moved: false
                                    onPressed: (e) => { start = Qt.point(e.x, e.y); moved = false }
                                    onPositionChanged: (e) => {
                                        const p = mapToItem(null, e.x, e.y)
                                        if (!moved) {
                                            if (Math.hypot(e.x - start.x, e.y - start.y) < 4) return
                                            moved = true
                                            g.dragStarted(entry.modelData.id, p.x, p.y, entry.width, entry.height)
                                        }
                                        g.dragMoved(p.x, p.y)
                                    }
                                    onReleased: if (moved) g.dragEnded()
                                    onCanceled: if (moved) g.dragEnded()
                                    onClicked: if (!moved) g.addRequested(entry.modelData.id)
                                }
                            }
                        }
                    }
                }
            }
        }
    }

    // ---------------------------------------------------------------- footer
    Rectangle {
        x: Tokens.controlCenterGalleryContentX; y: g.height - Tokens.controlCenterGalleryFooterHeight
        width: content.width; height: 1; color: Tokens.separator
    }
    Text {
        x: Tokens.controlCenterGalleryContentX + 2
        anchors { verticalCenter: done.verticalCenter }
        text: "Drag a control to place it in Control Center or Menu Bar\u2026"
        font: Tokens.bodyFont; color: Tokens.labelPrimary
        width: done.x - x - Tokens.controlCenterGap; elide: Text.ElideRight
    }
    Rectangle {
        id: done
        width: Tokens.controlCenterGalleryDoneWidth; height: Tokens.controlCenterGalleryDoneHeight; radius: height / 2
        x: g.width - Tokens.controlCenterGalleryDoneRight - width
        y: g.height - (Tokens.controlCenterGalleryFooterHeight + height) / 2
        color: Tokens.accent
        Text { anchors.centerIn: parent; text: "Done"; font: Tokens.bodyFont; color: "white" }
        MouseArea { anchors.fill: parent; onClicked: g.done() }
    }
}
