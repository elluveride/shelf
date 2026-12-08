import QtQuick
import ShelfKit

// Golden Gate glass toolbar capsule: 36 pt tall, near-white fill, hairline rim and a soft shadow.
Rectangle {
    height: Tokens.finderControlHeight
    radius: height / 2
    color: Tokens.finderCapsule
    border.width: 1
    border.color: Tokens.finderCapsuleStroke
    Rectangle {
        z: -1; y: 1.5
        width: parent.width; height: parent.height; radius: parent.radius
        color: Tokens.finderCapsuleShadow
    }
}
