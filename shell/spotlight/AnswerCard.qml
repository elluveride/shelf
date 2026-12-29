import QtQuick
import ShelfKit
import ShelfShell

// Jarvis in Spotlight (IDEA.md 5.4 / 7.3), one glass body that changes shape as Siri's does in macOS 27
// (SPEC-center-panel-motion.md 4): the search pill shrinks to the thinking capsule (dot ring and what Jarvis is doing),
// which grows into the answer card. Top edge fixed, always centred. The card: close and open-in-app buttons, Jarvis's
// mark and name, the question, the answer streaming in line by line (Markdown), the Jarvis app's rich cards, chips with Undo,
// the confirmation sheet, and the field for follow-ups at the bottom, whose button stops an answer in progress.
// White ink in both appearances: the glass is always dark.
Item {
    id: card
    property string mode: ""              // "" (search) | "prompt" | "capsule" | "card"
    property bool animated: true          // false: the surface isn't up yet, take the shape at once
    property real maxCardHeight: Tokens.jarvisCardHeight
    property real extraSoft: 0            // the surface's close blur (PanelMotion.soft)
    property string ghost: ""             // the question as it stood in the pill, fading as the pill shrinks
    property real ghostX: Tokens.spotlightTextInset
    property alias field: input
    signal keyPressed(var event)
    signal allow()
    signal deny()
    signal closeRequested()
    signal appRequested()
    signal micClicked()

    readonly property color ink2: Qt.rgba(1, 1, 1, Tokens.spotlightSubtitleAlpha)
    readonly property bool hasSheet: Jarvis.request.requestId !== undefined
    readonly property var chips: Jarvis.notices.filter((n) => n.kind === "action" || n.kind === "declined")
    readonly property string shared: { const n = Jarvis.notices.filter((n) => n.kind === "screen"); return n.length ? n[n.length - 1].text : "" }
    readonly property var statusLines: Jarvis.notices.filter((n) => n.kind === "status")
    readonly property string statusText: {
        switch (Jarvis.phase) {
        case "thinking": return statusLines.length ? statusLines[statusLines.length - 1].text : qsTr("Thinking")
        case "confirm": return qsTr("Waiting for you")
        default: return ""
        }
    }

    // ---- shape
    property real bodyWidth: Tokens.spotlightWidth
    property real bodyHeight: Tokens.spotlightHeight
    readonly property real cardHeight: Math.max(Tokens.jarvisCardMinHeight, Math.min(Tokens.jarvisCardHeight, maxCardHeight))
    property real capsuleWidth: Tokens.jarvisCapsuleMinWidth
    readonly property real wantedCapsuleWidth: Math.max(Tokens.jarvisCapsuleMinWidth, Math.min(Tokens.jarvisCapsuleMaxWidth,
                                                        Tokens.jarvisCapsuleTextX + Math.ceil(status.implicitWidth) + Tokens.jarvisCapsulePadRight))
    width: 2 * Math.round(bodyWidth / 2)
    height: Math.round(bodyHeight)
    visible: mode === "capsule" || mode === "card"
    // the same rule as shelf-glass (glass.$capsule)
    readonly property real radius: {
        const half = height / 2, max = Tokens.glassCapsuleMaxHeight
        if (height <= max) return half
        return max / 2 + (Tokens.spotlightPanelRadius - max / 2) * Math.min(1, (height - max) / Tokens.glassCapsuleBlend)
    }
    MotionAnimation { id: widthAnim; target: card; property: "bodyWidth" }
    MotionAnimation { id: heightAnim; target: card; property: "bodyHeight" }
    function reshape(w, h, roleW, roleH) {
        if (!animated) { widthAnim.stop(); heightAnim.stop(); bodyWidth = w; bodyHeight = h; return }
        if (!(widthAnim.running && widthAnim.to === w)) { widthAnim.role = roleW; widthAnim.curve = roleW; widthAnim.to = w; widthAnim.restart() }
        if (!(heightAnim.running && heightAnim.to === h)) { heightAnim.role = roleH; heightAnim.curve = roleH; heightAnim.to = h; heightAnim.restart() }
    }

    property string shape: ""             // the mode the body was last sent to
    property real capsuleShown: 0         // ring and status text
    property real ringOpen: 0
    property real cardShown: 0
    property real cardSoft: 0
    property real ghostShown: 0
    ParallelAnimation {
        id: toCapsule
        MotionAnimation { target: card; property: "ghostShown"; to: 0; role: "centerFade"; curve: "linear" }
        MotionAnimation { target: card; property: "ringOpen"; to: 1; role: "askContent"; curve: "easeInOut" }
        MotionAnimation { target: card; property: "cardShown"; to: 0; role: "centerFade"; curve: "linear" }
    }
    ParallelAnimation {
        id: toCard
        MotionAnimation { target: card; property: "ghostShown"; to: 0; role: "centerFade"; curve: "linear" }
        MotionAnimation { target: card; property: "capsuleShown"; to: 0; role: "centerOut"; curve: "easeOut" }
        MotionAnimation { target: card; property: "cardShown"; to: 1; role: "askContent"; curve: "easeInOut" }
        MotionAnimation { target: card; property: "cardSoft"; to: 0; role: "askContent"; curve: "easeInOut" }
    }
    function update() {
        const from = shape
        shape = mode
        if (mode === "capsule") {
            toCard.stop()
            if (from !== "capsule") {
                capsuleShown = 1; cardShown = 0; statusSoft = 1; sharpen.restart()
                if (from !== "card") { widthAnim.stop(); heightAnim.stop(); bodyWidth = Tokens.spotlightWidth; bodyHeight = Tokens.spotlightHeight }
            }
            capsuleWidth = wantedCapsuleWidth
            const role = from === "capsule" && !toCapsule.running ? "centerResize" : "askShrink"
            reshape(capsuleWidth, Tokens.jarvisCapsuleHeight, role, role)
            if (from !== "capsule") {
                if (animated) { ringOpen = 0; ghostShown = ghost !== "" ? 1 : 0; toCapsule.restart() }
                else { toCapsule.stop(); ringOpen = 1; ghostShown = 0 }
            }
        } else if (mode === "card") {
            toCapsule.stop()
            ringOpen = 1
            if (from !== "card") {
                if (animated && from !== "capsule") { bodyWidth = Tokens.spotlightWidth; bodyHeight = Tokens.spotlightHeight; ghostShown = ghost !== "" ? 1 : 0 }
                reveal.stop(); front = 0
                if (animated) { cardShown = 0; cardSoft = Tokens.reduceMotion ? 0 : 1; toCard.restart() }
                else { toCard.stop(); cardShown = 1; cardSoft = 0; capsuleShown = 0; ghostShown = 0 }
                followFront()
            }
            reshape(Tokens.jarvisCardWidth, cardHeight, "askGrowW", "askGrowH")
        } else {
            toCapsule.stop(); toCard.stop(); widthAnim.stop(); heightAnim.stop()
            capsuleShown = 0; cardShown = 0; cardSoft = 0; ghostShown = 0; ghost = ""
            bodyWidth = Tokens.spotlightWidth; bodyHeight = Tokens.spotlightHeight
        }
    }
    onModeChanged: update()
    Component.onCompleted: update()
    onCardHeightChanged: if (mode === "card") update()
    onWantedCapsuleWidthChanged: if (mode === "capsule") update()

    GlassPanel {
        anchors.fill: parent
        kind: "pill"
        radius: card.radius
        grown: Math.max(0, Math.min(1, (card.height - Tokens.glassCapsuleMaxHeight) / (card.cardHeight - Tokens.glassCapsuleMaxHeight)))
    }
    MouseArea { anchors.fill: parent }   // clicks on the body don't fall through and close Spotlight

    Item {
        id: body
        anchors.fill: parent
        clip: true

        Text {   // what the pill said, for the moment it takes to shrink
            visible: card.ghostShown > 0
            opacity: card.ghostShown
            x: (card.width - Tokens.spotlightWidth) / 2 + card.ghostX
            y: (Tokens.spotlightHeight - height) / 2
            width: Tokens.spotlightWidth - card.ghostX - Tokens.spotlightTextInset
            elide: Text.ElideRight
            text: card.ghost
            font: Tokens.spotlightQueryFont
            color: "white"
        }

        // ---------------------------------------------------------------- thinking capsule
        Item {
            id: capsule
            // the capsule's place, also while the body is still wider: the ring stays where the dot appeared
            width: Math.min(card.width, card.capsuleWidth)
            x: (card.width - width) / 2
            height: Tokens.jarvisCapsuleHeight
            visible: card.capsuleShown > 0
            opacity: card.capsuleShown
            DotRing {
                x: Tokens.jarvisCapsuleRingX - width / 2
                y: (parent.height - height) / 2
                open: card.ringOpen
            }
            Item {   // status text; longer than the capsule may get: it scrolls by, faded at both ends
                id: window
                x: Tokens.jarvisCapsuleTextX - fade
                y: 0
                readonly property real fade: over > 0 ? Tokens.jarvisCapsuleFade : 0
                readonly property real over: status.implicitWidth - (Tokens.jarvisCapsuleMaxWidth - Tokens.jarvisCapsuleTextX - Tokens.jarvisCapsulePadRight)
                width: Math.max(1, parent.width - x - Tokens.jarvisCapsulePadRight + fade)
                height: parent.height
                clip: true
                opacity: 1 - card.statusSoft
                readonly property real blur: Math.max(card.statusSoft, card.extraSoft)
                layer.enabled: blur > 0 || over > 0
                layer.mipmap: true
                layer.effect: SoftBlur { radius: window.blur * Tokens.centerPanelBlurRadius; fadeLeft: window.fade; fadeRight: window.fade }
                Text {
                    id: status
                    objectName: "jarvisStatus"
                    x: window.fade
                    anchors.verticalCenter: parent.verticalCenter
                    text: card.statusText
                    font: Tokens.jarvisStatusFont
                    color: Qt.rgba(1, 1, 1, Tokens.jarvisCapsuleTextAlpha)
                    onTextChanged: { scroll.stop(); x = Qt.binding(() => window.fade); if (status.text !== "" && card.mode === "capsule") { card.statusSoft = 1; sharpen.restart() } }
                    MotionAnimation {
                        id: scroll
                        target: status; property: "x"; from: window.fade; to: window.fade - Math.max(0, window.over)
                        duration: Tokens.jarvisStatusScrollMs; curve: "easeInOut"
                        running: window.over > 0 && card.mode === "capsule" && !Tokens.reduceMotion
                    }
                }
            }
        }
        MouseArea { anchors.fill: parent; visible: card.mode !== "card" }

        // ---------------------------------------------------------------- answer card
        Item {
            id: content
            width: Tokens.jarvisCardWidth; height: card.cardHeight
            x: (card.width - width) / 2
            opacity: card.cardShown
            readonly property real blur: card.mode === "card" ? Math.max(card.cardSoft, card.extraSoft) : 0
            layer.enabled: blur > 0
            layer.mipmap: true
            layer.effect: SoftBlur { radius: content.blur * Tokens.centerPanelBlurRadius }

            Item {   // the exchange, scrolling under the header; follows the end while Jarvis works
                id: view
                x: Tokens.jarvisCardTextInset; y: Tokens.jarvisCardContentTop
                width: parent.width - 2 * x
                height: parent.height - y - Tokens.jarvisCardButton - Tokens.jarvisCardButtonInset - Tokens.jarvisFieldGap
                layer.enabled: reveal.running && card.cardShown > 0
                layer.mipmap: true
                layer.effect: SoftBlur { front: card.front - flick.contentY }
                Flickable {
                    id: flick
                    Scroller { of: flick }
                    objectName: "jarvisScroll"
                    anchors.fill: parent
                    clip: true
                    contentHeight: col.implicitHeight
                    interactive: contentHeight > height
                    boundsBehavior: Flickable.StopAtBounds
                    function follow() { if (Jarvis.busy || card.hasSheet) contentY = Math.max(0, contentHeight - height) }
                    onContentHeightChanged: follow()
                    onHeightChanged: follow()
                    readonly property Item focused: Window.activeFocusItem
                    onFocusedChanged: {   // Tab to a card's row that is out of sight
                        let i = focused
                        while (i && i !== rich) i = i.parent
                        if (!i) return
                        const y = focused.mapToItem(col, 0, 0).y
                        contentY = Math.max(0, Math.min(Math.max(contentY, y + focused.height - height), y))
                    }

                    Column {
                        id: col
                        width: flick.width
                        spacing: Tokens.jarvisSectionGap
                        onImplicitHeightChanged: card.followFront()

                        Text {   // the question being answered
                            width: parent.width
                            visible: Jarvis.question !== ""
                            horizontalAlignment: Text.AlignRight
                            text: Jarvis.question
                            wrapMode: Text.WordWrap
                            maximumLineCount: 2
                            elide: Text.ElideRight
                            font: Tokens.title3StyleFont
                            color: Qt.rgba(1, 1, 1, Tokens.jarvisQuestionAlpha)
                        }

                        Row {   // screen awareness: the window that went along with the question
                            width: parent.width
                            visible: card.shared !== ""
                            spacing: Tokens.jarvisHeaderGap
                            SFSymbol { id: shareGlyph; anchors.verticalCenter: parent.verticalCenter; name: "macwindow.on.rectangle"; color: "white"; pointSize: Tokens.subheadlineStyleFont.pixelSize }
                            Text {
                                objectName: "jarvisShared"
                                width: parent.width - shareGlyph.width - parent.spacing
                                text: card.shared
                                wrapMode: Text.WordWrap
                                font: Tokens.subheadlineStyleEmphasizedFont
                                color: "white"   // full ink: this line has to be readable over any window
                            }
                        }

                        Text {
                            objectName: "jarvisAnswer"
                            width: parent.width
                            visible: Jarvis.answer !== ""
                            text: Jarvis.answer
                            textFormat: Text.MarkdownText
                            wrapMode: Text.WordWrap
                            lineHeight: Tokens.jarvisCardLineHeight
                            font: Tokens.title3StyleFont
                            color: "white"
                            linkColor: Tokens.accent
                            onLinkActivated: (link) => ShellState.openLocation(link)
                        }

                    Row {   // error (no key, over cap, daemon not running, API trouble)
                        width: parent.width
                        visible: Jarvis.phase === "error"
                        spacing: Tokens.jarvisHeaderGap
                        SFSymbol { id: errGlyph; name: Jarvis.offline ? "power" : "info.circle"; color: Tokens.jarvisWarn; pointSize: Tokens.jarvisHeaderGlyph }
                        Column {
                            width: parent.width - errGlyph.width - parent.spacing
                            spacing: Tokens.jarvisHeaderGap
                            Text {
                                objectName: "jarvisError"
                                width: parent.width
                                text: Jarvis.errorText
                                wrapMode: Text.WordWrap
                                font: Tokens.title3StyleFont
                                color: "white"
                            }
                            Text {   // isn't set up / signed out: straight to Settings > Jarvis (Sign in with Claude)
                                objectName: "jarvisOpenSettings"
                                visible: Jarvis.needsSetup
                                text: qsTr("Open Jarvis Settings…")
                                font: Tokens.title3StyleFont
                                color: Tokens.accent
                                TapHandler { onTapped: Jarvis.openSettings() }
                                HoverHandler { cursorShape: Qt.PointingHandCursor }
                            }
                        }
                    }

                        Column {   // weather, windows, files, switches…: the Jarvis app's cards
                            id: rich
                            width: parent.width
                            visible: Jarvis.cards.length > 0
                            spacing: Tokens.jarvisSectionGap
                            Keys.onPressed: (e) => { if (e.key === Qt.Key_Escape || (e.modifiers & Qt.MetaModifier)) card.keyPressed(e) }
                            Repeater {
                                model: Jarvis.cards.length
                                JarvisCard {
                                    required property int index
                                    onGlass: true
                                    height: implicitHeight
                                    item: Jarvis.cards[index] || ({})
                                    onUsed: (action) => { Jarvis.useCard(item.id, action); if (leaves) card.closeRequested() }
                                }
                            }
                        }

                    Flow {   // reversible actions that ran, with Undo
                        width: parent.width
                        visible: card.chips.length > 0
                        spacing: Tokens.jarvisChipGap
                        Repeater {
                            model: card.chips
                            Rectangle {
                                id: chip
                                required property var modelData
                                readonly property bool canUndo: !!modelData.undoId && !modelData.undoPending
                                width: chipRow.implicitWidth + 2 * Tokens.jarvisChipPadding
                                height: Tokens.jarvisChipHeight
                                radius: height / 2
                                color: Qt.rgba(1, 1, 1, Tokens.jarvisChipFillAlpha)
                                Row {
                                    id: chipRow
                                    anchors.centerIn: parent
                                    spacing: Tokens.jarvisHeaderGap
                                    SFSymbol {
                                        anchors.verticalCenter: parent.verticalCenter
                                        name: chip.modelData.kind === "declined" ? "xmark" : "checkmark"
                                        color: chip.modelData.kind === "declined" ? card.ink2 : "white"
                                        pointSize: Tokens.subheadlineStyleFont.pixelSize
                                    }
                                    Text {
                                        anchors.verticalCenter: parent.verticalCenter
                                        text: chip.modelData.text
                                        font: Tokens.subheadlineStyleFont
                                        color: chip.modelData.kind === "declined" ? card.ink2 : "white"
                                    }
                                    Text {
                                        anchors.verticalCenter: parent.verticalCenter
                                        visible: chip.canUndo
                                        text: qsTr("Undo")
                                        font: Tokens.subheadlineStyleEmphasizedFont
                                        color: Qt.rgba(1, 1, 1, Tokens.jarvisChipUndoAlpha)
                                        MouseArea { anchors { fill: parent; margins: -Tokens.jarvisChipGap } onClicked: Jarvis.undo(chip.modelData.undoId) }
                                    }
                                }
                            }
                        }
                    }

                        Row {   // a follow-up is being worked on, or the sheet waits: the capsule's ring, inside the card
                            visible: card.statusText !== "" && !card.hasSheet
                            spacing: Tokens.jarvisHeaderGap
                            DotRing { id: smallRing; size: Tokens.jarvisRingSmall; running: parent.visible && card.mode === "card" }
                            Text {
                                anchors.verticalCenter: smallRing.verticalCenter
                                width: Math.min(implicitWidth, col.width - smallRing.width - parent.spacing)
                                elide: Text.ElideRight
                                text: card.statusText
                                font: Tokens.title3StyleFont
                                color: Qt.rgba(1, 1, 1, Tokens.jarvisStatusAlpha)
                            }
                        }

                        ConfirmSheet {
                            width: parent.width
                            visible: card.hasSheet
                            request: Jarvis.request
                            onAllow: card.allow()
                            onDeny: card.deny()
                        }
                    }
                }
            }
            Rectangle {   // scrolled text goes dark under the header instead of ending at a line
                x: 0; y: view.y - 1
                width: parent.width; height: Tokens.jarvisCardTopFade
                visible: flick.contentY > 0
                gradient: Gradient {
                    GradientStop { position: 0; color: Qt.rgba(0, 0, 0, Tokens.centerPanelCardFill[2]) }
                    GradientStop { position: 1; color: "transparent" }
                }
            }

            Row {   // Jarvis's mark and name
                anchors.horizontalCenter: parent.horizontalCenter
                y: Tokens.jarvisCardButtonInset + (Tokens.jarvisCardButton - height) / 2
                spacing: Tokens.jarvisHeaderGap
                SFSymbol { anchors.verticalCenter: parent.verticalCenter; name: "jarvis"; color: "white"; pointSize: Tokens.jarvisHeaderGlyph }
                Text { anchors.verticalCenter: parent.verticalCenter; text: "Jarvis"; font: Tokens.title3StyleEmphasizedFont; color: "white" }
            }
            component RoundButton: Rectangle {
                id: button
                property string symbol
                property string label
                signal clicked()
                width: Tokens.jarvisCardButton; height: width; radius: width / 2
                color: Qt.rgba(1, 1, 1, buttonMa.containsMouse || buttonMa.pressed ? Tokens.jarvisCardButtonHoverAlpha : Tokens.jarvisCardButtonAlpha)
                Accessible.role: Accessible.Button
                Accessible.name: label
                Accessible.onPressAction: clicked()
                SFSymbol { anchors.centerIn: parent; name: button.symbol; color: "white"; pointSize: Tokens.jarvisCardGlyph }
                MouseArea { id: buttonMa; anchors.fill: parent; hoverEnabled: true; onClicked: button.clicked() }
            }
            RoundButton {
                objectName: "jarvisClose"
                x: Tokens.jarvisCardButtonInset; y: Tokens.jarvisCardButtonInset
                symbol: "xmark"; label: qsTr("Close")
                onClicked: card.closeRequested()
            }
            RoundButton {
                objectName: "jarvisOpenApp"
                x: parent.width - width - Tokens.jarvisCardButtonInset; y: Tokens.jarvisCardButtonInset
                symbol: "arrow.up.left.and.arrow.down.right"; label: qsTr("Open in Jarvis")
                onClicked: card.appRequested()
            }

            Rectangle {   // follow-ups
                id: fieldBox
                x: Tokens.jarvisCardButtonInset
                y: parent.height - height - Tokens.jarvisCardButtonInset
                width: micButton.x - x - Tokens.jarvisFieldGap
                height: Tokens.jarvisCardButton
                radius: height / 2
                color: Qt.rgba(1, 1, 1, Tokens.jarvisFieldAlpha)
                TextInput {
                    id: input
                    objectName: "jarvisField"
                    Accessible.name: "Ask a follow-up"
                    x: Tokens.jarvisFieldPadding
                    width: parent.width - 2 * x
                    anchors.verticalCenter: parent.verticalCenter
                    font: Tokens.title3StyleFont
                    color: "white"
                    selectionColor: Tokens.textHighlight; selectedTextColor: color
                    clip: true
                    cursorDelegate: Rectangle { width: Tokens.spotlightCaretWidth; color: "white"; visible: input.activeFocus && card.mode === "card" }
                    Keys.onPressed: (e) => card.keyPressed(e)
                    Text {
                        anchors.verticalCenter: parent.verticalCenter
                        visible: !input.text && !input.preeditText
                        text: Jarvis.question === "" ? qsTr("Ask Jarvis") : qsTr("Ask a follow-up")
                        font: input.font
                        color: Qt.rgba(1, 1, 1, Tokens.appsPlaceholderAlpha)
                    }
                }
                MouseArea { anchors.fill: parent; cursorShape: Qt.IBeamCursor; acceptedButtons: Qt.LeftButton; onPressed: (e) => { input.forceActiveFocus(); e.accepted = false } }
            }
            RoundButton {   // stops the answer while there is one, speaks otherwise
                id: micButton
                objectName: Jarvis.busy ? "jarvisStop" : "jarvisMic"
                x: parent.width - width - Tokens.jarvisCardButtonInset; y: fieldBox.y
                symbol: Jarvis.busy ? "stop.fill" : "mic.fill"
                label: Jarvis.busy ? qsTr("Stop") : qsTr("Speak")
                onClicked: { if (Jarvis.busy) Jarvis.cancel(); else card.micClicked() }
            }
        }
    }

    // ---- new status text, and new lines of the answer, come in out of a blur
    property real statusSoft: 0
    MotionAnimation { id: sharpen; target: card; property: "statusSoft"; to: 0; role: "askContent"; curve: "easeInOut" }
    property real front: 0
    MotionAnimation { id: reveal; target: card; property: "front"; role: "askLine"; curve: "easeOut" }
    function followFront() {
        const to = col.implicitHeight + Tokens.centerPanelRevealSoft
        if (mode !== "card" || to <= front) { reveal.stop(); front = to; return }
        if (reveal.running && reveal.to === to) return
        reveal.to = to
        reveal.restart()
    }
}
