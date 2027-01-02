#!/usr/bin/env python3
"""Arch Packages and AUR in the App Store, with real clicks in the nested KWin. Nothing real is behind it: a made-up AUR on 127.0.0.1
(tools/dev/aur/fakeaur.py), a made-up system (fakepacman.py), makepkg's face (fakemakepkg) in the store's own sandbox, and PackageKit's
(tools/dev/packagekit/daemon.py). Run it like tools/dev/appstore-arch.py:
  export UIDRIVE_BUILD=$PWD/build UIDRIVE_OUT=<dir> SHELF_APPSTORE_ARCH=/usr/share/swcatalog
  SHOT_APP_CMD='python3 tools/dev/appstore-aur.py dark' SHOT_APP_WAIT=240 SHOT_APP_EXITS=1 bwrap --dev-bind / / --tmpfs /dev/dri --tmpfs /var/cache \\
      --die-with-parent tools/dev/netmock/private-system-bus.sh tools/dev/kwin-shot.sh build OUT dark-run-aur"""
import json
import os
import subprocess
import sys
import time

sys.path.insert(0, os.path.dirname(os.path.abspath(__file__)))
import uidrive as ui  # noqa: E402
import a11y  # noqa: E402

MODE = sys.argv[1] if len(sys.argv) > 1 else "dark"
HERE = os.path.dirname(os.path.abspath(__file__))
assert os.environ.get("NETMOCK_PRIVATE_SYSTEM_BUS") == os.environ.get("DBUS_SYSTEM_BUS_ADDRESS"), "a private system bus only"
H = os.environ["HOME"]
D, SYS, AUR = H + "/pk", H + "/sys", H + "/aur"
for d in (D, SYS, AUR):
    os.makedirs(d, exist_ok=True)
PACMAN, FAKEAUR = HERE + "/aur/fakepacman.py", HERE + "/aur/fakeaur.py"
os.environ.update(PKFAKE=D, PACFAKE=SYS, SHELF_APPSTORE_PACMAN=H + "/pacman", SHELF_APPSTORE_PKEXEC=H + "/pkexec", SHELF_APPSTORE_PACMAN_DB=SYS + "/db", SHELF_APPSTORE_MAKEPKG=HERE + "/aur/fakemakepkg",
                  SHELF_APPSTORE_APPLICATIONS=H + "/apps",
                  FLATPAK_USER_DIR=H + "/flatpak-user", FLATPAK_SYSTEM_DIR=H + "/flatpak-system")     # not the owner's apps
with open(H + "/pacman", "w") as f:       # the store starts it with a clean environment
    f.write(f"#!/bin/sh\nPACFAKE='{SYS}' exec '{PACMAN}' \"$@\"\n")
os.chmod(H + "/pacman", 0o755)
with open(H + "/pkexec", "w") as f:       # polkit's face: pacman as "root"
    f.write(f"#!/bin/sh\nwhile [ \"$1\" != -- ]; do shift; done; shift\necho \"files $*\" >> '{D}/log'\nPACFAKE='{SYS}' exec '{PACMAN}' --files \"$@\"\n")
os.chmod(H + "/pkexec", 0o755)
os.makedirs(H + "/apps", exist_ok=True)
open(H + "/apps/pixelbrush.desktop", "w").write("[Desktop Entry]\nName=Pixelbrush\n")


def pacman(*a):
    subprocess.run([PACMAN, *a], check=True)


def publish(base, spec):
    subprocess.run([FAKEAUR, "publish", AUR, base, json.dumps(spec)], check=True, stderr=subprocess.DEVNULL)


# what the repositories have: the names of the real ones, read only
lines, head = [], ""
for line in subprocess.run(["pacman", "-Ss"], capture_output=True, text=True, env=dict(os.environ, LC_ALL="C")).stdout.splitlines():
    if line.startswith(" "):
        lines.append(f"{head} | {line.strip()}")
    else:
        head = " ".join(line.split()[:2])
open(SYS + "/repo", "w").write("\n".join(lines or ["core/base-devel 1-2 | Tools", "extra/cmake 4-1 | Build system", "extra/htop 3-1 | Process viewer", "extra/git 2-1 | Git", "extra/kitty 1-1 | Terminal"]))
for p in ("base-devel", "git", "bubblewrap", "glibc", "htop", "ripgrep", "kitty"):
    pacman("--put", p, "1-1")
pacman("--put", "handmade", "1-1", "foreign")

PKGBUILD = """# Maintainer: Somebody <somebody at example dot org>
pkgname=pixelbrush
pkgver={v}
pkgrel=1
pkgdesc="A small paint program"
arch=(x86_64)
url="https://example.org/pixelbrush"
license=(GPL-3.0-or-later)
depends=(glibc libpixel)
makedepends=(cmake)
install=pixelbrush.install
source=("https://example.org/pixelbrush-$pkgver.tar.gz")
sha256sums=('5891b5b522d5df086d0ff0b110fbd9d21bb4fc7163af34d08286a2e846f6be03')

build() {{
  cmake -B build -S "$pkgname-$pkgver" -DCMAKE_INSTALL_PREFIX=/usr{extra}
  cmake --build build
}}

package() {{
  DESTDIR="$pkgdir" cmake --install build
}}
"""
INSTALL = "post_install() {\n  update-desktop-database -q\n}\n"


def pixelbrush(v, extra="", mode="slow", **rpc):
    publish("pixelbrush", {"pkgver": v, "pkgdesc": "A small paint program with layers and <b>no</b> markup", "makedepends": ["cmake"], "depends": ["glibc", "libpixel"],
                           "files": {"PKGBUILD": PKGBUILD.format(v=v, extra=extra), "pixelbrush.install": INSTALL, "FAKE": mode + "\n"}, "rpc": rpc})


pixelbrush("2.4.0")
publish("libpixel", {"pkgver": "0.9", "pkgdesc": "Drawing library", "rpc": {"Maintainer": None, "NumVotes": 2, "Popularity": 0.01}})
publish("pixelbrush-git", {"pkgver": "r812.f3a91c2", "pkgdesc": "A small paint program (development version)", "rpc": {"NumVotes": 4, "Popularity": 0.02, "FirstSubmitted": int(time.time()) - 5 * 86400}})
publish("kitty-git", {"pkgver": "0.52.r3.gabc", "pkgdesc": "Terminal emulator (development version)", "rpc": {"NumVotes": 60}})
publish("brokenbrush", {"pkgdesc": "Doesn't build", "files": {"FAKE": "fail\n"}, "rpc": {"OutOfDate": int(time.time()) - 86400}})

server = subprocess.Popen([FAKEAUR, "serve", AUR])
daemon = subprocess.Popen(["python3", HERE + "/packagekit/daemon.py"])
ui.wait_for(lambda: os.path.exists(AUR + "/port"), 10)
os.environ["SHELF_APPSTORE_AUR"] = "http://127.0.0.1:" + open(AUR + "/port").read()
time.sleep(1.5)
app = None


def log():
    return open(D + "/log").read().split("\n")[:-1] if os.path.exists(D + "/log") else []


def show(page):
    global app
    if app:
        app.terminate()
        app.wait(5)
    app = subprocess.Popen([ui.BUILD + "/bin/shelf-appstore", "--standalone", "--offline", "--" + MODE, "--page", page], stderr=open(H + "/app.log", "a"))
    assert ui.window("org.shelf.appstore", 20), "no window"
    time.sleep(4)


def tree():
    return [(role, n, b) for _, role, n, _, b in a11y.walk(a11y.app("ppstore", 2) or a11y.app("App Store", 2))]


def item(name, begins=False, last=False):
    hits = [b for _, n, b in tree() if (n.startswith(name) if begins else n == name) and b[2] > 0]
    return hits[-1 if last else 0] if hits else None


def press(name, settle=0.8, begins=False, last=False, wait=8):
    ui.wait_for(lambda: item(name, begins, last), wait)
    b, g = item(name, begins, last), ui.window("org.shelf.appstore", 1)
    ui.check(f"there is {name!r}", b is not None)
    if b:
        ui.click(g[0] + b[0] + b[2] / 2, g[1] + b[1] + b[3] / 2, settle)


def there(name, secs=8, **k):
    return bool(ui.wait_for(lambda: item(name, **k), secs))


def cap(name):
    ui.capture(f"aur-{MODE}-{name}")


ui.hold_pointer()
# ---- Arch Packages
show("discover")
cap("sidebar")
press("Arch Packages", 2)
cap("arch-browse")
press("Search Arch Packages")
ui.type_text("htop")
ui.check("a command line tool is found by its name", there("htop"))
time.sleep(0.8)
cap("arch-search")
ui.check("and has nothing to open", item("Installed", last=True) is not None and item("Open") is None)
press("Installed", 1.5)
cap("arch-installed")
press("Updates", 3, begins=True)
cap("arch-updates")
# ---- one search, three sources
show("search:kitty")
ui.check("the AUR's results come too", there("kitty-git, AUR", 8))
ui.check("Arch's says so", item("kitty, Arch") is not None)
cap("search")
# ---- AUR: search, product, review, build
show("aur")
cap("aur-empty")
press("Search the AUR", last=True)
ui.type_text("pixel")
ui.check("found in the AUR", there("pixelbrush", 8))
time.sleep(0.6)
cap("aur-search")
press("pixelbrush", 2)
cap("aur-product")
press("Get", 1)
ui.check("the build files are shown first", there("Build “pixelbrush” from the AUR?", 15))
ui.check("nothing was built or asked of PackageKit", log() == [] and not os.path.exists(H + "/.cache/shelf/aur/pixelbrush/work"), log())
time.sleep(1)
cap("review")
ui.key(ui.RETURN, 1)
ui.check("Return doesn't agree", item("Build and Install") is not None and log() == [])
press("pixelbrush.install", 1)
cap("review-install")
ui.key(1, 1)
ui.check("Esc closes it", there("Get", 5) and log() == [])
press("Get", 1)
there("Build and Install", 15)
time.sleep(1)
press("Build and Install", 2)
ui.check("the question about the system's updates", there("Installing “pixelbrush” also updates the system.", 10))
cap("system-question")
press("Install", 5, last=True)
ui.check("Arch's part first", ui.wait_for(lambda: log()[:1] == ["update ['cmake;0;any;extra']"], 10), log())
ui.check("a library from the AUR before the program", ui.wait_for(lambda: len(log()) == 2 and "libpixel" in log()[1], 40), log())
press("Show Log", 3)
cap("log")
press("Done", 1)
cap("building")
ui.check("installed", there("Open", 40), log())
ui.check("both by pacman as root, as files", len(log()) == 3 and "pixelbrush-2.4.0-1-any.pkg.tar.gz" in log()[2], log())
cap("aur-installed")
# ---- an update shows what changed
pixelbrush("2.5.0", " -DWITH_TELEMETRY=ON", "", Maintainer="newcomer")
show("updates")
ui.check("the update is on the Updates page", there("pixelbrush", 10))
cap("updates")
press("AUR", 2)
press("Updates", 2, begins=True, last=False)
show("app:aur:pixelbrush")
press("Update", 1)
ui.check("the difference", there("Build and Update", 15))
time.sleep(1)
cap("review-update")
press("Show Whole File", 1)
cap("review-whole")
press("Build and Update", 1)
ui.check("updated", ui.wait_for(lambda: len(log()) == 4 and "2.5.0" in log()[3], 30), log())
# ---- a build that fails
show("app:aur:brokenbrush")
press("Get", 1)
there("Build and Install", 15)
time.sleep(1)
press("Build and Install", 3)
ui.check("it says so", there("brokenbrush: The build failed. The log says why.", 15))
cap("failed")
press("Show Log", 2, last=True)
cap("failed-log")
ui.check("the log has the reason", there("x.c:1: error: made up", 5))
press("Done", 1)
# ---- closing while something is built
pixelbrush("2.6.0")
show("app:aur:pixelbrush")
press("Update", 1)
there("Build and Update", 15)
time.sleep(1)
press("Build and Update", 3)
b, g = item("Close"), ui.window("org.shelf.appstore", 1)
ui.click(g[0] + 26, g[1] + 26, 1.5)
ui.check("closing asks first", there("Quit and stop building “pixelbrush”?", 5) and app.poll() is None)
cap("quit")
press("Quit", 2, last=True)
ui.check("and then quits, with everything of the build", ui.wait_for(lambda: app.poll() is not None, 8)
         and subprocess.run(["pgrep", "-f", H + "/.cache/shelf/aur"], capture_output=True).returncode != 0)
ui.check("nothing was installed by that", len(log()) == 4, log())
# ---- the AUR is down
open(AUR + "/down", "w").close()
show("aur")
press("Search the AUR", last=True)
ui.type_text("pixel")
ui.check("said on the page", there("The AUR Can’t Be Searched. The AUR is out of order", 8, begins=True))
time.sleep(1)
cap("aur-down")
errors = [x for x in open(H + "/app.log") if any(w in x for w in ("TypeError", "ReferenceError", "Unable to assign", "Binding loop"))]
ui.check("no QML errors", errors == [], errors[:5])
if app.poll() is None:
    app.terminate()
daemon.kill()
server.kill()
ui.finish()
