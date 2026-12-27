#!/usr/bin/env python3
"""Status items without room are hidden, as in Golden Gate, and nothing says so; Settings > Menu Bar brings the chevron. With 0, 5 or
25 extras of other apps, on any width:
  export UIDRIVE_BUILD=$PWD/build UIDRIVE_OUT=<shots>
  SHOT_W=1280 SHOT_H=800 MENUBAR_EXTRAS=25 SHOT_APP_CMD='python3 tools/dev/menubar-items.py dark' SHOT_APP_WAIT=120 SHOT_APP_EXITS=1 \\
      tools/dev/kwin-shot.sh build OUT dark-run-items -- --demo
(MENUBAR_EXTRAS=0 light-run-items ...). MENUBAR_WALLPAPER=light puts a pale picture behind it, and the ink has to turn dark."""
import os
import subprocess
import sys
import time

sys.path.insert(0, os.path.dirname(os.path.abspath(__file__)))
import uidrive as ui  # noqa: E402
from PIL import Image  # noqa: E402

W, N, MODE = int(os.environ.get("SHOT_W", "1440")), int(os.environ.get("MENUBAR_EXTRAS", "0")), sys.argv[1] if len(sys.argv) > 1 else "dark"
NAME = f"bar-{'pale-' if os.environ.get('MENUBAR_WALLPAPER') else ''}{MODE}-{W}-{N}"
CONF = os.environ["XDG_CONFIG_HOME"] + "/shelf/shell.conf"


def spans(path, gap):
    """what is drawn in the bar: [x0, x1] runs of columns with ink"""
    px = Image.open(path).convert("L").crop((0, 5, W, 23)).load()
    out = []
    for x in range(W):
        col = [px[x, y] for y in range(18)]
        if max(col) - min(col) > 60:
            if out and x - out[-1][1] <= gap:
                out[-1][1] = x
            else:
                out.append([x, x])
    return out


def sides(name):
    """(right end of the menus, the status items' spans): the widest gap lies between them"""
    s = spans(ui.capture(name), 7)
    k = max(range(1, len(s)), key=lambda i: s[i][0] - s[i - 1][1])
    return s[k - 1][1], s[k:]


def settled(name):
    """the same once nothing has changed for a while: the bar has to be there, and extras register one by one"""
    last, since = None, time.time()
    end = since + 60
    while time.time() < end:
        try:
            now = sides(name)
        except ValueError:   # no bar yet
            now = None
        if now != last:
            last, since = now, time.time()
        elif now and time.time() - since > 5:
            return now
        time.sleep(0.5)
    raise SystemExit("the menu bar doesn't settle")


def chevron(on):
    text = open(CONF).read() if os.path.exists(CONF) else ""
    text = "\n".join(x for x in text.splitlines() if not x.startswith("chevron="))
    text = text.replace("[MenuBar]", "[MenuBar]\nchevron=" + on) if "[MenuBar]" in text else text + f"\n[MenuBar]\nchevron={on}\n"
    with open(CONF, "w") as f:
        f.write(text)
    time.sleep(1.2)


def ink(name):
    """mean of the bar and of its text at the right end"""
    px = Image.open(f"{ui.OUT}/{name}.png").convert("L").crop((W - 120, 5, W - 20, 23))
    v = sorted(px.getdata())
    ground = v[len(v) // 2]
    text = v[len(v) // 40] if ground > 128 else v[-len(v) // 40]
    return ground, text


ui.hold_pointer()
if os.environ.get("MENUBAR_WALLPAPER") == "light":
    pale = os.environ["XDG_DATA_HOME"] + "/shelf/apple-assets/wallpapers/pale/pale.png"
    os.makedirs(os.path.dirname(pale), exist_ok=True)
    Image.linear_gradient("L").resize((W, 900)).point(lambda v: 235 - v // 6).convert("RGB").save(pale)
    with open(CONF, "w") as f:
        f.write(f"[Desktop]\nwallpaper=pale\n")
    time.sleep(3)
ui.move(W // 2, 400)
_, bare = settled(NAME + "-before")
extras = None
if N:
    extras = subprocess.Popen([sys.executable, os.path.dirname(os.path.dirname(os.path.dirname(os.path.abspath(__file__)))) + "/shell/tests/fake-statusitem.py",
                               "--watcher", *sum((["--item", f"Extra{i:02}"] for i in range(N)), [])])
    time.sleep(4)
menus, items = settled(NAME)
shown = len(items) - len(bare)
print(f"{W} wide: menus end at {menus}, items start at {items[0][0]}, {shown} of {N} extras shown", flush=True)
ground, text = ink(NAME)
ui.check("the ink stands out from the wallpaper", abs(ground - text) > 110 and (ground > 180) == (os.environ.get("MENUBAR_WALLPAPER") == "light"), (ground, text))
ui.check("no more items than there are", 0 <= shown <= N, shown)
ui.check("Shelf's own items stay where they were", items[-1] == bare[-1] and all(abs(a[0] - b[0]) <= 1 for a, b in zip(items[-len(bare):], bare)))
ui.check("menus and items keep apart", items[0][0] - menus >= 12, items[0][0] - menus)
if shown < N:
    ui.check("another one really has no room", items[0][0] - menus < 12 + 30 + 14, items[0][0] - menus)
if N == 25 and W >= 1900:
    ui.check("on a wide display all of them show", shown == N, shown)

# hidden or not, Control Center and Settings have Shelf's own
cc = [s for s in bare if s[1] < bare[-1][0]][-1]
ui.shell("ToggleControlCenter")
time.sleep(1)
ui.capture(NAME + "-control-center")
ui.shell("CloseAll")
time.sleep(0.6)

chevron("true")
_, with_chevron = sides(NAME + "-chevron")
if N > 6:
    ui.check("the switch in Settings brings the chevron", len(with_chevron) == len(bare) + 6 + 1 or shown < 6, len(with_chevron))
    x = sum(with_chevron[0]) / 2
    ui.click(x, 14, 1)
    ui.move(x, 15)
    _, opened = sides(NAME + "-chevron-open")
    ui.check("which shows the rest", len(opened) > len(with_chevron), len(opened))
    ui.move(W // 2, 400)
else:
    ui.check("the chevron stays away while there is room", len(with_chevron) == len(items), len(with_chevron))
chevron("false")
_, again = sides(NAME + "-again")
# a minute later the clock may be a few pixels wider or narrower
ui.check("and off again", len(again) == len(items) and all(abs(a - b) < 6 for x, y in zip(again, items) for a, b in zip(x, y)), len(again))
if extras:
    extras.kill()
ui.finish()
