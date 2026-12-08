import QtQuick
import ShelfKit
import ShelfFinder

// Finder (IDEA.md 6.1): the app object. Owns the windows (Cmd+N, D-Bus Open/ShowItem from the shell) and binds
// ShelfKit's Tokens to Shelf's appearance settings (same shell.conf the shell writes, watched live).
QtObject {
    id: app
    property var windows: []
    readonly property string homeUrl: "file://" + Places.home

    property Binding darkBinding: Binding { target: Tokens; property: "dark"; value: ShellSettings.darkNow }
    property Binding iconBinding: Binding {
        target: Tokens; property: "darkIcons"
        value: ShellSettings.iconStyle === "dark-always" || (ShellSettings.iconStyle === "dark-auto" && ShellSettings.darkNow)
    }
    property Binding accentBinding: Binding {
        target: Tokens; property: "accentName"
        value: Tokens.accentPresets[ShellSettings.accentColor] ? ShellSettings.accentColor : "blue"
    }

    property Component windowComponent: Component { FinderWindow {} }
    property Component infoComponent: Component { GetInfoWindow {} }
    property Component alertComponent: Component { EmptyTrashAlert {} }

    function newWindow(url, view, select) {
        const w = windowComponent.createObject(null, { app: app, startUrl: url || homeUrl, startView: view || "",
                                                       startSelect: select || "" })
        windows = windows.concat([w])
        w.closing.connect(() => {
            windows = windows.filter(x => x !== w)
            w.destroy(1)
        })
        Shadow.attach(w)
        w.show()
        w.raise()
        w.requestActivate()
        return w
    }
    // D-Bus Open: an empty URL raises the frontmost window (Dock click on a running Finder), else a new window
    function open(url, view) {
        url = String(url || "")
        view = String(view || "")
        if (url === "" && windows.length > 0) {
            const w = windows[windows.length - 1]
            w.show(); w.raise(); w.requestActivate()
            return
        }
        newWindow(url, view, "")
    }
    // "Show in Finder": the item's folder with the item selected
    function showItem(url) {
        url = String(url)
        const parent = url.replace(/\/+$/, "").replace(/\/[^\/]*$/, "") || "file:///"
        newWindow(parent, "", url)
    }
    function getInfo(url) {
        const w = infoComponent.createObject(null, { url: url, app: app })
        w.closing.connect(() => w.destroy(1))
        Shadow.attach(w)
        w.show()
        return w
    }
    function confirmEmptyTrash() {
        if (!FileOps.trashFull)
            return
        const w = alertComponent.createObject(null, {})
        w.closing.connect(() => w.destroy(1))
        Shadow.attach(w)
        w.show()
        w.requestActivate()
    }

    Component.onCompleted: {
        if (initialSelect)
            showItem(initialLocation)
        else
            newWindow(initialLocation, initialView, "")
    }
}
