import QtQuick
import QtQuick.Controls.Basic as B
import QtQuick.Dialogs
import ShelfKit
import ShelfJarvis

// Composer: attached files (from "+", Finder's Ask Jarvis) as chips, "+" for a file or a screenshot, a growing text field in a capsule, and Send
// (Stop while Jarvis is answering). Return sends, Shift+Return adds a line.
Item {
    id: comp
    implicitHeight: col.implicitHeight + Tokens.jarvisAppComposerInset
    height: implicitHeight

    function focusField() { field.forceActiveFocus() }
    function submit() {
        if (Agent.busy) return
        if (field.text.trim() === "" && !Agent.attachments.length) return
        Agent.send(field.text)
        field.text = ""
    }
    Component.onCompleted: field.forceActiveFocus()

    Column {
        id: col
        x: Math.max(Tokens.jarvisAppContentMargin, (comp.width - Tokens.jarvisAppContentMaxWidth) / 2)
        y: Tokens.jarvisAppComposerInset / 2
        width: Math.min(Tokens.jarvisAppContentMaxWidth, comp.width - 2 * Tokens.jarvisAppContentMargin)
        spacing: Tokens.jarvisAppChipGap

        Flow {
            width: parent.width
            visible: Agent.attachments.length > 0
            spacing: Tokens.jarvisAppChipGap
            Repeater {
                model: Agent.attachments
                Rectangle {
                    required property string modelData
                    required property int index
                    objectName: "attachment-" + index
                    width: chipRow.implicitWidth + 2 * Tokens.jarvisAppChipPadX
                    readonly property bool picture: Agent.isPicture(modelData)
                    height: picture ? Tokens.jarvisAppChipPictureHeight : Tokens.jarvisAppChipHeight
                    radius: picture ? Tokens.controlRadius : height / 2
                    color: Tokens.jarvisAppChip
                    Accessible.role: Accessible.Grouping
                    Accessible.name: modelData.split("/").pop()
                    Row {
                        id: chipRow
                        anchors.centerIn: parent
                        spacing: Tokens.jarvisAppNoticeGap
                        Image {
                            objectName: "attachmentPicture"
                            visible: picture
                            anchors.verticalCenter: parent.verticalCenter
                            height: Tokens.jarvisAppChipPictureHeight - Tokens.jarvisAppChipPadX; width: height
                            source: picture ? "image://attached/" + encodeURIComponent(modelData) : ""
                            sourceSize: Qt.size(2 * width, 2 * height)
                            fillMode: Image.PreserveAspectCrop
                            autoTransform: true
                            asynchronous: true
                        }
                        SFSymbol { visible: !picture; anchors.verticalCenter: parent.verticalCenter; name: "doc"; color: Tokens.labelSecondary; pointSize: Tokens.jarvisAppPinGlyph + 2 }
                        Text { anchors.verticalCenter: parent.verticalCenter; text: modelData.split("/").pop(); font: Tokens.subheadlineStyleFont; color: Tokens.labelPrimary }
                        SFSymbol {
                            anchors.verticalCenter: parent.verticalCenter
                            name: "xmark"; color: Tokens.labelSecondary; pointSize: Tokens.jarvisAppPinGlyph
                            Accessible.role: Accessible.Button
                            Accessible.name: qsTr("Remove %1").arg(modelData.split("/").pop())
                            Accessible.onPressAction: Agent.removeAttachment(index)
                            TapHandler { onTapped: Agent.removeAttachment(index) }
                        }
                    }
                }
            }
        }

        Item {
            width: parent.width
            height: capsule.height
            Rectangle {
                id: plus
                objectName: "plusButton"
                anchors.bottom: parent.bottom
                anchors.bottomMargin: (Tokens.jarvisAppComposerMinHeight - height) / 2
                width: Tokens.jarvisAppPlusSize; height: width; radius: width / 2
                color: plusArea.pressed || plusMenu.visible ? Tokens.jarvisAppChip : Tokens.jarvisAppComposer
                border.width: 1
                border.color: Tokens.jarvisAppComposerStroke
                activeFocusOnTab: true
                Accessible.role: Accessible.ButtonMenu
                Accessible.name: qsTr("Attach")
                Accessible.onPressAction: plusMenu.open()
                Keys.onSpacePressed: plusMenu.open()
                Keys.onReturnPressed: plusMenu.open()
                SFSymbol { anchors.centerIn: parent; name: "plus"; pointSize: Tokens.jarvisAppPlusGlyph; color: Tokens.labelPrimary }
                FocusRing { target: plus }
                MouseArea { id: plusArea; anchors.fill: parent; onPressed: plusMenu.open() }
                B.Popup {
                    id: plusMenu
                    objectName: "plusMenu"
                    focus: true
                    modal: true; dim: false
                    padding: 5
                    y: -height - 6
                    property bool chosen: false
                    onAboutToShow: { chosen = false; plusList.at = -1 }
                    enter: MenuEnter {}
                    exit: MenuExit { chosen: plusMenu.chosen }
                    background: Rectangle { radius: Tokens.menuRadius; color: Tokens.settingsMenu; border.width: 1; border.color: Tokens.settingsMenuStroke }
                    contentItem: MenuList {
                        id: plusList
                        focus: true
                        open: plusMenu.visible
                        textLeft: 12
                        items: [{ text: qsTr("Attach File\u2026"), symbol: "doc" }, { text: qsTr("Take Screenshot"), symbol: "camera.viewfinder" }]
                        onPicked: (i) => { plusMenu.chosen = true; plusMenu.close(); if (i === 0) chooser.open(); else Agent.attachScreenshot() }
                        onDroppedOutside: plusMenu.close()
                    }
                    onClosed: field.forceActiveFocus()
                }
                FileDialog {
                    id: chooser
                    title: qsTr("Attach to Your Question")
                    fileMode: FileDialog.OpenFiles
                    onAccepted: Agent.attach(selectedFiles.map(String))
                }
            }
            Rectangle {
                id: capsule
                x: Tokens.jarvisAppPlusSize + Tokens.jarvisAppPlusGap
                width: parent.width - x
                height: Math.min(Tokens.jarvisAppComposerMaxHeight, Math.max(Tokens.jarvisAppComposerMinHeight, field.contentHeight + 2 * Tokens.jarvisAppBubblePadY))
                radius: Math.min(Tokens.jarvisAppComposerRadius, height / 2)
                color: Tokens.jarvisAppComposer
                border.width: 1
                border.color: field.activeFocus ? Tokens.accent : Tokens.jarvisAppComposerStroke

                Flickable {
                    id: flick
                    Scroller { of: flick }
                    x: Tokens.jarvisAppComposerPadX
                    width: parent.width - x - send.width - Tokens.jarvisAppComposerPadX
                    height: parent.height - 2 * Tokens.jarvisAppBubblePadY
                    anchors.verticalCenter: parent.verticalCenter
                    contentHeight: field.contentHeight
                    clip: true
                    interactive: contentHeight > height
                    TextEdit {
                        id: field
                        objectName: "composerField"
                        width: flick.width
                        wrapMode: TextEdit.Wrap
                        font: Tokens.bodyStyleFont
                        color: Tokens.labelPrimary
                        selectionColor: Tokens.textHighlight; selectedTextColor: color
                        selectByMouse: true
                        Keys.onPressed: (e) => {
                            if ((e.key === Qt.Key_Return || e.key === Qt.Key_Enter) && !(e.modifiers & Qt.ShiftModifier)) {
                                comp.submit()
                                e.accepted = true
                            } else if (e.key === Qt.Key_Tab || e.key === Qt.Key_Backtab) {   // on to the buttons; a question needs no tab
                                const next = field.nextItemInFocusChain(e.key === Qt.Key_Tab)
                                if (next) next.forceActiveFocus(Qt.TabFocusReason)
                                e.accepted = true
                            }
                        }
                        Text {
                            visible: field.text === ""
                            text: Agent.attachments.length === 1 ? (Agent.isPicture(Agent.attachments[0]) ? qsTr("Ask about this picture…") : qsTr("Ask about this file…"))
                                  : Agent.attachments.length ? qsTr("Ask about these files…")
                                  : Agent.currentId ? qsTr("Ask a follow-up") : qsTr("Ask Jarvis")
                            font: field.font
                            color: Tokens.labelTertiary
                        }
                    }
                }
                Rectangle {
                    id: send
                    objectName: Agent.busy ? "stopButton" : "sendButton"
                    readonly property bool can: Agent.busy || field.text.trim() !== "" || Agent.attachments.length > 0
                    anchors { right: parent.right; rightMargin: (Tokens.jarvisAppComposerMinHeight - height) / 2; bottom: parent.bottom; bottomMargin: (Tokens.jarvisAppComposerMinHeight - height) / 2 }
                    width: Tokens.jarvisAppSendSize; height: width; radius: width / 2
                    color: can ? Tokens.accent : Tokens.jarvisAppChip
                    SFSymbol {
                        anchors.centerIn: parent
                        name: Agent.busy ? "stop.fill" : "arrow.up"
                        color: send.can ? Tokens.settingsLabelOnAccent : Tokens.labelTertiary
                        pointSize: Tokens.jarvisAppHeaderGlyph - 2
                    }
                    TapHandler { onTapped: Agent.busy ? Agent.cancel() : comp.submit() }
                }
            }
        }
    }
}
