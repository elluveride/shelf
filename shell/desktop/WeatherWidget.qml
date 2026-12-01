import QtQuick
import ShelfKit
import ShelfShell

// Placeholder until a weather provider is chosen (needs the owner's OK: it is a network service).
WidgetCard {
    Column {
        anchors.fill: parent
        spacing: 0
        Text { text: ShellState.demo ? "Phoenix" : "Weather"; font: Tokens.headlineStyleFont; color: "white" }
        Text {
            text: ShellState.demo ? "67°" : "--°"
            font.family: Tokens.fontFamily
            font.pixelSize: 40
            font.weight: Font.Light
            color: "white"
        }
        Item { width: 1; height: 8 }
        SFSymbol { name: "cloud.sun"; color: "white"; pointSize: 13 }
        Text { text: ShellState.demo ? "Sunny" : "No location"; font: Tokens.caption1StyleEmphasizedFont; color: "white" }
        Text { text: ShellState.demo ? "H:74° L:51°" : ""; font: Tokens.caption1StyleEmphasizedFont; color: "white" }
    }
}
