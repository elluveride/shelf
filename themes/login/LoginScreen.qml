import QtQuick
import QtQuick.Effects

// Golden Gate login / lock layout (IDEA.md 5.9), shared by the SDDM theme and the kscreenlocker LookAndFeel package.
// Deliberately self-contained (QtQuick + QtQuick.Effects only, no ShelfKit): a broken Shelf build must never stop the
// owner from logging in or unlocking. Layout: sharp, dimmed wallpaper; date + large clock top-centre; avatar, name and a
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
    property string notice: ""        // login screen: something to know before signing in, above the picture
    property var sessions: []         // names of the desktops, in the power button's menu when there are several
    property int currentSession: 0
    property bool showPower: false    // login screen only
    property bool canSuspend: true
    property bool canReboot: true
    property bool canPowerOff: true
    property bool revealed: true      // login: visible; lock: show the user cluster immediately (macOS)
    property bool largeClockVisible: true
    property string clockWeight: "light"
    property bool showLockScreenMessage: false
    property string lockScreenMessage: ""
    property string inputSource: ""   // top-right keyboard layout label, e.g. "U.S."
    property bool chosen: false       // login with several users: a user was picked from the list
    // outputs
    signal submitted(string password)
    signal activity()                 // a key went down in the password field
    signal userChosen(int index)
    signal sessionChosen(int index)
    signal sleepRequested()
    signal restartRequested()
    signal shutdownRequested()

    // Settings > Appearance > Font: the lock screen passes it on; the login screen, another user's program, has theme.conf.user's
    property string chosenFont: ""
    readonly property bool ownFont: chosenFont !== "" && Qt.fontFamilies().indexOf(chosenFont) >= 0
    readonly property string family: ownFont ? chosenFont : Qt.fontFamilies().indexOf("SF Pro Display") >= 0 ? "SF Pro Display" : Qt.fontFamilies().indexOf("Inter") >= 0 ? "Inter" : "sans-serif"
    readonly property string textFamily: ownFont ? chosenFont : Qt.fontFamilies().indexOf("SF Pro Text") >= 0 ? "SF Pro Text"
                                         : Qt.fontFamilies().indexOf("SF Pro") >= 0 ? "SF Pro" : Qt.fontFamilies().indexOf("Inter") >= 0 ? "Inter" : "sans-serif"
    readonly property int clockFontWeight: clockWeight === "regular" ? Font.Normal
        : clockWeight === "medium" ? Font.Medium
        : clockWeight === "semibold" ? Font.DemiBold
        : clockWeight === "bold" ? Font.Bold : Font.Light
    readonly property var user: users.length ? users[Math.min(currentUser, users.length - 1)] : ({ name: "", realName: "" })
    // Golden Gate login (ref 10): several users -> a list first; picking one shows the password field
    readonly property bool picking: showPower && users.length > 1 && !chosen

    // Motion: this file can't import ShelfKit, so these repeat design/tokens.json motion.* (tools/tests/test_motion.py
    // fails when they drift)
    readonly property int fadeMs: 200
    readonly property int controlMs: 160
    readonly property int springSettleMs: 370
    readonly property int shakeLegMs: 75
    readonly property var curveSpring: [0.23, 0.19, 0.21, 0.99, 1, 1]
    readonly property var curveEaseInOut: [0.42, 0, 0.58, 1, 1, 1]

    // -- the password field. It has the keyboard from the first frame on and is never disabled: whatever is typed goes
    //    through this one TextInput (dead keys and AltGr included), so nothing has to be handed on and no key gets lost.
    //    A password that was sent leaves the field at once, dots stand in for it; what is typed during the check, or while
    //    the field shakes, is the next try.
    property bool queueTries: false   // Return during a check sends too (the lock screen); if not, it waits for the answer
    property bool checking: false     // an answer is awaited
    property int sent: 0              // how many dots stand in
    property int queued: 0            // the same for a try sent during the check
    property bool ignoreHeldKey: false   // the key that ended the screen saver is still down: its repeats aren't typed
    function submit() {
        const n = field.text.length
        if (n === 0 && (checking || busy || message.length === 0))
            return
        if ((checking || busy) && !queueTries)
            return
        const password = field.text
        if (checking) queued = n
        else sent = n
        checking = true
        field.text = ""
        submitted(password)
    }
    // next: the try sent during the check is on its way now
    function failed(next) {
        shake.restart()
        checking = next === true
        sent = checking ? queued || sent : 0
        queued = 0
        field.forceActiveFocus()
    }
    function asked() { checking = false; sent = 0; queued = 0 }   // PAM wants another answer (a second factor)
    function focusField() { field.forceActiveFocus() }
    function type(text) { field.insert(field.length, text) }

    // -- wallpaper: sharp but dimmed to ~0.80 brightness (login and lock vs the same desktop wallpaper) --
    Rectangle {
        anchors.fill: parent
        gradient: Gradient {   // shown when no wallpaper is readable (SDDM runs as its own user)
            GradientStop { position: 0; color: "#4b3d6b" }
            GradientStop { position: 0.55; color: "#b07a5a" }
            GradientStop { position: 1; color: "#2c2c46" }
        }
    }
    Image {
        id: wp
        anchors.fill: parent
        source: root.wallpaper
        fillMode: Image.PreserveAspectCrop
        asynchronous: true
        sourceSize: Qt.size(width, height)
        visible: false
    }
    MultiEffect {
        anchors.fill: wp
        source: wp
        visible: wp.status === Image.Ready
        blurEnabled: false
    }
    Rectangle { anchors.fill: parent; color: Qt.rgba(0, 0, 0, 0.20) }   // ~0.80 brightness

    // -- date + clock (ref 10 @2x, 881 pt tall): short date ~22 pt semibold, baseline 12 % down; the time in
    //    glass digits (cap height 92 pt, baseline 24 % down): translucent white that takes the wallpaper's colour,
    //    a bright upper-left edge and a soft lower-right inner shadow --
    Item {
        id: clock
        anchors.fill: parent
        visible: root.largeClockVisible
        property date now: new Date()
        Timer { interval: 1000; running: true; repeat: true; onTriggered: clock.now = new Date() }
        readonly property string time: { const h = clock.now.getHours() % 12 || 12; return h + ":" + ("0" + clock.now.getMinutes()).slice(-2) }
        Text {
            id: dateText
            anchors.horizontalCenter: parent.horizontalCenter
            y: root.height * 0.1205 - baselineOffset
            text: Qt.formatDate(clock.now, "ddd MMM d")
            font { family: root.family; pixelSize: Math.round(root.height * 0.0275); weight: Font.DemiBold }
            color: Qt.rgba(1, 1, 1, 0.62)
        }
        Item {
            id: digits
            anchors.horizontalCenter: parent.horizontalCenter
            readonly property real px: Math.round(root.height * 0.1455)
            width: face.implicitWidth; height: face.implicitHeight
            y: root.height * 0.2406 - face.baselineOffset
            GlassText { x: 1.2; y: 1.6; color: Qt.rgba(0, 0, 0, 0.16) }       // lower-right depth
            GlassText { x: -0.9; y: -1.0; color: Qt.rgba(1, 1, 1, 0.62) }     // upper-left rim light
            GlassText { id: face; color: Qt.rgba(1, 1, 1, 0.40) }             // translucent body: the wallpaper tints it
        }
        component GlassText: Text {
            text: clock.time
            font { family: root.family; pixelSize: digits.px; weight: root.clockFontWeight; letterSpacing: root.ownFont ? 0 : -1 }
        }
    }

    // -- user list (login, several users; ref 10): 44 pt avatars with the name beside them in bold, 58 pt apart,
    //    centred as a block around 81 % of the height --
    Column {
        id: userList
        visible: root.picking
        anchors.horizontalCenter: parent.horizontalCenter
        y: root.height * 0.814 - height / 2
        spacing: 13          // 48 pt avatars at a 61 pt pitch
        Repeater {
            model: userList.visible ? root.users : []
            delegate: Row {
                required property var modelData
                required property int index
                spacing: 10.5
                Avatar { size: 48; icon: modelData.icon || ""; label: modelData.realName || modelData.name }
                Text {
                    anchors.verticalCenter: parent.verticalCenter
                    text: modelData.realName || modelData.name
                    width: Math.min(implicitWidth, root.width - 48 - 58.5)   // beside the picture
                    elide: Text.ElideRight
                    font { family: root.textFamily; pixelSize: 15; weight: Font.DemiBold }
                    color: "white"
                    style: Text.Raised; styleColor: Qt.rgba(0, 0, 0, 0.25)
                }
                TapHandler { onTapped: { root.userChosen(index); root.chosen = true; root.focusField() } }
            }
        }
    }

    // -- avatar, name, password field (design/reference-pack/web/login/SPEC.md, pt at H = screen height) --
    //    Lock: avatar 48 at H-165.5, name, then "Enter Password" as text; the field appears on hover/typing and the
    //    stack rises to avatar H-203, field top H-101. No back button: Esc or clicking the avatar returns to the list.
    property bool fieldWanted: false
    readonly property bool fieldShown: showPower || fieldWanted || field.text.length > 0 || message.length > 0 || busy || checking
    Item {
        id: unlockHoverTarget
        objectName: "unlockHoverTarget"
        x: (root.width - width) / 2
        width: Math.min(root.width, 320)
        height: Math.min(root.height, 180)
        y: Math.max(0, root.height - height - 30)
        HoverHandler { onHoveredChanged: if (root.revealed) root.fieldWanted = hovered }
    }
    Keys.onEscapePressed: { if (root.chosen) { root.chosen = false; field.text = "" } else { field.text = ""; root.fieldWanted = false } }

    Text {
        id: lockScreenMessage
        anchors.horizontalCenter: parent.horizontalCenter
        y: who.y - 54
        width: Math.min(root.width - 40, 600)
        text: root.lockScreenMessage
        visible: root.showLockScreenMessage && !root.showPower && !root.fieldShown && !root.picking && text.length > 0
        horizontalAlignment: Text.AlignHCenter
        elide: Text.ElideRight
        font { family: root.textFamily; pixelSize: 13; weight: Font.Normal }
        color: Qt.rgba(1, 1, 1, 0.82)
        style: Text.Raised; styleColor: Qt.rgba(0, 0, 0, 0.22)
    }

    Text {
        objectName: "notice"
        anchors.horizontalCenter: parent.horizontalCenter
        y: (root.picking ? userList.y : who.y) - 24 - height
        width: Math.min(root.width - 40, 440)
        text: root.notice
        visible: root.showPower && text.length > 0
        horizontalAlignment: Text.AlignHCenter
        wrapMode: Text.WordWrap
        font { family: root.textFamily; pixelSize: 13; weight: Font.DemiBold }
        color: "white"
        style: Text.Raised; styleColor: Qt.rgba(0, 0, 0, 0.35)
    }

    Item {
        id: who
        visible: !root.picking
        opacity: root.revealed ? 1 : 0
        Behavior on opacity { NumberAnimation { duration: root.fadeMs } }
        width: root.width
        y: root.height - (root.fieldShown ? 203 : 165.5)
        Behavior on y { NumberAnimation { duration: root.springSettleMs; easing.type: Easing.BezierSpline; easing.bezierCurve: root.curveSpring } }

        Avatar {
            id: whoFace
            objectName: "whoFace"
            size: 48; icon: root.user.icon || ""; label: root.user.realName || root.user.name
            anchors.horizontalCenter: parent.horizontalCenter
            TapHandler { enabled: root.showPower && root.users.length > 1; onTapped: { root.chosen = false; field.text = "" } }
        }
        Text {
            id: nameText
            anchors { horizontalCenter: parent.horizontalCenter; top: whoFace.bottom; topMargin: root.fieldShown ? 15 : 13.5 }
            text: root.user.realName || root.user.name
            width: Math.min(implicitWidth, root.width - 48)
            elide: Text.ElideRight
            font { family: root.textFamily; pixelSize: 15; weight: Font.DemiBold }
            color: "white"
            style: Text.Raised; styleColor: Qt.rgba(0, 0, 0, 0.25)
        }
        Text {   // lock, no field yet
            anchors { horizontalCenter: parent.horizontalCenter; top: nameText.bottom; topMargin: 12 }
            opacity: root.fieldShown ? 0 : 1
            Behavior on opacity { NumberAnimation { duration: root.controlMs } }
            text: "Enter Password"
            font { family: root.textFamily; pixelSize: 12; weight: Font.DemiBold }
            color: Qt.rgba(1, 1, 1, 0.70)
        }
        Rectangle {   // 160 x 28 capsule, ~30 % white, no stroke; top at H-101
            id: pill
            objectName: "pill"
            x: (parent.width - width) / 2
            y: 102
            width: 160; height: 28; radius: 14
            opacity: root.fieldShown ? 1 : 0
            Behavior on opacity { NumberAnimation { duration: root.controlMs } }
            color: Qt.rgba(1, 1, 1, 0.30)
            SequentialAnimation on x {   // wrong password: macOS shake
                id: shake
                running: false
                loops: 1
                NumberAnimation { to: pill.baseX - 10; duration: root.shakeLegMs; easing.type: Easing.BezierSpline; easing.bezierCurve: root.curveEaseInOut }
                NumberAnimation { to: pill.baseX + 10; duration: root.shakeLegMs; easing.type: Easing.BezierSpline; easing.bezierCurve: root.curveEaseInOut }
                NumberAnimation { to: pill.baseX - 5; duration: root.shakeLegMs; easing.type: Easing.BezierSpline; easing.bezierCurve: root.curveEaseInOut }
                NumberAnimation { to: pill.baseX; duration: root.shakeLegMs; easing.type: Easing.BezierSpline; easing.bezierCurve: root.curveEaseInOut }
            }
            readonly property real baseX: (parent.width - width) / 2
            TextInput {
                id: field
                objectName: "passwordField"
                anchors { left: parent.left; right: trail.left; leftMargin: 13; rightMargin: 4; verticalCenter: parent.verticalCenter }
                echoMode: TextInput.Password
                passwordCharacter: "\u2022"
                font { family: root.textFamily; pixelSize: 13 }
                color: "white"
                selectionColor: Qt.rgba(1, 1, 1, 0.35)
                clip: true
                passwordMaskDelay: 0   // never a letter in clear, whatever the platform says
                focus: true
                // the field has the keyboard while it is hidden: its caret must not blink then, that is two redraws a second
                cursorDelegate: Rectangle {
                    id: caret
                    objectName: "caret"
                    property bool lit: true
                    width: 1
                    color: field.color
                    opacity: root.fieldShown && lit ? 1 : 0
                    onXChanged: { lit = true; if (blink.running) blink.restart() }
                    Timer { id: blink; interval: 500; repeat: true; running: root.fieldShown && field.activeFocus; onTriggered: caret.lit = !caret.lit }
                }
                Keys.onPressed: (e) => {
                    if (!e.isAutoRepeat)
                        root.ignoreHeldKey = false
                    e.accepted = root.ignoreHeldKey
                    if (e.accepted || e.key === Qt.Key_Escape)
                        return
                    root.fieldWanted = true
                    root.activity()
                }
                onTextChanged: if (text.length) root.fieldWanted = true
                onAccepted: root.submit()
                Text {
                    objectName: "sentDots"
                    visible: root.sent > 0 && !field.text.length
                    anchors.verticalCenter: parent.verticalCenter
                    text: field.passwordCharacter.repeat(root.sent)
                    font: field.font
                    color: field.color
                }
                Text {
                    visible: !field.text.length && !root.checking
                    anchors.verticalCenter: parent.verticalCenter
                    text: "Enter Password"
                    font: field.font
                    color: Qt.rgba(1, 1, 1, 0.55)
                }
            }
            Row {
                id: trail
                anchors { right: parent.right; rightMargin: 3; verticalCenter: parent.verticalCenter }
                spacing: 4
                Glyph { kind: "caps"; size: 14; visible: root.capsLock; anchors.verticalCenter: parent.verticalCenter }
                Rectangle {   // submit arrow inside the field once there's input
                    width: 22; height: 22; radius: 11
                    visible: field.text.length > 0 || root.checking
                    color: Qt.rgba(1, 1, 1, 0.28)
                    Glyph { anchors.centerIn: parent; kind: root.checking ? "busy" : "arrow"; size: 12 }
                    TapHandler { onTapped: root.submit() }
                }
            }
            Rectangle {   // "?" ring outside the field (9 pt gap); the field stays centred
                visible: !field.text.length && !root.checking
                anchors { left: parent.right; leftMargin: 9; verticalCenter: parent.verticalCenter }
                width: 22; height: 22; radius: 11
                color: "transparent"
                border.width: 1.25; border.color: Qt.rgba(1, 1, 1, 0.75)
                Text { anchors.centerIn: parent; text: "?"; color: Qt.rgba(1, 1, 1, 0.85)
                       font { family: root.textFamily; pixelSize: 13; weight: Font.DemiBold } }
                TapHandler { enabled: parent.visible; onTapped: root.message = "Use the password of your Linux account." }
            }
        }
        Text {   // under the field: 12 pt semibold, ~75 % white, wraps at ~170 pt, 11 pt below
            anchors { horizontalCenter: parent.horizontalCenter; top: pill.bottom; topMargin: 11 }
            width: 170
            horizontalAlignment: Text.AlignHCenter
            wrapMode: Text.WordWrap
            lineHeight: 15.5; lineHeightMode: Text.FixedHeight
            text: root.message
            visible: text.length > 0
            font { family: root.textFamily; pixelSize: 12; weight: Font.DemiBold }
            color: Qt.rgba(1, 1, 1, 0.75)
        }
    }

    // -- top right (ref 10): input source, then the power button whose menu has Sleep / Restart / Shut Down --
    Row {
        id: status
        anchors { right: parent.right; rightMargin: 26; top: parent.top; topMargin: 4 }
        height: 22
        spacing: 14
        Text {
            visible: root.inputSource.length > 0
            anchors.verticalCenter: parent.verticalCenter
            text: root.inputSource
            font { family: root.textFamily; pixelSize: 13; weight: Font.Medium }
            color: "white"
        }
        Text {
            visible: !root.largeClockVisible
            anchors.verticalCenter: parent.verticalCenter
            text: Qt.formatDateTime(clock.now, "ddd MMM d  h:mm AP")
            font { family: root.textFamily; pixelSize: 13; weight: Font.Medium }
            color: Qt.rgba(1, 1, 1, 0.9)
        }
        Item {
            visible: root.showPower
            width: 22; height: 22
            Glyph { anchors.centerIn: parent; kind: "power"; size: 15 }
            TapHandler { onTapped: powerMenu.visible = !powerMenu.visible }
        }
    }
    Rectangle {
        id: powerMenu
        visible: false
        anchors { right: status.right; top: status.bottom; topMargin: 6 }
        objectName: "powerMenu"
        width: root.sessions.length > 1 ? 210 : 150; height: col.implicitHeight + 10; radius: 10
        color: Qt.rgba(0.12, 0.12, 0.13, 0.78)
        border.width: 1; border.color: Qt.rgba(1, 1, 1, 0.18)
        Column {
            id: col
            x: 5; y: 5; width: parent.width - 10
            Repeater {
                model: [ { kind: "sleep", label: "Sleep", ok: root.canSuspend },
                         { kind: "restart", label: "Restart", ok: root.canReboot },
                         { kind: "power", label: "Shut Down", ok: root.canPowerOff } ]
                delegate: Rectangle {
                    required property var modelData
                    visible: modelData.ok
                    width: col.width; height: 24; radius: 5
                    color: hov.hovered ? "#0a84ff" : "transparent"
                    Text { anchors { left: parent.left; leftMargin: 10; verticalCenter: parent.verticalCenter }
                           text: modelData.label + "\u2026"; color: "white"; font { family: root.textFamily; pixelSize: 13 } }
                    HoverHandler { id: hov }
                    TapHandler {
                        onTapped: {
                            powerMenu.visible = false
                            modelData.kind === "sleep" ? root.sleepRequested()
                                : modelData.kind === "restart" ? root.restartRequested() : root.shutdownRequested()
                        }
                    }
                }
            }
            Item {
                visible: root.sessions.length > 1
                width: col.width; height: 11
                Rectangle { anchors.verticalCenter: parent.verticalCenter; x: 10; width: parent.width - 20; height: 1; color: Qt.rgba(1, 1, 1, 0.18) }
            }
            Repeater {   // which desktop to sign in to
                model: root.sessions.length > 1 ? root.sessions : []
                delegate: Rectangle {
                    required property string modelData
                    required property int index
                    objectName: "session" + index
                    width: col.width; height: 24; radius: 5
                    color: sessionHover.hovered ? "#0a84ff" : "transparent"
                    Text { visible: parent.index === root.currentSession; x: 8; anchors.verticalCenter: parent.verticalCenter
                           text: "\u2713"; color: "white"; font { family: root.textFamily; pixelSize: 13 } }
                    Text { anchors { left: parent.left; leftMargin: 24; right: parent.right; rightMargin: 8; verticalCenter: parent.verticalCenter }
                           elide: Text.ElideRight
                           text: parent.modelData; color: "white"; font { family: root.textFamily; pixelSize: 13 } }
                    HoverHandler { id: sessionHover }
                    TapHandler { onTapped: { powerMenu.visible = false; root.sessionChosen(index); root.focusField() } }
                }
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
            if (kind === "back") {
                c.moveTo(s * 0.62, s * 0.18); c.lineTo(s * 0.3, m); c.lineTo(s * 0.62, s * 0.82)
                c.stroke()
            } else if (kind === "arrow") {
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
