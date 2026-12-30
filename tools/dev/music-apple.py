#!/usr/bin/env python3
"""Apple Music as Shelf's Music app: real Zen (Flatpak) without a screen, the profile `shelf-music` makes for it, and the public pages of
music.apple.com, signed out. Needs the network. Nobody signs in, and Zen may not fetch Widevine here, so this shows how the app is
without it. The home folder is a throwaway one and the real Zen's data is hidden from everything started here.
    tools/dev/music-apple.py <out> [dark|light] [--explore]     pictures and RESULT; --explore: Python on stdin with `z`"""
import base64
import importlib.machinery
import importlib.util
import json
import os
import shutil
import socket
import subprocess
import sys
import tempfile
import time
from pathlib import Path

HERE = Path(__file__).resolve().parent
ZEN = "app.zen_browser.zen"

if "MUSIC_APPLE" not in os.environ:
    real = Path.home() / ".var/app" / ZEN
    with tempfile.TemporaryDirectory(prefix="ma-", dir=os.environ.get("TMPDIR")) as run:
        env = {k: v for k, v in os.environ.items() if k not in ("WAYLAND_DISPLAY", "DISPLAY", "DBUS_SESSION_BUS_ADDRESS", "PULSE_SERVER", "XDG_DATA_HOME", "XDG_CONFIG_HOME", "XDG_CACHE_HOME", "XDG_STATE_HOME")}
        for d in ("run", "home"):
            os.mkdir(f"{run}/{d}", 0o700)
        env.update(MUSIC_APPLE=run, HOME=f"{run}/home", XDG_RUNTIME_DIR=f"{run}/run", MOZ_HEADLESS="1", DBUS_SYSTEM_BUS_ADDRESS="unix:path=/nonexistent")
        hide = ["bwrap", "--dev-bind", "/", "/", *(["--tmpfs", str(real)] if real.is_dir() else []), "--die-with-parent"]
        rc = subprocess.run([*hide, "dbus-run-session", f"--config-file={HERE}/bare-bus.conf", "--", sys.executable, os.path.abspath(__file__), *sys.argv[1:]], env=env).returncode
        subprocess.run(["fusermount3", "-uz", f"{run}/run/doc"], stderr=subprocess.DEVNULL)
    sys.exit(rc)

RUN, OUT, MODE = Path(os.environ["MUSIC_APPLE"]), Path(sys.argv[1]), sys.argv[2] if len(sys.argv) > 2 else "dark"
OUT.mkdir(parents=True, exist_ok=True)
failures = []


def check(name, ok, detail: object = ""):
    print(f"{'ok  ' if ok else 'FAIL'} {name}" + ("" if ok else f"   {str(detail)[:400]}"), flush=True)
    if not ok:
        failures.append(name)


def wait(cond, secs=15):
    end = time.time() + secs
    while time.time() < end:
        try:
            if cond():
                return True
        except (RuntimeError, KeyError, TypeError):
            pass
        time.sleep(0.2)
    return False


def launcher():
    loader = importlib.machinery.SourceFileLoader("shelf_music", str(HERE.parent / "shelf-music"))
    spec = importlib.util.spec_from_loader("shelf_music", loader)
    mod = importlib.util.module_from_spec(spec)
    sys.dont_write_bytecode = True
    loader.exec_module(mod)
    return mod


class Zen:
    def __init__(self):
        with socket.socket() as s:
            s.bind(("127.0.0.1", 0))
            self.port = s.getsockname()[1]
        m = launcher()
        self.zen = m.find_zen(apple=True)
        assert self.zen and str(self.zen.profile).startswith(str(RUN)), self.zen
        m.prepare(self.zen.profile, m.source_dir(), True)
        with open(self.zen.profile / "user.js", "a", encoding="utf-8") as f:
            f.write(f'''
user_pref("remote.prefs.recommended", false);
user_pref("marionette.port", {self.port});
user_pref("media.gmp-manager.url", "data:,");
user_pref("media.gmp-manager.allowLocalSources", false);
user_pref("media.gmp-widevinecdm.allow-chromium-update", false);
user_pref("media.volume_scale", "0.0");
user_pref("layout.css.prefers-color-scheme.content-override", {0 if MODE == "dark" else 1});
user_pref("ui.systemUsesDarkTheme", {1 if MODE == "dark" else 0});
user_pref("browser.theme.toolbar-theme", {0 if MODE == "dark" else 1});
user_pref("browser.theme.content-theme", {0 if MODE == "dark" else 1});
user_pref("zen.view.window.scheme", {0 if MODE == "dark" else 1});
''')
        self.log = open(RUN / "zen.log", "wb")
        self.proc = subprocess.Popen(self.zen.command("--marionette", env={"MOZ_HEADLESS": "1", "MOZ_REMOTE_ALLOW_SYSTEM_ACCESS": "1", "MOZ_HEADLESS_WIDTH": "1180", "MOZ_HEADLESS_HEIGHT": "760"}),
                                     stdin=subprocess.DEVNULL, stdout=self.log, stderr=self.log, start_new_session=True)
        end = time.time() + 60
        while True:
            try:
                self.sock = socket.create_connection(("127.0.0.1", self.port), 90)
                self.buf, self.n = b"", 0
                self.read()
                break
            except OSError:
                if time.time() > end or self.proc.poll() is not None:
                    print(open(RUN / "zen.log").read()[-3000:])
                    raise
                time.sleep(0.3)
        self.ask("WebDriver:NewSession", {"unhandledPromptBehavior": "ignore"})
        self.ask("WebDriver:SetTimeouts", {"script": 30000, "pageLoad": 60000})
        self.ask("Marionette:SetContext", {"value": "chrome"})

    def read(self):
        while b":" not in self.buf:
            self.more()
        n, _, _ = self.buf.partition(b":")
        while len(self.buf) < len(n) + 1 + int(n):
            self.more()
        raw, self.buf = self.buf[len(n) + 1:len(n) + 1 + int(n)], self.buf[len(n) + 1 + int(n):]
        return json.loads(raw)

    def more(self):
        d = self.sock.recv(1 << 20)
        if not d:
            raise ConnectionError
        self.buf += d

    def ask(self, name, params):
        self.n += 1
        raw = json.dumps([0, self.n, name, params]).encode()
        self.sock.sendall(str(len(raw)).encode() + b":" + raw)
        _, _, err, res = self.read()
        if err:
            raise RuntimeError(err.get("message"))
        return res

    def js(self, code, *args):
        """In Zen itself; `win` is the Music window, `b` the shown page's browser."""
        return self.ask("WebDriver:ExecuteAsyncScript", {"args": list(args), "script": '''
            const args = Array.from(arguments), done = args.pop();
            const win = [...Services.wm.getEnumerator("navigator:browser")].find(w => w.document.documentElement.getAttribute("shelf-music") === "main");
            const b = win && win.gBrowser.selectedBrowser;
            (async () => { %s })().then(done, e => done("ERROR " + e));''' % code}).get("value")

    def page(self, code, *args):
        """In the page, as Marionette's own sandbox: the page's objects through window.wrappedJSObject."""
        self.ask("Marionette:SetContext", {"value": "content"})
        try:
            return self.ask("WebDriver:ExecuteAsyncScript", {"args": list(args), "script": '''
                const args = Array.from(arguments), done = args.pop();
                (async () => { %s })().then(done, e => done("ERROR " + e));''' % code}).get("value")
        finally:
            self.ask("Marionette:SetContext", {"value": "chrome"})

    def shot(self, name):
        data = self.ask("WebDriver:TakeScreenshot", {"full": True, "hash": False})["value"]   # the whole window, lights included
        (OUT / f"{MODE}-{name}.png").write_bytes(base64.b64decode(data))

    def stop(self):
        d = RUN / "run/.flatpak"
        for i in os.listdir(d) if d.is_dir() else []:   # only this run's: its own XDG_RUNTIME_DIR lists them
            if i.isdigit():
                subprocess.run(["flatpak", "kill", i], stderr=subprocess.DEVNULL)
        try:
            self.proc.wait(10)
        except subprocess.TimeoutExpired:
            self.proc.kill()


z = Zen()
try:
    wait(lambda: z.js("return !!win") is True, 40)
    if "--explore" in sys.argv:
        exec(sys.stdin.read())
        sys.exit()
    check("opens Apple Music's page", wait(lambda: z.js("return b.currentURI.host") == "music.apple.com" and z.page("return !!document.querySelector('[data-testid=navigation]')"), 40))
    root = "win.document.documentElement"
    check("says that Widevine is missing", wait(lambda: z.js(f"return {root}.hasAttribute('shelf-music-no-widevine')")) and
          z.js("return win.document.getElementById('shelf-music-widevine').getBoundingClientRect().height") == 28)
    time.sleep(3)
    z.shot("no-widevine")
    z.js("Services.prefs.setStringPref('media.gmp-widevinecdm.version', '4.10'); return 1")   # what Zen notes when it has loaded it
    check("the line goes when Widevine is there", z.js(f"return {root}.hasAttribute('shelf-music-no-widevine')") is False)
    z.js("Services.prefs.clearUserPref('media.gmp-widevinecdm.version'); return 1")
    check("and comes back without", z.js(f"return {root}.hasAttribute('shelf-music-no-widevine')") is True)
    # Without Widevine the page waits for it for ever; with protected playback off it goes on without, so its controls can be tested
    z.js("Services.prefs.setBoolPref('media.eme.enabled', false); b.reload(); return 1")
    sock = next((RUN / "run").rglob("shelf-music-apple.sock"))
    c = socket.socket(socket.AF_UNIX)
    c.connect(str(sock))
    c.settimeout(0.3)
    state = {}

    def hear():
        data = b""
        while True:
            try:
                data += (new := c.recv(65536))
                if not new:
                    break
            except TimeoutError:
                break
        for line in data.decode().splitlines():
            state.update(json.loads(line).get("state") or {})
        return state

    def tell(command, key, want):
        c.sendall((json.dumps({"page": command}) + "\n").encode())
        check(f"{command}: {key} is {want}", wait(lambda: hear().get(key) == want, 8), state)

    check("tells its state", wait(lambda: hear().get("volume") is not None, 30), state)
    check("signed out", state.get("signedIn") is False, state)
    time.sleep(2)
    z.shot("page")
    tell("shuffle", "shuffle", True)
    tell("shuffle", "shuffle", False)
    for want in ("all", "one", "off"):
        tell("repeat", "repeat", want)
    before = state["volume"]
    tell("volume-up", "volume", round((before / 100 + 0.0625) * 100))
    tell("volume-down", "volume", before)
    tell("up-next", "upNext", True)
    tell("up-next", "upNext", False)
    tell("go:home", "page", "home")
    tell("go:new", "page", "explore")
    tell("search", "page", "search")
    check("search: the field has the keyboard", wait(lambda: z.page("return document.activeElement.localName") == "input", 5))
    z.shot("search")
    c.sendall(b'{"app": "sign-in"}\n')
    check("sign in: Apple's sheet opens in the window", wait(lambda: z.page("return [...document.querySelectorAll('iframe')].some(f => f.src.includes('/includes/commerce/'))"), 10))
    time.sleep(3)
    z.shot("signin")   # nobody types anything here
finally:
    z.stop()
print("RESULT", "FAIL " + ", ".join(failures) if failures else "OK")
sys.exit(bool(failures))
