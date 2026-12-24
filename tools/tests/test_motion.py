"""Motion tokens (design/tokens.json motion.*) and their use in QML. Run: python3 -m unittest discover tools/tests

- the 'spring' bezier really approximates the critically damped spring it stands for, over springSettleMs;
- every animation in Shelf's QML takes its duration and curve from tokens (ShelfKit MotionAnimation /
  MotionColorAnimation), so no surface drifts back to ad-hoc literals.
"""
import importlib.util
import json
import math
import re
import sys
import unittest
from pathlib import Path

TOOLS = Path(__file__).resolve().parent.parent
REPO = TOOLS.parent

# Only ShelfKit's motion components wrap the raw Qt types; KWin effect QML can't import ShelfKit (MCTokens instead).
WRAPPERS = {"shelfkit/qml/ShelfKit/MotionAnimation.qml", "shelfkit/qml/ShelfKit/MotionColorAnimation.qml"}
QML_ROOTS = ["shell", "apps", "shelfkit/qml", "kwin/effects"]


def spring(t, response, damping):
    w = 2 * math.pi / response
    if damping >= 1:
        return 1 - (1 + w * t) * math.exp(-w * t)
    wd = w * math.sqrt(1 - damping * damping)
    return 1 - math.exp(-damping * w * t) * (math.cos(wd * t) + damping * w / wd * math.sin(wd * t))


def bezier_y(p, x):
    x1, y1, x2, y2 = p
    lo, hi = 0.0, 1.0
    for _ in range(50):
        s = (lo + hi) / 2
        xs = 3 * (1 - s) ** 2 * s * x1 + 3 * (1 - s) * s * s * x2 + s ** 3
        lo, hi = (s, hi) if xs < x else (lo, s)
    s = (lo + hi) / 2
    return 3 * (1 - s) ** 2 * s * y1 + 3 * (1 - s) * s * s * y2 + s ** 3


def qml_files():
    for root in QML_ROOTS:
        for f in sorted((REPO / root).rglob("*.qml")):
            rel = f.relative_to(REPO).as_posix()
            if "/build" in rel or rel.startswith("build"):
                continue
            yield rel, f.read_text(encoding="utf-8")


def strip_comments(src):
    return re.sub(r"//[^\n]*", "", src)


class MotionTokens(unittest.TestCase):
    def setUp(self):
        self.m = json.loads((REPO / "design/tokens.json").read_text())["motion"]

    def test_spring_curve_fits_spring(self):
        r, d = self.m["spring"]["response"], self.m["spring"]["damping"]
        settle = self.m["springSettleMs"] / 1000
        worst = max(abs(bezier_y(self.m["curves"]["spring"], i / 200) - spring(i / 200 * settle, r, d))
                    for i in range(201))
        self.assertLess(worst, 0.02, "curves.spring no longer matches motion.spring over springSettleMs")

    def test_settle_time_is_one_percent(self):
        r, d = self.m["spring"]["response"], self.m["spring"]["damping"]
        t = next(i / 1000 for i in range(1, 3000)
                 if all(abs(1 - spring((i + k) / 1000, r, d)) < 0.01 for k in range(0, 400, 5)))
        self.assertAlmostEqual(self.m["springSettleMs"], t * 1000, delta=10)

    def test_ballistic_is_quadratic(self):
        up, down = self.m["curves"]["ballisticUp"], self.m["curves"]["ballisticDown"]
        for i in range(1, 20):
            x = i / 20
            self.assertAlmostEqual(bezier_y(up, x), 1 - (1 - x) ** 2, delta=0.002)
            self.assertAlmostEqual(bezier_y(down, x), x * x, delta=0.002)

    def test_generated_qml_exposes_curves(self):
        spec = importlib.util.spec_from_file_location("gen_tokens_motion", TOOLS / "gen-tokens.py")
        gt = importlib.util.module_from_spec(spec)
        sys.modules["gen_tokens_motion"] = gt
        spec.loader.exec_module(gt)
        t = json.loads((REPO / "design/tokens.json").read_text())
        qml = gt.gen_qml(t, gt.collect_colors(t))
        for name in self.m["curves"]:
            self.assertIn(f"property var curve{name[0].upper() + name[1:]}: [", qml)
        self.assertIn(f"panelDuration: reduceMotion ? {self.m['reduceMotionCrossfadeMs']} : {self.m['springSettleMs']}", qml)
        self.assertIn("function motionDuration(role)", qml)
        for role in ("appear", "dismiss", "menuIn", "menuOut", "menuDismiss", "hudIn", "sheetIn", "sheetFade", "sheetScrim", "alertFade"):
            self.assertIn(f'case "{role}": return {role}Duration', qml)
        mc = gt.gen_mc_qml(t, gt.collect_colors(t))
        self.assertIn("curveSpring", mc)


class GlassPanelsMove(unittest.TestCase):
    """Glass panels that open/close with a fade or zoom must take their compositor-drawn blur along
    (PanelMotion -> LayerShell.setGlassMotion -> shelf-glass SetSurfaceMotion); a QML-only fade leaves the blur
    behind at full strength."""
    PANELS = ["shell/spotlight/Spotlight.qml", "shell/controlcenter/ControlCenter.qml", "shell/menubar/MenuPopup.qml",
              "shell/switcher/Switcher.qml", "shell/apps/AppsView.qml"]

    def test_panels_use_panel_motion(self):
        for rel in self.PANELS:
            self.assertIn("PanelMotion {", (REPO / rel).read_text(), rel)

    def test_stacks_push_glass_motion(self):
        self.assertIn("LayerShell.setGlassMotion", (REPO / "shell/dock/StackPopup.qml").read_text())

    def test_effect_exposes_surface_motion(self):
        h = (REPO / "kwin/effects/glass/glass.h").read_text()
        self.assertIn("void SetSurfaceMotion(const QString &scope, double opacity, double scale, double originX, double originY)", h)
        main = (REPO / "shell/main.cpp").read_text()
        self.assertIn('u"SetSurfaceMotion"_s', main)


class SelfContainedThemes(unittest.TestCase):
    """The login/lock layout and the splash can't import ShelfKit, so they repeat the token values."""

    def setUp(self):
        self.m = json.loads((REPO / "design/tokens.json").read_text())["motion"]

    def test_login_matches_tokens(self):
        src = strip_comments((REPO / "themes/login/LoginScreen.qml").read_text(encoding="utf-8"))
        for name in ("fadeMs", "controlMs", "springSettleMs", "shakeLegMs"):
            self.assertEqual(int(re.search(rf"property int {name}: (\d+)", src).group(1)), self.m[name], name)
        for prop, curve in (("curveSpring", "spring"), ("curveEaseInOut", "easeInOut")):
            v = json.loads(re.search(rf"property var {prop}: (\[[^\]]*\])", src).group(1))
            self.assertEqual(v, self.m["curves"][curve] + [1, 1], prop)
        self.assertEqual(re.findall(r"NumberAnimation \{[^}]*duration: \d+[^}]*\}", re.sub(r"RotationAnimation[^}]*\}", "", src)), [])

    def test_splash_matches_tokens(self):
        src = (REPO / "themes/lookandfeel/org.shelf.desktop/contents/splash/Splash.qml").read_text(encoding="utf-8")
        self.assertEqual([int(x) for x in re.findall(r"duration: (\d+)", strip_comments(src))], [self.m["fadeMs"]])


class QmlUsesMotionTokens(unittest.TestCase):
    def test_no_literal_durations(self):
        bad = []
        for rel, src in qml_files():
            for n, line in enumerate(strip_comments(src).splitlines(), 1):
                if re.search(r"\bduration:\s*[0-9]", line):
                    bad.append(f"{rel}:{n}: {line.strip()}")
        self.assertEqual(bad, [], "literal animation durations; use motion tokens (Tokens.*Duration / MotionAnimation role)")

    def test_no_adhoc_easing(self):
        bad = []
        for rel, src in qml_files():
            if rel in WRAPPERS:
                continue
            for n, line in enumerate(strip_comments(src).splitlines(), 1):
                m = re.search(r"easing\.type:\s*Easing\.(\w+)", line)
                if m and not (rel.startswith("kwin/effects/") and m.group(1) == "BezierSpline"):
                    bad.append(f"{rel}:{n}: {line.strip()}")
        self.assertEqual(bad, [], "ad-hoc easing; use MotionAnimation { curve: ... } (curves live in motion.curves)")

    def test_animations_go_through_shelfkit(self):
        bad = []
        for rel, src in qml_files():
            if rel in WRAPPERS or rel.startswith("kwin/effects/"):
                continue
            for n, line in enumerate(strip_comments(src).splitlines(), 1):
                if re.search(r"(?<![\w.])(NumberAnimation|ColorAnimation|SmoothedAnimation|PropertyAnimation)\s*(on\s+\w+\s*)?\{", line):
                    bad.append(f"{rel}:{n}: {line.strip()}")
        self.assertEqual(bad, [], "use ShelfKit MotionAnimation / MotionColorAnimation instead of the raw Qt types")


if __name__ == "__main__":
    unittest.main()
