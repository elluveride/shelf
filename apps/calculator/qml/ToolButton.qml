import QtQuick
import ShelfKit

// Round glass button in the Calculator's top band (sidebar, mode menu).
Item {
    id: btn
    property string symbol
    property string accessibleName
    property real symbolSize: 16
    signal clicked()
    width: Tokens.calculatorToolButtonSize
    height: width

    Rectangle {
        anchors.fill: parent
        radius: width / 2
        color: Tokens.calculatorToolButton
    }
    Rectangle {   // the same pole highlights as the keys, fainter
        anchors.fill: parent
        radius: width / 2
        opacity: 0.6
        gradient: Gradient {
            GradientStop { position: 0; color: Qt.rgba(1, 1, 1, Tokens.calculatorKeyRimStops[0][1]) }
            GradientStop { position: Tokens.calculatorKeyRimStops[3][0]; color: "transparent" }
            GradientStop { position: Tokens.calculatorKeyRimStops[6][0]; color: "transparent" }
            GradientStop { position: 1; color: Qt.rgba(1, 1, 1, Tokens.calculatorKeyRimStops[8][1]) }
        }
    }
    Rectangle {
        anchors.fill: parent
        radius: width / 2
        color: Tokens.calculatorKeyPressed
        visible: tap.pressed
    }
    SFSymbol {
        anchors.centerIn: parent
        name: btn.symbol
        pointSize: btn.symbolSize
        color: Tokens.calculatorToolGlyph
    }
    TapHandler {
        id: tap
        onTapped: btn.clicked()
    }
}
