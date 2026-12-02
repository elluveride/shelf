import QtQuick
import ShelfKit
import ShelfShell

// One menu panel: Golden Gate menus are text-only (HIG 2026), rounded, accent highlight, shortcuts right-aligned.
// A {search:true} item renders the Help menu search field; its results are the app's menu items.
Item {
    id: panel
    readonly property bool isTile: true
    property int level: 0
    property var panelData
    readonly property var items: helpQuery.length ? searchResults : panelData.items
    property string helpQuery: ""
    readonly property var searchResults: {
        const hits = AppMenu.searchAll(helpQuery)
        const out = [panelData.items[0], { separator: true }]
        for (const h of hits.slice(0, 12)) out.push({ id: h.id, dbus: true, text: h.path })
        if (!hits.length) out.push({ text: "No Results", disabled: true })
        return out
    }
    signal hovered(int index, real rowY)
    signal clicked(int index)
    signal geometryChanged()

    width: Math.max(220, col.implicitWidth + 10)
    height: col.implicitHeight + 10
    onWidthChanged: geometryChanged()
    onHeightChanged: geometryChanged()
    onXChanged: geometryChanged()
    onYChanged: geometryChanged()

    function rowY(i) { return col.children[i] ? col.children[i].y + 5 : 0 }

    Rectangle {
        anchors.fill: parent
        radius: Tokens.menuRadius
        color: Qt.rgba(Tokens.glassTint.r, Tokens.glassTint.g, Tokens.glassTint.b, Math.min(0.94, Tokens.glassTint.a + 0.18))
        border.width: 1
        border.color: Tokens.dark ? Qt.rgba(1, 1, 1, 0.16) : Qt.rgba(0, 0, 0, 0.10)
    }
    MouseArea { anchors.fill: parent }  // clicks inside don't close

    Column {
        id: col
        x: 5; y: 5
        width: parent.width - 10
        Repeater {
            model: panel.items
            delegate: Item {
                id: row
                required property var modelData
                required property int index
                width: col.width
                readonly property bool isSearch: modelData.search === true
                implicitWidth: isSearch ? 220 : label.implicitWidth + (sc.text ? sc.implicitWidth + 40 : 0) + 34
                height: modelData.separator ? 11 : isSearch ? 30 : 22
                readonly property bool hot: panel.panelData.current === index && !modelData.separator && !modelData.disabled && !isSearch

                Rectangle {
                    visible: row.modelData.separator === true
                    anchors { left: parent.left; right: parent.right; verticalCenter: parent.verticalCenter; margins: 10 }
                    height: 1
                    color: Tokens.separator
                }
                Rectangle { anchors.fill: parent; radius: 5; color: Tokens.accent; visible: row.hot }
                Text {   // checkmark column (toggle items)
                    visible: row.modelData.checked === true
                    anchors { left: parent.left; leftMargin: 6; verticalCenter: parent.verticalCenter }
                    text: "\u2713"
                    font: Tokens.bodyFont
                    color: row.hot ? "white" : Tokens.labelPrimary
                }
                Text {
                    id: label
                    visible: !row.modelData.separator && !row.isSearch
                    anchors { left: parent.left; leftMargin: 20; verticalCenter: parent.verticalCenter }
                    text: row.modelData.text || ""
                    // {header:true}: a section title (Dock stack menus: "Sort by", "Display as", ...)
                    font: row.modelData.header ? Tokens.subheadlineStyleEmphasizedFont : Tokens.bodyFont
                    color: row.hot ? "white" : row.modelData.header ? Tokens.labelSecondary
                           : row.modelData.disabled ? Tokens.labelTertiary : Tokens.labelPrimary
                }
                Text {
                    id: sc
                    visible: !row.modelData.separator && !row.isSearch
                    anchors { right: parent.right; rightMargin: 10; verticalCenter: parent.verticalCenter }
                    text: row.modelData.submenu ? "\u203A" : (row.modelData.shortcut || "")
                    font: row.modelData.submenu ? Tokens.title3StyleFont : Tokens.bodyFont
                    color: row.hot ? "white" : Tokens.labelSecondary
                }
                Rectangle {   // Help menu search field
                    visible: row.isSearch
                    anchors { fill: parent; margins: 4 }
                    radius: height / 2
                    color: Tokens.dark ? Qt.rgba(1, 1, 1, 0.08) : Qt.rgba(0, 0, 0, 0.05)
                    border.width: 1
                    border.color: field.activeFocus ? Tokens.accent : Tokens.separator
                    SFSymbol {
                        id: mag
                        anchors { left: parent.left; leftMargin: 8; verticalCenter: parent.verticalCenter }
                        name: "magnifyingglass"; pointSize: 10; color: Tokens.labelSecondary
                    }
                    TextInput {
                        id: field
                        anchors { left: mag.right; leftMargin: 6; right: parent.right; rightMargin: 8; verticalCenter: parent.verticalCenter }
                        font: Tokens.bodyFont
                        color: Tokens.labelPrimary
                        clip: true
                        onTextChanged: panel.helpQuery = text
                        Component.onCompleted: if (row.isSearch) forceActiveFocus()
                        Keys.onEscapePressed: ShellState.openMenu = ""
                        Keys.onReturnPressed: if (panel.searchResults.length > 2 && panel.searchResults[2].id !== undefined) panel.clicked(2)
                    }
                }
                MouseArea {
                    anchors.fill: parent
                    enabled: !row.isSearch
                    hoverEnabled: true
                    onEntered: panel.hovered(row.index, row.y)
                    onClicked: panel.clicked(row.index)
                }
            }
        }
    }
}
