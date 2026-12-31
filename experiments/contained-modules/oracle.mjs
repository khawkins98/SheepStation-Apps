// Runs every case in a real WebAssembly engine and compares it with cases.txt.
// usage: node oracle.mjs cases.txt cases.wasm   (bun and deno also work)
import { readFileSync } from "node:fs";
const [table, wasm] = process.argv.slice(2);
const module = new WebAssembly.Module(readFileSync(wasm));

// Engines word their errors differently. Node and Bun merge a null entry with a wrong type, and V8 merges NaN with overflow.
const reasons = [
  [/table index is out of bounds|out of bounds call_indirect/i, ["tableoob"]],
  [/null function or function signature/i, ["nullfunc", "signature"]],
  [/^null function$/i, ["nullfunc"]],
  [/^function signature mismatch$/i, ["signature"]],
  [/null table entry|signature that does not match/i, ["nullfunc", "signature"]],
  [/memory access|memory.*out of bounds|out of bounds memory/i, ["oob"]],
  [/float unrepresentable|out of bounds trunc/i, ["overflow", "badconv"]],
  [/(divide|division|remainder) by zero/i, ["div0"]],
  [/result unrepresentable|integer overflow|signed division overflow/i, ["overflow"]],
  [/unreachable/i, ["unreachable"]],
];
function classify(error) {
  if (error instanceof RangeError || /call stack/i.test(error.message)) return ["stack"];
  if (!(error instanceof WebAssembly.RuntimeError)) throw error;
  const hit = reasons.find(([pattern]) => pattern.test(error.message));
  return hit ? hit[1] : [`unknown: ${error.message}`];
}

let failed = 0, count = 0;
for (const line of readFileSync(table, "utf8").split("\n")) {
  const fields = line.split("#")[0].trim().split(/\s+/);
  if (fields.length < 5) continue;
  const [name, entry, a, b, expected] = fields;
  const { exports } = new WebAssembly.Instance(module, { env: { ask: (v) => v * 2 } });
  let got;
  try {
    got = ["=" + (exports[entry](Number(a) | 0, Number(b) | 0) >>> 0)];
  } catch (error) {
    got = classify(error);
  }
  const want = expected[0] === "=" ? "=" + (Number(expected.slice(1)) >>> 0) : expected;
  count++;
  if (!got.includes(want)) {
    failed++;
    console.log(`FAIL ${name} expected=${want} engine=${got.join("|")}`);
  }
}
console.log(`ORACLE cases=${count} failed=${failed}`);
process.exit(failed ? 1 : 0);
