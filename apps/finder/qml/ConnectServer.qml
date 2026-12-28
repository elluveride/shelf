import QtQuick
import ShelfKit
import ShelfFinder

// Go > Connect to Server… (Cmd+K): a server address (smb://, sftp://, ftp://, nfs://, http(s):// = WebDAV; a bare name
// means SMB, like macOS), the favourite servers with + and −, Browse (Network) and Connect. Sign-in is asked by
// shelf-net-agent when the server wants it. A sheet over the Finder window; macOS uses a small window of its own.
Sheet {
    id: cs
    objectName: "connectServer"
    required property var window
    panelY: Tokens.finderToolbarHeight + 20
    panelWidth: Tokens.finderSheetWidth
    panelHeight: col.height + 2 * Tokens.finderSheetPadding
    onDismissed: close()
    readonly property var browser: window.browser
    property int current: -1          // the selected favourite
    property string error: ""

    function present() {
        error = ""
        current = -1
        field.text = FinderConfig.lastServer
        open = true
        field.forceActiveFocus()
        field.selectAll()
    }
    function close() {
        open = false
        if (browser) browser.focusView()
    }
    function connectTo(text) {
        const url = FileOps.serverUrl(text)
        if (url === "") {
            error = text.trim() === "" ? "" : "That isn\u2019t a server address Finder can open. Try smb://server/share."
            return
        }
        FinderConfig.lastServer = url
        close()
        browser.go(url)
    }
    Shortcut { sequences: ["Escape", "Meta+."]; enabled: cs.open; onActivated: cs.close() }

    component Capsule: Rectangle {
        id: cap
        property string text
        property bool prominent: false
        readonly property bool lit: prominent && Window.active
        signal clicked()
        implicitWidth: Math.max(Tokens.finderSheetButtonWidth, capText.implicitWidth + 2 * Tokens.finderSheetPadding)
        implicitHeight: Tokens.finderAlertButtonHeight
        radius: height / 2
        opacity: enabled ? 1 : Tokens.settingsDisabledOpacity
        color: { const c = lit ? Tokens.accent : Tokens.settingsControl; return capTap.pressed ? Qt.darker(c, Tokens.settingsPressedDarken) : c }
        Text { id: capText; anchors.centerIn: parent; text: cap.text; font: Tokens.bodyFont; color: cap.lit ? "white" : Tokens.labelPrimary }
        TapHandler { id: capTap; enabled: cap.enabled; onTapped: cap.clicked() }
    }

    Column {
        id: col
        x: Tokens.finderSheetPadding; y: Tokens.finderSheetPadding
        width: parent.width - 2 * x
        spacing: Tokens.finderSheetPadding / 2
        Text { text: "Connect to Server"; font: Tokens.headlineStyleFont; color: Tokens.labelPrimary }
        Rectangle {
            width: parent.width; height: Tokens.settingsJarvisFieldHeight
            radius: Tokens.settingsJarvisFieldRadius
            color: Tokens.settingsControl
            border.width: 1
            border.color: field.activeFocus ? Tokens.accent : Tokens.separator
            TextInput {
                id: field
                objectName: "serverAddress"
                anchors { left: parent.left; right: parent.right; margins: Tokens.settingsJarvisFieldPadding; verticalCenter: parent.verticalCenter }
                font: Tokens.bodyFont
                color: Tokens.labelPrimary
                selectionColor: Tokens.textHighlight; selectedTextColor: color
                selectByMouse: true
                clip: true
                onTextEdited: { cs.error = ""; cs.current = -1 }
                Keys.onReturnPressed: cs.connectTo(text)
                Keys.onEnterPressed: cs.connectTo(text)
                Text { visible: field.text === ""; text: "smb://server/share"; font: field.font; color: Tokens.labelTertiary }
            }
        }
        Text { text: "Favorite Servers:"; font: Tokens.subheadlineStyleEmphasizedFont; color: Tokens.labelSecondary }
        Rectangle {
            width: parent.width; height: Tokens.finderSheetRowHeight * 4
            radius: Tokens.settingsJarvisFieldRadius
            color: Tokens.finderRowAlternate
            ListView {
                id: list
                Scroller { of: list }
                objectName: "serverFavorites"
                anchors { fill: parent; margins: 4 }
                clip: true
                boundsBehavior: Flickable.StopAtBounds
                model: FinderConfig.servers
                delegate: Rectangle {
                    id: row
                    required property string modelData
                    required property int index
                    width: list.width; height: Tokens.finderSheetRowHeight
                    radius: Tokens.finderColumnRowRadius
                    color: index !== cs.current ? "transparent" : !Window.active ? Tokens.finderSelectionInactive : (Tokens.accentName === "blue" ? Tokens.finderSelection : Tokens.accent)
                    Text {
                        x: 8; width: parent.width - 16; anchors.verticalCenter: parent.verticalCenter
                        elide: Text.ElideMiddle
                        text: row.modelData; font: Tokens.bodyFont
                        color: row.index === cs.current && row.Window.active ? "white" : Tokens.labelPrimary
                    }
                    TapHandler {
                        onTapped: { cs.current = row.index; cs.error = ""; field.text = row.modelData }
                        onDoubleTapped: cs.connectTo(row.modelData)
                    }
                }
            }
        }
        Text {
            visible: cs.error !== ""
            width: parent.width; wrapMode: Text.WordWrap
            text: cs.error; font: Tokens.subheadlineStyleFont; color: Tokens.portalDialogError
        }
        Item {
            width: parent.width; height: Tokens.finderAlertButtonHeight
            Row {
                spacing: Tokens.finderSheetPadding / 2
                Capsule {
                    objectName: "serverAdd"
                    text: "+"; implicitWidth: height
                    enabled: field.text.trim() !== ""
                    onClicked: {
                        const url = FileOps.serverUrl(field.text)
                        if (url === "") { cs.connectTo(field.text); return }
                        FinderConfig.addServer(url)
                        cs.current = FinderConfig.servers.indexOf(url)
                    }
                }
                Capsule {
                    objectName: "serverRemove"
                    text: "\u2212"; implicitWidth: height
                    enabled: cs.current >= 0
                    onClicked: { FinderConfig.removeServer(FinderConfig.servers[cs.current]); cs.current = -1 }
                }
            }
            Row {
                anchors.right: parent.right
                spacing: Tokens.finderSheetPadding / 2
                Capsule { text: "Browse"; enabled: Places.networkUrl !== ""; onClicked: { cs.close(); cs.browser.go(Places.networkUrl) } }
                Capsule { objectName: "serverConnect"; text: "Connect"; prominent: true; enabled: field.text.trim() !== ""; onClicked: cs.connectTo(field.text) }
            }
        }
    }
}
