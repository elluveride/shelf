import QtQuick
import ShelfKit
import ShelfPhone

// The connected phone: how it is, what to do with it, and a switch for everything it may do here
Column {
    id: page
    signal wantsUnpair()
    signal wantsFiles()
    spacing: Tokens.phoneAppGap
    readonly property var s: Phone.state
    readonly property bool there: s.connected === true

    Group {
        Item {
            width: parent.width
            height: Math.max(glyph.height, words.height) + 2 * Tokens.phoneAppCardPadding
            SFSymbol { id: glyph; x: Tokens.phoneAppCardPadding; anchors.verticalCenter: parent.verticalCenter; name: "iphone"; pointSize: Tokens.phoneAppGlyph; color: Tokens.labelPrimary }
            Column {
                id: words
                anchors { left: glyph.right; leftMargin: Tokens.phoneAppGap; right: battery.left; rightMargin: Tokens.phoneAppGap; verticalCenter: parent.verticalCenter }
                spacing: 2
                Text { objectName: "phoneName"; Accessible.role: Accessible.StaticText; Accessible.name: text; width: parent.width; elide: Text.ElideRight; text: page.s.name || ""; font: Tokens.title3StyleEmphasizedFont; color: Tokens.labelPrimary }
                Row {
                    spacing: Tokens.settingsStatusGap
                    Rectangle {
                        anchors.verticalCenter: parent.verticalCenter
                        width: Tokens.settingsStatusDot; height: width; radius: width / 2
                        color: page.there ? Tokens.settingsStatusOn : Tokens.settingsStatusOff
                    }
                    Text {
                        objectName: "phoneStatus"
                        Accessible.role: Accessible.StaticText; Accessible.name: text
                        text: !page.there ? (page.s.trouble === "network" ? qsTr("No home network") : qsTr("Not connected")) : page.s.system ? qsTr("Connected, %1").arg(page.s.system) : qsTr("Connected")
                        font: Tokens.subheadlineStyleFont; color: Tokens.labelSecondary
                    }
                }
            }
            Row {
                id: battery
                visible: page.there && page.s.battery !== undefined
                anchors { right: parent.right; rightMargin: Tokens.phoneAppCardPadding; verticalCenter: parent.verticalCenter }
                spacing: 4
                SFSymbol { visible: page.s.charging === true; anchors.verticalCenter: parent.verticalCenter; name: "bolt.fill"; pointSize: Tokens.subheadlineStyleFont.pixelSize; color: Tokens.labelSecondary }
                Text { objectName: "phoneBattery"; Accessible.role: Accessible.StaticText; Accessible.name: page.s.charging ? qsTr("Battery %1, charging").arg(text) : qsTr("Battery %1").arg(text); text: qsTr("%1 %").arg(page.s.battery === undefined ? 0 : page.s.battery); font: Tokens.bodyFont; color: page.s.battery <= 20 && !page.s.charging ? Tokens.widgetBatteryLow : Tokens.labelSecondary }
            }
        }
    }

    Flow {
        width: parent.width
        spacing: Tokens.phoneAppHeroGap
        Repeater {
            model: [{ id: "messages", text: qsTr("Messages"), show: Phone.able.includes("sms.read") },
                    { id: "screen", text: qsTr("Show Screen"), show: Phone.able.includes("screen") },
                    { id: "camera", text: qsTr("Use as Camera"), show: Phone.able.includes("camera") },
                    { id: "files", text: qsTr("Send Files…"), show: Phone.able.includes("files") },
                    { id: "scan", text: qsTr("Scan a Document"), show: Phone.able.includes("files") && Phone.able.includes("scan") },
                    { id: "ring", text: page.s.ringing ? qsTr("Stop Ringing") : qsTr("Ring Phone"), show: Phone.able.includes("ring") }]
            PushButton {
                required property var modelData
                objectName: "do-" + modelData.id
                visible: modelData.show
                capsule: true
                text: modelData.text
                Accessible.role: Accessible.Button; Accessible.name: text; Accessible.onPressAction: clicked()
                onClicked: modelData.id === "messages" ? Phone.openMessages() : modelData.id === "screen" ? Phone.openScreen() : modelData.id === "camera" ? Phone.openCamera() : modelData.id === "ring" ? Phone.ring(!page.s.ringing) : modelData.id === "scan" ? Phone.scan() : page.wantsFiles()
            }
        }
    }

    Repeater {
        model: Phone.transfers
        Group {
            id: box
            required property var modelData
            readonly property var t: modelData
            width: page.width
            Item {
                width: parent.width
                height: info.height + 2 * Tokens.settingsGroupPadding
                Column {
                    id: info
                    x: Tokens.settingsGroupPadding; y: x
                    width: parent.width - x - actions.width - 2 * Tokens.settingsGroupPadding
                    spacing: 4
                    Text {
                        width: parent.width; elide: Text.ElideMiddle
                        text: box.t.count === 1 ? box.t.names[0] : qsTr("%1 and %2 more").arg(box.t.names[0]).arg(box.t.count - 1)
                        textFormat: Text.PlainText
                        font: Tokens.bodyFont; color: Tokens.labelPrimary
                    }
                    Rectangle {
                        visible: box.t.state === "moving" || box.t.state === "paused"
                        width: parent.width; height: Tokens.phoneAppBarHeight; radius: height / 2
                        color: Tokens.settingsControl
                        Rectangle { width: parent.width * Math.min(1, box.t.done / Math.max(1, box.t.total)); height: parent.height; radius: height / 2; color: box.t.state === "paused" ? Tokens.labelTertiary : Tokens.accent }
                        Accessible.role: Accessible.ProgressBar
                        Accessible.name: qsTr("%1 percent").arg(Math.round(100 * box.t.done / Math.max(1, box.t.total)))
                    }
                    Text {
                        width: parent.width; elide: Text.ElideRight
                        text: box.t.state === "asking" ? qsTr("The phone would like to share this, %1").arg(Phone.size(box.t.total)) : box.t.state === "waiting" ? qsTr("Waiting for a yes on the phone")
                              : box.t.state === "paused" ? qsTr("Goes on when the phone is back") : qsTr("%1 of %2").arg(Phone.size(box.t.done)).arg(Phone.size(box.t.total))
                        font: Tokens.subheadlineStyleFont; color: Tokens.labelSecondary
                    }
                }
                Row {
                    id: actions
                    anchors { right: parent.right; rightMargin: Tokens.settingsGroupPadding; verticalCenter: parent.verticalCenter }
                    spacing: Tokens.settingsTrailSpacing
                    PushButton {
                        visible: box.t.state === "asking"; primary: true; text: qsTr("Accept")
                        Accessible.role: Accessible.Button; Accessible.name: text; Accessible.onPressAction: clicked()
                        onClicked: Phone.answerFiles(box.t.id, true)
                    }
                    PushButton {
                        text: box.t.state === "asking" ? qsTr("Decline") : qsTr("Stop")
                        Accessible.role: Accessible.Button; Accessible.name: text; Accessible.onPressAction: clicked()
                        onClicked: box.t.state === "asking" ? Phone.answerFiles(box.t.id, false) : Phone.stopFiles(box.t.id)
                    }
                }
            }
        }
    }

    SectionHeader { text: qsTr("Use on This Computer"); first: true }
    Group {
        Repeater {
            model: [{ id: "notifications", label: qsTr("Notifications"), detail: qsTr("Shown like any other here, and they follow your Focus.") },
                    { id: "messages", label: qsTr("Messages"), need: "sms.read", detail: qsTr("Texts and group messages. RCS chats of Google Messages are hidden from other apps by Android.") },
                    { id: "calls", label: qsTr("Calls"), detail: qsTr("See who is calling. The call itself stays on the phone.") },
                    { id: "files", label: qsTr("Files"), detail: qsTr("Files from the phone go to Downloads after you said yes.") },
                    { id: "clipboard", label: qsTr("Shared Clipboard"), detail: qsTr("What you copy here can be pasted on the phone, and the other way round. Passwords marked as secret are left out.") },
                    { id: "pages", label: qsTr("Web Pages"), detail: qsTr("A page sent from the phone is offered here, never opened by itself.") },
                    { id: "media", label: qsTr("Now Playing"), detail: qsTr("What plays on the phone appears in Control Center.") },
                    { id: "screen", label: qsTr("Screen"), detail: qsTr("See the phone's screen in a window. Android asks on the phone each time.") },
                    { id: "camera", label: qsTr("Camera"), detail: qsTr("The phone's camera for apps on this computer, while its window is open.") }]
            SettingRow {
                id: row
                required property var modelData
                required property int index
                label: modelData.label
                detail: page.there && !(page.s.can || []).includes(modelData.need || modelData.id) ? modelData.detail + " " + qsTr("Not allowed on the phone yet.") : modelData.detail
                topSeparator: index > 0
                Switch {
                    objectName: "switch-" + row.modelData.id
                    checked: !!(page.s.on || {})[row.modelData.id]
                    Accessible.role: Accessible.CheckBox; Accessible.name: row.modelData.label
                    Accessible.checkable: true; Accessible.checked: checked
                    Accessible.onPressAction: toggled(!checked)
                    onToggled: (on) => Phone.setFeature(row.modelData.id, on)
                }
            }
        }
    }
    PowerRow {}
    PushButton {
        objectName: "unpair"
        anchors.right: parent.right
        destructive: true
        text: qsTr("Disconnect This Phone…")
        Accessible.role: Accessible.Button; Accessible.name: text; Accessible.onPressAction: clicked()
        onClicked: page.wantsUnpair()
    }
}
