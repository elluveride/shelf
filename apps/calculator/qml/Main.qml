import QtQuick
import QtQuick.Window
import ShelfKit
import ShelfCalculator

// Calculator window (macOS 27 Golden Gate, Basic mode): no title bar, traffic lights over the display, a sidebar
// button and the mode button in the top band, then the 4 x 5 keypad of round keys. Fixed size, like macOS.
Window {
    id: win
    width: Tokens.calculatorWindowWidth
    property bool historyShown: false
    readonly property real side: historyShown ? Tokens.calculatorHistoryWidth : 0
    height: Tokens.calculatorWindowHeight
    minimumWidth: Tokens.calculatorWindowWidth + side; maximumWidth: minimumWidth
    onSideChanged: Qt.callLater(() => { win.width = win.minimumWidth })   // once both limits have moved
    minimumHeight: height; maximumHeight: height
    flags: Qt.Window | Qt.FramelessWindowHint
    color: "transparent"
    visible: true
    title: qsTr("Calculator")

    Binding { target: Tokens; property: "dark"; value: ShellSettings.darkNow }
    Binding { target: Tokens; property: "reduceMotion"; value: ShellSettings.reduceMotion }
    Binding {
        target: Tokens; property: "accentName"
        value: Tokens.accentPresets[ShellSettings.accentColor] ? ShellSettings.accentColor : "blue"
    }

    CalcEngine {
        id: calc
        groupSeparator: localeGroup
        decimalPoint: localeDecimal
    }
    Component.onCompleted: if (initialInput) calc.input(initialInput)

    readonly property real keysTop: height - Tokens.calculatorKeyBottom - 5 * Tokens.calculatorKeySize - 4 * Tokens.calculatorKeyGap
    // glyph: digits, ".", "%", "C", "del" (Delete / AC), "neg" (+/-), and the operators + - * / =
    readonly property var keys: [
        { g: "del", k: 1 }, { g: "C", k: 1 }, { g: "%", k: 1 }, { g: "/", k: 2 },
        { g: "7", k: 0 }, { g: "8", k: 0 }, { g: "9", k: 0 }, { g: "*", k: 2 },
        { g: "4", k: 0 }, { g: "5", k: 0 }, { g: "6", k: 0 }, { g: "-", k: 2 },
        { g: "1", k: 0 }, { g: "2", k: 0 }, { g: "3", k: 0 }, { g: "+", k: 2 },
        { g: "neg", k: 0 }, { g: "0", k: 0 }, { g: ".", k: 0 }, { g: "=", k: 2 }
    ]

    function press(g) {
        if (g >= "0" && g <= "9" && g.length === 1) calc.digit(Number(g))
        else if (g === ".") calc.point()
        else if (g === "%") calc.percent()
        else if (g === "C") calc.clearEntry()
        else if (g === "del") calc.deleteOrClear()
        else if (g === "neg") calc.negate()
        else if (g === "=") calc.equals()
        else calc.op(g)
    }
    function flash(g) {
        for (let i = 0; i < keypad.count; ++i)
            if (win.keys[i].g === g)
                keypad.itemAt(i).flash()
    }
    function pressFromKeyboard(g) {
        win.press(g)
        win.flash(g)
    }

    Shortcut { sequences: [StandardKey.Close, "Ctrl+Q", "Meta+Q", "Meta+W"]; onActivated: win.close() }
    Shortcut { sequences: ["Meta+C", StandardKey.Copy]; onActivated: calc.copyToClipboard() }
    Shortcut { sequences: ["Meta+V", StandardKey.Paste]; onActivated: calc.pasteFromClipboard() }
    Shortcut { sequences: ["Meta+1"]; onActivated: modeMenu.mode = "basic" }
    Shortcut { sequences: ["Meta+Ctrl+S", "Ctrl+Alt+S"]; onActivated: win.historyShown = !win.historyShown }

    Rectangle {
        id: body
        anchors.fill: parent
        radius: Tokens.windowRadius
        color: Tokens.calculatorBackground
        focus: true

        Keys.onPressed: (event) => {
            if (event.modifiers & (Qt.ControlModifier | Qt.MetaModifier))
                return   // shortcuts above
            const t = event.text
            if (event.key === Qt.Key_Return || event.key === Qt.Key_Enter || t === "=") win.pressFromKeyboard("=")
            else if (event.key === Qt.Key_Escape) { calc.escape(); win.flash(calc.canBackspace ? "C" : "del") }
            else if (event.key === Qt.Key_Backspace || event.key === Qt.Key_Delete) { calc.backspace(); win.flash("del") }
            else if (t.length === 1 && t >= "0" && t <= "9") win.pressFromKeyboard(t)
            else if (t === "." || t === ",") win.pressFromKeyboard(".")
            else if (t === "+" || t === "-" || t === "*" || t === "/") win.pressFromKeyboard(t)
            else if (t === "x" || t === "X" || t === "\u00d7") win.pressFromKeyboard("*")
            else if (t === "\u00f7") win.pressFromKeyboard("/")
            else if (t === "%") win.pressFromKeyboard("%")
            else if ((event.modifiers & Qt.AltModifier) && event.key === Qt.Key_Minus) win.pressFromKeyboard("neg")
            else if (t === "c" || t === "C") win.pressFromKeyboard("C")
            else return
            event.accepted = true
        }

        // drag the window by any free spot above the keypad
        WindowDragArea {
            window: win
            zoomOnDoubleClick: false   // fixed size
            width: parent.width; height: win.keysTop
        }

        Rectangle {   // earlier calculations; a click takes the result
            visible: win.historyShown
            width: win.side; height: parent.height
            topLeftRadius: Tokens.windowRadius; bottomLeftRadius: Tokens.windowRadius
            color: Tokens.calculatorToolButton
            WindowDragArea { window: win; zoomOnDoubleClick: false; width: parent.width; height: Tokens.calculatorHistoryTop }
            Text {
                visible: calc.history.length === 0
                anchors.centerIn: parent
                text: qsTr("No History")
                font: Tokens.bodyFont
                color: Tokens.labelTertiary
            }
            ListView {
                objectName: "history"
                y: Tokens.calculatorHistoryTop
                width: parent.width
                height: parent.height - y - clearButton.height - 2 * Tokens.calculatorKeyGap
                clip: true
                boundsBehavior: Flickable.StopAtBounds
                model: calc.history
                delegate: Item {
                    id: past
                    required property var modelData
                    required property int index
                    width: ListView.view.width; height: Tokens.calculatorHistoryRow
                    Rectangle {
                        visible: hover.hovered
                        anchors.fill: parent; anchors.leftMargin: Tokens.calculatorKeyGap; anchors.rightMargin: Tokens.calculatorKeyGap
                        radius: Tokens.menuHighlightRadius
                        color: Tokens.calculatorKeyPressed
                    }
                    Text {
                        x: Tokens.calculatorDisplayInset; y: 5; width: parent.width - 2 * x
                        horizontalAlignment: Text.AlignRight
                        elide: Text.ElideLeft
                        text: past.modelData.expression
                        font: Tokens.subheadlineStyleFont; color: Tokens.labelSecondary
                    }
                    Text {
                        x: Tokens.calculatorDisplayInset; y: 20; width: parent.width - 2 * x
                        horizontalAlignment: Text.AlignRight
                        elide: Text.ElideLeft
                        text: past.modelData.result
                        font: Tokens.title3StyleFont; color: Tokens.calculatorDisplayText
                    }
                    HoverHandler { id: hover }
                    TapHandler { onTapped: calc.useResult(past.index) }
                }
            }
            Text {
                id: clearButton
                x: Tokens.calculatorDisplayInset
                anchors.bottom: parent.bottom; anchors.bottomMargin: Tokens.calculatorKeyBottom
                text: qsTr("Clear")
                font: Tokens.bodyFont
                color: calc.history.length ? Tokens.labelPrimary : Tokens.labelTertiary
                TapHandler { enabled: calc.history.length > 0; onTapped: calc.clearHistory() }
            }
        }

        TrafficLights {
            x: Tokens.calculatorTrafficCenter - Tokens.trafficLightFirstCenterX
            y: Tokens.calculatorTrafficCenter - Tokens.trafficLightDiameter / 2
            active: win.active
            zoomEnabled: false
            onCloseClicked: win.close()
            onMinimizeClicked: win.showMinimized()
        }
        ToolButton {
            x: (win.historyShown ? win.side - Tokens.calculatorModeButtonRightCenter : Tokens.calculatorSidebarButtonCenterX) - width / 2
            onClicked: win.historyShown = !win.historyShown
            y: Tokens.calculatorTrafficCenter - height / 2
            symbol: "sidebar.left"
            symbolSize: Tokens.calculatorToolGlyphSize
        }
        ToolButton {
            id: modeButton
            x: parent.width - Tokens.calculatorModeButtonRightCenter - width / 2
            y: Tokens.calculatorTrafficCenter - height / 2
            symbol: "calculator"
            symbolSize: Tokens.calculatorToolGlyphSize
            onClicked: modeMenu.visible ? modeMenu.close() : modeMenu.openAt(modeButton)
        }

        Text {
            id: display
            anchors.right: parent.right
            anchors.rightMargin: Tokens.calculatorDisplayInset
            width: parent.width - win.side - 2 * Tokens.calculatorDisplayInset
            height: Tokens.calculatorDisplayFontSize * 1.25
            y: win.keysTop - Tokens.calculatorDisplayBaselineGap - height
            horizontalAlignment: Text.AlignRight
            verticalAlignment: Text.AlignBottom
            text: calc.display
            color: Tokens.calculatorDisplayText
            font.family: Tokens.fontFamilyDisplay
            font.pixelSize: Tokens.calculatorDisplayFontSize
            font.weight: Tokens.calculatorDisplayFontWeight
            font.features: { "tnum": 1 }
            fontSizeMode: Text.HorizontalFit
            minimumPixelSize: Tokens.calculatorDisplayMinFontSize
            elide: Text.ElideNone
            maximumLineCount: 1
        }

        Repeater {
            id: keypad
            model: win.keys
            delegate: CalcKey {
                required property var modelData
                required property int index
                x: win.side + Tokens.calculatorKeySide + (index % 4) * (Tokens.calculatorKeySize + Tokens.calculatorKeyGap)
                y: win.keysTop + Math.floor(index / 4) * (Tokens.calculatorKeySize + Tokens.calculatorKeyGap)
                glyph: modelData.g === "del" && !calc.canBackspace ? "AC" : modelData.g
                kind: modelData.k
                selected: kind === 2 && calc.activeOperator === modelData.g
                onActivated: win.press(modelData.g)
            }
        }

        // 1 pt inner highlight (dark) / hairline (light) round the window, as on every Golden Gate window
        Rectangle {
            anchors.fill: parent
            radius: Tokens.windowRadius
            color: "transparent"
            border.width: 1
            border.color: Tokens.dark ? Tokens.windowHighlight : Tokens.windowOutline
        }
    }

    ModeMenu {
        id: modeMenu
        transientParent: win
    }
}
