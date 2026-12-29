import QtQuick

// Starts a motion with the first picture its window shows. Mapping a surface, or building what is to move, takes 20-100 ms;
// a clock that runs meanwhile lets the thing appear with a jump somewhere on its way.
//   FirstFrame { id: begin; window: w; onReady: anim.restart() }    begin.wait() / begin.stop()
QtObject {
    id: f
    property var window
    property bool waiting: false
    signal ready()
    function wait() { waiting = true; limit.restart(); if (window) window.requestUpdate() }
    function stop() { waiting = false; limit.stop() }
    function go() { if (waiting) { stop(); ready() } }
    property Connections _frames: Connections { target: f.window; enabled: f.waiting; function onFrameSwapped() { f.go() } }
    property Timer limit: Timer { interval: 150; onTriggered: f.go() }   // no frame at all: never stay where it was
}
