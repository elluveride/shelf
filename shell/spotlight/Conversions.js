.pragma library
// Spotlight unit conversions (IDEA.md 5.4), like macOS: "5 km in miles", "72f to c", "3 cups in ml", "1.5 GB in MB",
// or a bare "5 km" (shown in its metric/imperial counterpart). A strict parser over a fixed unit table; never eval().
// convert(text) -> { value, unit, from, text, detail } or null when the query isn't a conversion.

// dim: quantity; f: size of one unit in the dimension's base unit; temperatures convert through kelvin.
var U = {}
function def(dim, f, sym, aliases, other) {
    var u = { dim: dim, f: f, sym: sym, other: other || "" }
    for (var i = 0; i < aliases.length; ++i) U[aliases[i]] = u
    return u
}
// length (m)
def("length", 0.001, "mm", ["mm", "millimeter", "millimeters", "millimetre", "millimetres"], "in")
def("length", 0.01, "cm", ["cm", "centimeter", "centimeters", "centimetre", "centimetres"], "in")
def("length", 1, "m", ["m", "meter", "meters", "metre", "metres"], "ft")
def("length", 1000, "km", ["km", "kilometer", "kilometers", "kilometre", "kilometres", "kms"], "mi")
def("length", 0.0254, "in", ["in", "inch", "inches", "\""], "cm")
def("length", 0.3048, "ft", ["ft", "foot", "feet", "'"], "m")
def("length", 0.9144, "yd", ["yd", "yard", "yards", "yds"], "m")
def("length", 1609.344, "mi", ["mi", "mile", "miles"], "km")
// mass (kg)
def("mass", 1e-6, "mg", ["mg", "milligram", "milligrams"], "oz")
def("mass", 0.001, "g", ["g", "gram", "grams", "gramme", "grammes"], "oz")
def("mass", 1, "kg", ["kg", "kilogram", "kilograms", "kilo", "kilos", "kgs"], "lb")
def("mass", 0.028349523125, "oz", ["oz", "ounce", "ounces"], "g")
def("mass", 0.45359237, "lb", ["lb", "lbs", "pound", "pounds"], "kg")
def("mass", 6.35029318, "st", ["st", "stone", "stones"], "kg")
def("mass", 1000, "t", ["tonne", "tonnes", "metric ton", "metric tons"], "lb")
// temperature (handled in toK/fromK)
def("temp", 0, "°C", ["c", "°c", "celsius", "centigrade", "degc", "degrees c", "degrees celsius"], "°F")
def("temp", 0, "°F", ["f", "°f", "fahrenheit", "degf", "degrees f", "degrees fahrenheit"], "°C")
def("temp", 0, "K", ["k", "kelvin", "kelvins"], "°C")
// volume (l)
def("volume", 0.001, "mL", ["ml", "milliliter", "milliliters", "millilitre", "millilitres"], "fl oz")
def("volume", 1, "L", ["l", "liter", "liters", "litre", "litres"], "gal")
def("volume", 0.00492892159375, "tsp", ["tsp", "teaspoon", "teaspoons"], "mL")
def("volume", 0.01478676478125, "tbsp", ["tbsp", "tablespoon", "tablespoons"], "mL")
def("volume", 0.0295735295625, "fl oz", ["floz", "fl oz", "fluid ounce", "fluid ounces"], "mL")
def("volume", 0.2365882365, "cups", ["cup", "cups"], "mL")
def("volume", 0.473176473, "pt", ["pt", "pint", "pints"], "L")
def("volume", 0.946352946, "qt", ["qt", "quart", "quarts"], "L")
def("volume", 3.785411784, "gal", ["gal", "gallon", "gallons"], "L")
// data (bytes; decimal and binary prefixes, as macOS)
def("data", 1, "bytes", ["b", "byte", "bytes"], "")
def("data", 1e3, "KB", ["kb", "kilobyte", "kilobytes"], "")
def("data", 1e6, "MB", ["mb", "megabyte", "megabytes"], "")
def("data", 1e9, "GB", ["gb", "gigabyte", "gigabytes"], "")
def("data", 1e12, "TB", ["tb", "terabyte", "terabytes"], "")
def("data", 1024, "KiB", ["kib", "kibibyte", "kibibytes"], "")
def("data", 1048576, "MiB", ["mib", "mebibyte", "mebibytes"], "")
def("data", 1073741824, "GiB", ["gib", "gibibyte", "gibibytes"], "")
// time (s)
def("time", 0.001, "ms", ["ms", "millisecond", "milliseconds"], "")
def("time", 1, "s", ["sec", "secs", "second", "seconds"], "")
def("time", 60, "min", ["min", "mins", "minute", "minutes"], "")
def("time", 3600, "h", ["h", "hr", "hrs", "hour", "hours"], "")
def("time", 86400, "days", ["day", "days"], "")
def("time", 604800, "weeks", ["week", "weeks", "wk", "wks"], "")
// speed (m/s)
def("speed", 1, "m/s", ["m/s", "mps", "meters per second", "metres per second"], "km/h")
def("speed", 1000 / 3600, "km/h", ["km/h", "kmh", "kph", "kmph", "kilometers per hour", "kilometres per hour"], "mph")
def("speed", 0.44704, "mph", ["mph", "mi/h", "miles per hour"], "km/h")
def("speed", 0.514444, "kn", ["kn", "knot", "knots"], "km/h")

function unit(s) {
    s = String(s || "").toLowerCase().replace(/\s+/g, " ").trim()
    return U[s] || U[s.replace(/^degrees? /, "")] || U[s.replace(/ /g, "")] || null
}
function toBase(v, u) {
    if (u.dim !== "temp") return v * u.f
    return u.sym === "°C" ? v + 273.15 : u.sym === "°F" ? (v - 32) * 5 / 9 + 273.15 : v
}
function fromBase(v, u) {
    if (u.dim !== "temp") return v / u.f
    return u.sym === "°C" ? v - 273.15 : u.sym === "°F" ? (v - 273.15) * 9 / 5 + 32 : v
}
function fmt(n) {
    var a = Math.abs(n)
    var r = a >= 100 ? Math.round(n * 10) / 10 : a >= 1 ? Math.round(n * 100) / 100 : Number(n.toPrecision(3))
    if (a >= 1e15 || (a < 1e-6 && n !== 0)) return n.toExponential(3)
    var parts = String(r).split(".")
    parts[0] = parts[0].replace(/\B(?=(\d{3})+(?!\d))/g, ",")
    return parts.join(".")
}

// "<number> <unit> [in|to|as|into|= <unit>]"
var RE = /^\s*(-?\d[\d,]*(?:\.\d+)?|-?\.\d+)\s*([a-z°"'\/ ]+?)\s*(?:\s(?:in|to|as|into)\s+|=\s*)([a-z°"'\/ ]+?)\s*$/i
var BARE = /^\s*(-?\d[\d,]*(?:\.\d+)?|-?\.\d+)\s*([a-z°"'\/ ]+?)\s*$/i

function convert(input) {
    var s = String(input)
    var m = RE.exec(s), from, to
    if (m) {
        from = unit(m[2]); to = unit(m[3])
    } else {
        m = BARE.exec(s)
        if (!m) return null
        from = unit(m[2])
        if (!from || from.dim === "data" || from.dim === "time") return null   // a bare "5 min" stays a search
        to = unit(from.other)
        // single letters alone ("5 m", "3 c", "2 g") are too ambiguous for a bare query, except temperatures
        if (m[2].trim().length < 2 && from.dim !== "temp") return null
    }
    if (!from || !to || from.dim !== to.dim || from === to) return null
    var v = parseFloat(m[1].replace(/,/g, ""))
    if (!isFinite(v)) return null
    var out = fromBase(toBase(v, from), to)
    if (!isFinite(out)) return null
    return { value: out, unit: to.sym, from: fmt(v) + " " + from.sym,
             text: fmt(out) + " " + to.sym, detail: "Conversion \u00b7 " + fmt(v) + " " + from.sym + " =" }
}
