pragma Singleton
import QtQuick

// When this app's last help tag went away (HelpTag.qml)
QtObject {
    property bool up: false
    property double gone: 0
    function recent() { return up || Date.now() - gone < Tokens.tipAgainMs }
}
