// The score book's database rules against what the app writes (GHUB-0266).
//
//     node tests/scorepad-rules-test.mjs
//
// Reads the rules out of scorepad/README.md, which is what gets pasted into
// the Firebase console, and applies their .write and .validate rules to
// writes the way the Realtime Database does: every node written is checked
// against the rule at its path, a $name rule matches any key no named rule
// does, and a key with no rule at all passes unchecked. Rule expressions are
// close enough to JavaScript to run as JavaScript here. It is a model of the
// database, not the database: the console's Rules Playground is the judge,
// and this is what notices when the app and the rules drift apart.

import { readFileSync } from "node:fs";
import { fileURLToPath } from "node:url";

// A Windows checkout may carry CR LF line ends; the block match wants LF.
const readme = readFileSync(fileURLToPath(new URL("../scorepad/README.md", import.meta.url)), "utf8")
  .replace(/\r\n/g, "\n");
const block = readme.match(/```json\n(\{\s*"rules"[\s\S]*?)\n```/);
if (!block) {
  console.log("FAIL  scorepad/README.md has no json block holding the rules");
  process.exit(1);
}
const rules = JSON.parse(block[1]).rules;

// The database keeps no nulls and no empty lists, and keeps a list as an
// object keyed by index.
function stored(value) {
  if (value === null || value === undefined) return undefined;
  if (typeof value !== "object") return value;
  const out = {};
  for (const [k, v] of Object.entries(value)) {
    const s = stored(v);
    if (s !== undefined) out[k] = s;
  }
  return Object.keys(out).length ? out : undefined;
}

function snapshot(value) {
  return {
    exists: () => value !== undefined,
    val: () => value,
    isString: () => typeof value === "string",
    isNumber: () => typeof value === "number",
    isBoolean: () => typeof value === "boolean",
    hasChildren: (keys) => value !== null && typeof value === "object"
      && (keys === undefined ? Object.keys(value).length > 0 : keys.every((k) => k in value)),
    child: (k) => snapshot(value && typeof value === "object" ? value[k] : undefined),
  };
}

function key(name) {
  return Object.assign(new String(name), { matches: (re) => re.test(name) });
}

function allows(expression, data, vars) {
  const names = Object.keys(vars);
  return Boolean(new Function("newData", ...names, `return (${expression});`)(
    snapshot(data), ...names.map((n) => key(vars[n]))));
}

// Every node under `rule` that `data` writes, checked.
function valid(rule, data, vars) {
  if (rule === undefined) return true;
  if (".validate" in rule && !allows(String(rule[".validate"]), data, vars)) return false;
  if (data === null || typeof data !== "object") return true;
  const wild = Object.keys(rule).find((k) => k.startsWith("$"));
  for (const [k, v] of Object.entries(data)) {
    if (k in rule) {
      if (!valid(rule[k], v, vars)) return false;
    } else if (wild) {
      if (!valid(rule[wild], v, { ...vars, [wild]: k })) return false;
    }
  }
  return true;
}

// A write of `value` to rooms/<code>, as the app's pushBook() makes it.
function roomWrite(code, value) {
  const room = rules.rooms.$code;
  const data = stored(value);
  const vars = { $code: code };
  return allows(String(room[".write"] ?? false), data, vars) && valid(room, data, vars);
}

let failed = 0;
function check(ok, what) {
  console.log(`${ok ? "PASS" : "FAIL"}  ${what}`);
  if (!ok) failed++;
}

const hand = { a: 120, b: -40, outSeat: 2, outBonus: 100, cutTeam: null };
const book = {
  players: ["AS", "BJ", "C", ""], firstDealer: 1, target: 5000, started: true,
  hands: [hand, { a: 0, b: 300, outSeat: null, outBonus: 0, cutTeam: 1 }],
  history: [{ finishedAt: 1764800000000, players: ["AS", "BJ", "C", "D"], target: 5000,
              hands: [hand] }],
};
const push = (b, extra = {}) => ({ book: b, scorerId: "k3j9x0q1m2a8lz1y2b3", scorerName: "ASBJC",
                                   updatedAt: 1764800000000, ...extra });

check(roomWrite("ABCD", push(book)), "a book the app writes is accepted");
check(roomWrite("ABCD", push({ players: ["", "", "", ""], firstDealer: 0, target: 5000,
                               hands: [], started: false, history: [] })),
      "so is a fresh book with nothing played");
check(!roomWrite("ABC", push(book)), "a code that is not four letters is refused");
check(!roomWrite("ABCD", { scorerId: "x" }), "a room with no book is refused");

check(!roomWrite("ABCD", push({ hands: { 100000: { a: "x" } } })),
      "a hand at a far index with a text score is refused");
check(!roomWrite("ABCD", push({ ...book, hands: [{ a: "lots" }] })), "a score that is not a number is refused");
check(!roomWrite("ABCD", push({ ...book, hands: [{ a: 1, note: "x" }] })), "an unknown field in a hand is refused");
check(!roomWrite("ABCD", push({ ...book, players: ["x".repeat(5000), "", "", ""] })),
      "a player name past four letters is refused");
check(!roomWrite("ABCD", push({ ...book, players: { 9: "AS" } })), "a fifth seat is refused");
check(!roomWrite("ABCD", push({ ...book, junk: "x".repeat(5000) })), "an unknown field in the book is refused");
check(!roomWrite("ABCD", push(book, { junk: 1 })), "an unknown field in the room is refused");
check(!roomWrite("ABCD", push(book, { scorerName: "x".repeat(1000) })), "an overlong scorer name is refused");
check(!roomWrite("ABCD", push(book, { scorerId: "x".repeat(1000) })), "an overlong scorer id is refused");
check(!roomWrite("ABCD", push({ ...book, history: [{ ...book.history[0], hands: { 5000: hand } }] })),
      "a past game's hand at a far index is refused");
check(!roomWrite("ABCD", push("a book that is text")), "a book that is not an object is refused");
check(!roomWrite("ABCD", push({ ...book, hands: [7] })), "a hand that is not an object is refused");
check(!roomWrite("ABCD", push({ ...book, history: ["x"] })), "a past game that is not an object is refused");
check(!roomWrite("ABCD", push({ ...book, players: "x".repeat(5000) })), "a player list that is text is refused");
check(!roomWrite("ABCD", push({ ...book, hands: "x".repeat(5000) })), "a hand list that is text is refused");
check(!roomWrite("ABCD", push({ ...book, history: "x".repeat(5000) })), "a history that is text is refused");
check(!roomWrite("ABCD", push({ ...book, history: [{ ...book.history[0], players: "x" }] })),
      "a past game's player list that is text is refused");
check(!roomWrite("ABCD", push({ ...book, history: [{ ...book.history[0], hands: "x" }] })),
      "a past game's hand list that is text is refused");

// GHUB-0273: a room that has not been written for about thirty days cannot be
// read; a room that does not exist yet can be (the scorer looks before it claims a code).
{
  const readRule = String(rules.rooms.$code[".read"]);
  const day = 86400000, now = 1800000000000;
  const canRead = (stored, code = "ABCD") => {
    const data = snapshot(stored);
    return Boolean(new Function("data", "now", "$code", `return (${readRule});`)(data, now, key(code)));
  };
  check(canRead({ updatedAt: now - 2 * day, book: {} }), "a room written two days ago can be read");
  check(canRead({ updatedAt: now - 29 * day, book: {} }), "a room written 29 days ago can still be read");
  check(!canRead({ updatedAt: now - 31 * day, book: {} }), "a room not written for 31 days has expired and cannot be read");
  check(canRead(undefined), "a room that does not exist yet can be read, so a new share can look first");
  check(!canRead({ updatedAt: now, book: {} }, "ABC"), "a code that is not four letters is still refused");
}

console.log(failed ? `${failed} FAILED` : "All scorepad rules checks passed.");
process.exit(failed ? 1 : 0);
