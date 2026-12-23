import QtQuick
Item {
    property url directory
    Component.onCompleted: undefinedThing.call()
    onDirectoryChanged: { throw new Error("boom") }
}
