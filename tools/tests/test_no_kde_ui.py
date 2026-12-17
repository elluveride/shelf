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
            self.assertEqual(preferred.get(i), "shelf", i)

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

    def test_kded_modules_with_kde_ui_are_off(self):
        cfg = ini(REPO / "session" / "xdg" / "kded6rc")
        for m in ("donationmessage", "lookandfeelautoswitcher", "freespacenotifier"):
            self.assertEqual(cfg[f"Module-{m}"]["autoload"], "false", m)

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
