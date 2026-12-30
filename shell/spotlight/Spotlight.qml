import QtQuick
import QtQuick.Window
import ShelfKit
import ShelfShell
import "Calculator.js" as Calc
import "Conversions.js" as Conv
import "Actions.js" as Actions
import "SettingsPanes.js" as SettingsPanes
import "SettingsIndex.js" as SettingsIndex

// Spotlight, "Search or Ask" (IDEA.md 5.4), Golden Gate layout (SPEC-spotlight-apps.md 1): a near-black search
// pill and, 11pt below it, a separate medium-tint results panel (r36) that is only there when it has content.
// Placed in the middle of the screen (Shelf's own choice; Golden Gate drops it to 0.157). It opens as the pill alone;
// moving the pointer (or an arrow key) brings the scope rows (Applications ⌘1, Files ⌘2, Actions ⌘3, Clipboard ⌘4), as
// in macOS 27. Typed: scope chips, then 62pt two-line result rows. The panel grows out of the pill (GrowPanel.qml).
Window {
    id: sp
    width: screen ? screen.width : 1440
    height: screen ? screen.height : 900
    color: "transparent"
    title: "shelf-spotlight"
    visible: false

    readonly property color ink2: Qt.rgba(1, 1, 1, Tokens.spotlightSubtitleAlpha)
    readonly property var scopes: [
        { kind: "category", name: "Applications", symbol: "app.store", key: "⌘1", cat: "apps" },
        { kind: "category", name: "Files", symbol: "folder", key: "⌘2", cat: "files" },
        { kind: "category", name: "Actions", symbol: "square.stack.3d.up", key: "⌘3", cat: "actions" },
        { kind: "category", name: "Clipboard", symbol: "doc.on.clipboard", key: "⌘4", cat: "clipboard" }]
    property var dock: null   // the Dock of the same display
    // The lowest line the panels may reach: this surface lies over the Dock's layer, so what the Dock takes has to be left out.
    readonly property real floor: height - (dock && dock.edge === "bottom" ? dock.zone : 0) - Tokens.spotlightPreviewScreenMargin
    property string category: ""
    property int current: 0
    // The selected file's preview, beside the results. Space opens it once the arrow keys have chosen a row (before that a
    // space belongs to the query), Cmd+Y at any time; typing on closes it.
    property bool walked: false
    property bool previewOpen: false
    readonly property var currentFile: { const r = results[current]; return r && r.kind === "file" ? r : null }
    readonly property string query: pill.text
    readonly property bool typed: query.trim() !== ""
    // Ask mode (IDEA.md 5.4): the Ask row, Tab or the menu bar's Jarvis button hand off to the agent and the panel
    // becomes Jarvis's answer card; the pill then takes follow-ups.
    readonly property bool asking: Jarvis.cardOpen || leavingAsk
    property bool leavingAsk: false       // the card stays what it is while the surface blurs away
    // what the pill has turned into: "" search, "prompt" the pill waiting for a question, "capsule" thinking, "card" the
    // answer. Once there is a card, follow-ups stay in it.
    property string askMode: ""
    readonly property string askState: asking ? Jarvis.phase : ""
    onAskStateChanged: setAskMode()
    function setAskMode() {
        const mode = askState === "" ? "" : askState === "idle" ? "prompt"
                   : askMode === "card" || askState !== "thinking" ? "card" : "capsule"
        if (mode === askMode) return
        askMode = mode
        if (mode === "card" || mode === "capsule") card.field.forceActiveFocus()
        else pill.field.forceActiveFocus()
        syncBlur()
    }
    property bool scopesShown: false
    property var pointerFrom: null
    readonly property var calc: Calc.evaluate(query)
    readonly property var conversion: calc === null ? Conv.convert(query) : null
    // read straight from a mapped file: quick enough to be there with the letter that completes the word
    readonly property var definition: typed && !asking && category === "" && calc === null && !off.includes("definition")
                                      ? Actions.definition(Dictionary.search(query)) : null
    onQueryChanged: { previewOpen = false; walked = false; FileSearch.search(off.includes("files") || asking ? "" : query) }
    // Settings > Spotlight > Search results: kinds the user switched off (apps, calculator, jarvis)
    readonly property var off: ShellSettings.spotlightDisabled
    readonly property var results: {
        if (asking) return []
        if (category === "actions") return actionRows(query, 40)
        if (category === "clipboard") return clipboardRows(query, 40)
        if (!typed) return category || !scopesShown ? [] : scopes
        const out = []
        if (category === "" && calc !== null && !off.includes("calculator")) out.push({ kind: "calc", name: Calc.format(calc), detail: "Calculator \u00b7 " + query.trim() + " =" })
        if (category === "" && conversion && !off.includes("calculator"))
            out.push({ kind: "calc", name: conversion.text, detail: conversion.detail })
        if (definition && definition.full) out.push(definition)
        // apps and actions by how well they match, then the front app's menu commands, then System Settings
        const apps = (category === "" || category === "apps") && !off.includes("apps")
            ? AppsModel.search(query, category === "apps" ? 12 : 6, RecentItems.applications(Tokens.spotlightUsageDepth)).map((a) => (
                { kind: "app", name: a.name, icon: a.icon, appId: a.appId, score: a.score,
                  detail: ["Application", a.category, a.comment].filter((s) => !!s).join(" \u00b7 ") })) : []
        const actions = category === "" && query.trim().length > 1 ? actionRows(query, 3) : []
        for (const r of Actions.rank(apps, actions.filter((a) => a.kind === "action"))) out.push(r)
        if (category === "") {
            for (const m of actions) if (m.kind === "menu") out.push(m)
            if (!off.includes("settings"))
                for (const s of Actions.settings(query, SettingsPanes, SettingsIndex.rows, 4, SystemStatus.hasBattery, SystemStatus.hasTouchpad,
                                                 ShellSettings.onlyPresent ? SystemStatus.absent : []))
                    out.push({ kind: "setting", name: s.name, id: s.id, icon: "system-settings", detail: ["System Settings", s.where].filter((w) => !!w).join(" \u00b7 ") })
        }
        // Baloo file hits answer an older query for a moment while typing: only show the ones for this text
        const files = (category === "" || category === "files") && !off.includes("files") && FileSearch.query === query.trim() ? FileSearch.results : []
        const place = definition && !definition.full ? Actions.definitionPlace(query, files.map((f) => f.name)) : -1
        if (place === 0) out.push(definition)
        for (const [i, f] of files.entries()) {
            out.push({ kind: "file", name: f.name, url: f.url, folder: f.folder, isImage: f.isImage, detail: f.detail, where: f.where })
            if (i + 1 === place) out.push(definition)
        }
        if (category === "" && !off.includes("web"))
            out.push({ kind: "web", name: query.trim(), detail: qsTr("Search the Web") })
        if (category === "" && !off.includes("jarvis"))
            out.push({ kind: "ask", name: query.trim(), detail: "Ask Jarvis" })
        return out
    }
    function actionRows(q, limit) {
        const out = []
        if (off.includes("actions")) return out
        for (const a of SystemActions.search(q)) out.push({ kind: "action", name: a.name, id: a.id, symbol: a.symbol, detail: a.detail, score: a.score })
        // the front app's own menu commands (macOS 26), below the system's
        if (q.trim().length > 1)
            for (const m of AppMenu.searchAll(q)) out.push({ kind: "menu", name: m.text, id: m.id, symbol: "app.connected",
                                                             detail: ShellState.activeApp + " \u00b7 " + m.path })
        return out.slice(0, limit)
    }
    function clipboardRows(q, limit) {
        if (ClipboardHistory.revision < 0 || off.includes("clipboard")) return []   // (reads revision: re-run on new copies)
        if (q.trim() === "" && ClipboardHistory.search("", 1).length === 0)
            return [{ kind: "note", name: qsTr("Nothing copied yet"), symbol: "doc.on.clipboard", detail: qsTr("Text, links, files and images you copy appear here for 8 hours") }]
        return ClipboardHistory.search(q, limit).map((c) => ({ kind: "clip", name: c.name, id: c.id, symbol: c.symbol, detail: c.detail }))
    }
    // typed state: per-scope chips at the top of the panel (no chips once a scope is chosen: it's the pill token)
    readonly property bool showChips: typed && category === ""
    // what the panel shows: it keeps its rows while it blurs away
    property var shownResults: []
    property bool shownChips: false
    property bool shownTyped: false
    onResultsChanged: takeResults()
    property string takenFor: ""
    function takeResults() {
        // file results come a moment after the others: a row chosen meanwhile stays chosen
        const key = category + "\n" + query, was = walked && key === takenFor ? shownResults[current] : null
        const at = was ? results.findIndex((r) => r.kind === was.kind && r.name === was.name && r.url === was.url && r.id === was.id && r.appId === was.appId) : -1
        takenFor = key
        current = Math.max(0, at)
        if (results.length === 0) return
        shownChips = showChips
        shownTyped = typed
        shownResults = results
    }
    HoverIntent { id: hoverIntent }

    // macOS 27: it appears a little too large and settles down to size, and blurs away in place (motion.$center); its
    // glass (drawn by shelf-glass) follows through PanelMotion. The surface stays mapped until the close has finished.
    PanelMotion {
        id: motion
        center: true
        window: sp
        target: stage
        open: ShellState.spotlightOpen
        origin: Qt.point(pill.x + pill.width / 2, pill.y + pill.height / 2)
        onShownChanged: if (!shown) sp.leavingAsk = false
    }
    Component.onCompleted: {
        LayerShell.configure(sp, "shelf-spotlight", ["top", "bottom", "left", "right"], -1, "overlay", "exclusive")
        visible = Qt.binding(() => motion.shown)
        takeResults()
        if (ShellState.spotlightOpen) opened()
    }
    function opened() {
        UserSwitch.refresh()
        hoverIntent.last = null
        leavingAsk = false
        pointerFrom = null
        scopesShown = false
        pill.text = ShellState.spotlightQuery
        category = ""
        previewOpen = false
        walked = false
        card.field.text = ""
        if (askMode === "card" || askMode === "capsule") card.field.forceActiveFocus()
        else pill.field.forceActiveFocus()
    }
    onVisibleChanged: if (visible) syncBlur()   // Qt re-creates the layer surface on every show
    Connections {
        target: ShellState
        function onSpotlightQueryChanged() { pill.text = ShellState.spotlightQuery }
        function onSpotlightOpenChanged() {
            if (ShellState.spotlightOpen) sp.opened()
            else {   // the exchange is kept (a pending sheet stays pending); the next open decides
                sp.leavingAsk = Jarvis.cardOpen && motion.shown
                Jarvis.cardOpen = false
            }
        }
    }
    // The glass: the pill (or what it turned into) first, then the panel below it. The panel's own fade goes to
    // shelf-glass before its rect does, so its first frame is never full-strength blur.
    readonly property var below: hint.present ? hint : panel
    function syncBlur() {
        const top = card.visible ? card : pill
        const r = [Qt.rect(top.x, top.y, top.width, top.height)]
        const p = below, box = p.rect
        LayerShell.setGlassTileOpacity(sp, 1, p.strength)
        // (a card growing over a panel that is still fading would make one tile of the two)
        if (p.strength > 0 && box.height > 0 && top.y + top.height < p.y) r.push(Qt.rect(p.x + box.x, p.y + box.y, box.width, box.height))
        LayerShell.setGlassTileOpacity(sp, 2, preview.strength)
        const pv = preview.rect
        if (r.length === 2 && preview.strength > 0 && pv.height > 0) r.push(Qt.rect(preview.x + pv.x, preview.y + pv.y, pv.width, pv.height))
        LayerShell.setBlurRects(sp, r)
    }
    onWidthChanged: syncBlur()
    onHeightChanged: syncBlur()
    // per-frame changes (the results panel growing) land once per frame
    function syncBlurLater() { Qt.callLater(syncBlur) }

    function activate(i) {
        const r = results[i]
        if (!r || r.kind === "note") return
        if (r.kind === "category") { category = r.cat; return }
        if (r.kind === "definition" && !r.full) { pill.text = "define " + r.name; return }   // the whole entry
        if (r.kind === "app") AppsModel.launch(r.appId)
        else if (r.kind === "definition") copyResult(r)
        else if (r.kind === "calc") { clip.text = r.name; clip.selectAll(); clip.copy() }
        else if (r.kind === "file") FileSearch.open(r.url)
        else if (r.kind === "web") Qt.openUrlExternally("https://www.google.com/search?q=" + encodeURIComponent(r.name))   // Safari's default engine
        else if (r.kind === "setting") AppsModel.launch("org.shelf.settings", ["--pane", r.id])
        else if (r.kind === "clip") ClipboardHistory.use(r.id)
        else if (r.kind === "menu") AppMenu.activate(r.id)
        else if (r.kind === "action") { ShellState.spotlightOpen = false; SystemActions.run(r.id); return }
        else if (r.kind === "ask") { askJarvis(pill.field); return }
        ShellState.spotlightOpen = false
    }

    // keys while Jarvis has the pill or the card
    function askKey(e, field) {
        if (e.key === Qt.Key_Escape) {
            if (field.text) field.text = ""
            else if (Jarvis.request.requestId !== undefined) Jarvis.confirm(false)   // Esc = Don't Allow
            else ShellState.spotlightOpen = false
            e.accepted = true
        } else if (e.key === Qt.Key_Return || e.key === Qt.Key_Enter) {
            askJarvis(field)   // never approves a pending sheet; a follow-up declines it
            e.accepted = true
        } else if (e.key === Qt.Key_Period && (e.modifiers & Qt.MetaModifier)) {
            Jarvis.cancel()            // Cmd+. stops the answer
            e.accepted = true
        }
    }

    // Cmd+C with nothing selected in the pill: the selected result (macOS)
    function copyResult(r) {
        if (!r) return
        if (r.kind === "clip") { ClipboardHistory.use(r.id); return }
        const text = r.kind === "file" ? decodeURIComponent(r.url.replace(/^file:\/\//, "")) : r.kind === "category" ? ""
                   : r.kind === "definition" ? r.name + ": " + r.entries[0].parts[0].senses[0].definition : r.name
        if (text === "") return
        clip.text = text; clip.selectAll(); clip.copy()
    }
    function selectRow(i) { current = i; walked = true; list.positionViewAtIndex(i, ListView.Contain) }

    function askJarvis(field) {
        if (!field.text.trim() || (Jarvis.busy && !card.hasSheet)) return   // (typed ahead: kept for when the answer is in)
        card.ghost = field === pill.field && motion.settled ? field.text : ""
        card.ghostX = pill.textX
        Jarvis.ask(field.text)
        field.text = ""
    }

    TextEdit { id: clip; visible: false }
    MouseArea { anchors.fill: parent; onPressed: ShellState.spotlightOpen = false }
    Item {   // everything that zooms/fades with the open (PanelMotion target)
    id: stage
    anchors.fill: parent

    // the pointer has to move on purpose: the surface appearing under a resting one reports a position too
    HoverHandler {
        onPointChanged: {
            const p = point.position
            if (!sp.pointerFrom) { sp.pointerFrom = Qt.point(p.x, p.y); return }
            if (Math.hypot(p.x - sp.pointerFrom.x, p.y - sp.pointerFrom.y) > Tokens.spotlightPointerSlack) sp.scopesShown = true
        }
    }

    SearchPill {
        id: pill
        x: Math.round((sp.width - width) / 2)
        // centred: pill top at topFraction of the screen height, the panel grows downward from it. On a very low screen
        // higher up, so that a few rows have room above the Dock.
        y: Math.round(Math.max(Tokens.menuBarHeight + Tokens.spotlightPanelGap,
                               Math.min(sp.height * Tokens.spotlightTopFraction, sp.floor - Tokens.spotlightPanelMinRoom - Tokens.spotlightPanelGap - height)))
        token: { const m = { apps: "Applications", files: "Files", actions: "Actions", clipboard: "Clipboard" }; return m[sp.category] || "" }
        trailing: "mic"
        visible: !card.visible
        soft: motion.soft
        // the mic is a tap of Opt+Space: Jarvis listens in the voice pill, the answer comes back here (IDEA.md 7.2)
        onMicClicked: { ShellState.spotlightOpen = false; Jarvis.voicePress(); Jarvis.voiceRelease() }
        glyph: sp.asking ? "jarvis" : ""
        placeholder: sp.asking ? qsTr("Ask Jarvis") : qsTr("Search or Ask")
        onKeyPressed: (e) => {
            // Cmd reaches the pill as Ctrl for the keys keyd's cmd layer rewrites (C, 1, 2, Return, arrows as Home/End)
            const cmd = e.modifiers & (Qt.MetaModifier | Qt.ControlModifier)
            if (sp.asking) { sp.askKey(e, pill.field); return }
            if (e.key === Qt.Key_Tab && sp.typed) {   // Tab on a query hands it to Jarvis
                sp.askJarvis(pill.field)
                e.accepted = true
            } else if (sp.currentFile && ((cmd && e.key === Qt.Key_Y) || (e.key === Qt.Key_Space && !cmd && (sp.walked || sp.previewOpen)))) {
                sp.previewOpen = !sp.previewOpen
                e.accepted = true
            } else if (e.key === Qt.Key_Escape) {
                if (sp.previewOpen) sp.previewOpen = false
                else if (pill.text) pill.text = ""
                else if (sp.category) sp.category = ""
                else ShellState.spotlightOpen = false
                e.accepted = true
            } else if ((e.key === Qt.Key_Up || e.key === Qt.Key_Down) && !sp.typed && !sp.category && !sp.scopesShown) {
                sp.scopesShown = true
                e.accepted = true
            } else if (cmd && (e.key === Qt.Key_Up || e.key === Qt.Key_Home)) {
                sp.selectRow(Actions.sectionStep(sp.results, sp.current, -1)); e.accepted = true
            } else if (cmd && (e.key === Qt.Key_Down || e.key === Qt.Key_End)) {
                sp.selectRow(Actions.sectionStep(sp.results, sp.current, 1)); e.accepted = true
            } else if (cmd && e.key === Qt.Key_C && pill.field.selectedText === "") {
                sp.copyResult(sp.results[sp.current]); e.accepted = true
            } else if (e.key === Qt.Key_Up) { sp.selectRow(Math.max(0, sp.current - 1)); e.accepted = true }
            else if (e.key === Qt.Key_Down) { if (sp.results.length > 0) sp.selectRow(Math.min(sp.results.length - 1, sp.current + 1)); e.accepted = true }
            else if ((e.key === Qt.Key_Return || e.key === Qt.Key_Enter) && cmd
                     && sp.results[sp.current] && sp.results[sp.current].kind === "file") {   // Cmd+Return: Show in Finder
                FileSearch.reveal(sp.results[sp.current].url)
                ShellState.spotlightOpen = false
                e.accepted = true
            }
            else if (e.key === Qt.Key_Return || e.key === Qt.Key_Enter) { sp.activate(sp.current); e.accepted = true }
            else if (e.key === Qt.Key_Backspace && !pill.text && sp.category) { sp.category = ""; e.accepted = true }
            else if (cmd && e.key >= Qt.Key_1 && e.key <= Qt.Key_4) {
                sp.category = ["apps", "files", "actions", "clipboard"][e.key - Qt.Key_1]
                e.accepted = true
            }
        }
    }

    // Under the pill, drawn first: the pill's shadow falls on them.
    GrowPanel {   // before the first question: what to try, and whether a window goes along
        id: hint
        z: -1
        x: pill.x
        y: pill.y + pill.height + Tokens.spotlightPanelGap
        width: Tokens.spotlightWidth
        wanted: sp.askMode === "prompt"
        mapped: motion.shown
        extraSoft: motion.soft
        fullHeight: hintText.implicitHeight + 2 * Tokens.jarvisCardPadding
        onRectChanged: sp.syncBlurLater()
        onStrengthChanged: sp.syncBlurLater()
        MouseArea { anchors.fill: parent }
        Column {
            id: hintText
            x: Tokens.jarvisCardPadding; y: Tokens.jarvisCardPadding
            width: parent.width - 2 * x
            spacing: Tokens.jarvisSectionGap
            Text {
                width: parent.width
                text: qsTr("Ask anything. Quick ones run right here: “set a timer for 10 minutes”, “turn on dark mode”, “open Finder”.")
                wrapMode: Text.WordWrap
                font: Tokens.bodyStyleFont
                color: sp.ink2
            }
            Text {
                objectName: "jarvisSharing"
                width: parent.width
                visible: Jarvis.sharingApp !== ""
                text: qsTr("Your question will include the %1 window.").arg(Jarvis.sharingApp)
                wrapMode: Text.WordWrap
                font: Tokens.subheadlineStyleEmphasizedFont
                color: "white"   // full ink: this line has to be readable over any window
            }
        }
    }

    AnswerCard {
        id: card
        objectName: "jarvisCard"
        x: Math.round((sp.width - width) / 2)
        y: pill.y
        mode: sp.askMode
        animated: motion.settled
        extraSoft: motion.soft
        maxCardHeight: Math.min(sp.height - Tokens.jarvisCardBottomGap, sp.floor) - y
        onKeyPressed: (e) => sp.askKey(e, field)
        onWidthChanged: sp.syncBlurLater()
        onHeightChanged: sp.syncBlurLater()
        onVisibleChanged: sp.syncBlur()
        onAllow: { Jarvis.confirm(true); field.forceActiveFocus() }
        onDeny: { Jarvis.confirm(false); field.forceActiveFocus() }
        onCloseRequested: ShellState.spotlightOpen = false
        onAppRequested: { Jarvis.openInApp(); ShellState.spotlightOpen = false }
        onMicClicked: { ShellState.spotlightOpen = false; Jarvis.voicePress(); Jarvis.voiceRelease() }
    }

    FilePreviewPane {
        id: preview
        objectName: "filePreview"
        z: -1
        // inside what the Dock leaves free (it lies over the Dock's layer); on a very low screen it begins higher up
        readonly property real roomX: sp.width - x - (sp.dock && sp.dock.edge === "right" ? sp.dock.zone : 0) - Tokens.spotlightPreviewScreenMargin
        room: Math.max(Tokens.spotlightPreviewMinHeight, sp.floor - panel.y)
        x: panel.x + panel.width + Tokens.spotlightPanelGap
        y: Math.round(Math.min(panel.y, sp.floor - room))
        width: Math.round(Math.max(Tokens.spotlightPreviewMinWidth, Math.min(Tokens.spotlightPreviewWidth, roomX)))
        row: sp.previewOpen && panel.wanted ? sp.currentFile : null
        mapped: motion.shown
        extraSoft: motion.soft
        onRectChanged: sp.syncBlurLater()
        onStrengthChanged: sp.syncBlurLater()
        onOpenRequested: sp.activate(sp.current)
    }

    GrowPanel {
        id: panel
        z: -1
        x: pill.x
        y: pill.y + pill.height + Tokens.spotlightPanelGap
        width: Tokens.spotlightWidth
        wanted: sp.results.length > 0
        mapped: motion.shown
        extraSoft: motion.soft
        onRectChanged: sp.syncBlurLater()
        onStrengthChanged: sp.syncBlurLater()
        readonly property real rowsTop: sp.shownChips ? Tokens.spotlightChipTop + Tokens.spotlightChipHeight + Tokens.spotlightChipRowGap
                                                      : Tokens.spotlightPanelPadding
        readonly property real rowGap: sp.shownTyped ? Tokens.spotlightRowPitch - Tokens.spotlightRowHeight : 0
        // worked out from the rows, not from the list view, which only knows its content after it has been laid out
        fullHeight: {
            const room = sp.floor - panel.y
            let h = rowsTop + Tokens.spotlightPanelPadding, whole = 0
            for (const r of sp.shownResults) {
                h += (whole ? rowGap : 0) + rowHeight(r)
                if (h <= room) whole = h
            }
            // Where the Dock leaves less room than macOS' own height, it ends on a whole row
            return Math.min(Tokens.spotlightPanelMaxHeight, room >= Tokens.spotlightPanelMaxHeight ? h : whole || room)
        }
        function rowHeight(r) {
            return r.kind === "category" ? Tokens.spotlightScopeRowHeight : r.kind === "definition" && r.full ? Math.ceil(measure.implicitHeight) : Tokens.spotlightRowHeight
        }
        DefinitionCard {   // only its height: the panel has to know it before the list has made its rows
            id: measure
            width: panel.width; opacity: 0; enabled: false
            Accessible.ignored: true
            entries: { const r = sp.shownResults.find((r) => r.kind === "definition" && r.full); return r ? r.entries : [] }
            // fewer meanings where the Dock leaves less room: a card cut off in the middle of a line looks broken
            readonly property real room: Math.min(Tokens.spotlightPanelMaxHeight, sp.floor - panel.y) - panel.rowsTop - Tokens.spotlightPanelPadding
            onEntriesChanged: senses = Tokens.spotlightDefinitionMaxSenses
            onRoomChanged: senses = Tokens.spotlightDefinitionMaxSenses
            onImplicitHeightChanged: if (implicitHeight > room && senses > 1) --senses
        }
        MouseArea { anchors.fill: parent }

        Item {
            id: rows
            anchors.fill: parent
            enabled: panel.wanted
            Row {   // scope chips (typed state)
                id: chips
                visible: sp.shownChips
                x: Tokens.spotlightChipInset; y: Tokens.spotlightChipTop
                spacing: Tokens.spotlightChipGap
                Repeater {
                    model: sp.scopes
                    Rectangle {
                        required property var modelData
                        width: chipText.implicitWidth + 2 * Tokens.spotlightChipPadding
                        height: Tokens.spotlightChipHeight
                        radius: height / 2
                        color: Qt.rgba(1, 1, 1, chipMa.pressed ? Tokens.spotlightChipFillAlpha + Tokens.spotlightChipPressedExtraAlpha : Tokens.spotlightChipFillAlpha)
                        Text {
                            id: chipText
                            anchors.centerIn: parent
                            text: parent.modelData.name
                            font: Tokens.title3StyleFont
                            color: Qt.rgba(1, 1, 1, Tokens.spotlightChipTextAlpha)
                        }
                        MouseArea { id: chipMa; anchors.fill: parent; onClicked: { sp.category = parent.modelData.cat; pill.field.forceActiveFocus() } }
                    }
                }
            }

            ListView {
                id: list
                Scroller { of: list }
                anchors { left: parent.left; right: parent.right; top: parent.top; topMargin: panel.rowsTop
                          bottom: parent.bottom; bottomMargin: Tokens.spotlightPanelPadding }
                interactive: contentHeight > height
                clip: true
                spacing: panel.rowGap
                model: sp.shownResults
                currentIndex: sp.current
                delegate: Item {
                    id: r
                    required property var modelData
                    required property int index
                    width: list.width
                    height: panel.rowHeight(modelData)
                    readonly property bool wholeCard: modelData.kind === "definition" && !!modelData.full
                    readonly property bool hot: sp.current === index && modelData.kind !== "category"
                    readonly property bool twoLine: !!modelData.detail
                    Rectangle {
                        anchors { fill: parent; leftMargin: Tokens.spotlightPanelPadding; rightMargin: Tokens.spotlightPanelPadding }
                        radius: Tokens.spotlightHighlightRadius
                        color: r.hot ? Qt.rgba(1, 1, 1, Tokens.spotlightHighlightAlpha) : "transparent"
                    }
                    Loader {
                        anchors.fill: parent
                        active: r.wholeCard
                        sourceComponent: DefinitionCard { objectName: "definitionCard"; entries: r.modelData.entries; senses: measure.senses }
                    }
                    Item {   // 36pt icon-art slot, 26pt from the panel edge
                        id: lead
                        visible: !r.wholeCard
                        x: Tokens.spotlightRowIconX
                        anchors.verticalCenter: parent.verticalCenter
                        width: Tokens.spotlightRowIconArt; height: width
                        AppIcon {
                            anchors.centerIn: parent
                            visible: r.modelData.kind === "app" || r.modelData.kind === "setting" || r.modelData.kind === "definition"
                            name: visible ? r.modelData.icon : ""
                            size: Tokens.spotlightRowIcon
                        }
                        Loader {   // files: folder icon, image thumbnail or document sheet, as Finder draws them
                            anchors.centerIn: parent
                            active: r.modelData.kind === "file"
                            sourceComponent: FileIcon {
                                url: r.modelData.url
                                iconName: r.modelData.folder ? "folder" : ""
                                isImage: !!r.modelData.isImage
                                fileName: r.modelData.name
                                size: Tokens.spotlightRowIcon
                            }
                        }
                        SFSymbol {
                            anchors.centerIn: parent
                            visible: r.modelData.kind === "ask" || r.modelData.kind === "web" || !!r.modelData.symbol
                            name: r.modelData.kind === "ask" ? "jarvis" : r.modelData.kind === "web" ? "globe" : (r.modelData.symbol || "")
                            color: r.modelData.kind === "ask" ? "white" : sp.ink2
                            pointSize: r.modelData.kind === "ask" ? Tokens.spotlightAskGlyphSize : Tokens.spotlightRowGlyphSize
                        }
                        Text {
                            anchors.centerIn: parent
                            visible: r.modelData.kind === "calc"
                            text: "="; font: Tokens.title1StyleFont; color: sp.ink2
                        }
                    }
                    FontMetrics { id: tfm; font: Tokens.title2StyleFont }
                    Text {   // title: cap top 14pt below the row top (two-line), centred otherwise
                        id: title
                        visible: !r.wholeCard
                        x: Tokens.spotlightRowTitleX
                        y: Math.ceil(r.twoLine ? Tokens.spotlightTitleCapTop - (tfm.ascent - 0.705 * Tokens.title2StyleFont.pixelSize) : (r.height - height) / 2)
                        readonly property real room: (key.visible ? key.x - Tokens.spotlightKeyGap : r.width - Tokens.spotlightRowIconX) - x
                        width: said.visible ? Math.min(implicitWidth, room) : room
                        elide: Text.ElideRight
                        text: r.modelData.name
                        font: Tokens.title2StyleFont
                        color: "white"
                    }
                    Text {   // how the word is said
                        id: said
                        visible: !!r.modelData.said && !r.wholeCard
                        x: title.x + title.width + Tokens.spotlightKeyGap
                        anchors.baseline: title.baseline
                        width: Math.max(0, title.x + title.room - x)
                        elide: Text.ElideRight
                        text: "| " + (r.modelData.said || "") + " |"
                        textFormat: Text.PlainText
                        font: Tokens.title3StyleFont
                        color: sp.ink2
                    }
                    FontMetrics { id: sfm; font: Tokens.title3StyleFont }
                    Text {   // subtitle: baseline 22pt below the title baseline
                        visible: r.twoLine && !r.wholeCard
                        x: title.x
                        y: title.y + tfm.ascent + Tokens.spotlightSubtitleBaselineGap - sfm.ascent
                        id: subtitle
                        width: r.modelData.where ? Math.min(implicitWidth, title.room) : title.room
                        elide: Text.ElideRight
                        text: (r.modelData.detail || "") + (r.modelData.where ? " \u00b7" : "")
                        font: Tokens.title3StyleFont
                        color: sp.ink2
                    }
                    SFSymbol {
                        id: whereGlyph
                        visible: where.visible
                        x: subtitle.x + subtitle.width + Tokens.spotlightWhereGap
                        anchors.verticalCenter: subtitle.verticalCenter
                        name: "folder"; pointSize: Tokens.spotlightWhereGlyphSize
                        color: sp.ink2
                    }
                    Text {   // the folder a file is in
                        id: where
                        visible: !!r.modelData.where
                        x: whereGlyph.x + whereGlyph.width + Tokens.spotlightWhereGap
                        y: subtitle.y
                        width: Math.max(0, title.x + title.room - x)
                        elide: Text.ElideMiddle
                        text: r.modelData.where || ""
                        font: Tokens.title3StyleFont
                        color: sp.ink2
                    }
                    Text {
                        id: key
                        visible: !!r.modelData.key
                        anchors { right: parent.right; rightMargin: Tokens.spotlightRowIconX; verticalCenter: parent.verticalCenter }
                        text: r.modelData.key || ""
                        font { family: Tokens.fontFamilySymbols; pixelSize: Tokens.title3StyleFont.pixelSize }
                        color: sp.ink2
                    }
                    MouseArea {
                        anchors.fill: parent
                        id: rowMouse
                        hoverEnabled: true
                        onEntered: if (hoverIntent.moved(rowMouse)) sp.current = r.index
                        onPositionChanged: if (hoverIntent.moved(rowMouse)) sp.current = r.index
                        onClicked: sp.activate(r.index)
                    }
                }
            }
        }
    }
    }
}
