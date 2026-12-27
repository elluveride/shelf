import QtQuick
import ShelfKit

// One Apps-view grid cell (SPEC-spotlight-apps.md 2.5): a column-pitch wide slot with a 75pt AppIcon canvas
// (60.5pt art) at the top and a 13pt white label whose cap top sits 11.5pt under the art. The cell's top is the
// canvas top.
Item {
    id: c
    property var app
    signal activated()
    signal menuRequested(real x, real y)
    width: Tokens.appsColumnPitch
    height: Tokens.appsRowPitch
    Accessible.role: Accessible.ListItem
    Accessible.name: app ? app.name : ""
    Accessible.onPressAction: c.activated()
    readonly property real artInset: (Tokens.appsIcon - Tokens.appsIconArt) / 2
    AppIcon {
        id: icon
        anchors.horizontalCenter: parent.horizontalCenter
        name: c.app ? c.app.icon : ""
        size: Tokens.appsIcon
        opacity: ma.pressed ? 0.7 : 1
    }
    FontMetrics { id: fm; font: Tokens.bodyStyleFont }
    Text {
        // cap top = art bottom + labelCapGap (SF Pro cap height = 0.705 em)
        y: Math.ceil(c.artInset + Tokens.appsIconArt + Tokens.appsLabelCapGap - (fm.ascent - 0.705 * Tokens.bodyStyleFont.pixelSize))
        anchors.horizontalCenter: parent.horizontalCenter
        width: Tokens.appsLabelWidth
        horizontalAlignment: Text.AlignHCenter
        elide: Text.ElideRight
        maximumLineCount: 1
        text: c.app ? c.app.name : ""
        font: Tokens.bodyStyleFont
        color: "white"
    }
    MouseArea {
        id: ma
        anchors.fill: parent
        acceptedButtons: Qt.LeftButton | Qt.RightButton
        onClicked: (m) => { if (m.button === Qt.LeftButton) c.activated() }
        onPressed: (m) => { if (m.button === Qt.RightButton) { const p = mapToItem(null, m.x, m.y); c.menuRequested(p.x, p.y) } }
    }
}
