# /// script
# requires-python = ">=3.11"
# dependencies = ["shapely>=2"]
# ///
"""Draw Shelf's filled weather glyphs (stand-ins for SF Symbols' *.fill weather set) into shelfkit/symbols.

Run: uv run tools/dev/gen-weather-symbols.py   (writes the SVGs; commit them, not a build step)

Each glyph is a 24x24 SVG of plain filled paths. Layers use three colour placeholders that the `symbol` image
provider substitutes: currentColor (cloud / moon / snow: the ink), accentColor (sun, bolt) and accent2Color (rain
drops). A plain SFSymbol renders every layer in its one colour (monochrome / dimmed widgets); WeatherGlyph passes
macOS's multicolour palette (yellow sun, blue drops). Shapes that overlap another layer are knocked out with a
gap, the way SF Symbols separate layers, so the monochrome rendering stays readable.
"""
from pathlib import Path

from shapely import affinity
from shapely.geometry import LineString, Point, Polygon, box
from shapely.ops import unary_union

OUT = Path(__file__).resolve().parents[2] / "shelfkit" / "symbols"
GAP = 1.1        # knockout between layers
RES = 32         # circle segments per quarter


def circle(x, y, r):
    return Point(x, y).buffer(r, quad_segs=RES)


def stroke(points, w):
    return LineString(points).buffer(w / 2, quad_segs=RES, cap_style="round", join_style="round")


def cloud():
    # one cloud silhouette: three bumps over a flat base (x 3.9..21.1, y 5.6..18.5)
    return unary_union([circle(8.2, 14.2, 4.3), circle(13.6, 11.2, 5.6), circle(17.6, 15.0, 3.5),
                        box(8.2, 12.0, 17.6, 18.5)])


def place(g, dx, dy, s):
    return affinity.translate(affinity.scale(g, s, s, origin=(0, 0)), dx, dy)


def sun(cx, cy, r, ray0, ray1, w, angles=range(0, 360, 45)):
    import math
    parts = [circle(cx, cy, r)]
    for a in angles:
        t = math.radians(a)
        parts.append(stroke([(cx + math.cos(t) * ray0, cy + math.sin(t) * ray0),
                             (cx + math.cos(t) * ray1, cy + math.sin(t) * ray1)], w))
    return unary_union(parts)


def moon(cx, cy, r, cut=0.62):
    # crescent: a disc minus an offset disc (upper right)
    return circle(cx, cy, r).difference(circle(cx + r * cut, cy - r * cut * 0.75, r * 0.92))


def star(cx, cy, r):
    # four-point sparkle
    k = r * 0.28
    return Polygon([(cx, cy - r), (cx + k, cy - k), (cx + r, cy), (cx + k, cy + k), (cx, cy + r),
                    (cx - k, cy + k), (cx - r, cy), (cx - k, cy - k)])


def drops(xs, y0, y1, w, slant=1.6):
    return unary_union([stroke([(x, y0), (x - slant, y1)], w) for x in xs])


def bolt(dx, dy, s=1.0):
    p = Polygon([(12.6, 10.6), (8.4, 17.0), (11.4, 17.0), (10.2, 22.6), (15.4, 15.4), (12.3, 15.4), (13.9, 10.6)])
    return place(p, dx, dy, s)


def knock(shape, *over):
    return shape.difference(unary_union([o.buffer(GAP, quad_segs=RES) for o in over]))


def path_d(g):
    def ring(coords):
        pts = list(coords)[:-1]
        return "M" + " L".join(f"{x:.2f} {y:.2f}" for x, y in pts) + "Z"
    polys = [g] if g.geom_type == "Polygon" else list(g.geoms)
    d = []
    for p in polys:
        p = p.simplify(0.015)
        d.append(ring(p.exterior.coords))
        d.extend(ring(i.coords) for i in p.interiors)
    return "".join(d)


def svg(layers):
    body = "".join(f'<path fill="{c}" fill-rule="evenodd" d="{path_d(g)}"/>' for c, g in layers if not g.is_empty)
    return f'<svg xmlns="http://www.w3.org/2000/svg" viewBox="0 0 24 24" color="#000000">{body}</svg>\n'


INK, ACC, ACC2 = "currentColor", "accentColor", "accent2Color"
full_cloud = place(cloud(), 0, 0.5, 1.0)
high_cloud = place(cloud(), 1.4, -2.6, 0.88)          # cloud over precipitation
corner_cloud = place(cloud(), 3.0, 3.0, 0.86)         # cloud in front of a sun / moon (lower right)
corner_high = place(cloud(), 3.2, 0.6, 0.8)           # ... with precipitation under it

glyphs = {
    "sun.max.fill": [(ACC, sun(12, 12, 4.6, 7.0, 9.6, 2.0))],
    "moon.stars.fill": [(INK, moon(10.5, 13.0, 7.6)), (INK, star(18.6, 5.2, 2.6)), (INK, star(20.2, 11.6, 1.7))],
    "cloud.fill": [(INK, full_cloud)],
    "cloud.sun.fill": [(ACC, knock(sun(8.6, 8.6, 3.5, 5.2, 7.0, 1.7), corner_cloud)), (INK, corner_cloud)],
    "cloud.moon.fill": [(INK, knock(moon(9.0, 9.0, 5.6), corner_cloud)), (INK, corner_cloud)],
    "cloud.fog.fill": [(INK, high_cloud), (INK, unary_union([stroke([(4.5, 17.4), (19.5, 17.4)], 1.8),
                                                             stroke([(6.5, 21.0), (17.5, 21.0)], 1.8)]))],
    "cloud.drizzle.fill": [(INK, high_cloud), (ACC2, unary_union([circle(x, y, 1.05) for x, y in
                                                                  [(8, 17.2), (12.5, 17.2), (17, 17.2), (10, 21), (14.5, 21)]]))],
    "cloud.rain.fill": [(INK, high_cloud), (ACC2, drops([8.6, 12.9, 17.2], 16.6, 21.2, 1.9))],
    "cloud.heavyrain.fill": [(INK, high_cloud), (ACC2, drops([6.8, 10.3, 13.8, 17.3], 16.4, 22.2, 1.7, 2.0))],
    "cloud.sleet.fill": [(INK, high_cloud), (ACC2, drops([8.6, 15.8], 16.6, 20.8, 1.8)),
                         (INK, unary_union([circle(12.4, 18.2, 1.1), circle(11.0, 21.6, 1.1), circle(18.6, 21.6, 1.1)]))],
    "cloud.snow.fill": [(INK, high_cloud), (INK, unary_union([star(x, y, 1.7).buffer(0.25) for x, y in
                                                              [(8, 18.0), (12.5, 18.0), (17, 18.0), (10.2, 21.6), (14.8, 21.6)]]))],
    "cloud.bolt.fill": [(INK, knock(high_cloud, bolt(0.6, -0.4))), (ACC, bolt(0.6, -0.4))],
}
cs = knock(sun(8.0, 6.9, 3.2, 4.8, 6.4, 1.6), corner_high)
glyphs["cloud.sun.rain.fill"] = [(ACC, cs), (INK, corner_high), (ACC2, drops([10.4, 14.4, 18.4], 18.0, 21.8, 1.8))]
cm = knock(moon(8.4, 7.6, 5.0), corner_high)
glyphs["cloud.moon.rain.fill"] = [(INK, cm), (INK, corner_high), (ACC2, drops([10.4, 14.4, 18.4], 18.0, 21.8, 1.8))]
b = bolt(1.8, -0.4, 0.95)
glyphs["cloud.bolt.rain.fill"] = [(INK, knock(high_cloud, b)), (ACC, b),
                                  (ACC2, knock(drops([7.4, 17.8], 16.6, 21.2, 1.8), b))]

for name, layers in glyphs.items():
    (OUT / f"{name}.svg").write_text(svg(layers))
    print("wrote", name)
