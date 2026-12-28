import QtQuick
import ShelfKit
import ShelfFinder

// "Save" beside the search scope, or File > New Smart Folder: keeps the search in the sidebar under a name.
Sheet {
    id: sf
    objectName: "smartFolder"
    required property var window
    panelY: Tokens.finderToolbarHeight + 20
    panelWidth: Tokens.finderSheetWidth
    panelHeight: col.height + 2 * Tokens.finderSheetPadding
    onDismissed: close()
    readonly property var browser: window.browser
    property string query: ""
    property string folder: ""

    function present() {
        query = browser.search
        folder = browser.searchEverywhere || !browser.canSearchHere ? "" : browser.location
        field.text = query
        open = true
        field.forceActiveFocus()
        field.selectAll()
    }
    function close() {
        open = false
        if (browser) browser.focusView()
    }
    function save() {
        const url = FinderConfig.addSmartFolder(field.text, query, folder)
        if (url === "") return
        close()
        window.endSearch()
        browser.go(url)
    }
    Shortcut { sequences: ["Escape", "Meta+."]; enabled: sf.open; onActivated: sf.close() }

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
        Text { text: "Save this search as a Smart Folder:"; font: Tokens.emphasizedFont; color: Tokens.labelPrimary }
        Rectangle {
            width: parent.width; height: Tokens.finderAlertButtonHeight
            radius: Tokens.controlRadius
            color: Tokens.finderContent
            border.width: 1; border.color: field.activeFocus ? Tokens.accent : Tokens.finderCapsuleStroke
            TextInput {
                id: field
                x: 8; width: parent.width - 16
                anchors.verticalCenter: parent.verticalCenter
                clip: true
                font: Tokens.bodyFont; color: Tokens.labelPrimary; selectionColor: Tokens.textHighlight; selectedTextColor: color
                Keys.onReturnPressed: sf.save()
                Keys.onEnterPressed: sf.save()
                Keys.onEscapePressed: sf.close()
            }
        }
        Text {
            width: parent.width; wrapMode: Text.WordWrap
            text: "\u201c" + sf.query + "\u201d in " + (sf.folder === "" ? "This Mac" : FileOps.displayName(sf.folder)) + ". It appears in the sidebar and always lists what matches now."
            font: Tokens.subheadlineStyleFont; color: Tokens.labelSecondary
        }
        Row {
            anchors.right: parent.right
            spacing: Tokens.finderSheetPadding / 2
            Capsule { text: "Cancel"; onClicked: sf.close() }
            Capsule { text: "Save"; prominent: true; enabled: field.text.trim() !== ""; onClicked: sf.save() }
        }
    }
}
