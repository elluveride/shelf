import QtQuick
import ShelfKit

// One round keypad key: digit (dark grey), function (light grey), operator (orange) or one of the darker keys on the left. Golden Gate keys are glass
// discs: a flat body with bright specular arcs at the top and bottom poles (no side rim), measured as keyRimStops.
// A selected operator (waiting for its right operand) inverts to a white disc with an orange glyph.
Item {
    id: key
    property string glyph
    property int kind: 0          // 0 digit, 1 function, 2 operator, 3 scientific and programmer keys
    property string label         // rich text; else the glyph itself
    readonly property var spoken: ({ "+": qsTr("plus"), "-": qsTr("minus"), "*": qsTr("times"), "/": qsTr("divided by"), "=": qsTr("equals"), "neg": qsTr("plus or minus"),
                                     "del": qsTr("delete"), "AC": qsTr("all clear"), "C": qsTr("clear"), "%": qsTr("percent"), ".": qsTr("point") })
    readonly property string accessibleName: spoken[glyph] || label || glyph
    property int span: 1          // columns
    property bool usable: true    // 8 in octal isn't
    property bool selected: false
    signal activated()
    width: span * Tokens.calculatorKeySize + (span - 1) * Tokens.calculatorKeyGap
    opacity: usable ? 1 : Tokens.calculatorKeyOffAlpha
    height: Tokens.calculatorKeySize

    function flash() { flashing = true; flashTimer.restart() }
    function rimAt(i) {
        const c = Tokens.calculatorKeyRim
        return Qt.rgba(c.r, c.g, c.b, c.a * Tokens.calculatorKeyRimStops[i][1])
    }

    readonly property color fill: kind === 2 ? (selected ? Tokens.calculatorOperatorSelected : Tokens.calculatorOperatorKey)
                                  : kind === 1 ? Tokens.calculatorFunctionKey
                                  : kind === 3 ? (selected ? Tokens.calculatorOperatorSelected : Tokens.calculatorScientificKey) : Tokens.calculatorDigitKey
    readonly property color ink: kind === 2 ? (selected ? Tokens.calculatorOperatorKey : Tokens.calculatorOperatorGlyph)
                                 : kind === 3 && selected ? Tokens.calculatorBackgroundInk
                                 : kind === 1 ? Tokens.calculatorFunctionGlyph : Tokens.calculatorKeyGlyph

    Rectangle {
        id: disc
        anchors.fill: parent
        radius: height / 2
        color: key.fill
        border.width: Tokens.dark ? 0 : 0.5
        border.color: Tokens.calculatorKeyStroke
        Behavior on color { MotionColorAnimation { duration: Tokens.calculatorPressFadeMs / 2 } }
    }
    Rectangle {   // specular arcs at the poles
        anchors.fill: parent
        radius: height / 2
        visible: !key.selected
        gradient: Gradient {
            GradientStop { position: Tokens.calculatorKeyRimStops[0][0]; color: key.rimAt(0) }
            GradientStop { position: Tokens.calculatorKeyRimStops[1][0]; color: key.rimAt(1) }
            GradientStop { position: Tokens.calculatorKeyRimStops[2][0]; color: key.rimAt(2) }
            GradientStop { position: Tokens.calculatorKeyRimStops[3][0]; color: key.rimAt(3) }
            GradientStop { position: Tokens.calculatorKeyRimStops[4][0]; color: key.rimAt(4) }
            GradientStop { position: Tokens.calculatorKeyRimStops[5][0]; color: key.rimAt(5) }
            GradientStop { position: Tokens.calculatorKeyRimStops[6][0]; color: key.rimAt(6) }
            GradientStop { position: Tokens.calculatorKeyRimStops[7][0]; color: key.rimAt(7) }
            GradientStop { position: Tokens.calculatorKeyRimStops[8][0]; color: key.rimAt(8) }
        }
    }
    Rectangle {   // pressed / flashed
        id: pressVeil
        anchors.fill: parent
        radius: height / 2
        color: Tokens.calculatorKeyPressed
        opacity: tap.pressed || key.flashing ? 1 : 0
        Behavior on opacity { MotionAnimation { duration: Tokens.calculatorPressFadeMs; curve: "easeOut" } }
    }
    property bool flashing: false
    Timer {
        id: flashTimer
        interval: Tokens.calculatorPressFadeMs / 2
        onTriggered: key.flashing = false
    }

    KeyGlyph {
        anchors.centerIn: parent
        glyph: key.glyph
        label: key.label
        color: key.ink
    }

    TapHandler {
        id: tap
        enabled: key.usable
        gesturePolicy: TapHandler.ReleaseWithinBounds
        onTapped: key.activated()
    }
}
