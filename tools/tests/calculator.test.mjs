// Unit tests for shell/spotlight/Calculator.js, run with Node (strips the QML pragma, stubs Qt.locale).
// node tools/tests/calculator.test.mjs
import { readFileSync } from "node:fs";
import { fileURLToPath } from "node:url";
import assert from "node:assert/strict";

const src = readFileSync(fileURLToPath(new URL("../../shell/spotlight/Calculator.js", import.meta.url)), "utf8")
  .replace(".pragma library", "");
const Qt = { locale: () => null };
const mod = new Function("Qt", src + "\nreturn { evaluate, format };")(Qt);

const cases = [
  ["2+2", 4], ["2 + 3 * 4", 14], ["(2+3)*4", 20], ["2^3^2", 512], ["-3^2", 9 /* unary binds tighter, like Spotlight */],
  ["10 / 4", 2.5], ["7 % 4", 3], ["sqrt(16)+1", 5], ["2x3", 6], ["1,000*2", 2000], ["3×4÷2", 6], ["pi*2", Math.PI * 2],
];
for (const [q, want] of cases) assert.ok(Math.abs(mod.evaluate(q) - want) < 1e-9, `${q} => ${mod.evaluate(q)}, want ${want}`);
for (const q of ["42", "firefox", "2+", "(2", "1..2+3", "alert(1)+1", "", "2+2)", "1/0"])
  assert.equal(mod.evaluate(q), null, `${q} should not be a calculation`);
console.log(`calculator: ${cases.length + 9} assertions passed`);
