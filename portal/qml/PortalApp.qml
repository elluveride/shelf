import QtQuick
import ShelfKit
import ShelfFinder

// xdg-desktop-portal-shelf's QML root: follows Shelf's appearance (the shell.conf every Shelf app watches) and
// creates one window per portal request. C++ (src/panelhost.cpp) calls filePanel() / dialog().
QtObject {
    id: app

    property Binding darkBinding: Binding { target: Tokens; property: "dark"; value: ShellSettings.darkNow }
    property Binding iconBinding: Binding {
        target: Tokens; property: "darkIcons"
        value: ShellSettings.iconStyle === "dark-always" || (ShellSettings.iconStyle === "dark-auto" && ShellSettings.darkNow)
    }
    property Binding accentBinding: Binding {
        target: Tokens; property: "accentName"
        value: Tokens.accentPresets[ShellSettings.accentColor] ? ShellSettings.accentColor : "blue"
    }
    property Binding contrastBinding: Binding { target: Tokens; property: "increaseContrast"; value: ShellSettings.increaseContrast }
    property Binding highlightBinding: Binding { target: Tokens; property: "highlightName"; value: ShellSettings.highlightColor }

    property Component panelComponent: Component { FilePanel {} }
    property var kinds: ({
        "appchooser": Qt.createComponent("AppChooserDialog.qml"),
        "access": Qt.createComponent("AccessDialog.qml")
    })

    // Finder's sidebar calls window.app.alert() when mounting a drive fails
    function alert(message) { console.warn(message) }
    function getInfo(url) {}
    function confirmEmptyTrash() {}

    function filePanel(request) {
        const w = panelComponent.createObject(null, { request: request, app: app })
        w.closing.connect(() => { if (!request.finished) request.cancel() })
        request.closeRequested.connect(() => { w.close(); w.destroy(1) })
        return w
    }
    function dialog(kind, props) {
        const c = kinds[kind]
        if (!c || c.status !== Component.Ready) {
            console.warn("no dialog for", kind, c ? c.errorString() : "")
            return null
        }
        const w = c.createObject(null, props)
        w.finished.connect(() => w.destroy(1))
        return w
    }
}
