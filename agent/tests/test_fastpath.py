"""Fast path rules (IDEA.md 7.1): what is handled locally, and what must go to Opus."""
import unittest

import helpers  # noqa: F401 - sys.path
from shelf_agent import fastpath
from shelf_agent.system import App, resolve_app

APPS = [App("org.mozilla.firefox", "Firefox", "/x/firefox.desktop"), App("org.shelf.terminal", "Terminal", "/x/t.desktop"),
        App("org.shelf.settings", "System Settings", "/x/s.desktop"), App("org.kde.kate", "Kate", "/x/k.desktop"),
        App("com.spotify.Client", "Spotify", "/x/sp.desktop"), App("org.shelf.finder", "Finder", "/x/f.desktop")]
resolve = lambda name: resolve_app(APPS, name)  # noqa: E731

S = lambda setting, value: ("change_setting", {"setting": setting, "value": value})  # noqa: E731

CASES = [
    ("set a timer for 5 minutes", ("set_timer", {"seconds": 300})),
    ("Jarvis, set a timer for 10 min.", ("set_timer", {"seconds": 600})),
    ("timer 90 seconds", ("set_timer", {"seconds": 90})),
    ("start a 25 minute timer", ("set_timer", {"seconds": 1500})),
    ("set a timer for an hour and 30 minutes", ("set_timer", {"seconds": 5400})),
    ("set a timer for two minutes called eggs", ("set_timer", {"seconds": 120, "label": "eggs"})),
    ("remind me in 20 minutes to stretch", ("set_timer", {"seconds": 1200, "label": "stretch"})),
    ("volume up", S("volume", "up")),
    ("turn the volume down please", S("volume", "down")),
    ("louder", S("volume", "up")),
    ("set volume to 40%", S("volume", "40")),
    ("volume 75", S("volume", "75")),
    ("mute", S("volume", "mute")),
    ("unmute the sound", S("volume", "unmute")),
    ("brightness up", S("brightness", "up")),
    ("make the screen dimmer", S("brightness", "down")),
    ("set brightness to 30 percent", S("brightness", "30")),
    ("turn on dark mode", S("dark_mode", "on")),
    ("dark mode off", S("dark_mode", "off")),
    ("switch to light mode", S("dark_mode", "off")),
    ("Hey Jarvis, enable dark mode!", S("dark_mode", "on")),
    ("turn off wifi", S("wifi", "off")),
    ("Wi-Fi on", S("wifi", "on")),
    ("turn bluetooth on", S("bluetooth", "on")),
    ("disable bluetooth", S("bluetooth", "off")),
    ("open firefox", ("open_app", {"name": "Firefox"})),
    ("launch Terminal", ("open_app", {"name": "Terminal"})),
    ("open settings", ("open_app", {"name": "System Settings"})),
    ("open the spotify app", ("open_app", {"name": "Spotify"})),
    ("can you open kate", ("open_app", {"name": "Kate"})),
]

NOT_FAST = [
    "what's the weather tomorrow?",
    "open my physics lab report",          # not an app: Opus searches files
    "open the downloads folder and delete the zips",
    "how loud is a jet engine",
    "set volume to 400",
    "why is dark mode better for battery",
    "turn on wifi and tell me the password",
    "delete all my timers",
    "run rm -rf ~",
    "",
]


class FastPath(unittest.TestCase):
    def test_recognised(self):
        for text, want in CASES:
            with self.subTest(text):
                self.assertEqual(fastpath.parse(text, resolve), want)

    def test_goes_to_opus(self):
        for text in NOT_FAST:
            with self.subTest(text):
                self.assertIsNone(fastpath.parse(text, resolve))

    def test_only_reversible_tools(self):
        from shelf_agent import tools
        for text, _ in CASES:
            name, _inp = fastpath.parse(text, resolve)
            self.assertEqual(tools.BY_NAME[name].tier, tools.REVERSIBLE, text)

    def test_ambiguous_app_prefix_is_not_guessed(self):
        apps = APPS + [App("org.kde.kalk", "Kalk", "/x/kalk.desktop")]
        self.assertIsNone(resolve_app(apps, "ka"))
        self.assertEqual(resolve_app(apps, "kat").name, "Kate")

    def test_settings_is_shelfs_not_kdes(self):
        # KDE's systemsettings.desktop has the same Name; it must never win (M4 "no KDE UI")
        apps = [App("systemsettings", "System Settings", "/x/kde.desktop")] + APPS
        for q in ("settings", "System Settings", "system preferences"):
            self.assertEqual(resolve_app(apps, q).id, "org.shelf.settings", q)


if __name__ == "__main__":
    unittest.main()
