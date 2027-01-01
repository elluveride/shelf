import QtQuick
import ShelfKit
import ShelfPhone

// Initials on grey, or a person (two for a group) where there is no name
Rectangle {
    id: a
    property string initials
    property bool group: false
    property real size: Tokens.messagesAvatar
    width: size; height: size; radius: size / 2
    gradient: Gradient {
        GradientStop { position: 0; color: Tokens.messagesAvatarTop }
        GradientStop { position: 1; color: Tokens.messagesAvatarBottom }
    }
    Text { visible: text !== ""; anchors.centerIn: parent; text: a.initials; color: "white"; font { family: Tokens.fontFamilyRounded; pixelSize: Math.round(a.size * 0.4); weight: Font.Medium } }
    SFSymbol { visible: a.initials === ""; anchors.centerIn: parent; name: a.group ? "person.2.fill" : "person.fill"; color: "white"; pointSize: a.size * 0.42 }
}
