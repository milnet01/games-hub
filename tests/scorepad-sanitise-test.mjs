// What the score book does with a shared room's data before it trusts it
// (GHUB-0267). Anybody who guesses a room code can write anything there, so
// sanitise() in scorepad/index.html must turn ANY value into a book rather
// than throw: a throw inside the database listener froze every watcher.
//
//     node tests/scorepad-sanitise-test.mjs
//
// The functions are read out of the page itself, so there is no copy here to
// drift. Exit status is 0 only when every check passes.

import { readFileSync } from "node:fs";
import { fileURLToPath } from "node:url";
import vm from "node:vm";

const page = readFileSync(fileURLToPath(new URL("../scorepad/index.html", import.meta.url)), "utf8");
const lines = page.split("\n");

// A top-level declaration: one line ending in ";", or every line up to the
// next one that starts with "}" at the left margin.
function declaration(name, required = true) {
  const start = lines.findIndex((l) => new RegExp(`^(const|function) ${name}\\b`).test(l));
  if (start < 0) {
    if (required) throw new Error(`scorepad/index.html: no top-level ${name}`);
    return "";
  }
  if (lines[start].trimEnd().endsWith(";")) return lines[start];
  const end = lines.findIndex((l, i) => i > start && /^}/.test(l));
  return lines.slice(start, end + 1).join("\n");
}

const source = ["DEFAULT_TARGET", "blank", "asList", "cleanHand", "cleanHands", "sanitise"]
  .map((n) => declaration(n, n !== "asList"))
  .join("\n") + "\nthis.sanitise = sanitise;";
const sandbox = {};
vm.runInNewContext(source, sandbox);
const { sanitise } = sandbox;

let failed = 0;
function check(ok, what) {
  console.log(`${ok ? "PASS" : "FAIL"}  ${what}`);
  if (!ok) failed++;
}
function attempt(value) {
  try { return sanitise(value); } catch (e) { return { threw: String(e) }; }
}

const normal = attempt({ players: ["A", "B", "C", "D"], hands: [{ a: 120, b: 40 }],
                         history: [{ hands: [{ a: 5 }] }] });
check(normal.hands?.length === 1 && normal.hands[0].a === 120 && normal.history?.[0]?.hands?.length === 1,
      "a well-formed book comes through");

for (const [what, value] of [["a number", 5], ["a string", "x"], ["true", true]]) {
  const b = attempt({ hands: value });
  check(Array.isArray(b.hands) && b.hands.length === 0, `hands as ${what} becomes no hands`);
  const h = attempt({ history: value });
  check(Array.isArray(h.history) && h.history.length === 0, `history as ${what} becomes no history`);
  const g = attempt({ history: [{ hands: value }] });
  check(Array.isArray(g.history?.[0]?.hands) && g.history[0].hands.length === 0,
        `a past game's hands as ${what} become no hands`);
}

// The database hands back a list with gaps as an object keyed by index.
const sparse = attempt({ hands: { "10": { a: 3 }, "2": { a: 2 }, "0": { a: 1 } } });
check(sparse.hands?.map?.((h) => h.a).join() === "1,2,3", "hands keyed by index come back in number order");
const sparseGame = attempt({ history: { "0": { hands: { "1": { b: 9 } } } } });
check(sparseGame.history?.[0]?.hands?.[0]?.b === 9, "so do past games and their hands");

const junk = attempt({ hands: [5, "x", null, [], { a: 7 }], history: [3, "y", { hands: [] }] });
check(junk.hands?.length === 1 && junk.hands[0].a === 7, "a hand that is not an object is dropped");
check(junk.history?.length === 1, "a past game that is not an object is dropped");

console.log(failed ? `${failed} FAILED` : "All scorepad sanitise checks passed.");
process.exit(failed ? 1 : 0);
