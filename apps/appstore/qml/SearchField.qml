import QtQuick
import ShelfKit

// The store's search capsule: the sidebar's and the one on the Arch Packages and AUR pages.
Rectangle {
    id: search
    property alias text: field.text
    property string name: "searchField"
    property string placeholder: qsTr("Search")
    signal edited(string text)
    signal cleared()
    function focusField() { field.forceActiveFocus(); field.selectAll() }
    height: Tokens.appStoreSearchHeight
    radius: height / 2
    color: Tokens.appStoreSearchField
    border.width: Tokens.appStoreHairline
    border.color: field.activeFocus ? Tokens.accent : Tokens.appStoreSearchStroke
    SFSymbol {
        id: glass
        x: Tokens.appStoreSearchGlyphX; anchors.verticalCenter: parent.verticalCenter
        name: "magnifyingglass"; pointSize: Tokens.appStoreSearchGlyph; color: Tokens.labelSecondary
    }
    TextInput {
        id: field
        objectName: search.name
        x: glass.x + glass.width + Tokens.appStoreSearchTextGap
        width: parent.width - x - Tokens.appStoreSearchGlyphX
        anchors.verticalCenter: parent.verticalCenter
        font: Tokens.bodyFont
        color: Tokens.labelPrimary
        selectionColor: Tokens.textHighlight; selectedTextColor: color
        clip: true
        Accessible.role: Accessible.EditableText
        Accessible.name: search.placeholder
        onTextEdited: search.edited(text)
        Keys.onEscapePressed: { search.edited(""); search.cleared() }
        Keys.onReturnPressed: search.edited(text)
        Text {
            visible: field.text === ""
            text: search.placeholder
            font: Tokens.bodyFont
            color: Tokens.labelSecondary
        }
    }
}
