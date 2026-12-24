import QtCore
import QtQuick
import QtQuick.Window
import ShelfKit
import "RegionGeometry.js" as Geometry

// Screenshot (IDEA.md 5.12): the macOS Cmd+Shift+5 capture toolbar. One full-screen transparent window (a Wayland
// client can't place a toplevel at bottom-centre): the glass toolbar floats near the bottom, the selected-portion
// overlay and the post-capture thumbnail draw in the same window, and input/blur regions follow what's visible.
// Capture goes through CaptureBackend (KWin ScreenShot2, shell/backend/screenshots.cpp); recording
// through RecordBackend (src/recorder.cpp): the window hides, the menu bar shows a stop button, and the finished file's
// thumbnail appears like a screenshot's.
Window {
    id: win
    objectName: "screenshotToolbar"
    title: qsTr("Screenshot")
    color: "transparent"
    flags: Qt.FramelessWindowHint
    visible: false
    // An overlay layer surface: as a full-screen app window it got a Space of its own (Mission Control's full-screen
    // Spaces), so Cmd+Shift+5 slid every window away and captured the empty desktop. Offscreen (tests): full screen.
    // The mode, the timer and the thumbnail are as they were left, like macOS. Not in tests: only the app's own ScreenshotSurface has remembers.
    property var saved: null
    Component {
        id: savedOptions
        Settings {
            category: "Toolbar"
            property string mode: "screen"
            property int timer: 0
            property bool thumbnail: true
        }
    }
    onModeChanged: if (saved) saved.mode = mode
    onTimerSecondsChanged: if (saved) saved.timer = timerSeconds
    onShowThumbnailChanged: if (saved) saved.thumbnail = showThumbnail
    function recall() {
        const s = savedOptions.createObject(win)
        selectMode(s.mode)
        timerSeconds = [5, 10].indexOf(s.timer) >= 0 ? s.timer : 0
        showThumbnail = s.thumbnail
        saved = s
    }
    Component.onCompleted: {
        if (typeof ScreenshotSurface !== "undefined" && ScreenshotSurface.remembers) recall()
        if (typeof ScreenshotSurface !== "undefined" && ScreenshotSurface.makeOverlay(win)) visible = true
        else showFullScreen()
    }
    width: Screen.width
    height: Screen.height

    readonly property var backend: typeof CaptureBackend !== "undefined" ? CaptureBackend : null
    readonly property var recorder: typeof RecordBackend !== "undefined" ? RecordBackend : null
    readonly property bool canRecord: !!recorder && recorder.available
    readonly property bool recordMode: mode.startsWith("record")
    readonly property bool portionMode: mode === "portion" || mode === "recordPortion"
    readonly property bool windowMode: mode === "window" || mode === "recordWindow"
    // Dark/Light follows shell.conf (ShellSettings) when main.cpp provides it; Shelf defaults to Dark.
    Binding { target: Tokens; property: "dark"; value: typeof ShelfAppearance !== "undefined" ? ShelfAppearance.darkNow : true }

    property string mode: "screen"            // screen | window | portion
    property int timerSeconds: 0               // Options > Timer: 0, 5, 10
    property bool showThumbnail: true          // Options > Show Floating Thumbnail
    property int timerUnitMs: 1000             // tests shorten the countdown
    property int thumbnailMs: Tokens.screenshotThumbnailMs
    property real originX: screen ? screen.virtualX : 0   // window -> global (KWin) coordinates
    property real originY: screen ? screen.virtualY : 0
    property string phase: "toolbar"           // toolbar | countdown | capturing | thumbnail
    property int countdown: 0
    property url lastFile
    property string error: ""
    property bool menuOpen: false
    property var selection: Geometry.centred(width, height, Tokens.screenshotDefaultSelectionFraction)

    function selectMode(m) {
        if (["screen", "window", "portion"].indexOf(m) < 0 && !(canRecord && ["recordScreen", "recordWindow", "recordPortion"].indexOf(m) >= 0))
            return false
        mode = m
        error = ""
        menuOpen = false
        return true
    }
    function setSelection(x, y, w, h) { selection = { x: x, y: y, width: w, height: h } }
    function capture() {
        if (phase !== "toolbar")
            return
        menuOpen = false
        if (portionMode && !Geometry.canApply(selection))
            return
        if (timerSeconds > 0) {
            countdown = timerSeconds
            phase = "countdown"
            tick.restart()
            return
        }
        fire()
    }
    function fire() {
        error = ""
        if (recordMode) {
            phase = "recording"
            win.visible = false   // out of the picture; the stream starts once KWin has drawn a frame without it
            recordTimer.restart()
            return
        }
        phase = "capturing"
        if (!backend)
            return
        if (mode === "screen") {
            backend.captureScreen()
        } else if (mode === "window") {
            // KWin highlights windows and the user clicks one; our full-screen surface must not be the target
            win.visible = false
            backend.captureWindowUnderCursor()
        } else {
            backend.captureArea(originX + selection.x, originY + selection.y, selection.width, selection.height)
        }
    }
    function close() {
        phase = "closing"
        Qt.quit()
    }

    function openThumbnail() {
        // a movie has no Markup: its own app
        if (recordMode || typeof ScreenshotSurface === "undefined" || !ScreenshotSurface.openMarkup(win, lastFile)) {
            Qt.openUrlExternally(lastFile)
            close()
        }
    }
    Connections {
        target: typeof ScreenshotSurface === "undefined" ? null : ScreenshotSurface
        ignoreUnknownSignals: true
        function onOpened() { win.close() }
    }

    Connections {
        target: win.backend
        ignoreUnknownSignals: true
        function onCaptured(file) {
            if (win.phase !== "capturing")
                return
            win.lastFile = file
            if (!win.showThumbnail) {
                win.close()
                return
            }
            win.phase = "thumbnail"
            win.visible = true
            thumbTimer.restart()
        }
        function onFailed(reason) {
            win.error = reason
            win.phase = "toolbar"
            win.visible = true
        }
    }
    Timer {
        id: recordTimer
        interval: 250
        onTriggered: {
            if (win.mode === "recordScreen") win.recorder.recordScreen(win)
            else if (win.mode === "recordWindow") win.recorder.recordWindow()
            else win.recorder.recordArea(win.originX + win.selection.x, win.originY + win.selection.y, win.selection.width, win.selection.height)
        }
    }
    Connections {
        target: win.recorder
        ignoreUnknownSignals: true
        function onSaved(file) {
            win.lastFile = file
            if (!win.showThumbnail) { win.close(); return }
            win.phase = "thumbnail"
            win.visible = true
            thumbTimer.restart()
        }
        function onFailed(reason) {
            win.error = reason
            win.phase = "toolbar"
            win.visible = true
        }
    }
    Timer {
        id: tick
        interval: win.timerUnitMs
        repeat: true
        onTriggered: {
            win.countdown -= 1
            if (win.countdown <= 0) {
                stop()
                win.fire()
            }
        }
    }
    Timer { id: thumbTimer; interval: win.thumbnailMs; onTriggered: win.close() }
    property bool thumbMenuOpen: false
    onThumbMenuOpenChanged: thumbMenuOpen ? thumbTimer.stop() : thumbTimer.restart()
    function useThumbnail(how) {
        thumbMenuOpen = false
        if (typeof ScreenshotSurface === "undefined" || !ScreenshotSurface[how](win, lastFile)) { Qt.openUrlExternally(lastFile); close() }
    }

    // ---- input + blur regions (window coordinates)
    readonly property string surfaceKey: [phase, mode, menuOpen, thumbMenuOpen, toolbar.x, toolbar.y, toolbar.width, toolbar.height,
                                          optionsMenu.height, width, height, visible].join(",")
    onSurfaceKeyChanged: Qt.callLater(updateSurface)
    function rectOf(i) { const p = i.mapToItem(null, 0, 0); return Qt.rect(p.x, p.y, i.width, i.height) }
    function updateSurface() {
        if (typeof ScreenshotSurface === "undefined" || !win.visible)
            return
        let input = [], blur = []
        if (phase === "toolbar") {
            blur.push(rectOf(toolbar))
            if (menuOpen) blur.push(rectOf(optionsMenu))
            // entire screen / portion: the pointer acts on the whole screen (click to capture / draw a selection)
            input = windowMode ? blur.slice() : []
        } else if (phase === "countdown") {
            blur.push(rectOf(countdownPill))
            input = blur.slice()
        } else if (phase === "thumbnail") {
            input = [rectOf(thumbnail)]
            if (thumbMenuOpen) { blur.push(rectOf(thumbMenu)); input = [] }   // a click anywhere closes the menu
        } else {
            input = [Qt.rect(0, 0, 1, 1)]
        }
        ScreenshotSurface.setInputRects(win, input)
        ScreenshotSurface.setBlurRects(win, blur, Tokens.screenshotToolbarRadius)
    }

    // ---------------------------------------------------------------- toolbar parts
    component Plate: Rectangle {
        property bool selected: false
        property bool pressed: false
        radius: Tokens.screenshotButtonRadius
        color: pressed ? Tokens.screenshotPressedPlate : selected ? Tokens.screenshotSelectedPlate : "transparent"
    }
    component ModeButton: Item {
        id: mb
        property string symbol
        property string label
        property bool selected: false
        signal activated()
        width: Tokens.screenshotButtonSize
        height: Tokens.screenshotButtonSize
        Accessible.role: Accessible.RadioButton
        Accessible.name: label
        Plate { anchors.fill: parent; selected: mb.selected && mb.enabled; pressed: ma.pressed }
        SFSymbol {
            anchors.centerIn: parent
            name: mb.symbol
            pointSize: Tokens.screenshotGlyphPointSize
            color: mb.enabled ? Tokens.labelPrimary : Tokens.labelTertiary
        }
        MouseArea { id: ma; anchors.fill: parent; onClicked: mb.activated() }
    }
    component Separator: Item {
        width: 1 + 2 * Tokens.screenshotSeparatorGap
        height: Tokens.screenshotButtonSize
        Rectangle { anchors.centerIn: parent; width: 1; height: Tokens.screenshotSeparatorHeight; color: Tokens.separator }
    }
    component TextButton: Item {
        id: tbtn
        property string text
        property bool selected: false
        property bool chevron: false
        signal activated()
        width: tRow.implicitWidth + 2 * Tokens.screenshotTextButtonPadding
        height: Tokens.screenshotButtonSize
        Accessible.role: Accessible.Button
        Accessible.name: text
        Plate { anchors.fill: parent; selected: tbtn.selected; pressed: tma.pressed }
        Row {
            id: tRow
            anchors.centerIn: parent
            spacing: Tokens.screenshotChevronSpacing
            Text { text: tbtn.text; font: Tokens.bodyFont; color: Tokens.labelPrimary; anchors.verticalCenter: parent.verticalCenter }
            SFSymbol {
                visible: tbtn.chevron; name: "chevron.down"; pointSize: Tokens.screenshotChevronPointSize
                color: Tokens.labelSecondary; anchors.verticalCenter: parent.verticalCenter
            }
        }
        MouseArea { id: tma; anchors.fill: parent; onClicked: tbtn.activated() }
    }
    component Header: Text {
        x: Tokens.screenshotMenuPadding * 2
        height: Tokens.screenshotMenuRowHeight
        verticalAlignment: Text.AlignVCenter
        font: Tokens.sidebarHeaderFont
        color: Tokens.labelSecondary
    }
    component Choice: Item {
        id: choice
        property string text
        property bool checked: false
        signal activated()
        width: parent ? parent.width : 0
        height: Tokens.screenshotMenuRowHeight
        Accessible.role: Accessible.CheckBox
        Accessible.name: text
        Accessible.checked: checked
        Plate { anchors.fill: parent; radius: Tokens.controlRadius; selected: hov.hovered; pressed: cma.pressed }
        SFSymbol {
            visible: choice.checked
            x: Tokens.screenshotMenuPadding
            anchors.verticalCenter: parent.verticalCenter
            name: "checkmark"; pointSize: Tokens.screenshotCheckPointSize; color: Tokens.labelPrimary
        }
        Text {
            x: Tokens.screenshotMenuPadding + Tokens.screenshotCheckColumn
            anchors.verticalCenter: parent.verticalCenter
            text: choice.text; font: Tokens.bodyFont; color: choice.enabled ? Tokens.labelPrimary : Tokens.labelTertiary
        }
        HoverHandler { id: hov }
        MouseArea { id: cma; anchors.fill: parent; onClicked: choice.activated() }
    }

    Item {
        id: root
        anchors.fill: parent
        focus: true
        Keys.onEscapePressed: { if (win.menuOpen) win.menuOpen = false; else if (win.thumbMenuOpen) win.thumbMenuOpen = false; else win.close() }
        Keys.onReturnPressed: win.capture()
        Keys.onEnterPressed: win.capture()

        // Capture Entire Screen: clicking anywhere takes the shot (like macOS' camera pointer)
        MouseArea {
            anchors.fill: parent
            enabled: win.phase === "toolbar" && (win.mode === "screen" || win.mode === "recordScreen")
            onClicked: { if (win.menuOpen) win.menuOpen = false; else win.capture() }
        }

        RegionSelector {
            anchors.fill: parent
            visible: win.phase === "toolbar" && win.portionMode
            selection: win.selection
            onEdited: r => { win.menuOpen = false; win.selection = r }
            onApplyRequested: win.capture()
        }


        Rectangle {
            id: toolbar
            objectName: "toolbar"
            visible: win.phase === "toolbar"
            width: bar.implicitWidth + 2 * Tokens.screenshotToolbarPadding
            height: Tokens.screenshotToolbarHeight
            x: Math.round((parent.width - width) / 2)
            y: Math.round(parent.height * (1 - Tokens.screenshotToolbarBottomFraction) - height)
            radius: Tokens.screenshotToolbarRadius
            color: Tokens.screenshotToolbarFill
            border.width: 1
            border.color: Tokens.screenshotToolbarOutline
            Rectangle {   // inner rim
                anchors { fill: parent; margins: 1 }
                radius: parent.radius - 1
                color: "transparent"
                border.width: 1
                border.color: Tokens.screenshotToolbarRim
            }
            MouseArea { anchors.fill: parent }   // the bar itself is not "the screen"
            Row {
                id: bar
                anchors.centerIn: parent
                Item {
                    id: closeButton
                    objectName: "closeButton"
                    width: Tokens.screenshotButtonSize; height: width
                    Accessible.role: Accessible.Button
                    Accessible.name: qsTr("Close")
                    SFSymbol {
                        anchors.centerIn: parent
                        name: "xmark.circle.fill"
                        pointSize: Tokens.screenshotClosePointSize
                        color: Tokens.screenshotCloseFill
                    }
                    MouseArea { anchors.fill: parent; onClicked: win.close() }
                }
                ModeButton {
                    objectName: "modeScreen"; symbol: "rectangle.inset.filled"; label: qsTr("Capture Entire Screen")
                    selected: win.mode === "screen"; onActivated: win.selectMode("screen")
                }
                ModeButton {
                    objectName: "modeWindow"; symbol: "macwindow.on.rectangle"; label: qsTr("Capture Selected Window")
                    selected: win.mode === "window"; onActivated: win.selectMode("window")
                }
                ModeButton {
                    objectName: "modePortion"; symbol: "rectangle.dashed"; label: qsTr("Capture Selected Portion")
                    selected: win.mode === "portion"; onActivated: win.selectMode("portion")
                }
                Separator {}
                ModeButton {
                    objectName: "recordScreen"; symbol: "rectangle.inset.filled.badge.record"
                    label: qsTr("Record Entire Screen"); enabled: win.canRecord
                    selected: win.mode === "recordScreen"; onActivated: win.selectMode("recordScreen")
                }
                ModeButton {
                    objectName: "recordWindow"; symbol: "macwindow.badge.record"
                    label: qsTr("Record Selected Window"); enabled: win.canRecord
                    selected: win.mode === "recordWindow"; onActivated: win.selectMode("recordWindow")
                }
                ModeButton {
                    objectName: "recordPortion"; symbol: "rectangle.dashed.badge.record"
                    label: qsTr("Record Selected Portion"); enabled: win.canRecord
                    selected: win.mode === "recordPortion"; onActivated: win.selectMode("recordPortion")
                }
                Separator {}
                TextButton {
                    id: optionsButton
                    objectName: "optionsButton"
                    text: qsTr("Options"); chevron: true; selected: win.menuOpen
                    onActivated: win.menuOpen = !win.menuOpen
                }
                TextButton {
                    objectName: "captureButton"
                    text: win.recordMode ? qsTr("Record") : qsTr("Capture"); selected: true
                    onActivated: win.capture()
                }
            }
        }

        Text {
            id: errorLabel
            objectName: "errorLabel"
            visible: win.phase === "toolbar" && win.error.length > 0
            anchors { horizontalCenter: toolbar.horizontalCenter; top: toolbar.bottom; topMargin: Tokens.screenshotMenuGap }
            text: (win.recordMode ? qsTr("Couldn't record: %1") : qsTr("Couldn't take the screenshot: %1")).arg(win.error)
            font: Tokens.footnoteStyleFont
            color: Tokens.labelPrimary
            style: Text.Outline
            styleColor: Tokens.screenshotDim
        }

        // ---------------------------------------------------------------- Options menu
        Rectangle {
            id: optionsMenu
            objectName: "optionsMenu"
            visible: win.phase === "toolbar" && win.menuOpen
            width: Tokens.screenshotMenuWidth
            height: menuCol.implicitHeight + 2 * Tokens.screenshotMenuPadding
            x: Math.round(Math.min(parent.width - width, toolbar.x + optionsButton.mapToItem(toolbar, 0, 0).x))
            y: toolbar.y - height - Tokens.screenshotMenuGap
            radius: Tokens.menuRadius
            color: Tokens.menuVeil
            border.width: 1
            border.color: Tokens.menuOutline
            MouseArea { anchors.fill: parent }
            Column {
                id: menuCol
                x: Tokens.screenshotMenuPadding
                y: Tokens.screenshotMenuPadding
                width: parent.width - 2 * Tokens.screenshotMenuPadding
                Header { text: qsTr("Save to") }
                Choice { objectName: "menuSaveDesktop"; text: qsTr("Desktop"); checked: true; onActivated: win.menuOpen = false }
                Header { text: qsTr("Timer") }
                Choice { objectName: "menuTimerNone"; text: qsTr("None"); checked: win.timerSeconds === 0; onActivated: { win.timerSeconds = 0; win.menuOpen = false } }
                Choice { objectName: "menuTimer5"; text: qsTr("5 Seconds"); checked: win.timerSeconds === 5; onActivated: { win.timerSeconds = 5; win.menuOpen = false } }
                Choice { objectName: "menuTimer10"; text: qsTr("10 Seconds"); checked: win.timerSeconds === 10; onActivated: { win.timerSeconds = 10; win.menuOpen = false } }
                Header { visible: win.recordMode; text: qsTr("Audio") }
                Choice {
                    objectName: "menuMicrophone"; visible: win.recordMode; text: qsTr("Microphone"); checked: !!win.recorder && win.recorder.microphone
                    onActivated: { win.recorder.microphone = !win.recorder.microphone; win.menuOpen = false }
                }
                Choice {
                    objectName: "menuSystemAudio"; visible: win.recordMode; text: qsTr("Computer Audio"); checked: !!win.recorder && win.recorder.systemAudio
                    onActivated: { win.recorder.systemAudio = !win.recorder.systemAudio; win.menuOpen = false }
                }
                Header { text: qsTr("Options") }
                Choice {
                    objectName: "menuPointer"; visible: win.recordMode; text: qsTr("Show Mouse Pointer"); checked: !!win.recorder && win.recorder.showPointer
                    onActivated: { win.recorder.showPointer = !win.recorder.showPointer; win.menuOpen = false }
                }
                Choice {
                    objectName: "menuThumbnail"; text: qsTr("Show Floating Thumbnail"); checked: win.showThumbnail
                    onActivated: { win.showThumbnail = !win.showThumbnail; win.menuOpen = false }
                }
            }
        }

        // ---------------------------------------------------------------- timer countdown
        Rectangle {
            id: countdownPill
            objectName: "countdown"
            visible: win.phase === "countdown"
            width: Tokens.screenshotToolbarHeight; height: width
            anchors.horizontalCenter: toolbar.horizontalCenter
            y: toolbar.y
            radius: Tokens.screenshotToolbarRadius
            color: Tokens.screenshotToolbarFill
            border.width: 1
            border.color: Tokens.screenshotToolbarOutline
            Text { anchors.centerIn: parent; text: win.countdown; font: Tokens.title2StyleFont; color: Tokens.labelPrimary }
            MouseArea { anchors.fill: parent; onClicked: { tick.stop(); win.phase = "toolbar" } }   // click = cancel
        }

        // ---------------------------------------------------------------- the thumbnail's menu (secondary button)
        MouseArea {
            anchors.fill: parent
            visible: win.thumbMenuOpen
            acceptedButtons: Qt.AllButtons
            onPressed: win.thumbMenuOpen = false
        }
        Rectangle {
            id: thumbMenu
            objectName: "thumbMenu"
            visible: win.phase === "thumbnail" && win.thumbMenuOpen
            width: Tokens.screenshotMenuWidth
            height: thumbMenuCol.implicitHeight + 2 * Tokens.screenshotMenuPadding
            x: parent.width - width - Tokens.screenshotThumbnailInset
            y: thumbnail.y - height - Tokens.screenshotMenuGap
            radius: Tokens.menuRadius
            color: Tokens.menuVeil
            border.width: 1
            border.color: Tokens.menuOutline
            Column {
                id: thumbMenuCol
                x: Tokens.screenshotMenuPadding
                y: Tokens.screenshotMenuPadding
                width: parent.width - 2 * Tokens.screenshotMenuPadding
                Choice { objectName: "thumbMarkup"; visible: !win.recordMode; text: qsTr("Markup"); onActivated: win.useThumbnail("openMarkup") }
                Choice { objectName: "thumbReveal"; text: qsTr("Show in Finder"); onActivated: win.useThumbnail("reveal") }
                Choice { objectName: "thumbJarvis"; visible: !win.recordMode; text: qsTr("Ask Jarvis"); onActivated: win.useThumbnail("askJarvis") }
            }
        }

        // ---------------------------------------------------------------- floating thumbnail (5 s)
        Rectangle {
            id: thumbnail
            objectName: "thumbnail"
            visible: win.phase === "thumbnail"
            width: Tokens.screenshotThumbnailWidth
            height: Tokens.screenshotThumbnailHeight
            x: parent.width - width - Tokens.screenshotThumbnailInset + thumbArea.swipe
            y: parent.height - height - Tokens.screenshotThumbnailInset
            radius: Tokens.screenshotThumbnailRadius
            color: Tokens.screenshotHandleFill
            border.width: 1
            border.color: Tokens.screenshotToolbarOutline
            Image {
                anchors { fill: parent; margins: Tokens.screenshotThumbnailBorder }
                visible: !win.recordMode
                source: win.phase === "thumbnail" && !win.recordMode ? win.lastFile : ""
                fillMode: Image.PreserveAspectCrop
                sourceSize: Qt.size(Tokens.screenshotThumbnailWidth * 2, Tokens.screenshotThumbnailHeight * 2)
                asynchronous: true
                cache: false
            }
            Rectangle {   // a recording: no still to show, a play glyph like a movie's
                visible: win.recordMode
                anchors { fill: parent; margins: Tokens.screenshotThumbnailBorder }
                radius: parent.radius - Tokens.screenshotThumbnailBorder
                color: "black"
                SFSymbol { anchors.centerIn: parent; name: "play.circle.fill"; pointSize: Tokens.screenshotToolbarHeight * 0.6; color: "white" }
            }
            opacity: thumbArea.carrying ? 0 : 1
            ThumbnailGestures {
                id: thumbArea
                objectName: "thumbnailGestures"
                anchors.fill: parent
                file: win.lastFile
                onBusyChanged: busy || win.thumbMenuOpen ? thumbTimer.stop() : thumbTimer.restart()   // dropped nowhere: it stays a while
                onMenuRequested: win.thumbMenuOpen = true
                onOpened: win.openThumbnail()
                onPutAway: win.close()
                onDelivered: win.close()
            }
        }
    }
}
