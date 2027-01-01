"""Everything Shelf shows has a proper icon (docs/icons.md). Needs a build: asks build/bin/shelf-icon-probe."""
import importlib.util
import json
import os
import unittest
from pathlib import Path

REPO = Path(__file__).resolve().parents[2]
BUILD = Path(os.environ.get("SHELF_BUILD_DIR") or REPO / "build")

spec = importlib.util.spec_from_file_location("icon_audit", REPO / "tools/dev/icon-audit.py")
audit = importlib.util.module_from_spec(spec)
spec.loader.exec_module(audit)


PACK = [REPO / "apple-assets/icons" / d for d in ("collected", "pack")]


class OwnIcons(unittest.TestCase):
    """shelfkit/icons/own.json: what a build without Apple's files draws"""
    own = json.loads((REPO / "shelfkit/icons/own.json").read_text(encoding="utf-8"))

    def test_complete(self):
        drawn = {p.stem for p in (REPO / "shelfkit/icons/own").glob("*.svg")}
        used = {t["art"] for t in self.own["tiles"].values() if "art" in t} | set(self.own["places"])
        self.assertEqual(drawn, used)
        self.assertLessEqual({t["bg"] for t in self.own["tiles"].values()}, set(self.own["colors"]))
        self.assertLessEqual(set(audit.EXPECTED.values()), set(self.own["tiles"]))      # Shelf's own apps
        self.assertFalse(set(self.own["tiles"]) & set(self.own["places"]))

    @unittest.skipUnless(PACK[0].is_dir(), "no icon pack in this checkout")
    def test_nothing_changes_where_the_pack_is(self):
        pack = {p.stem.lower() for d in PACK for p in d.glob("*.png")}
        tiles = set(json.loads((REPO / "shelfkit/icons/icon-map.json").read_text(encoding="utf-8"))["tiles"])     # an app Apple has no icon for
        self.assertEqual((set(self.own["tiles"]) | set(self.own["places"])) - pack - tiles, set())


@unittest.skipUnless((BUILD / "bin/shelf-icon-probe").exists(), "not built")
class Icons(unittest.TestCase):
    def check(self, rows):
        self.assertTrue(rows)
        probe = audit.Probe(BUILD)
        try:
            audit.audit(rows, probe)
        finally:
            probe.close()
        bad = [f"{','.join(r['bad'])}: {r['kind']} {r['label']} -> {audit.describe(r)}" for r in rows if r["bad"]]
        self.assertEqual(bad, [], "see docs/icons.md for how to give these an icon")

    def test_known_apps(self):
        """The apps of a full Shelf install, whatever is installed here."""
        apps = json.loads((REPO / "tools/tests/data/known-apps.json").read_text())
        if not PACK[0].is_dir():     # the others have their maker's icon, if they are installed
            apps = [a for a in apps if a["id"].startswith(("org.shelf.", "kcm_"))]
        self.check([{"kind": "app", **a} for a in apps])

    def test_own_apps_have_a_desktop_file_in_the_list(self):
        known = {a["id"] for a in json.loads((REPO / "tools/tests/data/known-apps.json").read_text())}
        own = {f.name.removesuffix(".in").removesuffix(".desktop") for f in REPO.glob("apps/*/*.desktop*")}
        self.assertEqual({o for o in own if not o.endswith(".autostart")} - known, set())

    def test_files_folders_and_symbols(self):
        self.check([r for r in audit.inventory(False) if r["kind"] != "app"])


if __name__ == "__main__":
    unittest.main()
