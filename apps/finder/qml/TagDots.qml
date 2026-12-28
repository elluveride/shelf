import QtQuick
import ShelfKit

// The colours of an item's tags, the last one in front, three at most.
Item {
    id: dots
    property var tags: []
    readonly property var shown: (tags || []).slice(-3)
    readonly property real size: Tokens.finderTagDotSmall
    visible: shown.length > 0
    width: shown.length ? size + (shown.length - 1) * size / 2 : 0
    height: size
    Repeater {
        model: dots.shown
        TagShape {
            name: modelData
            required property string modelData
            required property int index
            readonly property var color_: ({ Red: Tokens.finderTagRed, Orange: Tokens.finderTagOrange, Yellow: Tokens.finderTagYellow, Green: Tokens.finderTagGreen,
                                             Blue: Tokens.finderTagBlue, Purple: Tokens.finderTagPurple, Gray: Tokens.finderTagGray })[modelData]
            x: index * dots.size / 2
            width: dots.size
            color: color_ || Tokens.finderContent     // a tag with a name of its own has no colour
            edgeWidth: 1
            edge: color_ ? Tokens.finderContent : Tokens.labelSecondary
        }
    }
}
