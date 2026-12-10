import QtQuick
import ShelfKit

// Content toolbar: back/forward glass capsule and the bold pane title (hidden on hero panes such as General).
Rectangle {
    id: bar
    required property var window
    color: Tokens.settingsContent
    topRightRadius: Tokens.windowRadius
    height: Tokens.settingsToolbarHeight

    WindowDragArea {
        window: bar.window
        zoomOnDoubleClick: false
        anchors.fill: parent
    }
    Rectangle {
        id: nav
        x: Tokens.settingsNavX - Tokens.settingsSidebarWidth
        y: (parent.height - height) / 2
        width: Tokens.settingsNavWidth; height: Tokens.settingsNavHeight
        radius: height / 2
        color: Tokens.settingsNavCapsule
        border.width: 1
        border.color: Tokens.settingsSearchStroke
        Rectangle {   // soft drop shadow of the glass capsule
            z: -1; x: 0; y: 2; width: parent.width; height: parent.height; radius: parent.radius
            color: Qt.rgba(0, 0, 0, Tokens.dark ? 0.25 : 0.06)
        }
        Rectangle {
            anchors.centerIn: parent
            width: 1; height: parent.height - 18
            color: Tokens.separator
        }
        Repeater {
            model: [{ sym: "chevron.left", ok: bar.window.canGoBack, go: -1 }, { sym: "chevron.right", ok: bar.window.canGoForward, go: 1 }]
            Item {
                required property var modelData
                required property int index
                x: index * nav.width / 2; width: nav.width / 2; height: nav.height
                SFSymbol {
                    anchors.centerIn: parent
                    name: modelData.sym; pointSize: 13
                    color: modelData.ok ? Tokens.labelPrimary : Tokens.labelTertiary
                }
                TapHandler {
                    enabled: modelData.ok
                    onTapped: modelData.go < 0 ? bar.window.back() : bar.window.forward()
                }
            }
        }
    }
    Text {
        visible: !(bar.window.current && bar.window.current.hero)
        x: nav.x + nav.width + Tokens.settingsTitleGap
        anchors.verticalCenter: nav.verticalCenter
        text: bar.window.current ? bar.window.current.title : ""
        font: Tokens.title3StyleEmphasizedFont
        color: bar.window.active ? Tokens.labelPrimary : Tokens.labelSecondary
    }
}
