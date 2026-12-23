import QtQuick
import QtQuick.Window
import Qt.labs.platform as P

// An app with more menus than a small display has room for (menubar-overflow.py). Needs QT_QPA_PLATFORMTHEME=kde.
Window {
    id: win
    title: "Long menus"
    visible: true
    width: 500; height: 300
    P.MenuBar {
        id: mb
        window: win
        Component.onCompleted: ["File", "Edit", "Selection", "Arrangement", "Perspective", "Navigation", "Annotations", "Repository", "Extensions", "Window", "Help"]
            .forEach((t) => {
                const m = menu.createObject(mb, { title: t })
                for (const n of ["First", "Second", "Third"]) m.addItem(item.createObject(m, { text: t + " " + n }))
                mb.addMenu(m)
            })
    }
    Component { id: menu; P.Menu {} }
    Component { id: item; P.MenuItem { onTriggered: console.info("TRIGGERED", text) } }
}
