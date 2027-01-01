import QtQuick
import QtQuick.Dialogs
import ShelfKit
import ShelfSettings
import "DisplayLayout.js" as DL

// Displays, macOS-style: drag the displays into place (snaps flush on release, applied at once), pick the main
// display, resolution + refresh rate and scale. Everything goes through kscreen-doctor (libkscreen); KWin persists it
// in ~/.config/kwinoutputconfig.json. Without kscreen-doctor (or with no outputs) the pane falls back to a read-only
// list of Qt's screens. Brightness is KWin's per-output brightness (kscreen-doctor output.X.brightness.N; DDC/CI or
// KWin's own dimming on desktop monitors); only without it a real backlight via brightnessctl --class=backlight
// (plain brightnessctl picked the first LED device on a desktop: the keyboard's Kana LED).
Column {
    id: pane
    property string paneId
    signal navigate(string target)
    spacing: Tokens.settingsGroupGap

    property bool hasBacklight: false
    readonly property bool kwinDim: live && !!selected && selected.brightness >= 0
    readonly property bool canDim: kwinDim || hasBacklight
    readonly property bool canArrange: SystemInfo.hasProgram("kscreen-doctor")
    property real brightness: 0.7
    property var outputs: []          // DL.parse(kscreen-doctor -j)
    property bool loaded: false
    property bool busy: false
    property string selectedName: ""
    readonly property bool live: canArrange && outputs.length > 0
    readonly property var selected: {
        for (let i = 0; i < outputs.length; ++i)
            if (outputs[i].name === selectedName)
                return outputs[i]
        return outputs.length ? outputs[0] : null
    }
    readonly property int selectedIndex: outputs.indexOf(selected)

    function refresh() {
        if (!canArrange) {
            loaded = true
            return
        }
        SystemInfo.run("kscreen-doctor", ["-j"], (code, out) => {
            const outs = code === 0 ? DL.parse(out) : []
            let keep = false
            for (const o of outs)
                if (o.name === pane.selectedName) keep = true
            if (!keep) {
                pane.selectedName = ""
                for (const o of outs)
                    if (o.primary) pane.selectedName = o.name
            }
            pane.outputs = outs
            pane.loaded = true
        })
    }
    // One kscreen-doctor call per change (several output.* args at once), then re-read what KWin really did.
    function apply(args) {
        if (!args.length) {
            refresh()
            return
        }
        busy = true
        args = DL.withMain(outputs, args)
        SystemInfo.run("kscreen-doctor", args, (code, out) => {
            pane.busy = false
            if (code !== 0)
                console.warn("kscreen-doctor", args.join(" "), "failed:", code)
            pane.refresh()
        })
    }
    function rects() { return outputs.map(o => ({ x: o.x, y: o.y, width: o.width, height: o.height })) }
    // A display was dropped at logical position `pos`: snap it flush, show it there at once, apply.
    function moveDisplay(index, pos, align) {
        const p = DL.snap(rects(), index, pos, align)
        const args = DL.positionArgs(outputs, p)
        outputs = outputs.map((o, i) => Object.assign({}, o, { x: p[i].x, y: p[i].y }))
        apply(args)
    }
    function makeMain(name) { apply(DL.priorityArgs(outputs, name)) }
    // New mode or scale for the selected display; its neighbours stay flush when its logical size changes.
    function changeSize(modeId, scale) {
        const o = selected
        if (!o) return
        const sz = DL.logicalSize(o, modeId, scale)
        const p = DL.relayout(rects(), selectedIndex, sz.width, sz.height)
        let args = modeId !== o.currentModeId ? DL.modeArgs(o.name, modeId) : []
        if (scale !== o.scale)
            args = args.concat(DL.scaleArgs(o.name, scale))
        apply(args.concat(DL.positionArgs(outputs, p)))
    }

    Component.onCompleted: {
        refresh()
        if (SystemInfo.hasProgram("brightnessctl")) SystemInfo.run("brightnessctl", ["--class=backlight", "-m"], (code, out) => {
            const f = out.trim().split(",")
            if (code === 0 && f.length > 3 && f[1] === "backlight") {
                pane.hasBacklight = true
                pane.brightness = parseInt(f[3]) / 100
            }
        })
    }

    // A display as drawn in the arrangement: bezel, wallpaper, menu-bar strip on the main display, name.
    component DisplayArt: Rectangle {
        id: art
        property var out
        property bool selected: false
        radius: Tokens.settingsDisplaysRadius
        color: Tokens.settingsDisplayBezel
        Image {
            anchors.fill: parent
            anchors.margins: Tokens.settingsDisplaysBezel
            source: AssetPaths.wallpaper(ShellSettings.wallpaper, Tokens.dark)
            sourceSize: Qt.size(Tokens.settingsDisplaysMaxDisplayWidth * 2, Tokens.settingsDisplaysMaxDisplayWidth * 2)
            fillMode: Image.PreserveAspectCrop
            asynchronous: true
            Rectangle {
                visible: !!art.out && art.out.primary
                width: parent.width; height: Tokens.settingsDisplaysMenuBar
                color: Tokens.settingsDisplayMenuBar
            }
        }
        Rectangle {
            anchors.centerIn: parent
            width: name.implicitWidth + 2 * Tokens.settingsDisplaysLabelPadding
            height: name.implicitHeight + Tokens.settingsDisplaysLabelPadding
            radius: height / 2
            color: Tokens.settingsDisplayLabel
            visible: !!art.out && width < art.width
            Text {
                id: name
                anchors.centerIn: parent
                text: art.out ? art.out.name : ""
                font: Tokens.subheadlineStyleEmphasizedFont
                color: Tokens.settingsDisplayLabelText
            }
        }
        Rectangle {
            anchors.fill: parent
            radius: art.radius
            color: "transparent"
            visible: art.selected
            border.width: Tokens.settingsDisplaysSelectedBorder
            border.color: Window.active ? Tokens.accent : Tokens.controlAccentInactive
        }
    }

    // ---- arrangement (2+ displays)
    Group {
        visible: pane.live && pane.outputs.length > 1
        Item {
            id: canvas
            objectName: "arrangement"
            width: parent.width
            height: Tokens.settingsDisplaysArrangeHeight
            readonly property var box: {
                let x0 = Infinity, y0 = Infinity, x1 = -Infinity, y1 = -Infinity, wMax = 1
                for (const o of pane.outputs) {
                    x0 = Math.min(x0, o.x); y0 = Math.min(y0, o.y)
                    x1 = Math.max(x1, o.x + o.width); y1 = Math.max(y1, o.y + o.height)
                    wMax = Math.max(wMax, o.width)
                }
                return pane.outputs.length ? { x: x0, y: y0, w: x1 - x0, h: y1 - y0, wMax: wMax }
                                           : { x: 0, y: 0, w: 1, h: 1, wMax: 1 }
            }
            readonly property real k: Math.min((width - 2 * Tokens.settingsDisplaysArrangePadding) / box.w,
                                               (height - 2 * Tokens.settingsDisplaysArrangePadding) / box.h,
                                               Tokens.settingsDisplaysMaxDisplayWidth / box.wMax)
            readonly property real ox: (width - box.w * k) / 2
            readonly property real oy: (height - box.h * k) / 2

            Repeater {
                model: pane.outputs.length
                DisplayArt {
                    id: disp
                    required property int index
                    objectName: "display-" + (out ? out.name : "")
                    out: pane.outputs[index]
                    selected: pane.selectedIndex === index
                    readonly property real homeX: out ? canvas.ox + (out.x - canvas.box.x) * canvas.k : 0
                    readonly property real homeY: out ? canvas.oy + (out.y - canvas.box.y) * canvas.k : 0
                    x: homeX; y: homeY
                    width: out ? out.width * canvas.k : 0; height: out ? out.height * canvas.k : 0
                    z: mover.pressed ? 1 : 0
                    Behavior on x { enabled: !mover.pressed; MotionAnimation { duration: Tokens.settingsDisplaysSnapMs } }
                    Behavior on y { enabled: !mover.pressed; MotionAnimation { duration: Tokens.settingsDisplaysSnapMs } }
                    MouseArea {
                        id: mover
                        anchors.fill: parent
                        enabled: !pane.busy
                        preventStealing: true
                        drag.target: disp
                        drag.threshold: Tokens.settingsDisplaysBezel * 2
                        property real startX
                        property real startY
                        onPressed: { pane.selectedName = disp.out.name; startX = disp.x; startY = disp.y }
                        onReleased: {
                            const moved = disp.x !== startX || disp.y !== startY
                            const pos = { x: (disp.x - canvas.ox) / canvas.k + canvas.box.x,
                                          y: (disp.y - canvas.oy) / canvas.k + canvas.box.y }
                            disp.x = Qt.binding(() => disp.homeX)
                            disp.y = Qt.binding(() => disp.homeY)
                            if (moved)
                                pane.moveDisplay(disp.index, pos, Tokens.settingsDisplaysAlignSnap / canvas.k)
                        }
                    }
                }
            }
        }
        Text {
            x: Tokens.settingsGroupPadding
            width: parent.width - 2 * x
            height: implicitHeight + Tokens.settingsDisplaysHintGap
            horizontalAlignment: Text.AlignHCenter
            text: qsTr("To rearrange displays, drag them to the desired position.")
            font: Tokens.subheadlineStyleFont
            color: Tokens.labelSecondary
            wrapMode: Text.WordWrap
        }
    }

    // ---- one display: just the display
    Group {
        visible: pane.live && pane.outputs.length === 1
        Item {
            width: parent.width
            height: Tokens.settingsDisplaysSingleHeight
            DisplayArt {
                anchors.centerIn: parent
                out: pane.selected
                width: Tokens.settingsDisplaysSingleWidth
                height: pane.selected ? width * pane.selected.height / Math.max(1, pane.selected.width) : 0
            }
        }
    }

    // ---- the selected display's settings
    SectionHeader {
        visible: pane.live
        text: pane.selected ? pane.selected.name : ""
    }
    Group {
        visible: pane.live
        SettingRow {
            label: qsTr("Use as")
            visible: pane.outputs.length > 1
            PopupButton {
                enabled: !pane.busy
                options: [{ value: "main", text: qsTr("Main display") }, { value: "extended", text: qsTr("Extended display") }]
                value: pane.selected && pane.selected.primary ? "main" : "extended"
                onActivated: (v) => {
                    if (v === "main")
                        pane.makeMain(pane.selected.name)
                    else   // the main display stepping down hands "main" to the next one
                        for (const o of pane.outputs)
                            if (o.name !== pane.selected.name) { pane.makeMain(o.name); break }
                }
            }
        }
        SettingRow {
            label: qsTr("Resolution")
            PopupButton {
                enabled: !pane.busy && options.length > 1
                options: pane.selected ? DL.resolutionOptions(pane.selected) : []
                value: pane.selected ? DL.currentResolution(pane.selected) : ""
                onActivated: (v) => pane.changeSize(DL.modeForResolution(pane.selected, v), pane.selected.scale)
            }
        }
        SettingRow {
            label: qsTr("Refresh rate")
            PopupButton {
                enabled: !pane.busy && options.length > 1
                options: pane.selected ? DL.refreshOptions(pane.selected, DL.currentResolution(pane.selected)) : []
                value: pane.selected ? pane.selected.currentModeId : ""
                onActivated: (v) => pane.changeSize(v, pane.selected.scale)
            }
        }
        SettingRow {
            label: qsTr("Scale")
            detail: qsTr("Larger scales make text and controls bigger, with less space on the display.")
            PopupButton {
                enabled: !pane.busy
                options: pane.selected ? DL.scaleOptions(pane.selected.scale) : []
                value: pane.selected ? Math.round(pane.selected.scale * 100) / 100 : 1
                onActivated: (v) => pane.changeSize(pane.selected.currentModeId, v)
            }
        }
        // only for a display that can do it, as in macOS
        SettingRow {
            objectName: "vrrRow"
            visible: !!pane.selected && pane.selected.vrr !== null
            label: qsTr("Variable refresh rate")
            detail: qsTr("The display waits for each frame of a game or video. Automatic does so only in full screen.")
            PopupButton {
                enabled: !pane.busy
                options: [{ value: "automatic", text: qsTr("Automatic") }, { value: "always", text: qsTr("Always") }, { value: "never", text: qsTr("Off") }]
                value: pane.selected && pane.selected.vrr ? pane.selected.vrr : ""
                onActivated: (v) => { if (v !== pane.selected.vrr) pane.apply(DL.vrrArgs(pane.selected.name, v)) }
            }
        }
        SettingRow {
            objectName: "hdrRow"
            visible: !!pane.selected && pane.selected.hdr !== null
            label: qsTr("High Dynamic Range")
            detail: qsTr("Shows brighter highlights and more colors in videos and games made for it.")
            Switch {
                enabled: !pane.busy
                Accessible.name: qsTr("High Dynamic Range")
                checked: !!pane.selected && pane.selected.hdr === true
                onToggled: (v) => pane.apply(DL.hdrArgs(pane.selected, v))
            }
        }
        // KWin corrects the colours itself; with HDR on it goes by what the display says
        SettingRow {
            objectName: "profileRow"
            visible: !!pane.selected && pane.selected.profile !== null && pane.selected.hdr !== true
            label: qsTr("Color profile")
            detail: qsTr("A measured profile (an ICC file) makes the display's colors exact.")
            PopupButton {
                enabled: !pane.busy
                options: pane.selected ? DL.profileOptions(pane.selected) : []
                value: pane.selected && pane.selected.profile ? pane.selected.profile : ""
                onActivated: (v) => {
                    if (v === "choose") iccFile.open()
                    else if (v !== pane.selected.profile) pane.apply(DL.profileArgs(pane.selected.name, v, pane.selected.icc))
                }
            }
        }
    }
    FileDialog {
        id: iccFile
        title: qsTr("Choose a color profile")
        nameFilters: [qsTr("Color profiles (*.icc *.icm *.ICC *.ICM)")]
        onAccepted: pane.apply(DL.profileArgs(pane.selected.name, "ICC", decodeURIComponent(String(selectedFile).replace(/^file:\/\//, ""))))
    }

    // ---- fallback: what Qt sees, read-only
    Group {
        visible: pane.loaded && !pane.live
        Row {
            x: Tokens.settingsGroupPadding; height: Tokens.settingsDisplaysSingleHeight
            spacing: Tokens.settingsDisplaysArrangePadding
            Repeater {
                model: Qt.application.screens
                Column {
                    required property var modelData
                    anchors.verticalCenter: parent.verticalCenter
                    spacing: Tokens.settingsDisplaysLabelPadding
                    DisplayArt {
                        anchors.horizontalCenter: parent.horizontalCenter
                        width: Tokens.settingsDisplaysSingleWidth * 2 / 3
                        height: width * parent.modelData.height / Math.max(1, parent.modelData.width)
                    }
                    Text {
                        anchors.horizontalCenter: parent.horizontalCenter
                        text: parent.modelData.name; font: Tokens.emphasizedFont; color: Tokens.labelPrimary
                    }
                    Text {
                        anchors.horizontalCenter: parent.horizontalCenter
                        text: (parent.modelData.width * parent.modelData.devicePixelRatio) + " × " + (parent.modelData.height * parent.modelData.devicePixelRatio)
                        font: Tokens.subheadlineStyleFont; color: Tokens.labelSecondary
                    }
                }
            }
        }
    }
    Group {
        visible: pane.loaded && !pane.live
        Repeater {
            model: Qt.application.screens
            SettingRow {
                required property var modelData
                label: qsTr("Resolution (%1)").arg(modelData.name)
                detail: pane.canArrange ? qsTr("This display can't be changed here.")
                                        : qsTr("Needs the libkscreen package to change displays here.")
                Text {
                    text: qsTr("%1 × %2 at %3×").arg(modelData.width).arg(modelData.height).arg(modelData.devicePixelRatio)
                    font: Tokens.bodyFont; color: Tokens.labelSecondary
                }
            }
        }
    }

    Group {
        visible: pane.canDim || !ShellSettings.onlyPresent
        SettingRow {
            label: qsTr("Brightness")
            enabled: pane.canDim
            detail: pane.canDim ? "" : qsTr("This display\u2019s brightness can\u2019t be changed here.")
            Slider {
                width: Tokens.settingsSliderWidth
                value: pane.kwinDim ? pane.selected.brightness : pane.brightness
                leftIcon: "sun.min"; rightIcon: "sun.max"
                onMoved: (v) => { pane.brightness = v; dimApply.restart() }
            }
            // one kscreen-doctor/brightnessctl run per burst of slider moves, not per pointer event
            Timer {
                id: dimApply
                interval: 60
                onTriggered: {
                    if (pane.kwinDim) {
                        const o = pane.selected
                        o.brightness = pane.brightness   // keeps the slider where it was dropped until the next refresh
                        SystemInfo.run("kscreen-doctor", DL.brightnessArgs(o.name, pane.brightness), null)
                    } else if (pane.hasBacklight)
                        SystemInfo.run("brightnessctl", ["--class=backlight", "set", Math.round(pane.brightness * 100) + "%"], null)
                }
            }
        }
    }
    Group {
        SettingRow {
            label: qsTr("Glass quality")
            detail: WindowManager.glassQuality !== "auto" ? qsTr("The blur behind the menu bar, the Dock and panels.")
                  : WindowManager.glassNow === 1 ? qsTr("The blur behind the menu bar, the Dock and panels. This graphics card gets the reduced one.")
                  : WindowManager.glassNow === 0 ? qsTr("Surfaces are solid, because blur would be too slow on this computer.")
                  : qsTr("The blur behind the menu bar, the Dock and panels, as good as the graphics card can do it.")
            PopupButton {
                objectName: "glassQuality"
                options: [{ value: "auto", text: qsTr("Automatic") }, { value: "full", text: qsTr("Full") },
                          { value: "reduced", text: qsTr("Reduced") }, { value: "off", text: qsTr("Off") }]
                value: WindowManager.glassQuality
                onActivated: (v) => WindowManager.setGlassQuality(v)
            }
        }
    }
    FooterButtons {
        Tip {
            reason: qsTr("Shelf has no more display options.")
            PushButton { text: qsTr("Advanced…") }
        }
        PushButton { text: qsTr("Night Shift…"); onClicked: pane.navigate("displays/nightshift") }
        Tip { reason: qsTr("Shelf has no help book."); HelpButton {} }
    }
}
