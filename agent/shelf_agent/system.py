"""Everything that touches the system goes through Executor, so the tests can swap in a recording fake and the
permission rules have one choke point.

Consequential operations (shell, write, move, trash) take a `grant`: a request id the engine marked approved after
the user pressed Allow. ApprovalGuard.consume() refuses anything else, so even a bug in the engine's tool loop can't
run a consequential action without a confirmation (IDEA.md 7.4: never auto-approve).
"""
import ast
import asyncio
import html
import json
import os
import re
import shutil
from dataclasses import dataclass
from pathlib import Path

SHELL_TIMEOUT = 120
OUTPUT_LIMIT = 16_000


class NotApproved(PermissionError):
    pass


class ApprovalGuard:
    def __init__(self):
        self._granted: set[str] = set()
        self.consumed: list[str] = []

    def grant(self, request_id: str):
        self._granted.add(request_id)

    def consume(self, request_id: str | None):
        if not request_id or request_id not in self._granted:
            raise NotApproved(f"consequential action without user approval (request {request_id!r})")
        self._granted.discard(request_id)
        self.consumed.append(request_id)


@dataclass
class Result:
    code: int
    out: str = ""
    err: str = ""

    @property
    def ok(self):
        return self.code == 0


# ---------------------------------------------------------------- desktop entries ("open <app>", list_apps)
@dataclass
class App:
    id: str
    name: str
    path: str
    generic: str = ""
    keywords: str = ""


def _app_dirs() -> list[Path]:
    data_home = Path(os.environ.get("XDG_DATA_HOME") or Path.home() / ".local/share")
    dirs = [data_home] + [Path(d) for d in (os.environ.get("XDG_DATA_DIRS") or "/usr/local/share:/usr/share").split(":") if d]
    dirs.append(Path("/var/lib/flatpak/exports/share"))
    dirs.append(Path.home() / ".local/share/flatpak/exports/share")
    return [d / "applications" for d in dirs]


def parse_desktop(path: Path) -> App | None:
    try:
        text = path.read_text(errors="replace")
    except OSError:
        return None
    fields, in_main = {}, False
    for line in text.splitlines():
        line = line.strip()
        if line.startswith("["):
            in_main = line == "[Desktop Entry]"
            continue
        if in_main and "=" in line:
            k, _, v = line.partition("=")
            fields.setdefault(k.strip(), v.strip())
    if fields.get("Type") != "Application" or fields.get("NoDisplay") == "true" or fields.get("Hidden") == "true":
        return None
    if not fields.get("Name"):
        return None
    return App(id=path.stem, name=fields["Name"], path=str(path), generic=fields.get("GenericName", ""),
               keywords=fields.get("Keywords", ""))


def scan_apps(dirs: list[Path] | None = None) -> list[App]:
    seen, apps = set(), []
    for d in dirs or _app_dirs():
        if not d.is_dir():
            continue
        for p in sorted(d.rglob("*.desktop")):
            if p.stem in seen:
                continue
            seen.add(p.stem)
            a = parse_desktop(p)
            if a:
                apps.append(a)
    return apps


def _norm(s: str) -> str:
    return re.sub(r"[^a-z0-9]+", "", s.lower())


def resolve_app(apps: list[App], query: str) -> App | None:
    """Exact name / id / last id segment first, then a unique name prefix. None when ambiguous or unknown, so the
    fast path hands odd requests ("open my tax folder") to Opus instead of guessing."""
    q = _norm(query.removesuffix(".app") if query.lower().endswith(".app") else query)
    if not q:
        return None
    if q in ("settings", "systemsettings", "systempreferences"):
        # Shelf's System Settings, never KDE's (same Name, M4 "no KDE UI"), whatever order the dirs list them in
        for a in apps:
            if a.id == "org.shelf.settings":
                return a
    for a in apps:
        if _norm(a.name) == q or _norm(a.id) == q or _norm(a.id.split(".")[-1]) == q:
            return a
    aliases = {"settings": "systemsettings", "systempreferences": "systemsettings", "browser": None}
    if q in aliases and aliases[q]:
        for a in apps:
            if _norm(a.name) == aliases[q]:
                return a
    prefix = [a for a in apps if _norm(a.name).startswith(q)]
    return prefix[0] if len(prefix) == 1 else None


# ---------------------------------------------------------------- executor
class Executor:
    """Real system access. Commands mirror shell/backend/shellstate.cpp (wpctl, brightnessctl, nmcli,
    bluetoothctl) and the shell's own D-Bus API (org.shelf.Shell /Shell) so Jarvis and Control Center agree."""

    SHELL_DBUS = ["gdbus", "call", "--session", "--dest", "org.shelf.Shell", "--object-path", "/Shell", "--method"]

    def __init__(self, guard: ApprovalGuard | None = None, home: Path | None = None):
        self.guard = guard or ApprovalGuard()
        self.home = Path(home or Path.home())
        self._apps: list[App] | None = None

    # -- plumbing
    async def run(self, argv: list[str], timeout: float = 10, cwd: str | None = None, stdin: bytes | None = None) -> Result:
        exe = shutil.which(argv[0])
        if not exe:
            return Result(127, "", f"{argv[0]}: not installed")
        try:
            p = await asyncio.create_subprocess_exec(
                exe, *argv[1:], cwd=cwd, stdin=asyncio.subprocess.PIPE if stdin is not None else asyncio.subprocess.DEVNULL,
                stdout=asyncio.subprocess.PIPE, stderr=asyncio.subprocess.PIPE, start_new_session=True)
        except OSError as e:
            return Result(126, "", str(e))
        try:
            out, err = await asyncio.wait_for(p.communicate(stdin), timeout=timeout)
        except asyncio.TimeoutError:
            try:
                os.killpg(p.pid, 9)
            except OSError:
                pass
            return Result(124, "", f"timed out after {timeout:g} s")
        except asyncio.CancelledError:
            try:
                os.killpg(p.pid, 9)
            except OSError:
                pass
            raise
        return Result(p.returncode, out.decode(errors="replace")[:OUTPUT_LIMIT], err.decode(errors="replace")[:OUTPUT_LIMIT])

    def spawn(self, argv: list[str]) -> bool:
        """Fire-and-forget launch (apps, files, URLs)."""
        exe = shutil.which(argv[0])
        if not exe:
            return False
        import subprocess
        subprocess.Popen([exe, *argv[1:]], stdin=subprocess.DEVNULL, stdout=subprocess.DEVNULL,
                         stderr=subprocess.DEVNULL, start_new_session=True, cwd=str(self.home))
        return True

    # -- apps
    def apps(self) -> list[App]:
        if self._apps is None:
            self._apps = scan_apps()
        return self._apps

    def launch_app(self, app: App) -> bool:
        return self.spawn(["gio", "launch", app.path])

    def open_path(self, path: str) -> bool:
        if Path(path).is_dir() and shutil.which("shelf-finder"):
            return self.spawn(["shelf-finder", path])
        return self.spawn(["xdg-open", path])

    def open_url(self, url: str) -> bool:
        return self.spawn(["xdg-open", url])

    # -- reversible settings (return the previous value for Undo where the system can tell us)
    async def get_volume(self) -> tuple[float | None, bool]:
        r = await self.run(["wpctl", "get-volume", "@DEFAULT_AUDIO_SINK@"])
        m = re.search(r"([0-9.]+)", r.out)
        return (float(m.group(1)) if m else None), "MUTED" in r.out

    async def set_volume(self, spec: str) -> Result:   # "0.40" | "10%+" | "10%-"
        return await self.run(["wpctl", "set-volume", "-l", "1.0", "@DEFAULT_AUDIO_SINK@", spec])

    async def set_mute(self, on: bool) -> Result:
        return await self.run(["wpctl", "set-mute", "@DEFAULT_AUDIO_SINK@", "1" if on else "0"])

    async def get_brightness(self) -> int | None:
        r = await self.run(["brightnessctl", "-m"])
        m = re.search(r",(\d+)%", r.out)
        return int(m.group(1)) if m else None

    async def set_brightness(self, spec: str) -> Result:   # "50%" | "10%+" | "10%-"
        return await self.run(["brightnessctl", "set", spec])

    async def get_dark(self) -> bool | None:
        r = await self.run(self.SHELL_DBUS + ["org.shelf.Shell.IsDark"])
        return None if not r.ok else "true" in r.out

    async def set_dark(self, on: bool) -> Result:
        return await self.run(self.SHELL_DBUS + ["org.shelf.Shell.SetDark", "true" if on else "false"])

    async def get_wifi(self) -> bool | None:
        r = await self.run(["nmcli", "radio", "wifi"])
        return None if not r.ok else r.out.strip() == "enabled"

    async def set_wifi(self, on: bool) -> Result:
        return await self.run(["nmcli", "radio", "wifi", "on" if on else "off"])

    async def get_bluetooth(self) -> bool | None:
        r = await self.run(["bluetoothctl", "show"], timeout=5)
        return None if not r.ok else "Powered: yes" in r.out

    async def set_bluetooth(self, on: bool) -> Result:
        return await self.run(["bluetoothctl", "power", "on" if on else "off"], timeout=5)

    # -- windows: KWin through shelf-glass (kwin/effects/glass/tilemenu.h)
    GLASS_DBUS = ["gdbus", "call", "--session", "--dest", "org.kde.KWin", "--object-path", "/ShelfGlass", "--method"]
    windows_seen: dict = {}   # id -> window, from the last listing: what a sheet says about an id

    @staticmethod
    def _dbus_string(r: Result) -> str | None:
        """gdbus prints ('text',): a tuple with a quoted string."""
        try:
            v = ast.literal_eval(r.out.strip()) if r.ok else None
        except (ValueError, SyntaxError):
            return None
        return v[0] if isinstance(v, tuple) and v and isinstance(v[0], str) else None

    async def windows(self) -> list[dict] | None:
        """Every window, front first: {id, app, title, active, minimized, fullScreen, display, space, here}. None: KWin didn't say."""
        text = self._dbus_string(await self.run(self.GLASS_DBUS + ["org.shelf.Glass.ListWindows"]))
        try:
            found = json.loads(text) if text else None
        except ValueError:
            found = None
        if not isinstance(found, list):
            return None
        names = {_norm(a.id): a.name for a in self.apps()}
        for w in found:
            w["appId"] = w.get("app", "")
            w["app"] = names.get(_norm(w.get("app", "")), w.get("app", ""))
        self.windows_seen = {w["id"]: w for w in found}
        return found

    async def arrange_window(self, wid: str, action: str) -> str | None:
        """What put_windows_back needs, or None if KWin refused."""
        return self._dbus_string(await self.run(self.GLASS_DBUS + ["org.shelf.Glass.ArrangeWindow", wid, action])) or None

    async def put_windows_back(self, before: str) -> bool:
        return "true" in (await self.run(self.GLASS_DBUS + ["org.shelf.Glass.PutWindowsBack", before])).out

    async def weather(self) -> dict | None:
        """The Weather widget's own forecast for the place chosen there (shell/backend/weather.h). None: the shell didn't answer."""
        text = self._dbus_string(await self.run(["gdbus", "call", "--session", "--timeout", "20", "--dest", "org.shelf.Shell", "--object-path", "/Weather",
                                                  "--method", "org.shelf.Weather.Forecast"], timeout=22))
        try:
            d = json.loads(text) if text else None
        except ValueError:
            return None
        return d if isinstance(d, dict) else None

    async def screenshot(self) -> Result:
        return await self.run(self.SHELL_DBUS + ["org.shelf.Shell.Screenshot", "3"])

    async def notify(self, title: str, body: str, opens: str = "") -> Result:
        """A click opens Jarvis ("app") or an event's page ("event:<key>"); the shell does that alone, whatever became of this process.

        A timer that has run out. It must reach the user, and only once: while the shell restarts nobody takes notifications, so
        this waits for it. A shell that is only slow (124) has the message already."""
        while True:
            r = await self.run(["gdbus", "wait", "--session", "--timeout", "60", "org.freedesktop.Notifications"], timeout=70)
            if r.code not in (0, 1, 124):
                return r   # no gdbus
            if r.ok:
                r = await self.run(["gdbus", "call", "--session", "--dest", "org.freedesktop.Notifications",
                                    "--object-path", "/org/freedesktop/Notifications", "--method",
                                    "org.freedesktop.Notifications.Notify", "--", "Jarvis", "0", "jarvis", title,   # --: a label may start with a dash
                                    html.escape(body, quote=False),    # markup counts in there
                                    "[]", f"{{'x-shelf-jarvis': <'{opens}'>}}" if opens else "{}", "0"])
                if r.ok or r.code == 124 or not re.search(r"ServiceUnknown|NameHasNoOwner|NoReply|UnknownObject|UnknownMethod|Disconnected|Spawn", r.err):
                    return r
            await asyncio.sleep(1)

    # -- read
    async def search_files(self, query: str, limit: int) -> list[str]:
        for tool in ("baloosearch6", "baloosearch"):
            if shutil.which(tool):
                r = await self.run([tool, "-l", str(limit), query], timeout=5)
                if r.ok:
                    lines = [l.strip() for l in r.out.splitlines() if l.strip().startswith("/")]
                    if lines:   # nothing: also what an index says that is off, not finished or leaves the folder out
                        return lines[:limit]
        return await asyncio.to_thread(bounded_walk, self.home, query, limit)

    async def clipboard(self) -> str | None:
        r = await self.run(["wl-paste", "--no-newline"], timeout=3)
        return r.out if r.ok else None

    async def status(self) -> dict:
        st: dict = {}
        bat = sorted(Path("/sys/class/power_supply").glob("BAT*"))
        if bat:
            try:
                st["battery_percent"] = int((bat[0] / "capacity").read_text().strip())
                st["battery_status"] = (bat[0] / "status").read_text().strip()
            except (OSError, ValueError):
                pass
        vol, muted = await self.get_volume()
        if vol is not None:
            st["volume_percent"] = round(vol * 100)
            st["muted"] = muted
        st["wifi_on"] = await self.get_wifi()
        r = await self.run(["nmcli", "-t", "-f", "ACTIVE,SSID", "dev", "wifi"])
        for line in r.out.splitlines():
            if line.startswith("yes:"):
                st["wifi_network"] = line[4:]
        st["bluetooth_on"] = await self.get_bluetooth()
        st["dark_mode"] = await self.get_dark()
        b = await self.get_brightness()
        if b is not None:
            st["brightness_percent"] = b
        du = shutil.disk_usage(str(self.home))
        st["home_disk_free_gb"] = round(du.free / 1e9, 1)
        st["hostname"] = os.uname().nodename
        return {k: v for k, v in st.items() if v is not None}

    # -- consequential: grant required
    async def shell(self, command: str, cwd: str, grant: str) -> Result:
        self.guard.consume(grant)
        return await self.run(["bash", "-c", command], timeout=SHELL_TIMEOUT, cwd=cwd)

    async def write_file(self, path: str, content: str, append: bool, grant: str) -> Result:
        self.guard.consume(grant)
        p = Path(path)
        p.parent.mkdir(parents=True, exist_ok=True)
        with open(p, "a" if append else "w", encoding="utf-8") as f:
            f.write(content)
        return Result(0, f"wrote {len(content.encode())} bytes to {p}")

    async def move(self, src: str, dst: str, grant: str) -> Result:
        self.guard.consume(grant)
        d = Path(dst)
        if d.is_dir():
            d = d / Path(src).name
        if d.exists():
            return Result(1, "", f"{d} already exists")
        shutil.move(src, d)
        return Result(0, f"moved {src} to {d}")

    async def memory_add(self, store, text: str, conversation: str, grant: str | None) -> int:
        """Reversible normally; `grant` is set when the conversation held outside content and the user allowed it."""
        if grant is not None:
            self.guard.consume(grant)
        return store.add(text, conversation)

    async def memory_delete(self, store, mid: int, grant: str | None) -> bool:
        if grant is not None:
            self.guard.consume(grant)
        return store.delete(mid)

    async def mcp_call(self, server, remote: str, args: dict, grant: str | None, read_only: bool):
        """MCP tools/call. Only servers the user marked read-only skip the grant."""
        if not read_only:
            self.guard.consume(grant)
        return await server.call(remote, args)

    async def own_list(self, op: str, change, grant: str | None):
        """Jarvis' own lists, reminders, events and notes. Reversible normally (complete, add), like memory_add; deleting always comes with a grant."""
        if grant is not None:
            self.guard.consume(grant)
        return change()

    async def close_window(self, wid: str, grant: str) -> Result:
        self.guard.consume(grant)
        r = await self.run(self.GLASS_DBUS + ["org.shelf.Glass.CloseWindow", wid])
        return r if not r.ok or "true" in r.out else Result(1, "", "that window can't be closed or is gone")

    async def trash(self, path: str, grant: str) -> Result:
        self.guard.consume(grant)
        r = await self.run(["gio", "trash", path])
        if r.ok and Path(path).exists():   # gio without gvfs can exit 0 and do nothing
            return Result(1, "", "the file is still there (no Trash support?)")
        return r


SKIP_DIRS = {"node_modules", "__pycache__", ".git", ".cache", ".local", ".var", "snap"}


def bounded_walk(root: Path, query: str, limit: int, max_entries: int = 30_000, max_depth: int = 6) -> list[str]:
    """Fallback file search when Baloo isn't there: name contains every query word, hidden dirs skipped,
    bounded in entries and depth so a huge home can't stall the daemon."""
    words = [w for w in query.lower().split() if w]
    out, seen = [], 0
    root = Path(root)
    base_depth = len(root.parts)
    for dirpath, dirnames, filenames in os.walk(root):
        depth = len(Path(dirpath).parts) - base_depth
        dirnames[:] = [d for d in dirnames if not d.startswith(".") and d not in SKIP_DIRS] if depth < max_depth else []
        for name in dirnames + filenames:
            seen += 1
            if words and all(w in name.lower() for w in words):
                out.append(os.path.join(dirpath, name))
                if len(out) >= limit:
                    return out
        if seen >= max_entries:
            break
    return out
