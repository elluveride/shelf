import QtQuick

// Typing in an open menu selects by name: letters typed within Tokens.menuTypeResetMs belong together ("s", "sh", "shu"). The
// same letter again goes on to the next name with it. Bind nothing; call find() with the menu's rows, forget() when it opens.
QtObject {
    id: typing
    property string typed: ""
    property Timer later: Timer { interval: Tokens.menuTypeResetMs; onTriggered: typing.typed = "" }
    function forget() { typed = ""; later.stop() }
    // names: what each row is called, "" for one that can't be chosen. The row to select, or -1: nothing begins like that
    function find(letter, names, current) {
        typed += letter.toLowerCase()
        later.restart()
        const starts = (what) => (i) => names[i] !== "" && names[i].toLowerCase().startsWith(what)
        const all = names.map((n, i) => i)
        const i = all.find(starts(typed))
        if (i !== undefined) {
            if (typed.length > 1) return i
        } else if (typed !== typed[0].repeat(typed.length)) return -1
        const from = current + 1
        const next = all.map((n) => (from + n) % names.length).find(starts(typed[0]))
        return next === undefined ? -1 : next
    }
    // a space belongs to the name being typed ("go to"), or chooses the row when there is none like that
    function wantsSpace(names) { return typed !== "" && names.some((n) => n.toLowerCase().startsWith(typed + " ")) }
}
