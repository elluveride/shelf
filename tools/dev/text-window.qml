// A window with text that Ctrl+A selects (Wayland's primary selection), for App menu > Services (tools/dev/menu-keys.py)
import QtQuick
Window {
    visible: true; width: 640; height: 360; title: "Text window"; color: "white"
    TextEdit { anchors { fill: parent; margins: 20 } focus: true; selectByMouse: true; font.pixelSize: 18; text: "Golden Gate Bridge" }
}
