import QtQuick
import ShelfKit

// Centered placeholder: symbol, title, subtitle (no results, nothing to update, catalog still loading).
Column {
    id: empty
    property string symbol: ""
    property string title: ""
    property string subtitle: ""
    property bool busy: false
    property string action: ""      // a button under the text
    signal actionClicked()
    spacing: Tokens.appStoreHeroTitleGap
    Accessible.role: Accessible.StaticText
    Accessible.name: subtitle !== "" ? title + ". " + subtitle : title

    SFSymbol {
        visible: empty.symbol !== "" && !empty.busy
        anchors.horizontalCenter: parent.horizontalCenter
        name: empty.symbol
        pointSize: Tokens.appStoreEmptySymbol
        color: Tokens.labelTertiary
    }
    Item {
        visible: empty.busy
        anchors.horizontalCenter: parent.horizontalCenter
        width: Tokens.appStoreRingSize; height: width
        GetButton { anchors.centerIn: parent; busyOverride: true; label: " " }
    }
    Text {
        width: parent.width
        horizontalAlignment: Text.AlignHCenter
        text: empty.title
        font: Tokens.title2StyleEmphasizedFont
        color: Tokens.labelPrimary
        wrapMode: Text.Wrap
    }
    Text {
        visible: text !== ""
        width: parent.width
        horizontalAlignment: Text.AlignHCenter
        text: empty.subtitle
        font: Tokens.bodyStyleFont
        color: Tokens.labelSecondary
        wrapMode: Text.Wrap
    }
    GetButton {
        visible: empty.action !== "" && !empty.busy
        anchors.horizontalCenter: parent.horizontalCenter
        large: true
        label: empty.action
        onClicked: empty.actionClicked()
    }
}
