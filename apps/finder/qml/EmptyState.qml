import QtQuick
import ShelfKit

// Centred "Loading..." / "No items" / error text over an empty view.
Text {
    required property var browser
    required property var model
    anchors.centerIn: parent
    visible: model.count === 0
    text: model.loading ? "" : model.error !== "" ? model.error : browser.searching ? "No Results" : ""
    font: Tokens.bodyFont
    color: Tokens.labelSecondary
}
