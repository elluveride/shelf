import QtQuick
import ShelfKit

// One app in a list or grid: icon, name, subtitle, Get button, hairline under the text (macOS App Store lists).
Item {
    id: row
    property var app: ({})
    property bool separator: true
    signal openApp(string id)

    implicitHeight: Tokens.appStoreAppRowHeight

    MouseArea {   // first child: the Get button above it takes its own clicks
        anchors.fill: parent
        onClicked: row.openApp(row.app.id)
    }

    AppIconImage {
        id: icon
        anchors.verticalCenter: parent.verticalCenter
        appId: row.app.id || ""
        source: row.app.icon || ""
        size: Tokens.appStoreAppRowIcon
    }
    Column {
        anchors.left: icon.right
        anchors.leftMargin: Tokens.appStoreAppRowGap
        anchors.right: button.left
        anchors.rightMargin: Tokens.appStoreAppRowGap
        anchors.verticalCenter: parent.verticalCenter
        Text {
            width: parent.width
            text: row.app.name || ""
            horizontalAlignment: Text.AlignLeft
            font: Tokens.bodyStyleFont
            color: Tokens.labelPrimary
            elide: Text.ElideRight
        }
        Text {
            width: parent.width
            text: row.app.summary || ""
            horizontalAlignment: Text.AlignLeft
            font: Tokens.calloutStyleFont
            color: Tokens.labelSecondary
            elide: Text.ElideRight
            maximumLineCount: 2
            wrapMode: Text.Wrap
        }
    }
    GetButton {
        id: button
        anchors.right: parent.right
        anchors.verticalCenter: parent.verticalCenter
        appId: row.app.id || ""
    }
    Rectangle {
        visible: row.separator
        anchors.left: icon.right
        anchors.leftMargin: Tokens.appStoreAppRowGap
        anchors.right: parent.right
        anchors.bottom: parent.bottom
        height: Tokens.appStoreHairline
        color: Tokens.separator
    }
}
