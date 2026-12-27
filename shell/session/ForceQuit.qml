import QtQuick
import QtQuick.Window
import ShelfKit
import ShelfShell

// Force Quit Applications (Apple menu > Force Quit…, Opt+Cmd+Esc): the running apps with their icons, the front app
// preselected; Force Quit asks first ("You will lose any unsaved changes"), then kills the app's processes
// (WindowTracker.forceQuitApp, SIGKILL). Esc or a click outside closes it. Same glass scope as the session alerts.
// The list is live, as on macOS: apps come and go, and one that stops answering is "(Not Responding)" in red.
Window {
    id: fq
    width: screen ? screen.width : 1440
    height: screen ? screen.height : 900
    color: "transparent"
    title: "shelf-session"
    visible: false
    property bool open: false
    property var apps: []          // [{ appId, name, icon }]
    property int current: 0
    readonly property var hung: WindowTracker.hungAppIds
    property bool confirming: false

    Component.onCompleted: LayerShell.configure(fq, "shelf-session", ["top", "bottom", "left", "right"], -1, "overlay", "exclusive")
    function show_() {   // Main.qml, on ShellState.forceQuitRequested
        ShellState.CloseAll()
        apps = running()
        current = 0
        confirming = false
        WindowTracker.watchHung(true)
        open = true
        visible = true
        keys.forceActiveFocus()
        Qt.callLater(syncBlur)
    }
    function close_() { open = false; confirming = false; visible = false; WindowTracker.watchHung(false) }
    function running() {
        return WindowTracker.appsByRecency.map((id) => {
            const a = AppsModel.windowApp(id)
            return { appId: id, name: (a && a.name) || id, icon: (a && a.icon) || id }
        })
    }
    Connections {
        target: WindowTracker
        enabled: fq.open
        function onRunningChanged() {   // rows keep their places; new apps go to the end
            const now = fq.running(), picked = fq.apps[fq.current]
            const kept = fq.apps.filter((a) => now.some((n) => n.appId === a.appId))
            const list = kept.concat(now.filter((n) => !kept.some((k) => k.appId === n.appId)))
            if (list.length === fq.apps.length && list.every((a, i) => a.appId === fq.apps[i].appId)) return
            const at = picked ? list.findIndex((a) => a.appId === picked.appId) : -1
            if (at < 0) fq.confirming = false   // the app the question was about is gone
            fq.apps = list
            fq.current = at >= 0 ? at : Math.max(0, Math.min(fq.current, list.length - 1))
        }
    }
    function syncBlur() {
        const r = [Qt.rect(card.x, card.y, card.width, card.height)]
        if (alert.visible) r.push(Qt.rect(alert.x, alert.y, alert.width, alert.height))
        LayerShell.setBlurRects(fq, r)
    }
    function commit() {
        const a = apps[current]
        confirming = false
        if (a) WindowTracker.forceQuitApp(a.appId)   // its row goes with its windows; the list stays open
    }
    onConfirmingChanged: Qt.callLater(syncBlur)

    MouseArea { anchors.fill: parent; onPressed: if (!fq.confirming) fq.close_() }

    Item {
        id: keys
        focus: true
        Keys.onEscapePressed: fq.confirming ? (fq.confirming = false) : fq.close_()
        Keys.onUpPressed: if (!fq.confirming) fq.current = Math.max(0, fq.current - 1)
        Keys.onDownPressed: if (!fq.confirming) fq.current = Math.min(fq.apps.length - 1, fq.current + 1)
        Keys.onReturnPressed: fq.confirming ? (fq.confirming = false) : (fq.apps.length && (fq.confirming = true))
        Keys.onEnterPressed: fq.confirming ? (fq.confirming = false) : (fq.apps.length && (fq.confirming = true))
    }

    component Capsule: Rectangle {
        id: cap
        property string label
        property bool primary: false
        property bool destructive: false
        signal tapped()
        height: Tokens.forceQuitButtonHeight
        radius: height / 2
        color: primary ? Tokens.accent : (Tokens.dark ? Qt.rgba(1, 1, 1, 0.14) : Qt.rgba(0, 0, 0, 0.07))
        opacity: enabled ? (th.pressed ? 0.75 : 1) : 0.4
        Text {
            anchors.centerIn: parent
            text: cap.label
            font: Tokens.bodyFont
            color: cap.primary ? "white" : cap.destructive ? Tokens.portalDialogError : Tokens.labelPrimary
        }
        TapHandler { id: th; onTapped: cap.tapped() }
    }

    Item {
        id: card
        width: Tokens.forceQuitWidth
        height: col.implicitHeight + 2 * Tokens.forceQuitPadding
        anchors.centerIn: parent
        anchors.verticalCenterOffset: -parent.height * 0.08
        onWidthChanged: fq.syncBlur()
        onHeightChanged: fq.syncBlur()
        MouseArea { anchors.fill: parent }   // clicks inside don't close it
        Rectangle {
            anchors.fill: parent
            radius: Tokens.forceQuitRadius
            color: Qt.rgba(Tokens.glassTint.r, Tokens.glassTint.g, Tokens.glassTint.b, Math.min(0.92, Tokens.glassTint.a + 0.25))
            border.width: 1
            border.color: Tokens.dark ? Qt.rgba(1, 1, 1, 0.16) : Qt.rgba(0, 0, 0, 0.08)
        }
        Column {
            id: col
            x: Tokens.forceQuitPadding; y: Tokens.forceQuitPadding
            width: parent.width - 2 * Tokens.forceQuitPadding
            spacing: 0
            Text {
                width: parent.width
                text: qsTr("Force Quit Applications")
                font: Tokens.headlineStyleFont
                color: Tokens.labelPrimary
            }
            Item { width: 1; height: Tokens.forceQuitTitleGap }
            Text {
                width: parent.width
                wrapMode: Text.Wrap
                text: qsTr("If an app doesn\u2019t respond for a while, select its name and click Force Quit.")
                font: Tokens.footnoteStyleFont
                color: Tokens.labelSecondary
            }
            Item { width: 1; height: Tokens.forceQuitListTop }
            Rectangle {
                width: parent.width
                height: Tokens.forceQuitRowHeight * Tokens.forceQuitRows + 8
                radius: Tokens.forceQuitListRadius
                color: Tokens.dark ? Qt.rgba(0, 0, 0, 0.25) : Qt.rgba(1, 1, 1, 0.6)
                clip: true
                ListView {
                    id: list
                    Scroller { of: list }
                    objectName: "forceQuitList"
                    anchors.fill: parent
                    anchors.margins: 4
                    model: fq.apps
                    currentIndex: fq.current
                    boundsBehavior: Flickable.StopAtBounds
                    delegate: Rectangle {
                        id: row
                        required property var modelData
                        required property int index
                        width: list.width
                        height: Tokens.forceQuitRowHeight
                        radius: Tokens.forceQuitRowRadius
                        color: index === fq.current ? Tokens.accent : "transparent"
                        Row {
                            anchors.verticalCenter: parent.verticalCenter
                            x: 6
                            spacing: Tokens.forceQuitIconGap
                            AppIcon { name: row.modelData.icon; size: Tokens.forceQuitListIcon; anchors.verticalCenter: parent.verticalCenter }
                            Text {
                                anchors.verticalCenter: parent.verticalCenter
                                text: row.modelData.name
                                font: Tokens.bodyFont
                                color: row.index === fq.current ? "white" : Tokens.labelPrimary
                            }
                            Text {
                                objectName: "notResponding"
                                anchors.verticalCenter: parent.verticalCenter
                                visible: fq.hung.includes(row.modelData.appId)
                                text: qsTr("(Not Responding)")
                                font: Tokens.bodyFont
                                color: row.index === fq.current ? Tokens.forceQuitHungSelected : Tokens.forceQuitHung
                            }
                        }
                        TapHandler { onTapped: fq.current = row.index; onDoubleTapped: { fq.current = row.index; fq.confirming = true } }
                    }
                }
                Text {
                    anchors.centerIn: parent
                    visible: !fq.apps.length
                    text: qsTr("No apps are open.")
                    font: Tokens.footnoteStyleFont
                    color: Tokens.labelSecondary
                }
            }
            Item { width: 1; height: Tokens.forceQuitButtonsTop }
            Item {
                width: parent.width
                height: Tokens.forceQuitButtonHeight
                Text {
                    anchors { left: parent.left; right: fqButton.left; rightMargin: 8; verticalCenter: parent.verticalCenter }
                    wrapMode: Text.Wrap
                    text: qsTr("You can open this window by pressing Command-Option-Escape.")
                    font: Tokens.footnoteStyleFont
                    color: Tokens.labelSecondary
                }
                Capsule {
                    id: fqButton
                    objectName: "forceQuitButton"
                    anchors.right: parent.right
                    width: Tokens.forceQuitButtonWidth
                    label: qsTr("Force Quit")
                    primary: true
                    enabled: fq.apps.length > 0
                    onTapped: fq.confirming = true
                }
            }
        }
    }

    // "Do you want to force “X” to quit?" (macOS alert over the window)
    Rectangle {
        anchors.fill: parent
        visible: fq.confirming
        color: Qt.rgba(0, 0, 0, 0.18)
        MouseArea { anchors.fill: parent }
    }
    Item {
        id: alert
        visible: fq.confirming
        width: Tokens.portalDialogWidth
        height: acol.implicitHeight + 2 * Tokens.portalDialogPadding
        anchors.centerIn: card
        onVisibleChanged: fq.syncBlur()
        Rectangle {
            anchors.fill: parent
            radius: Tokens.portalDialogRadius
            color: Qt.rgba(Tokens.glassTint.r, Tokens.glassTint.g, Tokens.glassTint.b, Math.min(0.95, Tokens.glassTint.a + 0.35))
            border.width: 1
            border.color: Tokens.dark ? Qt.rgba(1, 1, 1, 0.16) : Qt.rgba(0, 0, 0, 0.08)
        }
        Column {
            id: acol
            x: Tokens.portalDialogPadding; y: Tokens.portalDialogPadding
            width: parent.width - 2 * Tokens.portalDialogPadding
            spacing: Tokens.portalDialogBodyGap
            AppIcon {
                anchors.horizontalCenter: parent.horizontalCenter
                name: fq.apps[fq.current] ? fq.apps[fq.current].icon : ""
                size: Tokens.portalDialogIconSize
            }
            Text {
                width: parent.width
                horizontalAlignment: Text.AlignHCenter
                wrapMode: Text.Wrap
                text: qsTr("Do you want to force \u201c%1\u201d to quit?").arg(fq.apps[fq.current] ? fq.apps[fq.current].name : "")
                font: Tokens.headlineStyleFont
                color: Tokens.labelPrimary
            }
            Text {
                width: parent.width
                horizontalAlignment: Text.AlignHCenter
                wrapMode: Text.Wrap
                text: qsTr("You will lose any unsaved changes.")
                font: Tokens.footnoteStyleFont
                color: Tokens.labelSecondary
            }
            Item { width: 1; height: Tokens.portalDialogButtonsTop - Tokens.portalDialogBodyGap }
            Row {
                spacing: Tokens.portalDialogButtonGap
                Capsule {
                    width: (acol.width - Tokens.portalDialogButtonGap) / 2
                    label: qsTr("Cancel")
                    primary: true   // Return: unsaved work is only thrown away by a click or Space on the other one
                    onTapped: fq.confirming = false
                }
                Capsule {
                    objectName: "forceQuitConfirm"
                    width: (acol.width - Tokens.portalDialogButtonGap) / 2
                    label: qsTr("Force Quit")
                    destructive: true
                    onTapped: fq.commit()
                }
            }
        }
    }
}
