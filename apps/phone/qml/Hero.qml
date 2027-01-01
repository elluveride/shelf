import QtQuick
import ShelfKit
import ShelfPhone

// The picture, the title and the words a page begins with
Column {
    property string icon: "phone"
    property alias title: title.text
    property alias text: words.text
    width: parent ? parent.width : 0
    spacing: Tokens.phoneAppHeroGap
    AppIcon { name: parent.icon; size: Tokens.phoneAppHeroIcon; anchors.horizontalCenter: parent.horizontalCenter }
    Text {
        id: title
        objectName: "heroTitle"
        width: parent.width
        horizontalAlignment: Text.AlignHCenter; wrapMode: Text.Wrap
        font: Tokens.title2StyleEmphasizedFont; color: Tokens.labelPrimary
    }
    Text {
        id: words
        visible: text !== ""
        width: parent.width
        horizontalAlignment: Text.AlignHCenter; wrapMode: Text.Wrap
        font: Tokens.bodyStyleFont; color: Tokens.labelSecondary
    }
}
