import QtQuick
import QtQuick.Effects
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
    RectangularShadow {   // soft drop shadow of the glass capsule
        anchors.fill: nav
        offset.y: Tokens.settingsNavShadowY
        radius: nav.radius
        blur: Tokens.settingsNavShadowBlur
        color: Tokens.settingsNavShadow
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
        Rectangle {
            anchors.centerIn: parent
            width: 1; height: parent.height - 2 * Tokens.settingsNavDividerInset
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
                    name: modelData.sym; pointSize: Tokens.settingsNavChevron
                    color: modelData.ok ? Tokens.labelPrimary : Tokens.labelTertiary
                }
                TapHandler {
                    enabled: modelData.ok
                    onTapped: modelData.go < 0 ? bar.window.back() : bar.window.forward()
                }
            }
        }
    }
    Column {
        visible: !(bar.window.current && bar.window.current.hero)
        x: nav.x + nav.width + Tokens.settingsTitleGap
        anchors.verticalCenter: nav.verticalCenter
        width: parent.width - x - Tokens.settingsTitleGap
        Text {
            width: parent.width; elide: Text.ElideRight; horizontalAlignment: Text.AlignLeft
            text: bar.window.current ? bar.window.current.title : ""
            font: bar.window.subtitle !== "" ? Tokens.headlineStyleFont : Tokens.title3StyleEmphasizedFont
            color: bar.window.active ? Tokens.labelPrimary : Tokens.labelSecondary
        }
        Text {
            visible: bar.window.subtitle !== ""
            width: parent.width; elide: Text.ElideRight; horizontalAlignment: Text.AlignLeft
            text: bar.window.subtitle
            font: Tokens.subheadlineStyleFont
            color: Tokens.labelSecondary
        }
    }
}
