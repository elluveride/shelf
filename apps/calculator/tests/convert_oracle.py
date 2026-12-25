"""Expected results for Convert, from the units' definitions and not from converter.cpp's factors: inch and pound from the 1959
agreement, everything else built up from them (a gallon is 231 cubic inches, an acre 43,560 square feet, a horsepower
550 foot-pounds a second). Exact fractions; radians with 60 digits of pi. Run: python3 convert_oracle.py > convert.inc"""
from decimal import Decimal, ROUND_HALF_UP, getcontext
from fractions import Fraction as F

getcontext().prec = 80
PI = F("3.14159265358979323846264338327950288419716939937510582097494459")
inch, lb, g0 = F("0.0254"), F("0.45359237"), F("9.80665")
ft, yd, mi = 12 * inch, 36 * inch, 5280 * 12 * inch
cuin = inch**3 * 1000                       # litres
gal, galimp = 231 * cuin, F("4.54609")
lbf = lb * g0
UNITS = {
    "angle": {"deg": 1, "rad": 180 / PI, "grad": F(360, 400), "arcmin": F(1, 60), "arcsec": F(1, 3600), "rev": 360},
    "area": {"ft2": ft**2, "m2": 1, "in2": inch**2, "yd2": yd**2, "acre": 43560 * ft**2, "mi2": mi**2, "cm2": F(1, 10**4), "mm2": F(1, 10**6), "ha": 10**4, "km2": 10**6},
    "data": {"bit": 1, "byte": 8, "kbit": 10**3, "kB": 8 * 10**3, "Mbit": 10**6, "MB": 8 * 10**6, "Gbit": 10**9, "GB": 8 * 10**9, "TB": 8 * 10**12, "PB": 8 * 10**15,
             "KiB": 8 * 2**10, "MiB": 8 * 2**20, "GiB": 8 * 2**30, "TiB": 8 * 2**40},
    # the International Table BTU: 1 BTU/lb = 2326 J/kg
    "energy": {"J": 1, "kJ": 1000, "cal": F("4.184"), "kcal": 4184, "Wh": 3600, "kWh": 3600 * 1000, "BTU": 2326 * lb, "ftlb": ft * lbf, "eV": F("1.602176634") / 10**19},
    "force": {"N": 1, "kN": 1000, "lbf": lbf, "kgf": g0, "dyn": F(1, 10**5)},
    "fuel": {"kmL": 1, "mpg": mi / 1000 / gal, "mpgimp": mi / 1000 / galimp, "L100km": None},
    "length": {"mi": mi, "km": 1000, "in": inch, "ft": ft, "yd": yd, "mm": F(1, 1000), "cm": F(1, 100), "m": 1, "nmi": 1852, "fur": 660 * ft, "ftm": 6 * ft, "um": F(1, 10**6), "nm": F(1, 10**9),
               "au": 149597870700, "ly": 299792458 * 86400 * F("365.25")},
    "power": {"W": 1, "kW": 1000, "MW": 10**6, "hp": 550 * ft * lbf, "PS": 75 * g0, "BTUh": 2326 * lb / 3600},
    "pressure": {"Pa": 1, "hPa": 100, "kPa": 1000, "bar": 10**5, "mbar": 100, "atm": 101325, "psi": lbf / inch**2, "mmHg": F("13.5951") * g0, "inHg": F("13.5951") * g0 * F("25.4")},
    "speed": {"mps": 1, "kmh": F(1000, 3600), "mph": mi / 3600, "fps": ft, "kn": F(1852, 3600)},
    "temperature": {"C": 0, "F": 0, "K": 0},
    "time": {"s": 1, "min": 60, "h": 3600, "d": 86400, "wk": 7 * 86400, "yr": 86400 * F("365.25"), "ms": F(1, 10**3), "us": F(1, 10**6), "ns": F(1, 10**9)},
    "volume": {"L": 1, "mL": F(1, 1000), "m3": 1000, "gal": gal, "qt": gal / 4, "pt": gal / 8, "cup": gal / 16, "floz": gal / 128, "tbsp": gal / 256, "tsp": gal / 768,
               "ft3": 1728 * cuin, "in3": cuin, "galimp": galimp, "ptimp": galimp / 8},
    "weight": {"kg": 1, "g": F(1, 1000), "mg": F(1, 10**6), "t": 1000, "lb": lb, "oz": lb / 16, "ton": 2000 * lb, "st": 14 * lb, "ct": F(2, 10**4), "ozt": 480 * lb / 7000},
}


def convert(cat, x, a, b):
    if a == b:
        return x
    if cat == "temperature":
        c = {"C": x, "F": (x - 32) * 5 / 9, "K": x - F("273.15")}[a]
        return {"C": c, "F": c * 9 / 5 + 32, "K": c + F("273.15")}[b]
    if cat == "fuel":
        km = 100 / x if a == "L100km" else x * UNITS[cat][a]
        return 100 / km if b == "L100km" else km / UNITS[cat][b]
    return x * UNITS[cat][a] / UNITS[cat][b]


def show(v, digits=15):
    """The display's rule in Scientific: 15 digits, beyond that an exponent."""
    if v == 0:
        return "0"
    d = Decimal(abs(v).numerator) / Decimal(abs(v).denominator)
    sign, e = "-" if v < 0 else "", d.adjusted()
    trim = lambda s: s.rstrip("0").rstrip(".") if "." in s else s
    if digits > e >= 1 - digits:
        s = trim(format(d.quantize(Decimal(1).scaleb(-(digits - max(1, e + 1))), ROUND_HALF_UP), "f"))
        if len(s.split(".")[0]) <= digits:
            whole, _, rest = s.partition(".")
            return sign + format(int(whole), ",") + ("." + rest if rest else "")
        e += 1
    for _ in range(2):
        m = d.scaleb(-e).quantize(Decimal(1).scaleb(-(max(1, digits - 1 - len(str(abs(e)))) - 1)), ROUND_HALF_UP)
        if m < 10:
            return sign + trim(format(m, "f")) + "e" + str(e)
        e += 1


if __name__ == "__main__":
    for cat, units in UNITS.items():
        for i, a in enumerate(units):
            for j, b in enumerate(units):
                for x in ("1", ("3.7", "26.2", "98.6", "-40", "0.001", "123456")[(i * 5 + j) % 6]):
                    if x[0] == "-" and cat not in ("temperature", "angle"):
                        x = x[1:]
                    print('{"%s", "%s", "%s", "%s"},' % (x, a, b, show(convert(cat, F(x), a, b))))
