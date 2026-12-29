import QtQuick
import QtQuick.Dialogs
import ShelfKit
import ShelfSettings

// Appearance > Customize Icons…: every app, and for the chosen one a picture of the user's, an icon of an installed set, or the
// original again. What is chosen shows everywhere at once, so the sheet has nothing to save. `picking` turns it into the list of an
// icon set's drawings.
PaneSheet {
    id: sheet
    property string icon: ""       // the icon's name, which is what the choice belongs to: two apps with one icon change together
    property string appName: ""
    property bool picking: false
    property string pickSet: ""
    property string picked: ""
    readonly property bool own: IconChooser.revision >= 0 && icon !== "" && IconChooser.own(icon)   // compared, or the compiler drops the reading
    readonly property bool asIs: IconChooser.revision >= 0 && icon !== "" && IconChooser.asIs(icon)
    readonly property var installed: IconChooser.sets.filter((s) => s.value !== "")
    panelWidth: Tokens.settingsIconSheetWidth
    title: picking ? qsTr("Choose an Icon for \u201c%1\u201d").arg(appName) : qsTr("Customize Icons")
    acceptText: picking ? qsTr("Choose") : qsTr("Done")
    cancelText: picking ? qsTr("Cancel") : ""
    acceptEnabled: !picking || picked !== ""
    onAccepted: {
        if (!picking) { open = false; return }
        IconChooser.chooseFromSet(icon, pickSet, picked)
        picking = false
    }
    onCanceled: if (picking) { picking = false; open = true }
    onOpenChanged: {
        picking = false
        find.text = ""
        IconChooser.forgetProblem()
        if (!open) return
        find.focusInput()
        if (icon === "" && apps.length > 0) take(apps[0])
    }
    onPickingChanged: {
        picked = ""; find.text = ""
        if (!open) return
        find.focusInput()
        if (!picking) return
        if (!installed.some((s) => s.value === pickSet)) pickSet = ShellSettings.iconSet || installed[0].value
        IconChooser.findNames(pickSet)
    }
    readonly property var apps: !open ? [] : AppsModel.all().filter((a) => a.icon !== "").sort((a, b) => a.name.localeCompare(b.name))
    function matches(text) { return text.toLowerCase().includes(find.text.trim().toLowerCase()) }
    function take(app) { icon = app.icon; appName = app.name; IconChooser.forgetProblem() }

    FileDialog {
        id: chooser
        title: qsTr("Choose a Picture")
        nameFilters: [qsTr("Pictures (*.png *.svg)")]
        onAccepted: IconChooser.choose(sheet.icon, selectedFile)
    }

    SheetField {
        id: find
        inputName: "iconSearch"; label: qsTr("Search:"); labelWidth: Tokens.focusLabelWidth
        Keys.onDownPressed: (sheet.picking ? drawings : list).forceActiveFocus()
    }
    Item {
        width: parent ? parent.width : 0
        height: Tokens.settingsIconSheetHeight

        Rectangle {   // the apps
            visible: !sheet.picking
            width: Tokens.settingsIconSheetList; height: parent.height
            radius: Tokens.settingsGroupRadius
            color: Tokens.settingsGroup
            clip: true
            ListView {
                id: list
                objectName: "iconApps"
                anchors.fill: parent; anchors.margins: 4
                boundsBehavior: Flickable.StopAtBounds
                activeFocusOnTab: true
                keyNavigationEnabled: true
                model: sheet.apps.filter((a) => sheet.matches(a.name))
                currentIndex: model.findIndex((a) => a.icon === sheet.icon && a.name === sheet.appName)
                Accessible.role: Accessible.List
                Accessible.name: qsTr("Apps")
                Scroller { of: list }
                function go(i) { if (i >= 0 && i < count) { sheet.take(model[i]); positionViewAtIndex(i, ListView.Contain) } }
                Keys.onUpPressed: go(currentIndex - 1)
                Keys.onDownPressed: go(currentIndex + 1)
                delegate: Rectangle {
                    id: line
                    required property var modelData
                    required property int index
                    readonly property bool chosen: ListView.isCurrentItem
                    objectName: "iconApp"
                    width: list.width; height: Tokens.settingsIconSheetRow
                    radius: Tokens.filePanelFieldRadius
                    color: !chosen ? "transparent" : list.activeFocus || !Window.active ? Tokens.accent : Tokens.settingsSidebarSelectionInactive
                    Accessible.role: Accessible.ListItem
                    Accessible.name: modelData.name
                    Accessible.selected: chosen
                    Accessible.onPressAction: sheet.take(modelData)
                    AppIcon { x: 6; anchors.verticalCenter: parent.verticalCenter; name: line.modelData.icon; size: Tokens.settingsLinkIcon }
                    Text {
                        x: Tokens.settingsLinkIcon + 12
                        width: parent.width - x - 8
                        anchors.verticalCenter: parent.verticalCenter
                        text: line.modelData.name; textFormat: Text.PlainText; elide: Text.ElideRight
                        horizontalAlignment: Text.AlignLeft
                        font: Tokens.bodyFont
                        color: line.chosen && list.activeFocus ? Tokens.settingsLabelOnAccent : Tokens.labelPrimary
                    }
                    TapHandler { gesturePolicy: TapHandler.ReleaseWithinBounds; onTapped: { list.forceActiveFocus(); sheet.take(line.modelData) } }
                }
            }
            Text {
                visible: list.count === 0
                anchors.centerIn: parent
                text: qsTr("No results"); font: Tokens.bodyFont; color: Tokens.labelSecondary
            }
        }

        Item {   // the chosen one
            visible: !sheet.picking && sheet.icon !== ""
            x: Tokens.settingsIconSheetList + Tokens.settingsSheetPadding
            width: parent.width - x; height: parent.height
            Column {
                width: parent.width
                spacing: Tokens.settingsSheetSpacing / 2
                AppIcon {
                    id: preview
                    objectName: "iconPreview"
                    anchors.horizontalCenter: parent.horizontalCenter
                    name: sheet.icon; size: Tokens.settingsIconSheetPreview
                    opacity: IconChooser.busy ? Tokens.settingsDisabledOpacity : 1
                    Accessible.role: Accessible.Graphic
                    Accessible.name: qsTr("Icon of %1").arg(sheet.appName)
                }
                Text {
                    width: parent.width; horizontalAlignment: Text.AlignHCenter
                    text: sheet.appName; textFormat: Text.PlainText; elide: Text.ElideRight
                    font: Tokens.emphasizedFont; color: Tokens.labelPrimary
                }
                Item { width: 1; height: 2 }
                PushButton {
                    objectName: "iconPicture"; width: parent.width
                    text: qsTr("Choose Picture\u2026"); enabled: !IconChooser.busy
                    onClicked: chooser.open()
                }
                PushButton {
                    objectName: "iconFromSet"; width: parent.width
                    text: qsTr("Choose from Icon Set\u2026"); enabled: !IconChooser.busy && sheet.installed.length > 0
                    onClicked: sheet.picking = true
                }
                PushButton {
                    objectName: "iconOriginal"; width: parent.width
                    text: qsTr("Use Original"); enabled: sheet.own && !IconChooser.busy
                    onClicked: IconChooser.useOriginal(sheet.icon)
                }
                Row {
                    spacing: 8
                    opacity: sheet.own ? 1 : Tokens.settingsDisabledOpacity
                    CheckBox {
                        objectName: "iconAsIs"
                        opacity: 1
                        enabled: sheet.own && !IconChooser.busy
                        checked: sheet.asIs
                        Accessible.name: qsTr("Use as is")
                        onToggled: (v) => IconChooser.setAsIs(sheet.icon, v)
                    }
                    Text { text: qsTr("Use as is"); font: Tokens.bodyFont; color: Tokens.labelPrimary }
                }
                Text {
                    objectName: "iconStatus"
                    width: parent.width; wrapMode: Text.WordWrap
                    text: IconChooser.problem !== "" ? IconChooser.problem
                        : sheet.own ? qsTr("Otherwise the picture gets the shape of an app icon.")
                        : qsTr("You can also drop a PNG or SVG picture here.")
                    font: Tokens.subheadlineStyleFont
                    color: IconChooser.problem !== "" ? Tokens.portalDialogError : Tokens.labelSecondary
                    Accessible.role: Accessible.StaticText
                    Accessible.name: text
                }
            }
            Rectangle {
                visible: drop.containsDrag
                anchors.fill: parent; anchors.margins: -6
                radius: Tokens.settingsGroupRadius
                color: "transparent"
                border.width: 2; border.color: Tokens.accent
            }
            DropArea {
                id: drop
                objectName: "iconDrop"
                anchors.fill: parent
                enabled: !IconChooser.busy
                onEntered: (e) => e.accepted = e.hasUrls
                onDropped: (e) => { e.accept(Qt.CopyAction); IconChooser.chooseDropped(sheet.icon, e.urls, e.getDataAsString("application/x-shelf-files")) }
            }
        }

        Item {   // the drawings of a set
            visible: sheet.picking
            anchors.fill: parent
            PopupButton {
                id: setButton
                objectName: "iconSetPick"
                anchors.right: parent.right
                Accessible.name: qsTr("Show icons of")
                options: sheet.installed
                value: sheet.pickSet
                onActivated: (v) => { sheet.pickSet = v; sheet.picked = ""; IconChooser.findNames(v) }
            }
            Rectangle {
                y: setButton.height + Tokens.settingsSheetSpacing / 2
                width: parent.width; height: parent.height - y
                radius: Tokens.settingsGroupRadius
                color: Tokens.settingsGroup
                clip: true
                GridView {
                    id: drawings
                    objectName: "iconDrawings"
                    anchors.fill: parent; anchors.margins: 8
                    boundsBehavior: Flickable.StopAtBounds
                    activeFocusOnTab: true
                    readonly property int across: Math.max(1, Math.floor(width / Tokens.settingsIconSheetCell))
                    cellWidth: Math.floor(width / across); cellHeight: Tokens.settingsIconSheetCell
                    model: sheet.picking ? IconChooser.names.filter((n) => sheet.matches(n)) : []
                    currentIndex: model.indexOf(sheet.picked)
                    Accessible.role: Accessible.List
                    Accessible.name: qsTr("Icons")
                    Scroller { of: drawings }
                    function go(i) { if (count > 0) { i = Math.max(0, Math.min(count - 1, i)); sheet.picked = model[i]; positionViewAtIndex(i, GridView.Contain) } }
                    Keys.onLeftPressed: go(currentIndex - 1)
                    Keys.onRightPressed: go(currentIndex + 1)
                    Keys.onUpPressed: go(currentIndex - across)
                    Keys.onDownPressed: go(currentIndex < 0 ? 0 : currentIndex + across)
                    delegate: Item {
                        id: cell
                        required property string modelData
                        readonly property bool chosen: modelData === sheet.picked
                        objectName: "iconDrawing"
                        width: drawings.cellWidth; height: drawings.cellHeight
                        Accessible.role: Accessible.ListItem
                        Accessible.name: modelData
                        Accessible.selected: chosen
                        Accessible.onPressAction: sheet.picked = modelData
                        Rectangle { visible: cell.chosen; anchors.fill: parent; anchors.margins: 2; radius: Tokens.settingsGroupRadius; color: Tokens.accent }
                        Image {
                            anchors.horizontalCenter: parent.horizontalCenter
                            y: 8
                            width: Tokens.settingsIconSheetDrawing; height: width
                            sourceSize: Qt.size(128, 128)
                            source: "image://appicon/" + encodeURIComponent(cell.modelData) + "?set=" + encodeURIComponent(sheet.pickSet)
                            asynchronous: true; mipmap: true
                        }
                        Text {
                            x: 6; width: parent.width - 12
                            anchors.bottom: parent.bottom; anchors.bottomMargin: 8
                            horizontalAlignment: Text.AlignHCenter; elide: Text.ElideMiddle; textFormat: Text.PlainText
                            text: cell.modelData; font: Tokens.subheadlineStyleFont
                            color: cell.chosen ? Tokens.settingsLabelOnAccent : Tokens.labelSecondary
                        }
                        TapHandler { gesturePolicy: TapHandler.ReleaseWithinBounds; onTapped: { drawings.forceActiveFocus(); sheet.picked = cell.modelData } }
                    }
                }
                Text {
                    visible: drawings.count === 0 && find.text !== ""
                    anchors.centerIn: parent
                    text: qsTr("No results"); font: Tokens.bodyFont; color: Tokens.labelSecondary
                }
            }
        }
    }
}
