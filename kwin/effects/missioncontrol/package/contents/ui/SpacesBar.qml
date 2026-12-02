import QtQuick
import org.kde.kwin as KWin

// Spaces bar (5.8): Space names in a row; the current one is highlighted; "+" adds a Space. Clicking a name switches
// to it. (Live thumbnails on hover are the next step.)
Row {
    id: bar
    required property QtObject mc
    spacing: 8
    height: 30

    Repeater {
        model: KWin.Workspace.desktops
        delegate: Rectangle {
            required property QtObject modelData
            readonly property bool current: modelData === KWin.Workspace.currentDesktop
            height: 30
            width: label.implicitWidth + 28
            radius: 15
            color: current ? Qt.rgba(1, 1, 1, 0.28) : (ma.containsMouse ? Qt.rgba(1, 1, 1, 0.16) : Qt.rgba(1, 1, 1, 0.08))
            border.width: 1
            border.color: Qt.rgba(1, 1, 1, current ? 0.45 : 0.18)
            Text {
                id: label
                anchors.centerIn: parent
                text: modelData.name
                color: "white"
                font.pixelSize: 13
                font.weight: parent.current ? Font.DemiBold : Font.Normal
            }
            MouseArea {
                id: ma
                anchors.fill: parent
                hoverEnabled: true
                onClicked: KWin.Workspace.currentDesktop = modelData
            }
        }
    }
    Rectangle {   // add a Space
        height: 30; width: 30; radius: 15
        color: plus.containsMouse ? Qt.rgba(1, 1, 1, 0.22) : Qt.rgba(1, 1, 1, 0.10)
        border.width: 1
        border.color: Qt.rgba(1, 1, 1, 0.22)
        Text { anchors.centerIn: parent; text: "+"; color: "white"; font.pixelSize: 18 }
        MouseArea {
            id: plus
            anchors.fill: parent
            hoverEnabled: true
            onClicked: KWin.Workspace.createDesktop(KWin.Workspace.desktops.length, "Desktop " + (KWin.Workspace.desktops.length + 1))
        }
    }
}
