import QtQuick
import QtTest
import "../../qml/DisplayLayout.js" as DL

// Pure geometry for Settings > Displays: kscreen-doctor JSON -> logical rects, snapping a dragged display flush
// against its neighbour, and the kscreen-doctor argument lists that apply the result.
TestCase {
    name: "DisplayLayout"

    function output(name, x, y, w, h, extra) {
        const o = { name: name, enabled: true, connected: true, pos: { x: x, y: y }, size: { width: w, height: h },
                    scale: 1, rotation: 1, priority: 0, currentModeId: name + "-m0", preferredModes: [name + "-m0"],
                    modes: [{ id: name + "-m0", name: w + "x" + h + "@60", refreshRate: 60, size: { width: w, height: h } }] }
        for (const k in extra) o[k] = extra[k]
        return o
    }
    function rect(x, y, w, h) { return { x: x, y: y, width: w, height: h } }

    // ---- parse
    function test_parse_sample() {
        // shape of `kscreen-doctor -j` under KWin 6.8 (two virtual outputs, Virtual-1 is main and sits on the right)
        const json = JSON.stringify({ outputs: [
            output("Virtual-1", 1280, 0, 1280, 800, { priority: 1 }),
            output("Virtual-0", 0, 0, 1280, 800, { priority: 2 }) ] })
        const outs = DL.parse(json)
        compare(outs.length, 2)
        compare(outs[0].name, "Virtual-0", "sorted left to right")
        compare(outs[1].name, "Virtual-1")
        compare(outs[1].x, 1280); compare(outs[1].y, 0)
        compare(outs[1].width, 1280); compare(outs[1].height, 800)
        verify(outs[1].primary); verify(!outs[0].primary)
    }
    function test_parse_logical_size_uses_scale_and_rotation() {
        const outs = DL.parse({ outputs: [
            output("DP-1", 0, 0, 3840, 2160, { scale: 2 }),
            output("DP-2", 1920, 0, 1920, 1080, { scale: 1.5 }),
            output("HDMI-A-1", 3200, 0, 1920, 1080, { rotation: 2 }) ] })
        compare(outs[0].width, 1920); compare(outs[0].height, 1080)
        compare(outs[0].pixelWidth, 3840)
        compare(outs[1].width, 1280); compare(outs[1].height, 720)
        compare(outs[2].width, 1080, "rotated 90° swaps width and height"); compare(outs[2].height, 1920)
    }
    function test_parse_skips_disabled_and_disconnected() {
        const outs = DL.parse({ outputs: [
            output("A", 0, 0, 100, 100),
            output("B", 100, 0, 100, 100, { enabled: false }),
            output("C", 200, 0, 100, 100, { connected: false }) ] })
        compare(outs.length, 1)
        compare(outs[0].name, "A")
        verify(outs[0].primary, "a lone display is the main display even without priority 1")
    }
    function test_color_profile() {
        const outs = DL.parse(JSON.stringify({ outputs: [ output("DP-1", 0, 0, 1920, 1080), output("DP-2", 1920, 0, 1920, 1080, { colorProfileSource: 1, iccProfilePath: "/home/a/My display.v2.icc" }),
                                                          output("DP-3", 3840, 0, 1920, 1080, { colorProfileSource: 7 }) ] }))
        compare(outs[0].profile, null); compare(outs[2].profile, null)
        compare(outs[1].profile, "ICC")
        compare(DL.profileOptions(outs[1]).map(o => o.value), ["sRGB", "EDID", "ICC", "choose"])
        compare(DL.profileOptions(outs[1])[2].text, "My display.v2")
        compare(DL.profileArgs("DP-2", "EDID", outs[1].icc), ["output.DP-2.colorProfileSource.EDID"])
        compare(DL.profileArgs("DP-2", "ICC", "/a b/c.d.icc"), ["output.DP-2.iccprofile./a b/c.d.icc", "output.DP-2.colorProfileSource.ICC"])
    }
    function test_hdr_and_variable_refresh() {
        // what libkscreen 6.8's ConfigSerializer writes for a display without, with one, and with all of it
        const outs = DL.parse({ outputs: [ output("DP-1", 0, 0, 1920, 1080),
                                           output("DP-2", 1920, 0, 1920, 1080, { vrrPolicy: 2 }),
                                           output("DP-3", 3840, 0, 1920, 1080, { vrrPolicy: 0, hdr: false, wcg: false, "sdr-brightness": 200 }),
                                           output("DP-4", 5760, 0, 1920, 1080, { vrrPolicy: 9, hdr: true }) ] })
        compare(outs[0].hdr, null); compare(outs[0].vrr, null); compare(outs[0].wideColor, null)
        compare(outs[1].hdr, null); compare(outs[1].vrr, "automatic")
        compare(outs[2].hdr, false); compare(outs[2].vrr, "never")
        compare(outs[3].hdr, true); compare(outs[3].vrr, null, "a policy nobody knows yet isn't offered")
        compare(DL.hdrArgs(outs[2], true), ["output.DP-3.hdr.enable", "output.DP-3.wcg.enable"])
        compare(DL.hdrArgs(outs[2], false), ["output.DP-3.hdr.disable", "output.DP-3.wcg.disable"])
        compare(DL.hdrArgs(outs[3], false), ["output.DP-4.hdr.disable"])
        compare(DL.vrrArgs("DP-2", "always"), ["output.DP-2.vrrpolicy.always"])
    }
    function test_parse_brightness() {
        // KWin 6.8 reports per-output brightness 0..1 (kscreen-doctor -j); older KWin leaves it out
        const outs = DL.parse({ outputs: [ output("DP-1", 0, 0, 1920, 1080, { brightness: 0.9 }),
                                           output("HDMI-A-1", 1920, 0, 1920, 1080) ] })
        compare(outs[0].brightness, 0.9)
        compare(outs[1].brightness, -1, "no brightness control")
        compare(DL.brightnessArgs("DP-1", 0.904), ["output.DP-1.brightness.90"])
        compare(DL.brightnessArgs("DP-1", 1.4), ["output.DP-1.brightness.100"])
    }
    function test_parse_garbage() {
        compare(DL.parse("").length, 0)
        compare(DL.parse("not json").length, 0)
        compare(DL.parse({}).length, 0)
    }

    // ---- snap
    function test_snap_to_left_edge() {
        // B (right of A) is dropped overlapping A's left half: it ends up flush on A's left, then x shifts to 0
        const r = [rect(0, 0, 1280, 800), rect(1280, 0, 1280, 800)]
        const p = DL.snap(r, 1, { x: -900, y: 30 }, 0)
        compare(p[1].x, 0); compare(p[1].y, 30)
        compare(p[0].x, 1280); compare(p[0].y, 0)
    }
    function test_snap_closes_gap() {
        const r = [rect(0, 0, 1920, 1080), rect(1920, 0, 1280, 800)]
        const p = DL.snap(r, 1, { x: 2500, y: 100 }, 0)
        compare(p[1].x, 1920, "a gap closes onto the right edge"); compare(p[1].y, 100)
        compare(p[0].x, 0); compare(p[0].y, 0)
    }
    function test_snap_above() {
        const r = [rect(0, 0, 1920, 1080), rect(1920, 0, 1280, 800)]
        const p = DL.snap(r, 1, { x: 300, y: -700 }, 0)
        // flush on top of A: y = -800 before normalising, so A moves down by 800
        compare(p[1].x, 300); compare(p[1].y, 0)
        compare(p[0].x, 0); compare(p[0].y, 800)
    }
    function test_snap_never_detaches() {
        // dropped far away diagonally: still shares an edge with A (not just a corner)
        const r = [rect(0, 0, 1000, 1000), rect(1000, 0, 500, 500)]
        const p = DL.snap(r, 1, { x: 5000, y: 5000 }, 0)
        const a = rect(p[0].x, p[0].y, 1000, 1000), b = rect(p[1].x, p[1].y, 500, 500)
        verify(DL.touching(a, b), "rects share an edge")
        verify(!DL.overlaps(a, b), "rects don't overlap")
    }
    function test_snap_aligns_edges_within_threshold() {
        const r = [rect(0, 0, 1920, 1080), rect(1920, 0, 1280, 800)]
        let p = DL.snap(r, 1, { x: 1950, y: 12 }, 20)
        compare(p[1].y, 0, "top edges align when close")
        p = DL.snap(r, 1, { x: 1950, y: 290 }, 20)
        compare(p[1].y, 280, "bottom edges align when close")
        p = DL.snap(r, 1, { x: 1950, y: 150 }, 20)
        compare(p[1].y, 150, "no alignment far from an edge")
    }
    function test_snap_three_displays_no_overlap() {
        const r = [rect(0, 0, 1000, 800), rect(1000, 0, 1000, 800), rect(2000, 0, 1000, 800)]
        // drop C onto the seam between A and B, just under it: must land below without overlapping either
        const p = DL.snap(r, 2, { x: 500, y: 700 }, 0)
        const rs = p.map((q, i) => rect(q.x, q.y, r[i].width, r[i].height))
        verify(!DL.overlaps(rs[2], rs[0])); verify(!DL.overlaps(rs[2], rs[1]))
        verify(DL.touching(rs[2], rs[0]) || DL.touching(rs[2], rs[1]))
        compare(rs[2].y - Math.min(rs[0].y, rs[1].y), 800, "C sits under A/B")
    }
    function test_snap_single_display_normalises() {
        const p = DL.snap([rect(300, 200, 100, 100)], 0, { x: 50, y: 50 }, 0)
        compare(p.length, 1); compare(p[0].x, 0); compare(p[0].y, 0)
    }
    function test_snap_rounds_to_integers() {
        const r = [rect(0, 0, 1280, 720), rect(1280, 0, 1280, 720)]
        const p = DL.snap(r, 1, { x: 1400.6, y: 33.4 }, 0)
        compare(p[1].x, 1280); compare(p[1].y, 33)
    }

    // ---- kscreen-doctor arguments
    function test_position_args_only_for_moved_outputs() {
        const outs = [{ name: "DP-1", x: 1280, y: 0 }, { name: "HDMI-A-1", x: 0, y: 0 }]
        compare(DL.positionArgs(outs, [{ x: 0, y: 0 }, { x: 1920, y: 0 }]),
                ["output.DP-1.position.0,0", "output.HDMI-A-1.position.1920,0"])
        compare(DL.positionArgs(outs, [{ x: 1280, y: 0 }, { x: 0, y: 0 }]), [])
        compare(DL.positionArgs(outs, [{ x: 1280, y: 0 }, { x: 0, y: 40 }]), ["output.HDMI-A-1.position.0,40"])
    }
    function test_other_args() {
        compare(DL.primaryArgs("DP-2"), ["output.DP-2.priority.1"])
        compare(DL.modeArgs("DP-2", "7"), ["output.DP-2.mode.7"])
        compare(DL.scaleArgs("DP-2", 1.25), ["output.DP-2.scale.1.25"])
    }

    function test_priority_args_state_every_output() {
        // a fresh KWin reports the second output as priority 0 (unset); re-stating only the main one let libkscreen
        // make the other output main, so the whole order is always spelled out
        const outs = [{ name: "A", priority: 0, primary: false }, { name: "B", priority: 1, primary: true },
                      { name: "C", priority: 2, primary: false }]
        compare(DL.priorityArgs(outs, "B"), ["output.B.priority.1", "output.C.priority.2", "output.A.priority.3"])
        compare(DL.priorityArgs(outs, "A"), ["output.A.priority.1", "output.B.priority.2", "output.C.priority.3"])
    }
    function test_with_main_keeps_the_main_display() {
        const outs = [{ name: "A", priority: 0, primary: false }, { name: "B", priority: 1, primary: true }]
        compare(DL.withMain(outs, ["output.A.position.0,0"]),
                ["output.A.position.0,0", "output.B.priority.1", "output.A.priority.2"])
        compare(DL.withMain(outs, []), [], "nothing to apply stays nothing")
        compare(DL.withMain(outs, ["output.A.priority.1", "output.B.priority.2"]),
                ["output.A.priority.1", "output.B.priority.2"], "an explicit main choice wins")
        compare(DL.withMain([{ name: "A", priority: 0, primary: false }], ["output.A.scale.2"]), ["output.A.scale.2"],
                "no known main")
    }

    // ---- mode / scale menus
    function modesOutput() {
        return DL.parse({ outputs: [output("DP-1", 0, 0, 2560, 1440, {
            currentModeId: "3", preferredModes: ["1"], modes: [
                { id: "1", refreshRate: 59.951, size: { width: 2560, height: 1440 } },
                { id: "2", refreshRate: 144, size: { width: 2560, height: 1440 } },
                { id: "3", refreshRate: 200, size: { width: 2560, height: 1440 } },
                { id: "4", refreshRate: 60, size: { width: 1920, height: 1080 } },
                { id: "5", refreshRate: 120, size: { width: 1920, height: 1080 } },
                { id: "6", refreshRate: 60, size: { width: 3840, height: 2160 } } ] })] })[0]
    }
    function test_resolution_options() {
        const o = modesOutput()
        const opts = DL.resolutionOptions(o)
        compare(opts.map(x => x.value), ["3840x2160", "2560x1440", "1920x1080"], "largest first, deduplicated")
        compare(opts[1].text, "2560 × 1440 (Default)")
        compare(DL.currentResolution(o), "2560x1440")
    }
    function test_refresh_options() {
        const o = modesOutput()
        const opts = DL.refreshOptions(o, "2560x1440")
        compare(opts.map(x => x.value), ["3", "2", "1"], "fastest first")
        compare(opts.map(x => x.text), ["200 Hz", "144 Hz", "59.95 Hz"])
    }
    function test_mode_for_resolution_keeps_rate_or_takes_fastest() {
        const o = modesOutput()   // current: 2560x1440 @ 200
        compare(DL.modeForResolution(o, "3840x2160"), "6", "only mode")
        compare(DL.modeForResolution(o, "1920x1080"), "5", "200 Hz unavailable: fastest")
        o.currentModeId = "4"   // 1920x1080 @ 60 -> 2560x1440 keeps ~60 Hz
        compare(DL.modeForResolution(o, "2560x1440"), "1")
    }
    function test_scale_options() {
        const opts = DL.scaleOptions(1.5)
        compare(opts.map(x => x.value), [1, 1.25, 1.5, 1.75, 2])
        compare(opts[1].text, "125%")
        const odd = DL.scaleOptions(1.1)
        verify(odd.some(x => x.value === 1.1), "the current scale is always listed")
        compare(odd[1].text, "110%")
    }

    // ---- mode/scale changes keep the arrangement flush
    function test_logical_size_for_mode_and_scale() {
        const o = modesOutput()
        compare(DL.logicalSize(o, "6", 2), { width: 1920, height: 1080 })
        compare(DL.logicalSize(o, "4", 1.25), { width: 1536, height: 864 })
        compare(DL.logicalSize(o, "nope", 1), { width: 2560, height: 1440 }, "unknown mode keeps the current size")
    }
    function test_relayout_after_resize() {
        const r = [rect(0, 0, 1280, 800), rect(1280, 0, 1280, 800)]
        // left display grows to 1920 wide: it would overlap, so the right one... the grown one snaps flush again
        let p = DL.relayout(r, 0, 1920, 1080)
        let a = rect(p[0].x, p[0].y, 1920, 1080), b = rect(p[1].x, p[1].y, 1280, 800)
        verify(DL.touching(a, b)); verify(!DL.overlaps(a, b))
        // right display shrinks: still touching, positions stay
        p = DL.relayout(r, 1, 1024, 640)
        compare(p, [{ x: 0, y: 0 }, { x: 1280, y: 0 }])
        // left display shrinks: a gap opens, it closes again
        p = DL.relayout(r, 0, 1024, 640)
        a = rect(p[0].x, p[0].y, 1024, 640); b = rect(p[1].x, p[1].y, 1280, 800)
        verify(DL.touching(a, b))
    }
}
