import QtQuick

// Confirmation sheet for a consequential Jarvis action (IDEA.md 7.4): what will happen, the EXACT command or paths
// in a mono box (selectable, never paraphrased), and Don't Allow / Allow. Nothing here approves on its own:
// Return doesn't press Allow, only a click does; Esc in Spotlight means Don't Allow.
// Shared by Spotlight's answer card and the Jarvis app, so both show the same sheet. Ink is white: put it on dark
// glass (Spotlight) or a Tokens.jarvisAppCard backdrop (Jarvis app). `answered` ("allowed"/"denied"/"expired")
// turns it into a read-only record for the transcript.
Rectangle {
    id: sheet
    property var request: ({})
    property string answered: ""
    signal allow()
    signal deny()

    // Allow only takes a press that began when this very request had been in sight for a moment: the second click of a
    // double click on the last sheet's Allow, or one that was meant for what stood here before, must not approve it.
    readonly property string requestId: (request || {}).requestId || ""
    property bool armed: false
    function arm() { armed = false; arming.restart() }
    onRequestIdChanged: arm()
    onVisibleChanged: if (visible) arm()
    Timer { id: arming; interval: Tokens.jarvisSheetArmMs; running: true; onTriggered: sheet.armed = true }

    // comes in like every other sheet (Sheet.qml); a transcript record is just there
    property real p: 1
    opacity: p
    scale: Tokens.reduceMotion ? 1 : Tokens.appearScaleFrom + (1 - Tokens.appearScaleFrom) * p
    Component.onCompleted: if (answered === "") { p = 0; into.restart() }
    MotionAnimation { id: into; target: sheet; property: "p"; to: 1; role: "appear" }

    readonly property color ink2: Qt.rgba(1, 1, 1, Tokens.spotlightSubtitleAlpha)
    readonly property bool shell: request.tool === "run_shell_command"
    readonly property bool mcp: (request.tool || "").startsWith("mcp__")
    readonly property bool memory: request.tool === "remember" || request.tool === "forget_memory"
    readonly property string symbol: request.tool === "delete_file" ? "trash"
                                     : request.tool === "move_file" ? "folder"
                                     : request.tool === "write_file" ? "doc"
                                     : mcp ? "puzzlepiece" : memory ? "note.text" : "wrench.and.screwdriver"

    implicitHeight: col.implicitHeight + 2 * Tokens.jarvisSheetPadding
    radius: Tokens.jarvisSheetRadius
    color: Tokens.jarvisSheetFill

    Column {
        id: col
        x: Tokens.jarvisSheetPadding; y: Tokens.jarvisSheetPadding
        width: parent.width - 2 * Tokens.jarvisSheetPadding
        spacing: Tokens.jarvisSectionGap

        Row {
            spacing: Tokens.jarvisHeaderGap
            SFSymbol { anchors.verticalCenter: parent.verticalCenter; name: sheet.symbol; color: "white"; pointSize: Tokens.jarvisHeaderGlyph }
            Text {
                anchors.verticalCenter: parent.verticalCenter
                text: sheet.request.title || qsTr("Allow this action?")
                font: Tokens.title3StyleEmphasizedFont
                color: "white"
            }
        }
        Text {
            width: parent.width
            wrapMode: Text.WordWrap
            text: sheet.shell ? qsTr("Jarvis wants to run this command as you:")
                  : sheet.mcp ? qsTr("Jarvis wants to use a tool from “%1”, an MCP server you added:").arg(sheet.request.server || "")
                  : sheet.memory ? qsTr("Jarvis wants to change what it remembers about you:")
                  : qsTr("Jarvis wants to make this change:")
            font: Tokens.bodyStyleFont
            color: sheet.ink2
        }
        Rectangle {   // the exact command / paths
            id: code
            width: parent.width
            height: Math.min(Tokens.jarvisCodeMaxHeight, codeText.contentHeight + 2 * Tokens.jarvisCodePadding)
            radius: Tokens.jarvisCodeRadius
            color: Tokens.jarvisCodeFill
            border.width: 1
            border.color: Tokens.jarvisCodeStroke
            clip: true
            Flickable {
                id: scrolled
                Scroller { of: scrolled }
                anchors { fill: parent; margins: Tokens.jarvisCodePadding }
                contentHeight: codeText.contentHeight
                interactive: contentHeight > height
                clip: true
                TextEdit {
                    id: codeText
                    objectName: "jarvisCommand"
                    width: parent.width
                    readOnly: true
                    selectByMouse: true
                    wrapMode: TextEdit.WrapAnywhere
                    textFormat: TextEdit.PlainText
                    text: sheet.request.command || ""
                    font.family: Tokens.fontFamilyMono
                    font.pixelSize: Tokens.bodyStyleFont.pixelSize
                    color: "white"
                    selectionColor: Tokens.textHighlight; selectedTextColor: color
                }
            }
        }
        Text {   // where it runs / what gets written
            width: parent.width
            visible: text !== ""
            wrapMode: Text.WrapAnywhere
            text: sheet.shell && sheet.request.cwd ? qsTr("in %1").arg(sheet.request.cwd)
                  : sheet.request.tool === "write_file" && sheet.request.preview !== undefined
                    ? qsTr("Contents (%1 bytes):\n%2").arg(sheet.request.bytes).arg(sheet.request.preview) : ""
            maximumLineCount: 6
            elide: Text.ElideRight
            font: Tokens.subheadlineStyleFont
            color: sheet.ink2
        }
        Row {   // content-is-data rule: say when the proposal followed outside content
            visible: sheet.request.afterExternalContent === true
            width: parent.width
            spacing: Tokens.jarvisHeaderGap
            SFSymbol { id: warnGlyph; name: "info.circle"; color: Tokens.jarvisWarn; pointSize: Tokens.jarvisHeaderGlyph }
            Text {
                width: parent.width - warnGlyph.width - parent.spacing
                wrapMode: Text.WordWrap
                text: qsTr("Suggested after reading files, web pages or other outside content. Check it before allowing.")
                font: Tokens.subheadlineStyleFont
                color: Tokens.jarvisWarn
            }
        }
        Row {   // transcript record of an answered sheet
            visible: sheet.answered !== ""
            spacing: Tokens.jarvisHeaderGap
            SFSymbol {
                anchors.verticalCenter: parent.verticalCenter
                name: sheet.answered === "allowed" ? "checkmark" : "xmark"
                color: sheet.answered === "allowed" ? "white" : sheet.ink2
                pointSize: Tokens.subheadlineStyleFont.pixelSize
            }
            Text {
                objectName: "jarvisAnswered"
                text: sheet.answered === "allowed" ? qsTr("Allowed") : sheet.answered === "denied" ? qsTr("Not allowed")
                      : qsTr("Not answered; nothing ran")
                font: Tokens.subheadlineStyleEmphasizedFont
                color: sheet.answered === "allowed" ? "white" : sheet.ink2
            }
        }
        Item {
            visible: sheet.answered === ""
            width: parent.width
            height: Tokens.jarvisButtonHeight
            Row {
                anchors.right: parent.right
                spacing: Tokens.jarvisButtonGap
                Repeater {
                    model: [{ label: qsTr("Don't Allow"), allow: false }, { label: qsTr("Allow"), allow: true }]
                    Rectangle {
                        required property var modelData
                        objectName: modelData.allow ? "jarvisAllow" : "jarvisDeny"
                        width: Math.max(Tokens.jarvisButtonMinWidth, label.implicitWidth + 2 * Tokens.jarvisButtonPadding)
                        height: Tokens.jarvisButtonHeight
                        radius: height / 2
                        color: modelData.allow ? (ma.pressed ? Qt.darker(Tokens.accent, 1.15) : Tokens.accent)
                                               : Qt.rgba(1, 1, 1, ma.pressed ? Tokens.jarvisButtonPressedAlpha : Tokens.jarvisButtonFillAlpha)
                        Text {
                            id: label
                            anchors.centerIn: parent
                            text: parent.modelData.label
                            font: Tokens.bodyStyleEmphasizedFont
                            color: "white"
                        }
                        MouseArea {
                            id: ma
                            anchors.fill: parent
                            property bool meant: false
                            onPressed: meant = sheet.armed
                            onClicked: if (!parent.modelData.allow) sheet.deny(); else if (meant && sheet.armed) sheet.allow()
                        }
                    }
                }
            }
        }
    }
}
