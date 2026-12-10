import QtQuick
import ShelfKit
import ShelfQuickLook

// Quick Look title bar (27-Golden-Gate-Finder-Quick-Look.png): close and full-screen discs at the left, the file
// name, then Markup / Rotate / Share and the "Open with <App>" capsule at the right.
Item {
    id: bar
    property var window

    WindowDragArea {
        window: bar.window
        zoomOnDoubleClick: false
        anchors.fill: parent
        onDoubleClicked: bar.window.toggleFullScreen()
    }

    DiscButton {
        x: Tokens.quicklookCloseCenterX - width / 2
        anchors.verticalCenter: parent.verticalCenter
        symbol: "xmark"
        onClicked: quickLook.hide()
    }
    DiscButton {
        x: Tokens.quicklookCloseCenterX + Tokens.quicklookClosePitch - width / 2
        anchors.verticalCenter: parent.verticalCenter
        symbol: "arrow.up.left.and.arrow.down.right"
        onClicked: bar.window.toggleFullScreen()
    }
    Text {
        x: Tokens.quicklookTitleX
        anchors.verticalCenter: parent.verticalCenter
        width: Math.max(0, tools.x - x - Tokens.quicklookToolPitch / 2)
        text: quickLook.fileName
        elide: Text.ElideMiddle
        font.family: Tokens.fontFamilyText
        font.pixelSize: Tokens.quicklookTitleFontSize
        font.weight: Font.Bold
        color: Tokens.quicklookTitle
    }

    Row {
        id: tools
        anchors.right: open.left
        anchors.rightMargin: Tokens.quicklookToolToButton - Tokens.quicklookToolPitch / 2
        anchors.verticalCenter: parent.verticalCenter
        ToolIcon {
            visible: quickLook.kind === "image" || quickLook.kind === "pdf"
            symbol: "pencil.tip.crop.circle"
            tip: qsTr("Markup")
        }
        ToolIcon {
            visible: quickLook.kind === "image"
            symbol: "rotate.left"
            tip: qsTr("Rotate Left")
            onClicked: bar.window.rotationSteps = (bar.window.rotationSteps + 1) % 4
        }
        ToolIcon {
            symbol: "square.and.arrow.up"
            tip: qsTr("Share")
            onClicked: { quickLook.copyFile(); copied.restart() }
        }
    }

    Rectangle {
        id: open
        anchors.right: parent.right
        anchors.rightMargin: Tokens.quicklookButtonRight
        anchors.verticalCenter: parent.verticalCenter
        height: Tokens.quicklookButtonHeight
        width: openLabel.implicitWidth + 2 * Tokens.quicklookButtonPadding
        radius: height / 2
        color: openTap.pressed || openHover.hovered ? Tokens.quicklookButtonHover : Tokens.quicklookButton
        Text {
            id: openLabel
            anchors.centerIn: parent
            text: copied.running ? qsTr("Copied")
                  : quickLook.appName ? qsTr("Open with %1").arg(quickLook.appName) : qsTr("Open")
            font: Tokens.bodyFont
            color: Tokens.quicklookButtonText
        }
        HoverHandler { id: openHover }
        TapHandler { id: openTap; onTapped: quickLook.openDefault() }
    }
    Timer { id: copied; interval: 1200 }
}
