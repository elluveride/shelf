import QtQuick
import ShelfKit

// One app of the Apps view as a list: icon, name and, at the end of the row, its category. Sizes are estimates.
Item {
    id: r
    property var app
    property bool showCategory: true
    signal activated()
    signal menuRequested(real x, real y)
    height: Tokens.appsListRowHeight
    Accessible.role: Accessible.ListItem
    Accessible.name: app ? app.name : ""
    Accessible.onPressAction: r.activated()
    Rectangle {
        anchors.fill: parent
        radius: Tokens.appsListRadius
        color: Qt.rgba(1, 1, 1, Tokens.appsListHoverAlpha)
        visible: ma.containsMouse
    }
    AppIcon {
        id: icon
        x: Tokens.appsListPadding
        anchors.verticalCenter: parent.verticalCenter
        name: r.app ? r.app.icon : ""
        size: Tokens.appsListIcon
    }
    Text {
        anchors { left: icon.right; leftMargin: Tokens.appsListIconGap; right: category.left; rightMargin: Tokens.appsListIconGap; verticalCenter: parent.verticalCenter }
        text: r.app ? r.app.name : ""
        elide: Text.ElideRight
        font: Tokens.bodyStyleFont
        color: "white"
    }
    Text {
        id: category
        anchors { right: parent.right; rightMargin: Tokens.appsListPadding; verticalCenter: parent.verticalCenter }
        text: r.showCategory && r.app ? r.app.category || "" : ""
        font: Tokens.bodyStyleFont
        color: Qt.rgba(1, 1, 1, Tokens.appsListCategoryAlpha)
    }
    MouseArea {
        id: ma
        anchors.fill: parent
        hoverEnabled: true
        acceptedButtons: Qt.LeftButton | Qt.RightButton
        onClicked: (m) => { if (m.button === Qt.LeftButton) r.activated() }
        onPressed: (m) => { if (m.button === Qt.RightButton) { const p = mapToItem(null, m.x, m.y); r.menuRequested(p.x, p.y) } }
    }
}
