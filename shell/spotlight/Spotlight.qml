import QtQuick
import QtQuick.Window
import ShelfKit
import ShelfShell
import "Calculator.js" as Calc

// Spotlight, "Search or Ask" (IDEA.md 5.4). Golden Gate with the assistant enabled: a near-black glass pill that
// drops from the top centre over the menu bar (ref 06, 07), same in Light and Dark. Empty query shows the
// category rows (Applications ⌘1, Files ⌘2, Actions ⌘3, Clipboard ⌘4).
Window {
    id: sp
    width: screen ? screen.width : 1440
    height: screen ? screen.height : 900
    color: "transparent"
    title: "shelf-spotlight"
    visible: false

    readonly property color ink: Qt.rgba(1, 1, 1, 0.92)
    readonly property color ink2: Qt.rgba(1, 1, 1, 0.55)
    property string category: ""
    property int current: 0
    readonly property string query: field.text
    readonly property var calc: Calc.evaluate(query)
    readonly property var results: {
        if (query.trim() === "") {
            return category ? [] : [
                { kind: "category", name: "Applications", symbol: "app.connected", key: "⌘1", cat: "apps" },
                { kind: "category", name: "Files", symbol: "folder", key: "⌘2", cat: "files" },
                { kind: "category", name: "Actions", symbol: "square.stack.3d.up", key: "⌘3", cat: "actions" },
                { kind: "category", name: "Clipboard", symbol: "doc.on.clipboard", key: "⌘4", cat: "clipboard" }]
        }
        const out = []
        if (calc !== null) out.push({ kind: "calc", name: Calc.format(calc), detail: query.trim() + " =" })
        if (category === "" || category === "apps")
            for (const a of AppsModel.search(query, 6)) out.push({ kind: "app", name: a.name, icon: a.icon, appId: a.appId })
        if (category === "")
            out.push({ kind: "ask", name: query.trim(), detail: "Ask Jarvis" })
        return out
    }
    onResultsChanged: current = 0

    Component.onCompleted: {
        LayerShell.configure(sp, "shelf-spotlight", ["top", "bottom", "left", "right"], -1, "overlay", "exclusive")
        visible = Qt.binding(() => ShellState.spotlightOpen)
    }
    onVisibleChanged: {
        if (visible) {
            field.text = ShellState.spotlightQuery
            category = ""
            field.forceActiveFocus()
            syncBlur()
        }
    }
    Connections {
        target: ShellState
        function onSpotlightQueryChanged() { field.text = ShellState.spotlightQuery }
    }
    function syncBlur() { LayerShell.setBlurRect(sp, shape.x, shape.y, shape.width, shape.height) }

    function activate(i) {
        const r = results[i]
        if (!r) return
        if (r.kind === "category") { category = r.cat; return }
        if (r.kind === "app") AppsModel.launch(r.appId)
        else if (r.kind === "calc") { clip.text = r.name; clip.selectAll(); clip.copy() }
        else if (r.kind === "ask") console.info("Jarvis is not built yet (IDEA.md 7):", r.name)
        ShellState.spotlightOpen = false
    }

    TextEdit { id: clip; visible: false }
    MouseArea { anchors.fill: parent; onPressed: ShellState.spotlightOpen = false }

    Item {
        id: shape
        x: Math.round((sp.width - width) / 2)
        y: Tokens.spotlightTop
        width: Tokens.spotlightWidth
        height: Tokens.spotlightHeight + (list.count ? list.height + 8 : 0)
        onHeightChanged: sp.syncBlur()
        Behavior on height { NumberAnimation { duration: 140; easing.type: Easing.OutCubic } }

        Rectangle {
            anchors.fill: parent
            radius: Tokens.spotlightHeight / 2
            color: Qt.rgba(Tokens.spotlightTint[0] / 255, Tokens.spotlightTint[1] / 255, Tokens.spotlightTint[2] / 255,
                           Tokens.reduceTransparency ? 0.97 : Tokens.spotlightTintAlpha)
            border.width: 1
            border.color: Qt.rgba(1, 1, 1, 0.16)
        }
        Rectangle {   // specular top edge
            anchors { left: parent.left; right: parent.right; top: parent.top; margins: 1 }
            height: 18; radius: Tokens.spotlightHeight / 2
            gradient: Gradient {
                GradientStop { position: 0; color: Qt.rgba(1, 1, 1, 0.10) }
                GradientStop { position: 1; color: "transparent" }
            }
        }
        MouseArea { anchors.fill: parent }

        Item {
            id: bar
            width: parent.width
            height: Tokens.spotlightHeight
            Rectangle {   // category chip
                id: chip
                visible: sp.category !== ""
                anchors { left: parent.left; leftMargin: 14; verticalCenter: parent.verticalCenter }
                width: visible ? chipText.implicitWidth + 18 : 0
                height: 24; radius: 12
                color: Qt.rgba(1, 1, 1, 0.14)
                Text {
                    id: chipText
                    anchors.centerIn: parent
                    text: { const m = { apps: "Applications", files: "Files", actions: "Actions", clipboard: "Clipboard" }; return m[sp.category] || "" }
                    font: Tokens.subheadlineStyleEmphasizedFont
                    color: sp.ink
                }
            }
            TextInput {
                id: field
                anchors { left: chip.visible ? chip.right : parent.left; leftMargin: chip.visible ? 8 : 22
                          right: mic.left; rightMargin: 10; verticalCenter: parent.verticalCenter }
                font.family: Tokens.fontFamily
                font.pixelSize: 20
                font.letterSpacing: -0.45
                color: sp.ink
                selectionColor: Tokens.accent
                cursorDelegate: Rectangle { width: 2; color: "#7fd3ff"; radius: 1 }
                clip: true
                Text {
                    anchors.fill: parent
                    verticalAlignment: Text.AlignVCenter
                    visible: !field.text && !field.preeditText
                    text: "Search or Ask"
                    font: field.font
                    color: sp.ink2
                }
                Keys.onEscapePressed: {
                    if (text) text = ""
                    else if (sp.category) sp.category = ""
                    else ShellState.spotlightOpen = false
                }
                Keys.onUpPressed: sp.current = Math.max(0, sp.current - 1)
                Keys.onDownPressed: sp.current = Math.min(sp.results.length - 1, sp.current + 1)
                Keys.onReturnPressed: sp.activate(sp.current)
                Keys.onEnterPressed: sp.activate(sp.current)
                Keys.onPressed: (e) => {
                    if (e.key === Qt.Key_Backspace && !text && sp.category) { sp.category = ""; e.accepted = true }
                    if ((e.modifiers & Qt.MetaModifier) && e.key >= Qt.Key_1 && e.key <= Qt.Key_4) {
                        sp.category = ["apps", "files", "actions", "clipboard"][e.key - Qt.Key_1]
                        e.accepted = true
                    }
                }
            }
            SFSymbol {
                id: mic
                anchors { right: parent.right; rightMargin: 20; verticalCenter: parent.verticalCenter }
                name: "mic.fill"; color: sp.ink2; pointSize: 15
            }
        }
        Rectangle {
            visible: list.count > 0
            anchors { left: parent.left; right: parent.right; top: bar.bottom; leftMargin: 16; rightMargin: 16 }
            height: 1; color: Qt.rgba(1, 1, 1, 0.10)
        }
        ListView {
            id: list
            anchors { left: parent.left; right: parent.right; top: bar.bottom; topMargin: 4; leftMargin: 8; rightMargin: 8 }
            height: Math.min(contentHeight, Tokens.spotlightResultsMaxHeight)
            interactive: contentHeight > height
            clip: true
            model: sp.results
            currentIndex: sp.current
            delegate: Item {
                id: r
                required property var modelData
                required property int index
                width: list.width
                height: modelData.kind === "calc" ? 52 : Tokens.spotlightRowHeight + 4
                readonly property bool hot: sp.current === index && modelData.kind !== "category"
                Rectangle {
                    anchors.fill: parent; anchors.margins: 1
                    radius: 9
                    color: r.hot ? Qt.rgba(1, 1, 1, 0.14) : "transparent"
                }
                Item {
                    id: lead
                    anchors { left: parent.left; leftMargin: 12; verticalCenter: parent.verticalCenter }
                    width: 22; height: 22
                    SFSymbol {
                        anchors.centerIn: parent
                        visible: r.modelData.kind === "category" || r.modelData.kind === "ask"
                        name: r.modelData.kind === "ask" ? "jarvis" : (r.modelData.symbol || "")
                        color: sp.ink2; pointSize: 14
                    }
                    AppIcon {
                        anchors.centerIn: parent
                        visible: r.modelData.kind === "app"
                        name: r.modelData.kind === "app" ? r.modelData.icon : ""
                        size: 24
                    }
                    Text {
                        anchors.centerIn: parent
                        visible: r.modelData.kind === "calc"
                        text: "="; font: Tokens.title3StyleEmphasizedFont; color: sp.ink2
                    }
                }
                Column {
                    anchors { left: lead.right; leftMargin: 12; right: key.left; rightMargin: 8; verticalCenter: parent.verticalCenter }
                    Text {
                        visible: r.modelData.kind === "calc"
                        text: r.modelData.detail || ""
                        font: Tokens.caption1StyleFont; color: sp.ink2
                    }
                    Text {
                        width: parent.width
                        elide: Text.ElideRight
                        text: r.modelData.name + (r.modelData.kind === "ask" ? "  \u2013 Ask Jarvis" : "")
                        font: r.modelData.kind === "calc" ? Tokens.title2StyleFont : Tokens.bodyStyleFont
                        color: sp.ink
                    }
                }
                Text {
                    id: key
                    anchors { right: parent.right; rightMargin: 14; verticalCenter: parent.verticalCenter }
                    text: r.modelData.key || (r.hot && r.modelData.kind === "app" ? "\u21A9" : "")
                    font: Tokens.bodyFont; color: sp.ink2
                }
                MouseArea {
                    anchors.fill: parent
                    hoverEnabled: true
                    onEntered: sp.current = r.index
                    onClicked: sp.activate(r.index)
                }
            }
        }
    }
}
