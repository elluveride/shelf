import QtQuick
import QtQuick.Effects

// Golden Gate login / lock layout (IDEA.md 5.9), shared by the SDDM theme and the kscreenlocker LookAndFeel package.
// Deliberately self-contained (QtQuick + QtQuick.Effects only, no ShelfKit): a broken Shelf build must never stop the
// owner from logging in or unlocking. Layout: blurred wallpaper; date + large clock top-centre; avatar, name and a
// glass password pill bottom-centre; Caps Lock glyph in the pill; optional user row and Sleep/Restart/Shut Down.
Item {
    id: root
    clip: true
    // inputs
    property url wallpaper
    property var users: []            // [{ name, realName, icon }] (login: more than one shows the switcher row)
    property int currentUser: 0
    property bool capsLock: false
    property bool busy: false
    property string message: ""       // e.g. PAM prompt / error text under the pill
    property bool showPower: false    // login screen only
    property bool canSuspend: true
    property bool canReboot: true
    property bool canPowerOff: true
    property bool revealed: true      // lock: false until a key/mouse press (macOS shows only the clock first)
    // outputs
    signal submitted(string password)
    signal userChosen(int index)
    signal sleepRequested()
    signal restartRequested()
    signal shutdownRequested()

    readonly property string family: Qt.fontFamilies().indexOf("SF Pro Display") >= 0 ? "SF Pro Display" : "sans-serif"
    readonly property string textFamily: Qt.fontFamilies().indexOf("SF Pro Text") >= 0 ? "SF Pro Text"
                                         : Qt.fontFamilies().indexOf("SF Pro") >= 0 ? "SF Pro" : "sans-serif"
    readonly property var user: users.length ? users[Math.min(currentUser, users.length - 1)] : ({ name: "", realName: "" })

    function failed() { shake.restart(); field.text = ""; field.forceActiveFocus() }
    function focusField() { field.forceActiveFocus() }

    // -- wallpaper: blurred, slightly darkened (macOS lock: strong blur, ~0.9 brightness) --
    Rectangle {
        anchors.fill: parent
        gradient: Gradient {   // shown when no wallpaper is readable (SDDM runs as its own user)
            GradientStop { position: 0; color: "#4b3d6b" }
            GradientStop { position: 0.55; color: "#b07a5a" }
            GradientStop { position: 1; color: "#2c2c46" }
        }
    }
    Image {   // overscanned so the blur never samples past the edge (no dark vignette)
        id: wp
        anchors { fill: parent; margins: -72 }
        source: root.wallpaper
        fillMode: Image.PreserveAspectCrop
        asynchronous: true
        sourceSize: Qt.size(Math.max(1, width / 2), Math.max(1, height / 2))   // it gets blurred anyway
        visible: false
    }
    MultiEffect {
        anchors.fill: wp
        source: wp
        visible: wp.status === Image.Ready
        blurEnabled: true
        blurMax: 64
        blur: root.revealed ? 1.0 : 0.55
        brightness: -0.06
        saturation: 0.15
        Behavior on blur { NumberAnimation { duration: 300; easing.type: Easing.OutCubic } }
    }

    // -- date + clock --
    Column {
        id: clock
        anchors.horizontalCenter: parent.horizontalCenter
        y: parent.height * 0.075
        spacing: -4
        property date now: new Date()
        Timer { interval: 1000; running: true; repeat: true; onTriggered: clock.now = new Date() }
        Text {
            anchors.horizontalCenter: parent.horizontalCenter
            text: Qt.formatDate(clock.now, "dddd, MMMM d")
            font { family: root.family; pixelSize: Math.round(root.height * 0.026); weight: Font.DemiBold }
            color: Qt.rgba(1, 1, 1, 0.88)
        }
        Text {
            anchors.horizontalCenter: parent.horizontalCenter
            // 12-hour clock without AM/PM, as on macOS
            text: { const h = clock.now.getHours() % 12 || 12; return h + ":" + ("0" + clock.now.getMinutes()).slice(-2) }
            font { family: root.family; pixelSize: Math.round(root.height * 0.125); weight: Font.Bold }
            color: Qt.rgba(1, 1, 1, 0.82)
        }
    }

    // -- user row (login with several users): avatars across the bottom, the chosen one moves to the pill --
    Row {
        id: userRow
        visible: root.showPower && root.users.length > 1
        anchors { horizontalCenter: parent.horizontalCenter; bottom: who.top; bottomMargin: 28 }
        spacing: 26
        Repeater {
            model: userRow.visible ? root.users : []
            delegate: Column {
                required property var modelData
                required property int index
                spacing: 6
                opacity: index === root.currentUser ? 1 : 0.6
                Avatar { size: 44; icon: modelData.icon || ""; label: modelData.realName || modelData.name
                         anchors.horizontalCenter: parent.horizontalCenter }
                Text { text: modelData.realName || modelData.name; color: "white"
                       font { family: root.textFamily; pixelSize: 12 } anchors.horizontalCenter: parent.horizontalCenter }
                TapHandler { onTapped: root.userChosen(index) }
            }
        }
    }

    // -- avatar, name, password pill --
    Column {
        id: who
        anchors { horizontalCenter: parent.horizontalCenter; bottom: parent.bottom; bottomMargin: root.showPower ? 150 : 110 }
        spacing: 10
        opacity: root.revealed ? 1 : 0
        Behavior on opacity { NumberAnimation { duration: 200 } }

        Avatar { size: 64; icon: root.user.icon || ""; label: root.user.realName || root.user.name
                 anchors.horizontalCenter: parent.horizontalCenter }
        Text {
            anchors.horizontalCenter: parent.horizontalCenter
            text: root.user.realName || root.user.name
            font { family: root.textFamily; pixelSize: 15; weight: Font.DemiBold }
            color: "white"
        }
        Item {   // glass pill
            id: pillWrap
            anchors.horizontalCenter: parent.horizontalCenter
            width: 190; height: 30
            Rectangle {
                id: pill
                width: parent.width; height: parent.height
                radius: height / 2
                color: Qt.rgba(1, 1, 1, field.activeFocus ? 0.26 : 0.20)
                border.width: 1
                border.color: Qt.rgba(1, 1, 1, 0.34)
                SequentialAnimation on x {   // wrong password: macOS shake
                    id: shake
                    running: false
                    loops: 1
                    NumberAnimation { to: -12; duration: 50 }
                    NumberAnimation { to: 10; duration: 70 }
                    NumberAnimation { to: -7; duration: 70 }
                    NumberAnimation { to: 4; duration: 60 }
                    NumberAnimation { to: 0; duration: 50 }
                }
                TextInput {
                    id: field
                    anchors { left: parent.left; right: trail.left; leftMargin: 13; rightMargin: 4; verticalCenter: parent.verticalCenter }
                    echoMode: TextInput.Password
                    passwordCharacter: "\u2022"
                    font { family: root.textFamily; pixelSize: 13 }
                    color: "white"
                    selectionColor: Qt.rgba(1, 1, 1, 0.35)
                    clip: true
                    focus: true
                    enabled: !root.busy
                    onAccepted: if (text.length || root.message.length) root.submitted(text)
                    Text {
                        visible: !field.text.length
                        anchors.verticalCenter: parent.verticalCenter
                        text: "Enter Password"
                        font: field.font
                        color: Qt.rgba(1, 1, 1, 0.62)
                    }
                }
                Row {
                    id: trail
                    anchors { right: parent.right; rightMargin: 4; verticalCenter: parent.verticalCenter }
                    spacing: 4
                    Glyph { kind: "caps"; size: 14; visible: root.capsLock; anchors.verticalCenter: parent.verticalCenter }
                    Rectangle {   // → submit, appears once there's input
                        width: 22; height: 22; radius: 11
                        visible: field.text.length > 0
                        color: Qt.rgba(1, 1, 1, 0.28)
                        Glyph { anchors.centerIn: parent; kind: root.busy ? "busy" : "arrow"; size: 12 }
                        TapHandler { onTapped: root.submitted(field.text) }
                    }
                }
            }
        }
        Text {
            anchors.horizontalCenter: parent.horizontalCenter
            text: root.message
            visible: text.length > 0
            font { family: root.textFamily; pixelSize: 12 }
            color: Qt.rgba(1, 1, 1, 0.78)
        }
    }

    // -- power row (login only) --
    Row {
        visible: root.showPower
        anchors { horizontalCenter: parent.horizontalCenter; bottom: parent.bottom; bottomMargin: 34 }
        spacing: 40
        Repeater {
            model: [ { kind: "sleep", label: "Sleep", ok: root.canSuspend },
                     { kind: "restart", label: "Restart", ok: root.canReboot },
                     { kind: "power", label: "Shut Down", ok: root.canPowerOff } ]
            delegate: Column {
                required property var modelData
                visible: modelData.ok
                spacing: 6
                Rectangle {
                    anchors.horizontalCenter: parent.horizontalCenter
                    width: 38; height: 38; radius: 19
                    color: tap.pressed ? Qt.rgba(1, 1, 1, 0.38) : hov.hovered ? Qt.rgba(1, 1, 1, 0.28) : Qt.rgba(1, 1, 1, 0.18)
                    border.width: 1
                    border.color: Qt.rgba(1, 1, 1, 0.28)
                    Glyph { anchors.centerIn: parent; kind: modelData.kind; size: 18 }
                    HoverHandler { id: hov }
                    TapHandler {
                        id: tap
                        onTapped: modelData.kind === "sleep" ? root.sleepRequested()
                                : modelData.kind === "restart" ? root.restartRequested() : root.shutdownRequested()
                    }
                }
                Text { text: modelData.label; color: Qt.rgba(1, 1, 1, 0.85); anchors.horizontalCenter: parent.horizontalCenter
                       font { family: root.textFamily; pixelSize: 12 } }
            }
        }
    }

    // -- small pieces --
    component Avatar: Item {
        id: av
        property real size: 64
        property string icon
        property string label
        width: size; height: size
        Rectangle {
            id: disc
            anchors.fill: parent
            radius: width / 2
            gradient: Gradient {
                GradientStop { position: 0; color: "#a5a9b3" }
                GradientStop { position: 1; color: "#6c707b" }
            }
            Text {
                anchors.centerIn: parent
                visible: img.status !== Image.Ready
                text: av.label.split(/\s+/).filter(s => s.length).slice(0, 2).map(s => s[0].toUpperCase()).join("")
                font { family: root.family; pixelSize: av.size * 0.38; weight: Font.Medium }
                color: "white"
            }
        }
        Image {
            id: img
            anchors.fill: parent
            source: av.icon ? (av.icon.indexOf(":/") > 0 || av.icon[0] !== "/" ? av.icon : "file://" + av.icon) : ""
            sourceSize: Qt.size(av.size * 2, av.size * 2)
            fillMode: Image.PreserveAspectCrop
            visible: false
        }
        MultiEffect {   // round mask
            anchors.fill: parent
            source: img
            visible: img.status === Image.Ready
            maskEnabled: true
            maskSource: mask
        }
        Item {
            id: mask
            anchors.fill: parent
            layer.enabled: true
            visible: false
            Rectangle { anchors.fill: parent; radius: width / 2 }
        }
    }

    // Stand-in glyphs drawn with Canvas (SF Symbols can't ship; IDEA.md 4.1).
    component Glyph: Canvas {
        id: g
        property string kind
        property real size: 16
        width: size; height: size
        onKindChanged: requestPaint()
        RotationAnimation on rotation { running: g.kind === "busy"; from: 0; to: 360; loops: Animation.Infinite; duration: 900 }
        onPaint: {
            const c = getContext("2d"), s = size, m = s / 2
            c.reset()
            c.strokeStyle = "white"; c.fillStyle = "white"
            c.lineWidth = Math.max(1.4, s / 10); c.lineCap = "round"; c.lineJoin = "round"
            c.beginPath()
            if (kind === "arrow") {
                c.moveTo(s * 0.2, m); c.lineTo(s * 0.8, m); c.moveTo(s * 0.52, s * 0.25); c.lineTo(s * 0.8, m); c.lineTo(s * 0.52, s * 0.75)
                c.stroke()
            } else if (kind === "power") {
                c.arc(m, m * 1.08, s * 0.36, -Math.PI / 2 + 0.75, -Math.PI / 2 - 0.75 + 2 * Math.PI)
                c.moveTo(m, s * 0.1); c.lineTo(m, s * 0.5)
                c.stroke()
            } else if (kind === "restart") {
                c.arc(m, m, s * 0.36, -Math.PI / 2 + 0.5, -Math.PI / 2 + 2 * Math.PI - 0.1)
                c.stroke()
                c.beginPath()
                c.moveTo(m + s * 0.02, s * 0.02); c.lineTo(m + s * 0.2, s * 0.15); c.lineTo(m + s * 0.02, s * 0.28)
                c.closePath(); c.fill()
            } else if (kind === "sleep") {
                c.arc(m, m, s * 0.38, 0, 2 * Math.PI); c.fill()
                c.globalCompositeOperation = "destination-out"
                c.beginPath(); c.arc(m + s * 0.2, m - s * 0.16, s * 0.32, 0, 2 * Math.PI); c.fill()
                c.globalCompositeOperation = "source-over"
            } else if (kind === "caps") {
                c.moveTo(m, s * 0.1); c.lineTo(s * 0.88, s * 0.52); c.lineTo(s * 0.66, s * 0.52); c.lineTo(s * 0.66, s * 0.72)
                c.lineTo(s * 0.34, s * 0.72); c.lineTo(s * 0.34, s * 0.52); c.lineTo(s * 0.12, s * 0.52); c.closePath()
                c.moveTo(s * 0.34, s * 0.86); c.lineTo(s * 0.66, s * 0.86)
                c.stroke()
            } else if (kind === "busy") {
                c.arc(m, m, s * 0.38, 0, Math.PI * 1.4); c.stroke()
            }
        }
    }
}
