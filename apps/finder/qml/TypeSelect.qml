import QtQuick

// Type-to-select: letters typed within 1 s select the first name starting with them.
QtObject {
    required property var browser
    required property var model
    property string typed: ""
    property Timer reset: Timer { interval: 1000; onTriggered: typed = "" }
    function feed(e) {
        if (!model || e.text === "" || e.text < " " || (e.modifiers & (Qt.MetaModifier | Qt.ControlModifier | Qt.AltModifier)))
            return false
        typed += e.text
        reset.restart()
        const row = model.findPrefix(typed, 0)
        if (row >= 0)
            browser.selectRow(row, 0)
        return true
    }
}
