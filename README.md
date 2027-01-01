# Games

Genre: instructions
Purpose: so someone can build, install and run the games; wrong, they cannot.
Status: active

A small collection of desktop games for Linux and Windows, in one window
sized to sit beside whatever you are actually working on — every game can be
made as small as half a 1920x1080 screen, so it fits next to a browser or an
editor without covering them.

The program is called **Games** on screen and in your application menu. Its
file is `gameshub`, and the downloads are named `GamesHub-…`. All three are this
one program.

![the games hub](docs/hub.png)

Current version 1.4.0 — see the [changelog](CHANGELOG.md) for what changed
and the [roadmap](ROADMAP.md) for what is coming.

## Download

One file, and nothing to install first. Each download brings everything it
needs with it, so it runs on a computer that has never had anything to do
with this sort of thing.

| Your system | File | How to run it |
|---|---|---|
| Linux | `GamesHub-<version>-x86_64.AppImage` | Give it permission to run (right-click → *Properties* → *Permissions* → *Allow executing*, or `chmod +x` in a terminal), then double-click it |
| Windows | `GamesHub-<version>-windows-x64.zip` | Unzip it anywhere you like and run `gameshub.exe` inside |

Both are on the [releases page](https://github.com/milnet01/games-hub/releases).

On openSUSE Tumbleweed, Fedora 45, Debian 13 or Ubuntu 26.04 you can install
a package instead, which your system then keeps up to date: pick your system
on the [openSUSE Build Service page](https://software.opensuse.org/download.html?project=home:milnet:games-hub&package=gameshub)
and follow its steps.

A few things worth knowing before you download:

- **The Linux file needs a reasonably recent Linux.** Ubuntu 24.04, Fedora 40,
  Debian 13, openSUSE Tumbleweed and anything newer are all fine; older versions will
  refuse to start it. (The technical reason is a system library called glibc,
  which has to be 2.39 or newer.) If yours is older, you can build it
  yourself — see the end of this file.
- **Windows will warn you the first time.** You will see a blue box saying
  "Windows protected your PC". That is not a sign anything is wrong with the
  download: it appears for any program whose author has not paid for a
  certificate to stamp it with. Click *More info*, then *Run anyway*.
- **You can check that a download is the file this repository built.** Every
  released file carries a signed record naming the commit and the workflow run
  that produced it. With [GitHub's `gh` tool](https://cli.github.com) installed:

  ```
  gh attestation verify GamesHub-<version>-x86_64.AppImage --repo milnet01/games-hub
  ```

  `gh` asks you to sign in to a free GitHub account first, even though this
  repository is public. Run `gh auth login` once. Without that, the command
  stops and tells you to log in.

  It prints where the file came from, and fails if the file is not one this
  repository published. The same command works on the Windows zip. Version
  0.6.0 and earlier were published before this record existed, so the check
  fails on those as well.
- **A download can tell you when a new version is out.** The first time you
  open it, it asks whether to check once a day; nothing is checked before
  you answer. Help → *Check for updates* works either way. When there is a
  new version it shows what changed. On Linux, *Update now* downloads it,
  checks it is this project's own, and restarts into it, keeping your game.
  On Windows it opens the download page instead. This switches on with the
  first release signed for it; until then the downloads check nothing.

## The games

| Game | What it is |
|------|------------|
| **Chess** | The full game against the computer — castling, en passant, promotion and every draw rule, at three strengths. |
| **Reversi** | The classic disc-flipping board game, against the computer, with three difficulty levels. |
| **Draughts** | Checkers against the computer — compulsory captures, multi-jumps and kings. |
| **Noughts and Crosses** | Three in a row on a 3 by 3 grid, against the computer (Easy, or Hard, which never loses) or another person at the same screen. |
| **Sea Battle** | Hide five ships and hunt the computer's, square by square. Easy or Hard, one shot a turn or a salvo. |
| **Minesweeper** | Beginner, Intermediate and Expert fields. |
| **Solitaire** | Klondike, draw one or draw three. |
| **Spider** | Spider solitaire in one, two or four suits. |
| **FreeCell** | Four free cells, everything face up, almost always solvable. |
| **Pyramid** | Clear the pyramid by taking pairs that add to 13. |
| **Sudoku** | Generated puzzles at three difficulties, with pencil marks. |
| **Twisty Cube** | Turn the layers until every face is one colour: cubes from 2×2 to 5×5, a pyramid and a twelve-sided puzzle. Each colour carries a mark of its own. |
| **Mahjong Solitaire** | Clear a heap of 144 tiles by taking free pairs that match. Every heap can be cleared. |
| **Hearts** | Four-handed Hearts against three computer players, to 100. |
| **Canasta** | Partnership Canasta, two against two, with melds, wild cards, red threes and a freezing discard pile. Classic rules, plus a house set you can edit. |
| **Mahjong** | The four-player table game against three computer players, by Hong Kong, Chinese Official or Japanese Riichi rules. Every scoring feature of a win is written out in words, and the rules screen says what each one is. |
| **Snake** | Eat, grow, and don't run into anything. |
| **2048** | Slide the tiles, merge the numbers. |
| **Pinball** | One table, three balls, two flippers. |
| **Hold the Line** | Shoot down a marching wave of attackers from a cannon behind wearing shelters, before they land. |
| **Canopy Chase** | Fly a hover-bike through a glowing alien jungle and shoot the riders before they escape. |
| **Ruin Runner** | Run through jungle ruins, jumping and ducking, for as long as you can. |
| **Ruin Runner Lanes** | The same run seen from behind: change lane, jump and slide along three lanes into the ruins. |

Pick a game from the grid; **← All Games** (or `Esc`) goes back. Each game puts
its own buttons — New Game, Undo, difficulty — on the toolbar beside it, and
the **Sound** switch, at the left of the toolbar, mutes the lot.

Best scores are kept between sessions: games won at Chess and Draughts, discs
won at each Reversi level, fastest Minesweeper and Sudoku clears, the fastest
solve of each Twisty Cube shape without the guide, top Klondike
score, fewest Spider and FreeCell moves, most Pyramid pairs cleared, lowest
winning Hearts total, highest winning Canasta score, the Snake, 2048 and
Pinball high scores, and the five best scores for each of Hold the Line,
Canopy Chase and Ruin Runner. Both Ruin Runners share one table for normal runs and another for Relaxed runs.

**The window remembers itself.** It opens at the size and place you left it,
and opening a game does not move or resize it. A game that needs more room,
such as Canasta, widens it while it is open and gives your size back after.

**So do the settings you choose.** Minesweeper reopens on the difficulty you
last played, Canasta on the rule set you last used — Classic or House — and
Noughts and Crosses on the opponent you last chose, Sea Battle on its level
and its one-shot or salvo switch, Mahjong Solitaire
remembers the heap shape and whether you shade the tiles you cannot take yet, and Mahjong
remembers its rule set and whether you play a full game or an East round (the
shorter game: one wind of the four, not all four). Chess, Draughts and Reversi
keep the computer's level, Klondike keeps Draw 1 or Draw 3, Spider its number
of suits, Sudoku its Show Errors switch, and Twisty Cube reopens on the shape
you last chose. You
pick them once rather than every time, and finishing a game no longer forgets
them.

**Almost every game picks up where you left off.** Close the window in the
middle of one and it comes back exactly as you left it — Chess, Canasta,
Draughts, Reversi, Noughts and Crosses, Sea Battle, Minesweeper, Sudoku, Twisty Cube, Mahjong Solitaire, Mahjong, Hearts, 2048, and all four solitaire games
(Klondike, Spider, FreeCell and Pyramid). Canasta brings back the whole table:
every hand, the melds, the pile, the stock, the scores and the rules in force.
Chess brings back the board *and* the moves that led to it, so Undo still
works.

There is nothing to press and no save button — it just happens. Starting a
fresh game is what New Game is for. Finish a game and nothing is kept, so you
never come back to a board you have already won.

Snake, Pinball, Hold the Line, Canopy Chase and both Ruin Runners do not do this yet.

**Minesweeper, Sudoku and Twisty Cube can be paused**, which stops the clock and
covers the board, so walking away costs you nothing. `P` pauses all three, and Hold the Line, Canopy Chase and both Ruin Runners
too. Snake has its own pause on the space bar. Sudoku's pencil mode is `N`, for
Notes.

## Playing

**The two switches at the left of the toolbar apply to every game.** 🔊 Sound
turns the effects on and off. 🔍 reads **Normal** or **Large**: turn it on for
larger, higher-contrast play. It is remembered, so you set it once. The label
always says which way it is set now, not what clicking will do.

**Help → How to play (F1) explains the game on screen**: what you are
aiming for, the rules as this collection plays them, and which keys and clicks
do what.

**Settings → Preferences shows every app-wide setting in one window**: sound,
its volume, the strength of shake, flashes and bursts, large play, and whether
the app asks occasionally if you would like to support the project. Builds with
the updater also offer a daily check for new versions.
Changes apply at once and are remembered. Each game's own rules stay in that
game.

**The buttons above the tiles show one kind of game** — Board, Cards, Puzzle or
Arcade — or your Favourites. Click the star on a tile, or press F on it, to make
it a favourite.

> Every game answers the 🔍 Large switch (described under Playing, below),
> and not all of them in the same way. Most
> put what they are saying onto the board itself, in large type, because the
> status bar is easy to miss while you are playing. **Canasta** keeps the
> window large enough that a melded card still shows its pips instead of
> becoming a sliver. **Sudoku** grows its pencil marks — as far as they can go
> while nine of them still fit in a square — and prints them bold. **Pinball**
> grows the backglass and its labels rather than adding a caption.

**Chess.** You are White and move first. Click a piece to select it — the
squares it can reach show a dot, and the ones it can capture show a ring.
Click one to move. A pawn reaching the far rank asks which piece it should
become. A king in check is lit in red, and the rule that a move must get you
out of check is enforced, so a piece that cannot help simply offers no moves.
Undo takes back your move and the computer's reply together. All four ways a
game can end in a draw are spotted and named for you when they happen —
stalemate, the fifty-move rule, the same position three times over, and too
few pieces left for anyone to win.

**Reversi.** You are Black and move first. Click a square with a faint dot on
it. Your move must trap a line of the computer's discs between the square you
click and one of your own, and every disc trapped flips to your colour. If you
have no legal move your turn is skipped automatically — that is the rule, not a
bug. Undo rewinds your move *and* the computer's reply.

**Noughts and Crosses.** You are the crosses. Click an empty square to put
your mark there; the first to get three in a row wins, and a line is drawn
through them. Who goes first swaps every game. Choose **Easy**, **Hard** or
**Two players** on the toolbar — Hard never loses, so a draw is a good result.
When a game ends, click the board for the next one. The status line keeps the
session's score.

**Minesweeper.** Left click digs, right click plants a flag. A number says how
many mines touch that square. Clicking a number you have fully flagged clears
its remaining neighbours in one go. The first click is always safe.

**Twisty Cube.** Drag a sticker the way you want its layer to go, and the layer
turns one step. Drag off the puzzle to turn the whole puzzle round. With the
keyboard, the arrows move a gold frame from sticker to sticker, `Shift` and an
arrow turns the framed sticker's layer, and `Ctrl` and an arrow turns the whole
puzzle. `Ctrl+Z` undoes a turn and `Home` straightens the view. `H` turns on a
guide that shows how to solve the 3×3, one arrow at a time. Every scramble
is made of real turns, so every one can be solved. The clock starts on your
first turn, so you can look the puzzle over first.

**Solitaire (Klondike).** Drag cards to build the four foundations up from Ace
to King in one suit. On the table, build downwards in alternating colours; only
a King may start an empty column. Double-click a card to send it to a
foundation. Click the face-down pile to deal.

**Spider.** Build downwards in each column regardless of suit, but only a run
of *one* suit moves as a unit — the yellow outline shows how much will lift.
Complete King-down-to-Ace in one suit and it is removed. Clear all eight runs
to win. Click the corner stack to deal another row; every column must be
non-empty first. Start with 1 Suit.

**Hearts.** Avoid taking hearts (1 point each) and the queen of spades (13).
Lowest score when someone reaches 100 wins. Choose three cards to pass, then
click **Pass 3 Cards**. Follow the led suit if you can — cards you may not play
are dimmed. Take *every* heart and the queen and you shoot the moon: 26 points
to everyone else instead of you.

**Canasta.** You and North play West and East. Click cards in your hand to pick
them up, then click **Lay down** to meld them; three of a kind is the smallest meld
and seven is a canasta. Click the stock to draw, or click the discard pile to
take the whole thing — which needs two matching cards from your hand while the
pile is frozen, and only one plus a wild card when it is not. Twos and jokers
are wild; red threes lay themselves down for a bonus; a black three on top
stops anyone taking the pile. Click the pile again to throw a card away and end
your turn. Your side needs a canasta before anyone can go out.

Cards are laid down on the table, not from the toolbar: pick them up and a
**Lay down** button appears on the felt above your hand. You can also just drag
them — onto one of your own melds to add to it, onto the table to lay them
down, or onto the discard pile to throw one away. You must draw before you can
lay anything down. **Sort** keeps your hand fanned the way you would arrange it
at a table: wild cards first, then aces down to threes.

A strip under the middle of the table says how much stock is left, whether the
pile is frozen, and **what the last player threw away**, in words, until the
next card replaces it. If you are playing the house rule below that keeps the
first round clear, the strip also says whether your throw can be taken — and
warns you on the one turn where it can.

**Each side's score plate says what that side still needs to open** — "needs
90" until it does, then "opened". To open is to lay down your side's first
melds, which must add up to that number. The two sides are often on different numbers,
because the target rises with a side's score, so your own figure only ever told
half the story.

Every meld carries a badge naming what it holds — `10 ×4 ★1` is four tens with
one wild card among them. A melded card is mostly hidden by the one on top of
it, so the badge is what actually says whether there is a joker in there.

**Expert partner** is a switch on the Canasta toolbar, after the *Play to*
buttons. It raises North — your partner — to the top level while leaving
the two you are playing against wherever you set them. A partner who throws the
hand away is a worse evening than a strong opponent.

Nobody above Easy feeds the table while the pile is frozen: laying a rank down
is what stops the opposition ever throwing it, so a frozen pile is played for
rather than built past. Opening while it is frozen lays only what the minimum
asks for, and a side with a canasta closes the hand out fast against a side
without one.

There are four opponent strengths: Easy, Medium, Hard and Expert. **Expert** counts the pack — it knows which
ranks are wholly accounted for and throws those, keeps ranks back in hand as
bait for the pile, takes most piles it can use, freezes the pile when it
holds the pair to reclaim it, and spends wild cards to close the hand out once
it has a canasta. Pick it if you have played Canasta for years. Each level is
measured against the one below it rather than merely labelled.

To add a wild card to a meld already on the table, pick the wild card and then
click that meld — a joker has no rank of its own, so it has to be told where it
is going.

**The *House rules…* button on the Canasta toolbar** opens every number the game
plays by: the opening minimums, the canasta bonuses, what a red three is worth,
and whether a canasta is really needed to go out. Six of the rules in it are
listed below. The second and the fifth are Classic's own, so they are on in
both sets. Of the other four, Classic has all off, and the House set starts
with the first and the last on and the third and fourth off. You can change
any of it:

- *Nobody lays down in the first round* keeps the table clear until every seat
  has played once, so the pile has something in it before anyone can open.
  **It also means nobody can take the pile in that round**, since taking the
  pile always melds the top card — so for the first three players a throw
  cannot be punished, whatever it is. Two things follow. Don't waste a black
  three there: its only job is blocking the pile, and there is nothing to
  block. And if you are last to play in the round, you are the exception —
  the next turn is the first player's second go, the rule has lifted by then,
  and your throw is the one that can be taken. The computer knows all of this
  and plays accordingly.
- *The pile can be part of your opening*, turned off, means the meld that
  captures the top card counts nothing toward the minimum — so the pile can
  never be the thing that opens you.
- *A canasta makes its rank a safe discard* stops a side taking the pile with
  a rank it already has a canasta in. Your own side goes on adding to that
  canasta as usual — the rule is about the pile, not about the meld.
- *A meld keeps more real cards than wild ones* means three sixes carry two
  wilds and no more; the third wild waits for a fourth six.
- *The pile is frozen until your side has opened*, turned off, lets a side
  that has not opened take the pile the same way anyone else does — one
  matching card and a wild. Classic Canasta freezes it, so that side needs two
  matching cards from hand.
- *A side with no canasta counts nothing in its favour* takes that side's
  melds off its score, exactly like the cards left in its hands, and turns its
  red threes against it. Classic Canasta asks only that a side has opened, so
  there a side with melds and no canasta still scores positively.

Classic is never edited and is always one click away. **Play to** sets how long
a game runs.

**Changing any of this does not restart your game.** A rule corrected mid-game
takes effect on the hand in front of you, with the scores and the position
untouched — including switching between Classic and House. Pack size, jokers,
cards dealt and opening minimums wait for the next hand. A change that would
leave the current player without a move waits for the next turn. Once the
game ends, your choices apply to the next game.

**Pinball.** Hold `Space` to charge the plunger, release to launch. `Z` and `M`
(or the left and right arrow keys) work the flippers; clicking the left or
right half of the table does the same. The up arrow nudges the table; nudge
too often and it tilts, and the flippers stop until the next ball. Three balls. A launch that falls short rolls back to the
plunger rather than costing you a ball.

**Hold the Line.** The left and right arrows (or `A` and `D`) move the cannon;
`Space` fires, and holding it keeps firing. A click on the field fires too.
Nothing moves until you do. You have one shot in the air at a time and three
cannons. `P` pauses. When the game ends, your five best scores are shown on
the field, and `Space` or a click starts the next.

**Canopy Chase.** Steer with `Left` and `Right`. `Up` speeds up and `Down` slows
down. Hold `Space` to shoot the gold riders before they escape. The triangle
on the dash marks your bike. Line it up with the opening to dodge the red
plants. A crash costs one of three lives and gives a brief shield. Each
wave pays a bonus for every rider hit. `P` or `Esc` pauses and resumes the
chase. After the last crash, press `Space` for a new game.

**Ruin Runner.** `Space`, `Up` or `W` jumps; hold `Down` or `S` to duck. A
left click jumps and holding the right mouse button ducks. Nothing moves until
you press `Space`. Jump roots, stones and pits, and duck under the walls with a
gold band along their lower edge. A gold badge at the right edge warns of what
is coming: an arrow up to jump, down to duck. You have three hearts. `P`
pauses. When the run ends, your five best scores are shown, and `Space` or a
click starts the next.

**Ruin Runner Lanes.** `Left` or `A` and `Right` or `D` change lane, one lane a
press; `Space`, `Up` or `W` jumps; hold `Down` or `S` to slide. A left click on
the left or right third of the play changes lane, and in the middle it jumps;
holding the right mouse button slides. Go round the tall carved blocks, jump
fallen trunks and pits, and slide under the gateways with a gold band along
their lower edge. Every row leaves a way through. A couple of seconds before a
row arrives, a sign under each lane says what is in it: an arrow up to jump,
down to slide, a red cross to go round. Three hearts, `P` pauses, and the best
scores are Ruin Runner's.

## Where your saves and scores live

Best scores, settings and the saved games that let a game pick up where you
left off are all kept in one per-user settings store, under the name
`GamesHub` / `Games`:

- **Linux:** the file `~/.config/GamesHub/Games.conf` (or under
  `$XDG_CONFIG_HOME` if you set that).
- **Windows:** the registry key `HKEY_CURRENT_USER\Software\GamesHub\Games`.

Nothing is kept anywhere else, and nothing is sent anywhere. Deleting that file
or key resets every score, setting and saved game at once.

## Uninstalling

- **Linux AppImage or Windows zip:** delete the file or the unzipped folder.
- **Linux, installed with `cmake --install`:** from the build folder you
  installed from, run `xargs rm < install_manifest.txt`. That removes the
  program, its menu entry and its icon.

Your saves and scores stay behind when you uninstall, so a reinstall finds
them. To remove those too, delete the file or registry key above.

## For developers

**If you just want to play, you can stop here.** The rest of this file is
about building the games from their source code, which you only need if you
are changing them, or if your Linux is too old for the download above.

### Building

Needs Qt 6.5 or newer (the toolkit the windows and cards are drawn with) with
its Widgets, Multimedia and Concurrent modules, CMake 3.20 or newer, Ninja (the
program that runs the build) and a C++20 compiler. Get the source first:

```bash
git clone https://github.com/milnet01/games-hub.git
cd games-hub
```

Then:

```bash
cmake -S . -B build -G Ninja -DCMAKE_BUILD_TYPE=Release \
      -DCMAKE_INSTALL_PREFIX="$HOME/.local"
cmake --build build
./build/gameshub
```

`--game <name>` opens one game directly, skipping the menu. The name is the
one in the games table above, in any capitalisation, and `--help` prints them
all. Klondike's name is **Solitaire**. A name of several words needs quotes:

```bash
./build/gameshub --game pinball
./build/gameshub --game "Hold the Line"
```

### Building on Windows

CI builds the Windows download with MSVC, so that is the supported route:
Visual Studio 2022 Build Tools (the C++ workload), CMake, Ninja, and Qt
`msvc2022_64` at the version `QT_VERSION` in `.github/workflows/ci.yml` names.
`scripts/install-qt.py` installs that Qt and `scripts/setup-msvc.ps1` sets up
the compiler environment; both are what the workflow runs. In a shell with the
compiler environment loaded and Qt on `CMAKE_PREFIX_PATH`, the commands are
the same as on Linux, without the install prefix:

```
cmake -S . -B build -G Ninja -DCMAKE_BUILD_TYPE=Release
cmake --build build
build\gameshub.exe
```

`scripts/wintest-ci.sh` runs this on a spare Windows machine over SSH; it is a
maintainer's tool and needs that machine.

### Installing

Use a separate build folder for installation. Running `scripts/local-ci.sh`
enables the self-updater in `build/`. These commands build with the updater
off and add **Games** to the application menu with its own icon.

```bash
cmake -S . -B build-default -G Ninja -DCMAKE_BUILD_TYPE=Release \
      -DCMAKE_INSTALL_PREFIX="$HOME/.local" -DGAMESHUB_UPDATER=OFF
cmake --build build-default --target gameshub
cmake --install build-default
```

Set `CMAKE_INSTALL_PREFIX` when configuring, as above — the `.desktop` file
records an absolute path to the binary, so passing `--prefix` only at install
time writes a launcher pointing at the wrong place.

### Tests

```bash
cd build && ctest --output-on-failure
```

`ctest` only says pass or fail. To see each check, run the two test programs
from the `build/` folder yourself:

```bash
./build/gameshub_selftest
QT_QPA_PLATFORM=offscreen ./build/gameshub_uitest
```

`gameshub_selftest` checks every game's rules with no UI: Chess's move
generator counted against the published totals for four reference positions,
Reversi's engine against random play, every line of Noughts and Crosses
against the hard level (which must never lose), hundreds of Mahjong heaps
cleared by the rules to prove every deal can be, Minesweeper's first-click safety, deck
integrity, twenty complete AI-versus-AI games of Hearts, eighteen of Canasta
across Easy, Medium and Hard (with all 108 cards accounted for at every step),
and a pinball ball flown round the table at every plunger strength. `gameshub_uitest` builds each
game widget offscreen, paints it, and opens every one through the hub. Neither
needs a display; `QT_QPA_PLATFORM=offscreen` is what lets the second run
without one.

The same pipeline CI runs can be run locally before pushing, which is worth
doing because half of it is checked on a machine you do not have:

```bash
scripts/local-ci.sh
```

It takes its steps from `.github/workflows/ci.yml` instead of repeating
them, so it cannot quietly fall out of step with what GitHub actually runs.
It expects these already installed: Qt 6 (`qmake6` on your path), Ninja,
ccache, Python 3 with PyYAML, and the three workflow checkers `actionlint`,
`yamllint` and `zizmor`. The Windows half still only runs on GitHub.

To have git run it for you on every push, run `scripts/setup-hooks.sh` once
per clone. The hook hands each push to a gate kept outside this repository, on
the maintainer's machine. Without that gate the push goes ahead and says
nothing was checked, so run `scripts/local-ci.sh` yourself.

## Licence

**In plain terms: these games are free. Play them, copy them, change them,
give them away.** Nobody owns the rules to Chess or Solitaire, and every line
of code here was written from scratch rather than borrowed.

The licence is MIT — see [LICENSE](LICENSE). The rest of this section is the
paperwork that goes with it, and matters only if you redistribute the games.

The app links Qt 6 dynamically, which Qt offers under LGPL-3.0 (or LGPL-2.1
with the Qt Company exception). Qt is not modified here, and a source
checkout bundles nothing — but **the downloads above do carry Qt**, since
that is what lets them run without it installed. Each one ships the LGPL and
GPL texts alongside `THIRD-PARTY.md`, which says Qt is unmodified and points
at the matching sources.
