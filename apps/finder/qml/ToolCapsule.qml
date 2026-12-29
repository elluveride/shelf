import QtQuick
import ShelfKit

// Golden Gate glass toolbar capsule: 36 pt tall, near-white fill, hairline rim and a soft shadow.
Rectangle {
    height: Tokens.finderControlHeight
    radius: height / 2
    color: Tokens.finderCapsule
    CapsuleStroke { id: stroke; soft: Tokens.finderCapsuleStroke }
    Rectangle {
        z: -1; y: 1.5
        visible: !stroke.fine      // hardly there on Apple's at 2x
        width: parent.width; height: parent.height; radius: parent.radius
        color: Tokens.finderCapsuleShadow
    }
}
