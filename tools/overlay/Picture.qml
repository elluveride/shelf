import QtQuick

// The still over the whole display. main.cpp makes it a surface that takes no pointer and no keyboard.
Window {
    id: win
    width: screen ? screen.width : 1440
    height: screen ? screen.height : 900
    color: "transparent"
    title: "overlay picture"
    readonly property bool difference: Overlay.mode === "difference"
    readonly property bool grey: difference && !Overlay.captured
    property bool lit: true
    Timer { interval: 600; repeat: true; running: Overlay.mode === "blink"; onTriggered: win.lit = !win.lit; onRunningChanged: win.lit = true }

    Image {
        visible: Overlay.shown && !(win.difference && Overlay.captured)
        x: Overlay.rect.x; y: Overlay.rect.y
        width: Overlay.rect.width; height: Overlay.rect.height
        source: Overlay.source
        mipmap: true
        // Difference without a picture of the display: the negative at half strength over the live desktop is an even grey wherever
        // the two agree, lighter where the desktop is brighter.
        opacity: win.grey ? 0.5 : Overlay.mode === "blink" ? (win.lit ? 1 : 0) : Overlay.strength
        layer.enabled: win.grey
        layer.effect: ShaderEffect { fragmentShader: "qrc:/shelf-overlay/negative.frag.qsb" }
    }
    Image {
        visible: Overlay.shown && win.difference && Overlay.captured && Overlay.frame > 0
        anchors.fill: parent
        source: Overlay.frame > 0 ? "image://difference/" + Overlay.frame : ""
        cache: false
        smooth: false
        retainWhileLoading: true
    }
}
