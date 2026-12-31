import QtQuick
import ShelfKit

// What a careful user would want to know about a package of the AUR first (AurClient::warnings).
Column {
    id: box
    property var kinds: []
    property string prefix: ""       // whose they are, when several packages are listed
    spacing: Tokens.appStoreInfoCaptionGap
    visible: kinds.length > 0
    readonly property var texts: ({
        orphaned: qsTr("Nobody looks after this package (orphaned). Anybody could take it over."),
        outofdate: qsTr("It is marked as out of date."),
        "new": qsTr("It has been in the AUR for less than a month."),
        unused: qsTr("Hardly anybody uses it, so problems may not have been noticed."),
        maintainer: qsTr("Somebody else maintains it since you installed it. Look at the changes closely.")
    })
    Repeater {
        model: box.kinds
        Row {
            required property string modelData
            spacing: Tokens.appStoreTagPadding
            SFSymbol {
                id: sign
                anchors.verticalCenter: parent.verticalCenter
                name: "exclamationmark.triangle.fill"; pointSize: Tokens.appStoreWarningGlyph; color: Tokens.appStoreWarning
            }
            Text {
                width: box.width - sign.width - parent.spacing
                text: box.prefix + (box.texts[parent.modelData] || parent.modelData)
                textFormat: Text.PlainText
                font: Tokens.bodyFont
                color: Tokens.labelPrimary
                wrapMode: Text.Wrap
            }
        }
    }
}
