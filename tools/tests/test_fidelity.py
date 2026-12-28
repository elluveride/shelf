"""tools/dev/fidelity.py without a display: the colour difference is CIEDE2000, the sampler tells colours apart, and every place in
fidelity.json lies inside its window and still."""
import importlib.util
import json
import os
import unittest

HERE = os.path.dirname(os.path.abspath(__file__))
DEV = os.path.join(HERE, "../dev")
REF = os.path.join(HERE, "../../design/reference-pack/web/27")
try:
    import numpy as np
    from PIL import Image
except ImportError:
    np = None


@unittest.skipIf(np is None, "needs numpy and Pillow")
class Fidelity(unittest.TestCase):
    @classmethod
    def setUpClass(cls):
        spec = importlib.util.spec_from_file_location("fidelity", f"{DEV}/fidelity.py")
        cls.f = importlib.util.module_from_spec(spec)
        spec.loader.exec_module(cls.f)

    def test_ciede2000(self):
        # test data of Sharma, Wu and Dalal (2005): blue rotation, hue across 0 degrees, large and small differences
        for p, q, want in (((50, 2.6772, -79.7751), (50, 0, -82.7485), 2.0425), ((50, 2.5, 0), (50, 0, -2.5), 4.3065), ((50, 2.5, 0), (56, -27, -3), 31.9030),
                           ((60.2574, -34.0099, 36.2677), (60.4626, -34.1751, 39.4387), 1.2644), ((2.0776, .0795, -1.1350), (.9033, -.0636, -.5514), .9082)):
            self.assertAlmostEqual(self.f.delta_lab(p, q), want, places=4)
        self.assertEqual(self.f.delta_e((12, 200, 90), (12, 200, 90)), 0)
        self.assertGreater(self.f.delta_e((238, 44, 33), (255, 59, 48)), self.f.DELTA)   # Finder's red tag as it was

    def test_sampler(self):
        im = np.full((40, 40, 3), 255, np.uint8)
        self.assertEqual((list(self.f.sample(im, [2, 2, 10, 10])[0]), bool(self.f.sample(im, [2, 2, 10, 10])[1])), ([255, 255, 255], True))
        im[10:14, 10:30] = (77, 77, 77)
        self.assertEqual(list(self.f.sample(im, [0, 0, 20, 20], ink=True)[0]), [77, 77, 77])
        im[:, 20:] = 0
        self.assertFalse(self.f.sample(im, [0, 0, 20, 20])[1])

    def test_places(self):
        with open(f"{DEV}/fidelity.json") as fh:
            spec = json.load(fh)
        for name, w in spec["windows"].items():
            self.assertTrue(w["places"], name)
            for place, at in w["places"].items():
                self.assertIn(len(at), (4, 8), f"{name}: {place}")
                for x, y, ww, h in (at[:4], at[-4:]):
                    self.assertTrue(0 <= x and 0 <= y and x + ww <= w["size"][0] and y + h <= w["size"][1], f"{name}: {place}")
            still = f"{REF}/27-Golden-Gate-{w['still']}.png"
            if os.path.exists(still):
                with Image.open(still) as im:
                    self.assertTrue(im.width >= w["size"][0] * 2 + 112 and im.height >= w["size"][1] * 2 + 76, name)
        for group in ("meant", "open"):
            self.assertTrue(all(spec[group].values()), "a reason for each")


if __name__ == "__main__":
    unittest.main()
