// The score book's own logic, run against the page's own code (GHUB-0324 on).
// Joining a table, being replaced as scorer, a reload, the setup screen, the
// Players record: what each does to this phone's book.
//
//     node tests/scorepad-book-test.mjs
//
// As in scorepad-sanitise-test.mjs, the functions are read out of
// scorepad/index.html, so there is no copy here to drift. Each scenario runs in
// a fresh context holding only the functions it names, with stand-ins for the
// browser (storage, confirm, the screen) and the database. Exit status is 0
// only when every check passes.

import { readFileSync } from "node:fs";
import { fileURLToPath } from "node:url";
import vm from "node:vm";

const read = (p) => readFileSync(fileURLToPath(new URL(p, import.meta.url)), "utf8").replace(/\r\n/g, "\n");
const lines = read("../scorepad/index.html").split("\n");

// A top-level declaration: one line ending in ";", or every line up to the
// next one that starts with "}" or "]" at the left margin. A name the page does not
// have yet loads as nothing, so a check on it fails rather than the file.
function declaration(name) {
  const start = lines.findIndex((l) => new RegExp(`^(const|function|async function) ${name}\\b`).test(l));
  if (start < 0) return "";
  if (lines[start].trimEnd().endsWith(";")) return lines[start];
  const end = lines.findIndex((l, i) => i > start && /^[}\]]/.test(l));
  return lines.slice(start, end + 1).join("\n");
}

const BASE = ["writeBook", "load", "storageChanged", "KEY", "DEFAULT_TARGET", "blank", "asList", "cleanHand", "cleanHands", "sanitise", "canEdit"];

// Storage as a phone keeps it; broken = true makes every write throw, as
// private mode or a full phone does.
function storage(broken = false) {
  const m = new Map();
  return {
    m,
    getItem: (k) => (m.has(k) ? m.get(k) : null),
    setItem: (k, v) => { if (broken) throw new Error("QuotaExceededError"); m.set(k, String(v)); },
    removeItem: (k) => { m.delete(k); }
  };
}

// The page's state variables are declared here as plain globals, so the test
// can set them up and read them back; every function named is the page's own.
function page(names, stubs = {}) {
  const sandbox = Object.assign({
    S: null, room: null, view: "game", sync: "off", gotBook: false, scorerHere: "", heardAt: 0, firstValue: false, storageBroken: false,
    shareTry: 0, connected: false, readFailed: false, joinError: "", emptyRoom: false, sheet: { close() {} }, alert() {}, deviceId: "", aside: null, pushTimer: 0, unlisten: null, fb: null, db: null, scale: 1,
    localStorage: storage(), confirm: () => true, Date, Math, JSON,
    setTimeout: () => 0, clearTimeout: () => {},
    rendered: 0, pushed: 0
  }, stubs);
  const own = [...BASE, ...names].map(declaration).join("\n");
  vm.createContext(sandbox);
  vm.runInContext(own, sandbox);
  for (const [k, v] of Object.entries(stubs)) sandbox[k] = v;   // a stub beats the page's
  if (!names.includes("render") && !("render" in stubs)) sandbox.render = () => { sandbox.rendered++; };
  if (sandbox.S === null) vm.runInContext("S = blank();", sandbox);
  sandbox.get = (expr) => vm.runInContext(expr, sandbox);
  return sandbox;
}

let failed = 0;
function check(ok, what) {
  console.log(`${ok ? "PASS" : "FAIL"}  ${what}`);
  if (!ok) failed++;
}
function attempt(fn) {
  try { return fn(); } catch (e) { return { threw: String(e) }; }
}
const aGame = (a) => ({ finishedAt: 1000 + a, players: ["A", "B", "C", "D"], target: 5000,
                        hands: [{ a, b: 10, outSeat: null, outBonus: 0, cutTeam: null }] });

// ---- GHUB-0324: joining a table puts this phone's own book aside, and
// stopping brings it back. Before, the first value from the room replaced the
// whole book, past games included, and nothing could bring them back.
{
  const names = ["fileCurrentGame", "saveLocal", "save", "onRoom", "joinRoom", "stopSharing",
                 "ASIDE", "asideBooks", "keepAside", "sameBook", "putAside", "restoreAside"];
  const p = page(names, { connect: async () => true, listen() {}, pushBook() {},
                          myId: () => "me", db: {} });
  p.S.history = [aGame(400)];
  p.S.hands = [{ a: 70, b: 30, outSeat: null, outBonus: 0, cutTeam: null }];
  p.S.started = true;
  await p.joinRoom("bcdf");
  attempt(() => p.onRoom({ scorerId: "them", book: { players: ["W", "X", "Y", "Z"], started: true,
                                                      hands: [{ a: 5, b: 5 }], history: [aGame(900)] } }));
  check(p.S.players[0] === "W" && p.S.history.length === 1,
        "a watcher shows the table's book while it follows");
  p.confirm = () => true;
  attempt(() => p.stopSharing());
  check(p.S.history.map((g) => g.hands[0].a).join() === "400,70",
        "stopping and putting it back returns this phone's own past games and the game it was playing");
  check(p.room === null, "and the phone is no longer following");

  // Cancel keeps the table's copy, and the own book is still there to put back.
  const q = page(names, { connect: async () => true, listen() {}, pushBook() {},
                          myId: () => "me", db: {} });
  q.S.history = [aGame(400)]; q.S.started = true;
  await q.joinRoom("BCDF");
  attempt(() => q.onRoom({ scorerId: "them", book: { players: ["W", "X", "Y", "Z"], started: true,
                                                      hands: [{ a: 5, b: 5 }] } }));
  q.confirm = () => false;
  attempt(() => q.stopSharing());
  check(q.S.players[0] === "W", "Cancel keeps the table's copy on screen");
  const kept = attempt(() => q.asideBooks());
  check(Array.isArray(kept) && kept.length === 1 && kept[0].history[0].hands[0].a === 400,
        "and this phone's own book stays put aside");
  attempt(() => q.restoreAside());
  check(q.S.history.length === 1 && q.S.history[0].hands[0].a === 400,
        "putting it back later brings the own book back");
  const swapped = attempt(() => q.asideBooks());
  check(Array.isArray(swapped) && swapped.length === 1 && swapped[0].players[0] === "W",
        "and the book it replaced is put aside in its place, not thrown away");
  check(JSON.parse(q.localStorage.getItem(q.get("ASIDE")) || "[]").length === 1,
        "what is put aside is kept in storage, so it survives a reload");

  // Stopping before the table's book arrives: the book on screen is still the
  // phone's own, so it stays, with no question asked and nothing left aside.
  const w = page(names, { connect: async () => true, listen() {}, pushBook() {},
                          myId: () => "me", db: {}, confirm: () => { throw new Error("asked"); } });
  w.S.history = [aGame(400)]; w.S.started = true;
  await w.joinRoom("BCDF");
  attempt(() => w.stopSharing());
  check(w.S.history.length === 1 && attempt(() => w.asideBooks().length) === 0,
        "stopping before the table's book arrives keeps the own book and asks nothing");

  // A phone with nothing of its own puts nothing aside.
  const r = page(names, { connect: async () => true, listen() {}, pushBook() {},
                          myId: () => "me", db: {} });
  await r.joinRoom("BCDF");
  check(attempt(() => r.asideBooks().length) === 0, "a blank book is not put aside");
}

// ---- GHUB-0325: a scorer that is replaced puts its own book aside before
// taking the new scorer's, and taking over asks first. Before, the replaced
// scorer's book, maybe the only full copy, was overwritten with no copy kept.
{
  const names = ["fileCurrentGame", "saveLocal", "save", "onRoom", "stopSharing", "takeOverScoring",
                 "ASIDE", "asideBooks", "keepAside", "sameBook", "putAside", "restoreAside"];
  const p = page(names, { pushBook() {}, myId: () => "me", db: {}, room: { code: "BCDF", scorer: true }, heardAt: 0 });
  p.S.started = true;
  p.S.hands = [70, 80, 90].map((a) => ({ a, b: 0, outSeat: null, outBonus: 0, cutTeam: null }));
  attempt(() => p.onRoom({ scorerId: "stranger", book: { players: ["W", "X", "Y", "Z"], started: true } }));
  check(p.room.scorer === false && p.S.hands.length === 0, "a scorer replaced by another phone follows its book");
  p.confirm = () => true;
  attempt(() => p.stopSharing());
  check(p.S.hands.map((h) => h.a).join() === "70,80,90",
        "and still holds its own three hands, to put back when it stops sharing");

  const t = page(names, { pushBook() {}, myId: () => "me", db: {}, room: { code: "BCDF", scorer: false }, heardAt: 0 });
  let asked = "";
  t.confirm = (q) => { asked = q; return false; };
  attempt(() => t.takeOverScoring());
  check(asked !== "" && t.room.scorer === false, "Take over scoring asks first, and Cancel changes nothing");
  t.confirm = () => true;
  attempt(() => t.takeOverScoring());
  check(t.room.scorer === true, "and yes takes over");
}

// ---- GHUB-0326: while the scorer is on Players & settings, a watcher sees
// the board and a note, never the setup screen it cannot use.
{
  const screens = { waitingView: () => "WAIT", setupView: () => "SETUP", dashboardView: () => "PAST",
                    wireSetup() {}, wireGame() {}, wireDashboard() {} };
  const app = { innerHTML: "" };
  const doc = { documentElement: { style: { setProperty() {} } }, getElementById: () => null };
  const w = page(["render"], { ...screens, gameView: () => "GAME", app, document: doc,
                               room: { code: "BCDF", scorer: false }, gotBook: true });
  w.S.started = false;
  attempt(() => w.render());
  check(app.innerHTML === "GAME", "a watcher whose scorer is changing the players sees the board");
  const s = page(["render"], { ...screens, gameView: () => "GAME", app, document: doc,
                               room: { code: "BCDF", scorer: true } });
  s.S.started = false;
  attempt(() => s.render());
  check(app.innerHTML === "SETUP", "the scorer still gets the setup screen");

  const view = ["OPENING_BANDS", "EXACT_CUT_BONUS", "openingFor", "esc", "teamOfSeat", "seatsOf", "cleanName", "nameOf",
                "teamName", "dealerOf", "handPoints", "totalsAfter", "totals", "winner", "gameView",
                "ASIDE", "asideBooks", "sharePanel", "asidePanel", "storageNote"];
  const g = page(view, { room: { code: "BCDF", scorer: false }, gotBook: true });
  g.S.started = false;
  const html = String(attempt(() => g.gameView()));
  check(/changing the players/.test(html), "and is told the scorer is changing the players");
  g.S.started = true;
  check(!/changing the players/.test(String(attempt(() => g.gameView()))), "a note that goes once the game starts");
}

// ---- GHUB-0327: a scorer that reloads re-sends its book when the table's
// copy differs, so a hand saved just before the page closed reaches the table.
{
  const names = ["saveLocal", "save", "onRoom", "listen", "ASIDE", "asideBooks", "keepAside", "sameBook", "putAside"];
  let heard = null;
  const fb = { ref: () => ({}), onValue: (r, cb) => { heard = cb; return () => {}; } };
  const p = page(names, { myId: () => "me", fb, db: {}, room: { code: "BCDF", scorer: true }, firstValue: false });
  p.pushBook = () => { p.pushed++; };
  p.S.started = true;
  p.S.hands = [{ a: 70, b: 30, outSeat: null, outBonus: 0, cutTeam: null }];
  attempt(() => p.listen());
  const older = { scorerId: "me", book: { players: ["", "", "", ""], started: true } };
  attempt(() => heard({ val: () => older }));
  check(p.pushed === 1, "the first value after a reload, older than this phone's book, is answered with the book");
  attempt(() => heard({ val: () => older }));
  check(p.pushed === 1, "only the first value: later ones are the echo of its own writes");

  const q = page(names, { myId: () => "me", fb, db: {}, room: { code: "BCDF", scorer: true }, firstValue: false });
  q.pushBook = () => { q.pushed++; };
  q.S.started = true;
  attempt(() => q.listen());
  attempt(() => heard({ val: () => ({ scorerId: "me", book: JSON.parse(JSON.stringify(q.S)) }) }));
  check(q.pushed === 0, "a table already in step is not written again");
}

// ---- GHUB-0328: an initial typed with a space, or in lower case, is the
// same person in the Players record, in games already filed too.
{
  const rec = ["EXACT_CUT_BONUS", "teamOfSeat", "handPoints", "totalsOfGame", "sideOf", "sideName",
               "gameUnfinished", "winnerOfGame", "cleanName", "nameOf", "theRecord"];
  const p = page(rec);
  p.S.history = [aGame(100), aGame(200)];
  p.S.history[0].players = ["A ", " b", "C", "D"];
  const r = attempt(() => p.theRecord());
  check(r.table?.length === 4, "'A ' and 'A', ' b' and 'B' are one person each in the Players record");
  check(r.table?.find?.((e) => e.name === "A")?.played === 2, "and A has played both games");
  check(attempt(() => p.get("sideName(S.history[0], 0)")) === "A + C", "a side's names are shown trimmed");
  p.S.players = [" x", "", "  ", "Y"];
  check([0, 1, 2, 3].map((i) => attempt(() => p.get(`nameOf(${i})`))).join() === "X,?,?,Y",
        "the game in play reads the same way, blanks as ?");
}

// ---- GHUB-0329: four small fixes from the December review.
{
  // scorepad-09: the service worker clears only its own old caches. A GitHub
  // Pages origin is shared by every project site on it.
  const listeners = {};
  const deleted = [];
  const sw = { self: { addEventListener: (k, f) => { listeners[k] = f; }, location: { origin: "https://x.github.io" },
                       skipWaiting() {}, clients: { claim: () => Promise.resolve() } },
               caches: { keys: async () => ["other-site", "canasta-scorebook-v1", "CURRENT"],
                         delete: async (k) => { deleted.push(k); return true; } },
               URL };
  vm.createContext(sw);
  vm.runInContext(read("../scorepad/sw.js").replace(/^const CACHE = .*$/m, 'const CACHE = "CURRENT";'), sw);
  let waited = null;
  listeners.activate?.({ waitUntil: (p) => { waited = p; } });
  await waited;
  check(deleted.join() === "canasta-scorebook-v1", "the service worker deletes its own old cache and nothing else on the site");

  // scorepad-10: two phones with storage blocked get two ids.
  const one = page(["myId"], { localStorage: storage(true) });
  const two = page(["myId"], { localStorage: storage(true) });
  const a = attempt(() => one.myId()), b = attempt(() => two.myId());
  check(typeof a === "string" && a !== b, "two phones with blocked storage are told apart");
  check(attempt(() => one.myId()) === a, "and each keeps its id for as long as the page is open");

  // scorepad-11: a phone that cannot save says so on the game screen.
  const view = ["OPENING_BANDS", "EXACT_CUT_BONUS", "openingFor", "esc", "teamOfSeat", "seatsOf", "cleanName",
                "nameOf", "teamName", "dealerOf", "handPoints", "totalsAfter", "totals", "winner", "gameView",
                "ASIDE", "asideBooks", "sharePanel", "asidePanel", "saveLocal", "save", "storageNote"];
  const f = page(view, { localStorage: storage(true), pushBook() {}, storageBroken: false });
  f.S.started = true;
  check(!/not keeping the book/.test(String(attempt(() => f.gameView()))), "no warning while nothing has failed");
  attempt(() => f.save());
  check(/not keeping the book/.test(String(attempt(() => f.gameView()))),
        "after a save fails, the game screen says this phone is not keeping the book");

  // scorepad-28: Cancel on Past games' Start a new game stays on Past games.
  const els = {};
  const doc = { getElementById: (id) => (els[id] = els[id] || {}) };
  const d = page(["fileCurrentGame", "startNewGame", "wireDashboard"],
                 { document: doc, app: { querySelectorAll: () => [] }, save() {}, view: "dashboard",
                   confirm: () => false });
  d.S.started = true;
  d.S.hands = [{ a: 5, b: 5, outSeat: null, outBonus: 0, cutTeam: null }];
  attempt(() => d.wireDashboard());
  attempt(() => els.startnew.onclick());
  check(d.view === "dashboard" && d.S.hands.length === 1, "Cancel on Start a new game leaves Past games on screen");
  d.confirm = () => true;
  attempt(() => els.startnew.onclick());
  check(d.view === "game" && d.S.hands.length === 0, "and yes files the game and goes to the new one");
}

// ---- GHUB-0350: A+ and A- change this phone's text size and nothing else.
// They called save(), which also pushes the book, so each tap re-sent the
// unchanged book to every phone watching the table.
{
  let pushes = 0;
  const p = page(["saveLocal", "save", "setScale"],
                 { pushBook: () => { pushes++; }, room: { code: "BCDF", scorer: true } });
  attempt(() => p.setScale(1.15));
  check(p.get("scale") === 1.15 && p.localStorage.getItem(p.get("KEY") + "-scale") === "1.15"
          && p.rendered === 1,
        "a text size change is kept on this phone and shown");
  check(p.get("scale") === 1.15 && pushes === 0, "and is not sent to the table");
}

// ---- scorepad-08 (GHUB-0329): a filed game keeps who dealt first, and putting
// a past game back in play restores it. Before, the book's one first dealer
// stayed, so the put-back game dealt from the wrong player.
{
  const els = {}; let rows = [];
  const doc = { getElementById: (id) => (els[id] = els[id] || {}) };
  const row = (i) => { const tr = { dataset: { game: String(i) } }; rows.push(tr); return tr; };
  const d = page(["fileCurrentGame", "startNewGame", "wireDashboard", "sanitise"],
                 { document: doc, save() {}, view: "dashboard", confirm: () => true,
                   app: { querySelectorAll: () => [row(0)] } });
  d.S.started = true;
  d.S.firstDealer = 2;
  d.S.hands = [{ a: 5, b: 5, outSeat: null, outBonus: 0, cutTeam: null }];
  attempt(() => d.fileCurrentGame());
  check(d.S.history.length === 1 && d.S.history[0].firstDealer === 2, "a filed game keeps its first dealer");
  const s = attempt(() => d.sanitise(JSON.parse(JSON.stringify(d.S))));
  check(s.history && s.history[0].firstDealer === 2, "and a reload or the table's copy keeps it");
  d.S.firstDealer = 1;
  attempt(() => d.wireDashboard());
  attempt(() => rows[0].onclick());
  check(d.S.hands.length === 1 && d.S.firstDealer === 2, "putting the past game back in play restores its first dealer");

  // An older filed game has none: today's behaviour, the book's own dealer stays.
  const o = page(["fileCurrentGame", "startNewGame", "wireDashboard", "sanitise"],
                 { document: doc, save() {}, view: "dashboard", confirm: () => true,
                   app: { querySelectorAll: () => [row(0)] } });
  o.S.started = true; o.S.firstDealer = 3; o.S.history = [aGame(7)];
  const so = attempt(() => o.sanitise(JSON.parse(JSON.stringify(o.S))));
  check(so.history && so.history[0].firstDealer === undefined, "an older filed game stays without one");
  o.S = so;
  attempt(() => o.wireDashboard());
  attempt(() => rows[1].onclick());
  check(o.S.hands.length === 1 && o.S.firstDealer === 3, "and loads, leaving the first dealer as it was");
}

// ---- GHUB-0474: the first deal moves round the table between games.
{
  const p = page(["fileCurrentGame", "startNewGame"], { save() {} });
  p.S.started = true;
  p.startNewGame();
  check(p.S.firstDealer === 0 && p.S.history.length === 0,
        "a new game with no filed games keeps the default first dealer at seat 0");

  const dealers = [];
  for (let i = 0; i < 4; i++) {
    p.S.hands = [...aGame(5).hands, ...aGame(10).hands];
    p.startNewGame();
    dealers.push(p.S.firstDealer);
  }
  check(dealers.join() === "1,2,3,0",
        `new games advance the first dealer through seats 1,2,3,0 (got ${dealers.join()})`);
  check(p.S.history.map((g) => g.firstDealer).join() === "0,1,2,3",
        "the filed games keep their own first dealers at seats 0,1,2,3");

  p.S = p.sanitise({ ...p.S, firstDealer: 2 });
  p.startNewGame();
  check(p.S.firstDealer === 0,
        `a new game with no hands uses the last filed dealer after reload (expected 0, got ${p.S.firstDealer})`);

  p.S = p.sanitise({ ...p.S, firstDealer: 2, history: [...p.S.history, aGame(20)] });
  p.startNewGame();
  check(p.S.firstDealer === 2,
        "a last filed game without a first dealer keeps the current choice at seat 2");
}

// ---- GHUB-0330: a game filed before anyone reached the target is shown as
// unfinished and is nobody's win. A filed game without a target keeps the old
// reading: the side ahead.
{
  const rec = ["EXACT_CUT_BONUS", "teamOfSeat", "handPoints", "totalsOfGame", "sideOf", "sideName",
               "gameUnfinished", "winnerOfGame", "cleanName", "nameOf", "theRecord"];
  const p = page(rec);
  const early = aGame(100); early.hands[0].b = 50;                    // 100 against 50, target 5000
  const done = aGame(5200);                                          // 5200 against 10
  const old = aGame(100); delete old.target;                         // filed before targets were kept
  p.S.history = [early, done, old];
  check(attempt(() => p.winnerOfGame(early)) === null, "a game filed before the target is nobody's win");
  check(attempt(() => p.gameUnfinished(early)) === true, "and it is marked unfinished");
  check(attempt(() => p.winnerOfGame(done)) === 0 && attempt(() => p.gameUnfinished(done)) === false,
        "a game that reached its target is won by the side ahead");
  check(attempt(() => p.winnerOfGame(old)) === 0 && attempt(() => p.gameUnfinished(old)) === false,
        "a filed game with no target keeps the side ahead as its winner");
  const r = attempt(() => p.theRecord());
  check(r.table?.find?.((e) => e.name === "A")?.won === 2, "the Players record counts wins only from games that were won");
}

// ---- GHUB-0331: the watcher is not told four initials are one person, and
// Share gives up with a message when the phone is offline.
{
  const sent = [];
  const timers = [];
  const names = ["saveLocal", "save", "pushBook", "startSharing", "shareRoom", "newCode",
                 "SHARE_WAIT_MS", "cleanName", "nameOf", "myId"];
  const fbStub = { serverTimestamp: () => "server", ref: () => ({}), set: (r, v) => { sent.push(v); return Promise.resolve(); },
                   get: () => new Promise(() => {}) };            // an offline phone: never answers
  const p = page(names, { shareTry: 0, CODE_LETTERS: "BCDF", db: {}, fb: fbStub, connect: async () => true, listen() {},
                          setTimeout: (f, ms) => { timers.push({ f, ms }); return timers.length; } });
  p.S.players = ["A", "B", "C", "D"]; p.room = { code: "BCDF", scorer: true };
  attempt(() => p.pushBook());
  timers.shift()?.f();
  check(sent.length === 1 && sent[0].scorerName === "", "the shared book names no scorer it cannot know");

  timers.length = 0;
  p.room = null;
  attempt(() => { p.startSharing(); });
  await null;
  const giveUp = timers.find((t) => t.ms >= 8000 && t.ms <= 12000);
  check(!!giveUp, "Share sets a wait of about ten seconds");
  giveUp?.f();
  check(p.sync === "offline" && p.room === null, "and then gives up, saying the phone is offline");
}

// ---- GHUB-0470: set() checks its value as it is called and throws there, inside
// the push timer, where no .catch is attached yet. The panel must say so.
{
  const timers = [];
  const p = page(["pushBook"], { db: {}, sync: "live", room: { code: "BCDF", scorer: true }, myId: () => "me",
                                 fb: { serverTimestamp: () => "server", ref: () => ({}), set: () => { throw new Error("value contains undefined"); } },
                                 setTimeout: (f) => { timers.push(f); return 1; } });
  p.pushBook();
  const r = attempt(() => timers[0]());
  check(!r?.threw && p.sync === "error" && p.rendered === 1, "a write refused on the spot shows as a sync error");
}

// ---- GHUB-0469: each initial the scorer types is written to the table and
// comes straight back. Redrawing the setup screen on that echo took the
// keyboard away and put the old target back.
{
  const p = page(["saveLocal", "save", "onRoom", "putAside", "ASIDE", "asideBooks", "keepAside", "sameBook"],
                 { pushBook() {}, myId: () => "me", db: {}, room: { code: "BCDF", scorer: true } });
  attempt(() => p.onRoom({ scorerId: "me", book: { players: ["A", "", "", ""] } }));
  check(p.rendered === 0, "the scorer's own echo leaves the setup screen alone");
  attempt(() => p.onRoom({ scorerId: "them", book: {} }));
  check(p.rendered === 1 && p.room.scorer === false, "but a take-over still redraws it");

  // And a typed target is kept as it is typed, so a redraw for another reason
  // (A+ or A-) shows it again.
  const els = {};
  const el = () => ({ value: "", listeners: {}, addEventListener(k, f) { this.listeners[k] = f; },
                      querySelectorAll: () => [] });
  const w = page(["esc", "teamOfSeat", "seatsOf", "cleanName", "nameOf", "teamName", "wireSetup"],
                 { document: { getElementById: (id) => (els[id] = els[id] || el()) }, save() {} });
  attempt(() => w.wireSetup());
  const type = (v) => { els.target.value = v; attempt(() => els.target.listeners.input()); };
  type("3000");
  check(w.S.target === 3000, "a typed winning score is kept before Start is pressed");
  type("");
  check(w.S.target === 3000, "and an emptied field does not overwrite it");
}

// ---- GHUB-0272: the Firebase library ships with the score book.
{
  const sw = read("../scorepad/sw.js"), html = read("../scorepad/index.html");
  const app = (() => { try { return read("../scorepad/firebase-app.js"); } catch (e) { return ""; } })();
  const dbm = (() => { try { return read("../scorepad/firebase-database.js"); } catch (e) { return ""; } })();
  check(app.includes("12.18.0") && /registerVersion|_registerComponent/.test(app), "firebase-app.js is the bundled library");
  check(/createReference|getDatabase/.test(dbm) && /onValue/.test(dbm), "firebase-database.js is the bundled library");
  check(!/gstatic/.test(html + sw + dbm), "nothing in the page, its service worker or the database module loads the library from a remote address");
  check(sw.includes('"./firebase-app.js"') && sw.includes('"./firebase-database.js"'),
        "the service worker's shell list holds both files");
}

{
  const callbacks = {}, writes = [], timers = new Map();
  let next = 0, reads = 0, closed = false, message = "";
  const fb = {
    ref: (_, path) => path, serverTimestamp: () => "server",
    onValue(path, value, error) {
      callbacks[path] = { value, error };
      if (path.startsWith("rooms/")) reads++;
      return () => {};
    },
    set(_, value) { writes.push(value); return Promise.resolve(); }
  };
  const p = page(["listen", "onRoom", "pushBook", "stopSharing", "save", "saveLocal", "sharePanel"],
    { fb, db: {}, room: { code: "BCDF", scorer: true }, myId: () => "me",
      asideBooks: () => [], putAside() {}, sheet: { close() { closed = true; } }, alert(text) { message = text; },
      setTimeout(f) { timers.set(++next, f); return next; }, clearTimeout(id) { timers.delete(id); } });
  const tick = () => {
    for (const [id, f] of [...timers]) { timers.delete(id); attempt(f); }
  };
  p.S.started = true;
  p.listen();
  const signal = (value) => callbacks[".info/connected"]?.value({ val: () => value });
  signal(true);
  check(p.sync === "live", "a connected table shows live status");
  signal(false);
  p.onRoom({ scorerId: "me", book: p.S });
  check(p.sync === "offline", "a local echo stays offline after signal loss");
  signal(true);
  p.pushBook();
  p.onRoom({ scorerId: "other", book: {} });
  tick();
  check(!writes.length, "a displaced scorer cancels the pending hand");
  check(closed && message, "a takeover closes the sheet and explains why");
  p.room.scorer = true;
  p.pushBook();
  writes.length = 0;
  p.stopSharing();
  check(writes.length === 1, "stop sends the pending book immediately");
  p.room = { code: "BCDF", scorer: true };
  p.listen();
  callbacks["rooms/BCDF"].error();
  const before = reads;
  p.pushBook();
  tick();
  await Promise.resolve();
  check(reads > before, "a successful write restores a cancelled subscription");
  check(writes.at(-1)?.updatedAt === "server", "room expiry uses server time");
  fb.set = (_, value) => { p.onRoom(value); p.onRoom(null); return Promise.reject(Error("denied")); };
  p.pushBook();
  tick();
  await new Promise(resolve => setImmediate(resolve));
  check(!timers.size && p.sync === "error", "rollback to an empty room schedules no retry");
  p.onRoom(null);
  check(p.sync === "error", "a late rollback keeps the refusal visible");
  p.localStorage.setItem(p.get("KEY"), JSON.stringify({ players: ["Z"], hands: [{ a: 45 }] }));
  p.localStorage.setItem(p.get("KEY") + "-room", "");
  await p.storageChanged?.({ key: p.get("KEY") });
  check(!p.room && p.S.hands[0]?.a === 45 && lines.some(l => l.includes('addEventListener("storage", storageChanged')),
        "another page's save reloads the book and room");
}
{
  const p = page(["joinRoom", "setupView", "sharePanel", "waitingView", "onRoom", "esc"],
                 { connect: async () => { p.sync = "error"; return false; } });
  await p.joinRoom("BCDF");
  check([p.setupView(), p.sharePanel()].every(v => /cannot join/i.test(v)), "both join forms explain connection failure");
  p.connect = async () => true;
  await p.joinRoom("BC");
  check([p.setupView(), p.sharePanel()].every(v => /enter four letters/i.test(v)), "both join forms explain short codes");
  p.room = { code: "BCDF", scorer: false };
  p.sync = "connecting";
  check(/BCDF.*Take over scoring.*Stop sharing/s.test(p.sharePanel()), "room controls remain while connecting");
  p.onRoom(null);
  check(/no book.*BCDF/is.test(p.waitingView()), "an empty room identifies the missing book by code");
}
{
  const elements = {};
  const document = { getElementById: id => elements[id] ??= { value: "", style: {}, focus() {}, querySelectorAll: () => [] } };
  const p = page(["openHand", "newHand", "DEFAULT_OUT_BONUS", "EXACT_CUT_BONUS", "esc"],
    { document, sheetBody: {}, sheet: { showModal() {}, close() {} }, teamName: String, nameOf: String, dealerOf: () => 0, save() {} });
  p.S.hands = [{ a: 10, b: 20 }];
  p.openHand(0);
  elements.sa.validity = { badInput: true };
  document.getElementById("sb").validity = { badInput: false };
  elements.sb.value = "30";
  elements.saveHand.onclick();
  check(p.S.hands[0]?.a === 10 && elements.err.textContent, "malformed scores cannot become zero");
  elements.sa.validity.badInput = false;
  p.room = { scorer: false };
  elements.saveHand.onclick();
  check(p.S.hands[0]?.a === 10, "a watcher cannot save an open hand");
  elements.delHand.onclick();
  check(p.S.hands.length === 1, "a watcher cannot delete an open hand");
}
{
  const p = page(["gameView", "dashboardView", "totalsOfGame", "sideOf", "sideName", "gameUnfinished", "winnerOfGame", "theRecord", "niceDate", "esc", "teamName", "nameOf", "dealerOf", "teamOfSeat", "seatsOf",
    "cleanName", "handPoints", "totalsAfter", "totals", "winner", "sharePanel", "asidePanel", "storageNote",
    "OPENING_BANDS", "EXACT_CUT_BONUS", "openingFor", "ASIDE", "asideBooks"], { room: { scorer: false, code: "BCDF" } });
  p.S.history = [aGame(50)];
  p.S.hands = aGame(50).hands;
  check(!p.gameView().includes("Tap any hand") && !p.dashboardView().includes("Tap a game"), "watchers see only available actions");
}
{
  let install, pending, requests;
  const self = { addEventListener(k, f) { if (k === "install") install = f; }, skipWaiting() {} };
  const caches = { open: async () => ({ addAll(items) { requests = items; } }) };
  class Request { constructor(url, options) { this.url = url; this.cache = options.cache; } }
  vm.runInNewContext(read("../scorepad/sw.js"), { self, caches, Request });
  install({ waitUntil(p) { pending = p; } });
  await pending;
  check(requests.every(r => r.cache === "reload"), "installation reloads every shell file");
}

console.log(failed ? `${failed} FAILED` : "All scorepad book checks passed.");
process.exit(failed ? 1 : 0);
