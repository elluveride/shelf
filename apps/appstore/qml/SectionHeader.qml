import QtQuick
import ShelfKit

// Section header: bold title, optional "See All" link on the right.
Item {
    id: header
    property string text
    property string action: ""
    signal actionClicked()
    implicitHeight: label.implicitHeight

    Text {
        id: label
        width: parent.width - (link.visible ? link.width + Tokens.appStoreAppRowGap : 0)
        text: header.text
        font: Tokens.appStoreSectionTitleFont
        color: Tokens.labelPrimary
        elide: Text.ElideRight
    }
    Text {
        id: link
        visible: header.action !== ""
        anchors.right: parent.right
        anchors.baseline: label.baseline
        text: header.action
        font: Tokens.bodyStyleFont
        color: Tokens.accent
        MouseArea {
            anchors.fill: parent
            anchors.margins: -Tokens.appStoreHitSlop
            cursorShape: Qt.PointingHandCursor
            onClicked: header.actionClicked()
        }
    }
}
