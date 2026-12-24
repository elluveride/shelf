import QtQuick

// Choosing a menu item in macOS 27 (SPEC-desktop-motion.md 2): the highlight goes off for a moment, comes back, and only
// then the menu fades and the item does its work. Bind the row's highlight to `lit`; call choose(f) from the click.
QtObject {
    id: b
    property bool lit: true
    readonly property bool running: anim.running   // other rows don't react meanwhile
    property var then: null
    // One choice per opening: the menu still takes clicks while it fades, and the second half of a double click ran the
    // command once more. Call ready() when the menu opens.
    property bool used: false
    function ready() { used = false }
    function choose(f) { if (!used) { used = true; then = f; anim.start() } }
    function stop() { then = null; anim.stop(); lit = true }     // the menu went away: nothing was chosen
    property SequentialAnimation anim: SequentialAnimation {
        PropertyAction { target: b; property: "lit"; value: false }
        PauseAnimation { duration: Tokens.menuBlinkOff }
        PropertyAction { target: b; property: "lit"; value: true }
        PauseAnimation { duration: Tokens.menuBlinkOn }
        onFinished: { const f = b.then; b.then = null; if (f) f() }
    }
}
