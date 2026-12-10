import QtQuick
import ShelfKit

// One cell of the product page's Information grid: caption over value.
Column {
    id: info
    property string caption
    property string value
    property string link: ""
    spacing: Tokens.appStoreInfoCaptionGap
    visible: value !== ""

    Text {
        width: parent.width
        text: info.caption
        font: Tokens.calloutStyleFont
        color: Tokens.labelSecondary
        elide: Text.ElideRight
    }
    Text {
        width: parent.width
        text: info.value
        font: Tokens.bodyStyleFont
        color: info.link !== "" ? Tokens.accent : Tokens.labelPrimary
        wrapMode: Text.Wrap
        maximumLineCount: 3
        elide: Text.ElideRight
        MouseArea {
            enabled: info.link !== ""
            anchors.fill: parent
            cursorShape: enabled ? Qt.PointingHandCursor : Qt.ArrowCursor
            onClicked: Qt.openUrlExternally(info.link)
        }
    }
}
