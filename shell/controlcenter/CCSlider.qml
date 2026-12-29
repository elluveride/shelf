import QtQuick
import ShelfKit

// Golden Gate slider module (4x1, r23 rounded rect): title, a 4 pt track (no knob) between two symbols, and an
// optional AirPlay button (26 pt light translucent disc, white glyph). Metrics: SPEC-cc-menus-switcher.md 1.
Item {
    id: m
    anchors.fill: parent
    property string title
    property string leading
    property string trailing
    property string button
    property real value: 0.5
    property color ink: Tokens.ccLabel
    property color ink2: ink   // unused; kept for the HUD, which shares this module
    signal moved(real v)
    signal buttonClicked()   // Sound's AirPlay button: the output list
    readonly property real cy: Tokens.controlCenterSliderTrackY

    Text { x: Tokens.controlCenterSliderTitleX; y: Tokens.controlCenterSliderTitleY; text: m.title; font: Tokens.ccTitleFont; color: m.ink }
    SFSymbol { id: lead; x: m.button ? Tokens.controlCenterSliderSoundLeadX : Tokens.controlCenterSliderLeadX; y: m.cy - height / 2; name: m.leading; pointSize: Tokens.controlCenterSliderLeadSymbol; color: m.ink }
    Item {
        id: track
        anchors { left: lead.right; leftMargin: m.button ? Tokens.controlCenterSliderSoundTrackLeadGap : Tokens.controlCenterSliderTrackLeadGap; right: trail.left; rightMargin: m.button ? Tokens.controlCenterSliderSoundTrackTrailGap : Tokens.controlCenterSliderTrackTrailGap }
        y: m.cy - height / 2
        height: 22
        Rectangle {
            anchors.verticalCenter: parent.verticalCenter
            width: parent.width; height: Tokens.controlCenterSliderTrack; radius: height / 2
            color: Tokens.ccTrackEmpty
            Rectangle { width: parent.width * Math.max(0, Math.min(1, m.value)); height: parent.height; radius: height / 2; color: Tokens.ccSliderFill }
        }
        MouseArea {
            anchors.fill: parent
            function set(x) { m.moved(Math.max(0, Math.min(1, x / width))) }
            onPressed: (e) => set(e.x)
            onPositionChanged: (e) => set(e.x)
        }
    }
    SFSymbol {
        id: trail
        anchors { right: btn.visible ? btn.left : parent.right; rightMargin: btn.visible ? Tokens.controlCenterAirplayGap : Tokens.controlCenterSliderTrailRight }
        y: m.cy - height / 2
        name: m.trailing; pointSize: m.button ? Tokens.controlCenterSliderTrailSymbol : Tokens.controlCenterSliderTrailSun; color: m.ink
    }
    Rectangle {
        id: btn
        visible: !!m.button
        anchors { right: parent.right; rightMargin: Tokens.controlCenterAirplayInset }
        y: m.cy - height / 2
        width: visible ? Tokens.controlCenterAirplayButton : 0; height: Tokens.controlCenterAirplayButton; radius: height / 2
        color: Tokens.ccAirplay
        SFSymbol { anchors.centerIn: parent; name: m.button || "airplayaudio"; pointSize: Tokens.controlCenterAirplayGlyph; color: m.ink }
        MouseArea { anchors.fill: parent; onClicked: m.buttonClicked() }
    }
}
