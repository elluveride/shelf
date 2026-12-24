import QtQuick
import ShelfKit
import ShelfFinder

// Status bar (View > Show Status Bar, Cmd+/): "12 items, 45.6 GB available" (or "3 of 12 selected").
Rectangle {
    id: sb
    required property var browser
    height: Tokens.finderStatusBarHeight
    color: "transparent"   // the window is this colour, with round corners
    readonly property int count: browser.activeModel ? browser.activeModel.count : 0
    readonly property string avail: FileOps.availableText(browser.location)
    Rectangle { width: parent.width; height: 1; color: Tokens.finderDivider }
    Text {
        anchors.centerIn: parent
        text: (sb.browser.selectionCount > 0 ? sb.browser.selectionCount + " of " + sb.count + " selected"
                                             : sb.count + (sb.count === 1 ? " item" : " items"))
              + (sb.avail !== "" ? ", " + sb.avail : "")
              + (sb.browser.activeModel && sb.browser.activeModel.loading ? " \u2026" : "")
        font: Tokens.caption1StyleFont
        color: Tokens.labelSecondary
    }
}
