# CLAUDE.md

Genre: record

## What this is

A Qt 6 Widgets game collection — a hub window holding these games: Chess,
Reversi, Draughts, Noughts and Crosses, Sea Battle, Minesweeper, Solitaire, Spider, FreeCell, Pyramid, Sudoku,
Twisty Cube, Mahjong Solitaire, Hearts, Canasta, Mahjong, Snake, 2048, Pinball, Hold the Line, Canopy Chase, Ruin Runner and Ruin Runner Lanes.
`ROADMAP.md` holds the queue of games still to come.

## Commands

```bash
# Configure (once, or after editing CMakeLists.txt)
cmake -S . -B build -G Ninja -DCMAKE_BUILD_TYPE=Release \
      -DCMAKE_INSTALL_PREFIX="$HOME/.local"

cmake --build build                     # build everything
./build/gameshub                        # the hub
./build/gameshub --game spider          # straight into one game, by its id
                                        # (Klondike's id is "Solitaire")
ctest --test-dir build --output-on-failure   # every test, including the Python checks
cmake -S . -B build-default -G Ninja -DCMAKE_BUILD_TYPE=Release \
      -DCMAKE_INSTALL_PREFIX="$HOME/.local" -DGAMESHUB_UPDATER=OFF
cmake --build build-default --target gameshub
cmake --install build-default           # refresh the installed copy
```

Run a test binary directly for its per-check output — `ctest` only reports
pass/fail:

```bash
./build/gameshub_selftest                             # all game rules
QT_QPA_PLATFORM=offscreen ./build/gameshub_uitest     # widgets and hub
QT_QPA_PLATFORM=offscreen ./build/gameshub_uitest --bench   # frame cost alone
QT_QPA_PLATFORM=offscreen ./build/gameshub_uitest --write-saves  # see .claude/rules/tests.md
tests/pre-push-test.sh                                # which arm the hook takes
python3 scripts/scorepad-check.py                     # score book vs the game
node tests/scorepad-sanitise-test.mjs                 # score book vs bad room data
python3 scripts/legibility-check.py --thresholds      # kFaceMinWidth is unique
python3 scripts/translatable-check.py                 # every word is tr()'d
python3 scripts/packaging-check.py                    # OBS recipes agree
```

Distribution packages (openSUSE, Fedora, Debian, Ubuntu) are built on the
openSUSE Build Service from `packaging/obs/`; its `README.md` says what each
file does. Uploading needs the owner.

Build options: `.claude/rules/build.md`. Shots (`--shot`, `--seed`, `--turns`)
and frame timing (`--bench`): `.claude/rules/shots.md` — use a shot before
reasoning about a layout. Which ctest cases register where: `.claude/rules/tests.md`.

**Set `CMAKE_INSTALL_PREFIX` at configure time**, not with
`cmake --install --prefix`: the `.desktop` file bakes in its `Exec` path then.
The panel launcher runs the **installed** copy, so re-install after a change.

**Install from a tree configured WITHOUT `GAMESHUB_UPDATER`.**
`scripts/local-ci.sh` turns the self-updater on in `build/` (GHUB-0043), and
an installed copy must carry no update code (the spec's INV-2). `build-default/`
is the default tree.

## Pushing

Run `scripts/setup-hooks.sh` once per clone. The `pre-push` hook then runs
`scripts/local-ci.sh` over the pushed commits: a docs-only push runs only the
linters and the docs-link check, and anything else runs the full pipeline. It
never covers the Windows leg (CI only), and runs the sanitizer and clang-tidy
legs only with `--with-sanitizers` and `--with-tidy`. Detail:
`.claude/rules/ci.md`.

## Committing

**One commit per roadmap item where the work splits cleanly; group them when
splitting would leave a commit that does not build** (owner, 2026-08-20).
**The body names every ID it covers, one at a time**: a subject's
`GHUB-0066..0070` contains no literal `GHUB-0067`, so a grep finds only the
body. Check the body before believing an ID never shipped.

## Releasing

Read `.claude/rules/release.md` before cutting a release.

## Core rules

**How the code is shaped, and why, is `docs/design.md`.** Read the section for
what you are changing before you change it.

**A game is a rules core plus a view, and the core never includes a widget.**
`CMakeLists.txt` splits `GAME_CORE_SOURCES` from `GAME_VIEW_SOURCES`, and
`gameshub_selftest` links only the cores. **A file goes in the view half if it
pulls in QtWidgets, or if it holds something a rules core has no business
reading** — a display preference, a stored score, a session counter — even
when it is QtCore-only (`legibility.cpp`, `scores.cpp`, `donate.cpp`). The
compiler catches only the first: `gameshub_core` links `Qt6::Core` alone
(GHUB-0187), so a core file reading a stored score still builds and passes.

**The owner is partially sighted, and reads cards by their pip pattern rather
than the corner index.** That is why melds put their wild cards first, why
melded cards are drawn at 0.74 (below 46 pixels wide `CardArt::paintFace`
gives up on the face), why the computer's pause is nearly a second, and why
the last discard is spelled out in words. Check anything added against "can
this be read slowly?" before "does this look neat?".

## Traps worth knowing

Traps for one game or part are in `docs/design.md`; code traps in
`.claude/rules/code-traps.md`.

**A doc that names a file not yet written, in backticks, fails the push
gate** (`scripts/doc-refs-check.py`). Name a future file as a glob
(`src/update/*`) or in plain words.

**`pkill -f <pattern>` kills this session's own shell** when the pattern is in
the command line. Use `pkill -x gameshub`.

**Run a test binary as a separate command from `cmake --build`.** Chained on
one line it can run the previous or half-written binary, and report a
plausible FAIL against a check you did not touch.

## Testing notes

Wayland blocks synthetic clicks, so GUI tests construct widgets offscreen,
`render()` them into a QPixmap, and click hub tiles via `QPushButton::click`.
Real pointer input is verified by eye.

Prove game logic in the self-test rather than a UI test.
