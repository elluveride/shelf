import QtQuick
import ShelfKit

// One app in a list or grid: icon, name, subtitle, Get button, hairline under the text (macOS App Store lists).
Item {
    id: row
    property var app: ({})
    property bool separator: true
    property bool showSource: false
    readonly property string progressText: store.revision >= 0 && app.id ? store.statusText(app.id) : ""
    signal openApp(string id)

    implicitHeight: Tokens.appStoreAppRowHeight

    Accessible.role: Accessible.ListItem
    Accessible.name: [app.name || "", showSource ? app.sourceLabel || "" : ""].filter(s => s !== "").join(", ")
    Accessible.onPressAction: openApp(app.id)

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
        Row {
            width: parent.width
            spacing: Tokens.appStoreTagPadding
            Text {
                width: Math.min(implicitWidth, parent.width - (tag.visible ? tag.width + parent.spacing : 0) - (sign.visible ? sign.width + parent.spacing : 0))
                text: row.app.name || ""
                textFormat: Text.PlainText
                horizontalAlignment: Text.AlignLeft
                font: Tokens.bodyStyleFont
                color: Tokens.labelPrimary
                elide: Text.ElideRight
            }
            SourceTag { id: tag; anchors.verticalCenter: parent.verticalCenter; text: row.showSource ? row.app.sourceLabel || "" : "" }
            SFSymbol {      // orphaned, new, out of date, hardly used: the product page says which
                id: sign
                visible: (row.app.warnings || []).length > 0
                anchors.verticalCenter: parent.verticalCenter
                name: "exclamationmark.triangle.fill"; pointSize: Tokens.appStoreWarningGlyph; color: Tokens.appStoreWarning
            }
        }
        Text {
            width: parent.width
            text: row.progressText || row.app.summary || ""
            textFormat: Text.PlainText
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
