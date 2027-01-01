import QtQuick
import ShelfKit

// Before anything of an AUR package runs: who made it, what comes along, and its build files as they are (store.review). An update opens
// with what changed. Only a click on the button agrees, and only after the sheet has been in sight for a moment; Return doesn't.
Sheet {
    id: sheet
    readonly property var now: store.review
    property var r: ({})                    // keeps its contents while it fades out
    readonly property var bases: r.bases || []
    property int base: 0
    property int file: 0
    property bool whole: false
    property bool armed: false
    property bool seen: false               // the same review again (another provider was chosen)
    readonly property var current: ((bases[base] || {}).files || [])[file] || ({})
    readonly property bool compared: current.state === "changed"
    readonly property var code: compared && !whole ? current.diff || [] : current.lines || []
    readonly property var added: bases.filter(b => b.dependency).map(b => b.names.join(", "))

    onNowChanged: {
        const again = seen
        seen = !!now.id
        if (!seen) {
            armed = false
            arming.stop()
            return
        }
        r = now
        base = 0
        whole = false
        const files = (now.bases[0] || {}).files || []
        file = Math.max(0, files.findIndex(f => f.state === "changed" && f.name !== ".SRCINFO"))
        if (!again) {
            arming.restart()
            Qt.callLater(focusCode)
        }
    }
    function focusCode() { codeView.forceActiveFocus() }
    open: !!now.id
    scrim: Tokens.appStoreQuestionDim
    radius: Tokens.windowRadius
    color: Tokens.appStoreContent
    borderColor: Tokens.portalDialogStroke
    panelWidth: Math.min(Tokens.appStoreReviewWidth, width - 2 * Tokens.appStoreReviewMargin)
    panelHeight: Math.min(Tokens.appStoreReviewHeight, height - 2 * Tokens.appStoreReviewMargin)
    Timer { id: arming; interval: Tokens.appStoreReviewArmMs; onTriggered: sheet.armed = true }

    Item {
        anchors.fill: parent
        anchors.margins: Tokens.appStoreReviewInset
        Accessible.role: Accessible.Grouping     // (a Dialog would shift every position a screen reader is told)
        Accessible.name: title.text
        Keys.onEscapePressed: store.answerReview(false)

        Column {
            id: head
            width: parent.width
            spacing: Tokens.appStoreReviewGap
            Text {
                id: title
                width: parent.width
                text: sheet.r.update ? qsTr("Update “%1” from the AUR?").arg(sheet.r.name || "") : qsTr("Build “%1” from the AUR?").arg(sheet.r.name || "")
                textFormat: Text.PlainText
                font: Tokens.appStoreSectionTitleFont
                color: Tokens.labelPrimary
                elide: Text.ElideRight
            }
            Text {
                width: parent.width
                text: qsTr("This is the code of a stranger. Nobody at Arch Linux or Shelf has checked it. If you agree, these files run on this computer, without access to your home folder, and the finished package is installed with administrator rights.")
                      + " " + (sheet.r.update && (sheet.bases[0] || {}).known ? qsTr("You see what changed since you installed it.") : qsTr("Read them first."))
                textFormat: Text.PlainText
                font: Tokens.bodyFont
                color: Tokens.labelPrimary
                wrapMode: Text.Wrap
            }
            Repeater {
                model: sheet.bases
                Warnings {
                    required property var modelData
                    width: head.width
                    kinds: modelData.warnings
                    prefix: sheet.bases.length > 1 ? modelData.base + ": " : ""
                }
            }
            Text {
                visible: text !== ""
                width: parent.width
                text: [(sheet.r.repo || []).length > 0 ? qsTr("Also installed from Arch: %1.").arg(sheet.r.repo.join(", ")) : "",
                       sheet.added.length > 0 ? qsTr("Also built from the AUR: %1.").arg(sheet.added.join(", ")) : ""].filter(s => s !== "").join(" ")
                textFormat: Text.PlainText
                font: Tokens.bodyFont
                color: Tokens.labelSecondary
                wrapMode: Text.Wrap
            }
            Repeater {      // several packages can fill the same place
                model: sheet.r.choices || []
                Flow {
                    id: choice
                    required property var modelData
                    width: head.width
                    spacing: Tokens.appStoreReviewGap
                    Text {
                        height: Tokens.appStoreGetHeight
                        verticalAlignment: Text.AlignVCenter
                        text: qsTr("“%1” comes from:").arg(choice.modelData.dep)
                        textFormat: Text.PlainText
                        font: Tokens.bodyFont; color: Tokens.labelSecondary
                    }
                    Repeater {
                        model: choice.modelData.options
                        PillButton {
                            required property string modelData
                            text: modelData
                            lit: modelData === choice.modelData.chosen
                            onClicked: if (!lit) store.chooseProvider(choice.modelData.dep, modelData)
                        }
                    }
                }
            }
        }

        Rectangle {
            id: body
            anchors { top: head.bottom; topMargin: Tokens.appStoreReviewGap; left: parent.left; right: parent.right; bottom: foot.top; bottomMargin: Tokens.appStoreReviewGap }
            radius: Tokens.appStoreRowRadius
            color: Tokens.appStoreCodeBackground
            border.width: Tokens.appStoreHairline
            border.color: Tokens.separator
            clip: true

            ListView {
                id: files
                Scroller { of: files }
                x: Tokens.appStoreHairline; y: x
                width: Tokens.appStoreReviewListWidth
                height: parent.height - 2 * y
                clip: true
                boundsBehavior: Flickable.StopAtBounds
                model: {
                    const rows = []
                    sheet.bases.forEach((b, i) => {
                        rows.push({ title: b.base + " " + b.version, maintainer: b.maintainer, base: i, file: -1 })
                        b.files.forEach((f, j) => rows.push({ title: f.name, state: f.state, base: i, file: j }))
                    })
                    return rows
                }
                delegate: Rectangle {
                    id: row
                    required property var modelData
                    readonly property bool heading: modelData.file < 0
                    readonly property bool selected: !heading && modelData.base === sheet.base && modelData.file === sheet.file
                    width: files.width
                    height: heading ? 2 * Tokens.appStoreReviewRowHeight : Tokens.appStoreReviewRowHeight
                    color: selected ? Tokens.appStoreSidebarSelection : "transparent"
                    Accessible.role: heading ? Accessible.StaticText : Accessible.ListItem
                    Accessible.name: modelData.title
                    Accessible.onPressAction: pick()
                    function pick() { if (!heading) { sheet.base = modelData.base; sheet.file = modelData.file } }
                    Column {
                        x: Tokens.appStoreReviewCodeInset
                        width: parent.width - 2 * x
                        anchors.verticalCenter: parent.verticalCenter
                        Text {
                            width: parent.width - (dot.visible ? dot.width : 0)
                            text: row.modelData.title
                            textFormat: Text.PlainText
                            font: row.heading ? Tokens.emphasizedFont : Tokens.bodyFont
                            color: row.modelData.state === "removed" ? Tokens.labelTertiary : Tokens.labelPrimary
                            elide: Text.ElideMiddle
                        }
                        Text {
                            visible: row.heading
                            width: parent.width
                            text: row.modelData.maintainer ? qsTr("by %1").arg(row.modelData.maintainer) : qsTr("orphaned")
                            textFormat: Text.PlainText
                            font: Tokens.calloutStyleFont
                            color: Tokens.labelSecondary
                            elide: Text.ElideRight
                        }
                    }
                    Text {
                        id: dot
                        visible: row.modelData.state === "changed" || row.modelData.state === "removed"
                        anchors { right: parent.right; rightMargin: Tokens.appStoreReviewCodeInset; verticalCenter: parent.verticalCenter }
                        text: row.modelData.state === "removed" ? qsTr("removed") : qsTr("changed")
                        font: Tokens.calloutStyleFont
                        color: Tokens.appStoreWarning
                    }
                    MouseArea { anchors.fill: parent; onClicked: row.pick() }
                }
            }
            Rectangle { x: files.width; width: Tokens.appStoreHairline; height: parent.height; color: Tokens.separator }
            ListView {
                id: codeView
                objectName: "codeView"
                Scroller { of: codeView }
                x: files.width + 2 * Tokens.appStoreHairline
                y: Tokens.appStoreHairline
                width: parent.width - x - Tokens.appStoreHairline
                height: parent.height - 2 * y
                clip: true
                boundsBehavior: Flickable.StopAtBounds
                topMargin: Tokens.appStoreReviewCodeInset; bottomMargin: topMargin
                model: sheet.code
                currentIndex: -1
                keyNavigationEnabled: false
                Keys.onPressed: e => {
                    const step = e.key === Qt.Key_Down ? Tokens.appStoreReviewRowHeight : e.key === Qt.Key_Up ? -Tokens.appStoreReviewRowHeight
                               : e.key === Qt.Key_PageDown || e.key === Qt.Key_Space ? height * 0.9 : e.key === Qt.Key_PageUp ? -height * 0.9 : 0
                    if (step === 0)
                        return
                    contentY = Math.max(originY - topMargin, Math.min(originY + Math.max(0, contentHeight - height) + bottomMargin, contentY + step))
                    e.accepted = true
                }
                Accessible.role: Accessible.List
                Accessible.name: sheet.current.name || ""
                delegate: Rectangle {
                    id: line
                    required property string modelData
                    readonly property string kind: modelData.charAt(0)
                    width: codeView.width
                    height: text.implicitHeight
                    Accessible.role: Accessible.StaticText
                    Accessible.name: text.text
                    color: kind === "+" ? Tokens.appStoreDiffAdded : kind === "-" ? Tokens.appStoreDiffRemoved : kind === "@" ? Tokens.appStoreDiffHunk : "transparent"
                    Text {
                        id: text
                        x: Tokens.appStoreReviewCodeInset
                        width: parent.width - 2 * x
                        text: sheet.compared && !sheet.whole ? line.modelData : line.modelData.slice(1)
                        textFormat: Text.PlainText           // it is somebody else's
                        font.family: Tokens.fontFamilyMono
                        font.pixelSize: Tokens.calloutStyleFont.pixelSize
                        color: Tokens.labelPrimary
                        wrapMode: Text.WrapAnywhere          // a long line can't hide its end
                    }
                }
                Text {
                    visible: sheet.code.length === 0
                    anchors.centerIn: parent
                    text: sheet.current.note || ""
                    textFormat: Text.PlainText
                    font: Tokens.bodyFont
                    color: Tokens.labelSecondary
                }
            }
        }

        Item {
            id: foot
            anchors { left: parent.left; right: parent.right; bottom: parent.bottom }
            height: Tokens.portalDialogButtonHeight
            TextLink {
                visible: sheet.compared
                anchors.verticalCenter: parent.verticalCenter
                font: Tokens.bodyFont
                text: sheet.whole ? qsTr("Show Changes") : qsTr("Show Whole File")
                onClicked: sheet.whole = !sheet.whole
            }
            Row {
                anchors.right: parent.right
                spacing: Tokens.appStoreReviewGap
                PillButton { objectName: "reviewCancel"; large: true; text: qsTr("Cancel"); onClicked: store.answerReview(false) }
                PillButton {
                    objectName: "reviewBuild"
                    large: true
                    enabled: sheet.armed && sheet.open
                    text: sheet.r.update ? qsTr("Build and Update") : qsTr("Build and Install")
                    onClicked: store.answerReview(true)
                }
            }
        }
    }
}
