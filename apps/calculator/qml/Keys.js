.pragma library
// The keypads. g: the key ("del" Delete / AC, "neg" +/-, "+-*/=" drawn, the engines' own names otherwise), k: kind
// (0 digit, 1 function, 2 operator, 3 the darker keys on the left), w: how many columns it takes, g2/t2: with 2nd on.
// t: what it says, as rich text, where that isn't g.

const basic = [
    [{ g: "del", k: 1 }, { g: "C", k: 1 }, { g: "%", k: 1 }, { g: "/", k: 2 }],
    [{ g: "7" }, { g: "8" }, { g: "9" }, { g: "*", k: 2 }],
    [{ g: "4" }, { g: "5" }, { g: "6" }, { g: "-", k: 2 }],
    [{ g: "1" }, { g: "2" }, { g: "3" }, { g: "+", k: 2 }],
    [{ g: "neg" }, { g: "0" }, { g: "." }, { g: "=", k: 2 }]]

const left = [
    [{ g: "(" }, { g: ")" }, { g: "mc" }, { g: "m+" }, { g: "m-", t: "m\u2212" }, { g: "mr" }],
    [{ g: "2nd", t: "2<sup>nd</sup>" }, { g: "sq", t: "x<sup>2</sup>" }, { g: "cube", t: "x<sup>3</sup>" }, { g: "^", t: "x<sup>y</sup>" },
     { g: "exp", t: "e<sup>x</sup>", g2: "ypow", t2: "y<sup>x</sup>" }, { g: "exp10", t: "10<sup>x</sup>", g2: "exp2", t2: "2<sup>x</sup>" }],
    [{ g: "inv", t: "1/x" }, { g: "sqrt", t: "\u00b2\u221ax" }, { g: "cbrt", t: "\u00b3\u221ax" }, { g: "root", t: "<sup>y</sup>\u221ax" },
     { g: "ln", g2: "logy", t2: "log<sub>y</sub>" }, { g: "log10", t: "log<sub>10</sub>", g2: "log2", t2: "log<sub>2</sub>" }],
    [{ g: "fact", t: "x!" }, { g: "sin", g2: "asin", t2: "sin<sup>\u22121</sup>" }, { g: "cos", g2: "acos", t2: "cos<sup>\u22121</sup>" },
     { g: "tan", g2: "atan", t2: "tan<sup>\u22121</sup>" }, { g: "e", t: "<i>e</i>" }, { g: "ee", t: "EE" }],
    [{ g: "angle" }, { g: "sinh", g2: "asinh", t2: "sinh<sup>\u22121</sup>" }, { g: "cosh", g2: "acosh", t2: "cosh<sup>\u22121</sup>" },
     { g: "tanh", g2: "atanh", t2: "tanh<sup>\u22121</sup>" }, { g: "pi", t: "\u03c0" }, { g: "rand", t: "Rand" }]]

const scientific = basic.map((row, i) => left[i].map((k) => Object.assign({ k: 3 }, k)).concat(row))

const programmer = [
    [{ g: "and", k: 3, t: "AND" }, { g: "or", k: 3, t: "OR" }, { g: "D" }, { g: "E" }, { g: "F" }, { g: "del", k: 1 }, { g: "clear", k: 1, t: "C" }],
    [{ g: "nor", k: 3, t: "NOR" }, { g: "xor", k: 3, t: "XOR" }, { g: "A" }, { g: "B" }, { g: "C" }, { g: "rol", k: 3, t: "RoL" }, { g: "ror", k: 3, t: "RoR" }],
    [{ g: "shl1", k: 3, t: "&lt;&lt;" }, { g: "shr1", k: 3, t: "&gt;&gt;" }, { g: "7" }, { g: "8" }, { g: "9" }, { g: "twos", k: 3, t: "2\u2019s" }, { g: "ones", k: 3, t: "1\u2019s" }],
    [{ g: "shl", k: 3, t: "X&lt;&lt;Y" }, { g: "shr", k: 3, t: "X&gt;&gt;Y" }, { g: "4" }, { g: "5" }, { g: "6" }, { g: "/", k: 2 }, { g: "-", k: 2 }],
    [{ g: "byteflip", k: 3, w: 2, t: "byte flip" }, { g: "1" }, { g: "2" }, { g: "3" }, { g: "*", k: 2 }, { g: "+", k: 2 }],
    [{ g: "wordflip", k: 3, w: 2, t: "word flip" }, { g: "FF" }, { g: "0" }, { g: "00" }, { g: "=", k: 2, w: 2 }]]

// one list, every key with its place in the grid
function placed(rows) {
    const out = []
    rows.forEach((row, r) => {
        let c = 0
        for (const k of row) {
            out.push({ g: k.g, k: k.k || 0, w: k.w || 1, t: k.t || "", g2: k.g2 || k.g, t2: k.g2 ? k.t2 : k.t || "", r: r, c: c })
            c += k.w || 1
        }
    })
    return out
}
var pads = { basic: placed(basic), scientific: placed(scientific), programmer: placed(programmer) }

// what the keyboard types beyond digits, + - * / = % and .
var typed = {
    scientific: { "(": "(", ")": ")", "^": "^", "!": "fact", "e": "ee", "E": "ee", "p": "pi", "\u03c0": "pi", "s": "sin", "o": "cos", "t": "tan", "l": "ln", "r": "sqrt", "\u221a": "sqrt" },
    programmer: { "&": "and", "|": "or", "^": "xor", "<": "shl", ">": "shr", "~": "ones" }
}
