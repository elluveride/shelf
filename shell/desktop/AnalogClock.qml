import QtQuick
import ShelfKit

// An analog dial (World Clock): ticks, optional numerals, hour/minute/second hands and an optional label inside the
// dial (the small widget's city code). Size = width; the caller passes the time (another zone's) and the colours.
Item {
    id: dial
    property int hours: 0
    property int minutes: 0
    property int seconds: 0
    property color faceColor: Tokens.widgetClockDayFace
    property color inkColor: Tokens.widgetClockDayInk
    property color secondColor: Tokens.widgetClockSecond
    property color rimColor: Tokens.widgetClockDialRim
    property bool numerals: width >= Tokens.widgetsWorldClockMediumFace
    property bool secondHand: true
    property string label: ""
    property bool live: false           // at rest on the desktop: ClockHands draws the hands of `zone`
    property string zone: ""
    readonly property bool handsShown: hands.shown
    height: width
    readonly property real r: width / 2

    Rectangle { anchors.fill: parent; radius: width / 2; color: dial.faceColor; border.width: 1; border.color: dial.rimColor }
    Repeater {   // ticks: 12 hour marks, minute marks only on bigger dials
        model: dial.numerals ? 60 : 12
        Rectangle {
            required property int index
            readonly property bool hour: !dial.numerals || index % 5 === 0
            width: hour ? Math.max(1, dial.r * 0.03) : Math.max(0.5, dial.r * 0.015)
            height: hour ? dial.r * 0.1 : dial.r * 0.05
            color: dial.inkColor
            opacity: hour ? 0.9 : 0.4
            x: dial.r - width / 2; y: dial.r * 0.05
            transform: Rotation { origin.x: width / 2; origin.y: dial.r - dial.r * 0.05; angle: index * (dial.numerals ? 6 : 30) }
        }
    }
    Repeater {
        model: dial.numerals ? 12 : 0
        Text {
            required property int index
            readonly property real a: (index + 1) * Math.PI / 6
            text: index + 1
            font.family: Tokens.fontFamilyRounded
            font.pixelSize: Math.max(7, Math.round(dial.r * 0.2))
            font.weight: Font.DemiBold
            color: dial.inkColor
            x: dial.r + Math.sin(a) * dial.r * 0.7 - width / 2
            y: dial.r - Math.cos(a) * dial.r * 0.7 - height / 2
        }
    }
    Text {   // city code inside the dial (macOS small World Clock)
        visible: dial.label !== ""
        anchors.horizontalCenter: parent.horizontalCenter
        y: dial.width * Tokens.widgetsWorldClockCodeY
        text: dial.label
        font.family: Tokens.fontFamilyRounded
        font.pixelSize: Math.max(8, Math.round(dial.r * 0.17))
        font.weight: Font.DemiBold
        color: dial.inkColor
        opacity: 0.8
    }
    ClockHands {
        id: hands
        anchors.fill: parent
        live: dial.live && dial.secondHand   // without a second hand the scene changes once a minute
        zone: dial.zone
        inkColor: dial.inkColor; secondColor: dial.secondColor
        hourWidth: hourHand.width; minuteWidth: minuteHand.width; capSize: cap.width
    }
    Item {
    visible: !hands.shown
    // Hands pivot on the dial centre. (Inside a transform, a bare `width` is the dial's, not the hand's: qualify.)
    Rectangle {   // hour hand
        id: hourHand
        width: Math.max(2, dial.r * 0.06); height: dial.r * 0.55; radius: width / 2
        color: dial.inkColor
        x: dial.r - width / 2; y: dial.r - height + width / 2
        transform: Rotation { origin.x: hourHand.width / 2; origin.y: hourHand.height - hourHand.width / 2
                              angle: (dial.hours % 12 + dial.minutes / 60) * 30 }
    }
    Rectangle {   // minute hand
        id: minuteHand
        width: Math.max(1.5, dial.r * 0.04); height: dial.r * 0.82; radius: width / 2
        color: dial.inkColor
        x: dial.r - width / 2; y: dial.r - height + width / 2
        transform: Rotation { origin.x: minuteHand.width / 2; origin.y: minuteHand.height - minuteHand.width / 2
                              angle: (dial.minutes + dial.seconds / 60) * 6 }
    }
    Rectangle {   // second hand, with a short tail past the centre
        id: secondHand
        visible: dial.secondHand
        width: 1; height: dial.r * 0.9; radius: 0.5
        color: dial.secondColor
        x: dial.r - width / 2; y: dial.r - height + dial.r * 0.12
        transform: Rotation { origin.x: secondHand.width / 2; origin.y: secondHand.height - dial.r * 0.12; angle: dial.seconds * 6 }
    }
    Rectangle {
        id: cap
        width: Math.max(3, dial.r * 0.09); height: width; radius: width / 2
        color: dial.secondHand ? dial.secondColor : dial.inkColor
        x: dial.r - width / 2; y: dial.r - height / 2
    }
    }
}
