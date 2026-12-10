import QtQuick
import QtQuick.Controls.Basic as B
import ShelfKit

// Wraps a control Shelf can't operate yet: the control is disabled (dimmed) and hovering it says why.
//   Tip { reason: qsTr("…"); PushButton { text: qsTr("Add User…") } }
Item {
    id: tip
    property string reason
    default property alias content: box.data
    implicitWidth: box.childrenRect.width
    implicitHeight: box.childrenRect.height
    width: implicitWidth; height: implicitHeight

    Item {
        id: box
        enabled: false
        width: childrenRect.width; height: childrenRect.height
    }
    HoverHandler { id: hover; enabled: tip.reason !== "" }
    TipBubble { visible: hover.hovered; text: tip.reason }
}
