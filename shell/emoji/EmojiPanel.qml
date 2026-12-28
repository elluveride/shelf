import QtQuick
import QtQuick.Window
import ShelfKit
import ShelfShell

// Emoji & Symbols (IDEA2.0.md 12.3, Ctrl+Cmd+Space): search field, grid and category row on menu glass, beside the text cursor
// or the pointer. Typing searches at once, the arrows go through the grid, Return inserts, Escape closes; press and hold (or
// Option+Down) shows the skin tones. EmojiPicker (backend) knows what is shown and where the choice goes.
Window {
    id: win
    property bool live: true   // OnDemand: complete and allowed to open
    width: screen ? screen.width : 1440
    height: screen ? screen.height : 900
    color: "transparent"
    title: "shelf-emoji"
    visible: false

    PanelMotion {
        id: motion
        window: win
        target: stage
        open: win.live && EmojiPicker.open
        popover: true
        origin: panel.tip
        onShownChanged: if (!shown) EmojiPicker.closed()
    }
    Component.onCompleted: {
        LayerShell.configure(win, "shelf-emoji", ["top", "bottom", "left", "right"], -1, "overlay", "exclusive")
        panel.place()   // made by the first opening: its signal is already past
        visible = Qt.binding(() => motion.shown)
    }
    property int framesToSync: 0   // the surface may not exist yet when visible flips
    onVisibleChanged: if (visible) { framesToSync = 3; panel.place(); syncBlur(); search.forceActiveFocus() }
    onFrameSwapped: if (framesToSync > 0) { framesToSync -= 1; syncBlur() }
    function syncBlur() {
        const r = [Qt.rect(panel.x, panel.y, panel.width, panel.height)]
        if (tones.visible) r.push(Qt.rect(tones.x, tones.y, tones.width, tones.height))
        LayerShell.setBlurRects(win, r)
    }
    Connections {
        target: EmojiPicker
        function onOpenChanged() {
            tones.close()
            if (!EmojiPicker.open) return
            search.text = ""
            panel.place()
            list.positionViewAtBeginning()
            search.forceActiveFocus()
        }
        function onCurrentChanged() { tones.close(); list.show(EmojiPicker.current) }
    }
    MouseArea { anchors.fill: parent; onPressed: tones.visible ? tones.close() : EmojiPicker.close() }

    component Glass: Item {
        property bool solid: false   // over the panel itself, which the blur behind the window doesn't reach
        property real radius: Tokens.emojiRadius
        anchors.fill: parent
        Rectangle {
            anchors { fill: parent; margins: -Tokens.menuRimWidth * 2 }
            radius: parent.radius + Tokens.menuRimWidth * 2
            color: "transparent"
            border.width: Tokens.menuRimWidth * 2
            border.color: Tokens.menuOutline
        }
        Rectangle { anchors.fill: parent; radius: parent.radius; color: solid || Tokens.reduceTransparency ? Tokens.menuReducedFill : Tokens.menuVeil }
        GlassRim {
            anchors.fill: parent
            radius: parent.radius
            lightX: 0; lightY: -1
            rimWidth: Tokens.menuRimWidth * 2
            glowWidth: 1; base: 0.35; strength: 0.65; glow: 0
            color: Tokens.menuRim
        }
    }
    component Glyph: Text {
        property bool plain: false   // a character, not an emoji
        anchors.centerIn: parent
        font.family: plain ? Tokens.fontFamilyText : EmojiPicker.emojiFont
        font.pixelSize: plain ? Tokens.emojiCharacter : Tokens.emojiGlyph
        color: Tokens.labelPrimary
        textFormat: Text.PlainText
    }

    Item {
        id: stage
        anchors.fill: parent

        Item {
            id: panel
            objectName: "emojiPanel"
            width: Tokens.emojiColumns * Tokens.emojiCell + 2 * Tokens.emojiPadding
            height: column.height
            property point tip: Qt.point(width / 2, 0)
            // under the text cursor, above it where there is no room
            function place() {
                const a = EmojiPicker.anchor, m = Tokens.emojiScreenMargin, top = Tokens.menuBarHeight + m
                if (a.width <= 0 && a.height <= 0) {
                    x = Math.round((win.width - width) / 2); y = Math.round((win.height - height) / 2)
                    tip = Qt.point(win.width / 2, win.height / 2)
                    return
                }
                const under = a.y + a.height + Tokens.emojiGap, over = a.y - Tokens.emojiGap - height
                x = Math.round(Math.max(m, Math.min(win.width - width - m, a.x - Tokens.emojiPadding)))
                const below = under + height + m <= win.height || over < top
                y = Math.round(Math.max(top, Math.min(win.height - height - m, below ? under : over)))
                tip = Qt.point(a.x + a.width / 2, below ? y : y + height)
            }
            onXChanged: win.syncBlur()
            onYChanged: win.syncBlur()
            onHeightChanged: Qt.callLater(win.syncBlur)
            Glass {}
            MouseArea { anchors.fill: parent; onPressed: tones.close() }

            Column {
                id: column
                width: parent.width
                Item {   // search
                    width: parent.width
                    height: Tokens.emojiSearchHeight + Tokens.emojiPadding + Tokens.emojiGap
                    Rectangle {
                        x: Tokens.emojiPadding; y: Tokens.emojiPadding
                        width: parent.width - 2 * x
                        height: Tokens.emojiSearchHeight
                        radius: height / 2
                        color: Tokens.dark ? Qt.rgba(1, 1, 1, 0.08) : Qt.rgba(0, 0, 0, 0.05)
                        border.width: 1
                        border.color: search.activeFocus ? Tokens.accent : Tokens.separator
                        SFSymbol {
                            id: glass
                            anchors { left: parent.left; leftMargin: 9; verticalCenter: parent.verticalCenter }
                            name: "magnifyingglass"; pointSize: 11; color: Tokens.labelSecondary
                        }
                        TextInput {
                            id: search
                            objectName: "emojiSearch"
                            Accessible.name: qsTr("Search emoji and symbols")
                            anchors { left: glass.right; leftMargin: 6; right: parent.right; rightMargin: 10; verticalCenter: parent.verticalCenter }
                            font: Tokens.bodyFont
                            color: Tokens.labelPrimary
                            selectionColor: Tokens.textHighlight; selectedTextColor: color
                            clip: true
                            onTextChanged: { EmojiPicker.query = text; list.positionViewAtBeginning() }
                            Text { anchors.verticalCenter: parent.verticalCenter; visible: !search.text; text: qsTr("Search"); font: search.font; color: Tokens.labelSecondary }
                            Keys.onPressed: (e) => {
                                if (tones.visible) { tones.key(e); return }
                                if (e.key === Qt.Key_Escape) search.text ? search.text = "" : EmojiPicker.close()
                                else if (e.key === Qt.Key_Down && (e.modifiers & Qt.AltModifier) && !(e.modifiers & Qt.MetaModifier)) tones.openFor(EmojiPicker.current)
                                else if (e.key === Qt.Key_Down) EmojiPicker.step(0, 1)
                                else if (e.key === Qt.Key_Up) EmojiPicker.step(0, -1)
                                else if (e.key === Qt.Key_Left && !(e.modifiers & Qt.ShiftModifier)) EmojiPicker.step(-1, 0)
                                else if (e.key === Qt.Key_Right && !(e.modifiers & Qt.ShiftModifier)) EmojiPicker.step(1, 0)
                                else if (e.key === Qt.Key_Return || e.key === Qt.Key_Enter) { if (!e.isAutoRepeat) EmojiPicker.pick(EmojiPicker.current) }
                                else return
                                e.accepted = true
                            }
                        }
                    }
                }
                ListView {
                    id: list
                    objectName: "emojiGrid"
                    property bool keyboardSkip: true   // the arrows in the search field go through it
                    x: Tokens.emojiPadding
                    width: parent.width - 2 * x
                    height: Tokens.emojiRows * Tokens.emojiCell
                    clip: true
                    reuseItems: true
                    boundsBehavior: Flickable.StopAtBounds
                    Scroller { of: list }
                    model: EmojiPicker.rows
                    function show(cell) { const r = EmojiPicker.rowOf(cell); if (r >= 0) positionViewAtIndex(r === 1 ? 0 : r, ListView.Contain) }
                    delegate: Item {
                        id: row
                        required property string title
                        required property var cells
                        required property int first
                        width: list.width
                        height: title ? Tokens.emojiTitleHeight : Tokens.emojiCell
                        Text {
                            visible: row.title !== ""
                            anchors { left: parent.left; leftMargin: 4; bottom: parent.bottom; bottomMargin: 6 }
                            text: row.title
                            font: Tokens.sidebarHeaderFont
                            color: Tokens.glassSecondary
                        }
                        Repeater {
                            model: row.cells
                            Rectangle {
                                id: cell
                                required property var modelData
                                required property int index
                                readonly property int number: row.first + index
                                readonly property bool current: EmojiPicker.current === number
                                x: index * Tokens.emojiCell
                                width: Tokens.emojiCell; height: Tokens.emojiCell
                                radius: Tokens.emojiCellRadius
                                color: current ? Tokens.accent : "transparent"
                                Accessible.role: Accessible.Button
                                Accessible.name: modelData.name
                                Accessible.focused: current
                                Accessible.onPressAction: EmojiPicker.pick(number)
                                Glyph { text: cell.modelData.text; plain: cell.modelData.plain; color: cell.current ? "white" : Tokens.labelPrimary }
                                MouseArea {
                                    anchors.fill: parent
                                    hoverEnabled: true
                                    acceptedButtons: Qt.LeftButton | Qt.RightButton
                                    pressAndHoldInterval: Tokens.typingHoldMs
                                    property bool held: false
                                    onPositionChanged: if (!tones.visible) EmojiPicker.current = cell.number
                                    onPressed: (e) => { held = e.button === Qt.RightButton; if (held) tones.openFor(cell.number) }
                                    onPressAndHold: held = tones.openFor(cell.number)
                                    onClicked: if (!held) EmojiPicker.pick(cell.number)
                                }
                            }
                        }
                    }
                    Text {
                        anchors.centerIn: parent
                        visible: list.count === 0
                        text: qsTr("No Results")
                        font: Tokens.bodyFont
                        color: Tokens.glassSecondary
                    }
                }
                Rectangle { width: parent.width; height: 1; color: Tokens.separator }
                Text {   // the name of the chosen one, or why it can only be copied
                    x: Tokens.emojiPadding + 4
                    width: parent.width - 2 * x
                    topPadding: 6
                    text: EmojiPicker.hint || (list.count ? EmojiPicker.currentName : "")
                    wrapMode: EmojiPicker.hint ? Text.WordWrap : Text.NoWrap
                    elide: Text.ElideRight
                    font: Tokens.captionFont
                    color: Tokens.glassSecondary
                }
                Item {   // categories
                    width: parent.width
                    height: Tokens.emojiCategoryHeight
                    Repeater {
                        model: EmojiPicker.categories
                        Item {
                            id: tab
                            required property var modelData
                            required property int index
                            readonly property int next: index + 1 < EmojiPicker.categories.length ? EmojiPicker.categories[index + 1].row : list.count
                            readonly property int shownRow: list.count ? list.indexAt(1, list.contentY + Tokens.emojiTitleHeight + 1) : -1
                            readonly property bool current: search.text === "" && shownRow >= modelData.row && shownRow < next
                            width: (panel.width - 2 * Tokens.emojiPadding) / EmojiPicker.categories.length
                            x: Tokens.emojiPadding + index * width
                            height: parent.height
                            Accessible.role: Accessible.Button
                            Accessible.name: modelData.title
                            SFSymbol {
                                anchors.centerIn: parent
                                name: tab.modelData.symbol
                                pointSize: Tokens.emojiCategorySize
                                color: tab.current ? Tokens.accent : Tokens.glassSecondary
                            }
                            MouseArea {
                                anchors.fill: parent
                                onClicked: { search.text = ""; list.positionViewAtIndex(tab.modelData.row, ListView.Beginning); search.forceActiveFocus() }
                            }
                        }
                    }
                }
            }
        }

        Item {   // skin tones: the plain one, then one row, or for two people a row per first person
            id: tones
            objectName: "emojiTones"
            visible: false
            property int cell: -1
            property var texts: []
            property int current: 0
            readonly property bool two: texts.length > 6
            readonly property int columns: two ? 5 : 6
            width: columns * Tokens.emojiCell + 2 * Tokens.emojiTonePadding
            height: (two ? 6 : 1) * Tokens.emojiCell + 2 * Tokens.emojiTonePadding
            function openFor(number) {
                const r = EmojiPicker.rowOf(number), item = r < 0 ? null : list.itemAtIndex(r)
                if (!item) return false
                const c = item.cells[number - item.first]
                if (!c.tones.length) return false
                EmojiPicker.current = number
                cell = number
                texts = [c.base].concat(c.tones)
                current = Math.max(0, texts.indexOf(c.text))
                const at = item.mapToItem(stage, (number - item.first + 0.5) * Tokens.emojiCell, 0), m = Tokens.emojiScreenMargin
                x = Math.round(Math.max(m, Math.min(win.width - width - m, at.x - width / 2)))
                y = Math.round(at.y - height - Tokens.emojiGap >= m ? at.y - height - Tokens.emojiGap : at.y + Tokens.emojiCell + Tokens.emojiGap)
                visible = true
                win.syncBlur()
                return true
            }
            function close() { if (visible) { visible = false; win.syncBlur() } }
            function step(dx, dy) {
                if (!two) { current = Math.max(0, Math.min(texts.length - 1, current + dx)); return }
                if (current === 0) { if (dx > 0 || dy > 0) current = 1; return }
                const to = current + dx + 5 * dy
                current = to < 1 ? 0 : Math.min(texts.length - 1, to)
            }
            function key(e) {
                e.accepted = true
                if (e.key === Qt.Key_Escape) close()
                else if (e.key === Qt.Key_Left) step(-1, 0)
                else if (e.key === Qt.Key_Right) step(1, 0)
                else if (e.key === Qt.Key_Up) step(0, -1)
                else if (e.key === Qt.Key_Down) step(0, 1)
                else if (e.key === Qt.Key_Return || e.key === Qt.Key_Enter) EmojiPicker.pick(cell, texts[current])
                else { close(); e.accepted = false }
            }
            Glass { solid: true; radius: Math.min(Tokens.emojiRadius, tones.height / 2) }
            Repeater {
                model: tones.visible ? tones.texts : []
                Rectangle {
                    id: tone
                    required property string modelData
                    required property int index
                    readonly property int place: tones.two && index > 0 ? index + 4 : index   // the plain one has the first row to itself
                    x: Tokens.emojiTonePadding + (place % tones.columns) * Tokens.emojiCell
                    y: Tokens.emojiTonePadding + Math.floor(place / tones.columns) * Tokens.emojiCell
                    width: Tokens.emojiCell; height: Tokens.emojiCell
                    radius: Tokens.emojiCellRadius
                    color: tones.current === index ? Tokens.accent : "transparent"
                    Accessible.role: Accessible.Button
                    Accessible.name: index === 0 ? qsTr("Default skin tone") : qsTr("Skin tone %1").arg(index)
                    Glyph { text: tone.modelData }
                    MouseArea {
                        anchors.fill: parent
                        hoverEnabled: true
                        onEntered: tones.current = tone.index
                        onClicked: EmojiPicker.pick(tones.cell, tone.modelData)
                    }
                }
            }
        }
    }
}
