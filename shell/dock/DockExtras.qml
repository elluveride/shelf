import QtQuick
import ShelfKit
import ShelfShell

// What an app adds to its Dock tile: the red badge and a progress bar (LauncherEntries), and dropping files on it
// (IDEA.md 5.2): on an app = open them with it, on the Trash = move them there.
Item {
    id: ex
    required property var item      // the DockItem
    readonly property real size: item.size
    readonly property string appId: item.app ? item.app.appId : ""
    readonly property bool isApp: !item.window && !item.stack && appId !== "apps" && appId !== "trash"
    readonly property bool dropHover: drop.containsDrag
    // (a bare `void LauncherEntries.revision` is dropped by the QML compiler, and the binding never updates)
    readonly property string count: isApp && LauncherEntries.revision >= 0 ? LauncherEntries.badge(appId) : ""
    // Settings > Notifications > <app> > Badge application icon
    function allowed() {
        const p = ShellSettings.notificationPolicy(appId)
        return p.allow && p.badges
    }
    readonly property string badge: count !== "" && ShellSettings.notificationApps && allowed() ? count : ""
    readonly property string picture: isApp && LauncherEntries.revision >= 0 ? LauncherEntries.picture(appId) : ""   // DockItem draws it
    readonly property real progress: isApp && LauncherEntries.revision >= 0 ? LauncherEntries.progress(appId) : -1
    width: size; height: size

    // Built only for an app that has one: Qt lays out hidden texts too, and each font face costs every Dock ~3 MB
    Loader { active: ex.badge !== ""; sourceComponent: badgePill }
    Component { id: badgePill; Rectangle {
        height: Math.round(ex.size * Tokens.dockBadgeSize)
        width: Math.max(height, label.implicitWidth + height * 0.55)
        radius: height / 2
        x: ex.width - width + ex.size * Tokens.dockBadgeOverhang
        y: -ex.size * Tokens.dockBadgeOverhang
        color: Tokens.dockBadge
        Text {
            id: label
            anchors.centerIn: parent
            text: ex.badge
            color: "white"
            font.family: Tokens.bodyFont.family
            font.pixelSize: Math.max(8, Math.round(ex.size * Tokens.dockBadgeText))
            font.weight: Font.Medium
        }
    } }
    Rectangle {
        visible: ex.progress >= 0
        width: Math.round(ex.size * Tokens.dockProgressWidth); height: Math.max(4, Math.round(ex.size * Tokens.dockProgressHeight))
        radius: height / 2
        anchors.horizontalCenter: parent.horizontalCenter
        y: Math.round(ex.size * (1 - Tokens.dockProgressBottom)) - height
        color: Tokens.dockProgressTrack
        border.width: 1; border.color: Tokens.dockProgressRim
        Rectangle {
            x: 1; y: 1
            height: parent.height - 2; radius: height / 2
            width: Math.max(height, (parent.width - 2) * Math.max(0, ex.progress))
            color: "white"
        }
    }
    DropArea {
        id: drop
        anchors.fill: parent
        enabled: ex.isApp || ex.appId === "trash"
        // the icon in a document's title is an open document: the Trash refuses it
        onEntered: (d) => d.accepted = d.hasUrls && !(ex.appId === "trash" && d.formats.indexOf("application/x-shelf-document") >= 0)
        onDropped: (d) => {
            const urls = DesktopFiles.dropUrls(d.urls, d.getDataAsString("application/x-shelf-files"))
            if (ex.appId === "trash") DesktopFiles.trash(urls)
            else AppsModel.openFiles(ex.appId, urls)
            // never "move": the source app would delete files the target only opened
            d.accept(Qt.CopyAction)
        }
    }
}
