import QtQuick

// Type-to-select: letters typed within 1 s select the first name starting with them.
QtObject {
    required property var browser
    required property var model
    property string typed: ""
    property Timer reset: Timer { interval: 1000; onTriggered: typed = "" }
    function feed(e) {
        if (e.text === "" || e.text < " " || (e.modifiers & (Qt.MetaModifier | Qt.ControlModifier | Qt.AltModifier)))
            return false
        typed += e.text.toLowerCase()
        reset.restart()
        for (let i = 0; i < model.count; ++i) {
            const n = String(model.get(i).name).toLowerCase()
            if (n.startsWith(typed)) {
                browser.selectRow(i, 0)
                return true
            }
        }
        return true
    }
}
