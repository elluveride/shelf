import QtQuick

// The way from a menu's row to its open submenu often leads across other rows. While the pointer is heading for the submenu
// (the triangle from where it is to the submenu's near corners) those rows leave it open; `settled` says when it stopped.
QtObject {
    id: aim
    property point last: Qt.point(NaN, NaN)
    property bool toward: false
    signal settled()
    property Timer wait: Timer { interval: Tokens.menuAimMs; onTriggered: aim.settled() }
    function reset() { last = Qt.point(NaN, NaN); toward = false; wait.stop() }
    // every move of the pointer over the menu, `box` = the open submenu {x, y, width, height}, same coordinates.
    // true: leave it open; ask again when settled() comes
    function heading(x, y, box) {
        const dx = x - last.x, dy = y - last.y
        if (isNaN(dx)) { last = Qt.point(x, y); return false }
        if (Math.hypot(dx, dy) >= 3) {   // single pixels say nothing about a direction
            const edge = box.x >= x ? box.x : box.x + box.width, way = edge - x
            const hits = y + dy / dx * way, slack = Tokens.menuItemHeight / 2
            toward = dx * way > 0 && hits >= box.y - slack && hits <= box.y + box.height + slack
            last = Qt.point(x, y)
            if (toward) wait.restart()
        }
        return toward && wait.running
    }
}
