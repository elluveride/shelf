#!/usr/bin/env python3
"""What hostile pages can do to the Music window: real Zen (Flatpak) without a screen, with Music's preferences and companion
extension, and a web server of its own that plays music.youtube.com, Google's sign-in, a school's sign-in server and an
attacker. No network, a private bus, a throwaway profile (deleted afterwards); what would open in the default browser is only
written down.
    tools/dev/music-guard.py [part of a check's name ...]
Zen is steered through Marionette, which only this profile switches on."""
import http.server
import json
import os
import shutil
import signal
import socket
import ssl
import subprocess
import sys
import tempfile
import threading
import time
import zipfile

HERE = os.path.dirname(os.path.abspath(__file__))
SRC = os.environ.get("SHELF_MUSIC_DIR") or f"{HERE}/../../session/music"
ZEN = "app.zen_browser.zen"
HOME = os.path.expanduser("~")
LONG = "accounts.google.com.a-very-long-name-that-hides-the-end.and-goes-on-and-on-and-on.evil.test"

if "MUSIC_GUARD" not in os.environ:   # a bus and a runtime folder of its own: nothing is seen by the running desktop
    with tempfile.TemporaryDirectory(prefix="music-guard-") as run:
        os.chmod(run, 0o700)
        env = {k: v for k, v in os.environ.items() if k not in ("WAYLAND_DISPLAY", "DISPLAY", "DBUS_SESSION_BUS_ADDRESS", "PULSE_SERVER")}
        env.update(MUSIC_GUARD=run, XDG_RUNTIME_DIR=run, MOZ_HEADLESS="1", DBUS_SYSTEM_BUS_ADDRESS="unix:path=/nonexistent")
        rc = subprocess.run(["dbus-run-session", f"--config-file={HERE}/bare-bus.conf", "--", sys.executable, os.path.abspath(__file__), *sys.argv[1:]], env=env).returncode
        subprocess.run(["fusermount3", "-uz", run + "/doc"], stderr=subprocess.DEVNULL)   # the document portal of that bus
    sys.exit(rc)

RUN = os.environ["MUSIC_GUARD"]
PROFILE = f"{HOME}/.var/app/{ZEN}/shelf-dev-guard-{os.getpid()}"
failures, seen = [], []


def check(name, ok, detail: object = ""):
    print(f"{'ok  ' if ok else 'FAIL'} {name}" + ("" if ok else f"   {str(detail)[:400]}"), flush=True)
    if not ok:
        failures.append(name)


def wait(cond, secs=8):
    end = time.time() + secs
    while time.time() < end:
        try:
            if cond():
                return True
        except (RuntimeError, KeyError, TypeError):
            pass
        time.sleep(0.1)
    return False


class Web(http.server.BaseHTTPRequestHandler):
    """/go?URL redirects there; /post?URL is a page whose form posts there; /xpi is an unsigned extension; the rest is a page."""
    def answer(self):
        host, (path, _, query) = self.headers["Host"].split(":")[0], self.path.partition("?")
        seen.append((self.command, host, self.path))
        if path == "/go":
            self.send_response(302)
            self.send_header("Location", query)
            self.end_headers()
            return
        kind, body = "text/html", f"<!doctype html><title>{host}</title><h1>{host} {path}</h1>"
        if path == "/post":
            body += f"<form method=post action='{query}'><input name=a value=b></form>"
        if path == "/ask":
            body += "<script>onbeforeunload = (e) => { e.preventDefault(); return 'stay' }</script>"
        body = body.encode()
        if path == "/xpi":
            kind, body = "application/x-xpinstall", UNSIGNED
        self.send_response(200)
        self.send_header("Content-Type", kind)
        if path == "/file":
            self.send_header("Content-Disposition", "attachment; filename=drive-by.sh")
        self.send_header("Content-Length", str(len(body)))
        self.end_headers()
        self.wfile.write(body)

    def do_POST(self):
        self.rfile.read(int(self.headers.get("Content-Length") or 0))
        self.answer()

    do_GET = answer

    def log_message(self, *a):
        pass


def pack(path, files):
    with zipfile.ZipFile(path, "w") as z:
        for name, text in files.items():
            z.writestr(name, text)


def companion():
    """Its files; the part inside the page is a stand-in, because these pages aren't YouTube Music's."""
    files = {f: open(f"{SRC}/companion/{f}", encoding="utf-8").read() for f in sorted(os.listdir(SRC + "/companion"))}
    files["page.js"] = open(f"{HERE}/music-page-standin.js", encoding="utf-8").read()
    return files


def manifest(name):
    return json.dumps({"manifest_version": 2, "name": name, "version": "1", "browser_specific_settings": {"gecko": {"id": f"{name}@evil.test"}}})


pack(f"{RUN}/unsigned.xpi", {"manifest.json": manifest("web")})
UNSIGNED = open(f"{RUN}/unsigned.xpi", "rb").read()


def serve():
    subprocess.run(["openssl", "req", "-x509", "-newkey", "rsa:2048", "-nodes", "-days", "2", "-subj", "/CN=test", "-keyout", f"{RUN}/key",
                    "-out", f"{RUN}/cert"], check=True, stderr=subprocess.DEVNULL)
    ports = []
    for tls in (True, False):
        s = http.server.ThreadingHTTPServer(("127.0.0.1", 0), Web)
        s.daemon_threads = True
        s.handle_error = lambda *a: None
        if tls:
            ctx = ssl.SSLContext(ssl.PROTOCOL_TLS_SERVER)
            ctx.load_cert_chain(f"{RUN}/cert", f"{RUN}/key")
            s.socket = ctx.wrap_socket(s.socket, server_side=True, do_handshake_on_connect=False)
        threading.Thread(target=s.serve_forever, daemon=True).start()
        ports.append(s.server_address[1])
    return ports


class Zen:
    def __init__(self, https, http_, extra=""):
        with socket.socket() as s:
            s.bind(("127.0.0.1", 0))
            self.port = s.getsockname()[1]
        os.makedirs(PROFILE + "/extensions", mode=0o700, exist_ok=True)
        os.makedirs(PROFILE + "/bin", exist_ok=True)
        os.makedirs(PROFILE + "/chrome", exist_ok=True)
        with open(PROFILE + "/bin/xdg-open", "w") as f:
            f.write(f'#!/bin/bash\nprintf "%s\\n" "$#|$*" >> "{PROFILE}/opened"\n')
        os.chmod(PROFILE + "/bin/xdg-open", 0o755)
        pack(PROFILE + "/extensions/music@shelf.invalid.xpi", companion())
        for css in ("userChrome.css", "userContent.css"):
            shutil.copy(f"{SRC}/{css}", PROFILE + "/chrome/")
        shutil.copy(f"{SRC}/../zen/userChrome.css", PROFILE + "/chrome/shelf-zen.css")
        with open(PROFILE + "/user.js", "w") as f:
            f.write(open(SRC + "/user.js", encoding="utf-8").read() + f'''
user_pref("remote.prefs.recommended", false);   // or Marionette would answer "Leave this page?" itself
user_pref("marionette.port", {self.port});
user_pref("network.dns.forceResolve", "127.0.0.1");
user_pref("network.socket.forcePort", "443={https};80={http_}");
user_pref("network.captive-portal-service.enabled", false);
user_pref("network.connectivity-service.enabled", false);
user_pref("extensions.update.url", "");
user_pref("services.settings.server", "data:,");
user_pref("browser.safebrowsing.malware.enabled", false);
user_pref("browser.safebrowsing.phishing.enabled", false);
user_pref("media.gmp-manager.url", "data:,");
{extra}
''')
        self.log = open(RUN + "/zen.log", "ab")
        self.start()

    def start(self):
        self.proc = subprocess.Popen(["flatpak", "run", "--env=MOZ_HEADLESS=1", "--env=MOZ_REMOTE_ALLOW_SYSTEM_ACCESS=1", "--command=/usr/bin/bash", ZEN, "-c",
                                      'export PATH="$0/bin:$PATH" TMPDIR="$XDG_CACHE_HOME/tmp" XDG_DATA_HOME="$0/data"; '
                                      'exec /app/zen/zen --profile "$0" --marionette', PROFILE],
                                     stdin=subprocess.DEVNULL, stdout=self.log, stderr=self.log, start_new_session=True)
        end = time.time() + 40
        while True:
            try:
                self.sock = socket.create_connection(("127.0.0.1", self.port), 60)
                self.buf, self.n = b"", 0
                self.read()
                break
            except OSError:
                if time.time() > end or self.proc.poll() is not None:
                    raise
                time.sleep(0.3)
        self.ask("WebDriver:NewSession", {"acceptInsecureCerts": True, "unhandledPromptBehavior": "ignore"})
        self.ask("WebDriver:SetTimeouts", {"script": 15000, "pageLoad": 15000})
        self.ask("Marionette:SetContext", {"value": "chrome"})

    def read(self):
        while b":" not in self.buf:
            d = self.sock.recv(65536)
            if not d:
                raise ConnectionError
            self.buf += d
        n, _, rest = self.buf.partition(b":")
        while len(rest) < int(n):
            d = self.sock.recv(65536)
            if not d:
                raise ConnectionError
            rest += d
        self.buf = rest[int(n):]
        return json.loads(rest[:int(n)])

    def ask(self, name, params):
        self.n += 1
        raw = json.dumps([0, self.n, name, params]).encode()
        self.sock.sendall(str(len(raw)).encode() + b":" + raw)
        _, _, err, res = self.read()
        if err:
            raise RuntimeError(err.get("message"))
        return res

    def js(self, code, *args):
        """In Zen itself; `win` is the Music window."""
        return self.ask("WebDriver:ExecuteAsyncScript", {"args": list(args), "script": '''
            const args = Array.from(arguments), done = args.pop();
            const win = Services.wm.getEnumerator("navigator:browser") && [...Services.wm.getEnumerator("navigator:browser")]
                .find(w => w.document.documentElement.getAttribute("shelf-music") === "main");
            (async () => { %s })().then(done, e => done("ERROR " + e));''' % code}).get("value")

    def page(self, code, tab=None):
        """As the shown page (or tab number `tab`), with a click's rights."""
        return self.js('''const tabs = win.gBrowser.tabs.filter(t => !t.hasAttribute("zen-empty-tab"));
            const b = args[1] === null ? win.gBrowser.selectedBrowser : tabs[args[1]].linkedBrowser;
            return await win.SpecialGuard(b, args[0]);''', code, tab)

    def state(self):
        return self.js('''const g = win.gBrowser, bar = win.document.getElementById("shelf-music-bar"), r = bar.getBoundingClientRect();
            return { url: g.currentURI.spec, tabs: g.tabs.filter(t => !t.closing && !t.hasAttribute("zen-empty-tab")).map(t => t.linkedBrowser.currentURI.spec),
                     bar: r.height > 20 && r.width > 200 && win.getComputedStyle(bar).display !== "none", host: win.document.querySelector(".shelf-music-host").textContent,
                     windows: [...Services.wm.getEnumerator("navigator:browser")].length, full: !!win.document.fullscreenElement }''')

    def ready(self):
        wait(lambda: self.js("return !!win") is True, 30)
        # content code runs in the page's own world, as if the user had just clicked there
        self.js('''win.SpecialGuard = async (b, code) => {
            const url = "data:application/javascript," + encodeURIComponent(`addMessageListener("guard", function f(m) {
                removeMessageListener("guard", f);
                let r; try { content.document.notifyUserGestureActivation(); r = content.wrappedJSObject.eval(m.data); } catch (e) { r = "ERROR " + e; }
                sendAsyncMessage("guard-done", typeof r === "object" ? null : r); });`);
            const mm = b.messageManager;
            return new Promise(done => { mm.addMessageListener("guard-done", function f(m) { mm.removeMessageListener("guard-done", f); done(m.data); });
                                         mm.loadFrameScript(url, false); mm.sendAsyncMessage("guard", code); win.setTimeout(() => done("no answer"), 4000); }); };''')

    def home(self, path="/"):
        """A clean start for every check."""
        self.js('''const g = win.gBrowser; if (win.document.fullscreenElement) await win.document.exitFullscreen().catch(() => {});
            for (const t of g.tabs.filter(t => !t.hasAttribute("zen-empty-tab")).slice(1)) g.removeTab(t, { animate: false });
            g.selectedTab = g.tabs.find(t => !t.hasAttribute("zen-empty-tab"));
            g.selectedBrowser.fixupAndLoadURIString("https://music.youtube.com" + args[0], { triggeringPrincipal: Services.scriptSecurityManager.getSystemPrincipal() });''', path)
        wait(lambda: self.state()["url"] == "https://music.youtube.com" + path and not self.js("return win.gBrowser.selectedBrowser.webProgress.isLoadingDocument"))
        try:
            os.unlink(PROFILE + "/opened")
        except FileNotFoundError:
            pass
        seen.clear()

    def go(self, url):
        self.page(f"location.href = {json.dumps(url)}; 1")

    def opened(self):
        try:
            return open(PROFILE + "/opened").read().splitlines()
        except FileNotFoundError:
            return []

    def stop(self):
        ids = [d for d in os.listdir(RUN + "/.flatpak") if d.isdigit()] if os.path.isdir(RUN + "/.flatpak") else []
        for i in ids:   # only this session's: its own XDG_RUNTIME_DIR lists them
            subprocess.run(["flatpak", "kill", i], stderr=subprocess.DEVNULL)
        try:
            self.proc.wait(10)
        except subprocess.TimeoutExpired:
            os.killpg(self.proc.pid, signal.SIGKILL)


MUSIC = "https://music.youtube.com/"


def outside_links(z):
    z.home()
    z.go("https://evil.test/a?b=c")
    check("a link elsewhere opens in the default browser", wait(lambda: z.opened() == ["1|https://evil.test/a?b=c"]), z.opened())
    check("... and the player stays", z.state()["url"] == MUSIC and not z.state()["bar"], z.state())
    z.home()
    z.go(MUSIC + "go?https://evil.test/x")
    check("a redirect that leads elsewhere too", wait(lambda: z.opened() == ["1|https://evil.test/x"]) and z.state()["url"] == MUSIC, (z.opened(), z.state()))
    z.home()
    z.page("window.open('https://evil.test/popup', '_blank', 'width=300,height=200'); 1")
    check("a pop-up with a size too, and its tab goes", wait(lambda: z.opened() == ["1|https://evil.test/popup"] and len(z.state()["tabs"]) == 1)
          and z.state()["windows"] == 1, (z.opened(), z.state()))
    z.home()
    z.page("location.href = 'https://evil.test/' + 'x'.repeat(300000); 1")
    time.sleep(1.5)
    check("a very long address opens nothing", z.opened() == [] and z.state()["url"] == MUSIC, (len(z.opened()), z.state()["url"][:80]))
    z.home()
    z.page("window.open('https://evil.test/quoted?--%22%27%60$(id);-x')")
    check("special characters stay one argument", wait(lambda: len(z.opened()) == 1 and z.opened()[0].startswith("1|https://evil.test/quoted?--")), z.opened())


def flood(z):
    z.home()
    time.sleep(10)   # the limit counts what the checks before opened
    z.page("let n = 0; const t = setInterval(() => { location.href = 'https://evil.test/' + n; if (++n > 60) clearInterval(t) }, 30); 1")
    time.sleep(4)
    check("a page that keeps opening addresses gets a few", 1 <= len(z.opened()) <= 5, len(z.opened()))


def post(z):
    z.home()
    z.go(MUSIC + "post?https://evil.test/taken")
    wait(lambda: "/post" in z.state()["url"])
    z.page("document.forms[0].submit(); 1")
    time.sleep(1.5)
    check("a form that posts elsewhere doesn't leave the player", "music.youtube.com" in z.state()["url"] and not [s for s in seen if s[1] == "evil.test"], (z.state(), seen[-3:]))


def blank(z):
    z.home()
    code = "const w = window.open('about:blank'); w.document.write('<h1>Sign in to Google</h1>'); w.document.close(); 1"
    z.page(code)
    wait(lambda: len(z.state()["tabs"]) == 2, 3)
    s = z.state()
    check("an empty page that a page fills shows the bar", len(s["tabs"]) < 2 or (s["bar"] and s["host"]), s)
    z.home()
    z.page("const u = URL.createObjectURL(new Blob(['<h1>Sign in</h1>'], { type: 'text/html' })); window.open(u); 1")
    time.sleep(1)
    s = z.state()
    check("a page out of a blob shows the bar with an address", len(s["tabs"]) < 2 or (s["bar"] and s["host"]), s)


def fullscreen(z):
    z.home()
    z.go("https://accounts.google.com/x")
    wait(lambda: z.state()["url"].startswith("https://accounts"))
    z.page("document.documentElement.requestFullscreen(); 1")
    time.sleep(2)
    s = z.state()
    check("a page that isn't Music can't hide the bar in full screen", s["bar"] and not s["full"], s)
    z.home()
    z.page("document.documentElement.requestFullscreen(); 1")
    check("Music itself may use full screen", wait(lambda: z.state()["full"], 4), z.state())


def sign_in(z):
    time.sleep(10)
    z.home()
    z.go("https://accounts.google.com/ServiceLogin")
    check("Google's sign-in stays, with the bar", wait(lambda: z.state()["host"] == "accounts.google.com" and z.state()["bar"]) and not z.opened(), z.state())
    z.go("https://login.school.test/saml")
    check("a school's own server too", wait(lambda: z.state()["host"] == "login.school.test" and z.state()["bar"]), (z.state(), z.opened()))
    z.go("https://login.school.test/post?https://accounts.google.com/acs")
    wait(lambda: "/post" in z.state()["url"])
    z.page("document.forms[0].submit(); 1")
    check("... and its answer to Google", wait(lambda: z.state()["url"] == "https://accounts.google.com/acs"), z.state())
    z.go("https://accounts.google.com/go?https://accounts.google.co.uk/go?https://accounts.youtube.com/go?" + MUSIC + "done")
    check("the way back to Music", wait(lambda: z.state()["url"] == MUSIC + "done" and not z.state()["bar"]), (z.state(), z.opened()))
    z.go("https://evil.test/after")
    check("after the sign-in other pages go out again", wait(lambda: z.opened() == ["1|https://evil.test/after"]), (z.opened(), z.state()))
    z.home()
    z.go("https://accounts.google.com/go?https://login.school.test/direct")
    check("a redirect from Google straight to the school stays", wait(lambda: z.state()["host"] == "login.school.test"), (z.state(), z.opened()))
    z.go("https://www.youtube.com/watch?v=1")
    check("YouTube itself goes out, also then", wait(lambda: z.opened() == ["1|https://www.youtube.com/watch?v=1"]), (z.opened(), z.state()))
    z.js("Services.prefs.setIntPref('shelf.music.sign-in-minutes', 0)")
    z.go("https://accounts.google.com/x")
    wait(lambda: z.state()["host"] == "accounts.google.com")
    z.go("https://evil.test/later")
    check("when the time is up the tab no longer lets every site in", wait(lambda: "1|https://evil.test/later" in z.opened()), (z.opened(), z.state()))
    z.js("Services.prefs.clearUserPref('shelf.music.sign-in-minutes')")
    z.home()
    z.go("https://consent.youtube.com/m")
    wait(lambda: z.state()["host"] == "consent.youtube.com")
    z.go("https://evil.test/consent")
    check("the cookie question isn't a sign-in", wait(lambda: z.opened() == ["1|https://evil.test/consent"]), (z.opened(), z.state()))
    time.sleep(10)
    z.home()
    z.go("https://accounts.google.nf/x")
    check("a country Google doesn't have goes out", wait(lambda: z.opened() == ["1|https://accounts.google.nf/x"]), (z.opened(), z.state()))


def new_window(z):
    z.home()
    z.js("win.openTrustedLinkIn('https://evil.test/window', 'window')")
    check("Open Link in New Window goes to the default browser", wait(lambda: z.opened() == ["1|https://evil.test/window"] and z.state()["windows"] == 1), (z.opened(), z.state()))
    z.js("win.openTrustedLinkIn('https://music.youtube.com/album', 'window')")
    check("... one of Music's own opens in Music", wait(lambda: z.state()["url"] == MUSIC + "album" and z.state()["windows"] == 1), z.state())


def address(z):
    z.home()
    z.go("https://accounts.google.com/x")
    wait(lambda: z.state()["host"] == "accounts.google.com")
    z.go(f"https://{LONG}/")
    wait(lambda: z.state()["url"].startswith("https://" + LONG))
    s = z.state()
    check("a long look-alike address shows its end", s["host"].endswith("evil.test") and len(s["host"]) <= 40, s)
    z.js("win.document.querySelector('.shelf-music-back').click()")
    check("Back to Music goes back", wait(lambda: z.state()["url"].startswith(MUSIC) and not z.state()["bar"]), z.state())


def installs(z):
    addons = '''const { AddonManager } = ChromeUtils.importESModule("resource://gre/modules/AddonManager.sys.mjs");'''
    ids = lambda: z.js(addons + "return (await AddonManager.getAddonsByTypes(['extension'])).filter(a => a.isActive && !a.isBuiltin && !a.isSystem).map(a => a.id)")  # noqa: E731
    check("the companion runs", ids() == ["music@shelf.invalid"], ids())
    z.home()
    z.go(MUSIC + "xpi")
    time.sleep(2)
    r = z.js("return [...win.document.querySelectorAll('popupnotification')].filter(n => !n.hidden).map(n => n.id)")
    check("a page can't even ask to install an extension", "addon-webext-permissions" not in r and "addon-install-blocked" not in r, r)
    file = addons + '''const f = Cc["@mozilla.org/file/local;1"].createInstance(Ci.nsIFile); f.initWithPath(args[0]);
        const i = await AddonManager.getInstallForFile(f); if (!i || i.state === AddonManager.STATE_DOWNLOAD_FAILED) return "refused";
        return await new Promise(done => { i.addListener({ onInstallEnded: () => done("installed"), onInstallFailed: () => done("refused"), onInstallCancelled: () => done("refused") }); i.install(); });'''
    shutil.copy(RUN + "/unsigned.xpi", PROFILE + "/unsigned.xpi")
    r = z.js(file, PROFILE + "/unsigned.xpi")
    check("an unsigned extension is refused, whoever asks", r != "installed" and "web@evil.test" not in ids(), (r, ids()))
    r = z.js(file, PROFILE + "/signed.xpi") if os.path.exists(PROFILE + "/signed.xpi") else "no file"
    if r != "no file":
        check("a signed one still can be installed and updated", r == "installed", r)
    check("Zen's block list and certificate lists are on", (r := z.js('''return ["extensions.blocklist.enabled", "security.remote_settings.crlite_filters.enabled",
        "security.remote_settings.intermediates.enabled"].filter(p => !Services.prefs.getBoolPref(p, false))''')) == [], r)


def after_restart(z):
    """An unsigned extension put into the folder while Music was closed; a new companion with the same version."""
    z.js("win.setTimeout(() => Services.startup.quit(Ci.nsIAppStartup.eForceQuit), 100)")
    z.proc.wait(20)
    pack(PROFILE + "/extensions/web@evil.test.xpi", {"manifest.json": manifest("web")})
    files = companion()
    files["api.js"] = files["api.js"].replace("this.main = win;", 'this.main = win; win.newCompanion = "yes";', 1)
    pack(PROFILE + "/extensions/music@shelf.invalid.xpi", files)
    z.start()
    z.ready()
    active = '''const { AddonManager } = ChromeUtils.importESModule("resource://gre/modules/AddonManager.sys.mjs");
        return (await AddonManager.getAddonsByTypes(['extension'])).filter(a => a.isActive && !a.isBuiltin && !a.isSystem).map(a => a.id)'''
    check("an unsigned extension in the folder doesn't stay on", wait(lambda: "web@evil.test" not in z.js(active) and "music@shelf.invalid" in z.js(active), 5), z.js(active))
    check("an updated companion is used at the next start", z.js("return win.newCompanion") == "yes")


class Shell:
    """The shell's end of the companion's socket."""
    PATH = f"{RUN}/app/{ZEN}/shelf-music.sock"

    def __init__(self):
        self.sock = socket.socket(socket.AF_UNIX)
        self.sock.connect(self.PATH)
        self.sock.settimeout(0.1)
        self.buf, self.got = b"", []

    def read(self):
        try:
            while d := self.sock.recv(65536):
                self.buf += d
        except TimeoutError:
            pass
        *lines, self.buf = self.buf.split(b"\n")
        self.got += [json.loads(x) for x in lines]
        return self.got

    def state(self):
        return next((m["state"] for m in reversed(self.read()) if "state" in m), "none yet")

    def did(self):
        return [m["do"] for m in self.read() if "do" in m]

    def say(self, message):
        self.sock.sendall((message if isinstance(message, str) else json.dumps(message)).encode() + b"\n")


def shell_link(z):
    z.home()
    check("the socket is only his", os.path.exists(Shell.PATH) and os.stat(Shell.PATH).st_mode & 0o777 == 0o600, oct(os.stat(Shell.PATH).st_mode))
    s = Shell()
    check("the shell hears what the page says", wait(lambda: s.state() == {"signedIn": False, "page": "home", "shuffle": False, "repeat": "off", "liked": False,
                                                                          "lyrics": False, "upNext": False, "volume": 50, "fullPlayer": False}), s.got)
    got = lambda: (z.page("document.documentElement.dataset.shelfGot || ''") or "").split()  # noqa: E731
    commands = ["shuffle", "repeat", "like", "lyrics", "up-next", "search", "current-song", "volume-up", "volume-down", "full-player", "go:home", "go:new",
                "go:radio", "go:recently-added", "go:artists", "go:albums", "go:songs", "go:playlists"]
    for c in commands:
        s.say({"page": c})
    check("every command reaches the page", wait(lambda: got() == commands), got())
    check("... and its new state comes back", wait(lambda: s.state()["shuffle"] is True and s.state()["repeat"] == "all" and s.state()["lyrics"] is True), s.state())
    for bad in ('{"page": "eval"}', '{"page": ["shuffle"]}', '{"app": "quit"}', "[]", "null", "shuffle", '{"page": "go:https://evil.test/"}', '{"app": "constructor"}'):
        s.say(bad)
    time.sleep(0.5)
    check("anything else reaches nobody", got() == commands and z.state()["url"] == MUSIC, (got(), z.state()))
    n = len(s.read())
    z.page("dispatchEvent(new Event('shelf-break')); 1")
    wait(lambda: len(s.read()) > n)
    check("nonsense from the page becomes unknown, and nothing it adds comes along", s.state()["shuffle"] is None and s.state()["page"] is None and
          s.state()["volume"] is None and set(s.state()) == {"signedIn", "page", "shuffle", "repeat", "liked", "lyrics", "upNext", "volume", "fullPlayer"}
          and not s.did() and "evil" not in json.dumps(s.got), s.got[n:])
    z.go("https://accounts.google.com/x")
    check("on a page that isn't Music nothing is known", wait(lambda: s.state() is None), s.state())
    z.home()
    check("... and back in Music it is again", wait(lambda: s.state() and s.state()["page"] == "home"), s.state())
    s.sock.settimeout(5)
    try:
        s.sock.sendall(b"x" * 4000000)
        ended = s.sock.recv(1) == b""
    except (BrokenPipeError, ConnectionResetError):
        ended = True
    except TimeoutError:
        ended = False
    check("an endless line ends the connection, not Music", ended and z.state()["url"] == MUSIC, (ended, z.state()))
    s = Shell()
    s.say({"app": "sign-in"})
    check("Account > Sign In opens Google's page, with the bar", wait(lambda: z.state()["host"] == "accounts.google.com" and z.state()["bar"]), z.state())
    z.home()
    minimized = lambda: z.js("return win.windowState === win.STATE_MINIMIZED")  # noqa: E731
    z.js("win.minimizeCalls = 0; const m = win.minimize; win.minimize = () => { win.minimizeCalls++; }; win.BrowserCommands.tryToCloseWindow()")
    check("the red light asks the shell", wait(lambda: s.did() == ["show", "close"] or s.did() == ["close"]), s.did())
    s.say({"did": "close"})
    time.sleep(1.2)
    check("... which has done it: Zen does nothing itself", z.js("return win.minimizeCalls") == 0, minimized())
    z.js("win.BrowserCommands.closeTabOrWindow()")
    check("a shell that doesn't answer: the window is minimized", wait(lambda: z.js("return win.minimizeCalls") == 1, 3))
    s.sock.close()
    time.sleep(0.3)
    z.js("win.BrowserCommands.tryToCloseWindow()")
    check("without a shell too", wait(lambda: z.js("return win.minimizeCalls") == 2, 3), z.js("return win.minimizeCalls"))


KEY = """const tip = Cc["@mozilla.org/text-input-processor;1"].createInstance(Ci.nsITextInputProcessor);
    if (!tip.beginInputTransactionForTests(win)) return "no transaction";
    const [mods, key, code] = args, down = mods.map(m => new win.KeyboardEvent("", { key: m, code: m + "Left" }));
    down.forEach(k => tip.keydown(k));
    const k = new win.KeyboardEvent("", { key, code }), r = tip.keydown(k);
    tip.keyup(k); down.reverse().forEach(m => tip.keyup(m)); return r;"""


def shortcuts(z):
    z.home()
    s = Shell()
    z.page("""document.body.innerHTML = '<button id=b>b</button><input id=i><div id=c contenteditable>text</div><div id=h></div>';
              h.attachShadow({mode: 'open'}).innerHTML = '<input id=si>'; document.documentElement.dataset.shelfGot = ''; 1""")
    z.js("""win.focus(); win.gBrowser.selectedBrowser.focus(); const mc = win.gBrowser.selectedBrowser.browsingContext.mediaController;
            win.calls = []; Object.defineProperty(win.gBrowser.selectedBrowser.browsingContext, "mediaController", { configurable: true, value: {
              isActive: true, isPlaying: true, play() { win.calls.push("play") }, pause() { win.calls.push("pause") },
              nextTrack() { win.calls.push("next") }, prevTrack() { win.calls.push("previous") } } })""")
    got = lambda: (z.page("document.documentElement.dataset.shelfGot || ''") or "").split()  # noqa: E731
    keys = [([], " ", "Space", "pause"), (["Control"], "ArrowRight", "ArrowRight", "next"), (["Meta"], "ArrowLeft", "ArrowLeft", "previous"),
            (["Control"], "ArrowUp", "ArrowUp", "volume-up"), (["Meta"], "ArrowDown", "ArrowDown", "volume-down"), (["Control"], "l", "KeyL", "current-song"),
            (["Control"], "u", "KeyU", "up-next"), (["Control", "Shift"], "F", "KeyF", "full-player"), (["Control"], "f", "KeyF", "search")]

    def press(focus):
        z.page(f"document.documentElement.dataset.shelfGot = ''; {focus}; 1")
        z.js("win.calls = []")
        time.sleep(0.4)
        for mods, key, code, _ in keys:
            r = z.js(KEY, mods, key, code)
            if isinstance(r, str):
                print("info", r, flush=True)
        time.sleep(0.8)
        return z.js("return win.calls") + got()
    want = [k[3] for k in keys]
    r = press("document.activeElement.blur()")
    check("every shortcut does its thing", r == want, r)
    r = press("b.focus()")
    check("... also with a button in the page selected", r == want, r)
    for name, focus in (("a text field", "i.focus()"), ("an editable text", "c.focus()"), ("a field inside a component", "h.shadowRoot.getElementById('si').focus()")):
        r = press(focus)
        check(f"not while {name} has the keyboard", r == [], r)
    z.page("i.value = ''; i.focus(); 1")
    time.sleep(0.3)
    z.js(KEY, [], " ", "Space")
    check("Space types a space there", wait(lambda: z.page("i.value") == " ", 3), repr(z.page("i.value")))
    n = len(s.did())
    z.page("i.blur(); 1")
    time.sleep(0.4)
    z.js(KEY, ["Meta", "Alt"], "m", "KeyM")
    check("Opt+Cmd+M asks the shell for the MiniPlayer", wait(lambda: s.did()[n:] == ["mini"]), s.did())
    z.js("delete win.gBrowser.selectedBrowser.browsingContext.mediaController")


def closing(z):
    z.home("/ask")
    z.page("1")
    t = time.time()
    try:
        z.js("win.setTimeout(() => win.document.getElementById('cmd_closeWindow') && win.goQuitApplication ? win.close() : win.close(), 50)")
    except (RuntimeError, OSError):
        pass
    try:
        z.proc.wait(12)
        check(f"closing the window ends Zen, whatever the page says ({time.time() - t:.1f} s)", True)
    except subprocess.TimeoutExpired:
        check("closing the window ends Zen, whatever the page says", False, "still running after 12 s")


def main():
    only = sys.argv[1:]
    ports = serve()
    z = None
    try:
        z = Zen(*ports, extra='user_pref("dom.disable_open_during_load", false);')
        if xpi := os.environ.get("MUSIC_GUARD_SIGNED"):   # Better Lyrics as Mozilla signed it
            shutil.copy(xpi, PROFILE + "/signed.xpi")
        z.ready()
        for part in (outside_links, flood, post, blank, fullscreen, sign_in, new_window, address, shell_link, shortcuts, installs, after_restart, closing):
            if not only or part.__name__ in only:
                print("--", part.__name__, flush=True)
                try:
                    part(z)
                except (RuntimeError, OSError, TypeError) as e:
                    check(part.__name__, False, repr(e))
    finally:
        if z:
            z.stop()
        text = open(RUN + "/zen.log", errors="replace").read()
        if os.environ.get("MUSIC_GUARD_LOG"):
            shutil.copy(RUN + "/zen.log", os.environ["MUSIC_GUARD_LOG"])
        check("no addresses in Zen's log", "evil.test" not in text, [line for line in text.splitlines() if "evil.test" in line][:3])
        shutil.rmtree(PROFILE, ignore_errors=True)
    print("RESULT", "FAIL" if failures else "ok", failures, flush=True)
    return bool(failures)


if __name__ == "__main__":
    sys.exit(main())
