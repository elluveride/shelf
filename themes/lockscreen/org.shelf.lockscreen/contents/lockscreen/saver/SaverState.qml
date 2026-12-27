pragma Singleton
import QtQml

// One greeter, one saver: every display has its own LockScreen.qml, and a key or the pointer on one of them ends it on all.
QtObject {
    property bool ended: false
}
