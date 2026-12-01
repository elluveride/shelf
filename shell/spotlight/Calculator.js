.pragma library
// Spotlight calculator (IDEA.md 5.4): a strict recursive-descent parser. Never eval().
// Grammar: expr := term (('+'|'-') term)* ; term := power (('*'|'/'|'%') power)* ;
//          power := unary ('^' power)? ; unary := '-' unary | primary ; primary := number | '(' expr ')' | fn '(' expr ')'
// Returns a number, or null when the input isn't a pure arithmetic expression worth showing.

var fns = { sqrt: Math.sqrt, sin: Math.sin, cos: Math.cos, tan: Math.tan, ln: Math.log, log: Math.log10, abs: Math.abs }

function tokenize(s) {
    var t = [], i = 0
    s = s.replace(/×/g, "*").replace(/÷/g, "/").replace(/\s+/g, "")
    while (i < s.length) {
        var c = s[i]
        if (/[0-9.]/.test(c)) {
            var j = i
            while (j < s.length && /[0-9.,]/.test(s[j])) j++
            var num = s.slice(i, j).replace(/,/g, "")
            if ((num.match(/\./g) || []).length > 1) return null
            t.push({ k: "n", v: parseFloat(num) }); i = j; continue
        }
        if (/[a-z]/i.test(c)) {
            var k = i
            while (k < s.length && /[a-z]/i.test(s[k])) k++
            var w = s.slice(i, k).toLowerCase()
            if (w === "pi") t.push({ k: "n", v: Math.PI })
            else if (w === "e") t.push({ k: "n", v: Math.E })
            else if (w === "x") t.push({ k: "op", v: "*" })
            else if (fns[w]) t.push({ k: "fn", v: w })
            else return null
            i = k; continue
        }
        if ("+-*/%^()".indexOf(c) >= 0) { t.push({ k: c === "(" || c === ")" ? c : "op", v: c }); i++; continue }
        return null
    }
    return t
}

function evaluate(input) {
    var toks = tokenize(String(input))
    if (!toks || toks.length < 3) return null           // "42" alone is not a calculation
    if (!toks.some(function (t) { return t.k === "op" || t.k === "fn" })) return null
    var p = 0
    function peek() { return toks[p] }
    function eat(k, v) { var t = toks[p]; if (t && t.k === k && (v === undefined || t.v === v)) { p++; return t } return null }
    function expr() {
        var v = term(); if (v === null) return null
        for (;;) {
            if (eat("op", "+")) { var r = term(); if (r === null) return null; v += r }
            else if (eat("op", "-")) { var r2 = term(); if (r2 === null) return null; v -= r2 }
            else return v
        }
    }
    function term() {
        var v = power(); if (v === null) return null
        for (;;) {
            if (eat("op", "*")) { var r = power(); if (r === null) return null; v *= r }
            else if (eat("op", "/")) { var r2 = power(); if (r2 === null) return null; v /= r2 }
            else if (eat("op", "%")) { var r3 = power(); if (r3 === null) return null; v %= r3 }
            else return v
        }
    }
    function power() {
        var b = unary(); if (b === null) return null
        if (eat("op", "^")) { var e = power(); if (e === null) return null; return Math.pow(b, e) }
        return b
    }
    function unary() {
        if (eat("op", "-")) { var v = unary(); return v === null ? null : -v }
        if (eat("op", "+")) return unary()
        return primary()
    }
    function primary() {
        var t = eat("n"); if (t) return t.v
        var f = eat("fn")
        if (f) { if (!eat("(")) return null; var a = expr(); if (a === null || !eat(")")) return null; return fns[f.v](a) }
        if (eat("(")) { var v = expr(); if (v === null || !eat(")")) return null; return v }
        return null
    }
    var result = expr()
    if (result === null || p !== toks.length || !isFinite(result)) return null
    return result
}

function format(n) {
    if (Math.abs(n) >= 1e15 || (Math.abs(n) < 1e-6 && n !== 0)) return n.toExponential(6)
    var r = Math.round(n * 1e10) / 1e10
    return r.toLocaleString(Qt.locale("en_US"), "f", r % 1 === 0 ? 0 : Math.min(10, (String(r).split(".")[1] || "").length))
}
