# Canasta score book

Genre: instructions
Purpose: so the score book can be served and installed on a phone; wrong, it opens with no offline shell.
Status: active

A phone replacement for the paper score book kept at the table. Four people
play with real cards; this keeps the book.

It is **not** part of the desktop game and does not play Canasta.

**It has to be SERVED, not opened as a file.** A service worker and a web app
manifest both need a secure origin, so `file:///.../index.html` gives you a
page with no offline shell and no "add to home screen" — which is the whole
feature. Put the `scorepad/` directory behind any `https://` host, or
`http://localhost` while you are testing, and open that on the phone. GitHub
Pages serves this repository already.

**Changed a file in here? Bump `CACHE` in `sw.js`.** Its own comment says so:
the old copy is served for ever otherwise, and a phone that has already
installed the book will never see the edit.

## What it does

Per hand it takes each side's score — worked out at the table, as with the
paper book — plus who went out and the going-out bonus, and the house
**exact-cut bonus** of 50 to the side that cut when the deal used the cut up
with no cards left over. It keeps the running totals, shows whose deal it is
and who deals next, and shows each side's opening minimum against its current
score.

Four initials are entered in **clockwise seating order**. Partners sit
opposite, so the sides are seats 1 + 3 and 2 + 4, and the setup screen shows
the pairing it worked out rather than assuming it was understood. Any hand can
be tapped and corrected or deleted.

**It deliberately does not reimplement the scoring.** That keeps the one thing
that would really drift — the whole scoring table — out of a second copy.

## Past games

Finishing a game files it rather than wiping it. **Past games** then shows a
record kept per PERSON rather than per seat — games played, games won, hands
they went out on, exact cuts their side was on — because who partners whom
changes week to week and it is the person's record that is interesting. Plus
records for the best hand, best game, biggest winning margin and longest game,
and the list of filed games with the winner marked.

Everything there is derived from the hands themselves rather than tallied as
the game goes, so correcting a hand corrects the record with it. A game filed
by mistake can be tapped to put it back in play.

## Sharing one book across four phones

One person keeps score; the others follow along and update on their own. The
scorer taps **Share with the table** and reads out the four-letter code; the
others type it into **Join a game** — or, on a phone that has never been set
up, into **Or join the table** on the opening screen. A watcher never enters
players or settings; the book arrives whole.

Joining shows a loading screen until the book lands. That wait is real: the
connection takes a few seconds to come up, and a phone shown an empty board
reading 0/0 in the meantime would look broken. A phone that is reopened while
it is still following the table shows the book it holds and refreshes it in
place, because a stale board beats a spinner. A fresh join waits for the book.

Joining puts this phone's own book aside first, past games and all, while
the board shows the table's. **Stop sharing** offers it back. Cancel keeps a
copy of the table's book instead, and the game screen then shows **Put my book
back**. Putting a book back puts the one on screen aside in its place, so no
book is ever dropped. A scorer replaced by another phone puts its own book
aside the same way, and **Take over scoring** asks before it acts.

A shared room expires about 30 days after the scorer's phone last wrote to it:
the rules below stop it being read after that, and a scorer who draws the same
code again simply starts a new room. The Firebase library the page needs ships
in this folder (`firebase-app.js`, `firebase-database.js`), so sharing loads
nothing from another site.

Sharing is optional at every level. With no `databaseURL` configured, no
signal, or the SDK unreachable, the book still works on one phone and says so.

### Setting it up

1. `console.firebase.google.com` → **Add project**. Analytics can be off.
2. **Build → Realtime Database → Create Database**, nearest location,
   **start in locked mode**.
3. **Project settings → Your apps → web `</>`** → register → copy the config
   block into `firebase-config.js`.
4. Paste the rules below into **Realtime Database → Rules**.

### The rules, and what they are worth

```json
{
  "rules": {
    "rooms": {
      "$code": {
        ".read": "$code.length == 4 && (!data.exists() || now - data.child('updatedAt').val() < 2592000000)",
        ".write": "$code.length == 4 && newData.hasChildren(['book'])",
        "scorerId": { ".validate": "newData.isString() && newData.val().length <= 64" },
        "scorerName": { ".validate": "newData.isString() && newData.val().length <= 16" },
        "updatedAt": { ".validate": "newData.isNumber()" },
        "book": {
          ".validate": "newData.hasChildren()",
          "players": {
            ".validate": "newData.hasChildren()",
            "$i": { ".validate": "$i.matches(/^[0-3]$/) && newData.isString() && newData.val().length <= 4" }
          },
          "firstDealer": { ".validate": "newData.isNumber()" },
          "target": { ".validate": "newData.isNumber()" },
          "started": { ".validate": "newData.isBoolean()" },
          "hands": {
            ".validate": "newData.hasChildren()",
            "$h": {
              ".validate": "$h.matches(/^[0-9][0-9]?[0-9]?$/) && newData.hasChildren()",
              "a": { ".validate": "newData.isNumber()" },
              "b": { ".validate": "newData.isNumber()" },
              "outSeat": { ".validate": "newData.isNumber()" },
              "outBonus": { ".validate": "newData.isNumber()" },
              "cutTeam": { ".validate": "newData.isNumber()" },
              "$other": { ".validate": false }
            }
          },
          "history": {
            ".validate": "newData.hasChildren()",
            "$g": {
              ".validate": "$g.matches(/^[0-9][0-9]?[0-9]?$/) && newData.hasChildren()",
              "finishedAt": { ".validate": "newData.isNumber()" },
              "target": { ".validate": "newData.isNumber()" },
              "firstDealer": { ".validate": "newData.isNumber()" },
              "players": {
                ".validate": "newData.hasChildren()",
                "$i": { ".validate": "$i.matches(/^[0-3]$/) && newData.isString() && newData.val().length <= 4" }
              },
              "hands": {
                ".validate": "newData.hasChildren()",
                "$h": {
                  ".validate": "$h.matches(/^[0-9][0-9]?[0-9]?$/) && newData.hasChildren()",
                  "a": { ".validate": "newData.isNumber()" },
                  "b": { ".validate": "newData.isNumber()" },
                  "outSeat": { ".validate": "newData.isNumber()" },
                  "outBonus": { ".validate": "newData.isNumber()" },
                  "cutTeam": { ".validate": "newData.isNumber()" },
                  "$other": { ".validate": false }
                }
              },
              "$other": { ".validate": false }
            }
          },
          "$other": { ".validate": false }
        },
        "$other": { ".validate": false }
      }
    }
  }
}
```

**The Firebase `apiKey` is not a secret and is safe in a public repository.**
It identifies the project; it authorises nothing. These rules are what protect
the data, which is why they live here rather than in a screenshot.

What they buy, stated honestly: nobody can read the whole database or write
anywhere outside a room, and a room holds only a book's own fields, each of
the right type and size, with at most a thousand hands and past games.
Anything else is refused. What they do
**not** buy is privacy between rooms — anyone who knows or guesses a
four-letter code can read and write that room. For a family's Canasta scores
that is the proportionate trade; do not reuse this shape for anything that
matters.

## Checks

`scripts/scorepad-check.py`, wired into `ctest`, so it runs locally, on the
pre-push hook and on both CI legs. So are three tests run with node:
`tests/scorepad-sanitise-test.mjs` feeds the page's own `sanitise()` rooms
holding the wrong shapes, and `tests/scorepad-rules-test.mjs` applies the
rules above to what the app writes and to junk. `tests/scorepad-book-test.mjs`
runs the page's own sharing and record code against stand-ins for the phone
and the database. The rules test models the
database rather than running it, so a rules change still wants a try in the
console's Rules Playground.

The opening bands, the target and the going-out default exist here **and** in
`src/canasta/canastaengine.{h,cpp}`. The script holds no copy of its own: it
reads both and fails when they disagree. Same reasoning as the donate URLs
being generated from `.github/FUNDING.yml`.

**What it compares is the `Rules` struct DEFAULTS in the header.** So it
catches an edit to the shipped numbers, and it does not catch — and cannot —
a rule the players change in the game's own House dialog, which is stored per
machine in QSettings and never reaches this file. If your table plays a house
opening minimum, the phone shows the shipped one and the check stays green.

`tools/make_scorepad_icon.py` draws the home-screen icon. Generated rather than
drawn by hand, like the sound effects: re-running it is byte-identical and no
font is used, so it renders the same anywhere.
