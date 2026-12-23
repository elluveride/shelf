import QtQuick

// Selection follows the pointer only when the pointer moves (macOS). A list that opens or refills under a resting
// pointer also sends hover events: Return in Spotlight then opened whatever row happened to be under the mouse, and
// Cmd+Tab switched to the icon there. Reset `last` when the surface opens.
QtObject {
    property var last: null   // last pointer position in the window
    // call from a MouseArea's onEntered and onPositionChanged
    function moved(area) {
        const p = area.mapToItem(null, area.mouseX, area.mouseY)
        const was = last
        last = p
        return was !== null && (Math.abs(p.x - was.x) >= 1 || Math.abs(p.y - was.y) >= 1)
    }
}
