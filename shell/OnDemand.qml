import QtQml

// A panel that exists only while it is used: built the moment `wanted` turns true (or need() is called) and destroyed
// LayerShell.panelKeepMs after it closed, so opening it again soon costs nothing.
//
//   OnDemand { id: host; wanted: Jarvis.writeOpen; WritePanel { live: host.live } }
//
// The panel opens on `live && <its state>`: `live` turns true once it is complete, so it goes through the same closed ->
// open change (focus, glass, animation) as a panel that was there all along.
Instantiator {
    id: host
    property bool wanted: false
    property bool live: false
    active: false
    asynchronous: false
    function need() {
        active = true
        live = true
        release.restart()
        return object
    }
    onWantedChanged: if (wanted) need(); else release.restart()
    Component.onCompleted: if (wanted) need()
    property Timer release: Timer {
        interval: LayerShell.panelKeepMs
        onTriggered: {
            if (host.wanted || (host.object && host.object.visible)) { restart(); return }
            host.live = false
            host.active = false
        }
    }
}
