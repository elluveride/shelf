import QtQuick
import ShelfKit

// Large bold page title ("Discover"), 34 pt in the reference.
Text {
    height: Tokens.appStoreTitleHeight
    font: Tokens.appStoreTitleFont
    color: Tokens.labelPrimary
    elide: Text.ElideRight
    verticalAlignment: Text.AlignTop
}
