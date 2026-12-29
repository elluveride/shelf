#!/usr/bin/env python3
"""Drive and measure gestures through shelf-glass's dev D-Bus hooks (kwin/effects/glass/devinput.h).

Gesture injection needs a KWin started with SHELF_DEV_INPUT=1 (kwin-shot.sh does this for its nested KWin); the
frame timing works on any KWin running the shelf-glass from this tree (so on the live box only after an install).

    gesture.py swipe FINGERS DX DY [--steps N] [--interval MS] [--hold]     whole gesture on KWin's clock
    gesture.py begin FINGERS | update DX DY | end | cancel                  one event each
    gesture.py pinch FINGERS SCALE [--steps N] [--interval MS] [--hold] | pinch-update SCALE | pinch-end
    gesture.py scroll DX DY [--steps N] [--interval MS] [--traditional]     two-finger scroll, finger direction
    gesture.py log                                                         events sent (ms since begin)
    gesture.py frames-start | frames-stop [--json FILE]                     KWin presentation intervals per output
"""
import argparse
import json
import statistics
import sys

import dbus


def iface(path, name):
    return dbus.Interface(dbus.SessionBus().get_object("org.kde.KWin", path), name)


def dev():
    return iface("/ShelfDevInput", "org.shelf.DevInput")


IDLE_MS = 100


def summarize(stats: dict) -> str:
    out = []
    for o in stats["outputs"]:
        iv = o["intervalsMs"]
        if not iv:
            out.append(f"{o['name']}: no frames")
            continue
        period = 1000.0 / o["refreshHz"] if o["refreshHz"] else statistics.median(iv)
        # KWin presents only when something changed: gaps over IDLE_MS are idle time between animations, not drops
        idle = [d for d in iv if d > IDLE_MS]
        busy = [d for d in iv if d <= IDLE_MS] or iv
        late = sum(1 for d in busy if d > period * 1.5)
        s = sorted(busy)
        p95 = s[min(len(s) - 1, int(len(s) * 0.95))]
        out.append(f"{o['name']} @{o['refreshHz']:.1f} Hz: {len(busy)} animated intervals ({len(idle)} idle gaps), "
                   f"median {statistics.median(busy):.2f} ms, p95 {p95:.2f} ms, max {max(busy):.2f} ms, "
                   f"missed vblanks {late} ({100.0 * late / len(busy):.1f}%), fps {1000.0 / statistics.mean(busy):.1f}")
    return "\n".join(out)


def main() -> int:
    ap = argparse.ArgumentParser()
    sub = ap.add_subparsers(dest="cmd", required=True)
    s = sub.add_parser("swipe"); s.add_argument("fingers", type=int); s.add_argument("dx", type=float); s.add_argument("dy", type=float)
    s.add_argument("--steps", type=int, default=40); s.add_argument("--interval", type=int, default=5); s.add_argument("--hold", action="store_true")
    p = sub.add_parser("pinch"); p.add_argument("fingers", type=int); p.add_argument("scale", type=float)
    p.add_argument("--steps", type=int, default=40); p.add_argument("--interval", type=int, default=5); p.add_argument("--hold", action="store_true")
    sc = sub.add_parser("scroll"); sc.add_argument("dx", type=float); sc.add_argument("dy", type=float)
    sc.add_argument("--steps", type=int, default=20); sc.add_argument("--interval", type=int, default=8); sc.add_argument("--traditional", action="store_true")
    b = sub.add_parser("begin"); b.add_argument("fingers", type=int)
    u = sub.add_parser("update"); u.add_argument("dx", type=float); u.add_argument("dy", type=float)
    pu = sub.add_parser("pinch-update"); pu.add_argument("scale", type=float)
    pb = sub.add_parser("pinch-begin"); pb.add_argument("fingers", type=int)
    for n in ("end", "cancel", "pinch-end", "log", "frames-start"):
        sub.add_parser(n)
    fs = sub.add_parser("frames-stop"); fs.add_argument("--json")
    a = ap.parse_args()
    if a.cmd == "swipe":
        dev().Swipe(a.fingers, a.dx, a.dy, a.steps, a.interval, not a.hold)
    elif a.cmd == "pinch":
        dev().Pinch(a.fingers, a.scale, a.steps, a.interval, not a.hold)
    elif a.cmd == "scroll":
        dev().Scroll(a.dx, a.dy, a.steps, a.interval, not a.traditional)
    elif a.cmd == "begin":
        dev().SwipeBegin(a.fingers)
    elif a.cmd == "update":
        dev().SwipeUpdate(a.dx, a.dy)
    elif a.cmd == "end":
        dev().SwipeEnd()
    elif a.cmd == "cancel":
        dev().SwipeCancel()
    elif a.cmd == "pinch-begin":
        dev().PinchBegin(a.fingers)
    elif a.cmd == "pinch-update":
        dev().PinchUpdate(a.scale)
    elif a.cmd == "pinch-end":
        dev().PinchEnd()
    elif a.cmd == "log":
        print(dev().Log())
    elif a.cmd == "frames-start":
        iface("/ShelfFrames", "org.shelf.Frames").Start()
    elif a.cmd == "frames-stop":
        stats = json.loads(str(iface("/ShelfFrames", "org.shelf.Frames").Stop()))
        if a.json:
            with open(a.json, "w") as f:
                json.dump(stats, f)
        print(summarize(stats))
    return 0


if __name__ == "__main__":
    sys.exit(main())
