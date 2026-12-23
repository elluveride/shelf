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


@unittest.skipUnless((BUILD / "bin/shelf-icon-probe").exists(), "not built")
@unittest.skipUnless((REPO / "apple-assets/icons/pack").is_dir(), "no icon pack in this checkout")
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
        self.check([{"kind": "app", **a} for a in apps])

    def test_own_apps_have_a_desktop_file_in_the_list(self):
        known = {a["id"] for a in json.loads((REPO / "tools/tests/data/known-apps.json").read_text())}
        own = {f.name.removesuffix(".in").removesuffix(".desktop") for f in REPO.glob("apps/*/*.desktop*")}
        self.assertEqual({o for o in own if not o.endswith(".autostart")} - known, set())

    def test_files_folders_and_symbols(self):
        self.check([r for r in audit.inventory(False) if r["kind"] != "app"])


if __name__ == "__main__":
    unittest.main()
