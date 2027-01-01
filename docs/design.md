# Games Hub — Design

Genre: adr
Purpose: so the shape is decided once, and anyone can tell where a new piece of work belongs and what it is allowed to touch.
Status: active

**This document is a gate.** Work is not broken into items until it is
agreed — `~/.claude/workflow.md` § 2. It passes when someone can take any
item off the queue and say which part it belongs in and what it may
touch.

These notes lived in `CLAUDE.md` until GHUB-0180 moved
them here on 2026-09-10. `CLAUDE.md` keeps what every session needs on every
turn: building, testing, the local gate, committing, releasing and the core
rules.

## The parts

One line each: what the part owns, then its files.

- **The hub** — the tile grid, one page per game, window sizes, saved
  games and the Preferences window. `src/hubwindow.*`,
  `src/preferencesdialog.*` and `src/main.cpp`.
- **The game contract** — what every game offers the hub. `src/gameview.*`.
- **App-wide services** — legibility (`src/legibility.*`,
  `src/legiblefont.h`), sound (`src/sound.*`), best scores (`src/scores.*`),
  the donate prompt (`src/donate.*`, `src/donatedialog.*`,
  `src/funding.h.in`), shared colours and materials (`src/theme.*`) and the
  settle and glint (`src/settle.*`).
- **The deal seed** — `src/dealseed.*`, the one core file no game owns.
- **Shared card code** — `src/cards/`. § Cards says what each file does.
- **Each game** — a rules core and a view, in its own directory under
  `src/`. Its section under § The games names both.

### The game contract

`src/gameview.h` — `GameView`, the contract between hub and game: a QWidget
that offers `gameActions()` for the toolbar and emits `statusChanged`. It also
declares `applyLegibility(bool)`, called when the hub's legibility switch
moves; the base constructor is what makes that connection, so **every**
constructed game hears about it and not just the one on screen. `gameview.cpp`
holds that constructor, the caption helpers below, delayed announcements,
the hide counter and keyboard cursor handling — a Q_OBJECT class needs a
matching source file in the build or AUTOMOC generates no metaobject for it.

Four members are what a new game's legibility pass is built from, and using
them is cheaper than inventing anything. `captionText()` defaults to the last
string the game emitted through `statusChanged`, which the base remembers, so
no game keeps a second copy of a sentence it has already composed; override it
only where the surface needs something the status bar does not carry.
`paintStatusCaption()` draws that sentence on a plate and does nothing at all
while the switch is off, so a pass is three lines at the end of `paintEvent`.
`captionBand()` is the strip to keep clear for it — subtract it from the
height the game lays out in. It is a **fixed** two-line strip, capped, and
deliberately not the height of the current sentence; under the cap a caption
may overlap the board slightly, and that is the accepted outcome rather than
a bug. § Legibility's caption-band paragraph owns both reasons. `smallestCardWidth()` is the
narrowest card the game draws, **at the smallest scale it draws one at**.
**Every game overrides it** — a card game with that width, a game with no
cards with `0.0`. The two values are different answers, not one: `0.0` is a
game saying it draws no cards, and the inherited `-1.0` is nobody having
said. `cardsKeepTheirFaces` FAILS on a `-1.0` rather than skipping past it,
so a fifteenth game that leaves the default reddens the suite instead of
vanishing from it.

**`applyLegibility` is never called at construction** — `gameview.h` says so
— and games are built lazily, so a game opened for the first time while the
switch is already on gets no callback at all. Every game here is safe from
that because the switch is read **live**, at the point it is used — in the
game's own `paintEvent`, font accessor or `minimumSizeHint`, or on its behalf
by the inherited `paintStatusCaption()` and `captionBand()`, which read it
live inside `gameview.cpp`. **Snake never names `Legibility` at all** and is
correct as it stands: inheriting the read is compliance, not a gap.
**That is the rule, not an accident.** A game that instead caches anything
derived from the switch must read it in its own constructor as well, and no
test catches the omission — `everyGameAnswersTheSwitch` builds every game
with the switch off, so a game that ignores its initial state looks perfect.

**One class keeps the time for the three timed puzzles** — Minesweeper,
Sudoku and Twisty Cube use `GameClock` (`src/gameclock.h`): bank, pause,
suspend, stop. `restore()` leaves it suspended, so `activate()` is what
starts a restored game. Its tests move a fake time source, not the wall clock.

`deactivate()` is not optional for a game with a clock or an animation, and
`tests/uitest.cpp` asserts it over every game: no game may still be moving
once the hub has left it. Pinball had no override at all and its ball kept
rolling — and draining — on a table nobody was looking at (GHUB-0073).
**What that assertion can catch is a game that is actually in motion when the
hub leaves**, and that is a weaker net than it sounds: every clock here except
Pinball's is idle on a freshly opened board, so deleting its `stop()` reddens
nothing. Measured, by deleting Sudoku's and watching the suite stay green.
**That is how Snake and Hearts kept running through every green run** — both
owned a timer and neither overrode `deactivate()`, so leaving Snake mid-game
drove the snake into a wall and leaving Hearts finished the hand without you.
Both were fixed. **The rule to apply is structural, not observed: a game that
schedules ANY timer work overrides `deactivate()`** — a member `QTimer` or a
bare `QTimer::singleShot` — whether or not a test can see it running.

**The single-shot is the easier half to miss, and it cannot be stopped once
posted.** So what it needs is not a timer to stop but a guard the callback
reads when it arrives — and **`deactivate()` is what invalidates that guard**,
which is the whole reason a game with no member timer still overrides it.

**Chess, Draughts and Reversi each carry BOTH halves, and they cooperate.**
`m_generation` is stamped before the work is posted and bumped on teardown,
so a callback arriving late can see that it is stale; `m_thinking` says a
reply is still owed. Neither alone is enough — a bare `!m_thinking` cannot
tell a callback posted before `deactivate()` from one posted by a think
started after it, and a generation stamp alone does not stop a callback
firing during a live but paused think. Copy both. A single-shot that opens a
DIALOG is guarded instead by `GameView::announceLater()`, whose header says
why and which games use it; `everyDelayedDialogIsGuarded` in
`tests/uitest.cpp` fails a bare one (GHUB-0179).

**`deactivate()` freezes a game; it does not settle it, and the two are
different.** A board frozen mid-deal is static and will pass any stillness
probe while still holding state the next settings change consumes — Canasta's
cards in flight carry a destination captured when they left, so
`applyLegibility` lands them, correctly and irreversibly.
`hasPendingAnimation()` is how a game says so. Canasta, Klondike, Spider and
FreeCell answer true while a card is in the air. **Asking pixels instead does
not work**: a staggered deal
has lulls where every remaining card is counting down its delay, so two
matching renders mean nothing. That mistake passed here every time and
reddened both CI legs.

**Every game explains itself** (GHUB-0016). `rulesText()` returns the
game's aim, its rules as this code plays them, and its controls, as rich text
under `<h3>` headings. The hub shows it in one shared window from Help → How
to play (F1), so every game's rules look the same. The text lives with the
game's view, so a new game's rules are written beside its code, and the UI
test fails any registered game whose text is missing or has no headings. The
words are written fresh: rule text is exactly what a rulebook's author owns.

**Whose turn it is is a LIGHT, not a sentence** (GHUB-0063). `turnLight()`
answers whose seat is lit, how far its light has come up, and whose light is
still going out behind it; the default is "nobody", which is right for the
games with no turns. `TurnLightState` in `src/gameview.h` holds the
cross-fade and steps it — one copy, not five, because the stepping is
identical everywhere and only the lit seat differs. `Theme::paintTurnLight`
draws it, shaped to the ellipse inscribed in whatever area the view hands
over.

Three things about it are easy to get wrong.

**It is NOT reported by `hasPendingAnimation()`**, and that is deliberate: a
cross-fade can be stopped and picked up where it was, which is exactly what
that method's comment reserves a false answer for. Canasta's `animating()`
stays flights only for the same reason — reporting the fade there would delay
every computer turn by a fade.

**A view that was never activated opens at full level.** `m_turnFades` is
false until `activate()` runs, so a game opened, restored or photographed
shows its light at once. That is what keeps a `--shot` lit; `--shot` never
waits for an animation.

**The level is stepped, never clocked.** A level worked out from elapsed time
changes between two renders of a stopped game, which `everyGameAnswersTheSwitch`
fails as restless.

**A game that can be played without a mouse sets `Qt::StrongFocus` in its
constructor, and that one line is what makes the rest reachable** (GHUB-0168).
`HubWindow::openGame` calls `setFocus()` on every view it opens, and `setFocus()`
does nothing under the default `Qt::NoFocus` policy — so a view can carry a
complete `keyPressEvent` and never see a key. Ten views were in that state, and
Canasta's Space and Return shortcuts were written, correct and unreachable.
`boardsTakeTheKeyboard` in `tests/uitest.cpp` asserts the policy on every view
that claims keyboard play, because nothing else fails when it is missing.

**The board games share one shape, and Sudoku is where it was written
first**: a row and column cursor held on the view, arrow keys clamped to the
board, Space or Return acting on the cell under it. Chess and Draughts add
Escape, which puts a lifted piece back down — the mouse says "no" by clicking
an empty square, and a keyboard player who has moved onto a destination and
changed their mind should not have to hunt for one. Minesweeper adds `F`,
because the mouse flags with the RIGHT button and a field you can dig but not
flag is not playable.

**Klondike takes the same scheme as the boards**, so a card game and a board
game ask the player to learn one thing. Its cursor is a column and a depth: depth -1 is the top row, where the
cursor steps over the empty third column, and any other depth is a face-up
card in that tableau column. Up climbs the face-up run and then leaves for the
top row. Space on the stock deals, Space on a card lifts it and everything
under it, and Space again drops it on the pile under the cursor. A drop the
rules refuse keeps the run in hand, so the player can try another pile. A drop
back on the pile it came from, or Escape, puts it back. **Here the one function
is the rules core's**: `lift()`, `dropOnTableau()`, `dropOnFoundation()` and
`putBack()` take both the drag and the keyboard, so neither path has its own
idea of a legal move.

**Spider works the same way, with the stock as an eleventh stop** to the right
of the last column, since it sits in that corner. There is no top row, so Up
and Down only move along the same-suit run a column can give up: the cursor
never stands on a card that cannot come away. `SpiderView::dropHeldOn` is the
one drop for the drag and the keyboard, including the flight of a run the drop
completes. Its caller decides what a refusal means: the drag puts the run
back, and the keyboard keeps it in hand.

**FreeCell uses Klondike's cursor, and its top row needs no gap**: the four
cells sit over columns 0-3 and the four foundations over columns 4-7, so depth
-1 is always a pile. Up and Down move only along the alternating run a column
can give up, and Up from the start of that run leaves for the top row.
`FreeCellView::dropHeldOn` is the one drop for the drag and the keyboard, and a
refusal for length still says how many cards would fit. Undo, a new deal,
leaving the game and the Large play switch all go through `settleForChange()`,
which puts a held run back first. Otherwise Undo would reverse the lift and
leave the run in hand.

**In Klondike, Spider and FreeCell a click is Space at the pointer**
(GHUB-0069). A press moves the cursor to the card under it, and a release that
never became a drag lifts that card and the cards under it. The mouse and the
keyboard hold the same run, so either can put it down. While a run is held, the
next press is Space on the pile clicked: a pile the rules refuse keeps the run
in hand, and the pile it came from puts it back. A press on bare felt puts it
back too. In Klondike and Spider a press on the stock puts it back and deals,
because the stock is never a destination. In Klondike and FreeCell a
double-click puts a held run back before it looks, because the first click of
the pair lifted the card the double-click sends home. Dragging is unchanged.
A held run is not a move: its lift banks an undo snapshot, and `saveState()`
does not count that one when deciding whether a deal is worth keeping.

**Pyramid pairs cards rather than moving them, so its Space picks rather than
lifts.** The rules core takes a pair or a King, and nothing ever leaves a pile
to be held. So Space does what a click does: it picks the first card of a pair,
takes the pair on the second, takes a King alone, and deals on the stock. Space
on the picked card, or Escape, puts it down. A pair that does not add up picks
the second card instead, as a click always has. **The cursor stands only on a
card that can be taken**, plus the stock, and the waste while it holds a card.
An arrow goes to the nearest such stop that way: the nearest row first, then
the nearest along it. A fresh deal starts it on the bottom row's first card,
where every pairing begins. `PyramidView::pressAtCursor` is the one press for
the mouse and the keyboard, and a click moves the cursor first. With nothing
lifted there is nothing to settle, so Pyramid has no `settleForChange()`: Undo
and a new deal already drop the picked card.

**Hearts has one row, the hand, and the cursor walks every card in it** —
dimmed ones too, so the hand can be read one card at a time (owner's call,
2026-09-28). Left and Right step along it. While passing, Space picks or
unpicks a card and Enter sends the three once three are picked; Enter never
picks, and Escape unpicks them all. During play Space and Enter both play the
card under the cursor. **A press that does nothing says why**: a card the rules
refuse names the rule it breaks, and a fourth pick for the pass is refused
aloud. The sentence goes in the status line and in the caption on the table,
because the status line is not read during play, and it lasts until anything
else happens. `HeartsView::pressAtCursor` is the one press for the mouse and
the keyboard, and a click moves the cursor first. The computers play on a
timer, so a key does nothing useful until the turn comes back to you.

**Canasta's cursor has three rows, up the table the way it is drawn**: your
hand, then your melds, then the stock and the pile (owner's calls,
2026-09-29). Your melds include the finished canastas in their stack, since a
canasta can still be added to, and they are ordered left to right as drawn. A
meld stop is saved by its rank rather than its place, so the cursor stays on
its meld when another lands beside it. Up and Down go to the nearest stop
across in the next row, and skip your melds while there are none. **Space does
what a click does**: it picks or unpicks a hand card, draws on the stock, takes
the pile before the draw and throws the one picked card after it, and adds the
picked cards to a meld. **Enter lays the picked cards down as a new meld**, and
it never throws a card away. Space or Enter also deals the next hand once one
is scored. This replaced the old Space and Return shortcuts, which laid down
and threw away but could only be reached once a mouse had picked the cards.
`CanastaView::pressAtCursor` is the one press for the mouse and the keyboard
everywhere but the hand, where a click picks on release so a press can still
start a drag; there both paths call `toggleHandCard`. The save's view tail
carries the cursor, and an older save opens it on your first card. Undo puts
the cursor back where it stood when the move was made.

**The mouse and the keyboard go through one function, and the mouse moves the
cursor.** `ReversiView::playAt`, `ChessView::pressSquare`,
`DraughtsView::pressSquare`, `NoughtsView::playAt`, `MahjongView::pressAt` and `MinesweeperView::digAt` each hold what a press
on one cell does, and both input paths call it. Two copies of that logic is how
one of them goes stale; a cursor that ignored the mouse is how the two paths
come to disagree about where you are.

**The cursor is drawn by `Theme::paintCellCursor`, and it is in the save.** One
painter for all four, so the cue reads as one system with the turn light it
shares its gold with. It carries a dark hairline along each edge of the gold
band, because gold on a pale board square is nearly the same colour and the band
alone disappears on half of Chess and half of Draughts. It has TWO floors rather
than one: Minesweeper's Expert cells are small enough that a single floor left
the legibility switch drawing the same cursor it drew with the switch off.
Saving it follows Sudoku, which has always saved its own — the blob version of
each of the four went up by one, every earlier version still loads with the
cursor left where a fresh game puts it, and `tests/saves/` is untouched.
Klondike followed the same route to version 2.

**On a card the cursor is `Theme::paintCardCursor`, outside the card**
(GHUB-0218). The cell cursor's band sits inside its rect, which on a card
covered the corner index the owner reads cards by. The card cursor is a slim
gold line past a small gap, rounded to the card's own corner, with a dark
hairline outside it for a white card beside it. Its widths are fixed rather
than a share of the card, so a large card does not grow it back into a band.
`cardCursorLeavesTheCardAlone` checks that nothing lands on the card.

**The cursor is drawn only from a key press until the next click**
(GHUB-0219), so someone playing with the mouse sees no frame on the card they
are about to click. `GameView::event` sets `keyboardCursorShown()` before the
game's own handler runs, and every game but Sudoku paints its cursor only
while it holds. Sudoku's highlighted cell is also where a click puts the next
digit, so it stays. `cursorWaitsForTheKeys` in `tests/uitest.cpp` checks
each of the others.

### The hub

`src/hubwindow.*` — the tile grid and one page per game in a `QStackedWidget`.
Games are constructed lazily on first open. Each tile paints its own
miniature (`src/hubtiles.*` holds the paintings); `openGameNamed()` backs the `--game` flag. It also owns two things
every game inherits: one window size and position for the whole app, and
saved games — a game that overrides
`GameView::saveState()`/`restoreState()` is stored and restored the next time
it is opened, with no save dialog anywhere. An empty state means
"nothing worth keeping" and clears the stored one, which is how a finished
game avoids resuming onto its own final scores. `saveKey()` builds its key
from the game's id, `Entry::name`, never from the label the tile shows: a label
is translated, and a key built from one would move with the language
(GHUB-0161). Renaming an id orphans its saved position, silently and with no
migration. Changing an id is a decision, not a tidy-up.

**A game with something stored is marked on its tile and its Games menu
entry, and a resume is said on the board** (GHUB-0062). The status bar is not
read during play, so `showResumeNotice()` puts a notice over the top of the
board for six seconds, passing clicks through. `markGamesInProgress()` reads
the settings when the grid or the menu is shown, never from a paint. The open
game answers from its own `saveState()` instead, because the tick never clears
a stored save. Most games save nothing until the first move, so for them the
mark means "in progress", not "has been opened"; the UI test checks this for
Chess.

**The grid filters by kind, and keeps favourites** (GHUB-0167). Each game
names its `Category` where it is registered in `buildEntries()`, so the filter
row holds no list of its own to go stale. A game names exactly one kind, and
the UI test checks the four kinds hold every game exactly once. Favourites are
the player's, not the game's, so they are stored: `hub/favourites`, a list of
game ids, beside `hub/filter`, the lit button. `applyFilter()` takes every tile
out of the grid and puts the kept ones back in order, so a filtered grid has no
holes. The tests find tiles by their `tile/<id>` object name, because the
filter row is made of push buttons too.

**Preferences (`src/preferencesdialog.*`) shows every app-wide setting in one
place** (GHUB-0068): sound, volume, large play, effects and the support
reminder. It writes each through the setting's own owner — `Sound`,
`Legibility`, `effects::`, `donate::` — and holds no copy, so it cannot disagree with the toolbar. Changes
apply at once, with Close as the only button. Per-game rules stay in their
games. It has no "reset everything" button: a reset would have every stored
family below to clear, and none is built.

**The window size is restored once, when the window opens, and switching pages
never touches it** (GHUB-0060). It lives under `window/geometry`. Up to 1.2 each
page kept its own under `window/geometry/<page>`; the first write deletes those,
and an upgrade with no `window/geometry` yet opens at the tile grid's old size.
**A page's minimum still clamps the window up**, and Canasta's is the largest.
`keepChosenSize()` holds the size from before the clamp, puts it back when the
page goes, and nothing stores the clamped size — otherwise one visit to Canasta
would make every game Canasta-sized. The UI test's "clamp:" checks lock both
halves.

**`saveState()` is called on a one-second tick while the game is on screen,
not only on the way out**, so it has to stay cheap — the dearest today is
Canasta at 0.008 ms. That tick is what bounds a crash, a kill or a power cut
to a second of play, and what stops two copies of the app settling by
whichever exits last. **The tick only ever writes; it never clears.** A game
can be momentarily empty mid-play — a deal still arriving, a hand finished
and not yet re-dealt — and clearing there would throw away a position still
being played, so only the exit paths clear. `writeIfChanged()` is what makes
the tick nearly free: an unchanged value costs a comparison and no write.
**Opening a saved game writes nothing until it changes** (GHUB-0285,
GHUB-0288). `openGame()` records the position the restore left, whether it
loaded or was refused, as already written. Otherwise a refused save was
replaced by the fresh deal, and a resumed one was written back over a second
copy's newer save. A refusal the game explains in `refusedSaveText()` is shown
on the board. A game with a clock still writes at its first tick.

Best scores are not part of this and never were: `scores.cpp` writes and
syncs on every change already.

**A `QStackedWidget` takes the largest minimum size of every page it has
built, so one page can decide how small every other one can be made.** The tile
grid was doing exactly that: fourteen 190-pixel tiles are five rows deep, which
put a floor of about 1170 pixels on Chess as well as on the grid — taller than a
1080p screen, and the opposite of the README's opening promise. The grid now
lives in a `QScrollArea` and asks for nothing. `HubWindow::kFitsBesideYourWork`
(960x1000) is that promise written as a number — half a 1920x1080 desktop
across, its height less a panel and a title bar — and **any** game whose minimum size
exceeds it fails the check in `tests/uitest.cpp` — in either legibility state,
so a per-game legibility pass that raises a minimum is bound by it too.
Canasta already sits at 908 wide against a 960 bar, which is 52 pixels of
headroom rather than a comfortable margin. **That check gives each
game its own hub**, because measured through one window every game reports the
worst one's floor and thirteen innocent games go red together.

**A widget that resizes its own window after lowering its minimum must let the
layout catch up first.** `setMinimumSize()` lowers *that widget's* floor, but
the hub's minimum is computed from its central widget **through a
`QStackedWidget`**, and that chain is recalculated lazily — so a `resize()`
issued in the same breath is clamped straight back up by the stale figure.
Canasta's legibility switch was one-way inside the hub for this reason
(GHUB-0072), and **its own reversibility check passed the whole time**: that
check uses a bare `CanastaView`, where `window()` is the view itself and the
stale chain does not exist. A widget test can be green about a bug that only
exists in the real window. Walk up to the window activating each layout before
resizing.

### Legibility

`src/legibility.*` — `Legibility`, the app-wide legibility preference
(`display/legibility`, default off). It is no longer the only thing this app
stores outside a game's own group: `audio/muted` and `audio/volume`
(`sound.cpp`), `donate/ask`
and `donate/launches` are app-wide too, and `hubwindow.cpp` writes
`window/geometry` through `geometryKey()`, `saved/<game>`, per game, through
`saveKey()`, and `hub/filter` and `hub/favourites` through `filterKey()` and
`favouritesKey()`. The self-updater writes `update/auto`, `update/lastCheck`
and `update/skipped`, in the downloads that carry it. **Anything sweeping stored state — a settings
reset, a migration — has every one of those families to handle, PLUS every
per-game group**: `scores.cpp` writes `<game>/best_*` keys and Canasta keeps its
House set under `canasta/house/` and its target under `canasta/target`, so a
reset that clears only the app-wide families leaves a rule set and a score table standing, and getting it wrong is quiet: clearing the donate
switch but leaving the counter at 149 fires the prompt on the very next
start, and leaving `saved/` behind resumes games a "reset" was meant to
forget.
A singleton like `Sound`, but
broadcasting: games are built lazily and live for the session, so one built
before the switch moved would never learn without the signal.
`docs/specs/GHUB-0017-legibility-switch.md` is the contract. **Every
per-game pass has shipped** — Canasta (GHUB-0038) and Sudoku (GHUB-0039)
first, both described in § Canasta and § Sudoku, then twelve more as GHUB-0071,
and each game since with its own code.
**A pass does not have to be a caption, and three games' are not.**
Four shapes cover every game. **The rest reserve a band and draw a caption.**
**Hearts draws a caption but reserves nothing** — it puts the sentence in the
gap that already exists between the trick and your hand, because its hand is
anchored to the bottom and a band would take space off the cards instead.
**Pinball grows what it already says** rather than adding a caption: the
backglass and both labels on it, together. And **Canasta and Sudoku predate
the caption entirely** — Canasta's pass is a raised minimum size and Sudoku's
is bigger pencil marks, both in their own sections. What is required is that the
game answer the switch, not that it answer in one particular shape.

**Canasta, Sudoku and Hearts reserve no band, and neither Canasta nor Hearts
may ever be given one**: Canasta's melds clear `kFaceMinWidth` by 0.4 px and
Hearts' trick by 1.2, and a band comes off the height each of them solves its
card width from. Sudoku draws no cards, so it has no such floor.

What holds that true is not the count: `tests/uitest.cpp` walks the games the
hub can open, renders each at its own smallest size with the switch off and
on, and asserts the picture changed and then went back. **A game
added without a pass reddens that block**, which is the point of it — it
lands in `silent` if it holds still, and fails the `deactivate()` assertion
if it does not. **Sudoku is excluded by name**, because its pass grows pencil
marks and a freshly generated board has none, so all three renders match at
any window size; its own block puts a mark in every cell that will take one
before asserting.

**The caption band is a FIXED height — two lines of the caption font plus its
plate, `fm.height() * 3.1` — and it is capped, and both are load bearing.** A
band sized to the current sentence would resize the board every time the
sentence changed length, and a board that jumps between moves is
worse than a slightly smaller one. The cap — 22% of the surface's height — is the
Windows lesson again in a new place: the band comes off the height a card game
solves its card width from, and `fm.height()` is a property of the platform's
font, not of this code. `windows-2022` under the offscreen platform has no font
environment at all, so an uncapped band would be far wider there than here and
could drive a card below `CardArt::kFaceMinWidth` on a runner and nowhere else.
A capped band can be narrower than the sentence needs, and then the caption
just overlaps a little; a faceless card cannot be recovered from.

### The donate prompt

`src/donate.*` and `src/donatedialog.*` — the one place the app asks for
money, reached from Help → Support this project and from the every-150th-
launch prompt. **A `--game` launch advances the count and shows nothing** —
a startup prompt is an interruption, but one landing on your turn is a
different thing — so a launch that skips the prompt is deliberate rather
than an off-by-one. `donate::launchOwesPrompt` is pure so the off-by-one everyone
remembers is checkable without touching stored settings; the counter is per
process, written as it is read, so a killed process still counted. The links
themselves are generated, never written — see below.

**The three donate URLs are generated from `.github/FUNDING.yml` at configure
time and must never be typed into a C++ file.** That YAML is already GitHub's
sponsor button, so it is the copy that stays maintained; a list in a .cpp is a
second copy that drifts the day one link changes, with nothing to catch it.
`CMakeLists.txt` writes `funding.h` from it and **stops the build on a funding
key it has no rule for** — a dropped link otherwise looks exactly like a working
build. A uitest check counts the keys back out of the YAML as a second guard.

**A new platform's rule goes in `gameshub_funding_entry()`, not under
`custom:`.** The handle-to-URL stems (`https://github.com/sponsors/`,
`https://www.patreon.com/`) do live in `cmake/funding.cmake`, because
FUNDING.yml stores account names rather than addresses for the platforms GitHub
knows — so the ban above is on C++, and that function is where a rule for
`ko_fi:` belongs. Routing it through `custom:` does not work either: the rule
reads one URL from a `custom:` line, though GitHub's `custom:` key takes a list,
so a two-entry list stops the build whether it is quoted or not. The `funding`
ctest case locks that. Widening the rule is the fix if a second custom link is
ever wanted.

### The self-updater

`src/update/*` — the downloads' update check and Linux self-install
(GHUB-0043). The design, its invariants and its tests are
`docs/specs/GHUB-0043-self-update.md`; this records where it sits.

**It is split the way a game is.** `updatelogic.*` and the Ed25519 verifier
are QtCore-only and read no stored state, so the self-test drives every rule
in them. They are kept out of `GAME_CORE_SOURCES`, in a library of their own,
because `gameshub_core` is linked into every `gameshub`. `updater.*` and
`updatedialog.*` hold the network, the dialogs, the swap and the relaunch.

**Only `GAMESHUB_UPDATER` builds it into the app, and only `main()` starts
it.** `release.yml` and `ci.yml` turn the switch on. Every other build has no
update code, which CI's Linux leg checks with `nm` on a default build. The hub
knows nothing of it beyond `HubWindow::addHelpAction()`; Preferences shows its
switch only when `update::Updater::active()` names one.

**`src/update/updatekey.h` ships empty**, and an empty key makes every install
inert. `release.yml` parses that file's key line, so its form is fixed by the
spec's § 4.3.

## What may depend on what

`CLAUDE.md` § Core rules owns the rule that a rules core never includes a
widget, and says what else keeps a file out of the core. This section records
how that split came to hold, and the edges between the other parts.

**The split now holds for every game.** `GAME_CORE_SOURCES` in `CMakeLists.txt` is
the list of record; `gameshub_core` is built from it and `gameshub_selftest`
links that — so a rules check for any game can be written straight into the
self-test. Six games held their rules
inside the widget until GHUB-0066 closed on 2026-08-25 (Klondike, Spider,
FreeCell, Pyramid, Snake and 2048); the split found two shipped bugs that
nothing could have caught while it did not hold, GHUB-0125 and GHUB-0126.

**No game includes `hubwindow.h`.** Only `src/main.cpp` and the hub itself do,
so a game reaches the hub only through what `GameView` declares.

## What every part does the same way

Each of these has one home:

- **Teardown when the hub leaves a game** — § The game contract.
- **Answering the legibility switch** — § The game contract, for how a game
  hears it; § Legibility, for what a pass may look like.
- **Randomness** — `dealSeed()`, as a member initialiser. `.claude/rules/shots.md`
  owns that rule, beside `--seed`.
- **Words a player reads** — every one goes through Qt's translation lookup,
  and anything a program reads instead carries `// untranslated: <reason>`.
  `docs/specs/GHUB-0161-translatable-text.md` owns the rules; the
  `translatable` ctest case enforces them.
- **Playing without a mouse** — § The game contract. A new game that takes
  keys sets `Qt::StrongFocus`; nothing else makes `setFocus()` work.
- **How lively effects are** — `src/effects.h` (GHUB-0418). A game keeps its
  full-strength shake, flash and burst figures and passes each through
  `effects::shake`, `effects::flash`, `effects::particles` or
  `effects::motion` (a squash, lean, hit-stop or streak) as it uses it,
  never storing a scaled copy, so the Preferences choice shows on the next
  frame. Off stills the picture and throws no bursts, but keeps a fainter
  flash: that flash is what still says a hit landed. A new effect, hit-stop
  included, reads this helper rather than adding a switch of its own. It is
  stored under `display/effects` as a word, and Full is the default.
- **A piece settling and a good move glinting** — `src/settle.*` (GHUB-0449).
  A view keys its places by number and hands over a function that says where a
  key lies now, so a resize strands nothing. It asks `scaleAt()` as it draws a
  piece, paints the glints itself, under any digit the player reads, and calls
  `clear()` wherever the position is replaced or the hub leaves. Nothing waits
  for either. A glint is for a move of yours that went well, never the
  computer's: a capture, a card reaching home, a line completed, a field
  cleared. Sudoku's is for a line with no digit twice, not a right one, or it
  would give an answer away. Cards settle by their flight's own path instead,
  in `cardflight::settlingPositionOf()`, in the time the flight already took.
  Both read `effects::motion`, so Off plays neither. 2048, Snake, Twisty Cube
  and Canasta have touches of their own and do not use it.
- **Saves** — below.

### Saves

**A game's save is the moves that made it, not the position it reached** —
where the game keeps a history at all. Chess saves its move list and replays it
through `ChessGame::play()`, which rebuilds the board, the undo stack and the
position keys threefold repetition counts from one list; storing the position
instead would need a second copy of each, free to drift. Each move is matched
against `legalMoves()` on the way back in, so the file supplies from/to/promotion
and the generator supplies the castling and en-passant flags — a save that is
not a game this build would play is refused rather than half-loaded. Canasta
cannot do this (it has no move log, so its engine serialises directly, and its load checks each card against the pack), which is
why the two look different; prefer Chess's shape when a game offers the choice.

**A game with no move log saves the table, and then the PACK is what re-checks
it.** The four solitaires keep piles rather than moves, so there is nothing to
replay against the rules. What stands in for that is `cardcodec::matchesPack` —
Klondike and FreeCell never take a card out of play, so the whole deck must come
back, nothing missing and nothing doubled, and Klondike's foundations and face-up runs in order. Spider, Pyramid and Hearts do remove
cards (a harvested run, a matched pair, a collected trick), so they get
`fitsPack` plus a count of their own — Spider's stock is whole rows of ten; Hearts' is that hands plus the cards on
the table equal fifty-two less four per trick collected, without which a blob
restores a full hand into the endgame, and the short seats are the ones that played to the trick, in turn. Without that check a corrupt blob
restores into a deal that cannot be won, and the player finds out an hour later.
Minesweeper, Reversi, Draughts, Sudoku and 2048 have no pack at all, so what
stands in is the check their `restore()`/`load()` makes, refusing a board the
game could not have reached, in a core in all five cases since GHUB-0066 split
the last of them out: the mine count must match the level and
the numbers are recomputed rather than read, a Reversi board must keep its four
centre squares filled, a draughts piece may not stand on a light square nor a man uncrowned on its crowning row, a
Sudoku solution must be a completed grid that every clue agrees with and no other fits, with no pencil mark under a digit, and
every 2048 tile must be a power of two (and the view refuses a stuck board). **A drag is the other half:** a run
lifted in mid-drag has been erased from its pile and lives in `m_drag` until it
is dropped, so each `saveState()` writes it back onto the pile it came from —
otherwise closing the window with a card in hand loses it, and the pack check
then refuses the save it just wrote.

## The stack, and what it rules out

C++20 and Qt 6 Widgets, at least Qt 6.5 (6.6 for a build with the
self-updater), built with CMake. `CMakeLists.txt`
declares all three. Multimedia plays the sounds. Concurrent runs the
computer's search in Chess, Draughts and Reversi off the main thread. No
runner-up was recorded when the project started.

**It rules out QML.** No Qt Quick module is linked, so every game paints its
own surface in a `paintEvent`.

**It includes MSVC.** CI's Windows leg builds with it, so the code has to
compile there as well as under GCC. `.claude/rules/code-traps.md` lists
what that has already cost.

## Close calls

No ADRs yet, and `docs/decisions/` does not exist. Each decision taken so far
sits with the part or game it shaped.

## The games

Each section opens with the game's rules core, which is listed in
`GAME_CORE_SOURCES`, and its view.

### Cards

Shared by the card games. Core: `card.*`, `cardcodec.*`. View: `cardart.*`,
`cardflight.*`. All in `src/cards/`.

`cards/card.*` (deck building; `makeDeck(decks, suitsUsed,
jokers)` is what gives Spider its difficulty and Canasta its 108-card pack)
and `cards/cardart.*` (shared drawing, so the card games look like one deck).
A joker is rank `kJoker` = 0, which sorts below every real rank and so never
collides with the arithmetic other games do. `Card::deck` records which pack
a card came from and decides only the colour of its back — Canasta shuffles
two packs together, so its stock shows red and blue backs mixed the way a
real table does. It is deliberately outside `operator==`: two red kings are
the same card whichever pack they came from. `cards/cardcodec.*` is the third
shared piece: piles in and out of a `QDataStream`, plus `fitsPack` /
`matchesPack`, which are what a table-based save has instead of Chess's
legal-move check — see § Saves.

**Card art is cached, and the cache key must decide the picture completely.**
`CardArt::paintFace`/`paintBack` snap a card to whole device pixels, draw it
once and keep it. Each of the following cost real time to learn. **The key is
computed from the SNAPPED size and the card must be drawn at that same snapped
size** — key on the rounded size while drawing at the exact one and two rects a
fraction of a pixel apart share an entry, so whichever drew first decides the
picture and a frame after an eviction differs from the same frame before one.
`cardArtKeyDecidesThePicture` is the guard. **Key on the card, never on the
padded pixmap**: the padded pixel size is a `std::ceil` away, and a product
landing a fraction above a whole number rounds up — so at a fractional device
pixel ratio, which is what a 150% desktop scale gives, two cards a whole device
pixel apart keyed the same. Ratios of 1 and 2 divide exactly and never show it,
which is why every check written before that one passed against it.
**The shadow padding must be a whole pixel**, or the card sits at a fractional
offset inside the pixmap and every line
antialiases differently. And **a rotated FACE is never cached** — resampling
softens it, and this game is read by pip pattern. Rotated backs are cached
because there is nothing on a back to read.

**Card corner text needs room for two characters and a descender.** A box half
a card wide clipped "10" to a stray stroke and cut the tail off "Q".

**A suit on a card is drawn, never typed** (GHUB-0064). `suitPath()` in
`cardart.cpp` holds the four outlines, each fitted to the ink box of the Noto
Sans glyph it replaced. A font's suit character changes weight and shape by
platform, and draws as a box where no font has one — and the pip pattern is how
a card is read here. `suitSymbol()` stays for a suit written beside words.
`tests/uitest.cpp` checks that a pip does not change with the painter's font.

**`CardArt::paintFace` stops drawing the face below `CardArt::kFaceMinWidth`
(46) pixels wide** and leaves
only the corner index, because pips are unreadable smaller than that. That
constant in `cardart.h` is the number's only definition, and
`scripts/legibility-check.py --thresholds` fails if any other source states it
as a literal. It runs as the `legibility` ctest case rather than by hand. A game holding the threshold must hold it at the **smallest scale
it draws a card at**, not at 1.0 — Canasta's melds at 0.74 need `cardWidth()`
≥ 62.2, not 46. Anything
drawing cards at reduced scale — Canasta's melds are `kMeldScale` = 0.74, its
opponent hands 0.8 — gets a stack of
slivers rather than cards, and has to name them some other way. The melds carry
a "K ×5" badge for exactly this reason. Check the width before assuming a face.

**The five card games besides Canasta do not need a size pass, and the floors that say
they do are unreachable.** Measured, not assumed: every card view calls
`setMinimumSize(<ThisView>::minimumSizeHint())` in its constructor — qualified
by the class on purpose, since an unqualified virtual call there can only ever
reach this class's override anyway and saying so is what stops it reading as a
missed dispatch — so the smallest card each can actually
reach — at its smallest window, **with the legibility switch on** — is Klondike
67.9, FreeCell 59.4, Spider 54.2, Pyramid 49.0, Hearts 47.2 and Canasta's melds
46.4, all clear of `kFaceMinWidth`. **The band is subtracted only by the four
that reserve one**, so Hearts' and Canasta's figures carry no band cost at all
and would not survive one being added. **Hearts' figure was 52.5 until its
`smallestCardWidth()` was corrected**: it reported the hand card, and Hearts
draws the TRICK at 0.9 of one, so the published floor was overstated by that
factor. **Pyramid's was 52.1 until its height budget was corrected** to the fan
step its painter actually uses. Both are now the narrowest here after Canasta.
Klondike and Spider reserve a band and are still decided by their width at their
smallest windows, so it costs them nothing there. FreeCell joined that list on
2026-08-21 (GHUB-0083): its height budget had been assuming a column of about
two cards of fan against a deal of seven, so before the fix it was never
height-bound and the deal ran under the plate instead. `cardsKeepTheirFaces` in
`tests/uitest.cpp` prints all six every run, so these are readings rather than
history.

**A card game with animation must not let the model and the picture disagree.**
`cards/cardflight.*` is the shared way to animate a card, and Klondike, Spider,
FreeCell, Pyramid and Hearts use it; Canasta predates it and keeps its own copy
in `CanastaView`. Chess and Draughts borrow its timing and easing to slide a
piece, measured in squares rather than pixels, so a slide holds no pixel
destination for a layout change to strand. Reversi borrows only the timing, to
turn a captured disc over where it lies. Each flight carries where it is going, and the destination skips
drawing that card until it lands (`cardflight::suppressAt()`, Canasta's
`suppressed()`); otherwise a card in the air is also drawn at its destination
and the eye sees it twice. **The match is CONSUMED one per flight** — the
`consumed` scratch passed to `suppressAt()`, or `CanastaView::m_consumed`,
marks a flight the moment it answers, so a second identical card in the air
finds the next unmarked flight rather than the same one. Without that, two
identical cards arriving together suppress both destination copies and one
card disappears; Canasta shuffles two packs and `Card::deck` sits outside
`operator==`, so identical cards in flight together are routine here rather
than exotic. **A caller owes three things.** Size that scratch to the flights
and zero it at the top of every `paintEvent`. Clear the flights whenever the
layout moves — a flight's destination was captured when the card left, so it
would otherwise land where its target used to be. And a game whose deal
animates answers `hasPendingAnimation()` from its flights, per § The game
contract. A card making two journeys in a row — a dealt Spider card that
finishes a run, then leaves with it — sets `Flight::appearsWithin` on its
second leg, so that leg is not drawn waiting while the first is on its way.

**Every solitaire's Hint is a rules call and a shared picture** (GHUB-0438).
Each table's `hint()` picks a move by a fixed order of preference and names
why with a `HintWhy` (`cards/hint.h`), so the self-test can check the
reason, not just the move. `cards/hintglow.*` words the reason and draws it:
a ring round the card, then round where it goes, then both, and the sentence
on a caption plate. The plate's font is `HintGlow::sentenceFont`, a share of the
surface rather than the status caption's 20-point ceiling, and each view's
`hintArea()` is the felt below its cards and clear of its stock, where the font
steps down to fit (GHUB-0453). FreeCell's columns reach the foot of the window
at 4K, and Klondike's can in play, so each offers the felt under each run of neighbouring columns and the
strip right of the last, and `HintGlow::roomiestArea` takes the one where the
sentence is largest (GHUB-0455, GHUB-0458). The keyboard cursor is hidden while a ring is
lit. The rings sit outside the card and never resize it. A
hint must never send the player round in a circle: Spider's never empties a
column while the stock still has rows, and FreeCell's parks only a lone card,
because the next hint undid either one. `solitaireHintsAreLegalMoves` follows
hints to the end of many deals of each game and fails on a loop.

**A solitaire's win and its statistics are two shared view helpers**
(GHUB-0440). `cards/solitairerecord.*` keeps the figures in the game's own
settings group, under `stats_` and `best_` leaves so `Scores::clear()` takes
them; a deal counts from its first move, a deal given up breaks the run, and a
game resumed from a save cannot set a best time. `cards/wincelebration.*`
throws the finished cards and paints the panel; it takes the owner's keys and
clicks through an event filter, so a view only starts it, paints it last, and
asks `shownOn()` how many foundation cards are still there. Each frame updates
only the falling cards' bounds, and each face is drawn once into a pixmap.

**Winnable Deals Only deals, searches and keeps or deals again**
(GHUB-0439). `klondikesolver.*` and `freecellsolver.*` are depth-first
searches with a node budget that leave out rarely needed moves, so only
"winnable" is a proof. `dealWinnable()` runs many small searches, one per
deal, rather than one large one: most winnable deals are proved in a few
hundred positions and a few need a million, so a small budget finds a proof
within a couple of deals and bounds the wait on the UI thread. The cost is a
lean towards deals the search finds quickly. `solversFindRealWins` plays
every proof out on the real table.

### Chess

Core: `chessboard.*`, `chessai.*`. View: `chessview.*`, `chessart.*`. All in
`src/chess/`.

`chess/chessboard.*` is the rule set, wrapped in `namespace chess`
because the draughts core already owns `Side`, `Piece` and `Square` at global
scope and the self-test includes both. `Board` is the position alone —
fixed-size, heap-free, copied per search node — while `ChessGame` adds the
position history that threefold repetition needs, so the search never carries
it. `chess/chessai.*` is negamax with alpha-beta, quiescence and iterative
deepening. `chess/chessart.*` paints the pieces and is shared with the hub
tile. `ChessView::advance()` is the single point that moves the game on.

**Alpha-beta only resolves the BEST move's score exactly.** Every other root
move comes back as an upper bound, and a bad move whose search fails low can be
reported level with the best one. Chess's Easy and Medium levels pick at random
among moves within a few centipawns of the best, so they search a full window
at the root (`rootScores`'s `exact` flag). Hard plays only the top move and
keeps the narrow window, so `rootScores` rotates the move that actually raised
alpha to the front — without that, Hard was playing `Nf3-g1` from a normal
opening because a fail-low tie sorted to the front. The
observable symptom is an engine that is strong in tactics and absurd in quiet
positions, which reads as a bad evaluation rather than a bad window.

**Easy and Medium slip the way people do, and never by playing a move they can
see is bad** (GHUB-0445). `planFor()` holds each level's chances. Before a
search the seed settles whether this turn looks a move less far ahead, and
which enemy pieces are overlooked: the search then leaves out that piece's
captures in answer to the move, unless it stands next to what it would take or
is only taking back. Pawns are never overlooked. Easy also counts a capture
for more than it is worth. Own captures and a mate in one are always seen,
because the slips touch only the look-ahead and the opponent's answers. Hard
takes none of this path, and the recorded-games check holds it to that.

**A chess move generator is proved by perft, not by eyeballing.** Counting
every leaf to a fixed depth and matching the published totals for a handful of
reference positions catches castling-through-check, en-passant and pin bugs
that no amount of playing will surface reliably. `chessMoveGeneration()` in the
self-test checks four positions and runs in about 20 ms.

**The engine is bounded by a node budget rather than by depth alone.**
`planFor()` in `chessai.cpp` sets one per level; Hard answers a middlegame
in a fraction of a second. Raising the depth without raising the budget
does nothing, and raising both makes the opponent slower to answer. A pass
that runs out of budget is thrown away whole, so Hard does not start one it
expects not to finish, judging by how much the last pass grew (boards-18). **The
search runs on a worker** (`QtConcurrent::run`, watched by a
`QFutureWatcher`), so a long one no longer stops the window repainting —
GHUB-0047 moved it. What the budget buys now is the player's wait, not the
frame rate.

**Chess, Draughts and Reversi share one Hint, given in three presses**
(GHUB-0443): which piece, where it goes, why. `src/boardhint.*` holds the
steps, runs the search on a worker thread, and draws the rings and the plate.
The move is the strongest level's, at a fixed seed, so asking twice names one
move. The reason comes from the core: `reasonFor()` in `chess/chesshint.*`,
`draughts/draughtshint.*` and `reversi/reversihint.*` walks a fixed order of
reasons and gives the first one the board bears out. When none holds, the
sentence says only that the search liked the move best. A new reason needs its
own check there; the self-test asks for reasons over whole random games and
tests them a second way. The rings and words are not timed, unlike the
solitaires': they stay until `advance()` clears them. The plate goes beside
the board. In a window with no room there it stands on the board, where it
hides the fewest numbers or pieces and, while there is another place, no ring.

**Chess and Draughts share the column beside the board** (GHUB-0444):
`src/boardside.*` holds the three switches (move dots, taken pieces, move
list), places the column and paints it. `BoardSide::place()` uses free room
first, then moves the board over, then makes it smaller, never below
`kSmallestShare` of its full size or `kSmallestCell` pixels a square. Past
that there is no column and the board stands as it did. A hint's words take
the foot of the column, so the board never moves for one. The view hands over
its pieces and notation; nothing in `BoardSide` knows either game. Chess works
both lists out from `ChessGame`'s history, which its save already replays.

### Reversi

Core: `board.*`, `ai.*`. View: `reversiview.*`. All in `src/reversi/`.

`reversi/board.*` is the rule set, funnelled through
`Board::ray()`, which walks one of eight directions and returns how many
discs are bracketed. `reversi/ai.*` is negamax with alpha-beta over copied
`Board`s (`Board` is a value type and the search relies on that). Depth is
1/4/6 by difficulty. `ReversiView::advance()` is the single point that moves
the game on — player move, engine reply and forced pass all route back into
it. Change flow there, not by adding a second path.

### Draughts

Core: `draughtsboard.*`. View: `draughtsview.*`. Both in `src/draughts/`.
The Hint and the column beside the board are described under § Chess.

`DraughtsRecord` (`draughtsrecord.*`) keeps the moves from a known position and
works the taken pieces out by playing them again. The save carries it from
version 4, ahead of the cursor. The board is still what a save is believed on:
a record that does not lead to it is dropped, and the list then starts at the
save, as it does for an older save. The squares show their numbers while the
move list does, because the list names moves by them.

### Noughts and Crosses

Core: `noughtsboard.*`. View: `noughtsview.*`. Both in `src/noughts/`.

`noughts::bestMoves()` is negamax with alpha-beta over the whole tree. A win
scores more the sooner it comes, so Hard takes a win at once rather than
playing on. Hard picks at random among the best moves. Easy plays a random
cell half the time and a best move otherwise. The self-test follows every best
move against every reply, with Hard moving first and second, and asserts it
never loses.

You are always the crosses, and who opens swaps every game. The opponent —
Easy, Hard or Two players — is stored under `noughts/opponent` when chosen,
and a save carries the game's own without writing that key.

**The sentence under the board is drawn whatever the legibility switch says.**
In a game for two people it is what tells them whose go it is. So the caption
plate carries only the session's score: `captionText()` is overridden, and
the plate would otherwise repeat the sentence.

A finished game waits on the board. A click or Space starts the next, and no
dialog opens, because a game lasts seconds.

### Sea Battle

Core: `seabattlegame.*`. View: `seabattleview.*`. Both in `src/seabattle/`.
The name is never the trademarked one, and the look, ship names and words are
this project's own.

`seabattle::Game` holds both sides' `Waters`: a fleet and the shots that fell
on it. **The computer chooses from `Sightings` alone**, which is what its shots
found and which ships it sank, so `chooseShot()` cannot read a hidden ship.
The self-test proves it by play: two fleets that differ only where it has not
fired get the same shots until one finds the difference. Easy fires at random
and then at the open ends of its hits until the ship sinks. Hard counts, for
each unknown square, the ways a ship still afloat could cover it, weighting
ways through an unexplained hit, and fires at the highest count.

With Salvo a side fires one shot a turn for each of its own ships afloat. The
shots land one at a time rather than together, so each is said as it falls.

**The save is the two fleets and the shot list**, replayed through `fire()` as
Chess replays its moves, so a shot out of turn or at a square already shot is
refused. A fleet still being placed is kept once you have moved a ship. The
level and the salvo switch are settings (`seabattle/level`,
`seabattle/salvo`), not part of the save; a changed switch waits for the next
game unless you are still placing.

**Everything the owner needs is on the play surface.** The sentence under the
seas says where the last shot fell and what it found, and what to do now. The
column beside them lists both fleets, the sunk ships named as sunk. A miss is a
ring and a hit a cross, so the two differ in shape as well as colour; the last
shot on each sea carries gold corners, unlike the keyboard's full gold frame.
Chess's `BoardSide` was not reused for the column: its trays and move list are
titled and sized for taken pieces, and a fleet list is a different table.

### Minesweeper

Core: `minefield.*`. View: `minesweeperview.*`. Both in `src/minesweeper/`.

Mines are laid on the *first reveal*, excluding that square and its neighbours, so the opening click is
always safe and always opens a blank area. The flood fill is iterative; a
recursive one overflows the stack on an Expert-sized blank.

The view draws the lit backdrop and square faces once with QPainter and keeps
them as pixmaps. It shows mines left and time above the board. A timer runs
only while squares open, flags move or the field celebrates a win or bursts
on a loss. These effects never block input. Each move changes the field
immediately, and a fresh field clears all motion.

**One solver lays the no-guess boards and gives the hints** (GHUB-0446):
`minesolver.*`. It is handed a `Sight`, the numbers on show, and has no way to
be given a mine. Its rules go from one number, to two that share squares, to
every mine being found; those are all a no-guess board needs. A hint tries every
layout as well before it says a guess is needed. `noGuessLayout()` moves the
mines the solver sticks on until it does not, for a counted number of tries. If
none works, the board is an ordinary one, `noGuess()` is false, and the view
says so on the field. No-guess times have keys of their own. Each reason carries
the numbers and mines it rests on, and the self-test checks them against the
field over whole games.

### Klondike, Spider and FreeCell

Klondike is the tile named Solitaire. Cores: `src/klondike/klondiketable.*`,
`src/spider/spidertable.*`, `src/freecell/freecelltable.*`. Views:
`klondikeview.*`, `spiderview.*`, `freecellview.*`, each beside its core.

Klondike and Spider both keep piles as
`std::vector<Card>`. A drag asks the core to `lift()` the run, draws the view's
copy in `m_drag`, and hands a failed drop back with `putBack()`. Card width is solved from the row cost
(`7w + 6·gap` for Klondike) — assuming a fixed pixel gap pushed the last
column off screen.

**All three cores own the LIFT, and two of them keep the run**, which is
deliberate. Klondike and Spider turn over whatever a run was covering when it
lands, so the drop has to know where the cards came from; keeping the run in the
table (`m_held`, and `held()` to read it) means the view cannot tell it wrong.
FreeCell hands the run back because it uncovers nothing, and keeps only the
column it came from. **In all three the undo snapshot is
banked when the run is LIFTED, never when it is dropped** — the drop happens
after the cards have left their pile, so a snapshot taken there is of a table
they were never on. That is GHUB-0126, and it lost the card in two of the three.

**A card size solved against the DEAL is not solved against play, and the
answer is a tighter fan rather than a smaller card.** Klondike, Spider and
FreeCell all size their card for the board they deal; a column then collects
cards — a king and its run onto an emptied column is routine, and turning a
face-down Klondike card more than doubles its step. Sizing for the worst case
instead would take width off every card at every window whether or not any
column ever grew, which is the wrong trade for a game read by pip pattern. So
each compresses an overlong column: FreeCell caps its single step, Klondike and
Spider scale the whole column, which is what keeps the ratio between a
face-down and a face-up step — the thing that says at a glance how much of a
column is still to turn. Each has `deepestColumnBottom()` and
`roomForColumns()` so a test can ask; no rendered picture answers it, because a
card under an opaque caption plate looks like one that is not there. Their `std::max(30.0, …)` … `std::max(34.0,
…)` floors read alarming and no window can drive them there. Canasta was the
only game drawing faceless cards, and only in its melds: the opponents' hands
are drawn at 0.8 but face **down**, so the threshold never applied to them.

### Pyramid

Core: `pyramidtable.*`. View: `pyramidview.*`. Both in `src/pyramid/`.

### Sudoku

Core: `sudokugrid.*`, `sudokusolver.*`. View: `sudokuview.*`. All in
`src/sudoku/`.

**One solver rates the puzzles and gives the hints** (GHUB-0447).
`sudokusolver.*` knows the techniques a person uses, in the order of the
`Technique` enum, and never sees the answer. `generate()` digs puzzles until
`fitsLevel()` accepts the hardest technique one needs. `holds()` checks a step against the grid from scratch, and the self-test
asks for every technique at every position of seeded puzzles. A hint is the
steps to the next digit, less those the digit does not need. When a hint rules
notes out, the grid shows the notes it reasons from until it is put away. An old
save can hold a puzzle past these techniques; there the hint names the one digit
that lets it be finished, and says no technique settled it.

**Every change goes through `SudokuGrid::change()`**, which is what Undo and
Redo walk: one square's digit, marks and struck-out marks together. Automatic
marks are worked out from the grid, less what the player struck out, so nothing
has to be put back when a digit goes. The player's own marks are kept apart. The
save's history is its tail, and a tail that does not lead to the grid is dropped
without the puzzle.

**A row of digit keys under the grid makes the puzzle playable with the mouse
alone** (GHUB-0223). `cellSize()` takes the row out of the height, and
`boardRect()` centres grid and row as one block, so a layout change moves both.
A click on a key goes through `enter()`, the keyboard's path, so pencil mode,
clue squares and sounds behave the same either way.

**`QPainter::drawText(rect, flags, text)` clips to the rect, so a font is
bounded by its LINE box and not by its ink.** Sudoku's pencil marks are the
case: nine sit in a fixed 3×3 pattern inside one cell, each centred in a cell
third, and at `cell * 0.20` the marks were already close to the largest whose
line box fits that third — so raising the ratio alone clips the top off every
mark and draws a *worse* mark, not a bigger one. `Qt::TextDontClip` hands over
the gap between the ink and the line box, and the legibility pass is what uses
it. The flag is set in both switch states because at 0.20 it changes nothing.
**A font ratio tuned on one machine is not portable, and this one cost two red
Windows CI legs to learn.** A mark tuned to 0.29 of the cell passed here and
failed on `windows-2022`, and no Linux run could have caught it:
`scripts/local-ci.sh` executes `ci.yml`'s own steps, but nothing on Linux
drives the Windows leg.

**Do not reason about it from typographic ratios — that was the second
mistake.** Measured at em 100 the faces are close (this font 0.742 of an em
bold; Segoe UI 0.728, Arial 0.731, Tahoma 0.760 unbold on the owner's Windows
box via GDI+), while the *same* font here measures about 0.685 at the 7-to-11
point sizes a mark is actually drawn at. That gap is hinting rounding the ink
by a whole pixel, not the typeface — so a figure taken at one size says very
little about the other, and comparing a large-size measurement on one platform
against a small-size one on another says nothing at all.

`.claude/rules/code-traps.md` holds the rest of this story: what the
`windows-2022` runner does to font metrics, and the testing rule it taught.

`SudokuView::markFont()` therefore **solves** rather than scales: one metric probe
fixes the font's ink-per-point, then it steps down until the ink measured at
the size it will really be drawn at fits. `marksFitAt(pointSize)` exists so a
test can ask about a size the view did *not* pick — with the size solved,
"it fits" is true by construction and only "it is the largest that fits" has
teeth. **The test that guards this loops over the machine's own font families**
(locally 0.49 to 0.99 of an em, bracketing anything a desktop would pick), and
putting the tuned constant back reddens it here rather than three minutes into
CI. Reach for that shape whenever a constant is really a property of the
platform's font, not of this codebase.

### Twisty Cube

Core: `src/twisty/twistypuzzle.*` and `twistyguide.*`. View: `twistyview.*`, with the colours,
marks, camera and painting in `twistyart.*`, which the hub's tile shares.

**Every shape is built one way.** `Puzzle::build()` takes a solid's faces and
a list of flat cuts, and splits every face by every cut that crosses it; each
piece is a sticker. A layer is the stickers whose centres lie between two
heights along an axis, and what one step of it does is found once, by rotating
each centre and finding which sticker sits there. Adding a shape is a solid,
its cuts and its layers — nothing else knows which shape it holds.

**The position is the scramble and the turns, never colours.** `encode()`
writes the moves, and `decode()` replays them from solved, so a save — even a
hand-edited one — can only hold a position real turns reach. That is how the
owner's "every one must be solvable" holds. `twistyEveryScrambleSolves` plays
each scramble back in reverse and checks it solves.

**A mark is printed on its sticker.** `markUpAt()` is the way up of the mark
now at a position, turned with every turn that carries it, so a centre that
stays put still spins with its face. Owner's call, 2026-11-18: marks lie on
the sticker at its angle, never turned to face the player.

**The drawing needs no depth sort.** With no layer turning, the puzzle is
convex, so every surface facing the eye is seen whole. With one turning it is
three convex pieces along the turning axis — below, the layer, above — drawn
far to near, each with the cut faces that close the gap. `paintPuzzle()` holds
both cases.

**The puzzle already holds a turn while it is shown turning.** `startNext()`
applies the move at once, and `spin()` draws the layer turned back by what is
left of it. So `deactivate()` and `settle()` finish a turn by dropping the
animation, and `hasPendingAnimation()` stays false.

**A drag and Shift and an arrow are one press.** `TwistyView::turnFrom()`
takes a sticker and a screen direction, tries each layer the sticker turns
with, and picks the one that moves it most nearly that way. A layer whose
axis runs through the sticker's own face only spins it on the spot, so it is
left out; where two layers move it alike, as the pyramid's tip and the tip
with its layer do, the smaller wins.

**The guide** (GHUB-0448). `twistyguide.*` in the core works out the next turns
for the 3×3 from the position alone, layer by layer, so it can start anywhere.
Turns come in sets, and a set carries what it is for: the view's words are
true once the set's last turn is made. `follow()` is told every turn. The one
asked for moves it on; a different one between sets starts it again from there;
part-way through a set, when finished pieces are out of place, it is taken back
first. `turnArrow()` lays the arrow on the turning layer's edge, over the faces
in sight, so it shows for a side facing away too, and a drag along it makes the
turn. A layer seen end on has no edge in sight, so there it curves round the
cube. A solve the guide has shown one arrow in sets
no best time (GHUB-0465): `showGuideWords()` marks it, the save carries the
mark, and a new scramble clears it.

**Drawing speed.** Each mark's path is built once and cached, and each
sticker is a filled rounded shape rather than a polygon rounded with a wide
pen: both were measured as the cost of a slow frame. `--bench` times the
twelve-sided shape, which has the most stickers.

### Mahjong Solitaire

Core: `mahjongboard.*`, with the tiles themselves in `mahjongtiles.*`. View:
`mahjongview.*`, which draws each tile's markings with `mahjongart.*`. All in
`src/mahjong/`. The tiles and their art are shared with four-player Mahjong;
a change to either shows in both games.

**Every deal can be cleared because it is built by playing it.**
`Board::fill` starts from the empty places, takes any two that are free, and
puts the next matching pair there, until the heap is full. Taken in that order,
the heap clears, and `solution()` keeps the order so the self-test can play it
back through `take()`. A full heap fills within a few tries; Shuffle runs the
same fill over the tiles and places left, and gives up honestly when no fill
exists, such as two tiles left with one on the other.

**The heap comes in four shapes** (GHUB-0442): Steps, Four Towers, Causeway
and Crossroads, each drawn as rows of `#` per layer in `buildLayout`. Every
shape holds the whole set on Steps' footprint, twelve tiles by six, so no
shape makes the tiles smaller, and `fill` deals each one the same way. The
save carries the shape from version 2; a version 1 save is in Steps, whose
slot order never changes. The choice is stored as `mahjong/shape`.

**The heap is laid out in half-tile units**, so a tile on an upper layer can
lie across two rows below it. A layer's tiles step up and left by a depth
step, and a raised tile casts a shadow on the layer below. That shadow is what
tells the layers apart.

**The tiles are drawn for the owner, who reads by pattern.** The three suits
are circles, bamboo sticks and red diamonds, each in the pip pattern a playing
card uses for that count, with the number in the corner as well. Traditional
sets mark the third suit with Chinese characters, which would be small print
here and need a font Windows' offscreen runner does not have. Winds carry a
letter and an arrow pointing that way on a map. The dragons are a flame, a
tree and an empty frame, so no two honours share a shape. Flowers and
seasons carry a coloured band round the inside, since any two of one family
match. Shading the tiles that are held is a stored choice, `mahjong/dimHeld`,
on by default.

The save is the tiles still in place, not the pairs taken: Shuffle changes
which tile lies where, so a move list would need the shuffles too. What
re-checks it is `Board::restore`, which refuses more of a tile than the set
holds, a group with an odd count left, and a tile lying on an empty place.

### Hearts

Core: `heartsengine.*`. View: `heartsview.*`. Both in `src/hearts/`.

`hearts/heartsengine.*` holds the whole rule set: passing
rotation, the forced two-of-clubs lead, following suit, no points on the
first trick, hearts breaking, and the moon shot (26 to everyone *else*).
`HeartsView` is presentation and timers only.

**A card's width grows with the window** (GHUB-0456): up to 92 px it is
the width that fits a full hand, and past that it takes the smaller of that
and a sixth of the height or so, the most that keeps North's stack and name,
the trick, the caption and the hand apart. The seat names grow with it.
`heartsCardsGrowWithTheWindow` in the UI test checks those four stay apart
at 1390x1130 and 3840x2160.

**The computers' level is per seat in the engine and not saved** (GHUB-0441):
it is a setting the view applies after every load and undo, so a save
format change was not needed. `chooseAiPlay` returns the card and a `Why`
the view words; Medium is the play from before the levels, unchanged.
`cardsGone()` is what Hard counts: the pack less every hand and the trick,
which a player watching the table knows. Undo keeps one engine copy from
before your last card and refuses once the hand is scored.
`heartsLevelsDiffer` prints the ladder; a rung is the same on every run.

**The Queen of Spades breaks hearts here as well as a heart does.** That is a
variant rather than the strictest rule, and it is the one the widely-known
Windows version plays, so it is kept — but it was in the code and in no
document, which is what made it look accidental. **A tie is a tie**:
`winner()` returns the first seat on the lowest total, which is the human, so
ask `winnerIsShared()` before announcing a win or recording a best score.

### Canasta

Core: `canastaengine.*`, `canastaai.*`. View: `canastaview.*`. All in
`src/canasta/`.

`canasta/canastaengine.*` is the rule set, in `namespace
canasta` because `Meld`, `Team` and `Phase` are far too common to leave at
global scope. **Every number the game plays by lives in one `Rules` struct**
— card values, opening minimums, canasta bonuses, what freezes the pile —
because house rules are the norm with Canasta rather than the exception. The
game ships two sets: `Rules::classic()`, which is never edited, and a House
set the player edits in a dialog and which is saved via QSettings. Adding a
house variation should be a new field there, not a branch in the engine.
**A new field owes two more lines**: a plain sentence in `rulesInForce()`,
which is what the Rules in force panel shows, and a mutation in
`canastaRulesInForceNamesEveryRule` — that check flips each field on its own
and fails a field no sentence names, so it catches a wrong sentence but
cannot catch a field added to neither.
**The turn light rides `m_timer` rather than owning one** — this game already
ticks at a frame's pace, so `tick()` steps the cross-fade alongside the
flights and the flourish. It replaced a static glow that appeared at full
strength at once and carried no outline. `advanceForShot` lands the light
after its final `refresh()`, or a `--shot` catches the seat the turns just
moved to half-way through a cross-fade.

`canasta/canastaai.*` is judgement rather than search, so unlike Chess it
needs no work budget. **Its four levels are checked against each other, not
just described** — `canastaLevelsDiffer()` plays four rungs -- each level
against the one below it, plus **hard against easy**, which is not adjacent --
and that is how Hard was caught being weaker than Medium. Any change to one
level has to be re-measured against **every rung it appears in**, which for
Hard is three of the four.
`canasta/canastaview.*` is presentation and timing.

**Canasta's legibility pass raises the window's minimum size; it does not grow
the melds where they stand.** Growing them in place was tried first and cannot
work: a meld card wide enough to show a face makes a seven-card canasta about
130 px tall at the smallest window, and `bandFor()` gives it 107 — the overflow
runs into the stock and discard row above. So `minimumSizeHint()` returns
908×656 while the switch is on, the smallest window at which `cardWidth()`
reaches `CardArt::kFaceMinWidth / kMeldScale` unaided **at every shape the
window can take**, and every card on the table grows together. **The width half
is solved against the WORST inset, not the inset at that height** — `tableRect()`
insets by 2.2% of the shorter side, so once a window is taller than it is wide
the shorter side is the width and the table loses width as the window grows.
Solving it at the minimum height gave 900, and the card then clamped at
908×1000. That is GHUB-0153, and `cardsFitTable()` is asked at a spread of
shapes now rather than at the minimum alone, which is what hid it. **Floor, smallest scale and minimum size move together or
not at all**; `cardsFitTable()` is what asserts the floor never actually has to
clamp, because a clamped card is one the table has no room for. **And the switch
has to put the window back** — Qt clamps the window up to the new minimum and
`HubWindow::rememberPage()` writes that enlarged geometry over the stored one,
so `applyLegibility` keeps the pre-clamp size and restores it on the way out. It
clears `m_flights` first: `Flight::to` is a point captured when the card left,
so a card in the air would otherwise land where its destination used to be.

**Under `noMeldingFirstRound`, `discardRisk` is zero for every rank, so any AI
rule written in terms of it is dead code.** The rule bars melding for one round
and therefore bars taking the pile — `validateTake` refuses outright — which is
what makes a first-round throw safe. But it also means no team has melded yet,
and `discardRisk` returns 0 the moment `theirs.meldOfRank(rank)` is null. So
"the throw is free, dump your most dangerous card" cannot be built on
`discardRisk`: there is no dangerous card to find. What the AI does instead is
drop the whole `safety` accumulator in `chooseDiscard` — every judgement about
handing the pile over, gathered into one variable precisely so it can be
dropped in one place — leaving the hand-value terms to answer honestly. The
only safety term with real force in that window is Expert's `+50 ×
pileRankSources(rank, seat)` (how many other seats threw that rank onto the pile,
weighted by the pack's size), which is why the test that locks this uses Expert and a
king matching the up-card.

**`Engine::meldingAllowed()` and `Engine::discardCannotBeTaken()` answer about
DIFFERENT seats, and the fourth seat of the first round is where they part.**
The first is about the seat playing now; the second about the seat that plays
next, hence its `+1`. The last seat of the round is still barred from melding
while the turn after it — the first seat playing a second time — is not, so it
is the one seat in the round whose discard is live. An AI or a status line that
reads `meldingAllowed()` for "is my throw safe?" gets it right three times and
wrong on the fourth, which is the hardest quarter of a bug to notice.

**Canasta can reach a position with no legal move, and the engine has to refuse
the move that gets there.** Down to one card with no canasta, you may not go
out, and discarding your last card *is* going out — so nothing is legal and the
turn cannot end. The guard is in `keepsADiscard()`, which refuses a lay-down
leaving fewer than two cards unless a canasta comes with it. Without it the
self-test's full games hang rather than fail, which is a much worse symptom.

**Card order that the eye depends on belongs in the model, not the painter.**
A hand fans wild-cards-first and so does every meld, and both orders are made
by `canasta::sortsBefore` inside the engine. That is not a layering slip: the
flights index into `Meld::cards` and into the hand to work out where a card is
flying, so a display order held only in the painter would put the animation in
one place and the card in another. Sort before the flights are built.

### Mahjong

Four players, Hong Kong, Chinese Official or Japanese Riichi rules. Core:
`mahjongtable.*`, `mahjongrules.*`, `mahjongofficial.*`, `mahjongriichi.*`,
`mahjongplayer.*`. View: `mahjongtableview.*` and `mahjongtablewords.cpp`.
All in `src/mahjong/`, beside Mahjong Solitaire, whose tiles and art it
shares. The contracts are `docs/specs/GHUB-0239-four-player-mahjong.md`,
`docs/specs/GHUB-0243-chinese-official-mahjong.md` and
`docs/specs/GHUB-0244-japanese-riichi-mahjong.md`.

**A rule set is a `RuleSet`, and the table never asks which one it has.**
`Hand` deals, draws and settles claims; the rule set says whether chows and
bonus tiles are in play, which hand shapes win, what a hand needs to win, how
it scores, who pays, whether the dealer keeps the deal (`dealerKeepsDeal`),
and what a drawn hand and the game's end pay. **Every Hong Kong number lives
in `HongKongRules`**: `fanValue`, `pointsFor`, `kMinimum` and `kLimit`.
**Every Chinese Official value and exclusion lives in one row table in
`mahjongofficial.cpp`**, one row per pattern, read by `fanValue`, `excludes`
and `fanList()`. **Every Riichi value lives in `mahjongriichi.*`**: one row
table of han concealed and open, and `RiichiRules`' constants,
`basicPoints` and `tierFor`. The rules text reads the values through the rule
set rather than keeping its own copy.

**How the table plays, beyond scoring, is the rule set's `TableRules`**: one
struct of plain values whose defaults are Hong Kong's. Riichi's dead wall,
dora indicators, riichi stake, furiten, several winners, kong limits,
no swap-calling, liability, starting points and length are fields there, so
`Hand` and `Game` ask what to do and never which rule set they have. **The
dead wall is the last fourteen tiles of the shuffled wall**, and a kong's
replacement comes off its end, so the live wall shrinks by one per kong while
the indicators keep fixed places. `Hand::doraIndicators()` says which places.

**The minimum is read against `HandScore::qualifying`, not the total.**
Chinese Official counts flowers in the total and not toward its 8 points, and
Riichi counts dora in its han but needs a yaku without them, so a check
against `total` offers a win the rules refuse.

**The core names a scoring pattern by `Fan`; the view owns its words.**
`MahjongTableView::fanName` and `fanMeaning`, both in `mahjongtablewords.cpp`,
are the one place a pattern becomes words: a name for the end of a hand and
the rules text, and one plain sentence for the rules text. **A `Fan` means one
thing under every rule set that scores it**, so a Chinese Official pattern
that means what a Hong Kong one means reuses it. A new `Fan` with no words
fails the build, since both switches list every value.

**A win is read every way the tiles allow, and the best reading scores.**
`bestWin` tries every shape the rule set allows — sets and a pair, seven
pairs, seven different pairs, thirteen orphans, the knitted hands — every way
the tiles split, and each part the winning tile could sit in, and asks the
rule set to score each. The best is the one that pays most, then the one with
the higher total: under Riichi more han can pay less than more minipoints.
It also counts how many faces would have finished the hand, which the wait
patterns read. The same call answers "may this seat win?" — at or above
`minimumToWin()` — so the button offered and the score shown cannot
disagree.

**The save is the moves, as Chess's is.** A hand is its seed and the moves the
players chose; draws are not moves, since the wall decides them. A game is its
hands. `Game::replay` plays every move back through `Hand::play`, which
refuses anything not in `legalMoves()`, so a save no game could reach is
refused whole. **A rules change can do that to an honest save**, so the save
carries `mahjong::kRulesRevision`, raised with each such change, and a
refused save says on the board whether older rules are why (GHUB-0315). The totals, the dealer and the wind are never stored: they are
what the replay gives — and under Riichi so are the counters, the riichi
sticks, the dora and furiten.

**A claim waits for you, with no clock.** The computers answer a discard at
once, but their answers stay hidden until every seat has answered, so
answering first decides nothing. Win beats a pung or kong, which beats a
chow; two wins go to the first seat after the discarder, except under Riichi,
where every seat claiming Win wins. Only a turn waits out
the computer's pause, `kAiPauseMs`, the same 0.95 seconds as Canasta's.

**The computer plays toward the 3-fan minimum.** `chooseMove` reckons how many
tiles each discard leaves the hand from ready, and keeps tiles that score:
one suit with honours, all pungs, dragons and its own winds. It claims a chow
only when building one suit, since a chow costs the concealed hand's fan. It
has one strength. **Under Chinese Official it plays the same way**: a complete
hand that scores nothing else is a Chicken hand, worth the 8 needed, so its
Hong Kong play wins there too. **Under Riichi it attacks and does not
defend** (GHUB-0256 is the defence): it declares riichi whenever it may, and
claims a set only when the hand keeps a yaku it can finish, since an open
hand with none cannot win. The self-test prints how many hands the computers
win across its seeded games; it requires one in five.

**Everything that matters is said on the table.** The last discard is drawn
large and spelled out under the centre, with who took it for a set. Each
seat's plate carries its wind, the dealer and its running total. The end of a
hand lists every scoring pattern with its fan. The buttons beside your hand
carry their number key.

**Large play holds every face-up tile to `mahjong::kTileMinWidth`** (GHUB-0248,
the owner's ruling of 2026-11-12), in both Mahjong games. Each game's
`minimumSizeHint()` is sized so its tiles clear the floor with the switch on,
and is the same with it off, so turning the switch on never grows the window.
A discard row too long for its line at the floor shows its latest tiles, and
its first slot counts the earlier ones ("+2"). The claim buttons wrap upward a
row at a time rather than cover your plate or your sets, and the extra row
comes out of the centre. `smallestTileWidth()` is what `tests/uitest.cpp`
measures.

### Snake

Core: `snakeboard.*`. View: `snakeview.*`. Both in `src/snake/`.

**The rules step a whole square; only the drawing glides** (GHUB-0435). After
each step the view keeps where every segment stood, and draws each one that
far through the step time, so the picture trails the rules by under a square.
The board and its chequer are drawn once per size into a pixmap, since the
glide repaints every frame. `SnakeBoard::pilot()` steers `--turns` and the
tests that need the snake to reach its food.

**Four ways to play, each with its own best** (GHUB-0436). Walls keeps the
best-score key Snake always had; Wrap, Blocks and Bonus add their own. Blocks
are laid again until the layout is fair: none on the snake's starting lane,
every open square reachable from the head, and none a dead end, so no apple
can land where the snake cannot go. `snakeBlocksAreFair()` checks this over
many layouts.

### 2048

Core: `twenty48board.*`. View: `twenty48view.*`. Both in `src/twenty48/`.

**The rules say where each tile went; the view slides it there** (GHUB-0437).
`slide()` records every tile's square before and after and which pairs
joined, and `spawn()` the square it filled. The view draws the slide, then
the joined tiles' swell and the new tile growing in, from that record. Undo
and New Game settle a push still moving. Before this, nothing in 2048 moved.

**Three to six squares a side.** Four by four saves as it always did
(version 1); another size saves version 2, which carries the size. Each size
has its own best; four by four keeps the old key.

**A die in each tile's corner is the tile's mark besides its colour.** Its
pips count the doublings one to six, and its face which run of six:
`tileMark()`. The number sits below the die's strip so the two never meet.

### Pinball

Core: `pinballtable.*`. View: `pinballview.*`. Both in `src/pinball/`.

`pinball/pinballtable.*` is the simulation in fixed table units
(400×720), scaled to the widget so resizing never changes the physics.
Everything collides as a circle against a fat line segment. `PinballView`
only draws it and feeds input.

**Pinball's launch is calibrated, not guessed.** `minimumLaunchSpeed()` derives
the weakest plunger from the dome height above the lane, so even a limp launch
reaches the play field. The original build used a hardcoded 620 that lifted the
ball less than half way; it fell back down a then-open-bottomed lane and
drained, losing a ball before the player touched a flipper. The lane is now
walled to the floor and a short launch re-parks the ball. `pinballLaunch()` in
the self-test locks this in across all plunger strengths.

**The one-way gate at the mouth of the lane is deliberately never drawn.** As a
visible line it reads as a wall sealing the launch lane — that was a reported
bug, not a theory.

**The soft half of the plunger aims; the upper half adds power** (GHUB-0426).
`launchSpeedFor()` adds speed evenly over the first half of the charge, so the
point where a soft launch first falls moves steadily across the top lanes, and
each lane's rollover sits where one charge, `skillCharge()`, drops the ball.
Move a lane, the dome or the launch and `pinballSkillShot()` says which mark
no longer lands. The rollovers have no walls: a painted lane edge would read
as one, as the gate did.

**Everything the table does that a player should see goes out as an
`Event`** — kind, place, points — and the view turns each into a callout,
sound or spark. A new toy adds a kind and scores through `award()`.

**The table's state lives in the core and is drawn from it** (GHUB-0427): lit
lanes, the multiplier, the drop bank and its reset sweep (`bankSweep()`), the
spinner's angle and the kickback. A drop target rises only once the ball is
clear of it, or the sweep would raise a wall through the ball. Every new toy
has a self-test, and `pinballToysKeepTheBallUp()` measures how often a drop
bank hit drains within 1.2 s against the bumpers, so a target that feeds the
drain shows up as a number. A ball balanced dead on a post's tip is given a
small sideways push: the outlane post made that rest possible, and a
perfectly balanced ball otherwise stays there for good.

**Missions, the finale and the end-of-ball bonus live in the core**
(GHUB-0428). One mission is on offer at a time, in the order of `Mission`,
and each is finished by an event the table already reports, so
`progressMission()` reads what `award()` sends. All four open a finale on a
clock; it ends on the clock or with the ball, and the missions start again,
each worth more by the round. **The lit-lanes multiplier multiplies the
end-of-ball bonus, not every point**: the genre's custom, it turns the
multiplier into a sum counted on the table as the ball ends, and the points
shown at a hit stay the points it scored. **What the player needs to read is
painted on the table**, never only in the status bar: the mission and its
progress below the bumpers, how to launch while the ball waits, the best score
at game over. **Callouts share one band, two lines deep, between the lowest
bumper and the mission lamps** (GHUB-0451): a third line pushes the oldest
off, since more cannot be read while the ball moves, and they are painted
under the balls, so words never hide one. An event says what a callout needs
(a lock carries its number), because the table may have moved on by the time
the view reads it.

**The table holds a list of balls** (GHUB-0429). Each slice moves every ball
through the same collisions, then balls meet each other as equal weights; a
ball that drains or drops into the saucer leaves the list once all have
moved. The ball ends only when the list is empty and nothing waits in the
saucer, so `loseBall()` -- the saver, the bonus, the count of balls -- runs
once, for the last. A locked ball is a count, not a list entry, and the view
draws it in the saucer. The saucer holds only a ball slower than
`kSaucerMaxSpeed`, and `pinballLockReachable()` measures how many shots from
the flippers' reach drop in, so moving it shows up as a number.

**The nudge and the tilt are rules, in the core** (GHUB-0430). `nudge()`
pushes every ball in play and shakes the table by one; the shake settles over
time, and its level alone decides the warning and the tilt, so how often is
safe is a pair of numbers, `kTiltWarnAt` and `kTiltAt`, and not a count kept
anywhere. A tilt kills the flippers and the bonus, and the saver and the
kickback with them, so a tilted ball cannot be rescued; it lasts until the
ball is lost, and `newBall()` clears it. The view only shakes the cabinet,
through `effects::shake()`.

**The view's effects pass through `effects.*`** (GHUB-0431): sparks through
`particles()`, the trail, the spin glint and the points' rise through
`motion()`, the light show's swing through `flash()`. The points themselves
show at every level, being the news of the hit. The clock keeps running after
the last ball for the light show; `deactivate()` still stops it.

**A still flipper takes 2/7 of a landing ball's slide along it** (GHUB-0432).
That is the friction that turns sliding into spin (Gustafsson 2016), and it is
what lets a held flipper catch a ball from the inlane; frictionless, the ball
skated off the tip. It acts on landings only, never on resting contact, or a
ball could not roll down a blade. The self-test measures the rest of the feel
rather than assuming it: no fast ball crosses a blade, and exit speed rises
from pivot to tip until the table's speed cap, which the outer part of the
blade reaches.

### Hold the Line

Core: `holdlinefield.*`. View: `holdlineview.*`. Both in `src/holdline/`.

`HoldLineField` plays in fixed field units, scaled to the widget like
Pinball, and steps itself in fixed slices so a slow frame plays the same as
two quick ones. It reports what happened through `takeEvents()`; the view
turns those into sounds, particles and banners and never decides a rule.

**The look and the sounds are this game's own** (GHUB-0237). The genre is
free; one famous game's name, sprites, colours and march tune are not. So
the attackers are three species drawn here — a jellyfish, a manta and an
armoured pod — the shelters are rounded mounds rather than arches, and the
march is one soft thump with no tune. Check a change against that before
it lands.

**Drawn for slow reading.** Every attacker, bomb and shelter carries a dark
outline and a glow, the backdrop is held dim behind them, and a bomb is drawn
larger than the box that hits, which errs the player's way. The backdrop is
drawn once per size into a pixmap; only the stars move behind the play.

The game waits in Ready until the player moves or fires. `P` pauses, because
Space fires. There is no save. The five best scores are a list under
`holdline/best_scores`, whose leaf starts `best_` so `Scores::clear()` forgets
it too. A finished game waits on the field with the table; a key or click
starts the next, and no dialog opens. Behind it the clock runs only until the
last effect has faded, then stops, as Pinball's does at game over: the stars
stand still rather than repainting the window sixty times a second.

**A hit lands with weight** (GHUB-0433): each species bursts with its own
sound, light for the jellyfish and a heavy clank for the pod, and the picture
holds for a few hundredths of a second, longer for a heavier body. The field
waits through the hold, so it costs the player no time; the Effects setting
scales it, and Off removes it. Quick kills make a chain, scored in the core
and shown under the ground at the left with a bar that drains. The bonus
ship, a coiled shell banded in violet, crosses above the wave on a clock of
play time, not chance, and drops nothing, so no bomb pattern is any denser
for it.

**Waves and pick-ups are rules, in the core** (GHUB-0434). Four formations
take turns (`formationOf()`, `inFormation()`), and a wave marches faster as
it thins against its own starting strength, so a smaller shape is no slower.
Every fifth wave is the Brood Mother over an escort of pods: drawn from all
three species, she sweeps sideways and never descends, and only her glowing
half takes a hit, the side swapping after a few. She is one more bomb source
under the same cap and clock, so her wave is no denser with bombs than any
other; `holdLineBossWaveKeepsTheBombCap()` measures it. Every twelfth
attacker felled, and the Brood Mother, drops a pick-up in a fixed turn
(shield, wider shot, slower bombs), not by chance. Each power runs on play
time only and shows at the bottom right as its capsule and a draining bar;
its effect is drawn on the play too (the bubble, the side beams, a ring on
each bomb).

`advanceForShot` treats a turn as one second flown by a simple pilot, and
clears every effect before it returns. A run it ends is not stored in the
table: the panel shows its rank, the settings are untouched (GHUB-0287).

### Canopy Chase

`CanopyField` tracks the patrol bike, trees, fugitives and bolts in metres.
The bike travels at 24 metres per second in every wave. Left and Right
build sideways speed. The bike coasts a little when you let go. A trunk
costs a life. A short shield keeps the same crash from costing another.

Each bend puts a trunk in the line from the previous gap. The next gap
lies to its left or right. The forest thickens and the gaps come closer
together until the densest wave. Even then the pilot has time to steer
and coast through each gap. Between bends it can aim at a fugitive.

The fugitives set off together. They weave between the gaps, sprint
out of sight and slow down again. The dashboard arrow tracks the nearest
free fugitive. The dial shows their distance in metres. A diamond marks
the other bike. Both bearings work beyond the visible forest.

Bolts fly straight ahead. A trunk can block a shot. A fugitive is caught
when a bolt reaches them. Anyone still free at the deadline escapes.
Each catch scores on contact and earns a bonus at the end of the wave.

Odd waves run by day. Even waves run at night with shorter sight.
The light and sight distance change together over eight seconds. A wave
that ends early reverses the fade from the current light level.
`CanopyView` paints the forest from the bike, far to near. `CanopyArt`
blends the cached day and night pictures once for each kind of tree
and shares them across the forest. The score, lives and wave are drawn
at window resolution.

`FramePacer` drives the fixed steps. P or Escape pauses play. Each turn
for `--shot` runs the pilot for a second with the live clock held.
There is no save. Best scores use `canopy/best_scores`.

### Ruin Runner

Core: `runnercourse.*`. View: `runnerview.*`. Both in `src/runner/`.

`RunnerCourse` plays in fixed course units, scaled to the widget like Hold
the Line, and steps itself in fixed slices. The runner stays put and the
course scrolls past. It reports what happened through `takeEvents()`.

**Every course is fair by construction, and `pilot()` is the proof.** Every
jump is the same height, so its timing can be learned. Obstacles are spaced
so a runner who has just landed has time to act on the next, at the pace it
will be met, but for the follow-up duck below. Up the ladder a pit is never wider than about half of one jump
at that pace.
`pilot()` jumps so the top of the jump comes over an obstacle's middle, and
ducks under a wall. The self-test runs it for minutes on several seeds, past
the top pace, and fails on a single hit. Change a size, the spacing or the
jump, and that check is what says whether the game is still fair.

**Obstacles come in rhythms a player can learn** (`rhythm.*`, GHUB-0423),
in both runners: rhythm first, obstacles second, after Smith et al. (FDG
2009). A chunk is a few obstacles (in Lanes, rows) and the beats between
them; some keep to one kind, or in Lanes repeat their first row lane for
lane. Each beat is a share of the course's own spread on top of its
shortest fair gap, never less, so `pilot()` stays the proof of fairness.
Chunks climb a ladder from easy to hard with each course's `hardness()`,
and a hard chunk is followed by a rest, which the course fills with coins:
`Rhythm::kRestSeconds` up to the ladder's top, shorter past it. The
self-test checks every gap keeps its beat, every hard chunk its rest, and
the pilot still runs clean for five minutes.

**Neither runner levels off** (`pacing.*`, GHUB-0486). The pace rises
quickly to a cruise, then slowly to a cap, where an obstacle is still in
view for over a second. The hardness climbs the ladder to 1 and goes on
rising for the whole run by a square root, in waves: the last
`Pacing::kBreatherMetres` of each `kWaveMetres` is a breather, laid at
`kBreatherShare` of it and never above `kBreatherMost`, below the ladder's
top. Past 1 it asks only for more hard chunks, less
random room and shorter rests, never under half. The shortest fair gap
never shrinks, so `pilot()` stays the proof.

**Late on, jumps ask for timing** (GHUB-0491). Past the ladder's top a ditch
widens, reaching `Pacing::kWidestShare` of one jump at a hardness of 2 and
never more, so a jump begun in a short window still clears it. A chunk that
ends on a jump may end on a duck too: a lintel (in Lanes, a full row of
them) `kDuckAfterLanding` past where a jump timed over the obstacle's
middle lands: a duck held from the landing, or begun in the air after a
late jump. It sits outside the
rhythm, which the rhythm checks skip. The self-test tries every take-off at
the widest ditch and the top pace and wants a window of 0.15 to 0.4 s, in
both runners. The self-test runs the pilot
for ten minutes in each runner, and checks the room above the fair gap past
3000 m is under four fifths of what it is just past the ladder's top
side-on, and under 0.92 of it in Lanes over eight seeds: Lanes tightens
only about a tenth there.

**New kinds arrive late, one at a time** (GHUB-0487). A rolling boulder
(side-on from `kBoulderFromMetres`, and in Lanes) comes at the runner
`kRollShare` faster than the ground, so it must be jumped sooner than it
looks. In Lanes it rests until `kRollFromZ` ahead, so it is never seen
beyond the row laid after it. Its `x` (in Lanes, `z`) is where a still obstacle would be, so the
spacing and `pilot()`'s timing are unchanged; `liveX()` (`liveNear()`) is
where it is drawn and hits. Side-on, a crumbling floor gives way under a
runner who stands on it longer than `kCrumbleSeconds`, and is short enough
that one jump begun on it in that time clears it. In Lanes, a sliding block
starts in an open lane beside its own and settles into it by `kSlideEndZ`,
with time left to cross two lanes; `pilot()` reads it where it is now, and
its sign shows where it will settle. Each kind is first laid alone, a chunk
of one with a rest before and after it, then joins the mix. The self-test
checks all of that and the pilot's clean run on six seeds, and tries every
take-off on a crumbling floor at three paces.

**Ledges give the jump somewhere to go** (GHUB-0491). Half the rests after
a chunk hold one, from its own seeded sequence, and the rest is laid long
enough to fit it: time to see it, a jump that lands `kLedgeLanding` in, and
off its end, time to come down and recover before the next jump. Side-on
it is a one-way shelf at one of two heights: a jump from below passes up
through, and duck drops through it. In Lanes it is a solid dais in one lane,
whose face or side knocks like a block's, so the other two lanes are the way round.
Each carries a line of coins, and shortens to half as the course hardens,
so its rest tightens with the run. `pilot()` rides every one; the
self-test wants every ledge passed ridden, at both heights, on every seed.

**A high route offers more coins** (GHUB-0489). Past the ladder's top,
a separate seeded draw can turn a long enough ledge rest into three high
ledges, at least a wave apart and clear of breathers and first lessons.
The next obstacle stays where it was. Larger, brighter gold coins mark the
way up and the jumps over roots at the lips of the first two ledges.
Side-on, the jump over a low obstacle or the last hop off crumbling ground
leads up. The ground underneath is clear, even after dropping through.
In Lanes the daises follow an opening in the last row, all in one lane,
leaving two ways round. The self-test checks every landing and counts a
knock even when a shield takes it.

**Built for slow reading.** Every obstacle carries a dark outline and a
colour none of the scenery uses, and its hit box is smaller than its drawing.
A wall's underside has a gold band. Before an obstacle comes into view, a
badge at the right edge shows an arrow: up to jump, down to duck. Each kind
first appears further into a run, so the run teaches them one at a time.
The play is clipped to the course, and the scenery beyond its edges is
dimmed, so a wide window shows nothing early.

**Ruin Runner Lanes, the view from behind, shares this game's score and
table** (`RunnerView::recordScore`). What the two runners, Canopy Chase and Hold the Line
draw or keep alike (the stored table, dust, shadowed text, game-over rows,
palette, hash mixer) is in `runnerchrome.h`. The two runners draw the same
score strip and message box from there; Hold the Line draws the message box in
its own neon colours (`PanelStyle`). Each view keeps its own layout, popups,
key handling and status line, because they differ.
Running out of hearts ends a run. A hit leaves a moment of safety. A pit that has cost
a heart is bridged, and the runner climbs out onto it. There is no save. The
five best scores are a list under `runner/best_scores`, whose leaf starts
`best_` so `Scores::clear()` forgets it too. Runs at the Relaxed pace
(GHUB-0424), a lower cap the course takes from `setRelaxed()`, keep their
own list under `runner/best_relaxed`; the choice is `runner/relaxed_pace`,
shared by both runners. A run keeps the pace it began with, so a choice made
mid-run waits for the next, and no score lands in the other pace's list. `runUnattendedForTest()` lets
the UI test reach the end of a run, since the pilot never would.

**The stone guardian follows both runners.** Each knock, even a fall or a
shield breaking, brings it one step nearer. The third step ends the run
even with hearts left. Each `RunPerks::kGuardianCalmSeconds` without a knock
puts it one step farther back. Its figure and the warning under the hearts
show the same state. It never enters the course.

**A rare heart restores one lost heart** or pays coins at full health.
Past the ladder's top, hearts draw from their own sequence at least
`RunPerks::kHeartGapMetres` apart. They sit on a single upper ledge or the
last ledge of a high route, where all three landings must be made without
touching ground. The self-test checks that `pilot()` collects them all.

**Pick-ups are laid where taking one is already safe** (`runperks.*`,
GHUB-0419). A shield, a magnet or a double lies in place of a row of ground
coins, which sits between one jump's landing and the next take-off. In
Lanes it ends a line of coins leading into a lane the next row leaves open.
`RunPerks` holds what each does and its timer, for both runners. They draw
from a generator of their own, so a seed lays the same obstacles as before.
The self-test checks every pick-up's place against the obstacles round it,
and that `pilot()` still runs clean. A double doubles coins, not metres.
Each token wears a magenta rim no scenery, obstacle or coin uses, and an
emblem of its own shape (`RunnerChrome::paintPickup`).

**Three goals at a time** (`rungoals.*`, GHUB-0421). `RunGoals` picks three
of different kinds each run and sizes them by a level, which rises with the
goals met over all runs. That count is `runner/goals_met`, shared by both
runners and stored the moment a goal is met, so a run left unfinished still
counts. The course counts what the goals ask for (jumps, pick-ups, near
misses, the top multiplier) and `tallyOf()` hands it over; the view brings
the goals up to it each frame. Completing all three raises the multiplier's
base by one for the rest of the run, keeping the bonus already earned.
`RunGoals` picks three more at the same level. Counts start afresh for
each set. Only the first set can ask for a multiplier, since the run's
peak could already meet that goal without any more play. A banner
announces the rise and the score strip shows the base. The start and pause
cards list the current goals, and the end of a run is
one panel for both runners (`RunnerChrome::paintRunSummary`): the score
against the best before the run, the table beside the goals, each marked by
shape as well as colour.

**Gems lie on a risky line** (GHUB-0425). Now and then a root or a stone
(in Lanes, a trunk) carries a gem just before its near edge, low enough
that the jump `pilot()` makes at the top pace passes over it, so only a
jump begun late takes it. It counts once that obstacle is judged: found if
cleared untouched, lost if it cost a heart, the shield's knock included, so
a gem is never bought with a hit. The self-test tries every take-off at the
starting, relaxed and top paces: some find it and clear, none finds it with
a knock, and running straight in loses it. Gems draw from a generator of
their own, so a seed's obstacles stay where they were. They wear
`RunnerChrome::kGem`, a teal no scenery, obstacle, coin or pick-up uses;
the UI test counts the strong pixels of every season's art near that hue.
The runner's scarf is the one thing near it. Three shapes make a set, one
set a season, kept as bits of `runner/gems_found`.

**Movement carries a knock and the pace** (GHUB-0422), each through
`effects::motion`, so Off stills it all. The runner squashes as it lands;
in Lanes it leans into a lane change. A knock holds the picture for
`kHitStopSeconds`, and the course waits with it, so the hold costs the
player no time and `advanceForShot`, which drives the course alone, never
meets one. Near the top pace thin streaks rush past, placed by the distance
run so a held shot is the same every time; in Lanes they keep off the path.

**A near miss is paid only for a real one** (GHUB-0420). Each obstacle has
a close zone: its hit box grown towards the runner and up and down, never
behind, so standing up the moment a lintel is past pays nothing. An
obstacle passed close and never touched pays once, as it goes by; one that
cost a heart, or was touched in the safe moment after a hit, pays nothing.
A pit's is a jump begun at its very edge or a landing just past it. Coins
in a row and near misses raise `RunPerks`' multiplier, a coin passed by
breaks the row, and a knock with no shield returns it to the current base. The
self-test tries every jump or duck timing against one obstacle: some pay a
near miss, none that cost a heart does, and `pilot()`'s timing pays none.

`advanceForShot` treats a turn as one second run by `pilot()`, and clears
every effect before it returns.

**The run keeps the wall clock's time, in both runners.** Each tick moves the
course on by the time since the last one, up to a tenth of a second, so a
slow frame drops a picture rather than slowing the game. A longer stall slows
it, so a hitch never carries the runner into an obstacle unseen.
`advanceForShot` holds that clock, so a seeded shot is the same every time.

**The art is painted once for a window size, not every frame**
(`runnerart.*`, GHUB-0262). The sky and a light over everything are
pictures the size of the scene. The scenery is strips that repeat as they
scroll, each at its own speed: mountains, temples, a hazed jungle with its
ruins, a nearer jungle, the path and earth, ferns in front and vines from
the top. Stones, roots and walls are pictures too, four looks each. A frame
copies these on whole pixels and draws the runner, coins, pits, moving obstacles and
effects. The trees, ruins and plants are Lanes' own art, and ruins stand
back in the haze, so none shares an obstacle's colour at path level. The
colours are one `RunnerArt::Palette`.

As in Lanes, the scene is painted no sharper than 1920 by 1080 and
stretched, in bands of rows at once (`Bands::paint`, in `bands.*`), with
words painted over it at the window's own sharpness.

**A run passes through the seasons, in both runners** (`biomes.*`,
GHUB-0260): the jungle, autumn woods, snowfall and the dry season, in that
order and round again, each `Biomes::kMetresEach` long. Both courses and views
read `Biomes::at()` in `seasons.h`. Its main season at the obstacle's near edge
sets what can be laid there, and the season under the runner sets how it
moves. The picture blends over `Biomes::kChangeMetres`. A banner names the
season and gives one line of advice.

The opening jungle teaches the controls. Each new challenge first comes
alone with a rest on either side. `Rhythm::pickAt()` keeps a repeated kind
within its season and leaves room for these introductions. In autumn a
growing shadow warns of a log that falls into the place of a low obstacle,
down before take-off. On winter ice a duck lasts `kIceDuckSeconds` past
release, so a lintel leaves that much extra room before the next jump.
The dry season brings many more crumbling floors. When the jungle returns,
a hanging vine swings under its anchor. Both the drawing and the duck
use `liveX()`.

The jungle's finished art is recoloured once by `Biomes::colour`:
leaves change colour, the light warms or cools, and snow settles on the tops
of things. The grass along the path keeps its hue and takes only the light
(`Part::Ground`), since autumn and the dry season would turn it root orange
and coin gold. **Obstacles and coins are never recoloured**, so they keep the
colours no scenery uses; the UI test checks the obstacles' pictures are the
jungle's own in every season. Each season has its own weather, painted by
`RunnerArt::paintWeather`. The side-on view cross-fades its scenery through
a change. Lanes gives each tree and ruin the season of the place it stands,
so the next season comes into sight at the far end of the path. Only the
jungle's art is painted before the first frame at a new size; the other
seasons are coloured in the background, the jungle standing in until they
are ready, and a held shot waits for them. Leaving either runner lets go of
its art for the window size, the largest thing any game holds, and the next
paint makes it again (GHUB-0057). **Work split up inside a background
task needs a thread pool of its own** (`Biomes::split`, GHUB-0264): on the
global pool, a task waiting on pieces queued behind it deadlocks once every
thread is such a task, which four cores were enough for.

**Under Wayland the clock follows the screen** (`FramePacer`, in
`src/runner/`). A frame starts when the compositor asks for the next one, so
each frame painted is one the screen shows. A fixed 16 ms timer ran at 62.5 a
second against a 60 Hz screen, and the two drifted into a hitch several times
a second. Elsewhere the timer stays. A game starts before its window exists,
so the timer runs the first frames and hands over at the first paint.

### Ruin Runner Lanes

Core: `lanecourse.*`. View: `laneview.*`, with its painted art in
`laneart.*`. All in `src/runner/`.

`LaneCourse` works in metres: a lane is 0 to 2, and `z` is how far ahead of
the runner something is. Obstacles come in rows. **Every row leaves a way
through**: a row filling all three lanes never holds a block. Rows are spaced
so a runner who has just got past one can cross two lanes before the next.
`pilot()` steers to the cheapest lane of the next row, then jumps or slides.
The self-test runs it as Ruin Runner's is run, and fails on a single hit.

In autumn a log falls across one lane or, late on, two. Winter ice adds
`kIceSwitchShare` to the time to change lane and the cost of two such
delays to the gap between rows. Dry-season tiles give way after the same
`kCrumbleSeconds` as a floor side-on. A hop or a change of lane saves the
runner. In the returning jungle the signs and pilot read a vine's lane
at the turning point of its swing, where it meets the runner. Rows with
logs, vines or cracked tiles always leave a lane open.

**The run gets harder as it goes on** (GHUB-0259). The pace rises to a cap,
but rows are spaced in seconds, so pace alone never asks a player to decide
any faster. So `LaneCourse::hardness()` rises from where wide rows begin to
`kHardestMetres`, and on past it as Ruin Runner's does. Up to there, the time between rows shrinks towards
`kHardRecoverSeconds` and `kHardSpreadSeconds`, and more rows fill two or
three lanes. The shortest gap still leaves time to cross two lanes. The
self-test checks that late rows come closer together and wider than early
ones, and the pilot still runs past the hardest point without a hit.

**Depth is faked with one projection**, `LaneView::project()`: a camera
behind and above the runner, onto a fixed 640 by 360 canvas. Scenery,
obstacles, coins and the runner are drawn in one list sorted far to near, so
a near tree hides a far block. An obstacle the runner has reached is drawn
after the runner.

**The art is painted once, not every frame.** `LaneArt::art()` paints the
trees, ruins, plants and the carved faces of obstacles on first use, each at
three sizes so a far copy is scaled from a small picture. Scenery keeps each
size already part-way into the haze too, in `kHazeSteps` steps made on first
use, so a tree is one draw rather than a picture with its haze over it. Those
steps are let go once their season is out of sight (GHUB-0363), and made
again when it comes round. The sky and the
leaves framing the top are painted once per window size. Scenery carries no
outline and is hazed with distance; obstacles carry a dark outline and full
colour, so they stand out from the jungle.

**The lane signs are the side-on badge's counterpart.** `signs()` reads the
next row, the one `pilot()` reads, and shows a sign under each lane it fills
for the last `kSignSeconds` before it arrives. A clear lane has no sign.
On a high route a nearer trunk gets the jump sign, since the runner can
hide it in the middle lane. The signs are painted over the stretched scene at the window's own
sharpness, like the words, because the player reads them to choose a move.

**The play is painted into a picture of its own, no sharper than 1920 by
1080, and stretched over the canvas** (`kSceneScaleCap`). A frame costs by
the pixel: filling a 4K screen, the view from behind took about 50 ms a frame
before the cap and about 24 after, on 2026-11-20 on a busy machine. The score
panel and other words are painted over it at the window's own sharpness. At
4K they are about 100 pixels tall, past the 64 at which Qt stops keeping
letters ready-made, so `keepLargeGlyphs()` (`src/glyphcache.h`) raises that limit at startup
(GHUB-0263).

**The sky, ground and world are painted in bands of rows, one to a core, at
once** (`Bands::paint`), and the effects and leaves after them on one painter. Nothing a
band paints draws text. In the owner's window, about 1390 by 1130, a frame took
about 13 ms before the bands and the folded haze and about 5 after, on
2026-11-21 on a quiet machine.

`--bench` times both runners mid-run, in a small window, in the owner's window
and filling a 4K screen.

## Cold-eyes loop log

> A design doc is gated (`documentation.md` § 9.1) and is owed no
> `## What checks this` table, so the log goes last. `review-contract`
> writes a row per loop as the loops happen; never back-fill one.

| Loop | Date | Lanes | Q1 | Q2 | Q3 | Q4 | Outcome |
|------|------|-------|----|----|----|----|---------|
| 1 | 2026-09-10 | 3, cold — genre pinned `adr`; all three lanes arrived holding the pre-split `CLAUDE.md` from session auto-load | 6 | 1 | 0 | n/a | **Seven findings after merging: five verified and fixed, two dismissed.** Fixed: § Chess credited Hard's guard to `rootScores`'s `exact` flag, which Hard never sets (three lanes); § Cards never described `cardflight.*`, the shared animation code, or its two caller duties (three lanes); § Legibility's stored-state list missed `audio/muted`; the one-home list sent legibility to § Legibility alone; § The donate prompt said a two-entry `custom:` list does not build, false for the unquoted form (run with `cmake -P`; code side filed as GHUB-0191). Dismissed: § Pinball's `minimumLaunchSpeed()` sentence is right and the header comment is the stale side; the `keepsADiscard()` sentence is true for the rule it describes and changes nothing built. Four stale source comments filed as GHUB-0192. Open questions resolved clean: `m_drag` against `m_held`, and `announceLater`'s guard. Sweep: no copy of a rewritten sentence elsewhere. Loop 2 dispatched. |
| 2 | 2026-09-10 | 3, cold — identical brief, packet rebuilt from disk; all three lanes again arrived holding the pre-split `CLAUDE.md` | 2 | 2 | 1 | n/a | **Five findings after merging: four verified and fixed, one dismissed. Two of the four landed on text loop 1 wrote.** Fixed: § Cards' caller duties said to clear the flight scratch where `cardflight.h` says size it to the flights and zero it (two lanes); the same sentence read as the whole list and left out `hasPendingAnimation()` for a game whose deal animates; § Klondike, Spider and FreeCell said the view lifts and restores a run, where the core's `lift()` and `putBack()` do (two lanes); § The hub never said `geometryKey()` and `saveKey()` build keys from the tile's name, so a rename orphans a player's save and window size (Q3). Dismissed: § Pinball again — the document is right and the header comment is the stale side, filed under GHUB-0192. GHUB-0191 and GHUB-0192 annotated with two more code-side cases. Sweep: no copy of a rewritten sentence elsewhere. Loop 3 dispatched. |
| 3 | 2026-09-10 | 3, cold — identical brief, packet rebuilt from disk; lanes again arrived holding the pre-split `CLAUDE.md` | 1 | 0 | 1 | n/a | **Two findings after merging, both dismissed on verification. Converged, on the last loop the ADR cap allows; nothing is deferred.** Dismissed: § Pinball's `minimumLaunchSpeed()` sentence (all three lanes) — the definition computes the weakest launch that clears the dome, so the header comment is the stale side (GHUB-0192); the packet never windowed `pinballtable.cpp`, which is why it came back every loop. And § The hub's rename sentence leaving out best scores — every score key is a fixed literal chosen by its game, so a rename leaves scores in place, and the `hubwindow.cpp` comment saying otherwise is stale (GHUB-0192). Open question resolved clean: the `m_drag` save path. Share on the triggering change: `2551608` created the whole document, so every verified finding of the run falls inside it by construction. |
