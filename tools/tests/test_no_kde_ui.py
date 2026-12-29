"""M4 gate "no KDE UI reachable from any Shelf surface": the session wiring that routes KDE's dialogs to Shelf's.

Checks the static pieces (portal routing, units, env, config overlays) so a refactor can't silently bring a KDE
dialog back; the dialogs themselves are tested in portal/tests and apps/polkit-agent/tests.
"""
import configparser
import re
import unittest
from pathlib import Path

REPO = Path(__file__).resolve().parents[2]


def ini(path: Path) -> configparser.ConfigParser:
    cp = configparser.ConfigParser(interpolation=None, strict=False)
    cp.optionxform = str
    cp.read(path, encoding="utf-8")
    return cp


class PortalRouting(unittest.TestCase):
    def setUp(self):
        self.portal = ini(REPO / "portal" / "shelf.portal")
        self.conf = ini(REPO / "session" / "xdg-desktop-portal" / "kde-portals.conf")
        self.implemented = set()
        for src in (REPO / "portal" / "src").glob("*.h"):
            self.implemented |= set(re.findall(r'Q_CLASSINFO\("D-Bus Interface", "(org\.freedesktop\.impl\.portal\.\w+)"\)',
                                               src.read_text(encoding="utf-8")))

    def interfaces(self):
        return [i for i in self.portal["portal"]["Interfaces"].split(";") if i]

    def test_every_advertised_interface_is_implemented(self):
        missing = [i for i in self.interfaces() if i not in self.implemented]
        self.assertEqual(missing, [], "shelf.portal lists interfaces the backend doesn't export")

    def test_shelf_session_prefers_shelf_for_what_it_implements(self):
        preferred = self.conf["preferred"]
        self.assertEqual(preferred["default"], "kde")
        for i in self.interfaces():
            if i == "org.freedesktop.impl.portal.Request":
                continue
            # Shelf first, KDE's backend when shelf.portal is missing (fail-safe; the run-time one is the relay)
            self.assertEqual(preferred.get(i), "shelf;kde", i)

    def test_conf_name_is_lower_case(self):
        # xdg-desktop-portal lower-cases XDG_CURRENT_DESKTOP ("KDE" -> kde-portals.conf)
        self.assertTrue((REPO / "session" / "xdg-desktop-portal" / "kde-portals.conf").exists())

    def test_conf_is_installed_for_shelf_sessions_only(self):
        cmake = (REPO / "session" / "CMakeLists.txt").read_text(encoding="utf-8")
        self.assertRegex(cmake, r"kde-portals\.conf DESTINATION \$\{KDE_INSTALL_SYSCONFDIR\}/xdg/shelf/xdg-desktop-portal")
        start = (REPO / "session" / "startshelf").read_text(encoding="utf-8")
        self.assertIn("/etc/xdg/shelf", start)


class SessionEnvironment(unittest.TestCase):
    VARS = ("PLASMA_INTEGRATION_USE_PORTAL", "GTK_USE_PORTAL", "GDK_DEBUG")

    def test_toolkits_use_the_portal_file_chooser(self):
        start = (REPO / "session" / "startshelf").read_text(encoding="utf-8")
        for v in self.VARS:
            self.assertRegex(start, rf"export {v}=", v)
        imported = start[start.index("import-environment"):].split("2>/dev/null")[0]
        for v in self.VARS:
            self.assertIn(v, imported, f"{v} must reach the systemd user manager")

    def test_logout_unsets_them(self):
        unit = (REPO / "session" / "systemd" / "shelf-session-cleanup.service").read_text(encoding="utf-8")
        for v in self.VARS:
            self.assertIn(v, unit)


class Replacements(unittest.TestCase):
    def test_kde_polkit_agent_skips_shelf_sessions(self):
        drop = ini(REPO / "session" / "systemd" / "plasma-polkit-agent.service.d" / "shelf.conf")
        self.assertEqual(drop["Unit"]["ConditionEnvironment"], "!SHELF_SESSION=1")
        unit = ini(REPO / "session" / "systemd" / "shelf-polkit-agent.service")
        self.assertEqual(unit["Unit"]["ConditionEnvironment"], "SHELF_SESSION=1")
        cmake = (REPO / "session" / "CMakeLists.txt").read_text(encoding="utf-8")
        self.assertRegex(cmake, r"foreach\(_unit [^)]*shelf-polkit-agent\.service")   # enabled like the shell
        self.assertIn("plasma-polkit-agent.service.d", cmake)

    def test_polkit_agent_falls_back_to_kdes(self):
        # never a session without a polkit agent: crash loop / no registration / exit 3 -> KDE's agent
        unit = ini(REPO / "session" / "systemd" / "shelf-polkit-agent.service")
        self.assertEqual(unit["Unit"]["OnFailure"], "shelf-polkit-fallback.service")
        self.assertEqual(unit["Service"]["Restart"], "on-failure")
        self.assertEqual(unit["Service"]["RestartPreventExitStatus"], "3")
        self.assertEqual(unit["Service"]["RestartMode"], "direct")   # else OnFailure fires on every restart
        fb = ini(REPO / "session" / "systemd" / "shelf-polkit-fallback.service")
        self.assertEqual(fb["Service"]["ExecStart"], "/usr/lib/polkit-kde-authentication-agent-1")
        self.assertEqual(fb["Unit"]["ConditionEnvironment"], "SHELF_SESSION=1")
        self.assertIn("shelf-polkit-fallback.service", (REPO / "session" / "CMakeLists.txt").read_text(encoding="utf-8"))
        agent = (REPO / "apps" / "polkit-agent" / "src" / "agent.h").read_text(encoding="utf-8")
        self.assertIn("kExitCantShowDialog = 3", agent)

    def test_polkit_pam_starts_only_on_submit(self):
        # an aborted PAM conversation is a pam_faillock failure: opening + cancelling must not start one
        src = (REPO / "apps" / "polkit-agent" / "src" / "agent.cpp").read_text(encoding="utf-8")
        body = src[src.index("void ShelfPolkitListener::initiateAuthentication"):src.index("void ShelfPolkitListener::startSession")]
        self.assertEqual(body.count("startSession()"), 1, "only the submit handler may start PAM")
        self.assertIn("if (!m_session)\n            startSession();", body)

    def test_net_agent_runs_in_shelf_sessions_only(self):
        # NM secret agent + BlueZ pairing agent + KIO's password server (apps/net-agent)
        unit = ini(REPO / "session" / "systemd" / "shelf-net-agent.service")
        self.assertEqual(unit["Unit"]["ConditionEnvironment"], "SHELF_SESSION=1")
        self.assertEqual(unit["Service"]["ExecStart"], "/usr/lib/shelf-net-agent")
        self.assertEqual(unit["Service"]["Restart"], "on-failure")
        self.assertEqual(unit["Service"]["RestartPreventExitStatus"], "3")
        self.assertIn("kExitCantShowAlert = 3", (REPO / "apps" / "net-agent" / "src" / "main.cpp").read_text(encoding="utf-8"))
        cmake = (REPO / "session" / "CMakeLists.txt").read_text(encoding="utf-8")
        self.assertRegex(cmake, r"foreach\(_unit [^)]*shelf-net-agent\.service")   # enabled like the shell
        pkg = (REPO / "packaging" / "arch" / "shelf" / "PKGBUILD").read_text(encoding="utf-8")
        self.assertIn("package_shelf-net-agent()", pkg)
        self.assertIn("/plasma-workspace.target.wants/shelf-net-agent.service", pkg)

    def test_kdes_password_server_stays_the_fallback(self):
        # our name is only taken while the agent runs; nothing may ship a D-Bus activation file or mask for it, or
        # KIO logins would fail instead of activating kiod6 when the agent is gone
        for f in REPO.glob("*/**/*.service*"):
            if "build" in f.relative_to(REPO).parts[0] or f.parent.name == "test-bus-services":   # (the test harness's own bus)
                continue
            self.assertNotIn("kpasswdserver", f.name)
            if f.is_file():
                self.assertNotRegex(f.read_text(encoding="utf-8"), r"(?m)^(Name|BusName)=org\.kde\.kpasswdserver", str(f))
        src = (REPO / "apps" / "net-agent" / "src" / "passwdserver.cpp").read_text(encoding="utf-8")
        self.assertIn("QueueService", src)

    def test_not_responding_alert_never_strands_the_user(self):
        # /usr/bin/kwin_killer_helper is Shelf's (KWin looks next to kwin_wayland first); KWin's own file stays
        d = REPO / "apps" / "not-responding"
        wrapper = (d / "kwin_killer_helper").read_text(encoding="utf-8")
        self.assertIn("/usr/lib/kwin_killer_helper", wrapper)   # other sessions, missing alert
        self.assertIn('"$SHELF_SESSION" = 1', wrapper)
        self.assertGreaterEqual((d / "src" / "main.cpp").read_text(encoding="utf-8").count("kdeHelper(original.data())"), 2)
        self.assertIn("DESTINATION ${KDE_INSTALL_BINDIR}", (d / "CMakeLists.txt").read_text(encoding="utf-8"))
        pkg = (REPO / "packaging" / "arch" / "shelf" / "PKGBUILD").read_text(encoding="utf-8")
        self.assertIn("_take /usr/lib/shelf-not-responding /usr/bin/kwin_killer_helper", pkg)

    def test_kscreen_osd_skips_shelf_sessions(self):
        drop = ini(REPO / "session" / "systemd" / "plasma-kscreen-osd.service.d" / "shelf.conf")
        self.assertEqual(drop["Unit"]["ConditionEnvironment"], "!SHELF_SESSION=1")
        self.assertIn("plasma-kscreen-osd.service.d", (REPO / "session" / "CMakeLists.txt").read_text(encoding="utf-8"))

    def test_krunners_keys_are_free(self):   # Alt+Space is Jarvis'; KRunner is kept out, and trying to start it showed an alert (tools/dev/vm/check.py)
        self.assertEqual(ini(REPO / "session" / "systemd" / "plasma-krunner.service.d" / "shelf.conf")["Unit"]["ConditionEnvironment"], "!SHELF_SESSION=1")
        code = (REPO / "shell" / "backend" / "shellstate.cpp").read_text(encoding="utf-8")
        self.assertRegex(code, r'(?s)if \(shelfSession\) \{.*?"_launch", "RunClipboard".*?"unregister".*?org\.kde\.krunner\.desktop')

    def test_no_kde_prompt_daemons_pulled_in(self):
        # plasma-nm (Wi-Fi password dialog) and bluedevil (pairing dialogs) bring KDE prompts: shelf-net-agent and
        # Control Center replace them, so no Shelf package may depend on them
        pkg = (REPO / "packaging" / "arch" / "shelf" / "PKGBUILD").read_text(encoding="utf-8")
        deps = " ".join(l for l in pkg.splitlines() if l.strip().startswith(("depends=", "depends+=")))
        for p in ("plasma-nm", "bluedevil", "kwallet-pam", "ksshaskpass", "discover", "systemsettings"):
            self.assertNotRegex(deps, rf"[( ']{p}[) ']", p)

    def test_kded_modules_with_kde_ui_are_off(self):
        cfg = ini(REPO / "session" / "xdg" / "kded6rc")
        for m in ("donationmessage", "lookandfeelautoswitcher", "freespacenotifier"):
            self.assertEqual(cfg[f"Module-{m}"]["autoload"], "false", m)

    def test_low_battery_is_said_once(self):
        cfg = ini(REPO / "session" / "xdg" / "powerdevil.notifyrc")
        self.assertEqual(cfg["Event/lowbattery"]["Action"], "None")
        self.assertNotIn("Event/criticalbattery", cfg)   # carries the countdown before sleep and its Cancel
        self.assertIn("powerdevil.notifyrc", (REPO / "session" / "CMakeLists.txt").read_text(encoding="utf-8"))

    def test_no_kwin_window_menu_on_title_bar(self):
        cfg = ini(REPO / "session" / "xdg" / "kwinrc")
        self.assertEqual(cfg["MouseBindings"]["CommandActiveTitlebar3"], "Nothing")
        self.assertEqual(cfg["MouseBindings"]["CommandInactiveTitlebar3"], "Nothing")

    def test_terminal_is_shelf_terminal(self):
        cfg = ini(REPO / "session" / "xdg" / "kdeglobals-lnf")
        self.assertEqual(cfg["General"]["TerminalService"], "org.shelf.terminal.desktop")
        self.assertTrue((REPO / "apps" / "terminal" / "org.shelf.terminal.desktop").exists())

    def test_shell_owns_the_logout_prompt(self):
        src = (REPO / "shell" / "backend" / "shellstate.cpp").read_text(encoding="utf-8")
        self.assertIn('"org.kde.LogoutPrompt"', src)
        for m in ("promptLogout", "promptShutDown", "promptReboot", "promptAll"):
            self.assertIn(f"void {m}()", src)


if __name__ == "__main__":
    unittest.main()
