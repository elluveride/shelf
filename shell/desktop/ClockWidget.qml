import QtQuick
import QtQuick.Window
import ShelfKit
import ShelfShell

// Clock widget: an analog face showing local time. medium adds the time zone, digital time and date.
Item {
    id: clk
    property string size: "small"
    property QtObject look   // WidgetCard's colours
    property date now: new Date()
    property bool live: false        // at rest on the desktop: ClockHands draws the hands
    // dimmed desktop widgets are monochrome: a faint face and white hands, like the rest of the tinted glass
    readonly property color faceColor: look.dimmed ? Tokens.widgetDimRingTrack : Tokens.widgetClockFace
    readonly property color handColor: look.dimmed ? look.ink : Tokens.widgetClockInk
    readonly property color secondColor: look.dimmed ? look.ink : Tokens.widgetClockSecond
    Timer { interval: 1000; running: clk.Window.visibility !== Window.Hidden && !hands.shown; repeat: true; triggeredOnStart: true; onTriggered: clk.now = new Date() }

    Item {
        id: face
        width: Math.min(clk.height, clk.size === "medium" ? clk.width / 2 : clk.width)
        height: width
        anchors.verticalCenter: parent.verticalCenter
        x: clk.size === "medium" ? 0 : (clk.width - width) / 2
        readonly property real r: width / 2
        Rectangle { anchors.fill: parent; radius: width / 2; color: clk.faceColor }
        Repeater {   // minute ticks
            model: 60
            Rectangle {
                required property int index
                readonly property bool hour: index % 5 === 0
                width: hour ? 1.5 : 0.75; height: hour ? face.r * 0.09 : face.r * 0.05
                color: clk.handColor
                opacity: hour ? 0.9 : 0.45
                x: face.r - width / 2; y: face.r * 0.04
                transform: Rotation { origin.x: width / 2; origin.y: face.r - face.r * 0.04; angle: index * 6 }
            }
        }
        Repeater {   // hour numerals
            model: 12
            Text {
                required property int index
                readonly property real a: (index + 1) * Math.PI / 6
                text: index + 1
                font.family: Tokens.fontFamilyRounded
                font.pixelSize: Math.max(8, Math.round(face.r * 0.2))
                font.weight: Font.DemiBold
                color: clk.handColor
                x: face.r + Math.sin(a) * face.r * 0.7 - width / 2
                y: face.r - Math.cos(a) * face.r * 0.7 - height / 2
            }
        }
        ClockHands {
            id: hands
            anchors.fill: parent
            live: clk.live
            inkColor: clk.handColor; secondColor: clk.secondColor
        }
        Item {
        visible: !hands.shown
        Rectangle {   // hour hand
            width: 3.5; height: face.r * 0.55; radius: width / 2
            color: clk.handColor
            x: face.r - width / 2; y: face.r - height + width / 2
            transform: Rotation { origin.x: 1.75; origin.y: face.r * 0.55 - 1.75
                                  angle: (clk.now.getHours() % 12 + clk.now.getMinutes() / 60) * 30 }
        }
        Rectangle {   // minute hand
            width: 2.5; height: face.r * 0.82; radius: width / 2
            color: clk.handColor
            x: face.r - width / 2; y: face.r - height + width / 2
            transform: Rotation { origin.x: 1.25; origin.y: face.r * 0.82 - 1.25
                                  angle: (clk.now.getMinutes() + clk.now.getSeconds() / 60) * 6 }
        }
        Rectangle {   // second hand
            width: 1; height: face.r * 0.9; radius: 0.5
            color: clk.secondColor
            x: face.r - width / 2; y: face.r - height + face.r * 0.12
            transform: Rotation { origin.x: 0.5; origin.y: face.r * 0.9 - face.r * 0.12; angle: clk.now.getSeconds() * 6 }
        }
        Rectangle { width: 5; height: 5; radius: 2.5; color: clk.secondColor; x: face.r - 2.5; y: face.r - 2.5 }
        }
    }

    Column {   // medium: zone, digital time, date
        visible: clk.size === "medium"
        anchors { left: face.right; leftMargin: Tokens.widgetsPadding; right: parent.right; verticalCenter: parent.verticalCenter }
        spacing: 2
        Text { text: Qt.formatDateTime(MinuteClock.now, "t") || "Local"; font: Tokens.headlineStyleFont; color: clk.look.ink }
        Text {
            text: Qt.formatTime(MinuteClock.now, Qt.locale().timeFormat(Locale.ShortFormat))
            font: Tokens.widgetBigNumberFont
            color: clk.look.ink
        }
        Text { text: Qt.formatDate(MinuteClock.now, "dddd, MMMM d"); font: Tokens.caption1StyleEmphasizedFont; color: clk.look.inkSecondary }
    }
}
