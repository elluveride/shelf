import QtQuick
import ShelfKit

// The text in the middle of an empty view: why the folder can't be shown, "No Results", or that a slow one (a server,
// a sleeping disk) is still being read.
Text {
    id: empty
    required property var browser
    required property var model
    property bool slow: false
    anchors.centerIn: parent
    width: Math.min(Tokens.finderEmptyTextWidth, parent ? parent.width - 2 * Tokens.finderGridSide : 0)
    visible: model.count === 0
    text: model.loading ? (!slow ? "" : /^(file|trash|applications|recentlyused|tags):/.test(browser.location) ? qsTr("Loading…") : qsTr("Connecting…"))
          : model.error !== "" ? model.error : browser.searching ? qsTr("No Results") : ""
    font: Tokens.bodyFont
    color: Tokens.labelSecondary
    horizontalAlignment: Text.AlignHCenter
    wrapMode: Text.Wrap
    Timer {
        interval: Tokens.finderLoadingTextDelayMs
        running: empty.model.loading
        onRunningChanged: if (running) empty.slow = false
        onTriggered: empty.slow = true
    }
}
