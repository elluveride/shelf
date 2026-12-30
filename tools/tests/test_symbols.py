"""Every symbol the code uses has a drawing without Apple in it (shelfkit/symbols/README.md): a build without Apple's files showed
the marker for a missing symbol in 86 places."""
import importlib.util
import json
import re
import unittest
import xml.etree.ElementTree as ET
from pathlib import Path

REPO = Path(__file__).resolve().parents[2]
OWN = REPO / "shelfkit/symbols"
APPLE = REPO / "apple-assets/symbols"
SVG = "{http://www.w3.org/2000/svg}"


def load(name, file):
    spec = importlib.util.spec_from_file_location(name, REPO / file)
    module = importlib.util.module_from_spec(spec)
    spec.loader.exec_module(module)
    return module


audit, gen = load("icon_audit", "tools/dev/icon-audit.py"), load("gen_sf_symbols", "tools/dev/gen-sf-symbols.py")


def drawings(folder):
    return {p.stem: p.read_text(encoding="utf-8") for p in folder.glob("*.svg")}


class Symbols(unittest.TestCase):
    def test_every_used_name_is_drawn(self):
        own = set(drawings(OWN))
        used = {n: "shelfkit/icons" for n in gen.data_names()}
        icons = json.loads((REPO / "shelfkit/icons/icon-map.json").read_text(encoding="utf-8"))
        apps = {*icons["names"].values(), *icons["tiles"], *icons["folders"]}
        if (APPLE / "names.json").exists():      # Apple's names tell which words in the code are symbols
            known = set(gen.table())
            used |= {n: "the sources" for n in gen.used_names(known)}
            used |= {r["name"]: r["where"] for r in audit.symbols() if r["name"] in known - apps}
        else:                                    # only what stands where a symbol is named
            used |= {r["name"]: r["where"] for r in audit.symbols() if "." in r["name"] and not r["name"].startswith("org.") and r["name"] not in apps}
        self.assertGreater(len(used), 100)
        self.assertEqual({n: w for n, w in used.items() if n not in own}, {}, "draw these in shelfkit/symbols (see its README.md)")

    def test_drawn_the_same_way(self):
        for name, svg in drawings(OWN).items():
            with self.subTest(name):
                root = ET.fromstring(svg)
                self.assertEqual(root.get("viewBox"), "0 0 24 24")
                if name == "alias.badge":                             # a badge in its own colours
                    continue
                self.assertRegex(svg, "currentColor|accentColor")     # takes the colour of the text
                self.assertNotIn('"black"', svg)
                self.assertEqual(svg.count("#000000"), 1)             # the root's; anywhere else it would be recoloured
                allowed = {SVG + t for t in ("svg", "g", "path", "rect", "circle", "ellipse", "mask", "polyline")}
                self.assertLessEqual({e.tag for e in root.iter()}, allowed)

    def test_not_apples_outlines(self):
        shapes = lambda svg: {re.sub(r"[\s,]+", " ", d).strip() for d in re.findall(r'\bd="([^"]{40,})"', svg)}
        apple = {d for svg in drawings(APPLE).values() for d in shapes(svg)}
        for name, svg in drawings(OWN).items():
            self.assertFalse(shapes(svg) & apple, name)

    def test_where_the_taken_ones_come_from(self):
        listed = re.findall(r"^\| ([a-z0-9.]+) \| ([a-z -]+)", (OWN / "README.md").read_text(encoding="utf-8"), re.M)
        self.assertGreater(len(listed), 20)
        self.assertLessEqual({n for n, _ in listed}, set(drawings(OWN)))
        self.assertIn("ISC License", (OWN / "LICENSE.lucide").read_text(encoding="utf-8"))


if __name__ == "__main__":
    unittest.main()
