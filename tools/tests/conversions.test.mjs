// Unit tests for shell/spotlight/Conversions.js, run with Node (strips the QML pragma).
// node tools/tests/conversions.test.mjs
import { readFileSync } from "node:fs";
import { fileURLToPath } from "node:url";
import assert from "node:assert/strict";

const src = readFileSync(fileURLToPath(new URL("../../shell/spotlight/Conversions.js", import.meta.url)), "utf8")
  .replace(".pragma library", "");
const { convert } = new Function(src + "\nreturn { convert };")();

const near = (q, want, unit) => {
  const r = convert(q);
  assert.ok(r, `${q} should convert`);
  assert.ok(Math.abs(r.value - want) < Math.max(1e-6, Math.abs(want) * 1e-6), `${q} => ${r.value}, want ${want}`);
  if (unit) assert.equal(r.unit, unit, `${q} unit`);
  return r;
};
const cases = [
  ["5 km in miles", 3.1068559611866697, "mi"], ["5km to mi", 3.1068559611866697, "mi"], ["10 miles in km", 16.09344, "km"],
  ["72 f to c", 22.22222222222222, "°C"], ["72°F in celsius", 22.22222222222222, "°C"], ["100 c to f", 212, "°F"],
  ["0 c in k", 273.15, "K"], ["3 cups in ml", 709.7647095, "mL"], ["1.5 GB in MB", 1500, "MB"], ["1 GiB in MB", 1073.741824, "MB"],
  ["2 hours in minutes", 120, "min"], ["60 mph in km/h", 96.56064, "km/h"], ["1,000 g in kg", 1, "kg"], ["6 ft in cm", 182.88, "cm"],
  ["12 inches in feet", 1, "ft"], ["5 lbs to kg", 2.26796185, "kg"], ["2 tbsp in tsp", 6, "tsp"], ["1 gallon = liters", 3.785411784, "L"],
  // bare queries go to the counterpart system
  ["5 km", 3.1068559611866697, "mi"], ["70 kg", 154.32358352941432, "lb"], ["30 c", 86, "°F"], ["98.6 f", 37, "°C"],
];
for (const [q, want, unit] of cases) near(q, want, unit);
assert.equal(convert("5 km in miles").text, "3.11 mi");
assert.equal(convert("5 km in miles").detail, "Conversion · 5 km =");
assert.equal(convert("1000 km in m").text, "1,000,000 m");
const no = ["firefox", "5", "5 km in kg", "km in mi", "5 apples", "5 m", "5 min", "2 gb", "12*7+3", "zen", "hermes desktop", "5 c in"];
for (const q of no) assert.equal(convert(q), null, `${q} should not be a conversion`);
console.log(`conversions: ${cases.length + 3 + no.length} assertions passed`);
