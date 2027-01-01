import QtQuick
import ShelfKit

// A white Notification Center header. On the wallpaper it is bare (macOS, ref 09); over a window it gets a glass capsule
// like the cards, or it would be white on white.
Text {
    id: h
    property bool onGlass: false
    font.weight: Font.DemiBold
    horizontalAlignment: Text.AlignLeft   // mirrored: right
    color: onGlass ? Tokens.labelPrimary : Tokens.notificationHeaderInk
    style: onGlass ? Text.Normal : Text.Raised
    styleColor: Tokens.notificationHeaderShadow
    Rectangle {
        readonly property bool isTile: true   // NotificationCenter.syncBlur
        visible: h.onGlass
        z: -1
        x: h.LayoutMirroring.enabled ? h.width - width + Tokens.notificationCenterClearPadding : -Tokens.notificationCenterClearPadding; y: (parent.height - height) / 2
        width: Math.min(h.contentWidth, h.width) + 2 * Tokens.notificationCenterClearPadding
        height: Tokens.notificationCenterClearButton + 6; radius: height / 2
        color: Tokens.reduceTransparency ? Tokens.menuReducedFill : Tokens.dark ? Tokens.menuVeil : Tokens.glassTint
    }
}
