import QtQuick
import ShelfKit
import ShelfSettings

// Accessibility (Golden Gate): intro card, then Vision / Physical and Motor link rows. Voice Control, which nothing
// listens for, is dimmed and says why on hover.
Column {
    id: pane
    property string paneId
    signal navigate(string target)
    width: parent ? parent.width : 0
    spacing: Tokens.settingsGroupGap

    HeroCard {
        symbol: "accessibility"; tint: "blue"; title: qsTr("Accessibility")
        text: qsTr("Personalize Shelf in ways that work best for you with accessibility features for vision, hearing, motor, speech, and cognition.")
    }
    SectionHeader { text: qsTr("Vision") }
    Group {
        LinkRow { label: qsTr("VoiceOver"); icon: "speaker.wave.2.fill"; iconColor: "black"; target: "accessibility/voiceover"; onOpen: (t) => pane.navigate(t) }
        LinkRow { label: qsTr("Zoom"); icon: "plus.magnifyingglass"; iconColor: "black"; target: "accessibility/zoom"; onOpen: (t) => pane.navigate(t) }
        LinkRow { label: qsTr("Display"); icon: "display"; iconColor: "blue"; target: "accessibility/display"; onOpen: (t) => pane.navigate(t) }
        LinkRow { label: qsTr("Motion"); icon: "figure.walk.motion"; iconColor: "green"; target: "accessibility/motion"; onOpen: (t) => pane.navigate(t) }
        LinkRow { label: qsTr("Read & Speak"); icon: "text.bubble.fill"; iconColor: "black"; target: "accessibility/speak"; onOpen: (t) => pane.navigate(t) }
    }
    SectionHeader { text: qsTr("Physical and Motor") }
    Group {
        TipRow {
            label: qsTr("Voice Control"); icon: "waveform"; iconColor: "blue"; minHeight: Tokens.settingsLinkRowHeight
            reason: qsTr("The desktop can\u2019t be controlled by voice. Jarvis can do a few things when asked.")
            SFSymbol { name: "chevron.right"; pointSize: 9; color: Tokens.labelTertiary }
        }
        LinkRow { label: qsTr("Keyboard"); icon: "keyboard"; iconColor: "grey"; target: "keyboard"; onOpen: (t) => pane.navigate(t) }
        LinkRow { label: qsTr("Pointer Control"); icon: "cursorarrow"; iconColor: "grey"; target: "accessibility/display"; onOpen: (t) => pane.navigate(t) }
    }
}
