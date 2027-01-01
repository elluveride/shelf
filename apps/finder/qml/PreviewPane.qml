import QtQuick
import ShelfKit
import ShelfFinder

// Preview of one item (column view's last column, gallery's info pane): large icon/thumbnail, name, kind and
// size, then the "Information" rows.
Item {
    id: pp
    required property var entry
    readonly property var info: entry ? FileOps.info(entry.targetUrl || entry.url) : ({})
    clip: true

    Column {
        x: 16; y: 20
        width: parent.width - 32
        spacing: 6
        FileIcon {
            anchors.horizontalCenter: parent.horizontalCenter
            size: Tokens.finderPreviewImage
            url: pp.entry ? pp.entry.url : ""; name: pp.entry ? pp.entry.name : ""; path: pp.entry ? pp.entry.path : ""
            mime: pp.entry ? pp.entry.mime : ""; appIcon: pp.entry ? pp.entry.appIcon : ""
            iconName: pp.entry ? pp.entry.iconName : ""; isLink: pp.entry ? pp.entry.isLink : false
            isDir: pp.entry ? pp.entry.isDir : false; thumbable: pp.entry ? pp.entry.thumbable : false
        }
        Item { width: 1; height: 6 }
        Text {
            width: parent.width
            horizontalAlignment: Text.AlignHCenter
            text: pp.info.name || ""
            font: Tokens.headlineStyleFont
            color: Tokens.labelPrimary
            wrapMode: Text.WrapAnywhere
            maximumLineCount: 2
            elide: Text.ElideRight   // with several lines Qt knows no other
        }
        Text {
            width: parent.width
            horizontalAlignment: Text.AlignHCenter
            text: (pp.info.kind || "") + (pp.info.shortSize && pp.info.shortSize !== "--" ? " \u2013 " + pp.info.shortSize : "")
            font: Tokens.subheadlineStyleFont
            color: Tokens.labelSecondary
        }
        Item { width: 1; height: 10 }
        Text { text: "Information"; font: Tokens.headlineStyleFont; color: Tokens.labelPrimary }
        Rectangle { width: parent.width; height: 1; color: Tokens.finderDivider }
        Repeater {
            model: [["Created", "created"], ["Modified", "modified"], ["Where", "where"]]   // the rows stay, their texts change
            Item {
                required property var modelData
                width: parent.width; height: Math.max(k.height, v.height) + 6
                Text { id: k; text: parent.modelData[0]; font: Tokens.subheadlineStyleFont; color: Tokens.labelSecondary }
                Text {
                    id: v
                    anchors.right: parent.right
                    width: parent.width - 80
                    horizontalAlignment: Text.AlignRight
                    text: pp.info[parent.modelData[1]] || "--"
                    font: Tokens.subheadlineStyleFont; color: Tokens.labelPrimary
                    wrapMode: Text.Wrap
                }
            }
        }
    }
}
