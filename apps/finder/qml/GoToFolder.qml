import QtQuick
import ShelfKit
import ShelfFinder

// Go to Folder (Cmd+Shift+G; ref 27-Golden-Gate-Finder-Go-To-Folder.png): a floating panel near the top of the
// window with a path field (~ and relative paths work), "Go to:" completions with the typed prefix in bold;
// Return goes to the highlighted completion (or the typed path), Tab completes, Esc closes.
Item {
    id: gt
    required property var window
    visible: false
    property var completions: []
    property int current: 0
    readonly property var browser: window.browser

    function open() {
        field.text = ""
        completions = []
        visible = true
        field.forceActiveFocus()
    }
    function close() {
        visible = false
        if (browser) browser.focusView()
    }
    function update() {
        completions = FileOps.completions(field.text, browser.location, 6)
        current = 0
    }
    function accept() {
        const text = completions.length > 0 && current >= 0 ? completions[current] : field.text
        const url = FileOps.resolve(text, browser.location)
        if (url === "") return
        close()
        browser.go(url)
    }
    function crumbs(path) {   // "~/Documents/x/" -> "home > Documents > x"
        const parts = path.replace(/\/$/, "").split("/").filter(p => p !== "")
        return parts.map(p => p === "~" ? Places.userName : p)
    }

    MouseArea { anchors.fill: parent; onPressed: gt.close() }   // click outside closes
    Rectangle {
        id: panel
        anchors.horizontalCenter: parent.horizontalCenter
        y: Tokens.finderToolbarHeight + 20
        width: Tokens.finderSheetWidth
        height: fieldRow.height + 1 + list.height + 20
        radius: 20
        color: Tokens.finderSheet
        border.width: 1
        border.color: Tokens.finderCapsuleStroke
        MouseArea { anchors.fill: parent }   // swallow clicks
        Rectangle { z: -1; anchors.fill: parent; anchors.topMargin: 8; anchors.margins: -2; radius: parent.radius + 2; color: Qt.rgba(0, 0, 0, Tokens.dark ? 0.35 : 0.10) }
        Item {
            id: fieldRow
            width: parent.width; height: 48
            TextInput {
                id: field
                x: 16; width: parent.width - 60
                anchors.verticalCenter: parent.verticalCenter
                font: Tokens.title3StyleFont
                color: Tokens.labelPrimary
                selectionColor: Tokens.accent
                clip: true
                onTextChanged: gt.update()
                Keys.onEscapePressed: gt.close()
                Keys.onReturnPressed: gt.accept()
                Keys.onEnterPressed: gt.accept()
                Keys.onDownPressed: gt.current = Math.min(gt.completions.length - 1, gt.current + 1)
                Keys.onUpPressed: gt.current = Math.max(0, gt.current - 1)
                Keys.onTabPressed: if (gt.completions.length) text = gt.completions[gt.current]
                Text {
                    visible: field.text === ""
                    text: "Enter a path"
                    font: field.font
                    color: Tokens.labelTertiary
                }
            }
            SFSymbol {
                visible: field.text !== ""
                anchors.right: parent.right; anchors.rightMargin: 16
                anchors.verticalCenter: parent.verticalCenter
                name: "xmark.circle.fill"; pointSize: 13
                color: Tokens.labelSecondary
                TapHandler { onTapped: field.text = "" }
            }
        }
        Rectangle { y: fieldRow.height; width: parent.width; height: 1; color: Tokens.separator }
        Column {
            id: list
            y: fieldRow.height + 10
            x: 10; width: parent.width - 20
            Text {
                x: 8; height: 24
                verticalAlignment: Text.AlignVCenter
                text: gt.completions.length ? "Go to:" : (field.text !== "" && FileOps.resolve(field.text, gt.browser ? gt.browser.location : "") === "" ? "No matching folder" : "Recents:")
                font: Tokens.subheadlineStyleEmphasizedFont
                color: Tokens.labelTertiary
            }
            Repeater {
                model: gt.completions
                Rectangle {
                    id: c
                    required property var modelData
                    required property int index
                    width: list.width; height: Tokens.finderSheetRowHeight
                    radius: 8
                    color: index === gt.current ? (Tokens.accentName === "blue" ? Tokens.finderSelection : Tokens.accent) : "transparent"
                    Row {
                        x: 8; anchors.verticalCenter: parent.verticalCenter
                        spacing: 6
                        Repeater {
                            model: gt.crumbs(c.modelData)
                            Row {
                                required property var modelData
                                required property int index
                                spacing: 6
                                SFSymbol {
                                    visible: index > 0
                                    anchors.verticalCenter: parent.verticalCenter
                                    name: "chevron.right"; pointSize: 8
                                    color: c.index === gt.current ? "white" : Tokens.labelSecondary
                                }
                                Text {
                                    text: modelData
                                    font: Tokens.title3StyleFont
                                    color: c.index === gt.current ? "white" : Tokens.labelPrimary
                                }
                            }
                        }
                    }
                    TapHandler { onTapped: { gt.current = c.index; gt.accept() } }
                }
            }
        }
    }
}
