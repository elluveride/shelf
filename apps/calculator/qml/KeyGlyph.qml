import QtQuick
import ShelfKit

// Key labels. Digits, ".", "%", "C" and "AC" are SF Pro Display text; the operators are drawn from measured bars
// (SF Symbols plus/minus/multiply/divide/equal geometry), "neg" is plus.forwardslash.minus and "del" delete.left.
Item {
    id: g
    property string glyph
    property string label   // rich text ("x<sup>2</sup>"), smaller than a digit
    property color color: "white"
    readonly property real s: Tokens.calculatorOperatorStroke
    readonly property real len: Tokens.calculatorPlusLength
    readonly property bool isText: label === "" && ["+", "-", "*", "/", "=", "neg", "del"].indexOf(glyph) < 0
    width: Tokens.calculatorKeySize
    height: Tokens.calculatorKeySize

    Text {
        anchors.centerIn: parent
        visible: g.isText
        text: g.glyph
        color: g.color
        font.family: Tokens.fontFamilyDisplay
        font.pixelSize: g.glyph === "AC" ? Math.round(Tokens.calculatorKeyFontSize * 0.86) : Tokens.calculatorKeyFontSize
        font.weight: Tokens.calculatorKeyFontWeight
    }

    Text {
        anchors.centerIn: parent
        visible: g.label !== ""
        textFormat: Text.RichText
        text: g.label
        color: g.color
        font.family: Tokens.fontFamilyDisplay
        font.pixelSize: g.label.replace(/<[^>]*>|&[lg]t;/g, "").length > 3 ? Tokens.calculatorWordFontSize : Tokens.calculatorLabelFontSize
    }

    // horizontal bar: minus, divide, plus, times
    Rectangle {
        visible: ["+", "-", "*", "/"].indexOf(g.glyph) >= 0
        anchors.centerIn: parent
        width: g.glyph === "*" ? Tokens.calculatorTimesLength : g.len
        height: g.s; radius: g.s / 2
        color: g.color
        rotation: g.glyph === "*" ? 45 : 0
        antialiasing: true
    }
    // vertical bar: plus, times
    Rectangle {
        visible: g.glyph === "+" || g.glyph === "*"
        anchors.centerIn: parent
        width: g.s; radius: g.s / 2
        height: g.glyph === "*" ? Tokens.calculatorTimesLength : g.len
        color: g.color
        rotation: g.glyph === "*" ? 45 : 0
        antialiasing: true
    }
    // divide dots
    Repeater {
        model: g.glyph === "/" ? [-1, 1] : []
        delegate: Rectangle {
            required property int modelData
            width: Tokens.calculatorDivideDot; height: width; radius: width / 2
            x: (g.width - width) / 2
            y: g.height / 2 + modelData * (Tokens.calculatorDivideDotGap + g.s / 2 + width / 2) - height / 2
            color: g.color
        }
    }
    // equals
    Repeater {
        model: g.glyph === "=" ? [-1, 1] : []
        delegate: Rectangle {
            required property int modelData
            width: Tokens.calculatorEqualsWidth; height: g.s; radius: g.s / 2
            x: (g.width - width) / 2
            y: g.height / 2 + modelData * Tokens.calculatorEqualsGap / 2 - height / 2
            color: g.color
        }
    }

    Canvas {
        id: canvas
        anchors.fill: parent
        visible: g.glyph === "neg" || g.glyph === "del"
        property color ink: g.color
        property string which: g.glyph
        onInkChanged: requestPaint()
        onWhichChanged: requestPaint()
        onPaint: {
            const ctx = getContext("2d")
            ctx.reset()
            if (!visible)
                return
            ctx.strokeStyle = ink
            ctx.fillStyle = ink
            ctx.lineCap = "round"
            ctx.lineJoin = "round"
            ctx.lineWidth = g.s
            const cx = width / 2, cy = height / 2
            if (which === "neg") {
                const z = Tokens.calculatorPlusMinusSize, h = z / 2, a = z * 0.17   // small +, slash, small -
                ctx.beginPath()
                ctx.moveTo(cx - h, cy - h + a); ctx.lineTo(cx - h + 2 * a, cy - h + a)
                ctx.moveTo(cx - h + a, cy - h); ctx.lineTo(cx - h + a, cy - h + 2 * a)
                ctx.moveTo(cx + h * 0.42, cy - h); ctx.lineTo(cx - h * 0.42, cy + h)
                ctx.moveTo(cx + h - 2 * a, cy + h - a); ctx.lineTo(cx + h, cy + h - a)
                ctx.stroke()
            } else {
                const w = Tokens.calculatorDeleteWidth, hh = Tokens.calculatorDeleteHeight
                const l = cx - w / 2, r = cx + w / 2, t = cy - hh / 2, b = cy + hh / 2, tip = w * 0.3, rad = hh * 0.2
                ctx.beginPath()
                ctx.moveTo(l, cy)
                ctx.lineTo(l + tip, t)
                ctx.lineTo(r - rad, t)
                ctx.arcTo(r, t, r, t + rad, rad)
                ctx.lineTo(r, b - rad)
                ctx.arcTo(r, b, r - rad, b, rad)
                ctx.lineTo(l + tip, b)
                ctx.closePath()
                ctx.stroke()
                const xc = (l + tip + r) / 2 + w * 0.02, k = hh * 0.2
                ctx.beginPath()
                ctx.moveTo(xc - k, cy - k); ctx.lineTo(xc + k, cy + k)
                ctx.moveTo(xc - k, cy + k); ctx.lineTo(xc + k, cy - k)
                ctx.stroke()
            }
        }
    }
}
