import QtQuick
import ShelfKit

// Welcome: "hello" in a dozen languages, one after another, like the Mac's first boot.
SetupPage {
    id: page
    headerVisible: false
    readonly property var greetings: ["hello", "bonjour", "hola", "ciao", "hallo", "olá", "hej", "merhaba",
                                      "привет", "γεια σας", "こんにちは", "你好", "안녕하세요", "salut"]
    property int i: 0

    Text {
        id: hello
        objectName: "hello"
        anchors.horizontalCenter: parent.horizontalCenter
        y: parent.height * 0.36 - height / 2
        text: page.greetings[page.i]
        font: Tokens.setupHelloFont
        color: Tokens.labelPrimary
        transform: Translate { id: shift; y: 0 }
    }
    SequentialAnimation {
        running: true
        loops: Animation.Infinite
        PauseAnimation { duration: 1700 }
        ParallelAnimation {
            NumberAnimation { target: hello; property: "opacity"; to: 0; duration: 380; easing.type: Easing.InCubic }
            NumberAnimation { target: shift; property: "y"; to: -Tokens.setupAssistantHelloShift; duration: 380; easing.type: Easing.InCubic }
        }
        ScriptAction { script: page.i = (page.i + 1) % page.greetings.length }
        PropertyAction { target: shift; property: "y"; value: Tokens.setupAssistantHelloShift }
        ParallelAnimation {
            NumberAnimation { target: hello; property: "opacity"; to: 1; duration: 420; easing.type: Easing.OutCubic }
            NumberAnimation { target: shift; property: "y"; to: 0; duration: 420; easing.type: Easing.OutCubic }
        }
    }
    Column {
        anchors.horizontalCenter: parent.horizontalCenter
        y: parent.height * 0.62
        width: Tokens.setupAssistantSubtitleWidth
        spacing: Tokens.setupAssistantSubtitleGap
        Text {
            width: parent.width
            horizontalAlignment: Text.AlignHCenter
            text: qsTr("Welcome to Shelf")
            font: Tokens.title1StyleEmphasizedFont
            color: Tokens.labelPrimary
        }
        Text {
            width: parent.width
            horizontalAlignment: Text.AlignHCenter
            wrapMode: Text.WordWrap
            text: qsTr("Shelf is installed. A few quick choices and your desktop is ready. Each one takes effect as you make it, and all of them can be changed later in System Settings.")
            font: Tokens.bodyFont
            color: Tokens.labelSecondary
            lineHeight: Tokens.bodyStyleLineHeight + 2
            lineHeightMode: Text.FixedHeight
        }
    }
}
