import QtCore
import QtQuick
import QtQuick.Window
import ShelfKit
import ShelfCalculator
import "Keys.js" as Pads

// Calculator window (macOS 27 Golden Gate: Basic, Scientific, Programmer): no title bar, traffic lights over the display, a sidebar
// button and the mode button in the top band, then the keypad of round keys. Fixed size, like macOS.
Window {
    id: win
    property string mode: "basic"
    readonly property bool programmer: mode === "programmer"
    readonly property var eng: programmer ? prog : calc
    readonly property real pitch: Tokens.calculatorKeySize + Tokens.calculatorKeyGap
    readonly property int columns: programmer ? Tokens.calculatorProgrammerColumns : mode === "scientific" ? 4 + Tokens.calculatorScientificColumns : 4
    readonly property int keyRows: programmer ? Tokens.calculatorProgrammerRows : 5
    readonly property real bodyWidth: Tokens.calculatorWindowWidth + (columns - 4) * pitch
    readonly property bool converting: saved.convert && !programmer   // View > Convert: the display is two rows with units
    onConvertingChanged: Qt.callLater(fit)
    readonly property real bodyHeight: Tokens.calculatorWindowHeight + (converting ? Tokens.calculatorConvertExtra : 0) + (keyRows - 5) * pitch + (programmer ? Tokens.calculatorProgrammerPanel : 0)
    width: Tokens.calculatorWindowWidth
    property bool historyShown: false
    readonly property real side: historyShown ? Tokens.calculatorHistoryWidth : 0
    height: Tokens.calculatorWindowHeight
    minimumWidth: bodyWidth + side; maximumWidth: minimumWidth
    minimumHeight: bodyHeight; maximumHeight: bodyHeight
    onSideChanged: Qt.callLater(fit)   // once both limits have moved
    onModeChanged: Qt.callLater(fit)
    function fit() { width = minimumWidth; height = minimumHeight }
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
    Binding { target: Tokens; property: "highlightName"; value: ShellSettings.highlightColor }

    CalcEngine {
        id: calc
        groupSeparator: localeGroup
        decimalPoint: localeDecimal
    }
    ProgEngine { id: prog; groupSeparator: localeGroup }
    Converter {
        id: conv
        engine: calc
        onChanged: if (win.converting) { saved.convertFrom = from; saved.convertTo = to }
    }
    function toggleConvert() {
        if (programmer) return
        if (!saved.convert) conv.restore(saved.convertFrom, saved.convertTo)
        else conv.row = 0
        saved.convert = !saved.convert
    }
    Settings {
        id: saved
        property string mode: "basic"
        property bool degrees: true
        property int base: 10
        property bool unicode: false
        property bool convert: false
        property string convertFrom: "mi"
        property string convertTo: "km"
    }
    Component.onCompleted: {
        calc.degrees = saved.degrees
        prog.base = saved.base
        prog.unicode = saved.unicode
        setMode(initialMode || saved.mode)
        if (saved.convert) conv.restore(saved.convertFrom, saved.convertTo)
        fit()
        if (initialInput) eng.input(initialInput)
    }
    // The number goes along when the other calculator can hold it; coming back from Programmer without having changed
    // anything leaves what was there (12.5 is still 12.5).
    property string handed: ""
    function setMode(m) {
        if (m === mode || !Pads.pads[m]) return
        const was = programmer
        second = false
        calc.scientific = m === "scientific"
        if (m === "programmer") { prog.takeValue(calc.wholeValue()); handed = prog.wholeValue() }
        else if (was && prog.wholeValue() !== handed) calc.takeValue(prog.wholeValue())
        mode = m
        if (!initialMode) saved.mode = m
    }
    property bool second: false   // the 2nd key

    readonly property real keysTop: height - Tokens.calculatorKeyBottom - keyRows * pitch + Tokens.calculatorKeyGap
    readonly property real panelTop: keysTop - (programmer ? Tokens.calculatorProgrammerPanel : 0)
    readonly property var keys: Pads.pads[mode]

    function press(g) {
        if (g === "del") eng.deleteOrClear()
        else if (g === "C" && !programmer || g === "clear") eng.clearEntry()
        else if (g === "=") eng.equals()
        else if (g === "neg") eng.negate()
        else if (programmer) {
            if (/^[0-9A-F]+$/.test(g)) prog.digit(g)
            else if (["+", "-", "*", "/", "and", "or", "xor", "nor", "shl", "shr"].indexOf(g) >= 0) prog.op(g)
            else prog.fn(g)
        }
        else if (/^[0-9]$/.test(g)) calc.digit(Number(g))
        else if (g === ".") calc.point()
        else if (g === "%") calc.percent()
        else if (g === "(") calc.openParen()
        else if (g === ")") calc.closeParen()
        else if (g === "2nd") second = !second
        else if (g === "angle") calc.degrees = saved.degrees = !calc.degrees
        else if (g === "ee") calc.ee()
        else if (g === "mc") calc.memoryClear()
        else if (g === "m+") calc.memoryAdd()
        else if (g === "m-") calc.memorySubtract()
        else if (g === "mr") calc.memoryRecall()
        else if (["+", "-", "*", "/", "^", "root", "logy", "ypow"].indexOf(g) >= 0) calc.op(g)
        else calc.fn(g)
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
    Shortcut { sequences: ["Meta+C", StandardKey.Copy]; onActivated: win.eng.copyToClipboard() }
    Shortcut { sequences: ["Meta+V", StandardKey.Paste]; onActivated: win.eng.pasteFromClipboard() }
    Shortcut { sequences: ["Meta+1", "Ctrl+1"]; onActivated: win.setMode("basic") }
    Shortcut { sequences: ["Meta+2", "Ctrl+2"]; onActivated: win.setMode("scientific") }
    Shortcut { sequences: ["Meta+3", "Ctrl+3"]; onActivated: win.setMode("programmer") }
    Shortcut { sequences: ["Ctrl+Alt+C"]; onActivated: win.toggleConvert() }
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
            else if (event.key === Qt.Key_Escape) { win.eng.escape(); win.flash(win.programmer ? "clear" : win.eng.canBackspace ? "C" : "del") }
            else if (event.key === Qt.Key_Backspace || event.key === Qt.Key_Delete) { win.eng.backspace(); win.flash("del") }
            else if (win.programmer && Pads.typed.programmer[t.toUpperCase()]) win.pressFromKeyboard(Pads.typed.programmer[t.toUpperCase()])
            else if (win.programmer && prog.base === 16 && /^[a-fA-F]$/.test(t)) win.pressFromKeyboard(t.toUpperCase())
            else if (win.mode === "scientific" && Pads.typed.scientific[t]) win.pressFromKeyboard(Pads.typed.scientific[t])
            else if (t.length === 1 && t >= "0" && t <= "9") win.pressFromKeyboard(t)
            else if (win.programmer && (t === "." || t === "," || t === "%")) return   // whole numbers
            else if (t === "." || t === ",") win.pressFromKeyboard(".")
            else if (t === "+" || t === "-" || t === "*" || t === "/") win.pressFromKeyboard(t)
            else if (t === "x" || t === "X" || t === "\u00d7") win.pressFromKeyboard("*")
            else if (t === "\u00f7") win.pressFromKeyboard("/")
            else if (t === "%") win.pressFromKeyboard("%")
            else if ((event.modifiers & Qt.AltModifier) && event.key === Qt.Key_Minus) win.pressFromKeyboard("neg")
            else if (t === "c" || t === "C") win.pressFromKeyboard(win.programmer ? "clear" : "C")
            else return
            event.accepted = true
        }

        // drag the window by any free spot above the keypad
        WindowDragArea {
            window: win
            zoomOnDoubleClick: false   // fixed size
            width: parent.width; height: win.panelTop
        }

        Rectangle {   // earlier calculations; a click takes the result
            visible: win.historyShown
            width: win.side; height: parent.height
            topLeftRadius: Tokens.windowRadius; bottomLeftRadius: Tokens.windowRadius
            color: Tokens.calculatorToolButton
            WindowDragArea { window: win; zoomOnDoubleClick: false; width: parent.width; height: Tokens.calculatorHistoryTop }
            Text {
                visible: win.eng.history.length === 0
                anchors.centerIn: parent
                text: qsTr("No History")
                font: Tokens.bodyFont
                color: Tokens.labelTertiary
            }
            ListView {
                id: scrolled
                Scroller { of: scrolled }
                objectName: "history"
                y: Tokens.calculatorHistoryTop
                width: parent.width
                height: parent.height - y - clearButton.height - 2 * Tokens.calculatorKeyGap
                clip: true
                boundsBehavior: Flickable.StopAtBounds
                model: win.eng.history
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
                    TapHandler { onTapped: win.eng.useResult(past.index) }
                }
            }
            Text {
                id: clearButton
                x: Tokens.calculatorDisplayInset
                anchors.bottom: parent.bottom; anchors.bottomMargin: Tokens.calculatorKeyBottom
                text: qsTr("Clear")
                font: Tokens.bodyFont
                color: win.eng.history.length ? Tokens.labelPrimary : Tokens.labelTertiary
                TapHandler { enabled: win.eng.history.length > 0; onTapped: win.eng.clearHistory() }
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
            accessibleName: qsTr("History")
            symbolSize: Tokens.calculatorToolGlyphSize
        }
        ToolButton {
            id: modeButton
            x: parent.width - Tokens.calculatorModeButtonRightCenter - width / 2
            y: Tokens.calculatorTrafficCenter - height / 2
            symbol: "calculator"
            accessibleName: qsTr("Mode")
            symbolSize: Tokens.calculatorToolGlyphSize
            onClicked: modeMenu.visible ? modeMenu.close() : modeMenu.openAt(modeButton)
        }

        Text {
            id: display
            visible: !win.converting
            anchors.right: parent.right
            anchors.rightMargin: Tokens.calculatorDisplayInset
            width: parent.width - win.side - 2 * Tokens.calculatorDisplayInset
            height: Tokens.calculatorDisplayFontSize * 1.25
            y: win.panelTop - Tokens.calculatorDisplayBaselineGap - height
            horizontalAlignment: Text.AlignRight
            verticalAlignment: Text.AlignBottom
            text: win.eng.display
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

        ConvertRows {
            id: convertRows
            visible: win.converting
            converter: conv
            anchors.right: parent.right; anchors.rightMargin: Tokens.calculatorDisplayInset
            width: display.width
            y: win.panelTop - Tokens.calculatorConvertBottom - height
        }
        Row {   // where the exchange rates are from, or why there are none
            objectName: "rates"
            visible: win.converting && conv.status !== ""
            anchors { left: convertRows.left; bottom: convertRows.top }
            spacing: Tokens.calculatorKeyGap
            Text { objectName: "ratesText"; text: conv.status; font: Tokens.subheadlineStyleFont; color: Tokens.labelSecondary }
            Text {
                visible: conv.rates === "offline"
                text: qsTr("Try Again")
                font: Tokens.subheadlineStyleFont; color: Tokens.accent
                Accessible.role: Accessible.Button
                Accessible.name: text
                Accessible.onPressAction: conv.refresh()
                TapHandler { onTapped: conv.refresh() }
            }
        }

        Text {   // what is being worked out
            objectName: "expression"
            anchors { right: display.right; bottom: win.converting ? convertRows.top : display.top; bottomMargin: win.converting ? 0 : Tokens.calculatorExpressionGap }
            visible: win.mode !== "basic"
            width: Math.min(implicitWidth, display.width - status.width)
            elide: Text.ElideLeft
            text: win.eng.expression
            font: Tokens.subheadlineStyleFont; color: Tokens.labelSecondary
        }
        Text {
            id: status
            objectName: "status"
            anchors { left: display.left; bottom: display.bottom; bottomMargin: Tokens.calculatorDisplayBaselineGap }
            visible: win.mode === "scientific" && !win.converting
            text: [calc.degrees ? "" : qsTr("Rad"), calc.hasMemory ? "M" : "", "(".repeat(calc.openParens)].filter((s) => s !== "").join("  ")
            font: Tokens.subheadlineStyleFont; color: Tokens.labelSecondary
        }

        Item {   // Programmer: characters, base, bits
            visible: win.programmer
            x: win.side + Tokens.calculatorKeySide; y: win.panelTop
            width: win.bodyWidth - 2 * Tokens.calculatorKeySide; height: Tokens.calculatorProgrammerPanel
            Picker {
                objectName: "encoding"
                y: Tokens.calculatorBasePickerTop
                labels: ["ASCII", "Unicode"]
                current: prog.unicode ? 1 : 0
                onPicked: (i) => { prog.unicode = saved.unicode = i === 1 }
            }
            Text {   // the value as text
                objectName: "character"
                anchors.centerIn: parent
                anchors.verticalCenterOffset: Tokens.calculatorBasePickerTop + (Tokens.calculatorBasePickerHeight - parent.height) / 2
                width: parent.width - 2 * Tokens.calculatorBasePickerWidth
                horizontalAlignment: Text.AlignHCenter
                elide: Text.ElideRight
                textFormat: Text.PlainText
                text: prog.character
                font: Tokens.bodyFont; color: Tokens.calculatorDisplayText
            }
            Picker {
                objectName: "base"
                anchors.right: parent.right
                y: Tokens.calculatorBasePickerTop
                labels: ["8", "10", "16"]
                current: prog.base === 8 ? 0 : prog.base === 10 ? 1 : 2
                onPicked: (i) => { prog.base = saved.base = [8, 10, 16][i] }
            }
            BitView {
                y: Tokens.calculatorBitsTop
                width: parent.width
                bits: prog.bits
                onToggled: (b) => prog.toggleBit(b)
            }
        }

        Repeater {
            id: keypad
            model: win.keys
            delegate: CalcKey {
                required property var modelData
                required property int index
                x: win.side + Tokens.calculatorKeySide + modelData.c * win.pitch
                y: win.keysTop + modelData.r * win.pitch
                readonly property string g: win.second ? modelData.g2 : modelData.g
                objectName: "key " + g
                readonly property string says: win.second ? modelData.t2 : modelData.t
                glyph: g === "del" && !win.eng.canBackspace ? "AC" : g === "clear" ? "C" : g
                label: g === "angle" ? (calc.degrees ? "Rad" : "Deg") : says === "" && g.length > 1 && ["del", "neg", "clear"].indexOf(g) < 0 ? g : says
                kind: modelData.k
                span: modelData.w
                usable: !win.programmer || !/^[0-9A-F]+$/.test(g) || (prog.base, prog.digitWorks(g))
                selected: (kind >= 2 && win.eng.activeOperator === g) || (g === "2nd" && win.second) || (g === "mr" && calc.hasMemory)
                onActivated: win.press(g)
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
        mode: win.mode
        converting: saved.convert
        onPicked: (m) => win.setMode(m)
        onConvertToggled: win.toggleConvert()
        transientParent: win
    }
}
