import QtQuick
import ShelfKit

// Category tile (5.7): 3 large icons + a mini-grid of the rest in the 4th quadrant; name underneath.
// Large icons launch directly; the mini-grid (or the name) opens the category.
Item {
    id: t
    property var category
    signal openApp(string appId)
    signal openCategory()
    width: Tokens.appsTile
    height: Tokens.appsTile + 28
    readonly property real cell: (Tokens.appsTile - 3 * 14) / 2

    Rectangle {
        id: bg
        width: Tokens.appsTile; height: Tokens.appsTile
        radius: Tokens.appsTileRadius
        color: Tokens.dark ? Qt.rgba(1, 1, 1, 0.10) : Qt.rgba(1, 1, 1, 0.28)
        border.width: 1
        border.color: Qt.rgba(1, 1, 1, 0.3)
        MouseArea { anchors.fill: parent; onClicked: t.openCategory() }
        Grid {
            anchors.centerIn: parent
            columns: 2; spacing: 14
            Repeater {
                model: t.category.apps.slice(0, t.category.apps.length > 4 ? 3 : 4)
                AppIcon {
                    required property var modelData
                    name: modelData.icon; size: t.cell
                    MouseArea { anchors.fill: parent; onClicked: t.openApp(parent.modelData.appId) }
                }
            }
            Item {   // mini-grid of the remaining apps; a click opens the category
                visible: t.category.apps.length > 4
                width: t.cell; height: t.cell
                Grid {
                    anchors.centerIn: parent
                    columns: 2; spacing: 6
                    Repeater {
                        model: t.category.apps.slice(3, 7)
                        AppIcon { required property var modelData; name: modelData.icon; size: (t.cell - 6) / 2 }
                    }
                }
                MouseArea { anchors.fill: parent; onClicked: t.openCategory() }
            }
        }
    }
    Text {
        anchors { top: bg.bottom; topMargin: 6; horizontalCenter: bg.horizontalCenter }
        text: t.category.name
        font: Tokens.subheadlineStyleEmphasizedFont
        color: "white"
        style: Text.Raised; styleColor: Qt.rgba(0, 0, 0, 0.25)
    }
}
