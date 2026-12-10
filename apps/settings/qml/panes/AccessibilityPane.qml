import QtQuick
import ShelfKit
import ShelfSettings

// Accessibility (Golden Gate): intro card, then Vision / Physical and Motor link rows. Display, Motion and Zoom
// open working sub-panes; features Shelf has no engine for (screen reader, speech, voice control) are dimmed and
// say why on hover.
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
        TipRow {
            label: qsTr("VoiceOver"); icon: "speaker.wave.2.fill"; iconColor: "black"; minHeight: Tokens.settingsLinkRowHeight
            reason: qsTr("Shelf has no screen reader yet. Orca can be started from a terminal, but Shelf's own surfaces don't expose accessibility names to it.")
            SFSymbol { name: "chevron.right"; pointSize: 9; color: Tokens.labelTertiary }
        }
        LinkRow { label: qsTr("Zoom"); icon: "plus.magnifyingglass"; iconColor: "black"; target: "accessibility/zoom"; onOpen: (t) => pane.navigate(t) }
        LinkRow { label: qsTr("Display"); icon: "display"; iconColor: "blue"; target: "accessibility/display"; onOpen: (t) => pane.navigate(t) }
        LinkRow { label: qsTr("Motion"); icon: "figure.walk.motion"; iconColor: "green"; target: "accessibility/motion"; onOpen: (t) => pane.navigate(t) }
        TipRow {
            label: qsTr("Read & Speak"); icon: "text.bubble.fill"; iconColor: "black"; minHeight: Tokens.settingsLinkRowHeight
            reason: qsTr("Spoken content needs a speech engine (speech-dispatcher), which Shelf doesn't drive yet.")
            SFSymbol { name: "chevron.right"; pointSize: 9; color: Tokens.labelTertiary }
        }
    }
    SectionHeader { text: qsTr("Physical and Motor") }
    Group {
        TipRow {
            label: qsTr("Voice Control"); icon: "waveform"; iconColor: "blue"; minHeight: Tokens.settingsLinkRowHeight
            reason: qsTr("Shelf has no speech recognition for controlling the desktop.")
            SFSymbol { name: "chevron.right"; pointSize: 9; color: Tokens.labelTertiary }
        }
        LinkRow { label: qsTr("Keyboard"); icon: "keyboard"; iconColor: "grey"; target: "keyboard"; onOpen: (t) => pane.navigate(t) }
        LinkRow { label: qsTr("Pointer Control"); icon: "cursorarrow"; iconColor: "grey"; target: "accessibility/display"; onOpen: (t) => pane.navigate(t) }
    }
}
