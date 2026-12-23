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
// Placed in the middle of the screen (owner preference over Golden Gate's 0.157 drop). Empty query: the scope rows
// (Applications ⌘1, Files ⌘2, Actions ⌘3, Clipboard ⌘4). Typed: scope chips, then 62pt two-line result rows.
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
    property string category: ""
    property int current: 0
    readonly property string query: pill.text
    readonly property bool typed: query.trim() !== ""
    // Ask mode (IDEA.md 5.4): the Ask row, Tab or the menu bar's Jarvis button hand off to the agent and the panel
    // becomes Jarvis's answer card; the pill then takes follow-ups.
    readonly property bool asking: Jarvis.cardOpen
    readonly property var calc: Calc.evaluate(query)
    readonly property var conversion: calc === null ? Conv.convert(query) : null
    onQueryChanged: FileSearch.search(off.includes("files") || asking ? "" : query)
    // Settings > Spotlight > Search results: kinds the user switched off (apps, calculator, jarvis)
    readonly property var off: ShellSettings.spotlightDisabled
    readonly property var results: {
        if (asking) return []
        if (category === "actions") return actionRows(query, 40)
        if (category === "clipboard") return clipboardRows(query, 40)
        if (!typed) return category ? [] : scopes
        const out = []
        if (category === "" && calc !== null && !off.includes("calculator")) out.push({ kind: "calc", name: Calc.format(calc), detail: "Calculator \u00b7 " + query.trim() + " =" })
        if (category === "" && conversion && !off.includes("calculator"))
            out.push({ kind: "calc", name: conversion.text, detail: conversion.detail })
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
                for (const s of Actions.settings(query, SettingsPanes, SettingsIndex.rows, 4))
                    out.push({ kind: "setting", name: s.name, id: s.id, icon: "system-settings", detail: ["System Settings", s.where].filter((w) => !!w).join(" \u00b7 ") })
        }
        // Baloo file hits answer an older query for a moment while typing: only show the ones for this text
        if ((category === "" || category === "files") && !off.includes("files") && FileSearch.query === query.trim())
            for (const f of FileSearch.results)
                out.push({ kind: "file", name: f.name, url: f.url, folder: f.folder, isImage: f.isImage, detail: f.detail })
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
    onResultsChanged: if (!asking) { shownResults = results; current = 0 }
    onShowChipsChanged: if (!asking) morphChips = showChips
    onTypedChanged: if (!asking) morphTyped = typed
    // what the results panel last showed: its rows fade out inside the answer card while that takes over
    property var shownResults: []
    property bool morphChips: false
    property bool morphTyped: false
    property real morphTop: Tokens.spotlightPanelPadding
    property real lastPanelHeight: 0
    MotionAnimation { id: rowsFade; target: rows; property: "opacity"; from: 1; to: 0; role: "dismiss"; curve: "easeOut" }
    MotionAnimation { id: cardFade; target: card; property: "contentOpacity"; from: 0; to: 1; role: "fade"; curve: "easeInOut" }
    HoverIntent { id: hoverIntent }

    // macOS 27: Spotlight zooms in from the pill with the spring while fading in, and fades out quickly; its glass
    // (drawn by shelf-glass) follows through PanelMotion. The surface stays mapped until the fade-out has finished.
    PanelMotion {
        id: motion
        window: sp
        target: stage
        open: ShellState.spotlightOpen
        origin: Qt.point(pill.x + pill.width / 2, pill.y + pill.height / 2)
    }
    Component.onCompleted: {
        LayerShell.configure(sp, "shelf-spotlight", ["top", "bottom", "left", "right"], -1, "overlay", "exclusive")
        visible = Qt.binding(() => motion.shown)
        if (!asking) shownResults = results
        if (ShellState.spotlightOpen) opened()
    }
    function opened() {
        hoverIntent.last = null
        pill.text = ShellState.spotlightQuery
        category = ""
        pill.field.forceActiveFocus()
    }
    onVisibleChanged: if (visible) syncBlur()   // Qt re-creates the layer surface on every show
    Connections {
        target: ShellState
        function onSpotlightQueryChanged() { pill.text = ShellState.spotlightQuery }
        function onSpotlightOpenChanged() {
            if (ShellState.spotlightOpen) sp.opened()
            else Jarvis.cardOpen = false   // the exchange is kept (a pending sheet stays pending); the next open decides
        }
    }
    function syncBlur() {
        const r = [Qt.rect(pill.x, pill.y, pill.width, pill.height)]
        if (panel.visible && panel.height > 0) r.push(Qt.rect(panel.x, panel.y, panel.width, panel.height))
        if (card.visible && card.height > 0) r.push(Qt.rect(card.x, card.y, card.width, card.height))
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
        if (r.kind === "app") AppsModel.launch(r.appId)
        else if (r.kind === "calc") { clip.text = r.name; clip.selectAll(); clip.copy() }
        else if (r.kind === "file") FileSearch.open(r.url)
        else if (r.kind === "web") Qt.openUrlExternally("https://www.google.com/search?q=" + encodeURIComponent(r.name))   // Safari's default engine
        else if (r.kind === "setting") AppsModel.launch("org.shelf.settings", ["--pane", r.id])
        else if (r.kind === "clip") ClipboardHistory.use(r.id)
        else if (r.kind === "menu") AppMenu.activate(r.id)
        else if (r.kind === "action") { ShellState.spotlightOpen = false; SystemActions.run(r.id); return }
        else if (r.kind === "ask") { askJarvis(r.name); return }
        ShellState.spotlightOpen = false
    }

    // Cmd+C with nothing selected in the pill: the selected result (macOS)
    function copyResult(r) {
        if (!r) return
        if (r.kind === "clip") { ClipboardHistory.use(r.id); return }
        const text = r.kind === "file" ? decodeURIComponent(r.url.replace(/^file:\/\//, "")) : r.kind === "category" ? "" : r.name
        if (text === "") return
        clip.text = text; clip.selectAll(); clip.copy()
    }
    function selectRow(i) { current = i; list.positionViewAtIndex(i, ListView.Contain) }

    property real cardHeight: 0
    MotionAnimation { id: cardGrow; target: sp; property: "cardHeight"; role: "panel" }
    function fitCard() {
        if (!asking || !motion.settled) { cardGrow.stop(); cardHeight = card.implicitHeight; return }
        if (cardGrow.running && cardGrow.to === card.implicitHeight) return
        cardGrow.to = card.implicitHeight
        cardGrow.restart()
    }
    onAskingChanged: {
        const morph = asking && motion.settled && lastPanelHeight > 0
        if (morph) { cardHeight = lastPanelHeight; rowsFade.restart(); cardFade.restart() }   // morph from the results
        else { rowsFade.stop(); cardFade.stop(); rows.opacity = asking ? 0 : 1; card.contentOpacity = 1; if (!asking) shownResults = results }
        fitCard()
        syncBlur()
    }
    function askJarvis(text) {
        if (!text.trim()) return
        Jarvis.ask(text)
        pill.text = ""
        pill.field.forceActiveFocus()
    }

    TextEdit { id: clip; visible: false }
    MouseArea { anchors.fill: parent; onPressed: ShellState.spotlightOpen = false }

    Item {   // everything that zooms/fades with the open (PanelMotion target)
    id: stage
    anchors.fill: parent

    SearchPill {
        id: pill
        x: Math.round((sp.width - width) / 2)
        // centred: pill top at topFraction of the screen height, the panel grows downward from it
        y: Math.round(sp.height * Tokens.spotlightTopFraction)
        token: { const m = { apps: "Applications", files: "Files", actions: "Actions", clipboard: "Clipboard" }; return m[sp.category] || "" }
        trailing: "mic"
        // the mic is a tap of Opt+Space: Jarvis listens in the voice pill, the answer comes back here (IDEA.md 7.2)
        onMicClicked: { ShellState.spotlightOpen = false; Jarvis.voicePress(); Jarvis.voiceRelease() }
        glyph: sp.asking ? "jarvis" : ""
        placeholder: !sp.asking ? qsTr("Search or Ask") : Jarvis.phase === "idle" ? qsTr("Ask Jarvis") : qsTr("Ask a follow-up")
        onKeyPressed: (e) => {
            // Cmd reaches the pill as Ctrl for the keys keyd's cmd layer rewrites (C, 1, 2, Return, arrows as Home/End)
            const cmd = e.modifiers & (Qt.MetaModifier | Qt.ControlModifier)
            if (sp.asking) {
                if (e.key === Qt.Key_Escape) {
                    if (pill.text) pill.text = ""
                    else if (Jarvis.request.requestId !== undefined) Jarvis.confirm(false)   // Esc = Don't Allow
                    else ShellState.spotlightOpen = false
                    e.accepted = true
                } else if (e.key === Qt.Key_Return || e.key === Qt.Key_Enter) {
                    sp.askJarvis(pill.text)   // never approves a pending sheet; a follow-up declines it
                    e.accepted = true
                } else if (e.key === Qt.Key_Period && (e.modifiers & Qt.MetaModifier)) {
                    Jarvis.cancel()            // Cmd+. stops the answer
                    e.accepted = true
                }
                return
            }
            if (e.key === Qt.Key_Tab && sp.typed) {   // Tab on a query hands it to Jarvis
                Jarvis.ask(pill.text)
                pill.text = ""
                e.accepted = true
            } else if (e.key === Qt.Key_Escape) {
                if (pill.text) pill.text = ""
                else if (sp.category) sp.category = ""
                else ShellState.spotlightOpen = false
                e.accepted = true
            } else if (cmd && (e.key === Qt.Key_Up || e.key === Qt.Key_Home)) {
                sp.selectRow(Actions.sectionStep(sp.results, sp.current, -1)); e.accepted = true
            } else if (cmd && (e.key === Qt.Key_Down || e.key === Qt.Key_End)) {
                sp.selectRow(Actions.sectionStep(sp.results, sp.current, 1)); e.accepted = true
            } else if (cmd && e.key === Qt.Key_C && pill.field.selectedText === "") {
                sp.copyResult(sp.results[sp.current]); e.accepted = true
            } else if (e.key === Qt.Key_Up) { sp.current = Math.max(0, sp.current - 1); e.accepted = true }
            else if (e.key === Qt.Key_Down) { sp.current = Math.min(sp.results.length - 1, sp.current + 1); e.accepted = true }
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

    AnswerCard {
        id: card
        objectName: "jarvisCard"
        x: pill.x
        y: pill.y + pill.height + Tokens.spotlightPanelGap
        width: Tokens.spotlightWidth
        visible: sp.asking
        // Tab to Ask: the card takes over from the results panel at the panel's height and springs to its own;
        // later growth (the answer streaming in) eases too. Its content is clipped while it grows.
        height: sp.cardHeight
        clip: true
        onImplicitHeightChanged: sp.fitCard()
        onHeightChanged: sp.syncBlurLater()
        onVisibleChanged: sp.syncBlur()
        onAllow: { Jarvis.confirm(true); pill.field.forceActiveFocus() }
        onDeny: { Jarvis.confirm(false); pill.field.forceActiveFocus() }
    }

    GlassPanel {
        id: panel
        x: pill.x
        y: pill.y + pill.height + Tokens.spotlightPanelGap
        width: Tokens.spotlightWidth
        // stays up while it collapses back into the pill when the results go away (not when Ask's card takes over)
        visible: sp.results.length > 0 || (height > 0.5 && !sp.asking)
        readonly property real rowsTop: sp.showChips ? Tokens.spotlightChipTop + Tokens.spotlightChipHeight + Tokens.spotlightChipRowGap
                                                     : Tokens.spotlightPanelPadding
        height: sp.results.length > 0 ? Math.min(Tokens.spotlightPanelMaxHeight, rowsTop + list.contentHeight + Tokens.spotlightPanelPadding) : 0
        // the results area grows/shrinks smoothly as results arrive and collapses when they go (not during the open
        // zoom: it opens at size; not when Ask's card replaces it)
        Behavior on height { enabled: motion.settled && !sp.asking; MotionAnimation { role: "panel" } }
        onHeightChanged: { if (!sp.asking) sp.lastPanelHeight = height; sp.syncBlurLater() }
        onRowsTopChanged: if (!sp.asking) sp.morphTop = rowsTop
        onVisibleChanged: sp.syncBlur()
        MouseArea { anchors.fill: parent }

        // Tab to Ask: the rows move into the answer card and fade out there while its own content fades in
        Item {
            id: rows
            parent: sp.asking ? card : panel
            width: panel.width; height: parent.height
            enabled: !sp.asking
            visible: opacity > 0
            Row {   // scope chips (typed state)
                id: chips
                visible: sp.asking ? sp.morphChips : sp.showChips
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
                anchors { left: parent.left; right: parent.right; top: parent.top; topMargin: sp.asking ? sp.morphTop : panel.rowsTop
                          bottom: parent.bottom; bottomMargin: Tokens.spotlightPanelPadding }
                interactive: contentHeight > height
                clip: true
                spacing: (sp.asking ? sp.morphTyped : sp.typed) ? Tokens.spotlightRowPitch - Tokens.spotlightRowHeight : 0
                model: sp.shownResults
                currentIndex: sp.current
                delegate: Item {
                    id: r
                    required property var modelData
                    required property int index
                    width: list.width
                    height: modelData.kind === "category" ? Tokens.spotlightScopeRowHeight : Tokens.spotlightRowHeight
                    readonly property bool hot: sp.current === index && modelData.kind !== "category"
                    readonly property bool twoLine: !!modelData.detail
                    Rectangle {
                        anchors { fill: parent; leftMargin: Tokens.spotlightPanelPadding; rightMargin: Tokens.spotlightPanelPadding }
                        radius: Tokens.spotlightHighlightRadius
                        color: r.hot ? Qt.rgba(1, 1, 1, Tokens.spotlightHighlightAlpha) : "transparent"
                    }
                    Item {   // 36pt icon-art slot, 26pt from the panel edge
                        id: lead
                        x: Tokens.spotlightRowIconX
                        anchors.verticalCenter: parent.verticalCenter
                        width: Tokens.spotlightRowIconArt; height: width
                        AppIcon {
                            anchors.centerIn: parent
                            visible: r.modelData.kind === "app" || r.modelData.kind === "setting"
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
                        x: Tokens.spotlightRowTitleX
                        y: Math.ceil(r.twoLine ? Tokens.spotlightTitleCapTop - (tfm.ascent - 0.705 * Tokens.title2StyleFont.pixelSize) : (r.height - height) / 2)
                        width: (key.visible ? key.x - Tokens.spotlightKeyGap : r.width - Tokens.spotlightRowIconX) - x
                        elide: Text.ElideRight
                        text: r.modelData.name
                        font: Tokens.title2StyleFont
                        color: "white"
                    }
                    FontMetrics { id: sfm; font: Tokens.title3StyleFont }
                    Text {   // subtitle: baseline 22pt below the title baseline
                        visible: r.twoLine
                        x: title.x
                        y: title.y + tfm.ascent + Tokens.spotlightSubtitleBaselineGap - sfm.ascent
                        width: title.width
                        elide: Text.ElideRight
                        text: r.modelData.detail || ""
                        font: Tokens.title3StyleFont
                        color: sp.ink2
                    }
                    Text {
                        id: key
                        visible: !!r.modelData.key
                        anchors { right: parent.right; rightMargin: Tokens.spotlightRowIconX; verticalCenter: parent.verticalCenter }
                        text: r.modelData.key || ""
                        font: Tokens.title3StyleFont; color: sp.ink2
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
