import QtQuick

// Choosing a menu item in macOS 27 (SPEC-desktop-motion.md 2): the highlight goes off for a moment, comes back, and only
// then the menu fades and the item does its work. Bind the row's highlight to `lit`; call choose(f) from the click.
QtObject {
    id: b
    property bool lit: true
    readonly property bool running: anim.running   // other rows don't react meanwhile
    property var then: null
    function choose(f) { if (!anim.running) { then = f; anim.start() } }
    function stop() { then = null; anim.stop(); lit = true }     // the menu went away: nothing was chosen
    property SequentialAnimation anim: SequentialAnimation {
        PropertyAction { target: b; property: "lit"; value: false }
        PauseAnimation { duration: Tokens.menuBlinkOff }
        PropertyAction { target: b; property: "lit"; value: true }
        PauseAnimation { duration: Tokens.menuBlinkOn }
        onFinished: { const f = b.then; b.then = null; if (f) f() }
    }
}
