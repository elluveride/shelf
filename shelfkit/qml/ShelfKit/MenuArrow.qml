import QtQuick

// The arrow at the end of a menu that is longer than its room: rows go by while the pointer rests on it
Item {
    id: arrow
    property int way: 1            // 1: down, -1: up
    property bool dragged: false   // a held button is over it
    signal step()
    height: Tokens.menuArrowHeight
    SFSymbol { anchors.centerIn: parent; name: arrow.way > 0 ? "chevron.down" : "chevron.up"; pointSize: Tokens.menuChevronSize - 2; color: Tokens.labelPrimary }
    MouseArea { id: at; anchors.fill: parent; hoverEnabled: true }
    Timer {
        interval: Tokens.menuScrollMs; repeat: true; triggeredOnStart: true
        running: arrow.visible && (at.containsMouse || arrow.dragged)
        onTriggered: arrow.step()
    }
}
