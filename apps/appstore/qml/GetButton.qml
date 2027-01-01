import QtQuick
import ShelfKit

// The one App Store button: Get / Open / Update, a progress ring with a stop square while installing or updating
// (tap cancels), a spinning ring while queued or removing. State comes from the store; `revision` re-evaluates it.
Item {
    id: root
    property string appId
    property bool large: false
    property string label: ""          // overrides the state text (e.g. "Update All")
    property bool busyOverride: false
    property bool onMedia: false       // on a hero image: light pill that reads on any picture
    signal clicked()

    readonly property string st: store.revision >= 0 && appId !== "" ? store.stateName(appId) : ""
    readonly property real fraction: store.revision >= 0 && appId !== "" ? store.progress(appId) : 0
    readonly property bool ringMode: st === "installing" || st === "updating"
    readonly property bool spinMode: busyOverride || st === "queued" || st === "removing"
    readonly property string text: label !== "" ? label
                                  : st === "get" ? qsTr("Get")
                                  : st === "open" ? qsTr("Open")
                                  : st === "update" ? qsTr("Update")
                                  : st === "installed" ? qsTr("Installed") : ""      // a command line tool: nothing to open
    readonly property bool inert: label === "" && st === "installed"

    implicitWidth: ringMode || spinMode ? Tokens.appStoreRingSize
                   : Math.max(large ? Tokens.appStoreGetLargeWidth : Tokens.appStoreGetWidth,
                              caption.implicitWidth + 2 * (large ? Tokens.appStoreGetLargeHeight : Tokens.appStoreGetHeight) / 2)
    implicitHeight: large ? Tokens.appStoreGetLargeHeight : Tokens.appStoreGetHeight
    width: implicitWidth
    height: implicitHeight
    visible: label !== "" || st !== "unavailable"
    Accessible.role: Accessible.Button
    Accessible.name: ringMode ? qsTr("Stop") : text
    Accessible.onPressAction: label !== "" ? clicked() : store.activate(appId)
    Accessible.description: store.revision >= 0 && appId !== "" ? store.statusText(appId) : ""

    Rectangle {
        id: pill
        visible: !root.ringMode && !root.spinMode
        anchors.fill: parent
        radius: height / 2
        color: root.inert ? "transparent" : root.onMedia ? (tap.pressed ? Tokens.appStoreGetButtonOnMediaPressed : Tokens.appStoreGetButtonOnMedia)
                            : (tap.pressed ? Tokens.appStoreGetButtonPressed : Tokens.appStoreGetButton)
        Text {
            id: caption
            anchors.centerIn: parent
            text: root.text
            font: Tokens.appStoreButtonFont
            color: root.inert ? Tokens.labelSecondary : Tokens.accent
        }
    }

    Loader {
        active: root.ringMode || root.spinMode
        anchors.centerIn: parent
        width: Tokens.appStoreRingSize; height: width
        sourceComponent: Item {
            Canvas {
                id: ring
                anchors.fill: parent
                property real fraction: root.fraction
                property bool spin: root.spinMode
                property color track: Tokens.appStoreRingTrack
                property color fill: Tokens.accent
                onFractionChanged: requestPaint()
                onSpinChanged: requestPaint()
                onTrackChanged: requestPaint()
                onFillChanged: requestPaint()
                onPaint: {
                    const ctx = getContext("2d")
                    const s = Tokens.appStoreRingStroke
                    const r = (width - s) / 2
                    ctx.reset()
                    ctx.lineWidth = s
                    ctx.strokeStyle = track
                    ctx.beginPath(); ctx.arc(width / 2, height / 2, r, 0, 2 * Math.PI); ctx.stroke()
                    ctx.strokeStyle = fill
                    ctx.lineCap = "round"
                    ctx.beginPath()
                    const start = -Math.PI / 2
                    ctx.arc(width / 2, height / 2, r, start, start + 2 * Math.PI * (spin ? 0.25 : Math.max(0.02, fraction)))
                    ctx.stroke()
                }
                RotationAnimator on rotation {
                    running: ring.spin
                    from: 0; to: 360
                    duration: Tokens.appStoreSpinMs
                    loops: Animation.Infinite
                }
            }
            Rectangle {   // stop square
                visible: root.ringMode
                anchors.centerIn: parent
                width: Tokens.appStoreRingStop; height: width
                radius: Tokens.appStoreRingStopRadius
                color: Tokens.accent
            }
        }
    }

    MouseArea {   // accepts the press, so a row's own click handler underneath never fires too
        id: tap
        anchors.fill: parent
        enabled: root.label !== "" || (root.st !== "removing" && !root.inert)
        onClicked: {
            if (root.label !== "")
                root.clicked()
            else
                store.activate(root.appId)
        }
    }
}
