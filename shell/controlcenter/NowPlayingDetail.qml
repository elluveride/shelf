import QtQuick
import ShelfKit
import ShelfShell
import "../desktop"

// Now Playing opened up in Control Center (CCDetail): bigger artwork, which app it is, progress, transport.
Item {
    id: m
    property color ink: Tokens.ccLabel
    property color ink2: Tokens.ccLabelSecondary
    readonly property bool has: Media.available
    height: col.implicitHeight
    function openPlayer() { Media.open(); ShellState.controlCenterOpen = false }

    Column {
        id: col
        width: parent.width
        spacing: Tokens.controlCenterNpBigGap
        Item {
            width: parent.width; height: Tokens.controlCenterNpBigArt
            AlbumArt {
                id: art
                width: Tokens.controlCenterNpBigArt; height: width; radius: Tokens.controlCenterArtRadius
                color: Tokens.ccArtwork; ink: m.ink2
                clickable: true
                onClicked: m.openPlayer()
            }
            Column {
                id: labels
                anchors { left: art.right; leftMargin: Tokens.controlCenterNpBigGap; right: parent.right; verticalCenter: parent.verticalCenter }
                Row {
                    visible: m.has
                    spacing: Tokens.ccDetailRowGap / 2
                    AppIcon {
                        visible: Media.appId !== ""
                        anchors.verticalCenter: parent.verticalCenter
                        name: visible ? AppsModel.forAppId(Media.appId).icon || Media.appId : ""
                        size: Tokens.widgetsNowPlayingAppIcon
                    }
                    Text { text: Media.identity; textFormat: Text.PlainText; font: Tokens.caption1StyleFont; color: m.ink2 }
                }
                Text {
                    width: parent.width; elide: Text.ElideRight; wrapMode: Text.Wrap; maximumLineCount: 2
                    horizontalAlignment: Text.AlignLeft; textFormat: Text.PlainText
                    text: m.has ? (Media.title || Media.identity) : qsTr("Not Playing")
                    font: Tokens.bodyStyleEmphasizedFont; color: m.ink
                }
                Text {
                    width: parent.width; elide: Text.ElideRight; visible: m.has && text !== ""
                    horizontalAlignment: Text.AlignLeft; textFormat: Text.PlainText
                    text: Media.artist
                    font: Tokens.subheadlineStyleFont; color: m.ink2
                }
            }
            MouseArea { anchors.fill: labels; onClicked: m.openPlayer() }
        }
        PlayerProgress { width: parent.width; ink: m.ink; ink2: m.ink2 }
        Item {
            width: parent.width; height: Tokens.controlCenterNpBigTransportHeight
            Row {
                anchors.centerIn: parent
                Repeater {
                    model: [{ what: "previous", name: "backward.fill" }, { what: "play" }, { what: "next", name: "forward.fill" }]
                    Item {
                        id: b
                        required property var modelData
                        readonly property bool play: modelData.what === "play"
                        readonly property bool usable: m.has && (play ? Media.canPlayPause : modelData.what === "next" ? Media.canNext : Media.canPrevious)
                        width: Tokens.controlCenterNpBigTransportPitch; height: Tokens.controlCenterNpBigTransportHeight
                        opacity: usable ? 1 : Tokens.settingsDisabledOpacity
                        Accessible.role: Accessible.Button
                        Accessible.name: play ? (Media.playing ? qsTr("Pause") : qsTr("Play")) : modelData.what === "next" ? qsTr("Next") : qsTr("Previous")
                        SFSymbol {
                            anchors.centerIn: parent
                            name: b.play ? (m.has && Media.playing ? "pause.fill" : "play.fill") : b.modelData.name
                            pointSize: b.play ? Tokens.controlCenterNpPlayGlyph : Tokens.controlCenterNpSkipGlyph
                            color: m.ink
                        }
                        MouseArea {
                            anchors.fill: parent
                            onClicked: if (b.usable) { if (b.play) Media.playPause(); else if (b.modelData.what === "next") Media.next(); else Media.previous() }
                        }
                    }
                }
            }
        }
    }
}
