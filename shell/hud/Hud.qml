import QtQuick
import QtQuick.Window
import QtQuick.Effects
import QtQuick.Shapes
import ShelfKit
import ShelfShell

// Volume / brightness HUD (IDEA.md 5.13), macOS 27.2 style (SPEC-dark.md 4b): a glass rounded rectangle under the
// menu bar, horizontally centred on its menu-bar item (Sound for volume; Control Center's spot, which shows a
// Display glyph meanwhile, for brightness), with one large glyph on the left and a 16-segment bar. No title.
// Muted = speaker with a slash and every segment empty. Shown for hudDurationMs; volume changes play the tick.
// The layer surface is the capsule plus room for its drop shadow (3 sigma -/+ y); blur and input cover only the
// capsule.
Window {
    id: hud
    readonly property real padSide: 3 * Tokens.hudShadowSigma
    readonly property real padTop: Math.max(0, padSide - Tokens.hudShadowY)
    readonly property real padBottom: padSide + Tokens.hudShadowY
    width: Tokens.hudWidth + 2 * padSide
    height: Tokens.hudHeight + padTop + padBottom
    color: "transparent"
    title: "shelf-hud"
    visible: false
    // set by Main.qml: the menu bars, to find the item the HUD hangs under
    property var menuBars: null
    property bool shown: false
    // capsule position inside the surface (the surface is clamped to the screen, the capsule keeps its own inset)
    property real capX: padSide
    property real capY: padTop

    readonly property bool volume: ShellState.hudKind !== "brightness"
    readonly property bool muted: ShellState.hudKind === "mute" || (volume && ShellState.hudValue <= 0)
    readonly property int steps: Tokens.hudSteps
    readonly property int level: muted ? 0 : Math.round(ShellState.hudValue * steps)

    Component.onCompleted: {
        LayerShell.configure(hud, "shelf-hud", ["top", "left"], -1, "overlay", "none", hud.marginsFor(-1))
        visible = Qt.binding(() => (hud.shown || content.opacity > 0) && !ShellState.controlCenterOpen)
    }
    onVisibleChanged: if (visible) syncRegions()
    // the glass (compositor-side) fades with the capsule; it used to be there at once, before anything on it
    function pushGlass() { LayerShell.setGlassMotion(hud, content.opacity, 1, hud.width / 2, hud.height / 2) }
    onCapXChanged: syncRegions()
    function syncRegions() {
        LayerShell.setBlurRects(hud, [Qt.rect(capX, capY, Tokens.hudWidth, Tokens.hudHeight)])
        LayerShell.setInputRect(hud, capX, capY, Tokens.hudWidth, Tokens.hudHeight)
    }
    // x of the capsule's left edge: centred on the menu-bar item's centre (screen x), clamped inside the screen
    function leftFor(cx) {
        const sw = hud.screen ? hud.screen.width : 1440
        if (cx < 0) cx = sw - Tokens.hudScreenInset - Tokens.hudWidth / 2
        return Math.round(Math.max(Tokens.hudScreenInset, Math.min(sw - Tokens.hudWidth - Tokens.hudScreenInset, cx - Tokens.hudWidth / 2)))
    }
    // layer-shell margins for the padded surface; sets capX/capY to where the capsule lands inside it
    function marginsFor(cx) {
        const sw = hud.screen ? hud.screen.width : 1440
        const capLeft = leftFor(cx), capTop = Tokens.menuBarHeight + Tokens.hudTopGap
        const left = Math.round(Math.max(0, Math.min(sw - hud.width, capLeft - padSide)))
        const top = Math.round(Math.max(0, capTop - padTop))
        capX = capLeft - left
        capY = capTop - top
        return { top: top, left: left }
    }
    Connections {
        target: ShellState
        function onHudChanged() {
            const mb = hud.menuBars ? hud.menuBars.objectAt(0) : null
            const cx = mb ? mb.hudAnchorX(hud.volume ? "volume" : "brightness") : -1
            LayerShell.setMargins(hud, hud.marginsFor(cx))
            hud.pushGlass()   // before the surface maps
            hud.shown = true
            hide.restart()
            if (hud.volume) ShellState.playSound("volume-tick")
        }
    }
    Timer { id: hide; interval: Tokens.hudDurationMs; onTriggered: hud.shown = false }

    Item {
        id: content
        anchors.fill: parent
        opacity: hud.shown ? 1 : 0
        onOpacityChanged: Qt.callLater(hud.pushGlass)
        // macOS 27.2: comes in slowly, in place, and leaves quicker (SPEC-desktop-motion.md 4)
        Behavior on opacity {
            id: fading   // asks where it is going: hud.shown's other bindings may not have followed yet when this starts
            readonly property bool coming: targetValue > 0
            MotionAnimation { role: fading.coming ? "hudIn" : Tokens.reduceMotion ? "fade" : "glassFade"; curve: fading.coming ? "easeInOut" : "glassFade" }
        }

        // drop shadow, cut out under the capsule so it doesn't darken the glass
        Item {
            id: shadowSrc
            anchors.fill: parent
            visible: false
            layer.enabled: true
            RectangularShadow {
                x: hud.capX
                y: hud.capY
                width: Tokens.hudWidth
                height: Tokens.hudHeight
                offset.y: Tokens.hudShadowY
                blur: 2 * Tokens.hudShadowSigma
                spread: 0
                radius: Tokens.hudRadius
                color: Tokens.hudShadow
            }
        }
        Item {
            id: capMask
            anchors.fill: parent
            visible: false
            layer.enabled: true
            Rectangle { x: hud.capX; y: hud.capY; width: Tokens.hudWidth; height: Tokens.hudHeight; radius: Tokens.hudRadius }
        }
        MultiEffect {
            anchors.fill: parent
            source: shadowSrc
            maskEnabled: true
            maskSource: capMask
            maskInverted: true
            maskThresholdMin: 0.5
            maskSpreadAtMin: 1
        }

        Item {
            id: capsule
            x: hud.capX
            y: hud.capY
            width: Tokens.hudWidth
            height: Tokens.hudHeight

            Rectangle {   // glass fill over shelf-glass's blur
                anchors.fill: parent
                radius: Tokens.hudRadius
                color: Tokens.hudFill
            }
            Shape {       // 1 px rim, brightest top-left like macOS glass, fading toward the bottom-right
                anchors.fill: parent
                preferredRendererType: Shape.CurveRenderer
                ShapePath {
                    strokeWidth: -1
                    fillRule: ShapePath.OddEvenFill
                    fillGradient: LinearGradient {
                        x1: 0; y1: 0
                        x2: capsule.width; y2: capsule.height
                        GradientStop { position: 0; color: Tokens.hudRim }
                        GradientStop { position: 0.5; color: Tokens.hudRimDim }
                        GradientStop { position: 1; color: Tokens.hudRimDim }
                    }
                    PathRectangle { width: capsule.width; height: capsule.height; radius: Tokens.hudRadius }
                    PathRectangle {
                        x: Tokens.hudRimWidth; y: Tokens.hudRimWidth
                        width: capsule.width - 2 * Tokens.hudRimWidth; height: capsule.height - 2 * Tokens.hudRimWidth
                        radius: Tokens.hudRadius - Tokens.hudRimWidth
                    }
                }
            }
            SFSymbol {
                x: Tokens.hudIconX
                anchors.verticalCenter: parent.verticalCenter
                pointSize: Tokens.hudIconPointSize
                color: Tokens.hudGlyph
                name: !hud.volume ? "sun.max"
                      : hud.muted ? "speaker.slash"
                      : hud.level <= hud.steps / 3 ? "speaker.wave.1"
                      : hud.level <= hud.steps * 2 / 3 ? "speaker.wave.2" : "speaker.wave.3"
            }
            Row {   // 16 segments, vertically centred; filled up to the level
                id: segs
                x: Tokens.hudBarX
                anchors.verticalCenter: parent.verticalCenter
                spacing: Tokens.hudSegmentGap
                readonly property real segW: (Tokens.hudWidth - Tokens.hudBarX - Tokens.hudBarRightInset - (hud.steps - 1) * spacing) / hud.steps
                Repeater {
                    model: hud.steps
                    Rectangle {
                        required property int index
                        width: segs.segW
                        height: Tokens.hudSegmentHeight
                        radius: height / 2
                        color: index < hud.level ? Tokens.hudSegmentOn : Tokens.hudSegmentOff
                    }
                }
            }
        }
    }
}
