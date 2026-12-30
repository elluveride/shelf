import QtQuick
import ShelfKit

// What the last AUR build said, line by line; it follows the end until somebody scrolls up.
Sheet {
    id: sheet
    property string name: ""
    property bool follow: true
    scrim: Tokens.appStoreQuestionDim
    radius: Tokens.windowRadius
    color: Tokens.appStoreContent
    borderColor: Tokens.portalDialogStroke
    panelWidth: Math.min(Tokens.appStoreLogWidth, width - 2 * Tokens.appStoreReviewMargin)
    panelHeight: Math.min(Tokens.appStoreLogHeight, height - 2 * Tokens.appStoreReviewMargin)
    onDismissed: open = false
    onOpenChanged: if (open) { follow = true; list.forceActiveFocus(); list.positionViewAtEnd() }

    Item {
        anchors.fill: parent
        anchors.margins: Tokens.appStoreReviewInset
        Text {
            id: title
            width: parent.width
            text: qsTr("Build Log of “%1”").arg(sheet.name)
            textFormat: Text.PlainText
            font: Tokens.appStoreSectionTitleFont
            color: Tokens.labelPrimary
            elide: Text.ElideRight
        }
        Rectangle {
            anchors { top: title.bottom; topMargin: Tokens.appStoreReviewGap; left: parent.left; right: parent.right; bottom: foot.top; bottomMargin: Tokens.appStoreReviewGap }
            radius: Tokens.appStoreRowRadius
            color: Tokens.appStoreCodeBackground
            border.width: Tokens.appStoreHairline
            border.color: Tokens.separator
            clip: true
            ListView {
                id: list
                objectName: "buildLog"
                Scroller { of: list }
                anchors.fill: parent
                anchors.margins: Tokens.appStoreHairline
                clip: true
                boundsBehavior: Flickable.StopAtBounds
                topMargin: Tokens.appStoreReviewCodeInset; bottomMargin: topMargin
                model: sheet.shown ? store.buildLog : null
                keyNavigationEnabled: false
                currentIndex: -1
                onContentYChanged: sheet.follow = atYEnd
                onCountChanged: if (sheet.follow) Qt.callLater(positionViewAtEnd)
                Keys.onEscapePressed: sheet.open = false
                Accessible.role: Accessible.List
                Accessible.name: title.text
                delegate: Text {
                    required property string line
                    width: list.width
                    leftPadding: Tokens.appStoreReviewCodeInset; rightPadding: leftPadding
                    Accessible.role: Accessible.StaticText
                    Accessible.name: line
                    text: line
                    textFormat: Text.PlainText
                    font.family: Tokens.fontFamilyMono
                    font.pixelSize: Tokens.calloutStyleFont.pixelSize
                    color: Tokens.labelPrimary
                    wrapMode: Text.WrapAnywhere
                }
            }
        }
        Item {
            id: foot
            anchors { left: parent.left; right: parent.right; bottom: parent.bottom }
            height: Tokens.portalDialogButtonHeight
            TextLink {
                anchors.verticalCenter: parent.verticalCenter
                font: Tokens.bodyFont
                text: qsTr("Open as a File")
                onClicked: Qt.openUrlExternally("file://" + encodeURI(store.buildLog.file))
            }
            PillButton { anchors.right: parent.right; large: true; lit: true; text: qsTr("Done"); onClicked: sheet.open = false }
        }
    }
}
