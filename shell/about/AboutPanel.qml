import QtQuick
import QtQuick.Window
import ShelfKit
import ShelfShell

// "About <app>" from the app menu (macOS About panel): icon, name, version and copyright; for other people's apps the
// developer and licence instead, as far as the installed package says (AppInfo). An ordinary small window, so it can
// be dragged, covered and closed (Cmd+W, Esc, the red light); the app it is about stays in the menu bar
// (WindowTracker::isAgentApp).
Window {
    id: about
    flags: Qt.Window | Qt.FramelessWindowHint
    title: qsTr("About %1").arg(AppInfo.name)
    color: "transparent"
    width: Tokens.aboutWidth
    minimumWidth: width; maximumWidth: width
    visible: false

    // as tall as its text; set by hand because the Column of a hidden window has no height yet when the panel is mapped
    function fit() {
        col.forceLayout()
        const h = Math.ceil(col.y + col.height + Tokens.aboutBottom)
        minimumHeight = 0
        maximumHeight = h
        height = h
        minimumHeight = h
    }

    Component.onCompleted: AppInfo.addShadow(about)
    onClosing: AppInfo.close()
    Connections {
        target: AppInfo
        function onShown() { about.visible = false; about.fit(); about.visible = true; about.requestActivate() }   // mapped anew = in front
        function onChanged() { if (!AppInfo.open) about.visible = false }
    }
    Shortcut { sequences: [StandardKey.Close, "Meta+W", "Escape"]; onActivated: AppInfo.close() }

    Rectangle {
        anchors.fill: parent
        radius: Tokens.windowRadius
        color: Tokens.settingsContent
        border.width: 1
        border.color: Tokens.settingsOutline
        WindowDragArea { window: about; anchors.fill: parent; zoomOnDoubleClick: false }
        TrafficLights {
            x: 0; y: Tokens.trafficLightCenterY - height / 2
            active: about.active
            minimizeEnabled: false
            zoomEnabled: false
            onCloseClicked: AppInfo.close()
        }
        Column {
            id: col
            x: Tokens.aboutSidePadding; y: Tokens.aboutIconTop
            width: parent.width - 2 * x
            onHeightChanged: if (about.visible) about.fit()   // the version came in
            component Line: Text {
                width: col.width
                horizontalAlignment: Text.AlignHCenter
                wrapMode: Text.Wrap
                font: Tokens.subheadlineStyleFont
                color: Tokens.labelSecondary
            }
            AppIcon { anchors.horizontalCenter: parent.horizontalCenter; name: AppInfo.icon; size: Tokens.aboutIcon }
            Item { width: 1; height: Tokens.aboutNameTop }
            Line { objectName: "aboutName"; text: AppInfo.name; font: Tokens.title2StyleEmphasizedFont; color: Tokens.labelPrimary }
            Item { width: 1; height: Tokens.aboutVersionTop }
            Line { objectName: "aboutVersion"; visible: AppInfo.version !== ""; text: qsTr("Version %1").arg(AppInfo.version) }
            Item { width: 1; height: Tokens.aboutCopyrightTop; visible: facts.visible }
            Line {
                id: facts
                objectName: "aboutCopyright"
                visible: text !== ""
                text: AppInfo.copyright !== "" ? AppInfo.copyright
                      : [AppInfo.developer, AppInfo.license !== "" ? qsTr("License: %1").arg(AppInfo.license) : ""].filter((t) => t !== "").join("\n")
            }
        }
    }
}
