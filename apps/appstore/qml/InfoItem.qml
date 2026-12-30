import QtQuick
import ShelfKit

// One cell of the product page's Information grid: caption over value.
Column {
    id: info
    property string caption
    property string value
    property string link: ""
    readonly property bool web: /^https?:\/\//.test(link)      // it comes from whoever made the package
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
        textFormat: Text.PlainText
        font: Tokens.bodyStyleFont
        color: info.web ? Tokens.accent : Tokens.labelPrimary
        wrapMode: Text.Wrap
        maximumLineCount: 3
        elide: Text.ElideRight
        MouseArea {
            enabled: info.web
            anchors.fill: parent
            cursorShape: enabled ? Qt.PointingHandCursor : Qt.ArrowCursor
            onClicked: Qt.openUrlExternally(info.link)
        }
    }
}
