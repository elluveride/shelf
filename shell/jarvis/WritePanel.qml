import QtQuick
import QtQuick.Window
import ShelfKit
import ShelfShell

// Write with Jarvis (IDEA.md 7.3): Opt+Cmd+J, or Edit > Write with Jarvis… in the menu bar. Takes the selected
// text (Wayland primary selection, else the clipboard), offers Rewrite / Proofread / Summarize / Friendly /
// Professional / Concise, streams the result from the daemon (a tool-less request; the selection is data) and
// copies it back to the clipboard. From the menu of a field in a Shelf app, a click on Replace puts it in the
// selection's place there. Spotlight's glass and white ink; Esc or a click outside closes it.
Window {
    id: wp
    property bool live: true   // OnDemand: complete and allowed to open
    width: screen ? screen.width : 1440
    height: screen ? screen.height : 900
    color: "transparent"
    title: "shelf-write"
    visible: false

    readonly property color ink2: Qt.rgba(1, 1, 1, Tokens.spotlightSubtitleAlpha)
    readonly property bool hasSource: Jarvis.writeSource.trim() !== ""
    readonly property var actions: [
        { mode: "rewrite", label: qsTr("Rewrite") }, { mode: "proofread", label: qsTr("Proofread") },
        { mode: "summarize", label: qsTr("Summarize") }, { mode: "friendly", label: qsTr("Friendly") },
        { mode: "professional", label: qsTr("Professional") }, { mode: "concise", label: qsTr("Concise") }]

    PanelMotion {
        id: motion
        center: true
        window: wp
        target: stage
        open: wp.live && Jarvis.writeOpen
        origin: Qt.point(panel.x + panel.width / 2, panel.y + panel.height / 2)
    }
    Component.onCompleted: {
        LayerShell.configure(wp, "shelf-write", ["top", "bottom", "left", "right"], -1, "overlay", "exclusive")
        visible = Qt.binding(() => motion.shown)
    }
    property int framesToSync: 0   // see VoicePill: the surface may not exist yet when visible flips
    onVisibleChanged: if (visible) { framesToSync = 3; syncBlur(); keys.forceActiveFocus() }
    onFrameSwapped: if (framesToSync > 0) { framesToSync -= 1; syncBlur() }
    function syncBlur() { LayerShell.setBlurRects(wp, [Qt.rect(panel.x, panel.y, panel.width, panel.height)]) }
    function copyAndClose() {
        if (Jarvis.writePhase !== "done") return
        Jarvis.copyWriteResult()
        Jarvis.writeOpen = false
    }

    MouseArea { anchors.fill: parent; onPressed: Jarvis.writeOpen = false }

    Item {
        id: keys
        focus: true
        Keys.onEscapePressed: Jarvis.writeOpen = false
        Keys.onPressed: (e) => {
            if ((e.modifiers & (Qt.MetaModifier | Qt.ControlModifier)) && e.key === Qt.Key_C) { wp.copyAndClose(); e.accepted = true }
            else if (e.key === Qt.Key_Return || e.key === Qt.Key_Enter) {
                if (Jarvis.writePhase === "done") wp.copyAndClose()
                else if (Jarvis.writePhase === "idle") Jarvis.rewrite("rewrite")
                e.accepted = true
            } else if (e.key >= Qt.Key_1 && e.key <= Qt.Key_6) { Jarvis.rewrite(wp.actions[e.key - Qt.Key_1].mode); e.accepted = true }
        }
    }

    Item {
        id: stage
        anchors.fill: parent

        GlassPanel {
            id: panel
            objectName: "writePanel"
            x: Math.round((wp.width - width) / 2)
            y: Tokens.writePanelTop
            width: Tokens.writePanelWidth
            height: col.implicitHeight + 2 * Tokens.writePanelPadding
            radius: Tokens.writePanelRadius
            onHeightChanged: Qt.callLater(wp.syncBlur)
            MouseArea { anchors.fill: parent }

            Column {
                id: col
                layer.enabled: motion.soft > 0
                layer.mipmap: true
                layer.effect: SoftBlur { radius: motion.soft * Tokens.centerPanelBlurRadius }
                x: Tokens.writePanelPadding; y: Tokens.writePanelPadding
                width: parent.width - 2 * Tokens.writePanelPadding
                spacing: Tokens.jarvisSectionGap

                Item {   // header
                    width: parent.width
                    height: Math.max(glyph.height, title.implicitHeight)
                    SFSymbol { id: glyph; anchors.verticalCenter: parent.verticalCenter; name: "sparkles"; color: "white"; pointSize: Tokens.jarvisHeaderGlyph }
                    Text {
                        id: title
                        x: glyph.width + Tokens.jarvisHeaderGap
                        anchors.verticalCenter: parent.verticalCenter
                        text: qsTr("Write with Jarvis")
                        font: Tokens.title3StyleEmphasizedFont
                        color: "white"
                    }
                    DotRing {   // writing
                        anchors { right: parent.right; verticalCenter: parent.verticalCenter }
                        size: Tokens.jarvisRingSmall
                        visible: Jarvis.writePhase === "streaming"
                    }
                }

                Text {   // the selection (or how to make one)
                    objectName: "writeSource"
                    width: parent.width
                    text: wp.hasSource ? Jarvis.writeSource.trim()
                          : qsTr("Select some text in any app (or copy it), then choose Write with Jarvis from the Edit menu or press ⌥⌘J.")
                    wrapMode: Text.WordWrap
                    maximumLineCount: Tokens.writePanelPreviewLines
                    elide: Text.ElideRight
                    font: Tokens.bodyStyleFont
                    color: wp.ink2
                }

                Flow {   // actions
                    width: parent.width
                    visible: wp.hasSource
                    spacing: Tokens.writePanelActionGap
                    Repeater {
                        model: wp.actions
                        Rectangle {
                            id: action
                            required property var modelData
                            required property int index
                            readonly property bool chosen: Jarvis.writeMode === modelData.mode
                            objectName: "write-" + modelData.mode
                            width: actionLabel.implicitWidth + 2 * Tokens.writePanelActionPadX
                            height: Tokens.writePanelActionHeight
                            radius: height / 2
                            color: chosen ? Tokens.accent : Qt.rgba(1, 1, 1, actionMa.pressed ? Tokens.jarvisButtonPressedAlpha : Tokens.jarvisButtonFillAlpha)
                            Text {
                                id: actionLabel
                                anchors.centerIn: parent
                                text: action.modelData.label
                                font: Tokens.subheadlineStyleEmphasizedFont
                                color: "white"
                            }
                            MouseArea { id: actionMa; anchors.fill: parent; onClicked: Jarvis.rewrite(action.modelData.mode) }
                        }
                    }
                }

                Rectangle {   // the result
                    width: parent.width
                    visible: Jarvis.writePhase !== "idle"
                    height: Math.min(Tokens.writePanelResultMaxHeight, result.contentHeight + 2 * Tokens.jarvisCodePadding)
                    radius: Tokens.jarvisCodeRadius
                    color: Tokens.jarvisCodeFill
                    border.width: 1
                    border.color: Tokens.jarvisCodeStroke
                    Flickable {
                        id: resultView
                        Scroller { of: resultView }
                        anchors { fill: parent; margins: Tokens.jarvisCodePadding }
                        contentHeight: result.contentHeight
                        interactive: contentHeight > height
                        clip: true
                        onContentHeightChanged: if (Jarvis.writePhase === "streaming") contentY = Math.max(0, contentHeight - height)
                        TextEdit {
                            id: result
                            objectName: "writeResult"
                            width: resultView.width
                            readOnly: true
                            selectByMouse: true
                            wrapMode: TextEdit.Wrap
                            text: Jarvis.writePhase === "error" ? Jarvis.writeError
                                  : Jarvis.writeResult || (Jarvis.writePhase === "streaming" ? qsTr("Writing…") : "")
                            font: Tokens.bodyStyleFont
                            color: Jarvis.writePhase === "error" ? Tokens.jarvisWarn : "white"
                            selectionColor: Tokens.textHighlight; selectedTextColor: color
                        }
                    }
                }

                Text {
                    objectName: "writeNote"
                    width: parent.width
                    visible: text !== ""
                    text: Jarvis.writeNote
                    wrapMode: Text.WordWrap
                    font: Tokens.subheadlineStyleFont
                    color: wp.ink2
                }

                Text {   // not signed in, usage limit, ...: the message names the pane
                    objectName: "writeOpenSettings"
                    visible: Jarvis.writePhase === "error" && Jarvis.writeError.includes("Settings > Jarvis")
                    text: qsTr("Open Jarvis Settings…")
                    font: Tokens.bodyStyleFont
                    color: Tokens.accent
                    TapHandler { onTapped: { Jarvis.writeOpen = false; Jarvis.openSettings() } }
                    HoverHandler { cursorShape: Qt.PointingHandCursor }
                }

                Item {   // Done / Replace / Copy (Return is Copy: replacing takes a click)
                    width: parent.width
                    height: Tokens.jarvisButtonHeight
                    Row {
                        anchors.right: parent.right
                        spacing: Tokens.jarvisButtonGap
                        Repeater {
                            model: [{ label: qsTr("Done"), name: "writeDone" }, { label: qsTr("Replace"), name: "writeReplace", replace: true }, { label: qsTr("Copy"), name: "writeCopy", copy: true }]
                            Rectangle {
                                id: btn
                                required property var modelData
                                readonly property bool enabledNow: modelData.replace ? Jarvis.writeReplace === "ready" : !modelData.copy || Jarvis.writePhase === "done"
                                objectName: modelData.name
                                visible: !modelData.replace || Jarvis.writeReplace !== ""
                                width: Math.max(Tokens.writePanelButtonMinWidth, btnLabel.implicitWidth + 2 * Tokens.jarvisButtonPadding)
                                height: Tokens.jarvisButtonHeight
                                radius: height / 2
                                opacity: enabledNow ? 1 : Tokens.spotlightSubtitleAlpha
                                color: modelData.copy ? Tokens.accent : Qt.rgba(1, 1, 1, btnMa.pressed ? Tokens.jarvisButtonPressedAlpha : Tokens.jarvisButtonFillAlpha)
                                Text { id: btnLabel; anchors.centerIn: parent; text: btn.modelData.label; font: Tokens.bodyStyleEmphasizedFont; color: "white" }
                                MouseArea {
                                    id: btnMa
                                    anchors.fill: parent
                                    enabled: btn.enabledNow
                                    onClicked: btn.modelData.replace ? Jarvis.replaceWithWriteResult() : btn.modelData.copy ? wp.copyAndClose() : (Jarvis.writeOpen = false)
                                }
                            }
                        }
                    }
                }
            }
        }
    }
}
