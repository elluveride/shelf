import QtQuick
import ShelfKit
import ShelfSettings

// What a pane needs and this computer doesn't have: what it is, and a button that installs it (ExtraPackages). Gone once it is there.
Group {
    id: box
    required property var extra
    property string what
    property string about
    visible: !extra.installed
    readonly property string terminal: "sudo pacman -Syu " + extra.packages.map((p) => p.split("/").pop()).join(" ")
    readonly property string says: extra.error !== "" ? extra.error
        : extra.busy ? (extra.progress > 0 ? qsTr("Installing\u2026 %1%").arg(Math.round(extra.progress * 100)) : qsTr("Installing\u2026"))
        : extra.possible ? about
        : qsTr("%1 In Terminal: %2").arg(about).arg(terminal)
    // installed in Terminal meanwhile
    readonly property bool front: Window.active
    onFrontChanged: if (front) extra.look()
    SettingRow {
        label: box.what
        detail: box.says
        PushButton {
            objectName: "extraInstall"
            visible: box.extra.possible
            text: box.extra.busy ? qsTr("Cancel") : qsTr("Install\u2026")
            onClicked: box.extra.busy ? box.extra.cancel() : box.extra.install()
        }
    }
    AlertSheet {
        host: box
        open: box.extra.question.title !== undefined
        symbol: "arrow.down.circle"
        title: (box.extra.question.title || "").replace("{app}", box.what)
        message: box.extra.question.info || ""
        acceptText: box.extra.question.action || ""
        onAccepted: box.extra.answer(true)
        onCanceled: box.extra.answer(false)
        onCancelClicked: box.extra.answer(false)
    }
}
