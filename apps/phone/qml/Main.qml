import QtQuick
import QtQuick.Dialogs
import QtQuick.Window
import ShelfKit
import ShelfPhone

// The app Phone (docs/phone.md): switch it on, connect a phone with a QR code or six digits, see how it is and choose what it may do here.
Window {
    id: win
    objectName: "phoneWindow"
    width: Tokens.phoneAppWindowWidth; height: Tokens.phoneAppWindowHeight
    minimumWidth: Tokens.phoneAppMinWidth; minimumHeight: Tokens.phoneAppMinHeight
    flags: Qt.Window | Qt.FramelessWindowHint
    color: "transparent"
    visible: true
    title: Phone.state.paired ? Phone.state.name : qsTr("Phone")
    Look {}

    readonly property string page: !Phone.on ? "off" : !Phone.running ? "starting" : !Phone.state.paired ? "pair" : "phone"
    property string complaint
    Connections { target: Phone; function onComplained(what) { win.complaint = what; calm.restart() } }
    Timer { id: calm; interval: 6000; onTriggered: win.complaint = "" }

    Shortcut { sequences: [StandardKey.Close, "Ctrl+Q", "Meta+Q", "Meta+W"]; onActivated: win.close() }
    onClosing: if (Phone.state.pairing) Phone.stopPairing()

    Rectangle {
        anchors.fill: parent
        radius: Tokens.windowRadius
        color: Tokens.phoneAppContent

        Flickable {
            id: scroll
            Scroller { of: scroll }
            anchors { fill: parent; topMargin: header.height }
            contentHeight: pages.height + 2 * Tokens.phoneAppMargin
            boundsBehavior: Flickable.StopAtBounds
            clip: true
            Loader {
                id: pages
                x: Tokens.phoneAppMargin; y: 4
                width: scroll.width - 2 * x
                sourceComponent: win.page === "off" ? offPage : win.page === "starting" ? startingPage : win.page === "pair" ? pairPage : phonePage
            }
        }
        Component { id: offPage; OffPage {} }
        Component { id: startingPage; StartingPage {} }
        Component { id: pairPage; PairPage {} }
        Component { id: phonePage; PhonePage { onWantsUnpair: unpairSheet.open = true; onWantsFiles: chooser.open() } }

        Item {
            id: header
            width: parent.width; height: Tokens.phoneAppHeaderHeight
            WindowDragArea { anchors.fill: parent; window: win }
            TrafficLights {
                x: Tokens.settingsTrafficCenter - Tokens.trafficLightFirstCenterX
                y: Tokens.settingsTrafficCenter - Tokens.trafficLightDiameter / 2
                active: win.active
                onCloseClicked: win.close()
                onMinimizeClicked: win.showMinimized()
                onZoomClicked: win.visibility === Window.Maximized ? win.showNormal() : win.showMaximized()
            }
            Text {
                anchors.centerIn: parent
                text: qsTr("Phone")
                font: Tokens.headlineStyleFont
                color: Tokens.labelPrimary
            }
        }

        // a picture or a page dropped on the window goes to the phone
        DropArea {
            id: drop
            objectName: "dropArea"
            anchors.fill: parent
            enabled: Phone.state.connected === true && (Phone.able.includes("files") || Phone.able.includes("pages"))
            onEntered: (d) => { d.accepted = d.hasUrls }
            onDropped: (d) => { const own = d.getDataAsString("application/x-shelf-files"); d.accept(Qt.CopyAction); Phone.sendDropped(d.urls, own) }
        }
        Rectangle {
            visible: drop.containsDrag
            anchors { fill: parent; margins: Tokens.phoneAppDropInset }
            radius: Tokens.windowRadius - Tokens.phoneAppDropInset / 2
            color: Tokens.phoneAppDrop
            border { width: Tokens.phoneAppDropLine; color: Tokens.accent }
            Rectangle {
                anchors.centerIn: parent
                width: words.implicitWidth + 2 * Tokens.phoneAppMargin; height: words.implicitHeight + Tokens.phoneAppMargin
                radius: height / 2
                color: Tokens.accent
                Text { id: words; anchors.centerIn: parent; text: qsTr("Send to “%1”").arg(Phone.state.name || ""); font: Tokens.headlineStyleFont; color: Tokens.settingsLabelOnAccent }
            }
        }

        Rectangle {
            visible: win.complaint !== ""
            anchors { left: parent.left; right: parent.right; bottom: parent.bottom; margins: Tokens.phoneAppMargin }
            height: said.implicitHeight + Tokens.phoneAppMargin
            radius: Tokens.settingsGroupRadius
            color: Tokens.settingsMenu
            border { width: 1; color: Tokens.settingsMenuStroke }
            Accessible.role: Accessible.AlertMessage
            Accessible.name: win.complaint
            Text {
                id: said
                objectName: "complaint"
                anchors { left: parent.left; right: parent.right; margins: Tokens.phoneAppCardPadding; verticalCenter: parent.verticalCenter }
                text: win.complaint; font: Tokens.bodyFont; color: Tokens.labelPrimary; wrapMode: Text.Wrap
            }
        }
        FileDialog {
            id: chooser
            title: qsTr("Send to “%1”").arg(Phone.state.name || "")
            fileMode: FileDialog.OpenFiles
            onAccepted: Phone.send(selectedFiles)
        }
        Item {
            id: sheetHost
            anchors.fill: parent
        }
        AlertSheet {
            id: unpairSheet
            objectName: "unpairSheet"
            host: sheetHost
            symbol: "iphone"
            title: qsTr("Disconnect “%1”?").arg(Phone.state.name || "")
            message: qsTr("This computer and the phone forget each other. To connect them again you need a new code.")
            acceptText: qsTr("Disconnect")
            destructive: true
            onAccepted: { open = false; Phone.unpair() }
            onCanceled: open = false
            onCancelClicked: open = false
        }
    }
}
