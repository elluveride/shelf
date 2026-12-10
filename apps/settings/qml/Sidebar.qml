import QtQuick
import ShelfKit
import ShelfSettings
import "Panes.js" as Panes

// Golden Gate sidebar: edge to edge under the traffic lights, search field, account row, pane list in blocks.
Rectangle {
    id: sidebar
    required property var window
    color: Tokens.settingsSidebar
    topLeftRadius: Tokens.windowRadius
    bottomLeftRadius: Tokens.windowRadius
    readonly property string selectedId: window.current ? (window.current.parent || window.current.id) : ""
    readonly property var rows: Panes.filter(window.query, SystemInfo.hasBattery, InputDevices.hasTouchpad)

    WindowDragArea {
        window: sidebar.window
        zoomOnDoubleClick: false
        width: parent.width; height: Tokens.settingsSearchTop
    }
    TrafficLights {
        x: Tokens.settingsTrafficCenter - Tokens.trafficLightFirstCenterX
        y: Tokens.settingsTrafficCenter - Tokens.trafficLightDiameter / 2
        active: sidebar.window.active
        onCloseClicked: sidebar.window.close()
        onMinimizeClicked: sidebar.window.showMinimized()
    }

    Rectangle {
        id: search
        x: Tokens.settingsSearchInset; y: Tokens.settingsSearchTop
        width: parent.width - 2 * x; height: Tokens.settingsSearchHeight
        radius: height / 2
        color: Tokens.settingsSearchField
        border.width: 1
        border.color: field.activeFocus ? Tokens.accent : Tokens.settingsSearchStroke
        SFSymbol {
            id: glass
            x: 9; anchors.verticalCenter: parent.verticalCenter
            name: "magnifyingglass"; pointSize: 11; color: Tokens.labelSecondary
        }
        TextInput {
            id: field
            x: glass.x + glass.width + 5
            width: parent.width - x - 10
            anchors.verticalCenter: parent.verticalCenter
            font: Tokens.bodyFont
            color: Tokens.labelPrimary
            selectionColor: Tokens.accent
            clip: true
            onTextChanged: sidebar.window.query = text
            Keys.onEscapePressed: text = ""
            Keys.onReturnPressed: if (sidebar.rows.length) sidebar.window.openPane(sidebar.rows[0].id)
            Text {
                visible: field.text === ""
                text: qsTr("Search")
                font: Tokens.bodyFont
                color: Tokens.labelSecondary
            }
        }
    }

    // Account row: the local user (Shelf has no cloud account)
    Item {
        y: Tokens.settingsAccountTop
        width: parent.width; height: Tokens.settingsAccountHeight
        Rectangle {
            id: avatar
            x: Tokens.settingsIconX - 2
            anchors.verticalCenter: parent.verticalCenter
            width: Tokens.settingsAvatar; height: width; radius: width / 2
            clip: true
            gradient: Gradient {
                GradientStop { position: 0; color: Qt.lighter(Tokens.settingsIconGrey, 1.15) }
                GradientStop { position: 1; color: Tokens.settingsIconGrey }
            }
            Text {
                visible: face.status !== Image.Ready
                anchors.centerIn: parent
                text: SystemInfo.userName.split(" ").map(w => w.charAt(0)).join("").slice(0, 2).toUpperCase()
                font: Tokens.title3StyleEmphasizedFont
                color: "white"
            }
            Image {
                id: face
                anchors.fill: parent
                source: SystemInfo.avatar
                sourceSize: Qt.size(width * 2, height * 2)
                fillMode: Image.PreserveAspectCrop
                visible: status === Image.Ready
            }
        }
        Column {
            x: avatar.x + avatar.width + 9
            anchors.verticalCenter: parent.verticalCenter
            width: parent.width - x - 10
            Text { width: parent.width; text: SystemInfo.userName; font: Tokens.emphasizedFont; color: Tokens.labelPrimary; elide: Text.ElideRight }
            Text { width: parent.width; text: qsTr("Local Account"); font: Tokens.subheadlineStyleFont; color: Tokens.labelSecondary }
        }
    }

    ListView {
        id: list
        y: Tokens.settingsListTop
        width: parent.width
        height: parent.height - y
        clip: true
        boundsBehavior: Flickable.StopAtBounds
        model: sidebar.rows
        delegate: Item {
            id: rowItem
            required property var modelData
            readonly property bool selected: modelData.id === sidebar.selectedId
            width: list.width
            height: Tokens.settingsRowHeight + (modelData.gap ? Tokens.settingsSectionGap : 0)
            Rectangle {
                visible: rowItem.selected
                x: Tokens.settingsRowInset
                y: parent.height - height
                width: parent.width - 2 * Tokens.settingsRowInset
                height: Tokens.settingsRowHeight
                radius: Tokens.settingsRowRadius
                color: Tokens.accent
            }
            Rectangle {
                visible: hover.hovered && !rowItem.selected
                x: Tokens.settingsRowInset
                y: parent.height - height
                width: parent.width - 2 * Tokens.settingsRowInset
                height: Tokens.settingsRowHeight
                radius: Tokens.settingsRowRadius
                color: Tokens.dark ? Qt.rgba(1, 1, 1, 0.06) : Qt.rgba(0, 0, 0, 0.04)
            }
            PaneIcon {
                x: Tokens.settingsIconX
                y: parent.height - Tokens.settingsRowHeight + (Tokens.settingsRowHeight - height) / 2
                symbol: rowItem.modelData.icon
                tint: rowItem.modelData.tint
            }
            Text {
                x: Tokens.settingsLabelX
                y: parent.height - Tokens.settingsRowHeight + (Tokens.settingsRowHeight - height) / 2
                width: parent.width - x - Tokens.settingsRowInset
                text: rowItem.modelData.title
                font: rowItem.selected ? Tokens.emphasizedFont : Tokens.bodyFont
                color: rowItem.selected ? "white" : Tokens.labelPrimary
                elide: Text.ElideRight
            }
            HoverHandler { id: hover }
            TapHandler { onTapped: sidebar.window.openPane(rowItem.modelData.id) }
        }
    }
}
