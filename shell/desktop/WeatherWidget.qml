import QtQuick
import ShelfKit
import ShelfShell

// Weather widget content. No weather provider yet (a network service needs the owner's OK): outside --demo it
// says so. medium adds the hourly strip (demo only).
Item {
    id: wx
    property string size: "small"
    property QtObject look   // WidgetCard's colours
    readonly property bool demo: ShellState.demo
    Column {
        width: wx.size === "medium" ? parent.width / 2 : parent.width
        spacing: 0
        Text { text: wx.demo ? "Phoenix" : "Weather"; font: Tokens.headlineStyleFont; color: wx.look.ink }
        Text {
            text: wx.demo ? "67°" : "--°"
            font.family: Tokens.fontFamilyDisplay
            font.pixelSize: 40
            font.weight: Font.Light
            color: wx.look.ink
        }
    }
    Column {
        anchors.bottom: parent.bottom
        visible: wx.size === "small"
        SFSymbol { name: "cloud.sun"; color: wx.look.ink; pointSize: 15 }
        Text { text: wx.demo ? "Sunny" : "No location"; font: Tokens.caption1StyleEmphasizedFont; color: wx.look.ink }
        Text { text: wx.demo ? "H:74° L:51°" : "Not set up"; font: Tokens.caption1StyleEmphasizedFont; color: wx.look.inkSecondary }
    }
    Column {   // medium: conditions top-right
        visible: wx.size === "medium"
        anchors.right: parent.right
        SFSymbol { anchors.right: parent.right; name: "cloud.sun"; color: wx.look.ink; pointSize: 15 }
        Text { anchors.right: parent.right; text: wx.demo ? "Sunny" : "No location"; font: Tokens.caption1StyleEmphasizedFont; color: wx.look.ink }
        Text { anchors.right: parent.right; text: wx.demo ? "H:74° L:51°" : ""; font: Tokens.caption1StyleEmphasizedFont; color: wx.look.ink }
    }
    Row {   // medium: hourly strip (demo data) or the honest empty state
        visible: wx.size === "medium"
        anchors.bottom: parent.bottom
        width: parent.width
        Repeater {
            model: wx.demo ? [["10AM", "67°"], ["11AM", "69°"], ["12PM", "71°"], ["1PM", "73°"], ["2PM", "74°"], ["3PM", "74°"]] : []
            Column {
                required property var modelData
                width: parent.width / 6
                spacing: 3
                Text { anchors.horizontalCenter: parent.horizontalCenter; text: modelData[0]; font: Tokens.caption2StyleEmphasizedFont; color: wx.look.inkSecondary }
                SFSymbol { anchors.horizontalCenter: parent.horizontalCenter; name: "sun.max"; color: wx.look.ink; pointSize: 13 }
                Text { anchors.horizontalCenter: parent.horizontalCenter; text: modelData[1]; font: Tokens.caption1StyleEmphasizedFont; color: wx.look.ink }
            }
        }
        Text {
            visible: !wx.demo
            text: "Weather needs a location service, which isn't set up yet."
            width: parent.width
            wrapMode: Text.Wrap
            font: Tokens.caption1StyleEmphasizedFont
            color: wx.look.inkSecondary
        }
    }
}
