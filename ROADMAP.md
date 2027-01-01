<!-- ants-roadmap-format: 1 -->
<!-- Generated from the Ants Terminal roadmap store. Edit it with roadmap_log; hand edits are discarded by the next write. -->
<!-- ants-roadmap-id-high-water: GHUB=495 -->

# Games Hub — Roadmap

Genre: record

A collection of desktop games in one window. Open work is grouped by the
release it is planned for, nearest first, then the work promised to no
release. The P01 to P03 sections below hold finished and considered work,
where it was filed before 1.0.0. Shipped items stay in the file and flip to
✅; `CHANGELOG.md` is the separate user-facing record.

Execution order is positional: work a release top to bottom. IDs are identity
only, so they are not in order and are never renumbered.

## 0.3.0 — released 2026-08-12

- ✅ [GHUB-0006] **Chess saves and resumes, and sets the pattern for the rest.**
  It keeps the *moves*, not the position: a FEN says where the pieces are and
  nothing else, while threefold repetition needs every position the game has
  passed through and Undo needs the boards behind them. `ChessGame` rebuilds
  all three from `play()`, so replaying the move list restores them from one
  list with no second copy free to drift. Each move is matched against
  `legalMoves()` on the way back in, which proves the save is a game this build
  would play and lets the generator — not the file — set the castling and
  en-passant flags.
  **Layman:** Close Chess mid-game and come back to the same board, with Undo still
  working.
  Kind: implement.
  Source: in-session-2026-08-11.

- ✅ [GHUB-0008] **The four solitaires save and resume.**
  Klondike, Spider,
  FreeCell and Pyramid: piles and stock. A shared card codec does all four at
  once and is worth writing first — these are also the games most often left
  half-finished.
  **Layman:** Close a game of patience and come back to it.
  Kind: implement.
  Lanes: klondike, spider, freecell, pyramid, cards.
  Resolved (2026-08-11): src/cards/cardcodec.* holds the shared codec —
  piles to and from a QDataStream, plus fitsPack/matchesPack, which is
  what a table-based save has instead of Chess's legal-move check.
  Klondike and FreeCell must produce the whole pack back; Spider and
  Pyramid take cards out of play, so they get fitsPack and a count of
  their own. Each saveState() folds a run held in mid-drag back onto the
  pile it came from. 15 new rules checks and 27 new UI checks: an
  untouched deal saves nothing, a deal in progress renders identically
  after a round trip, a corrupt save is refused without disturbing the
  table. GHUB-0010's four small games can now reuse the codec.

- ✅ [GHUB-0010] **Minesweeper, Reversi, Draughts and 2048 save and resume.**
  Small states, quick wins, worth doing in one pass once the codec above
  exists.
  **Layman:** The four quick games remember where you were too.
  Kind: implement.
  Resolved (2026-08-11): all four save and resume through the hub, with no
  save dialog. None of them keeps a move log, so each writes its board and
  each core's restore() is what re-checks it on the way back in — the pack
  check's equivalent. Minesweeper also carries its clock and its pause, and
  picks the clock up in activate() the way it does when you come back from
  another game; Draughts carries the last-move marks, because losing them
  turns a resumed game into a puzzle. Undo history is not saved, matching the
  solitaires. 12 new rules checks on the refusing paths (a board built
  deliberately wrong is the only way to reach them) and 30 new UI checks on
  the round trip. Full suite green: 353 rules checks, 115 UI checks.

- ✅ [GHUB-0025] **Games Hub downloads as one file, on Linux and on Windows.**
  Nothing in this project has ever left the machine it was written on. There
  is no tag, no CI, no published build, and three changelog entries already
  owed a release. C++ helps here — a compiled binary needs no interpreter on
  the far side — but it does not carry Qt with it, so each platform needs
  its runtime bundled in a different way.

  Two halves. A workflow that builds and runs both test binaries on Linux
  and on Windows for every push, so a change that breaks one platform is
  caught by the machine rather than by a user; and a release workflow that
  turns a version tag into published files — a single-file AppImage for
  Linux and a portable zip for Windows, since a truly single Windows .exe
  needs a statically linked Qt and hours of build time per run.

  Windows has never been compiled once, so the first job is finding out what
  in fourteen games does not build there.
  **Layman:** Download one file, run it, play — no compiler, no build steps, on either operating system.
  Kind: release.
  Lanes: packaging, ci.
  Source: user-request-2026-08-12.
  Progress (2026-08-12): contract accepted as
  docs/specs/GHUB-0025-downloadable-builds.md after three cold-eyes loops
  (31 verified findings, all fixed). Implementation started.
  Resolved (2026-08-12): v0.3.0 is published with both files —
  GamesHub-0.3.0-x86_64.AppImage (49 MB) and
  GamesHub-0.3.0-windows-x64.zip (62 MB). CI builds and runs both test
  binaries on ubuntu-24.04 and windows-2022 for every push; all fourteen
  games compile under MSVC, which had never been tried. The published
  AppImage was downloaded to this machine and runs. Three source changes
  the port needed: std::numbers::pi for M_PI, --version answered from
  argv before Qt starts, and a hand-written Fisher-Yates shuffle so a
  seed deals the same game on both standard libraries. Contract and its
  three cold-eyes loops in docs/specs/GHUB-0025-downloadable-builds.md.

## 0.3.1 — released 2026-08-12

- ✅ [GHUB-0026] **The release smoke tests never start Qt, so they cannot see a broken bundle.**
  Both smoke tests run the artifact with --version, and GHUB-0025 made
  --version return before QApplication is constructed so it works headless
  on Windows. The consequence is that neither test loads a Qt plugin, opens
  a window or plays a sound: a bundle missing its platform plugin passes
  every gate and reaches a user as "could not load the Qt platform plugin".

  This is not theoretical. The published 0.3.0 AppImage carries only the
  xcb platform plugin, so it runs on a desktop — verified by downloading it
  and launching it here — but aborts under QT_QPA_PLATFORM=offscreen. The
  staged-tree assertion (INV-7) is the only thing catching a missing plugin
  today, and it checks that the directory is non-empty, not that the right
  plugin is in it.

  The fix is to make the container test actually start the app: bundle the
  offscreen plugin (EXTRA_QT_PLUGINS=offscreen for linuxdeploy-plugin-qt),
  then run the AppImage with QT_QPA_PLATFORM=offscreen under a timeout and
  require that it is still alive when the timeout fires. That exercises Qt
  init, the hub and one game inside a container with no Qt installed, which
  is the property the download actually has to have. The Windows job can do
  the same with Start-Process and a timeout.
  **Layman:** The checks that guard a download prove it can say its version, not that it can open a game.
  Kind: test.
  Lanes: packaging, ci.
  Source: in-session-2026-08-12.
  Progress (2026-08-12): written and lint-clean, not yet verified.
  Both smoke tests now run the artifact twice — once for --version, once
  starting --game spider under QT_QPA_PLATFORM=offscreen, passing only if
  the process is still alive when a 20 s timeout fires. The offscreen
  plugin is bundled for it: EXTRA_PLATFORM_PLUGINS=libqoffscreen.so on
  Linux, an explicit copy of qoffscreen.dll beside windeployqt on Windows.
  The bullet's own prescription (EXTRA_QT_PLUGINS=offscreen) was wrong:
  that name is a deprecated alias for EXTRA_QT_MODULES and matches Qt
  modules, so it would have matched nothing and failed silently.
  Also fixed in passing: the step's shell is bash -e without pipefail, so
  the container's exit status was being discarded by tee.
  Stays in-progress deliberately — release.yml runs on a tag only, so
  nothing has executed this. The v0.3.1 run is its first observation.
  Resolved (2026-08-12): shipped in v0.3.1 and observed green.
  The v0.3.1 release run executed the new checks for the first time.
  Evidence rather than a green tick: the deploy log carries "Deploying
  extra platform plugin: libqoffscreen.so"; the two smoke steps took 35 s
  and 21 s, consistent with a 20 s run survived rather than skipped; and
  the container log carries the offscreen plugin's own
  propagateSizeHints() line, which is Qt initialising inside a machine
  with no Qt. The published AppImage was downloaded here and carries
  libqoffscreen.so and libqxcb.so, where 0.3.0 carried only the latter.

  Two things the cold-eyes gate on GHUB-0025 changed on the way. The
  bullet prescribed EXTRA_QT_PLUGINS=offscreen, which is a deprecated
  alias for EXTRA_QT_MODULES and matches Qt modules — it would have
  matched nothing, silently. The variable is EXTRA_PLATFORM_PLUGINS and
  it takes full sonames. And liveness alone is not a sufficient signal on
  Windows: a release build with no console does not exit when the
  platform plugin will not load, it shows a blocking message box and
  reaches qFatal only when someone dismisses it, so HasExited would have
  passed the exact failure this item exists to catch. That run now also
  asserts the process owns no top-level window.

  Still uncovered, deliberately: the running check runs offscreen, so it
  cannot see a missing DESKTOP platform plugin — the staged-tree
  assertion is the only guard for that, and for the multimedia plugin.
  INV-6's no-window clause fires only on failure, so a green release
  cannot confirm it.

## 0.4.0 — released 2026-08-19

- ✅ [GHUB-0032] **A Canasta hand nobody goes out on can now be scored as dead.**
  New house rule `deadHandIfNobodyGoesOut` in canasta::Rules, off in
  Rules::classic() and ON by default in the House set — the one house
  default that deliberately differs from classic. Engine::scoreHand()
  scores both sides zero when it is on and m_outSeat < 0, which covers
  both ways a hand can die: the stock emptying with nobody able to take
  the pile, and the last stock card being a red three with nothing left
  to replace it.

  Reported after a real game ended 5215-1160 on an exhausted stock with a
  48-card frozen pile nobody could break into. The ending itself was
  correct Canasta and is unchanged; what was missing was the option not
  to score it. The summary panel now says the hand is dead rather than
  only "The stock ran out.", because two zeroes with no explanation reads
  as a lost score rather than a voided hand.

  Save format grows a tail pair (Engine::kTail 2 to 3, view blob version
  3 to 4); a game saved by an older build still loads and comes back
  without the rule.
  **Layman:** When the stock runs out and nobody has gone out, the round can now count for nothing instead of handing a big score to whoever sat on a frozen pile.
  Kind: feature.
  Source: user-report-2026-08-19.

- ✅ [GHUB-0033] **The Canasta AI no longer feeds the meld you are one card from finishing.**
  Ai::chooseDiscard already avoided ranks the opponents had melded, but
  with a flat penalty: feeding a six-card meld cost exactly what feeding
  a three-card meld cost. So with nothing safe in hand it would hand over
  a natural canasta as readily as a harmless card.

  The penalty is now canasta::discardRisk(), a free function beside
  handScoreFor so the ranking can be checked on a hand-built table rather
  than a position played into existence. It scales with the meld's
  distance from a canasta, so the least damaging throw is the meld with
  furthest to go, and it inverts for a rank a canasta has already closed
  under canastaMakesRankSafe — that rank cannot take the pile off anyone,
  which makes it the safest card in hand rather than the most dangerous.

  Unchanged by decision: a frozen pile still costs nothing to feed (it
  needs a matching pair out of hand), and Easy still ignores opponent
  melds entirely so that it stays beatable. canastaLevelsDiffer() still
  passes, so the strength ladder holds.
  **Layman:** The computer used to throw away the card that completed your canasta. Now it works out which of your melds is furthest from finishing and throws into that one instead.
  Kind: fix.
  Source: user-report-2026-08-19.

- ✅ [GHUB-0027] **The pre-push hook skips the pipeline on exactly the pushes that matter most.**
  git feeds the hook one line per ref being pushed, and the loop in
  .githooks/pre-push assigns RANGE inside that loop rather than
  accumulating, so the LAST ref wins. `git push --follow-tags` sends the
  tag last, and a new ref takes the `remotesha = ZERO` branch, which sets
  RANGE to a bare sha. `git diff --name-only <sha>` then compares that
  commit against the working tree — clean, so nothing comes back. CHANGED
  is empty, CODE is empty, and the hook takes its documentation-only path
  and runs `local-ci.sh --lint`.

  Observed on the v0.3.1 push (2026-08-12), which carried CMakeLists.txt,
  release.yml, CLAUDE.md and the spec, and printed "Lint-only run
  (documentation change) — build and tests not run". No harm done: the
  full pipeline had been run by hand minutes earlier. The defect is that
  a release push is the one push where the guard is least likely to be
  questioned and most expensive to get wrong.

  Two things to fix, not one. Accumulate the file list across every ref
  instead of overwriting a single RANGE, and stop using `git diff` for a
  new ref — against a bare sha it diffs the working tree, which is never
  what was meant; `git show --name-only` or a diff against the remote
  branch is. A tag whose commit is already covered by the branch push
  then contributes nothing rather than erasing everything.

  Worth a check while in there: the docs-only path is a real feature and
  should keep working, so the fix needs a case that proves a docs-only
  push still lints and a mixed push still builds.
  **Layman:** The guard that runs the tests before a push quietly does nothing when you push a release.
  Kind: fix.
  Source: in-session-2026-08-12.
  Resolved (2026-08-12): both halves fixed. The loop now accumulates
  the changed files across every ref instead of overwriting a single
  range, and a ref the remote has never seen is asked for the commits it
  adds (`git log --name-only --not --remotes`) rather than diffed as a
  bare sha against the working tree. The docs-only arm is unchanged and
  still lints.

  The check the bullet asked for is `tests/pre-push-test.sh`, wired into
  ctest as `prepush` on Unix. It drives real `git push` calls at a
  throwaway bare remote — so the stdin format is git's own, not a guess
  — and asserts the arm taken for seven cases: first push, docs-only,
  mixed, `--follow-tags` release, new code branch, new prose branch, and
  a deletion. Run against the OLD hook it fails three of them (first
  push, release, new branch); against the new one all seven pass.
  ctest is 3/3.

- ✅ [GHUB-0017] **The other thirteen games have had no legibility pass.**
  The
  owner is partially sighted and reads cards by their pip pattern rather than
  the corner index, which is why Canasta ended up with named discards, a wild
  count on every meld, cards drawn large enough for `CardArt::paintFace` to
  draw a face at all, and a computer that pauses long enough to be followed.
  None of that is true anywhere else. Expected to be wrong, and worth checking
  by rendering each game rather than by reasoning about it: the four solitaires
  draw cards far smaller than Canasta does, Hearts plays a trick with no record
  of what was led, Chess and Draughts announce nothing, and Sudoku's pencil
  marks are a third of a cell. Worth doing as one **Large cards / high
  contrast** switch the hub owns and every game reads, rather than as thirteen
  separate judgements. Large, and most of it is looking rather than typing.
  **Layman:** Make the other games as easy to read as Canasta now is.
  Kind: accessibility.
  Source: in-session-2026-08-11.
  Agreed (2026-08-11): owner approved the single hub-owned "Large cards /
  high contrast" switch as the shape. Moved from considered to planned; not
  yet started.
  Spec (2026-08-13): docs/specs/GHUB-0017-legibility-switch.md, accepted.
  Covers the shared mechanism ONLY — a hub-owned Legibility singleton, a
  GameView::applyLegibility hook, CardArt's 46px threshold exported as
  kFaceMinWidth, the toolbar control, and 2048's ink fixed
  unconditionally. The fourteen per-game passes stay under this bullet
  and follow one at a time, each shown to the owner first (owner's call,
  2026-08-12).

  Two things measurement changed. Contrast is mostly already fine —
  card and Sudoku inks all clear WCAG's 4.5 — so SIZE is the lever and
  the item's "high contrast" half buys less than assumed. And 2048 is a
  plain bug: inkFor() returns near-white for every tile from 8 up,
  giving 1.50-1.72 against a 3.0 floor, so it is fixed for everyone
  rather than behind the switch.

  Cold-eyes: 3 loops, 3 lanes each, 29 verified findings all fixed, 1
  dismissed. Reached the 3-loop cap without an empty loop; §12 records
  the assessment that this is document growth (434 to 727 lines) rather
  than an unsettled contract — no lane challenged the mechanism after
  loop 1. Two invariants (INV-3 card size, INV-6 reversibility) were
  withdrawn to the per-game pass contract: both were untestable against
  a change that adapts no game, and INV-3 was unwritable at all since
  cardWidth() is private on all six card views.
  Mechanism shipped (2026-08-14): src/legibility.* (the singleton, key
  display/legibility, default off), GameView::applyLegibility with the
  connection made in the base constructor, the "🔍 Normal / 🔍 Large"
  toolbar action, CardArt::kFaceMinWidth, 2048's ink replaced by a
  luminance test, and scripts/legibility-check.py (17 contrast pairs +
  INV-4's grep, both green). Four uitest blocks lock INV-1, INV-2, INV-5
  and INV-7; each was seen failing against a deliberate break first.
  ctest 3/3.

  The bullet stays open: no game responds to the switch yet. The fourteen
  per-game passes follow one at a time, each shown to the owner before
  the next is started, and whichever lands first carries withdrawn INV-3
  and INV-6 with its own numbers and owns making its layout observable.

  Three spec clauses the build proved wrong are folded back into §12
  rather than silently fixed — INV-5's "Breaks when" (a drifted block
  does NOT stay green: Scores::clear() wipes the whole settings store),
  INV-1's block needing contains() on both halves, and the script's own
  array parser, which skipped a four-argument QColor and measured the
  wrong Minesweeper colour. §2.3's hand-transcribed table was right.
  Canasta's pass shipped (2026-08-19) — the first of the fourteen, so it
  carries withdrawn INV-3 and INV-6 in its own numbers. Under the switch
  CanastaView::minimumSizeHint() returns 900x656 and cardWidth() floors at
  CardArt::kFaceMinWidth / kMeldScale, so a melded card goes from 37.1 px
  at the smallest window to 46.4 and shows a face. applyLegibility lands
  in-flight cards first (Flight::to is captured at launch) and keeps the
  pre-clamp window size, so turning the switch off is not one-way. Four
  uitest blocks lock it; each was seen red against a deliberate break, and
  the first version of INV-3 passed a broken build until cardsFitTable()
  was added. selftest 366/366, uitest 126/126, ctest 3/3.

  Measurement that shrinks what is left: the other five card games do NOT
  need a size pass. Every card view calls setMinimumSize(minimumSizeHint()),
  so the smallest card each can be driven to is Klondike 67.9, FreeCell
  67.4, Pyramid 68.6, Spider 54.2 and Hearts 52.5 - all clear of the 46-px
  threshold. The spec's 2.1 reasoned from the floor CONSTANTS (30/32/34)
  and named Spider the likeliest to go faceless; no window can drive any of
  them there. Canasta was the only game drawing a faceless card, and only
  in its melds - the opponents' hands are drawn at 0.8 but face DOWN, so
  the threshold never applied to them either.

  Still open: thirteen games unvisited. What is left for them is reading
  pace, contrast and what a game says out loud (Hearts naming the led suit,
  Sudoku's pencil marks at a fifth of a cell), not card size.
  Release decision (2026-08-19): 0.4.0 was considered and deliberately
  NOT cut. [Unreleased] holds six entries and is arguably owed one, but it
  advertises "a legibility switch, on or off for the whole collection"
  while thirteen of the fourteen games still ignore it — so cutting now
  ships a switch that visibly does nothing outside Canasta and 2048's
  unconditional ink fix. Canasta's pass was done first to make that line
  true. Cut 0.4.0 once one or two more passes land, or reword the
  changelog entry to say what the switch actually reaches today; do not
  re-derive this from scratch.
  Sudoku's pass shipped (2026-08-19) — the second of the fourteen, and the
  first that changes no geometry at all. Contrast was never Sudoku's problem
  (pencil ink 4.88:1); the mark font was. Under the switch it goes from
  cell*0.20 to cell*0.29 and turns bold, and nothing else on the board moves —
  no minimum-size change, because Sudoku has no cliff of Canasta's kind and
  the marks scale smoothly with the window. A minimum-size pass here would
  have been invisible at any window a player actually uses.

  Two things worth not re-deriving. Qt::TextDontClip is what the pass really
  turns on: drawText clips to its rect, each mark gets a cell third, and the
  font's LINE box rather than the digit's ink is what has to fit — so 0.20 was
  already near the ceiling and raising the ratio alone clips every mark. And
  the ratio is measured, not chosen: the app font's digits are ~0.685 of an em,
  so ink lands at ~2.74x the ratio as a fraction of the cell third; 0.30 goes
  red at the smallest window, where a 34-px cell rounds the ink up a whole
  pixel. marksFitCell() checks the ink with QFontMetricsF rather than trusting
  that constant, so a platform with taller digits fails rather than drawing
  marks that touch.

  INV-6 lands here as originally written - two renders that must match with a
  third between them that must not. It needed a per-view latch to be seen
  failing; a static one latched during the earlier test block and made all
  three renders symmetric, which is a bad break rather than a passing test.
  INV-3 stays Canasta's - Sudoku draws no cards, and marksFitCell() is this
  pass's equivalent. Five uitest assertions, each seen red against its own
  deliberate break. selftest 366/366, uitest 131/131, ctest 3/3.

  Still open: twelve games unvisited. Sudoku is now off that list, so what is
  left is reading pace, contrast and what a game says out loud - Hearts naming
  the led suit, Chess and Draughts announcing nothing.
  Corrected (2026-08-19) after the Windows CI leg went red. The 0.29 ratio
  recorded above was measured on the wrong thing: it is the largest that fits
  THIS machine's font, and the ceiling is not a property of this codebase but
  of how tall the platform draws a digit. Measured on the owner's Windows box
  over SSH: Segoe UI 0.728 of an em, Arial 0.731, Tahoma 0.760, against 0.685
  here. Under Segoe UI a 0.29 mark is 0.845 of its cell third in exact
  arithmetic - inside the 0.85 limit - and tips past it once tightBoundingRect
  rounds to whole pixels at the smallest cell. windows-2022 failed on exactly
  the assertion written to catch it while ubuntu-24.04 passed.

  No local run could have caught it and that is not drift: scripts/local-ci.sh
  executes ci.yml's own run: blocks, but nothing on Linux drives MSVC, and the
  script says so on every run.

  The fix removes the constant instead of re-tuning it. markFont() probes the
  font once for its ink-per-point, takes the analytic size, then steps down
  until the ink MEASURED AT THE SIZE IT WILL BE DRAWN AT fits - so the mark is
  the largest each platform allows rather than a number right in one place and
  wrong or timid elsewhere. marksFitAt(pointSize) was added because once the
  size is solved "it fits" is true by construction; the assertion with teeth
  is "a step larger would not".

  The regression test became a portability test: it loops over the machine's
  own font families, locally spanning 0.49 to 0.99 of an em, which brackets
  every Windows candidate. Restoring the tuned constant reddens it LOCALLY,
  which is the whole point - verified by doing exactly that.

  Standing note for future passes: a per-game legibility number derived from
  font metrics is a platform property. Solve it, do not tune it.
  Correction to the note above (2026-08-19, same day). Two figures in it are
  not comparable and the conclusion drawn from them was wrong. "This machine
  0.685 of an em" was measured at 7-10 POINT sizes, where hinting rounds the
  ink by a whole pixel; the Windows figures (Segoe UI 0.728, Arial 0.731,
  Tahoma 0.760) were measured via GDI+ at em 100, unbold. Measured properly at
  em 100 this machine's bold face is 0.742 - TALLER than Segoe UI, not shorter.
  So "Windows draws taller digits" is not supported, and the operative cause is
  rasterisation at the small sizes a mark is drawn at rather than the typeface.

  The fix is unaffected and is if anything better justified: solving against the
  ink measured AT THE SIZE IT WILL BE DRAWN is right precisely because the
  rounded number is the one that decides, and no ratio taken at another size
  predicts it.

  The second CI run then failed differently and usefully. "as large as it fits"
  PASSED on Windows - so the solve works there - while an absolute growth
  assertion (1.15x) failed, and the font-family count assertion (>= 5) failed
  because a bare runner installs few faces. Both were assertions about the
  ENVIRONMENT wearing the clothes of assertions about the code. They now ask the
  font what growth is arithmetically available (0.2125 / inkPerEm / 0.20) and
  assert only where there is room, printing the measured figures either way; the
  family count asserts >= 1 and prints what it tried. This machine reports 0.742
  of an em, a mark solved to 9.73pt against 6.80pt normal, and 13 families.

  Lesson worth keeping past this item: a test may assert what the code does, and
  must only REPORT what the platform happens to provide. Three attempts were
  needed here because each rewrite put a new environment constant in the
  assertion.
  0.4.0 cut (2026-08-19), which settles the release decision recorded above.
  The condition it named - "cut once one or two more passes land, or reword
  the changelog entry" - was met both ways: Canasta and Sudoku both landed,
  and the switch's changelog entry now says it is read by those two rather
  than by the whole collection.

  The shipped parts of this bullet were split out first so the release could
  credit finished work: GHUB-0037 (the switch, the hook, kFaceMinWidth and
  2048's ink), GHUB-0038 (Canasta's pass) and GHUB-0039 (Sudoku's pass).
  This bullet stays open for the twelve games still to come. Crediting an
  in-progress umbrella in a changelog reads as a claim the whole thing
  landed, and cut-release stops on it - correctly.

  Published: both artifacts on the releases page, AppImage 49.1 MB and
  Windows zip 61.8 MB, each smoke-tested by the workflow. The published
  AppImage was downloaded here afterwards and confirmed to report 0.4.0 and
  to still be running after six seconds under the offscreen platform.
  Count correction 2026-08-20. The headline says thirteen and it is now
  twelve — Sudoku's pass (GHUB-0039) shipped after this bullet was
  written, alongside Canasta's (GHUB-0038). The headline is a store
  column and cannot be amended in place, so the number lives here.
  Found by a cold lane reviewing CLAUDE.md, which carried the same stale
  figure.
  Closed (2026-08-20) by GHUB-0071, which carries the last twelve
  passes. All fourteen games now change what they paint when the
  switch moves, and a uitest block walks every game the hub can open
  and asserts it — so the umbrella is not closed on a count of
  bullets but on a check that fails if a fifteenth game arrives
  without a pass.

  Two adjacent defects fell out of writing that check and are filed
  separately rather than folded in: GHUB-0072 (Canasta's switch was
  one-way inside the hub, invisible to a bare-view test) and
  GHUB-0073 (Pinball never stopped its ball on deactivate).

  The headline is a store column and still reads "thirteen"; the
  count correction note above already records that it became twelve
  when Sudoku shipped, and it is now zero.

- ✅ [GHUB-0037] **The legibility switch itself, hub-owned and read by every game that has had its pass.**
  Split out of GHUB-0017 (2026-08-19) so the release ledger can say what
  actually shipped. GHUB-0017 stays open: it tracks the fourteen per-game
  passes, twelve of which are still to come, and an umbrella that cannot
  be ticked made every changelog entry crediting it read as a claim that
  the whole thing was done.

  What shipped here is the MECHANISM and nothing that adapts a game:
  src/legibility.* (the singleton, key display/legibility, default off),
  GameView::applyLegibility with the connection made in the base
  constructor so a game built earlier still hears the switch move, the
  "Normal / Large" toolbar action, CardArt::kFaceMinWidth exported so a
  game can compute against the threshold instead of a literal, and
  scripts/legibility-check.py with its 17 contrast pairs.

  2048's ink rides along and is the one thing here a player sees without
  touching the switch. inkFor() picked the colour from the tile's NUMBER,
  so every tile from 8 up got near-white text on mid-orange or mid-yellow
  - as low as 1.50:1 against a 3:1 floor. It is now picked from the tile's
  measured brightness and every tile clears 4.9:1. Fixed for everyone
  rather than hidden behind the switch, because a tile nobody can read is
  a defect and not a preference.

  Contract: docs/specs/GHUB-0017-legibility-switch.md, accepted. Four
  uitest blocks lock INV-1, INV-2, INV-5 and INV-7, each seen red against
  a deliberate break.
  **Layman:** The Large/Normal switch in the toolbar, and the 2048 tiles whose numbers nobody could read.
  Kind: accessibility.
  Source: in-session-2026-08-19 (split out of GHUB-0017 for the 0.4.0 release).

- ✅ [GHUB-0038] **Canasta answers the legibility switch: a melded card shows a face instead of a sliver.**
  The first of the fourteen per-game passes (GHUB-0017 section 9), split
  out so it can be ticked. It carries the two invariants withdrawn from
  the mechanism spec, INV-3 and INV-6, in its own numbers.

  Under the switch CanastaView::minimumSizeHint() returns 900x656 and
  cardWidth() floors at CardArt::kFaceMinWidth / kMeldScale, so a melded
  card goes from 37.1 px at the smallest window to 46.4 and draws a face.
  Growing the melds in place was tried first and cannot work: a face-
  clearing seven-card canasta is about 130 px tall against the 107 px
  bandFor() allows, and the overflow runs into the stock and discard row.

  applyLegibility lands in-flight cards first - Flight::to is a point
  captured at launch, so any geometry change mid-animation misplaces them
  - and keeps the pre-clamp window size so turning the switch off is not
  one-way. Four uitest blocks lock it, each seen red against a deliberate
  break; the first version of INV-3 passed a broken build until
  cardsFitTable() was added.

  Measurement that shrank what was left: the other five card games need no
  size pass. Every card view calls setMinimumSize(minimumSizeHint()), so
  the smallest card each can reach is Klondike 67.9, FreeCell 67.4,
  Pyramid 68.6, Spider 54.2 and Hearts 52.5 - all clear of the 46-px
  threshold. Canasta was the only game drawing a faceless card.
  **Layman:** Turn Large on and Canasta's melded cards get big enough to show their pips rather than a letter in the corner.
  Kind: accessibility.
  Source: in-session-2026-08-19 (split out of GHUB-0017 for the 0.4.0 release).

- ✅ [GHUB-0039] **Sudoku answers the legibility switch: pencil marks grow to the largest that fit, and turn bold.**
  The second per-game pass (GHUB-0017 section 9), split out so it can be
  ticked. Contrast was never Sudoku's problem - the pencil ink measures
  4.88:1 - so this is entirely size. No geometry and no minimum-size
  change: the marks scale with the window, so a minimum-size pass of
  Canasta's shape would have been invisible at any window a player uses.

  The find was that cell*0.20 already sat against a ceiling nobody had
  written down. drawText clips to its rect, each mark gets a cell third,
  and it is the font's LINE box rather than the digit's ink that has to
  fit - so raising the ratio alone clips every mark. Qt::TextDontClip
  hands over the room between ink and line box.

  The size is SOLVED, not tuned, and that cost three red Windows CI runs
  to learn. A ratio measured here is a property of the platform's font and
  its rasterisation at 7-11 point, not of this codebase. markFont() now
  probes the font for its ink-per-point and steps down until the ink
  measured at the size it will be drawn at fits, so the mark is the
  largest each platform allows. The regression test became a portability
  test over the machine's own font families; restoring the tuned constant
  reddens it locally.

  Standing lesson recorded on GHUB-0017: a test may ASSERT what the code
  does and must only REPORT what the platform provides.
  **Layman:** Turn Large on and Sudoku's little candidate numbers get as big as they can while nine still fit in a square.
  Kind: accessibility.
  Source: in-session-2026-08-19 (split out of GHUB-0017 for the 0.4.0 release).

- ✅ [GHUB-0034] **Canasta's rule set and Minesweeper's difficulty are remembered between sessions.**
  One defect shape in two games. Both settings were already
  persisted - but only inside a SAVED game, which is exactly as long as
  the game stays unfinished. CanastaView writes m_useHouse into its blob
  and MinesweeperView writes m_level into its own; saveState() returns an
  empty blob for a game that is over, and HubWindow treats an empty state
  as "clear whatever was stored". So finishing a hand under House rules,
  or winning on Expert, put the player back on Classic and Intermediate
  with nothing to show they had ever chosen otherwise.

  Fixed the way Canasta already stored canasta/sortHand and
  canasta/target: a QSettings key written at the one point every explicit
  choice funnels through, and read in the constructor before the toolbar
  actions are ticked. canasta/useHouse is written in applyRules(), which
  all three rule-set routes call; minesweeper/level is written in
  newGame(), which every level action calls. Minesweeper's read is
  clamped, because the store is a file the game does not own and an
  out-of-range index reads kLevels past its end.

  restoreState() deliberately does NOT write either key: resuming a saved
  game should not re-point the preference at the game being resumed.

  Six uitest assertions, each written as the player meets the setting -
  choose, close, reopen - and each seen red against its own deliberate
  break. Asserting the key alone would pass on a build that writes it and
  never reads it back, which is half the defect. selftest 366/366, uitest
  137/137.

  Not done here, and not asked for: Sudoku's Easy/Medium/Hard is the same
  shape and is still forgotten, as is Spider's suit count.
  **Layman:** Pick House rules or Expert once and the game opens that way next time, instead of forgetting as soon as you finish a game.
  Kind: fix.
  Source: user-request-2026-08-19.

- ✅ [GHUB-0035] **The computer plays the first round knowing its throw cannot be taken, and both teams' opening minimums are on the table.**
  Three things, all from the owner in one sitting.

  The RULE was already right and already implemented. noMeldingFirstRound
  bars melding until every seat has played, and validateTake refuses while
  that holds, on the stated grounds that taking the pile always melds the
  top card. What was missing was that the AI had no idea: not one
  reference to the first round anywhere in canastaai.cpp.

  Two seats' worth of arithmetic decide it. m_turnsTaken counts finished
  turns, so the seat playing now is turn m_turnsTaken and the seat after
  it is m_turnsTaken + 1 - which is why Engine::discardCannotBeTaken() is
  +1 and meldingAllowed() is not. Seats 1 to 3 throw into a pile nobody
  can touch; the FOURTH seat's throw is live, because the next turn is the
  first seat's second and the rule has lifted by then. Getting that wrong
  is right three times in four.

  What the AI does with it. A black three's only worth is stopping the
  next seat taking the pile, so in the safe window the +12 bonus becomes a
  -15 penalty - held, it still blocks later; thrown, it buys nothing. Kept
  small enough that a hand with nothing else legal still throws one.

  The other half is subtler and the first attempt at it was DEAD CODE.
  "The throw is free, so dump your most dangerous card" cannot be built on
  discardRisk, because that returns 0 for any rank the opponents have not
  melded and under this very rule nobody has melded yet - so it is zero
  for every card in the hand. What ships instead gathers every
  pile-safety judgement into one `safety` accumulator and drops the lot
  when the throw cannot be taken, leaving the hand-value terms to answer.
  Play outside the first round is unchanged to the last decimal, which the
  AI strength ladder confirms.

  Display, and the owner's reason for it: he does not look at the status
  bar during a game - his focus is the play area - so both additions are
  ON THE TABLE. The centre strip gains "FIRST ROUND - your throw is safe",
  switching to "FIRST ROUND ENDS - the next seat can take" on the fourth
  seat, which is exactly the moment the protection stops. Each score plate
  gains its team's opening requirement beside the team name, gold while
  owed and dim once paid; the plate minimum widened from 150 to 178 px
  because at 150 the two strings met in the middle at the smallest window.
  Verified by rendering the table at 1000x720 and at the 720x560 minimum
  and looking at both.

  noMeldFirstRound now defaults ON in the House set - the owner's family
  rule rather than a variation offered. Only reaches a profile that has
  never saved house rules; a stored 0 is a choice and stays one.

  Seven selftest assertions, each seen red against its own deliberate
  break. selftest 397/397, uitest 137/137. The AI ladder still holds at
  all four rungs, and one of the breaks toppled "expert beats hard",
  which is the ladder proving it is sensitive to this change rather than
  decorative.
  **Layman:** Under house rules nobody can take the pile in the first round, so the computer stops wasting its black threes there - and each team's "points needed to open" now shows on its own score plate.
  Kind: enhancement.
  Source: user-request-2026-08-19.

## 0.5.0 — released 2026-08-31

- ✅ [GHUB-0007] **Hearts saves and resumes.**
  Hands, tricks taken, passing
  direction and the running scores. The longest game in the hub after Canasta.
  **Layman:** Close Hearts mid-game and come back to it.
  Kind: implement.
  Lanes: hearts.
  Resolved (2026-08-25): `HeartsEngine::save`/`load` write the position -- both
  hands and passes, both score columns, the trick on the table, phase, hand number,
  whose turn it is, the leader, the last winner, the trick count and whether hearts
  are broken -- and `HeartsView` adds what the view holds that the rules do not:
  the cards lifted for a pass nobody has confirmed, and whether a finished trick is
  still sitting there.

  No move log, so the save is the position and the PACK re-checks it, the way
  Spider and Pyramid do rather than the way Chess does. Hearts takes four cards out
  of play with every collected trick, so it gets `fitsPack` plus a count of its
  own: hands plus the cards on the table must equal fifty-two less four per trick.
  Without that a blob restores a full hand of thirteen into trick nine, which is a
  position the game cannot reach and a hand that cannot be played out.

  The clock is deliberately NOT restarted in restoreState. The hub calls activate()
  immediately afterwards and that already works out whether the computers owe a
  move; starting it in both places runs the timer twice.

  Checked in uitest the way the other eleven are -- save, restore into a fresh
  view, and the two renders must be the same picture, against a fresh deal that is
  different. The count check is exercised by a forged blob, and the forgery was
  verified to hit the check it names: with the count test removed the blob loads
  and the check goes red, so it is not passing for some other reason.

- ✅ [GHUB-0009] **Sudoku saves and resumes.**
  Grid, pencil marks and elapsed
  time. Pause already covers the walk-away case, so this is the smaller half.
  **Layman:** Close a puzzle part way and come back to it.
  Kind: implement.
  Lanes: sudoku.
  Resolved (2026-08-25): `SudokuGrid::save`/`load` write the solution, the clues,
  what has been entered and the pencil marks; `SudokuView` adds the level, the
  cursor, pencil mode, the error highlight, the pause state and the elapsed time.

  The time is taken from `elapsedMs()` rather than the banked `m_elapsedMs`, which
  is missing whatever the clock has run since it was last banked -- saving the
  banked figure would quietly give the player back time they had already spent, and
  this game records a best time.

  No pack to check against, so what refuses a board the game could not have reached
  is the puzzle itself: the stored solution has to be a COMPLETED grid -- every row,
  column and box holding each digit once -- every clue has to agree with it, and a
  clue cannot have been written over or carry a mark. Everything else in the save
  is measured against the solution, so if the solution is real the rest cannot be
  nonsense.

  The view restores as suspended with the clock banked, for the same reason Hearts
  does not start its timer: the hub calls activate() straight after, and that is
  what picks the clock up. Starting it here as well charges the player for the
  moment in between.

  Checked in uitest like the others, and the forged-blob check was verified to hit
  the solution test rather than passing by accident -- with that test removed the
  all-ones solution loads and the check goes red.

- ✅ [GHUB-0031] **The Windows build rides on an action GitHub is deprecating the runtime under.**
  Every CI run now annotates: `ilammy/msvc-dev-cmd@0b201ec74f` (v1.13.0)
  targets Node.js 20 and is being FORCED onto Node.js 24. Today that is a
  warning and the Windows leg is green. When the forcing is withdrawn the
  action fails, and it is used in both workflows — `ci.yml:70` and
  `release.yml:216` — so it takes the Windows build and the Windows half of
  every release with it.

  Not urgent and not silent: it prints on every run. The fix is a version
  bump, and it must keep the pinned form — a commit SHA with the version in
  a trailing comment — because these workflows publish binaries strangers
  download and a moved tag on a third-party action would run arbitrary code
  against them. Check upstream has a Node 24 release first; if it has not,
  the fallback is calling `vcvarsall.bat` directly, which is fewer moving
  parts than an unmaintained action.

  Source: https://github.blog/changelog/2025-09-19-deprecation-of-node-20-on-github-actions-runners/
  **Layman:** A helper GitHub uses to build the Windows version is running on an old engine that GitHub will switch off; when it does, Windows builds and releases stop.
  Kind: chore.
  Source: in-session-2026-08-14 (CI annotation on run 31811637751).
  Resolved (2026-08-25): upstream is unmaintained -- v1.13.0 (2024-01) is
  still the latest release and master still declares `node20`, last touched
  2024-03 -- so the bump route does not exist and the bullet's own fallback
  was taken. `scripts/setup-msvc.ps1` does what the action did: ask vswhere
  for the VS install, run its vcvarsall.bat, and export only the variables it
  changed. Shared by ci.yml and release.yml rather than inlined twice, so the
  release cannot drift from what CI proved.

  Verified on the wintest box rather than assumed: 38 variables exported,
  cl.exe reachable on the exported Path, INCLUDE / LIB / LIBPATH /
  VCToolsInstallDir / VSCMD_ARG_TGT_ARCH all present. That probe also
  corrected a claim this session had written down wrongly -- vcvarsall DOES
  put Visual Studio's own ninja.exe on PATH, via
  CommonExtensions\Microsoft\CMake\Ninja, so the spec's original statement
  was right and the "it comes from the runner image" replacement was not.

  One less third-party action holding a foothold in workflows that publish
  binaries strangers download, which is the same reasoning that dropped
  softprops/action-gh-release.

- ✅ [GHUB-0041] **A donate entry in the hub, pointing at the funding links this repo already declares.**
  Asked for 2026-08-19. `.github/FUNDING.yml` was missing from this repo and
  was copied in from the other projects on the same day, so the three links
  now exist in one place and are already the sidebar button on GitHub:
  GitHub Sponsors (milnet01), Patreon (AntsProjectsHub) and the PayBru tip
  page.

  The links live in FUNDING.yml and the code must not restate them by hand.
  A hardcoded URL in a .cpp is a fourth copy that drifts the day one of the
  three changes, and nothing would catch it. Two honest options and the
  choice is not made: read the YAML at build time and generate the entries,
  or list them once in a small table with a check that fails if it and
  FUNDING.yml disagree. Prefer whichever is smaller.

  Prior art to copy rather than invent: Ants_Terminal's mainwindow.cpp has
  a Donate submenu that opens each link with QDesktopServices::openUrl and
  says so in the status bar. The mechanism transfers; the status-bar part
  does not, because GHUB-0040 is on file precisely for that reason.

  Where it goes is open. The hub has a tile grid and a toolbar, and neither
  obviously owns it — a Help menu entry is the conventional answer, a small
  tile is the discoverable one, and a tile costs a slot in a grid that is
  already fourteen games wide. Worth asking rather than deciding.

  Legibility is the same constraint as everywhere else here: whatever it
  is, it says in words what it does and where it will take you before it
  opens a browser, rather than showing a bare icon.
  Decided 2026-08-19 by the owner, closing the two open questions above.
  It lives in the Help menu — so the tile grid keeps all fourteen of its
  slots for games, and the entry is where a stranger already looks for
  "about this program".

  And it asks. Every 150th launch of the app shows a popup inviting a
  donation. That needs a launch counter in QSettings beside the other
  persisted preferences, incremented once per process start rather than
  per game opened, so a session that plays six games still counts as one.
  150 is roughly a prompt every few months at a game a day, which is the
  point: rare enough not to be a nag.

  Three things the popup owes, none of them decided yet and none of them
  expensive. It says what it is before it says what it wants, in words
  large enough to read (the legibility switch applies to it like anything
  else). It offers a way to stop being asked, because a popup that cannot
  be turned off is one the player learns to dismiss without reading, which
  loses the request as well as the goodwill. And it never appears over a
  game in progress — a startup prompt is an interruption, but an
  interruption at the hub is a different thing from one on your turn.

  Worth testing rather than assuming: the counter must survive the app
  being killed rather than closed, and 149 → 150 → 151 must show the popup
  exactly once. An off-by-one here shows the prompt every launch, which is
  the failure everyone remembers.
  Resolved 2026-08-20. The Help menu is new — the hub had no menu bar at
  all — and carries one entry, Support this project…, which opens a
  dialog rather than a browser. The dialog says what it is before what it
  wants, then offers one named button per link with the address spelled
  out underneath, so the destination is readable before the browser opens
  rather than after. The legibility switch reaches it: it reads the
  setting at construction and enlarges its own font, which is enough for
  something that lives a few seconds.

  The link question was settled by generating rather than checking.
  CMakeLists.txt reads .github/FUNDING.yml at configure time and writes
  src/funding.h.in out to funding.h, so there is no second copy to drift
  and nothing to keep in step. A funding key the loop has no rule for
  STOPS THE BUILD, which is the property that matters: a silently dropped
  link looks exactly like a working build. Proved by adding
  `ko_fi: antsprojects` to the YAML and watching cmake refuse. A uitest
  check counts the non-comment keys back out of the file and demands the
  same number of entries, as a second guard on the same thing.

  The prompt is every 150th launch, counted per process in QSettings
  (`donate/launches`) and written as it is read, so a killed process still
  counted. `donate::launchOwesPrompt` is pure, which is what makes the
  off-by-one everyone remembers checkable without touching stored
  settings — 149 does not ask, 150 asks, 151 does not ask again, and 600
  launches owe exactly four prompts. The prompt carries a "Keep asking me
  now and then" switch, stored as it is toggled rather than on accept, so
  closing with the window button honours the choice. It never appears over
  a game: `--game` goes straight into play, and that launch is skipped. It
  is also deferred to the event loop so the window is up and painted
  first.

  17 new UI checks, each proved able to fail by breaking the code it
  guards. uitest 168/168, ctest 3/3, `scripts/local-ci.sh` green.
  **Layman:** A way to support the project from inside the game, using the same donation links the repository already lists.
  Kind: feature.
  Source: user-request-2026-08-19.

- ✅ [GHUB-0046] **A game you have left keeps playing itself, and Pinball costs a fifth of a CPU core to do it.**
  Measured rather than suspected. A hub sitting on the Pinball page used 1120 ms
  of CPU in a five-second window -- 22% of one core -- with the ball parked and
  nobody touching it. The tile grid over the same window used 0 ms. The table
  steps every 16 ms whether or not anyone is watching.

  The hub already has the seam that fixes this. `openGame()` calls `deactivate()`
  on the page being left and `activate()` on the one arriving, and Minesweeper,
  Sudoku and Canasta all override `deactivate()` -- Minesweeper's even banks its
  clock so the timer resumes where it was left rather than where it would have
  got to unattended. **Pinball, Snake and Hearts own a `QTimer` and override
  nothing.** Pinball's timer stops only at `gameOver()`, so once the page has
  been opened the cost follows you into every other game until the app closes.

  It is not only CPU, and the other two symptoms are worse. `PinballView::tick()`
  plays the bumper, slingshot and drain effects, so an invisible table makes
  noises over the game you are actually playing. And the simulation keeps running,
  so the ball drains and the balls are spent while you are elsewhere -- the same
  for Snake, which keeps moving and dies unattended. A player who ducks out to
  the tile grid mid-ball comes back to a game that played itself badly.

  The work is three `deactivate()` overrides following the pattern already in the
  tree, plus the test that stops this recurring: every registered game gets
  activated, deactivated, and asserted quiet. Written as a property of the whole
  registry rather than three named games, a fifteenth game with a timer is caught
  the day it lands rather than the day someone measures again.
  Shipped (2026-08-20) as GHUB-0073 (Pinball) and GHUB-0074 (Snake
  and Hearts) — all three deactivate() overrides this bullet names,
  plus gamesStopTheirClocks, which is the registry-wide test it asks
  for: every game the hub can open is activated, deactivated and
  asserted to have no QTimer still running, so a fifteenth game with a
  clock is caught the day it lands.

  Recorded plainly because it is a process failure worth not
  repeating: this bullet already existed, with the diagnosis, the three
  named games and the shape of the test, and the work was done without
  finding it. It was reached the long way round — a cold-review lane
  asked whether the new stop-on-leave assertion really reached only
  Pinball — and two duplicate items were filed before anyone looked
  here. The roadmap is the first place to check when a defect turns
  up, not the last.

  What is NOT covered by those two, and stays with this bullet's
  neighbours: the CPU measurement is not re-taken. This bullet's 1120
  ms per five seconds was measured with the ball parked on an open
  Pinball page; stopping the clock on leave removes the cost of
  carrying Pinball into other games, which is what the measurement was
  about, but nothing here re-measures it. GHUB-0049 owns the fact that
  nothing in the project can measure a frame at all.
  **Layman:** Open Pinball once and the fan stays on for the rest of the session, even while you are playing Chess.
  Kind: fix.
  Source: in-session-2026-08-20.

- ✅ [GHUB-0047] **The computer thinks on the drawing thread, so the window stops answering while it does.**
  There is no `QThread` and no `QtConcurrent` anywhere in `src/`. Every engine
  runs inside the signal handler that started it, on the thread that also paints
  and handles input, so the window is genuinely frozen for the duration: no
  repaint, no resize, no menu, and on some desktops a "not responding" prompt.

  CLAUDE.md already records the consequence for Chess -- Hard's worst observed
  middlegame answer is about 1.2 seconds -- and records the workaround, which is
  that `planFor()` hands each level a node budget rather than a depth, because
  depth alone would freeze the window. **That budget is currently doing two jobs:
  choosing how strong the engine is, and keeping the UI alive.** Only the first
  is a game-design decision. Reversi at depth 6 and Draughts sit behind the same
  constraint.

  The architecture is already most of the way there, and this is the argument for
  doing it here rather than living with the freeze. The rule that a rules core
  never includes a widget means every engine is Qt-free or QtCore-only, takes a
  value-type position, and returns a move -- which is exactly the shape that moves
  to a worker thread without redesign. `Board` is copied per search node by
  design; nothing is shared to race over.

  Two things the item must not lose. `ChessView::advance()` is the single point
  that moves the game on, and a threaded reply must route back through it rather
  than becoming a second path -- CLAUDE.md names that trap for Reversi in the same
  words. And a search that is still running when the player starts a new game,
  switches level, or leaves the page has to be abandoned rather than awaited; that
  cancellation, not the threading, is where this kind of change usually goes
  wrong.

  The visible win is a window that stays alive and a "thinking" indicator that can
  actually animate. The strength win is separate and optional: with the UI no
  longer hostage to it, the node budget can be reconsidered on merit.
  Resolved (2026-08-28): Chess, Reversi and Draughts now search on a
  worker thread. Measured on a middlegame position at Hard: the window
  went from 420ms with no response, in one stretch, to 8ms — which is
  what an idle window gives.

  A prerequisite the bullet did not mention, and it would have been a
  real bug. All three engines pick between equally-good moves with a
  function-local `static std::mt19937`. C++ guarantees thread-safe
  INITIALISATION of one and says nothing about using it, and an
  abandoned search keeps running while its replacement starts, so two
  threads can be inside that function at once. They are `thread_local`
  now. Per-thread seeding costs nothing: it only breaks ties.

  The cancellation is by generation, as the bullet asked. Every search
  carries the number the game held when it set off; an answer whose
  number no longer matches is dropped. Bumped by a new game, an undo, a
  level change, a restore and the hub leaving the page. The worker is
  left to finish rather than made to poll a flag — it holds only copies,
  it cannot reach the game, and stopping it early buys the player
  nothing.

  Abandoning what is in flight turned out NOT to be enough on its own.
  advance() schedules the search on a short timer, so one that had been
  SCHEDULED before the hub left would still set off afterwards and play
  a move on a board nobody was looking at — GHUB-0073's fault in a new
  form. m_paused closes it, and activate() picks the thinking back up so
  the game is never left stuck on the computer's turn.

  Undo changed behaviour deliberately. All three refused while the
  engine was thinking, which was free when the window was frozen and the
  player could not press it. Now they can, and waiting for a search
  whose board is about to be discarded is the one thing the bullet said
  not to do — so it abandons instead.

  ChessView::advance() is still the single point that moves the game on;
  the answer routes back through it rather than becoming a second path.

  Verified. The freeze test measures the LONGEST GAP between heartbeat
  ticks, not how many there were — counting was the first attempt and it
  PASSED on the unfixed build (50 ticks against an idle 60), because one
  100ms freeze inside a 300ms window still leaves most ticks standing.
  Red/green with the gap metric: 420ms unfixed, 8ms fixed. A second
  weakness was caught by the sanitizer build, where the same search takes
  17.6s: the check that the move actually gets played waited a fixed
  4000ms and failed. It waits for the outcome now, which is the project's
  own rule about asserting the code rather than the machine.

  Lifetime is the other risk and it is covered: six rounds that abandon a
  running search by every route and then destroy the view outright, run
  under ASan+UBSan with no error.

  ThreadSanitizer was tried and is NOT usable here, so it is not being
  claimed as evidence either way. Against a system Qt built without
  instrumentation it reports thousands of races entirely inside Qt's own
  allocator between Qt's own pooled threads — including on paths this
  change never touched, and Qt was already spawning pool threads before
  it. What is worth recording: not one report names an engine core, which
  is the code that actually runs on the worker.

  Not done: the node budget still does two jobs, choosing strength and
  bounding the wait. The bullet calls reconsidering it separate and
  optional, and it is a game-design decision rather than this one.

  Windows unverified locally — the wintest box was powered down. CI is
  the check, and this adds a Qt component (Concurrent) as well as
  threading, so both legs are worth watching. ctest 6/6, local CI green.
  **Layman:** When the computer is working out its move the whole window freezes -- it cannot even be resized until it finishes.
  Kind: perf.
  Source: in-session-2026-08-20.

- ✅ [GHUB-0048] **Every card is drawn from scratch, every frame, and nothing is ever cached.**
  There is no `QPixmap` and no `QPixmapCache` in the entire source tree. Every
  pixel is painted by `QPainter` on every paint event.

  What one card costs, from `CardArt::paintFace` and `Theme::paintDropShadow`:
  three stacked translucent rounded rectangles for the shadow, a rounded-rect
  path, a linear-gradient fill, a stroked outline, then the corner index twice
  -- once rotated 180 degrees -- with four `QFont` mutations between them, and
  finally up to ten pips. All antialiased. Canasta drives a 16 ms timer during
  its card flights and repaints the whole table, so roughly fifty cards pay that
  price sixty times a second while a single card is in the air. The fourteen hub
  tile miniatures are the same story on a smaller scale: each repaints its whole
  illustration on hover in and hover out.

  A face is a pure function of rank, suit, width and the legibility state. It is
  the textbook cache, and the drawing code is already isolated behind
  `cards/cardart.*` so the change has one home.

  Three traps, and the first is a hard requirement rather than a refinement. **A
  cached pixmap must carry its device pixel ratio** or every card goes soft on a
  HiDPI screen -- for a partially sighted player that trades a cost he cannot see
  for a blur he can, which is a straight loss however fast it runs. **The
  legibility switch belongs in the cache key**, since it is exactly what changes
  the size a card is drawn at, and Canasta already draws melds at 0.74 and
  opponents' hands at 0.8 of the base width -- three live sizes per card in one
  view. And **`CardArt::kFaceMinWidth` still decides what gets drawn**: below 46
  pixels there is no face to cache, only a corner index.

  The second half of the same problem, and deliberately second: every `update()`
  in the tree is the whole-widget form. A card crossing the table invalidates the
  forty that did not move. `update(QRect)` over the union of where a flight was
  and where it now is would cut that, but it is fiddly and easy to get subtly
  wrong -- a missed rectangle leaves smears on screen. Do the cache first, measure
  again, and only reach for this if the number still justifies it.
  Resolved (2026-08-25): the owner reported Canasta slowing down during play, and
  this was it. Measured with the new `--bench` (GHUB-0049), a RESTING Canasta table
  cost 24.10 ms a frame against its own 16 ms timer -- so the game could never meet
  its clock, and it got worse as the hand filled up. Now 8.87 ms. Klondike 20.42 ->
  4.09, Canasta mid-deal 7.92 -> 3.27, the hub grid unchanged at ~2.3.

  What shipped is a pixmap cache for card BACKS only, in cardart.cpp, keyed on size,
  deck and the scale the card actually lands on screen at. perf put `CardArt::paintBack`
  an order above `paintFace` and the reason is in the code: a back is ~50 antialiased
  lines clipped to a rounded path, and Canasta keeps three fanned hands of backs plus
  the stock on the table at all times.

  FACES ARE DELIBERATELY NOT CACHED, and that is the finding rather than a shortcut.
  A cached pixmap under the rotation of a fanned hand is resampled and goes slightly
  soft; on a back there is nothing to read, on a face there is, and this game is read
  by pip pattern. The bullet's own first trap says the same thing about HiDPI. Do not
  "finish the job" without measuring what it does to a face at the smallest scale the
  game draws one.

  The second half -- update(QRect) instead of whole-widget update() -- is answered
  rather than deferred. The bullet said to do the cache first, measure again, and
  only reach for it if the number still justified it. At 8.87 ms against a 16 ms
  budget it does not.

  Two things worth keeping. The shadow padding inside the cache must be a WHOLE pixel:
  with a fractional one the card sits at a fractional offset inside the pixmap and
  every lattice line antialiases differently -- 542 pixels of one back moved by more
  than 8 levels. And byte-identity was never available: the ORIGINAL code draws the
  same back with a max channel difference of 35 when moved thirteen WHOLE pixels
  sideways, so the lattice rasterisation is position-dependent on its own. The cache's
  residual is that same effect, not a new defect -- measured with a scratch probe, both
  at max 35.

  Also a method note for the next visual change: `--shot` CANNOT compare two card
  games. Two runs of the same build differ in 101,741 of 740,000 pixels because the
  deal is random. That is GHUB-0093, and it cost two wrong readings here before it was
  spotted.
  Correction (2026-08-25, same day): the note above says faces are deliberately not
  cached. That was true when it was written and is no longer. Read the note below
  instead; the reasoning behind it stands, and only its conclusion changed.

  The measurement that changed it: a sweep of all fourteen games -- which the note
  above had not taken -- put FreeCell at 18.81 ms, the SLOWEST board in the
  collection and worse than Canasta ever was, with Pyramid at 10.50. Both deal
  their whole layout face UP, so no back cache reaches them.

  What the sweep also showed is that the quality argument and the speed argument
  were never actually in conflict. Resampling only happens under a ROTATION. Every
  solitaire lays its cards out square, so a face cache reaches FreeCell, Pyramid,
  Klondike and Spider through the pixel-exact path and is not resampled at all. So
  faces are now cached when the card is unrotated, and still drawn live when it is
  fanned -- Canasta's and Hearts' hands.

  Measured with the scratch probe, against the build without the face cache: six
  unrotated faces came back with a max channel difference of 2 out of 255 and not
  one pixel over 8, and the fanned face was byte-identical, which is what "drawn
  live" has to mean.

  Fourteen games, before -> after in ms/frame: FreeCell 18.81 -> 3.15, Pyramid
  10.50 -> 2.66, Canasta 9.64 -> 7.00 (at rest 24.10 -> 7.70), Hearts 5.80 -> 1.87,
  Solitaire 5.70 -> 2.78, Spider 5.24 -> 2.01, Draughts 4.94 -> 3.95, Chess 4.46 ->
  3.39, Pinball 3.94 -> 3.47, Reversi 3.03 -> 2.48, Minesweeper 2.90 -> 2.42,
  Sudoku 2.16 -> 1.83, Snake 1.86 -> 1.57, 2048 1.30 -> 1.02. The non-card games
  draw no cards and their movement is run-to-run noise -- do not read it as a win.

  One defect found and fixed on the way, and it is the reason for the new
  cardArtKeyDecidesThePicture check: the cache key rounded a card's size to whole
  device pixels while the DRAWING used the exact size, so two rects a fraction of a
  pixel apart shared one entry and whichever drew first decided the picture. A
  frame drawn after an eviction then differed from the same frame before one. It
  surfaced as FreeCell failing the existing legibility reversibility check, and
  only because enough games had run first to fill the cache -- luck rather than a
  guard. Both key and content now derive from the snapped size.

  That new check was itself wrong twice before it was kept, both times passing
  against the defect it was written for, and both times caught by reintroducing the
  defect and watching it stay green. First it drew the subject at an integer width,
  where the rounding it was testing does nothing. Then its cache-emptying loop tied
  `deck` to `i % 2` while the width was `30 + (i % 60)` -- 60 is even, so every
  width got exactly one deck, 60 distinct back keys against a 64-entry bound, and
  the back cache never emptied at all. A test that has never been seen to fail is
  not evidence.
  **Layman:** The card games redraw all fifty-odd cards sixty times a second, even the ones sitting still.
  Kind: perf.
  Source: in-session-2026-08-20.

- ✅ [GHUB-0049] **Nothing in the project can measure a frame, so no painting fix can be proved.**
  The three items above were found by reading source, and only the first carries a
  number -- taken by hand from `/proc` against a running process on 2026-08-20,
  under the offscreen platform, and not repeatable by anything in the repository.
  That is the gap. `gameshub_selftest` proves rules and `gameshub_uitest` proves
  widgets, and neither has ever asked how long anything takes.

  This project already knows what to do when a number matters, and does it well.
  Chess move generation is proved by perft against published totals rather than by
  eyeballing. Canasta's four AI levels are played against each other rather than
  described, which is how Hard was caught being weaker than Medium. Sudoku's mark
  font is solved against measured ink and the test loops over the machine's own
  font families. The same instinct has simply never been pointed at frame cost.

  The smallest useful version: a check that renders a view into a `QPixmap` a
  fixed number of times and reports the milliseconds -- the `render()` trick the
  UI tests already use to force `paintEvent` through, with a clock around it.
  Canasta mid-flight, a full Klondike tableau and the fourteen-tile grid are the
  three that would say the most.

  **Report the number; do not assert a threshold.** CLAUDE.md's own rule from the
  three red Windows runs is that a test may assert what the code does and must
  only report what the platform happens to provide, and a frame time is a property
  of the machine, the compositor and the graphics stack -- exactly the kind of
  constant that passes here and reddens on `windows-2022`. A printed figure that a
  human compares before and after is worth having; a hardcoded budget is a red CI
  leg waiting for a slow runner.

  One thing it can assert honestly, because it is a property of the code rather
  than the machine: a view that has been deactivated does no work at all. That is
  the permanent guard for the first item in this section.
  Resolved (2026-08-25): `frameCost()` in tests/uitest.cpp, runnable alone as
  `gameshub_uitest --bench`. Four subjects rather than the three suggested --
  Canasta mid-deal, Canasta at rest, a full Klondike tableau and the fourteen-tile
  grid. Canasta at rest was added after the fact and is the one that mattered: it
  costs THREE TIMES what mid-deal does, which is the opposite of the guess, because
  a resting table has every card drawn where a dealing one still has most of them
  in the stock.

  Reports and does not assert, as the bullet asked. The one assertion is the one it
  named -- a deactivated view does no work -- and it ships with a positive control,
  because a paint counter that never fires under the offscreen platform would pass
  the deactivated half for free and prove nothing.

  It paid for itself inside the hour: GHUB-0048 was measured, fixed and re-measured
  against it, and the first fix attempt was caught making the picture worse.
  **Layman:** There is no way to check whether a speed-up actually sped anything up.
  Kind: test.
  Source: in-session-2026-08-20.

- ✅ [GHUB-0050] **Every action is pinned to a commit, and then the release downloads two unpinned binaries and runs them.**
  `release.yml`'s Fetch linuxdeploy step pulls
  `linuxdeploy-x86_64.AppImage` and `linuxdeploy-plugin-qt-x86_64.AppImage` from
  the `continuous` release tag, `chmod +x`es them, and hands them the AppDir.
  Those two binaries produce the artifact that strangers download. There is no
  checksum, no signature and no pin — `continuous` is a tag that moves by design,
  so the workflow does not build the same thing twice and cannot tell if it did.

  This is not a general worry, it is this project's own stated rule going
  unapplied twenty lines away. CLAUDE.md § Releasing says every action is pinned
  to a commit SHA with the version in a trailing comment, and gives the reason
  verbatim: *these workflows publish binaries that strangers download, and a moved
  tag on a third-party action would run arbitrary code against them.* Both
  sentences are true of a curled AppImage; only the actions got the treatment.

  linuxdeploy publishes no stable release tags, which is presumably why it was
  fetched this way, so the fix is a recorded SHA-256 per binary and a
  `sha256sum -c` before either is made executable. That turns an upstream change
  into a failed build with an obvious diff, which is exactly what a SHA pin buys
  for an action. Refreshing the digest becomes a deliberate commit — the moment to
  look at what changed — rather than something that happens silently on the next
  release.

  The check belongs in `zizmor`'s territory conceptually but no linter will catch
  it, because it is a `run:` block rather than a `uses:` line. That is the whole
  reason it survived: the automated check looks at the field this hole is not in.
  Resolved (2026-08-31), recorded 2026-09-06. The fix landed in d06473a
  "audit: the release stops trusting a moving tag" and shipped in
  v0.6.0; the bullet was never flipped, so the item sat planned while
  the work was done -- and a session picking the next 1.0 item was about
  to redo it. release.yml's Fetch linuxdeploy step now pins both
  binaries to dated release tags (LINUXDEPLOY_TAG, PLUGIN_TAG), carries
  a SHA-256 for each, and runs sha256sum -c on both BEFORE chmod +x,
  which is the ordering that matters. The linuxdeploy sum is GitHub's
  own published asset digest; the plugin's release predates that API
  field so its sum was computed from the downloaded asset, and the
  workflow comment says so. No other unpinned fetch remains in
  release.yml. Consequence for the 1.0 bar: with GHUB-0031, GHUB-0067,
  GHUB-0075 and now GHUB-0050 shipped, TWO of versioning-overrides.md
  section 2's six remain -- GHUB-0054 and GHUB-0053.
  **Layman:** The tool that packages the Linux download is fetched fresh each time from a link that can change, and whatever arrives builds the file people download.
  Kind: security.
  Source: in-session-2026-08-20.

- ✅ [GHUB-0052] **Ten hand-audited parsers, and nothing but hands checking them.**
  `restoreState()` has ten implementations, and they are the app's entire untrusted
  input surface — SECURITY.md names it as the one thing parsed that the app did
  not write. The code is good. `cardcodec::readPile` caps its count against
  `kMaxPileSize` before it reserves; `readCard` range-checks suit, rank and deck
  before any of them becomes a `Card`; Chess refuses a version mismatch, caps the
  move list at 1024 plies, and matches every move against `legalMoves()` so the
  file supplies from/to/promotion and the generator supplies the flags; Draughts
  bounds a jump chain at twelve because that is how many men there are.

  Every one of those bounds was put there by a person thinking about it, and every
  one of them is invisible to the test suite. Nothing feeds a malformed blob to
  any parser. The eleventh game, or an edit to the tenth, has nothing to fail
  against.

  This project already knows the answer to this shape of problem. A chess move
  generator is proved by perft rather than by eyeballing, for exactly the reason
  that bugs of this class do not surface reliably by playing. The equivalent here
  is a fuzz harness: take each registered game's `saveState()` output as a seed,
  mutate it — flipped bits, truncations, inflated counts, appended garbage — feed
  it back through `restoreState()`, and require that it never crashes and never
  leaves the game half-loaded. A parser that returns `false` has passed.

  **Build it under AddressSanitizer and UndefinedBehaviorSanitizer or it proves
  almost nothing.** An out-of-bounds read that happens to land in owned memory
  returns a wrong answer quietly and the harness scores it a pass; under ASan the
  same run aborts on the spot. Fuzzing without sanitizers is the version of this
  that looks done. That is the same trap CLAUDE.md already records for the audio
  resource, where a silently empty `.qrc` compiled, linked, and passed everything.

  The cores make this cheap: they are Qt-free or QtCore-only by the architecture
  rule, `gameshub_selftest` links only those cores, and the seeds come from code
  that already exists.
  Resolved (2026-08-28): built, and it found two defects on its first
  two runs — one of them only visible under the sanitizers the bullet
  insisted on.

  Two corrections to the bullet. There are TWELVE parsers, not ten.
  And "the cores make this cheap" is wrong: restoreState() is on the
  VIEWS, so the harness lives in gameshub_uitest and not in the
  self-test the bullet points at. The cores hold restore()/load(),
  which take structured data; the QDataStream parsing is above them.

  `gameshub_uitest --fuzz [rounds]` seeds from each game's own
  saveState(), mutates it the four ways the bullet named plus an empty
  blob and pure noise, and holds two invariants taken from GameView's
  own contract. Refused -> the position must be byte-identical to the
  one held before the attempt, which is that contract's "the game keeps
  the fresh one it already dealt". Accepted -> what it now holds must
  re-save, re-load and survive being painted. Accepting a mutant is not
  a failure and is reported rather than asserted: a flipped bit inside
  a card's rank is usually still a legal position.

  DEFECT 1, plain build, CanastaView::restoreState. It half-loaded on
  refusal, twice over. m_useHouse and m_sortHand were streamed straight
  into the members, so a truncated save could flip WHICH RULE SET IS IN
  FORCE and then report itself corrupt. And m_engine.load() commits on
  success while the tail after it could still fail, leaving the table
  holding the mutant's game. Engine::load itself is clean and says why
  -- "read into a copy, so a stream that runs out part way leaves the
  game that is already on the table alone" -- so the view was breaking
  the rule its own engine documents. Fixed with a pre-flight over the
  whole blob; nothing is written until the last field has parsed.

  DEFECT 2, ONLY under UBSan, canastaengine.cpp. readRules() takes
  `decks` and `jokers` off the untrusted stream with no bound at all,
  and load()'s pack-wholeness check -- the one check that catches a
  file that parsed cleanly but says something impossible -- then
  computes decks * 52. A mutant claiming 905,969,666 decks overflows
  signed int, which is undefined behaviour, and an optimising build is
  entitled to assume it cannot happen. The ordinary build scored that
  mutant a clean pass. Bounded at the read instead.

  Evidence: 96,000 mutants across all twelve parsers under ASan+UBSan,
  clean. Red/green proved by stashing the Canasta fix and re-running --
  HALF-LOADED ON REFUSAL: Canasta with it out, PASS with it in.

  Snake and Pinball are the two games not covered, and correctly so:
  neither overrides saveState, so there is no parser. Getting the other
  twelve covered took a second pass -- the first run fuzzed three games
  and skipped eleven, because a freshly opened game answers "nothing
  worth keeping". nudgeIntoPlay() pokes at the board with clicks,
  drags, select-then-move pairs, double-clicks and keys until something
  is worth saving. It knows no game's rules on purpose, and names any
  game it cannot start rather than passing quietly.

  Wiring, so it stays run: -DGAMESHUB_SANITIZE=ON, a `sanitizers` job
  in ci.yml, and 150 rounds inside the ordinary uitest. ASan runs with
  detect_leaks=0 -- GHUB-0058 predicted the sounds would drown out leak
  checking and it is right, so that stays off until GHUB-0057/0058 are
  closed.

  scripts/local-ci.sh needed two fixes to stay honest about this. It
  read the `build` job ALONE, so a second job would have been invisible
  to the mirror -- exactly the drift it exists to prevent. It now walks
  every job and REFUSES an unknown one. And it applies nothing around a
  `run:` body, so an `env:` block would have run differently here than
  on CI, silently; it now refuses a step carrying one, and the fuzz
  step keeps its settings inline. The sanitizer leg is opt-in locally
  (--with-sanitizers) so the pre-push hook stays quick, and is named in
  "Not checked locally" every run so that default cannot read as
  coverage. Both guards were tested by feeding the script a doctored
  workflow.
  **Layman:** The code that loads a saved game is careful, but nothing tests what happens if a save file is damaged or tampered with.
  Kind: security.
  Source: in-session-2026-08-20.

- ✅ [GHUB-0056] **Undo copies the whole table on every move, and copies it again to undo one.**
  Four solitaires keep undo as a stack of snapshots, and a snapshot is the entire
  table. FreeCell's is the widest: eight columns, four free cells and four
  foundations, so sixteen separate `std::vector<Card>` copies -- sixteen heap
  allocations -- every time `pushUndo()` runs, which is every move. Spider's is
  eleven vectors over a two-deck game, Klondike's thirteen, Pyramid's three.

  **The cheap fix first, because it is real and it is one line.** `undo()` reads
  `const Snapshot s = m_history.back();` and then pops -- a full deep copy of all
  sixteen vectors, taken from a snapshot that is about to be destroyed. A
  `std::move` out of the back before the pop does the same job with no allocation
  at all. Four files, same shape in each.

  **The structure is second, and smaller than it looks.** `m_history` is a
  `std::vector` used as a queue: past 200 entries every push runs
  `m_history.erase(m_history.begin())`, shifting 199 snapshots down. Worth being
  precise about the cost rather than alarming about it -- `erase` move-assigns
  rather than copies, and a moved `std::vector` is a pointer steal, so this is
  thousands of cheap pointer operations and not thousands of allocations. A
  `std::deque` with `pop_front()` is the right container and makes it free, but it
  is tidiness, not a fire.

  **The architectural option, recorded and deliberately not chosen here.** Chess
  stores the moves that made the game rather than the position it reached, and
  CLAUDE.md states that as the preference for any game offering the choice. Undo
  by replaying moves would drop the per-move allocation entirely. It is also a
  rewrite of four games' undo for a cost nobody has felt, so it belongs in this
  bullet as context for whoever touches that code next -- not as the work.
  Resolved (2026-08-28): done, and the bullet had its two halves the
  wrong way round. Measured with a scratch probe over 40,000 Klondike
  moves, before and after, three runs each.

  The "cheap fix" it named is not in the code. All four solitaires
  already read `const Snapshot& s = m_history.back();` — a reference,
  not the value copy the bullet quotes. The waste is one line further
  in: each member is COPY-assigned from a snapshot destroyed on the
  very next line. Moving out of the back before popping fixes the same
  thing the bullet wanted fixed, at a different line. Worth ~15% of
  undo churn (7.3 -> 6.1 ms per 40,000), which is marginal.

  The structural half the bullet called "tidiness, not a fire" is the
  whole win: 110 ms -> 5.3 ms per 40,000 pushes, a 20x reduction.
  The bullet reasoned that `erase(begin())` move-assigns and a moved
  vector is a pointer steal, so the shift would be cheap. It is cheap
  per element and there are 2,600 of them per push once the history is
  full (thirteen vectors, 200 snapshots), and that dominates the push
  itself. `std::deque` with `pop_front()` makes it free. Klondike,
  FreeCell and Spider only — Pyramid has NO cap, so it never runs the
  eviction path and its vector is left alone.

  Nobody would have felt either: 2.75us -> 0.13us per move. The bullet
  said as much and it is still true.

  Not done, deliberately: undo by replaying moves. The bullet records
  it as context rather than the work, and this change makes the case
  for it weaker rather than stronger.

  Pyramid's history has no cap at all and grows for the life of a deal.
  Bounded in practice by 28 cards plus redeals, so it is noted here
  rather than filed.

  Coverage was already there and is what proves the move is safe:
  klondikeSurvivesRandomPlay and the Spider equivalent play 60 games
  each, undoing on about a fifth of moves and asserting the pack is
  whole after every one; FreeCell and Pyramid assert the table comes
  back exactly. ctest 6/6.
  **Layman:** Each move in the card games saves a full snapshot of every pile; taking a move back copies it all a second time for no reason.
  Kind: perf.
  Source: in-session-2026-08-20.

- ✅ [GHUB-0074] **Snake and Hearts kept playing after you left them.**
  The same defect as GHUB-0073, in two more games. Both own a QTimer
  and neither overrode GameView::deactivate(), whose whole purpose is
  to stop a clock when the hub moves on.

  Found by a lane question rather than by a finding: it asked whether
  the new stop-on-leave assertion really reaches only Pinball. It does
  — and the reason is that a pixel probe can only catch a game that
  HAPPENS to be moving when the hub leaves, and every clock here except
  Pinball's is idle on a freshly opened board. So both games passed
  every green run.

  Hearts needed the resume as much as the stop. Its activate() only
  refreshed, so stopping the clock without adding one would have left
  the computers frozen mid-trick — a worse bug than the one being
  fixed. It now restarts when a trick is pending or a computer is due.

  gamesStopTheirClocks replaces the observation with a structural rule:
  no QTimer may be active after deactivate(), asserted for all fourteen
  games whether or not anything was visibly moving. Snake's and
  Pinball's stop-and-resume are checked directly.

  Honest gap: removing Hearts' resume reddens nothing, because reaching
  a state where its clock is due means driving the pass first. Snake's
  break was seen red; Hearts' was not, and that is recorded rather than
  implied away.

  The block cost a lesson too. Leaving the two views running inside it
  kept their timers alive through the rest of the suite, and Pinball
  repaints on every pump — a 34-second run had not finished in two
  minutes. Each view is now scoped and left stopped.
  **Layman:** Leaving Snake mid-game ran the snake into a wall while you were elsewhere, and leaving Hearts finished the hand without you.
  Kind: fix.
  Source: in-session-2026-08-20 (CLAUDE.md cold gate, loop 3).

- ✅ [GHUB-0094] **A frozen pile draws its freezing card twice, and out of order.**
  Reported with a screenshot: East threw 2 of clubs, the pile
  is frozen, and the same 2 is drawn once sideways and once
  upright.

  Two faults in one block of paintTable. The sideways card is
  found with a reverse search for the last wild in the pile,
  which IS the top card when the freezing throw was the most
  recent one -- so it is painted sideways and then painted
  again upright on top of itself. And it is always drawn one
  place below the top card rather than at the depth it
  actually sits at, so every later discard slides UNDER it
  instead of over it.

  The fix is one idea: the freezing card has an index in the
  pile like any other card, and the stack is drawn in that
  order.
  Resolved (2026-08-24): Engine::freezeCardIndex() names the card
  that froze the pile -- the last wild or red three still in it,
  which is exactly what both freeze sites turn onto the pile. The
  table draws the stack deepest-first in one pass with one branch
  per card, so the freezing card takes the sideways branch OR the
  top-card branch and never both. Confirmed on screen with --shot.
  canastaFrozenPileDepth() in the self-test locks the index in both
  positions, and was proved red against the old always-just-under-
  the-top behaviour before the fix went in.
  **Layman:** When the pack is frozen the wild card that froze it is shown both sideways and upright, and it jumps back on top whenever anyone throws.
  Kind: fix.
  Source: user-report-2026-08-24.

- ✅ [GHUB-0095] **House rule: the card that freezes the pack lies as a T, not fully across.**
  A table convention rather than a rule of play: the engine
  never reads it, and nothing about which moves are legal
  changes. It belongs in the House rules dialog beside the
  rest, because it is one of the things this family does
  differently.

  Off in Classic, on in House.
  Resolved (2026-08-24): Rules::freezeCardMakesATee, off in Classic
  and on by default in House. CanastaView::freezeCardCentre() slides
  the card along its own length until its near edge lines up with the
  pile's, outward from the stock so the T never reaches back over it.
  Confirmed on screen: a 2 of diamonds froze the pack and lies behind
  an ace of hearts with one end out.
  **Layman:** The family lays the freezing card so one end sticks out, making a T with the pile, rather than squarely across the middle.
  Kind: feature.
  Source: user-request-2026-08-24.

- ✅ [GHUB-0096] **House rule: finished canastas stack on the red threes, turned about.**
  The owner's family plays it this way with or without red
  threes under the pile. Each new canasta turns ninety degrees
  from the one below, which is how the stack is counted at a
  glance.

  Visibility was raised with the request and settled by the
  owner on 2026-08-24: the STAIRCASE. Each canasta is offset
  along its own long axis so a readable strip of every one
  below stays out, and each keeps its own badge. A squared
  stack true to the table hides all but the top canasta, which
  is the wrong trade for a partially sighted player.

  Off in Classic, on in House. Off, canastas stay in the meld
  row exactly as now.
  Resolved (2026-08-24): Rules::canastasStackOnRedThrees, off in Classic
  and on by default in House. meldOrder() drops a finished canasta from
  the row and canastaStackRect() lays it on the red threes, index 0
  across over them and each one after that turned ninety degrees and
  slid left into the room the row just freed.

  The slide is kStackBadgeRoom = 1.75 card widths, which is what one
  canasta reserves for its badge -- measured on screen, not guessed: at
  1.34 the badges of a four-canasta stack ran into one another and the
  stack could not be read at all, which is the one thing the staircase
  was chosen over a squared pile to avoid. The reservation and the slide
  are the same figure, so a stack that fits the band is a stack whose
  badges are readable.

  The order is the view's, not the engine's: a meld becomes a canasta
  long after it was laid, and sorting by meld order would make an
  earlier canasta stand up when a later one completed.

  canastaStackFitsItsBand in the UI test walks stacks one to eight deep
  in both legibility states, asserting the whole footprint -- card, ring
  and badge -- stays in the band and that the alternation holds. It
  asserts a floor of four canastas fully spaced and REPORTS the real
  capacity, which moves with the window. Both defects were proved to
  redden it: the narrow slide, and the right-hand end hanging over the
  edge of the band.

  Seen rather than reasoned about, which is what GHUB-0090 was for.
  **Layman:** A completed canasta is squared up and laid on the team's red threes -- across, then upright, then across again -- so you can count them by their edges.
  Kind: feature.
  Source: user-request-2026-08-24.

- ✅ [GHUB-0097] **A finished canasta names itself by the colour of its top card.**
  The universal table convention, and the one the code's own
  comment already reaches for -- paintMelds rings a canasta
  gold or silver and calls that "the traditional red/black
  pile marker, in the table's own metals". This is the real
  thing.

  Settled by the owner 2026-08-24: MIXED means any wild card,
  a two exactly as much as a joker. The alternative -- jokers
  only, as first described -- would have a canasta built with
  two deuces show red while scoring the 300-point mixed bonus,
  so the top card and the score would contradict each other.

  Only applies to a canasta squared up in the stack. An
  unfinished meld keeps its wilds-first fan, which is what
  the owner reads a meld's contents from.
  Resolved (2026-08-24): canastaTopCard() picks the card a squared
  canasta is turned up under -- red when the meld holds no wild, black
  when it does. It prefers a natural of the wanted colour so the corner
  index names the canasta's own rank, falls back to a wild of that
  colour, and falls back again to the last card. That last step is real
  rather than defensive: four naturals CAN all be red across two packs.

  Mixed means any wild, a two exactly as much as a joker. The owner
  confirmed the vocabulary himself the same day -- his family calls a
  two a small joker and the 50-point one a big joker -- which is also
  what isNatural() means and what the 300-point bonus is paid on, so the
  top card, the ring and the score all say one thing.

  The gold and silver rings stay. The top card's colour is a small
  signal and the owner reads slowly.
  **Layman:** A canasta with no wild cards in it is squared up with a red card showing; one built with a joker or a two shows a black card.
  Kind: feature.
  Source: user-request-2026-08-24.

- ✅ [GHUB-0042] **The README promises a window size that nothing says how to judge.**
  Found 2026-08-19 by an adopt-project run — a cold reader given the README,
  CLAUDE.md and SECURITY.md, then the two specs, and forbidden the source.

  The README opens "A small collection of desktop games for Linux and
  Windows, in one window / sized to sit beside whatever you are actually
  working on." Three of the four things the project is for have a real bar
  somewhere: rules correctness is chess perft against published totals,
  legibility is the owner's own eye per game before the next pass starts
  (GHUB-0017 § 10, which says outright that nothing mechanical substitutes),
  and the download is "still alive when the timeout fires" in a container
  with no Qt in it (GHUB-0025 INV-5/6).

  This clause has nothing. No size, no bar, no judge, no way to tell. It is
  in the most prominent sentence the project has, and six documents later
  nobody has said what it would have to be true for.

  Two honest fixes and they are opposite. Write the bar down — a default
  window that fits beside a browser at 1080p, say, checkable the way
  kLegibleMinimum is checked. Or delete the clause, on the grounds that it
  was scene-setting rather than a promise. Deleting is not a cop-out: an
  unjudgeable promise in the first sentence is worse than no promise, and
  the reader who found this said the gap is real rather than hidden in a
  file it was denied.

  Worth knowing about the run that found it: the first pass, given only the
  three root documents, wrongly reported that LEGIBILITY had no stated sign
  of success. It named the spec it had been refused, was given it, and
  overturned its own answer. A candidate list that stops at the repository
  root gets this project wrong, because its bars live in docs/specs/.
  Resolved 2026-08-20. The owner chose to write the bar rather than delete
  the clause. It is `HubWindow::kFitsBesideYourWork` (960x1000) — half a
  1920x1080 desktop across, its height less a panel and a title bar — and
  the README now says so in words: every game can be made as small as half
  a 1920x1080 screen.

  Writing the bar found the promise was false, which is the argument for
  having written it. A QStackedWidget takes the largest minimum size of
  every page it has built, so the tile grid was deciding how small Chess
  could be made: fourteen 190-pixel tiles are five rows deep, and every
  page measured 638x1170 — taller than a 1080p screen, so the window could
  not fit beside anything, or even fit at all. The grid now lives in a
  QScrollArea and asks for nothing. Measured after: the least shrinkable
  game is Canasta at 720x644, or 900x740 with large play on, and the tile
  grid alone is 68x144.

  The check gives each game its own hub, because measured through one
  window every game reports the worst one's floor and thirteen innocent
  games go red together. It also asserts the tile grid never sets that
  floor again, and that a first run opens inside the bar unaided
  (880x680). All four proved able to fail — tightening the bar to 800x600
  reddens three of them, and putting a minimum height back on the scroller
  reddens all four.
  **Layman:** The README's first sentence makes a promise about the window fitting beside your work, and nothing anywhere says what would count as keeping it.
  Kind: doc.
  Source: adopt-project-2026-08-19.

- ✅ [GHUB-0077] **This project now says which version number to pick, and what would make it 1.0.**
  docs/standards/versioning-overrides.md, gated with review-contract
  --genre standard: 3 loops, 3 cold lanes each, 18 verified findings
  all fixed.

  It is a case-2 OVERRIDE, not a project versioning standard. The
  machine-wide ~/.claude/standards/versioning.md was written the same
  day and owns which level to bump, the 0.x shift, the security
  carve-out, the changelog tests and the -rc.N spelling. This file
  answers only the two questions that standard deliberately refuses
  to answer for a project -- what a breaking change can break here,
  and what would make this 1.0 -- plus the local facts a conformer
  needs. A first draft restated the global rules and was cut.

  The 1.0 bar (owner, 2026-08-20): the release that ships the last of
  six items IS 1.0.0 -- nothing a player does can lose a saved game,
  and a published build can be checked against what built it.
  GHUB-0067, 0075, 0054, 0050, 0031, 0053. New games do not gate it.

  The breaking surfaces are the saved game, the settings store, the
  command line including what --version prints, keyboard shortcuts,
  and -- because packaging is coming -- install targets and the
  configure-time prefix contract.

  Three things the gate found that nothing else would have. The save
  rule was keyed on the STAMP moving when the dangerous case is
  changing what saveState() writes and leaving the stamp at 1. The
  --version output line turned out to be a contract already, asserted
  by both CI legs, with nobody having written it down -- while the -v
  alias is exercised by nothing. And gh release create carries no
  --prerelease at all.

  The cap was violent: all five of loop 3's findings landed on text
  the run itself wrote. Recorded in the loop log with the reason --
  the document was still being authored during its own gate, so each
  loop read largely new text. Not a size problem at 139 lines.
  **Layman:** The leading zero in 0.4.0 now means something: there is a written list of what has to be true before version 1.0.
  Kind: doc.
  Source: user-request-2026-08-20.

- ✅ [GHUB-0079] **Nothing points a releaser at the versioning standard, so the one document that decides the number is unfindable.**
  CLAUDE.md's Releasing section is where a releaser looks. It gives
  four numbered steps starting "Bump project(gameshub VERSION ...)"
  and says nothing about WHICH number to bump. So the standards
  written today -- ~/.claude/standards/versioning.md and
  docs/standards/versioning-overrides.md -- are reachable only by
  someone who already knows they exist.

  The consequence is concrete and counter-intuitive, which is why a
  pointer is not enough on its own and the line has to say it:
  inside 0.x the global standard shifts the levels down one, so a
  release adding a whole new game bumps the PATCH. This project's
  history does not follow that -- 0.4.0 added the legibility switch
  and would have been 0.3.2 -- and nothing in the tree would tell
  the next releaser.

  NOT done in the session that wrote the standards, deliberately.
  CLAUDE.md rule 14's test was applied and it comes back YES: a
  conformer reading the amended Releasing section picks a different
  number than one reading it today, and the line that changes can
  be named. So the edit owes a review-contract gate, and that
  session had already run six loops across two documents. Filing it
  rather than either skipping the gate or spending a fourth on a
  two-line pointer.

  Small when picked up: amend the Releasing section to name both
  standards and state the 0.x consequence in one sentence, then
  gate as a standard.
  Confirmed live while cutting 0.5.0 (2026-08-31). The Releasing
  section's five steps say to bump CMakeLists and README and never say
  to WHICH number; the answer came from docs/standards/versioning-overrides.md
  plus the global standard, neither of which this file names. The
  release was breaking (canastaview.cpp's save stamp moved 4 to 7,
  which section 1 of the overrides makes a breaking surface), so under
  the 0.x shift it was 0.5.0 and not the 0.4.1 the step list invites.

  A second edit belongs in the SAME gate, since it lands in the same
  section. cut-release reads an ID on a changelog entry's BULLET LINE
  as a claim that the item shipped, and stops the release when the
  roadmap still has it open — GHUB-0065 hit exactly this. An ID in the
  entry's continuation prose is a cross-reference and passes. Nothing
  in the Releasing section says so, and the gate is the only thing that
  catches it. Write both rules at once rather than gating this section
  twice.
  Resolved (2026-09-10), on the smaller file GHUB-0180 left: CLAUDE.md
  section Releasing step 1 now names versioning.md section 2 as what
  decides the number, with the overrides' breaking surfaces, and says
  the section 4 zero-dot-x shift ended at 1.0.0, so a new game is a
  MINOR. A new paragraph says a roadmap ID on a changelog bullet LINE
  claims the item shipped and cut-release stops the release unless the
  roadmap shows it shipped, while an ID in continuation prose is a
  cross-reference; it points at cut-release's SKILL.md as the rule's
  owner. The 0.x consequence this item first asked for lapsed when 1.0.0
  shipped, so it was not written. Gate: both are pure additions, and
  CLAUDE.md section Review history (owner's call 2026-09-04) owes its
  gate only when an edit changes what the prose said, so none ran.
  **Layman:** The rules for choosing a version number exist now, but the page someone actually reads before a release does not mention them.
  Kind: doc.
  Source: in-session-2026-08-20.

- ✅ [GHUB-0040] **Canasta says why a move was refused in the status bar, which the owner never looks at.**
  Raised with the owner 2026-08-19 while adding the first-round notice
  and the opening minimums; not answered, so it is filed rather than built.

  The owner said plainly: "In many apps the status bar is very, very useful
  but for games, I don't think so (at least not for me). With a game my
  focus is on the play area and thus I never look at the status bar." He is
  also partially sighted, so scanning to the window edge and back is a real
  cost rather than a glance.

  What that makes a defect rather than a preference: CanastaView::announce()
  puts its text in m_message, which refresh() folds into the statusChanged
  signal and nowhere else. That text is where every REFUSAL lands - "The
  pile is frozen: you need two matching cards from your hand", "Your side
  needs 90 to open, and that is only 50", "You have no way to use the 7 on
  top". Those sentences are the most valuable text the game produces,
  because they are the only thing that explains why a click did nothing,
  and they are delivered exclusively to the one place he does not read.

  Both of this session's display additions went on the table for this
  reason - the first-round notice on the centre strip and each side's
  opening minimum on its score plate - so the pattern and the space are
  already there. paintCentreStrip() is the model: it spells the last
  discard out in words under the middle of the table.

  Design note, not decided: an error needs to persist long enough to be
  read slowly and then get out of the way, which is a different lifetime
  from the centre strip's "until the next card replaces it". A timed panel
  near the hand, or the strip switching to the message and back, are both
  plausible. Worth asking him which reads better rather than choosing.

  Scope is Canasta only as filed. The other thirteen games route their own
  text the same way, so if this lands well it becomes the pattern - but
  that is a second item, not this one.
  Resolved 2026-08-19. The two open design questions were put to the owner
  and both answered: the message gets its own panel above the hand rather
  than taking the centre strip over, and it holds until his next move
  rather than timing out.

  What landed. CanastaView::messageRect() places a near-opaque amber plate
  directly above the hand — above the Lay down button when that is showing,
  since the message is usually the reason the button refused — and
  paintMessagePanel() draws it, word-wrapped rather than elided, because
  the half of a refusal that says what to do instead is at the END of the
  sentence. The amber is kAlert, named once and shared with the centre
  strip's first-round warning, which had the same literal.

  The lifetime change is the smaller diff and the larger fix.
  mousePressEvent() cleared m_message before it had worked out what had
  been clicked, so ANY click wiped the explanation — including the clicks
  you make while acting on it. It now clears only where a move actually
  succeeds: the four human moves, and the deal of a new hand.

  Scope stayed Canasta, as filed. The other thirteen games route their
  text the same way and the panel is now the pattern to copy, but that is
  a second item.

  One trade taken knowingly: the panel sits in the lower part of your meld
  band, which is where the Lay down button already sits, so with a full
  band it covers the bottom of a melded card while it is showing. It is
  transient and it is the most important thing on the table while it is up,
  so it wins that lane.

  Checked: six new UI checks in tests/uitest.cpp, each proved able to fail
  — restoring the old clear-on-any-click reddens the idle-click check and
  nothing else, and removing the clear from a successful discard reddens
  the clearing check and nothing else. Frame captured and read by eye
  before and after; 2,384 pixels changed.
  **Layman:** When the game refuses a move it explains why in a place he never looks; the explanation should be on the table.
  Kind: accessibility.
  Source: in-session-2026-08-19 (owner: "with a game my focus is on the play area and thus I never look at the status bar").

- ✅ [GHUB-0071] **The last twelve games answer the legibility switch.**
  Closes the GHUB-0017 umbrella: Chess, Reversi, Draughts,
  Minesweeper, Klondike, Spider, FreeCell, Pyramid, Hearts, Snake,
  2048 and Pinball, in one pass.

  The finding that shaped it: NINE of the twelve drew no text on
  their own play surface at all — not the score, not whose turn it
  is, not "game over". Everything they said went to the hub's
  status bar, which the owner does not read during play. Card SIZE
  was already measured as a non-issue for these games (the floors
  are unreachable), so what was left really was "what a game says
  out loud", exactly as the umbrella predicted.

  So the shared piece is a CAPTION rather than a per-game tweak.
  GameView::captionText() defaults to the status line each game
  already composes, so a pass is three lines in paintEvent instead
  of twelve copies of a block; Theme::paintCaption draws the plate;
  GameView::captionBand reserves the strip so a board SHRINKS by
  exactly what the sentence takes rather than being covered by it.
  Chess, Draughts and Hearts override the text — Hearts names the
  suit that was led, which existed nowhere in that game before and
  decides every legal play you have.

  The band is a fixed two lines, never the height of the current
  sentence: a band that tracked the text would resize the board
  every time the text changed length. It is also capped at 22% of
  the surface, and that cap is not tidiness — fm.height() is a
  platform property, windows-2022 under offscreen has no font
  environment, and an uncapped band could drive a card below
  CardArt::kFaceMinWidth on a runner and nowhere else.

  Size work where it was earned rather than everywhere: Minesweeper
  neighbour counts 0.46 to 0.58 of a cell, Chess frame coordinates
  0.20 to 0.28, both with Qt::TextDontClip because drawText clips
  to its rect; Chess and Draughts last-move washes from alpha 60-70
  to 150; Pinball's backglass and both its labels together, since
  it is the one game that already spoke on its own surface. 2048's
  tile digits are SOLVED against the font in use rather than
  scaled by a ratio, per the standing note Sudoku's three red
  Windows legs bought.

  GameView::smallestCardWidth() is what makes GHUB-0017's withdrawn
  INV-3 writable at last — it was withdrawn because cardWidth() is
  private on all six card views. One line per game, and one check
  now holds all six against kFaceMinWidth at their smallest window
  with the switch on: Klondike 67.9, FreeCell 67.4, Spider 54.2,
  Hearts 52.5, Pyramid 52.1, Canasta 46.4. Only Pyramid pays for
  its band (68.6 to 52.1) and it still clears by 13%.

  The check with the real teeth walks every game the hub can open,
  renders it with the switch off and on, and asserts the picture
  changed and then went back — so a fifteenth game added without a
  pass reddens rather than shipping silently. Sudoku is excluded by
  name with the reason (its pass grows pencil marks and a fresh
  board has none; its own block asserts it). Twelve new uitest
  assertions, each seen red against a deliberate break.

  selftest 398/398, uitest 183/183, ctest 3/3, local-ci green.
  **Layman:** Every game in the collection now changes when you turn Large play on, not just Canasta and Sudoku.
  Kind: accessibility.
  Source: in-session-2026-08-20.

- ✅ [GHUB-0072] **Canasta's legibility switch was one-way inside the hub.**
  Found by the new every-game check, which measures each game
  through a real HubWindow. CanastaView::applyLegibility lowers its
  own minimum and then resizes the window back to the size it had
  before the switch — but the hub's minimum is computed from its
  central widget THROUGH a QStackedWidget, and that chain is
  recalculated lazily, so the resize was clamped straight back up
  by the stale figure. The view stayed at 900x656 instead of
  returning to 720x560.

  Why it survived GHUB-0038's own reversibility check: that check
  uses a bare CanastaView, where window() is the view itself and
  the stale-minimum chain does not exist. The bug was only ever
  present in the hub — the only place a player sees it.

  The fix walks up to the window activating each layout before the
  resize. Proved by removing it again and watching the new check go
  red.
  **Layman:** Turning Large play off in Canasta left the window stuck at the bigger size.
  Kind: fix.
  Source: in-session-2026-08-20.

- ✅ [GHUB-0073] **Pinball kept its ball rolling after you left the table.**
  GameView::deactivate() exists precisely so a game with a clock or
  an animation stops it when the hub moves on — its own comment
  names the cost, a Minesweeper time you never spent. PinballView
  had no override at all, so the physics timer ran on a table
  nobody was looking at and a ball could drain unseen.

  Surfaced by the new every-game legibility check, which deactivates
  each game before rendering it: Pinball was the one game that would
  not hold still, and three renders spread over time were needed to
  catch it — two in a row can land between physics ticks and match.

  The check now ASSERTS that no game moves after deactivate(),
  rather than reporting it, so the next game to forget this is
  caught. Seen red against the override removed again.
  **Layman:** Switching to another game left the pinball still in play, and it could drain while you were not looking.
  Kind: fix.
  Source: in-session-2026-08-20.

- ✅ [GHUB-0081] **Nobody has looked at the twelve new legibility passes, and one of them is the risky one.**
  GHUB-0017's spec says every per-game pass is judged BY EYE (§ 3.2,
  § 9). GHUB-0071 shipped twelve of them in one session and none has
  been seen. Everything asserted about them is measured -- card widths
  against kFaceMinWidth, contrast ratios, font solves, off/on/off
  renders -- and measurement cannot answer "can he read this".

  **Hearts is the one to look at first, and the reason is
  structural.** Ten games reserve a caption band and shrink the board
  by it. Hearts does not: its hand is anchored to the bottom, so a
  band would come off the cards instead, and its caption goes in the
  gap that already exists between the trick and the hand. That gap is
  generous at a comfortable window and tightest at the minimum (620 x
  480), where the trick cards and the hand are closest together. If
  the caption overlaps the trick anywhere, it is there.

  Canasta is second, for the opposite reason: it sits 900 wide against
  the 960 kFitsBesideYourWork bar with 60 px of headroom, and its
  melds clear the face-width floor by 0.4 px.

  The rest are low risk -- a caption in a reserved band, or a font that
  was solved rather than tuned -- but "low risk" is a measurement
  talking again.

  What would close this: open each of the twelve with the switch on
  and off at a small window and at a comfortable one, and say which
  look wrong. It is looking rather than typing, and it is the half of
  GHUB-0017 that a session cannot do for him.
  Resolved (2026-08-21): looked at. All fourteen were opened through a
  real HubWindow -- not a bare view, per the GHUB-0072 trap -- with the
  switch off and on, at each game's own minimum and at 1120x820, plus
  wide-and-short shapes once Hearts pointed that way.

  Six confirmed defects, filed as GHUB-0082 through GHUB-0085 and
  GHUB-0088; one pre-existing overflow the switch did not cause as
  GHUB-0086; the board-shrink trade as GHUB-0087 for the owner to decide.

  Two things this look settled that measurement had not. **The prediction
  in this bullet was wrong about where Hearts breaks** -- the 620x480
  minimum is clear by about 39px, and the caption reaches the trick on
  WIDE, SHORT windows instead (GHUB-0084). And **Canasta, called the
  second risk here, is clean**: it behaves exactly as CLAUDE.md
  documents. The risky one turned out to be Pyramid, which this bullet
  listed among "the rest are low risk".
  **Layman:** The twelve games changed today were checked by measurement, not by eye. Someone has to actually look at them.
  Kind: accessibility.
  Source: in-session-2026-08-20.

- ✅ [GHUB-0082] **Pyramid and Spider draw their stock pile inside the caption band, and the plate hides it.**
  Found by looking (GHUB-0081), not by any test. Both games solve card
  width against `height - ... - captionBand()` correctly, so the CARDS
  shrink -- and then anchor the stock to the bottom of the WIDGET, which
  is inside the band the card size just reserved. The caption plate is
  opaque and painted last, so the pile is drawn and then covered.

  Pyramid at 600x544 with the switch on: the stock AND the waste are not
  on screen at all, while the caption reads "Stock 24". At 1120x820 the
  plate cuts both piles in half. Spider at 620x524: the stock is gone
  bar a white sliver of card edge past the plate's corner.

  The fix is arithmetic -- subtract `captionBand(QRectF(rect()))` from
  the bottom anchor in each:
    src/pyramid/pyramidview.cpp:228 `stockRect()`
    src/pyramid/pyramidview.cpp:234 `wasteRect()`
    src/spider/spiderview.cpp:254 `stockRect()`
  No other game bottom-anchors anything; the six board games all centre
  within `height - band` and are clear. Checked by grep, not assumed.
  Resolved (2026-08-21): both anchors now subtract
  captionBand(QRectF(rect())). Pyramid gained a private pileTop()
  shared by stockRect() and wasteRect(); Spider's stockRect() takes
  the band off its bottom edge before the margin. cardWidth() was
  already correct in both and was not touched.

  The regression check is pilesClearTheCaptionPlate in
  tests/uitest.cpp. It mirrors the geometry each pile is SUPPOSED to
  have -- bottom minus band -- clicks it, and asserts the stock count
  in the game's own status went down: Pyramid 600x544 Stock 24 -> 23,
  Spider 620x524 Stock 5 -> 4. Proved red by reverting both fixes and
  re-running: both clicks land on empty table and both checks fail,
  with the two band assertions still passing, so the failure is the
  anchor rather than the switch. Confirmed by eye through the harness
  at 600x544 and 1120x820 with the switch on.

  Not fixed here, and pre-existing with the switch OFF: Pyramid's
  stock overlaps the bottom row of the pyramid at its minimum size.
  Same in both states, so it is not a legibility defect.
  **Layman:** At their smallest window these two games hide the pile you draw from behind the caption.
  Kind: fix.
  Source: in-session-2026-08-21 GHUB-0081 eyeball check.

- ✅ [GHUB-0083] **FreeCell's caption covers the bottom card of five of its eight columns.**
  At 620x524 -- FreeCell's OWN minimum, on a freshly dealt board with no
  play at all -- the caption plate covers the last card of five of the
  eight columns. In FreeCell the bottom card of a column is the only one
  that can be moved, so the plate is hiding exactly the cards the game is
  played with.

  Not the same bug as Pyramid and Spider. Nothing is bottom-anchored
  here; the card size is solved against a height budget of
  `(height - 2*kMargin - captionBand()) / (1.4 * 2.5)` at
  src/freecell/freecellview.cpp:203, and that budget leaves room for a
  header plus about two cards of fan. FreeCell deals seven, all face up.

  Klondike has the same shape with a 2.6 divisor (klondikeview.cpp:245)
  and is filed separately -- it clears a fresh deal by about six pixels
  and stops clearing as soon as you play.
  Resolved (2026-08-21): one fix with GHUB-0086, as filed.
  FreeCell's height budget was a flat `/(1.4 * 2.5)` and is now solved
  from the layout it has to hold -- the cell/foundation row, the gap
  under it, six fan steps and one whole card, which is 3.84 card
  heights against the 2.5 assumed. Klondike's flat 2.6 became 2.94 the
  same way. The ratios those sums are built from (0.22 and 0.27 in
  FreeCell, 0.14 / 1.6 / 0.13 / 0.28 in Klondike) moved into named
  constants in each header, so the fan and the budget can no longer
  drift apart -- which is how the deal came to be taller than the space
  reserved for it.

  FreeCell's smallest card falls from 67.4 to 59.4 px, still clear of
  `CardArt::kFaceMinWidth`; CLAUDE.md's measured list is updated, and
  FreeCell now joins Pyramid as a game the band actually costs.
  Klondike is unchanged at 67.9 -- width-bound at its own minimum.

  `dealtColumnsFitTheTable` in tests/uitest.cpp is the regression
  check: four window shapes x both switch states x both games, with
  the deal's height stated independently of the view. Proved red by
  reverting both fixes -- 7 of the 16 fail, among them the exact two
  reported symptoms (FreeCell 620x440 switch on, FreeCell 1400x438
  switch off). Confirmed by eye through the harness.

  What is NOT fixed: a column that grows past the deal. Filed as
  GHUB-0089 with the measurement and the price of the two ways out.
  **Layman:** With the switch on, FreeCell hides the only cards you are allowed to move.
  Kind: fix.
  Source: in-session-2026-08-21 GHUB-0081 eyeball check.

- ✅ [GHUB-0084] **Hearts' caption covers your own played card on wide, short windows.**
  GHUB-0081 predicted that if Hearts' caption ever reached the trick it
  would be at the 620x480 minimum, where the trick and the hand are
  closest. **That prediction is wrong and the minimum is fine** -- it
  clears with about 39px to spare. It goes wrong on WIDE, SHORT windows.
  Measured at 900x600 and 1400x620, both with a full trick on the table:
  the plate covers the seat-0 card, which is the one YOU played, while
  the other three stay visible. The caption reads "You led spades" while
  sitting on the spade.

  Why that shape: `cardWidth()` is capped at 92px, so past a certain
  width the trick stops moving down the window while the caption, which
  is bottom-aligned in `QRectF(0, 0, width(), height() - cardHeight() -
  16)` (src/hearts/heartsview.cpp:425), keeps rising to meet it.

  Hearts deliberately reserves no band and must not be given one -- its
  hand is bottom-anchored, so a band comes off the cards. Clamping the
  caption's bottom to the top of the trick is the shape that fits.
  Resolved (2026-08-22): HeartsView::captionArea() takes the seat-0 trick card's bottom as its top edge, reserved whether or not a card is sitting there so the plate does not hop up the window each time a trick is swept. Measured before: plate top 397.6 against a trick bottom of 403.9 at 900x600, and 411.3 against 419.2 at 1400x620. After: 407.1 and 420.9, clear at both. heartsCaptionClearsTheTable in tests/uitest.cpp asks the view's own rects at four window shapes rather than a mirror of its arithmetic, and asserts no overlap only where the gap is tall enough to hold the plate -- where it is not, the caption overlaps a little, which is the same trade the capped band already makes and the only thing it can be on a runner with no font environment.
  **Layman:** In Hearts the sentence explaining the trick can sit on top of the card you just played.
  Kind: fix.
  Source: in-session-2026-08-21 GHUB-0081 eyeball check.

- ✅ [GHUB-0085] **Hearts' lifted pass cards run under the caption plate.**
  A card chosen for the pass lifts by `h * 0.18` to show it is chosen
  (src/hearts/heartsview.cpp:317). The caption area is measured from the
  UNlifted hand top at :425, so all three chosen cards rise into the
  plate and the top of the gold selection highlight is cut off.

  Cosmetic rather than blinding -- the sides of the outline still read --
  but it is the one moment in Hearts where the highlight is the whole
  point. One term to add.
  Resolved (2026-08-22): captionArea() subtracts the pass lift, now the named constant kPassLift, so the plate clears a card chosen for the pass. Found while proving the check red: clicking a card's centre lands on whichever card is drawn on top of it, so the first version of this check was vacuous at three of the four window shapes. It clicks the left sliver of each card instead, and asserts a card actually lifted before asserting the plate clears it.
  **Layman:** The cards you pick to pass rise up behind the caption and lose the top of their gold outline.
  Kind: fix.
  Source: in-session-2026-08-21 GHUB-0081 eyeball check.

- ✅ [GHUB-0086] **FreeCell and Klondike columns run off the bottom of the window at wide, short shapes.**
  Found while looking at GHUB-0081 and **not caused by the legibility
  pass** -- it reproduces with the switch OFF, which is what separates it
  from the caption items above. At 1400x520 (a legal size: FreeCell's
  minimum is 620x524 and the height clamps to 524) only five of each
  column's seven cards are on screen; the rest are below the widget edge.

  Same root as the FreeCell caption item -- the `/(1.4 * 2.5)` height
  budget assumes a shorter column than the game deals -- so the two are
  probably one fix. Filed separately because the caption is the symptom
  and this is the disease, and because a fix aimed only at the caption
  would leave this standing.
  Resolved (2026-08-21): fixed with GHUB-0083 -- one fix, as filed.
  The `/(1.4 * 2.5)` and `/(1.4 * 2.6)` height budgets are now solved
  from the layout each game lays out, so at 1400x520 every one of
  FreeCell's seven dealt cards is on screen with the switch off, which
  is the state this reproduced in.

  The regression check covers the switch OFF as well as on, so the
  disease is asserted and not only the symptom: `dealtColumnsFitTheTable`
  fails at 1400x438 with the switch off when the fix is reverted.
  **Layman:** Make the window wide and short and FreeCell's columns fall off the bottom edge -- with or without the legibility switch.
  Kind: fix.
  Source: in-session-2026-08-21 GHUB-0081 eyeball check.

- ✅ [GHUB-0088] **The caption wraps on width and breaks its sentences in the wrong place.**
  At each game's smallest window the caption runs to two lines and breaks
  wherever the width runs out, with no sense of which words belong
  together. Seen by eye at the minimum for each:
    Reversi      "Your turn (Black). You 2 - 2" / "Computer"
    Minesweeper  "Click anywhere to start. Mines" / "left 40"
    2048         "Slide with the arrow keys Score 0" / "Highest 2 Best 0"
    Solitaire    "Klondike Foundations 0/52 Stock 24" / "Score 0"
  Reversi's is the worst: the score is orphaned from whose score it is.

  Spider is the opposite failure at the same size -- the sentence fits on
  one line but overruns its plate, so "Moves 0" sits flush against the
  right border with no padding while the left side has a comfortable
  margin.

  Breaking between the sentence's own phrases would cost nothing and
  reads far better slowly, which is the bar this project holds.
  Resolved (2026-08-22): Theme::wrapCaption breaks the caption at the joints the sentence already has -- the runs of two or more spaces every game separates its status phrases with -- and is what captionRect measures and paintCaption draws, so the plate that is measured is the plate that is drawn. Qt's word wrap stays on underneath, so a phrase wider than the plate still wraps. Spider's dangling separator spaces go with it: a break consumes the run rather than leaving it on the end of a line. The check asserts a property of the function rather than a figure this machine's fonts produce -- no phrase split across two lines, no line with leading or trailing space -- over what the fourteen games actually say at the smallest window each allows. Twelve have a joint to break at; Chess and Hearts caption in a single phrase.
  **Layman:** At small windows the caption splits mid-phrase -- "You 2 - 2" on one line and "Computer" on the next.
  Kind: accessibility.
  Source: in-session-2026-08-21 GHUB-0081 eyeball check.

- ✅ [GHUB-0092] **Hearts' East pile fans off the right edge of the window.**
  Found by looking, in the first picture GHUB-0090's `--shot` flag ever
  took -- which is the argument for that flag in one line, since the
  GHUB-0081 eyeball check went over this same game and did not catch it.

  `opponentRect(3)` puts the pile's right edge at `width() - 14`, and
  `paintEvent` then fans up to six backs at `r.translated(i * 3.0, i * 2.0)`.
  So the sixth back reaches `width() + 1` and the frontmost card of the
  stack loses its right border. West is drawn from `x = 14` and fans away
  from its edge, so it is fine; East is the only seat that fans towards one.

  Cosmetic and about one pixel wide. Worth doing because it is the seat
  whose card count you read to know how the hand is going, and a card with
  a missing border reads as a rendering fault rather than as a design.

  Reproduce:
    QT_QPA_PLATFORM=offscreen ./build/gameshub --shot /tmp/h.png \
          --game hearts --size 1400x620 --legible
    magick /tmp/h.png -crop 200x260+1200+280 +repage -resize 300% /tmp/east.png
  Resolved (2026-08-22): East fans towards the centre of the table instead of towards the wall -- one sign, in a named fanOffset() the painter and the new opponentStackRect() share. Chosen over moving the pile left because it keeps the existing 14px margin exactly, and because West already fans inwards, so the two sides now mirror and each seat's front card faces the table. opponentStacksFitTheTable in tests/uitest.cpp asserts every seat's full-stack extent lies inside the widget, at four window shapes; put back the old direction and it reddens on seat 3 alone, by exactly one pixel at every size (621 of 620, 881 of 880, 1401 of 1400, 1001 of 1000). No pixel-diff evidence is recorded on purpose: the deal is random per launch, so a before-and-after count measured the shuffle rather than the fix -- 10633 changed pixels against a same-binary control of 6416. GHUB-0093 carries the seed that would make such a comparison mean something.
  **Layman:** In Hearts the stack of cards on the right is drawn slightly too far right, so its edge is cut off by the window.
  Kind: fix.
  Source: in-session-2026-08-22 first --shot of a game.

- ✅ [GHUB-0098] **Catching them a minus is the family's rule and the family's word for it.**
  The rule itself already exists as canastaNeededToScore, and
  its tick reads "A side with no canasta counts nothing in its
  favour". Two things are wrong with that as it stands.

  It defaults OFF in the House set, and the owner told us on
  2026-08-24 that it is how his family plays -- so the default
  is wrong for the one rule set that exists to match them.

  And nothing anywhere uses their word for it. The owner calls
  it "catching them a minus", which is both shorter and much
  clearer than the tick's current sentence, and the end-of-hand
  message should say it when it happens.

  The tick's stored key stays as it is; renaming a key silently
  unticks the rule for anyone who has already set it.
  Resolved (2026-08-24): canastaNeededToScore now defaults ON in the
  House set, and its tick reads "a side with no canasta is caught a
  minus: its own melds count against it". When a hand ends on somebody
  playing out, the table says which side was caught, in words rather
  than in the status bar the owner never reads.

  canasta::caughtAMinus() is a free function on the same footing as
  handScoreFor, and canastaCaughtAMinus() checks the two against each
  other -- the phrase and the arithmetic are one claim, so a message
  that contradicted the score is what the test forbids.

  The stored settings key keeps its old spelling on purpose; renaming
  it would silently untick the rule for anyone who had already set it.
  **Layman:** Going out while the other side has no canasta counts their melds against them -- and the game should say so in the words the owner uses.
  Kind: feature.
  Source: user-request-2026-08-24.

- ✅ [GHUB-0099] **The computer never plays for a minus, even when one is sitting there.**
  Follows GHUB-0098, which makes catching a minus the House
  default. The rule being on changes the value of going out
  enormously and the AI does not know it: the opposing side's
  melds and red threes all swing from plus to minus the moment
  somebody plays out on them.

  So when canastaNeededToScore is on and the other side has no
  canasta, going out is worth far more than the 100-point bonus
  chooseDiscard and the going-out check currently price it at.
  The AI should press for it -- take the canasta it needs, and
  go rather than milk.

  Paired with the item below, which is the same judgement
  pointing the other way. Neither should be written without the
  other or the AI will simply always rush.
  Resolved (2026-08-24), with GHUB-0100 in the same change as the bullet requires. minusOnOffer(theirs, rules) computes what ending the hand right now takes off the other side: under canastaNeededToScore a side with no canasta has its melds and red threes SUBTRACTED rather than added (handScoreFor), so every point they show is worth two to us. It returns points, not a flag, so Ai::closingOut widens its reach in proportion to what is actually on offer rather than by a flat step -- capped at 4, because past a point the hand cannot be emptied faster however big the minus. Red threes only count where they have opened, since an unopened side is docked for them either way and there is nothing there to win. Zero when the rule is off or they already have their canasta, so play outside the House set is untouched. canastaMinusAgainstMilking checks it on hand-built positions, the way discardRisk and handScoreFor already are.
  **Layman:** When the other side has no canasta, our side should push to go out and catch them a minus -- right now it plays the same either way.
  Kind: feature.
  Source: user-request-2026-08-24.

- ✅ [GHUB-0100] **The computer plays out even while the pile is feeding it.**
  The owner's family calls it being fed: a position where the
  other side keeps handing you the pack, and every turn you
  stay in is worth more than the going-out bonus.

  The AI has no notion of it and will go out on the first legal
  chance. What it needs is a read on how likely the pile is to
  come back to it -- how many of the pile's ranks it has melds
  in, whether the pile is frozen against it, how big the pile
  has grown -- and to weigh that against going out.

  The deliberate tension with the item above is the whole
  design. A minus sitting on the table argues for going now; a
  pile that keeps feeding argues for staying. Both have to be
  written together, and the levels checked against each other
  afterwards -- canastaLevelsDiffer() is what caught Hard being
  weaker than Medium last time.
  Resolved (2026-08-24), paired with GHUB-0099 exactly as the bullet demands -- neither would have been safe alone. packWorthStayingFor(pile, hand, mine, frozen, rules) answers what staying in is worth, in points, and returns the three readings the bullet names: a pack under 8 cards is not worth staying for however takeable; a pack frozen against us -- or unopened, which Engine::canTakePile treats identically -- is not coming back at all unless we hold a pair of naturals, wild cards explicitly not counting; and otherwise it comes back on any throw into a rank we have down, so a quarter of the pack being ours is the bar. Because BOTH sides come back in points, closingOut weighs them against each other rather than ordering them: a minus bigger than the pack presses, a pack bigger than the minus milks by holding the reach at 3. With the House rule off and a thin pack both are zero and the old reach is left exactly as it was, which is what keeps Classic play unchanged.
  **Layman:** When we keep taking the pack hand after hand, we should stay in and keep milking them rather than ending the hand.
  Kind: feature.
  Source: user-request-2026-08-24.

- ✅ [GHUB-0101] **The computer freezes the pack while nobody has opened, which buys it nothing.**
  With pileFrozenUntilOpened on -- the House default -- a side
  that has not opened needs two matching cards from hand to
  take the pile, which is exactly what a frozen pile demands.
  So while NEITHER side has opened, freezing changes nothing
  about who can take the pack.

  It is not free either: the discard spends a two or a joker
  worth 20 or 50 in the hand, and the freeze outlives the
  position that made it pointless.

  The owner raises it at the 90 and 120 opening bands
  specifically, which is where it costs most -- opening is
  furthest away, so the wasted freeze sits longest. Ai's
  discard choice should stop paying for it there.

  Rules-grounded rather than a taste call: Engine::canTakePile
  treats an unopened side exactly as it treats a frozen pile,
  which is what makes the freeze redundant.
  Attempted 2026-08-24 and REVERTED: the premise does not hold. The
  two halves of Engine::canTakePile's `mustUseTwoNaturals` -- `m_frozen
  || (pileFrozenUntilOpened && !team.opened)` at canastaengine.cpp:931
  -- are not interchangeable, because they have different LIFETIMES.
  `!team.opened` ends the moment that side opens, which they control and
  will do. `m_frozen` is cleared in exactly one place, canastaengine.cpp
  :1154, inside takePile -- never when a side opens. So a freeze thrown
  while the opponents are unopened is still in force after they open. It
  is a pre-emptive lock, not a redundant one, and the bullet above reads
  its own key sentence backwards: "the freeze outlives the position that
  made it pointless" is the BENEFIT rather than the cost.

  Measured as well as reasoned. The guard was written (one condition in
  Ai::wantsToFreeze, skipping the freeze while the opposing team had not
  opened) with a two-arm self-test check that passed both ways, and the
  seeded ladder in canastaLevelsDiffer() moved against it on every rung
  the change could reach: hard v easy 23/24 +3670 -> 22/24 +3376, hard v
  medium 68/120 +208 -> 65/120 +52, and expert v hard 129/240 +135 ->
  113/240 -127, which fails "expert beats hard" outright. Medium v easy
  was unchanged, confirming the guard reached only the two levels
  wantsToFreeze serves. Both files reverted; the tree is back to 416
  checks green.

  What the owner actually raised is still real and unanswered: a two or
  a joker spent freezing is worth 20 or 50 in the hand. But it is not
  spent for nothing, so the fix is not a skip. If it is worth pursuing
  the shape would be a PRICE rather than a veto -- freeze only when the
  pile is already big enough that the pre-emptive lock is likely to pay
  -- and that is a tuned threshold, which is his call and would need
  measuring against the ladder rather than fitted to it.
  SUPERSEDED IN EFFECT (2026-08-24), and OPEN pending the owner's ruling.

  The instinct this bullet was filed for -- "do not spend care on a side
  that has not opened" -- shipped as GHUB-0121, aimed at the DISCARD
  instead of at the freeze. That is where it holds: an unopened side must
  open OFF the pack, so the meld it takes with has to clear its own
  minimum, and the throw is graded by that bar. A throw is spent the turn
  it is made, which is why the reasoning works there and failed here.

  What remains genuinely unanswered is only the FREEZE half: a two or a
  joker spent freezing is worth 20 or 50 in the hand, and the revert note
  above proposes a PRICE rather than a veto -- freeze only when the pack
  is already big enough that the pre-emptive lock is likely to pay. That
  is a tuned threshold, and GHUB-0110 has since established that the
  ladder cannot measure one at this effect size.

  ASKED of the owner 2026-08-24 and NOT ANSWERED: close this as superseded
  by GHUB-0121, or keep it open for the freeze-pricing idea alone. Do not
  decide it from the code; it is his call. If it stays open, note that
  GHUB-0113 already tightens wantsToFreeze on two sourced grounds (a
  per-hand budget, and not freezing a pack that is ours), so any pricing
  work belongs with that bullet rather than beside it.
  Resolved (2026-08-25). The owner was asked again on 2026-08-25 and
  DEFERRED the disposition -- but answered the substance, which turned the
  open question round. He did not want a price; he named when to freeze:
  "1. When your side will feed (continually give the pack away) the
  opposition. 2. When you are fishing (holding back cards that your team
  has already melded) and there is little risk of giving the pack away."
  And he asked for research, which is where the third came from.

  So what shipped is REASONS rather than the price this bullet proposed --
  a price on a wild card is a tuned threshold, and GHUB-0110 established
  that the ladder cannot measure one. freezeIsWorthTheWild is the free
  function, checked on figures, and Ai::wantsToFreeze now refuses a freeze
  that has none of its three:

    - their side has opened and ours has not, so the pack is their asset.
      From suitedgames.com/canasta/strategy, read 2026-08-25: "freeze when
      opponents have melded but you have not";
    - we are fishing -- holding two or more naturals of a rank our own side
      already has down;
    - feedPressure is a third of the hand or more. That is the owner's
      first trigger, and it has a precise meaning here rather than a vague
      one: discardRisk prices a throw into a rank they have melded and
      returns ZERO once the pack is frozen, so freezing does not merely
      deny them the pack, it makes this seat's own dangerous cards
      throwable. Asked through discardRisk rather than by reading melds, so
      the two cannot disagree about a rank canastaMakesRankSafe has closed.

  The fishing reason is not decoration and the run proved it. Built with
  only the other two, the GHUB-0122 check went red on its last assertion --
  the owner's own opening play keeps a pair of the rank it has just melded
  and then freezes, and with no fishing reason there was nothing to
  justify the freeze. That is his second trigger, arrived at from the
  other end.

  Also shipped, from the same research: no freeze while closingOut() is
  true. "Do not freeze when reaching go-out and freezing slows your tempo
  disproportionately" -- and the wild is worth more finishing a canasta
  than locking a pack this side has no turns left to come back for.

  Measured. Freezes across the suite's full games fall from 1061 to 764, a
  28% cut, with the gate refusing 6741 opportunities. Ladder for the record
  and not as the judge (GHUB-0110): hard v easy +4335 -> +3882, hard v
  medium 64 -> 63 of 120, expert v hard 122 -> 121 of 240, all against the
  GHUB-0122 state earlier the same day.

  canastaFreezeReasons holds all three on figures, plus feedPressure itself
  and the canastaMakesRankSafe carve-out. Suite green at 504 checks,
  ctest 6/6.

  The bullet's original claim stays REFUTED, and the 2026-08-24 revert note
  above is still the reason: a freeze thrown while the opposition is
  unopened outlives their opening, so it is a pre-emptive lock rather than
  a redundant one. Nothing here reinstates that veto.
  **Layman:** Throwing a joker to freeze the pack is wasted when neither side has opened yet -- the pack is already out of reach for both of them.
  Kind: feature.
  Source: user-request-2026-08-24.

- ✅ [GHUB-0102] **Twos are jokers too, and the game does not call them that.**
  The game's own vocabulary is "wild card", which is the
  standard term and not the owner's. His family has one word
  for both -- joker -- and tells them apart by size: a big
  joker is the 50-point one, a small joker is a two.

  This is worth more than a rename. It settles a question that
  was open when GHUB-0097 was written: the original request
  said a canasta "with a joker in it" shows a black card, and
  under the family's own vocabulary that plainly includes a
  two. So GHUB-0097's choice of any-wild was the right one and
  is now confirmed by the owner's own words rather than by
  inference from the scoring.

  Surfaces to change: the meld badge's star count, the House
  rules dialog rows, the refusal messages, and the game's help
  blurb. The status bar is not among them -- the owner never
  reads it.
  Resolved (2026-08-24). The game speaks the family's vocabulary now:
  "joker" for both kinds of wild card, and "pack" for the discard pile --
  the second carried over from GHUB-0104's body, which asked for it here.

  Changed: the six refusal messages in canastaengine.cpp a player actually
  reads, the two Draw-phase captions on the play surface, and six House
  dialog rows. The dialog blurb is where the vocabulary is taught, once --
  "A joker means either kind: the big joker, or a two -- the small joker."
  -- rather than glossing every row that mentions one.

  Two surfaces the bullet named are NOT changed, both deliberately. The
  meld badge's star already answers "is there a joker in there?" and its
  own comment says so, so the glyph stands and only the words around it
  moved. And the game has no help blurb to change: in-app rules are
  GHUB-0016 and unbuilt, and the hub tile reads "Melds and partners",
  which names no wild card.

  The status bar WAS changed ("pack FROZEN"), against the bullet's note
  that it is not a surface. The reason that note gives is that the owner
  never reads it, which is about effort rather than harm -- and leaving
  one string saying "pile" while every other surface says "pack" is the
  inconsistency this item exists to remove.

  No settings key was renamed. maxWilds, wildTake and wildsFewer are
  stored keys, and renaming one silently unticks the rule for anyone who
  already set it -- the same trap canastaToScore carries a comment about.

  Suite green, 6/6 under ctest.
  **Layman:** The family calls a two a small joker and the 50-point joker a big joker; the game says 'wild card' everywhere.
  Kind: ux.
  Source: user-request-2026-08-24.

- ✅ [GHUB-0103] **The computer cannot fish, and cannot tell when it is being fished.**
  The owner's description, kept whole because the shape of it
  is the specification. Holding three or more of a rank, you
  throw them out one at a time until two are left -- or one and
  a joker -- hoping the seat that discards to you is watching
  what you throw and follows with that rank, which hands you
  the pack.

  Two things make it a judgement rather than a rule.

  The bait is only worth throwing while the seat ABOVE you is
  the one likely to copy it. That is the seat that discards
  immediately before your turn, so it is the only one whose
  follow-up you get to take.

  And it is paid for downstream: the seat BELOW you sees the
  same discard, and the rank you are advertising is one they
  may be able to take the pack with. So fishing is a bet whose
  cost lands on the opposite side of the table from its prize.

  Three ranks in hand going down to two is also exactly the
  shape chooseDiscard already reasons about badly -- it prices
  a discard by what it gives away and never by what it might
  attract. Both halves belong in the same pass: an AI that
  fishes but cannot see it being done to it is worse than one
  that does neither.

  Sits with GHUB-0099, GHUB-0100 and GHUB-0101 as one body of
  work on canastaai.cpp. Whatever lands, the levels have to be
  re-measured against each other afterwards --
  canastaLevelsDiffer() is what caught Hard playing weaker than
  Medium.
  Resolved (2026-08-25) for the FISHING half. The other half -- seeing it
  done to you -- is GHUB-0124, filed rather than left as a gap, and this
  bullet's own warning about shipping one without the other was checked
  against measurement rather than accepted or ignored. See below.

  fishingWorth(held, packSize, unseen) is the judgement, a free function
  checked on figures, and it offsets rather than removes the two penalties
  that stopped this seat ever throwing one of three -- the flat -30 and the
  -7 a card. Fishing has to win the discard on its merits against every
  other card in the hand. Zero below three held (the pair IS the key), zero
  on a pack under five (nothing worth advertising for) and zero where all
  eight of the rank are accounted for, because then no seat is holding one
  to follow with and the bait is an advertisement nobody can answer. It is
  skipped entirely on a free throw, where nothing can be taken and there is
  no follow-up to fish for.

  EXPERT ONLY, and that was forced by measurement rather than chosen for
  neatness. Given to Hard as well it inverted the ladder outright: expert v
  hard 115 -> 103 of 240, failing "expert has not fallen behind hard". The
  reason is this bullet's own point arriving from the other side. Hard
  reads the pack the OTHER way round (`safety -= 2.5 * shown`) and is
  therefore bait-resistant by accident, while Expert's `safety += 50 *
  countRank(pile, rank)` is precisely what bait aims at. So a fishing Hard
  beat a baitable Expert. Gated to Expert the rung moves the other way, 115
  -> 117 of 240.

  Which is also the honest answer to "an AI that fishes but cannot see it
  being done to it is worse than one that does neither": with the gate at
  Expert, the only level that fishes is the only level that can be fished,
  so it is exposed to nobody but itself, and the one rung that can see the
  change moved in its favour.

  The defence WAS built and reverted, and the diagnosis is on GHUB-0124:
  capping Expert's pile-follow term at two occurrences cost 7 games (117 ->
  110) and could never have worked, because a fisher throws them one at a
  time and the bait shows as one or two -- exactly where that count still
  means what it says. The tell is who threw them, and Engine::pile()
  records no such thing.

  The bullet's downstream-cost half needed no code: the seat below seeing
  the same discard is what discardRisk and the pack count already price,
  and they are subtracted from the same discard's score.

  canastaFishing holds the judgement on figures -- the three-card floor,
  the pack floor, the unseen floor and both slopes. Suite green at 564
  checks, ctest 6/6.
  **Layman:** Throwing away one of three matching cards to tempt the player above you into throwing the third -- the family calls it fishing, and the computer neither does it nor spots it.
  Kind: feature.
  Source: user-request-2026-08-24.

- ✅ [GHUB-0104] **The computer lays melds down while the pack is frozen, spending the pairs that would take it.**
  Rules-grounded rather than a taste call, which is what makes
  it checkable. Engine::canTakePile demands two matching cards
  from HAND against a frozen pile. A pair melded is a pair no
  longer in hand, so every meld laid down while the pack is
  frozen quietly spends the only key to it.

  So while the pack is frozen the AI should hold, and lay down
  only on one of two triggers the owner named:

    - it is going for the minus (GHUB-0099), where ending the
      hand is worth more than the pack; or
    - it has no realistic chance of taking the pack anyway --
      no pair that matches it, or the pile is out of reach for
      another reason.

  Terminology, worth carrying into GHUB-0102: the owner's
  family calls the pile the PACK. The game says "pile"
  everywhere, including in the refusal messages a player
  actually reads.

  Fourth of the AI items with GHUB-0099, GHUB-0100, GHUB-0101
  and GHUB-0103, and it interacts with all of them: holding
  cards back is the opposite instinct to going out, so the
  levels have to be re-measured against each other once they
  all land -- canastaLevelsDiffer() is what caught Hard playing
  weaker than Medium.
  Attempted 2026-08-24 and REVERTED. Unlike GHUB-0101 the premise here
  holds: canastaengine.cpp:933 wants naturalsOfTop >= 2 out of HAND
  against a frozen pile, so a melded pair really is a spent key.

  Note the hold itself already ships -- Ai::holdsWhileFrozen exists and
  the opening path already trims a frozen-pile opening down to the
  minimum the band asks for. What was missing was only this bullet's
  SECOND release trigger, no realistic chance of taking the pack. The
  narrowest rules-grounded form of it is that a rank the seat holds just
  ONE of can never be the two naturals, so holding it back buys nothing:
  one line, `if (naturals < 2) return false;`. A check proved it both
  ways from one position -- the lone ace goes down, three sevens stay
  back -- and passed.

  It still went back, because it makes the AI slightly WORSE. Measured
  on the seeded ladder at the shipped 240 games: expert v hard 129/240
  +135 -> 115/240 -121, failing "expert beats hard"; hard v medium
  68/120 -> 63/120; medium v easy moved too (21 -> 22), which is the
  expected signature since holdsWhileFrozen serves every level above
  Easy. Re-measured at 1200 games to rule out a small sample: 621/1200
  +36 baseline against 584/1200 -102 with the change, a difference of 37 games in 1200. That was first written up here as
  "about a 2-sigma shift, so the loss is real rather than noise", and
  that is WRONG: the standard error on a difference of two proportions
  at this size is about 0.020 against a difference of 0.031, so it is
  1.5 sigma and p is about 0.13. The measurement does not separate the
  change from neutral in either direction.

  Why holding the lone card wins is NOT established -- the effect is
  small and no mechanism was proved. Do not re-attempt this on the
  strength of the rules argument alone; it is correct about the pile and
  still loses. The measurement that would settle it needs the instrument
  filed alongside this note, because the ladder cannot separate a small
  gain from noise in either direction.
  Resolved (2026-08-24). Reinstated and shipped after the note above was
  corrected: the reading that sent it back the first time was a
  misapplied statistic, not a measured loss.

  What ships is this bullet's second release trigger only, in its
  narrowest rules-grounded form. Ai::holdsWhileFrozen now returns false
  where the seat holds fewer than two naturals of the rank, because
  Engine::canTakePile wants two matching naturals out of HAND against a
  frozen pile and one card can therefore never be the key to it. The
  hold itself, and the frozen-pile opening trim, already shipped.

  The first trigger -- lay down because we are going for the minus -- is
  NOT in this change. Ai::closingOut already covers most of it and the
  rest belongs with GHUB-0099, which is where the minus is priced.

  canastaAiKeepsOnlyRealKeysWhileFrozen in tests/selftest.cpp is what
  holds it, and it proves both halves from one position rather than
  asserting the release alone: seat 1 opens on five aces with the pile
  frozen, comes back holding one ace and three sevens, and must lay the
  lone ace down while keeping the sevens. It fails on the pre-change
  build. Suite green at 430 checks.

  Judged by position rather than by win count, per GHUB-0110. For the
  record the ladder still moves against this change -- expert v hard
  115/240 against a 129/240 baseline -- which is inside the tolerance
  that check now allows and is not distinguishable from noise at this
  sample size. If a later reading with real power shows the hold winning
  after all, this is the line to revisit.
  REOPENED (2026-08-24). The shipped rule was wrong and is reverted --
  code and check both out, expert v hard back to its 129/240 baseline,
  suite green at 431. The changelog entry is withdrawn; it never
  released.

  What was wrong. The release fired on `naturals < 2`, on the argument
  that one card can never be the two naturals a frozen pack wants. True
  about THIS turn and false about the hand: draw another of that rank and
  the lone card is a pair. The owner's correction is the option value --
  "if you have 10 cards in your hand you should still play as if you
  could take the pack, because when you pick up cards you more than
  likely are going to build up pairs". So the release is keyed on HAND
  SIZE, not on how many of a rank are held: keep building while the hand
  is big, stop building and play out when it is small.

  It also explains the measurement that was written off as noise. Holding
  really did win, by the owner's mechanism, and the 1.5-sigma reading was
  pointing the right way after all.

  Research agrees, and adds numbers (2026-08-24, sources listed on GHUB-0113):
  "meld the minimum needed cards, even if your hand can support more";
  "hold extra pairs after the initial meld" as currency -- from five of a
  rank, meld three and keep two; "each melded card reduces your
  flexibility for claiming the discard pile later"; "a meld of three or
  four cards is a placeholder, the score lives in the canasta". No source
  found supports laying a spare card down early. The opening trim already
  implements the first of these; the hand-size release is what is left.

  Two further conditions the owner named, neither implemented, both
  belonging here rather than in a new bullet because they are the same
  "when do I stop holding" question: if the pack is frozen and it looks
  like nobody will ever take it and the stock is running out, play out if
  the score is decent. And see GHUB-0114 for the opposite case.
  Resolved (2026-08-25). Reinstated on the owner's correction and shipped in
  the shape he named: the release is keyed on HAND SIZE, not on how many of a
  rank are held. Ai::holdsWhileFrozen now returns false once the hand is down
  to two-thirds of a deal (7 of 11), expressed against Rules::handSize so a
  house deal of thirteen moves the line with it.

  canastaAiPlaysOutWhenTheHandGetsSmall in tests/selftest.cpp holds it, and
  proves both halves from one position: the same three sevens stay back on a
  hand of twelve and go down on a hand of seven. It fails on the pre-change
  build. Suite green at 470 checks, ctest 6/6.

  Judged by position rather than by win count, per GHUB-0110 -- and the ladder
  reading is worth recording because it is NOT what the two reverted attempts
  suggested. holdsWhileFrozen serves Medium, Hard and Expert alike, so the only
  rung where this change lands asymmetrically is against Easy, and there it
  IMPROVED: hard v easy 23/24 +3489 -> 23/24 +3969. The two symmetric rungs
  moved down (hard v medium 70 -> 58 of 120, expert v hard 129 -> 115 of 240),
  which is 1.6 and 1.3 sigma respectively on a match where neither side gains
  anything from the change -- noise, not a strength signal. Both still pass
  notTheWeakerPlayer.

  NOT in this change: the third condition the owner named -- frozen pack,
  nobody will ever take it, stock running out, so play out if the score is
  decent. That is the same reading of the same position as GHUB-0114 with the
  opposite answer, and this bullet's own note says neither should be written
  without the other. It ships with GHUB-0114.
  Third condition SHIPPED (2026-08-25), with GHUB-0114 as this bullet
  required. Ai::holdsWhileFrozen now also releases once the stock is down to
  two rounds of the table, unless the hand is one GHUB-0114 would rather
  run dead -- the pack may never come round again that late, so cards held
  for it are cards about to be caught in hand. The exception matters: in a
  hand nobody is going to score, holding on costs nothing.

  That closes every condition this bullet named. The first -- lay down
  because we are going for the minus -- remains covered by Ai::closingOut
  and by GHUB-0107, which prices the first canasta under the minus rule and
  releases a melded rank towards it.
  **Layman:** A frozen pack can only be taken with two matching cards from your hand -- so melding those cards away is giving up on the pack without noticing.
  Kind: feature.
  Source: user-request-2026-08-24.

- ✅ [GHUB-0106] **Nothing counts how many of a rank are left, and two packs means eight.**
  SUGGESTED, NOT REQUESTED. Offered to the owner on
  2026-08-24 and not yet answered; filed as considered so it
  survives the session rather than as planned work.

  Two packs means eight of every rank. Once all eight are
  visible -- melded anywhere, in the pack, or thrown -- that
  rank is dead safe for the rest of the hand. Short of that,
  four kings on the opponents' table means only four exist
  anywhere else, which changes what a fifth one in hand is
  worth.

  The reason it is interesting here rather than merely
  correct: it is something a computer does perfectly and a
  person cannot, so it is a difficulty dial in its own right.
  Easy forgets, Expert never does -- which is a more honest
  way to make a level weak than making it play badly.

  Sits with GHUB-0099 to GHUB-0104 as canastaai.cpp work.
  Promoted (2026-08-24): owner ruled on it — into the Canasta AI pass with 0101..0104, 0113 and 0114.
  MOSTLY ALREADY BUILT -- read the code before planning this one
  (established 2026-08-24 while scoping the AI pass; no code written).

  Ai::seen(e, rank) already counts a rank across every visible place the
  bullet names: this seat's hand, the pack, and both teams' melds. Two
  callers already use it.

    - chooseDiscard, in the Hard/Expert block, opens with the comment
      "Count the pack. Eight of every rank exist" and scores a throw by
      `unseen = 8 - seen(...)`, both as a safety bonus capped at four seen
      and as a penalty weighted by pack size.
    - worthHolding bails on `seen(e, rank) >= 8` -- a rank nobody can
      still throw is no use as bait.

  The difficulty dial the bullet argues for also exists, in two steps
  rather than four: Easy and Medium never count at all, Hard and Expert
  count identically.

  So what is actually left is smaller than the bullet implies, and worth
  deciding on purpose rather than discovering mid-change: (a) whether Hard
  and Expert should differ here, which is the bullet's "Easy forgets,
  Expert never does" taken literally; and (b) whether an all-eight-seen
  rank deserves an explicit cliff, since today it is the top of a smooth
  term capped at four rather than a stated "this rank is dead safe".

  Neither is obviously worth doing, and both move numbers the ladder
  cannot measure (GHUB-0110). Treat this as a verify-and-close candidate
  unless the owner wants (a).
  Resolved (2026-08-25) as the verify-and-close the note above called for.
  Asked of the owner on 2026-08-25; he deferred it.

  Verified: the bullet's subject was already built, exactly as the note
  said, and NOTHING checked it -- not one assertion in the suite touched
  the count. That was the gap worth closing rather than the behaviour.

  Two free functions extracted from Ai::seen and from the discard's pack
  term, on the same footing as discardRisk and throwCaution, so both can be
  checked on a hand-built table. seenSoFar(hand, pack, one, two, rank)
  counts a rank wherever it shows; Ai::seen is now a one-line call to it.
  packCountSafety(unseen, pileSize) is what that count is worth on a throw.
  No behaviour changed -- the ladder reads identically on both sides of the
  extraction, to the point.

  canastaCountsThePack holds it: all eight of a rank found across hand,
  pack and both sides' melds; a rank showing twice; a rank showing nowhere;
  and the safety term monotone in unseen, past the cap, and rising with
  pack size.

  Decided rather than discovered, on the two questions the note left open.
  (a) Hard and Expert do NOT differ here, and should not: they already
  differ in three other places in chooseDiscard, and a fourth difference
  would be a change with no evidence behind it, since GHUB-0110 established
  the ladder cannot measure one this size. Easy and Medium still do not
  count the pack at all, which is the difficulty dial the bullet wanted.
  (b) No explicit cliff for an all-eight-seen rank, and the header now says
  why: unseen 0 is already the maximum of the term -- the bonus in full
  with no penalty against it -- so the cliff IS the top of the slope. A
  second statement of it would be two numbers to keep in step.

  Suite green at 511 checks, ctest 6/6.
  **Layman:** Once all eight cards of a rank have been seen, that rank is safe to throw forever -- a computer can track that perfectly and a person cannot.
  Kind: feature.
  Source: claude-suggestion-2026-08-24.

- ✅ [GHUB-0107] **Under the minus rule the FIRST canasta is insurance, and the AI prices it as 300 points.**
  SUGGESTED, NOT REQUESTED. Offered to the owner on
  2026-08-24 and not yet answered; filed as considered so it
  survives the session rather than as planned work.

  Follows from the owner's own rule rather than from general
  Canasta. With canastaNeededToScore on -- the House default
  since GHUB-0098 -- ending a hand with no canasta does not
  merely forfeit a bonus: handScoreFor inverts that side's
  melds and its red threes. So the first canasta is insurance
  against a swing far larger than the 300 it pays.

  Which argues for closing a cheap MIXED canasta early rather
  than holding out for the 500-point natural -- the opposite
  instinct to the one a scoring table alone suggests, and the
  mirror of GHUB-0099: one says press for the minus, this says
  buy protection from it.

  Both sides of that trade belong in the same pass.
  Promoted (2026-08-24): owner ruled on it — into the Canasta AI pass with 0101..0104, 0113 and 0114.
  Resolved (2026-08-25). Two edits, both gated on caughtAMinus so Classic
  plays exactly as it did -- confirmed, the ladder reads identically on
  both sides of this change, because canastaMatch builds a default Engine
  and canastaNeededToScore is off there.

  Ai::holdsWhileFrozen now releases a rank this side already has DOWN when
  caught a minus. That is the mechanism the bullet was really about: the
  frozen-pack hold was keeping cards back from the very canasta that stops
  the side's whole table being subtracted. Only for a melded rank -- those
  are the cards that shorten the road; a rank with nothing down yet is a
  road not started.

  closeFirstUnderAMinus orders the wild-card spend in chooseMelds nearest a
  canasta first, and it is the bullet's own "opposite instinct" made
  explicit: the meld closest to a canasta is also the likeliest to fill
  naturally, so closing it with a wild turns a 500 natural into a 300
  mixed. Worth it under the minus rule and not otherwise -- MEASURED, and
  this is the finding: sorting unconditionally cost a game of medium v easy
  and 200 points of its margin, which is that natural canasta being spent
  for nothing. The header carries the figure.

  canastaFirstCanastaIsInsurance holds it -- one frozen table played twice,
  Classic and minus, with a hand of NINE so the GHUB-0104 hand-size release
  cannot be what moves the card. The lone ace goes down under the rule and
  stays in hand without it. The minus arm failed first time for an honest
  reason worth keeping: a WILD up-card makes Engine::dealFrom turn a cover
  card, so the deal eats one card more than usual and every draw shifts
  down by one. The check says so where the stock is built.

  Suite green at 544 checks, ctest 6/6.
  **Layman:** If being caught with no canasta turns your whole table against you, getting any canasta down early is worth far more than its bonus.
  Kind: feature.
  Source: claude-suggestion-2026-08-24.

- ✅ [GHUB-0109] **Black threes are a one-turn block and the AI spends them at random.**
  SUGGESTED, NOT REQUESTED. Offered to the owner on
  2026-08-24 and not yet answered; filed as considered so it
  survives the session rather than as planned work.

  blackThreeBlocksPile is on in both rule sets, so a black
  three on top stops anyone taking the pack -- for exactly one
  turn, until it is covered. That makes it a timing card: best
  spent when the pack is fat AND the seat to the left is
  live, not whenever it turns up.

  The other half is that they are dead weight. A black three
  only melds on the turn its side goes out and never takes a
  wild, so a hand holding three of them is holding three cards
  it mostly cannot use -- which argues for spending them
  rather than hoarding them, and for spending them WELL.

  Smaller than the other AI items and independent of them.
  Promoted (2026-08-24): owner ruled on it — into the Canasta AI pass with 0101..0104, 0113 and 0114.
  Resolved (2026-08-25). ONE of the bullet's two halves ships, and the other
  was built, measured worse and reverted -- they pull in opposite
  directions, which the bullet did not say and the measurement did.

  Shipped: blackThreeWorth(packSize, caution), a free function, and the
  throw's bonus now runs through it. The pack-size half is the step the
  judgement already had, kept at its measured figures. The new half is the
  owner's second reading -- "the seat to the left is live". That seat is
  always an opponent, partners sitting opposite, so throwCaution grades it
  exactly as GHUB-0121 grades a dangerous throw: against a side that has
  not opened and is on the 120 band, a one-turn block buys almost nothing
  and the card is better kept.

  REVERTED, and this is the useful finding. The bullet's other half says
  black threes are dead weight -- they never take a wild and cannot be
  melded until a side goes out -- and argues for spending rather than
  hoarding them. Acting on it means exempting them from chooseDiscard's two
  "do not break up your holdings" penalties, which is what makes the AI
  hold them. Built, and it cost 10 games of expert v hard (115 -> 105 of
  240, margin -104 -> -364) and 6 of hard v medium (66 -> 60 of 120). Two
  independent rungs moving the same way, and expert v hard landed half a
  game above notTheWeakerPlayer's floor.

  Why: those penalties ARE the timing mechanism. They are what stops a
  black three being thrown the turn it turns up, which is the whole of
  "spent when the pack is fat, not whenever it turns up". Removing them
  implements the dead-weight half by destroying the timing half. The
  comment on the penalty now says so with the figures, so the next reader
  does not re-derive it.

  Also folded in, and behaviour-neutral: throwCaution is computed once per
  discard rather than once per card, and is 1.0 for Easy and Medium so
  those two read exactly as they did.

  canastaBlackThreeTiming holds it on figures -- fatter pack worth more,
  live seat worth more, and the two composed through throwCaution. Suite
  green at 514 checks, ctest 6/6.

  Ladder against the GHUB-0101 state: hard v easy +3882 -> +3861, hard v
  medium 63 -> 66 of 120, expert v hard 121 -> 115 of 240. Mixed and within
  noise; the position check is the judge (GHUB-0110).
  **Layman:** A black three stops the next player taking the pack for one turn -- worth saving for when the pack is fat and they look ready.
  Kind: feature.
  Source: claude-suggestion-2026-08-24.

- ✅ [GHUB-0113] **The computer will freeze the pack twice in a hand and freeze one it could take itself.**
  From published strategy, read 2026-08-24. Ai::wantsToFreeze already
  gets two things right: it will not freeze a pack under five cards
  ("freezing when the pile is small simply throws away a 20- or 50-point
  wild card"), and it insists on holding a pair of the top rank first
  ("freeze only if you hold natural pairs so you can break the freeze
  yourself"). Two it gets wrong.

  It has no per-hand budget. The advice is explicit and numeric: "do not
  freeze more than twice per hand". Nothing counts freezes, so a hand
  with spare wilds can spend three or four.

  And it never asks whether the pack was already ours. "Your team is
  positioned to claim the pile -- freezing costs you access too." A
  freeze locks everyone out, so freezing a pack we could take on this
  turn, or could take unfrozen with one card and a wild, throws away the
  thing we were trying to protect.

  Sources, all read 2026-08-24: rarepike.com/canasta/discard-pile-strategy,
  card-games.ca/strategies/ultimate-canasta-strategy-guide,
  suitedgames.com/canasta/strategy, pagat.com/rummy/canasta.html.
  The same four back the holding advice cited on GHUB-0104. NOTE for
  anyone reaching for them on the AI items: none of the four describes
  fishing, so GHUB-0103 has no published source and the owner's own
  description is its specification.
  Resolved (2026-08-25), and held back deliberately until GHUB-0122 shipped
  with it -- the owner's call on 2026-08-25, made on the measurement below.

  What ships. Ai::noteHand keeps a per-hand freeze count and
  freezeBudgetLeft caps it at the published two, the counter keyed on the
  stock GROWING rather than on Engine::handNumber(), because a new game
  restarts the numbering while the seats live for the whole session.
  freezeCostsUsThePack is the second half, a free function so it can be
  checked on figures: it asks packWorthStayingFor whether the pack is
  already coming back to us, but only of a side a freeze could actually
  cost -- a side that has not opened is held to two naturals out of hand by
  pileFrozenUntilOpened already, so a freeze takes nothing from it.

  The premise was MEASURED before any of it was written, and both halves
  were dead code at the time. Across the suite's full games the AI committed
  409 freezes; every single one came from a side that had not opened, and
  only 2 were a second freeze in a hand -- so the budget never bound, and
  the pack-already-ours guard could never fire. Without the not-opened
  carve-out it fired 263 times, every one of them wrongly.

  GHUB-0122 is what made them live, exactly as expected: freezes rise to
  1061, of which 224 come from an OPENED side, 29 are a second in a hand,
  the budget now refuses 10 third attempts and the guard now stops 29
  freezes. Neither figure is large and neither is zero.

  NOT shipped, because it cannot arise: "do not freeze a pack you could
  take on this turn". Ai::draw has already taken any pack it could take and
  wanted, and wantsPile wants every pack of three cards or more at the two
  levels that freeze, while a freeze needs five.

  canastaFreezeLimits holds both on figures -- the budget at 0, 1, 2 and 3,
  and the guard over three positions including the shut-out carve-out.
  Suite green at 497 checks, ctest 6/6.
  **Layman:** Throwing a joker to freeze the pack costs 20 or 50 points, and the computer does it more often than it is worth -- including when the pack was ours for the taking.
  Kind: feature.
  Source: canasta-strategy-research-2026-08-24.

- ✅ [GHUB-0114] **Losing badly, the computer should run the pack dead rather than let the hand score.**
  The owner's tactic, in his words: if the opponents have a high score
  and you can run the pack dead -- no cards left in the pick-up pile --
  and your own score will be low, it is better to run it dead than to
  play the hand out.

  It depends entirely on a HOUSE rule, and that is the thing to get right
  before any of it is written. Standard Canasta SCORES a hand the stock
  kills: pagat.com is explicit that when a player who wishes to draw
  cannot, "the play ends immediately and the hand is scored". This
  project's House set turns that round -- deadHandIfNobodyGoesOut is on
  by default, and canastaview.cpp already carries the reasoning, that
  scoring a hand nobody could finish rewards the side that sat on a
  frozen pile. So the tactic is worth points under House and worth
  nothing under Classic, and the AI must read the flag rather than assume
  it.

  Also from pagat, and needed for any of this to work: play continues
  with an empty stock for as long as each seat takes the previous
  discard and melds it. So running it dead is not simply drawing the last
  card.

  The pair with GHUB-0104's third condition -- frozen pack, stock running
  out, decent score, so play out -- is deliberate. Same reading of the
  same position, opposite answer depending on who is ahead, and like
  GHUB-0099 against GHUB-0100 neither should be written without the
  other.
  Resolved (2026-08-25), and shipped WITH GHUB-0104's third condition, which
  both bullets said must not be written without the other. They are the same
  position read two ways, and one function answers it for both.

  runTheHandDead(ourShowing, theirShowing, stockLeft, rules) is the
  judgement, a free function checked on figures. It reads the FLAG rather
  than assuming it, which the bullet named as the thing to get right:
  deadHandIfNobodyGoesOut makes a hand the stock kills void, while classic
  Canasta scores it where it stands (pagat.com), which hands the leader
  their points anyway -- so it returns false under Classic and the whole
  tactic costs nothing there.

  Three places act on it, via Ai::killingTheHand.

    - closingOut refuses outright. Going out is the one thing that
      certainly stops the hand dying.
    - wantsPile leaves the pack alone. Taking it does not touch the stock
      and drawing does, so drawing brings the end nearer. Ai::draw still
      takes it once the stock is gone: refusing THEN does not kill the
      hand, it stalls the turn, because Engine::startTurn ends a hand only
      where nobody can take the pack.
    - holdsWhileFrozen is GHUB-0104's third condition and the mirror --
      with the stock nearly gone the pack may never come back, so play out
      while the hand is worth something, UNLESS it is one we would rather
      kill.

  The showings are each side's table less the cards the reading seat holds,
  and the partner's hand is deliberately not passed. This AI sees its own
  cards, the pack and both tables; nothing in canastaai.cpp reads a hand it
  is not entitled to and this did not start.

  NOT built: the bullet also notes that with an empty stock play continues
  while each seat takes the previous discard and melds it, so running it
  dead is not simply drawing the last card. Nothing steers the DISCARD
  towards a card the next seat cannot take. That is a further step and is
  not needed for the tactic to work -- refusing to go out and refusing the
  pack is what empties the stock.

  canastaRunsThePackDead holds both halves: the judgement on figures either
  side of the rule, the stock window, the ownership of the hand and the
  going-out-bonus margin; then a seat that could take the pack and draws
  instead, which fails on a build with the guard mutated off.

  Suite green at 556 checks, ctest 6/6. Ladder against the GHUB-0107 state:
  medium v easy 23 -> 22 of 24, hard v easy +3861 -> +3844, hard v medium 66
  of 120 unchanged, expert v hard 115 -> 119 of 240. Mixed and within noise;
  note that runTheHandDead is inert on the ladder, which builds a default
  Engine with the rule off, so what moved there is GHUB-0104's stock
  release alone.
  **Layman:** When we are well behind and cannot win the hand, emptying the pick-up pile kills the hand so nobody scores it -- better than letting them bank a big one.
  Kind: feature.
  Source: user-request-2026-08-24.

- ✅ [GHUB-0120] **You go out by throwing your last card, and the game lets you go out by emptying your hand.**
  The owner's rule, in his words: "The last action to play out (end
  the round) is to throw away your last card. One exception ... is
  that if you have all four black 3's then you put the black 3's down
  as a meld to earn an extra 20 points when counting your score."

  What the engine does today, both routes live and neither gated by a
  rule flag. canastaengine.cpp:856 sets `goingOut` when a lay-down
  consumes the WHOLE hand, and :1168 then calls goOut(seat) -- so
  melding out with no discard is legal and the AI uses it
  (Ai::playAndDiscard returns early on "melding out ends the hand").
  canastaengine.cpp:1232 sets `goingOut` when a discard leaves the
  hand empty, which is the owner's route.

  So this is one new field in canasta::Rules and a refusal, not a
  branch -- the House set turns the meld-out route off, Classic keeps
  it. Same shape as every other house variation.

  Black threes are HALF there already: group() at :643 and
  validateGroups() at :787 refuse a black-three meld unless goingOut,
  so "you may only put them down on the way out" is enforced. What is
  absent is the four-of-them case earning their 20 as a meld rather
  than being caught for them in hand.

  OPEN, and it decides the shape: does laying the four black threes
  REPLACE the final discard -- hand empty, nothing thrown -- or do you
  lay them AND still throw a last card? Asked 2026-08-24, unanswered
  at filing. Under the first reading the exception really is an
  exception to "the last action is a discard"; under the second the
  discard rule is absolute and the exception is only about WHEN a
  black three may be melded, which the engine already allows. The two
  produce different refusals and a different AI end-game.

  Also unresolved: with the meld-out route closed, Ai::closingOut and
  the closing block in chooseMelds both have to leave a card to throw
  rather than emptying the hand, or the AI will spend the endgame
  proposing lay-downs the engine refuses.
  ANSWERED 2026-08-24, and it is neither reading the question offered.
  The owner: "You don't throw away anything, everything in your hand must
  be put down on melds and all that remains must be the four black 3's
  that you then lay down as a meld."

  So the exception is a full MELD-OUT, not a discard with a meld attached.
  The rule in two parts:

    - To go out you end by throwing your last card. A lay-down that
      empties the hand is refused.
    - UNLESS that lay-down puts every other card onto melds and lays all
      four black threes as a meld of their own. Then the hand ends empty
      with nothing thrown, and the threes bank their 20.

  Consequences for the build. The gate is on the LAY-DOWN that empties the
  hand, so it belongs where keepsADiscard already lives -- it is the same
  question ("must you keep a card to throw?") with a second answer. The
  exception has to inspect the GROUPS, not the hand: it fires only when a
  black-three meld of exactly four is among them.

  Not changed: black threes melding at all. group() and validateGroups()
  already allow a black-three meld only when going out, and minMeldSize
  lets three of them stand. The owner named four because four is what
  earns the 20; nothing he said forbids a three-card black meld alongside
  a discard, so that stays as it is.

  Not changed: scoring. A melded black three is already worth
  blackThreeValue on the table via Meld::value, so four of them are 20
  without a scoring branch.
  Resolved (2026-08-24), to the owner's clarified rule rather than to
  either reading the question offered him.

  One new field, canasta::Rules::goingOutNeedsADiscard, off in Classic and
  on by default in House (key "discardOut"). The gate is four lines in
  Engine::keepsADiscard, which already owned the question "must you keep a
  card to throw?" -- a lay-down leaving handAfter == 0 is refused unless
  laysFourBlackThrees() finds all four in one meld among the groups. Asked
  of the GROUPS rather than the hand, because it is the shape of the move
  that earns the exception.

  Placed BEFORE the requireCanastaToGoOut logic and falling through to it,
  so both rules bind at once: a hand that earns the black-three exception
  still may not go out without a canasta.

  Save format: tail 4 on the engine stream, view version 4 -> 5. A game
  saved by an older build still loads and comes back without the rule, per
  the tail's existing contract.

  Two checks, and the second is the one that matters. canastaHouseGoesOut
  OnAThrownCard builds one position and plays the identical lay-down under
  both rule sets -- seven aces open and make a canasta, then the whole
  remaining hand goes down. Classic allows it either way; House allows it
  only when the remainder is the four black threes. Proved by mutation:
  stubbing the gate to `if (false)` reddens "but otherwise refuses a
  lay-down that empties the hand", and it was restored from a copy rather
  than by git, since the tree carried other uncommitted work.

  The check first asserted the REFUSAL MESSAGE off canMeldCards, and that
  was wrong: canMeldCards validates into a local QString and never touches
  m_error, so lastError() after it is whatever an earlier move left. It
  now plays the move for real with meldCards, which both sets the error
  and proves the allowed arms actually end the hand.

  And goingOutNeedsADiscard was added to the four-computer full-game house
  run. That loop exists to catch a hand that cannot legally continue, and
  this rule REMOVES a legal move, which is how a seat ends up with nothing
  it may do. Four seeded games complete, so it does not strand one.

  NOT done, and it is the reason this bullet's own body flagged it: the AI
  is not taught the rule. Ai::chooseMelds will still propose a lay-down
  that empties the hand, the engine refuses it, and playAndDiscard falls
  through to its discard -- correct, but a wasted call each time, and the
  AI never deliberately goes out by meld. Left for the AI pass, where
  closingOut is being rewritten anyway.

  Suite green: 451 checks, 6/6 under ctest.
  **Layman:** At the family table the round ends when you throw your last card away -- melding your whole hand and stopping is not how it is done.
  Kind: feature.
  Source: user-request-2026-08-24.

- ✅ [GHUB-0121] **The computer throws safe cards at a side that cannot take the pack yet.**
  The owner: "What the computer currently does is (after the first
  round that is) throw away cards you have already thrown away even
  though my team hasn't opened yet. While a team is struggling to open
  there is no need to be careful about what you throw away until they
  open. Only then can they take the pack. This is less relevant when
  the opening score is 15 / 50 as it is a lot easier to open at that
  score. It gets more relevant at 90 and very relevant at 120."

  His premise checks out, and it is sharper than it first looks. An
  unopened side taking the pack must ALSO open with it -- the meld it
  makes has to clear their opening minimum. So the bar is not "two
  matching naturals", it is "two matching naturals that build a
  lay-down worth 120", which is why he grades it by band.

  Where it lands is NOT discardRisk. That function already returns 0
  the moment `theirs.meldOfRank(rank)` is null, and an unopened side
  has no melds at all -- so the feeding-their-meld term is already
  silent here. What is still firing against an unopened side is the
  pack-counting half of chooseDiscard: Hard's `safety -= 2.5 * shown`,
  Expert's `safety += 50 * countRank(pile, rank)`, and the shared
  `9.0 * (4 - min(4, unseen))` and `-0.9 * unseen * (1 + 0.12 *
  pileSize)` pair. None of those asks whether the opposition could use
  the pack if it were handed to them.

  So the shape is a DISCOUNT on the safety accumulator scaled by the
  opposing side's openRequirement -- near nothing at 15 and 50, real at
  90, heavy at 120 -- and not a veto. chooseDiscard already gathers
  every such judgement into `safety` precisely so it can be scaled or
  dropped in one place, which is what the first-round rule does today.

  This is the live form of the instinct GHUB-0101 was filed for and got
  wrong. That bullet aimed it at FREEZING, where the premise was false
  because a freeze outlives the unopened state. Aimed at the DISCARD it
  holds, because a throw is spent the turn it is made. Sits with
  GHUB-0108, which scales the same accumulator by pack size; both are
  modifiers on one number and should be written together.
  Resolved (2026-08-24). throwCaution(theirs, openRequirement) is a new
  free function beside discardRisk and packWorthStayingFor, and
  chooseDiscard multiplies the whole `safety` accumulator by it at Hard
  and Expert. Easy and Medium stay naive on purpose -- being careful when
  you need not be is a weaker player, not a broken one.

  It returns exactly 1.0 against an opened side, so the common position is
  untouched to the last decimal. Against an unopened side it is
  max(0.30, 1 - need/170): 0.91 at 15, 0.71 at 50, 0.47 at 90, floored at
  0.30 for 120 -- the owner's own grading. Floored rather than run to zero
  because opening off the pack is hard, not impossible, and it is exactly
  how a stuck side comes back in one move.

  canastaThrowCaution locks the curve on figures rather than on a position
  played into existence, which is the idiom handScoreFor and
  openRequirementFor already use: 1.0 when opened whatever the band,
  strictly decreasing across 15 > 50 > 90 > 120 while shut, and never
  below the floor.

  MEASURED, and the reason this shipped in half the form it was written
  in. The bullet was built together with GHUB-0108, which asked for one
  pack-size weight over the whole accumulator instead of the single term
  that carries it. Bisected on the ladder against a measured baseline of
  hard v easy 23/24 +3489, hard v medium 70/120, expert v hard 129/240
  +104:

    - both halves: 20/24 +2959, 67/120, 113/240 -133
    - this half alone: 23/24 +3594, 67/120, 118/240 -130

  So GHUB-0108's half is what costs three games and a sixth of the margin
  on hard v easy -- the rung with by far the most signal, since it wins by
  thousands rather than by dozens. Its cause is understood rather than
  guessed: discardRisk already scales with pack size, so weighting the
  accumulator scaled it a second time and made feeding a near-canasta
  roughly quadratic in the pack. That half is NOT shipped; see GHUB-0108.

  What this half does to expert v hard, honestly: 129 -> 118 of 240, about
  1 sigma on the difference and not separable from noise at that sample,
  per GHUB-0110. Both levels get the same discount, so it should not
  favour either systematically. The rung with real power -- hard v easy --
  is unchanged in count and slightly BETTER in margin (+3594 against
  +3489), which is the reading I would trust if the two disagreed.

  Suite green: 6/6 under ctest.
  **Layman:** While the other side still has to open, they can barely touch the pack -- so being careful what you throw at them is caution spent on nothing.
  Kind: feature.
  Source: user-request-2026-08-24.

- ✅ [GHUB-0122] **Opening on a joker to keep the pair that takes the pack, then freezing it.**
  The owner's second way of fishing, in his words: "say the opening
  score is 50 and you have a big joker (50 points) and four 8's. You
  open with the joker and two 8's and then freeze the pack. Or if the
  pack is already frozen then you only put out as little as possible to
  open the table for your team."

  The play is one move with two halves. Open on the MINIMUM, spending a
  joker to make the value up rather than spending naturals -- joker +
  two 8s is 70 against a 50 bar -- so the other two 8s stay in hand.
  Then freeze the pack yourself. A frozen pack wants two matching
  naturals out of hand, and you are now the only side at the table
  holding a pair.

  Half of it already ships and half does not. The frozen-pack case --
  "if the pack is already frozen then you only put out as little as
  possible" -- is the opening trim at canastaai.cpp:316-333, which
  sorts the groups cheapest-first and drops any the minimum does not
  need. GHUB-0104's note already records that as done. What is missing
  is that the trim fires only `if (m_level != Level::Easy &&
  e.pileFrozen())`. This play needs it when the pack is NOT yet frozen,
  because freezing it is the second half of the same move.

  Also missing: the trim drops whole ranks but never chooses to spend a
  WILD to keep a natural pair back. The wild-card branch below it only
  fires when the naturals alone fall short of the bar, so a hand that
  can open on naturals never reaches for the joker -- which is exactly
  the hand this play is about.

  Filed apart from GHUB-0103 deliberately, though the owner calls both
  fishing. That one is discard bait and lives in chooseDiscard; this
  one is opening shape plus a freeze and lives in chooseMelds' opening
  path and wantsToFreeze. Same instinct, different functions, and the
  freeze half has to agree with GHUB-0113's budget rather than fight
  it.
  Resolved (2026-08-25). Three edits, all in canastaai.cpp.

  The opening trim now runs whether or not the pack is frozen. It was
  `m_level != Level::Easy && e.pileFrozen()`; the frozen half is gone,
  because the advice behind it is general -- "meld the minimum needed
  cards, even if your hand can support more" -- and because this play needs
  it on a pack that is NOT yet frozen, freezing being the second half of
  the same move.

  The missing half the bullet named is built: a wild may now be spent to
  keep a natural PAIR back. One rank only, Hard and Expert only, and only
  where the pack is already five cards, the same bar a freeze asks for --
  keeping a key to a pack nobody would want is a wild card wasted. The
  wilds are spent DEAREST first here, the opposite of everywhere else in
  the file, because the substitution has to carry the value the pair took
  with it: joker plus two eights is 70 against a bar of 50, and a two would
  have made 40 and failed.

  And Ai::wantsToFreeze now takes ANY natural pair in hand as the key,
  where it wanted a pair of the current top card. That single condition
  ruled the whole play out: the freezing card goes on TOP of the pack, so
  the rank that will matter is one nobody has thrown yet. The published
  advice says pairs, plural, not the top rank -- "freeze only if you hold
  natural pairs so you can break the freeze yourself".

  canastaAiOpensOnAJokerToKeepThePair holds all three from one position,
  because the play is one move: seat 1 comes to a pack of five holding four
  eights, a joker and two twos, opens on joker plus two eights, keeps the
  pair, and freezes. Proved by mutation both ways -- disabling the
  substitution loses the opening and the pair, and restoring the top-rank
  freeze condition loses the freeze. Suite green at 497 checks, ctest 6/6.

  Ladder, for the record and not as the judge (GHUB-0110): hard v easy
  +3969 -> +4335, hard v medium 58 -> 64 of 120, expert v hard 115 -> 122
  of 240, all measured against this session's GHUB-0104 state.
  **Layman:** Open with as little as you can, using a joker to make up the points, so the matching pair stays in your hand -- then freeze the pack that only you can now take.
  Kind: feature.
  Source: user-request-2026-08-24.

- ✅ [GHUB-0123] **You win by REACHING the target, and both sides reaching it is a draw.**
  The owner's rule, in his words: "A winner isn't determined by who
  has the most score. It is determined by who gets to the total score
  (by default usually 5000). So, if both teams reach the total score,
  it is a draw."

  What the engine does today, at canastaengine.cpp:1341-1347 and
  Engine::winner(). The game ends when EITHER side is at or over the
  target and the two scores differ, and the winner is then simply the
  higher score. So a hand that carries both sides past 5000 declares
  the higher one the winner, where the house rule calls it a draw.
  An exact tie at or over the target already plays another hand, which
  this rule replaces: both sides reached it, so it is a draw either
  way.

  A house variation like every other, so a new Rules field rather than
  a branch -- off in Rules::classic(), on in the House set. It needs
  the House dialog row, the settings key, the Rules save tail and the
  game-over strings that today read "You win!" or "They win" and have
  no third thing to say.

  Engine::winner() has no way to say "nobody" -- it returns -1 for a
  game that is not over yet, and three view call sites plus two checks
  treat anything that is not 0 as team 1 winning. So a draw needs its
  own value rather than reusing -1, or a draw reads as a loss.
  Resolved (2026-08-25). Rules::bothReachingTargetIsADraw, off in
  Rules::classic() and on in the House set, with the dialog row, the
  `canasta/house/drawOnBoth` key, engine save tail 5 and view version 6.
  Engine::kDraw is what winner() answers when nobody won -- its own value
  rather than -1, which already means "still running", so the three view
  call sites that read `winner() == 0` cannot report a draw as a defeat.
  Recomputed from the scores rather than remembered, so a loaded game
  answers as a played one does.

  canastaWinningIsReachingTheTarget in tests/selftest.cpp holds it, built
  on the dead-hand position so the totals are exactly the cards the four
  seats were caught with and the target can be put where the check needs
  it. Four positions: both sides over on different totals (classic gives
  it to the higher score, House calls it a draw), one side over alone
  (unchanged either way), and the exact tie (classic deals another hand,
  House draws). Both draw assertions fail on a build with the rule
  mutated off. Suite green at 480 checks, ctest 6/6.

  Found on the way and fixed in the same change: Engine::kTail still read
  3 while save() wrote 4 pairs, from GHUB-0120. The default-argument path
  -- which the self-test's save round trip uses -- therefore stopped one
  pair short and silently dropped goingOutNeedsADiscard on the way back
  in. The view always passes an explicit tail, so no saved game was ever
  harmed. It is 5 now.
  **Layman:** The game is won by getting to 5000, not by being ahead -- and if both sides get there in the same hand, nobody wins.
  Kind: feature.
  Source: user-request-2026-08-25.

- ✅ [GHUB-0124] **The computer cannot tell WHO threw a card, so it cannot see fishing being done to it.**
  The half of GHUB-0103 that did not ship, filed rather than left as a
  gap. That bullet asked for both halves in one pass, on the grounds
  that "an AI that fishes but cannot see it being done to it is worse
  than one that does neither". The fishing half shipped on 2026-08-25
  and this did not.

  What was tried, and why it cannot work. Expert scores a throw with
  `safety += 50 * countRank(e.pile(), c.rank)` -- a rank the others
  have parted with is one they are unlikely to hold a pair of. That is
  precisely the term a fisher aims at. Capping it at two occurrences
  was built as the defence and measured WORSE: expert v hard 117 ->
  110 of 240. The diagnosis is the useful part. A fisher throws them
  ONE AT A TIME, so the bait shows up as one or two of a rank in the
  pack -- exactly where that count still means what it says. The cap
  therefore penalised the honest safety read and caught no bait at
  all.

  The real tell is WHO threw them, and Engine::pile() is a plain
  vector<Card> that records nothing of the sort. So the defence needs
  provenance the engine does not keep: which seat discarded each card
  in the pack. That is an engine change with a save tail and a view
  version behind it, which is why it is its own bullet rather than a
  line in GHUB-0103.

  Note that the fishing half was gated to EXPERT for exactly this
  reason. Given to Hard as well it inverted the ladder outright --
  expert v hard 115 -> 103 of 240, failing "expert has not fallen
  behind hard" -- because Hard reads the pack the other way round
  (`safety -= 2.5 * shown`) and is therefore bait-RESISTANT by
  accident, while Expert is the one level that can be fished. A fishing
  Hard beat a baitable Expert. Read that measurement before widening
  the level gate.

  A cheaper approximation exists if provenance is not wanted: the seat
  that discards immediately before this one always owns the TOP card
  of the pack, and an Ai could remember the pack between its own
  turns and attribute the four cards that appeared. It is per-seat
  state that a taken pack resets, and it was not attempted.
  Resolved (2026-08-25): the pack now records WHO threw each card.
  `Engine::m_pileFrom` runs parallel to `m_pile` and is kept in step at the three
  points the pile changes -- the deal (seat -1, nobody threw it), a discard (the
  discarding seat), and a take (both cleared). `pileThrownBy(i)` reads it.

  The defence is one line at the point of temptation. Expert's
  `safety += 50 * countRank(pile, rank)` becomes
  `safety += 50 * e.pileRankSources(rank)`, which counts SOURCES rather than
  cards: each seat that threw the rank counts once however many it threw, and the
  cards nobody threw count once between them.

  That shape is the whole finding, and it is not the cap this bullet ruled out. A
  fisher throws them ONE AT A TIME, so capping the raw count at two penalised the
  honest read and caught no bait -- measured at 117 -> 110 of 240. Counting
  sources leaves two seats letting a rank go worth the full +100 while two from
  the SAME seat is worth +50, because the second card is that seat telling you it
  holds more of them.

  The deal's up-card counts as one source rather than none, deliberately. It came
  out of the STOCK rather than a hand, so it is real information, and the seat that
  turned it cannot be fishing. Reading it as nothing instead broke
  `canastaFirstRoundAndPileOpening`, whose whole fixture is an up-card -- and the
  break was correct behaviour for a check about a different rule, which is how it
  was caught.

  Save tail 6 carries the provenance and the view's version goes 6 -> 7. A game
  saved by an older build still loads: it comes back with the pile marked unknown,
  which reads as one cautious source rather than several confident ones, so the
  defence turns itself off for that hand rather than arguing wrongly. That
  mattered here -- the alternative was bumping `kSaveVersion`, which refuses every
  existing save, and GHUB-0126 is a fresh reminder of what losing a player's game
  costs.

  Locked by `canastaSeesWhoThrewIt`, which plays five real discards -- and the
  turn order is the trap: it runs 1, 2, 3, 0, 1, so seat 1's second king is the
  FIFTH throw. Getting that wrong made the discards fail while the source counts
  still looked right, which is how the check first passed for the wrong reason.
  Mutation-checked: counting raw cards instead of sources turns it red.

  Ladder, against the 2026-08-25 baseline in CLAUDE.md: medium v easy 22/24 +2538
  and hard v easy 23/24 +3844 and hard v medium 66/120 +233 are all UNCHANGED,
  which is the check that matters -- the change is gated to Expert and the other
  rungs must not move. Expert v hard went 117/240 -71 to 121/240 +14. Per
  GHUB-0110 that is NOT evidence of improvement and must not be quoted as any; it
  is evidence of no collapse, which is all the ladder can say.

  NOT done, and deliberately: no second term penalising a throw INTO a rank a seat
  is fishing. Removing the false safety is the defence this bullet asked for;
  adding a penalty beside it is a separate judgement with no measurement behind it.
  The cheaper per-seat approximation this bullet described is moot now that the
  engine keeps the real thing.
  **Layman:** The computer can now fish -- throw one of three matching cards as bait -- but it still cannot spot anyone doing it to it, because it cannot see which player threw which card.
  Kind: feature.
  Source: in-session-2026-08-25.

- ✅ [GHUB-0125] **Starting Snake with the Right arrow was an instant game over.**
  A new snake was laid out with `push_front`, which puts the LAST square
  written at the front of the deque -- so the head ended up at the LEFT end
  of a snake whose direction is right, with its own body occupying the two
  squares ahead of it. The first step drove the head into its own neck and
  the game ended before it began.

  Reachable only by pressing Right or D as the first key, which is why it
  shipped. Any other arrow turned the snake off its own body and played
  normally, and Left was refused as a reversal before the game even started.

  Found the moment Snake's rules could be reached from a test at all
  (GHUB-0066), and it is the exact defect that bullet predicted: `tests/uitest.cpp`
  ALREADY pressed Right to start Snake, and only ever asserted that the clock
  was running. The snake was dead in that very check and nothing looked.

  Fixed by building the body with `push_back`. Locked in two places, both
  verified to go red against the original layout: `snakeDiesAtTheWall` in the
  self-test, which now measures the run from the head's real starting column,
  and a view-level check that pressing Right to start does not report a game
  over.

  That view-level check deliberately pumps for less than 200 ms. `gameOver()`
  opens a modal QMessageBox 200 ms after a death, and a modal dialog in an
  offscreen test does not fail, it hangs.
  **Layman:** Pressing the right arrow to start Snake killed you immediately; every other arrow was fine.
  Kind: fix.
  Source: in-session-2026-08-25 (found by GHUB-0066's Snake extraction).
  Lanes: snake.

- ✅ [GHUB-0126] **Undoing a move in FreeCell lost the card off the table.**
  A drag lifted its cards off their pile the moment the pointer moved past
  the threshold (`mouseMoveEvent`), but `pushUndo()` was called at DROP time,
  inside `mouseReleaseEvent`. So the snapshot was taken of a table the cards
  had already left. Undoing a completed move restored that snapshot, and the
  cards were on no pile at all -- simply gone.

  Worse than it looks, because FreeCell's `restoreState` demands the whole
  pack back: `matchesPack` refuses a save missing a card. So a player who
  undid a move and later closed the app got the save REFUSED on reload and a
  fresh deal instead, losing the game outright. Measured rather than reasoned:
  after one drag and one undo, `saveState()` produced a blob that a fresh view
  would not restore.

  Fixed by moving the snapshot into `FreeCellTable::lift()`, which banks it
  BEFORE the cards leave their pile. A drag put back down where it started
  calls `putBack()`, which drops that snapshot again -- otherwise the undo
  stack fills with moves nobody made.

  Locked in two places. `tests/uitest.cpp` drives a real drag, triggers the
  Undo action and requires the table to come back pixel for pixel; that check
  was written first and was RED before the fix. And `freecellUndoDoesNotLoseACard`
  in the self-test asks the same question of the rules directly, plus the
  abandoned-drag case, plus `matchesPack` after every step.

  Note this is the same shape as the trap CLAUDE.md already records about
  saving mid-drag -- "a run lifted in mid-drag has been erased from its pile
  and lives in m_drag until it is dropped". That trap was written about
  saveState and the undo path had the same hole.
  Also KLONDIKE (2026-08-25, same day). Extracting its core showed the identical
  ordering -- `mouseMoveEvent` lifted the run off its pile, `pushUndo()` ran inside
  `mouseReleaseEvent` -- so the same lost card was there and shipped. Fixed the
  same way: `KlondikeTable::lift()` banks the snapshot before the cards leave, and
  `putBack()` drops it when a drag is abandoned.

  Proved rather than assumed: with the original ordering put back into the
  extracted table, `klondikePlaysOutWithoutLosingACard` goes red on both of its
  pack checks. That check plays 60 random games and calls `matchesPack` after every
  move AND after every undo, which is the only place the loss shows.

  Klondike's undo is worth MORE than FreeCell's, because its stock recycles: a
  player who turns the stock too far routinely undoes to get back. And Klondike's
  save has the same `matchesPack` gate, so the same "close the app and lose the
  game" consequence applied.

  Why the UI test could not have found this one the way it found FreeCell's: the
  FreeCell check works because parking the bottom card of the first column in a
  free cell is legal in EVERY deal, so a fixed drag always makes a real move.
  Klondike has no such move -- whether a drag is legal depends on what was dealt --
  and nothing can seed a deal yet (GHUB-0093). The rules check does not care: it
  builds the position it needs.
  **Layman:** Undo in FreeCell made the card you had just moved disappear, and the game could then no longer be saved or resumed.
  Kind: fix.
  Source: in-session-2026-08-25 (found by GHUB-0066's FreeCell extraction).
  Lanes: freecell.

- ✅ [GHUB-0115] **A score book for the phone, keeping one book on one device.**
  Built to the owner's own list. Per hand it takes each side's score --
  worked out at the table as now, so no scoring rule is duplicated -- plus
  who went out and the going-out bonus, and the house exact-cut bonus of
  50 to the side that cut when the deal used the cut up with no cards
  left over. It keeps the running totals, shows whose deal it is and who
  deals next, and shows each side's opening minimum against its current
  score.

  Four initials are entered in CLOCKWISE seating order; partners sit
  opposite, so the two sides are seats 1+3 and 2+4 and the setup screen
  shows the pairing it worked out rather than assuming it was understood.
  The dealer moves round clockwise from whoever is picked for the first
  hand. Any hand can be tapped and corrected or deleted, because a score
  book gets corrections.

  Built for a partially sighted reader at a table: large tabular figures,
  high contrast, tap targets that need no aiming, and an A-/A+ control
  that is remembered. It works with no signal once loaded, which is the
  point rather than a nicety -- a kitchen table on a Friday is where the
  signal is worst.

  scripts/scorepad-check.py is the drift guard, wired into ctest so it
  runs locally, on the pre-push hook and on both CI legs. The opening
  bands and the target and going-out defaults exist in the app AND in
  canastaengine.{h,cpp}; the script holds no copy of its own, reads both
  and fails when they disagree. Proved by mutation both ways -- a changed
  band and a renamed constant each exit 1.

  Superseded in one respect the same day: the owner wants the same book
  on all four phones, which no single-device store can do. See the bullet
  below. Everything here except where the score is KEPT survives that.
  Verified on a real phone by the owner, 2026-08-24: "I have already
  opened it on the phone and it works perfectly." That closes the gap
  every other check here left open -- everything before it was headless
  Chrome at a phone-sized viewport, which proves layout and arithmetic
  and proves nothing about a real device in a real hand, least of all for
  the reader this was built for.

  Live at https://milnet01.github.io/games-hub/scorepad/ since GitHub
  Pages was enabled on the repo (deploy from branch, master, root).
  **Layman:** Replaces the paper score book: enter each side's score for the hand and it keeps the totals, whose deal it is and what you need to open.
  Kind: feature.
  Source: user-request-2026-08-24.

- ✅ [GHUB-0116] **All four players should see the same book, and one device cannot do that.**
  The owner asked for this as "make it an app rather than a webpage",
  and that is worth recording carefully because it is not what decides
  it. A native Android app installed on four phones is four separate
  copies of the score, exactly as four copies of a web page are. Neither
  syncs on its own. What produces four matching screens is SHARED STATE,
  and that is an independent decision from how the thing is packaged.

  Three shapes, and the choice turns on the room rather than on taste.
  A server holding the book, joined by a room code -- works on any phone
  including an iPhone, needs a signal at the table, and needs somewhere
  to host it. Peer to peer over the local network or Bluetooth -- works
  with no internet at all, which suits a kitchen table, but is
  substantially more work and pins it to one platform. Or one phone keeps
  the book and the others only watch, which is much less machinery and
  may be all that is actually wanted.

  Open and blocking: is there wifi or a usable signal where they play, do
  all four need to ENTER scores or only see them, and are all four phones
  Android. Do not pick an architecture before those are answered -- the
  first rules out the server, the second rules out most of the work, and
  the third rules out a native Android answer.
  Progress (2026-08-24): built and pushed, deliberately NOT marked
  shipped. The code is complete and every part of it is verified in
  isolation -- module and worker parse, ctest 6/6, three screens shot
  headless at phone size, the fallback path exercised by there being no
  config to find. What has NOT happened is the only test that matters
  for this bullet: two devices actually in step. That needs a Firebase
  project, which needs the owner's Google login, so it cannot be done
  from here.

  Answers that shaped it, all from the owner: wifi at most places and
  mobile otherwise, so a hosted store is viable; ONE person enters and
  the rest watch, which removed the entire concurrent-write problem
  rather than solving it; all four phones Android, though the web page
  reaches an iPhone anyway and a substitute player is expected.

  Firebase Realtime Database over the owner's first suggestion of
  GitHub. GitHub is right for hosting -- Pages will serve this free over
  HTTPS -- and wrong for the live score, for three reasons worth keeping:
  a write needs a token no public page can hold, unauthenticated reads
  cap near 60/hour against three phones polling, and raw files are
  CDN-cached so watchers would lag behind the scorer.

  Remaining, and none of it is code: the owner creates the project and
  pastes the config block into scorepad/firebase-config.js, pastes the
  rules from scorepad/README.md, and enables Pages on the repo. Then two
  phones prove it.
  Resolved (2026-08-24). The test this bullet was held open for has now
  been run: two live clients against the owner's real database, one
  sharing and one joining. The watcher's phone reported totals 820/850,
  sides "A + D v K + V" and D to deal -- matching the scorer's book
  exactly, and none of it held locally by that device. Test rooms were
  deleted afterwards and the database left empty.

  Setup is done and needed less than expected. The Firebase project is
  CanastaScoreCard on the free Spark plan, Realtime Database in Belgium,
  and the rules from scorepad/README.md are published -- verified from
  outside rather than taken on trust: reading the whole database is
  refused, a four-letter room is allowed, a five-letter one is refused,
  and the same three answers hold for writes. Registering a web app
  turned out to be unnecessary: the SDK works with databaseURL alone,
  proved by probe rather than assumed, so firebase-config.js carries one
  line and no apiKey.

  Three harness mistakes are recorded on GHUB-0118 rather than here, all
  of the same shape -- a check that returned a confident wrong answer.
  The one worth carrying: --virtual-time-budget closes the page before
  real network traffic completes, so a WORKING write reads as broken.
  Anything testing this app against a live database must wait on real
  elapsed time.

  Still outstanding and not code: GitHub Pages is not yet enabled, so
  there is no address for the phones to open. That is the owner's click.
  **Layman:** Everyone at the table should see the same running score on their own phone, updating as hands are entered.
  Kind: feature.
  Source: user-request-2026-08-24.

- ✅ [GHUB-0117] **Past games are filed rather than wiped, with a record per person.**
  Finishing a game FILES it instead of clearing the book, and Past games
  shows the record. Kept per PERSON rather than per seat, because the
  owner said substitutes turn up and partnerships change -- so a record
  follows the player, not the chair. Games played and won, hands they
  went out on, and exact cuts their side was on, all of which the book
  already captured and none of which it was using. Plus best hand, best
  game, biggest winning margin and longest game, and the filed list with
  the winner marked in green.

  Everything is derived from the stored hands rather than tallied as the
  game goes, so correcting a hand corrects the record with it and there
  is no second set of numbers to drift. A game filed by mistake can be
  tapped to put it back in play.

  Checked against seeded data with a substitute in one game: A and D show
  3 played, V shows 2, J shows 1, and A's five going-out hands and three
  exact cuts were counted by hand off the fixture and matched.
  **Layman:** Finishing a game keeps it, and a dashboard shows who has won what across all the Fridays.
  Kind: feature.
  Source: user-request-2026-08-24.

- ✅ [GHUB-0066] **Six games have no rules core, and they are exactly the six whose rules nothing tests.**
  CLAUDE.md opens the architecture section with the rule: every game is a rules
  core plus a view, the core never includes a widget, *that split is the reason the
  whole collection is testable without a display, and it is the rule to preserve
  when adding a game.* Eight games follow it. Six do not, and nobody noticed
  because the consequence is silent.

  Klondike, Spider, FreeCell, Pyramid, Snake and 2048 ship exactly one `.cpp` each
  — `klondikeview.cpp`, `spiderview.cpp`, and so on. There is no board, no engine,
  no grid: the rules live inside the widget. `GAME_CORE_SOURCES` lists thirteen
  files and none of them belongs to those six, and `gameshub_selftest` links only
  the cores. **So the self-test cannot reach their rules even in principle.**

  The coverage numbers fall out of that exactly, counting how often each game is
  named in `tests/selftest.cpp`: Canasta 378, Hearts 144, Chess 116, Draughts 43,
  Reversi and Sudoku 27, Minesweeper 19, Pinball 18 — then Spider 6, Klondike 1,
  and FreeCell, Pyramid, 2048 and Snake at **zero**. Snake is zero in the UI test
  as well, so nothing anywhere touches it. A keyword count is not a coverage
  measurement and should not be quoted as one, but the gap between 378 and 0 is
  not a measurement artefact, and it lands on precisely the six games named above.

  **This matters now rather than eventually, because three queued items all edit
  these games.** GHUB-0056 changes how their undo copies snapshots. GHUB-0052
  wants to fuzz the very `restoreState()` implementations they own. GHUB-0065 adds
  animation to their auto-moves. Three changes to six games whose rules no test
  would notice breaking.

  The fix is the rule the project already wrote down: lift the rules out into a
  core per game and let the self-test link it. The solitaires then get an obvious
  and powerful property, and the machinery for it is already built — deal, play
  legal moves at random until the game is won or stuck, and assert after every
  single move that the pack is still intact, which is exactly what
  `cardcodec::matchesPack` and `fitsPack` do for saves today. 2048's tiles must
  always be powers of two; Snake must never occupy a square twice and must die
  exactly when it leaves the grid or meets itself.

  Worth doing one game at a time, cheapest first, rather than as a six-game
  refactor. Pyramid and FreeCell are the smallest views; Klondike is the one most
  other code resembles.

  The UI test does construct and render all six, so *does it crash while
  painting* is covered. It is the rules that are not.
  Premise updated (2026-08-20). The sentence this bullet quotes from
  CLAUDE.md no longer reads that way: all three lanes of that file's
  cold gate found the same defect independently, and the architecture
  section now states the split as the rule for a new game AND names
  the six games that do not hold it, with the consequence spelled out
  — a rules check for one of them will not link until a core is
  extracted, and this bullet is cited there as the open item.

  So the quoted text is a record of what the document said when this
  was filed, not of what it says now. The item itself is unchanged and
  still open: six games still have no core, and their rules are still
  reachable only from a UI test. What changed is that the gap is
  written down where someone would hit it.
  Progress (2026-08-25): SNAKE done, one of six. `src/snake/snakeboard.cpp` is in
  GAME_CORE_SOURCES, the view is a clock and a painter over it, and the self-test
  has a Snake section for the first time -- it had zero mentions there AND zero in
  the UI test, so it was the one game in the collection nothing anywhere touched.

  The property check is the shape this bullet asked for: play sixty games, and
  before every single step work out from the current position what that step must
  do, then hold the core to it. It measures 168 meals and 17 deaths by
  self-collision, which is what makes the tail-square rule -- running into the
  square your tail is about to vacate is legal, unless you just ate -- actually
  exercised rather than merely present. A pure random walk managed 8 meals in 60
  games and reached none of it; the policy steers at the food 75% of the time and
  still never avoids death.

  **It found a shipped bug on its first run**, filed as GHUB-0125: the snake was
  built with `push_front`, so its head sat at the LEFT end of a snake heading
  right and the first step drove it into its own neck. Pressing Right to start was
  an instant game over. This bullet predicted exactly that, and the proof is that
  `tests/uitest.cpp` already pressed Right to start Snake and only ever checked
  that the clock was running -- the snake was dead in that very check.

  Five to go: 2048, Pyramid, FreeCell, Klondike, Spider.
  Resolved (2026-08-25): all six done, one game at a time, cheapest first --
  Snake, 2048, Pyramid, FreeCell, Klondike, Spider. `GAME_CORE_SOURCES` now lists
  nineteen files and every one of the fourteen games has a core the self-test can
  link. CLAUDE.md's architecture section is corrected: the split holds for all
  fourteen.

  **Two shipped bugs, both of the kind this bullet predicted, and both found the
  moment the rules could be reached.**

  GHUB-0125: Snake was built with `push_front`, so its head sat at the LEFT end of
  a snake heading right and its first step drove into its own neck. Pressing Right
  or D to start was an instant game over. `tests/uitest.cpp` ALREADY pressed Right
  to start Snake and only ever checked the clock was running -- the snake was dead
  in that very check.

  GHUB-0126: FreeCell and Klondike lifted a dragged run off its pile and then
  snapshotted for undo at DROP time, so undoing a finished move restored a table
  the cards had never been on and they were gone. Both games' saves demand the
  whole pack back, so an undo followed by closing the app threw the game away.
  Spider had the identical ordering and a hand-written patch working around it --
  so somebody hit this once, fixed it in one of three places, and never looked at
  the other two. In the cores the snapshot is banked at LIFT time and the patch is
  unnecessary rather than merely correct.

  The property tests are the shape this bullet asked for, and each one is checked
  against the pack after EVERY move: Klondike and FreeCell must hold the whole
  pack, Pyramid the cards on the table plus the cards taken, Spider two packs less
  thirteen for every run completed. Snake and 2048 have no pack, so theirs are the
  arithmetic ones -- every tile a power of two, death earned exactly by leaving the
  grid or meeting itself.

  Three things learned about writing these that are worth keeping:

    - A property test is only as good as its policy. Snake's random walk ate 8
      times in 60 games and never grew, so the tail-square rule was never
      exercised; steering at the food 75% of the time gets 168 meals and 17
      self-collisions. Pyramid cleared 0 of 120 games until its draw branch was
      fixed, then 1.
    - REPORT what random play cannot reach rather than asserting it. Spider
      completes 0 runs in 60 random games, and 2048 never reaches 2048. Both have
      a built position instead; a threshold would have been a check that passed by
      luck.
    - An assertion with a side effect changes what the checks after it look at.
      FreeCell's "a card above the run cannot be picked up" runs on a COPY, because
      a successful lift would take cards off the table and bank an undo.

  Three of the queued items this bullet named as its reason are now safe to do:
  GHUB-0056 (undo snapshots), GHUB-0052 (fuzzing restoreState) and GHUB-0065
  (animating auto-moves) all edit these games, and now a test would notice.
  **Layman:** Six of the fourteen games have their rules mixed into the drawing code, which is why the test suite cannot check them at all.
  Kind: refactor.
  Source: in-session-2026-08-20.

- ✅ [GHUB-0090] **Nothing can photograph a game, so every layout question is answered as arithmetic.**
  GHUB-0081 found seven layout defects and every one of them was found by
  the owner's eye, because nothing else here can see. GHUB-0084, GHUB-0085
  and GHUB-0088 were then closed by measuring rectangles and reasoning
  about them -- correct, and blind. The suite renders every game to a
  QPixmap already, to force paintEvent through; it just throws the picture
  away.

  A `--shot <path>` flag that renders the game named by `--game` at a size
  given by `--size WxH` and exits. Offscreen, so it needs no display, no
  compositor and no injection tool -- which means it works unchanged on
  this machine under Wayland, on the wintest box over plain SSH, and on a
  CI runner. `--legible` forces the switch on for the shot without writing
  it to settings, because both states are what wants looking at.

  Watch two things this project already knows. `--version` is answered from
  argv before QApplication exists and must stay that way; a shot needs Qt
  up, so it belongs after the parser rather than beside that check. And the
  offscreen platform has no font environment on windows-2022, so a shot
  taken there is evidence about that runner and not about a Windows
  player.
  Resolved (2026-08-22): `--shot <file>` with `--size WxH` and `--legible`, taken before the launch counter is advanced, since photographing is not playing. Two guards found by executing every branch rather than reading them: an unknown `--game` REFUSES rather than falling back to the tile grid the way playing does, and a malformed `--size` refuses rather than silently using another size -- in both cases the picture would still have been written and would still have looked like an answer. Errors go to stderr directly rather than through qWarning, which prints nothing here. Two ctest cases cover it, the second asserting the refusal via WILL_FAIL. Its first picture found GHUB-0092, in a game the GHUB-0081 eyeball check had already been over.
  **Layman:** The app cannot take a picture of itself, so checking whether something looks right means either doing sums or asking you to look.
  Kind: implement.
  Source: user-request-2026-08-22.

- ✅ [GHUB-0091] **The Windows half of every push is unverified until GitHub runs it, and there is a Windows machine sitting right there.**
  `scripts/local-ci.sh` executes ci.yml's own steps and says on every run
  that it cannot drive MSVC. So the Windows leg -- the only place MSVC is
  exercised -- is checked by CI and nowhere else, and this project has
  already spent three red Windows runs learning that.

  The owner's `ssh wintest` box is a real Windows 10 22H2 machine and the
  owner has granted admin rights and permission to install on it
  (2026-08-22). Verified that day: no Qt, no cmake, no compiler on PATH.
  Installing the MSVC build tools plus a Qt 6 matching ci.yml's would make
  the Windows half testable before a push.

  **It does not replace the runner, and assuming it does would be the
  expensive mistake.** wintest is a real desktop with Segoe UI installed,
  while ci.yml runs under QT_QPA_PLATFORM=offscreen on windows-2022, where
  QFontDatabase::families() is EMPTY and the default face measures digits
  at 0.997 of an em. Anything derived from font metrics behaves differently
  on the two. This buys "what a Windows player sees", which is a real
  question here; it does not buy "what the runner does".

  Blocked-by: nothing. Sized as its own task rather than folded into game
  work -- multi-gigabyte unattended installers driven over SSH.
  Resolved (2026-08-24). `scripts/wintest-ci.sh` now builds and tests the
  Windows leg on the wintest box in one command: it ships a commit over
  with `git archive` piped to the box's own tar.exe, then runs
  `scripts/wintest-build.ps1`, which executes ci.yml's three Windows
  commands VERBATIM and supplies only the environment the runner gets from
  actions -- vcvars64 for msvc-dev-cmd, CMAKE_PREFIX_PATH and Qt's bin on
  PATH for install-qt-action.

  Verified end to end from a wiped directory: configure, build, and
  4/4 tests passing in 44 s. Four rather than six because `prepush` and
  `scorepad` are `if(UNIX)`-guarded in CMakeLists, which is what CI does
  too.

  What is on the box now, all reproducible from the two scripts plus this
  note. MSVC 19.44.35228.0 (VS 2022 Build Tools, toolset 14.44) at the
  default location; Qt 6.8.3 msvc2022_64 with qtmultimedia under C:\Qt;
  CMake 4.4.2 and Ninja 1.13.2 portable under C:\devtools, the same
  versions the Linux box builds with so tooling is never the difference.
  12.9 GB free afterwards, of 111 GB.

  THE OWNER'S SECOND DRIVE DOES NOT EXIST. He recalled the box having more
  than one; Win32_LogicalDisk reports only C:. That is why the MSVC
  install is two components rather than the VCTools workload with
  --includeRecommended.

  Four things fought back, all recorded because the next person hits them.

  winget is BROKEN on that box -- "Data required by the source is missing",
  and `winget source reset` leaves the winget source "Cancelled". Every
  install here goes to the official URL directly instead, which is more
  deterministic anyway. aqtinstall's standalone aqt.exe is what installs
  Qt, so the box needs no Python.

  The VS bootstrapper exited 87 (ERROR_INVALID_PARAMETER) writing no setup
  log at all, because it self-updates its installer to 4.9.50 -- a VS
  2026-era build -- before parsing arguments, and rejected the two
  component ids I had hardcoded. Pinning --channelUri to the VS 2022
  channel and asking for the VCTools workload worked first time. ci.yml
  pins windows-2022 for the same underlying reason.

  Three quoting traps, all one family: Windows sshd hands the remote
  command to cmd.exe. (1) `-Src 'C:\gameshub'` arrives WITH the quotes,
  because cmd does not strip single quotes and `powershell -File` takes
  its arguments literally -- every Test-Path then fails on a path that
  exists. Use double quotes. (2) `cmd /c ver` fails on a box that is up,
  mangled to `ver"`; the reachability probe uses powershell instead, which
  is what the build needs anyway. (3) A multi-line PowerShell command is
  silently not run, so the destination directory was never created and tar
  failed with "could not chdir". All three carry a comment saying why, so
  they are not tidied back.

  WHAT THIS DOES NOT BUY, and the bullet said so before the work started:
  wintest is a real desktop with Segoe UI. ci.yml runs the same binaries
  under QT_QPA_PLATFORM=offscreen on windows-2022, where
  QFontDatabase::families() is EMPTY and the default face measures digits
  at 0.997 of an em. Anything font-derived can pass here and fail there --
  which is exactly the shape of the three red Windows runs this project
  has already paid for. A green run here is not a reason to skip watching
  CI, and both scripts plus local-ci.sh's summary now say so where they
  are read.

  local-ci.sh no longer claims the Windows leg runs only on GitHub, in its
  header and in its closing line, since that is no longer the whole truth.
  **Layman:** Your spare Windows PC could test the Windows build before we push instead of three minutes after, once it has the build tools on it.
  Kind: test.
  Source: user-request-2026-08-22.

- ✅ [GHUB-0110] **The ladder that guards every AI change is too blunt to measure one.**
  canastaLevelsDiffer() is the project's only judge of an AI change --
  CLAUDE.md says outright that any change to one level has to be
  re-measured against its neighbours, and it is what caught Hard playing
  weaker than Medium. Measured 2026-08-24, it has almost no headroom on
  its top rung.

  The numbers. "expert beats hard" plays 240 seeded games and asks only
  for a bare majority, so it needs 121. Baseline is 129 -- about +1.16
  sigma on 240 coin flips, eight games clear of failing. Re-run at 1200
  games the baseline is 621, or 51.75%, so Expert's true edge over Hard
  is roughly 1.75 points of win rate and the average score margin is +36
  a game against the +3000 the easy rungs show.

  Two consequences, and the lane runs into both. An edge that small
  needs roughly 3300 games to stand at 2 sigma, so at 240 the check
  passes partly on luck. And ANY perturbation of canastaai.cpp moves it
  by more than its whole margin: GHUB-0101's guard took it to 113/240
  and GHUB-0104's to 115/240, and those two changes are not the same
  kind of thing -- one was wrong on the rules and one was right on them.
  The instrument failed both identically, which is the definition of not
  measuring.

  GHUB-0099, GHUB-0100, GHUB-0103 and GHUB-0104 all edit canastaai.cpp,
  so every one of them lands in front of this check. GHUB-0102 does not
  -- it is vocabulary, and its surfaces are the view and the refusal
  strings -- so it is the one item of the six that can be built and
  judged today.

  Routes, none picked. Raise the game count -- honest but slow, and 3300
  games is roughly 25 seconds inside a suite that runs in three. Judge
  on average score margin rather than win count, which carries more
  information per game. Judge these items by targeted position checks
  instead, the way canastaAiHoldsWhileFrozen and canastaFirstRoundSafeThrow
  already do, and let the ladder guard only against a rung INVERTING.
  Or take the reading at face value and treat "Expert is barely stronger
  than Hard" as the defect to fix, which is what the six AI items are
  for anyway.

  The last is probably the real finding: the ladder is not only blunt,
  it is reporting that the top two rungs are nearly the same player.
  Resolved (2026-08-24), owner picking the third route: the ladder
  guards against a rung going BACKWARDS and no more, and what a single
  new judgement does is locked by a hand-built position instead.

  canastaLevelsDiffer()'s top two rungs now call notTheWeakerPlayer(),
  which asks only that the stronger level sit no more than two standard
  deviations below an even split -- sqrt(games) either side of games/2,
  so 105 of 240 for expert v hard and 49 of 120 for hard v medium. The
  two rungs against Easy keep the bare-majority claim, because they win
  by miles and the sample carries it.

  Proved it still catches what it is for, rather than catching nothing,
  by mutation on both call sites. Expert made never to take the pile:
  expert v hard falls to 10/240 at -3241 a game and the check reddens.
  Hard made never to take the pile: hard v medium falls to 6/120 at
  -2841 and reddens, and the untouched strict rung "hard beats easy"
  reddens at 1/24. Restored, and the suite is green at 416 checks with
  all five ctest tests passing.

  Left undone deliberately: CLAUDE.md's Canasta paragraph still
  describes the ladder without this bound. Nothing it says is now false
  -- each rung is still checked against the one below and it still
  catches a rung inverting -- but it under-describes, and adding the
  bound would change what a conformer does and so owes a review-contract
  gate. Same reason GHUB-0079 is deliberately unfixed. The reasoning
  lives in the comment above canastaLevelsDiffer, which is what a
  developer reads when the check stops them.
  **Layman:** The test that decides whether a change to the computer player helped cannot actually tell a small improvement from luck, so it blocks good changes and bad ones alike.
  Kind: investigate.
  Source: in-session-2026-08-24 GHUB-0101 and GHUB-0104 attempts.

## 0.6.0 — released 2026-09-06

- ✅ [GHUB-0178] **The build uses ccache and mold when the machine has them.**
  Both were already installed on this machine and neither was wired in.
  Detected at configure time and skipped silently when absent, so a CI
  runner, a Windows box and a fresh clone configure exactly as before.
  -DGAMESHUB_FAST_BUILD=OFF turns both off.

  Measured 2026-09-04, 12 cores, -j12, interleaved to cancel machine load:

    full build, no accelerators      84.7 s
    full build, mold only            73.5 s
    full build after wiping build/   ~2.1 s   (ccache replaying)
    one file changed, GNU ld          2.42 s
    one file changed, mold            2.08 s

  ccache is the large win, and for a reason peculiar to this project rather
  than a general one: every core and view source is compiled once PER TARGET
  and there are three targets -- 118 objects for about 60 distinct sources.
  Roughly half a full build is the same work done twice, and the repeats are
  cache hits.

  The structural alternative, an OBJECT library per source set so each file
  compiles once, was considered and NOT taken. It would save the same work
  without a cache, but ccache already collapses it, and the refactor touches
  AUTOMOC, the resource embedding and WIN32_EXECUTABLE -- real risk against a
  benefit that only appears on a cold cache. Filed here rather than done.

  Two costs, both accepted rather than unnoticed. CI has neither tool, so a
  local green build and a red runner now differ by toolchain as well as
  platform, and the shipped artifacts are still linked by GNU ld. And the
  peak is one compiler process at about 660 MB, so a high -j on a machine
  short of memory is worth setting by hand; ninja defaults to cores plus two.

  Verified: ctest 9/9 and the ASan/UBSan fuzz job both pass against the
  mold-linked build.
  **Layman:** Rebuilding after a clean went from about a minute and a half to about two seconds.
  Kind: perf.
  Source: user-request-2026-09-04.

- ✅ [GHUB-0127] **Bound the remaining values a saved game supplies.**
  The CRITICAL and HIGH save defects are fixed. This is the MEDIUM
  remainder, each verified against source by its lane. Hearts adopts
  totals and handPoints with no range check, and its restore count is
  aggregate-only, so a seat can come back with an empty hand and the
  timer then loops with no way out but New Game. 2048 bounds a
  restored score only below, so the next merge overflows, and kMaxTile
  admits tiles well past anything reachable. Minesweeper bounds
  elapsed below but not above and narrows it to int, writing a best
  time nothing can beat; Sudoku's sibling bound is also too loose.
  FreeCell's restore never validates the foundations. Klondike and
  Spider check the pack but not the column invariants their own
  canLift and movableRunLength assume.
  Resolved (2026-09-02), all seven, each bound derived rather than
  picked as a round number.

  HEARTS. Scores were adopted with no range check at all: handPoints is
  now 0..26 and a total 0..26 a hand, which is what a hand is worth
  however it falls -- thirteen hearts and the queen, or the same 26
  handed to everyone else on a moon shot. And the card count is checked
  PER SEAT, not only in aggregate: the old sum let one seat come back
  holding nothing while another held twice its share, and a seat with no
  card to play is a turn that never ends. Away from the table every seat
  holds the same number, and the only ones short are those that have
  played into the trick on the table -- so there must be exactly as many
  short seats as cards on it.

  2048. kMaxTile was 1 << 20, four doublings past the 1 << 17 a
  four-by-four board can reach. And the score is bounded ABOVE by what
  the tiles could have earned: a tile of value v is built by merges
  worth v * (log2(v) - 1) altogether, so summing that over the board is
  a true upper bound. Derived from the position being restored, and it
  over-counts a spawned 4, which keeps it an upper bound rather than an
  exact one.

  MINESWEEPER and SUDOKU. Both clocks are bounded at a hundred hours.
  Minesweeper had no upper bound at all; Sudoku had one at a HUNDRED
  YEARS, which is too loose to matter -- that many milliseconds still
  divides to more seconds than an int holds, and elapsedMs() is narrowed
  to int before it is shown or offered to Scores::recordLow. A negative
  best time is one nothing can ever beat.

  FREECELL. Foundations are an Ace upward in one suit with no gaps.
  Nothing checked them, so a King could stand alone on one and the game
  would go on accepting cards by rank against a pile the rules could
  never have built.

  KLONDIKE and SPIDER. Once a column turns face up it stays face up --
  canLift() says so in as many words and movableRunLength() assumes the
  same, and neither checked it. Klondike also checks the stock is face
  down and the waste face up, which every hit test and every draw
  assumes.

  Eight checks in the selftest, against the core restore() functions
  directly rather than through a forged blob: no byte offsets to go
  stale, and each check names the invariant it is about. The ASan/UBSan
  saved-game fuzz passes.
  **Layman:** A hand-edited save file can still put silly numbers into a few games.
  Kind: security.
  Source: review-code sweep 2026-08-31.

- ✅ [GHUB-0128] **Close the release pipeline's remaining supply-chain gaps.**
  The unpinned linuxdeploy fetch and the writable smoke-test mount are
  fixed. Still open: neither release build job runs ctest and ci.yml
  cannot trigger on a tag, so a release can publish from a commit whose
  suite never ran on either OS. The changelog check proves the heading
  exists, not that the notes are non-empty. wintest-ci.sh drives a
  recursive remote delete from an unvalidated WINTEST_DIR. And
  local-ci.sh keys STEP_RULES on a step's free-text name, so renaming a
  step in ci.yml silently promotes it from guarded to executed -- which
  would run apt-get from inside a pre-push hook.
  Resolved (2026-09-02), all four.

  local-ci.sh fails CLOSED on a body that provisions. STEP_RULES is
  keyed on a step's free-text NAME, so renaming a step in ci.yml dropped
  its rule silently and promoted it from guarded to EXECUTED -- and the
  step this matters for installs packages, so a rename would run `sudo
  apt-get` from inside a pre-push hook. The guard reads the BODY, which
  a rename cannot change. Proven by renaming that step in ci.yml: the
  run refuses, names the likely cause and the remedy, and fails; ci.yml
  restored afterwards.

  wintest-ci.sh validates WINTEST_DIR before the remote prep does a
  recursive delete inside it. Unset was always safe; a mistyped value
  was not checked at all, and a drive root would have taken the whole
  disk. The pattern insists on a drive letter plus at least one
  directory and refuses quotes and shell metacharacters, which would
  otherwise close the PowerShell string it is pasted into. Both
  refusals tested, and the default still accepted.

  Both release build jobs run ctest on the very commit being packaged.
  ci.yml triggers on pushes to master and on pull requests and CANNOT
  trigger on a tag, so a tag placed on any other commit published
  binaries whose tests had never run on either platform. cmake --build
  already builds both test binaries there, so this costs only the run.
  Chosen over adding a tag trigger to ci.yml because it tests the exact
  tree being packaged rather than a commit that merely shares its sha.

  The changelog check requires the section to SAY something. The heading
  alone was the whole test, so closing [Unreleased] with nothing under
  it published a release with blank notes -- the forgotten step the
  check exists to catch, one line further on. Verified against a
  synthetic empty section and against the real 0.5.0 one.

  actionlint and zizmor clean; yamllint clean under the project's own
  settings, which local-ci.sh passes it (max 100, truthy off) rather
  than the bare defaults.
  **Layman:** A few smaller risks in the machinery that publishes the downloads.
  Kind: security.
  Source: review-code sweep 2026-08-31.

- ✅ [GHUB-0067] **A saved game survives a clean exit and nothing else, and two copies of the app quietly overwrite each other.**
  Two halves of one question: when is progress actually written to disk?

  **Only on the way out.** `rememberPage()` stores the current page's game when
  you leave it, and `closeEvent()` stores every game that was opened. Both are
  clean-exit paths. A crash, an out-of-memory kill, a power cut or a `pkill` while
  you are sitting in a game loses that game entirely — every other game was
  banked when you left it, so the exposure is exactly the one you were playing,
  which is also the only one you cared about. `pkill` is not hypothetical here:
  CLAUDE.md documents killing the app that way as routine, with a warning about
  the pattern rather than about the lost state.

  Saving after each completed move is the obvious answer and is probably cheap for
  every game but Canasta, which serialises its whole engine. If a timer is used
  instead, it belongs to the active page only and must stop on `deactivate()` —
  GHUB-0046 is about exactly the timer that does not.

  **And two copies fight.** Nothing stops the app running twice — a second click
  on the panel launcher, or `gameshub --game spider` while the hub is already
  open, which is a documented and encouraged way to start. Both processes write
  the same `QSettings`, so the second to exit overwrites the first's saves,
  geometry and best scores with its own older view of them. Silently, and with no
  way to tell afterwards.

  The donate counter has the same shape and is worth checking while in there:
  `donate/launches` is read and written per process, so two instances count
  against each other.

  finbreak solved this with a single-instance guard (FIBR-0189) and hit a real
  trap doing it, which is worth reading before writing one here: its guard held a
  socket that the update relaunch had to release explicitly, or the replacement
  process saw a live owner and quietly exited. GHUB-0043 introduces exactly that
  relaunch. The two items should be built with each other in mind rather than in
  either order by accident.
  Resolved (2026-09-03). One mechanism answers both halves, and no
  single-instance guard was built. The open game and its window geometry are
  banked on a one-second tick in HubWindow, started when a game page opens
  and stopped when the tile grid comes back or the window closes.

  That bounds a crash, a kill or a power cut to a second of play, and it
  retires the two-copies problem for saved state: neither process is sitting
  on a stale whole-file picture to dump at exit, so the most recent move
  wins rather than the last exit. No socket, so nothing to release, and
  nothing to build in step with GHUB-0043's relaunch.

  The item's worry about Canasta being too dear to serialise per move does
  not survive measurement: Canasta is the dearest at 0.008 ms and 953 bytes,
  and every other saving game is under that. writeIfChanged skips an
  unchanged value, so a quiet tick costs a comparison and no write; a failed
  write clears that cache, or a store that becomes writable again would
  never be caught up.

  The tick only ever writes, never clears -- a game can be momentarily empty
  mid-play, and clearing there would discard a live position. Only the exit
  paths clear.

  Two things the item claims that turned out not to hold. Best scores were
  never at risk: scores.cpp writes and syncs on every change already. And
  the donate counter's race is real but negligible -- two launches within
  microseconds of each other advance donate/launches by one instead of two,
  on a counter that prompts every 150 launches. Not fixed, and not filed.

  Not done, deliberately: nothing stops two windows being open. That is a
  convenience question once saves are write-through, not a data one, and
  gameshub --game spider alongside the hub is a documented way to start.
  Filed separately as GHUB-0174.

  aGameIsBankedWhileItIsBeingPlayed in the UI test opens Sudoku, waits past
  the interval with nothing closed and nothing left, and reads the key back
  from a fresh QSettings: 0 bytes without the tick, 424 with it. It also
  asserts the timer runs on a game page and stops on the tile grid.
  **Layman:** If the app crashes, the game you were in is lost — and opening it twice means whichever copy you close last wipes the other's saves.
  Kind: fix.
  Source: in-session-2026-08-20.

- ✅ [GHUB-0135] **The per-page window size ratchets up and cannot come back down.**
  Every view calls setMinimumSize(minimumSizeHint()), and
  QStackedLayout takes the largest minimum over every page it has
  BUILT. So once Canasta exists the window cannot go below its width
  on any page: applyPageGeometry restores the stored size, Qt clamps
  it up, and the next rememberPage writes the clamped value over the
  stored one. Permanent, and dependent on which games were opened
  that session. Making the hidden page's size policy Ignored is the
  likely fix.
  Resolved (2026-09-02): HubWindow::onlyTheOpenPageSetsTheFloor(),
  called on every page change before applyPageGeometry.

  The suggested fix -- an Ignored size policy on the hidden pages --
  is half of it, and half moves nothing. Qt works a page's
  contribution out from BOTH its policy and its explicit minimum:
  Ignored drops the minimumSizeHint from the sum, and the explicit
  minimum every view sets with setMinimumSize(minimumSizeHint()) is
  then written straight back over the top. Measured with the policy
  half alone and the figures did not budge; both halves together fix
  it. The page's own policy is remembered rather than assumed,
  because the tile grid is a QScrollArea and does not carry a plain
  widget's default.

  The floor is handed back from the page's own minimumSizeHint(), the
  same expression the views use on themselves, so a game whose hint
  moves gets its current answer rather than a stale copy. Lowering the
  floors is followed by the layout walk CanastaView::applyLegibility
  already makes, for the reason CLAUDE.md gives: the chain through the
  QStackedWidget is recalculated lazily, so the resize that follows
  would otherwise be clamped back up by the stale figure.

  Measured: Chess asks 360x444 alone, 720x644 once Canasta has been
  opened, and 360x444 again afterwards. Two checks in uitest print the
  figures and assert the relationship, not the numbers -- those are
  properties of this machine's fonts. Proven red. Windows leg run,
  4/4, with no FAIL line in LastTest.log.
  **Layman:** Once you have opened Canasta, no other game's window can be made as small again -- and it is remembered that way.
  Kind: fix.
  Source: review-code sweep 2026-08-31.

- ✅ [GHUB-0136] **--shot and --legible write to the player's stored settings.**
  takeShot's own comment says answering a question about the app
  should not change what the player chose. But openGameNamed reaches
  rememberPage with m_geometryReady already true, so even a REFUSED
  shot has written window/geometry/menu; and --legible goes through
  Legibility::setEnabled, which persists, so a crash between the two
  writes leaves large play on for good. An ephemeral flag on
  HubWindow and a non-persisting setter would remove the reason
  CLAUDE.md's shot recipe needs XDG_CONFIG_HOME.
  Resolved (2026-09-02): HubWindow::setRemembering(false), set before
  the game is opened, and Legibility::setEnabledForSession(), which
  broadcasts without storing. Measured with a scratch XDG_CONFIG_HOME,
  fix reverted: a successful shot wrote BOTH display/legibility and
  window/geometry\menu; with the fix, a successful shot, a shot
  refused for a bad --size and a shot refused for an unknown game all
  leave the store empty.

  One correction to the finding. The refused shot that writes is the
  one refused AFTER the game opened -- a bad --size. An unknown game
  makes openGameNamed return false without ever reaching openGame, so
  rememberPage is not called and nothing is written. Both were run
  both ways.

  Six checks in uitest rather than a settings-file check, because
  QSettings has no file on Windows. Each absence is paired with the
  positive case -- the ordinary setter still stores, an ordinary hub
  still remembers -- so neither can pass by the mechanism never
  running.
  **Layman:** Taking a screenshot changes what the app remembers, which is why the recipe needs a scratch settings directory.
  Kind: fix.
  Source: review-code sweep 2026-08-31.

- ✅ [GHUB-0137] **Decide what hasPendingAnimation() is for, or drop the claim.**
  Declared on GameView, overridden once by Canasta, asserted by
  tests, and described in CLAUDE.md as how a game says it is holding
  state a settings change would consume -- with no product caller.
  Three lanes found it independently. The hazard it names is now
  guarded for background pages by the applyLegibility isVisible fix,
  and is deliberate for the visible one. So either the hub consults
  it before storeSave/rememberPage, or it and the CLAUDE.md claim go.
  Not a call to make from a review.
  Resolved (2026-09-02). Owner deferred the call and said "I do like
  animations", which is what decided it.

  Neither of the two options offered. It is NOT wired to a product
  caller, and it is NOT deleted. It has six consumers already -- they
  are all in the TEST HARNESS, which is not the same as none, and the
  finding said "no PRODUCT caller" rather than "no caller".

  The load-bearing one is the every-game legibility block: it cannot
  compare two renders of a game that is still dealing, and it cannot
  ask the pixels either, because a staggered deal has lulls where every
  remaining card is only counting down its delay and two matching
  frames mean nothing. CLAUDE.md records that mistake reddening both CI
  legs. hasPendingAnimation() is the only honest answer to "has it
  finished yet", and settle() is built on it.

  Wiring it to the app was considered and rejected on merit. The one
  place that would consult it is applyLegibility on the visible page,
  and Canasta clears its flights there deliberately -- a card in the
  air carries a destination captured when it left, so it would land
  where that destination used to be. Deferring the switch until the
  deal settled would leave it looking unresponsive for about a second,
  which is a worse trade for the reader the switch exists for. Waiting
  before storeSave was also rejected: the engine is already updated
  when a flight launches, so a save taken mid-flight is correct, and
  the wait would buy nothing.

  The CLAUDE.md paragraph needed no correction -- re-read, it is framed
  around the testing hazard throughout and never claims the app
  consults it. What was missing was any statement of the ABSENCE, which
  is why a lane read it as dead machinery. gameview.h now says outright
  that the consumer is the harness, that the app deliberately does not
  wait, and why.
  **Layman:** A safety mechanism the notes describe has nothing in the app that asks it.
  Kind: investigate.
  Source: review-code sweep 2026-08-31.

- ✅ [GHUB-0155] **Scores::clear() wipes the whole settings store, not the scores.**
  scores.cpp: Scores::clear() is QSettings::clear() on the
  default-constructed, whole-application scope. It destroys
  display/legibility, audio/muted, donate/ask, donate/launches, every
  window/geometry/<page>, every saved/<game> and canasta/house/* --
  not the scores its class name and header promise. It has zero product
  callers today, which is the only reason it has not lost anyone's
  saved games; GHUB-0068 explicitly anticipates a reset-everything
  button in a Preferences dialog, and this is the method whose name
  someone will reach for. Remove the score keys it owns, and leave
  whole-store wiping to a method named for that.
  Resolved (2026-09-02): clear() removes score keys only, matched by
  shape rather than by a list -- a leaf beginning best_, or the leaf
  wins, which is how chess and draughts spell theirs. A list here
  would be a second copy, since the keys are declared partly in
  scores.h and partly as constants inside the views, and the game it
  missed would keep its record through a reset with nothing to say so.
  The header now states what the method does and does not touch.
  Locked in uitest: a saved game, a remembered window size and a house
  rule all stand through a clear, and both spellings of a score go.
  Proven red against the old whole-store wipe.
  **Layman:** The method named for clearing scores actually erases everything the app remembers, including saved games.
  Kind: fix.
  Source: review-code sweep 2026-08-31.

- ✅ [GHUB-0156] **The hub's stored settings are written unchecked, and a stored read can silently return zero.**
  hubwindow.cpp consults QSettings::status() nowhere and never syncs on
  the close path, so a full disk or a read-only ~/.config loses every
  saved game and remembered size in silence -- against the README's
  promise that closing mid-game brings it back. scores.cpp reads with
  QVariant::toInt(), which returns 0 rather than the fallback on a
  non-numeric stored value: for the recordLow games (Minesweeper and
  Sudoku times, Spider and FreeCell moves, the Hearts total) that
  leaves best() at 0 and recordLow then refuses every future result
  forever. Use the ok-flag overload and treat a bad read as absent.
  Also: restoreGeometry's return is dropped, so a corrupt geometry key
  skips the 880x680 fallback and the window gets no sizing at all.
  Resolved (2026-09-02): all three parts. has() and best() use the
  ok-flag overload, so a stored value that is not a number reads as no
  record rather than as zero -- which for the recordLow games was a
  score nobody could beat, locking the record for good. Writes go
  through checkSettingsWritable(), which syncs and reads status(), and
  says once in the status bar that games and window sizes will not be
  remembered; it is said there rather than on the close path, where
  the window is going away and there is nowhere left to say it.
  applyPageGeometry honours restoreGeometry's return, so an unreadable
  blob still reaches the 880x680 fallback instead of leaving the
  window unsized. Four checks in uitest cover the corrupt best, proven
  red.
  **Layman:** If the app cannot write its settings it says nothing, and a damaged best score can lock you out of ever beating it.
  Kind: fix.
  Source: review-code sweep 2026-08-31.

- ✅ [GHUB-0157] **The legibility toolbar button does not follow the switch it sets.**
  hubwindow.cpp connects the action's toggled signal to
  Legibility::setEnabled, and nothing connects Legibility::changed back
  to the action. Under --shot --legible the photograph shows the
  toolbar reading "Normal", unchecked, with large play plainly on --
  visible in this sweep's own screenshots. One connect fixes it, and
  setEnabled is already a no-op when unchanged so there is no loop.
  Resolved (2026-09-02): one connect from Legibility::changed to
  QAction::setChecked. setEnabled() is a no-op when unchanged so it
  cannot loop, and setChecked() emits toggled only on a real change,
  which carries the label across as well. Two checks in uitest, proven
  red.
  **Layman:** Turn large play on any other way and the toolbar still says Normal.
  Kind: fix.
  Source: review-code sweep 2026-08-31.

- ✅ [GHUB-0158] **--help and a mistyped flag open a message box on Windows instead of exiting.**
  main.cpp routes --version around QCommandLineParser via an argv scan
  for exactly this reason -- qt_add_executable sets WIN32_EXECUTABLE, so
  showVersion() puts its output in a message box. --help and every
  parser ERROR still go through process(), which uses the same
  mechanism: gameshub.exe --gaem spider opens a modal dialog and hangs
  where it should exit 1. Use parser.parse() plus explicit errorText()
  handling. Same family: parseSize has no upper bound, so --size
  999999x999999 attempts an enormous pixmap; and geometryKey/saveKey
  are built from the registered display name, so renaming a tile
  orphans its save, its geometry and its scores with no migration.
  Resolved (2026-09-02): all three parts.

  parse() replaces process(), with errorText() to stderr and exit 1,
  and helpText() printed to stdout. Verified by running the binary:
  --help prints and exits 0, --gaem spider prints "Unknown option
  'gaem'" and exits 1, neither hangs. No --version branch was added --
  the argv scan at the top of main() answers it before Qt exists, so
  one there could never be reached; the option stays registered so it
  appears in the help.

  parseSize now bounds each side at 8192 as well as requiring it
  positive; --size 999999x999999 is refused with the bound named
  instead of asking for a four-terabyte pixmap.

  The display-name coupling is recorded as a comment at geometryKey
  and saveKey rather than rebuilt. Nothing renames a game today, a
  stable id per game is the fix if anything ever needs to, and the
  value now is that the next person renaming one reads why they
  should not. Called out here rather than left implied.
  **Layman:** On Windows a typo in a command-line option pops a dialog and hangs rather than printing an error.
  Kind: fix.
  Source: review-code sweep 2026-08-31.

- ✅ [GHUB-0184] **Canasta's toolbar is dense enough to push the legibility switch out of reach.**
  Measured with --shot at three widths. At 1920 the whole toolbar fits with
  room to spare. At 1400 the legibility switch is pushed into the overflow
  chevron. At 900 -- Canasta's own minimum -- most of the toolbar is in
  there.

  Two buttons were added on 2026-09-06, Rules in force (GHUB-0019) and Undo
  (GHUB-0018), and they are what moved the 1400 case. Neither is the cause:
  Canasta carries eighteen actions, of which the four "Play to N" buttons
  alone take about a third of the width.

  Why it matters more than ordinary crowding: the switch is app-wide, it is
  the control this project exists to serve, and hiding it behind a chevron
  is the one place a toolbar should not economise. It is still REACHABLE, so
  this is not a defect -- which is why it is filed rather than fixed inside
  GHUB-0018, where it would have been scope creep.

  The obvious fix is to stop spending four buttons on the target score --
  one "Play to ..." button opening a small menu -- which would pay for both
  new buttons and more. Not attempted here; it is a change to a control the
  owner uses and should be his call.
  Resolved (2026-09-06): the two app-wide switches now LEAD the toolbar
  and a game's actions are appended after them. A QToolBar moves its
  LAST actions into the overflow chevron, so right-aligning the switches
  behind an expanding spacer was what made them first out. Fixed by
  ordering rather than by the "Play to ..." menu the item proposed --
  owner's call, taken 2026-09-06: the menu changes a control he uses
  every game, the reorder does not. Measured with --shot at 1400x760,
  seed 5: the legibility switch is visible third from left, and the two
  actions now behind the chevron are Canasta's own last two, Expert
  partner and Hints -- both preference toggles rather than per-turn
  controls. At 1920 nothing overflows. The expanding spacer was removed
  with the reorder: its job was to push the switches right, and once
  they lead the bar its only remaining effect was to be evicted itself,
  giving a chevron that opened onto an invisible widget. GHUB-0017
  section 4.3 stated the old mechanism and was amended with it.
  **Layman:** On a narrower window the large-play button hides behind a small arrow, which is the one button that should never be hard to find.
  Kind: ux.
  Source: in-session-2026-09-06, measured while closing GHUB-0018.

- ✅ [GHUB-0151] **The card's corner index can clip, and it is all that is left at small sizes.**
  cardart.cpp: paintFace draws the corner index into a box 0.24 of the
  card's width, and drawText(rect, flags, text) CLIPS. Two digits at
  the index font need roughly 0.25 to 0.27 of the width, so "10" is
  tight on a normal face -- and on a font-less offscreen environment,
  where digits measure the full em box, it is about 0.45 and clips to
  roughly half. Below kFaceMinWidth paintFace returns early and the
  corner index is the ENTIRE card, which is where it matters most.
  Qt::TextDontClip on both drawText calls is the fix the project
  already uses for this class in Sudoku's pencil marks; with
  AlignLeft|AlignTop the origin does not move.
  Resolved (2026-09-02): Qt::TextDontClip on both corner-index
  drawText calls, which is the fix this project already uses for the
  same class in Sudoku's pencil marks. With AlignLeft|AlignTop the
  origin does not move, so nothing else about the face changes.

  No test, and that is deliberate rather than an omission. Any check
  would have to measure ink against a box, and ink is a property of the
  platform's font -- exactly what CLAUDE.md's rule was written for after
  three red Windows runs: a test may ASSERT what the code does and must
  only REPORT what the platform provides. The change is one documented
  flag on a call whose clipping behaviour Qt specifies, following a
  precedent already in the tree.
  **Layman:** The number in a card's corner can be cut off, exactly where it is the only thing identifying the card.
  Kind: fix.
  Source: review-code sweep 2026-08-31.

- ✅ [GHUB-0144] **README denies two things the app already does.**
  It lists Sudoku among the games that do not resume, and Sudoku has
  saved and restored since GHUB-0009 -- so the count above that list
  is wrong by one too. It also says the other twelve games ignore the
  legibility switch, which GHUB-0071 closed for all fourteen. Both are
  the document's side, not the code's.
  Resolved (2026-09-02): and the count was wrong by TWO, not one.
  Twelve games implement saveState/restoreState, not ten -- the list
  omitted Hearts as well as Sudoku, and Hearts has had a save with its
  own pack-and-trick-count check for some time. Verified by reading
  the overrides rather than the prose.

  Both passages are now written by EXCEPTION rather than by count --
  "almost every game", "the two that do not are Snake and Pinball" --
  so adding a fifteenth game cannot silently make them wrong again,
  which is how this one went stale.

  The legibility paragraph now says every game answers the switch and
  names the three that answer in a shape other than a caption: Canasta
  by its window size, Sudoku by its pencil marks, Pinball by growing
  the backglass.
  **Layman:** The README says some features are missing that shipped a while ago.
  Kind: doc-fix.
  Source: review-code sweep 2026-08-31.

- ✅ [GHUB-0145] **Correct the stale claims a lane read past in CLAUDE.md and the specs.**
  The measured card floors and the pinned linuxdeploy fetch were
  corrected as part of the audit. Left: CLAUDE.md still says the chess
  engine searches on the GUI thread, which GHUB-0047 moved to a
  worker, and it is the stated justification for the node budgets, so
  anyone tuning planFor reads a constraint that no longer exists.
  GHUB-0025 says one matrix job where ci.yml has two, and its section
  4.6 Windows snippet omits the -NoNewWindow and MainWindowHandle
  checks its own prose requires -- an implementer copying that block
  would re-ship the failure loop 6 was run to catch.
  Resolved (2026-09-04): all three closed in ef8b7d2, plus one the item did
  not name.

  The GUI-thread claim was in TWO places, not one. chessai.cpp's own comment
  beside planFor carried the same sentence, and that is the copy a tuner
  reads first -- so fixing CLAUDE.md alone would have left the misleading
  constraint exactly where it does most harm. Worth remembering as a shape:
  this item exists because a claim went stale, and a claim stated twice goes
  stale twice.

  GHUB-0025 never mentioned the sanitizer job at all, so "one matrix job" was
  incomplete rather than merely wrong. It now names both job definitions, why
  the fuzz is separate, and that a plain local run is green against the Linux
  build alone.

  Verification: spec_lint over the spec returns nothing with
  sections_checked true, and doc_integrity nothing over both files. Note
  spec_lint's surfaces_checked came back FALSE -- it resolves a test surface
  only from a tests/features/<name>/ directory, which this project does not
  use, so that part of its answer is silent rather than passing.

  Not done, deliberately: no sweep for OTHER stale claims. The item named
  three, and a general audit of CLAUDE.md against the code is review-ledger's
  job rather than a tail on this one.
  **Layman:** A few notes describe how things used to work.
  Kind: doc-fix.
  Source: review-code sweep 2026-08-31.

- ✅ [GHUB-0162] **Sundry small defects in the shared code and the tooling, kept so they are not lost.**
  CARDS: the face cache is bounded at 160 ENTRIES rather than bytes
  (~40MB full, ~160MB at devicePixelRatio 2); its key is computed from
  the padded size, so two distinct card sizes can collide; the pixmap
  caches are function-local statics destroyed after QGuiApplication;
  cardflight's faceUp field is honoured by no consumer -- all three
  users draw face-up unconditionally; makeDeck guards a negative joker
  count and not a negative deck count.
  SOUND: QSoundEffect::status() is never read, so a missing WAV and the
  empty-.qrc catastrophe are both silent at runtime; the offscreen probe
  is an exact string match and misses offscreen:enable_fonts.
  DONATE: a --game launch with an unknown name suppresses the prompt
  though no game opened; QDesktopServices::openUrl has no scheme check
  (the URL is generated from FUNDING.yml, so low risk).
  PYTHON: legibility-check.py's grep -v kFaceMinWidth drops WHOLE lines,
  the shape the file rejects by name three lines above; its QColor regex
  matches only the call form while the rest of the tree brace-
  initialises, which is how it shipped a plausible wrong number once
  already; it hardcodes the ternary polarity it claims to read from
  source, so an inverted inkFor would go undetected; its tile list is
  never checked against the case labels; scorepad-check.py never checks
  its matched band count against the array length; make_sounds.py writes
  a structurally valid WAV for a silent recipe.
  Resolved (2026-09-04): all fifteen closed in e644ea8. Every one was
  real; none was dismissed.

  One correction worth keeping, because a later session will re-derive it.
  The card-cache finding reads as though the padded size is inherently
  ambiguous. It is not -- in exact arithmetic the padded map is injective,
  and there are no collisions at any ratio. The collision is floating point:
  the padded pixel count is a std::ceil, and a product landing a fraction
  above a whole number rounds up. So the defect is real and the stated cause
  is not. Keying on the snapped CARD size removes the rounding from the path
  entirely.

  Locked: the cache-key fix has a new check inside
  cardArtKeyDecidesThePicture, proven red against the old key. The other
  fourteen did not get one. Nine are unreachable from a test as things
  stand -- the two cache bounds and the post-routine are memory and
  lifetime rather than pixels, the sound and donate fixes need an audio
  device, a real desktop or a browser, and the tooling fixes were verified
  by inverting the source they read rather than by a committed test. That
  is a deliberate stopping point, not an omission overlooked: see
  GHUB-0140 for the standing list.

  Not done, and out of scope: __pycache__ is absent from .gitignore, which
  an importlib probe of the check scripts leaves behind. Noticed while
  working here; orthogonal to this item.
  **Layman:** The last of the small findings, written down rather than forgotten.
  Kind: doc-fix.
  Source: review-code sweep 2026-08-31.

- ✅ [GHUB-0181] **The 1.0 bar now has two answers: the standard says six items, the owner has named four more.**
  `docs/standards/versioning-overrides.md` § 2 states the bar as an identity
  rather than a floor: "The release that ships the last of the six items below
  IS `1.0.0`", listing GHUB-0067, 0075, 0054, 0050, 0031 and 0053. Two of those
  have shipped.

  On 2026-09-04 the owner chose GHUB-0019, 0020, 0018 and 0070 as wanted before
  1.0. Those four are now 📋 with his decision recorded on each, and they are
  NOT in § 2's table.

  So a maintainer asking "can we cut 1.0.0?" gets two answers. That is the exact
  failure § 2 was rewritten to remove -- its own loop log records all three cold
  lanes finding that the bar was stated twice and that with some items shipped
  one maintainer would cut 1.0.0 and another refuse.

  Deliberately NOT resolved by the session that filed it, because both readings
  are defensible and the choice is the owner's:

    - The four are 1.0 CONDITIONS, and § 2's table grows to ten. This changes
      the bar, so it re-arms that document's gate (it converged 2026-08-20).
    - The four are work he wants done in the 0.x series but not conditions, so
      § 2 stands and this item closes by saying so in one line.

  The second is cheaper and is the likelier intent -- the question asked was
  "which do you want before 1.0", not "which gate 1.0" -- but guessing is what
  put two answers on disk in the first place.
  Resolved (2026-09-06): the owner took the second reading. GHUB-0019,
  0020, 0018 and 0070 are work wanted during 0.x and are NOT 1.0
  conditions, so versioning-overrides.md section 2's six-item table
  stands as the bar and its gate is not re-armed.

  No document edit was needed, which is the cheapest answer available
  and was missed when this was filed. Section 2 already settles it in
  its own words: "The table is the condition ... and a prose bar
  alongside it would be a second condition that disagrees." An item
  marked "wanted before 1.0" on the roadmap is therefore not an
  addition to that table unless it is IN the table.

  The three still open carry the same clarification in their own notes,
  because "Wanted before 1.0. Owner's call" is the phrase that read as
  a condition and it is on the items rather than in the standard.
  **Layman:** Two places now say what has to be finished before version 1.0, and they do not agree.
  Kind: doc.
  Source: owner decision 2026-09-04, against docs/standards/versioning-overrides.md section 2.

- ✅ [GHUB-0070] **Nothing in the app has a name a screen reader could read — recorded, with an honest doubt about whether it is wanted.**
  There is not one `setAccessibleName`, `setAccessibleDescription` or
  `QAccessible` anywhere in `src/`. Qt gives standard widgets — the toolbar, the
  menu, the tile buttons — some default accessibility, but every game is a
  custom-painted `QWidget` that draws itself and exposes nothing. To assistive
  software the play area is an empty rectangle.

  **Filed as considered rather than planned, and the honest reason is that it may
  not be the right work.** The owner is partially sighted and reads the screen;
  every accessibility decision in this project so far — card size, pip patterns,
  named discards, pacing — has been about making the picture readable, which is a
  different axis from making it audible. Building a screen-reader surface nobody
  here uses would be effort spent away from GHUB-0017's twelve outstanding
  legibility passes, which are known to matter.

  What argues the other way is that the app is now published to strangers, with
  OBS and Flathub queued, and some of these games are genuinely playable without
  sight: Chess, Draughts, Reversi, Sudoku and 2048 are all grid games with a small
  vocabulary of announcements. Card games mostly are not. So the honest scope is
  never "make the collection accessible" but "five grid games could announce their
  state," which is a much smaller and more truthful proposition.

  The cheap part is worth doing whatever is decided about the rest: naming the
  toolbar actions and the fourteen tiles costs almost nothing and makes the hub
  navigable even if no game ever is. Do that much; leave the rest until somebody
  asks.
  Wanted before 1.0. Owner's call, 2026-09-04.

  SCOPE IS NOT SETTLED and should be before anyone starts. This item argues
  against itself on purpose: it says the honest scope is never "make the
  collection accessible" but at most "five grid games could announce their
  state", and that the cheap part -- naming the toolbar actions and the
  fourteen tiles -- is worth doing whatever is decided about the rest.

  The session recommended that cheap half only, and the owner selected the
  item without narrowing it. Treat the half as the floor rather than the
  agreed ceiling, and ask before building a screen-reader surface for the
  games themselves.
  Clarified (2026-09-06, GHUB-0181): "wanted before 1.0" above means
  wanted during 0.x. It is NOT a 1.0 condition -- versioning-overrides.md
  section 2's table is the whole bar and this item is not in it.
  Resolved (2026-09-06): the floor is delivered and the owner chose to
  stop there. The games half is GHUB-0183.

  Scope settled as this item asked. Owner's call, 2026-09-06, on the
  three options put to him: the hub is now navigable, the games are not,
  and the reasoning is this item's own -- it is a surface nobody here
  uses, and the effort competes with legibility work known to matter.

  What the floor turned out to be: the opening claim that there is not
  one setAccessibleName anywhere in src/ went stale on 2026-09-02, when
  GHUB-0132 named the fourteen tiles. What remained was the three
  decorated hub actions -- Back, Sound and Large play carry an arrow or
  an emoji plus the switch's current STATE, which is the right label to
  look at and the wrong words to hear, since a listener already gets the
  state from the checked state.

  Named on the WIDGET rather than the action: QAction carries no
  accessible-name API, and a tool button falls back to the action's text.

  theHubHasNamesToReadOut locks it, and also asserts the tiles so
  GHUB-0132's work cannot be undone silently. Its first version was
  VACUOUS -- it sniffed labels for the emoji, and a QStringLiteral of the
  UTF-8 bytes builds four UTF-16 units rather than the emoji, so it
  asserted over an empty set and passed with a button left unnamed. It
  now looks the three up by object name; proved red.
  **Layman:** Screen-reader software would find the games completely blank; whether that matters here is a real question, not an assumption.
  Kind: accessibility.
  Source: in-session-2026-08-20.

- ✅ [GHUB-0132] **Give the tiles an accessible name, and the board games a keyboard.**
  GameTile paints its own miniature and never calls setText, and
  setAccessibleName appears nowhere in src/ -- so QAccessibleButton
  has no name to report for any of the fourteen tiles on the page
  every player lands on first. Separately, Chess, Reversi, Draughts,
  Minesweeper, Canasta, Klondike, Spider, FreeCell and Pyramid have no
  keyPressEvent and no focus policy: Canasta's Space and Return
  shortcuts are gated on a selection only a mouse can make, so they
  cannot be reached at all.
  Resolved (2026-09-02) for the tiles; the keyboard half is split out
  as GHUB-0168 and is NOT done.

  Shipped: every tile carries setAccessibleName (the game's registered
  name) and setAccessibleDescription (its blurb), plus a tooltip, which
  costs nothing and helps a sighted reader once the grid scrolls. Two
  checks in uitest compare the names against the registry rather than
  counting them, so a tile named after the wrong game fails too. Proven
  red.

  Split rather than done, and why: keyboard play is a feature with real
  design choices in it -- what the cursor looks like, whether it answers
  the legibility switch, whether the card games get the same model --
  and those are the owner's to make. GHUB-0168 carries it, correctly
  scoped at TEN games rather than the nine listed here: Hearts has no
  keyPressEvent and no focus policy either. Measured across every view;
  only Pinball, Snake, Sudoku and 2048 have both.
  **Layman:** Screen readers see fourteen unnamed buttons, and several games can only be played with a mouse.
  Kind: accessibility.
  Source: review-code sweep 2026-08-31.

- ✅ [GHUB-0133] **Reversi's legal-move hints ignore the legibility switch.**
  draughtsview.cpp raises its hint alpha under the switch and says
  why: 60 is a hint you can look past, which is the wrong thing to be
  for the player the switch is for. Reversi's is a flat alpha 70 at
  radius cell*0.12 -- fainter than the value that reasoning rejected --
  and the hints are its primary play affordance. Its pass notice is
  also overwritten after 320ms, and a pass is the one event that
  leaves the board looking unchanged.
  Resolved (2026-09-02): the dots answer the switch -- alpha 70 to 190,
  radius 0.12 to 0.18 of a cell -- and the pass notice is now held in
  m_passNotice and carried in front of the following status line until
  a disc is actually placed, instead of being replaced 320ms later by
  the next turn's message.

  The measurement says something worse than the finding did. Isolating
  the dots by differencing the board with hints on and off, at one
  geometry: 772 pixels normal against 496 large BEFORE the fix. So
  turning large play on made Reversi's only affordance SMALLER, because
  the caption band comes off the height the board is laid out in and
  the dot is a fraction of a cell. After the fix, 772 against 1104.

  The first version of that check compared the two switch states
  directly and PASSED with the fix reverted -- the band moves the board,
  so every pixel differs whether or not the dots did. It was rewritten
  rather than trusted. The counts are printed and only the relationship
  is asserted, since the band depends on the platform's font.
  **Layman:** The dots showing where you can play stay faint when large play is on.
  Kind: fix.
  Source: review-code sweep 2026-08-31.

- ✅ [GHUB-0134] **The donate dialog shrinks its own text on a pixel-sized font.**
  QFont::pointSizeF() returns -1 when the size was set in pixels, and
  donatedialog.cpp adds to it. The legibility branch then produces a
  2.0pt dialog font and the heading an unconditional 3.0pt one. The
  same dialog dims its URL label with QPalette::Dark, a 3D-shadow role
  with no guaranteed contrast against the window, on the one address
  the partially sighted owner is asked to read.
  Resolved (2026-09-02): a growByPoints() helper grows whichever unit
  the font actually carries. QFont holds either a point size or a pixel
  size and answers -1 for the other, so the old arithmetic produced a
  2.0pt dialog and a 3.0pt heading on a pixel-sized font -- the heading
  unconditionally, so that half was wrong for every such reader rather
  than only in the large branch.

  The URL is no longer dimmed at all. It was painted in QPalette::Dark,
  a 3D-shadow role with no guaranteed contrast against the window, on
  the one address a partially sighted reader is asked to read; the
  button above it already carries the hierarchy that was for.

  Three checks in uitest, driven with the application font set in
  pixels and comparing in whichever unit the font carries -- so they
  assert what the code does and borrow nothing from the platform's font
  metrics. Two proven red; the third correctly does not fire with the
  bug present, because the non-large path never reached the broken
  arithmetic, and it is kept as the guard for that path.
  **Layman:** On some systems the Support dialog would come up microscopic, worst of all in the large-text branch.
  Kind: fix.
  Source: review-code sweep 2026-08-31.

- ✅ [GHUB-0147] **The Hearts caption can still sit over the card you played.**
  GHUB-0084 again. captionArea() clamps its own height to zero when the\ngap runs out, but Theme::layoutCaption bails on zero WIDTH and anchors\nthe plate to the bottom of whatever area it gets, growing upward -- so\na gap too small to hold the plate does not shrink it, it puts it over\nthe seat-0 card. cardWidth() caps at 92, so past a certain width the\ntrick stops moving down while the hand stays anchored: at 1900x564,\nthe widest shape the hub allows at its floor, the gap is about 28px\nagainst a plate of about 44.\n\nA trickLift() that measured the plate and raised the trick by the\nshortfall was written, and REVERTED. It reddened the Windows leg\ntwice. The uitest check only requires no overlap once the plate FITS\nthe gap, and the lift made that true at 620x480 and 900x600 where it\nhad been false -- then the plate landed on the card anyway. The\nreported numbers say the lift and trickCardRect disagree about\ngeometry they each derive separately, and none of it reproduces on\nLinux, where the lift never fires at those shapes.\n\nWhoever takes this: measure on both platforms, and do not let the fix\nrecompute seat 0's rect a second time. The wintest box has real fonts\nand is where this shows up; scripts/wintest-ci.sh runs it, but read\nbuild/Testing/Temporary/LastTest.log rather than the console, because\nctest's progress redraw destroys the FAIL line.
  Resolved (2026-09-02), and NOT by lifting the trick. The item says
  not to let the fix recompute seat 0's rect a second time, and this
  does not: the whole decision is taken inside captionArea(), from the
  trickCardRect() calls it already makes.

  captionArea() now MEASURES the plate against the gap it just computed
  and yields when it will not fit. Theme::layoutCaption bails on a zero
  WIDTH and never on a height -- it bottom-anchors the plate inside
  whatever area it is given and grows it UPWARD -- so a gap too small
  does not shrink the plate, it puts it over the seat-0 card.

  An empty AREA rather than a decision in paintEvent, because that is
  what the check reads as well: captionRect() of an empty area is an
  empty plate, which overlaps nothing. So the check asserts the rule
  FLATLY now. Its old form excused the overlap wherever the plate did
  not fit, which is exactly where the overlap happened.

  Dropping the sentence would have broken the other promise -- the
  switch exists to put one on the table -- and the uitest caught that
  immediately at 1900x564. So when the gap will not hold it, the caption
  moves into the felt BESIDE the trick, bounded by seat 1 on the left
  and the leftmost trick card on the right. At the wide, short shapes
  where the gap runs out that is the emptiest part of the board, because
  the trick and the hand are both centred while the window is not.

  1900x564 is in the shape list now -- the widest, shortest shape the
  hub allows at its floor, and the one the item reports.

  Both platforms, which is what the item asks for. Linux: all five
  shapes carry a sentence and none overlaps. The Windows figures are why
  this mattered more there -- with no font environment the same sentence
  measures 115.7 tall against an 88.2 gap at 620x480, and 84.7 against
  57.6 at 900x600, so the old code was drawing over the card at two of
  four shapes and the check was excusing both.
  **Layman:** At wide, short windows the sentence on the table can cover your own card, and the obvious fix broke Windows twice.
  Kind: fix.
  Source: review-code sweep 2026-08-31.

- ✅ [GHUB-0018] **Canasta cannot take a move back.**
  Chess and Reversi can. A
  mis-clicked discard is gone, and it is the game whose cards are hardest to
  read — the two facts compound. One step is enough: the discard, or the last
  lay-down. Small.
  **Layman:** An undo button for Canasta.
  Kind: enhancement.
  Source: in-session-2026-08-11.
  Wanted before 1.0. Owner's call, 2026-09-04.

  The largest of the four by some distance: Canasta's engine keeps no move
  log, which is why CLAUDE.md says its save serialises the engine directly
  where Chess replays a move list. One step is enough per this item's own
  body -- the discard, or the last lay-down -- and that scope is what keeps
  it from becoming a rewrite.
  Clarified (2026-09-06, GHUB-0181): "wanted before 1.0" above means
  wanted during 0.x. It is NOT a 1.0 condition -- versioning-overrides.md
  section 2's table is the whole bar and this item is not in it.
  Resolved (2026-09-06): an Undo action on Canasta's toolbar, one step,
  covering all four of the player's moves -- draw, take pile, lay-down
  and discard.

  It rewinds the computers' replies with yours, and that is the point
  rather than a side effect: the move worth taking back is a mis-clicked
  DISCARD, and discarding ends your turn, so by the time you see the
  mistake the other three have played. ReversiView::undo has always done
  exactly this, in as many words, so it is the house pattern rather than
  a new decision.

  Canasta keeps no move log -- which is why CLAUDE.md says its save
  serialises the engine where Chess replays a move list -- so one step
  back is one SNAPSHOT rather than a move to invert. saveState() and
  restoreState() already are that snapshot, so undo reuses them instead
  of a second rewind path: the AI seats' per-hand freeze budget and the
  toolbar's ticks come back too, and the restore is all-or-nothing with
  the pre-flight GHUB-0052 built and the saved-game fuzz exercises.

  Three details worth keeping. The point is banked only once the engine
  ACCEPTS the move, so a refused move cannot overwrite the one you want
  back. The computers need no stopping -- the tick plays a seat only on
  its own turn, and every undo point is a position where it is yours.
  And undo announces nothing on success: the message panel is where a
  REFUSED move says why, every move that works clears it, so a
  confirmation there would change what the panel means.

  Proved on the SAVE BLOB rather than on pixels, which is byte equality
  over the whole position. Both cases are covered, including the one the
  item was filed for: throw a card, let the computers answer, undo, and
  the table is byte-identical to before the throw. Proved red by taking
  the snapshot after the move instead of before.

  Filed alongside: GHUB-0184, Canasta's toolbar is now dense enough that
  at 1400 wide the legibility switch is pushed into the overflow. Fits at
  1920, still reachable, so not a defect -- but not something to leave
  unsaid either.

  Verified: selftest and uitest exit 0, ctest 9/9, local-ci green,
  clang-tidy clean on canastaview.cpp.

- ✅ [GHUB-0019] **Nothing on screen says which house rules are switched on.**
  GHUB-0016 covers teaching the games; this is the cheaper other half. Canasta
  has six house rules and the only place any of them is described is
  `README.md` on disk. A **Rules in force** panel listing what is on would
  answer it without the writing a rules screen needs. Small.
  **Layman:** A panel showing which of your own rules are turned on.
  Kind: ux.
  Source: in-session-2026-08-11.
  Wanted before 1.0. Owner's call, 2026-09-04, chosen from the four
  remaining player-facing considered items. Flipped from considered on that
  decision alone -- no analysis changed.

  The case that moved it: the House set exists because the owner's family
  plays its own variant, so which rules are in force is the one thing a
  player needs to check at the table, and it is the one thing nothing on
  screen says. It also fits the standing rule that the status bar is not read
  during play, so the answer belongs on the play surface.
  Resolved (2026-09-06): a "Rules in force" button on Canasta's toolbar,
  beside the House rules editor, opens a panel naming every rule that
  differs from Classic in plain words.

  A dialog rather than a strip on the table. Owner's call, 2026-09-06:
  Canasta's melds clear CardArt::kFaceMinWidth by under half a pixel, so
  anything drawn on the surface comes off the width a card is solved
  from, and the seven rules the House set changes by default would not
  have fitted there in full.

  canasta::rulesInForce() is a free function in the rules CORE, so it can
  be checked against a hand-built Rules. The panel reads the ENGINE's own
  Rules and so cannot disagree with the hand on screen -- which includes
  the target picked off the toolbar, applied separately from the set.

  canastaRulesInForceNamesEveryRule changes each of the forty fields on
  its own and requires each to add exactly one line, which catches the
  copy-paste that reads the wrong field. Proved red by mis-wiring one.
  A field added to Rules and to neither list is still invisible, so
  CLAUDE.md now says a new house rule owes a sentence and a mutation.

  Not covered by any test, said rather than implied: the dialog itself is
  never opened -- it is modal, and a modal dialog offscreen hangs rather
  than fails -- so uitest checks the action is present and enabled and
  the self-test owns the contents. Both layouts were checked by eye in
  both legibility states.

  Verified: ctest 9/9, both binaries exit 0, local-ci green, clang-tidy
  clean on every changed file.

- ✅ [GHUB-0129] **Decide whether the Canasta opening prune should survive the extend pass.**
  chooseMelds prunes groups the opening minimum does not need, and its
  own comment says they are better in hand -- a rank the opposition
  would then stop throwing -- and says GHUB-0122 widened it to run on
  an unfrozen pile deliberately. The extend pass below then finds the
  same cards in `remaining` and lays them anyway. But the selftest
  asserts exactly that: with the pile open the sevens go down, and
  they are held only while it is frozen. Both are yours. A fix was
  written and REVERTED rather than edit either side to fit the other.
  Owner's decision (2026-09-02), which re-scopes this from a choice
  between two sides into a piece of work: ADD the judgement rather
  than pick a side. Weigh what has been thrown away, whether the pack
  is frozen, and whether a meld helps the partner.

  HARD AND EXPERT only. Easy and Medium keep the play they have -- Easy
  is meant to make real mistakes, and taking those away flattens the
  ladder.

  The whole ladder is to be re-measured afterwards: canastaLevelsDiffer
  prints four rungs and hard-vs-medium is already the closest of them,
  so a change to Hard is the one most likely to collapse a rung. The
  reading as of 2026-08-25 is in CLAUDE.md and is the baseline.
  Resolved (2026-09-02). Judgement added rather than a side picked,
  per the owner's decision, and gated to Hard and Expert.

  Neither half was edited to fit the other. The prune in chooseMelds
  stands, the extend pass stands, and what now decides between them is
  worthHolding -- which already asked two of the owner's three
  questions and was simply unreachable below Expert.

  Widened to Hard. Without it Hard pruned its opening for the pack and
  then laid the same cards on the same turn, so the prune decided
  nothing there at all. Easy and Medium are untouched.

  The reading it lacked was what has been thrown away, which it asked
  as a hard gate -- lay the rank if every card is accounted for -- and
  never as a weight. packWorthHoldingFor grades it: a rank with three
  or more still unseen is one the table can feed, so a thinner pack is
  worth waiting for; one with a single card left is a long shot the
  pack has to be worth. Seven down to a floor of four, and four is
  where this began as a flat figure, so nothing moves for the common
  case.

  The frozen half is deliberately NOT asked here. holdsWhileFrozen
  owns it for every level above Easy, and asking twice would be two
  answers. Whether a meld helps the partner was already asked and
  still is: a rank the SIDE has down is laid, never held, because
  those are the cards that shorten the road to a canasta.

  Two checks. canastaAiHoldsTheKeyOnAnOpenPile builds one position and
  plays it at Medium and at Hard: Medium lays the sevens down as it
  always did, Hard keeps them. Both arms assert, so neither is
  vacuous, and the Medium arm is what proves the gating. The graded
  reading is checked on figures beside it, which is this file's
  convention for a free function.

  Ladder re-measured, all four rungs, against the post-GHUB-0149
  reading. medium v easy 22/24 +2538, unchanged to the digit -- which
  is what says the change is gated where the owner asked. hard v
  medium 66/120 +236 to 69/120 +424, the closest rung and the one most
  at risk, which widened rather than collapsed. expert v hard 116/240
  -183 to 121/240 -1, back to level. hard v easy 23/24 +3844 to 22/24
  +3547, a rung saturated at 22 to 23 of 24 where one game is not a
  reading. CLAUDE.md's baseline is updated.
  **Layman:** Two parts of the Canasta AI disagree about whether to hold a rank back, and only you can say which is right.
  Kind: investigate.
  Source: review-code sweep 2026-08-31.

- ✅ [GHUB-0130] **Klondike accepts a drop back onto the column a run came from.**
  Spider refuses a same-column drop; Klondike does not, so the move
  scores and banks a no-op undo snapshot. Repeated, it inflates the
  persisted top score and evicts real states from the 200-deep
  history. Same shape: sendToFoundation will bounce an Ace between two
  empty foundations, and dealFromStock snapshots before checking the
  stock and waste are both empty.
  Resolved (2026-09-02), all three shapes.

  dropOnTableau refuses a drop back onto the column the run came from,
  which sends the view down its existing putBack() path -- that both
  restores the cards and drops the snapshot lift() banked, so it is the
  route already there for changing your mind.

  sendToFoundation refuses a FOUNDATION source outright, which is the
  rules statement rather than a patch on the one caller. The bounce was
  reachable: mouseDoubleClickEvent excludes Stock and not Foundation, so
  a lone Ace on a foundation is legal on any other empty one and could
  be walked from pile to pile, scoring every time.

  dealFromStock checks that the stock and waste are not both empty
  BEFORE banking a snapshot, instead of after.

  Eleven checks in the selftest against a hand-built position with an
  empty stock and waste; seven of them behavioural, all seven proven
  red. One label was renamed after the run because it collided with
  klondikeStackingRules' -- a failure log that names two checks the
  same is not a failure log.
  **Layman:** Lifting a card and putting it straight back counts as a move and eats your undo history.
  Kind: fix.
  Source: review-code sweep 2026-08-31.

- ✅ [GHUB-0131] **Draughts cannot choose between two capture chains ending on one square.**
  English draughts lets you take any available chain. Two chains from
  one square to one landing square that capture different pieces are
  routine for a king; the first match in m_selectedMoves wins and the
  destination dot is drawn twice in the same place with no cue. The
  same file has no draw condition at all, so two lone kings shuffle
  forever and announceResult(Side) cannot express the outcome.
  Resolved (2026-09-02) for the capture chains. The missing draw
  condition is split out as GHUB-0169 and is NOT done: it needs a rule
  chosen by the owner, a save-format bump, and a wider announceResult
  signature.

  One correction to the finding, and it is the interesting part. It
  says two converging chains are "routine for a KING". They are not
  possible for a king at all: a king captures backwards as well, so
  from the square where the two routes meet it can still take the men
  the other route was for -- and a chain must be played to its end, so
  the two routes carry on and finish somewhere else. The case needs a
  MAN, whose forward-only capture is what makes both routes stop
  together.

  It is also rare rather than routine. Fuzzing 276,598 random legal
  positions turned up ten pairs of moves sharing a start and a
  destination, and ONE that took different men. That one is the
  position both tests use: a red man on (5,2) taking (4,1) then (2,1),
  or (4,3) then (2,3), finishing on (1,2) either way.

  The board now asks. Clicking a destination that more than one chain
  reaches moves the dots to the squares those chains part company at --
  the destination says nothing, being the same either way -- and
  clicking one of those plays that route, narrowing again if more than
  one still matches. A destination reached by more than one chain is
  RINGED before it is clicked, so the choice is visible rather than
  discovered afterwards by noticing what went missing. The move is
  applied in one place now, playMove(), which both click paths reach.

  Four checks in the selftest and six in uitest. The uitest one
  deliberately chooses the RIGHT-hand route: the old arbitrary pick was
  the left, so choosing the left would have agreed with the bug and two
  of the checks would have passed either way. Four of the five
  behavioural checks proven red; the fifth stays green under the bug on
  purpose, since a move was played either way, and it is kept as a
  guard rather than counted as coverage.
  **Layman:** When two different jump paths finish in the same place, the game silently picks one.
  Kind: fix.
  Source: review-code sweep 2026-08-31.

- ✅ [GHUB-0148] **Canasta: red threes taken with the pile step past the no-legal-move guard.**
  canastaengine.cpp: placeRedThrees(seat, false) strips the red threes
  out of a taken pile AFTER keepsADiscard() has already sized the
  resulting hand. validateTake computes after = hand - layDown + pile
  - 1 from the raw pile, and keepsADiscard clears it at after >= 2.
  Land on after - reds == 1 with no canasta and the seat is stranded:
  canDiscard refuses and every meld refuses, which is the hang
  CLAUDE.md calls the expensive symptom. Land on 0 and goOut() takes
  the seat out with no canasta at all, bypassing requireCanastaToGoOut,
  which goOut performs no check of its own for. Reachable only when the
  deal turned a red three into the pile. Count the pile's red threes
  inside validateTake and subtract them before calling keepsADiscard.
  Resolved (2026-09-02): validateTake counts the pile's red threes and
  subtracts them before calling keepsADiscard, which is what the
  finding prescribed.

  Counted over everything but the TOP card rather than the whole pile.
  The top goes into the melds rather than the hand and is already the
  -1 in that sum, so counting it too would subtract it twice. The deal
  never leaves a red three on top -- its turn-up loop keeps turning
  until a card that is neither wild nor a red three is showing -- but
  the narrower count cannot be wrong even from a crafted save.

  Six checks in the selftest against a dealt position with a red-three
  turn-up, which is the only way one reaches the pile: a drawn red
  three goes down at once, so it can never be discarded. Seat 1 lays
  ten and takes a two-card pile, which is 2 by the old arithmetic and 1
  in fact. Three of the six proven red, and red for the right reason --
  the take was ALLOWED, so the hand and the pile both moved.
  **Layman:** A rare take can strand the hand with nothing legal to do, or let a side go out when it should not be allowed to.
  Kind: fix.
  Source: review-code sweep 2026-08-31.

- ✅ [GHUB-0149] **Canasta AI: several judgement terms rest on figures that are not what they claim.**
  canastaai.cpp, all MEDIUM, none fixed. "Eight of every rank" is
  hardcoded where 4 * r.decks is meant, and a save may carry decks 1
  to 8 -- under one deck worthHolding's cheapest gate is dead and the
  unseen count goes negative, which flips packCountSafety's second term
  positive with no bound. handShowing is docked our own hand's value on
  our side and not on theirs, so runTheHandDead's goingOutBonus margin
  is consumed by an ordinary hand and killingTheHand fires on level
  positions -- and it is gated on a House flag, so the ladder cannot
  see it. The GHUB-0122 pair-keeping opening conflates "cards still
  needed" with "wilds this meld may take", so it only ever fires on a
  group of exactly four. chooseDiscard calls front() on the hand with
  no guard. Hard and Expert's wantsPile thresholds are byte-identical
  under comments claiming a difference, and kEndgameStock has a diverged
  copy (< 8 against <= 8). The per-hand freeze budget is not persisted,
  so a save reloads with the ceiling refilled.
  Diagnosis (2026-09-02), each claim checked against source. No code
  changed yet. Line numbers are as of this date and will drift; the
  names will not.

  CONFIRMED, with where to look.
  - chooseDiscard's pack count is `8 - seen(e, c.rank)` where
    4 * r.decks is meant. plausiblePack admits decks 1..8.
  - worthHolding's bait gate is `seen(e, rank) >= 8`. Under one deck
    only four of a rank exist, so the gate can never fire and is dead
    code; same 4 * r.decks fix.
  - chooseDiscard takes `Card best = h.front()` with no empty guard.
  - wantsPile returns a BYTE-IDENTICAL expression for Hard and Expert
    (`!mine.opened || v >= 15 || n >= 3`) under two comments that
    describe a difference between them. Either the comment or the
    threshold is wrong, and the ladder cannot see which.
  - killingTheHand calls handShowing(mine, e.hand(seat), r) against
    handShowing(theirs, {}, r). Our side is docked the value of the
    cards in our own hand and theirs is not, because we cannot see
    theirs -- so our showing is systematically the lower of the two and
    runTheHandDead's `theirShowing > ourShowing + goingOutBonus` margin
    is eaten by an ordinary hand. Compare like with like.
  - The freeze budget m_freezes is reset in noteHand and never
    persisted, so a save reloads with the ceiling refilled.

  CORRECTED. The item says kEndgameStock has a diverged copy, "< 8
  against <= 8". The two kEndgameStock USES are consistent -- one is
  `stockLeft > kEndgameStock` and the other `stockCount() <=
  kEndgameStock`, which agree. The real divergence is a bare literal at
  the tail of chooseDiscard, `if (e.stockCount() < 8)`, which is off by
  one against the constant AND does not follow it. That is the line to
  change, not either of the two the item points at.

  NOT YET CHECKED: the GHUB-0122 pair-keeping opening said to conflate
  "cards still needed" with "wilds this meld may take".
  Resolved (2026-09-02). Every confirmed claim fixed, the corrected
  one fixed where the correction pointed, and the one left unchecked
  now checked and CONFIRMED.

  The pack count is 4 * r.decks in all three places -- chooseDiscard's
  packCountSafety and fishingWorth arguments, and worthHolding's bait
  gate. Under one deck that gate could never fire and the unseen count
  went negative, which flipped packCountSafety's second term positive
  with no bound. Off the pack it cannot go negative at all, so the
  unbounded path is gone rather than clamped.

  chooseDiscard returns a default Card on an empty hand instead of
  calling front(). The engine never asks in that state; the guard says
  so out loud.

  The tail literal `stockCount() < 8` is `<= kEndgameStock`, which was
  both off by one against the constant and not following it.

  killingTheHand docks BOTH sides for the cards they hold, at the
  per-card rate of this seat's own hand -- the only one it can see.
  Card counts are public at a real table, so reading them is not the
  seat looking at hands it cannot. Docking ours alone made our figure
  systematically the lower of the two.

  The self-test's integration half of canastaRunsThePackDead was
  asserting that defect: its "behind" position was built entirely out
  of cards in hand, which is not a lead this seat can see. Seat 0 now
  opens on a canasta of kings first, so the lead is on the table. The
  six unit checks of runTheHandDead pass unchanged either way -- they
  take the numbers directly.

  wantsPile's Hard and Expert arms were byte-identical under two
  comments describing a difference. Merged into one arm with one
  honest comment. Deliberately NOT given an invented threshold:
  separating them is a strength change and belongs with GHUB-0129, not
  with a correctness fix.

  CONFIRMED, the claim the diagnosis left open: the GHUB-0122
  pair-keeping open took `min(wildRoom(n), minMeldSize - n)` as its
  room and `max(1, minMeldSize - n)` as its want, so a five-group --
  which spares its pair and is already legal on three naturals --
  asked for a wild it had no room for. It only ever fired on a group
  of exactly four. The two figures are separate now, want floors at
  zero, and the loop no longer breaks out when there is no wild to
  spend, because a group that big needs none.

  The freeze budget is persisted. It is AI policy rather than engine
  state, so it goes in the view's blob tail, and that is the first
  field there which is not an engine tail -- so the blob version stops
  being Engine::kTail + 1 and the engine tail is clamped rather than
  read off the version. Ai gained freezesThisHand(), lastStock() and
  resumeHand(); the header already documented an accessor that had
  never been declared.

  A uitest check covers the part that would hurt a player: a save from
  the build before the tail existed still loads. Proven red by
  dropping the version guard. The existing restoreState fuzz covers
  the new field for round-trip and mutation.

  Ladder after, all four rungs: medium v easy 22/24 +2538, hard v easy
  23/24 +3844, hard v medium 66/120 +236, expert v hard 116/240 -183.
  Against the 2026-09-02 baseline that is +3 and +1 on the two rungs
  that moved; the first two are identical. The fixes sit in paths the
  ladder's default Rules barely reach -- it plays two decks, so the
  deck arithmetic is a no-op there, and deadHandIfNobodyGoesOut is a
  House flag the ladder never sets.
  **Layman:** A handful of the computer's decisions are built on numbers that are wrong in ways the strength ladder cannot see.
  Kind: fix.
  Source: review-code sweep 2026-08-31.

- ✅ [GHUB-0150] **Canasta: pending rule changes take effect at the next game, not the next hand.**
  canastaengine.h documents pack size, jokers and hand size as taking
  effect "from the next hand". applyRules pins those three on m_rules
  and leaves the new values in m_pendingRules, which is consumed by
  newGame() and newGameFromStock() and by nothing else -- nextHand()
  calls deal(), which reads m_rules. Given the stated intent (nobody
  should have to abandon a game to correct a house rule) the code is
  the likely wrong side; if not, the comment is.
  Resolved (2026-09-02): the CODE was the wrong side, as the finding
  suspected. nextHand() now takes m_rules from m_pendingRules before
  dealing, which is what the header has always promised and why it
  promises it -- nobody should have to abandon a game to correct a
  house rule.

  The whole assignment rather than the three fields by name, and it
  mirrors newGame(). applyRules already applies everything except pack
  size, jokers and hand size at once, so m_rules and m_pendingRules
  differ in exactly those three: assigning the lot is the same edit
  with one fewer place to forget a field when a fourth is added.

  Six checks in the selftest. HandOver is reached by dealing with
  nothing under the turn-up, which ends the hand immediately -- the
  cheapest route there, borrowed from canastaDeadHand. The last two
  were proven red.
  **Layman:** Change the hand size mid-game and it does not apply until you start a whole new game, with nothing saying so.
  Kind: fix.
  Source: review-code sweep 2026-08-31.

- ✅ [GHUB-0159] **Chess moves the game on by two paths, and its search wastes most of its budget.**
  chessview.cpp: engineMoveReady plays a move and then re-implements
  advance()'s over-check, refresh and announce block inline rather than
  calling it -- a second path through the function CLAUDE.md names as
  the single point that moves the game on. The two agree today; it is
  the structural reason the stale-timer CRITICAL was reachable, and
  closing it makes a recurrence harder. Separately, chessai.cpp's
  quiescence calls board.legalMoves() and then discards the quiet moves:
  roughly 35 moves fully legality-checked (each copying the board and
  running inCheck) to keep about 5 captures, inside a fixed NODE budget
  -- so Hard's ~1.2s buys several times less search than it could.
  Also in that file: setFromFen validates geometry but not the king
  count or the side not to move, so a position derived from a bad FEN
  can never be checkmate; plain char is passed to <cctype>; and the
  halfmove clock uses atoi, so an absurd value silently disables the
  fifty-move draw.
  Resolved (2026-09-02), every part, and the search half is measured
  rather than argued.

  quiesce() generates captures only, through a new Board::legalCaptures
  that applies the cheap noisy test BEFORE the board copy and the
  inCheck. Measured over five positions at Hard: 2354.6 ms to 733.0 ms,
  a 3.2x saving, and EVERY position still chooses the same move. The
  worst case falls from 1150.7 ms to 334.5 ms, so CLAUDE.md's "Hard's
  worst observed middlegame answer is about 1.2 s" is now about 0.33.

  The node budget was deliberately NOT raised. The item's "buys several
  times less search than it could" is now true headroom rather than
  waste -- but the budget is what sets the difficulty ladder, and
  spending the saving is a play-strength change the owner should choose.
  Left as an offer with the measurement behind it.

  One thing given up, and named in the code: stalemate detection at a
  quiet leaf. With no captures we return the evaluation rather than
  nought. Proving stalemate needs the full generation this exists to
  avoid, and the main search still detects mate and stalemate at every
  node above a leaf.

  engineMoveReady goes through advance() instead of re-implementing its
  over-check, refresh and announce inline. advance() takes the message
  the engine's reply needs; every other caller lets refresh() compose
  one. That second path is the structural reason the stale-timer
  CRITICAL was reachable.

  setFromFen now requires exactly one king a side and refuses a position
  where the side NOT to move is in check. It validates onto a CANDIDATE
  and assigns only on success, so a refused FEN leaves the board alone.
  Bounded parsing replaces atoi, which cannot report failure and cannot
  be bounded -- a negative halfmove clock walked in and could never
  climb to the hundred the fifty-move draw needs. Every <cctype> call
  takes an unsigned char.

  Two things worth knowing. The candidate must be COPIED from *this,
  never default-constructed: Board() calls reset() which calls
  setFromFen, so a fresh one recurses until the stack runs out. I shipped
  that recursion briefly and the owner's core dumps caught it.

  And the new validation found an illegal position in the project's own
  test data: chessEndings' fifty-move FEN had a rook on e2 giving check
  up an open e-file to the king on e8 with WHITE to move, which means
  Black had just moved into check. The rook is on d2 now.

  Six checks in the selftest, five proven red.
  Owner's decision (2026-09-02): KEEP THE SAVING AS SPEED. The node
  budget stays where it is, so Hard answers in about a third of a
  second instead of over a second and plays exactly as it did. Not to
  be revisited as an oversight -- raising it was offered with the
  measurement behind it and declined.
  **Layman:** The chess engine does the same job in two places, and throws away most of the thinking it pays for.
  Kind: fix.
  Source: review-code sweep 2026-08-31.

- ✅ [GHUB-0160] **The remaining per-game defects the sweep found and this pass did not fix.**
  One place for the MEDIUM and LOW remainder, by game.
  HEARTS: the queen breaking hearts is a variant no document states;
  winner() breaks a tie by lowest seat, which is the human; playCard's
  return is discarded and the sound plays regardless; five public
  methods index before their guard.
  KLONDIKE/SPIDER: deactivate() clears the flights but not a lifted run,
  so the board locks against every further pick-up; Spider's height
  budget steps 2.2 where its deal reaches 2.85; the stock hit test runs
  before the columns and they overlap; double-click ignores the clicked
  index and sends the column's top card; undo and newGame do not clear
  m_flights.
  FREECELL/PYRAMID: FreeCell's restore does not validate the
  foundations; a no-op drop counts a move, and moves are the score;
  Pyramid's redeal glyph is the only on-surface cue and degrades to
  blank without a font.
  REVERSI/DRAUGHTS: the Draughts Snapshot lacks lastMove, so undo leaves
  the gold highlight pointing at a move that is gone; the board is
  heap-allocated and copied per search node where Reversi's is a
  std::array.
  MINESWEEPER/SUDOKU: Sudoku's default constructor generates a full
  puzzle that is always discarded (three generations to restore one
  save); pencil-mode delete is a visible no-op and clearMarks has no
  caller; Restart never restarts the tick; Minesweeper's difficulty is
  remembered and Sudoku's is not.
  2048: undo does not restore m_reachedTarget; trailing bytes past the
  sixteenth cell are accepted.
  Progress (2026-09-03): the KLONDIKE/SPIDER block is closed, all five of
  it. The other four blocks are untouched.

  settleForChange() in both views lands any flight AND returns a run held
  in mid-drag, via the table's own putBack(). It is called from
  deactivate(), applyLegibility(), newGame() and undo() -- the last two
  BEFORE the table changes, since putting a run back onto a table it never
  left is worse than not putting it back at all. That closes both the
  lifted-run lock and the flights that undo and newGame left standing.

  Klondike's double-click now refuses a click that did not land on the
  pile's top card. sendToFoundation moves the top card, so a click on a
  buried one played a card the player never pointed at.

  Spider's press tests the columns before the stock, which sits at the
  bottom right over the last column's tail -- Klondike's hitTest already
  ordered it that way.

  Spider's height budget is 2.85 rather than 2.2, which is what a column
  reaches rather than a guess: 5 face-down at 0.11, 5 dealt rows at 0.26,
  plus the card itself. Measured red at 550.9 against 428.0 of room -- a
  third of the surface -- and exactly equal after, which is the budget
  being right rather than generous. It costs nothing at the smallest
  window, where Spider is width-bound: the floor stays 54.2.

  Three checks, each proven red first. anInterruptedDragPutsTheRunBack
  needed a new holdingARun() accessor, because neither a picture nor the
  save answers it -- saveState() patches a lifted run back onto its pile,
  so the save looks complete whether or not the table is.
  aFullSpiderTableStaysOnTheSurface has to use a WIDE, short window: at the
  smallest window the budget decides nothing, so a check taken there passes
  on any budget at all, which is how the wrong one survived.
  Progress (2026-09-03): the HEARTS block is closed, all four of it. Three
  blocks remain -- FREECELL/PYRAMID, REVERSI/DRAUGHTS, MINESWEEPER/SUDOKU
  and 2048.

  The tie was the one with teeth. winner() is min_element over the totals,
  which returns the FIRST lowest seat, and that is seat 0 -- so finishing
  level was announced as "You win!" and written into the best-score book.
  winnerIsShared() is new; the view now names who tied and on what, and
  records nothing.

  The Queen breaking hearts was KEPT rather than removed. It is the variant
  the widely-known Windows version plays, so changing it would change the
  game under the owner; what was actually wrong is that it lived in the code
  and in no document. CLAUDE.md's Hearts bullet now states it and the line
  carries the reason.

  The AI's card sound is gated on the play having happened, with a fallback
  to a legal card so a refusal cannot freeze the table instead.

  hand, total, handPoints, pass and passReady all guard the seat now.
  They are public, the caller supplies the seat, and the view computes some
  of them from a hit test, so an out-of-range index was undefined behaviour
  rather than a wrong answer.

  heartsTieIsNotAWin locks both: a fresh engine has every seat on nothing,
  which is the cleanest shared low there is, and winner() still names seat
  0 there.
  Progress (2026-09-03): the FREECELL/PYRAMID block is closed. Two blocks
  remain -- REVERSI/DRAUGHTS and MINESWEEPER/SUDOKU + 2048.

  One of its three entries was already fixed and the item is stale on it:
  FreeCellTable::restore DOES validate the foundations -- Ace upward, one
  suit, no gaps -- and the code carries the comment saying nothing used to.
  Nothing was done for it.

  A no-op drop no longer counts. dropOnColumn refuses when the target is
  the column the run was lifted from, which sends the view down its
  existing put-back path, so no move is counted and the undo snapshot the
  lift banked is dropped too. Moves ARE the score here, so this was a
  player spending their score picking a run up and putting it back.

  Pyramid's stock says "Redeal" rather than the rotate symbol. The symbol
  was the only cue on the surface and a platform with no font for it draws
  nothing, so the cue could vanish and leave the stock looking merely
  empty. paintSlot now SOLVES the label size by measurement instead of
  scaling by a ratio -- drawText clips to the slot, and a ratio tuned on one
  machine's font leaves a stroke of a word on another, which is the lesson
  SudokuView::markFont cost two red Windows legs to learn.

  theRedealCueFitsItsSlot asks the new slotLabelWidth/slotLabelPointSize
  whether the word still fits the narrowest slot Pyramid draws: 54.1 px of
  a 64.2 px slot at 12.9 pt.
  Resolved (2026-09-03). Every block closed. One entry was moved out rather
  than done and one was already fixed; both are named below, so nothing is
  being called finished that is not.

  REVERSI/DRAUGHTS. Snapshot carries lastMove, so undo no longer leaves the
  gold marker on a move that was taken back -- the surface pointing at
  something that did not happen, which for a player who reads the board
  rather than the status line is worse than pointing at nothing. The
  heap-allocated board is NOT done: it is a performance question with no
  measurement behind it and it is not a one-line swap, so it is GHUB-0175.

  MINESWEEPER/SUDOKU, all four. Sudoku remembers its level, as Minesweeper
  already did. Delete in pencil mode clears the cell's marks -- it fell
  through to set(row, col, 0), which deliberately does not clear them, so it
  did nothing while still making a noise; clearMarks now has the caller the
  item said it lacked, though it was never callerless, set() has always used
  it. Restart starts the tick, so restarting a SOLVED puzzle no longer
  leaves the clock frozen at zero. And SudokuGrid's default constructor no
  longer generates: every user generates or loads immediately after, so it
  built two puzzles to open the game and three to restore a save.

  2048, both. Undo banks reachedTarget with the position, so taking back the
  move that reached 2048 takes the win back with it rather than leaving the
  game believing it had won on a board with no 2048 tile. And restore
  refuses a blob with anything after the sixteenth cell.

  Checks: twenty48UndoTakesBackTheTarget (proven red) and
  sudokuRemembersItsDifficulty, which reads the level back from a freshly
  opened store rather than the view's own copy -- the same persistence shape
  the score block uses, and the same on Windows, where there is no file.
  **Layman:** A list of smaller game bugs, kept so none of them is lost.
  Kind: fix.
  Source: review-code sweep 2026-08-31.

- ✅ [GHUB-0165] **Play-test the pinball flippers after the timing fix, and re-tune if they feel dead.**
  The units fix moved the flipper integration into the substep loop, so
  the measured angular speed falls from about 138 to 18 -- the true
  rate. The kick constants in collideFlipper were NOT re-tuned: 1.55 on
  the reflection, and min(swing * 26.0, 520.0), which used to saturate
  at 520 on every contact and now yields 468. The surface-velocity term
  is the one that changed most, dropping by the same factor.
  pinballLaunch and the containment checks still pass, and those are
  about the plunger rather than the flippers, so nothing in the suite
  says how the flippers now FEEL. If a swing reads as weak, those three
  constants are where to look, and CLAUDE.md's warning applies -- they
  may have been tuned by eye against the error. Take a --bench reading
  before and after any change.
  Progress (2026-09-02). Owner's call: work it out from the maths, he
  plays it after. Done, and the answer is that NO re-tune is warranted --
  so nothing was re-tuned. Still open on his verdict by feel, which is
  the half no test here can supply.

  The derivation, in table units, gravity 900. A blade is 74 long,
  pivoted at y 640, sweeping 0.94 rad at 18 rad/s -- about a twentieth
  of a second. Surface speed at the contact point is arm length times
  that rate: 666 at mid-blade, 1332 at the tip. The bounce term adds up
  to 1.55 of it, so 1032 mid-blade. The assist adds 18 x 26 = 468.
  Mid-blade total is therefore around 1500, and a tip hit clamps at
  kMaxSpeed 1700.

  Against what the table asks: rising from the flipper line to the
  bumpers needs about 790, and to the top wall about 890. So a mid-blade
  hit delivers roughly 1.7x what it takes to clear the table. The
  flippers are not weak.

  What actually changed is WHERE they are strong. Before the timing fix
  the surface term was about 7.7x too large, so every contact anywhere
  on the blade clamped at kMaxSpeed -- pivot hits included. Now the kick
  falls off towards the pivot, which is how a real table behaves. If a
  swing reads as dead it will be a hit near the pivot, and that is the
  thing to describe rather than the flipper in general.

  Neither multiplier was touched, and the reasoning is the point. 1.55
  is a restitution coefficient, dimensionless, so a units fix cannot
  have changed what it should be. The assist was in practice a flat 520
  before, because the cap bound on every contact, and is 468 now -- a
  10% loss, which is not what changed the feel. Re-inflating either to
  recover the old total would put the bug back.

  One real finding: the 520 cap can no longer bind. The rate is fixed at
  18 and 18 x 26 = 468, so it reads as a live limit and is not one. Left
  in place as a guard for a rate someone raises later, and now says so.

  kFlipperRate is a named constant rather than a literal in advance(),
  because collideFlipper's kick is read straight off it and the two have
  to be thought about together.

  pinballFlipperSweep measures the rate off the public angle rather than
  restating the constant, so it cannot pass by agreeing with itself, and
  checks the blade both arrives and returns. Proven red at 138 rad/s,
  the pre-fix effective rate. It says nothing about feel, and says so.
  Resolved (2026-09-03). Owner played it: the flippers feel fine, so no
  re-tune. The three constants stay as they are -- 1.55 on the
  reflection and min(swing * 26.0, 520.0) -- and the maths above is the
  record of why. Re-inflating either to recover the pre-fix total would
  put the timing bug back.
  **Layman:** The flippers were fixed to keep proper time, and nobody has actually played them since.
  Kind: investigate.
  Source: review-code sweep 2026-08-31.

- ✅ [GHUB-0166] **Three Canasta house-rule promises have never been seen rendered.**
  verify-delivery ran over 0.5.0 and found no promise untrue, but three
  came back unverified rather than delivered, all for one reason:
  --shot photographs a game the MOMENT it opens, and a frozen pack, a
  stacked canasta and its colour badge do not exist at the deal.
  GHUB-0095 (the freezing card lies as a T), GHUB-0096 (finished
  canastas stack on the red threes, turned about) and GHUB-0097 (a
  stacked canasta names itself by the colour of its top card). Their
  uitest checks pass, which is real evidence, but nothing has put the
  rendered result in front of a person. CLAUDE.md records the throwaway
  harness that reaches them -- five source edits, reverted afterwards --
  and notes it found two defects no arithmetic in the project had
  flagged. GHUB-0093's --seed, or a --turns flag, would retire that
  harness and make these checkable for good.
  Resolved (2026-09-02) as far as looking can settle it. Two of the
  three promises are now SEEN; the third produced a finding of its own.

  `--turns <n>` plays a game forward before the picture is taken, with
  every seat played by its computer, seat 0 included -- the board
  otherwise stops dead on your turn, which reads as the flag not
  working. GameView::advanceForShot is the hook and returns false by
  default, so a game with no notion of a turn REFUSES rather than
  photographing the deal. Canasta overrides it, straight through the
  engine rather than the presentation path, so nothing is in the air when
  the shot is taken.

  SEEN, at --seed 11 --turns 26 under the House set: finished canastas
  squared up on the red threes and turned about, alternating across and
  upright (GHUB-0096), and each stack showing the colour of its top card
  (GHUB-0097). Both correct.

  NOT seen, and the reason is now known rather than suspected: at --seed
  5 --turns 44 the pack was frozen, the badge said so, and no card lay
  across the pile. The painter draws the top six cards and turns the
  freezing card sideways at its own depth, so once six discards have
  landed on it the T is not drawn at all. Filed as GHUB-0172 for the
  owner to decide, because whether it is wrong is a judgement about a
  real table rather than about the code.

  The throwaway harness is retired. It was five source edits, rebuilt and
  reverted each time; what is left is a scratch XDG_CONFIG_HOME holding a
  hand-written Games.conf, which touches no source and is how any
  stored-setting question is asked. CLAUDE.md's recipe is replaced with
  the flags, and records that the config keys are the ones canastaview
  writes -- teeFreeze, not freezeCardMakesATee -- which cost a wrong turn
  here.
  **Layman:** Three things the release promised about how Canasta looks cannot be photographed, so nobody has checked them by eye.
  Kind: test.
  Source: verify-delivery 0.5.0, 2026-08-31.

- ✅ [GHUB-0172] **A frozen pack stops showing its T once six cards have landed on top of it.**
  Found by looking, on the first shot --turns made possible, which is what
  GHUB-0166 asked for. A mid-hand Canasta position came back with the pack
  frozen -- the badge said FROZEN and so did the status line -- and no card
  lying across the pile.

  The cause is in the pile painter, and is not a bug in the freeze itself.
  It draws the top six cards (depth 0 to 5) and turns the freezing card
  sideways AT ITS OWN DEPTH, which is GHUB-0094's fix for it appearing
  twice. A card deeper than six from the top is never drawn at all, so the
  T goes with it while the pack stays frozen.

  Whether that is wrong is the owner's call, which is why this is filed
  rather than fixed. Against fixing it: a real pile buries the card too,
  and the FROZEN badge is on the play surface where he reads it. For
  fixing it: GHUB-0095's promise is that the freezing card lies as a T,
  and it is only true for six discards.

  Options, if it is wrong. Draw the T at the deepest visible position
  rather than its own, which reads as a lie about where the card is. Or
  keep the pile's drawn depth but let the freeze card be drawn on top of
  the stack it belongs to. Both need to be looked at rather than reasoned
  about, and now can be.
  Resolved (2026-09-03). Owner's call: keep it visible, at the bottom. A
  freeze card deeper than the pile's drawn depth is now laid at the deepest
  position still drawn, painted before the loop so the pile's own cards
  cover its middle and only its arm shows. The other branch he weighed --
  drawing it on top of the stack -- was not taken.

  Verified by eye, which is what this kind of change allows: seed 1 with 80
  turns puts the freeze card at index 3 of 9, so the old loop never reached
  it. Shots of that same seeded position before and after differ over 1814
  pixels in one band beside the pile, and the after shot shows the sideways
  red deuce under the stack next to the FROZEN badge.

  No automated guard, and none is claimed. Nothing in the suite can read a
  picture, so the reproducer above is the record: --seed 1 --turns 80.
  **Layman:** The sideways card that marks a frozen pack disappears once enough cards are thrown on it, even though the pack is still frozen.
  Kind: investigate.
  Source: in-session-2026-09-02, first --turns shot.

- ✅ [GHUB-0173] **A ball behind a slingshot bounces there for ever, because the sling kicks from both sides.**
  Reported by the owner with a screenshot: the ball sits in the left inlane,
  between the outer wall and the left slingshot, and never leaves.

  It is not missing damping. collideWall adds w.kick along whatever normal
  the contact produced, so a sling kicks from its BACK as readily as its
  face. In the inlane the sling's outward normal is about (-0.887, 0.464) --
  left and down, into the wall (14,540)-(104,636), whose own normal is
  (0.729, -0.686). The two are within a few degrees of opposite, so each
  surface returns the ball to the other.

  That pumps rather than decays. Solving v = 0.62 * (0.7v + 240) for the
  round trip gives a stable v of about 263: the sling puts in exactly what
  the two restitutions take out, so the bounce is a limit cycle and no
  amount of waiting ends it.

  A real slingshot carries its rubber on the playfield-facing side only; its
  back is plain wood. The fix is to give the wall that facing and fire the
  kick only on it. On the inlane side the sling then behaves as a wall, and
  gravity takes the ball down to the flipper as it should.

  Not touched: the bumpers, which kick in every direction and are round, so
  they are correct as they stand.
  Resolved (2026-09-03). Wall gained a kickFace, and collideWall fires the
  kick only where that normal points; buildTable derives each sling's face
  from its own segment, so moving the geometry cannot leave the aim behind.
  pinballNoPumpBehindSling sweeps both pockets -- 2223 start states each,
  nine directions, ten seconds -- and was red at 89 left and 7 right before
  the gate, zero after. It also fires a ball at each face and asserts the
  kick survives: 200 in, 634 and 661 out. Nothing else was touched; the
  bumpers kick in every direction and are round, so they have no back.
  **Layman:** The ball can get wedged next to the left flipper and bounce in one spot without ever stopping.
  Kind: fix.
  Source: owner-report-2026-09-03, screenshot of a stuck ball.

- ✅ [GHUB-0176] **Three CLAUDE.md edits changed direction without the cold review that normally gates one.**
  Recorded so it is findable. The three edits landed in commits
  beea5c9, 0d19293 and b2edb81, and each commit body says "No gate" with
  the reason. A commit body is not somewhere anyone looks.

  What changed, and why each one changes what a conformer writes.
  saveState() is now called on a one-second tick rather than only on the
  way out, so a new game's must stay cheap and the tick must never clear.
  tests/saves/ must not be regenerated to make a check pass. And Hearts'
  Queen-breaks-hearts variant is now stated, with winnerIsShared() to be
  asked before announcing a win.

  Not run because the session handoff said not to re-run review-contract on
  CLAUDE.md; that instruction names the review, which is what stops the
  gate. Considered rather than planned because the owner may be content
  with it -- the file finished its own review run at the cap (3 loops for a
  standard) on 2026-08-25 and these are additions to it, not rewrites of
  what that run settled.

  If it is wanted: review-contract CLAUDE.md --genre standard.
  Resolved (2026-09-04): the gate ran and reached its cap. Loops 9, 10 and 11
  in docs/claude-md-review-2026-08-20.md; commits 3ca53c9, 8f97efe, 7558a6b.
  16 verified, 16 fixed, 2 dismissed, 5 open questions resolved clean.

  The owner's test decided whether it was owed: a review is for when an edit
  changes what the prose SAID, not when it only adds. Three of the six edits
  qualified -- save-on-tick replaced "stored on close", the setMinimumSize
  code shape changed, and the chess-threading line was a straight reversal.
  Notably the two edits this item was FILED for were pure additions; the one
  that qualified was the third in the same item.

  What it bought, beyond the document: one live code defect. Pyramid and 2048
  post a QTimer::singleShot to open a dialog and override neither
  deactivate() -- filed as GHUB-0179. Both conformed to the rule as written,
  which is what made the rule the defect.

  Two process failures of my own, recorded rather than smoothed over. Loop 10
  verified four findings and applied three, and its row said "three verified,
  three fixed"; loop 11's cold read is what caught the drop, which is what a
  cold re-read is for. And loop 10's own fixes supplied two of loop 11's five
  findings.

  Cap verdict: VIOLENT -- four of loop 11's five findings landed on text this
  run wrote. Per the skill's own routing that ends the review of this document
  as it stands, and a fourth loop is not filed. GHUB-0180 carries the work it
  points at instead.

  The measurement worth keeping: 16 verified findings, 2 of which landed on
  the change that armed the gate. This run was an audit of the whole document
  far more than a check on its trigger. No consequence attaches to that by
  itself -- but it is the number to look at before deciding whether this gate
  should be triggered by an edit or run deliberately.
  **Layman:** Some notes that tell future sessions how to work here were changed without the usual independent check.
  Kind: doc.
  Source: in-session-2026-09-03, recorded rather than performed.

- ✅ [GHUB-0177] **2048 deleted a resumed game on the way out, the seventh instance of a defect the audit found six of.**
  The 2026-08-31 audit found this shape in six games -- Klondike, Spider,
  FreeCell, Pyramid, Reversi and Draughts -- and gave each an m_resumed
  flag. 2048 has it too and was missed.

  Twenty48Board::restore() sets m_canUndo false, and saveState() returned
  empty on `score() == 0 && !canUndo()`. In 2048 the score moves only on a
  MERGE, so sliding several times without merging is an ordinary early
  position with score 0. Resume such a game, press Back, and the hub reads
  the empty blob as "delete the stored game".

  Not reachable in the six the audit fixed for the same reason it is here:
  those key off undo depth alone, while 2048 also asks about the score, and
  the score being zero mid-game is what makes the second half of the test
  answer wrongly.

  Resolved (2026-09-04): m_resumed added, matching the six. Found by the
  corpus check added under GHUB-0140 -- the check was written to lock the
  six and reported 2048 on its first run, before the fix existed.
  **Layman:** Coming back to a 2048 game you had not scored in yet, then leaving, threw it away.
  Kind: fix.
  Source: GHUB-0140, found by the regression test written for it, 2026-09-04.

- ✅ [GHUB-0179] **Pyramid and 2048 can open a dialog over a game you have already left.**
  Both post `QTimer::singleShot(200, this, ...)` to open a QMessageBox --
  pyramidview.cpp's "Cleared" and twenty48view.cpp's "No moves left" -- and
  neither overrides `deactivate()`. Leave the page inside those 200 ms and the
  box opens over the game the hub moved to.

  This is the SAME shape as the Hearts hand-over box the 2026-08-31 audit
  fixed, and its commit describes the symptom exactly: "leaving Hearts within
  300 ms of the last trick opened a modal box over another game".

  Found by a cold review lane reading CLAUDE.md, not by a test. The rule in
  that document said "a game that owns a QTimer overrides deactivate()",
  which does not reach a bare singleShot -- so both games conform to the rule
  as written and are still wrong. The wording is fixed; this is the code half.

  A singleShot cannot be cancelled once posted, so the fix is not a timer to
  stop but a guard the callback reads on arrival -- Reversi's `m_generation`
  and the three engine games' `m_thinking` are the patterns already here.

  Not reachable by the current tests: `tests/uitest.cpp` asserts no game is
  still MOVING when the hub leaves, and a posted single-shot with no running
  timer passes that. Whatever fixes this should also say what would have
  caught it.
  Resolved (2026-09-06): fixed in nine games, not the two named. The
  lane found the two that override deactivate() nowhere; reading the
  code, Klondike, Spider, FreeCell, Sudoku, Snake, Pinball and
  Minesweeper post the same unguarded dialog single-shot, and an
  override does not help — nothing can cancel a posted single-shot.

  GameView::announceLater() now owns a delayed announcement: it reads
  isVisible() on arrival, which the hub sets by hiding the page it
  leaves. A suppressed announcement is dropped rather than held; the
  score is banked before the post, so only the sentence is lost.
  Hearts is untouched — it already guards in place and holds its box,
  because there the box gates the next hand.

  What would have caught it, per the item's own ask: nothing did, and
  the stop-on-leave block cannot — it asserts no game is still MOVING,
  which a posted single-shot passes. Two uitest blocks are the net and
  both were proved red before being kept. announcementsStopAtThePage-
  YouLeft drives the guard both ways; everyDelayedDialogIsGuarded reads
  the source and fails a singleShot whose next lines open a QMessageBox
  without reading isVisible(), because the runtime path HANGS an
  offscreen test rather than failing it.

  Verified: ctest 9/9, both binaries exit 0, scripts/local-ci.sh green.
  **Layman:** Finish a game, leave it quickly, and its congratulations box can appear on top of whatever you opened next.
  Kind: fix.
  Source: review-contract on CLAUDE.md, 2026-09-04.

- ✅ [GHUB-0141] **Make the shared room safe to join and to leave.**
  The book-destroying join and the stranded Connecting panel are
  fixed. Still open: sanitise() whitelists fields but does not coerce
  types, so a room written with numeric names throws inside render()
  and freezes a watcher's phone -- reachable by anyone who guesses a
  four-letter code. Sharing claims a code with no existence check and
  nothing ever deletes a room, so a new share can land on a live book.
  Take over scoring makes a second scorer without demoting the first,
  and scorerId is written and read nowhere. A failed connection
  reports nothing at all.
  Resolved (2026-09-02), all four.

  sanitise() coerces player names with String(). The whitelist checked
  which FIELDS came back and never their types, so a room written with
  numeric names reached nameOf(), which calls .trim() -- a TypeError
  inside render(), which freezes the phone of anyone watching, reachable
  by anybody who guesses a four-letter code. The history's names are
  coerced the same way, and so is scorerName.

  startSharing looks before it claims a code, and tries again up to five
  times. Nothing ever deletes a room, so the space only fills up, and
  the old code claimed blind -- a new share could land on a game in
  progress and overwrite it. Where the existence read itself fails it
  falls back to claiming, which is exactly what it did before every
  time, so that path is no worse than what it replaces.

  listen() reads scorerId. It was written on every push and read
  nowhere, so "take over scoring" made a SECOND scorer without demoting
  the first and both then wrote, flipping the book between two phones. A
  scorer that sees another id in the room now stands down.

  sharePanel shows the error. It composed the message into `state` and
  the !room branch dropped it, so a failed connection left the panel
  looking untouched and the button appeared to do nothing at all.
  **Layman:** Sharing a game has a few ways to go wrong that nobody would spot at the table.
  Kind: fix.
  Source: review-code sweep 2026-08-31.

- ✅ [GHUB-0142] **The service worker caches every successful GET, cross-origin included.**
  sw.js has no URL filter: the fetch handler caches any ok response
  and then serves cache-first forever. If the database client falls
  back to HTTP long-polling -- its normal behaviour on a restrictive
  network, which is the kitchen-table case the file is written for --
  those responses are cached and replayed, and sync breaks with no
  invalidation short of clearing site data. Cache same-origin plus the
  pinned SDK prefix only, skip the database origin, and pass the put
  promise to waitUntil.
  Resolved (2026-09-02): the fetch handler is a whitelist -- this
  app's own origin plus the pinned gstatic SDK prefix -- and anything
  else goes straight to the network and is never stored. The put is
  passed to waitUntil, so it is no longer cut short when respondWith
  settles, which made caching depend on timing.

  CACHE bumped to v3, which the file's own comment requires whenever
  anything in it changes.

  Why it mattered: the database client falls back to HTTP long-polling
  whenever the network will not carry a WebSocket, which is the
  restrictive-network case this file exists for. Those are ordinary
  GETs returning 200, so they were cached and then replayed cache-first
  for ever, and syncing never recovered short of clearing site data.
  **Layman:** The offline cache can swallow the live database traffic and break syncing for good on that phone.
  Kind: fix.
  Source: review-code sweep 2026-08-31.

- ✅ [GHUB-0143] **The score book README describes a setup that cannot work.**
  It says to open index.html in a phone browser and add it to the home
  screen. Neither the service worker nor the manifest installs from
  file:// -- both need a secure origin -- so the headline offline
  feature needs the directory hosted, and no step says so. The setup
  steps also omit bumping CACHE in sw.js, which its own comment says
  is required or the old copy is served forever. And its claim that
  the drift guard catches a house rule changed in the game is wrong:
  scorepad-check.py compares the phone against the Rules struct
  defaults, while the opening minimums are editable in the House
  dialog and stored in QSettings.
  Resolved (2026-09-02), all three claims.

  The README said to open index.html in a phone browser. A service
  worker and a manifest both need a secure origin, so from file:// you
  get no offline shell and no add-to-home-screen -- the whole feature.
  It now says the directory has to be SERVED, names localhost for
  testing, and points out that GitHub Pages already serves this
  repository.

  Bumping CACHE in sw.js is now in the setup rather than only in that
  file's own comment.

  And the drift claim is corrected rather than softened. scorepad-check
  reads the Rules struct DEFAULTS out of canastaengine.h -- its own
  docstring says so -- while the opening minimums players actually
  change live in the House dialog and are stored per machine in
  QSettings. So a house rule changed in the GAME cannot be caught by it,
  and the phone would show the shipped figure with the check still
  green. The README now says which of the two it catches, and says
  outright that it used to claim otherwise.
  **Layman:** Following the instructions as written would not give you a working offline score book.
  Kind: doc-fix.
  Source: review-code sweep 2026-08-31.

- ✅ [GHUB-0020] **A legality check that does not rely on the author's imagination.**
  Four separate bugs on 2026-08-11 were positions where a move
  the player could see was legal got refused, all in one corner: where wild
  cards go. Every one passed the self-test, because the self-test checks
  positions somebody thought of. The check that would have caught at least two:
  over thousands of random positions, enumerate by brute force every legal way
  to take the pile and confirm the engine agrees. Medium, and it retires a
  class of bug rather than a bug.
  **Layman:** Have the tests find the illegal-move bugs instead of the player.
  Kind: test.
  Source: in-session-2026-08-11.
  Wanted before 1.0. Owner's call, 2026-09-04.

  The session's recommendation was after 1.0, on the grounds that it protects
  code rather than the player; the owner chose before. Recorded so the
  sequencing is his rather than inherited from a recommendation he did not
  take.
  Clarified (2026-09-06, GHUB-0181): "wanted before 1.0" above means
  wanted during 0.x. It is NOT a 1.0 condition -- versioning-overrides.md
  section 2's table is the whole bar and this item is not in it.
  Resolved (2026-09-06): canastaTakeLegalityIsNotImagined builds 300
  random positions and tries every one- and two-card lay-down in each --
  19,800 in all, in 2.8 s.

  The position is reachable and scripted: seat 3 on its draw, its side
  already opened, a known natural on top. What is RANDOMISED is the two
  things the four bugs lived in -- how many naturals of the top rank the
  hand holds, and how many wilds sit beside them.

  The oracles come from the RULEBOOK, never from validateTake, and that
  is the whole point: an oracle written by reading the code under test
  agrees with its bugs. Two naturals of the top rank always take the
  pile; a natural plus a wild takes it exactly when the pile is not
  frozen. The position is narrowed so both sentences hold without
  qualification -- already opened, so no opening minimum; a plain
  natural on top, so no three and no wild; never an ace, since the
  opening meld IS aces and a side holding a meld of the top rank could
  take by extending.

  Three properties beside them, which need no rules at all: asking must
  not change the table, doing must agree with saying, and
  canTakePileAtAll must agree with trying everything.

  NO DEFECT FOUND -- the engine is right on this corner today. So the
  check is proved by INJECTION rather than by a red run: requiring three
  naturals instead of two reported REFUSED A LEGAL PAIR on 49
  positions, and requiring two naturals for the wild take reported WILD
  RULE WRONG on 69. Both named a reproducible trial number.

  Worth knowing: canTakePileAtAll stayed consistent under BOTH injected
  bugs, because it and canTakePile share validateTake. Internal
  consistency would not have caught the four bugs; the oracles are what
  does.

  Verified: selftest 900 checks in 2.8 s, ctest 9/9, uitest exit 0,
  local-ci green.

- ✅ [GHUB-0075] **Nothing checks that a save written by an older build still loads.**
  Ten of the fourteen games save, and each stamps its own
  save-format version and refuses anything else —
  KlondikeView::restoreState returns false unless the quint32 it
  reads is 1. A refused save is not a crash: the hub keeps the fresh
  deal it already made.

  Which is exactly what makes this dangerous. The app still runs,
  nothing looks broken, and the player's half-finished game is gone
  without being told. docs/standards/versioning-overrides.md § 1 calls that a
  breaking change and requires a MAJOR for it — and § What checks this
  records, honestly, that nothing enforces it.

  What would: a stored corpus of save blobs, one per saving game,
  written by the build of the day and checked into the tree, with a
  test that restores each one and asserts it loads. A deliberate
  format change then reddens the suite and the author has to choose —
  bump the MAJOR, or write a migration — rather than finding out from
  a player.

  Not large: saveState() already produces the blob, so the corpus is
  generated once per game and the test is a loop. The judgement is
  whether a refused old save should ever be acceptable, and § 3 says
  it is not without a MAJOR.
  Resolved (2026-09-03). tests/saves/ holds one committed blob per saving
  game, and savesFromOlderBuildsStillLoad restores every one of them,
  naming any game that refuses. Regenerate with gameshub_uitest
  --write-saves -- deliberately, for a new game, never to make the check
  pass, and CLAUDE.md says so where the flag is documented.

  Proved by bumping Klondike's save version from 1 to 2 in both directions:
  the check went to "12 stored saves, 1 refused -- refused: Solitaire" and
  back to zero when reverted. It also fails on a blob whose game no longer
  exists, because a corpus nothing reads looks like coverage.

  The item says ten of the fourteen games save. It is twelve: Snake and
  Pinball are the only two that keep nothing, and the writer names them on
  every run rather than skipping them quietly.

  startedSave() is now shared with the mutation fuzz instead of copied --
  the same subtle routine (poke the board until a position is worth saving,
  freeze the clock first because Minesweeper and Sudoku save a running
  elapsed figure) was about to exist twice. The same twelve games are
  fuzzed after the extraction as before.

  Worth knowing for anyone reading fuzz output: it is NOT deterministic run
  to run, for that same clock reason -- two consecutive runs gave Pyramid
  111 then 118 mutants refused. Judge it on which games are covered, not on
  the counts.
  **Layman:** If a change quietly makes old saved games unreadable, the game you left half-finished just disappears and nobody is told.
  Kind: test.
  Source: in-session-2026-08-20 (docs/standards/versioning.md § 3).

- ✅ [GHUB-0093] **Two pictures of the same card game are never the same picture, so nothing can be compared.**
  GHUB-0090's `--shot` lets a layout be LOOKED at, which is most of the
  value. It does not let one be COMPARED, and the difference was measured
  while fixing GHUB-0092: a before-and-after pixel count came back at 10633
  changed pixels, and the control -- two shots taken from the SAME binary
  -- came back at 6416. The deal is random per launch, so the number was
  measuring the shuffle.

  That matters because a pixel diff is the standard way to show a visual
  change did what was intended and nothing else, and here it is unavailable
  for the six card games, which are exactly the ones whose layouts are
  hardest to reason about.

  A `--seed <n>` that pins the shuffle for the shot would make two runs
  comparable. `shuffleCards` already takes its index from `rng()` directly
  and is a hand-written Fisher-Yates precisely so a seed means the same
  deal on every compiler, so the machinery is there; what is missing is a
  way to say which seed from the command line.

  Not needed for looking at a layout, which is what the flag is for today.
  Needed the moment anyone wants to prove a visual change is confined to
  the thing it was aimed at.
  Resolved (2026-09-02). `--seed <n>` pins the shuffle.

  Every deal, board and computer seat now takes its seed from
  src/dealseed.h rather than its own std::random_device -- eleven member
  initialisers and Canasta's four AI seats. Pinned, successive calls walk
  a fixed sequence rather than returning one number, so the four seats
  still differ from one another and two runs still match; seeding them
  alike would make one computer of four.

  Process-wide, deliberately: a command-line flag is process-wide, and
  the alternative is threading a seed through eleven constructors with no
  other reason to know about one. It must be set before a game is built,
  since the seeds are member initialisers, and main pins it before the
  first game is opened.

  The three static thread_local rngs -- chess, draughts and reversi AI
  tie-breakers -- are left alone. They decide no deal, and those three
  games open on a fixed position.

  Measured, which is the whole point of the item. Two shots of Solitaire
  at --seed 7 are byte-identical; at 7 against 8 they differ; with no
  seed two runs still differ, so nothing changed for anyone playing. A
  ctest run takes a seeded shot so the flag cannot rot.
  **Layman:** Every launch deals a different hand, so two screenshots of the same game cannot be put side by side to see what a change did.
  Kind: enhancement.
  Source: in-session-2026-08-22 GHUB-0092 fix.

- ✅ [GHUB-0138] **Wire legibility-check.py into ctest, and fail loudly when a checker is absent.**
  scripts/legibility-check.py has no add_test and no CI step, though
  GHUB-0017 names --thresholds as INV-4's test; it passes today only
  when run by hand. And CMakeLists registers the prepush and scorepad
  tests inside if(BASH_PROGRAM) and if(Python3_Interpreter_FOUND), so
  on a configure without either the test simply is not registered and
  ctest reports 100% passed over a smaller suite -- against
  local-ci.sh's own stated principle that an absent linter must be
  called out.
  Resolved (2026-09-02), both halves.

  scripts/legibility-check.py --thresholds is now ctest test 7. GHUB-0017
  names it as INV-4's test and nothing ran it, so it passed only when
  somebody thought to run it by hand.

  An absent checker registers a FAILING test rather than no test. A
  configure without bash or python dropped the test silently and ctest
  then reported 100% over a smaller suite, which is the silently
  skipped step local-ci.sh refuses by name.

  One judgement inside that, worth stating because it is a deliberate
  narrowing of the finding. The python guard fires on UNIX only. Both
  python checks are platform-independent, so they have to run SOMEWHERE
  rather than everywhere, and Linux is where the pipeline runs them.
  Applied unconditionally it reddened the Windows leg, which has no
  python and had never run them -- an alarm with nothing behind it,
  over a check the Linux leg had just run. Verified both ways: 7/7 on
  Linux, and the Windows box still 4/4 with no new failing test
  registered.
  Correction (2026-09-02): the Windows verification claimed in the note
  above was not evidence when it was written. scripts/wintest-ci.sh
  archives a COMMIT, not the working tree -- its own header says so --
  and the run I cited was started before this change was committed, so
  it tested a tree without it.

  Re-run on 2026-09-02 against a HEAD that carries it: Windows still
  registers four tests and passes 4/4, so the elseif(UNIX) guard adds
  nothing there, which is what the claim said. The claim was right; the
  run behind it was not.

  The lesson is general and worth having here: on this project a
  Windows check is only about what has been COMMITTED.
  **Layman:** Two checks can silently not run, and a green test report looks the same either way.
  Kind: test.
  Source: review-code sweep 2026-08-31.

- ✅ [GHUB-0139] **Give check-code a .clang-tidy, and reconsider suppressing unusedFunction.**
  clang-tidy has no config in the tree, so its resolved check set is
  empty: it prints usage and exits without reading a file. Eight lanes
  reported findings in its territory -- narrowing conversions, signed
  char to cctype, integer overflow on restore, unguarded front() and
  pop_back(). Separately, cppcheck runs with unusedFunction suppressed
  on every run, and five lanes found dead public symbols that no tool
  therefore decided: forgetHistory in four games, Minefield::reset,
  SudokuGrid::clearMarks, Ai::freezesThisHand, Board::fullmoveNumber.
  Resolved (2026-09-02) for the .clang-tidy half. The findings it
  uncovers are GHUB-0170.

  The premise checked out exactly: with no config the check set
  resolves to empty, so clang-tidy printed its usage and analysed
  nothing, and every class eight lanes reported by hand came back the
  moment it had one -- 12 narrowing conversions, 9 signed char to
  <cctype>, 2 unchecked atoi.

  The set is chosen for defects rather than style, and the three
  families switched off were switched off after MEASURING them: 112 of
  the first run's 184 warnings, not one naming a defect. A fourth,
  misc-use-internal-linkage, is off because it is WRONG here -- 203
  warnings naming LOCAL VARIABLES, which cannot be made static or moved
  into a namespace at all. The counts and the reasoning are in the file.
  69 remain.

  WarningsAsErrors is deliberately empty. Nothing in CI runs clang-tidy,
  so promoting these would fail a build over findings nobody had
  triaged; that is the switch to throw once GHUB-0170 is worked through.

  The unusedFunction half is NOT this repository's to change --
  suppressing it is check-code's own invocation, not a setting in this
  tree. What it would have found was removed by hand under GHUB-0164:
  forgetHistory in four games, Minefield::reset and Ai::freezesThisHand.
  Two more it would have named are kept on purpose with a comment saying
  why, and one, GameView::lastStatus, was not dead at all.
  **Layman:** One of the three C++ analysers is analysing nothing at all.
  Kind: test.
  Source: review-code sweep 2026-08-31.

- ✅ [GHUB-0140] **Lock the fixes that landed without a regression test.**
  The audit added and proved red: the Canasta House-rule tails, the
  seat's own discards, the Pyramid save bound and Snake's turn queue.
  The rest went in without one, and these are the behavioural ones
  worth locking: the three engine games' stale-timer guard, the six
  save-deletion fixes, Hearts' trick lift and Next Hand action,
  FreeCell's supermove source column and its fan compression, and
  Sudoku's toolbar sync. The stale-timer guard is the one to write
  first -- it is the run's only CRITICAL class and its symptom was a
  deadlocked board.
  Progress (2026-09-02): the stale-timer guard is locked. Twelve
  checks in tests/uitest.cpp, one set per engine game: the player's
  move puts the game on the computer's clock, a move left standing is
  answered, and a move taken back before the timer fires leaves the
  board untouched and the turn still the player's. The wait is derived
  from the reply the engine on that machine just took, so nothing is
  held against a wall-clock or font-derived constant.

  Proven red on the real tree at the pre-87d97c0 state: chess reported
  "Computer played d2-d4" with White the human, reversi's discs went
  2-2 to 3-3, and draughts came back "you must take". Six checks red
  with expected-against-actual.

  Measured, and it changes what this locks: reverting EITHER guard
  alone leaves the test green, because either one on its own still
  stops the engine moving. So the checks are pinned to the behaviour --
  the engine never plays your move -- and not to a line. Removing one
  guard leaves the app correct and the defence in depth gone, and
  nothing would notice.

  The other fixes named here are still open.
  Resolved (2026-09-04): the remaining fixes are locked, in e81b141. Every
  check was proven red by reverting the fix it locks, running, and putting it
  back.

  The six save-deletion fixes are covered by ONE check rather than six,
  folded into the corpus restore that already runs: a game that has just
  loaded must still save something. That check found a seventh game on its
  first run, before any fix existed -- 2048, filed and fixed as GHUB-0177.
  Worth noting as evidence for the item's own premise: the shape was known,
  six instances were fixed, and the seventh was found only once something
  asked the question mechanically.

  Also closed: Hearts' Next Hand action, FreeCell's supermove source column
  (in the self-test, being a rules question), FreeCell's fan compression, and
  Sudoku's toolbar sync.

  One entry in this item's list could not be locked as written, and is not
  outstanding: Hearts' trick lift. That fix was reverted the same day for
  being wrong on Windows and refiled as GHUB-0147, which shipped with its own
  check that the caption never lands on a card at any window shape. This
  list predates the revert.

  FreeCellView gained deepestColumnBottom() and roomForColumns() -- the pair
  SpiderView already carries, added for the same stated reason: no rendered
  picture answers the question, because a card drawn under an opaque caption
  plate looks like one that is not there.

  One thing worth carrying forward. The Sudoku level assertion PASSED with
  the sync deleted, because the level is remembered in QSettings and a fresh
  view came up on Hard regardless. A check whose subject is also persisted
  has to reset the stored value first, or it is testing the setting rather
  than the restore.
  **Layman:** Some of the audit fixes have nothing stopping them coming back.
  Kind: test.
  Source: review-code sweep 2026-08-31.

- ✅ [GHUB-0163] **smallestCardWidth cannot tell a game with no cards from a game that forgot.**
  gameview.h: the base returns 0.0 and the header documents 0 as "a
  game that draws no cards" -- so the inherited value and a forgotten
  override are the same value, and cardsKeepTheirFaces skips that game
  without saying so. Its checked >= 6 floor is already met by the six
  games that do override it, so a fifteenth card game that forgets is
  caught by nothing and ships drawing faces too small to read. This
  sweep found the related half: Hearts DID override it and returned the
  wrong card, publishing a floor overstated by a factor of 0.9, and
  nothing could see that either. Return -1.0 from the base meaning "not
  answered", have a genuinely cardless game say 0.0 explicitly, and let
  the check fail on -1.
  Resolved (2026-09-02) exactly as prescribed. GameView's base answers
  -1.0 for "nobody answered"; the eight games that draw no cards say
  0.0 themselves; cardsKeepTheirFaces collects the -1s and fails naming
  them, instead of skipping past.

  The two values used to be the same, so a card game that forgot to
  override it was skipped in silence -- and the checked >= 6 floor was
  already met by the six that do, so nothing would have caught a
  fifteenth. Proven red by deleting one cardless game's override: the
  check fails and prints "unanswered: Snake".

  The six published floors are unchanged by this -- Solitaire 67.9,
  Spider 54.2, FreeCell 59.4, Pyramid 49.0, Hearts 47.2, Canasta 46.4,
  against the 46 px floor -- which is what says the reshuffle measured
  the same thing it measured before.
  Correction (2026-09-02): as with GHUB-0138, the "Windows leg 4/4"
  in the note above was taken from a run started before this change was
  committed, and scripts/wintest-ci.sh archives a commit rather than the
  working tree. Re-run afterwards on a HEAD carrying it: still 4/4.

  It would have passed either way -- Windows registers four tests with
  or without this -- so the figure never distinguished anything here.
  Recorded so the note is not read as stronger evidence than it is.
  **Layman:** The check that stops a card being drawn too small to read skips any game that forgets to answer it, silently.
  Kind: fix.
  Source: review-code sweep 2026-08-31.

- ✅ [GHUB-0164] **The last of the small findings, so the sweep leaves nothing unrecorded.**
  Everything the sweep found at LOW that no other item above carries.
  HUB: closeEvent stores state but never calls deactivate() on the
  current view, unlike showMenu and openGame; currentView() is a
  fourteen-entry string scan run on every statusChanged, including
  Pinball's per-frame ones.
  SCORES: names[qBound(0, difficulty, 2)] silently aliases an
  out-of-range difficulty onto the hard key, so a fourth Reversi level
  would share a stored best with the third.
  CANASTA ENGINE: dealFrom discards placeRedThrees' return where
  drawFromStock treats false as "stock ran dry"; meldableRanks can never
  return 3, so the four-black-threes finish -- the one ending
  goingOutNeedsADiscard exists to permit -- is never highlighted on the
  board, and the highlight is the affordance; freezeCardIndex can be -1
  while pileFrozen() is true after a restore, and the view consumes
  both.
  CANASTA VIEW: a click on an empty pile during Draw is a completely
  silent no-op where every other refusal explains itself; leaveEvent
  clears the two hover fields and not m_overButton; meldCardCentre
  allocates and sorts per call inside meldRankAt's double loop.
  DEAD SYMBOLS no tool decided, because cppcheck runs with
  unusedFunction suppressed: forgetHistory() in four games with zero
  callers including tests, Minefield::reset(), SudokuGrid::clearMarks(),
  Ai::freezesThisHand(), Board::fullmoveNumber(), Sound::volume() and
  setVolume(), GameView::lastStatus().
  Resolved (2026-09-02). Every finding has a disposition; two of them
  are deliberately not a code change and are named below rather than
  left looking like an oversight.

  FIXED. closeEvent now deactivates the view it is leaving, as every
  other page change does -- Pinball's ball could otherwise drain, and
  record a score, after the window was closed. The statusChanged
  filter compares against the stack's current widget instead of
  walking every entry comparing page names, which Pinball was driving
  once a frame. Scores' two key builders stop clamping an unknown
  level onto the last name, which made it SHARE that level's record; an
  unrecognised level gets a key of its own, wrong in name only and
  unable to corrupt a real one. dealFrom stops discarding
  placeRedThrees' return -- the existing short-stock guard covers the
  hands but not the replacements, and newGameFromStock can hand over
  exactly enough to deal and nothing spare. meldableRanks now offers
  rank 3 when the hand holds all four black threes, so the one finish
  goingOutNeedsADiscard exists to permit is marked; three checks in the
  selftest, the first proven red. A click on an empty pile during Draw
  says why instead of doing nothing. leaveEvent clears m_overButton,
  so the Lay Down button stops keeping its hover edge after the pointer
  has left the window.

  DEAD SYMBOLS. forgetHistory in four tables, Minefield::reset and
  Ai::freezesThisHand removed -- none had a caller anywhere, tests
  included. GameView::lastStatus() was listed as dead and IS NOT: the
  uitest reads it in six places. My first grep said otherwise because I
  truncated it with head; recounted without the pipe. SudokuGrid::
  clearMarks() was kept and given the caller that was duplicating it --
  set() wrote the same zero inline, so entering a digit now clears the
  marks through the one method that names the operation.

  KEPT ON PURPOSE, both now carrying a comment saying so.
  Sound::volume/setVolume are not dead: GHUB-0068's Preferences dialog
  names volume among the app-wide switches it will hold, so removing
  them would delete the API queued work needs.
  Board::fullmoveNumber() sits in a block of five position accessors,
  the other four of which are used, and is one of the six fields of the
  FEN this board reads; removing it alone leaves the position
  half-describable.

  NOT DONE, and why. freezeCardIndex can answer -1 while pileFrozen()
  is true after a restore -- the consumer degrades gracefully (no index
  matches, so no card is turned sideways) and the real fix is to stop
  the blob claiming it, which is GHUB-0127's job. meldCardCentre
  recomputing meldOrder per call was left alone: it is a hit-test and
  paint helper with no measured symptom, --bench cannot see it because
  a fresh deal has no melds, and CLAUDE.md's rule is to measure before
  and after rather than take one reading. Speculative surgery on it
  would be an orthogonal edit.
  **Layman:** The remaining minor items, written down so the list is complete.
  Kind: fix.
  Source: review-code sweep 2026-08-31.

- ✅ [GHUB-0170] **Work through the 69 findings clang-tidy can now see.**
  GHUB-0139 gave clang-tidy a config; this is what it then found. It
  had been resolving to an EMPTY check set, so none of this was ever
  reported -- which is why eight review lanes reported findings in its
  territory by hand.

  69 after tuning, and the tuning is recorded in .clang-tidy with the
  counts behind it. By class:

    12  narrowing conversions
     9  signed char handed to <cctype>
     7  misplaced widening cast
     6  throwing static initialisation (cert-err58-cpp)
     5  unchecked return value (cert-err33-c)
     4  virtual call during construction
     3  parameter passed by value that could be by reference
     2  uninitialised member
     2  integer division where a float was probably meant
     2  implicit widening of a multiplication
     1  vector growth inside a loop
    16  the remainder, one or two of a kind

  None is urgent and none was reachable by a player as far as the sweep
  found. The two worth reading first are the integer divisions and the
  narrowing conversions, since those are the classes that produce a
  wrong number rather than a slow one.

  Not to be done in one pass: the value of this list is that it now
  EXISTS and is reproducible with `clang-tidy -p build $(git ls-files
  'src/*.cpp')`. WarningsAsErrors is deliberately empty until the list
  is worked through, and that is the moment to turn it on.
  Resolved (2026-09-04): the list is at zero and WarningsAsErrors is on,
  which this item named as the moment. Two commits, 351bc43 and d02e390.

  The list re-measured at 75 rather than the 69 recorded here, on the same
  command. Not a regression: the earlier figure counted differently where a
  header warning repeats across translation units. Reproduce with
  `run-clang-tidy -p build -j 10 -quiet $(git ls-files 'src/*.cpp')` and
  count unique file:line:check, which is what the two commits worked from.

  Two classes were false positives here and neither was silenced by hand.
  The nine signed-char hits are all a range-checked qint8 off a save stream,
  where the check's own remedy -- cast to unsigned char first -- turns a
  rejected -1 into 255 and defeats the guard above it. The check is narrowed
  to ignore that typedef, and BOTH directions were verified: the readers go
  silent, the same field declared `signed char` is still caught. The nine
  unchecked returns are all fprintf to stderr, each now carrying a (void)
  cast, so the check stays live everywhere else.

  Real defects found on the way, both small and neither reachable by a
  player: Canasta's own card reader set ReadCorruptData and then cast the
  rejected value into Suit anyway, and Draughts' and Reversi's undo Snapshot
  left toMove uninitialised.

  Evidence: run-clang-tidy reports nothing and exits 0 with WarningsAsErrors
  set; ctest 9/9; the AI ladder unchanged to the digit against the
  2026-09-02 baseline, which is what says the dead-store removals and the
  collectJumps signature change moved no behaviour.

  Not done, deliberately. Nothing in CI runs clang-tidy, so the enforcement
  binds a manual run and nothing else -- wiring it into ci.yml costs runner
  time on every push and would land in scripts/local-ci.sh's gate too, so it
  is the owner's call rather than a tail on this item. No regression test was
  written for any of it: the fixes are either unreachable from a test
  (uninitialised members, static-initialisation order) or are the analyser's
  own job, and the analyser is now the guard.
  **Layman:** Turning the third analyser on found sixty-nine things worth looking at; none is urgent, and they should be worked through rather than left.
  Kind: fix.
  Source: GHUB-0139, measured 2026-09-02.

- ✅ [GHUB-0171] **The legibility threshold check could never run on Windows, and reddened master.**
  scripts/legibility-check.py --thresholds ran a three-stage `grep`
  pipeline through subprocess with shell=True. On Windows that shell is
  cmd.exe, which has no grep and read the pattern's `$)` as a command,
  so the check failed on every Windows CI run. Six consecutive pushes to
  master went red on that leg alone; Linux and the sanitiser job passed
  each time.

  Its own guard is why this was visible rather than silent: the runner
  refuses any exit status other than grep's 0 or 1, and refuses a
  non-empty stderr, precisely so a pipeline that could not run cannot
  report an unearned pass. It did exactly that, for six runs.

  Resolved (2026-09-02): the scan is Python now -- pathlib over
  src/**/*.{cpp,h} and one compiled regex per line -- so there is no
  shell, no grep and no quoting to differ between platforms. The three
  exclusions are unchanged in meaning: the leading character class still
  rejects 0x46 and 0.46, the kFaceMinWidth line is still dropped, and a
  line whose content starts with // is still a comment. Verified two
  ways: the new scan and the old grep agree on the current tree (both
  clean), and a probe adding kProbe = 46.0 alongside 0x46 and 0.46 to a
  source file was caught, with only the real violation reported.

  The "could not run" guard is kept in the form the new shape allows: a
  scan that finds no sources under src/ fails rather than reporting a
  clean tree.

  Not covered by scripts/wintest-ci.sh, which runs a subset of the
  ctest set.
  **Layman:** One of the automatic checks was written in a way only Linux could run, so every push to GitHub failed.
  Kind: fix.
  Source: in-session-2026-09-02.

- ✅ [GHUB-0182] **A newer clang-tidy than CI's pinned one reports findings the pinned one does not.**
  A local clang-tidy (LLVM 23) reports bugprone-signed-bitwise in
  minesweeperview.cpp's save and restore code -- the packed
  mine/revealed/flagged byte, both directions. CI pins clang-tidy 18 and
  is green, so this is not a CI failure and not a regression.

  CLAUDE.md § Releasing already predicts exactly this: the pin is
  deliberate, check families only grow, and whatever is installed
  locally is the stricter of the two. What it does not say is what a
  session should DO on finding one, and the standing handoff says a
  manual run must stay at zero -- so the two read as a contradiction at
  the moment it happens.

  Two things to settle, and the second is the owner's: fix the findings
  (the casts are mechanical), and decide whether "a manual run must stay
  at zero" means the pinned version or whatever is installed. Leaving it
  open costs the next session the same investigation.
  Widened (2026-09-06): the class is not confined to minesweeperview.cpp.
  The same bugprone-signed-bitwise finding appears in twenty48board.h,
  on its packed board words. Both are save/restore bit packing, which is
  where the pattern lives, so expect more of the same shape rather than
  two isolated cases. Sweep for it rather than fixing the two named.
  Scoped (2026-09-06): CI's tidy job analyses `src/*.cpp` only, so
  tests/ is not linted at all and its findings cannot redden CI. Under
  LLVM 23 tests/selftest.cpp reports dozens, most of them
  bugprone-random-generator-seed on fixed seeds -- which are DELIBERATE
  here and are what makes two runs comparable. Do not "fix" those. The
  item is about src/, and about which clang-tidy the zero is measured
  against.
  Resolved (2026-09-06), both halves. POLICY, owner's call taken
  2026-09-06: "a manual clang-tidy run must stay at zero" means CI's
  PINNED clang-tidy 18. Findings from a newer local clang-tidy are
  filed, not treated as breakage -- check families only grow, so
  measuring the rule against whatever is installed locally makes an LLVM
  upgrade break it with no code change, which is a rule nobody can
  follow. CODE: swept src/ under LLVM 23 as the item asked rather than
  fixing the two files it named. It found 33 bugprone-signed-bitwise
  across NINE files, not the two predicted -- cardart, canastaai,
  twenty48board.h, sudokugrid, sudokuview, minesweeperview, chessboard,
  heartsview, freecelltable. All fixed; a re-run reports zero. Three
  things the item did not predict. The signed operand is often the SHIFT
  COUNT rather than the value, so 1u << (d - 1) still fires and needs
  unsigned(d - 1). Canasta's "other team" idiom team ^ 1 was six of the
  sites; teamOf() is seat % 2 over seats 0..3, so 1 - team is the same
  value with no bitwise operator and no cast. And heartsview held a Qt
  alignment flag in an int, where the fix is the correct type
  (Qt::Alignment) rather than a cast -- that one then tripped
  bugprone-narrowing-conversions, since drawText takes int flags and
  QFlags converts to unsigned, so the narrowing is now spelled out.
  SCOPE: the sweep also found 9 performance-use-std-move in four files
  (heartsengine, heartsview, draughtsview, canastaengine). Deliberately
  NOT fixed -- owner's call: they sit on save/restore paths that run
  once, so the benefit is unmeasurable, and they are outside what this
  item named. A local run is therefore NOT at zero; it is at zero for
  bugprone-signed-bitwise. tests/ remains unlinted by CI and its
  fixed-seed findings stay untouched, as the item's own scoping note
  says.
  **Layman:** A stricter version of one of our code checkers finds things the version we run on the build server does not.
  Kind: fix.
  Source: in-session-2026-09-06, found while closing GHUB-0179.

## 1.0.0 — released 2026-09-08

- ✅ [GHUB-0053] **The build asks the compiler for no help at all — not a warning, not a guard.**
  `CMakeLists.txt` sets `CMAKE_CXX_STANDARD 20` and stops. There is no `-Wall`, no
  `-Wextra`, no `/W4`, no `-Werror`, and no hardening flags anywhere in the tree.
  The CI job configures `-DCMAKE_BUILD_TYPE=Release` and builds; that is the whole
  of what the toolchain is asked to do.

  Two separate things follow, and the first is worth more.

  **Warnings are the cheapest bug detector there is, and this build has none.**
  Uninitialised reads, sign-compare mistakes, a switch that quietly stopped
  covering an enum after a game was added, a shadowed variable — the compiler
  finds all of them for free, and none of them is being asked about. In a
  codebase that has already been bitten by a name colliding with the `slots` macro
  and by `M_PI` not existing on MSVC, the toolchain is demonstrably paying
  attention; it just has not been asked to speak. `-Wall -Wextra` on GCC and
  `/W4` on MSVC, with `-Werror` in CI only, so a local build stays workable while
  the gate stays honest.

  **Hardening flags are the second half and are pure defence in depth.**
  `-D_FORTIFY_SOURCE=3`, `-fstack-protector-strong`, `-fPIE`,
  `-Wl,-z,relro,-z,now` on the Linux build; `/GS`, `/DYNAMICBASE`, `/guard:cf` on
  MSVC. None of them fixes a bug — they decide whether a bug that does exist turns
  into a crash or into something worse, in a binary being handed to people who
  cannot inspect it. A distribution package gets most of this automatically from
  the distro's own build flags, which is one more reason GHUB-0044 is worth doing;
  the AppImage and the portable zip get whatever this file asks for, and today it
  asks for nothing.

  Expect the first `-Wall -Wextra` run to be noisy across twenty-odd view files.
  That is the finding, not an obstacle to it.
  Resolved (2026-09-07). Both halves, with one deliberate gap.

  Warnings: `-Wall -Wextra` on GCC, `/W4` on MSVC, on for every build.
  Fatal only under the new `-DGAMESHUB_WERROR=ON`. `ci.yml`'s matrix sets
  it ON for Linux and OFF for Windows -- the Windows half is GHUB-0185,
  filed rather than guessed, because the wintest box was off today and
  `/W4` is a set nobody here has read.

  The bullet predicted noise "across twenty-odd view files" and that was
  wrong: GCC found three things, all real. A dead `isNoisy()` in chessai
  that `legalCaptures()` had inlined, and two `Wall` aggregates leaving
  `kickFace` unwritten. Clang, through the tidy leg, then found six dead
  constants -- and one of those was worth the whole exercise: a file-local
  `kMaxRedeals` in pyramidview beside the `PyramidTable::kMaxRedeals` the
  rules actually enforce. Two copies of one number, and the dead one is
  the one a future edit would have found first.

  Hardening, release builds, non-sanitizer only: stack protector,
  _FORTIFY_SOURCE=3, full RELRO, non-executable stack, PIE; /GS,
  /guard:cf, /DYNAMICBASE on MSVC. Skipped under GAMESHUB_SANITIZE, since
  ASan instruments the same paths.

  Verified on the binary with readelf, not inferred from the flags, and
  that mattered: CMAKE_POSITION_INDEPENDENT_CODE alone compiles -fPIE and
  links no -pie, so the first build came out ET_EXEC while canary, RELRO,
  NX and FORTIFY all passed. check_pie_supported() (CMP0083) is what makes
  the link flag appear. Final readelf: DYN, full RELRO, non-exec stack,
  __stack_chk_fail present, five __*_chk symbols.

  One repair to `scripts/local-ci.sh` that this change forced. It fails
  closed on any `${{ }}` it cannot evaluate, which is right, so the new
  matrix expression stopped the Configure step from running locally at
  all. It now resolves `${{ matrix.<key> }}` from the workflow's own Linux
  row -- reading the matrix rather than keeping a second copy of it -- and
  still refuses everything else.

  Not changed, and not mine to change: the nine performance-use-std-move
  findings a local clang-tidy reports. Same nine before and after, all in
  files this item did not touch, and they stand by owner's call.
  **Layman:** The compiler can spot whole classes of mistake and add cheap protections to the finished program, and this build turns none of it on.
  Kind: security.
  Source: in-session-2026-08-20.

- ✅ [GHUB-0054] **A downloaded release cannot be checked against what the workflow actually built.**
  `release.yml` publishes an AppImage and a zip and nothing else. No checksum
  file, no signature, no build provenance. Someone who downloads either one has
  exactly GitHub's word for it, and no way to notice if a re-uploaded asset,
  a mirror, or a link posted somewhere else hands them something different.

  GHUB-0043 puts an Ed25519 signature on the AppImage, which is the same
  machinery, but it solves a different person's problem: it lets the *app* refuse
  a bad update. It does nothing for the person downloading by hand from the
  releases page, and it does not cover the Windows zip at all. Doing both from one
  key is the sensible shape, and the two items should land in that order — the key
  and the signing step arrive with the updater, and this one extends them to every
  published artifact plus a `SHA256SUMS` file the README can point at.

  The cheaper half is worth taking on its own even if signing slips.
  `actions/attest-build-provenance` gives a signed, publicly verifiable statement
  of which workflow run, which commit and which repository produced each file,
  verifiable with `gh attestation verify`, with no key to generate, guard or lose.
  It is a few lines in the `publish` job and it needs `id-token: write` and
  `attestations: write` scoped to that job only — which the workflow's existing
  per-job permissions block makes natural rather than awkward.

  Both halves want a line in the README saying how to check a download, since a
  checksum nobody is told about protects nobody.
  Resolved (2026-09-07): the cheap half, and only that.
  actions/attest-build-provenance runs in release.yml's publish job over
  both downloaded artifacts, before gh release create, with id-token:
  write and attestations: write scoped to that job. The README's Download
  section says how to check a file with gh attestation verify, and says
  that 0.6.0 and earlier carry no record. That discharges this item's
  condition in versioning-overrides.md section 2 -- a downloaded release
  can now be checked against what the workflow built.

  NOT taken, deliberately: the Ed25519 signature and the SHA256SUMS file.
  Both want GHUB-0043's key, GHUB-0043 is not a 1.0 condition, and this
  was kept off that path.

  Unproven until a tag is pushed: the step runs only on a release, and
  nothing on this machine can exercise it. A failure there fails the job
  before gh release create, so nothing is published and the recovery is
  the existing one -- delete the tag.

  docs/specs/GHUB-0025-downloadable-builds.md was amended to record the
  step and the two permissions. No review gate: an amendment recording
  what was built re-arms nothing.
  **Layman:** There is no way for someone to confirm the file they downloaded is the one your build produced and not something altered on the way.
  Kind: security.
  Source: in-session-2026-08-20.

- ✅ [GHUB-0153] **Canasta's table has several layout figures that do not survive a change of shape.**
  canastaview.cpp, all MEDIUM, none fixed. The hover lift disagrees
  between the hit test and the painter, so the top sixth of a card you
  can see is not clickable and a strip of felt below it is. The four
  human* entry points have no animating() guard, where mousePressEvent
  does -- Space is bound to Meld, so pressing it mid-flight can draw one
  card in two places. cardsFitTable is false at reachable window sizes,
  because the horizontal inset is driven by the SMALLER dimension, so a
  taller window shrinks the usable width. A discard that freezes the
  pack flies flat to the pile centre and then jumps and rotates. Two
  fonts inherit bold from the previous painter against evident intent.
  The score plate's width tracks table width while its font tracks
  height (+53% against +5.4% between two reachable shapes). The CANASTA!
  flourish is the only string sized in POINTS, scaled from width, drawn
  into a pixel rect that clips. And suppressed() skips the ring and
  badge along with the card, so a whole canasta vanishes while one card
  flies to it.
  Resolved (2026-09-08). All eight, each verified against the source
  before it was touched.

  The hand's hit test now runs two passes: where a card IS drawn, then
  where it RESTS. The painter raises a card on hover as well as on
  selection and the test knew only about selection, so the top of a raised
  card was dead and a strip of felt under it was live. Matching the drawn
  position alone would flicker -- the pointer that raised a card is then
  below it, which drops it, which raises it again -- so the resting slot
  is a fallback rather than the answer.

  humanDraw, humanTakePile, humanMeld and humanDiscard all refuse while
  anything is flying. mousePressEvent always did; Space and Return reach
  humanMeld and humanDiscard straight from the toolbar actions, past it.

  kLegibleMinimum is 908x656, not 900x656. The width term was solved
  against the inset at the minimum HEIGHT, and tableRect() insets by 2.2%
  of the shorter side -- so once a window is taller than it is wide the
  shorter side is the width and the table loses width as the window grows.
  Solved against that worst inset (0.072 x 0.956 x width) it needs 904.
  Measured before the change: cardsFitTable() was false at 900x1000, which
  is the shape the README promises fits beside your work, and at 900x1400.
  The floor and kMeldScale are untouched and Canasta's smallest meld card
  is still 46.4 px, because the height term is what binds at the minimum.

  flyToPile aims a freezing discard at freezeCardCentre() and turns it to
  90 degrees on the way. It flew flat to the pile's centre and then jumped
  sideways and rotated on landing.

  The score plate's height is capped against its own width. The width came
  off the table's width and the height -- which is what the type is sized
  from -- off the table's height, so a tall narrow window gave a narrow
  plate carrying very large type. Photographed at 908x1400 before the fix:
  the team's name and its opening requirement, which share a row, printed
  on top of one another ("You &pNoertdh"). The cap does not bite at either
  shape the source already documents.

  The CANASTA! flourish is sized in pixels from the band it is drawn into,
  with TextDontClip. It was the one string on this table sized in POINTS,
  and from the table's WIDTH -- so what decided whether the word fitted was
  the screen's point-to-pixel ratio, which is not this code's to know.

  paintScores' title font and paintSummary's body font say setBold(false)
  rather than inheriting whatever the last painter left on p.

  paintCanastaStack suppresses the CARD only. It was skipping the ring and
  the badge with it, so a whole finished canasta blinked out of the stack
  while one card flew to it. The meld row beside it already suppressed per
  card and kept its ring.

  Seen, not just reasoned about: seeded --shot at 908x656, 908x1400 and
  1600x700, before and after. Full ctest green, built with
  GAMESHUB_WERROR=ON.

  Test: the cardsFitTable sweep in tests/uitest.cpp asks at six reachable
  shapes rather than at the minimum alone, which is what hid this. Seen red
  at 900x1000 and 900x1400 against the unraised constant. The other seven
  are painting and hit-testing with no offscreen assertion available; the
  shots are the evidence and they are named above.

  Not taken: at 908x656 the "stock 22" plate appears to overlap the bottom
  edge of the stock and discard cards by a few pixels. Seen in the shot,
  not measured, so it is recorded here as an observation rather than filed
  as a finding.
  **Layman:** A few numbers on the Canasta table are sized against the wrong dimension, or inherit a style from whatever was drawn before.
  Kind: fix.
  Source: review-code sweep 2026-08-31.

- ✅ [GHUB-0154] **Canasta's rules dialog runs the clock, does not scroll, and syncs its toolbar by text.**
  canastaview.cpp. The dialog is modal for input but m_timer is never
  stopped, so tick() keeps driving aiHalfTurn on the three computer
  seats at kAiPause -- a slow read of a 27-row form can let the hand
  finish unwatched, which is the situation deactivate()'s own comment
  says the computers must stop for. That form has no QScrollArea: 27
  rows plus a 3-line label and a button box is past the 768px floor
  GHUB-0017 names, and a QDialog does not scroll. applyRules() neither
  calls trackCanastas() nor refresh(), so lowering canastaSize mid-hand
  turns melds into canastas the paint order does not know about; it
  also announces a rule-set change when only the TARGET moved.
  restoreState syncs the toolbar by comparing QAction::text() against
  untranslated literals, so adding tr() -- which the Qt standard
  requires -- breaks the sync silently.
  Resolved (2026-09-08). All five, verified against the source first.

  The clock. Both modal dialogs now run under a HoldTheClock guard, which
  stops m_timer for the life of the dialog and restarts only what it
  stopped -- so a dialog opened on an already-stopped table leaves it
  stopped. deactivate()'s own comment was already the rule: the computers
  stop when nobody is watching, and a dialog on top of the table is that.

  The form scrolls. The House rules rows sit in a QScrollArea inside the
  dialog, capped at the same height the Rules in force panel beside it
  uses. The cap is a number rather than a screen query on purpose -- a
  headless runner reports a screen this dialog will never open on.

  applyRules() calls refresh() rather than update() alone, so a lowered
  canastaSize reaches trackCanastas() and the paint order knows which
  melds became canastas. It re-baselines m_canastasShown first: a rule
  change turning melds into canastas is a fact, not the player completing
  one, and without that the flourish and its sound fired on a settings
  change.

  It also takes a Changed argument, so picking a new target announces the
  target instead of claiming the rule set moved. RuleSet is the default,
  so the three rule-set routes are untouched.

  restoreState matches objectName() rather than QAction::text(). That was
  the finding with no symptom today and the worst failure mode: the labels
  are what the player reads, the Qt standard asks for tr() around them,
  and adding it would have broken every comparison silently -- a toolbar
  claiming a rule set, a target and a level the resumed game is not
  playing.

  Test: canastaToolbarSurvivesTranslation in tests/uitest.cpp. It replaces
  every label before restoring, and sets the stored settings to the
  opposite of the save first, so the resumed toolbar comes up wrong and
  the restore has to correct it. Proved red on the unfixed code -- four
  assertions failed -- then green. Full ctest green, built with
  GAMESHUB_WERROR=ON, clang-tidy clean on the file.

  The sweep found the same text-matching shape live in chessview,
  klondikeview and spiderview. Filed as GHUB-0186 rather than fixed here.

  Not taken: the House rules dialog does not honour the legibility switch,
  where the Rules in force panel beside it does. Outside what this item
  names, and it is a settings form the owner reads slowly, so it wants its
  own decision rather than riding along on a bug fix.
  **Layman:** The House rules window can let a whole hand play out behind it, runs off the bottom of a small screen, and is wired up in a way that translating the app would break.
  Kind: fix.
  Source: review-code sweep 2026-08-31.

- ✅ [GHUB-0029] **cardart.h says it serves three games; it serves six.**
  The header comment on src/cards/cardart.h reads "Shared card drawing
  for Klondike, Spider and Hearts, so the three games look like one deck
  rather than three." Six game views include it: canasta, freecell,
  hearts, klondike, pyramid, spider — confirmed by
  `grep -rl cardart.h src --include=*.cpp` minus cardart.cpp itself.

  Trivial, and filed rather than fixed in passing because it surfaced
  during a documentation review, which does not edit code. It matters a
  little more than a normal stale comment: GHUB-0017 makes this file the
  home of kFaceMinWidth, the threshold all six games must compute
  against, so a reader arriving there to understand that constant is
  told the wrong set of callers on the first line.

  Fix is one line. Worth folding into the first GHUB-0017 commit that
  touches cardart.h rather than taking a commit of its own.
  **Layman:** The comment at the top of the shared card-drawing file names the wrong games.
  Kind: doc-fix.
  Source: in-session-2026-08-13 (found building the GHUB-0017 review packet).
  Resolved (2026-09-07): the comment now names no set of games at all,
  so the same staleness cannot return. Six views include the header --
  canasta, freecell, hearts, klondike, pyramid, spider -- confirmed
  against the tree before the edit rather than taken from this bullet.

## 1.1.0 — Play without a mouse

Shipped 2026-09-27. The four board games play from the keyboard, and a light
shows whose turn it is. The release also carried the Qt bump and a current
README screenshot.

- ✅ [GHUB-0193] **The downloads bundle Qt 6.8.3, which Qt's own advisory list names.**
  Found by the first run of GHUB-0055's release-checklist step, 2026-09-13.
  https://wiki.qt.io/List_of_known_vulnerabilities_in_Qt_products names 6.8.3
  in advisories fixed by 6.8.4 and later. The open-source mirror stops the 6.8
  line at 6.8.3 (download.qt.io/online/qtsdkrepository/ lists qt6_690 onwards
  and no qt6_684), so staying on 6.8 is not a route: the bump is to a newer
  minor.

  Exposure today looks nil, which is why this is planned rather than urgent.
  The app links Widgets, Multimedia and Concurrent (CMakeLists.txt's
  find_package). Each advisory against 6.8.3 is in a part of Qt it does not
  link (Network, SVG, XML, Quick, NFC, Core5Compat) or needs outside input it
  does not read (an image, markdown, a data: URL). SECURITY.md § Bundled Qt
  records the check.

  The candidate is 6.11.2. This machine already builds and tests against it
  (qmake6 --version), so the suite is known green there on Linux. The mirror
  carries qt6_6112_msvc2022_64 for Windows. With GHUB-0055 the change is one
  QT_VERSION line in each workflow.

  The risk is the release path. release.yml runs only on a tag, so a Qt bump
  that breaks linuxdeploy-plugin-qt or windeployqt is found by the next
  release and nowhere earlier. CI's two build legs cover the compile and the
  tests, not the packaging. Worth either a throwaway pre-release tag or a
  workflow_dispatch trigger on release.yml before the bump lands.
  Progress (2026-09-21): the PIN is bumped and on master in de2afe3 --
  one QT_VERSION line in each workflow, 6.8.3 to 6.11.2. Qt's list of
  known vulnerabilities was re-read that day and does not name 6.11.2 as
  affected; the advisories that mention it name it as the release that
  fixes them. SECURITY.md section Bundled Qt carries the check and
  replaced the previous one. ctest 11/11 green here, which is a real
  signal for the Linux leg because this machine's system Qt is 6.11.2.

  NOT shipped, deliberately. The sign is the DOWNLOADS carrying a Qt no
  advisory names, and the downloads are built by release.yml, which runs
  only on a tag. So this closes at the next release and not before.

  Two things unverified when this note was written. The CI run for
  de2afe3 was still in progress -- the Windows leg is the open question,
  since nothing local drives MSVC and install-qt-action has to have
  6.11.2 for msvc2022_64. And the packaging path is untouched by CI:
  linuxdeploy-plugin-qt and windeployqt do not see the new Qt until a
  tag. The item's own risk paragraph names that, and its suggestion
  stands -- a workflow_dispatch trigger on release.yml, or a throwaway
  pre-release tag, before the next real release relies on it.
  Owed before 1.1.0 is cut (found 2026-09-24): CHANGELOG.md's
  [Unreleased] says nothing about this bump. It needs a Security entry
  saying the downloads now bundle Qt 6.11.2 in place of 6.8.3, which
  Qt's advisory list names. Without it, the release closes this item
  with no user-facing record that it happened.
  Progress (2026-09-25): the Windows CI leg has been red on every
  push since de2afe3. aqtinstall 3.3.0, the newest release, fails with
  "Failed to locate XML data for Qt version '6.11.2'". From 6.11 Qt keeps
  Windows packages under qt6_6112/qt6_6112_msvc2022_64/, not under
  qt6_6112/qt6_6112/. Linux kept the old layout, so only Windows broke.
  The fix is aqtinstall PR 1000, merged upstream and unreleased.
  Reproduced locally: 3.3.0 cannot list 6.11.2 for Windows, and upstream
  commit 076e165980 lists it with qtmultimedia. Both Windows install
  steps, in ci.yml and release.yml, now pin that commit through
  install-qt-action's aqtsource input. release.yml's Windows step would
  have failed the same way at the 1.1.0 tag.
  Progress (2026-09-25): the release-path risk this item named is
  retired. release.yml gained a workflow_dispatch trial run, which the
  owner chose that day. It builds, tests and smoke-tests both downloads
  and publishes nothing. Its first run found an AppImage fault (missing
  xcb libraries, fixed in 7ddc339). Its second, 36112765363 at 7ddc339,
  passed both downloads on Qt 6.11.2. The Windows CI leg is green again
  too. What is left: cut 1.1.0, which ships the new Qt and closes this
  item. The changelog's Security entry is already in [Unreleased].
  Progress (2026-09-25): moved to 6.11.3 in 62486dd before cutting
  1.1.0. Qt's list now names 6.11.2 (CVE-2026-79680, Qt VNC Server,
  fixed in 6.11.3; this app does not link that module). Owner chose to
  bump first. CI run 36132228456 and trial release 36132236685 then
  failed at Install Qt on every leg: aqt reports ChecksumDownloadFailure.
  download.qt.io serves each 6.11.3 package and its .sha1, but the
  .sha256 aqt fetches returns 404. The same file for 6.11.2 returns 200,
  so the server has not finished publishing 6.11.3's checksums. Owner's
  call: wait for Qt, keep the checksum check on, then re-run CI and the
  trial release before the cut. Master is red until then.
  Progress (2026-09-25, 17:24): the .sha256 for the Linux 6.11.3
  multimedia package now returns 200 (since 15:03); the Windows one
  (qt6_6113_msvc2022_64, qt.qt6.6113.addons.qtmultimedia.win64_msvc2022_64)
  still returns 404. Resume when both are 200: gh run rerun 36132228456,
  and trigger a fresh trial release (gh workflow run release.yml).
  When both are green, cut 1.1.0 with cut-release, and in the release
  commit: flip this item shipped; move its id from the bullet's prose
  onto the bullet line ("in place of 6.8.3** (GHUB-0193)"); add
  "**Theme:** Play without a mouse" (the section name in the release
  plan) at the top of the 1.1.0 changelog section. Pre-flight already
  done that day: 13 bullet-line ids all shipped, no v1.1.0 tag or
  release exists, aqtinstall has no release past 3.3.0, and SECURITY.md
  records the Qt check. After publishing, message the
  ants-projects-hub-website session that 1.1.0 is out; it was promised.
  Resolved (2026-09-27): Qt published 6.11.3's Windows .sha256 files.
  CI 36319021610 (all five checks) and trial release 36319025616
  (verify, AppImage, Portable zip) passed at 900ceb4 on Qt 6.11.3.
  Ships in 1.1.0.
  **Layman:** The downloads carry an older copy of Qt with published security fixes it does not have; none reaches this app today, but SECURITY.md promises the upgrade.
  Kind: security.
  Source: in-session-2026-09-13.

- ✅ [GHUB-0028] **The README's screenshot is from a six-game build.**
  docs/hub.png shows Reversi, Minesweeper, Solitaire, Spider, Hearts and
  Pinball, over a status bar reading "Six games. Pick one." It is the
  first thing anyone sees on the repository page, and it undersells the
  collection by eight games. Everything else in README.md was brought up
  to date on 2026-08-12; this was not, because it cannot be.

  No session on this machine can replace it unaided. The existing image
  is a real desktop capture, with KDE window decorations and a shadow,
  and the offscreen platform an agent can drive produces no decorations
  and cannot be screenshotted the same way. Two routes, and the choice is
  the owner's: either he captures the hub himself and drops the file at
  docs/hub.png, or the app gains a small --screenshot <file> option that
  grabs its own window, which is one QWidget::grab plus a save and would
  also make future refreshes a single command.

  Worth doing either way when a game is added, since the same staleness
  returns silently: nothing checks that the picture matches the tile
  grid, and no test can, so it is a standing manual step.
  **Layman:** The picture at the top of the README shows six games when there are fourteen.
  Kind: doc-fix.
  Source: in-session-2026-08-12.
  Owner's call (2026-08-12): parked, neither route taken. Asked
  directly which of the two the bullet offers he wanted — capture it
  himself, or a --screenshot option — and the answer was to leave it for
  now and let the README keep the six-game picture. So the --screenshot
  option is NOT declined on its merits, it is simply unbuilt; if this is
  picked up later both routes are still open. Stays 📋.
  Progress (2026-09-07): the second route this bullet offers now exists,
  built for something else. --shot photographs the hub with no --game at
  all, so one command produces a current tile grid:
  QT_QPA_PLATFORM=offscreen ./build/gameshub --shot docs/hub.png --size
  1200x1100. Run today at 1200x900 and inspected: the grid is current, the
  status bar reads "14 games. Pick one.", and only the last row is cut off,
  which a taller --size fixes.

  What has NOT changed is the reason it was parked. The shot is offscreen,
  so it has no window decorations and no shadow, and the committed
  docs/hub.png is a real desktop capture that has both. So the open
  question is how the owner wants the picture to look, not whether
  anything can produce one. Left 📋 pending that.
  Owner's call (2026-09-21): UNPARKED, and the route is --shot.
  Generate docs/hub.png with the app's own screenshot flag and accept
  that it has no window decorations and no drop shadow, unlike the real
  desktop capture committed there today. He was offered four routes and
  picked this one: capturing it himself, --shot as-is, --shot with a
  frame composited on afterwards, and leaving it parked.

  So the open question this bullet recorded on 2026-09-07 -- "how the
  owner wants the picture to look" -- is answered. Flatter is fine.

  The command is the one this bullet already names:
  QT_QPA_PLATFORM=offscreen ./build/gameshub --shot docs/hub.png
  --size 1200x1100. Check the last row of tiles is not cut off; 1200x900
  cropped it.

  NOT DONE as of 2026-09-21. The file still shows six games.
  Resolved (2026-09-25): docs/hub.png regenerated with
  QT_QPA_PLATFORM=offscreen ./build/gameshub --shot docs/hub.png
  --size 1200x1260, run with XDG_CONFIG_HOME pointed at an empty scratch
  directory so no stored setting reached the picture. 1200x1100 still cut
  the last row; 1200x1260 shows all fourteen tiles and no scrollbar. The
  status bar reads "14 games. Pick one." The staleness this bullet warns
  about returns with the next game, so re-run the same command then.

- ✅ [GHUB-0168] **Ten games can only be played with a mouse.**
  Split out of GHUB-0132, whose accessible-name half shipped. This is
  a feature with design choices in it, not a sweep fix, and pretending
  otherwise is how it would get built badly.

  TEN, not the nine the sweep listed -- Hearts has no keyPressEvent and
  no focus policy either. Measured across every view: only Pinball,
  Snake, Sudoku and 2048 have both. Canasta, Chess, Draughts, FreeCell,
  Hearts, Klondike, Minesweeper, Pyramid, Reversi and Spider have
  neither, and HubWindow::openGame calls setFocus() on them, which does
  nothing under the default NoFocus policy.

  Two groups, and they are not the same problem.

  The four board games -- Chess, Reversi, Draughts, Minesweeper -- share
  one shape: a cell cursor, arrow keys, Space or Return to act. Sudoku
  already does exactly this and is the pattern to copy rather than
  invent. Tractable, and the bigger win per line.

  The card games -- Klondike, Spider, FreeCell, Pyramid, Canasta -- and
  Hearts are harder, because their input is drag-and-drop and a keyboard
  equivalent needs a source-then-target model that does not exist yet.
  Canasta is the sharpest case: its Space and Return shortcuts are
  already written and are gated on a selection only a mouse can make, so
  they cannot be reached at all today.

  Open for the owner, and worth deciding before any of it is built:
  what the cursor looks like, whether it answers the legibility switch,
  and whether the card games get the same treatment or a different one.
  Doing the four board games first would be a sensible first slice.
  Owner answered every open question on 2026-09-21. This bullet said
  these were "open for the owner, and worth deciding before any of it is
  built"; they are decided, and nothing here is waiting on him.

  FIRST SLICE: the four board games -- Chess, Reversi, Draughts,
  Minesweeper. Chosen over the card games and over all ten at once,
  because they share one shape and Sudoku already implements it.

  THE CURSOR: a thick gold outline on the cell, in the same gold as the
  turn light so the two read as one system, and THICKER under the Large
  switch. Chosen over a filled tint (sits under the piece and makes the
  piece harder to read) and over a ring plus corner brackets (crowds the
  piece on a small board).

  NO SPEC, owner's call. spec-format.md § 1 fires twice here -- four
  subsystems, and a real design choice this bullet names itself -- so a
  spec was owed and was declined deliberately, on the grounds that
  Sudoku is a working precedent to copy and the three design questions
  were already answered. Offered a build-one-first middle route and
  declined that too. Do not re-open this as an oversight.

  NOT YET DECIDED, and still genuinely open: whether the CARD games get
  the same treatment or a different one. That is the half GHUB-0069
  shares, and it was not asked because the first slice does not need it.

  NOT STARTED. No code written for this item as of 2026-09-21.
  Sudoku's keyPressEvent is the pattern: a row/column cursor, arrow keys
  clamped to the board, Space or Return to act, and Qt::StrongFocus set
  in the constructor. Note HubWindow::openGame already calls setFocus()
  on every view, which does nothing under the default NoFocus policy --
  so the focus policy is the one line that makes the rest reachable.
  Progress (2026-09-21): FIRST SLICE SHIPPED -- Chess, Reversi,
  Draughts and Minesweeper. Each sets Qt::StrongFocus in its
  constructor, holds a row/column cursor, clamps the arrow keys to the
  board and acts on Space or Return. Chess and Draughts take Escape to
  put a lifted piece back down; Minesweeper takes F, because the mouse
  flags with the right button. Mouse and keyboard go through one
  function per game -- playAt, pressSquare, pressSquare, digAt -- and a
  click moves the cursor, so the two paths cannot disagree about where
  you are. Theme::paintCellCursor draws the cue for all four, in the
  turn light's gold with a dark hairline along each edge of the band:
  gold on a pale square is nearly the same colour, so the band alone
  vanishes on half of Chess and half of Draughts. It has two floors
  rather than one, because Minesweeper's Expert cells are small enough
  that a single floor left the legibility switch drawing the same
  cursor it drew with the switch off.

  The cursor is SAVED, which the brief did not ask for and which is the
  one thing here worth a second look. The render-equality checks in
  tests/uitest.cpp compare a restored game against the original pixel
  for pixel, and an unsaved cursor breaks them. Sudoku has always saved
  its own. So the blob version of each of the four went up by one, the
  cursor is appended last, and every earlier version still loads with
  the cursor left where a fresh game puts it -- a migration on the
  route docs/standards/versioning-overrides.md section 1 and GHUB-0169
  already took, not a break. tests/saves/ is untouched and restores
  green.

  Two checks in tests/uitest.cpp read a draughts blob positionally -- a
  whole-blob equality and a last-byte read -- and both meant the
  POSITION rather than the bytes. Both now strip the trailing cursor
  and say why.

  boardsTakeTheKeyboard in tests/uitest.cpp asserts the focus policy on
  all five keyboard-playable views, the arrow clamp, Space on each of
  the four, Escape on Chess, and F on Minesweeper. ctest 11/11 green.

  STILL OPEN, unchanged and still the owner's: whether the card games
  -- Klondike, Spider, FreeCell, Pyramid, Canasta -- and Hearts get the
  same treatment or a different one. GHUB-0069 shares that answer. Not
  asked, because the first slice did not need it.
  Owner's call (2026-09-21), answering the question this item left
  open: the card games and Hearts take the SAME scheme as the boards, not
  a different one. An arrow-key cursor stepping left and right between
  piles and up and down within a fanned column, Space to lift a card and
  Space again to drop it, so there is one thing to learn across all
  fourteen. GHUB-0069 shares that answer and is settled by it. Not
  started; the first slice's four boards are unaffected.
  Progress (2026-09-27): KLONDIKE done, the first card game. Cursor
  is {column, depth}: depth -1 is the top row (stock, waste, four
  foundations; the cursor steps over the empty third column), any other
  depth is a face-up card in that tableau column. Space deals from the
  stock, lifts a card and the run under it, and drops on the pile under
  the cursor. A refused drop keeps the run in hand; a drop on its own
  pile, or Escape, puts it back. The rules core's lift()/drop*()/putBack()
  take both the drag and the keyboard. A mouse press puts back a
  keyboard-held run first. The cursor is in the save: blob v2, and v1
  still loads with the cursor on the stock. boardsTakeTheKeyboard part 4
  builds a king-and-queen table from a v1 blob and plays it by keyboard;
  the save check was proved red by breaking the write. docs/design.md
  The game contract records it. Left: Spider, FreeCell, Pyramid,
  Canasta, Hearts.
  Progress (2026-09-27): SPIDER done. Cursor {column 0-9, depth};
  column 10 is the stock (Right past the last column), where Space deals
  a row. No top row: Up/Down move only along the same-suit run a column
  can give up. SpiderView::dropHeldOn is now the one drop for drag and
  keyboard, completion flight included; the drag puts back a refusal,
  the keyboard keeps holding. Blob v2 saves the cursor; v1 still loads.
  boardsTakeTheKeyboard part 4 builds a 6 / 5-4 / 9 one-suit table from
  a v1 blob. Mutations proved red: breaking the cursor write, and making
  a refusal put the run back. ctest 11/11. Left: FreeCell, Pyramid,
  Canasta, Hearts. GHUB-0069 (click-to-place) is not started; it would
  reuse pressAtCursor/dropAtCursor's shape in each view.
  Progress (2026-09-28): FreeCell done. Klondike's {column, depth}
  cursor, with depth -1 on the cells (columns 0-3) and foundations (4-7).
  FreeCellView::dropHeldOn is the one drop for drag and keyboard;
  settleForChange() puts a held run back before Undo, New Deal, leaving
  and the Large play switch. Save blob v2 carries the cursor; v1 loads.
  boardsTakeTheKeyboard part 4 covers it on a hand-built v1 table, and
  seven mutations each turned their check red. Left: Pyramid, Hearts,
  Canasta.
  Progress (2026-09-28): PYRAMID done. Pyramid pairs rather than moves,
  so Space picks: it picks the first card of a pair, takes the pair on
  the second, takes a King alone, and deals on the stock. Escape or
  Space on the picked card puts it down. Owner's calls 2026-09-28: the
  cursor stops only on a card that can be taken (plus the stock, and the
  waste while it holds a card), and a fresh deal starts it on the bottom
  row's first card. An arrow goes to the nearest stop that way, row
  first. PyramidView::pressAtCursor is the one press for mouse and
  keyboard. Nothing is ever lifted, so there is no settleForChange().
  Save blob v2 carries the cursor; v1 loads. boardsTakeTheKeyboard
  covers it on a hand-built v1 table, and eight mutations each turned
  their check red. The same commit fixes a flaky FreeCell undo check:
  the painted cursor can come back one card higher after Undo on some
  deals. Left: Hearts, Canasta.
  Owner's calls for HEARTS (2026-09-28), not yet built. The cursor walks
  EVERY card in the hand, dimmed ones included, so the hand can be read
  slowly; Space on a card that cannot be played says why rather than
  doing nothing. Passing: Space picks or unpicks a card, and ENTER sends
  the three once three are picked. Enter does not pick during passing.
  During play Space and Enter both play the card under the cursor. Today
  Pass 3 Cards and Next Hand have no shortcut at all. Pyramid shipped in
  3c71b1e (pushed, local CI green). Noted, not filed: Undo in Klondike,
  Spider and FreeCell restores the cards but not the cursor, which can
  come back one card higher.
  Progress (2026-09-29): HEARTS done (f88e75e), to the owner's two
  calls. The cursor walks every card in the hand, dimmed ones too.
  Passing: Space picks or unpicks, Enter sends the three and never
  picks, Escape unpicks them all. Play: Space and Enter both play. A
  press that does nothing says why -- the rule a refused card breaks,
  or that three are already picked -- in the status line AND the table
  caption, because the status line is not read during play.
  HeartsView::pressAtCursor is the one press for mouse and keyboard.
  Save blob v2 carries the cursor; v1 loads on the leftmost card.
  boardsTakeTheKeyboard plays the pass and several turns by keyboard,
  and ten mutations each turned their check red. Left: Canasta.
  Owner's calls for CANASTA (2026-09-29), not yet built. The cursor
  walks the hand, and Up reaches the table: stock, discard pile, your
  melds. Space does what a click does there -- picks or unpicks a card
  in the hand, draws on the stock, takes the pile before the draw and
  throws the one picked card after it, and adds the picked cards to a
  meld (how a wild is placed). ENTER lays the picked cards down as a
  new meld. Discarding stays on Space-on-the-pile, so Enter can never
  throw a card away. Both replace today's Space=Meld and Enter=Discard
  shortcuts, which only a mouse selection could reach.
  Resolved (2026-09-29): CANASTA done (c7264a3), to the owner's two
  calls, and with it all ten games this item named. Three cursor rows
  up the table -- hand, your melds (stacked canastas included), stock
  and pile. Space does what a click does; Enter lays the picked cards
  down and never throws one away; either deals the next hand. The old
  Space/Return shortcuts are gone. Save blob 10 -> 11 carries the
  cursor; older saves load. canastaTakesTheKeyboard runs last with the
  deal pinned, since which turn the forward play reaches depends on
  the deal. Fifteen of sixteen mutations went red; the sixteenth is
  equivalent. Still open and NOT this item: GHUB-0069 (click-to-place),
  and the known Undo-cursor note for Klondike, Spider and FreeCell.
  **Layman:** Ten of the fourteen games cannot be played from the keyboard at all, which matters most to the reader this app is built for.
  Kind: accessibility.
  Source: review-code sweep 2026-08-31, split from GHUB-0132.

- ✅ [GHUB-0196] **The Qt install action is pinned, but the code it runs is not.**
  jurplel/install-qt-action is pinned to a commit SHA in ci.yml and
  release.yml. That commit's action.yml is a composite whose steps run
  `uses: jurplel/install-qt-action/action@v4` and
  `uses: actions/setup-python@v6` -- both movable tags. The run log shows
  it: "Download action repository 'jurplel/install-qt-action@v4'". So the
  code that installs Qt, in the job that builds the published binaries, is
  whatever the v4 tag points at on the day. CLAUDE.md § Releasing states
  the opposite: that every action is pinned so a moved tag cannot run code
  against the downloads.

  Found 2026-09-25 while diagnosing GHUB-0193's Windows failure.

  Route recommended: drop the action and run aqtinstall directly. The
  workflows already pin aqtinstall by commit (env AQT_SRC), so one pip
  install from that source plus `aqt install-qt ... -m qtmultimedia`
  replaces it. Caching would need actions/cache, pinned by SHA. The other
  route is to accept the gap and correct CLAUDE.md's claim.
  Resolved (2026-09-25), on the owner's choice of the recommended route.
  scripts/install-qt.py replaces jurplel/install-qt-action in all five
  install steps (c09e866). It installs aqtinstall from AQT_SRC, one
  commit, with its dependencies held to exact versions. ci.yml caches
  the download with actions/cache pinned by SHA; release.yml installs
  uncached. The lint job now also requires every workflow to pin the
  same AQT_SRC.

  Replacing the action exposed what it had installed unasked on Linux:
  libpulse0, which Qt 6.11's Multimedia links (2dc1e1c), and the xcb
  libraries linuxdeploy needs to bundle the desktop plugin (7ddc339).
  Verified: CI green on all five checks at 7ddc339. Trial release run
  36112765363 passed verify, AppImage and Portable zip, with publish
  skipped.
  **Layman:** One of the tools that builds the downloads can be changed by its author without this project noticing.
  Kind: security.
  Source: in-session-2026-09-25.

- ✅ [GHUB-0198] **The chess heartbeat check asserted the runner, not the window, and failed a release trial on it.**
  Trial release 36318468030 (1bde36c) failed the Portable zip job on
  uitest's "an idle window answers promptly to begin with": the idle
  window's longest gap was 195ms against a fixed idle < 60. CI's Windows
  leg passed the same check on the same commit. That precondition only
  has to guarantee that busy <= idle*3+40 can still see a freeze, which
  fills the whole 1200ms window. Fixed in tests/uitest.cpp: idle is the
  best of up to three readings, and the precondition is idle*3+40 < 1200.
  Test-only; no app code changed.
  **Layman:** A timing test failed because the test computer had a slow moment, not because the game did; it now allows for that.
  Kind: test.
  Source: in-session-2026-09-27.

- ✅ [GHUB-0187] **Every source was compiled once per target, so most of the build was the same work repeated.**
  The three executables each listed GAME_CORE_SOURCES and GAME_VIEW_SOURCES
  directly, so a core file reached the compiler three times and a view file
  twice -- 118 objects for about 60 files, with only the three entry points
  built once. GAME_CORE_SOURCES is now compiled into an OBJECT library
  gameshub_core, GAME_VIEW_SOURCES into gameshub_views, and the objects are
  linked into all three.

  Measured with ccache and mold off, which is how CI builds, on 12 cores: a
  cold build fell from 58.0 s to 28.8 s and 126 build steps to 65. An
  incremental rebuild of one core file fell from 4.89 s to 4.05 s -- the
  three links dominate there, so the everyday case gains least. CI has no
  ccache, so every CI build is the cold number.

  Chosen because it cannot go stale, which was the constraint. The two lists
  are unchanged and remain the list of record; nothing here restates them, so
  a file added to either is compiled once and reaches every target that needs
  it with no second list to update.

  Two levers were rejected on that same test. A unity build needs no hand
  list either, but this codebase puts helpers in anonymous namespaces in
  nearly every view, and CMake regroups the batches as files are added -- so
  a new file could collide with one it was never near before, and the failure
  would arrive at a time unrelated to the change. Precompiled headers need a
  header list somebody maintains, and worse, a PCH masks a missing #include:
  the file compiles because the PCH happened to carry the header, and the
  build stops being able to tell you what a file actually depends on.

  Two things checked rather than assumed. The hardening still lands -- readelf
  on the built binary says DYN, BIND_NOW and a non-executable stack, and the
  stack protector is present. And the core/view split is now enforced by the
  compiler: gameshub_core links Qt6::Core alone, verified by adding
  `#include <QWidget>` to a core file and watching it fail. That covers only
  half the rule -- a core file reading a stored score still compiles, links
  and passes, exactly as before, and CLAUDE.md now says so where it explains
  the split.
  **Layman:** The project was building most of its files two or three times over. Now it builds each once and shares the result, so a fresh build takes about half as long.
  Kind: perf.
  Source: user-request-2026-09-08.

- ✅ [GHUB-0051] **The only check on the workflows that publish binaries runs on one machine, by choice.**
  `actionlint`, `yamllint` and `zizmor` are real and they pass clean. They live in
  `scripts/local-ci.sh`, which runs from the `pre-push` hook — a hook that does
  nothing until someone runs `git config core.hooksPath .githooks` in their clone,
  and that `SKIP_LOCAL_CI=1` is documented to bypass. `ci.yml` runs configure,
  build and `ctest`, and nothing else; neither workflow lints the other.

  So the workflow-security scanner guarding the pipeline that signs nothing and
  publishes everything is opt-in, local, and bypassable — three properties none of
  the project's other gates have. A contributor's pull request is not scanned at
  all, and neither is a push from any machine but this one.

  The fix is small: a lint job in `ci.yml` running the same three tools, so the
  check is a property of the repository rather than of a workstation. It does not
  replace the local run — catching it before the push is still better, and
  `local-ci.sh` deliberately executes the workflow's own steps rather than
  mirroring them, so a lint job added to `ci.yml` is picked up by the local runner
  for free. That is the design working as intended, and it is the argument for
  putting the tools in the workflow rather than beside it.

  While there: `zizmor` has an audit level worth turning up on a repository that
  publishes releases, and the two workflows already do the things it most wants to
  see — `permissions:` scoped per job, `persist-credentials: false` on every
  checkout, and `contents: write` confined to `publish`.
  Resolved (2026-09-10): ci.yml has a `lint` job that installs actionlint
  1.7.12 (the download checked against its release's own SHA-256),
  yamllint 1.38.0 and zizmor 1.30.1, and runs all three over
  .github/workflows/. The yamllint settings moved to .yamllint, so CI and
  the local run read one copy. scripts/local-ci.sh learnt the job and runs
  it first; its own hand-written linter loop is gone, and --lint now runs
  that job alone. Checked locally with zizmor at the pinned 1.30.1: no
  findings. The audit level the bullet mentions was not turned up; the
  workflows already do what it asks for.
  **Layman:** The safety checks on the release process only run on your PC, and only if you set them up and do not skip them.
  Kind: security.
  Source: in-session-2026-08-20.

- ✅ [GHUB-0055] **SECURITY.md promises to bump a vulnerable Qt, and nothing anywhere is watching for one.**
  SECURITY.md is straight about this and makes a commitment: the downloads bundle
  Qt 6, a Qt vulnerability is inherited here, and *bumping it is this project's
  job*. The mechanism for noticing is a person reading Qt security announcements.

  Qt is pinned to `6.8.3` in three places — once in `ci.yml`, twice in
  `release.yml`. Every third-party action is pinned to a commit SHA, correctly and
  deliberately. Both kinds of pin have the same property: they are exactly as
  old as the last time somebody looked, and nothing in the repository reports how
  long ago that was. There is no `.github/dependabot.yml`; `.github/` holds
  `FUNDING.yml` and `workflows/` and nothing else.

  Dependabot's `github-actions` ecosystem understands SHA pins and raises a pull
  request that updates the digest and the trailing version comment together, which
  is the maintenance half of a pinning policy this project has already committed
  to — it keeps the pins without letting them rot silently. Qt is not one of its
  ecosystems, so the Qt half needs something else: the honest minimum is a note in
  the release checklist to check the Qt security page against the pinned version,
  and to record the date it was checked. A recorded date is what turns *nobody has
  looked* into a visible fact.

  The three pinned copies of `6.8.3` should also become one value, so a bump
  cannot land in the CI leg and be missed in the two release legs — which would
  publish downloads built against an older Qt than the one the tests ran on, and
  look green throughout.
  Progress (2026-09-11): the owner chose Dependabot for the github-actions
  ecosystem, checking MONTHLY. .github/dependabot.yml is written but
  untracked and not yet linted -- run zizmor over it, and consider widening
  the lint job to .github/ so it is checked. Still to do: Qt is pinned in
  five places (ci.yml x3, release.yml x2); plan is a workflow-level
  QT_VERSION env in each file plus a lint-job assertion that every copy
  agrees. Add a release-checklist step to check the pinned Qt against
  https://wiki.qt.io/List_of_known_vulnerabilities_in_Qt_products (URL
  checked, 200) and record the date in SECURITY.md's Bundled Qt section.
  That section's link, https://www.qt.io/product/security, was not checked.
  Resolved (2026-09-13). .github/dependabot.yml tracked, with a 7-day
  cooldown zizmor's dependabot-cooldown audit asked for. CI's lint job now
  lints .github/ rather than .github/workflows/, so that file is checked.
  Qt is one workflow-level QT_VERSION per file, and a new lint step fails
  when a workflow installing Qt sets none, names a version in a step, or
  disagrees with the other; each case was proved red on a broken copy.
  CLAUDE.md § Releasing gains the check-Qt-first step; SECURITY.md § Bundled
  Qt records the first check and its dead qt.io/product/security link
  (404) now points at wiki.qt.io/Qt_Project_Security_Policy. The check
  found advisories against 6.8.3, filed as GHUB-0193.
  **Layman:** The downloads carry their own copy of Qt, and nothing tells you when that copy needs updating for a security fix.
  Kind: security.
  Source: in-session-2026-08-20.

- ✅ [GHUB-0185] **MSVC's /W4 warnings are reported on the Windows leg and fatal on neither side.**
  GHUB-0053 turned warnings on for both compilers and made them fatal on
  one. `ci.yml`'s matrix carries `werror: 'ON'` for Linux and `'OFF'` for
  Windows, so `/W4` findings are printed on the Windows leg and block
  nothing.

  That was deliberate and the reason is measurement, not doubt. `/W4` is a
  different set from `-Wall -Wextra` -- it is noisy against Qt's own
  headers in particular -- and nothing on this machine has ever seen what
  it says here. The wintest box was off on 2026-09-07 when GHUB-0053
  landed, so the choice was to ship the Linux gate or to make a set nobody
  had read fatal on the platform this project has already spent six red
  legs on. CLAUDE.md's own rule -- assert what the code does, report what
  the platform happens to provide -- points the same way.

  What closes this: bring the wintest box up, run `scripts/wintest-ci.sh`
  or a plain `-DGAMESHUB_WERROR=ON` configure there, read the `/W4` set,
  fix what is real, suppress what is Qt's with a reason, then flip the
  matrix key to `'ON'`. Until then the Windows leg is a warning reporter
  and the Linux leg is the gate.

  Worth knowing before starting: on GCC the same switch found three real
  things and no noise at all, so the expected shape here is a short list
  rather than a sweep.
  Progress (2026-09-07): the set has now been read, and it came from CI
  rather than from the wintest box -- /W4 was already on for the Windows
  leg when this was filed, so the first green run printed the whole set.
  The box is not needed for the measurement after all.

  28 warnings on run 34091267300 (commit ce0b8b5), two kinds:

    27x C4456  declaration hides a previous local declaration (shadowing)
     1x C4310  cast truncates constant value

  Where they sit is what decides the work: 24 are in tests/uitest.cpp (23
  shadowing plus the single C4310, at uitest.cpp:437) and only 4 are in
  src/ -- two in reversiview.cpp and two in canastaview.cpp. So the src/
  half is a four-line job.

  Two things that follow. GCC never reported any of this because -Wshadow
  is not in -Wall -Wextra, so this is a genuinely different set rather
  than a noisier rendering of the same one; adding -Wshadow to the GCC
  side is worth considering with it. And the C4310 deserves reading before
  being suppressed -- a cast truncating a constant is the one finding here
  that can be a real defect rather than a style complaint, and CLAUDE.md
  notes tests/ is linted by nothing else, so no other gate is watching it.

  Nothing found here is Qt's own headers, which was the reason given for
  not making it fatal blind. That concern did not materialise.
  Resolved (2026-09-08). Both legs are fatal now.

  The set was 27 C4456 (a local hiding an outer local) plus one C4310 (a
  cast truncating a constant). GCC's -Wshadow=local finds the same 27, so
  they were found, fixed and verified here rather than three minutes into
  CI -- reach for that flag before touching this again.

  Twenty of the 27 went with ONE rename. The chess save/restore block
  declared `saved` and `resumed` at the outer indent and ten sibling game
  blocks each declared their own, so every one of them shadowed chess. They
  are chessSaved and chessResumed now. The remaining nine were renamed
  inside their own brace-matched blocks: probe, mines, reversi, table, hub,
  subject and status in the tests, `depth` in canastaview's pile loop, and
  `r` in reversiview's dot. The C4310 was `char(0xFF)` -- char is signed on
  MSVC, so the constant truncates; it is the character literal '\xFF' now,
  which needs no cast at all.

  The Windows box could not have verified this as it stood, and that is the
  finding worth keeping. scripts/wintest-build.ps1 configured without
  -DGAMESHUB_WERROR, so it defaulted OFF while CI configured it ON: the box
  would have returned green for a build the runner failed, which is the
  exact drift that file's own header says it exists to prevent. It takes a
  -Werror parameter now, and scripts/wintest-ci.sh READS the value out of
  ci.yml's Windows matrix row rather than either script restating it --
  same principle as local-ci.sh executing the workflow's own steps. An
  unreadable value stops the run rather than guessing.

  Verified on the box at 3fb66a7 before pushing: zero MSVC warnings with
  /WX on, 6/6 ctest. That is fewer cases than CI registers, so it is a
  strong signal rather than full coverage.

  Also worth knowing: CI reported 4 warnings in src/ for 2 defects, because
  each source was compiled once per target. GHUB-0187 made that one
  compile, so the double counting is gone.
  **Layman:** The Windows half of the build shows compiler warnings but is allowed to ignore them, because nobody has looked at what it says yet.
  Kind: security.
  Source: in-session-2026-09-07.

- ✅ [GHUB-0058] **The sound effects are never deleted, and that will drown out the leak checking GHUB-0052 needs.**
  `Sound::play()` builds `kVoices` (4) `QSoundEffect` objects the first time an
  effect is asked for, so a full session can reach 68 of them across the 17 files
  in `assets/sounds/`. Each is `new QSoundEffect` with **no parent**, held in a
  static singleton whose destructor deletes none of them.

  In bytes this barely matters, and the lazy construction around it is right --
  the comment says a game never pays for sounds it does not play, and that is
  worth keeping. Qt's own sample cache means four voices of one effect share a
  single decoded buffer rather than four. Nobody's machine has ever noticed this.

  The reason to fix it is the timing rather than the size. GHUB-0052 asks for a
  fuzz harness under AddressSanitizer, and ASan reports leaks at exit. A run that
  always ends with 68 known-leaked `QSoundEffect` objects trains whoever reads
  that output to skim past the leak section -- and the first real leak arrives in
  exactly that section, indistinguishable from the noise. **A known leak is worse
  than its size, because it teaches people to ignore the detector.** Clear it
  before the detector arrives, not after it starts crying wolf.

  A parent `QObject` owned by the singleton is the whole fix, with one Qt-specific
  care: these are `QObject`s in a function-static, so teardown order against
  `QApplication` matters, and the safe shape is destruction driven from
  `QCoreApplication::aboutToQuit` rather than from a static destructor running
  after Qt has gone. The offscreen guard in the constructor already means the test
  binaries build none of these at all, which is why the leak has never shown up in
  a test run.
  Resolved (2026-09-13). Sound registers qAddPostRoutine in its
  constructor, and the routine deletes every QSoundEffect and sets
  m_available false so none is rebuilt. Not aboutToQuit, which this
  bullet suggested: that signal comes from the event loop, and --shot
  returns from main without running one. qAddPostRoutine runs from the
  application's destructor on every exit, and is how CardArt already
  empties its pixmap caches. Proved with an ASan build of gameshub
  running --shot --game freecell on the real display, with detect_leaks=1:
  leak records through Sound::play went from 2 to 0, and the whole leak
  summary from 513080 bytes in 179 allocations to 448 bytes in 4. The app
  wrote its shot and exited without a sanitizer error. No automated test:
  the suite runs offscreen, where Sound builds no effects at all. CI's
  sanitizer leg keeps detect_leaks=0 until GHUB-0057 closes too, as its
  own comment says.
  **Layman:** Each sound is created and never cleaned up; harmless in itself, but it will make the new memory-error tests report noise.
  Kind: fix.
  Source: in-session-2026-08-20.

- ✅ [GHUB-0189] **The title bar says which build you are running.**
  The tile grid reads "Games <version>" and an open game reads
  "<game> — Games <version>". Spelled exactly as --version prints it, so
  the window and the command line cannot come to disagree about what this
  build calls itself.

  hubwindow.cpp is a VIEW source, so it sits in the gameshub_views object
  library GHUB-0187 introduced, and that library did not carry
  GAMESHUB_VERSION -- only the two executables defined it, for their own
  entry points. It is now defined PRIVATE on the library, which reaches
  these sources without arriving a second time at the executables.

  Checked by theTitleBarCarriesTheVersion in tests/uitest.cpp rather than
  by eye, because no screenshot can see it: --shot renders the widget
  offscreen and an offscreen render has no window decorations at all. That
  is the same reason GHUB-0028 is still open.

  Nothing keyed on the old exact title. packaging/gameshub.desktop.in
  matches StartupWMClass=gameshub, which is the binary rather than the
  title, and the release workflow's Windows smoke test reads
  MainWindowTitle only inside an error message -- what it asserts is that
  no top-level window exists at all under the offscreen platform.

  Note for the next release: a user can now read the version without a
  terminal, which is a capability they did not have. By versioning.md § 2's
  second test that makes the next release a MINOR rather than a PATCH.
  **Layman:** The window now says "Games 1.0.0" instead of just "Games", so you can see which version you have without opening a terminal.
  Kind: feature.
  Source: user-request-2026-09-08.

- ✅ [GHUB-0063] **A soft light on whoever is playing, so whose turn it is needs no reading.**
  The owner's suggestion, and it is the right answer to a problem this project
  keeps hitting from other directions.

  What the games do today is all text, and all small. Hearts recolours a seat
  label to gold and leaves everything else identical -- a few words changing
  colour at the edge of the table. Canasta writes a sentence, "North is playing."
  The two-player board games mostly leave it to the status bar, which GHUB-0040
  already established is the one place the owner does not look while playing. In
  every case the information is present and phrased as something to be read.

  A glow is not read. Brightness and area register before attention is directed at
  them, which is exactly the property wanted for a question the player is not
  asking on purpose -- *is it me yet* -- and it is worth more to a partially
  sighted player than any wording could be. It applies in three places: the four
  seats in Hearts, the four around the Canasta table, and the two sides of Chess,
  Draughts and Reversi, where "the computer is thinking" and "it is your move" are
  the same two states seen from opposite ends.

  **It pairs with GHUB-0047.** Once the engine stops running on the drawing
  thread, the window stays alive while the computer thinks -- and a light sitting
  on the computer's side is then a genuine progress indicator rather than a frozen
  picture.

  Four design constraints, and the last two are the ones that bite.

  Do not let the glow be the only cue. Luminance and area are already better than
  hue, but pairing the light with something structural -- a lifted seat panel, a
  thickened edge -- means it survives any display, any contrast setting, and a
  player who is also colour-blind.

  It should strengthen when the legibility switch is on, in the same way the rest
  of that work does. `Legibility::instance()` broadcasts to every constructed
  game, so the hook already exists.

  **Fake the blur; do not compute one.** `Theme::paintDropShadow` already sets the
  house precedent -- three stacked translucent rounded rectangles, with a comment
  saying a real blur is not worth it at card size. One radial gradient is the
  equivalent here. A genuine blur per frame is the sort of thing the Performance
  section exists to prevent.

  **Fade in once and hold. Do not pulse.** A pulsing light means a repaint every
  frame, forever, in games that currently repaint only when something changes --
  turning a still screen into a 60 Hz one and undoing GHUB-0046 by a different
  route. A short fade when the turn passes, then a steady light, gives the eye the
  movement that draws it and costs nothing while it sits. In Canasta the fade must
  also keep clear of `m_flights` and `animating()`, which already own that view's
  timing.
  Spec accepted (2026-09-13): docs/specs/GHUB-0063-turn-light.md, written
  through write-spec and gated by two review-contract loops, which is the
  cap for a spec. Loop 1 fixed twelve findings and dismissed one; loop 2
  fixed seven. No deferred tail. The loop log is
  docs/reviews/GHUB-0063-turn-light-loop-log.md.

  This bullet's description of Canasta as text-only is out of date:
  CanastaView::paintTable already paints a static gold glow at the current
  seat, which the spec replaces with the shared fading light.

  The item stays planned. The spec's § 15 lists five preference calls for
  the owner to confirm before it is built: where the board games' band sits,
  how long the fade takes, whether the old light fades out, what lights
  during Hearts' pass, and whether opening a game fades its light in.
  Shipped 2026-09-21. Five games light the seat whose turn it is:
  Hearts, Canasta, Chess, Draughts and Reversi.

  The owner answered the spec's five open questions the same day and
  changed two things while doing it. The light CROSSES OVER -- the
  leaving seat fades out as the arriving one fades in, where the spec
  had it go out at once and § 8 had rejected the cross-fade outright.
  And the light is BIGGER and need not be round: it is now shaped to
  the ellipse inscribed in whatever area a view hands over, so an
  oblong area gives an ellipse. The spec was amended for both. No
  review-contract gate on that amendment, at the owner's instruction.

  Theme::paintTurnLight is the painter and TurnLightState in
  gameview.h is the cross-fade -- one copy of the stepping rather than
  five, since all a view supplies is which seat is lit and how long
  its tick was. Canasta rides its existing 16ms clock; the other four
  own a QTimer that stops itself once nothing is moving.

  Three things photographs settled that no arithmetic here could.
  A centre-peaked gradient hides its brightest part under the cards
  and shows only its faintest, which reads as a wireframe oval rather
  than a light -- the pool is now flat most of the way out. A flat
  lens the depth of a board's band reads as a drawn line, so the
  ellipse is three times the band depth and two thirds of it sits
  hidden behind the board. And the alpha that looked right on felt
  was invisible on the pale window background the board games' bands
  sit on.

  The board games pay for it in board size: at 900x760 a Chess board
  goes from about 712 pixels to about 616, roughly 13%. That is the
  price of the spec's § 8 refusal to lay the band ON the frame, and
  it is a real cost for a player who reads the board slowly. Worth
  revisiting if the owner would rather keep the board.

  Eleven existing checks reddened on geometry none of them was about:
  three inline copies of a view's boardRect arithmetic went stale the
  moment the bands reserved room. Replaced with ChessProbe,
  ReversiProbe and DraughtsProbe, which read each view's own
  boardRect. The suite's nudgeIntoPlay driver also stepped further
  than a board square is wide and straddled White's pawn rank; its
  select-then-move phase now uses a finer grid.

  NOT covered mechanically: a finished game lights nobody. Reaching a
  played-out Chess, Hearts or Canasta costs more than this suite
  spends on any check, so INV-1 covers the -1 rule in the cheap form
  -- every game with no turns answers it -- and the game-over limb
  rests on reading refresh().

  ctest all-pass; gameshub_uitest "All UI checks passed".
  Owner's call (2026-09-21) on the board-size trade: KEEP IT AS BUILT.
  Asked directly, with the figure -- a Chess board at 900x760 goes from
  about 712 pixels to about 616, roughly 13%, to make room for the light
  above and below the frame. Three alternatives were offered and all
  three declined: halving the strip, moving the light onto the felt
  inside the board, and giving the board games no light at all.

  So the 13% is a priced decision rather than an oversight, and a later
  session should not "reclaim" it. What would re-open it is the owner
  saying a board has become hard to read, not a reviewer noticing the
  number.
  **Layman:** The seat of the player whose turn it is gets a gentle glow, so you can see at a glance who is up.
  Kind: ux.
  Source: user-request-2026-08-20.

- ✅ [GHUB-0064] **The pip pattern is how he reads a card, and its shape is chosen by whatever font the operating system supplies.**
  `CardArt::drawPip` sets a font size and calls `p.drawText()` with the Unicode
  character for the suit. So do both corner indices. The pips are typography, not
  artwork.

  That matters more here than it would in most card games. The owner reads a card
  by its pip pattern rather than its corner index -- CLAUDE.md states it as a
  design constraint, and it is the reason melds put wild cards first and are drawn
  at 0.74 rather than as slivers. The single most load-bearing graphic in the
  collection is currently whatever glyph the host system decides to hand over.

  The consequences are the ones this project has already paid for once. A glyph's
  weight and proportion differ between platforms, so the same hand does not look
  the same on Windows and Linux. Hinting rounds the ink by a whole pixel at small
  sizes -- measured during the Sudoku work, where one font came out at 0.742 of an
  em at size 100 and about 0.685 at the 7-to-11 point sizes actually drawn. And a
  host with no suitable font gives replacement boxes; `windows-2022` under the
  offscreen platform returns an EMPTY font family list, which is recorded in
  CLAUDE.md as the number to remember.

  Four `QPainterPath` shapes remove all of it. They are identical on every
  platform, they scale cleanly instead of being hinted, and -- the part a font
  cannot do -- they can be given extra weight or a heavier outline when the
  legibility switch is on, so the pattern thickens for the person who needs it
  rather than merely getting bigger.

  **The court cards are NOT part of this, and the current design is right.**
  `drawCourt` gives J, Q and K a ruled panel with a letter rather than figure art,
  and its comment says why: it reads as a court card at any size and never turns
  to mush when cards are small. Keep that. The only opening there is at the large
  end -- with the legibility switch on and room to spare, a richer court could be
  shown -- and that is a separate question from getting the pips under our own
  control.
  Resolved (2026-09-13). suitPath() in cardart.cpp holds four
  QPainterPath outlines, each fitted to the ink box of the Noto Sans glyph
  it replaced (measured here at 100 pt and 11 pt). Every suit a card face
  draws goes through it: the pips, the ace, the court card's two pips and
  the suit under the corner numeral, which keeps the glyph's measured
  placement. indexPipGap() now measures the outline, so the index/pip
  clearance became an ASSERTION in tests/uitest.cpp -- tightest 1.50 px, a
  ten at a 62 px card. A new check draws a three through a rotated painter
  under two fonts and requires the middle pip to match; it FAILED against
  the old code in a worktree and passes now. Seeded Klondike and FreeCell
  shots before and after match by eye, with 0.18% of Klondike's pixels
  changed. Not done: the heavier outline under the legibility switch this
  bullet mentions as possible. The face cache keys on rank and suit only,
  so it would need the switch in the key. Suit characters outside a card
  face (Canasta's centre strip, the hub's tiles) are text beside words
  and stay text.
  **Layman:** The club, diamond, heart and spade symbols are typed as text, so they look different on different computers instead of being drawn by us.
  Kind: ux.
  Source: in-session-2026-08-20.

- ✅ [GHUB-0186] **Three more games tick their toolbar by matching the label the player reads.**
  GHUB-0154 fixed this in canastaview.cpp: every checkable action carries an
  objectName(), and restoreState matches on that. The same shape is still
  live in three other views. Found by the sweep on that fix, not by a
  review, so it is recorded here rather than left in a transcript.

  chessview.cpp ticks its level against levelName(m_level). klondikeview.cpp
  matches a label built as "Draw %1" from the table's draw count.
  spiderview.cpp matches its suit mode the same way. Each runs where a
  restored or re-entered game has to put the toolbar back.

  Those labels are what the player reads, so the Qt standard asks for tr()
  around them -- and adding it breaks every one of these comparisons
  silently. The toolbar then claims a setting the game is not playing, and
  nothing fails: no assertion, no warning, no wrong pixel.

  Copy Canasta's fix -- name the action where it is created, match the name.
  Copy the shape of its test too: it replaces every label before restoring,
  which is what makes the check bite. A check that leaves the labels alone
  passes on the unfixed code as well.
  Resolved (2026-09-08). All three, the same fix Canasta got in GHUB-0154.

  Every checkable action in chessview, klondikeview and spiderview carries
  an objectName -- chess-level-N, klondike-draw-N, spider-suits-N -- and
  each restoreState matches on that instead of on QAction::text(). The
  labels stay exactly as they were; nothing a player sees has moved.

  toolbarSyncSurvivesTranslation in tests/uitest.cpp locks all three, built
  from Canasta's test and carrying both of the halves that make it bite.
  Every label is replaced before the restore, so nothing can pass on the
  text. And each choice differs from the view's own default -- Chess starts
  on Medium, Klondike on Draw 1, Spider on 1 Suit -- so the fresh view comes
  up showing the wrong one and the restore has to correct it, which is
  asserted rather than assumed.

  Proved red by putting chessview's text comparison back: the toolbar
  assertion failed while every other check in the suite stayed green.

  One thing the test needed that the Canasta one did not: startedSave()
  rather than saveState(). A board nobody has moved in answers "nothing
  worth keeping", so a freshly dealt Chess, Klondike or Spider has no save
  at all and the first version of this check failed on an empty blob rather
  than on the defect.
  **Layman:** Three games pick which toolbar button to tick by reading its wording, so translating the app would tick the wrong one and nothing would complain.
  Kind: fix.
  Source: close-findings sweep on GHUB-0154, 2026-09-08.

- ✅ [GHUB-0161] **Decide whether this project localises, because nothing here says.**
  Eight of the nineteen review lanes reported it independently: a
  project-wide search for tr( under src/ returns nothing, and every
  user-visible string is a bare QStringLiteral.
  ~/.claude/standards/languages/qt.md requires tr() around every
  user-visible string from the first commit, and no override is
  recorded here -- so either the strings need it or the override does.
  What makes it more than a style question: canastaview.cpp syncs its
  toolbar after a restore by comparing QAction::text() against those
  same untranslated literals, so retrofitting tr() as the standard asks
  would break that sync with no compile error and no crash -- just ticks
  that stop matching. Whichever way this goes, that comparison should
  stop matching on text first.
  Owner's decision (2026-09-02): the app IS to be translatable -- "I
  would like to offer this in multiple languages in the future" -- and
  the retrofit comes AFTER the five items that gate 1.0, as its own
  piece of work rather than inside this review sweep. It is large,
  mechanical and touches every game file, and nothing else waits on it.

  The order inside it is already settled by the finding: canastaview's
  toolbar sync compares QAction::text() against untranslated literals,
  so that comparison has to stop matching on text BEFORE any tr() lands
  near it, or the restore path breaks with no compile error and no
  crash.
  Progress (2026-09-10): spec written,
  docs/specs/GHUB-0161-translatable-text.md. The owner's calls that day:
  the language follows the computer's, and English only this round, so
  loading translations moves to a first-language item the spec names but
  does not queue. review-contract ran its two-loop cap: fifteen findings
  verified and fixed across the two loops, one dismissed, nothing
  deferred; rows in
  docs/reviews/GHUB-0161-translatable-text-loop-log.md. Next: build from
  the spec. It is status accepted and nothing is implemented yet.
  Resolved (2026-09-10): built from docs/specs/GHUB-0161-translatable-text.md. Every
  word a player reads now goes through Qt's translation lookup; settings keys,
  object names, sound names, game ids and terminal text carry an
  `// untranslated: <reason>` marker instead. HubWindow::Entry now holds a fixed
  id beside a translated label. scripts/translatable-check.py is the new
  `translatable` ctest case: red on the tree before the retrofit, green after.
  A new uitest case loads a translator that marks every string and proves the
  game ids and settings keys stay put. English reads exactly as before; loading
  a language is the first-language item the spec names and nobody has queued.
  **Layman:** Every visible word in the app is written in a way that cannot be translated, and no note says whether that is on purpose.
  Kind: investigate.
  Source: review-code sweep 2026-08-31.

- ✅ [GHUB-0180] **CLAUDE.md is too big for a cold read to cover, and its own review says so.**
  Filed by the 2026-09-04 gate at its cap, which is the one moment the size
  signal is allowed to fire.

  1112 lines, against roughly 800 as the range the per-lane read budget is
  derived for. The consequence is not theoretical: three consecutive loops
  each repaired the one before, and two of the three lanes in a loop
  routinely confirmed different halves of the document. Two cold reads never
  reach the same parts.

  The gate's own routing forbids a fourth loop on the document as it stands,
  so this is the work instead.

  What a split would look like, from where the findings clustered rather than
  from a tidy structure: the per-game Traps are the bulk and are read one game
  at a time, while § Commands, § Committing, § Releasing and the local gate
  are read by every session on every turn. Those two have different readers
  and different lifetimes. The second is what must stay in the always-loaded
  file; the first is what a session opens when it touches that game.

  Not urgent, and not a defect in what the document SAYS -- every finding
  this gate raised is fixed. It is a statement about how much of the document
  any single review can actually cover.
  Owner's decision (2026-09-10): ONE design file. CLAUDE.md keeps
  building, testing, the local gate, committing, releasing and the core
  rules. The per-game notes and the design reasoning move to a new
  docs/design.md, started from ~/.claude/skeleton/files/docs/design.md
  with a section per game, which is where documentation.md section 5.2
  puts design decisions. One file per game was offered and declined.
  Four source comments cite CLAUDE.md trap headings by name and must
  follow the move: src/cards/cardcodec.h, src/hearts/heartsengine.h,
  src/hearts/heartsengine.cpp and src/pyramid/pyramidview.cpp. GHUB-0079's
  Releasing edit lands after the split, on the smaller file.
  Resolved (2026-09-10): split in 2551608. CLAUDE.md keeps commands, the
  local gate, committing, releasing, the testing notes, a new section
  Core rules with the pointer, and the traps that bite any change; the
  per-game notes and the design reasoning moved verbatim to
  docs/design.md, started from the skeleton with a section per game.
  Nine source comments followed the move (the four named above plus five
  that named moved text in prose), and two GHUB-0017 spec lines.
  docs/design.md was gated with review-contract --genre adr: three
  loops, nine verified findings fixed (cb9da69, 48234f5), loop 3 empty,
  so it converged at the cap with nothing deferred. Code-side findings
  filed as GHUB-0191 and GHUB-0192. GHUB-0079's Releasing edit now lands
  on the smaller file.
  **Layman:** The guide future sessions read has grown past the size anyone can check in one pass.
  Kind: doc.
  Source: review-contract cap verdict, 2026-09-04.

- ✅ [GHUB-0191] **An unquoted two-link custom: line in FUNDING.yml builds into one broken donate link.**
  CMakeLists.txt reads each custom: line with
  ^custom:[ \t]*\[?"?(https://[^"]+)"?\]?$ . Run with cmake -P on
  2026-09-10: a quoted two-entry list is refused and stops the build, as
  intended, but an unquoted one - custom: [https://a, https://b] - matches,
  and the greedy [^"]+ captures 'https://a, https://b]' as one URL. The
  build succeeds and the uitest key count still sees one custom key.
  Fix in the regex: refuse a comma or a closing bracket inside the capture,
  so both list forms stop the build until the loop is widened on purpose.
  docs/design.md section The donate prompt describes the current behaviour
  and names this item.
  Progress (2026-09-10, loop 2 of the same gate): an unquoted
  SINGLE-entry list is broken too. Run with cmake -P: custom:
  [https://a.example] captures 'https://a.example]', keeping the closing
  bracket. Today's FUNDING.yml uses the quoted form, so nothing ships
  broken yet. The regex fix should refuse ']' as well as ',' inside the
  capture.
  Resolved (2026-09-10). The per-line FUNDING.yml rules moved into
  cmake/funding.cmake as gameshub_funding_entry(), a
  behaviour-preserving move proved by a byte-identical generated
  funding.h, so a test could call the same rules the build does. The
  custom: capture now refuses a comma and a closing bracket: a two-entry
  list stops the build whether quoted or not, and a bracketed single URL
  no longer keeps its ']'. Locked by the new `funding` ctest case,
  tests/funding-test.cmake, with its contract in tests/funding-test.md.
  Red run before the fix: INV-1 and INV-3c failed, printing expected
  against actual. mutation_probe killed all five mutants (restoring the
  old capture, letting a comma or a bracket back in, dropping the
  optional closing bracket or opening quote). Not probed:
  CMakeLists.txt's stop-on-empty, which lies outside the test's file.
  **Layman:** If a second custom donation link is ever added in one particular way, the build accepts it and shows people a single broken link.
  Kind: fix.
  Source: review-contract GHUB-0180 loop 1, 2026-09-10.
  Lanes: build.

- ✅ [GHUB-0192] **Four source comments disagree with the code or the design they sit beside.**
  Found by the cold read of docs/design.md; code-side, so out of that
  gate's reach.
  - src/pinball/pinballtable.h: minimumLaunchSpeed() is described as the
    speed a full-strength plunger delivers. The definition computes the
    weakest launch that clears the dome.
  - src/hubwindow.h: says Canasta's large-play minimum is 900x656. The
    constant is 908 (GHUB-0153).
  - src/canasta/canastaengine.h: the rulesInForce comment says a field
    added without a sentence reddens the suite. The check flips only the
    fields it lists, so a field added to neither is not caught.
  - src/legibility.h: 'unlike Sound it is persisted'. Sound persists
    audio/muted.
  Progress (2026-09-10, loop 2 of the same gate): a fifth.
  src/hubwindow.cpp's comment above geometryKey() and saveKey() ends
  'GHUB-0158', but GHUB-0158 is the shipped --help message-box item and
  has nothing to do with renaming a game.
  Progress (2026-09-10, loop 3 of the same gate): a sixth, in the same
  hubwindow.cpp comment. It says 'Scores does the same with its own',
  i.e. that best-score keys are built from the tile's name and orphaned
  by a rename. They are not: every score key is a fixed literal chosen
  by its game (freecell/best_moves, Scores::klondikeBestScore(),
  Scores::reversiBest(), ...), so a tile rename leaves scores in place.
  docs/design.md § The hub correctly names only the saved position and
  the window size.
  Resolved (2026-09-10), all six, comments only. pinballtable.h:
  minimumLaunchSpeed() is the slowest launch that clears the dome and
  every launch adds the plunger's charge to it; no view reads it, so the
  charge-meter reason went too. hubwindow.h: 908x656. canastaengine.h:
  the rules-in-force check flips a hand-written list, so a new field
  needs a line there as well. legibility.h: Sound persists too, so only
  'unlike Sound it broadcasts' stays. hubwindow.cpp: a rename orphans
  the saved position and window size, while score keys are fixed strings
  and survive; the wrong GHUB-0158 citation is gone.
  **Layman:** A few notes inside the code describe things slightly wrongly, which could mislead whoever changes that code next.
  Kind: doc-fix.
  Source: review-contract GHUB-0180 loop 1, 2026-09-10.
  Lanes: docs.

- ✅ [GHUB-0194] **Three debugging screenshots from the first day sit at the top of the repository.**
  p2_solitaire.png, p5.png and p5_zoom.png were added in 0b02c3c on
  2026-08-10, "Add sound, persistent best scores, and a visual pass over
  every game". They show a build from that day, window chrome included.
  Nothing references any of them: a search of the whole tree, hidden
  files included, finds no mention. docs/hub.png is the README's picture
  and is not one of them.
  Resolved (2026-09-13): all three removed with git rm; each was viewed first
  and is a screenshot of the 2026-08-10 build.
  **Layman:** Three old test pictures were saved into the project by accident and are being removed.
  Kind: chore.
  Source: in-session-2026-09-13.

- ✅ [GHUB-0188] **A ten's corner index landed on its own top-left pip, in every card game.**
  Reported by the owner off a Pyramid screenshot: on the tens, the pip
  column runs into the numeral. Reproduced with a seeded --shot at 800x1150
  before anything was changed, and the same seed used to confirm the fix.

  The cause was the column, not the font. The index column starts at 0.08
  of the card's width and is 0.24 wide, so it ENDS at 0.32 -- which is
  exactly where the left pip column is CENTRED, and a pip glyph reaches
  back further still. So an index that filled its column met the pip
  whatever the font did. Every other rank is a single character that stops
  well short, which is why only the tens looked wrong. The first attempt
  fitted the numeral to the box and barely moved the picture; the box was
  the problem.

  Which pip pattern a card shows is how the owner reads it, so the pips do
  not move and the numeral gives way. placeIndex() now allows a
  two-character rank 0.17 of the width where pips are drawn, and the whole
  column where they are not -- below kFaceMinWidth there are no pips and
  the index IS the card, so it gives up nothing where it matters most.
  There is deliberately no floor under the shrink: a floor would bind on a
  runner with an empty font database and put the overlap straight back.

  Two things this cost, and both are the project's own lessons.

  The solve had to STEP rather than scale. A single proportional guess left
  the numeral over its room by up to 0.638 px, because point size to ink is
  not linear -- hinting rounds an advance to whole pixels. It now steps down
  until the ink measured at the size it will really be drawn fits, which is
  the shape SudokuView::markFont() uses. Found by the new check going red on
  the guess, not by looking.

  And the check had to be split. cardIndexClearsThePips ASSERTS
  CardArt::indexOverflow() -- the numeral against the room, both fractions of
  the card and both this code's -- across a spread of card widths either side
  of kFaceMinWidth. It only REPORTS CardArt::indexPipGap(), which measures a
  suit glyph: that is the platform's answer, not this code's, and asserting
  it is how three Windows legs went red before. The clearance reads 1.32 px
  at its tightest here, on the ten at a 62 px card.

  paintFace and both accessors go through one placeIndex(), so the drawn
  picture and the measured answer cannot drift apart.
  **Layman:** On every ten, the "10" printed on top of one of the ten suit symbols, so the pattern you read the card by had a numeral sitting in it. Reported from a Pyramid screenshot.
  Kind: accessibility.
  Source: owner-report-2026-09-08.

- ✅ [GHUB-0169] **Draughts has no draw, so two lone kings shuffle for ever.**
  Split out of GHUB-0131, whose capture-chain half shipped. Three
  things have to move together, which is what makes this its own item
  rather than a line in a sweep.

  A rule has to be CHOSEN. English draughts has more than one draw
  convention -- forty moves by each side with no capture and no man
  moved is the usual one, and threefold repetition is the other. That
  is the owner's call, not a reviewer's.

  Wherever the counter lives it has to survive a save. DraughtsView's
  blob is version 1 and its reader refuses anything else, so this
  means version 2 plus a reader that still accepts 1 with the count
  at nought. Doable, and not a one-line change.

  And announceResult takes a Side, so it cannot express "nobody". Its
  signature has to widen, and the scores and the sounds behind it have
  to say something sensible for a drawn game.

  The rules core is where the counter belongs, per CLAUDE.md's split:
  draw detection is a rule, not presentation.
  Owner's decision (2026-09-02): FORTY MOVES WITHOUT PROGRESS -- no
  capture and no man moved by either side. The usual English draughts
  rule, and the one that can be explained on the board. Threefold
  repetition was offered alongside it and declined, so the counter is a
  single integer rather than a position history, which is also the
  cheaper thing to carry through the save format.
  Resolved 2026-09-10. The count lives in DraughtsBoard, reset by any
  capture or any man moving (a crowning step included), and the game
  is drawn at eighty plies. The search scores a drawn node as level,
  so the computer no longer steps its king into a draw it is winning.
  DraughtsView's save is version 2 with the count appended after the
  board; version 1 still loads with the count at nought, Canasta's
  migration route, so no saved game is lost. announceResult takes an
  optional winner: a draw says so, plays no jingle and leaves the
  wins tally alone. The status line counts down the last ten moves
  each. Each of eight parts was broken in turn and its own check went
  red; restored, ctest 9/9.
  **Layman:** A draughts game that neither side can win never ends; it just goes on.
  Kind: feature.
  Source: review-code sweep 2026-08-31, split from GHUB-0131.

- ✅ [GHUB-0190] **Chess plays the losing jingle when a game is drawn.**
  ChessView::announceResult plays Sound::kLose whenever the player did
  not win, so stalemate, repetition, the fifty-move rule and bare kings
  all sound like a loss. Draughts' new draw (GHUB-0169) plays no jingle
  instead, which is the pattern to copy. Found while reading Chess's
  announcement as the model for that work; not changed there, because
  it was outside what that item named.
  Resolved (2026-09-10): ChessView::jingleFor() now names the choice —
  the winning jingle for a win, the losing one for a loss, none for a
  draw — and announceResult() plays only what it returns. It is public
  because the result box is modal and cannot be driven offscreen; the
  uitest block aDrawnChessGameIsNotALoss checks all three outcomes. It
  went red on the draw with the old mapping extracted unchanged, and
  green once the draw returned no jingle.
  **Layman:** A drawn chess game sounds like a defeat.
  Kind: fix.
  Source: in-session-2026-09-10.

- ✅ [GHUB-0105] **The self-test failed once under ctest and has not failed again in forty-five runs.**
  Observed 2026-08-24 while shipping GHUB-0096. `ctest` reported
  `selftest ***Failed` once. The same binary had passed
  immediately before and has passed every time since: 25 direct
  runs, 6 ctest runs of selftest alone, 3 full ctest runs and a
  10-run ctest loop. No FAIL line was captured, so the failing
  check is unknown.

  What was ruled out. canastaMatch, the obvious suspect because
  its margins are thin (hard v medium won 68 of 120 against a
  bar of 61), is fully seeded -- Engine::newGame(seed), Ai::seed
  per seat, and nextHand() deals from the already-seeded m_rng.
  The reversi two-second search budget was measured at 4 ms, so
  it is not close. Neither is evidence-free, but neither
  explains it.

  Worth knowing while chasing it: a single unexplained red run
  is the same signal as a green run over a stale binary, and
  this project has a documented trap for exactly that -- chaining
  a build and a test on one shell line races the linker. That is
  NOT what happened here (build and run were separate calls),
  which is what makes it worth an item rather than a shrug.

  Not caused by that session's changes: the engine additions were
  new functions plus two display-only Rules fields, and the view
  is not linked into gameshub_selftest at all.

  Next step is to catch it with output rather than to guess:
  loop ctest with --output-on-failure and keep the log until it
  reproduces.
  Resolved (2026-09-13). Caught with output: a copy of gameshub_selftest
  looped until it failed, on run 35 of 40, with one FAIL -- "minesweeper:
  the first click hit a mine". The game was right and the check was wrong.
  minesweeperRules() failed a first click whenever the field was no longer
  Playing, and a first click that flood-fills every safe square leaves it
  Won. Proved by pinning each seed from 0 to 199,999, building the 9x9
  ten-mine field and clicking the centre: seven first clicks won (the
  first at seed 527) and none lost. At 200 random fields a run, that is
  roughly one red run in 140 with nothing broken.

  Fixed in tests/selftest.cpp. firstClickSafe() holds the condition, now
  "not Lost and not a mine", and the loop uses it. A new check,
  minesweeperFirstClickMayWin(), pins seed 527, asserts that the first
  click really does win, and asserts that firstClickSafe() accepts it.
  With the old condition in the helper it FAILED; with the new one it
  passes. It runs last in main(), because pinDealSeed() is process-wide
  and would otherwise turn every later random board into a fixed one.
  Not the canastaMatch or Reversi suspects this bullet ruled out.
  Correction (2026-09-13). The seed above was wrong on Windows. CI's Windows
  leg failed on 481a797 with one FAIL, "minesweeper: seed 527's first click
  clears the field": Minefield::placeMines used std::shuffle, which MSVC's
  library consumes differently from libstdc++, so seed 527 laid other mines
  there. CLAUDE.md § Traps names minefield.cpp as needing exactly this
  treatment before any test seeds it, and it was missed.

  placeMines now shuffles by hand, as shuffleCards() in card.cpp does, so a
  seed lays the same mines on every compiler. Re-running the seed search on
  the new placement: 3 of 200,000 first clicks win, the first at seed
  127920, and none lose. minesweeperFirstClickMayWin() pins 127920. The
  self-test and gameshub_uitest both pass locally on it; the Windows leg is
  confirmed by CI on the push that carries it, not here. sudokugrid.cpp
  still calls std::shuffle, and nothing seeds it in a test today.
  **Layman:** One test run went red and nothing since has reproduced it, so something in the suite is not as repeatable as it looks.
  Kind: investigate.
  Source: in-session-2026-08-24.

- ✅ [GHUB-0195] **A newer clang-tidy flags IndexPlacement's uninitialised fields in cardart.cpp.**
  Seen 2026-09-13 running the locally installed clang-tidy over
  src/cards/cardart.cpp while shipping GHUB-0064:
  cppcoreguidelines-pro-type-member-init on struct IndexPlacement, whose
  baseSize, room and inkRight have no initialisers. The struct is
  unchanged by that work and identical at c9ca6a9, whose CI tidy job
  (clang-tidy 18, pinned) passed.

  Filed rather than fixed, per CLAUDE.md § Releasing: the pinned version
  is what "stay at zero" measures against, and a newer local finding is
  filed. placeIndex() assigns every field before returning, so nothing
  reads an uninitialised value today. The fix is a default member
  initialiser on each of the three.
  Resolved (2026-09-13): baseSize, room and inkRight carry a default member
  initialiser of 0.0. The local clang-tidy reports nothing on
  src/cards/cardart.cpp afterwards, the build passes with GAMESHUB_WERROR,
  and gameshub_uitest passes. placeIndex() still assigns all three, so no
  drawn card changes.
  **Layman:** A newer version of the code checker points at one small struct in the card-drawing code; it is not a bug today, and the version CI uses does not report it.
  Kind: chore.
  Source: in-session-2026-09-13.

## 1.2.0 — The card games, by keyboard and in motion

The card games and Hearts take the keyboard scheme the owner chose on
2026-09-21: arrows between piles, Space to lift and Space again to drop.

The same views gain card flights. All three items work on one lift-and-drop
path, so they land together.

- ✅ [GHUB-0069] **Every card move needs a drag, except the one move that does not.**
  Klondike and FreeCell already answer part of this: a double-click sends a card
  to its foundation, which is the most frequent move in both games and the one
  players most resent dragging. Everything else — a run between tableau columns, a
  card into a free cell, a Spider sequence onto another column, a Pyramid pairing
  — is drag-only. Press, hold, travel, release, and if the release lands wrong the
  run goes back where it came from.

  A press-hold-drag over a long distance is a fine interaction for someone with a
  steady hand and a clear view of both ends of the journey, and a poor one
  otherwise. This project already treats that as a design constraint rather than a
  preference everywhere else — it is why melds are drawn large, why the computer
  pauses long enough to follow, and why the last discard is spelled out in words.
  The input side has not had the same attention.

  Click-to-select then click-to-place, alongside dragging rather than instead of
  it. The selected run lifts exactly as it does mid-drag, the legal destinations
  can be marked while it is held, and the second click completes or a click
  elsewhere cancels. Chess already works this way — `ChessView` highlights
  destinations on selection — so the interaction exists in the codebase and the
  question is bringing the card games in line with the board games.

  It costs nothing to keep drag working, and the two can share a path: a drag is
  already a lift plus a drop, and this makes the lift and the drop independent of
  whether the button stayed down. Whichever game gets a rules core first under
  GHUB-0066 is the natural place to try it, since the lift/drop logic is exactly
  what that extraction has to pull out of the mouse handlers anyway.
  Owner's calls (2026-09-29), not yet built. In Klondike, Spider and
  FreeCell a plain click (no drag) picks a card up with the cards under
  it, exactly as Space does on the keyboard; a click on another pile puts
  them down there, and a click on the same card or Escape puts them back.
  Dragging keeps working and double-click still sends a card home. Legal
  destinations are NOT marked yet -- ship click-to-move first; marking
  can be its own item once he has played with it. The keyboard work of
  GHUB-0168 already holds a run in all three (m_keyHolding + m_drag), and
  today a plain click only moves the cursor, so the click becomes the
  same press. Pyramid already pairs by click.
  Progress (2026-09-29), UNCOMMITTED in the working tree: klondikeview,
  spiderview, freecellview (.h/.cpp) and tests/uitest.cpp. A release
  with no drag calls pressAtCursor (lifts); a press while m_keyHolding
  moves the cursor to the clicked pile and calls pressAtCursor (drop /
  refuse-keep / own pile puts back), felt puts back; a double-click puts
  a held run back BEFORE hit-testing, or the send plays the card under
  the lifted one. New public cursorRect() (the rect paintEvent draws the
  cursor in) lets tests aim clicks. 15 new click checks PASS. THREE OLD
  CHECKS FAIL: spider translation/toolbar round-trip ("spider: and a game
  set that way saves" and the two after it). startedSave() pokes the
  surface; a click now lifts a run, and a later stock click while
  holding keeps holding (Space's behaviour), so no row is ever dealt.
  Open design call: a stock click while holding should probably put the
  run back and deal, since the stock is never a destination (Klondike
  likewise). Then: rerun uitest, mutate each part, design.md (its
  Klondike paragraph's "a mouse press first puts back anything the
  keyboard is holding" is now false), CHANGELOG, commit, push. Also seen
  while reading, unverified: FreeCell's double-click sends a pile's TOP
  card even when a buried card was clicked -- Klondike guards this
  (GHUB-0160), FreeCell does not.
  Resolved (2026-10-07): shipped in Klondike, Spider and FreeCell. The three
  red Spider checks were not the stock: a lift banks an undo snapshot, so
  a card merely held up made saveState() call an untouched deal worth
  keeping, and deactivate() then put it back and emptied the save. Fixed in
  all three (undoDepth() discounts the held run's snapshot), which Space
  had too. A stock click while holding now puts back and deals. uitest
  982/0; 16 mutants of the new paths all killed, the two double-click
  put-backs only after precise checks were added. FreeCell's buried-card
  double-click is GHUB-0201.
  Owner confirmed (2026-10-08): a click on the stock while holding a card
  puts the card back and deals, as shipped.
  **Layman:** You have to drag cards with the mouse held down; only sending a card to a foundation can be done with a double-click.
  Kind: accessibility.
  Source: in-session-2026-08-20.

- ✅ [GHUB-0065] **One game animates and thirteen teleport.**
  Canasta has card flights. Nothing else does. In every other game a card is in
  one place, and then it is in another, with nothing in between: a deal arrives
  fully formed, a run lands on a foundation, a trick gathers itself up. The move
  happened and the screen reports the result.

  Motion is information, and it is the kind this player can use. It answers *what
  just changed and where did it go* -- which a redraw of the finished position
  does not answer at all, because by the time you look, the change is over. An
  auto-move to a foundation in Klondike, FreeCell or Spider is the clearest case:
  cards leave on their own, several at a time, with no indication of which ones
  went or where from.

  **Reuse Canasta's design, and read its traps before writing a second
  implementation.** They are documented and they were expensive. A card in the air
  must be suppressed at its destination or the eye sees it twice. The match
  between a flight and a card is consumed one per flight -- without that, two
  identical cards arriving together suppress both destination copies and one card
  vanishes, which is routine rather than exotic in a two-pack game. And a flight
  carries a captured destination point, so anything that moves the layout has to
  clear the flights first or a card lands where its target used to be.

  Two boundaries. **An animation timer is a timer**, so whatever gets built here
  owes GHUB-0046 a `deactivate()` that stops it -- adding motion to thirteen games
  without that would multiply the exact fault that section is about. And this is a
  large surface if taken all at once; the auto-moves above are where the ambiguity
  actually is, and dealing animations are the pretty part rather than the useful
  part. Start where a player currently cannot tell what happened.
  Progress (2026-08-28): the auto-move half is done — the part the
  bullet says to start with. Left open deliberately; the rest of the
  surface it describes is untouched.

  A correction first. The bullet's clearest case — "an auto-move to a
  foundation, cards leave on their own, SEVERAL AT A TIME" — is not
  behaviour this app has. KlondikeTable::autoFinishStep() exists and
  is called by the self-test and by nothing else; no view offers it.
  So the teleports a player actually meets are a double-click sending
  ONE card home, and Spider harvesting a completed run. Both are now
  animated.

  src/cards/cardflight.* is the shared piece: a card, where it left,
  where it is going, an eased position and a stagger. Presentation, so
  it sits in GAME_VIEW_SOURCES even though it needs nothing from
  QtWidgets — the reasoning legibility.cpp already carries. Two of
  Canasta's three traps are handled inside it: suppressAt() consumes
  ONE flight per answer, so two identical cards arriving together
  suppress two destination copies rather than one twice, and a locked
  test covers exactly that. The third cannot be — a flight carries a
  destination captured when the card left, so the caller must clear
  them when the layout moves. All three views therefore clear on both
  deactivate() and applyLegibility(); the caption band comes off the
  height these games solve their card size from, so the switch moves
  every rect on the surface.

  Each view owns a QTimer and so overrides deactivate(), which is
  GHUB-0046's boundary and the rule CLAUDE.md states structurally
  rather than by observation.

  Spider is the starkest and got the most care: thirteen cards leave a
  column at once, staggered so it reads as a sequence. They fly to the
  stock corner, which is the only anchor on that surface meaning "put
  away" — Spider draws no completed-runs pile, and the count lives in
  the status bar, the one place this project knows the owner does not
  read. Giving those runs a home on the play surface is a layout change
  and a bigger item; the motion at least answers where they went.

  Tested rather than eyeballed, because --shot photographs a game the
  moment it opens and can never see a flight. flightsInTheAir() exists
  so a check can ask what no rendered picture can answer, on the
  precedent of SudokuView::marksFitAt. Klondike and FreeCell open fresh
  deals until one has a home-able ace (three, both times) and assert
  the card flies, lands and stops the timer. Spider's position is
  BUILT — a one-suit game, King down to Two in the first column, the
  Ace alone in the second — because no amount of poking at a random
  deal completes a run; it then asserts all thirteen fly, that they are
  still going after a tick that would have finished one unstaggered
  card, and that they all arrive.

  Still to do, and why this stays open: dealing animations (the bullet
  calls them the pretty part rather than the useful part), Klondike's
  stock and waste, Pyramid's matched pairs, the board games, and
  Spider's harvest via dealRow rather than a drop — that path can
  complete several runs across several columns at once and needs the
  table to say which, where the drop path already reports its column.

  Frame cost unchanged: canasta at rest 7.69 against the 7.70 recorded
  on 2026-08-25. It costs nothing when nothing is flying. ctest 6/6.
  Shipped in 0.5.0 (2026-08-31): the auto-move half only, so this
  stays open. The release notes describe the work but deliberately do
  NOT cite this id on the entry's bullet line — cut-release reads a
  bullet-line id as a claim that the item closed, and stops the release
  when the roadmap disagrees. The id sits in the entry's prose instead,
  which that gate treats as a cross-reference rather than a claim. Put
  the citation back on the bullet line when the rest lands: the deals,
  the board games, Klondike's stock and waste, Pyramid's matched pairs,
  and Spider's harvest via dealRow.
  Progress (2026-10-19): Spider's dealt row, commit ab2233b. Each dealt
  card flies from the stock to its column in turn, and a run the row
  finished sits complete for a beat, then leaves for the stock corner.
  SpiderTable::dealRow now reports the columns it harvested, which
  closes the "Spider's harvest via dealRow" gap named above. A press or
  a new deal lands dealt cards first, so a card hidden at its column is
  never lifted unseen. Flight::appearsWithin keeps the finishing Ace
  from being drawn twice.

  Still open: Klondike's stock and waste, Pyramid's matched pairs, the
  board games, and the opening deals.
  Progress (2026-10-20): Klondike's stock and waste, commit 1ef8bd1. A
  drawn card flies face up from the stock to the waste (Draw 3's three
  leave staggered), and a recycled waste goes back to the stock as a
  card back. The waste shows the card beneath until a drawn card lands;
  the stock keeps its recycle marker until the waste arrives. Any press
  lands those flights first (landStockCards), so a hidden card is never
  lifted or dealt unseen. restoreState now clears flights.

  Still open: Pyramid's matched pairs, the board games (Chess, Reversi,
  Draughts), and the opening deals.
  Progress (2026-10-20): Pyramid's taken cards, commit eb5bec0. A
  taken pair, or a King taken alone, flies from where it lay off past
  the right edge; the card picked first leaves first. Nothing receives
  them, so no press has to land them. Undo, a new deal, a restore,
  leaving the game and the legibility switch clear the air.

  Still open: the board games (Chess, Reversi, Draughts) and the
  opening deals.
  Progress (2026-10-20): Chess, commit 4404156. A moved piece slides
  from its old square to its new one, and a castle's rook slides with
  the king. A taken piece stays on its square until the taker arrives.
  Slides are measured in squares, so a resize or the legibility switch
  cannot strand one. Any press lands the slide first; New Game, Undo,
  a restore and leaving the game clear the air.

  Still open: Reversi, Draughts, and the opening deals.
  Progress (2026-10-20): Reversi, commit 159bb85. Each captured disc
  turns over on its axis, old colour to edge-on to new. The discs
  nearest the one placed turn first, the rest following outward along
  each line. New Game, Undo, a restore and leaving the game finish the
  turning.

  Still open: Draughts and the opening deals.
  Progress (2026-10-20): Draughts, commit b5e7aca. The moved piece
  travels its route a leg at a time, and each jumped man stays on its
  square until the jumper has passed over it. Any press lands the move
  first; New Game, Undo, a restore and leaving the game clear the air.
  The board games are done.

  Still open: the opening deals.
  Owner's decisions on the opening deals (2026-10-20): animate on New
  Game only; a game opened with nothing in progress shows its table at
  once, as a resumed one does. Any press lands every card still in the
  air, so the game is ready at once and a hidden card is never lifted
  unseen. Games: Klondike, Spider, FreeCell, Pyramid and Hearts
  (Canasta already deals in motion).
  Done (2026-10-20): the opening deals. New Game deals in motion in
  Klondike (ebf9907), Spider (000681e), FreeCell (db08860), Pyramid
  (c436430) and Hearts (d51bf77), whose next hand deals the same way and
  whose computers wait for the deal to land. A game simply opened is
  dealt still; any press lands the deal. With the board games and the
  earlier slices, every game that teleported now shows its moves. The
  release-notes citation the 0.5.0 note held back can go on the bullet
  line now.
  **Layman:** Only Canasta shows cards moving; everywhere else a card is simply somewhere else the next time you look.
  Kind: ux.
  Source: in-session-2026-08-20.

- ✅ [GHUB-0200] **FreeCell's run highlight can misjudge what fits after a card goes to a cell.**
  FreeCellTable::dropOnCell and dropOnFoundation never reset
  m_liftedColumn; only dropOnColumn, putBack, undo, deal and restore do.
  So after the last card of a column goes to a cell, maxMoveSize still
  excludes that now-empty column, and paintEvent's gold/red run
  highlight under-counts the move limit until the next lift() resets it.
  Found by reading the code for GHUB-0168; not reproduced yet. Fix: reset
  it in both drops, with a selftest check on maxMoveSize after a
  column-emptying cell drop.
  Resolved (2026-09-29): dropOnCell and dropOnFoundation now clear
  m_liftedColumn once the drop LANDS -- never on a refusal, since the
  keyboard keeps a refused run in hand and its column is still not free.
  Regression check freecellALiftedColumnIsForgottenOnceTheDropLands in
  tests/selftest.cpp: red first (4 vs 8 for the cell, 5 vs 10 for the
  foundation), green with the fix. Four mutations, all killed: either
  reset removed, or either reset moved before its refusal.
  **Layman:** After you park a card, the colour that says whether a run will fit can be wrong until you pick up the next card.
  Kind: fix.
  Source: in-session-2026-09-28.

- ✅ [GHUB-0201] **FreeCell's double-click sends a column's top card even when a buried card was clicked.**
  FreeCellView::mouseDoubleClickEvent hit-tests the clicked card, then calls
  sendToFoundation on the pile, which moves the pile's TOP card. Nothing
  checks that the click landed on the top card, so a double-click on a
  buried card plays a different card. KlondikeView guards this since
  GHUB-0160 (a buried card is a miss, not a move). Found by reading on
  2026-10-07 during GHUB-0069; not yet reproduced by a test. Fix: the same
  guard, plus a uitest check that double-clicks a buried card and asserts
  nothing moved.
  Resolved (2026-10-07): the Klondike guard, in mouseDoubleClickEvent.
  tests/uitest.cpp double-clicks a five buried under an ace and asserts
  nothing moved; red before the guard, green after, and a double-click on
  the ace itself still sends it home.
  **Layman:** In FreeCell, double-clicking a card under other cards can send the wrong card to the foundations.
  Kind: fix.
  Source: in-session-2026-10-07.
  Lanes: freecell.

- ✅ [GHUB-0209] **Minesweeper sounds a click only when the click changes the board.**
  Today every left click or Space plays the dig sound, and every right
  click or F plays the flag sound, whether or not anything happened: a
  number whose flags do not match, a number with nothing left to open,
  a flag on an open square. Owner's request 2026-10-15: sound only where
  the click produces a result. Minefield's reveal, chord and toggleFlag
  report whether they changed the board, and the view plays a sound only
  then. A middle-click chord that opens squares now sounds too.
  Shipped 2026-10-15. minesweeperClicksSayWhetherTheyChangedTheBoard in the
  self-test pins every no-op the owner named on a hand-built board. The
  view's choice to stay silent is not tested (Sound has no test hook);
  it reads the return values directly.
  **Layman:** Clicking a number that cannot open anything, or a square already open, stays silent, so the sound tells you the click did something.
  Kind: enhancement.
  Source: user-request-2026-10-15.
  Lanes: minesweeper.

## 1.3.0 — Getting around the app

One window, one place for settings, and quicker ways between games.

GHUB-0060 carries the old remembered size across rather than dropping it. That
was the owner's call on 2026-09-24. Nothing breaks for a player who upgrades, so
this stays a MINOR.

GHUB-0030 lands with GHUB-0068, because that settings dialog is the second
writer it waits for.

- ✅ [GHUB-0060] **One window that stays where you put it, instead of fifteen remembered shapes fighting each other.**
  **This reverses a deliberate feature, and the owner has asked for it.**
  `hubwindow.cpp`'s `geometryKey()` stores a separate geometry per page --
  `window/geometry/<game>` for each of the fourteen, plus `window/geometry/menu`
  for the tile grid -- and `applyPageGeometry()` restores it on every switch. The
  intention was that each game reopens at the size it was last played at, and
  CLAUDE.md records it as a feature of the hub.

  In use it produces exactly the reported symptom, and two details make it worse
  than it sounds. `restoreGeometry()` restores POSITION as well as size, so the
  window does not merely resize -- it jumps across the screen. And the tile grid
  owns a geometry too, so a round trip of grid to Chess to grid to Spider resizes
  and relocates the window four times. Fifteen geometries drifting apart
  independently is not a set of remembered preferences; it is a window that will
  not sit still.

  The replacement is one key. One window geometry for the whole app, written when
  it closes, restored when it opens, and untouched by switching pages.

  **The trap that will break a naive version of this, and the pattern that already
  solves it.** Games have different minimum sizes -- Canasta's `minimumSizeHint()`
  returns 900x656 while the legibility switch is on -- and Qt CLAMPS a window up
  to the current page's minimum. With one shared geometry, opening Canasta once
  would grow the window, `rememberPage()` would write that grown size back as the
  user's preference, and every other game would inherit it permanently. That is
  the identical trap CLAUDE.md documents for the legibility switch, and
  `applyLegibility` already solves it: keep the pre-clamp size and put the window
  back on the way out. Copy that, do not reinvent it.

  Two smaller things to carry. The fifteen old keys should be removed rather than
  left behind, and CLAUDE.md warns that anything sweeping stored state has four
  families to handle -- `display/legibility`, `donate/*`, `window/geometry/*` and
  `saved/*` -- so touch only the one. And the first-run default is 880x680 while
  `kFitsBesideYourWork` is 960x1000; a single remembered size makes that opening
  number matter more than it did, since it is now the shape everything starts in.
  Owner's call (2026-09-24): carry the old size across rather than drop
  it. Which of the fifteen old sizes seeds the new key is still to decide when
  this is built. Nothing breaks for an upgrading player, so this is a MINOR and
  lands in 1.3.0. Dropping the old sizes instead would make that
  release 2.0.0.
  Owner's call, 2026-10-29: the tile grid's old size
  (window/geometry/menu) seeds the new key. Shipped 2026-10-29: one key,
  window/geometry, restored once when the window opens; the first
  write deletes the per-page children. keepChosenSize() puts the size
  back after a page's minimum clamped the window up, and a clamped size
  is never stored. Locked by the uitest "one size:", "clamp:" and
  "upgrade:" checks; the first and last fail on the old hub, the clamp
  checks were proved by two deliberate breakages.
  **Layman:** The window should stay the size and place you left it, rather than resizing and hopping about every time you open a game.
  Kind: ux.
  Source: user-request-2026-08-20.

- ✅ [GHUB-0068] **There are five places to change a setting and no place to change settings.**
  Sound is a toolbar toggle. Legibility is the toolbar toggle beside it.
  Minesweeper's difficulty is a toolbar action inside Minesweeper. Canasta's house
  rules are a dialog reached from inside Canasta. The donate prompt's on/off lives
  in the donate dialog under Help. Each one is sensibly placed for the moment you
  want it, and there is nowhere to go to see what the app can be told.

  That has been survivable at fourteen games and two app-wide switches. It gets
  worse on a schedule: GHUB-0043 adds "check for updates automatically", which is
  the first setting with no natural home at all — it belongs to no game and to no
  toolbar — and the first-run question it asks has to be changeable afterwards or
  it is a decision the player is stuck with.

  A single Preferences dialog, reached from a menu, holding the app-wide switches
  — sound, volume, legibility, update checking, the donate prompt — with per-game
  rules staying where they are. The toolbar toggles stay too; a settings dialog
  that removes the one-click sound switch is a worse app, and this is about having
  a place where everything is visible, not about taking the shortcuts away.

  One thing to get right, because the app already has a rule about it. CLAUDE.md
  notes that stored state comes in four families — `display/legibility`,
  `donate/*`, `window/geometry/*` and `saved/*` — and that anything sweeping them
  has all four to handle. A Preferences dialog is where somebody eventually adds a
  "reset everything" button, and the warning already written down is that clearing
  the donate switch while leaving the counter fires the prompt on the very next
  start. If that button is built, it handles all four or it is not built.
  Shipped 2026-11-04. Settings → Preferences
  (QKeySequence::Preferences): sound, volume (new, stored as
  audio/volume), large play, the support reminder. Applies at once;
  Close only. Toolbar switches kept. No reset button built. GHUB-0043's
  update-checking switch goes here when it is built.
  **Layman:** Preferences are scattered across the toolbar, a menu and a dialog, with no single settings window.
  Kind: ux.
  Source: in-session-2026-08-20.

- ✅ [GHUB-0030] **The toolbar label goes stale if anything but the button moves the switch.**
  Not a defect today, and deliberately not fixed while filing: the
  toolbar action is the only writer of Legibility, so its own toggled
  signal keeps the label right, and spec GHUB-0017 §4.3 specifies
  exactly that code after three cold-review loops.

  It is a hazard for the per-game passes. The action subscribes to
  itself, not to Legibility::changed, so a second writer — a keyboard
  shortcut, a settings dialog, a game offering its own toggle — leaves
  the button reading "🔍 Normal" while large play is on. Seen directly:
  driving Legibility::instance().setEnabled(true) from a test renders a
  toolbar still labelled Normal and unchecked.

  The fix is one connect from Legibility::changed to the label, guarded
  against the loop back through setEnabled. Worth doing the moment a
  second writer appears, not before. Spec §10 already records that
  nothing checks this label — it was found by rendering the toolbar,
  which is the only thing that can see it.
  **Layman:** The 'Large / Normal' button would show the wrong word if the setting were ever changed from somewhere other than that button.
  Kind: accessibility.
  Source: in-session-2026-08-14 (observed while rendering the hub for GHUB-0017).
  Checked, not fixed (2026-09-08). This bullet's own condition is "the
  moment a second writer appears, not before", so the question is whether
  one has, and the answer is no.

  Searched src/ for Legibility::instance().setEnabled: the only production
  caller is still HubWindow::buildChrome's toolbar action. main.cpp reaches
  setEnabledForSession instead, which is a different method and only inside
  takeShot -- a --shot run exits without ever showing a toolbar, so it
  cannot leave a label stale in front of anybody.

  So the hazard is unchanged rather than realised. The trigger to watch for
  is GHUB-0068, the settings dialog: a legibility control there is the
  second writer this bullet predicts, and the one connect should land in the
  same change rather than after it.
  Shipped already, found 2026-10-29. e928fc3 (2026-09-02, GHUB-0155..0157)
  added the connect from Legibility::changed to the button's setChecked,
  for --legible; the 2026-09-08 check above missed it. The hub block in
  tests/uitest.cpp that asks whether the button "follows the switch when
  something else moves it" locks it. Proved red 2026-10-29: with that
  connect removed and rebuilt, that check and "and carries its label
  across with it" both fail; restored, all UI checks pass.
  Release note (1.3.0): no CHANGELOG entry -- the fix shipped in e928fc3
  on 2026-09-02 under GHUB-0155..0157; closing it here changed nothing a
  player sees.

- ✅ [GHUB-0061] **There is no way to get from one game to another without going back to the front door.**
  The menu bar holds one menu, `&Help`. Every move between games goes through the
  tile grid: Escape or the toolbar's back button to the grid, scroll to the tile,
  click it. For a collection whose whole premise is fourteen games in one place,
  the only route between any two of them is via the lobby.

  A `&Games` menu listing all of them, each opening its page directly, is a small
  addition that does most of the work of making this feel like one application
  rather than a launcher. The tile grid stays exactly as it is -- it is a good
  front door, and the miniatures are part of the character of the thing. This is
  the route for someone who already knows where they are going.

  Three things it gets for free. It makes the REGISTERED game names visible, which
  is what `--game` takes and is a documented trip hazard -- Klondike is registered
  as "Solitaire" and the flag wants the registered name. It gives every game a
  natural home for a `Ctrl+<n>` accelerator if that turns out to be wanted. And it
  scales where the grid does not: fourteen tiles at 190 pixels are already five
  rows deep and the first-run window is 880x680, so the bottom rows need scrolling
  on a fresh install today. Nine more games are queued and Bridge has just joined
  them -- at twenty-four tiles the grid is a scrolling list with pictures, while a
  menu is still a menu.

  The grid's own density is worth a look at that point, but it is a separate
  question and should not be bundled here.
  Shipped 2026-10-29: a &Games menu before &Help, built from the
  registry, so a new game joins it with its tile. It leads with the
  toolbar's own "All Games" action, which hides on the tile grid.
  No Ctrl+<n> accelerators: the item left them as "if wanted".
  **Layman:** To switch games you must always return to the tile screen first; there is no menu listing the games.
  Kind: ux.
  Source: in-session-2026-08-20.

- ✅ [GHUB-0062] **The hub knows which games you have left half-played and shows it in the one place he does not look.**
  The save machinery works and is invisible. A game that overrides `saveState()`
  is stored on close and restored the next time it is opened, with no dialogue
  anywhere -- which is the right design. But the hub then announces it with
  `m_status->setText("Carried on from where you left off.")`, and the status bar is
  specifically the place the owner does not read during play. So the one signal
  that a half-finished game came back sits where it will not be seen, and the
  first indication that anything resumed is recognising the position on the board.

  The tiles have the same gap in the other direction. Each paints its name, its
  blurb and its miniature, and a game with a hand in progress is indistinguishable
  from one that has never been opened. The information exists -- `openGame()`
  already reads `QSettings().value(saveKey(e.name))` -- it is simply never shown
  until you are inside.

  So: mark a game that has something stored, on its tile and on the `&Games` menu
  entry above. "Continue" rather than "Play", or a small corner mark; the wording
  matters less than the fact that the front door stops lying about what is behind
  it. And say it on the play surface when a game resumes rather than only in the
  status bar.

  Two cautions. **Do not read settings from `paintEvent`** -- fourteen QSettings
  lookups per repaint of the grid, which hovers repaint constantly, is exactly the
  kind of cost the Performance section is about; read once when the grid is shown
  and hold it. And the existing rule that an empty state clears the stored save is
  what keeps this honest: a finished game correctly carries no mark, so the
  indicator means "in progress" rather than "has ever been played".
  Shipped 2026-10-29: a gold "In progress" badge across the top of
  the tile's miniature, "— in progress" after the name in the Games
  menu, and a notice over the board for six seconds on a resume,
  sized up with large play. Settings are read when the grid or the
  menu is shown, never from a paint.
  **Layman:** Games you have in progress look exactly like games you have never opened, and the only notice that a game resumed appears in the status bar.
  Kind: ux.
  Source: in-session-2026-08-20.

- ✅ [GHUB-0167] **Filter the tile grid, including a favourites filter.**
  The grid lists every game and nothing narrows it; it already
  scrolls, and the roadmap queue adds more.

  Filter by a category the game itself declares at registration, not
  by a list held in the filter bar -- a list is a second copy that
  goes stale the day a game is added, and the grid is built from the
  registry. Proposed categories, one per game: Board (Chess, Reversi,
  Draughts), Cards (Solitaire, Spider, FreeCell, Pyramid, Hearts,
  Canasta), Puzzle (Minesweeper, Sudoku, 2048) and Arcade (Snake,
  Pinball). A game names exactly one, so the filters partition the
  grid rather than overlapping.

  Favourites is the second filter and is per player, so it is stored
  state rather than a registry property -- a starred-name list beside
  the other app-wide settings, toggled from the tile. Note the reset
  sweep in CLAUDE.md: a new app-wide settings family has to be added
  to whatever clears stored state, or a reset leaves it standing.

  Open for the owner: whether the filters are toggle buttons above
  the grid or a combo box, and whether "All" is a filter or the
  absence of one.
  Owner's call, 2026-10-29: the filters are a row of toggle buttons
  above the grid, not a combo box, and "All" is a button of its own,
  first in the row and lit when nothing is filtered.
  Shipped 2026-11-04. Filter row above the grid (All, Board, Cards,
  Puzzle, Arcade, Favourites), each game's kind declared in
  buildEntries(); a star on each tile, clicked or F, stored under
  hub/favourites; the lit filter under hub/filter. Board: Chess,
  Reversi, Draughts. Cards: the six card games. Puzzle: Minesweeper,
  Sudoku, 2048. Arcade: Snake, Pinball.
  **Layman:** The game list gets buttons to show only one kind of game, and a star to keep your favourites together.
  Kind: feature.
  Source: user-request-2026-09-02.

- ✅ [GHUB-0216] **Pyramid's draw slides to the waste instead of jumping there.**
  Left over from GHUB-0065, which animated Pyramid's deal and its taken
  pairs but not the stock. A draw now flies the card from the stock to
  the waste, and a redeal flies one face-down card back to the stock,
  as Klondike's draw and recycle do. The waste shows the card beneath
  until the drawn one lands, and the stock shows its Redeal slot until
  the redealt pile arrives. A press lands either at once, as it lands
  the deal. Shipped 2026-10-21; checks in gameshub_uitest's Pyramid
  flight block.
  **Layman:** In Pyramid, a card you draw now slides from the stock to the waste, and a redeal slides the pile back.
  Kind: enhancement.
  Source: in-session-2026-10-20.

- ✅ [GHUB-0217] **The turn light is a glow alone, with no ring drawn round it.**
  Owner's call, 2026-10-21: "the circle (more like an ellipse) drawn
  around the active player light, can we remove that please. The
  spotlight is sufficient." The ring is the outline Theme::paintTurnLight
  draws over the glow, kept so the cue did not depend on colour alone;
  the owner has ruled the glow enough. The uitest check "the turn light
  carries an outline" goes with it.
  Shipped 2026-10-21. Theme::paintTurnLight draws the gradient alone;
  spec GHUB-0063 § 1, § 4.1, INV-6 and § 15 amended, no review gate at
  the owner's choice.
  **Layman:** The gold ring around the active player's light goes; the glow stays.
  Kind: ux.
  Source: user-request-2026-10-21.

- ✅ [GHUB-0218] **On a card, the keyboard cursor is a slim outline outside the card, not a band over its edge.**
  Owner's report, 2026-10-21: the border round the cards makes some
  of them harder to see. It is the keyboard cursor:
  Theme::paintCellCursor draws a gold band INSIDE the rect, 7% of its
  width, so on a card it covers the corner index. Owner chose: draw
  it outside the card, thinner, in the card games (Klondike, Spider,
  FreeCell, Pyramid, Hearts, Canasta). Board games keep the in-cell
  cursor, since their squares touch and there is no outside.
  Shipped 2026-10-21. Theme::paintCardCursor: a 2.5 px gold line
  (4 px in large play) 2 px outside the card, rounded to CardArt's
  corner, with a dark hairline outside. Klondike, Spider, FreeCell,
  Pyramid, Hearts and Canasta use it; the board games keep
  paintCellCursor. Checked by cardCursorLeavesTheCardAlone, and by eye
  on --shot pictures of Klondike and Hearts.
  **Layman:** The gold frame that marks your place no longer covers the edge of the card, where its number and suit are.
  Kind: ux.
  Source: user-request-2026-10-21.

- ✅ [GHUB-0219] **The keyboard cursor shows only once you use the keys, and hides when you click.**
  Owner's call, 2026-10-21, with GHUB-0218: hidden until a key moves or
  presses it, hidden again on a mouse click. Every game with a
  keyboard cursor.
  Shipped 2026-10-21. GameView::event sets keyboardCursorShown() on a
  key press and clears it on a click; every game with a cursor but
  Sudoku paints it only while it holds. Checked by
  cursorWaitsForTheKeys in tests/uitest.cpp.
  **Layman:** Playing with the mouse shows no cursor frame at all; pressing an arrow key brings it back.
  Kind: ux.
  Source: user-request-2026-10-21.

## Full review 2026-12-04 — fixes

Every confirmed finding of the full-codebase review of 2026-12-04 (tag
review-full-2026-12-04), worked before any other roadmap work: security first,
then bugs, then the rest, one batch per session. Each item names its review
type. The review reports stay on the reviewing machine.

### Fixes 1 — security

- ✅ [GHUB-0265] **Build: bump brotli, certifi and soupsieve in the Qt installer pins, which carry published advisories.**
  Review: Codebase. Severity HIGH. Full review 2026-12-04, ledger row
  update-build-54.
  Where: scripts/install-qt.py:34, scripts/install-qt.py:36,
  scripts/install-qt.py:51.
  Fix: brotli==1.2.1, certifi==2026.11.20, soupsieve==4.1.4 (PyPI
  latest; beautifulsoup4 4.15.0 requires soupsieve>=1.6.1, so 4.x fits).
  Can ride with GHUB-0213, as the dependency report suggests, but need
  not wait for it. Then run the release workflow by hand.
  Test: OSV query over CONSTRAINTS returns these advisories today and
  none after.
  Fixed 2026-12-04 with GHUB-0269: brotli 1.2.1, certifi 2026.11.20,
  soupsieve 4.1.4, now in scripts/install-qt-requirements.txt. OSV over the
  old pins returned these advisories; over the new 28, none. Still owed:
  run the release workflow by hand before the next tag.
  **Layman:** Three Python packages pinned for the Qt installer have published advisories (brotli CRITICAL, certifi CRITICAL, soupsieve HIGH), and they run in the jobs that build the signed downloads.
  Kind: security.
  Source: full-review-2026-12-04.

- 🚧 [GHUB-0266] **Score book: tighten the shared-room database rules (input validation).**
  Review: Codebase. Full review 2026-12-04 (tag review-full-2026-12-04).
  Files: scorepad/README.md.
  Details, remedy and test: the local review ledger, row scorepad-03,
  kept off this public repository.
  Rules tightened in scorepad/README.md 2026-12-04: every field the app
  writes is typed and size-limited, unknown fields are refused, and hand
  and game indexes stop at three digits. tests/scorepad-rules-test.mjs
  (ctest scorepad_rules) models the database and was red first. Owed by
  the owner: paste the new rules into the Firebase console (Realtime
  Database, Rules) and try one write in the Rules Playground; then flip
  this to shipped.
  **Layman:** A security fix found by the December review; details are kept private until it is fixed.
  Kind: security.
  Source: full-review-2026-12-04.

- ✅ [GHUB-0267] **Score book: harden how shared-room data is read (input validation).**
  Review: Codebase. Full review 2026-12-04 (tag review-full-2026-12-04).
  Files: scorepad/index.html.
  Details, remedy and test: the local review ledger, row scorepad-04,
  kept off this public repository.
  Fixed 2026-12-04: sanitise() reads every list through asList(), which
  turns any value into a list of objects (an index-keyed object in number
  order), and the room listener catches a throw and shows the error line.
  New ctest case scorepad_sanitise (tests/scorepad-sanitise-test.mjs) runs
  the page's own functions under node; 13 checks red first.
  **Layman:** A security fix found by the December review; details are kept private until it is fixed.
  Kind: security.
  Source: full-review-2026-12-04.

- ✅ [GHUB-0268] **Updater: bind the signature check more tightly (integrity), before the update key ships.**
  Review: Codebase. Full review 2026-12-04 (tag review-full-2026-12-04).
  Files: src/update/updater.cpp, src/update/updatelogic.cpp,
  .github/workflows/release.yml.
  Details, remedy and test: the local review ledger, row
  update-build-01, kept off this public repository.
  Fixed 2026-12-04: the release signature now covers the asset's name
  (which carries the version), a newline, then its bytes, and the updater
  also refuses a download that does not start as a type-2 AppImage. Both
  sides changed together: release.yml and releaseSignatureMatches().
  Self-test and UI test seen red first.
  **Layman:** A security fix found by the December review; details are kept private until it is fixed.
  Kind: security.
  Source: full-review-2026-12-04.

- ✅ [GHUB-0269] **Build: pin every package the Qt installer runs (supply chain).**
  Review: Codebase. Full review 2026-12-04 (tag review-full-2026-12-04).
  Files: scripts/install-qt.py.
  Details, remedy and test: the local review ledger, row
  update-build-21, kept off this public repository.
  Fixed 2026-12-04 with GHUB-0265: every package install-qt.py installs,
  setuptools, setuptools-scm and wheel included, is pinned by version and
  hash in scripts/install-qt-requirements.txt and installed with
  --require-hashes; aqtinstall follows with --no-deps and
  --no-build-isolation. The real script was run in a scratch directory and
  pip freeze showed nothing outside the hashed file.
  **Layman:** A security fix found by the December review; details are kept private until it is fixed.
  Kind: security.
  Source: full-review-2026-12-04.

- ✅ [GHUB-0270] **Release: pin the AppImage packaging inputs (supply chain).**
  Review: Codebase. Full review 2026-12-04 (tag review-full-2026-12-04).
  Files: .github/workflows/release.yml.
  Details, remedy and test: the local review ledger, row
  update-build-22, kept off this public repository.
  Fix committed 2026-12-04, not yet verified: release.yml fetches the
  type2-runtime 20251108 asset against GitHub's digest and passes it as
  LDAI_RUNTIME_FILE; the Package step now fails if its log shows a runtime
  download. Running linuxdeploy locally was not permitted this session, so
  the first proof is the hand-run release workflow. Flip to shipped once its
  Package step passes.
  2026-12-16: hand-run release workflow 49860906078 on 0b3b70d: Verify,
  Portable zip and AppImage (Package step included) passed; Publish
  skipped.
  **Layman:** A security fix found by the December review; details are kept private until it is fixed.
  Kind: security.
  Source: full-review-2026-12-04.

- ✅ [GHUB-0271] **Updater: restrict what the release-notes view may load (untrusted content).**
  Review: Codebase. Full review 2026-12-04 (tag review-full-2026-12-04).
  Files: src/update/updatedialog.cpp.
  Details, remedy and test: the local review ledger, row
  update-build-11, kept off this public repository.
  Fixed 2026-12-04: the notes box now uses a document that loads no
  resource at all, and its Markdown is read with HTML off. A UI test seen
  red first; removing the document override alone turns it red again.
  **Layman:** A security fix found by the December review; details are kept private until it is fixed.
  Kind: security.
  Source: full-review-2026-12-04.

- ✅ [GHUB-0272] **Score book: check the integrity of the third-party code it loads (supply chain).**
  Review: Codebase. Full review 2026-12-04 (tag review-full-2026-12-04).
  Files: scorepad/index.html, scorepad/sw.js.
  Details, remedy and test: the local review ledger, row scorepad-12,
  kept off this public repository.
  2026-12-07: owner accepted the recommendation. Remedy: bundle the
  Firebase library with the score book instead of loading it remotely.
  2026-12-17: owner confirmed the 2026-12-07 decision still stands.
  2026-12-17: shipped in 53ea306 (Firebase 12.18.0 bundled; node book
  test red then green).
  **Layman:** A security fix found by the December review; details are kept private until it is fixed.
  Kind: security.
  Source: full-review-2026-12-04.

- ✅ [GHUB-0273] **Score book: limit how long shared rooms keep their data (data retention).**
  Review: Codebase. Full review 2026-12-04 (tag review-full-2026-12-04).
  Files: scorepad/index.html, scorepad/README.md.
  Details, remedy and test: the local review ledger, row scorepad-13,
  kept off this public repository.
  2026-12-07: owner accepted the recommendation. Rule: shared rooms
  expire after about 30 days.
  2026-12-17: owner confirmed the 2026-12-07 decision still stands.
  2026-12-17: shipped in 53ea306 (read rule in scorepad/README.md; node
  rules test red then green). 2026-12-17: owner published the new rules
  in the Firebase console; screenshot confirms the expiry read rule is
  live.
  **Layman:** A security fix found by the December review; details are kept private until it is fixed.
  Kind: security.
  Source: full-review-2026-12-04.

### Fixes 2 — updater, build and release

- ✅ [GHUB-0274] **Updater and build: The new AppImage is never synced to disk before it replaces the old one, so a power cut just after an update can leave the program empty or cut short.**
  Review: Codebase. Severity MEDIUM. Full review 2026-12-04, ledger row
  update-build-02.
  Where: src/update/updater.cpp:345, src/update/updater.cpp:367.
  Fix: On Unix, after flush() and before close():
  `::fsync(m_download->handle())`, failing the install if it fails.
  After the rename, open the directory (O_RDONLY|O_DIRECTORY) and fsync
  it. Before the key ships.
  Test: no red run: crash consistency after power loss cannot be
  reproduced in a test; review the call order instead.
  Shipped 2026-12-04 in 292f871: the download is fsync'd before the swap
  (a failed sync stops the install) and the folder after the rename. No red
  run: the symptom is a power cut.
  **Layman:** The new AppImage is never synced to disk before it replaces the old one, so a power cut just after an update can leave the program empty or cut short.
  Kind: fix.
  Source: full-review-2026-12-04.

- ✅ [GHUB-0275] **Updater and build: Once the app carries a real update key, a missing signing secret still publishes an unsigned release with a green run, and every installed copy silently stops being offered updates**
  Review: Codebase. Severity MEDIUM. Full review 2026-12-04, ledger row
  update-build-20.
  Where: .github/workflows/release.yml:438.
  Fix: Before the early exit, count the `0x` bytes on the
  kUpdatePublicKey line of src/update/updatekey.h; if there are any and
  the secret is empty, fail the job.
  Test: no red run in ctest: workflow step. Dry run: the step body with
  a 32-byte updatekey.h and the secret unset exits 0 today and must exit
  1.
  Shipped 2026-12-04 in 82f6459: an empty secret fails the job when
  updatekey.h carries a key. A dry run of the step with a 32-byte key and
  no secret exited 0 before, 1 after.
  **Layman:** Once the app carries a real update key, a missing signing secret still publishes an unsigned release with a green run, and every installed copy silently stops being offered updates.
  Kind: fix.
  Source: full-review-2026-12-04.

- ✅ [GHUB-0276] **Updater and build: The 'never a drive root' guard in wintest-ci.sh accepts '..', so WINTEST_DIR=C:/.. reaches the recursive delete at the root of the Windows drive.**
  Review: Codebase. Severity MEDIUM. Full review 2026-12-04, ledger row
  update-build-23.
  Where: scripts/wintest-ci.sh:40, scripts/wintest-ci.sh:131.
  Fix: After the shape check: `case "/$DEST/" in */./*|*/../*) echo
  'WINTEST_DIR must not contain . or .. segments' >&2; exit 2;; esac`.
  Test: `WINTEST_DIR=C:/.. scripts/wintest-ci.sh` passes the guard today
  (reaches ssh) and must exit 2 after.
  Shipped 2026-12-04 in 1628be6: any . or .. segment in WINTEST_DIR
  exits 2 before ssh. C:/.. passed the guard before and is refused after.
  **Layman:** The 'never a drive root' guard in wintest-ci.sh accepts '..', so WINTEST_DIR=C:/.. reaches the recursive delete at the root of the Windows drive.
  Kind: fix.
  Source: full-review-2026-12-04.

- ✅ [GHUB-0277] **Updater and build: The 46-pixel check excuses a 'kFaceMinWidth = 46' line in any file, hard-codes 46 instead of reading it, and never checks the definition is in cardart.h, though its pass message sa**
  Review: Codebase. Severity MEDIUM. Full review 2026-12-04, ledger row
  update-build-41.
  Where: scripts/legibility-check.py:277,
  scripts/legibility-check.py:260, scripts/legibility-check.py:291.
  Fix: Read the value from src/cards/cardart.h, require exactly one
  definition there, exempt only that file and line, and rescan the rest
  of that line after the match.
  Test: Add `constexpr double kFaceMinWidth = 46.0;` to another src file
  in a scratch copy: passes today, must fail.
  Shipped 2026-12-04 in 92f3f58: the value is read from the one
  definition in cardart.h; only that line is exempt, and the rest of it is
  scanned. A second definition in theme.h passed before and fails after.
  **Layman:** The 46-pixel check excuses a 'kFaceMinWidth = 46' line in any file, hard-codes 46 instead of reading it, and never checks the definition is in cardart.h, though its pass message says so.
  Kind: fix.
  Source: full-review-2026-12-04.

- ✅ [GHUB-0278] **Updater and build: The colour-contrast half of legibility-check.py runs nowhere automatically, though code comments say it guards their colours.**
  Review: Codebase. Severity MEDIUM. Full review 2026-12-04, ledger row
  update-build-42.
  Where: CMakeLists.txt:441, scripts/legibility-check.py:302,
  src/theme.h:105.
  Fix: Register a second ctest case `legibility_contrast` running the
  script with no arguments, with its own `_needs_python` failing stub
  per .claude/rules/tests.md.
  Test: Lower kCaptionInk's contrast in a scratch tree: ctest is green
  today; red after.
  Shipped 2026-12-04 in 8d0b9b0: ctest case legibility_contrast, with
  its legibility_contrast_needs_python stub.
  **Layman:** The colour-contrast half of legibility-check.py runs nowhere automatically, though code comments say it guards their colours.
  Kind: fix.
  Source: full-review-2026-12-04.

- ✅ [GHUB-0279] **Updater and build: 12 small bugs from the December review (part 1 of 2).**
  Review: Codebase. Full review 2026-12-04 (tag review-full-2026-12-04).
  One line per finding: ledger row, severity, problem, where.
  - update-build-03 (LOW) A download interrupted by a crash or kill
  leaves a hidden file of up to 200 MiB beside the AppImage that nothing
  ever removes — src/update/updater.cpp:301
  - update-build-04 (LOW) Setting the new file's permissions is not
  checked, and the mode is fixed rather than copied from the old
  AppImage, so a failed chmod installs a program that cannot start —
  src/update/updater.cpp:358
  - update-build-06 (LOW) On Qt 6.5, which the build allows, the
  relaunch waiter is not put in its own session, and the comment does
  not say so — src/update/updater.cpp:414
  - update-build-07 (LOW) Help, Check for updates says 'You have the
  newest version' when a newer release exists but cannot be offered (no
  file or .sig), or when the build's own version does not parse —
  src/update/updater.cpp:247
  - update-build-08 (LOW) Help, Check for updates does nothing,
  silently, while the automatic check is still running —
  src/update/updater.cpp:213
  - update-build-09 (LOW) The 30-second limit only fires when no data
  arrives, so a server that trickles bytes holds a check open
  indefinitely, and the header comment promises 'no answer within 30
  seconds' — src/update/updater.cpp:59
  - update-build-10 (LOW) Qt adds an Accept-Language header from the
  player's system language to every update request, so SECURITY.md's
  'names the app and its version, and nothing else' is false —
  src/update/updater.cpp:55
  - update-build-12 (LOW) On a first run that also owes the donate
  prompt, the donate dialog opens on top of the 'Check for new
  versions?' question, inside its nested event loop — src/main.cpp:325
  - update-build-13 (LOW) If a network reply ever arrives before get()
  returns, the updater overwrites the new request's cancel handle with
  the old one, so Cancel would abort the wrong request —
  src/update/updater.h:46
  - update-build-27 (LOW) local-ci.sh's guard against running install
  steps locally misses install-qt.py, so renaming the 'Install Qt' step
  would make the pre-push hook download a whole Qt —
  scripts/local-ci.sh:296
  - update-build-31 (LOW) The CI check that every workflow pins the same
  Qt reads only the top-level env, so a job-level or inline QT_VERSION
  slips past it — .github/workflows/ci.yml:100
  - update-build-32 (LOW) Configuring with no build type turns on
  FORTIFY without optimisation, which is a build error under
  GAMESHUB_WERROR — CMakeLists.txt:113
  Shipped 2026-12-04, all twelve: update-build-03, -04, -06, -07, -08,
  -09, -10, -12 and -13 in 0062951 (eight UI checks seen red first);
  update-build-27 in d3fa0c5; update-build-31 in 493856c; update-build-32
  in 5cc239d.
  **Layman:** 12 small bugs from the December review (part 1 of 2).
  Kind: fix.
  Source: full-review-2026-12-04.

- ✅ [GHUB-0280] **Updater and build: 8 small bugs from the December review (part 2 of 2).**
  Review: Codebase. Full review 2026-12-04 (tag review-full-2026-12-04).
  One line per finding: ledger row, severity, problem, where.
  - update-build-38 (LOW) doc-refs-check builds heading anchors after
  deleting inline code, so a correct link to a heading containing `code`
  fails the push gate; HTML anchors are also compared case-sensitively
  against a lowercased fragment — scripts/doc-refs-check.py:116
  - update-build-39 (LOW) doc-refs-check treats a line holding only
  inline code as a blank line, ending the paragraph, so a following
  '[x]: …' line is read as a link definition —
  scripts/doc-refs-check.py:188
  - update-build-40 (LOW) doc-refs-check checks links against the
  working tree but paths against the commit, so an untracked file
  satisfies a link locally and fails on CI —
  scripts/doc-refs-check.py:141
  - update-build-43 (LOW) A malformed colour array makes
  legibility-check crash with a traceback instead of reporting the pair
  and carrying on — scripts/legibility-check.py:92
  - update-build-45 (LOW) scorepad-check can miss an opening band that
  returns a number, and reads defaults from the first match in the whole
  header rather than the Rules struct — scripts/scorepad-check.py:62
  - update-build-46 (LOW) translatable-check reports wrong line numbers
  after a line splice inside a string or character literal, and an
  apostrophe in #error text swallows code —
  scripts/translatable-check.py:272
  - update-build-50 (LOW) make_wordmark reads and writes with the
  locale's encoding, so its 'byte-identical' output holds only on a
  UTF-8 Unix machine — tools/make_wordmark.py:146
  - update-build-55 (LOW) Qt 6.12.1 is out, so GHUB-0213's trigger has
  fired, and SECURITY.md still says the move waits 'once Qt publishes
  it' (last checked 2026-11-04) — .github/workflows/ci.yml:43
  Shipped 2026-12-04, all eight: update-build-43 in dacca1f;
  update-build-38, -39 and -40 in dd0ad12; update-build-45 in 1996379;
  update-build-46 in a22f818; update-build-50 in fc2e465 (no red run on a
  UTF-8 machine); update-build-55 in b251611 (GHUB-0213).
  **Layman:** 8 small bugs from the December review (part 2 of 2).
  Kind: fix.
  Source: full-review-2026-12-04.

- ✅ [GHUB-0281] **Updater and build: The Windows test box builds against Qt 6.8.3 while CI and the releases use 6.11.3, and the workflow pin check does not look at this script.**
  Review: Codebase. Severity MEDIUM. Full review 2026-12-04, ledger row
  update-build-24.
  Where: scripts/wintest-build.ps1:48, scripts/wintest-build.ps1:15.
  Fix: wintest-ci.sh reads QT_VERSION from ci.yml at $REF (as it already
  does for the -D flags) and passes it; wintest-build.ps1 builds the
  path from it and refuses when that Qt is not installed. Needs the
  owner to install Qt 6.11.3 on the box first.
  Test: no red run: needs the box. After the change, a run with only
  6.8.3 installed must refuse.
  2026-12-04: the downloads now pin Qt 6.12.1 (GHUB-0213), so the box
  needs 6.12.1, not 6.11.3.
  Shipped 2026-12-05 in 70a57f0: wintest-ci.sh reads env.QT_VERSION from
  ci.yml at the shipped commit; wintest-build.ps1 builds C:\Qt\<version>
  from it. Qt 6.12.1 msvc2022_64 installed on the box with
  scripts/install-qt.py. Proof: a full box run of 4d18966 passed on
  6.12.1; -QtVersion 6.8.4 refuses (missing Qt6Core.dll, exit 1).
  **Layman:** The Windows test box builds against Qt 6.8.3 while CI and the releases use 6.11.3, and the workflow pin check does not look at this script.
  Kind: fix.
  Source: full-review-2026-12-04.

- 🚫 [GHUB-0282] **Updater and build: 1 possible small bugs from the December review.**
  Review: Codebase. Full review 2026-12-04 (tag review-full-2026-12-04);
  each to be measured or decided before fixing. One line per finding:
  ledger row, severity, problem, where.
  - update-build-56 (LOW) Several pinned build tools are behind with no
  automation watching them — .github/workflows/ci.yml:69
  2026-12-07: owner accepted the recommendation. Left as is: older
  pinned build tools, no defect.
  **Layman:** 1 possible small bugs from the December review.
  Kind: fix.
  Source: full-review-2026-12-04.

- ✅ [GHUB-0213] **Move the downloads' bundled Qt from 6.11.3 to 6.12.1, once Qt publishes it.**
  CVE-2026-15037, XML injection in QDom, is listed as affecting Qt
  "before Qt 6.12.0", which covers the 6.11.3 that ci.yml and
  release.yml pin (QT_VERSION). QDom is in Qt XML, which this app does
  not link, so the flaw is unreachable and the bump is not urgent.
  .claude/rules/release.md asks for an item whenever an advisory names
  the pinned Qt. The list's own impact text says "through 6.11", which
  conflicts with its range; confirm before treating 6.11.3 as affected.
  The Qt installer pins (AQT_SRC, scripts/install-qt.py) move with it.
  2026-11-04: retargeted to 6.12.1. Qt's list now names 6.12.0 under two
  advisories 6.11.3 is clear of (CVE-2026-100140, Qt5Compat XML;
  CVE-2026-105924, CBOR to JSON), both fixed in 6.12.1, so 6.12.0 would
  trade one unreachable advisory for two. None of the three is
  reachable: no Qt XML, Qt5Compat or CBOR use in src/. 6.12.1 was not on
  download.qt.io for linux_x64 or windows_x86 that day (404). When it
  is: QT_VERSION in ci.yml and release.yml; the Windows folder layout
  matched 6.11.3's for 6.12.0, and aqtinstall had no release newer than
  3.3.0, so AQT_SRC stays. Local Qt here is already 6.12.0 and builds
  clean. SECURITY.md § Bundled Qt updated the same day.
  Full review 2026-12-04 found more under this item: update-build-55 (Qt
  6.12.1 is out, so GHUB-0213's trigger has fired, and SECURITY.md still
  says the move waits 'once Qt publishes it' (last checked 2026-11-04)),
  filed inside GHUB-0280; docs-03 (SECURITY.md and GHUB-0213 still wait
  for Qt 6.12.1, which was published 2026-11-23), filed inside
  GHUB-0390. Work them together.
  Shipped 2026-12-04 in b251611: QT_VERSION is 6.12.1 in ci.yml and
  release.yml, and AQT_SRC is unchanged. Qt's list, read that day, shows
  6.11.3 under CVE-2026-116337 (Qt Network, no 6.11 fix) and no advisory
  open against 6.12.1. SECURITY.md § Bundled Qt was rewritten. CI and the
  release workflow's hand-run are the check.
  **Layman:** The downloads carry a Qt version a published flaw covers, though the flaw sits in a part of Qt this app never uses.
  Kind: security.
  Source: release-check-2026-10-20.

- ✅ [GHUB-0399] **CI: red on the first Qt 6.12.1 run (libva link, CR LF in the score book test).**
  CI run 47324892637 on 82114ae. Linux build and sanitizer legs:
  Qt 6.12.1 Multimedia links VA-API, so the link stopped at vaErrorStr;
  ci.yml (three steps) and release.yml now install libva2 libva-drm2.
  Windows leg: scorepad_rules found no json block in a CR LF checkout of
  scorepad/README.md; the test now normalises line ends. Red seen with a
  CR LF copy in scratch, then green. Flip to shipped once CI passes.
  2026-12-16: CI run 49845898638 on 0b3b70d green on all six checks,
  Linux and Windows included.
  **Layman:** The first automatic build on the newer Qt failed on Linux and Windows; this mends both.
  Kind: fix.
  Source: ci-run-47324892637.

- ✅ [GHUB-0400] **wintest-ci.sh reports a failed Windows run as passed.**
  Found 2026-12-05 running the box on 70a57f0: ctest failed (uitest) and
  the job exited 0. ssh -tt to Windows sshd returns 0 whatever the remote
  command returned (measured: powershell exit 3 gives 0 with -tt, 3
  without). The script now tees the output and passes only on the build
  script's closing "=== Windows leg passed" line.
  Shipped 2026-12-05 in 4e374d0. Red: 70a57f0 exited 0 with a failed
  uitest. Green: 4e374d0 (same failing test) exited 1; 4d18966 exited 0
  with "=== Windows leg passed".
  **Layman:** The Windows test-box check said "passed" even when a test failed there.
  Kind: fix.
  Source: session-2026-12-05.

- ✅ [GHUB-0483] **The local pipeline leaves the updater switched on in build/, which README installs from.**
  Review: review-code 2026-12-23, lane 07 (high).
  Files: .github/workflows/ci.yml, scripts/local-ci.sh, README.md, CMakeLists.txt.
  The pipeline configures build/ with GAMESHUB_UPDATER=ON, and the cache keeps it.
  Fix: a tree of its own for the pipeline, or an install that refuses an updater build.
  **Layman:** Following the README's install steps after running the checks can install a copy with update code in it, which the project promises it never has.
  Kind: fix.
  Source: review-code-2026-12-23.
  Priority: 2.

### Fixes 3 — the hub, saves and screenshots

- ✅ [GHUB-0283] **Loading a saved game checks how many pieces there are, not what they are, in several games.**
  Review: Codebase. Full review 2026-12-04 (tag review-full-2026-12-04).
  One line per finding: ledger row, severity, problem, where.
  - boards-08 (LOW) Restore accepts boards the game cannot reach
  (Reversi empty centre, Draughts man on its crowning row, Chess level
  clamped) — src/reversi/board.h:73
  - canasta-core-hearts-02 (MEDIUM) Hearts restore: load() counts short
  seats but not WHICH seats, and does not check current/leader against
  the trick, so a crafted save restores a seat with no card to play
  (timer then loops forever); tricksPlayed==13 in the Playing phase is
  also accepted with every hand empty — src/hearts/heartsengine.cpp:539
  - canasta-core-hearts-03 (LOW) Hearts restore accepts a complete trick
  with awaitingCollect 0; if seat 0 played the fourth card the table
  sticks on 'Wait for your turn' — src/hearts/heartsview.cpp:1127
  - canasta-core-hearts-05 (LOW) Hearts: a restored pass selection with
  a repeated card ({A, A, B}) passes the checks and duplicates a card in
  executePass (engine load has the same gap for stored passes) —
  src/hearts/heartsview.cpp:1119
  - canasta-core-hearts-16 (MEDIUM) Canasta load: the pack is checked by
  card count only, so duplicate cards, melds whose rank does not match
  their cards, and red threes in a hand are restored (a hand of red
  threes has no legal move) — src/canasta/canastaengine.cpp:690
  - canasta-core-hearts-17 (MEDIUM) Canasta load: only decks, jokers and
  handSize are range-checked; the other rule numbers and both team
  scores come straight off the stream and reach signed-int sums
  (undefined behaviour from untrusted input, same class as GHUB-0052) —
  src/canasta/canastaengine.cpp:501
  - canasta-core-hearts-18 (LOW) Canasta load: readTeam reads at most 32
  melds but leaves any further ones in the stream (stream misaligned)
  and accepts a negative count — src/canasta/canastaengine.cpp:527
  - canasta-view-01 (HIGH) One save version counts both engine tails and
  view fields, so the next Canasta house rule misreads every existing
  save — src/canasta/canastaview.cpp:42-59
  - canasta-view-13 (MEDIUM) The save format is written and read three
  times (saveState, trial read, real read) —
  src/canasta/canastaview.cpp:1040
  - puzzles-arcade-04 (LOW) 2048: a restored board with no move left
  never ends (no game-over box) — src/twenty48/twenty48board.cpp:130
  - puzzles-arcade-08 (LOW) Sudoku: load() accepts pencil marks on a
  non-clue cell that holds a digit — src/sudoku/sudokugrid.cpp:268
  - puzzles-arcade-09 (LOW) Sudoku: load() does not check the puzzle has
  exactly one solution — src/sudoku/sudokugrid.cpp:261
  - solitaire-04 (MEDIUM) Klondike restore does not check foundation
  order/suit or face-up tableau runs —
  src/klondike/klondiketable.cpp:270-323
  - solitaire-05 (LOW) Spider restore accepts a stock that is not a
  multiple of ten — src/spider/spidertable.cpp:219
  Shipped 2026-12-05 in 1f95aaa, 9e860ac, 3eddbad, 4aced85, feb01f0,
  80dcd1b, 83f0608: one commit per game, each red then green in selftest
  or uitest. Fixed: solitaire-04, solitaire-05, puzzles-arcade-04, -08,
  -09, boards-08, canasta-core-hearts-02, -03, -05, -16, -17, -18,
  canasta-view-01, -13. Canasta saves are now version 12; versions 1 to
  11 still load (a migration, versioning-overrides § 1). The 2048 check
  sits in the view, since the self-test loads stuck boards into the core
  on purpose. Dismissed: a Chess save of a finished game cannot count
  its win again, since restoreState refuses a finished game and
  saveState writes none.
  **Layman:** Loading a saved game checks how many pieces there are, not what they are, in several games.
  Kind: fix.
  Source: full-review-2026-12-04.

- ✅ [GHUB-0284] **Hub: A player who muted sound starts with an unchecked button that still reads "Sound".**
  Review: Codebase. Severity HIGH. Full review 2026-12-04, ledger row
  hub-01.
  Where: src/hubwindow.cpp:1165, src/hubwindow.cpp:1168,
  src/hubwindow.cpp:1181-1183, src/sound.cpp:34.
  Fix: Connect first, then setChecked (as the legibility switch does),
  or set the starting text from muted(); then rewrite the 1181-1183
  comment. Keep the "restoring must not click" intent: toggled fires
  play(kClick) only if on, and play is silent while muted, but on an
  unmuted launch setChecked(true) is a no-op so no click.
  Test: uitest: set audio/muted=true, build HubWindow, find action
  soundAction, assert text is "🔇 Muted" and unchecked. Fails before,
  passes after.
  Shipped 2026-12-05 in d97e5d3 (hub-01). Red then green: uitest "sound:
  and the label says Muted, not Sound".
  **Layman:** A player who muted sound starts with an unchecked button that still reads "Sound".
  Kind: fix.
  Source: full-review-2026-12-04.

- ✅ [GHUB-0285] **Hub: A saved game this build refuses to load is deleted or overwritten when the player leaves it without a move.**
  Review: Codebase. Severity HIGH. Full review 2026-12-04, ledger row
  hub-02.
  Where: src/hubwindow.cpp:1690, src/hubwindow.cpp:1550-1560,
  src/hubwindow.cpp:1761-1763.
  Fix: After restoreState returns (true or false) record what the store
  holds: on refusal m_written.insert(key, fresh saveState()) so
  storeSave skips until the player moves; on refusal also consider
  moving the unreadable blob to saved-unreadable/<id>. Do not seed with
  the blob bytes: a differing re-serialisation would be rewritten.
  Shares its seed line with hub-03.
  Test: uitest: store a garbage blob under saved/<id> for a game whose
  restoreState rejects it, open the game, return to menu, assert the key
  still holds the blob. Fails before (key removed or replaced).
  Shipped 2026-12-05 in f4008de with GHUB-0288 (hub-02). Red then green:
  uitest openingAGameDoesNotRewriteItsSave. The unreadable blob is kept
  in place, not moved aside.
  **Layman:** A saved game this build refuses to load is deleted or overwritten when the player leaves it without a move.
  Kind: fix.
  Source: full-review-2026-12-04.

- ✅ [GHUB-0286] **Undo after a finished game lets the same win be counted again, in Chess, Draughts and Twisty Cube.**
  Review: Codebase. Full review 2026-12-04 (tag review-full-2026-12-04).
  One line per finding: ledger row, severity, problem, where.
  - boards-01 (MEDIUM) Undo after a finished game lets the same win be
  counted again (Chess, Draughts) — src/chess/chessview.cpp:620
  - puzzles-arcade-05 (MEDIUM) Twisty: Undo pressed during the solving
  turn leaves a scrambled puzzle locked as solved and records a best
  time — src/twisty/twistyview.cpp:429
  Shipped 2026-12-05 in 8b5ded8 (boards-01, puzzles-arcade-05). Red then
  green: uitest undoNeverCountsAWinTwice and the Twisty solving-turn
  check.
  **Layman:** Undo after a finished game lets the same win be counted again, in Chess, Draughts and Twisty Cube.
  Kind: fix.
  Source: full-review-2026-12-04.

- ✅ [GHUB-0287] **Taking a screenshot can still write to your settings and best scores.**
  Review: Document / Codebase. Full review 2026-12-04 (tag
  review-full-2026-12-04). One line per finding: ledger row, severity,
  problem, where.
  - docs-05 (MEDIUM) CHANGELOG 0.6.0 GHUB-0136 "It now stores nothing"
  is false: a Hold the Line shot with --turns writes a best score —
  CHANGELOG.md:882
  - runners-holdline-01 (MEDIUM) Hold the Line --shot --turns writes a
  computer-played score into the real five-best table (CHANGELOG 0.6.0
  "stores nothing" is not true) — src/holdline/holdlineview.cpp:210
  Shipped 2026-12-05 in c045108 (runners-holdline-01, docs-05). A Hold
  the Line --shot stores no score; Ruin Runner and Lanes guarded the
  same way, with no red run (their shot never ends a game). The 0.6.0
  CHANGELOG line is left as released; [Unreleased] says it is now true.
  **Layman:** Taking a screenshot can still write to your settings and best scores.
  Kind: fix.
  Source: full-review-2026-12-04.

- ✅ [GHUB-0288] **Hub: Just opening a game rewrites its save within a second, so a second copy's newer position is lost.**
  Review: Codebase. Severity MEDIUM. Full review 2026-12-04, ledger row
  hub-03.
  Where: src/hubwindow.cpp:1761, src/hubwindow.cpp:1577-1579.
  Fix: m_written.insert(saveKey(e.name), e.view->saveState()) straight
  after the restore attempt (same line as hub-02, covering both
  outcomes). Caveat: for a clock game saveState differs by the running
  clock at the first tick, so the first tick still writes; seeding stops
  the write only for static states.
  Test: uitest: store blob, open the game, run autosaveTick, assert the
  stored bytes are unchanged (for a game without a clock) or still equal
  after a second copy writes a newer blob in between.
  Shipped 2026-12-05 in f4008de (hub-03). A game with a clock still
  writes at its first tick.
  **Layman:** Just opening a game rewrites its save within a second, so a second copy's newer position is lost.
  Kind: fix.
  Source: full-review-2026-12-04.

- ✅ [GHUB-0289] **Hub: The "Settings cannot be saved" warning shows only in the status bar, which a running game overwrites at once.**
  Review: Codebase. Severity MEDIUM. Full review 2026-12-04, ledger row
  hub-04.
  Where: src/hubwindow.cpp:1542, src/hubwindow.cpp:1752-1754.
  Fix: Show it on the play surface in a banner like m_resumeNotice that
  stays until dismissed (and hidden notice must not be cleared by
  openGame's m_resumeNotice->hide() at 1773); keep the flag so it is
  said once.
  Test: uitest: make the store read-only (unwritable XDG_CONFIG_HOME),
  trigger a write, open a game, emit statusChanged, assert a visible
  banner contains the warning text.
  Shipped 2026-12-05 in 1abfb97 (hub-04): a banner on the play surface,
  dismissed by a click. 4d18966 skips its read-only checks where
  settings live in the registry (Windows); found on the wintest box.
  **Layman:** The "Settings cannot be saved" warning shows only in the status bar, which a running game overwrites at once.
  Kind: fix.
  Source: full-review-2026-12-04.

- ✅ [GHUB-0290] **Hub: 4 small bugs from the December review.**
  Review: Codebase. Full review 2026-12-04 (tag review-full-2026-12-04).
  One line per finding: ledger row, severity, problem, where.
  - hub-05 (LOW) Best-score, favourites and filter writes never check
  whether the settings store accepted them — src/scores.cpp:88
  - hub-06 (LOW) announceLater fires after the player leaves and returns
  within the delay, contrary to its header — src/gameview.cpp:37
  - hub-07 (LOW) A non-numeric stored volume reads as 0 and silences
  every sound while the switch says on — src/sound.cpp:36
  - hub-08 (LOW) The tile description joins pieces with English
  punctuation instead of one translatable sentence —
  src/hubwindow.cpp:262-270
  Shipped 2026-12-05 in 7f4dc93 and 4d18966: hub-06 (announceLater),
  hub-07 (non-numeric volume), hub-08 (whole tr() sentences, no red run:
  wording unchanged), and the hub half of hub-05 (favourite and filter
  writes raise the settings banner). The Scores half of hub-05 needs a
  decision and is GHUB-0401.
  **Layman:** 4 small bugs from the December review.
  Kind: fix.
  Source: full-review-2026-12-04.

- ✅ [GHUB-0291] **Hub: 1 possible small bugs from the December review.**
  Review: Codebase. Full review 2026-12-04 (tag review-full-2026-12-04);
  each to be measured or decided before fixing. One line per finding:
  ledger row, severity, problem, where.
  - hub-17 (LOW) Score table is read-modify-write on a cached QSettings
  with no refresh, so a second copy can lose a best score; views also
  keep a stale table after Scores::clear — src/scores.cpp:84-100
  2026-12-05 triage, moved to planned: the stale read
  (recordHigh/recordLow read without sync). Proof: selftest, two
  QSettings on one file, 900 survives recordHigh(600). The
  refresh-after-clear half stays the owner's.
  Shipped 2026-12-07 in 2dc9861 (hub-17, the stale read). Red then
  green: uitest scoresReadTheFileBeforeRecording. The
  refresh-after-clear half moved to GHUB-0403, the owner's.
  **Layman:** 1 possible small bugs from the December review.
  Kind: fix.
  Source: full-review-2026-12-04.

- ✅ [GHUB-0401] **Best scores: a record the settings store refused is still announced as kept.**
  The Scores half of ledger row hub-05, split from GHUB-0290 on
  2026-12-05. Scores::recordHigh and recordLow never check the store
  accepted the write, and Scores has no way to tell the player. Needs a
  choice of reporting surface. Recommended: check status() after the
  sync, return false on failure, and set a one-shot flag the hub reads to
  show its existing settings banner. In practice the hub banner already
  fires on the next autosave or favourite write.
  Where: src/scores.cpp.
  2026-12-07: owner accepted the recommendation. Remedy:
  recordHigh/recordLow check the store and return false; the hub shows
  its settings banner.
  2026-12-17: owner confirmed the 2026-12-07 decision still stands.
  2026-12-17: shipped in e918f2c (uitest red then green; each best
  written separately so one failed save does not refuse every later
  best).
  **Layman:** If the settings cannot be saved, a new best score is still celebrated though it will be forgotten.
  Kind: fix.
  Source: full-review-2026-12-04.

- 🚫 [GHUB-0403] **Hub: open games keep showing a best score after the scores are cleared.**
  Review: Codebase. Full review 2026-12-04 (tag review-full-2026-12-04).
  - hub-17, second half (LOW) views keep a stale score table after
  Scores::clear — src/scores.cpp
  Moved out of GHUB-0291 when its stale-read half shipped: the
  2026-12-05 triage left this half the owner's to decide.
  2026-12-07: owner accepted the recommendation. Left as is: nothing in
  the app clears scores today.
  **Layman:** After a scores reset, an open game may still show the old best until reopened.
  Kind: fix.
  Source: full-review-2026-12-04.

- ✅ [GHUB-0472] **Hub: the "settings cannot be saved" warning is hidden under the page being opened**
  Review: review-code 2026-12-23 (partial run, lane 03), confirmed by finding-checker (offscreen probe).
  Files: src/hubwindow.cpp (openGame, showMenu, layOutTroubleNotice), tests/uitest.cpp.
  The banner is a child of m_stack and is raised only on layout; a page switch puts the new page over it while isVisible() stays true, so the existing check passes. Fix: raise() the banner after each page switch. Test: stack->childAt(banner centre) == banner after opening a game.
  **Layman:** When the app cannot save your settings, the warning about it is hidden behind the game you open, so you never see it.
  Kind: fix.
  Source: review-code-2026-12-23.
  Priority: 1.

- ✅ [GHUB-0473] **Hub: Snake, Pinball and the other real-time games keep running behind How to play, Preferences and Support**
  Review: review-code 2026-12-23 (partial run, lane 03), confirmed by finding-checker.
  Files: src/hubwindow.cpp (three dialog.exec() calls), src/snakeview.cpp, runner views.
  No deactivate() around the modal dialogs, so game timers keep firing. Fix: one helper that deactivates the current view, execs, then activates it; Snake should come back paused. Test: start Snake, open How to play, wait several steps inside the dialog; the board is unchanged.
  **Layman:** Opening How to play or Preferences in the middle of Snake or Pinball does not pause the game, so you can lose while reading.
  Kind: fix.
  Source: review-code-2026-12-23.
  Priority: 1.

- ✅ [GHUB-0477] **Escape inside a game is taken by the hub's All Games shortcut.**
  Review: review-code 2026-12-23, lanes 14 and 20 (high), reached independently.
  Files: src/hubwindow.cpp (Back action shortcut), src/gameview.*, the views
  with a Key_Escape case (chess, hearts and others).
  No view accepts ShortcutOverride, so the window-wide Escape shortcut wins.
  **Layman:** Pressing Escape to put down a chess piece or clear your Hearts pass throws you out to the games list instead.
  Kind: fix.
  Source: review-code-2026-12-23.
  Priority: 2.

### Fixes 4 — card games

- ✅ [GHUB-0292] **Canasta and Hearts: Hearts: on a Hold hand (every fourth hand) a computer seat holding the two of clubs never plays, because step() returns while the deal is still in the air and the single-shot time**
  Review: Codebase. Severity HIGH. Full review 2026-12-04, ledger row
  canasta-core-hearts-01.
  Where: src/hearts/heartsview.cpp:284, src/hearts/heartsview.cpp:84,
  src/hearts/heartsview.cpp:245.
  Fix: In step(): `if (!m_flights.empty()) { m_timer->start(kAiDelayMs);
  return; }`. Checked: no other path restarts the timer, and the flight
  timer's finish does not touch m_timer.
  Test: uitest: pin the deal seed so hand 4 is a Hold hand where a
  computer seat has the two of clubs, play three hands, pump events past
  the deal (about 3.5 s), assert the trick is non-empty / current seat
  advanced. Fails before (stays on the computer's turn), passes after.
  Selftest cannot reach it (view-only).
  Shipped 2026-12-05 in ec7a531. Red then green: uitest
  heartsHoldHandComputerLeadsAfterTheDeal.
  **Layman:** Hearts: on a Hold hand (every fourth hand) a computer seat holding the two of clubs never plays, because step() returns while the deal is still in the air and the single-shot timer is never restarted.
  Kind: fix.
  Source: full-review-2026-12-04.

- ✅ [GHUB-0293] **Solitaire games: Klondike: dragging a foundation card and dropping it back on the same foundation scores +10 again, endlessly.**
  Review: Codebase. Severity HIGH. Full review 2026-12-04, ledger row
  solitaire-01.
  Where: src/klondike/klondiketable.cpp:154-163,
  src/klondike/klondikeview.cpp:746-749.
  Fix: In KlondikeTable::dropOnFoundation refuse when m_heldFrom ==
  PileKind::Foundation (a foundation card has no legal other foundation
  except an Ace onto an empty one, which is a non-move), so the view
  takes its putBack() path which also drops the lift snapshot.
  Test: selftest: lift a foundation top, call dropOnFoundation on the
  same foundation; before the fix it returns true and score rises by
  kScoreToFoundation, after it returns false (then putBack leaves score
  and undo depth unchanged).
  Shipped 2026-12-05 in 6d39619. Red then green: selftest
  klondikeFoundationCardCannotScoreTwice.
  **Layman:** Klondike: dragging a foundation card and dropping it back on the same foundation scores +10 again, endlessly.
  Kind: fix.
  Source: full-review-2026-12-04.

- ✅ [GHUB-0294] **Solitaire games: Spider: Deal Row while a run is held deals under the held cards; Undo then loses them and the save refuses itself.**
  Review: Codebase. Severity HIGH. Full review 2026-12-04, ledger row
  solitaire-02.
  Where: src/spider/spiderview.cpp:53,
  src/spider/spiderview.cpp:384-418, src/spider/spidertable.cpp:171-189.
  Fix: Two parts. Core: SpiderTable::dealRow/canDealRow refuse while
  holding(). View: at the top of SpiderView::dealRow put a hold back
  (m_table.putBack(), clear m_drag/m_keyHolding/m_dragging) after
  landDealtCards(). Correction to the lane: do not call
  settleForChange(), it also clears the flights that landDealtCards()
  has just landed and discards pending launches the deal relies on; a
  targeted put-back is enough.
  Test: selftest: SpiderTable lift(), then dealRow() must return false
  (before the fix it returns true and the held cards are in no pile);
  plus a uitest that lifts by click, triggers Deal Row, then undo, and
  checks saveState/restoreState round-trips.
  Shipped 2026-12-05 in 1b699f6. Red then green: selftest
  spiderNoRowWhileARunIsHeld, uitest spiderDealRowPutsTheHeldRunBack.
  **Layman:** Spider: Deal Row while a run is held deals under the held cards; Undo then loses them and the save refuses itself.
  Kind: fix.
  Source: full-review-2026-12-04.

- ✅ [GHUB-0295] **Canasta and Hearts: Canasta AI: the canasta-finishing pass sizes the gap from the meld as it stood before the turn, so it spends wild cards on a meld the extend pass has already completed with natura**
  Review: Codebase. Severity MEDIUM. Full review 2026-12-04, ledger row
  canasta-core-hearts-15.
  Where: src/canasta/canastaai.cpp:828, src/canasta/canastaai.cpp:747.
  Fix: Keep a per-rank count of naturals planned in the extend pass and
  subtract it from short_ (skip the meld once planned size reaches
  canastaSize). Note the caughtAMinus ordering (:819-823) deliberately
  closes cheapest first; do not touch it.
  Test: selftest: team with six natural sevens down, hand with a seventh
  natural and a wild; Ai(Hard).chooseMelds must not include a wild for
  rank 7. Fails today (a wild is added).
  Shipped 2026-12-05 in 73573ab. Red then green: selftest
  canastaAiDoesNotSpendAWildOnANaturalCanasta (Hard, Expert). The
  strength ladder moved; new reading in .claude/rules/tests.md.
  **Layman:** Canasta AI: the canasta-finishing pass sizes the gap from the meld as it stood before the turn, so it spends wild cards on a meld the extend pass has already completed with naturals (500-point natural canasta becomes a 300-point mixed one).
  Kind: fix.
  Source: full-review-2026-12-04.

- ✅ [GHUB-0296] **Canasta: Phase refusals (stock after drawing, melding before drawing) return silently with no sentence on the table.**
  Review: Codebase. Severity MEDIUM. Full review 2026-12-04, ledger row
  canasta-view-03.
  Where: src/canasta/canastaview.cpp:2011,
  src/canasta/canastaview.cpp:2080, src/canasta/canastaview.cpp:2043.
  Fix: For seat 0 only (not for a computer turn), announce() 'Draw first
  - melding comes after the draw' / 'You have already drawn this turn'.
  Keep silent when it is not the human's turn or cards are flying (a
  stray click mid-animation).
  Test: uitest: on the Draw phase press Enter with cards picked and
  check m_message/announce text is set; red before.
  Shipped 2026-12-05 in 665b758. Red then green: uitest
  canastaSaysWhyAMoveIsOutOfTurn.
  **Layman:** Phase refusals (stock after drawing, melding before drawing) return silently with no sentence on the table.
  Kind: fix.
  Source: full-review-2026-12-04.

- ✅ [GHUB-0297] **Solitaire games: Spider: every flying card is drawn face up, so the opening deal reveals the hidden cards.**
  Review: Codebase. Severity MEDIUM. Full review 2026-12-04, ledger row
  solitaire-03.
  Where: src/spider/spiderview.cpp:512-517,
  src/spider/spiderview.cpp:993-995.
  Fix: Branch on f.card.faceUp: paintFace if up, else
  CardArt::paintBack, as KlondikeView does.
  Test: uitest render during launchDeal: sample a flight card region and
  compare against paintBack output (red now: the face is drawn).
  Shipped 2026-12-05 in 11a5db9. Red then green: uitest
  spiderDealFliesFaceDown (a pixel ratio; checked on the wintest box).
  **Layman:** Spider: every flying card is drawn face up, so the opening deal reveals the hidden cards.
  Kind: fix.
  Source: full-review-2026-12-04.

- ✅ [GHUB-0298] **Solitaire games: FreeCell: dropping a dragged card back on its own cell or foundation counts a move and keeps a useless undo step.**
  Review: Codebase. Severity MEDIUM. Full review 2026-12-04, ledger row
  solitaire-08.
  Where: src/freecell/freecelltable.cpp:165-195,
  src/freecell/freecellview.cpp:604-636,
  src/freecell/freecellview.cpp:927-936.
  Fix: In the core record the lifted pile (kind and index, not only the
  column) in lift() and refuse a drop on that same pile in
  dropOnCell/dropOnFoundation/dropOnColumn; the view then putBack()s and
  drops the snapshot. Then dropAtCursor's own check can go.
  Test: selftest: lift a cell card, dropOnCell on that cell, expect
  false and moves() unchanged (red now: true, moves+1); same for a
  foundation top.
  Shipped 2026-12-05 in 5668e14. Red then green: selftest
  freecellDropOnItsOwnPileIsNotAMove. The keyboard-drop check stays:
  without it a refused drop leaves the card held.
  **Layman:** FreeCell: dropping a dragged card back on its own cell or foundation counts a move and keeps a useless undo step.
  Kind: fix.
  Source: full-review-2026-12-04.

- ✅ [GHUB-0299] **Canasta and Hearts: 2 small bugs from the December review.**
  Review: Codebase. Full review 2026-12-04 (tag review-full-2026-12-04).
  One line per finding: ledger row, severity, problem, where.
  - canasta-core-hearts-04 (LOW) Hearts: a win is only recorded in the
  delayed 'game over' announcement, so a game that ends while the hub is
  on another page and the app then quits loses the best score, and the
  saved game is already deleted — src/hearts/heartsview.cpp:370
  - canasta-core-hearts-25 (LOW) Canasta AI: Ai::draw returns true
  ('took the pile') when the take failed or nothing happened, and the
  header does not say so; the view animates from the pile on that result
  — src/canasta/canastaai.cpp:546
  Shipped 2026-12-05 in 87f2286 (Hearts win recorded at game end; uitest
  heartsRecordsAWinWhileHidden) and e852b41 (Canasta Ai::draw result;
  selftest canastaAiDrawSaysWhatItDid).
  **Layman:** 2 small bugs from the December review.
  Kind: fix.
  Source: full-review-2026-12-04.

- ✅ [GHUB-0300] **Canasta: 1 small bugs from the December review.**
  Review: Codebase. Full review 2026-12-04 (tag review-full-2026-12-04).
  One line per finding: ledger row, severity, problem, where.
  - canasta-view-04 (LOW) Restored target score is not validated, unlike
  loadTarget — src/canasta/canastaview.cpp:1073-1078
  Shipped 2026-12-05 in e55be50. Red then green: uitest
  canastaRestoreChecksTheTarget.
  **Layman:** 1 small bugs from the December review.
  Kind: fix.
  Source: full-review-2026-12-04.

- ✅ [GHUB-0301] **Canasta: 1 tool-found defects from the December review.**
  Review: Codebase. Full review 2026-12-04 (tag review-full-2026-12-04).
  One line per finding: ledger row, severity, problem, where.
  - canasta-view-27 (LOW) clazy and semgrep analysed this file only
  partly (error limit and parse errors) — src/canasta/canastaview.cpp:1
  Shipped 2026-12-05 with no code change: clazy re-run on
  canastaview.cpp with no error limit gave 11 more warnings, all style
  or connections inside a modal dialog that cannot outlive it. Nothing
  to fix.
  **Layman:** 1 tool-found defects from the December review.
  Kind: audit-fix.
  Source: full-review-2026-12-04.

- ✅ [GHUB-0302] **Solitaire games: 5 small bugs from the December review.**
  Review: Codebase. Full review 2026-12-04 (tag review-full-2026-12-04).
  One line per finding: ledger row, severity, problem, where.
  - solitaire-06 (LOW) Card flights are not landed when the window
  resizes (Klondike, Spider, FreeCell, Pyramid), so cards fly to stale
  positions and snap — src/klondike/klondikeview.cpp:843
  - solitaire-09 (LOW) FreeCell restoreState leaves flights running;
  Spider, Klondike and Pyramid clear them —
  src/freecell/freecellview.cpp:241-250
  - solitaire-10 (LOW) FreeCell: at the 300-step history cap every
  pick-up-and-put-back permanently loses the oldest undo step —
  src/freecell/freecelltable.cpp:122-133
  - solitaire-11 (LOW) FreeCell: cursor not clamped after a double-click
  send to foundation; next Space is swallowed —
  src/freecell/freecellview.cpp:712-719
  - solitaire-30 (LOW) Klondike: clicking an exhausted stock over an
  empty waste still plays the deal sound and launches no card —
  src/klondike/klondikeview.cpp:462-475
  Shipped 2026-12-05 in dfdeb3f: four of five fixed (uitest
  solitaireSmallFixes, selftest solitaireHistoryCapSurvivesAPutBack).
  solitaire-11 dismissed: a real double-click ends with a release that
  already puts the cursor back in range; its test passed before any fix.
  **Layman:** 5 small bugs from the December review.
  Kind: fix.
  Source: full-review-2026-12-04.

- ✅ [GHUB-0303] **Solitaire games: 1 tool-found defects from the December review.**
  Review: Codebase. Full review 2026-12-04 (tag review-full-2026-12-04).
  One line per finding: ledger row, severity, problem, where.
  - solitaire-34 (LOW) std::hypot used without <cmath> in
  klondikeview.cpp — src/klondike/klondikeview.cpp:705
  Shipped 2026-12-05 in 7441aaa: an include only, no red run (nothing
  observable changes).
  **Layman:** 1 tool-found defects from the December review.
  Kind: audit-fix.
  Source: full-review-2026-12-04.

- ✅ [GHUB-0304] **Canasta: Undo point survives into the next hand, so Ctrl+Z after a computer goes out un-scores the finished hand.**
  Review: Codebase. Severity MEDIUM. Full review 2026-12-04, ledger row
  canasta-view-02.
  Where: src/canasta/canastaview.cpp:2597,
  src/canasta/canastaview.cpp:890-934.
  Fix: Owner decision: either call forgetUndo() in continueAfterHand()
  (cheap, makes the undo stop at the hand boundary), or keep the rewind
  and say so in rulesText. Recommend forgetUndo() once the next hand is
  dealt.
  Test: uitest: human discard, force computer to end hand,
  continueAfterHand, assert Undo action disabled. Red before the fix.
  2026-12-07: owner accepted the recommendation. Rule: Undo stops at the
  hand boundary. Verify the cited lines first.
  2026-12-17: owner confirmed the 2026-12-07 decision still stands.
  2026-12-17: shipped in be3c209 (uitest
  canastaUndoStopsAtTheHandBoundary, red then green).
  **Layman:** Undo point survives into the next hand, so Ctrl+Z after a computer goes out un-scores the finished hand.
  Kind: fix.
  Source: full-review-2026-12-04.

- ✅ [GHUB-0305] **Canasta and Hearts: 3 possible small bugs from the December review.**
  Review: Codebase. Full review 2026-12-04 (tag review-full-2026-12-04);
  each to be measured or decided before fixing. One line per finding:
  ledger row, severity, problem, where.
  - canasta-core-hearts-26 (LOW) Canasta Medium: the opening trim is
  undone by the extend pass on an unfrozen pile, so it changes nothing
  (the same gap GHUB-0129 closed for Hard) —
  src/canasta/canastaai.cpp:632
  - canasta-core-hearts-27 (LOW) Canasta AI: the freeze budget resets
  only when the stock grows, so a hand that ends before the stock drops
  below the next deal's stock carries a spent budget over —
  src/canasta/canastaai.cpp:297
  - canasta-core-hearts-28 (LOW) Canasta: validateGroups does not refuse
  a wild-only meld (targetRank = kJoker) when wildCardMeldsAllowed is
  off; only group()'s automatic path checks it —
  src/canasta/canastaengine.cpp:1136
  2026-12-05 triage, moved to planned: canasta-core-hearts-28 only
  (canMeldCards(wilds, kJoker) under Classic must be false; selftest).
  -26 changes Medium strength (owner); -27 optional.
  Shipped 2026-12-07 in 4932a16 (canasta-core-hearts-28). Red then
  green: selftest canastaWildCardRules. -26 and -27 moved to
  GHUB-0404, the owner's.
  **Layman:** 3 possible small bugs from the December review.
  Kind: fix.
  Source: full-review-2026-12-04.

- ✅ [GHUB-0108] **How dangerous a throw is does not scale with how big the pack has grown.**
  Suggested to the owner on 2026-08-24; the owner chose on
  2026-10-20 to plan it, in the Poker and Bridge release.

  chooseDiscard weighs a card's danger as a fixed judgement.
  But the stake is the pack, and the pack grows all hand: the
  same throw that is nearly free on turn two can hand over
  fifteen cards on turn twenty.

  So the bar a throw has to clear should tighten with the size
  of the pack rather than being one number. Early in a hand
  almost anything is safe, which is also why the first-round
  rule the owner plays (noMeldingFirstRound) costs so little.

  Note the interaction with GHUB-0104 and Expert's existing
  +50 x countRank(pile, rank) term, which is already a
  pack-aware safety term -- this generalises it rather than
  adding a second one beside it.
  Promoted (2026-08-24): owner ruled on it — into the Canasta AI pass with 0101..0104, 0113 and 0114.
  Attempted 2026-08-24 and NOT shipped. The bullet's own instruction --
  "this generalises it rather than adding a second one beside it" -- was
  implemented literally: the per-term (1 + 0.12 * pileSize) came off the
  unseen reading in chooseDiscard and became one weight over the whole
  `safety` accumulator.

  It measured worse, and unlike GHUB-0101 and GHUB-0104 the loss is on the
  rung that can actually see it. Bisected against a measured baseline of
  hard v easy 23/24 +3489, hard v medium 70/120, expert v hard 129/240:

    - with GHUB-0121 only:  23/24 +3594, 67/120, 118/240
    - with this half added: 20/24 +2959, 67/120, 113/240

  hard v easy wins by thousands of points a game, so three games and a
  sixth of the margin there carries far more information than the same
  swing on expert v hard, which GHUB-0110 showed cannot separate anything.

  The cause is understood rather than guessed, which is why this is a
  finding and not just a failed try. discardRisk ALREADY scales with pack
  size -- `25.0 + 0.4 * pileSize` -- so weighting the accumulator scaled
  that term a second time and made feeding a near-canasta grow roughly
  quadratically with the pack, drowning the hand-value terms that decide
  an ordinary throw.

  So the bullet's premise is right and its prescription is wrong: the
  accumulator is not one thing that can take one weight, because one of
  its terms already carries the reading. A future attempt has to either
  take discardRisk's own pileSize term out first (it is checked directly
  by canastaDiscardRisk, so that is a visible change, not a quiet one), or
  weight only the terms that lack one -- Hard's -2.5 * shown and Expert's
  +50 * countRank -- and leave discardRisk alone.

  The single pack-size weight that DOES ship is the one that was always
  there, on the unseen term, and it now carries a comment pointing here.
  2026-12-05: left for the owner (an AI-strength change). Recommended:
  scale only Hard's -2.5*shown and Expert's +50*countRank by pack size;
  discardRisk already scales. Judge with a hand-built position test, not
  the ladder alone.
  2026-12-18: the owner chose to build it, as recommended: scale only
  Hard's -2.5*shown and Expert's +50*countRank by pack size, leave
  discardRisk alone, and prove it on a hand-built position; if it
  measures weaker, drop it and report.
  2026-12-18 attempt, not committed. Ladder before / both terms / Expert
  term only: medium v easy 22/24 +2970 all three; hard v easy 23/24
  +3791 / +3265 / +3791; hard v medium 62/120 +188 / 59/120 -116 /
  unchanged; expert v hard 115/240 -144 / 141/240 +272 / 120/240 -73.
  The Hard term weakens Hard. Patches and figures: Scratchpad
  Games_Hub/research-2026-12-17/GHUB-0108/. Recommended: ship the Expert
  term only.
  2026-12-18: owner chose the Expert term only; Hard, Medium and Easy
  unchanged.
  Shipped in baed493 (2026-12-18), Expert only as the owner chose: its
  +50*countRank pile term is weighted by pack size. Ladder: first three
  rungs unchanged (22/24 +2970, 23/24 +3791, 62/120 +188); expert v hard
  120/240 -73.
  **Layman:** Handing over three cards is a nuisance; handing over fifteen can lose the hand -- so a throw should have to be safer as the pack grows.
  Kind: feature.
  Source: claude-suggestion-2026-08-24.

- ✅ [GHUB-0404] **Canasta: two computer-player findings that change how it plays.**
  Review: Codebase. Full review 2026-12-04 (tag review-full-2026-12-04).
  - canasta-core-hearts-26 (LOW) Canasta Medium: the opening trim is
  undone by the extend pass on an unfrozen pile, so it changes nothing
  (the same gap GHUB-0129 closed for Hard) —
  src/canasta/canastaai.cpp:632
  - canasta-core-hearts-27 (LOW) Canasta AI: the freeze budget resets
  only when the stock grows, so a hand that ends before the stock drops
  below the next deal's stock carries a spent budget over —
  src/canasta/canastaai.cpp:297
  Moved out of GHUB-0305 when -28 shipped: the 2026-12-05 triage left
  -26 (changes Medium's strength) and -27 (optional) the owner's.
  2026-12-07: owner accepted the recommendation. In scope: Medium trims
  its opening meld like Hard (verify first). The freeze-budget
  carry-over finding is left as is.
  2026-12-17: owner confirmed the 2026-12-07 decision still stands.
  2026-12-17: shipped in 43c1f7b (Medium only; -27 left as decided).
  Ladder hard v medium moved +172 to +188.
  **Layman:** Two possible changes to how the Canasta computer plays; yours to decide.
  Kind: fix.
  Source: full-review-2026-12-04.

- ✅ [GHUB-0478] **Klondike: quick clicks on the stock lose every second turn.**
  Review: review-code 2026-12-23, lane 18 (high).
  Files: src/klondike/klondikeview.cpp (mouseDoubleClickEvent).
  The double-click handler returns without dealing on the stock.
  **Layman:** In Klondike, clicking the deck quickly turns only every other card.
  Kind: fix.
  Source: review-code-2026-12-23.
  Priority: 2.

- ✅ [GHUB-0479] **FreeCell: a refused double-click leaves the card drawn as held.**
  Review: review-code 2026-12-23, lane 19 (high).
  Files: src/freecell/freecellview.cpp (double-click put-back branch); Klondike's
  dropKeyHold() has the same shape.
  Early returns skip update().
  **Layman:** In FreeCell, double-clicking a card that cannot go home leaves it looking picked up when it is not.
  Kind: fix.
  Source: review-code-2026-12-23.
  Priority: 3.

- ✅ [GHUB-0482] **Canasta: the best score is kept but never shown.**
  Review: review-code 2026-12-23, lane 09 (high).
  Files: src/canasta/canastaview.cpp (game-over summary), src/scores.*.
  README promises it; Klondike, Hearts and Pinball read theirs back.
  **Layman:** Canasta remembers your highest winning score but never shows it to you.
  Kind: fix.
  Source: review-code-2026-12-23.
  Priority: 3.

- ✅ [GHUB-0484] **Canasta: the best score is recorded after a loss as well as a win.**
  Found while checking GHUB-0482. src/canasta/canastaview.cpp calls
  Scores::recordHigh(canastaBestScore(), team(0).score) whatever the winner;
  README and the new summary line call it the best winning score.
  Fix: record only when winner() == 0, with a test that a lost game leaves it.
  **Layman:** Canasta's 'best winning score' can show a score from a game you lost.
  Kind: fix.
  Source: review-of-GHUB-0482-2026-12-31.
  Priority: 3.

### Fixes 5 — board, puzzle and arcade games

- ✅ [GHUB-0306] **Puzzle and arcade games: Pinball: a flipper stays up after Play Again if its key was released during the game-over box.**
  Review: Codebase. Severity MEDIUM. Full review 2026-12-04, ledger row
  puzzles-arcade-01.
  Where: src/pinball/pinballview.cpp:77.
  Fix: In newGame() zero both hold masks and call
  m_table.setFlipper(true/false,false); same body as deactivate().
  Test: uitest: press Z, end game (or call newGame while held), send no
  release, assert flipper down after newGame; fails now.
  Shipped 2026-12-07 in 15e3446. Red then green: uitest "pinball: a
  new game starts with the flippers down".
  **Layman:** Pinball: a flipper stays up after Play Again if its key was released during the game-over box.
  Kind: fix.
  Source: full-review-2026-12-04.

- ✅ [GHUB-0307] **Puzzle and arcade games: Sudoku: the status clock keeps counting after the puzzle is solved.**
  Review: Codebase. Severity MEDIUM. Full review 2026-12-04, ledger row
  puzzles-arcade-06.
  Where: src/sudoku/sudokuview.cpp:275, src/sudoku/sudokuview.cpp:494.
  Fix: In checkSolved() bank m_elapsedMs = elapsedMs() before
  m_solved=true and make elapsedMs() return m_elapsedMs when m_solved.
  Do it once in the shared clock (see clock row).
  Test: uitest: solve, pump 1.2 s, refresh, assert displayed time
  unchanged. Fails now.
  Shipped 2026-12-07 in 223fc3e. Red then green: uitest "sudoku: the
  clock shows the solving time, not a later one".
  **Layman:** Sudoku: the status clock keeps counting after the puzzle is solved.
  Kind: fix.
  Source: full-review-2026-12-04.

- ✅ [GHUB-0308] **Board games: 7 small bugs from the December review.**
  Review: Codebase / Debt. Full review 2026-12-04 (tag
  review-full-2026-12-04). One line per finding: ledger row, severity,
  problem, where.
  - boards-02 (LOW) Delayed engine/pass timer carries no generation
  stamp, so a stale timer starts a duplicate search (Chess, Reversi,
  Draughts) — src/chess/chessview.cpp:442
  - boards-03 (LOW) Computer tie-break seed is drawn on the worker
  thread, so --seed replays can differ when searches overlap —
  src/chess/chessai.cpp:395
  - boards-04 (LOW) Chess restore refuses a saved game longer than 1024
  plies that save writes without limit — src/chess/chessview.cpp:344
  - boards-05 (LOW) Reversi draw plays the losing jingle; Chess and
  Draughts play none — src/reversi/reversiview.cpp:452
  - boards-06 (LOW) Chess FEN reader accepts input its header says it
  refuses (any side token, en passant on any rank) —
  src/chess/chessboard.cpp:165
  - boards-07 (LOW) En passant square enters the repetition key when the
  capture is illegal (pinned pawn), so a threefold can be missed —
  src/chess/chessboard.cpp:529
  - boards-17 (LOW) Chess click outside the board does not put a lifted
  piece back down, though the rules text says "click anywhere else" —
  src/chess/chessview.cpp:888
  Shipped 2026-12-07 in 87c6c24 (boards-06, -07), 4887293 (-04,
  -17), c43f482 (-05), b375793 (-02, -03) and 9b72c3d. Red then green
  for each except boards-03 (thread scheduling; no assertion can see
  it).
  **Layman:** 7 small bugs from the December review.
  Kind: fix.
  Source: full-review-2026-12-04.

- ✅ [GHUB-0309] **Puzzle and arcade games: 2 small bugs from the December review.**
  Review: Codebase. Full review 2026-12-04 (tag review-full-2026-12-04).
  One line per finding: ledger row, severity, problem, where.
  - puzzles-arcade-02 (LOW) Pinball: deactivate() leaves the plunger key
  held, so the plunger auto-charges on return —
  src/pinball/pinballview.cpp:97
  - puzzles-arcade-07 (LOW) Minesweeper: the clock keeps counting after
  a win or loss — src/minesweeper/minesweeperview.cpp:190
  Shipped 2026-12-07 in d17098f (puzzles-arcade-02) and 7964528
  (-07). Red then green: two uitests.
  **Layman:** 2 small bugs from the December review.
  Kind: fix.
  Source: full-review-2026-12-04.

- ✅ [GHUB-0310] **Puzzle and arcade games: 1 tool-found defects from the December review.**
  Review: Debt. Full review 2026-12-04 (tag review-full-2026-12-04). One
  line per finding: ledger row, severity, problem, where.
  - puzzles-arcade-35 (LOW) Snake: missing <cmath> and <cstdlib>
  includes — src/snake/snakeview.cpp:164
  Shipped 2026-12-07 in db9b61c. Build-only change: no red run
  possible; the build passes.
  **Layman:** 1 tool-found defects from the December review.
  Kind: audit-fix.
  Source: full-review-2026-12-04.

- ✅ [GHUB-0311] **Puzzle and arcade games: 5 possible small bugs from the December review.**
  Review: Codebase. Full review 2026-12-04 (tag review-full-2026-12-04);
  each to be measured or decided before fixing. One line per finding:
  ledger row, severity, problem, where.
  - puzzles-arcade-03 (LOW) Snake: full-board comment is false and play
  continues then dies on the stale food square —
  src/snake/snakeboard.cpp:103
  - puzzles-arcade-10 (LOW) Minesweeper: a version 1 save keeps the
  cursor already on screen, unclamped —
  src/minesweeper/minesweeperview.cpp:636
  - puzzles-arcade-11 (LOW) Twisty save format depends on the order of
  the Shape enum and build() layers, and nothing pins it —
  src/twisty/twistypuzzle.h:53
  - puzzles-arcade-12 (LOW, measure) Sudoku Hard generation may finish
  with more than 26 clues — src/sudoku/sudokugrid.cpp:92
  - puzzles-arcade-13 (LOW, measure) 2048: a 5-6 digit tile (up to
  131072) may not fit its tile in normal mode —
  src/twenty48/twenty48view.cpp:253
  2026-12-05 triage, moved to planned: puzzles-arcade-10, -11, -12, -13
  (v1 restore keeps the cursor in bounds; layer-hash pin; Hard clue
  histogram; 4K shot of a 131072 tile). -03 (Snake full board) stays the
  owner's.
  Shipped 2026-12-07 in 1c56571 (puzzles-arcade-11), 92bafa1 (-13)
  and de45278 (-10). Red then green: selftest
  twistyLayerOrderIsPinned, uitests twenty48EveryTileNumberFits and
  minesweeperV1RestoreKeepsTheCursorOnTheField. -12 dismissed: 1000
  seeded Hard puzzles gave 966 at 26 clues, 30 at 27, 4 at 28.
  -03 moved to its own considered item, the owner's.
  **Layman:** 5 possible small bugs from the December review.
  Kind: fix.
  Source: full-review-2026-12-04.

- ✅ [GHUB-0402] **Snake: what happens when the snake fills the whole board.**
  Review: Codebase. Full review 2026-12-04 (tag review-full-2026-12-04).
  - puzzles-arcade-03 (LOW) Snake: full-board comment is false and play
  continues then dies on the stale food square —
  src/snake/snakeboard.cpp:103
  Moved out of GHUB-0311 when that shipped: the 2026-12-05 triage left
  this finding the owner's to decide.
  2026-12-07: owner accepted the recommendation. In scope: a snake that
  fills the board ends the game as a win.
  2026-12-17: owner confirmed the 2026-12-07 decision still stands.
  2026-12-17: shipped in a76ac50 (selftest snakeFillingTheBoardWins, red
  then green).
  **Layman:** A rare end to a perfect Snake game that may need a rule decision.
  Kind: fix.
  Source: full-review-2026-12-04.

- ✅ [GHUB-0475] **Pinball: the saucer re-catches the ball it kicks out, so multiball never ends.**
  Review: review-code 2026-12-23, lane 21 (critical).
  Files: src/pinball/pinballtable.cpp (saucer kick and catch).
  A kicked ball starts inside kSaucerCatch, with no exemption, so it is caught
  again every ~0.6 s and pays a jackpot each time; loseBall() never runs.
  **Layman:** In pinball, after the two locked balls are freed, the hole keeps catching them again, so the game never ends.
  Kind: fix.
  Source: review-code-2026-12-23.
  Priority: 1 — A game that cannot end.

- ✅ [GHUB-0481] **Twisty Cube: a game reopened while paused needs P twice to carry on.**
  Review: review-code 2026-12-23, lane 23 (high).
  Files: src/twisty/twistyview.cpp (restoreState).
  The Pause button is synced before the clock is restored; Minesweeper and
  Sudoku sync after.
  **Layman:** In the Twisty Cube, a game you left paused needs the P key pressed twice before it carries on.
  Kind: fix.
  Source: review-code-2026-12-23.
  Priority: 3.

### Fixes 6 — Mahjong

- ✅ [GHUB-0312] **Mahjong: Score sheet's running totals start at 0 and omit end-of-game riichi sticks, so they disagree with the plates under Riichi.**
  Review: Codebase. Severity MEDIUM. Full review 2026-12-04, ledger row
  mahjong-02.
  Where: src/mahjong/mahjongtableview.cpp:1316.
  Fix: Seed running from m_game.ruleSet startingPoints (view already
  reads table.startingPoints at line 655); add a final row from
  m_game.totals() when over so sticks show.
  Test: uitest/selftest: Riichi game after one hand, assert the sheet
  last row equals m_game.totals() (fails before: shows 0-based).
  Shipped 2026-12-07 in 9bbe515 (mahjong-02). Red then green: two
  uitest checks on the score sheet's start and its Final row.
  **Layman:** Score sheet's running totals start at 0 and omit end-of-game riichi sticks, so they disagree with the plates under Riichi.
  Kind: fix.
  Source: full-review-2026-12-04.

- ✅ [GHUB-0313] **Mahjong: After a kong, the picked tile index silently points at a different tile.**
  Review: Codebase. Severity MEDIUM. Full review 2026-12-04, ledger row
  mahjong-03.
  Where: src/mahjong/mahjongtableview.cpp:778,
  src/mahjong/mahjongtableview.cpp:822.
  Fix: Reset m_picked = -1 for every seat-0 move in apply() so line 778
  re-lands on the drawn tile.
  Test: uitest: pick tile, press Kong, assert picked tile equals the
  drawn replacement not the old index.
  Shipped 2026-12-07 in 9612db1 (mahjong-03). Red then green: uitest
  "after a kong the picked tile is the replacement you drew".
  **Layman:** After a kong, the picked tile index silently points at a different tile.
  Kind: fix.
  Source: full-review-2026-12-04.

- ✅ [GHUB-0314] **Mahjong: 3 small bugs from the December review.**
  Review: Codebase. Full review 2026-12-04 (tag review-full-2026-12-04).
  One line per finding: ledger row, severity, problem, where.
  - mahjong-04 (LOW) A game longer than 512 hands is saved but refused
  on load — src/mahjong/mahjongtableview.cpp:46
  - mahjong-05 (LOW) Mahjong Solitaire's restore accepts trailing bytes;
  the table's refuses them — src/mahjong/mahjongview.cpp:692
  - mahjong-06 (LOW) If the rules also refuse the fallback move, the
  table stalls with only a log line —
  src/mahjong/mahjongtableview.cpp:815
  Shipped 2026-12-07 in 4588d0d. mahjong-04: a game past the restore's
  ceilings is not saved (uitest). mahjong-05: trailing bytes refused
  (uitest, red then green). mahjong-06: every legal move tried before
  stalling; no red run, it needs a core that refuses every move.
  **Layman:** 3 small bugs from the December review.
  Kind: fix.
  Source: full-review-2026-12-04.

- ✅ [GHUB-0315] **Mahjong: A scoring or claim-rule change can make an older in-progress Mahjong save fail to load, losing the game.**
  Review: Codebase. Severity MEDIUM. Full review 2026-12-04, ledger row
  mahjong-01.
  Where: src/mahjong/mahjongtable.cpp:912,
  src/mahjong/mahjongtableview.cpp:2329.
  Fix: Owner decision: store a rules revision in the blob (bump
  kBlobVersion deliberately per tests.md rule on corpus) and refuse with
  a message, or replay leniently. Do not change silently; hub must not
  overwrite a refused save (b03 covers that).
  Test: Selftest: build a save, change a table value via a test-only
  rule hook, expect replay refusal path handled; or a corpus file in
  tests/saves.
  2026-12-07: owner accepted the recommendation. In scope: an old save
  that no longer loads is refused with a message, and the save version
  is bumped, never lost silently.
  2026-12-17: owner confirmed the 2026-12-07 decision still stands.
  2026-12-17: shipped in 1ea02a8 (uitest aRefusedMahjongSaveSaysSo, red
  then green); save version 2 carries a rules revision, version 1 still
  loads.
  **Layman:** A scoring or claim-rule change can make an older in-progress Mahjong save fail to load, losing the game.
  Kind: fix.
  Source: full-review-2026-12-04.

- ✅ [GHUB-0316] **Mahjong: 4 possible small bugs from the December review.**
  Review: Codebase. Full review 2026-12-04 (tag review-full-2026-12-04);
  each to be measured or decided before fixing. One line per finding:
  ledger row, severity, problem, where.
  - mahjong-36 (LOW, measure) Pool width allows 1 extra slot for a
  riichi seat but the pool draws reserve 2, so a pool judged to fit can
  still show +N — src/mahjong/mahjongtableview.cpp:1628
  - mahjong-37 (LOW, measure) Keys 1-9 only press buttons; a tenth
  button cannot be pressed from the keyboard —
  src/mahjong/mahjongtableview.cpp:2219
  - mahjong-38 (LOW, measure) bestDiscard with an empty allowed list
  returns tile 0, which play() refuses —
  src/mahjong/mahjongplayer.cpp:244
  - mahjong-39 (LOW, measure) Riichi is offered with one wall tile left
  — src/mahjong/mahjongtable.cpp:358
  2026-12-05 triage, moved to planned: mahjong-36, -37, -38 (4K Riichi
  shot; max buttons() size; a hand with every throw barred). -39 (Riichi
  wall minimum) stays the owner's rule.
  Shipped 2026-12-07 in 8872cce. mahjong-36 measured (at 1920x1080
  seat 2 hid 2 of 18 tiles), fixed with one shared kSidewaysSlots; red
  then green, 10 cut pools to 0. -37 dismissed: at most 7 buttons over
  about 1.1 million seat decisions. -38 dismissed: no turn offered no
  throw. -39 moved to GHUB-0405, the owner's.
  **Layman:** 4 possible small bugs from the December review.
  Kind: fix.
  Source: full-review-2026-12-04.

- ✅ [GHUB-0257] **Mahjong: Concealed hand's sentence says "no set laid down", but a concealed kong is laid down.**
  `ConcealedHand`'s sentence in `src/mahjong/mahjongtablewords.cpp` reads
  "No set laid down, and won on a tile another player threw." A hand
  holding a concealed kong still scores it, and that kong is laid down.
  GHUB-0244's review fixed the same wording in `FullyConcealed`'s
  sentence ("No set claimed"). This is the matching fix, here and in
  GHUB-0243 § 4.4.
  Shipped 2026-12-07 in 520571e: "No set claimed" in the words and in
  GHUB-0243 § 4.4. No red run: no test reads the sentence.
  **Layman:** The rules screen's description of a concealed hand is slightly wrong; it should say no set was claimed from another player.
  Kind: review-fix.
  Source: review-contract-GHUB-0244-2026-11-18.

- ✅ [GHUB-0405] **Mahjong: Riichi is offered with one wall tile left.**
  Review: Codebase. Full review 2026-12-04 (tag review-full-2026-12-04).
  - mahjong-39 (LOW, measure) Riichi is offered with one wall tile left
  — src/mahjong/mahjongtable.cpp:358
  Moved out of GHUB-0316 when that shipped: the 2026-12-05 triage left
  the Riichi wall minimum the owner's rule.
  2026-12-07: owner accepted the recommendation. Rule: Riichi needs at
  least 4 wall tiles left.
  2026-12-17: owner confirmed the 2026-12-07 decision still stands.
  2026-12-17: shipped in f4d8184 (selftest riichiDeclaring, red then
  green).
  **Layman:** Whether Riichi may be declared with almost no tiles left is a rule for you to decide.
  Kind: fix.
  Source: full-review-2026-12-04.

- ✅ [GHUB-0476] **Mahjong Solitaire: Undo puts the tiles back in the Steps heap whatever the shape.**
  Review: review-code 2026-12-23, lane 11 (critical).
  Files: src/mahjong/mahjongview.cpp (undo), src/mahjong/mahjongboard.h (restore default).
  Board::restore defaults the shape to Steps; undo also pops history even
  when restore refuses.
  **Layman:** In Mahjong Solitaire, Undo in Four Towers, Causeway or Crossroads scrambles the tiles into another shape or silently does nothing.
  Kind: fix.
  Source: review-code-2026-12-23.
  Priority: 1 — Undo corrupts three of four shapes.

### Fixes 7 — Ruin Runner and Hold the Line

- ✅ [GHUB-0317] **Ruin Runner and Hold the Line: Ruin Runner Lanes start card covers the second line of the score plate ("0 m 0 coins").**
  Review: Codebase. Severity MEDIUM. Full review 2026-12-04, ledger row
  runners-holdline-02.
  Where: src/runner/laneview.cpp:1564, src/runner/laneview.cpp:1468,
  src/runner/laneview.cpp:1473.
  Fix: Do not draw the metres/coins line (and use the plain plaque
  height) while the phase is Ready, and also clamp the Ready panel top
  to the plaque bottom. Check with a --legible shot, where the taller
  panel reaches the Score line itself; the panel may need a smaller row
  height there.
  Test: No red run as a unit test today: needs a small accessor for the
  panel and plaque rectangles. With it, a uitest at 1400x800, normal and
  legible, asserts they do not intersect; fails now.
  Shipped 2026-12-07 in ae20c1c (runners-holdline-02). Red then green:
  uitest laneStartCardClearsTheScorePlate, normal and large play.
  **Layman:** Ruin Runner Lanes start card covers the second line of the score plate ("0 m 0 coins").
  Kind: fix.
  Source: full-review-2026-12-04.

- ✅ [GHUB-0318] **Ruin Runner and Hold the Line: Falling into a pit costs a heart even during the safe moment after a hit.**
  Review: Codebase. Severity MEDIUM. Full review 2026-12-04, ledger row
  runners-holdline-03.
  Where: src/runner/lanecourse.cpp:226, src/runner/lanecourse.h:56,
  src/runner/laneview.cpp:1724.
  Fix: In the pit branch, when m_hurtLeft > 0 mark the pit spent and
  still do the hop out, without calling takeHit. Checked: the hop and
  the spent flag are independent of takeHit. If the owner wants pits to
  always hurt, change the header and rulesText instead.
  Test: selftest: LaneCourse with a block hit, then a pit in the runner
  lane within kHurtSeconds; assert hearts() drops once, not twice. Needs
  a seam to lay a chosen obstacle row (none today), so state "no red run
  until the seam exists".
  Shipped 2026-12-07 in be34d36 (runners-holdline-03). Red then green:
  selftest laneSafeMomentCoversPits.
  **Layman:** Falling into a pit costs a heart even during the safe moment after a hit.
  Kind: fix.
  Source: full-review-2026-12-04.

- ✅ [GHUB-0319] **Ruin Runner and Hold the Line: Coin pop-ups ("+5") are painted into the capped scene picture, not at the window's own sharpness.**
  Review: Codebase. Severity MEDIUM. Full review 2026-12-04, ledger row
  runners-holdline-04.
  Where: src/runner/laneview.cpp:1366, src/runner/laneview.cpp:683.
  Fix: Draw the pop-ups in the QPainter p(this) pass after the scene is
  drawn, mapping each canvas point through `corner` and `s` (as the
  Runner does). Particles stay in the scene.
  Test: No red run: sharpness is visual. A shot at 3840x2160 compared
  before and after shows the glyph edges.
  Shipped 2026-12-07 in 961c9b7 (runners-holdline-04). No red run:
  sharpness is visual and a shot holds no pop-up in the air.
  **Layman:** Coin pop-ups ("+5") are painted into the capped scene picture, not at the window's own sharpness.
  Kind: fix.
  Source: full-review-2026-12-04.

- ✅ [GHUB-0320] **Ruin Runner and Hold the Line: 6 small bugs from the December review.**
  Review: Codebase / Debt. Full review 2026-12-04 (tag
  review-full-2026-12-04). One line per finding: ledger row, severity,
  problem, where.
  - runners-holdline-06 (LOW) Ruin Runner and Ruin Runner Lanes keep a
  stale "Best" after the other game sets a new best —
  src/runner/runnerview.cpp:98
  - runners-holdline-08 (LOW) Wave banner still draws while the game is
  paused, partly under the pause panel —
  src/holdline/holdlineview.cpp:1025
  - runners-holdline-09 (LOW) Own shot can step over a one-block-thick
  strip of shelter — src/holdline/holdlinefield.cpp:9
  - runners-holdline-10 (LOW) FramePacer stops for good if the hub
  window's QWindow is destroyed and recreated —
  src/runner/framepacer.cpp:54
  - runners-holdline-18 (LOW) Pit rock edges and roots re-randomise as
  the pit scrolls (hash keyed on a moving x) —
  src/runner/runnerview.cpp:625
  - runners-holdline-20 (LOW) QImage::scanLine called from several
  threads runs QImage::detach() concurrently (detach_no race) in
  Biomes::colour — src/runner/biomes.cpp:216
  Shipped 2026-12-07 in cecefab. Red then green: -06
  bestScoreFollowsTheTable, -08 holdLineBannerStaysOffThePause, -09
  holdLineShotCannotSkipAThinShelter, -18 pitScenerySitsStill. No red
  run: -10 (needs a recreated native window), -20 (a race TSan cannot
  show here).
  **Layman:** 6 small bugs from the December review.
  Kind: fix.
  Source: full-review-2026-12-04.

- ✅ [GHUB-0321] **Ruin Runner and Hold the Line: 1 tool-found defects from the December review.**
  Review: Codebase. Full review 2026-12-04 (tag review-full-2026-12-04).
  One line per finding: ledger row, severity, problem, where.
  - runners-holdline-12 (LOW) FramePacer derives QObject without
  Q_OBJECT (clazy missing-qobject-macro) — src/runner/framepacer.h:22
  Shipped 2026-12-07 in d004217 (runners-holdline-12): Q_OBJECT added;
  clazy is the check.
  **Layman:** 1 tool-found defects from the December review.
  Kind: audit-fix.
  Source: full-review-2026-12-04.

- ✅ [GHUB-0322] **Ruin Runner and Hold the Line: Autumn and dry-season grading recolour path-level grass to the colours of roots and coins.**
  Review: Codebase. Severity MEDIUM. Full review 2026-12-04, ledger row
  runners-holdline-21.
  Where: src/runner/biomes.cpp:43, src/runner/biomes.cpp:47,
  src/runner/biomes.cpp:228, src/runner/runnerart.cpp:25.
  Fix: b10's "stay 15 degrees from kRoot/kGold" cannot work for autumn
  (target hue 28 sits on kRoot 24 and gold 47 is 19 away); instead apply
  the grade only to Part::Scenery above path level (leave the ground
  strip and near-jungle grass at the jungle hue, changing only value),
  or move autumn to reds (centre ~0 deg, spread <=10) and dry to olive
  (centre ~70 deg). Or change the design sentence if the owner accepts
  the look.
  Test: selftest: for each Look, grade the jungle ground-strip palette
  colours and assert hue distance from kRoot, kGold, kStone, kWall >= 15
  degrees; fails today for autumn and dry.
  2026-12-07: owner accepted the recommendation. Rule: seasonal grading
  applies only to scenery above path level. Verify first.
  2026-12-17: owner confirmed the 2026-12-07 decision still stands.
  2026-12-17: shipped in 913af5e (uitest
  runnerSeasonsLeavePathGrassItsColour, 0.1 deg red, 41.9 deg green).
  Open question: Lanes plants beside the path still take the season
  colour.
  Owner decided 2026-12-24: Lanes plants beside the path keep their
  season colour. Open question closed.
  **Layman:** Autumn and dry-season grading recolour path-level grass to the colours of roots and coins.
  Kind: fix.
  Source: full-review-2026-12-04.

- ✅ [GHUB-0323] **Ruin Runner and Hold the Line: 6 possible small bugs from the December review.**
  Review: Codebase / Debt. Full review 2026-12-04 (tag
  review-full-2026-12-04); each to be measured or decided before fixing.
  One line per finding: ledger row, severity, problem, where.
  - runners-holdline-05 (LOW, measure) Lane signs (down arrow, red
  cross) are also painted into the capped scene, so they are soft at 4K
  — src/runner/laneview.cpp:689
  - runners-holdline-07 (LOW) Best-score table is read, changed and
  written back without a lock, so two running copies can lose a score —
  src/runner/runnerview.cpp:204
  - runners-holdline-11 (LOW) advance() is not fixed-step: each call
  ends with a short leftover step, against the header's "small fixed
  steps" — src/runner/runnercourse.cpp:81
  - runners-holdline-49 (LOW) Hold the Line bombs burst about 12 units
  below the drawn ground line — src/holdline/holdlinefield.cpp:327
  - runners-holdline-50 (LOW, measure) Possibly two leaf layers in Lanes
  in autumn — src/runner/laneview.cpp:1317
  - runners-holdline-51 (LOW, measure) Lanes obstacle kinds first appear
  up to ~80 m later than lanecourse.h says —
  src/runner/lanecourse.cpp:346
  2026-12-05 triage, moved to planned: runners-holdline-11 and -49
  (advance(0.007)x200 equals advance(1.4); a missed bomb's y stays in
  range). -05, -50, -51 need the owner's intent; -07 waits on GHUB-0174.
  Shipped 2026-12-07 in cecefab. -11 red then green:
  coresStepInWholeSlices. -49 red then green:
  holdLineBombBurstsAtTheGround. -05, -50, -51 moved to GHUB-0406; -07
  noted on GHUB-0174; all the owner's.
  **Layman:** 6 possible small bugs from the December review.
  Kind: fix.
  Source: full-review-2026-12-04.

- ✅ [GHUB-0406] **Ruin Runner Lanes: three findings that need the owner's intent.**
  Review: Codebase. Full review 2026-12-04 (tag review-full-2026-12-04).
  - runners-holdline-05 (LOW, measure) Lane signs (down arrow, red
  cross) are also painted into the capped scene, so they are soft at 4K
  — src/runner/laneview.cpp:689
  - runners-holdline-50 (LOW, measure) Possibly two leaf layers in Lanes
  in autumn — src/runner/laneview.cpp:1317
  - runners-holdline-51 (LOW, measure) Lanes obstacle kinds first appear
  up to ~80 m later than lanecourse.h says —
  src/runner/lanecourse.cpp:346
  Moved out of GHUB-0323 when its planned part shipped: the 2026-12-05
  triage said these need the owner's intent.
  2026-12-07: owner accepted the recommendation. In scope: Lanes signs
  painted sharp at 4K; the 80 m obstacle finding gets its comment
  corrected only. The double leaf layer is left as is (unproven).
  2026-12-17: owner confirmed the 2026-12-07 decision still stands.
  2026-12-17: shipped in 46a987b (signs drawn at screen sharpness; edge
  measure 0.182 to 0.426 at 4K; 80 m comment corrected).
  **Layman:** Three small Lanes details where the intended look or pacing is yours to say.
  Kind: fix.
  Source: full-review-2026-12-04.

- ✅ [GHUB-0480] **Hold the Line: the ground and rails stay put when Large play is switched.**
  Review: review-code 2026-12-23, lane 22 (high).
  Files: src/holdline/holdlineview.cpp (backdrop cache).
  The cached backdrop is rebuilt only on a size change; no applyLegibility override.
  **Layman:** In Hold the Line, switching Large play moves the cannon but leaves the ground and walls drawn in the old place.
  Kind: fix.
  Source: review-code-2026-12-23.
  Priority: 3.

### Fixes 8 — the score book

- ✅ [GHUB-0324] **Score book: Joining a shared game replaces this phone's whole book, wiping its own past games and the game just filed.**
  Review: Codebase. Severity HIGH. Full review 2026-12-04, ledger row
  scorepad-01.
  Where: scorepad/index.html:319, scorepad/index.html:379,
  scorepad/index.html:374.
  Fix: Before joining, copy the phone's own book (after fileCurrentGame)
  to its own key, e.g. localStorage KEY+'-own'; a watcher keeps the
  incoming book in S as now, and Stop sharing on a watcher offers to
  restore the kept book (or merges its history entries not already
  present by finishedAt). Rewrite the 374-378 comment to state the rule.
  Test: no red run: scorepad has no JS test harness. Manual: phone B
  files one game, joins phone A's room holding a different history, then
  Past games on B; before: B's game is gone; after: it is back after
  Stop sharing.
  Shipped 2026-12-07 in 6788286 (scorepad-01): joining puts this
  phone's own book aside, kept on the phone; Stop sharing asks before
  putting it back. Red then green: node tests/scorepad-book-test.mjs.
  **Layman:** Joining a shared game replaces this phone's whole book, wiping its own past games and the game just filed.
  Kind: fix.
  Source: full-review-2026-12-04.

- ✅ [GHUB-0325] **Score book: A scorer that is replaced (stale take-over or a stranger's write) loses its own book, the only full copy.**
  Review: Codebase. Severity HIGH. Full review 2026-12-04, ledger row
  scorepad-02.
  Where: scorepad/index.html:312, scorepad/index.html:319,
  scorepad/index.html:389.
  Fix: On demotion, before adopting v.book, store the scorer's current S
  under a local backup key (or file its hands into history when they
  differ from the incoming book) and say so on screen; have
  takeOverScoring ask for confirmation when the phone's last sync is old
  (compare v.updatedAt).
  Test: no red run: no JS test harness. Manual: two browsers on one
  room; scorer records 3 hands while the watcher is offline, watcher
  reconnects and taps Take over; before: the 3 hands vanish from both;
  after: the old scorer's phone still holds them.
  Shipped 2026-12-07 in f1e165c (scorepad-02): a replaced scorer puts
  its book aside, and Take over scoring always asks first. Red then
  green: scorepad-book-test.mjs.
  **Layman:** A scorer that is replaced (stale take-over or a stranger's write) loses its own book, the only full copy.
  Kind: fix.
  Source: full-review-2026-12-04.

- ✅ [GHUB-0326] **Score book: When the scorer opens Players & settings, watchers are shown an editable setup screen.**
  Review: Codebase. Severity MEDIUM. Full review 2026-12-04, ledger row
  scorepad-05.
  Where: scorepad/index.html:784, scorepad/index.html:523,
  scorepad/index.html:749.
  Fix: In render, take the setup branch only when canEdit(); a watcher
  with started:false sees the board plus a line 'The scorer is changing
  the players'.
  Test: no red run: no JS test harness. Manual: scorer taps Players &
  settings and types a letter; before: the watcher shows Seat 1-4 inputs
  and Start; after: it shows the board and the note.
  Shipped 2026-12-07 in e67e8d7 (scorepad-05). Red then green:
  scorepad-book-test.mjs.
  **Layman:** When the scorer opens Players & settings, watchers are shown an editable setup screen.
  Kind: fix.
  Source: full-review-2026-12-04.

- ✅ [GHUB-0327] **Score book: After a reload the scorer never re-sends its book, so edits made just before closing the page never reach the table.**
  Review: Codebase. Severity MEDIUM. Full review 2026-12-04, ledger row
  scorepad-06.
  Where: scorepad/index.html:305, scorepad/index.html:927,
  scorepad/index.html:328.
  Fix: In listen's callback, on the first value after listen() for a
  scorer whose v.scorerId === myId(), call pushBook() when
  JSON.stringify(sanitise(v.book)) differs from JSON.stringify(S).
  Test: no red run: no JS test harness. Manual: scorer goes offline in
  DevTools, records a hand, reloads, goes online; before: the watcher
  never gets the hand until the next edit; after: it arrives within a
  second.
  Shipped 2026-12-07 in fbec25c (scorepad-06). Red then green:
  scorepad-book-test.mjs.
  **Layman:** After a reload the scorer never re-sends its book, so edits made just before closing the page never reach the table.
  Kind: fix.
  Source: full-review-2026-12-04.

- ✅ [GHUB-0328] **Score book: Initials are not trimmed when typed, so 'A ' and 'A' count as two people in the Players record.**
  Review: Debt. Severity MEDIUM. Full review 2026-12-04, ledger row
  scorepad-22.
  Where: scorepad/index.html:752, scorepad/index.html:437,
  scorepad/index.html:454, scorepad/index.html:400.
  Fix: Trim in readNames, and one cleanName(s) (trim, upper-case, blank
  -> '?') used by nameOf, sideOf and theRecord so already-filed games
  merge too.
  Test: no red run: no JS test harness. Manual: file one game with 'A '
  and one with 'A'; Players shows two A rows before, one after.
  Shipped 2026-12-07 in 926e50f (scorepad-22). Red then green:
  scorepad-book-test.mjs. The setup screen's trim checked by eye only.
  **Layman:** Initials are not trimmed when typed, so 'A ' and 'A' count as two people in the Players record.
  Kind: fix.
  Source: full-review-2026-12-04.

- ✅ [GHUB-0329] **Score book: 5 small bugs from the December review.**
  Review: Codebase / Debt. Full review 2026-12-04 (tag
  review-full-2026-12-04). One line per finding: ledger row, severity,
  problem, where.
  - scorepad-08 (LOW) A past game put back in play deals from the wrong
  player, because filed games do not keep the first dealer —
  scorepad/index.html:489
  - scorepad-09 (LOW) The service worker deletes every cache on its web
  origin, including other sites' caches on the same GitHub Pages host —
  scorepad/sw.js:27
  - scorepad-10 (LOW) Phones with blocked storage all share the device
  id 'this-device', so a take-over cannot tell them apart —
  scorepad/index.html:217
  - scorepad-11 (LOW) When phone storage is full or blocked the book
  silently stops being saved and is lost on reload —
  scorepad/index.html:227
  - scorepad-28 (LOW) Cancelling 'Start a new game' on Past games still
  switches the view, so the next sync update jumps off the screen —
  scorepad/index.html:806
  2026-12-07: scorepad-09, -10, -11 and -28 fixed in eb64579, each red
  then green in scorepad-book-test.mjs. scorepad-08 needs the owner's
  decision: storing the first dealer on a past game is refused by the
  database rules in scorepad/README.md, so the console rules need a
  firstDealer line first. Recommended: add the rule, then the code fix
  is about three lines.
  2026-12-07: the README rules now allow firstDealer on a past game. The
  owner must publish them in the Firebase console before the scorepad-08
  code fix is pushed.
  2026-12-07: the owner published the rules in the Firebase console
  (screenshot shows firstDealer under history/$g). The scorepad-08 code
  fix is unblocked.
  2026-12-07: scorepad-08 fixed in 4d74881 (filed games keep their first
  dealer; red then green in scorepad-book-test.mjs; an older game
  without one still loads). All five findings closed.
  **Layman:** 5 small bugs from the December review.
  Kind: fix.
  Source: full-review-2026-12-04.

- ✅ [GHUB-0330] **Score book: A game filed before anyone reached the target is counted as a win for whoever was ahead.**
  Review: Debt. Severity MEDIUM. Full review 2026-12-04, ledger row
  scorepad-21.
  Where: scorepad/index.html:439, scorepad/index.html:420.
  Fix: Owner decision. Either keep 'leader wins a game ended early' and
  say so in a comment on winnerOfGame, or require g.target to be reached
  (stored per filed game, 491) and show such games as unfinished.
  Test: no red run: no JS test harness. Manual: record one hand 100-50,
  New game; Past games shows a tick for the 100 side before; after, per
  the chosen rule.
  2026-12-07: owner accepted the recommendation. Rule: a game filed
  before anyone reached the target is shown as unfinished, not a win.
  2026-12-17: owner confirmed the 2026-12-07 decision still stands.
  2026-12-17: shipped in 53ea306 (node book test red then green).
  **Layman:** A game filed before anyone reached the target is counted as a win for whoever was ahead.
  Kind: fix.
  Source: full-review-2026-12-04.

- ✅ [GHUB-0331] **Score book: 2 possible small bugs from the December review.**
  Review: Codebase. Full review 2026-12-04 (tag review-full-2026-12-04);
  each to be measured or decided before fixing. One line per finding:
  ledger row, severity, problem, where.
  - scorepad-07 (LOW) Watchers read 'ABCD is keeping score': the
  scorer's name field holds all four initials run together —
  scorepad/index.html:331
  - scorepad-30 (LOW, measure) Share may hang on 'Connecting…' with no
  way out when the phone is offline — scorepad/index.html:349
  2026-12-07: owner accepted the recommendation. In scope: both
  findings; sharing gives up after about 10 seconds offline.
  2026-12-17: owner confirmed the 2026-12-07 decision still stands.
  2026-12-17: shipped in 53ea306, both findings (node book test red then
  green; offline give-up tested against a stand-in database only).
  **Layman:** 2 possible small bugs from the December review.
  Kind: fix.
  Source: full-review-2026-12-04.

- 🚫 [GHUB-0332] **Score book: 2 possible tool-found defects from the December review.**
  Review: Codebase. Full review 2026-12-04 (tag review-full-2026-12-04);
  each to be measured or decided before fixing. One line per finding:
  ledger row, severity, problem, where.
  - scorepad-32 (LOW) The Firebase SDK is pinned one major version
  behind — scorepad/index.html:200
  - scorepad-33 (LOW) No JavaScript analyser ran over the score book —
  scorepad/index.html:155
  2026-12-07: owner accepted the recommendation. Left as is: Firebase
  stays on the pinned version; the missing JS checker is a process gap,
  not a defect.
  **Layman:** 2 possible tool-found defects from the December review.
  Kind: audit-fix.
  Source: full-review-2026-12-04.

- ✅ [GHUB-0469] **Score book: typing in setup while sharing loses focus and the target score**
  Review: review-code 2026-12-23 (partial run, lane 02), confirmed by finding-checker.
  Files: scorepad/index.html (onRoom render, setup view).
  The room echo of the scorer's own write re-renders setup 250 ms after each keystroke. Fix: skip render() in onRoom while room.scorer && !S.started; keep #target on input. Test: a fake fb that echoes set keeps focus and value.
  Owner decided 2026-12-24: merge now (fix b283ff4 on branch
  worktree-agent-a9b7612b868f914ff).
  **Layman:** While setting up a shared game, the box you are typing in loses its place and the target score you typed is thrown away.
  Kind: fix.
  Source: review-code-2026-12-23.
  Priority: 1.

- ✅ [GHUB-0470] **Score book: an older filed game makes every shared write fail silently**
  Review: review-code 2026-12-23 (partial run, lane 02), confirmed by finding-checker.
  Files: scorepad/index.html (sanitise firstDealer), tests/scorepad-sanitise-test.mjs.
  sanitise writes firstDealer: undefined for an old game; the Firebase SDK throws on undefined inside a setTimeout, so nothing catches it and the screen still says in step. Fix: omit the key when absent; wrap set so a throw sets sync error. Test: sanitise({history:[{}]}) has no firstDealer key.
  Owner decided 2026-12-24: merge now (fix fca48b1 on branch
  worktree-agent-a9b7612b868f914ff).
  **Layman:** With an older game in the book, other phones stop getting the scores, and the screen still says everything is in step.
  Kind: fix.
  Source: review-code-2026-12-23.
  Priority: 1.

- 📋 [GHUB-0471] **Score book: a scorer who was offline undoes another phone's take-over on reconnect**
  Review: review-code 2026-12-23 (partial run, lane 02), confirmed by finding-checker.
  Files: scorepad/index.html (pushBook set, scorerId step-down).
  The SDK resends queued puts on reconnect, so the old scorer's unconditional set overwrites the new scorer's hands and scorerId. Fix: write through runTransaction that aborts when scorerId is someone else's; take-over keeps one deliberate write. Test: fake database with an offline queue and two clients.
  Owner decided 2026-12-24: hold the fix (93076fc on branch
  worktree-agent-a9b7612b868f914ff) until a two-phone test on the live
  score book.
  **Layman:** If the scoring phone drops off and another phone takes over, the first phone coming back can wipe the new scorer's hands.
  Kind: fix.
  Source: review-code-2026-12-23.
  Priority: 1.

- ✅ [GHUB-0474] **Score book: a new game at the same table starts with the next dealer round**
  Owner decided 2026-12-24 (question raised by review-code lane 02): when a new game starts at the same table, the first dealer moves one seat on from the last game's first dealer. Check what the score book does today before changing it.
  **Layman:** When you start a new game in the score book, the deal moves on to the next player, as at a real table.
  Kind: feature.
  Source: owner-2026-12-24.

### Fixes 9 — the test suite

- ✅ [GHUB-0333] **Tests: Chess back-rank check asserts the wrong square (h6 is the good defence; the losing move is Kh8).**
  Review: Test. Severity HIGH. Full review 2026-12-04, ledger row
  tests-01.
  Where: tests/selftest.cpp:1076.
  Fix: assert destination != "h8", or that White has no mate in one
  after the engine move
  Test: Make the engine play Kh8 (stub the search): old check passes,
  fixed check fails.
  Shipped 2026-12-07 in ba6a743 (tests-01). Mutation: engine prefers
  Kh8; old check passed, new FAILs.
  **Layman:** Chess back-rank check asserts the wrong square (h6 is the good defence; the losing move is Kh8).
  Kind: review-fix.
  Source: full-review-2026-12-04.

- ✅ [GHUB-0334] **Tests: Chess "checked king may not castle" compares move counts, so a bug that castles in check still passes.**
  Review: Test. Severity HIGH. Full review 2026-12-04, ledger row
  tests-02.
  Where: tests/selftest.cpp:941.
  Fix: count m.castle moves in the checked position and assert zero
  Test: Let the generator offer castling in check: old passes, new
  fails.
  Shipped 2026-12-07 in ba6a743 (tests-02). Mutation: castling out of
  check allowed; old passed, new FAILs.
  **Layman:** Chess "checked king may not castle" compares move counts, so a bug that castles in check still passes.
  Kind: review-fix.
  Source: full-review-2026-12-04.

- ✅ [GHUB-0335] **Tests: FreeCell "run within the limit is never refused" check is tautological.**
  Review: Test. Severity HIGH. Full review 2026-12-04, ledger row
  tests-13.
  Where: tests/selftest.cpp:5568, tests/selftest.cpp:5588.
  Fix: compare refusal against a limit the test computes from cells()
  and columns()
  Test: Make maxMoveSize read one too low (GHUB-0200 shape): old passes,
  new fails.
  Shipped 2026-12-07 in ba6a743 (tests-13). Mutation: maxMoveSize one
  too low; old passed, new FAILs.
  **Layman:** FreeCell "run within the limit is never refused" check is tautological.
  Kind: review-fix.
  Source: full-review-2026-12-04.

- ✅ [GHUB-0336] **Tests: Canasta play loop costs 18.6 s of the suite and counts turns whether or not the throw was accepted.**
  Review: Test. Severity HIGH. Full review 2026-12-04, ledger row
  tests-34.
  Where: tests/uitest.cpp:7590, tests/uitest.cpp:7612,
  tests/uitest.cpp:7617.
  Fix: one or two rounds, count a round only when the seat leaves 0
  after the throw; optionally a test-only pacing hook
  Test: Make the throw refuse: old passes with yourTurns==3, new fails.
  Shipped 2026-12-07 in 997b82e (tests-34). Two rounds, each counted
  only when the turn leaves seat 0. Mutation: the throw refused; old
  passed 3 of 3, new FAILs. 13.2 s on a loaded machine.
  **Layman:** Canasta play loop costs 18.6 s of the suite and counts turns whether or not the throw was accepted.
  Kind: review-fix.
  Source: full-review-2026-12-04.

- ✅ [GHUB-0337] **Tests: Chess "the move it was working out is actually played" passes at once: the hand-written blob is version 1, saveState() is version 2.**
  Review: Test. Severity HIGH. Full review 2026-12-04, ledger row
  tests-38.
  Where: tests/uitest.cpp:9713, tests/uitest.cpp:9756,
  tests/uitest.cpp:9760.
  Fix: compare ply count after restore with ply count after the wait, or
  write blob as version 2 with cursor bytes
  Test: Make the search never reply: old passes, new fails.
  Shipped 2026-12-07 in 997b82e (tests-38). Ply counts compared.
  Mutation: search result never delivered; old passed, new FAILs.
  **Layman:** Chess "the move it was working out is actually played" passes at once: the hand-written blob is version 1, saveState() is version 2.
  Kind: review-fix.
  Source: full-review-2026-12-04.

- ✅ [GHUB-0338] **Tests: The four --shot ctest cases run the real gameshub on the player's own settings store (GamesHub/Games) and a refused shot writes to it.**
  Review: Test. Severity HIGH. Full review 2026-12-04, ledger row
  tests-48.
  Where: CMakeLists.txt:393, src/main.cpp:145, src/main.cpp:158.
  Fix: add XDG_CONFIG_HOME=${CMAKE_CURRENT_BINARY_DIR}/shot-config to
  the four cases' ENVIRONMENT (Linux); also find which code path writes
  [sudoku]/level on a refused shot (probably game construction) and stop
  it under --shot. Windows uses the registry, so ctest there would need
  a distinct organisation name for shots.
  Test: ctest -R shot with XDG_CONFIG_HOME on an empty dir; old:
  Games.conf appears in the real path; new: stays empty/absent.
  Shipped 2026-12-07 in 04208aa (tests-48). Shot cases run on a scratch
  XDG_CONFIG_HOME; Sudoku's opening deal writes no setting. Empty
  config dir before: Games.conf with [sudoku] level=0; after: no file.
  Linux only (Windows uses the registry).
  **Layman:** The four --shot ctest cases run the real gameshub on the player's own settings store (GamesHub/Games) and a refused shot writes to it.
  Kind: review-fix.
  Source: full-review-2026-12-04.

- ✅ [GHUB-0339] **Tests: Unguarded meldOfRank(...)-> dereferences crash the binary instead of printing a FAIL.**
  Review: Test. Severity MEDIUM. Full review 2026-12-04, ledger row
  tests-19.
  Where: tests/selftest.cpp:7385, tests/selftest.cpp:7389,
  tests/selftest.cpp:7394, tests/selftest.cpp:8830,
  tests/selftest.cpp:8920, tests/selftest.cpp:8943.
  Fix: guard with a built flag as canastaMeldOrder does (:7832)
  Test: Force meldCards to fail: old crashes, new prints one FAIL.
  Shipped 2026-12-07 in ba6a743 (tests-19). Mutation: meldCards always
  fails; old selftest segfaulted, new prints FAILs.
  **Layman:** Unguarded meldOfRank(...)-> dereferences crash the binary instead of printing a FAIL.
  Kind: audit-fix.
  Source: full-review-2026-12-04.

- ✅ [GHUB-0340] **Mahjong: 5 test-suite fixes from the December review.**
  Review: Test. Full review 2026-12-04 (tag review-full-2026-12-04). One
  line per finding: ledger row, severity, problem, where.
  - mahjong-41 (MEDIUM) Three "near miss" fixtures are not complete
  hands, so the "not scored" half proves little —
  tests/selftest.cpp:3041
  - mahjong-42 (MEDIUM) Two draw tests pass on a hand that never ended;
  full-game test adds two games together — tests/selftest.cpp:4608
  - mahjong-44 (MEDIUM) Solitaire 'held tile cannot be taken' check may
  pass for a mismatch — tests/selftest.cpp:1996
  - mahjong-43 (LOW) Weak assertions in Mahjong table tests: 9 points
  not asserted, yaku count vs set, unguarded optional reads, missing
  alsoWon and moves() checks — tests/selftest.cpp:3502
  - mahjong-45 (LOW) UI test waits a fixed 2.5 s for the computer-reply
  timer — tests/uitest.cpp
  2026-12-07 in ba6a743 and 997b82e: mahjong-41, -44 fixed with
  mutations; -42 and -45 fixed, no mutation run; -43 partly (9 points
  == 9, set comparison, guards, alsoWon, move count). Left: -43's two
  folded-property checks.
  Shipped 2026-12-07 in ba6a743, 997b82e and 8883f3b: mahjong-43's
  folded-property checks now print the property and seed.
  **Layman:** 5 test-suite fixes from the December review.
  Kind: review-fix.
  Source: full-review-2026-12-04.

- ✅ [GHUB-0341] **Tests: 12 test-suite fixes from the December review (part 1 of 4).**
  Review: Test. Full review 2026-12-04 (tag review-full-2026-12-04). One
  line per finding: ledger row, severity, problem, where.
  - tests-03 (MEDIUM) Hearts moon-shot check is check(true): passes with
  no moon, and never checks the other three gain 26 —
  tests/selftest.cpp:573
  - tests-04 (MEDIUM) Mahjong Solitaire "held tile cannot be taken" does
  not prove the tile matches, so the mismatch alone refuses it —
  tests/selftest.cpp:1996
  - tests-05 (MEDIUM) AI-strength and full-game tests run on unpinned
  deals and AI tie-breaks; a rare FAIL prints no seed and cannot be
  replayed — tests/selftest.cpp:124
  - tests-06 (MEDIUM) Engine-strength run plays 20 games for ~2 s with a
  2-game margin — tests/selftest.cpp:130
  - tests-09 (MEDIUM) Mahjong table: "none or all ready" riichi payment
  check passes on a hand that never ended — tests/selftest.cpp:4608
  - tests-10 (MEDIUM) Full-game length check sums two games, so one
  short game is masked by a long one — tests/selftest.cpp:2365
  - tests-11 (MEDIUM) Chinese Official/Riichi "near miss" fixtures are
  not complete hands, so the "not on the near miss" half proves nothing
  — tests/selftest.cpp:3041
  - tests-14 (MEDIUM) Pyramid "covered King refused" passes on the rank
  test about 12 runs in 13 (deal unpinned) — tests/selftest.cpp:4880
  - tests-15 (MEDIUM) klondikeTurningUncoversTheCardBelow never tests
  uncover-and-score; its body only abandons a lift —
  tests/selftest.cpp:5892
  - tests-18 (MEDIUM) Canasta "red three never discardable" cannot reach
  its rule: canDiscard fails first because the card is not in hand —
  tests/selftest.cpp:7427
  - tests-20 (MEDIUM) Canasta resume checks are weak: "plays on" only
  checks 108 cards, pile compared by size, melds-on-table never asserted
  — tests/selftest.cpp:9293
  - tests-21 (MEDIUM) Pyramid redeal-cue checks measure a test literal,
  not what the view draws; second check cannot fail —
  tests/uitest.cpp:936
  Shipped 2026-12-07 in 8883f3b and 08bab43. Mutations, old passed and
  new FAILed: tests-03, -14, -15, -18, -20, -21. tests-05 seeds pinned,
  -06 Reversi strength 8 games. tests-04, -09, -10, -11 duplicates of
  GHUB-0340's fixes in ba6a743.
  **Layman:** 12 test-suite fixes from the December review (part 1 of 4).
  Kind: review-fix.
  Source: full-review-2026-12-04.

- ✅ [GHUB-0342] **Tests: 12 test-suite fixes from the December review (part 2 of 4).**
  Review: Test. Full review 2026-12-04 (tag review-full-2026-12-04). One
  line per finding: ledger row, severity, problem, where.
  - tests-22 (MEDIUM) Save fuzz passes if even one game could be nudged
  into a save; the not-started list is printed, never asserted —
  tests/uitest.cpp:1472
  - tests-25 (MEDIUM) Hold the Line score checks pass when the pilot
  scores 0 (unseeded) — tests/uitest.cpp:3414
  - tests-26 (MEDIUM) Turn-light legibility-switch check never asserts
  the light was part-way (before.level < 1) and drops tickTurnLight
  result — tests/uitest.cpp:3973
  - tests-27 (MEDIUM) frameCost renders ~60 frames of ~13 subjects (two
  at 4K) in the default run, asserting only the paint counter —
  tests/uitest.cpp:447
  - tests-28 (MEDIUM) Fixed long pumps buy no assertion: mahjong table
  2500 ms, canasta deal 2500 ms, every-tile 150 ms, pyramid draw settle
  loop, spider settles — tests/uitest.cpp:2821
  - tests-30 (MEDIUM) Snake start-into-neck check has 60 ms of margin
  and passes if no step ever ran — tests/uitest.cpp:5419
  - tests-31 (MEDIUM) Legibility restore loop gives up silently after 4
  s and then compares an unsettled board — tests/uitest.cpp:5126
  - tests-32 (MEDIUM) uitest uses one fixed on-disk QSettings store
  shared by concurrent runs (build/ and build-asan/) and left between
  runs — tests/uitest.cpp:4473
  - tests-33 (MEDIUM) Per-game legibility and timer loops pay ~3.6 s and
  ~1.3 s of fixed pump(n) sleeps — tests/uitest.cpp:5094
  - tests-35 (MEDIUM) Canasta draw-response check is always true; draw
  may be a second draw in the same turn — tests/uitest.cpp:7538
  - tests-36 (MEDIUM) Minesweeper flag-bleed check has no lower bound:
  misplaced flag clicks leave red==0 and pass — tests/uitest.cpp:6489
  - tests-39 (MEDIUM) Spider "cards leave in order" check passes if all
  13 are unstaggered (one flight takes ~455 ms, pump is 200 ms) —
  tests/uitest.cpp:9592
  Shipped 2026-12-07 in 08bab43. Mutations, old passed and new FAILed:
  tests-22, -30, -36, -39. -26 true: Hearts and Canasta print SKIP
  (follow-up filed). -27, -28, -33: uitest 167.7 s to 150.7 s. -31
  SKIPs an unsettled game. -32 a store per run (GamesHubTest-<pid>).
  -25 dismissed (fixed in c045108), -35 dismissed (check removed in
  665b758).
  **Layman:** 12 test-suite fixes from the December review (part 2 of 4).
  Kind: review-fix.
  Source: full-review-2026-12-04.

- ✅ [GHUB-0343] **Tests: 12 test-suite fixes from the December review (part 3 of 4).**
  Review: Test. Full review 2026-12-04 (tag review-full-2026-12-04). One
  line per finding: ledger row, severity, problem, where.
  - tests-40 (MEDIUM) Card-art "pip same whatever font" check has no
  control that the two fonts differ (windows-2022 offscreen has no
  fonts) — tests/uitest.cpp:8768
  - tests-41 (MEDIUM) Chess stall-bar check: idle reading is best of
  three, busy reading is one reading, so bar of ~76 ms can fail a
  correct build — tests/uitest.cpp:9726
  - tests-43 (MEDIUM) pre-push test: LINT/FULL/NONE cases pass if the
  other arm also ran — tests/pre-push-test.sh:82
  - tests-44 (MEDIUM) pre-push SECRET case accepts any refused push,
  with output thrown away — tests/pre-push-test.sh:184
  - tests-45 (MEDIUM) prepush skips exit 0, so ctest reports a partial
  run as Passed (CMake gives no SKIP_RETURN_CODE) —
  tests/pre-push-test.sh:108
  - tests-46 (MEDIUM) shot refusal cases use bare WILL_FAIL: any
  non-zero exit passes, including "No such game" — CMakeLists.txt:396
  - tests-47 (MEDIUM) shot / shot_plays_forward check only exit 0, not
  the size or turns printed — CMakeLists.txt:376
  - tests-49 (MEDIUM) legibility-check hard-codes 46 and exempts a
  kFaceMinWidth = 46 line in any file — scripts/legibility-check.py:260
  - tests-07 (LOW) Noughts line test ignores restore()'s return and
  builds an unreachable 3-cross board — tests/selftest.cpp:1801
  - tests-08 (LOW) Hearts first-hand pass direction, even-suit split and
  Minesweeper seed-pin leak: weak assertions — tests/selftest.cpp:443
  - tests-12 (LOW) Chinese Official 9-point claim only checks >= 8;
  riichi yaku fixture check compares counts not sets; unguarded optional
  reads crash instead of FAIL — tests/selftest.cpp:3502
  - tests-16 (LOW) Saved-board contradiction check marks square 0
  not-a-mine; refused for the mine count in ~1 run in 8 —
  tests/selftest.cpp:9390
  Shipped 2026-12-07 in 8574ddc, e315ab7, cf7c15b and 570106a.
  Mutation red runs: tests-43, -44, -46, -47, -50, -07, -16, half of
  -08. -45 now a ctest skip (exit 77). -49 dismissed (fixed in
  92f3f58 by GHUB-0277; fixtures now lock it). No red run possible:
  -12, -40, -41, the Minesweeper half of -08.
  **Layman:** 12 test-suite fixes from the December review (part 3 of 4).
  Kind: review-fix.
  Source: full-review-2026-12-04.

- ✅ [GHUB-0344] **Tests: 7 test-suite fixes from the December review (part 4 of 4).**
  Review: Test. Full review 2026-12-04 (tag review-full-2026-12-04). One
  line per finding: ledger row, severity, problem, where.
  - tests-17 (LOW) Pyramid take-sweep does not run the pack-whole check
  after draws/redeals; updater parseTag/parseVersion results
  dereferenced unchecked — tests/selftest.cpp:5100
  - tests-23 (LOW) Fixed pump waits for autosave and updater chain, a
  race under load — tests/uitest.cpp:596
  - tests-24 (LOW) Keyboard-cursor check ignores settle() result, so an
  animation frame can pass it — tests/uitest.cpp:1574
  - tests-29 (LOW) Canasta escape check does not prove the click changed
  lastStatus first — tests/uitest.cpp:4322
  - tests-37 (LOW) Several uitest checks cannot fail for the stated
  claim — tests/uitest.cpp:7725
  - tests-42 (LOW) lockStaleTimer waits ~90 s per game after INV-2 has
  already failed — tests/uitest.cpp:9872
  - tests-50 (LOW) translatable-check and legibility-check have no
  known-bad fixture, so a scanner regression reads as green —
  scripts/translatable-check.py:298
  Shipped 2026-12-07 in cf7c15b and 570106a. tests-23 with GHUB-0252:
  mutation (slow network, 2.5 s autosave) failed 7 old checks, new
  pass. -17, -24, -29, -37, -42 tightened, no red run.
  **Layman:** 7 test-suite fixes from the December review (part 4 of 4).
  Kind: review-fix.
  Source: full-review-2026-12-04.

- ✅ [GHUB-0212] **Canasta's "turn comes back to you, round after round" check flaked under ctest.**
  Seen 2026-10-20 during the Chess slice of GHUB-0065, on a load
  average near 2.2. Under ctest the check counted 2 of 3 turns and
  printed "stock went 58 -> 50 over 2 of your turns": the third
  pumpUntil (turn light back on seat 0) or settle() ran past its 20 s
  budget. gameshub_uitest run directly passed it twice straight after.
  Not yet known whether the hand ended, a click missed, or the
  computer's seats ran long. Find which before touching a budget.
  Second sighting, same day: failed again in a full serial ctest run
  (load near 6), then passed twice under `ctest -R '^uitest$'` and
  three times run directly. The deal is unseeded, so each run plays a
  different hand (stock started at 58, 56 and 58). Leading guess,
  unproven: some deals end the hand before your third turn. Seeding
  the deal would make a failure reproducible.
  Third sighting, 2026-10-20: failed in a direct gameshub_uitest run
  ("stock went 59 -> 50 over 2 of your turns"), load near 6.
  2026-10-21: made reproducible and self-reporting; cause still
  unknown, so left open. The block now pins its deal (seed 20261021)
  and releases it with the new unpinDealSeed() at the end of the
  block, so later checks still get fresh deals; two runs and a full
  ctest run all read "stock went 56 -> 45 over 3 of your turns". A
  wait that runs out now prints the turn, which wait, the elapsed
  time, the seat to play and the status line, proven by one run with
  the wait cut to 1 ms. Measured first: 20 pinned deals (seeds 1-20)
  all passed at load 6-12 on 12 cores, and one round took 5.3-7.2 s
  against the 20 s budget, so neither a deal-specific stall nor plain
  slowness is shown. Next sighting: read the printed line before
  touching the budget.
  2026-11-10: ten direct gameshub_uitest runs back to back, load 11
  rising to 37 on 12 cores: all ten read "stock went 56 -> 45 over 3 of
  your turns". No sighting. Left open, waiting for the printed line.
  2026-12-07: GHUB-0336 rewrote the check (997b82e): two rounds, a round
  counted only when the turn leaves seat 0, and it prints the stall.
  The 20 s overrun is still unexplained; left open for a few clean
  ctest runs.
  2026-12-18: closed on the owner's word. No sighting since the
  2026-12-07 rewrite (997b82e), across CI runs 0b3b70d, ff1b2d6, 26f0cb6
  and ea05060 and the local gate. The check prints the stall if it ever
  recurs; file a new item then.
  **Layman:** One Canasta test failed once while the whole suite ran, then passed twice when run alone.
  Kind: test.
  Source: in-session-2026-10-20.

- ✅ [GHUB-0252] **The updater's install check failed once, probably because it waits a fixed 200 ms.**
  One sighting, 2026-11-15, on this machine, the run straight after a
  build: "update: a download that verifies replaces the AppImage,
  executable" and "update: then hands over to the relaunch" both FAILED.
  The rerun was fully green. The test in tests/uitest.cpp runs
  checkNow() then pump(200) and reads the result, so a slow download,
  verify or file swap misses the window. Likely fix: pump until
  `relaunched` is set or a generous timeout passes. Not yet proven red.
  Full review 2026-12-04 found more under this item: tests-23 (Fixed
  pump waits for autosave and updater chain, a race under load), filed
  inside GHUB-0344. Work them together.
  Shipped 2026-12-07 in 570106a with GHUB-0344's tests-23: the
  updater checks pump until the result is set. Mutation: fake network
  answering after 300 ms failed the old checks; new pass.
  **Layman:** A test of the self-updater failed once and passed on the rerun; it likely gives the work too little time when the machine is busy.
  Kind: test.
  Source: in-session-2026-11-15.

- ✅ [GHUB-0407] **Tests: the turn-light legibility check skips Hearts and Canasta.**
  tests-26 (full review 2026-12-04), fixed in 08bab43 for the other
  games, showed Hearts and Canasta never get their turn light part-way:
  the test driver cannot make their pass or deal, so they print SKIP.
  Extend the driver to make a Hearts pass and a Canasta deal, then drop
  the SKIP.
  Shipped in 549d5da (2026-12-18): the driver makes a Hearts pass and a
  Canasta deal; all seven games now checked mid-fade, SKIP gone.
  **Layman:** One display test cannot yet check Hearts and Canasta.
  Kind: test.
  Source: full-review-2026-12-04.

### Fixes 10 — speed and memory, measured first

- ✅ [GHUB-0345] **Every animation frame repaints the whole window and its felt at 4K; measure, then repaint only what moved.**
  Review: Codebase. Full review 2026-12-04 (tag review-full-2026-12-04).
  One line per finding: ledger row, severity, problem, where.
  - boards-21 (MEDIUM, measure) Every 16 ms animation tick repaints the
  whole window at 4K (Chess slide, Reversi flip, Draughts flight,
  Noughts step; turn-light ticks) — src/chess/chessview.cpp:553
  - canasta-core-hearts-06 (MEDIUM, measure) Hearts (and every felt
  game): each animation or drag frame repaints the whole window, felt
  gradients included, at 3840x2160 — src/hearts/heartsview.cpp:760
  - canasta-view-05 (HIGH, measure) Felt, wood frame and vignette
  gradients are repainted over the whole window every animated frame (4K
  cost unmeasured) — src/canasta/canastaview.cpp:2752
  - canasta-view-06 (MEDIUM, measure) tick() repaints the whole widget
  for a few card-sized changes — src/canasta/canastaview.cpp:1312
  - hub-12 (HIGH, measure) The felt is three full-surface gradient
  passes on every paint, at 4K on every card and board table —
  src/theme.cpp:33
  - hub-15 (LOW, measure) Wood frame builds and subtracts a path, and
  the turn light draws a full radial gradient, on every paint —
  src/theme.cpp:62
  - mahjong-12 (HIGH, measure) Solitaire fade and hint glow repaint the
  whole heap every 16 ms for two tiles — src/mahjong/mahjongview.cpp:366
  - mahjong-13 (MEDIUM, measure) Turn-light fade repaints the whole 4K
  table every tick for two seats — src/mahjong/mahjongtableview.cpp:1308
  - puzzles-arcade-14 (HIGH, measure) Pinball repaints the whole static
  cabinet every 16 ms (no cached layer), unmeasured at 4K —
  src/pinball/pinballview.cpp:378
  - puzzles-arcade-19 (MEDIUM, measure) Twisty paints a full-window
  radial gradient on every frame — src/twisty/twistyview.cpp:795
  - puzzles-arcade-20 (MEDIUM) Twisty repaints the whole 3D scene every
  500 ms only to advance the clock text — src/twisty/twistyview.cpp:94
  - puzzles-arcade-21 (MEDIUM, measure) Twisty shadow is nine
  puzzle-sized translucent polygons per frame; stickers get five
  antialiased fills each — src/twisty/twistyart.cpp:366
  - runners-holdline-22 (HIGH, measure) Side-on 4K frame: smooth 2x
  stretch of the scene runs on the GUI thread, on top of the paint bands
  — src/runner/runnerview.cpp:511
  - runners-holdline-23 (HIGH, measure) Lanes: the full-scene season
  overlay is composited on one thread after the bands, every frame
  (twice during a change) — src/runner/laneview.cpp:687
  - runners-holdline-26 (MEDIUM, measure) Side-on and Lanes views are
  not marked opaque, so the parent background may be refilled under them
  every frame — src/runner/runnerview.cpp:93
  - runners-holdline-35 (MEDIUM, measure) Hold the Line draws a
  full-window backdrop copy plus about 45 radial-gradient glows per
  frame at 4K — src/holdline/holdlineview.cpp:540
  - solitaire-13 (HIGH, measure) Full-window felt gradients (3 passes)
  repainted on every flight frame and every drag move at 4K, in all four
  solitaires — src/klondike/klondikeview.cpp:531
  2026-12-07: bb74416, timed at 3840x2160. Fixed: hub-12, solitaire-13,
  canasta-core-hearts-06, canasta-view-05 (the felt is cached: Canasta 17.0
  -> 7.3 ms, Klondike 21.6 -> 12.3), mahjong-12, puzzles-arcade-20 (repaint
  only the tick region), runners-holdline-26 (opaque; red then green in
  runnerViewsCoverEveryPixel). Dismissed on the numbers: puzzles-arcade-19,
  hub-15, canasta-view-06, mahjong-13, runners-holdline-22, -23, -35. Open:
  boards-21 (Chess 12.7 ms quiet, 16-24 under load), puzzles-arcade-14
  (Pinball 10.1 ms). puzzles-arcade-21 needs the owner: Twisty 34.7 ms, and
  the remedy changes how the shadow looks.
  2026-12-07: owner accepted trying the simpler Twisty shadow
  (puzzles-arcade-21), kept only after a before/after shot at 4K.
  2026-12-07 (Fixes 10 run C): puzzles-arcade-21 tried and reverted: the
  shadow is 1.6 ms of a 33.2 ms frame (stickers 26.4 ms); the cheaper
  shadow saved 1 ms and left a hard edge. Shots and patch in the
  scratchpad twisty-shadow folder. Sticker cost needs an owner decision.
  2026-12-07: owner decided: leave Twisty sticker drawing as is
  (puzzles-arcade-21 closed). boards-21 (Chess) and puzzles-arcade-14
  (Pinball) still open.
  2026-12-07: wintest on 3e1d3ae failed two uitest checks: "twisty cube:
  the clock's tick repaints all it changes and nothing else" (bb74416,
  puzzles-arcade-20; Windows font metrics likely) and the save-fuzz
  check "the games with no save to fuzz are exactly the ones that offer
  none" (also flaked once on Linux under load). Handed to the Fixes 10D
  helper. wintest-ci's ctest log truncates uitest output: run the uitest
  directly on the box to see FAIL lines.
  2026-12-07 (Fixes 10 run D): 4904a98: boards-21 fixed (a slide redraws
  1.35 ms, not about 10 ms; pixel-identity check). puzzles-arcade-14
  dismissed (Pinball cache 7.97 -> 7.81 ms for 28 MB). 8c70173 fixes
  both Windows uitest failures: the Twisty tick check reports NOT
  EXERCISED where the platform draws no digit difference (fontless
  offscreen), and the save fuzz pins deal seed 1. Windows leg green at
  8c70173.
  **Layman:** Every animation frame repaints the whole window and its felt at 4K; measure, then repaint only what moved.
  Kind: perf.
  Source: full-review-2026-12-04.
  Lanes: the full-scene season overlay is composited on one thread after the bands, every frame (twice during a change) — src/runner/laneview.cpp:687 - runners-holdline-26 (MEDIUM, measure) Side-on and Lanes views are not marked opaque, so the parent background may be refilled under them.

- ✅ [GHUB-0346] **Board games: 6 speed checks from the December review.**
  Review: Codebase. Full review 2026-12-04 (tag review-full-2026-12-04).
  One line per finding: ledger row, severity, problem, where.
  - boards-22 (MEDIUM) Reversi and Draughts search every root move with
  a full window, defeating root pruning — src/reversi/ai.cpp:117
  - boards-23 (MEDIUM) Reversi evaluation builds two move lists per leaf
  only to count them — src/reversi/ai.cpp:54
  - boards-24 (MEDIUM) Draughts negamax builds the full move list at
  every leaf just to test emptiness — src/draughts/draughtsboard.cpp:258
  - boards-25 (MEDIUM) Draughts legalMoves returns `captures.empty() ?
  quiet : captures`, which deep-copies the vector at every node —
  src/draughts/draughtsboard.cpp:190
  - boards-20 (LOW) Chess move ordering recomputes each move score on
  every comparison — src/chess/chessai.cpp:134
  - boards-29 (LOW) DraughtsBoard heap copy also happens per jump step
  in collectJumps and per child in negamax —
  src/draughts/draughtsboard.cpp:123
  2026-12-07 (Fixes 10 run B): 2c45d01. boards-22..25 and -29 fixed
  (Reversi Hard 9.5 s -> 3.4 s, Draughts Hard 1.88 s -> 0.37 s), play
  unchanged per boardEnginesPlayTheRecordedGames; boards-20 dismissed
  (fixed node budget, timings within noise).
  **Layman:** 6 speed checks from the December review.
  Kind: perf.
  Source: full-review-2026-12-04.

- ✅ [GHUB-0347] **Ruin Runner and Hold the Line: 2 memory and CPU checks from the December review.**
  Review: Codebase. Full review 2026-12-04 (tag review-full-2026-12-04).
  One line per finding: ledger row, severity, problem, where.
  - runners-holdline-19 (MEDIUM) Season dressing tasks are never
  cancelled: every relayout at 4K queues full-scene recolours that pile
  up and starve the paint bands — src/runner/runnerview.cpp:474
  - runners-holdline-28 (MEDIUM) Lanes backdrop is painted, recoloured
  for three seasons and kept four times at full window size, but only
  the margins ever show — src/runner/laneview.cpp:538
  2026-12-07 (Fixes 10 run B): 54fd2b1: runners-holdline-28 fixed (kept
  copies 132.7 MB -> 2.0 MB at 4K); runners-holdline-19 dismissed (no
  task overtaken in 10 resizes).
  **Layman:** 2 memory and CPU checks from the December review.
  Kind: optimize.
  Source: full-review-2026-12-04.

- 🚫 [GHUB-0348] **Mahjong: 2 speed checks from the December review.**
  Review: Codebase. Full review 2026-12-04 (tag review-full-2026-12-04).
  One line per finding: ledger row, severity, problem, where.
  - mahjong-11 (LOW) setsComplete collects every reading only to test
  that one exists — src/mahjong/mahjongrules.cpp:442
  - mahjong-15 (LOW) isFree rebuilds the 144-slot occupancy array on
  every call, making freePairs 144 squared —
  src/mahjong/mahjongboard.cpp:140
  2026-12-07 (Fixes 10 run B): dismissed on the numbers: freePairs
  4.4-5.1 us and setsComplete about 5 us per call; the faster versions
  saved 2 us.
  **Layman:** 2 speed checks from the December review.
  Kind: perf.
  Source: full-review-2026-12-04.

- 🚫 [GHUB-0349] **Puzzle and arcade games: 1 speed checks from the December review.**
  Review: Codebase. Full review 2026-12-04 (tag review-full-2026-12-04).
  One line per finding: ledger row, severity, problem, where.
  - puzzles-arcade-15 (LOW) Pinball sends the status sentence to the hub
  every frame with no change check — src/pinball/pinballview.cpp:188
  2026-12-07 (Fixes 10 run B): dismissed on the numbers: about 60 status
  updates a second at 0.61 us each.
  **Layman:** 1 speed checks from the December review.
  Kind: perf.
  Source: full-review-2026-12-04.

- ✅ [GHUB-0350] **Score book: 1 memory and CPU checks from the December review.**
  Review: Codebase. Full review 2026-12-04 (tag review-full-2026-12-04).
  One line per finding: ledger row, severity, problem, where.
  - scorepad-16 (LOW) save() also pushes to the table, so tapping A+ or
  A- re-sends the unchanged book to every watcher —
  scorepad/index.html:923
  2026-12-07 (Fixes 10 run B): 7fc9a52: text size stays on the phone,
  not sent to the table; service-worker cache v6.
  **Layman:** 1 memory and CPU checks from the December review.
  Kind: optimize.
  Source: full-review-2026-12-04.

- ✅ [GHUB-0351] **Mahjong: Under Riichi each paint calls legalMoves(0) many times (layout rebuilds buttons() ~100x per frame), each running waitingTiles per held tile.**
  Review: Codebase. Severity HIGH, to be measured before fixing. Full
  review 2026-12-04, ledger row mahjong-07.
  Where: src/mahjong/mahjongtable.cpp:361,
  src/mahjong/mahjongtableview.cpp:1483,
  src/mahjong/mahjongtableview.cpp:1221,
  src/mahjong/mahjongtableview.cpp:1967.
  Fix: Compute buttons() and layout once per paint/click and pass down;
  optionally cache turn moves in Hand per state change. Keep exact
  legal-throw list (play() validates against it).
  Test: Bench case before/after; a counter test of legalMoves calls per
  paint (fails before at >1).
  2026-12-05 triage, moved to planned: cause visible in code. Proof: a
  legalMoves-per-paint counter, red above 1; bench before and after.
  2026-12-07 (Fixes 10 run B): da37a42: moves worked out once per state
  (179 calls per paint -> 0); red then green in
  mahjongKeptTurnMovesAreFresh.
  **Layman:** Under Riichi each paint calls legalMoves(0) many times (layout rebuilds buttons() ~100x per frame), each running waitingTiles per held tile.
  Kind: perf.
  Source: full-review-2026-12-04.

- ✅ [GHUB-0352] **Solitaire games: Face cache byte limit (64 MiB) may be below one pack at 4K, so normal play could empty the whole cache each frame.**
  Review: Codebase. Severity HIGH, to be measured before fixing. Full
  review 2026-12-04, ledger row solitaire-12.
  Where: src/cards/cardart.cpp:549, src/cards/cardart.cpp:666-667,
  src/cards/cardart.cpp:729.
  Fix: If measured: evict least-recently-used entries instead of
  dropping everything, or raise/scale the byte bound to hold a pack at
  the current size; keep a bound (it caps memory on resize).
  Test: Add an eviction counter, run `QT_QPA_PLATFORM=offscreen
  ./build/gameshub_uitest --bench` with a 3840x2160 FreeCell and a late
  Klondike position; red = counter >0 per steady-state frame, green = 0.
  2026-12-05 triage, moved to planned: eviction counter in --bench at
  3840x2160, red above 0 per steady frame.
  2026-12-07 (Fixes 10 run B): bc7f628: cache holds two packs at the
  drawn size, 256 MiB ceiling; red then green in
  cardCachesHoldAPackAt4K.
  **Layman:** Face cache byte limit (64 MiB) may be below one pack at 4K, so normal play could empty the whole cache each frame.
  Kind: perf.
  Source: full-review-2026-12-04.

- ✅ [GHUB-0353] **Board games: 5 possible speed checks from the December review.**
  Review: Codebase. Full review 2026-12-04 (tag review-full-2026-12-04);
  each to be measured or decided before fixing. One line per finding:
  ledger row, severity, problem, where.
  - boards-18 (MEDIUM, measure) Chess search: a deepest iteration that
  runs out of nodes is thrown away whole — src/chess/chessai.cpp:410
  - boards-19 (MEDIUM, measure) Chess builds every child twice per node
  and scans 64 squares for the king per legality check —
  src/chess/chessboard.cpp:458
  - boards-26 (MEDIUM, measure) Draughts Hard is a fixed depth 8 with no
  node budget; king endgames may make the wait unbounded —
  src/draughts/draughtsboard.cpp:226
  - boards-27 (LOW, measure) Abandoned searches (undo, new game, level
  change, leaving) run to completion on the global pool —
  src/chess/chessview.cpp:477
  - boards-28 (LOW, measure) Noughts computer opens on the UI thread
  with a per-node cell vector — src/noughts/noughtsview.cpp:263
  2026-12-05 triage, moved to planned: measure first: Hard chess on 10
  FENs (nodes and completed depth), draughts Hard on the opening and 3K
  v 3K. A rewrite or node budget after the numbers is the owner's.
  2026-12-07 (Fixes 10 run C): -26, -27, -28 dismissed (Draughts Hard
  worst 48.6 ms, Chess Hard worst 0.30 s, Noughts 1.6 ms). Needs the
  owner: -18 (58% of Hard time is a final pass that is thrown away;
  stopping early may change the move) and -19 (legality check is 39% of
  the search).
  2026-12-07: owner decided: stop Hard before a final pass it cannot
  finish (-18); check Hard still beats Medium as often. -19 (legality
  check 39%) may be sped up only if recorded games play unchanged.
  2026-12-07 (Fixes 10 run D): c6f4bfe: -18 and -19 fixed. Hard 142 ->
  56 ms per move; 40 seeded games v Medium 37-1 -> 37-0;
  chessEnginePlaysTheRecordedGames shows -19 changes no move.
  **Layman:** 5 possible speed checks from the December review.
  Kind: perf.
  Source: full-review-2026-12-04.

- ✅ [GHUB-0354] **Hub: 4 possible speed checks from the December review.**
  Review: Codebase. Full review 2026-12-04 (tag review-full-2026-12-04);
  each to be measured or decided before fixing. One line per finding:
  ledger row, severity, problem, where.
  - hub-11 (MEDIUM, measure) Autosave rewrites the settings file every
  second while a clock game (Minesweeper, Sudoku) is open —
  src/hubwindow.cpp:1579
  - hub-10 (LOW) Dragging the volume slider rewrites the whole settings
  file on every step — src/sound.cpp:69
  - hub-13 (LOW, measure) Sound effects are built on first play, inside
  the click or game event — src/sound.cpp:87
  - hub-14 (LOW, measure) Every mouse move over a tile repaints the
  whole tile, not just the star — src/hubwindow.cpp:208-212
  2026-12-05 triage, moved to planned: -10, -11, -14 (strace write
  counts over 30 s of Minesweeper and one slider drag; paint events per
  mouse move). -13 needs real audio hardware.
  2026-12-07 (Fixes 10 run C): 59f7f41: hub-10 fixed (a volume drag
  wrote settings 101 times, now once on release; red then green). hub-11
  kept by design (one write a second keeps the crash-loss limit). hub-14
  dismissed (0.088 ms per tile paint). hub-13 was not planned (owner's).
  **Layman:** 4 possible speed checks from the December review.
  Kind: perf.
  Source: full-review-2026-12-04.

- 🚫 [GHUB-0355] **Mahjong: 6 possible speed checks from the December review.**
  Review: Codebase. Full review 2026-12-04 (tag review-full-2026-12-04);
  each to be measured or decided before fixing. One line per finding:
  ledger row, severity, problem, where.
  - mahjong-08 (MEDIUM, measure) play() rebuilds the full legal move
  list just to validate one move, including on every move of a save
  replay — src/mahjong/mahjongtable.cpp:389
  - mahjong-09 (MEDIUM, measure) Computer discard search `reckon` is
  unmemoised and exponential, run on the UI thread —
  src/mahjong/mahjongplayer.cpp:236
  - mahjong-14 (MEDIUM, measure) faceRect rescans the 144-slot layout
  and builds fonts several times per tile per frame —
  src/mahjong/mahjongview.cpp:449
  - mahjong-10 (LOW, measure) bestRiichi recomputes the waits turnMoves
  just computed — src/mahjong/mahjongplayer.cpp:265
  - mahjong-16 (LOW, measure) End-of-hand panel font search runs every
  frame of the fade — src/mahjong/mahjongtableview.cpp:2061
  - mahjong-17 (LOW, measure) Hub autosave copies and re-encodes the
  whole game each second — src/mahjong/mahjongtableview.cpp:2280
  2026-12-05 triage, moved to planned: measure first: replay timing on a
  long seeded Riichi game; seeded games must play out unchanged.
  2026-12-07 (Fixes 10 run C): dismissed on the numbers: a full replay
  9.4 ms, worst computer choice 0.6 ms, end-of-hand font search at most
  1.8 ms of a 15.1 ms frame.
  **Layman:** 6 possible speed checks from the December review.
  Kind: perf.
  Source: full-review-2026-12-04.

- 🚫 [GHUB-0356] **Puzzle and arcade games: 4 possible speed checks from the December review.**
  Review: Codebase. Full review 2026-12-04 (tag review-full-2026-12-04);
  each to be measured or decided before fixing. One line per finding:
  ledger row, severity, problem, where.
  - puzzles-arcade-16 (MEDIUM, measure) Sudoku uniqueness search scans
  every empty cell with ~243 reads per step —
  src/sudoku/sudokugrid.cpp:57
  - puzzles-arcade-17 (MEDIUM, measure) Sudoku generation runs up to 81
  uniqueness searches on the GUI thread with no step limit —
  src/sudoku/sudokugrid.cpp:108
  - puzzles-arcade-18 (MEDIUM) Opening Sudoku with a save generates a
  puzzle that restoreState throws away — src/sudoku/sudokuview.cpp:118
  - puzzles-arcade-22 (LOW, measure) Sudoku solves the pencil-mark font
  again on every paint — src/sudoku/sudokuview.cpp:605
  2026-12-05 triage, moved to planned: measure first: generate(Hard),
  worst of 100 seeds; -18 follows from it.
  2026-12-07 (Fixes 10 run C): dismissed on the numbers: worst Hard
  Sudoku over 100 seeds 20.4 ms to generate; pencil-mark font 4 us.
  **Layman:** 4 possible speed checks from the December review.
  Kind: perf.
  Source: full-review-2026-12-04.

- ✅ [GHUB-0357] **Ruin Runner and Hold the Line: 9 possible speed checks from the December review.**
  Review: Codebase. Full review 2026-12-04 (tag review-full-2026-12-04);
  each to be measured or decided before fixing. One line per finding:
  ledger row, severity, problem, where.
  - runners-holdline-24 (MEDIUM, measure) Side-on season cross-fade
  paints sky, strips, ground, front and vines twice over the whole scene
  — src/runner/runnerview.cpp:552
  - runners-holdline-25 (MEDIUM, measure) Hit flash is blended over the
  whole 4K window, serially, for ~0.3 s after every hit —
  src/runner/runnerview.cpp:533
  - runners-holdline-27 (MEDIUM, measure) Art for the first frame
  (jungle layers, Lanes layers) is built on the GUI thread, one layer
  after another, on open and on every resize —
  src/runner/runnerview.cpp:472
  - runners-holdline-29 (LOW, measure) Bands work is uneven and each
  band repeats the whole world set-up and stroking —
  src/runner/bands.cpp:27
  - runners-holdline-30 (LOW, measure) Biomes private pool and Bands
  pool together oversubscribe the cores while a season is being
  recoloured — src/runner/biomes.cpp:155
  - runners-holdline-31 (LOW, measure) Global haze lock is taken for
  every hazed sprite draw in every band — src/runner/laneart.cpp:68
  - runners-holdline-33 (LOW, measure) Ready and Game-over panels are
  filled with a gradient and wrapped text re-laid-out at window
  resolution every frame (Runner) — src/runner/runnerview.cpp:1053
  - runners-holdline-34 (LOW) Hold the Line repaints the full window 60
  times a second after game over — src/holdline/holdlineview.cpp:137
  - runners-holdline-36 (LOW, measure) Hold the Line rebuilds the whole
  4K backdrop on the first frame after opening or a resize —
  src/holdline/holdlineview.cpp:533
  2026-12-05 triage, moved to planned: measure first: runner bench
  inside and outside a season change; /proc CPU after game over (-34).
  2026-12-07 (Fixes 10 run C): all dismissed on the numbers except -34:
  Hold the Line keeps a core busy behind the game-over panel.
  Recommended: stop the clock once the effects finish, as Pinball does;
  owner to say.
  2026-12-07: owner decided: stop the Hold the Line clock once the
  game-over effects finish (-34). Build it.
  2026-12-07 (Fixes 10 run D): fe2df8c: -34 fixed, Hold the Line clock
  stops once game-over effects fade (CPU 5.0 s -> 0.00 s over 5 s at
  4K); red then green.
  **Layman:** 9 possible speed checks from the December review.
  Kind: perf.
  Source: full-review-2026-12-04.

- 🚫 [GHUB-0358] **Score book: 2 possible memory and CPU checks from the December review.**
  Review: Codebase. Full review 2026-12-04 (tag review-full-2026-12-04);
  each to be measured or decided before fixing. One line per finding:
  ledger row, severity, problem, where.
  - scorepad-15 (MEDIUM, measure) Every save re-sends the whole room,
  all past games included, to every watching phone —
  scorepad/index.html:329
  - scorepad-18 (LOW, measure) The database connection stays open after
  Stop sharing, and reopens on every app start for a phone that ever
  joined — scorepad/index.html:385
  2026-12-07: moved to planned at the owner's request to plan what can be
  built now; needs no decision. Measure first; fix only what the numbers show.
  2026-12-07 (Fixes 10 run C): dismissed on the numbers: 90 KB per save
  at 50 filed games; at most 4 phones against a 100-connection cap.
  **Layman:** 2 possible memory and CPU checks from the December review.
  Kind: optimize.
  Source: full-review-2026-12-04.

- 🚫 [GHUB-0359] **Solitaire games: 1 possible speed checks from the December review.**
  Review: Codebase. Full review 2026-12-04 (tag review-full-2026-12-04);
  each to be measured or decided before fixing. One line per finding:
  ledger row, severity, problem, where.
  - solitaire-14 (MEDIUM, measure) Each card's rect recomputes card size
  many times, and each call builds QFont/QFontMetricsF when Large play
  is on — src/gameview.cpp:65-82
  2026-12-05 triage, moved to planned: measure first: --bench with Large
  play on and Spider with long columns, before and after.
  2026-12-07 (Fixes 10 run C): dismissed on the numbers: microseconds
  per call.
  **Layman:** 1 possible speed checks from the December review.
  Kind: perf.
  Source: full-review-2026-12-04.

- 🚫 [GHUB-0360] **Updater and build: 1 possible speed checks from the December review.**
  Review: Codebase. Full review 2026-12-04 (tag review-full-2026-12-04);
  each to be measured or decided before fixing. One line per finding:
  ledger row, severity, problem, where.
  - update-build-14 (MEDIUM, measure) After a download, the whole file
  is read back and hashed with TweetNaCl's SHA-512 on the UI thread,
  freezing the window — src/update/updater.cpp:350
  2026-12-05 triage, moved to planned: measure first: perf stat of
  signatureMatches on a 50 MB file.
  2026-12-07 (Fixes 10 run C): dismissed on the numbers: checking the 49
  MB download takes 0.11 s, once per update.
  **Layman:** 1 possible speed checks from the December review.
  Kind: perf.
  Source: full-review-2026-12-04.

- 🚫 [GHUB-0361] **Canasta and Hearts: 4 possible speed checks from the December review.**
  Review: Codebase. Full review 2026-12-04 (tag review-full-2026-12-04);
  each to be measured or decided before fixing. One line per finding:
  ledger row, severity, problem, where.
  - canasta-core-hearts-07 (LOW, measure) Hearts: caption text is
  rebuilt and laid out up to three times per frame during deal flights
  and turn-light ticks — src/hearts/heartsview.cpp:698
  - canasta-core-hearts-30 (LOW, measure) Canasta AI: chooseDiscard
  copies the whole hand per card (canDiscard -> handContains) and
  recomputes seen() twice per card; same hand copy in validateTake —
  src/canasta/canastaai.cpp:964
  - canasta-core-hearts-31 (LOW, measure) Canasta AI/engine: repeated
  work per turn: findPileTake runs in startTurn and again in Ai::draw;
  killingTheHand scores both sides before checking the off-by-default
  rule; closingOut/killingTheHand are recomputed per rank inside
  chooseMelds' loop — src/canasta/canastaengine.cpp:869
  - canasta-core-hearts-32 (LOW, measure) Canasta view paint:
  canMeldCards(selectedCards(), -1) runs full meld validation (hand
  copy, regroup, translated error string) on every paint —
  src/canasta/canastaengine.cpp:1567
  2026-12-05 triage, moved to planned: -07 and -32 (paint paths; --bench
  Canasta with a selection, perf during a Hearts deal). -30 and -31 are
  microseconds by arithmetic: not worth it.
  2026-12-07 (Fixes 10 run C): -07 and -32 dismissed (microseconds). -30
  and -31 were not planned (owner's).
  **Layman:** 4 possible speed checks from the December review.
  Kind: perf.
  Source: full-review-2026-12-04.

- 🚫 [GHUB-0362] **Canasta: 1 possible speed checks from the December review.**
  Review: Codebase. Full review 2026-12-04 (tag review-full-2026-12-04);
  each to be measured or decided before fixing. One line per finding:
  ledger row, severity, problem, where.
  - canasta-view-07 (LOW, measure) meldCardCentre rebuilds meld order
  and row width for every meld card per paint and per mouse move —
  src/canasta/canastaview.cpp:1707
  2026-12-05 triage, moved to planned: measure first: --bench on a
  late-hand Canasta table, before and after.
  2026-12-07 (Fixes 10 run C): dismissed on the numbers: microseconds
  per call.
  **Layman:** 1 possible speed checks from the December review.
  Kind: perf.
  Source: full-review-2026-12-04.

- ✅ [GHUB-0363] **Ruin Runner and Hold the Line: 1 possible memory and CPU checks from the December review.**
  Review: Codebase. Full review 2026-12-04 (tag review-full-2026-12-04);
  each to be measured or decided before fixing. One line per finding:
  ledger row, severity, problem, where.
  - runners-holdline-32 (LOW, measure) Static haze cache in Lanes can
  reach about 120 MB for the life of the program —
  src/runner/laneart.h:34
  2026-12-05 triage, moved to planned: measure first with valgrind
  massif (heaptrack is not installed): peak heap over a 3-minute Lanes
  run.
  2026-12-07 (Fixes 10 run C): f1c7123: Lanes haze cache 119 MB -> 28.7
  MB after a 3-minute 4K run; red then green in laneHazeLetGoOutOfSight.
  **Layman:** 1 possible memory and CPU checks from the December review.
  Kind: optimize.
  Source: full-review-2026-12-04.

- 🚫 [GHUB-0364] **Score book: 1 possible speed checks from the December review.**
  Review: Codebase. Full review 2026-12-04 (tag review-full-2026-12-04);
  each to be measured or decided before fixing. One line per finding:
  ledger row, severity, problem, where.
  - scorepad-17 (LOW, measure) Each watcher rebuilds and re-stores the
  whole book on every remote update — scorepad/index.html:319
  2026-12-07: moved to planned at the owner's request to plan what can be
  built now; needs no decision. Measure first; fix only what the numbers show.
  2026-12-07 (Fixes 10 run C): dismissed on the numbers: 1.9 ms per
  update with 50 filed games.
  **Layman:** 1 possible speed checks from the December review.
  Kind: perf.
  Source: full-review-2026-12-04.

- ✅ [GHUB-0175] **DraughtsBoard copies a heap allocation per search node where Reversi copies a std::array.**
  Split out of GHUB-0160, whose other entries are all closed. It is the one
  that is not a defect: nothing is wrong on screen, and no measurement says
  the search is slow.

  m_cells is a std::vector<Piece> of a FIXED 64, so every copied search node
  is a heap allocation. Reversi's Board is a std::array and copies free,
  which the Reversi item calls out as the reason its search can copy per
  node at all.

  Considered rather than planned because there is no evidence it matters.
  --bench times painting, not the draughts search, so the honest first step
  is a measurement rather than a change.

  Not a one-line swap either. cells() returns the vector by reference and
  restore() takes one, and the self-test deliberately passes a 32-element
  vector to prove a wrong size is refused -- an array signature turns that
  check into a compile error and the untrusted-input surface stops being
  tested for length at all. So restore() keeps its vector parameter
  whatever happens to the storage.
  Full review 2026-12-04 found more under this item: boards-29
  (DraughtsBoard heap copy also happens per jump step in collectJumps
  and per child in negamax), filed inside GHUB-0346. Work them together.
  2026-12-05 triage, moved to planned: measure first with boards-26/29:
  draughts Hard timing and a massif allocation count; the 32-square size
  check must stay.
  2026-12-07 (Fixes 10 run B): 2c45d01 (boards-29): Draughts heap
  allocations 25.7 M -> 3.4 M per Hard game.
  **Layman:** The draughts computer may be doing avoidable work while it thinks. Nobody has measured whether it is slow enough to notice.
  Kind: perf.
  Source: in-session-2026-09-03, split out of GHUB-0160.

- ✅ [GHUB-0057] **A game you have opened is never freed, which is fine at fourteen and worth watching at thirty.**
  Games are built on first open and live for the session by design -- the lazy
  construction is deliberate and good, and `hubwindow.cpp` contains no `delete`,
  no `deleteLater` and no `removeWidget`. Nothing is ever taken back down.

  Measured rather than feared. The tile grid holds 55.6 MB resident; opening
  Canasta -- the heaviest game here by a distance, 2265 lines of view over a
  108-card two-pack table -- takes it to 57.6 MB. Chess measured no increase at
  all. So the worst case today is a couple of megabytes per game against a Qt
  baseline of fifty-five, and a player who opens all fourteen is still nowhere
  near a number anyone would notice. **This item is filed as a thing to know, not
  a thing to fix.**

  Two reasons it is worth a bullet anyway. It is the mechanism behind GHUB-0046:
  the reason a Pinball table can keep simulating while you play Chess is that the
  Pinball view is still there, fully alive, holding a running timer. Fixing the
  timers is the fix; this is why the timers can run at all.

  And the curve is the part to watch rather than the current number. Nine more
  games are already queued in the sections above, and Bridge has just joined them.
  Thirty games at Canasta's weight is a different conversation from fourteen. The
  honest trigger to revisit is a measurement, not a feeling: if the roadmap's game
  count doubles, take this reading again before deciding whether an idle game
  should be torn down and rebuilt from its saved state -- which the save/restore
  machinery already makes possible, since every game that keeps anything worth
  keeping can already serialise itself and come back.
  2026-12-07 (Fixes 10 run C): measured at 4K: all 21 games opened hold
  589 MB; the two Ruin Runners about 310 MB of it. Recommended: let go
  of the runners' art on leaving them; owner to say.
  2026-12-07: owner decided: free the Ruin Runner and Lanes art on
  leaving those games. Build it.
  2026-12-07 (Fixes 10 run D): 10ef307: leaving either runner frees its
  art; all 21 games opened at 4K 581 MB -> 270 MB; red then green, same
  picture on return.
  **Layman:** Every game you try stays in memory for the rest of the session, even if you never go back to it.
  Kind: investigate.
  Source: in-session-2026-08-20.

### Fixes 11 — code that is hard to maintain

- ✅ [GHUB-0365] **Puzzle and arcade games: Twisty: playTurn comment says every player turn goes through it; only tests call it.**
  Review: Debt. Severity HIGH. Full review 2026-12-04, ledger row
  puzzles-arcade-24.
  Where: src/twisty/twistyview.h:42.
  Fix: Say playTurn is the test entry and player turns enter at
  queueTurn.
  Test: no red run: comment only.
  Shipped 2026-12-08 in 47ec155 (comment only; no red run possible).
  **Layman:** Twisty: playTurn comment says every player turn goes through it; only tests call it.
  Kind: refactor.
  Source: full-review-2026-12-04.

- ✅ [GHUB-0366] **Puzzle and arcade games: Comment says the Minesweeper cursor is deliberately not saved; it is saved from blob version 2.**
  Review: Debt. Severity HIGH. Full review 2026-12-04, ledger row
  puzzles-arcade-25.
  Where: src/minesweeper/minesweeperview.h:76.
  Fix: Rewrite the member comment. Same false comment in
  chess/reversi/draughts headers: fix all four in one commit.
  Test: no red run: comment only.
  Shipped 2026-12-08 in 47ec155 (comments in Minesweeper, Chess,
  Reversi, Draughts); also closes boards-09.
  **Layman:** Comment says the Minesweeper cursor is deliberately not saved; it is saved from blob version 2.
  Kind: refactor.
  Source: full-review-2026-12-04.

- ✅ [GHUB-0367] **Board games: 7 tidy-ups from the December review.**
  Review: Debt. Full review 2026-12-04 (tag review-full-2026-12-04). One
  line per finding: ledger row, severity, problem, where.
  - boards-09 (MEDIUM) Comments say the keyboard cursor is "Deliberately
  not saved" but every board saves it — src/chess/chessview.h:149
  - boards-10 (MEDIUM) Misleading names in the chess evaluator: nonPawn
  is not non-pawn material, edgeDistance measures distance from the
  centre — src/chess/chessai.cpp:333
  - boards-11 (MEDIUM) Chess draw conditions are written twice (result
  and drawReason); a new rule would be reported as "fifty moves" —
  src/chess/chessboard.cpp:664
  - boards-12 (MEDIUM) Castling rook squares are written in three or
  four places (core table, apply, clearRookRight, view launchMove) —
  src/chess/chessboard.cpp:402
  - boards-16 (MEDIUM) Stored enum values (Reversi Difficulty, Chess
  Level) are keys in saves and scores with no warning on the enum —
  src/reversi/ai.h:7
  - boards-14 (LOW) Dead or never-varying code: ChessSearch::nodes(), a
  doubled include, choosePromotion always returns true —
  src/chess/chessai.cpp:144
  - boards-15 (LOW) Comments that are wrong, or say how the code used to
  be (Chess, Reversi, Draughts) — src/chess/chessai.cpp:117
  Shipped 2026-12-08 in 371dfa8: boards-10, -11, -12, -14, -15, -16.
  boards-14's nodes() part dismissed: rootScores reads it.
  **Layman:** 7 tidy-ups from the December review.
  Kind: refactor.
  Source: full-review-2026-12-04.

- ✅ [GHUB-0368] **Canasta and Hearts: 10 tidy-ups from the December review.**
  Review: Debt / Codebase. Full review 2026-12-04 (tag
  review-full-2026-12-04). One line per finding: ledger row, severity,
  problem, where.
  - canasta-core-hearts-09 (MEDIUM) Hearts: the 'why was this card
  refused' logic is re-derived by hand in the view (with its own
  two-of-clubs) instead of coming from the engine, so a rule change
  gives the wrong reason — src/hearts/heartsview.cpp:954
  - canasta-core-hearts-19 (MEDIUM) Canasta AI: header and code comments
  say 'eight of every rank' and 'unseen is 8 less what seenSoFar found',
  but the code uses 4 x decks; a new caller following the header brings
  back the GHUB-0149 negative-count bug — src/canasta/canastaai.h:148
  - canasta-core-hearts-21 (MEDIUM) Canasta: adding a Rules field means
  editing several hand-kept lists (struct, rulesInForce, save tail, load
  tail, kTail, view settings and dialog, selftest) with nothing at the
  struct saying so; fields have been left out of saves before —
  src/canasta/canastaengine.h:36
  - canasta-core-hearts-08 (LOW) Hearts: wrong or misplaced comments
  (ducking branch labelled 'Playing last', 'the next play clears it',
  'No Qt' while QDataStream is included, history above nextHand, step()
  described as a loop) — src/hearts/heartsengine.cpp:382
  - canasta-core-hearts-10 (LOW) Hearts: duplicated hand-kept numbers:
  the AI's 'danger' ranking is written twice with different scales; the
  trick's 0.9 card scale is in two places; literal 13/26 beside
  kCardsPerHand — src/hearts/heartsengine.cpp:328
  - canasta-core-hearts-11 (LOW) Hearts: the status line (refresh) and
  captionText() each map the phase to a sentence with drifted wording
  ('(%2 chosen)' vs '— %2 chosen.') — src/hearts/heartsview.cpp:568
  - canasta-core-hearts-12 (LOW) Hearts: HeartsEngine::hasSuit has no
  caller — src/hearts/heartsengine.cpp:149
  - canasta-core-hearts-20 (LOW) Canasta AI: 'how many of this rank are
  still unseen' is computed in two places (4*decks - seen), and the
  freeze threshold of five pile cards is a bare literal in three —
  src/canasta/canastaai.cpp:1059
  - canasta-core-hearts-22 (LOW) Canasta AI: the 'hold back for the
  pile' comments say Expert only, but the code applies to Hard as well —
  src/canasta/canastaai.h:261
  - canasta-core-hearts-24 (LOW) Canasta: several misplaced or stale
  comments (Ai class comment sits above discardRisk; keepsADiscard
  paragraph above laysFourBlackThrees; wantsToFreeze comment block
  repeated; 'Engine::playAndDiscard' does not exist; '108' ceiling vs
  plausiblePack; setRules header says next newGame but nextHand applies
  pending rules; findPileTake empty-out ambiguity; why spare<2
  unexplained; history in nextHand/readCard comments) —
  src/canasta/canastaengine.h:249
  Shipped 2026-12-08 in 0225219: all 10 findings; canasta-core-hearts-09
  red then green in selftest (HeartsEngine::refusalFor).
  **Layman:** 10 tidy-ups from the December review.
  Kind: refactor.
  Source: full-review-2026-12-04.

- ✅ [GHUB-0369] **Canasta: 12 tidy-ups from the December review (part 1 of 2).**
  Review: Codebase. Full review 2026-12-04 (tag review-full-2026-12-04).
  One line per finding: ledger row, severity, problem, where.
  - canasta-view-09 (MEDIUM) The 'settle the table' reset is copied
  three times (four with continueAfterHand) and has drifted; Ctrl+N
  mid-drag keeps the drag, continueAfterHand keeps the selection —
  src/canasta/canastaview.cpp:959
  - canasta-view-11 (MEDIUM) Five-line 'toolbar Space/Return shortcuts'
  comment is pasted into four functions and is stale (GHUB-0168 moved
  the keys) — src/canasta/canastaview.cpp:2005
  - canasta-view-12 (MEDIUM) The CANASTA! flourish check is duplicated
  in aiHalfTurn and refresh — src/canasta/canastaview.cpp:2186
  - canasta-view-14 (MEDIUM) The allowed target scores are listed by
  hand in loadTarget, buildActions and the Help text —
  src/canasta/canastaview.cpp:215
  - canasta-view-16 (MEDIUM) Comments claim 'unlike every other house
  flag' and 'the one house default that differs' but many House defaults
  differ from Classic — src/canasta/canastaview.cpp:303
  - canasta-view-19 (MEDIUM) Blob-version comment states a rule that is
  no longer true and tells the history instead of the rule —
  src/canasta/canastaview.cpp:42
  - canasta-view-17 (LOW) Settings-key warning for 'closedCanasta' sits
  in the dialog, not where the key is read and written —
  src/canasta/canastaview.cpp:506
  - canasta-view-18 (LOW) Header comment about saving sits on
  advanceForShot instead of saveState/restoreState —
  src/canasta/canastaview.h:41
  - canasta-view-20 (LOW) kAiPause has two stacked comments, the second
  carrying the old 0.42 value — src/canasta/canastaview.cpp:62
  - canasta-view-21 (LOW) Comment says a draw is 'not the sound of
  losing' but the code plays kLose for a draw —
  src/canasta/canastaview.cpp:1279
  - canasta-view-22 (LOW) tick() holds the end-of-hand block (sound,
  high score, 'caught a minus') five levels deep —
  src/canasta/canastaview.cpp:1275
  - canasta-view-24 (LOW) Highest AI level is the bare number 3 at the
  restore clamp and the settings load — src/canasta/canastaview.cpp:1120
  Shipped 2026-12-08 in 70af98a; canasta-view-09 red then green in
  uitest. canasta-view-14 in part: the Help prose still names the
  targets by hand; that remainder is in a follow-up item.
  **Layman:** 12 tidy-ups from the December review (part 1 of 2).
  Kind: refactor.
  Source: full-review-2026-12-04.

- ✅ [GHUB-0370] **Mahjong: 12 tidy-ups from the December review (part 1 of 2).**
  Review: Debt. Full review 2026-12-04 (tag review-full-2026-12-04). One
  line per finding: ledger row, severity, problem, where.
  - mahjong-18 (MEDIUM) pressAt's won-game branch never runs, because
  both callers handle a won game first — src/mahjong/mahjongview.cpp:250
  - mahjong-19 (MEDIUM) Tile depth ratio 0.11 is written in the header
  and twice in tileWidth with no link — src/mahjong/mahjongview.h:80
  - mahjong-25 (MEDIUM) planFor counts a chow as three copies of its
  lowest tile, but names the list `all` —
  src/mahjong/mahjongplayer.cpp:113
  - mahjong-26 (MEDIUM) The "try each pair, split the rest into sets"
  loop is written four times, and complete() and bestWin keep twin lists
  of shapes — src/mahjong/mahjongrules.cpp:436
  - mahjong-27 (MEDIUM) Pair-is-honour-value test written four times;
  Riichi minipoints recomputes what Facts::pairScores holds —
  src/mahjong/mahjongriichi.cpp:301
  - mahjong-30 (MEDIUM) Comment on isHonour describes
  isHonour||isTerminal — src/mahjong/mahjongrules.h:336
  - mahjong-32 (MEDIUM) Name plate height formula repeated three times
  in the table view — src/mahjong/mahjongtableview.cpp:1390
  - mahjong-33 (MEDIUM) Button font and label are sized one way in
  layOutButtons and drawn another way in paintButtons —
  src/mahjong/mahjongtableview.cpp:1489
  - mahjong-34 (MEDIUM) Panel smallest-line height 22/14 is copied in
  paintEndOfHand and paintPanelLines —
  src/mahjong/mahjongtableview.cpp:2111
  - mahjong-20 (LOW) paintTileFace parameter names differ between header
  and definition; header comment says `face` is the rectangle —
  src/mahjong/mahjongart.cpp:251
  - mahjong-21 (LOW) Suit-ink constants are also used by dragons,
  flowers, seasons and wind arrows, so recolouring a suit recolours them
  — src/mahjong/mahjongart.h:16
  - mahjong-22 (LOW) take(…, false) also silences the take and win
  sounds, not just the fade — src/mahjong/mahjongview.cpp:279
  Shipped 2026-12-08 in 29a8ed6: all 12 findings. mahjong-33 makes claim
  buttons measure in the drawn font (CHANGELOG Changed); uitest guard
  added.
  **Layman:** 12 tidy-ups from the December review (part 1 of 2).
  Kind: refactor.
  Source: full-review-2026-12-04.

- ✅ [GHUB-0371] **Puzzle and arcade games: 12 tidy-ups from the December review (part 1 of 2).**
  Review: Debt. Full review 2026-12-04 (tag review-full-2026-12-04). One
  line per finding: ledger row, severity, problem, where.
  - puzzles-arcade-26 (MEDIUM) Twisty starting pitch is written in three
  places and the constructor never sets it — src/twisty/twistyview.h:125
  - puzzles-arcade-27 (MEDIUM) kShapeCount and paintIndex default are
  kept by hand against the Shape enum — src/twisty/twistypuzzle.h:53
  - puzzles-arcade-28 (MEDIUM) twistyart.cpp sizes kPaints and kPaths by
  the literal 12, tied to the Mark enum by nothing —
  src/twisty/twistyart.cpp:25
  - puzzles-arcade-36 (MEDIUM) Minefield::restore comment says it
  refuses a finished board; it accepts a fully dug one as Won —
  src/minesweeper/minefield.h:56
  - puzzles-arcade-37 (MEDIUM) Twenty48Board::kMaxTile comment opens
  with the superseded 2^20 cap; the code is 2^17 —
  src/twenty48/twenty48board.h:20
  - puzzles-arcade-39 (MEDIUM) Pinball struct defaults (Bumper, Flipper,
  Wall) are never used; buildTable passes every field by position —
  src/pinball/pinballtable.h:42
  - puzzles-arcade-40 (MEDIUM) Pinball magic numbers: lane centre 369,
  outer wall 386, dome centre x 200 in table and view —
  src/pinball/pinballtable.cpp:17
  - puzzles-arcade-41 (MEDIUM) Pause/suspend game clock is written three
  times (Minesweeper, Sudoku, Twisty) and has drifted —
  src/minesweeper/minesweeperview.cpp:91
  - puzzles-arcade-42 (MEDIUM) Sudoku Restart resets by hand what
  newGame() resets — src/sudoku/sudokuview.cpp:130
  - puzzles-arcade-29 (LOW) Twisty palette() and paintMark() have no
  callers and Paint::name is never read — src/twisty/twistyart.cpp:261
  - puzzles-arcade-30 (LOW) Comment claims "P pauses in every game that
  pauses"; Snake pauses on Space — src/twisty/twistyview.cpp:119
  - puzzles-arcade-31 (LOW) Twisty Anim::durationMs default 260
  disagrees with kTurnMs 280 — src/twisty/twistyview.h:69
  Shipped 2026-12-08 in cb2be94, except puzzles-arcade-41 (shared
  GameClock), moved to its own item.
  **Layman:** 12 tidy-ups from the December review (part 1 of 2).
  Kind: refactor.
  Source: full-review-2026-12-04.

- ✅ [GHUB-0372] **Ruin Runner and Hold the Line: 12 tidy-ups from the December review.**
  Review: Debt. Full review 2026-12-04 (tag review-full-2026-12-04). One
  line per finding: ledger row, severity, problem, where.
  - runners-holdline-37 (MEDIUM) Runner, Lanes and Hold the Line each
  keep a hand copy of the arcade chrome (score table, panels, key
  handling, effects, status) and the copies have drifted —
  src/runner/runnerview.cpp:187
  - runners-holdline-38 (LOW) Runner view keeps its own copy of "over an
  open pit" that ignores kForgive — src/runner/runnerview.cpp:727
  - runners-holdline-39 (LOW) Stride lengths 16.0 (side-on) and 0.9
  (Lanes) are written two and three times, so dust and drawn feet can
  drift apart — src/runner/runnerview.cpp:298
  - runners-holdline-40 (LOW) Bands::paint and Biomes::split are two
  copies of "spread work over the cores"; bands.h does not warn that
  Bands::paint must not be called from a global-pool task —
  src/runner/bands.cpp:25
  - runners-holdline-41 (LOW) Palette constants (kOutline, kGold, kRoot,
  kStone, kWall) and outlinedLine are copied in runnerart, runnerview
  and laneview — src/runner/runnerart.cpp:23
  - runners-holdline-42 (LOW) The same hash mixer is written five times
  with different offsets (tileHash x2, noise x2, mix32) —
  src/runner/runnerview.cpp:48
  - runners-holdline-43 (LOW) Seasonal Grade is built with ten
  positional values; reordering a field silently shifts every season —
  src/runner/biomes.cpp:43
  - runners-holdline-44 (LOW) Fixes for wrong or misplaced comments in
  the runner and Hold the Line files — src/runner/framepacer.h:15
  - runners-holdline-45 (LOW) Unstated numeric ties and invariants a
  stranger would break — src/runner/runnercourse.cpp:198
  - runners-holdline-46 (LOW) Confusing names: seasons (struct, value,
  function and drawing lambda in paintEvent), course (masonry row),
  Frame (viewport), unit() (random fraction), m_followScreen, local
  depth — src/runner/laneview.cpp:656
  - runners-holdline-47 (LOW) Help texts type "five", "three hearts" and
  "five best" where the code has kCoinPoints, kHearts and kTableSize —
  src/runner/laneview.cpp:1731
  - runners-holdline-48 (LOW) Hold the Line row-to-species bands are
  written in four places — src/holdline/holdlineview.cpp:31
  2026-12-08: shipped in 3020e97 and 653e3dc. 38-48 fixed; 47 red then
  green in uitest. 37 partly: identical parts shared, the rest filed as
  its own item.
  **Layman:** 12 tidy-ups from the December review.
  Kind: refactor.
  Source: full-review-2026-12-04.

- ✅ [GHUB-0373] **Score book: 6 tidy-ups from the December review.**
  Review: Debt. Full review 2026-12-04 (tag review-full-2026-12-04). One
  line per finding: ledger row, severity, problem, where.
  - scorepad-20 (MEDIUM) The fields of one hand are written out in five
  places, two of them inside sanitise, with nothing linking them —
  scorepad/index.html:276
  - scorepad-23 (MEDIUM) The service worker's comment says the scores
  never leave the phone, which has been false since sharing —
  scorepad/sw.js:51
  - scorepad-24 (LOW) firebase-config.js tells you to paste over a
  `null` that is not there, and does not say to bump CACHE —
  scorepad/firebase-config.js:5
  - scorepad-25 (LOW) Many comments explain what used to go wrong
  instead of the rule now in force — scorepad/index.html:352
  - scorepad-26 (LOW) A leftover '* 1' in the total's font size looks
  like a scaling hook that does nothing — scorepad/index.html:90
  - scorepad-27 (LOW) The Players record works out hands played and best
  score per person and never shows them — scorepad/index.html:447
  Shipped 2026-12-08 in 7062e2b: scorepad-20, -23..-27; sw.js CACHE v7
  to v8. scorepad-check and the sanitise test pass. scorepad-25 may have
  missed some history comments (follow-up item).
  **Layman:** 6 tidy-ups from the December review.
  Kind: refactor.
  Source: full-review-2026-12-04.

- ✅ [GHUB-0374] **Solitaire games: 12 tidy-ups from the December review (part 1 of 2).**
  Review: Debt. Full review 2026-12-04 (tag review-full-2026-12-04). One
  line per finding: ledger row, severity, problem, where.
  - solitaire-16 (MEDIUM) Klondike card size budgets the gap and aspect
  with typed literals (0.14, 1.4) instead of kGapRatio and
  CardArt::kAspect — src/klondike/klondikeview.cpp:320
  - solitaire-17 (MEDIUM) Pyramid width budget uses 0.62 per step while
  the painter uses 0.56 (and stopPos a third copy); cancelling 1.6 pair
  — src/pyramid/pyramidview.cpp:285
  - solitaire-18 (MEDIUM) Spider fan step 0.26 typed at seven sites plus
  the 2.85 height budget — src/spider/spiderview.cpp:302-314
  - solitaire-20 (MEDIUM) Pyramid dimming copies the card corner radius
  (0.075) with no 2 px floor; cardart.cpp and theme.cpp hold the other
  copies — src/pyramid/pyramidview.cpp:607
  - solitaire-21 (MEDIUM) "This card draws pips" is written three times
  in cardart.cpp; and the shadow depth formula three times —
  src/cards/cardart.cpp:118-119
  - solitaire-22 (MEDIUM) Flight timer and its 16 ms / 0.016 pair, win
  dialog and held-run drop are hand-copied across the four solitaires
  (and four more views) — src/klondike/klondikeview.cpp:923-925
  - solitaire-23 (MEDIUM) KlondikeView::checkWin re-derives "won" with a
  literal 52 instead of m_table.won() —
  src/klondike/klondikeview.cpp:479-483
  - solitaire-24 (MEDIUM) Spider restoreState hand-copies suit-count and
  completed-run checks that SpiderTable::restore owns —
  src/spider/spiderview.cpp:247-249
  - solitaire-07 (LOW) cardart.cpp comments describe code that is not
  there: faces never cached, pip columns 0.28/0.72, "below paintBack" —
  src/cards/cardart.cpp:511-517
  - solitaire-19 (LOW) Klondike typed literals that mirror constants:
  drag fan 0.28 (kFaceUpStep) and draw-3 stagger 0.08 (kStagger) —
  src/klondike/klondikeview.cpp:607
  - solitaire-25 (LOW) Pyramid: turning a slot number into (row, place)
  is done three times with different loops —
  src/pyramid/pyramidview.cpp:334-337
  - solitaire-26 (LOW) Bare counts instead of named constants
  (foundations 4, columns 7, last column 6, pack 52, FreeCell cells 4)
  and a colour typed twice — src/klondike/klondikeview.cpp
  Shipped 2026-12-08 in 29720a6: solitaire-07, -16, -18, -19, -21,
  -23..-26; -17, -20, -22 in part. Leftovers in the follow-up items
  filed the same day.
  **Layman:** 12 tidy-ups from the December review (part 1 of 2).
  Kind: refactor.
  Source: full-review-2026-12-04.

- ✅ [GHUB-0375] **Canasta: 2 tidy-ups from the December review (part 2 of 2).**
  Review: Codebase. Full review 2026-12-04 (tag review-full-2026-12-04).
  One line per finding: ledger row, severity, problem, where.
  - canasta-view-25 (LOW) The silver-ring colour, width and radius are
  written twice (paintMelds and the stack ring) —
  src/canasta/canastaview.cpp:2832
  - canasta-view-26 (LOW) Black-three meld badge always says '3 spade'
  with no comment, even for club threes —
  src/canasta/canastaview.cpp:2784
  Shipped 2026-12-08 in 95ab6dd.
  **Layman:** 2 tidy-ups from the December review (part 2 of 2).
  Kind: refactor.
  Source: full-review-2026-12-04.

- ✅ [GHUB-0376] **Docs: 2 tidy-ups from the December review.**
  Review: Document. Full review 2026-12-04 (tag review-full-2026-12-04).
  One line per finding: ledger row, severity, problem, where.
  - docs-25 (LOW) Two ctest output files are tracked at
  Testing/Temporary/ and nothing ignores them —
  Testing/Temporary/CTestCostData.txt
  - docs-27 (LOW) The .gitignore change that keeps docs/reviews/local/
  out of git is uncommitted — .gitignore
  2026-12-08: shipped in c32a08d (docs-25: Testing/ untracked and
  ignored). docs-27 dismissed: docs/reviews/local/ was already ignored
  since bec3a65.
  **Layman:** 2 tidy-ups from the December review.
  Kind: refactor.
  Source: full-review-2026-12-04.

- ✅ [GHUB-0377] **Hub: 5 tidy-ups from the December review.**
  Review: Debt. Full review 2026-12-04 (tag review-full-2026-12-04). One
  line per finding: ledger row, severity, problem, where.
  - hub-18 (LOW) Font growth by pointSizeF()+n at six hub sites (and
  Hearts) breaks under a pixel-sized font; the shared growByPoints
  exists for exactly this — src/hubwindow.cpp:150
  - hub-19 (LOW) The "large play grows a dialog by 3 points" opening is
  copied into four dialogs whose sizes have drifted —
  src/donatedialog.cpp:33
  - hub-20 (LOW) Wrong or misplaced comments and hand-written counts
  that no longer match the code — src/gameview.h:120
  - hub-21 (LOW) The "is this the open page" test is written out four
  times in the hub — src/hubwindow.cpp:1385
  - hub-24 (LOW) Unused include and empty namespace in donatedialog.cpp
  — src/donatedialog.cpp:17
  2026-12-08: shipped in e590546. hub-18 red then green in uitest;
  hub-19 shares growForLargePlay() in src/legiblefont.h with
  update-build-19.
  **Layman:** 5 tidy-ups from the December review.
  Kind: refactor.
  Source: full-review-2026-12-04.

- ✅ [GHUB-0378] **Mahjong: 3 tidy-ups from the December review (part 2 of 2).**
  Review: Debt. Full review 2026-12-04 (tag review-full-2026-12-04). One
  line per finding: ledger row, severity, problem, where.
  - mahjong-28 (LOW) Small helpers duplicated: numbered(), without(),
  and "first go-round" test — src/mahjong/mahjongtable.cpp:15
  - mahjong-31 (LOW) AI plan comments and Hong Kong-only numbers,
  Fan-order dependence, and unexplained special cases lack notes —
  src/mahjong/mahjongplayer.cpp:95
  - mahjong-35 (LOW) Smaller table-view tidy-ups: riichi-slot counts
  disagree, stick counting differs, help text omits Enter/Space between
  hands, rules-list loop copied, 9 blanks in rulesText, unexplained
  numbers, stale comments, confusing names —
  src/mahjong/mahjongtableview.cpp:1628
  Shipped 2026-12-08 in 4d885fa: mahjong-28, -31; -35 in part (remainder
  in a follow-up item); its riichi-slot point dismissed, already fixed
  by kSidewaysSlots.
  **Layman:** 3 tidy-ups from the December review (part 2 of 2).
  Kind: refactor.
  Source: full-review-2026-12-04.

- ✅ [GHUB-0379] **Puzzle and arcade games: 8 tidy-ups from the December review (part 2 of 2).**
  Review: Debt. Full review 2026-12-04 (tag review-full-2026-12-04). One
  line per finding: ledger row, severity, problem, where.
  - puzzles-arcade-32 (LOW) Snake: bug history in comments around a
  one-line rule — src/snake/snakeboard.cpp:11
  - puzzles-arcade-33 (LOW) Twisty: undocumented -0.05 nudge pairs with
  bestCos>0 meaning clockwise; draw-order case with the eye inside the
  slab unexplained — src/twisty/twistyview.cpp:657
  - puzzles-arcade-45 (LOW) Misleading or history-laden comments in
  Pinball table — src/pinball/pinballtable.cpp:42
  - puzzles-arcade-46 (LOW) Pinball status hint omits Shift, which
  keyPressEvent and rulesText accept — src/pinball/pinballview.cpp:186
  - puzzles-arcade-47 (LOW) Minesweeper empty mouseReleaseEvent has no
  comment — src/minesweeper/minesweeperview.cpp:553
  - puzzles-arcade-48 (LOW) sudokugrid.h says "free of Qt" but includes
  QDataStream — src/sudoku/sudokugrid.h:11
  - puzzles-arcade-49 (LOW) Sudoku: digit ratio 0.52 and the frame
  margin +6 repeated; two comment blocks carry history or are incomplete
  — src/sudoku/sudokuview.cpp:369
  - puzzles-arcade-50 (LOW) Twenty48View comments are stale: "six games"
  count, owned-members list, garbled tile-colour comment —
  src/twenty48/twenty48view.h:81
  Shipped 2026-12-08 in 2a10bed, except puzzles-arcade-33 (Twisty nudge
  and draw-order comments), moved to its own item.
  **Layman:** 8 tidy-ups from the December review (part 2 of 2).
  Kind: refactor.
  Source: full-review-2026-12-04.

- ✅ [GHUB-0380] **Solitaire games: 3 tidy-ups from the December review (part 2 of 2).**
  Review: Debt. Full review 2026-12-04 (tag review-full-2026-12-04). One
  line per finding: ledger row, severity, problem, where.
  - solitaire-27 (LOW) Unexplained thresholds: pack number <= 7, 4096 px
  cache limit, 40 px medallion, FreeCell min(emptyColumns, 10), Pyramid
  stop row 1.9 — src/cards/cardcodec.cpp:37
  - solitaire-28 (LOW) Stale or wrong comments: Spider restore quotes a
  Klondike canLift line, history-narrating comments, Pyramid bound text,
  dangling undo note, FreeCell first clause —
  src/spider/spidertable.cpp:223-228
  - solitaire-29 (LOW) Spider mousePress relies on a deliberate
  fall-through to deal the stock while a run is held —
  src/spider/spiderview.cpp:557-594
  Shipped 2026-12-08 in 29720a6: solitaire-27, -28; -29 documented only,
  its restructure left in a follow-up item.
  **Layman:** 3 tidy-ups from the December review (part 2 of 2).
  Kind: refactor.
  Source: full-review-2026-12-04.

- ✅ [GHUB-0381] **Updater and build: 12 tidy-ups from the December review (part 1 of 2).**
  Review: Debt / Codebase. Full review 2026-12-04 (tag
  review-full-2026-12-04). One line per finding: ledger row, severity,
  problem, where.
  - update-build-15 (LOW) Two comments say a message gets a
  download-page button whenever the address is valid; the code adds it
  only for a GitHub page — src/update/updatedialog.h:28
  - update-build-16 (LOW) The NOLINT fence meant for the vendored
  TweetNaCl code also covers the project's own scalarIsCanonical —
  src/update/ed25519.cpp:451
  - update-build-17 (LOW) Three deliberate safety choices in the updater
  carry no reason, so a tidy-up could undo them —
  src/update/updatelogic.cpp:73
  - update-build-18 (LOW) The parameter named `automatic` in runCheck
  and onReleases hides the member function automatic(), which means
  something different — src/update/updater.cpp:211
  - update-build-19 (LOW) The large-play rule 'grow a dialog's font by 3
  points' is written out in five places — src/update/updatedialog.cpp:25
  - update-build-25 (LOW) wintest-build.ps1's header is stale: it claims
  to run ci.yml's commands VERBATIM and names an action and batch file
  the runner no longer uses — scripts/wintest-build.ps1:4
  - update-build-26 (LOW) The Visual Studio lookup is written twice and
  the copies have drifted (different vswhere flags and batch file) —
  scripts/wintest-build.ps1:38
  - update-build-28 (LOW) local-ci.sh says it runs steps 'flag for flag'
  as GitHub does, but adds pipefail that CI's default shell does not use
  — scripts/local-ci.sh:317
  - update-build-29 (LOW) local-ci.sh's rule table names two rule kinds
  but uses a third that nothing implements, and one check compares a
  rule kind with a step name — scripts/local-ci.sh:84
  - update-build-30 (LOW) STEPS_RUN counts records parsed, not steps run
  — scripts/local-ci.sh:109
  - update-build-34 (LOW) ci.yml's header comments are stale: 'Fourteen
  games' and 'two test binaries', and the docs-only list is said to be
  written twice when a third copy lives in .ants/gate.conf —
  .github/workflows/ci.yml:4
  - update-build-35 (LOW) CMakeLists.txt comments describe the build as
  it used to be and quote words that are not in the file they cite —
  CMakeLists.txt:16
  2026-12-08: shipped in e590546 and 0420537. update-build-29 now
  refuses any rule kind on a run step rather than dropping the check.
  update-build-25 and 26 checked by reading only; wintest-ci.sh will run
  them.
  **Layman:** 12 tidy-ups from the December review (part 1 of 2).
  Kind: refactor.
  Source: full-review-2026-12-04.

- ✅ [GHUB-0382] **Updater and build: 6 tidy-ups from the December review (part 2 of 2).**
  Review: Debt. Full review 2026-12-04 (tag review-full-2026-12-04). One
  line per finding: ledger row, severity, problem, where.
  - update-build-44 (LOW) legibility-check.py's comments contradict the
  list they head, keep counts that drift, carry history, and leave a
  binding trick unexplained — scripts/legibility-check.py:167
  - update-build-47 (LOW) translatable-check's scan() repeats the
  'record token, clear the tr() join flag' pair by hand and buries a
  deep qualified-name loop — scripts/translatable-check.py:207
  - update-build-48 (LOW) translatable-check doubles backslashes in raw
  strings with no comment saying why — scripts/translatable-check.py:277
  - update-build-49 (LOW) install-qt.py's append() reads as changing a
  variable but writes to the file the variable names, and fails with
  KeyError if only GITHUB_ENV is set — scripts/install-qt.py:63
  - update-build-51 (LOW) make_wordmark uses names that collide with SVG
  commands and numbers with no stated reason — tools/make_wordmark.py:29
  - update-build-52 (LOW) make_sounds' envelope takes attack and release
  as fractions of the effect's length, not seconds, and the seed is
  written twice with only the second used — tools/make_sounds.py:24
  2026-12-08: shipped in 3e1f740. update-build-49 red then green in the
  new ctest case install_qt (KeyError: 'GITHUB_PATH'). Regenerated WAVs
  and wordmark SVG byte-identical.
  **Layman:** 6 tidy-ups from the December review (part 2 of 2).
  Kind: refactor.
  Source: full-review-2026-12-04.

- 🚫 [GHUB-0383] **Board games: 1 possible tidy-ups from the December review.**
  Review: Debt. Full review 2026-12-04 (tag review-full-2026-12-04);
  each to be measured or decided before fixing. One line per finding:
  ledger row, severity, problem, where.
  - boards-13 (MEDIUM) Engine-thread scaffolding is copied in Chess,
  Reversi and Draughts (generation, abandon, stale-timer guard) —
  src/chess/chessview.cpp:442
  2026-12-07: moved to planned at the owner's request to plan what can be
  built now; needs no decision. Its precondition (boards-02, -03)
  shipped in b375793.
  Dismissed 2026-12-08 (boards-13): the engine-thread scaffolding is
  about 15 lines per view and differs in payload and stale-timer guard;
  a shared template helper would add more than it removes.
  **Layman:** 1 possible tidy-ups from the December review.
  Kind: refactor.
  Source: full-review-2026-12-04.

- ✅ [GHUB-0384] **Canasta: 4 possible tidy-ups from the December review.**
  Review: Codebase. Full review 2026-12-04 (tag review-full-2026-12-04);
  each to be measured or decided before fixing. One line per finding:
  ledger row, severity, problem, where.
  - canasta-view-08 (MEDIUM) House rules are kept in five
  hand-maintained lists (store, load, dialog widgets, restore-defaults,
  read-back) — src/canasta/canastaview.cpp:225
  - canasta-view-10 (MEDIUM)
  humanDraw/humanTakePile/humanMeld/humanDiscard repeat the same
  accept-a-move steps — src/canasta/canastaview.cpp:2005
  - canasta-view-15 (MEDIUM) Restore Defaults in the House dialog resets
  to Classic, not to the House defaults a fresh profile gets; nothing
  says which is meant — src/canasta/canastaview.cpp:577
  - canasta-view-23 (LOW) m_cursorIndex holds a card rank on the meld
  row but reads like a position — src/canasta/canastaview.h:360
  2026-12-07: owner accepted the recommendation. In scope: Restore
  Defaults resets to House defaults; m_cursorIndex renamed or commented.
  The five-list and humanX findings are left as is.
  Shipped 2026-12-08 in 147c57d: canasta-view-15 red then green in
  uitest (Restore Defaults gives the House set); canasta-view-23 by
  comment. -08 and -10 left, as the owner decided 2026-12-07.
  **Layman:** 4 possible tidy-ups from the December review.
  Kind: refactor.
  Source: full-review-2026-12-04.

- ✅ [GHUB-0385] **Mahjong: 3 possible tidy-ups from the December review.**
  Review: Debt. Full review 2026-12-04 (tag review-full-2026-12-04);
  each to be measured or decided before fixing. One line per finding:
  ledger row, severity, problem, where.
  - mahjong-24 (MEDIUM) Nine gates test is written three times and the
  Chinese Official copy differs on purpose without a note —
  src/mahjong/mahjongrules.cpp:245
  - mahjong-29 (MEDIUM) ChineseOfficialRules::score is 309 lines with a
  160-line block of shared counters —
  src/mahjong/mahjongofficial.cpp:478
  - mahjong-23 (LOW) pipRadius branches n<=3 and n<=5 both give 0.15 —
  src/mahjong/mahjongart.cpp:43
  2026-12-07: moved to planned at the owner's request to plan what can be
  built now; needs no decision.
  Shipped 2026-12-08 in 8dff333: mahjong-23, -24, -29.
  **Layman:** 3 possible tidy-ups from the December review.
  Kind: refactor.
  Source: full-review-2026-12-04.

- ✅ [GHUB-0386] **Puzzle and arcade games: 4 possible tidy-ups from the December review.**
  Review: Debt. Full review 2026-12-04 (tag review-full-2026-12-04);
  each to be measured or decided before fixing. One line per finding:
  ledger row, severity, problem, where.
  - puzzles-arcade-38 (MEDIUM) Pinball: comment says one collision
  routine; there are three, which copy the same steps and have drifted —
  src/pinball/pinballtable.h:23
  - puzzles-arcade-43 (MEDIUM) The end-of-game message box is hand-built
  in four views with drifted wording —
  src/minesweeper/minesweeperview.cpp:317
  - puzzles-arcade-34 (LOW) Twisty Puzzle::build is about 185 lines with
  four per-shape outputs only partly documented —
  src/twisty/twistypuzzle.cpp:108
  - puzzles-arcade-44 (LOW) Minesweeper refresh() also ends the game
  (win/loss, sound, best time, dialog) —
  src/minesweeper/minesweeperview.cpp:277
  2026-12-07: moved to planned at the owner's request to plan what can be
  built now; needs no decision.
  Shipped 2026-12-08 in f407843: puzzles-arcade-34, -43, -44 fixed; -38
  comment fixed, its collision-helper merge left to the owner (bumper
  feel).
  **Layman:** 4 possible tidy-ups from the December review.
  Kind: refactor.
  Source: full-review-2026-12-04.

- ✅ [GHUB-0387] **Canasta and Hearts: 1 possible tidy-ups from the December review.**
  Review: Debt. Full review 2026-12-04 (tag review-full-2026-12-04);
  each to be measured or decided before fixing. One line per finding:
  ledger row, severity, problem, where.
  - canasta-core-hearts-14 (LOW) Six views hand-copy the same 16 ms
  flight timer, and the copies have drifted (Hearts only stops the
  timer; Draughts and Chess also clear flights) —
  src/hearts/heartsview.cpp:898
  2026-12-07: moved to planned at the owner's request to plan what can be
  built now; needs no decision.
  Shipped 2026-12-08 in 322e790: one flight timer for six card views.
  Chess and Draughts keep their own on purpose: their timers clear more
  than flights.
  **Layman:** 1 possible tidy-ups from the December review.
  Kind: refactor.
  Source: full-review-2026-12-04.

- ✅ [GHUB-0388] **Hub: 2 possible tidy-ups from the December review.**
  Review: Debt. Full review 2026-12-04 (tag review-full-2026-12-04);
  each to be measured or decided before fixing. One line per finding:
  ledger row, severity, problem, where.
  - hub-22 (LOW) keepLargeGlyphs() sits in legiblefont.h though it is a
  speed setting unrelated to legibility — src/legiblefont.h:28-40
  - hub-23 (LOW) buildChrome is 300 lines and hubwindow.cpp mixes 600
  lines of tile artwork with window and save logic —
  src/hubwindow.cpp:1026
  2026-12-07: moved to planned at the owner's request to plan what can be
  built now; needs no decision.
  2026-12-08: shipped in 01a2624 (keepLargeGlyphs to src/glyphcache.h)
  and 73ff749 (tile art to src/hubtiles.cpp; buildChrome split in four).
  Hub shots at 1400x900 and 3840x2160, normal and legible,
  byte-identical.
  **Layman:** 2 possible tidy-ups from the December review.
  Kind: refactor.
  Source: full-review-2026-12-04.

- 🚫 [GHUB-0389] **Updater and build: 1 possible tidy-ups from the December review.**
  Review: Debt. Full review 2026-12-04 (tag review-full-2026-12-04);
  each to be measured or decided before fixing. One line per finding:
  ledger row, severity, problem, where.
  - update-build-33 (LOW) The CI package list is copied into four steps
  by hand — .github/workflows/ci.yml:191
  2026-12-07: owner accepted the recommendation. Left as is: low value,
  and a CI change is testable only by a push.
  **Layman:** 1 possible tidy-ups from the December review.
  Kind: refactor.
  Source: full-review-2026-12-04.

- ✅ [GHUB-0254] **The two Ruin Runner views share their score display, panels, hearts and particles.**
  LaneView (GHUB-0241) copied RunnerView's heartPath, paintPanel,
  paintOverlay's game-over table, burst() and the Particle and Popup
  structs, then changed a few of them (plaques behind the score, a
  second rim on the panel). Only the score table itself is shared, via
  RunnerView::recordScore. Move the common parts into one helper in
  src/runner/ and let both views call it. Check with a seeded --shot of
  each view before and after: the side-on view should come out
  pixel-identical unless its look is meant to change.
  Full review 2026-12-04 found more under this item: runners-holdline-37
  (Runner, Lanes and Hold the Line each keep a hand copy of the arcade
  chrome (score table, panels, key handling, effects, status) and the
  copies have drifted), filed inside GHUB-0372. Work them together.
  2026-12-08: shipped in 3020e97 (src/runner/runnerchrome.h shared by
  Runner, Lanes and Hold the Line; seeded shots identical before and
  after).
  **Layman:** Tidy-up: the two runner games draw their score boxes and end-of-run panel with copied code; share one copy so a fix reaches both.
  Kind: refactor.
  Source: self-review-2026-11-16.

- ✅ [GHUB-0408] **Twisty: the nudge and draw-order comments still mislead (puzzles-arcade-33).**
  Left over from GHUB-0379 when run A stopped. Full detail: the
  puzzles-arcade-33 row in the 2026-12-04 review's verify ledger.
  Shipped 2026-12-08 in 918d2ee (comments only).
  **Layman:** Two comments in Twisty Cube describe the code wrongly.
  Kind: review-fix.
  Source: review-full-2026-12-04 (split from GHUB-0371 and GHUB-0379, 2026-12-08).

- ✅ [GHUB-0409] **The game views each keep their own clock; share one (puzzles-arcade-41).**
  Left over from GHUB-0371. A cross-view refactor; the finding's
  remedy says to do it together with two clock bug fixes. Check
  whether those bugs are still open before starting. Detail: the
  puzzles-arcade-41 row in the 2026-12-04 review's verify ledger.
  Checked 2026-12-10: both clock bugs the row names are fixed (Sudoku
  223fc3e GHUB-0307, Minesweeper 7964528 GHUB-0309). Pure refactor now.
  5748ac5: one view-side GameClock (src/gameclock.*) for Minesweeper,
  Sudoku and Twisty Cube; Twisty's 100-hour cap kept via setCap; saves
  unchanged. uitest gameClockCounts and gameClockRestoreAndCap. Main
  session reran: selftest 1553/0, uitest 1644/0.
  **Layman:** Several games time a game their own way; one shared timer would be simpler to keep right.
  Kind: review-fix.
  Source: review-full-2026-12-04 (split from GHUB-0371 and GHUB-0379, 2026-12-08).

- ✅ [GHUB-0410] **Solitaires: finish the held-run drop helper, the Undo refresh and the stock fall-through (solitaire-22, -29).**
  Left over from 29720a6. solitaire-22: Klondike's held-run drop
  helper, and undo and put-back agreeing on refreshing the Undo
  action. solitaire-29: replace the documented fall-through into the
  stock test with a direct dealRow() call. Detail: those rows in the
  2026-12-04 review's verify ledger.
  9bd8307: Klondike's held-run drops share dropKeyHold(), which
  refreshes Undo; Spider's stock calls dealRow() directly.
  **Layman:** Three code tidy-ups left over in Klondike, Spider and FreeCell.
  Kind: review-fix.
  Source: review-full-2026-12-04 (split from GHUB-0374, 0380, 0386, 2026-12-08).

- ✅ [GHUB-0411] **Pyramid: let width-limited cards grow by about 8% (solitaire-17).**
  Owner's call. 29720a6 named the 0.56 step and removed the
  cancelling /1.6, but kept the 0.62 width budget. Dropping that
  slack makes cards about 8% larger when width limits them. Check
  with a shot at 3840x2160 and at the smallest window before deciding.
  Owner decided 2026-12-08: yes, bigger cards. Shots at 3840x2160 and
  the smallest window before and after; back it out if anything crowds.
  a51934a: width budget drops the 0.62 slack; uitest pins a
  width-limited row at 700x1400 (607 -> 668 px). Shots at 3840x2160 and
  the smallest window unchanged (both height-limited).
  **Layman:** Pyramid could draw its cards a little bigger on a narrow window.
  Kind: accessibility.
  Source: review-full-2026-12-04 (split from GHUB-0374, 0380, 0386, 2026-12-08).

- ✅ [GHUB-0412] **Pinball: merge the three collision routines into one (puzzles-arcade-38).**
  Owner's call. The routines differ in restitution (bumpers bounce
  at 1.5), so one helper risks changing the feel. The review itself
  says do it only after a play-test. f407843 fixed the misleading
  comment.
  Owner decided 2026-12-08: yes, merge; the owner play-tests afterwards.
  Keep each routine's restitution (bumpers 1.5) exactly, and pin it with
  a selftest before the merge.
  e1fea54 pins every routine's bounce in selftest
  pinballBounceRestitution (wall 0.62, dome 0.66, bumper 1.5, sling 0.7,
  flippers, gate 0.3); e5ccdca merges them into touch() and bounce(),
  all pins identical to 9 decimals. Owner play-test still due.
  **Layman:** A code tidy-up in Pinball that could change how the ball bounces.
  Kind: refactor.
  Source: review-full-2026-12-04 (split from GHUB-0374, 0380, 0386, 2026-12-08).

- ✅ [GHUB-0413] **Canasta: the Help text names the game targets by hand (canasta-view-14).**
  Left over from 70af98a, which named kDefaultTarget. The Help prose
  still spells out 1000, 2000, 3000 or 5000; build that sentence from
  kTargets instead, keeping it tr()'d. Note sits at kTargets.
  f861c16: Help builds the target list from kTargets and kDefaultTarget,
  tr()'d; uitest guards it.
  **Layman:** If the list of Canasta target scores changes, the Help page would still show the old ones.
  Kind: review-fix.
  Source: review-full-2026-12-04 (split from GHUB-0369, 2026-12-08).

- ✅ [GHUB-0414] **Mahjong: finish mahjong-35 (the nine-placeholder rules text, unexplained numbers, confusing names).**
  Left over from 4d885fa. rulesText is one string with nine
  placeholders; split it. The helper held back because it changes
  translation keys, but the app ships no translations, so that is
  no obstacle. Also the unexplained numbers and confusing names the
  mahjong-35 ledger row cites in the Mahjong table view and header;
  open that row for the exact spots.
  97b75d2: rulesText in five tr() pieces, geometry numbers explained, h
  and room renamed. The rest of mahjong-35 shipped in 4d885fa.
  **Layman:** A few hard-to-read spots left in the Mahjong table code.
  Kind: review-fix.
  Source: review-full-2026-12-04 (split from GHUB-0378, 0373, 2026-12-08).

- ✅ [GHUB-0415] **Score book: sweep the remaining history-style comments (scorepad-25).**
  7062e2b rewrote the ones it found; the scorepad-25 ledger row's
  list may name more. Check each against scorepad/ and rewrite it
  as the rule now in force. Comment-only: no CACHE bump needed
  unless a served file changes.
  739b5c6: the last history comment (cleanName, index.html) states the
  rule; CACHE v9 per scorepad/README.md.
  **Layman:** Some comments in the score book still tell old history instead of the current rule.
  Kind: review-fix.
  Source: review-full-2026-12-04 (split from GHUB-0378, 0373, 2026-12-08).

- ✅ [GHUB-0416] **Runner, Lanes and Hold the Line: share the rest of the arcade chrome.**
  Remainder of runners-holdline-37 after GHUB-0254 (3020e97), which
  shared only what was already identical (src/runner/runnerchrome.h).
  Still copied, each differing in look or behaviour: the hearts and
  score strip; the overlay, pause and ready layouts; key and mouse
  handling; status text; Hold the Line's popups (other font and
  offsets), panel (glow look), burst and unit() (full circle, closed
  0..1 range). Each needs a choice of which look wins, or a parameter.
  Check with seeded --shot before and after, as GHUB-0254 did.
  Owner, 2026-12-10: defer until after the push. Then show seeded
  before-and-after shots so the owner picks which look wins.
  2026-12-17: owner picked Lanes' dark rounded labels for the score
  strip and message boxes in Ruin Runner and Lanes; Hold the Line shares
  the code but keeps its neon colours. Before shots: seed 7, 1920x1080,
  turns 0 and 300.
  2026-12-17: shipped in 5a1a1be. Seeded after-shots (seed 7, 1920x1080,
  t0/t300): Hold the Line and Lanes 0 pixels changed; Runner gains
  Lanes' plates. Left per game: Hold the Line's strip, panel sizes,
  banner, popups, keys, status text, burst/unit().
  **Layman:** The three arcade games still draw some on-screen parts with their own slightly different copies.
  Kind: refactor.
  Source: full-review-2026-12-04.

### Fixes 12 — documents

- ✅ [GHUB-0390] **Docs: 12 document fixes from the December review (part 1 of 2).**
  Review: Document. Full review 2026-12-04 (tag review-full-2026-12-04).
  One line per finding: ledger row, severity, problem, where.
  - docs-01 (MEDIUM) README never mentions Japanese Riichi; Mahjong row
  says only Hong Kong or Chinese Official — README.md:79
  - docs-03 (MEDIUM) SECURITY.md and GHUB-0213 still wait for Qt 6.12.1,
  which was published 2026-11-23 — SECURITY.md:91
  - docs-04 (LOW) CHANGELOG [Unreleased] GHUB-0239 entry says Chinese
  Official and Riichi "are planned"; GHUB-0243 and 0244 entries say they
  shipped — CHANGELOG.md:91-93
  - docs-06 (LOW) README says the Sound switch is "at the right" of the
  toolbar; line 132 and the code put it at the left — README.md:89
  - docs-07 (LOW) README: "four opponent strengths" (:251) against "all
  three strengths" (:397) — README.md:251
  - docs-08 (LOW) README Canasta House-rules introduction names the
  wrong rule as "the last" and does not say each rule's default —
  README.md:264-292
  - docs-09 (LOW) README uses terms it never defines: "East round",
  "open" in Canasta, "support" prompt, "That switch", "all four card
  games" — README.md:106
  - docs-10 (LOW) README: the program is called Games, GamesHub and
  gameshub in different places — README.md:359
  - docs-11 (LOW) README build section lacks Ninja, Qt modules and Qt
  version, and does not say where the source comes from —
  README.md:339-348
  - docs-12 (LOW) README test section: the push gate is off the
  repository and the order of the paragraphs misleads; local-ci.sh needs
  are unstated; selftest/uitest not tied to build/ — README.md:378-398
  - docs-13 (LOW) README: "Tumbleweed" is not named as openSUSE —
  README.md:33
  - docs-14 (LOW) README --game shows only "pinball"; the accepted names
  are not listed and Klondike is "Solitaire" — README.md:351-355
  2026-12-04: docs-03 is done by GHUB-0213 (b251611). SECURITY.md §
  Bundled Qt now records the 6.12.1 move and that day's check.
  2026-12-16: fixed in a62fb77 (doc-only).
  **Layman:** 12 document fixes from the December review (part 1 of 2).
  Kind: doc-fix.
  Source: full-review-2026-12-04.

- ✅ [GHUB-0391] **Mahjong: 2 document fixes from the December review.**
  Review: Document. Full review 2026-12-04 (tag review-full-2026-12-04).
  One line per finding: ledger row, severity, problem, where.
  - mahjong-46 (MEDIUM) README Mahjong row omits Japanese Riichi;
  CHANGELOG GHUB-0239 entry still says Chinese Official and Riichi "are
  planned to join" — README.md:79
  - mahjong-47 (LOW) Spec GHUB-0243 still cites dealerRepeats() and
  WinContext::thirteenOrphans, which do not exist —
  docs/specs/GHUB-0243-chinese-official-mahjong.md:33
  2026-12-16: fixed in a62fb77 (doc-only).
  **Layman:** 2 document fixes from the December review.
  Kind: doc-fix.
  Source: full-review-2026-12-04.

- ✅ [GHUB-0392] **Canasta and Hearts: 1 document fixes from the December review.**
  Review: Document. Full review 2026-12-04 (tag review-full-2026-12-04).
  One line per finding: ledger row, severity, problem, where.
  - canasta-core-hearts-23 (LOW) Canasta design doc says the safety term
  is `+50 x countRank(pile, rank)`; the code is `50.0 *
  pileRankSources(c.rank, seat)` — docs/design.md:1053
  2026-12-16: fixed in a62fb77 (doc-only).
  **Layman:** 1 document fixes from the December review.
  Kind: doc-fix.
  Source: full-review-2026-12-04.

- ✅ [GHUB-0393] **Docs: 1 document fixes from the December review (part 2 of 2).**
  Review: Document. Full review 2026-12-04 (tag review-full-2026-12-04).
  One line per finding: ledger row, severity, problem, where.
  - docs-15 (LOW) README never says where "Expert partner" is set —
  README.md:241
  2026-12-16: fixed in a62fb77 (doc-only).
  **Layman:** 1 document fixes from the December review (part 2 of 2).
  Kind: doc-fix.
  Source: full-review-2026-12-04.

- ✅ [GHUB-0394] **Hub: 1 document fixes from the December review.**
  Review: Document. Full review 2026-12-04 (tag review-full-2026-12-04).
  One line per finding: ledger row, severity, problem, where.
  - hub-09 (LOW) Two specs still describe behaviour the code no longer
  has (per-game window/geometry/<name> keys; sound switch hardcoded on)
  — docs/specs/GHUB-0161-*.md:129
  2026-12-16: fixed in 85331b1.
  **Layman:** 1 document fixes from the December review.
  Kind: doc-fix.
  Source: full-review-2026-12-04.

- ✅ [GHUB-0395] **Score book: 2 document fixes from the December review.**
  Review: Codebase / Document. Full review 2026-12-04 (tag
  review-full-2026-12-04). One line per finding: ledger row, severity,
  problem, where.
  - scorepad-14 (LOW) Joining always shows the spinner, though the
  README promises a phone holding last week's book sees that book
  instead — scorepad/README.md:63
  - scorepad-31 (LOW) SECURITY.md and the score book README disagree on
  whether the database rules are in the repository — SECURITY.md:61
  2026-12-16: fixed in 80d80cd.
  **Layman:** 2 document fixes from the December review.
  Kind: doc-fix.
  Source: full-review-2026-12-04.

- ✅ [GHUB-0396] **Updater and build: 5 document fixes from the December review.**
  Review: Document. Full review 2026-12-04 (tag review-full-2026-12-04).
  One line per finding: ledger row, severity, problem, where.
  - update-build-53 (LOW) Two false-positive ledger rows for scripts
  describe code that has changed — .ants_review_falsepos.jsonl:8
  - update-build-57 (LOW) SECURITY.md says the app finds only Widgets,
  Multimedia and Concurrent, but the downloads are updater builds that
  also find Network — SECURITY.md:95
  - update-build-58 (LOW) .claude/rules/build.md says CI makes warnings
  fatal on the Linux leg alone; both legs set it —
  .claude/rules/build.md:14
  - update-build-59 (LOW) GHUB-0025's spec, marked 'Describes: current',
  still says two CI jobs, Qt 6.8.3 pinned three times, and a writable
  Docker mount — docs/specs/GHUB-0025-downloadable-builds.md:104
  - update-build-60 (LOW) CLAUDE.md's command list installs from build/,
  which local-ci.sh turns into an updater build, against its own rule to
  install from a tree without the updater — CLAUDE.md:24
  2026-12-16: fixed in a325444 (update-build-57 dismissed: SECURITY.md
  already names Qt Network for the updater).
  **Layman:** 5 document fixes from the December review.
  Kind: doc-fix.
  Source: full-review-2026-12-04.

- ✅ [GHUB-0397] **Docs: 4 possible document fixes from the December review.**
  Review: Document. Full review 2026-12-04 (tag review-full-2026-12-04);
  each to be measured or decided before fixing. One line per finding:
  ledger row, severity, problem, where.
  - docs-02 (MEDIUM) README says Current version 1.3.0 yet its table
  lists seven games that exist only in [Unreleased] — README.md:14
  - docs-16 (LOW) README has no Windows build route, no uninstall, and
  no word on where saves and scores live — README.md:111
  - docs-17 (LOW, measure) README attestation step may need a GitHub
  sign-in — README.md:41-48
  - docs-19 (LOW) Spec GHUB-0063 has no section 14 (13 is followed by
  15) — docs/specs/GHUB-0063-turn-light.md:474
  2026-12-05 triage, moved to planned: docs-17 and -19 (gh attestation
  verify with an empty GH_CONFIG_DIR; check-doc-facts after marking
  section 14 unused). -02 and -16 stay the owner's.
  2026-12-16: docs-17 (README says sign in before gh attestation verify,
  measured with an empty GH_CONFIG_DIR) and docs-19 fixed in b7b04d9.
  docs-02 and docs-16 remain the owner's; item stays open for them.
  2026-12-17: owner decided. docs-02: the README labels each game not
  yet released "next release" until it ships. docs-16: the README gains
  a short Windows build section, an uninstall section, and where saves
  and scores live.
  2026-12-17: docs-02 and docs-16 shipped in 53ea306.
  **Layman:** 4 possible document fixes from the December review.
  Kind: doc-fix.
  Source: full-review-2026-12-04.

- ✅ [GHUB-0398] **Canasta and Hearts: 1 possible document fixes from the December review.**
  Review: Debt. Full review 2026-12-04 (tag review-full-2026-12-04);
  each to be measured or decided before fixing. One line per finding:
  ledger row, severity, problem, where.
  - canasta-core-hearts-29 (LOW, measure) Canasta Classic wording for
  freezeCardMakesATee ('laid square with the rest') may contradict the
  Rules comment ('squarely across its middle ... a cross') —
  src/canasta/canastaengine.cpp:153
  2026-12-05 triage, moved to planned: settled by a Canasta --shot of a
  frozen pile with the option off, then match the wording.
  2026-12-16: shots (seed 1 turns 70, seed 2 turns 50, tee off) show a
  cross; Classic wording fixed in b9608bf.
  **Layman:** 1 possible document fixes from the December review.
  Kind: doc-fix.
  Source: full-review-2026-12-04.

- ✅ [GHUB-0417] **Run check-doc-facts before each release.**
  A code change can make CLAUDE.md, docs/design.md or a spec false
  without editing it, so no review gate fires (e.g. 2cc3d83 repaired a
  stale file name in CLAUDE.md). Add a check-doc-facts step to
  .claude/rules/release.md beside the Qt vulnerability check, and fix
  what the first run finds.
  2026-12-16: release.md step added in b9608bf; first run found only
  three false positives (Qt method names, a quoted log line).
  **Layman:** Before each release, an automatic check finds documents that went out of date because the code they describe moved.
  Kind: chore.
  Source: owner-decision-2026-12-10.

## Livelier games — from research, 2026-12-17

The owner asked on 2026-12-17 for better graphics in every game, and for

each game to adopt what published research and the best games of its kind

do that we do not. The research and its sources are
docs/research/game-improvements-2026-12-17.md.

Genre mechanics only: no name, art, sound or layout from any one game.

Build order: the Effects setting first, since every later item adds

effects it must obey; then the runners and Pinball, which the owner named;

then arcade, cards, puzzles and board games. Every new effect is checked

against "can this be read slowly?" before "does it look neat?".

- ✅ [GHUB-0418] **One Effects setting calms or strengthens shake, flashes and bursts in every game.**
  Kao 2020 found no feedback and a flood of it both worse than a
  moderate amount. One persisted setting scales screen shake,
  hit-stop, particle counts and flashes in every game that has them,
  and Off keeps a calm cue (a short colour pulse) so nothing is lost.
  Later items read it rather than adding their own.
  Research: docs/research/game-improvements-2026-12-17.md.
  Shipped 2026-12-17 in ce06c44. Preferences: "Shake, flashes and
  bursts" Off/Gentle/Full (display/effects, default Full). src/effects.*
  scales shake, flashes and bursts in both runners, Hold the Line,
  Twisty confetti and Pinball lamp flash; Off keeps a faint colour
  pulse. Twisty still spins the solved cube once on Off; Pinball hit
  lights stay as the calm cue.
  **Layman:** A single choice, Off, Gentle or Full, for how lively the effects are, remembered between sessions.
  Kind: accessibility.
  Source: user-request-2026-12-17.

- ✅ [GHUB-0419] **Runners: shield, magnet and double-score pick-ups.**
  Both runners. Placed by the course generator where taking one never
  forces a risk the fair-course rules forbid; pilot() still runs clean.
  A timer ring on the play surface, not the status bar, and a warning
  flash before one ends. The shield breaks with a burst on a hit.
  Research: docs/research/game-improvements-2026-12-17.md.
  Shipped 2026-12-17 in f3c20f1. Shield (15 s or one knock), magnet and
  double pick-ups placed only where taking one is already safe; pilot()
  clean on every seed; timer badge under the hearts.
  **Layman:** Grab a glowing pick-up to survive one hit, pull coins to you, or score double for a while.
  Kind: feature.
  Source: user-request-2026-12-17.

- ✅ [GHUB-0420] **Runners: a near-miss bonus and a combo multiplier.**
  Both runners. A thin zone around each obstacle pays a near-miss
  bonus with a spark; never a fake one. The multiplier rises with
  unbroken coin runs and near misses and drops to one on a hit. Coin
  chime rises with the chain.
  Research: docs/research/game-improvements-2026-12-17.md.
  Shipped 2026-12-17 in ab39d35. Near miss pays only for a close,
  untouched pass; multiplier to x5 beside the score; coin chime climbs
  (coin_2..coin_5).
  **Layman:** Coins in a row and close shaves build a score multiplier, shown big beside the score, which a hit resets.
  Kind: feature.
  Source: user-request-2026-12-17.

- ✅ [GHUB-0421] **Runners: three goals a run, and a summary at the end.**
  Both runners. Goals are picked fresh each run and progress is kept
  between runs (settings persist). The end panel lists goals met and
  the distance short of the best score.
  Research: docs/research/game-improvements-2026-12-17.md.
  Shipped 2026-12-17 in 8fc174f. Three goals on the start card; goals
  met counted across runs (runner/goals_met) raise later targets; end
  panel shows distance short of the best and each goal's progress.
  **Layman:** Each run gives three small goals, like collect 50 coins; the end of the run shows which you met and how close you came to your best.
  Kind: feature.
  Source: user-request-2026-12-17.

- ✅ [GHUB-0422] **Runners: landing squash, a brief freeze on a hit, speed streaks, a lean on lane change.**
  Both runners. Each scaled by the Effects setting. Hit-stop is a few
  frames and never moves the course clock unfairly.
  Research: docs/research/game-improvements-2026-12-17.md.
  Shipped 2026-12-17 in 4cd655f. Hit-stop pauses the course too; speed
  streaks; existing squash and lean now follow the Effects setting.
  **Layman:** The runner squashes as it lands, the picture pauses a moment on a hit, streaks show top speed, and the Lanes runner leans as it changes lane.
  Kind: enhancement.
  Source: user-request-2026-12-17.

- ✅ [GHUB-0423] **Runners: obstacle patterns in learnable rhythms, with a rest after each hard one.**
  Both runners. Hand-built chunks, each with easy-to-hard versions,
  chosen by rhythm first and obstacles second (Smith et al., FDG 2009).
  pilot() remains the proof of fairness.
  Research: docs/research/game-improvements-2026-12-17.md.
  Shipped 2026-12-17 in 0500bf2. Patterns climb easy to hard; a rest
  with coins after each hard one; no gap shorter than before; pilot()
  clean at both paces. Seeded courses now lay out differently.
  **Layman:** Obstacles come in patterns you can learn, with a breather after each hard stretch.
  Kind: feature.
  Source: user-request-2026-12-17.

- ✅ [GHUB-0424] **Runners: a Relaxed pace.**
  Both runners. A persisted option capping the top pace; its scores go
  in their own list so they never compete with full-pace runs.
  Research: docs/research/game-improvements-2026-12-17.md.
  Shipped 2026-12-17 in e535f61. Relaxed pace = three quarters of full
  top speed; own best list (runner/best_relaxed); shared by both runners
  (runner/relaxed_pace).
  **Layman:** A slower top speed for anyone who wants more time to read the path.
  Kind: accessibility.
  Source: user-request-2026-12-17.

- ✅ [GHUB-0425] **Runners: rare gems on a risky line, collected as a set per season.**
  Both runners. Gems keep a colour no scenery or coin uses.
  Research: docs/research/game-improvements-2026-12-17.md.
  Shipped 2026-12-17 in 22fb67b. Teal gems in three shapes, taken only
  by a late jump and counted only if the obstacle is then cleared; a set
  per season (runner/gems_found). The runner's scarf shares the teal.
  **Layman:** A few gems sit on harder paths; find one of each in every season.
  Kind: feature.
  Source: user-request-2026-12-17.

- ✅ [GHUB-0426] **Pinball: a ball saver and a skill shot at launch.**
  A countdown glow on the drain shows the saver is on. The skill
  lane lights in turn; the calibrated plunger finally has a target.
  Research: docs/research/game-improvements-2026-12-17.md.
  Shipped 2026-12-17 in 05061e7. BALL SAVE glow with countdown bar at
  the drain; SKILL SHOT lane cycles; the soft half of the plunger aims
  it.
  **Layman:** A lost ball in the first seconds comes back, and a well-judged launch into the lit lane scores a bonus.
  Kind: feature.
  Source: user-request-2026-12-17.

- ✅ [GHUB-0427] **Pinball: rollover lanes, a drop-target bank, a spinner and a kickback.**
  Lighting all top lanes raises the bonus multiplier; the flippers
  move the lit lane. The drop bank resets with a visible sweep. The
  kickback lights again from the targets. pinballLaunch() and the
  physics checks are rerun on the new layout.
  Research: docs/research/game-improvements-2026-12-17.md.
  Shipped 2026-12-17 in fc596c0. Three top lanes (flippers move the lit
  one) raise a 2x-5x multiplier for the rest of the ball; drop bank with
  reset sweep; spinner; left-outlane kickback lit at game start. The new
  outlane takes ~28% of untouched drains.
  **Layman:** New things to aim at: lanes to light, targets that drop, a spinner, and a kicker that saves one ball from the left outlane.
  Kind: feature.
  Source: user-request-2026-12-17.

- ✅ [GHUB-0428] **Pinball: missions, an end-of-ball bonus, and callouts on the table.**
  Missions are easy to understand though not easy to finish (Lockhart
  2014); finishing them all opens a final mode that loops back rather
  than ending the game. Callouts are painted on the table, large and
  slow.
  Research: docs/research/game-improvements-2026-12-17.md.
  Shipped 2026-12-17 in 2e89298. Four missions one at a time, then a 30
  s finale (+1,000 a hit), then round two worth more. Lit-lanes
  multiplier now multiplies the end-of-ball bonus only. Launch help,
  best score and game over painted on the table.
  **Layman:** Clear goals such as light the three lanes, with big words on the table saying what to do next, and a bonus counted after each ball.
  Kind: feature.
  Source: user-request-2026-12-17.

- ✅ [GHUB-0429] **Pinball: multiball.**
  The ball ends only when the last ball drains. Needs a list of balls
  in the table core.
  Research: docs/research/game-improvements-2026-12-17.md.
  Shipped 2026-12-17 in ae63d3d. LOCK hole upper right; two locks start
  three-ball multiball; the lock pays a 10,000 jackpot during it; a ball
  is lost only when the last drains. ~15% of test shots from the
  flippers reach the lock.
  **Layman:** Lock two balls, then play three at once.
  Kind: feature.
  Source: user-request-2026-12-17.

- ✅ [GHUB-0430] **Pinball: nudge, with a tilt warning.**
  A cooldown between nudges; a tilt costs the ball's bonus and
  flippers, never the game.
  Research: docs/research/game-improvements-2026-12-17.md.
  Shipped 2026-12-17 in 3910f16. Up arrow nudges; half-second cooldown;
  WARNING then TILT, which kills flippers, bonus, saver and kickback for
  that ball only.
  **Layman:** A key gives the table a small shove to rescue a ball; too many in a row gives a warning, then a tilt.
  Kind: feature.
  Source: user-request-2026-12-17.

- ✅ [GHUB-0431] **Pinball: ball trail and spin, sparks and points where the ball hits, glowing lamps, a light show while waiting.**
  Lamps brighter in the centre (Adams 2005). Points appear at the hit,
  large and slow-fading. All scaled by the Effects setting.
  Research: docs/research/game-improvements-2026-12-17.md.
  Shipped 2026-12-17 in d5cb9a1. Trail and spin, sparks and points at
  the hit, centre-bright lamps, light show between games (clock now runs
  after game over until the table is left). 4K frame 8.7 -> 10.2 ms.
  **Layman:** The table comes alive: the ball leaves a short trail, hits spark and show their points on the spot, and lamps glow and chase between games.
  Kind: enhancement.
  Source: user-request-2026-12-17.

- ✅ [GHUB-0432] **Pinball: check the flipper feel against published physics.**
  Measure first: sub-steps per frame (no ball through a flipper),
  strength by hit point along the flipper, and whether a held flipper
  can cradle the ball (Gustafsson 2016). Fix only what measures short.
  Research: docs/research/game-improvements-2026-12-17.md.
  Shipped 2026-12-17 in 8252b17. Measured: 0 of 1134 top-speed shots
  tunnel; strength rises to ~60% along the flipper then holds at top
  speed (left). Fixed: a held flipper now catches a ball rolling down
  its inlane (landing friction).
  **Layman:** Make sure the flippers hit harder at the tip and can catch and hold the ball.
  Kind: investigate.
  Source: user-request-2026-12-17.

- ✅ [GHUB-0433] **Hold the Line: a hit you can feel, a bonus ship, and a chain bonus.**
  Hit-stop and sound matched to the hit (Lin et al. 2022). Every bomb
  pattern still leaves a way to survive.
  Research: docs/research/game-improvements-2026-12-17.md.
  Shipped 2026-12-17 in ff53c94. Per-species hit sound and hit-stop
  (0.035-0.07 s, none with Effects Off); chain up to x5 with a draining
  bar; a gold bonus shell every 18 s that drops no bombs.
  **Layman:** Hits land with a short pause and a matching sound, a bonus ship crosses the top now and then, and quick kills in a row score more.
  Kind: feature.
  Source: user-request-2026-12-17.

- ✅ [GHUB-0434] **Hold the Line: a big wave every fifth wave, and pick-ups.**
  Each wave has its own formation and a hint of its weak side. Long,
  visible pick-up timers. Original designs only.
  Research: docs/research/game-improvements-2026-12-17.md.
  Shipped 2026-12-17 in 812bb66. Four formations named on the wave
  banner; the Brood Mother every fifth wave (only her glowing side can
  be hurt); shield, wider shot and slower bombs every 12th attacker, 15
  s each with bars. Weak-side hints built for the Brood Mother only.
  **Layman:** Every fifth wave brings a large attacker of its own; some attackers drop a shield, a wider shot or slower bombs.
  Kind: feature.
  Source: user-request-2026-12-17.

- ✅ [GHUB-0435] **Snake: smooth gliding movement, a burst on each meal, and a speed choice.**
  Movement style mattered most to players in one small study.
  Speed is a persisted option.
  Research: docs/research/game-improvements-2026-12-17.md.
  Shipped 2026-12-17 in 2764eda. Head glides between cells; 18-spark
  burst on eating; Slow/Medium/Fast start speed persisted. Follow-up
  8180fa6: repeat bumper hits in Pinball share one rising popup (+200),
  which removed a smudge.
  **Layman:** The snake glides instead of jumping square to square, each meal pops, and you choose how fast it starts.
  Kind: enhancement.
  Source: user-request-2026-12-17.

- ✅ [GHUB-0436] **Snake: wrap-around, obstacle and bonus-food modes.**
  Each mode keeps its own best score.
  Research: docs/research/game-improvements-2026-12-17.md.
  Shipped 2026-12-17 in acce2ba. Walls (old best key), Wrap, Blocks and
  Bonus modes, each its own best; blocks never on the start lane, every
  open square reachable, no dead ends.
  **Layman:** New ways to play: go through one wall and come out of the other, dodge blocks, or chase food that soon disappears.
  Kind: feature.
  Source: user-request-2026-12-17.

- ✅ [GHUB-0437] **2048: sliding tiles, a pop on each merge, a burst at milestones, and more grid sizes.**
  Measure first which animations exist. Each tile value carries a
  mark as well as a colour. Sizes keep their own best scores.
  Research: docs/research/game-improvements-2026-12-17.md.
  Shipped 2026-12-17 in 5994bb9. Measured: no animation before. Tiles
  slide, merges swell, a new biggest tile from 128 bursts; 3x3 to 6x6
  each with its own best; a die on each tile counts its doublings; 4x4
  saves keep the old format.
  **Layman:** Tiles slide and pop as they join, big tiles celebrate, and you can play on smaller or larger grids or keep going past 2048.
  Kind: enhancement.
  Source: user-request-2026-12-17.

- ✅ [GHUB-0438] **Solitaires: a hint that says why.**
  Each step of a hint highlights the card, then the target. Hints are
  counted, not penalised.
  Research: docs/research/game-improvements-2026-12-17.md.
  Shipped 2026-12-17 in a2349cc. Hint button and H in Klondike, Spider,
  FreeCell and Pyramid: rings the card, then its target, with a reason
  on the table; counted beside the score. Hint-following over 60 deals
  per game found and fixed loops in Spider and FreeCell.
  **Layman:** Klondike, Spider, FreeCell and Pyramid get a Hint button that shows a good move and says in plain words why, like frees the buried 7.
  Kind: feature.
  Source: user-request-2026-12-17.

- ✅ [GHUB-0439] **Klondike and FreeCell: a winnable-deals-only option.**
  About 18% of Klondike deals cannot be won (Blake and Gent). A solver
  checks the deal before it is shown; FreeCell almost always can be.
  Research: docs/research/game-improvements-2026-12-17.md.
  Shipped 2026-12-17 in 269ce63. Persisted toggle; a core solver proves
  each deal (a few ms, up to 12 tries, main thread). Tends to give
  easier deals, since easier proofs are found first.
  **Layman:** Choose to be dealt only games that can be won.
  Kind: feature.
  Source: user-request-2026-12-17.

- ✅ [GHUB-0440] **Solitaires: a win celebration and a statistics panel.**
  Celebration skippable and scaled by the Effects setting.
  Research: docs/research/game-improvements-2026-12-17.md.
  Shipped 2026-12-18 in 3fb20bf. Cards fall and bounce from the
  foundations (any key or click skips); a large statistics panel
  (played, won, rate, streaks, best time), also on a Statistics button;
  Clear scores clears them. The win message box is gone.
  **Layman:** Winning sends the cards cascading, and a panel shows games won, your win rate, best streak and best time.
  Kind: feature.
  Source: user-request-2026-12-17.

- ✅ [GHUB-0441] **Hearts: three opponent levels with their own styles, and undo.**
  Opponents weakened and varied on purpose were more fun (Carleton
  "Breaking Hearts"). A short line says why the computer played its card.
  Research: docs/research/game-improvements-2026-12-17.md.
  Shipped 2026-12-18 in 555f3e5. Easy (hasty beginner), Medium (as
  before), Hard (counts cards, hunts the queen); undo with Ctrl+Z; Say
  Why line per computer card, which slows the computers to 2.6 s a card.
  No shot of the line taken yet.
  **Layman:** Choose how strong the computer players are, each with a style of its own, and take back a card.
  Kind: feature.
  Source: user-request-2026-12-17.

- ✅ [GHUB-0442] **Mahjong Solitaire: more layouts.**
  Built backwards from a solution, as today's layout is.
  Research: docs/research/game-improvements-2026-12-17.md.
  Shipped in b63b600 (2026-12-18): Steps, Four Towers, Causeway,
  Crossroads on the toolbar; choice persists; saves record their shape,
  old saves open as Steps. Four Towers 4K shot reviewed.
  **Layman:** Several tile arrangements to choose from, each still always clearable.
  Kind: feature.
  Source: user-request-2026-12-17.

- ✅ [GHUB-0443] **Chess, Draughts and Reversi: a hint in three steps.**
  Reversi has a hint today; it gains the steps and the reason.
  Research: docs/research/game-improvements-2026-12-17.md.
  Shipped 2026-12-22 in 3f4eb50. Which piece, where, why; H in all three
  games. Each reason is checked against the board.
  **Layman:** Ask for help and the game first shows which piece, then where, then a one-line reason.
  Kind: feature.
  Source: user-request-2026-12-17.

- ✅ [GHUB-0444] **Chess and Draughts: move dots, captured pieces and a move list.**
  Each a toggle, sized for 4K. Captured pieces drawn with the board art.
  Research: docs/research/game-improvements-2026-12-17.md.
  Shipped 2026-12-22 in 6a123e0. Three saved switches, all on at first.
  Draughts saves are version 4 and carry the moves; older ones still
  load.
  **Layman:** Dots show where a picked-up piece can go, taken pieces sit beside the board, and a list shows the moves so far.
  Kind: enhancement.
  Source: user-request-2026-12-17.

- ✅ [GHUB-0445] **Chess: computer levels that play like a person of that strength.**
  McIlroy-Young et al., KDD 2020. Approximate with typical-error
  choices (missed short tactics, greedy captures) rather than a trained
  model.
  Research: docs/research/game-improvements-2026-12-17.md.
  Shipped 2026-12-22 in 169f7a0. Easy and Medium overlook far-off
  attackers and look less far ahead; both are easier to beat than
  before. Hard is unchanged.
  **Layman:** Easier levels make the mistakes a real player of that level would, not random blunders.
  Kind: feature.
  Source: user-request-2026-12-17.

- ✅ [GHUB-0446] **Minesweeper: a no-guess board option and a hint.**
  A human-style solver opens the board from the first click; mines
  move until it solves (Tatham). The hint uses the same solver.
  Research: docs/research/game-improvements-2026-12-17.md.
  Shipped 2026-12-22 in 8fcabb5. No-Guess Boards is a saved choice with
  best times of its own; the hint reads only the numbers on show.
  **Layman:** Choose boards that never need a guess, and ask for a hint that shows a safe square and why.
  Kind: feature.
  Source: user-request-2026-12-17.

- ✅ [GHUB-0447] **Sudoku: hints that name the technique, undo and redo, and automatic pencil marks.**
  Difficulty rated by the same human-style solver (Pelánek 2014).
  Research: docs/research/game-improvements-2026-12-17.md.
  Shipped 2026-12-22 in 2b70f84. Hard now always needs more than the
  simplest steps and never a guess. Undo history is saved.
  **Layman:** Hints say which trick applies and highlight the cells before giving the digit; mistakes can be undone; pencil marks can fill themselves in.
  Kind: feature.
  Source: user-request-2026-12-17.

- ✅ [GHUB-0448] **Twisty Cube: a beginner guide that shows the next move on the cube.**
  Layer by layer, for the 3x3 first (Ren et al., DIS 2025).
  Research: docs/research/game-improvements-2026-12-17.md.
  Shipped 2026-12-22 in 73e1404. The guide covers the 3x3; other shapes
  say they have none yet.
  **Layman:** A guide shows the next turn as an arrow on the cube with one sentence saying why, step by step to a solved cube.
  Kind: feature.
  Source: user-request-2026-12-17.

- ✅ [GHUB-0449] **Card, board and puzzle games: eased moves, a settle, and a glint on success.**
  One pass per family, each a moderate amount and scaled by the
  Effects setting.
  Research: docs/research/game-improvements-2026-12-17.md.
  Shipped 2026-12-22 in 7225e53. Shared helper src/settle.*; scaled by
  Effects. Four-player Mahjong has none.
  **Layman:** Pieces and cards glide and settle instead of snapping, and a good move gets a small shine.
  Kind: enhancement.
  Source: user-request-2026-12-17.

- ✅ [GHUB-0450] **uitest "refused best: the hub shows its settings banner" fails intermittently.**
  Seen failing three runs in a row, then passing with no change
  (2026-12-17). Likely a race: another game window catches the
  "save refused" signal first. Find the race; make the check
  deterministic.
  Shipped 2026-12-17 in aadfd8f. Cause: a second hub window left open by
  the uitest took the refused-best flag first. The check now runs before
  that window exists and asserts no other hub is open. 2/8 failing
  before, 10/10 passing after.
  **Layman:** One automatic check sometimes fails for no real reason, which hides real failures.
  Kind: fix.
  Source: GHUB-0418 build run 2026-12-17.

- ✅ [GHUB-0451] **Pinball: lock callouts count wrongly and stack over the play.**
  Seen in shots/GHUB-0429/multiball-owner-crop.png: "BALL 1 LOCKED"
  then "BALL 0 LOCKED", stacked with "MULTIBALL!" and the jackpot line
  across the bumpers. A "+2500" popup overlaps the JACKPOT label. Callouts
  must count up, show at most what can be read, and never hide a ball.
  Shipped 2026-12-17 in 4e80503. Lock number travels on the event; the
  multiball lock says only MULTIBALL!; at most two callout lines, in one
  band, drawn under the balls.
  **Layman:** When balls lock, the words on the table say Ball 1 then Ball 0, and three lines of big words cover the bumpers while balls are moving.
  Kind: fix.
  Source: main-session shot review 2026-12-17.

- ✅ [GHUB-0452] **Hold the Line checks added by GHUB-0433 and 0434 fail intermittently.**
  Seen 2026-12-17: "hold the line: after its hits the weak side swaps"
  and two hit checks failed in some runs and passed in others with no
  code change. Likely tied to wall-clock time or frame timing; make
  them step the field deterministically.
  Shipped 2026-12-17 in d61560c, c9a8750. Cause: the Brood Mother's
  bombs lined up with test shots by seed. holdBombsForTest() stops bombs
  while a test shot flies. 5/10 failing runs before, 0/10 after.
  **Layman:** Some new automatic checks for Hold the Line sometimes fail for no real reason.
  Kind: fix.
  Source: GHUB-0435..0437 build run 2026-12-17.

- ✅ [GHUB-0453] **Solitaire hints: the reason is too small to read, and H shows a second ring.**
  Seen in shots/GHUB-0438/grid.png at 1390x1130: the reason line is
  about the size of a corner index. Size it with the legibility scale
  like the runners' words, and hide the keyboard cursor while a hint
  shows.
  Shipped 2026-12-18 in 72a4ee0. Reason ~42 px at 1390x1130 (was 26.7),
  72 px at 4K, larger under large play, on free felt; keyboard ring
  hides while a hint shows.
  **Layman:** The words explaining a hint are small, and pressing H also shows the keyboard cursor, so two rings appear.
  Kind: fix.
  Source: main-session shot review 2026-12-17.

- ✅ [GHUB-0454] **Snake check "eating the star scores its points" fails intermittently.**
  Failed once in ten selftest runs on 2026-12-17 with no code change.
  Shipped 2026-12-18 in eb66f0c. Cause in the test: its chase steered
  through the apple on some random boards. Now 200 fixed seeds, steering
  round the apple; 198/200 before, 200/200 after.
  **Layman:** One automatic check for Snake sometimes fails for no real reason.
  Kind: fix.
  Source: GHUB-0438 build run 2026-12-17.

- ✅ [GHUB-0455] **FreeCell at 4K: the hint's words cover the deepest column.**
  Reported by the GHUB-0453 run: at 3840x2160 cards reach the foot of
  the window, so the reason shrinks to its minimum and still covers
  the deepest column. Also take a shot of Hearts' Say Why line
  (GHUB-0441), which has none yet.
  Shipped in effa1d6 (2026-12-18). Shots reviewed by the main session:
  the 4K hint now sits right of the columns, larger, covering no card;
  the owner-size shot is byte-identical. Hearts Say Why shot taken:
  readable above the hand.
  **Layman:** In a full-screen FreeCell, the hint text can sit over the bottom cards of the longest column.
  Kind: fix.
  Source: GHUB-0453 build run 2026-12-18.

- ✅ [GHUB-0456] **Hearts' own hand stays about 90 pixels a card at 4K.**
  Seen in the GHUB-0455 Hearts 4K shot. The hand does not scale with the window; the owner reads cards by pip pattern, so it should grow.
  **Layman:** At 4K your Hearts cards stay small instead of growing with the screen.
  Kind: ux.
  Source: in-session-2026-12-18.

- ✅ [GHUB-0457] **Tests: 'lane runner: a knock holds the picture for a moment' is flaky.**
  Seen 2026-12-18 by the GHUB-0455/0442 helper: failed in two uitest runs, passed in the next two. The course is unseeded; pin it first so a failure reproduces, then find the cause.
  Shipped in ecc9b6b (2026-12-18): the cause was the test. 9 of 400
  courses never knocked the unattended runner within 30 s. The course is
  now pinned (seed 1) and the knock checked on its own line.
  **Layman:** One Ruin Runner Lanes test failed twice and then passed twice.
  Kind: test.
  Source: in-session-2026-12-18.

- ✅ [GHUB-0458] **Klondike's hint words may cover cards at 4K, as FreeCell's did.**
  GHUB-0455 fixed FreeCell only. Take a 3840x2160 shot of a Klondike hint and apply the same free-space placement if they cover a card.
  **Layman:** Check that Klondike's hint words do not sit over the cards on a 4K screen.
  Kind: ux.
  Source: in-session-2026-12-18.

- ✅ [GHUB-0459] **A hint about a buried card says "the" twice.**
  src/cards/hintglow.cpp: "it frees the buried %1" and similar strings put "the" before cardInWords(), which already starts with "the", giving "it frees the buried the 3 of diamonds".
  Shipped 2026-12-22 in 26dc1b0. Every hint sentence is now checked for
  it.
  **Layman:** Some hints read "the buried the 3 of diamonds"; one "the" should go.
  Kind: fix.
  Source: in-session-2026-12-22.

- ✅ [GHUB-0460] **Chess: the board's letters and numbers fall off its frame at 4K.**
  The frame is a fixed kFrameWidth (src/chess/chessview.cpp) while the
  label grows with the board, so at 3840x2160 each label straddles the
  frame's edge, gold on near-white. The 'files and ranks' part of the
  paint code needs a frame that grows with the square, or labels placed
  inside the squares as Draughts does. Seen in the GHUB-0444 shots.
  Shipped 2026-12-22 in 0385903. The frame grows with the board, in
  Draughts and Reversi too.
  **Layman:** On a big screen the a-h and 1-8 labels sit half on the wooden edge and half on the pale background; they should be easy to read.
  Kind: fix.
  Source: in-session-2026-12-22.

- ✅ [GHUB-0461] **The local gate runs the UI test once without fonts, as Windows CI does.**
  The windows-2022 runner has no fonts, so font-dependent checks pass
  here and fail there (GHUB-0444, 2026-12-22). An empty FONTCONFIG_FILE
  reproduces it on Linux. Add that run to scripts/local-ci.sh, or to
  ctest as a second uitest case.
  Shipped 2026-12-22 in 981ab75. uitest_nofonts runs beside uitest on
  Linux.
  **Layman:** A check that only fails on the Windows test machine would be caught here, before the push.
  Kind: test.
  Source: in-session-2026-12-22.

- ✅ [GHUB-0463] **Hint words: cover no open number where they can, and keep clear of the plate's edge.**
  Seen in the GHUB-0446 and GHUB-0447 shots. At 4K on an Expert field the
  plate lies across two rows of opened numbers although most of the field
  below is unopened: src/boardhint.* should prefer the band that covers
  the fewest opened squares. In a narrow Sudoku window the plate's text
  touches both edges: it needs a side margin.
  Shipped 2026-12-22 in c9d7cbd. The plate picks the place that hides
  the fewest numbers.
  **Layman:** The box with the hint's words sometimes hides numbers you need, or its letters touch the box's edge.
  Kind: fix.
  Source: in-session-2026-12-22.

- ✅ [GHUB-0464] **uitest "twisty: the solving turn is still turning" fails once in a while.**
  Failed once without fonts on 2026-12-22, then passed. The scramble is
  not pinned; find the cause rather than only pinning a seed.
  Shipped 2026-12-22 in 3a2b5d8. Cause: the game dealt scrambles that
  passed back through solved. Fixed in the game.
  **Layman:** One automatic check fails by chance now and then, which hides real failures.
  Kind: test.
  Source: in-session-2026-12-22.

- ✅ [GHUB-0465] **Twisty Cube: a solve that used the Guide sets no best time.**
  Decided 2026-12-22: the owner left the choice to the session. The Guide
  gives every turn, so its time is not the player's. The win message says
  why. Hinted Sudoku still counts.
  Shipped 2026-12-22 in 80d716c. The mark is saved with the cube; older
  saves count as unguided.
  **Layman:** If the Guide showed you the turns, the solve still celebrates but does not replace your best time.
  Kind: enhancement.
  Source: in-session-2026-12-22.

- ✅ [GHUB-0466] **The local gate also runs the UI test in Linux CI's typeface.**
  Linux CI sets text in DejaVu Sans, this machine in Roboto. Two layout
  checks passed here and failed there on 2026-12-22 (GHUB-0460 and
  GHUB-0463, fixed in e3df091). A FONTCONFIG_FILE naming only a folder
  with DejaVuSans.ttf and DejaVuSans-Bold.ttf reproduces it. Weigh the
  gate time: a UI run takes about three minutes, and two already run
  side by side.
  Shipped 1070cea: uitest_dejavu.
  **Layman:** Linux CI uses a wider typeface than this machine, so a layout can pass here and fail there; this would catch it before the push.
  Kind: test.
  Source: in-session-2026-12-22.

- ✅ [GHUB-0467] **The runners' late-frame check holds on a busy machine.**
  runnerKeepsRealTime in tests/uitest.cpp sleeps 50 ms twenty times and
  asks that the run advance three quarters of the wall time. On a loaded
  machine the loop itself stalls, and the check failed three times on
  2026-12-22/23 (1.92 s in 3.44 s; 1.66 s in 2.56 s) with no runner
  change, once stopping a push. Judge the game's step against the frame
  gaps it was actually given, not the wall time of the loop.
  Shipped 0be834a: judged against the time each frame was given.
  **Layman:** A runner check fails when the computer is busy, not when the game is wrong; make it fail only for a real fault.
  Kind: test.
  Source: in-session-2026-12-23.

- ✅ [GHUB-0468] **Sudoku's settle check holds when the top row is all clues.**
  The check typed the answers into row 0 of an unseeded puzzle. Linux CI dealt one whose top row was all clues, so nothing was written and uitest_nofonts failed (run 51305154240, "0 written"). It now uses the first row with a gap.
  **Layman:** A Sudoku test failed when the random puzzle's top row was already filled in; it now picks a row with an empty square.
  Kind: test.
  Source: in-session-2026-12-23.

## 1.4.0 — Getting it to other people

Packages and updates.

GHUB-0044 goes first, because it fixes the app-ID that the Flathub listing
reuses.

The updater follows the 1.3.0 settings dialog, which is where its first-run
question can be changed afterwards.

- ✅ [GHUB-0044] **Native packages on the openSUSE Build Service, for as many distributions as it will build for.**
  An AppImage is a file you have to find, download and mark executable. A
  package is one line in a terminal or one click in a software centre, and it
  is how most Linux users expect to get software.

  finbreak already publishes this way from home:milnet on build.opensuse.org
  (FIBR-0155), so the account, the layout and the submit scripts exist; this
  is a sibling subproject beside home:milnet:finbreak and
  home:milnet:ants-terminal. Its recipes are far simpler than finbreak's,
  and that is the point worth writing down: finbreak vendors a wheel closure
  and ships a frozen Python runtime, while this is a C++ CMake project that
  builds from source against the distribution's own Qt 6. No vendoring, no
  bundling decision, no offline-build service -- an RPM spec, a debian/
  recipe, an OBS _service that fetches the tagged tarball and sets the
  version, and the reverse-DNS .desktop and AppStream metainfo files that a
  software centre reads.

  Targets follow finbreak's repository list as far as their Qt allows:
  openSUSE Tumbleweed, Fedora, Debian and Ubuntu. Each one is a build that
  either goes green or does not, so "as many as possible" is answered by
  trying them rather than by predicting -- but a distribution shipping a Qt
  older than the 6.5 CMakeLists.txt requires is a deferral with a reason
  rather than a failure, the way Leap 15.6 was deferred for finbreak.

  The app-ID is fixed at this step and every later packaging step inherits it,
  Flathub included.
  Answered (was waiting on the owner): (which app-ID: za.co.antsprojectshub.GamesHub or io.github.milnet01.<name>?, 2026-11-04)
  The ID is permanent once a package or Flathub listing carries it, and every file this item writes is named after it (.desktop, metainfo, icon), so nothing is drafted until it is chosen. The siblings differ: finbreak uses io.github.milnet01.finbreak, Ants Terminal za.co.antsprojectshub.AntsTerminal. Recommendation: za.co.antsprojectshub.GamesHub -- the newer sibling's form, and the brand the website carries; the domain already has to stay up for email and the site. The GitHub form is the safer pick only if the domain might ever lapse (the TrueHost zone went missing once). The upload to build.opensuse.org is also yours to approve, as it publishes; the spec, debian/ recipe and metainfo can be written and built locally first.
  2026-11-10: GHUB-0045 (Flathub) is parked, owner's call, so the
  app ID now has to suit the OBS packages only. The recommendation above
  stands.
  Answered 2026-11-11: app ID za.co.antsprojectshub.GamesHub. The
  Waiting-on above is closed. The upload to build.opensuse.org still
  needs the owner's go-ahead, as it publishes.
  Built 2026-12-23 (313ab70): packaging/obs/ recipes; rpm on Tumbleweed
  and Fedora 45, deb on Debian 13 and Ubuntu 26.04 built, installed and
  started locally. Ubuntu 24.04 deferred (Qt 6.4 < 6.5). Not uploaded:
  the first upload follows the next release tag (_service builds the
  tag) and needs the owner's go-ahead; check the OBS repository names
  Fedora:45 and Ubuntu:26.04 exist first.
  Shipped 2026-12-24: 1.4.0 submitted to home:milnet:games-hub;
  Tumbleweed, Fedora 45, Debian 13 and Ubuntu 26.04 all built on OBS.
  Fixes on the way: tar_scm replaced obs_scm plus tar, and a project
  config Prefer settles the have-choice refusals.
  **Layman:** Install Games Hub with your distribution's own package manager instead of downloading a file.
  Kind: package.
  Source: user-request-2026-08-20.

- 🚧 [GHUB-0043] **The app tells you a new version exists, shows what changed, and installs it for you.**
  A published AppImage today is a file someone downloaded once. There is no
  route from that copy to the next one except noticing the releases page, so
  every player is frozen at whichever version they happened to fetch.

  The shape is finbreak's (FIBR-0054 / FIBR-0131), read across on 2026-08-20
  and adapted: a check against the GitHub releases API, an offer carrying the
  accumulated release notes for every version between the installed one and
  the latest, and on Update now a download, an Ed25519 signature check and an
  in-place swap of $APPIMAGE followed by a detached relaunch. Four decisions
  were taken with the owner before any of it was written:

    - Linux AppImage installs itself; Windows offers the download page. The
      Windows artifact is a portable zip rather than one .exe, so installing
      means replacing a whole directory. That is a separate item, not a wider
      version of this one.
    - Releases are signed. A public-domain Ed25519 verifier ships in-tree so
      this needs no new library, the private key never enters the repo, and a
      download that does not verify is deleted rather than installed.
    - The first launch asks whether to check automatically. Nothing reaches
      the network before that answer, and Help -> Check for updates works
      whichever way it was answered.
    - One check a day, not one a launch. A hub opened five times an evening
      should cost one network call.

  Inert wherever it cannot work -- a cmake --install copy, a distro package, a
  build directory -- because an updater that overwrites a file it does not own
  is worse than no updater. That is the same detect_installer() seam finbreak
  uses, and it is what keeps the OBS and Flathub builds below free of any
  outbound surface at all.

  The traps finbreak paid for and this must not re-learn: a fresh AppImage
  started before the old one has finished tearing down collides with the still
  mounted image and dies, which reads to a player as "it closed and never came
  back"; and the relaunch has to wait for the old process rather than assume
  it.
  Note (2026-08-20, found while filing the Security section): shipping this
  falsifies the first line of SECURITY.md, which currently reads "**No
  network.** Nothing in the app opens a socket, fetches a URL or phones home.
  There is no telemetry and no update check." That paragraph is what tells a
  reporter which findings matter, so it has to be rewritten in the same change
  rather than swept afterwards — the new text owes the reader what is fetched,
  from where, on whose consent, and how the download is verified. GHUB-0054
  extends this item's signing key to the artifacts a person downloads by hand,
  which is the other half of the same story.
  Answered (was waiting on the owner): (who generates and holds the Ed25519 release-signing key, and may it be added to the repo as a GitHub Actions secret?, 2026-11-04)
  Recommendation: you generate it on this machine with one command a session gives you, keep the private half offline (a password manager or a USB stick), and add it as a repository secret yourself, so no session ever holds it. Everything else -- the check, the release-notes offer, the in-tree verifier and the swap -- can be specced and built without the key, against a test key that is thrown away. The item is network-facing and replaces its own executable, so it gets a spec and its review before code.
  Spec docs/specs/GHUB-0043-self-update.md accepted 2026-11-04 after
  review-contract's two loops (14 verified findings, all fixed; loop log
  in docs/reviews/GHUB-0043-self-update-loop-log.md). Ready to build
  against a throwaway test key; key custody was then still waiting on the owner
  (above).
  Built 2026-11-04 against throwaway test keys only (RFC 8032's published
  test vectors, and a scratch key deleted after the release.yml dry run).
  Everything in the spec is in place and tested: the check, the offer, the
  in-tree verifier, the swap and relaunch, the release signing step, and
  CI's nm check that a default build has no update code. It stays
  in progress, not shipped, because src/update/updatekey.h is still empty:
  until the owner makes the key (Waiting-on above), every download is inert
  and no player sees any of it. Shipping it is then two steps: fill in
  updatekey.h and set the UPDATE_SIGNING_KEY secret, in one commit; then
  run INV-5's manual check on the second keyed release.
  Answered 2026-11-11: the owner generates and holds the key and sets
  the UPDATE_SIGNING_KEY secret; the private half never passes
  through a session. The owner sends the 32 public bytes for updatekey.h.
  Owner decided 2026-12-24: make the signing key now (session gives the
  command; owner keeps the private half, sends the public bytes).
  Downloads accepted only from github.com, as SECURITY.md promises.
  UPDATE_SIGNING_KEY usable by v* tags only (a GitHub environment). Keep
  the 1 MiB release-list cap. Lost or replaced key: next release signed
  with a new key and older copies download it by hand once; coordinate
  custody with the claude-config session, which backs up keys.
  2026-12-31: the updater now takes downloads from github.com only
  (d5639f3), as SECURITY.md promises. Still open: the owner makes the
  Ed25519 key, sets UPDATE_SIGNING_KEY in a GitHub environment limited
  to v* tags, and sends the 32 public bytes for src/update/updatekey.h;
  release.yml's signing job then names that environment.
  **Layman:** Games Hub checks GitHub for a newer release, shows the changelog for every version you have missed, and updates itself when you say yes.
  Kind: feature.
  Source: user-request-2026-08-20.

## 1.5.0 — Six more games

Asked for on 2026-11-10. The owner chose then to build these

before the five card games, and to have both Mahjongs and both

runner views.

The release may split if one game runs long. A game that is

ready does not wait for a slow one.

- ✅ [GHUB-0236] **Noughts and Crosses, against the computer or another person.**
  Two opponents, both chosen by the owner on 2026-11-10:
  - The computer, with an easy level that makes mistakes and a
    hard level that plays perfectly and never loses.
  - Two people taking turns at one machine.

  Large marks, and the winning line drawn through clearly. A rules
  core plus a view, like every game. The self-test can prove the
  hard level never loses by playing it against every line of play.
  Shipped 2026-11-11. src/noughts/: rules core plus view. You are always
  the crosses and who opens swaps every game. Easy, Hard and Two
  players, remembered under noughts/opponent. The self-test follows
  every best Hard move against every reply, whoever starts (16752 games,
  none lost), and was seen red with the search turned to pick its worst
  move.
  **Layman:** The three-in-a-row game on a three-by-three grid, against the computer or a friend at the same screen.
  Kind: feature.
  Source: user-request-2026-11-10.

- ✅ [GHUB-0237] **An original shoot-the-descending-wave game, scored for a high score.**
  The genre is free: rows of enemies step sideways and down, the
  player moves a cannon along the bottom and fires up, and shelters
  wear away. "Space Invaders" is a protected name and look, and the
  roadmap's standing rules list it to avoid.

  So this game has its own name, its own enemy shapes and its own
  sounds, drawn with QPainter and made by tools/make_sounds.py. It
  copies no sprite, colour scheme or march tune.

  Built for the owner: large, clearly outlined enemies and shots,
  an unhurried start, a pause key, and a high-score table that is
  saved. Not legal advice; a short check before a public release
  is cheap insurance.
  Shipped 2026-11-11 as Hold the Line (name chosen by the owner), in
  src/holdline/. Original species (jellyfish, manta, pod), mound
  shelters, a tuneless march thump; P pauses; the five best scores are
  saved under holdline/best_scores. The short legal check before a
  public release is still open.
  Short name check, 2026-11-11 (web search; not legal advice). Another
  computer game uses the phrase: "Hold the Line: The American
  Revolution" on Steam (app 657500), a turn-based wargame from
  Worthington Publishing's board game. A US mark "HOLD THE LINE"
  exists on Justia; its goods and owner were not visible. No
  shoot-the-wave game by that name was found. The look was made
  original at build time (own species, shelters, sounds).
  Answered (was waiting on the owner): (keep the name Hold the Line, or rename before a
  public release?, 2026-11-11). Recommendation: keep it. It is a common
  phrase, the other game is a different genre, and Games Hub is free;
  rename only if the owner wants no overlap at all.
  Answered 2026-11-11: the owner keeps the name Hold the Line. The
  Waiting-on above is closed.
  **Layman:** Rows of attackers march down the screen and you shoot them from a cannon at the bottom, chasing a high score.
  Kind: feature.
  Source: user-request-2026-11-10.

- ✅ [GHUB-0238] **Mahjong solitaire: clear the heap by matching free pairs.**
  A tile is free when nothing lies on it and one long side is
  open. Remove two free tiles that match. Clear the heap to win.

  The tiles are drawn with QPainter, large, and readable slowly:
  the owner reads by pattern, so each suit needs a shape that
  tells it apart without relying on small print or colour alone.
  Try layouts with a shot before choosing tile size.

  Deals should be solvable, so a game never ends stuck through
  bad luck alone. A hint and an undo key.
  Shipped 2026-11-11 as Mahjong Solitaire, src/mahjong/. Deals are built
  by playing the empty heap forward, so every deal clears; the self-test
  plays 300 deals and 100 shuffles back through the rules.
  **Layman:** Tiles are stacked in a heap; you remove matching pairs that are not covered until the heap is gone.
  Kind: feature.
  Source: user-request-2026-11-10.

- ✅ [GHUB-0239] **Four-player Mahjong against three computer players.**
  The traditional game: draw, discard, claim a discard for a set,
  and go out with four sets and a pair. Uses the tile art from
  GHUB-0238, so it comes after it.

  Owner's call, 2026-11-11: every rule set, chosen by the player,
    built in stages. This item ships Hong Kong rules and the rule-set
    chooser; Chinese Official and Japanese Riichi follow as their own
    items. American (NMJL) is left out: its hands come from a card the
    league reprints yearly and holds the copyright to. Full scoring:
    each win lists its features in words on the table and keeps
    running totals across hands. Like
  Canasta, the computer's pause is long enough to see what it did,
  and the last discard is written out in words on the table.
  Spec: docs/specs/GHUB-0239-four-player-mahjong.md (accepted
  2026-11-11; the owner kept the Hong Kong numbers, chose a
      full four-wind game by default and the Cards tab).
  Shipped 2026-11-11: Hong Kong rules, the rule-set chooser (one entry
  until GHUB-0243), full game by default with an East round in the menu,
  full scoring in words. Tiles and art shared with Mahjong Solitaire
  through mahjongtiles.* and mahjongart.*.
  **Layman:** The traditional table game: draw and discard tiles to build a winning hand before three computer players do.
  Kind: feature.
  Source: user-request-2026-11-10.
  Blocked-by: GHUB-0238.

- ✅ [GHUB-0240] **An endless runner through jungle ruins, seen side-on, scored for a high score.**
  Side-on: the runner moves left to right, and the player jumps
  and ducks over gaps, roots and traps. The pace rises the longer
  the run lasts. Score is distance plus coins, and the best scores
  are saved.

  The genre is free. It takes no name, character or look from any
  famous temple runner. Art is drawn with QPainter.

  Built for the owner: obstacles large and high-contrast, seen
  early enough to react, a gentle starting speed and a pause key.
  Shipped 2026-11-16 as Ruin Runner (name chosen by the owner; a web
  search found only small hobby projects of that name), in src/runner/.
  Roots, carved stones, pits and walls to duck under, each unlocked a
  little further into a run. Three hearts (owner's choice) with a
  moment's safety after a hit. Score is metres plus 5 a coin; five best
  scores under runner/best_scores. A badge at the right edge says jump
  or duck before an obstacle comes into view. The self-test runs a
  perfect pilot for four minutes on six seeds and fails on any hit,
  which is the proof every course can be cleared. New sounds: jump,
  coin, thud.
  **Layman:** Your runner dashes through ancient jungle ruins; jump and duck to survive as long as you can and beat your best distance.
  Kind: feature.
  Source: user-request-2026-11-10.

- ✅ [GHUB-0241] **The endless runner, seen from behind the runner across three lanes.**
  The owner asked for both views on 2026-11-10. Seen from behind,
  running into the screen along three lanes; the player switches
  lane, jumps and slides. Shares the scoring and saved high scores
  with GHUB-0240.

  Harder than the side-on view: depth is faked with QPainter
  perspective, and an obstacle must be readable while still far
  off. Prove the frame cost with --bench and the look with a shot
  before building the whole course.
  Shipped 2026-11-16 as Ruin Runner Lanes, its own Arcade tile (owner's
  choice of tile and name), in src/runner/lanecourse.*, laneview.* and
  laneart.*. Rows of one, two or three obstacles; a full row never holds a
  block, so every row leaves a way through. Blocks to go round, trunks and
  pits to jump, gateways to slide under. A sign under each lane shows what
  the next row holds (owner asked for these). Painted art after the owner
  asked for shop-ready graphics. Scores go into Ruin Runner's table through
  RunnerView::recordScore. The self-test's pilot runs four minutes on six
  seeds with no hit. --bench, 2026-11-16: about 6.4 ms a frame at
  1000x740, against about 1.6 to 2.1 for the side-on view.
  **Layman:** A second way to play the runner: from behind, running into the screen, switching between three lanes, jumping and sliding.
  Kind: feature.
  Source: user-request-2026-11-10.
  Blocked-by: GHUB-0240.

- ✅ [GHUB-0253] **Twisty Cube: twisty puzzles in six shapes, scrambled, then turned until each side is one colour.**
  The twisty-cube mechanism is free to use; its patents expired
  long ago. "Rubik's" is a registered trademark, so the game takes
  the name Twisty Cube (owner's choice, 2026-11-16) and no logo.
  Built after both runners (GHUB-0240, GHUB-0241) and before the
  Mahjong rule sets (owner, 2026-11-16).
  Art is drawn with QPainter.

  The cube is drawn in 3D and the view can be turned. Faces turn
  by keyboard and by dragging. A scramble, a move count, a timer,
  undo, and best times saved.

  Built for the owner: each colour also carries a shape or letter,
  so a face can be told apart without judging colour alone, and the
  stickers are large.
  More shapes (owner, 2026-11-16): a 2×2, 4×4 and 5×5 cube, a
  tetrahedron and a dodecahedron, beside the 3×3. Every one must be
  solvable. So a scramble is only ever real turns applied to a
  solved puzzle, never stickers recoloured, and the self-test plays
  each scramble's turns back in reverse to prove it solves. Shape
  names stay generic: "Pyraminx" and "Megaminx" are trademarks. On
  the 5×5 and the dodecahedron the stickers are small; check they
  can be read slowly before building the rest.
  Shipped 2026-11-18 as the Twisty Cube tile (Puzzle). The six shapes
  are 2×2, 3×3, 4×4, 5×5, Pyramid and 12 Sides. The owner checked the
  5×5 and 12 Sides pictures on 2026-11-18, then asked for the marks to
  lie on the sticker at its angle rather than face the player, and for
  better graphics. Marks now turn with their pieces. Stickers have
  gloss, a raised edge and a drop shadow, the puzzle casts a shadow
  shaped by its outline, turns snap into place, and a solve brings
  confetti.
  **Layman:** A colour cube puzzle like the famous one: it gets mixed up, and you twist its sides until every face is a single colour again.
  Kind: feature.
  Source: user-request-2026-11-16.

- ✅ [GHUB-0255] **Two clang-tidy findings that only a newer clang-tidy than CI's reports.**
  clang-tidy 23 reports the hub's filter values as statics whose
  construction may throw (cert-err58-cpp), and Hold the Line's Star
  leaving depth and phase uninitialised. CI pins clang-tidy 18, which
  reports neither. The filter values now live in function-local
  statics, as filterKey() already did; Star's fields default to 0.
  **Layman:** Tidies two small spots in the code that a newer checking tool flags, so the checks stay clean when CI upgrades.
  Kind: audit-fix.
  Source: clang-tidy-23-local-2026-11-16.
  Lanes: hub, holdline.

- ✅ [GHUB-0462] **Sea Battle: hide your fleet and hunt the computer's, square by square.**
  The pencil-and-paper game is free to use; "Battleship" is a registered
  trademark, so the name, box look and catchphrase stay out (see the
  standing rules at the end of this file).

  Two ten-by-ten grids and five ships each. Place ships by dragging or
  keyboard, turn them, or let the game place them. Easy fires at random
  and finishes a hit ship; Hard weighs where the ships left could lie.
  The computer never reads your hidden ships, and the self-test proves
  it. A switch gives one shot a turn, or one for each ship afloat.

  Built for the owner: large squares at 4K, hit and miss told apart by
  shape as well as colour, the last shot marked and said in words on the
  board, ships sunk listed beside it. Saves mid-game; options kept.
  **Layman:** The old pencil-and-paper ships game: place your ships, then take turns calling squares until one fleet is sunk.
  Kind: feature.
  Source: user-request-2026-12-22.

## 1.6.0 — Five more card games

The five agreed games ship together, in one release. That was the owner's call
on 2026-09-24.

The in-app rules come first, so every new game ships with its instructions.

- ✅ [GHUB-0016] **Every game explains its own rules, inside the app.**
  Fourteen
  games ship with no instructions anywhere — a player who has never met Reversi
  or Canasta has to leave the program to learn it. Give `GameView` a virtual
  returning the game's rules as rich text, so a game carries its explanation in
  its own directory and adding a game means writing its rules next to its code;
  the hub shows them in one shared dialog so they all look the same. Worth a
  short line on the *controls* too — which button, what a click on the stock
  does — because that is what a player actually gets stuck on. **Standing rule
  2 binds harder here than anywhere else in this file: rule text is exactly
  what a rulebook author owns, so every word is written fresh.** Medium, and
  most of it is writing rather than code.
  **Layman:** A Rules button that tells you how to play whichever game is on
  screen.
  Shipped 2026-11-04. GameView::rulesText() (rich text: aim, how it
  plays here, controls) on all fourteen games; Help -> How to play (F1)
  shows it in one shared window, larger under large play. The UI test
  fails any registered game with no rules or no headings. Text written
  fresh from each game's own code. Defects noticed while reading the
  code are filed as GHUB-0223..0233.
  Kind: doc.
  Source: user-request-2026-08-10.

- 📋 [GHUB-0011] **Gin Rummy, two-handed against the computer.**
  Knocking,
  deadwood, gin and undercut. Medium.
  **Layman:** The classic two-player rummy game.
  Kind: feature.
  Source: user-request-2026-08-10.

- 📋 [GHUB-0012] **Cribbage, two-handed, with the pegging board.**
  The crib and
  the show included. Medium.
  **Layman:** Cribbage, board and all.
  Kind: feature.
  Source: user-request-2026-08-10.

- 📋 [GHUB-0013] **Blackjack against a dealer.**
  Traditional twenty-one. Small.
  **Layman:** Twenty-one against the house.
  Kind: feature.
  Source: user-request-2026-08-10.

- 📋 [GHUB-0014] **Spades, four-handed partnership trick-taking with bidding.**
  Reuses the Hearts shape almost wholesale. Medium.
  **Layman:** Partnership card game where you bid how many tricks you will win.
  Kind: feature.
  Source: user-request-2026-08-10.

- 📋 [GHUB-0015] **TriPeaks, Golf and Yukon.**
  Three more solitaires, and the
  cheapest work on this page: they reuse the card engine and the drag-and-drop
  wholesale. Small each.
  **Layman:** Three more games of patience.
  Kind: feature.
  Source: user-request-2026-08-10.

## 1.7.0 — Poker and Bridge

Two more card tables against computer players, and a sharper Canasta

opponent. The memory check rides along because this release takes the

collection past twenty games. Owner's call, 2026-10-20.

- 📋 [GHUB-0036] **Poker against three computer players, with chips and betting.**
  Asked for 2026-08-19, after the owner noticed the collection has
  no poker. Clears the standing-rules test outright: poker's rules are
  public domain and "Poker" is a generic name, as are "five-card draw" and
  "Texas hold'em" (a place plus a game). Nothing here needs a new asset -
  the shared deck in cards/card.* and cards/cardart.* already draws
  everything a poker table shows.

  ALL THREE VARIANTS, and the player chooses. Owner's call, 2026-10-20:
    "Offer all versions please and leave it to the player to choose." Five-card draw
  is the smallest honest poker: one draw, two betting rounds, no shared
  cards, and it is the variant most people learn first. Texas hold'em is
  what most people now mean by the word, needs community cards and four
  betting rounds, and has far more written about its strategy for an AI to
  be measured against. Seven-card stud sits between them. The betting,
    the pot and the hand evaluator are shared; what differs is the deal
    and the number of betting rounds.

  What is genuinely new, and why this is bigger than another solitaire.
  None of the fourteen games has money in it, so a chip stack, a pot, side
  pots when someone is all-in, and a betting round that goes round until
  the bets are level are all new machinery. A hand evaluator that ranks
  any five of seven cards is new too, and is the one part with an exact
  right answer - it should be checked exhaustively in the selftest rather
  than by playing, the way chess move generation is checked by perft
  rather than by eye.

  The AI is the interesting half and the reason to give this room. Every
  other opponent here plays a game of complete or nearly complete
  information; poker is the first where the computer must bet on what it
  CANNOT see, and where bluffing is part of correct play rather than a
  flourish. Expect the four-rung ladder Canasta uses - and expect it to
  need canastaLevelsDiffer()'s treatment, each rung played against the one
  below it, because a poker AI that is merely described as harder is
  indistinguishable from one that is not.

  Legibility is a first-class constraint here, not a pass to be done
  afterwards. The owner is partially sighted and reads cards by their pip
  pattern, so the table must SAY what you hold - "two pair, kings and
  fours" in words under the hand, the way Canasta names the last discard -
  rather than leaving the player to read five cards and rank them. The
  same goes for the bet: what it costs to call, in figures, without
  arithmetic. Design that in from the start; GHUB-0017's per-game passes
  exist because it was not.

  Saving follows Chess's shape where it can: a hand in progress is a
  position plus a betting history, and the pack check that cardcodec's
  matchesPack does for the solitaires applies here too.

  Chips: BOTH, owner's call 2026-10-20. A game whose stacks reset, and a
    running bankroll kept across sessions. The owner added a tournament:
    "have a tournament version where you have a select number of starting
    individuals and each new table gets harder and harder as you
    progress." How the tournament and the bankroll relate is not yet
    settled; ask when this item is designed.
  **Layman:** A poker table against three computer opponents, with chips to bet and a hand that says in words what you are holding.
  Kind: feature.
  Source: user-request-2026-08-19.

- 📋 [GHUB-0059] **Bridge, with a computer partner and two computer opponents.**
  **Safe, and on the same footing as Canasta.** Rules cannot be copyrighted, which
  is this project's whole test, and Contract Bridge is a century old with no
  owner: no trademark is enforced on the name the way it is on Monopoly or
  Scrabble, and the game is played and published freely everywhere. The one thing
  that *is* owned is the wording — the WBF's Laws of Duplicate Bridge and the
  ACBL's publications are copyrighted as text — which is standing rule 2 and
  nothing new. Write the rules in our own words, as every other game here already
  does. Bridge is missing from the safe list in § Standing rules only because
  nobody had asked for it; Whist and Euchre, its immediate relatives, are both
  already on it.

  Two-thirds of it is already built. Trick-taking, following suit, and a trick
  resolved to a winner are the Hearts engine's shape; partnership scoring against
  a target is Canasta's. Neither is reusable as code, but both are proven designs
  in this codebase, and the AI approach is Canasta's rather than Chess's —
  judgement, not search, with the four levels played against each other rather
  than described, the way `canastaLevelsDiffer()` caught Hard being weaker than
  Medium.

  **The bidding is the game, and it is the risk.** An auction is a language, and a
  computer partner that bids badly makes the whole thing unplayable in a way a
  weak Hearts opponent never does — your partner's bid is information you are
  required to act on. Pick one simple published system, implement its opening
  bids, responses and basic conventions, and say plainly in the blurb which system
  it plays. A vague bidder is worse than a limited one.

  **The dummy is a UI shape nothing here has.** After the opening lead, declarer's
  partner lays their hand face up and declarer plays both. So one player controls
  two hands, one of them exposed, and when the human is dummy they watch a hand
  they can see being played by someone else. Every other game in the collection is
  one hand, one player.

  **Size it before building it, because this is the densest screen in the
  collection and it is the thing most likely to sink it.** Four hands of thirteen,
  a bidding history, a contract, a trick in progress and an exposed dummy —
  against `HubWindow::kFitsBesideYourWork` at 960 wide, and against
  `CardArt::kFaceMinWidth` (46), below which a card has no face at all. Canasta
  already sits at 900 wide with 60 pixels of headroom and needed a whole
  legibility pass of its own (GHUB-0038) to get there. The owner reads cards by
  their pip pattern rather than the corner index, so thirteen fanned cards at a
  readable width is a hard constraint, not a layout preference. Work out whether
  the hand fits at all before any engine is written; if it does not, the answer is
  a different presentation rather than smaller cards.

  Rubber bridge rather than duplicate: duplicate scoring compares your result
  against other tables playing the same deal, and there are no other tables in a
  single-player game.
  **Layman:** The classic four-player partnership card game — you and a computer partner against two others.
  Kind: feature.
  Source: user-request-2026-08-20.

## 1.8.0 — Play against a person

The largest item on this roadmap gets a release of its own, so it

holds nothing else back. Owner's call, 2026-10-20.

- 📋 [GHUB-0080] **Play against another person — same machine, same network, or over the internet — with Windows and Linux in the same game.**
  Large, and deliberately filed rather than started. What follows is
  what is already known so a later session does not re-derive it.

  **Scope is the five games that already have an opponent, and only
  those.** Owner's call, 2026-08-20. Chess, Reversi, Draughts and
  Hearts have one computer player; Canasta has three. In each of them
  a human simply takes a seat the game already deals with, which is
  what makes the work tractable.

  **The other nine are out of scope and are not a later phase.** The
  four solitaires, Sudoku, Minesweeper, Snake, 2048 and Pinball are
  single-player by design: a second player there would mean inventing
  a mode that does not exist (shared board, race, best-of-three on
  score), which is a game-design question rather than a networking
  one. Do not carry them along "for completeness".

  **Cross-platform dealing is already solved for these five, and
  narrowing the scope is what solved it.** Measured 2026-08-20. A seed
  does not mean the same deal on two compilers -- the standard pins
  what std::mt19937 emits but not how std::shuffle consumes it, so
  libstdc++ and MSVC deal different hands from identical state, which
  this project found the hard way when Canasta's AI ladder passed on
  Linux and failed on the Windows runner with no engine change.

  The fix already exists where it is needed. Hearts and Canasta are
  the only two in-scope games that deal at all, and both go through
  cards/card.cpp's hand-written Fisher-Yates
  (heartsengine.cpp:52, canastaengine.cpp:457). The two remaining
  std::shuffle sites are sudokugrid.cpp and minefield.cpp -- Sudoku
  and Minesweeper, both out of scope. Chess, Reversi and Draughts hold
  one mt19937 each and all three are inside the AI, picking among
  near-equal moves; no AI runs in a human-versus-human game, and
  nothing about it is shared state.

  So the RNG hazard CLAUDE.md documents does not reach this work. It
  would return the moment an out-of-scope game was added, which is one
  more reason the scope line is worth holding.

  **Send moves, not positions.** Chess already saves its game as the
  move list and replays it through ChessGame::play(), which rebuilds
  the board, the undo stack and the threefold-repetition keys from
  one list -- and every move is re-checked against legalMoves() on
  the way in, so a move the build would not play is refused rather
  than half-applied. That is exactly the shape a wire protocol wants,
  and it is the shape to prefer where a game offers the choice.
  Canasta cannot do it (no move log, so its engine serialises
  directly), which is why the two look different.

  **The security cost is real and lands on code that has never seen a
  stranger.** Today restoreState() only ever reads bytes this app
  wrote. Networked play means parsing input from an untrusted peer,
  and GHUB-0052 already records ten hand-audited parsers with nothing
  but hands checking them. Fuzzing those is close to a prerequisite
  rather than a nice-to-have, and SECURITY.md would need to say what
  the app does and does not accept over a socket.

  **A wire protocol is a new breaking surface.** See
  docs/standards/versioning-overrides.md section 1 -- it would join
  the saved game, the settings store and the command line, and
  changing it after two people have installed different versions is
  the thing a version number exists to warn about.

  **Nothing in the tree is networked.** No QTcpSocket, no QNetwork
  anything, and Qt6::Network is not linked. That is a clean start
  rather than a problem, but it means CMakeLists.txt, the AppImage
  bundle and the Windows zip all grow, and the release smoke tests
  would want something to say about it.

  **Pacing is a design constraint here, not a preference.** The
  computer pauses nearly a second on purpose because the owner reads
  a card by its pip pattern and needs time. A human opponent will not
  wait, so no move clock by default, and the on-surface captions
  added under GHUB-0071 -- what was just played, whose turn it is --
  matter more with a person on the other end, not less.

  **Three decisions needed before any of this is scoped, and they
  change the work completely:**

  1. What "local" means -- two people at one keyboard (hot-seat, no
     networking at all, much the cheapest and worth doing first), or
     two machines on a home network.
  2. How two machines find each other over the internet -- a typed
     IP and port forwarding, which is free and most people cannot do;
     or a relay/matchmaking service, which works and is an ongoing
     cost and an operational burden for a project shipped as an
     AppImage and a zip.
  3. Whether a disconnected game is abandoned, resumable, or handed
     to the AI.

  Suggested order if it goes ahead: hot-seat first (proves the games
  can take a second human at all, no network, no security surface),
  then direct connection on a LAN, then the internet question. Each
  of those is its own bullet under this section when it is picked up.
  Filed 2026-08-20 on the owner's request, for later. Not started,
  and the three decisions listed above are what a session picking
  this up should ask before scoping anything.
  **Layman:** Play Chess or Hearts against a real person instead of the computer, whether they are sitting beside you or on the other side of the world, and it should not matter which system either of you uses.
  Kind: feature.
  Source: user-request-2026-08-20.

## Unscheduled

Work not promised to any release. Each item names what it waits on in its own
text: an owner decision, a measurement, or a better approach than the one tried.

- 🚫 [GHUB-0197] **On a dark desktop theme the hub's toolbar and menu bar are close to unreadable.**
  Seen in a demo video recorded by the demoreel session on a private
  virtual display with a dark palette, at 1600x1000, and confirmed from
  its frame at 2 s. The hub's own tile grid is drawn in fixed dark colours
  and reads well. The Qt-styled chrome around it does not:
  - the toolbar's "Sound" button text is mid-grey on dark grey;
  - the text-size toggle beside it shows only its magnifier icon, with no
    "Normal" label visible;
  - the menu bar's "Help" is not visible at all.
  The same build photographed with --shot (offscreen, light palette)
  shows all three clearly, so the fault follows the desktop palette. The
  owner reads the screen partially sighted, so this is a legibility
  defect, not polish.

  Also seen, and not yet explained: the Spider tile carries the
  highlighted border before any input, while the pointer sits elsewhere.
  The offscreen --shot highlights Chess instead. Find out what the border
  means (focus, hover or last played) before treating it as a fault.

  To reproduce: run the hub under a dark Qt palette (a dark KDE colour
  scheme, or QT_QPA_PLATFORMTHEME unset on a display whose palette is
  dark). --shot always uses the offscreen light palette, so it cannot
  show this.

  Re-record command (from demoreel-df): demoreel record -o
  games-hub-demo.mp4 -d 2 -s 1600x1000 --cursor -a 'wait 3' -a 'move 789
  432' -a 'wait 1' -a 'click' -a 'wait 4' -a 'key Escape' -a 'wait 2' --
  env XDG_CONFIG_HOME=(empty dir) PULSE_SERVER=unix:/nonexistent
  build/gameshub
  Dropped (2026-09-25), owner's call: not a fault in the app.
  Reproduced on a private Xvfb display, same build, same size. With the
  owner's real config (Breeze Dark in ~/.config/kdeglobals) the toolbar
  and menu bar read clearly: Help, Sound and Normal are all light on
  dark. With XDG_CONFIG_HOME pointed at an empty directory, as the
  recording did, the window background stays dark but the text colours
  fall back to light-theme ones. That mixed palette is the recording's,
  not the desktop's. The app sets no colours on its chrome.
  The Spider highlight is hover: a fresh Xvfb puts the pointer at the
  screen centre, which at 1600x1000 lies inside the Spider tile.
  Passed to the demoreel session: a scratch config needs a copy of
  kdeglobals, or Qt recordings come out half-dark.
  **Layman:** With a dark desktop theme, the Sound button is grey on grey, the text-size button loses its words, and the Help menu disappears.
  Kind: accessibility.
  Source: demoreel-df recording, 2026-09-25.

- ✅ [GHUB-0199] **The release workflow titles every release "Games X.Y.Z" and never reads the Theme line.**
  CLAUDE.md § Releasing (owner's call 2026-09-08) says a `**Theme:**`
  line becomes the release title, "1.1.0 — Play without a mouse". But
  release.yml's Publish step hard-codes --title "Games $VERSION", and
  cut-release only verifies a release a workflow published. 1.1.0 was
  retitled by hand with gh release edit. Fix: have the Publish step read
  the Theme line out of the notes it already extracts, and fall back to
  the plain title when there is none.
  Resolved (2026-09-27): the Publish step reads the Theme line from the
  notes it extracts and titles the release "X.Y.Z — <theme>", keeping
  "Games X.Y.Z" when a section has none. Checked against the 1.1.0 and
  1.0.0 sections; actionlint, yamllint and zizmor clean. First exercised
  by the next tag.
  **Layman:** Each release is supposed to carry a name as well as a number, and the automatic publishing step leaves the name off.
  Kind: fix.
  Source: in-session-2026-09-27.

- ✅ [GHUB-0202] **The pre-push hook gates the working tree, not the pushed commits, and a docs-only push skips the documentation checks.**
  ~/.claude/standards/local-gate.md section 2.1 (binding from 2026-09-28,
  and on this hook's next edit) asks a hook of its own for four things.
  Item 1, the secret scan, landed 2026-10-07 for this machine only; since
  claude-config's 5fba684 (2026-10-08) an item met in part is still missing,
  so item 1 stays open until the clone case below is done. And any edit that
  changes what the hook runs must now land at least one missing check. Still
  owed: item 2, gate the
  pushed commits rather than the working tree (section 5); item 3, run the
  documentation checks on a docs-only push (section 6), where today it runs
  the workflow linters only; item 4, skip completely only on section 7's
  conditions. And a clone without ~/.claude gets no scan: section 2.1 wants
  the hook to call gitleaks itself there. The standard's recommended route is
  to replace .githooks/pre-push with the skeleton's shim that execs the
  shared hook, set ants.gate.command to scripts/local-ci.sh, and use
  ants.gate.docsCommand / ants.gate.inPlace. tests/pre-push-test.sh asserts
  the current hook's arms and would change with it, as would CLAUDE.md's
  pipeline section.
  Resolved (2026-10-08): .githooks/pre-push is now the skeleton's shim,
  handing every push to ~/.claude/githooks/pre-push, so local-gate.md
  section 2.1 no longer binds (a shim is not a hook of its own). That hook
  scans and gates the PUSHED commits (in place on a clean tree at HEAD,
  otherwise a fresh checkout), and this project's settings are committed in
  .ants/gate.conf. scripts/setup-hooks.sh is the one step a clone runs.
  local-ci.sh now declares its skipped legs, so no partial run is recorded
  as a full pass. A clone without ~/.claude gets no scan and no gate and is
  told so. Item 3, a real documentation check, is split out as GHUB-0208.
  **Layman:** The check that runs before every upload tests whatever is on disk rather than exactly what is being uploaded.
  Kind: chore.
  Source: claude-config-request-2026-09-28.
  Lanes: ci.

- ✅ [GHUB-0203] **Take the rest of local-gate.md section 9's CI speed-ups that fit: sanitizers nightly, cache pruning, sized parallelism.**
  Job timeouts landed 2026-10-07 (cold jobs measured at 5 minutes or less
  over the last six green runs of each workflow; 30 on builds, 10 on lint,
  verify and publish). Still to weigh, each measured before and after, one
  lever per change: the ASan/UBSan fuzz leg nightly and on demand rather
  than per push (it is about 1-2 minutes today, so the saving is small);
  caches saved with if: always(), one key prefix per job, pruned after save;
  ccache sloppiness and base_dir (CI has no ccache today); ctest -j sized
  from runner memory. Local ctest -j was measured with no gain (see
  GHUB-0069's handoff). Reply to the claude-config session with the
  timings and any row that did not fit.
  2026-10-15, lever 1 (d791549): clang-tidy split across two runners,
  largest file first. Before, the last three green runs: tidy job 223-251s,
  whole run 251-258s. After, run 38773461889: tidy halves 190s and 148s;
  whole run 286s, because Windows took 282s (configure 60s against 15-32s
  before), so Windows now gates. Dropped, with reasons for the reply:
  sanitizers nightly (never the slowest job, and it caught a real bug per
  push); ctest -j (uitest is about 98s of 112s locally). Next: ccache on the
  build legs.
  2026-10-15, lever 2 committed as 4020220 (ccache on the build legs,
  Windows zip v4.14.1 checksummed), not yet pushed. To close: push it;
  the first CI run fills the cache (cold), the second is the measurement
  -- compare Windows and Linux Build steps and whole-run wall time against
  lever 1's numbers above. Then send the claude-config session the
  before/after timings and the two dropped rows, and flip this shipped.
  2026-10-19, lever 2 measured on run 39251233066 (pushed ecb2245).
  Attempt 1, cold (no ccache yet): Linux Build 50s, Windows Build 110s,
  whole run 248s. Attempt 2, a re-run reading attempt 1's cache: Linux
  Build 3s and Windows Build 3s (against 43s and 89s for lever 1); whole
  run 134s against 286s. Windows no longer gates; clang-tidy (1) does,
  at 134s. Caveats: one sample each. The re-run hit its own exact key
  and changed no source, so it is the best case; a real push restores
  through the key prefix and recompiles what it touched. The tidy halves
  also ran faster (134s and 128s) with no change of ours: runner variance.
  Reported to the claude-config session with the two dropped rows.
  **Layman:** Make the automatic checks on GitHub faster without skipping any of them.
  Kind: perf.
  Source: claude-config-request-2026-09-28.
  Lanes: ci.

- ✅ [GHUB-0204] **Spider's run-harvest UI check fails under heavy machine load.**
  tests/uitest.cpp gives the thirteen staggered cards of a completed run a
  fixed pump(3000) of wall-clock time, then asserts none is still flying and
  no timer is left. On 2026-10-07, at a load average of about 25, one direct
  uitest run failed both checks; ctest just before and three reruns after all
  passed. Fix: wait on the condition with a generous deadline, as the
  GHUB-0201 check waits on flightsInTheAir(), rather than a fixed sleep.
  Resolved (2026-10-08): the check waits until the run has landed and the
  flight timer has stopped, with a 20 s ceiling, instead of pump(3000).
  Not reproduced on demand: four contended copies on one core did not
  trip it, so the cause rests on the code (one fixed step per tick).
  **Layman:** One Spider test can fail when the computer is very busy, even though the game is fine.
  Kind: test.
  Source: in-session-2026-10-07.
  Lanes: spider, tests.

- ✅ [GHUB-0205] **settle() returns at once for every game but Canasta, because only Canasta reports its animation as pending.**
  GameView::hasPendingAnimation() defaults to false and only CanastaView
  overrides it, so settle() in tests/uitest.cpp returns true immediately
  while FreeCell cards are still in flight. Found writing the GHUB-0201
  check, which waits on flightsInTheAir() instead. Decide whether the card
  games should report their flights there, and check what --bench's
  "at rest" readings were taken against.
  Resolved (2026-10-08): Klondike, Spider and FreeCell now answer
  hasPendingAnimation() from m_flights, as Canasta does, so settle() waits
  for their cards. The app never consults it (GHUB-0137), so play is
  unchanged. --bench is unaffected: its Klondike and FreeCell readings are
  fresh deals with nothing in the air (these games fly cards only on a
  move), and Canasta's "at rest" already used Canasta's own answer. The
  three flight checks in tests/uitest.cpp now assert it and wait via
  settle() instead of pump(1200) and two hand loops; red before the fix
  (4 new checks failing, plus the landings settle() returned early on),
  green after. docs/design.md's "Canasta is the only one" corrected.
  Not done, for the owner: design.md section Cards still requires the
  override only of "a game whose deal animates". Widening it to any game
  that flies cards would make a fifth such game report too, but it is a
  direction change and owes review-contract first.
  Owner's call (2026-10-08): widen design.md section Cards when the
  next card game is added, not now. That change owes review-contract.
  **Layman:** A test helper meant to wait for cards to stop moving does not actually wait in most games.
  Kind: test.
  Source: in-session-2026-10-07.
  Lanes: tests, freecell, klondike, spider.

- ✅ [GHUB-0206] **Other UI checks wait a fixed wall-clock time and could flake under load like GHUB-0204.**
  tests/uitest.cpp has several pump(1200..2500) calls, most letting a
  computer opponent reply, then asserting on the result. GHUB-0204 showed a
  fixed wait can be missed on a loaded machine. None has been seen to fail.
  Offered to the owner 2026-10-08, not yet answered: decide whether to
  convert them to wait-on-condition, as GHUB-0204 did.
  Progress (2026-10-08, after GHUB-0205): settle() now waits for cards
  in the air in every game that flies them, and Klondike's pump(1200) was
  converted with GHUB-0205. It does NOT wait for a computer's thinking
  pause: Canasta's animating() is flights only by design (docs/design.md),
  and no other game overrides hasPendingAnimation(). So the remaining
  waits, mostly for the computer's reply, need a condition on game state
  (whose turn it is), not settle().
  Resolved (2026-10-08, owner said convert): a pumpUntil(condition,
  budget) helper beside settle(). Chess, Reversi and Draughts wait for
  turnLight().seat to come back to 0 instead of pump(1500); Canasta's
  draws wait with settle(), its throw waits for the turn to pass the
  first computer, and the "stretch of the hand" loop plays 3 real turns,
  each waiting for your turn and the landing, instead of 12 timed clicks
  (most of which landed on a computer's turn: the stock fell 58 -> 52
  before, 61 -> 49 after). The chess churn waits on the global thread
  pool instead of pump(2500). Six new checks. Red: with chess's think
  delay raised to 2000 ms the old pump(1500) failed "the engine answers
  the player's move"; the new waits pass. Left as they are: the autosave
  pause (the interval is the subject) and the short pumps after a
  restore or an undo, which wait on nothing slow.
  **Layman:** Some tests wait a set time for the computer opponent instead of waiting until it has actually moved, so a busy computer could fail them.
  Kind: test.
  Source: in-session-2026-10-08.
  Lanes: tests.

- ✅ [GHUB-0207] **The Sudoku solved-mark check fails on this machine against 13 font families.**
  gameshub_uitest FAILs "sudoku: the solved mark fits its cell third in
  every font tried, however tall that font draws a digit" on clean master
  (d6d7015), 2026-10-08; GHUB-0205's run earlier the same day was 990
  PASS, 0 FAIL. /usr/share/fonts/truetype changed that day, so a newly
  installed font is the likely cause, unverified. Find which family fails,
  then decide whether the code is wrong for that font or the check
  asserts something the platform supplies (code-traps.md's rule).
  Resolved (2026-10-08): one family failed, not 13 (13 is how many
  the check samples). Noto Sans CJK JP draws digits 10 px tall on a 9 px
  em at 7 pt, so in the smallest cell even the floor size overruns the
  85% share, though it stays inside its third. The font dates from 2024;
  the fontconfig index rebuilt that day most likely moved the sample onto
  it (unverified). The code is right: the floor keeps large-play marks no
  smaller than plain play. The check asserted what the platform supplies,
  so a font too tall at the floor is now reported, a misfit above the
  floor still fails, and a new check asserts no mark goes below the floor.
  Each red under a code mutation, green on the real code: uitest 997 PASS,
  0 FAIL; ctest 11/11.
  **Layman:** A screen test about the size of Sudoku's pencil marks started failing on this computer, probably because a font was installed or updated today.
  Kind: test.
  Source: in-session-2026-10-08.
  Lanes: tests, sudoku.

- ✅ [GHUB-0208] **A documentation-only push runs no documentation check, only the workflow linters.**
  Split from GHUB-0202, whose item 3 this was. ~/.claude/standards/local-gate.md
  section 6 asks a docs-only push to run the documentation checks, and where
  the pipeline has none, to add the cheapest real one, such as a link check.
  Today the hook's docs mode is local-ci.sh --lint, the workflow linters, and
  ci.yml's paths-ignore skips a docs-only push entirely, so neither side
  checks any prose. Section 3 wants the check in ci.yml so local-ci.sh runs
  it rather than a second copy, which makes this a workflow change: a job
  that runs on docs pushes, and a STEP_RULES entry for any tool it installs.
  Shipped 2026-10-15. scripts/doc-refs-check.py checks every relative link
  (and its heading anchor) in tracked markdown, and every backticked repo
  path in living documents; records (CHANGELOG, ROADMAP, docs/reviews,
  dated reviews) are link-checked only. A link check alone would have
  covered four links; the paths add about two hundred. Runs in a new
  docs.yml with no paths filter, because ci.yml's paths-ignore skips a
  docs push entirely; local-ci.sh reads docs.yml beside ci.yml and its
  --lint mode runs the lint and docs jobs. Proved red on a planted missing
  file, missing anchor and missing path, and on an unknown job.
  **Layman:** When only the written docs change, nothing checks the docs themselves, such as whether their links still work.
  Kind: chore.
  Source: in-session-2026-10-08.
  Lanes: ci.
  Splits-from: GHUB-0202.

- ✅ [GHUB-0211] **The 1.1.0 roadmap section still calls itself the next release.**
  Section "1.1.0 — Play without a mouse" says "The next release";
  1.1.0 shipped 2026-09-27. Amend its intro through roadmap_log.
  **Layman:** A heading in the plan still says 1.1.0 is coming, though it came out on 2026-09-27.
  Kind: doc-fix.
  Source: in-session-2026-10-15.

- 📋 [GHUB-0214] **A tutorial round you can choose, that plays a game with you and explains every step.**
  The owner's request (2026-10-20): to help people learn a game, offer
  a tutorial round or two that plays with the player while explaining
  what is being done and what to do. It is separate from the game: a
  player chooses it to learn, and it never replaces or alters normal
  play.

  Related to GHUB-0016 (each game explains its rules in a written page).
  This is the guided, hands-on half; the two should share one source of
  rule explanations rather than say the same thing twice.

  Owner's standing constraints apply: the explanation goes on the play
  surface, not the status bar (which is not read), and it must be
  readable slowly.

  Open for design time: which games get one first; whether the
  tutorial deals a fixed, hand-built position so every lesson shows the
  moves it means to; how the player steps through it (wait for the
  right move, or press to go on); and whether it is one shared
  mechanism every game plugs into.
  **Layman:** Pick "Learn to play" and the game plays a round or two alongside you, saying what is happening and what you should do next.
  Kind: feature.
  Source: user-request-2026-10-20.

- 📋 [GHUB-0215] **The computer plays to the situation, not just the position in front of it.**
  Owner's request, 2026-10-21: "The more context aware the computer
  is when playing games, the more fun it will be." Asked which kinds
  of awareness matter; the owner picked all four:
  1. Reads the score: plays safe when ahead, takes risks when behind.
  2. Remembers what has been played (Hearts, Canasta): tracks the
     cards that are gone and plays around them.
  3. Works with its partner (Canasta): notices what the partner is
     collecting and helps.
  4. Adjusts to how you play: eases off after a run of losses, pushes
     harder when you win easily, so games stay close.
  Games with a computer opponent: Chess, Reversi, Draughts, Hearts,
  Canasta. Not designed yet. Open questions: which game first; whether
  4 is its own setting or replaces the fixed difficulty levels; how a
  self-test proves each one (a hand-built position per behaviour, as
  tests.md recommends, rather than the strength ladder, which cannot
  separate a small change from noise).
  **Layman:** The computer opponents notice the score, remember what has been played, help their partner and adjust to how you play, so games feel more like playing a person.
  Kind: enhancement.
  Source: user-request-2026-10-21.

- ✅ [GHUB-0220] **A resumed Hearts game can come back to an empty table with every score at nought.**
  Seen 2026-10-29 while photographing GHUB-0062: a scratch copy of
  the owner's settings, `--shot --game hearts`, showed the table with
  no cards, North, West and East at (0), Pass 3 Cards greyed and Next
  Hand live. The installed 6de01c2 build shows the same, so GHUB-0062
  did not cause it. Unknown: whether the save is a finished hand
  waiting on Next Hand (then the scores should not all be nought) or
  a restore that dropped the hand. Start from heartsview.cpp's
  saveState() and restoreState() against that save.
  Resolved 2026-10-29. The save was a finished hand waiting on Next Hand,
  and its scores were intact (18, 0, 0, 8). The "(0)" beside each name
  is the cards in hand, which is none between hands. The scores showed
  only in the status bar and the Hand over box, and a save made after
  the box closed restores without it. Fixed by a score panel on the
  table whenever a hand or game is over (owner's choice, 2026-10-29).
  **Layman:** Opening Hearts from where you left it showed no cards and all scores at zero, with only Next Hand to press.
  Kind: investigate.
  Source: in-session-2026-10-29.

- ✅ [GHUB-0210] **Remove the v1.1.0 trailer worktree once the trailer is approved.**
  `build-v110/` holds a registered git worktree at tag v1.1.0
  (`build-v110/wt`), its build, and the clip script, kept for
  re-takes. Remove with `git worktree remove build-v110/wt`, then
  the folder. Clips went to /mnt/Games/Trailers/incoming/games-hub/.
  Done 2026-11-04, after the website session confirmed (msg 1188) the
  trailer was approved 2026-10-16 and needs no re-takes. Worktree
  build-v110/wt removed (it was clean, at v1.1.0's commit 11740fe, so
  the tag still holds it), and its build deleted. The files with no
  other copy -- rec-all.sh, build.log, cfg/, rec/, shots/, data/ and
  verify/ -- were copied first to .archive/trailer-v1.1.0/ (ignored by
  git) and the copies diffed before build-v110/ was removed.
  **Layman:** Tidy away the copy of the old version used to film the trailer, once the website session says the clips are fine.
  Kind: chore.
  Source: in-session-2026-10-15.

- ✅ [GHUB-0222] **Reversi's "a finished light asks for none at all" check counted the board's own animation against the light.**
  It failed the Windows leg of the v1.3.0 release run (2026-11-04) and
  twice locally that day, each time in a run where earlier checks had
  already failed. The next check, that the view's timers have all
  stopped, passed every time, so whatever repainted had finished inside
  the 250 ms counting window. Most likely the computer's discs still
  turning over after the light reached full. The check now waits for
  every timer on the view to stop, under the same deadline the light
  gets, before it counts; a light that never stops still fails both
  checks. A failing count now prints the repaints and running timers.
  Cause inferred from the passing timer check, not observed directly.
  **Layman:** One Reversi test failed now and then on a busy computer, which stopped the 1.3.0 downloads being published.
  Kind: test.
  Source: in-session-2026-11-04.

- ✅ [GHUB-0223] **Sudoku cannot be played with the mouse alone.**
  Reported by the GHUB-0016 rules writer from reading the code:
  SudokuView::mousePressEvent only selects a square and there is no
  on-screen digit pad, so every digit needs the keyboard. Every other
  game here plays with either. Verify by playing before designing a
  fix (a row of digit buttons under the grid is the obvious shape).
  Confirmed in code and built 2026-11-04, owner's call the same day: a
  row of digit keys 1-9 and Erase under the grid. Click a square, then
  a key; keys go through enter(), so pencil mode works. UI checks at
  three window sizes red first (stub pad), green after; shots checked at
  560x640 and at 340x460 with large play. Real mouse play is by eye
  only.
  **Layman:** In Sudoku the mouse only picks a square; there is no way to put a number in without the keyboard.
  Kind: accessibility.
  Source: in-session-2026-11-04 (found while writing GHUB-0016's rules; unverified).

- ✅ [GHUB-0224] **Sudoku's pencil notes can change unseen under a written digit.**
  Reported from reading the code, unverified: in pencil mode, typing
  on a square holding your digit edits its notes, but paintEvent skips
  notes when a digit is present, and set(..., 0) keeps notes on
  purpose, so they reappear when the digit is cleared.
  Confirmed and fixed 2026-11-04: SudokuGrid::toggleMark refuses a
  square holding a digit, and pencil mode there does nothing and makes
  no sound. Three self-test checks red first, green after. How to play
  says so.
  **Layman:** In Sudoku, notes typed on a square that already holds a number are hidden, then reappear later.
  Kind: fix.
  Source: in-session-2026-11-04 (found while writing GHUB-0016's rules; unverified).

- ✅ [GHUB-0225] **Minesweeper's clock can start on a click that dug nothing.**
  Reported from reading the code, unverified: digAt starts the clock
  before reveal(), so a left click on a flagged square before any real
  dig starts timing without laying the mines.
  Confirmed and fixed 2026-11-04: digAt now starts the clock only when
  the dig changed the field. A UI check was red first (one timer running
  after digging a flag), green after; refresh() runs after every dig and
  stops the clock on a win or loss, so an instant first-dig win is still
  timed correctly.
  **Layman:** Clicking a flagged square before the first real dig starts the timer early.
  Kind: fix.
  Source: in-session-2026-11-04 (found while writing GHUB-0016's rules; unverified).

- ✅ [GHUB-0226] **P means Pause in Minesweeper and Pencil in Sudoku, whose Pause has no key.**
  A consistency question, not a fault. Found while writing the
  controls half of GHUB-0016's rules texts. Changing a shortcut is a
  breaking surface under docs/standards/versioning-overrides.md, so
  this is a decision before it is a change.
  Answered 2026-11-11: P pauses in every game; Sudoku's pencil marks
  move to N (Notes). A breaking shortcut change under
  docs/standards/versioning-overrides.md, so the CHANGELOG says so.
  Shipped 2026-11-11: Sudoku's Pause takes P and Pencil takes N; How
  to Play, README and CHANGELOG say so. A uitest check pins both keys.
  A keyboard shortcut is a breaking surface (versioning-overrides § 1),
  so the next release is 2.0.0, not 1.5.0. The owner chose to ship it
  that way, 2026-11-11.
  **Layman:** The same key does different things in two games, and Sudoku's pause has no key at all.
  Kind: ux.
  Source: in-session-2026-11-04 (found while writing GHUB-0016's rules; unverified).

- ✅ [GHUB-0227] **Chess, Reversi and Draughts break ties with std::random_device, out of --seed's reach.**
  Reported from reading the code, unverified: the three board-game
  AIs break ties between equal moves with std::random_device rather
  than dealSeed(), which .claude/rules/shots.md says new randomness
  should use. Matters for any shot or check that pins --seed and plays
  the computer's turns.
  Confirmed and fixed 2026-11-04: each chooser draws a local mt19937
  from dealSeed() as its search starts and picks with rng() % n; the
  pinned dealSeed() sequence is now behind a mutex, since the AIs draw
  from worker threads. Self-test checks for all three games red first,
  green after. Not player-visible, so no changelog entry.
  **Layman:** The computer's choice between equally good moves ignores the seed, so two runs with one seed can differ.
  Kind: test.
  Source: in-session-2026-11-04 (found while writing GHUB-0016's rules; unverified).

- ✅ [GHUB-0228] **Klondike's score can be raised without limit by moving one card back and forth.**
  Reported from reading the code, unverified: dropOnTableau gives +5
  for a card taken from a foundation back to a column, and returning it
  scores +10 again, so the score -- and the stored best -- can be
  pumped. Check how standard scoring treats this and whether the
  stored best needs a reset once fixed.
  Confirmed and fixed 2026-11-04, wider than reported: a run moved
  between two columns that both took it also scored +5 each way. Now
  scored by source: waste to column +5, column to column 0, foundation
  to column -15 (kScoreFromFoundation), floored at 0. Self-test
  klondikeScoreCannotBePumped was red first (round trip 100 -> 115;
  column shuffle +10), green after. Stored bests already inflated cannot
  be told apart and are left alone.
  **Layman:** In Solitaire you can earn points forever by moving a card down from a finished pile and back up.
  Kind: fix.
  Source: in-session-2026-11-04 (found while writing GHUB-0016's rules; unverified).

- ✅ [GHUB-0229] **Spider's suit-count switch redeals without settling the old deal.**
  Reported from reading the code, unverified: the 1 Suit / 2 Suits / 4
  Suits handler in SpiderView::buildActions redeals itself instead of
  through dealTable(), so it skips settleForChange(), never resets
  m_resumed, and plays no deal animation. Look at what the player sees
  before changing it.
  Confirmed and fixed 2026-11-04: the suit switch now calls dealTable()
  then launchDeal(), the same path as New Game, so it settles the old
  deal, clears m_resumed and animates. Two UI checks red first, green
  after.
  **Layman:** Changing Spider's number of suits mid-deal may leave cards flying from the old deal.
  Kind: fix.
  Source: in-session-2026-11-04 (found while writing GHUB-0016's rules; unverified).

- ✅ [GHUB-0230] **Snake's Pause button gets out of step with the game.**
  Reported from reading the code, unverified: New Game does not untick
  Pause, so after pause then New Game the button stays ticked while the
  snake runs and the next Space only unticks it. activate() also
  restarts a paused game on return to Snake with Pause still ticked.
  Arrow keys pressed while paused are queued (up to two) and run on
  resume, which may surprise a slow reader.
  Confirmed and fixed 2026-11-04: newGame() unticks Pause; activate()
  does not restart a game the player paused; direction keys are ignored
  while paused. Three UI checks red first, green after. Snake's How to
  play text updated to match.
  **Layman:** In Snake, after pausing and starting a new game, the Pause button stays pressed while the snake runs.
  Kind: fix.
  Source: in-session-2026-11-04 (found while writing GHUB-0016's rules; unverified).

- ✅ [GHUB-0231] **2048 records the best score at the stuck moment, before an Undo can change it.**
  Reported from reading the code, unverified: undo() clears
  m_finished, but the best score was recorded when the board stuck and
  the stuck box shows again. Decide whether a best should wait for a
  game that can no longer be undone.
  Owner's call 2026-11-04: the best is saved as the score passes it,
  as the status line already showed it; Undo and New Game never lower
  it. push() now records it; the stuck box says "a new best" when this
  game set it. Two UI checks red first, green after. How to play says
  so.
  **Layman:** In 2048, undoing after the board is stuck works, but the best score was already saved and the stuck box comes back.
  Kind: fix.
  Source: in-session-2026-11-04 (found while writing GHUB-0016's rules; unverified).

- ✅ [GHUB-0232] **Pinball's small control slips: a silent Launch button, and releasing the mouse drops both flippers.**
  Reported from reading the code, unverified: the Launch toolbar
  button plays no launch sound; a mouse release drops both flippers,
  even one held by a key; both Shift keys work the left flipper.
  Confirmed and fixed 2026-11-04: all three launch routes go through
  launchBall(), which plays the sound; each flipper stays up while any
  key or the mouse holds it. Two UI checks red first, green after. The
  Shift half is a controls change, so it is split out to its own item
  waiting on the owner.
  **Layman:** Small Pinball glitches: the Launch button makes no sound, and letting go of the mouse drops a flipper held by a key.
  Kind: fix.
  Source: in-session-2026-11-04 (found while writing GHUB-0016's rules; unverified).

- ✅ [GHUB-0233] **Canasta judges going out concealed per player, not per team.**
  Found while writing GHUB-0016's rules: concealed going out is judged
  by m_hasMelded[seat], per player, and still has to meet the opening
  minimum. The rules text describes it as coded.
  Answered (was waiting on the owner): (does the family count a concealed going-out per
  player, as now, or only when neither partner has laid anything down
  that hand?, 2026-11-04). Recommendation: keep per player for Classic,
  which matches the common printed rule, and add a House flag only if
  the family plays it per team.
  Answered 2026-11-11: the family gives NO bonus for going out
  concealed; it is an ordinary going out, worth the normal 100. The
  Waiting-on above is closed. Next: a House rules field that scores a
  concealed going-out as an ordinary one; Classic keeps its bonus.
  Shipped 2026-11-11: loadHouse() now defaults the House concealed
  bonus to the going-out bonus; Classic keeps 200; a stored House value
  still wins. The owner's own profile already held 100. How to Play's
  House list says so.
  **Layman:** Canasta's bonus for going out in one go checks only your own melds, not your partner's; the family may score it differently.
  Kind: investigate.
  Source: in-session-2026-11-04 (found while writing GHUB-0016's rules; unverified).

- ✅ [GHUB-0234] **Pinball's right Shift key works the left flipper.**
  Qt reports both Shift keys as Qt::Key_Shift, so keyPressEvent sends
  either to the left flipper, and How to play says Shift is left.
  Telling them apart needs the native scan code, which differs by
  platform. A controls change, so it waits on the owner.
  Waiting-on: owner -- should right Shift work the right flipper?
  Owner's call 2026-11-04: right Shift works the right flipper.
  isRightShift() reads the native scan code (62 on X11/Wayland, 0x36 on
  Windows); an unreadable one stays left. UI check red first, green
  after, with synthetic scan codes; a real keyboard is checked by eye
  only. How to play updated.
  **Layman:** In Pinball both Shift keys move the left flipper; many players expect right Shift to move the right one.
  Kind: ux.
  Source: in-session-2026-11-04 (split from GHUB-0232).

- 💭 [GHUB-0045] **On Flathub, so the software centre finds it.**
  The distribution-agnostic half of the item above. OBS reaches users who
  install by package manager; Flathub reaches everyone else, and it is the
  one listing that puts the collection in front of somebody who was not
  looking for it.

  finbreak's manifest (FIBR-0159) is the model, and again this is the easier
  case. finbreak builds on org.freedesktop.Platform carrying its own pinned
  PySide6 wheel closure, because a finance app will not take a substituted
  Qt; a C++ Qt Widgets game hub builds on org.kde.Platform, which ships Qt 6
  already, so the manifest is a cmake module against a tagged release and
  little else.

  The sandbox is where the thinking goes, and it points the other way from
  finbreak's. That app's permission list is deliberately empty of network and
  filesystem because it holds bank statements; this one needs a display, GPU
  acceleration and -- unlike finbreak -- sound, and it stores nothing but
  QSettings. Whether it gets --share=network at all is the real question:
  without it the auto-update above is unreachable inside Flatpak, which is
  the correct answer, since Flatpak updates itself and an app that
  overwrites its own runtime inside a sandbox is fighting the packaging.
  So the updater must detect a Flatpak the same way it detects a distro
  package, and stay inert.

  Carries the same app-ID, .desktop and metainfo as the OBS work, which is
  why that item fixes them and this one reuses them. A screenshot set and a
  summary that reads well in a software centre are part of the deliverable
  rather than an afterthought -- this is a shop window.
  Waits on GHUB-0044's app-ID (answered 2026-11-11: za.co.antsprojectshub.GamesHub); this
  item reuses it. The Flathub submission is itself a pull request from
  your GitHub account to flathub/flathub, so it needs your go-ahead when
  it comes.
  Parked 2026-11-10, owner's call: Flathub is not receptive to
  AI-assisted apps. The owner tried to list finbreak there and was turned
  away. Moved out of 1.4.0. Revisit only if Flathub's stance changes.
  GHUB-0044 (openSUSE Build Service) no longer has a Flathub partner.
  **Layman:** Games Hub appears in GNOME Software, KDE Discover and flathub.org like any other app.
  Kind: package.
  Source: user-request-2026-08-20.

- ✅ [GHUB-0242] **The whole-deal UI checks give a deal 10 s, and a busy machine can stretch one past that.**
  Seen 2026-11-10, run 10 of ten direct gameshub_uitest runs at a
  load near 28 on 12 cores: "hearts: the deal lands" failed. In
  HeartsView hasPendingAnimation() is m_flights non-empty, so settle()
  ran out its 10 s with cards still flying. Every flight timer advances a
  fixed 0.016 s per tick, so late or dropped ticks stretch a deal (the
  GHUB-0204 cause). A Hearts deal is about 3 s of animation (52 cards at
  kStagger 0.055 apart, plus the flight). Seven checks wait 10 s on a
  whole deal: Klondike, Spider (twice), the resumed Spider, FreeCell,
  Pyramid and Hearts. Fix: raise those seven to the 20 s ceiling
  GHUB-0204 and Canasta's waits use. Not reproduced on demand: one
  failure in ten runs, so the proof rests on the code, as GHUB-0204's did.
  Resolved (2026-11-10): the seven whole-deal settle() budgets in
  tests/uitest.cpp raised from 10000 to 20000 ms. A passing wait returns
  as soon as the deal lands, so a green run is no slower. One direct
  uitest run after, at a load near 20: all green.
  **Layman:** A Hearts test failed once because the computer was very busy and the deal animation ran slow; the game itself is fine.
  Kind: test.
  Source: in-session-2026-11-10.
  Lanes: tests.

- ✅ [GHUB-0243] **Mahjong: Chinese Official rules as a second rule set.**
  The tournament rule set: a hand needs at least 8 points, from
  the official list of scoring patterns. Added to the rule-set
  chooser GHUB-0239 builds; the table, drawing and claiming are
  shared. Each scoring pattern is named in words on the table.
  Shipped 2026-11-18. Contract:
  docs/specs/GHUB-0243-chinese-official-mahjong.md. The computer plays
  unchanged: the Chicken hand makes nearly every complete hand worth 8,
  and it wins 20 of 24 seeded hands.
  **Layman:** Adds the tournament rules to four-player Mahjong, chosen from the same menu as the other rule sets.
  Kind: feature.
  Source: user-request-2026-11-11.
  Blocked-by: GHUB-0239.

- ✅ [GHUB-0244] **Mahjong: Japanese Riichi rules as a third rule set.**
  Adds calling riichi, dora bonus tiles and furiten to the shared
  table from GHUB-0239, with Riichi scoring. Comes after the Chinese
  Official rule set (GHUB-0243).
  Built 2026-11-18 from docs/specs/GHUB-0244-japanese-riichi-mahjong.md.
  INV-1 to INV-17 in tests/selftest.cpp; INV-1, INV-18 and INV-19 in
  tests/uitest.cpp.
  **Layman:** Adds the Japanese rules to four-player Mahjong, chosen from the same menu as the other rule sets.
  Kind: feature.
  Source: user-request-2026-11-11.
  Blocked-by: GHUB-0243.

- ✅ [GHUB-0245] **Hold the Line's "at the edge it drops a step and turns back" check flaked.**
  Failed 2 of 6 direct self-test runs while GHUB-0239 was built.
  Cause, measured over 200 pinned seeds: 18 failed, every one because
  a bomb hit the idle cannon just after the drop. The respawn pause
  holds the wave still, so the check's fixed one-interval wait saw no
  step. The game was right; the test now waits for the next step
  itself. Shipped 2026-11-11: 200 of 200 seeds pass, six unseeded runs
  pass.
  **Layman:** One Hold the Line test sometimes failed because the computer shot the cannon at the wrong moment; the test now waits properly.
  Kind: test.
  Source: in-session-2026-11-11.

- ✅ [GHUB-0246] **Mahjong says the same sentence twice, mid-table and in the banner.**
  Seen in a --shot (seed 7, 30 turns, large play): "You threw the East
  Wind. Waiting for the others." is written mid-table and again in the
  banner at the foot of the table. Keep one, or give each its own job
  (the banner for what you must do next, mid-table for the last
  discard), as Canasta does.
  Shipped 2026-11-11: with large play on, the centre says what just
  happened (the discard, who took it) and the caption plate what happens
  next; with it off the centre says both. Seen in a seed-7 shot.
  **Layman:** The four-player Mahjong table shows the same message in two places; one should go or say something else.
  Kind: ux.
  Source: in-session-2026-11-11.

- ✅ [GHUB-0247] **Mahjong rules: the last-tile fan needs a self-drawn win, and only the drawn tile may be added to a pung.**
  From the GHUB-0239 code review. Owner rulings 2026-11-12: the
  last-tile fan is for drawing the last wall tile yourself; an added
  kong (the one that can be robbed) uses only the tile just drawn.
  Also: a concealed kong clears the drawn tile. Spec corrections:
  chowLow is a tile; the engine keeps every hand; seats are named
  by position; robbing a kong charges the robbed player; the dealer
  keeps the deal only when the dealer wins or the hand is drawn;
  the computer's discard and claim plan as built.
  Shipped 2026-11-12. Three self-test checks, each red against the old
  engine.
  **Layman:** Two Mahjong scoring rules now work the way the written rules say, and the spec's wording is corrected in five places.
  Kind: review-fix.
  Source: review-code-2026-11-11.

- ✅ [GHUB-0248] **Mahjong table: the claim buttons wrap instead of running off the table, and large print sets a floor on tile and text size.**
  From the GHUB-0239 code review. The claim row had no width limit;
  the sets row wrapped into the hand row; the plate and end-of-hand
  fonts floored at 12 px with large print on or off. Owner ruling
  2026-11-12: with legibility on, Mahjong tiles get a minimum
  readable width.
  Shipped 2026-11-12. mahjong::kTileMinWidth is 40 px. One minimum
  window for both modes (table 900x760, Solitaire 660x500), inside the
  960x1000 bar. A discard row too long at the floor shows its latest
  tiles behind a "+N" count.
  **Layman:** On the four-player Mahjong table the claim buttons and your laid sets stay inside your corner, and large print keeps tiles readable in a small window.
  Kind: review-fix.
  Source: review-code-2026-11-11.

- ✅ [GHUB-0249] **Mahjong table: a refused computer move cannot freeze the table, and the two next-game notes no longer wipe each other.**
  From the GHUB-0239 code review. A refused computer move was
  dropped silently; one note held both the pending rule set and
  the pending length; the rules text kept its own copy of the
  points table and limit, against design.md.
  Shipped 2026-11-12. The rule set gained limit() and points(); the
  next-game note is worked out from both pending settings.
  **Layman:** The four-player Mahjong table can no longer get stuck waiting on a computer player, and its rules text reads its numbers from the rule set.
  Kind: review-fix.
  Source: review-code-2026-11-11.

- ✅ [GHUB-0250] **Mahjong: text a translator can handle, in the table and the tile art.**
  From the GHUB-0239 code review. A chow label cut the suit out
  of a translated tile name; leaders were joined with " and "; a
  note was appended with +; a lambda named tr hid four strings
  from lupdate; the wind letters kept the MahjongView context.
  Shipped 2026-11-12. The note's + join went with GHUB-0249. The English
  text is unchanged except a three-way tie, which now reads "You, Right
  and Left".
  **Layman:** Mahjong's sentences are written whole so a future translation can read naturally.
  Kind: review-fix.
  Source: review-code-2026-11-11.

- ✅ [GHUB-0251] **Mahjong Solitaire: a resumed game no longer tells you to undo when there is nothing to undo.**
  From the GHUB-0239 code review. Restoring a save clears the undo
  history, but two messages still advised undo.
  Shipped 2026-11-12. Two uitest checks, both red against the previous
  Solitaire view.
  **Layman:** After reopening a saved Mahjong Solitaire game that is stuck, the board says to start a new game instead of suggesting an Undo that does nothing.
  Kind: review-fix.
  Source: review-code-2026-11-11.

- 📋 [GHUB-0256] **Mahjong: the computer defends under Riichi rules.**
  GHUB-0244's computer attacks only: it declares riichi and aims for a
  hand with a yaku. The owner chose attack now, defence later, on
  2026-11-18. This adds safe-tile play once an opponent has declared
  riichi: tiles already discarded by that player, and tiles their
  discards make unlikely to win for them.
  **Layman:** Once a player declares ready under Japanese rules, the computers stop throwing tiles that player is likely waiting on.
  Kind: enhancement.
  Source: user-decision-2026-11-18.
  Blocked-by: GHUB-0244.

- ✅ [GHUB-0258] **Ruin Runner Lanes slows down badly in play.**
  Reported by the owner while the machine was busy, so the cause is
  not yet known. First step: time a frame with --bench or a timed
  run on a quiet machine, against the plain Ruin Runner.
  Shipped 2026-11-20. Cause: both runners moved a fixed 16 ms step per
  frame, so a frame drawn slower than that ran the game in slow motion.
  The owner's screen is 3840x2160; --bench at 4K had Lanes at about 50 ms a
  frame (a third of real speed) and the side-on view at about 28. Now each
  tick moves the run by wall time, capped at 0.1 s, in both runners;
  advanceForShot holds the clock so a seeded shot stays repeatable. Lanes
  also paints its scene at no more than 1920x1080 (kSceneScaleCap) and
  stretches it: about 24 ms at 4K on a busy machine. Still above 16 ms, so
  4K plays at correct speed but below 60 frames a second. The UI test's
  runnerKeepsRealTime proves both clocks.
  **Layman:** The three-lane runner stutters. Find out whether the game or a busy machine is the cause, and fix the game if it is.
  Kind: investigate.
  Source: user-report-2026-11-18.

- ✅ [GHUB-0259] **Ruin Runner Lanes never gets harder.**
  Owner's report: the game does not seem to get any more difficult
  as a run goes on. Read what GHUB-0241 built for pace before
  deciding what rises and how fast.
  2026-11-21: the pace already rose, but rows were spaced in seconds, so
  decisions never came faster. Now LaneCourse::hardness() shortens the
  gap between rows and widens more rows from 350 m to 1500 m. Self-test,
  six seeds: rows met at 400 to 900 m were 1.91 s apart and 54% wide;
  past 1600 m, 1.34 s apart and 75% wide (before the change, 2.08 s and
  60% against 2.02 s and 50%). The pilot still runs four minutes with no
  hit.
  **Layman:** The three-lane runner should speed up or crowd its obstacles as a run goes on.
  Kind: enhancement.
  Source: user-report-2026-11-18.

- ✅ [GHUB-0260] **Ruin Runner Lanes keeps one scenery for the whole run.**
  Owner's wish: the scenery changes every now and then. Assets are
  drawn or generated, never sampled (ROADMAP.md Standing rules).
  2026-11-21, owner: as a run goes on, different biomes and possibly
  different seasons, to keep the player engaged.
  2026-11-21, owner: biomes and seasons in the side-on Ruin Runner too.
  2026-11-21: four seasons in both runners (src/runner/biomes.*):
  jungle, autumn woods, snowfall, dry season, each a recolouring of the
  jungle art with its own weather. They are seasons and climates of one
  jungle, not new kinds of scenery (no desert plants or ice art).
  **Layman:** The three-lane runner's surroundings should change every now and then during a run.
  Kind: enhancement.
  Source: user-report-2026-11-18.

- ✅ [GHUB-0261] **Ruin Runner Lanes stutters in the owner's window.**
  Measured 2026-11-21 on the desktop at 1389x1133: 61-63 paints a
  second against a 60 Hz screen (the 16 ms timer beats against the
  refresh), worst gaps 26-28 ms, and a paint of 12.5-14 ms. The
  1080p cap of GHUB-0258 never applies at that size. Scenery
  sprites cost about 5 ms (each drawn twice: picture, then haze)
  and the ground about 2.3 ms. Pace frames to the screen and cut
  the paint well under the 16.7 ms slot.
  2026-11-21, owner: the side-on Ruin Runner too. It paints in 3.5 ms at
  the owner's size but has the same 16 ms timer against a 60 Hz screen.
  2026-11-21, quiet machine, owner's window: Lanes 60 frames a second,
  worst gap 17.2-17.6 ms, paint 5.2 ms (was 61-63, gaps to 28 ms, paint
  13 ms). Side-on 60 a second, paint 3.3 ms. FramePacer follows the
  screen under Wayland; Lanes paints in bands; scenery haze is pre-made
  in steps.
  **Layman:** The three-lane runner should run at a smooth 60 frames a second in the window the owner plays in.
  Kind: perf.
  Source: user-report-2026-11-21.

- ✅ [GHUB-0262] **Ruin Runner Lanes' graphics are plain.**
  Owner asked for all four on 2026-11-21: a more detailed and
  better-animated runner; lighting and atmosphere (sun shafts,
  soft shadows, dust); richer obstacles and glinting coins; more
  varied scenery and more detailed flagstones. Must stay inside
  the frame budget the stutter item sets.
  2026-11-21, owner: the side-on Ruin Runner gets the same graphics
  pass.
  2026-11-21: side-on art painted once per size into scrolling strips
  (runnerart.*), both views share Bands::paint. Bench on a moderately
  loaded machine, owner window 1388x1236: side-on about 4.5 to 5.6 ms,
  Lanes about 3.8 to 5.5 ms. At 4K both stay around 19 to 28 ms, over
  budget; the time goes to stretching the capped scene to the screen and
  the words over it, not the art.
  **Layman:** Better art for the three-lane runner: the runner, lighting, obstacles and coins, scenery and ground.
  Kind: enhancement.
  Source: user-report-2026-11-21.

- ✅ [GHUB-0263] **Both Ruin Runners take about 20 ms a frame filling a 4K screen.**
  Bench, 2026-11-21, 3840x2100, under moderate load: side-on about
  19 to 22 ms, Lanes about 21 to 28. A timed side-on frame split as:
  scene painted in bands about 6 ms, stretching it to the window and
  copying it about 9, the words over it about 3.5. Stretching in bands
  saved nothing, since it adds a whole extra 4K copy. Try painting the
  score and words cheaper, or an exact 2x stretch, and judge on the
  desktop as well as the bench.
  2026-11-21, under a quiet-machine hold (load 2.8; another session's
  pre-push gate still running), three bench runs after
  GHUB-0259/0260/0262: side-on 4K 15.4 to 15.8 ms, Lanes 4K 16.6 to 18.1
  ms. Side-on is now just inside 16.7 ms; Lanes is just over.
  2026-11-21, shipped. Qt draws text over 64 pixels tall from outlines on
  every paint; at 4K the HUD is about 100 pixels. keepLargeGlyphs()
  (src/legiblefont.h) raises the limit to 256 before QApplication.
  Bench, quiet machine (load about 3), median of five, old v new
  alternated: side-on 4K 15.35 -> 12.57 ms, Lanes 4K 17.62 -> 14.64 ms;
  owner's window unchanged. Shots at 4K: 1375 pixels of 8 million
  differ, all letter edges.
  Tried and rejected: an exact 2x stretch done by hand in bands. Qt's
  smooth stretch costs about 5 ms at 4K, and a plain copy of a 4K
  picture costs about the same, so nothing that still copies can win.
  Not measured: frame times on the desktop; the bench is the only
  measure.
  **Layman:** Full-screen on a 4K monitor, both runners draw a little under 60 pictures a second.
  Kind: perf.
  Source: measured-2026-11-21.

- ✅ [GHUB-0264] **Ruin Runner Lanes could freeze for good on a computer with few cores.**
  Found 2026-11-21: CI's uitest hung on both legs for 30 minutes at
  fdb87eb and 2715951. Reproduced here with taskset -c 0-3, three of
  three runs. gdb showed all four global-pool threads in
  Biomes::colour's blockingMap, waiting on pieces queued behind them
  in the same pool, and the main thread waiting in Bands::paint.
  Since GHUB-0260 (086f0b6).
  Fix: Biomes::split runs on a pool of its own (splitPool()), where
  nothing waits. After: three of three 4-core runs pass.
  **Layman:** On a PC with four cores, Lanes could stop for ever while getting the next season's scenery ready.
  Kind: fix.
  Source: ci-hang-2026-11-21.

- ✅ [GHUB-0485] **A new game: Canopy Chase, a first-person hover-bike chase through an alien jungle at 60 fps.**
  The owner asked 2026-12-31 for a fast first-person chase in the vein of the
  ZX Spectrum's forest bike chases, with modern graphics, and 60 frames a
  second above all. Our own game, name and look: not a copy of any one title.
  Owner's choices 2026-12-31: a hover-bike through an alien jungle (glowing
  plants, laser shots); keyboard only (Left/Right steer, Up/Down speed, Space
  fire); the goal is the session's call, so long as it feels good to play.
  Session's call: waves. Shoot the escaping riders; each wave is faster, with
  denser plants; a crash costs a life; score and best score kept.
  Speed: 60 fps at any window size. The scene is drawn at a capped size and
  scaled up to fill a bigger window, so a fullscreen player on a weaker machine
  keeps 60 fps (owner, 2026-12-31). Reuse src/runner/framepacer.* and
  src/fixedstep.h; prove the frame cost with --bench at a large window and 4K.
  Working title Canopy Chase; the owner may rename it.
  **Layman:** A fast new action game: race a hover-bike through a glowing alien jungle, dodging plants and shooting the riders you chase.
  Kind: feature.
  Source: user-request-2026-12-31.
  Priority: 1.

- ✅ [GHUB-0486] **Ruin Runners: difficulty keeps rising for the whole run, in waves with breathers.**
  Owner's request 2026-12-31: both runners must keep getting harder and offer more than coins, running and jumping. Both games (Ruin Runner and Ruin Runner Lanes). Research table of practices: /mnt/Emulators/.claude/Scratchpad/Games_Hub/runner-progression-research.md (scratch, not in git). Fairness contract stands: pilot() is never hit; every row leaves a way through.
  Today hardness plateaus at 1200 m (2D) and 1500 m (Lanes), about 2.5 minutes. Replace with a rise that never stops but slows (speed gains less the faster you go, as Canabalt tunes it), with a sawtooth on top: a hard stretch, then a short breather. Raise the speed cap only as far as a minimum warning time allows. Add a 2D counterpart to laneRunGetsHarder, and a check that a late stretch (past 3000 m) is harder than one at 1500 m.
  **Layman:** The runners keep getting harder the longer you last, in waves with short breathers, instead of levelling off after two and a half minutes.
  Kind: feature.
  Source: user-request-2026-12-31.
  Priority: 1.

- ✅ [GHUB-0487] **Ruin Runners: new obstacle kinds arrive one at a time as the run goes on.**
  Owner's request 2026-12-31: both runners must keep getting harder and offer more than coins, running and jumping. Both games (Ruin Runner and Ruin Runner Lanes). Research table of practices: /mnt/Emulators/.claude/Scratchpad/Games_Hub/runner-progression-research.md (scratch, not in git). Fairness contract stands: pilot() is never hit; every row leaves a way through.
  Candidates: rolling boulder, falling stones with a shadow warning, crumbling floor, swinging vine; Lanes: a block that moves between lanes. Each new kind is first met alone, in an easy spot, then mixed in. pilot() learns each.
  **Layman:** New dangers appear one at a time as you get further, each shown first in an easy spot.
  Kind: feature.
  Source: user-request-2026-12-31.
  Priority: 1.
  Lanes: a block that moves between lanes.

- ✅ [GHUB-0488] **Ruin Runners: each season changes how the run plays, not only how it looks.**
  Owner's request 2026-12-31: both runners must keep getting harder and offer more than coins, running and jumping. Both games (Ruin Runner and Ruin Runner Lanes). Research table of practices: /mnt/Emulators/.claude/Scratchpad/Games_Hub/runner-progression-research.md (scratch, not in git). Fairness contract stands: pilot() is never hit; every row leaves a way through.
  Biomes are visual only today (biomes.h). Give each a mechanic: e.g. Winter ice that lengthens a lane change or slide, Dry crumbling ground, Autumn falling logs, Jungle swinging vines. Keep each readable and signposted.
  **Layman:** Each season of the run plays differently: ice in winter, crumbling ground in the dry season, and so on.
  Kind: feature.
  Source: user-request-2026-12-31.
  Priority: 1.

- ✅ [GHUB-0489] **Ruin Runners: goals pay off, and a riskier high route appears now and then.**
  Owner's request 2026-12-31: both runners must keep getting harder and offer more than coins, running and jumping. Both games (Ruin Runner and Ruin Runner Lanes). Research table of practices: /mnt/Emulators/.claude/Scratchpad/Games_Hub/runner-progression-research.md (scratch, not in git). Fairness contract stands: pilot() is never hit; every row leaves a way through.
  Goals pay nothing today (rungoals). Finishing a run's three goals raises the base multiplier for the rest of the run (as Subway Surfers does). Add an occasional high route with more coins and more risk.
  **Layman:** Finishing your goals raises your score multiplier, and now and then a harder high path offers more coins.
  Kind: feature.
  Source: user-request-2026-12-31.
  Priority: 1.

- ✅ [GHUB-0490] **Ruin Runners: a stone guardian chases you; a rare, hard-to-reach heart restores health.**
  Owner's request 2026-12-31: both runners must keep getting harder and offer more than coins, running and jumping. Both games (Ruin Runner and Ruin Runner Lanes). Research table of practices: /mnt/Emulators/.claude/Scratchpad/Games_Hub/runner-progression-research.md (scratch, not in git). Fairness contract stands: pilot() is never hit; every row leaves a way through.
  Owner's choice 2026-12-31: a chaser behind you that closes in on each stumble and catches you on a third stumble within a short time; hearts stay as they are. The owner added: there must be a hard-to-get way to restore health, and it must be rare: a heart pickup placed on a demanding line, far apart.
  **Layman:** Something chases you and closes in when you stumble; a rare heart, hard to reach, gives back a life.
  Kind: feature.
  Source: user-request-2026-12-31.
  Priority: 1.

- ✅ [GHUB-0491] **Ruin Runners: jumps and ducks demand timing as the run goes on, with platforms at different heights.**
  Owner's request 2026-12-31: both runners must keep getting harder and offer more than coins, running and jumping. Both games (Ruin Runner and Ruin Runner Lanes). Research table of practices: /mnt/Emulators/.claude/Scratchpad/Games_Hub/runner-progression-research.md (scratch, not in git). Fairness contract stands: pilot() is never hit; every row leaves a way through.
  Owner 2026-12-31: "I can get quite bored playing it." Ditches widen as the run goes on until the jump must be timed, but a ditch is NEVER longer than the jump: the widest stays below the jump's reach at the current speed, with a margin (a rule the self-test asserts at every speed). Today pit width is clamp(0.28v+20, 64, 116) in 2D and depth clamp(0.3*v*0.76+0.4, 1.6, 3.6) in Lanes. Add platforms at different heights to jump onto and off, and ducks that need timing (e.g. a low beam right after a landing). pilot() must still clear every pattern.
  Ledges at two heights shipped in a5e5517 (side-on one-way shelves;
  Lanes a dais in one lane); timed ditches and follow-up ducks in
  f6841c2.
  **Layman:** Later in a run, jumps and ducks need good timing: wider ditches (never wider than you can jump) and platforms at different heights.
  Kind: feature.
  Source: user-request-2026-12-31.
  Priority: 1.

- 📋 [GHUB-0492] **Ruin Runner Lanes: rows really tighten late in a run, not only by a tenth.**
  Past 3000 m, Lanes rows are only about a tenth tighter than at 1600-2000 m:
  the room above the fair gap read 0.89 of it over 8 seeds before GHUB-0487,
  and runnersKeepGettingHarder now accepts under 0.92. Side-on tightens by
  over a fifth. Make Lanes tighten late as side-on does, keep pilot() never
  hit, and lower that check's bar to match.
  **Layman:** Late in a long Lanes run, the rows of obstacles should come noticeably closer together, as they do in the side-on runner.
  Kind: feature.
  Source: session-2027-01-01.
  Priority: 2.

- ✅ [GHUB-0493] **Canopy Chase: steer freely through a thickening forest, chasing riders, by day and by night.**
  Replaces the lanes and plant rows with free steering over a wide
  forest floor. Trees grow denser each wave, around a hidden free
  corridor so the pilot never crashes. A trunk stops a bolt. Odd waves
  ride by day, even waves by night with shorter sight and a headlight.
  Art moves from neon jungle to a realistic but stylised forest.
  **Layman:** Canopy Chase stops being a three-lane road and becomes a ride through real woods: steer anywhere, weave between trees, shoot fleeing riders, with rounds switching between day and night.
  Kind: enhancement.
  Source: user-request-2027-01-01.

- ✅ [GHUB-0494] **Minesweeper: a flashier board, with opening ripples, flag pops, chain explosions and a win celebration.**
  **Layman:** Minesweeper gets glossy squares, areas that ripple open, glowing numbers, a chain of explosions when you lose, a celebration when you win, and the mines left and clock shown large on the board.
  Kind: enhancement.
  Source: user-request-2027-01-01.

- ✅ [GHUB-0495] **Canopy Chase: one steady speed, trees to dodge on the way, and a slow dusk and dawn.**
  After playing GHUB-0493 the owner was barely dodging trees: the
  fair corridor is a clear avenue. Speed changes with Up and Down and
  rises each wave; the owner wants one standard speed. Day and night
  switch in a single frame at a wave change.
  Shipped in da96d39 (2027-01-01). Owner to try it and say how it feels.
  **Layman:** The bike rides at one fixed pace, trees stand in your path so you keep weaving, and day fades into night over several seconds instead of all at once.
  Kind: enhancement.
  Source: user-request-2027-01-01.

## P01 — Shipped

### 🎨 Games

- ✅ [GHUB-0001] **Chess, with a full rule set and an opponent at three strengths.**
  Castling, en passant, promotion and every draw rule. The move
  generator is proved by perft against the published node counts for four
  reference positions rather than by playing it.
  **Layman:** A proper game of chess against the computer.
  Kind: feature.
  Source: user-request-2026-08-10.

- ✅ [GHUB-0002] **Canasta for four, in partnerships, with an editable second rule set.**
  Melds, wild cards, red threes, freezing and taking the discard
  pile, going out and the full scoring table. Every number the game plays by
  lives in one `canasta::Rules` struct, which is what let the owner's six
  family rules land as values rather than as branches.
  **Layman:** Canasta against three computer players, including your family's own
  rules.
  Kind: feature.
  Source: user-request-2026-08-10.

- ✅ [GHUB-0003] **The other twelve games of the collection.**
  Reversi,
  Draughts, Minesweeper, Klondike, Spider, FreeCell, Pyramid, Sudoku, Hearts,
  Snake, 2048 and Pinball, all behind one hub window and one toolbar.
  **Layman:** Twelve more games, all in the same window.
  Kind: feature.
  Source: user-request-2026-08-10.

### 🎨 Saving a game in progress

- ✅ [GHUB-0004] **A save mechanism every game can opt into.**
  `GameView::saveState()` / `restoreState()` are the contract; the hub stores
  whatever a game hands back and gives it straight back the next time that
  game is opened. No save dialog and nothing to remember to press; an empty
  state means "nothing worth keeping" and clears any stale save, which is how
  a finished game avoids resuming onto its own result.
  **Layman:** Games can remember where you left off, with nothing to press.
  Kind: implement.
  Source: user-request-2026-08-11.

- ✅ [GHUB-0005] **Canasta saves and resumes.**
  The whole engine writes through
  `QDataStream` behind a version number that refuses an older or truncated
  save rather than misreading it. Rules added later append to a counted tail,
  so a save from an earlier build still loads and comes back without the rules
  it predates.
  **Layman:** Close Canasta mid-game and the whole table comes back.
  Kind: implement.
  Source: user-request-2026-08-11.

## Release plan — what carries which number

The number is DERIVED from the work, not chosen. Since 1.0.0 shipped on
2026-09-08 the global ladder in ~/.claude/standards/versioning.md § 2 is in
force. Three ordered tests over the whole [Unreleased] section decide it. Does
anything stop working for someone who upgrades? MAJOR. Does anything let a user
do something they could not before, or mark something deprecated? MINOR.
Otherwise PATCH. So a new game is a MINOR on its own, and a release of fixes,
docs, CI or memory work alone is a PATCH.

The numbers on the release headings at the top of this file are therefore a
forecast, and the ORDER is the plan. A release that turns out to carry a break
becomes the next MAJOR, and every heading after it moves up with it.

Releases are NAMED as well as numbered, from 2026-09-08. SemVer deliberately
refuses to say how big a release was, and a name says it without corrupting the
number that warns about breakage. Put a Theme: line in the changelog section and
cut-release reads it into the release title. The theme on each release heading
is that name.

2.0.0 is a COST, not a goal. It arrives when a break is worth taking, and
docs/standards/versioning-overrides.md § 1 names the surfaces that would force
one: a game's saveState() output (breaking whether or not the stamp moves), a
settings key or the meaning of its value, --game's registered names, --version's
"Games " prefix, the keyboard shortcuts, and — once GHUB-0044 and GHUB-0045 land
— install paths and option names, because an integrator counts.

GHUB-0060 sits on that surface, because it retires fifteen window-geometry keys.
The owner chose on 2026-09-24 to carry the old size across instead, which keeps
1.3.0 a MINOR. GHUB-0068 could re-home settings keys too, which is why the two
share a release: taken separately, a break in each would cost two majors for one
kind of change.

## P02 — Queued

Worked top to bottom. Nothing here is started.

### 🎨 Saving the remaining games

The shape is GHUB-0006's: save what the game was *told*, replay it, and match
each step against the rules on the way back in.

### 📦 Getting it to other people

Fourteen finished games that only run from a build directory on one

machine. This section is about the gap between that and someone else

double-clicking a file.

- 📋 [GHUB-0076] **A release candidate cannot be tagged at all — the verify job rejects the suffix.**
  release.yml's verify job compares the WHOLE tag against
  CMakeLists.txt:

    tag="${GITHUB_REF_NAME#v}"
    cmake_version=$(sed -n 's/^project(gameshub VERSION \([0-9.]*\).*/\1/p' ...)
    if [ "$tag" != "$cmake_version" ]; then exit 1

  Measured 2026-08-20: a v0.5.0-rc.1 tag gives tag=0.5.0-rc.1 against
  cmake_version=0.5.0, so the job exits 1 before any build starts.

  The global standard (~/.claude/standards/versioning.md § 5) puts the
  -rc.N suffix on the tag and never in a source file, which is right --
  and on this project leaves no route at all, because the mismatch is
  on the tag string the workflow reads back rather than on anything a
  recipe writes. cut-release cannot help either: it validates its
  target against ^[0-9]+\.[0-9]+\.[0-9]+$.

  The fix is in the verify job: split the tag into its triple and its
  optional suffix, compare the triple against CMakeLists.txt and the
  CHANGELOG heading, and use the presence of a suffix to decide
  prerelease vs latest when publishing. The changelog heading carries
  the plain triple per global § 5, so the grep must use the triple
  rather than the whole tag.

  Not urgent -- nothing here has ever needed a candidate build. Worth
  doing before the first release that wants testers, and worth knowing
  about before someone discovers it from a red workflow.
  Not wanted (2026-08-20). Owner's call: this project has no
  testers, so a candidate build is a release cycle bought for
  nothing. docs/standards/versioning-overrides.md § 3 records the
  decision.

  Kept as considered rather than deleted because the measurement
  above is the expensive half and should not have to be redone. If
  candidates are ever wanted, the work is three places in
  release.yml, not one: both verify checks compare the whole tag
  (against CMakeLists.txt, and again in the CHANGELOG grep), and
  gh release create carries no --prerelease at all, so a candidate
  would be rejected twice and then published as latest.

  Note the second and third of those were found by the cold gate on
  the standard, not by the original measurement -- the first draft
  said "one check" and would have sent an implementer to fix a
  third of the problem.
  Moved to planned 2026-12-31 in the considered review: fully analysed,
  needs no owner decision, only waited on priority.
  **Layman:** There is no way to publish a test build for people to try before the real release.
  Kind: fix.
  Source: in-session-2026-08-20 (docs/standards/versioning-overrides.md § 3).

### ⚡ Performance

Nothing in this collection is slow in the way a spreadsheet is slow. The cost

shows up in the two places a game can afford it least: a window that stops

answering while the computer thinks, and a laptop fan that comes on and stays

on.

Every item here was found by reading the source on 2026-08-20, and the first one

carries a measurement rather than an opinion. The last one exists because three

of the four cannot be proved fixed with anything this project currently owns —

which is the reason it is filed rather than an excuse for not filing the rest.

### 🔒 Security

Start with what is already right, because it decides which of these matter.

SECURITY.md is accurate: no network, no accounts, no personal data, and the only

input the app parses that it did not write is a saved game. That parsing is

genuinely careful — every count is capped before it reaches a `reserve`, every

field is range-checked before it becomes a `Card`, and Chess replays its move

list through its own generator rather than trusting the file. Nothing below is a

known hole.

What is missing is not defence. It is PROOF and PROVENANCE. Ten hand-audited

parsers stay correct only until someone edits one; a release built by a workflow

that pulls an unpinned binary is only as trustworthy as that binary was this

morning; and a stranger who downloads an AppImage today has no way to check they

got what the workflow built. Those are the gaps, and they are worth more here

than any amount of hardening applied to an app with no sockets.

### 🧠 Memory

Measured before written, on 2026-08-20: the hub sitting on the tile grid holds

55.6 MB resident, opening Canasta adds about 2 MB, and opening Chess adds

nothing measurable. Baseline is Qt itself. There is no leak that grows while you

play and nothing here is urgent — which is the useful finding, and the reason

this section is three items rather than ten.

Three things a memory audit would normally flag are NOT findings here, recorded

so nobody files them later. Raw `new` with a Qt parent is not a leak, it is how

Qt owns objects, and the single `std::unique_ptr` in the tree

(`MinesweeperView::m_field`) is right where a non-QObject needed one. Every undo

history is already capped at 200 snapshots. Every deserialiser already bounds

its counts before it allocates. What is left is churn, one real leak that is

small in bytes and awkward in timing, and a growth curve that is fine at

fourteen games and worth watching at thirty.

### 🪟 The window and getting around it

Reported by the owner on 2026-08-20: *"a new window opens for every game and

every window is of a different size. I was hoping for more of a unified

window."*

Worth stating what is actually happening, because the diagnosis changes the fix.

There is only ever ONE window. `HubWindow` holds a `QStackedWidget` with a page

per game, and no game has ever opened a window of its own. What the report

describes is that single window resizing and MOVING on every switch, which is

indistinguishable from a new window appearing — and it is a deliberate feature

doing it. The first item below reverses that feature; the other two are about

the same complaint from a different angle, which is that the app gives you no

way to go from one game to another and no sign of what you already have in

progress.

### ✨ Look and feel

Not decoration. Every item here is a piece of information the game currently

states in words — usually in the status bar, which § Legibility has already

established the owner does not read during play (GHUB-0040) — and could instead

show, where the eye finds it without being sent to look.

That is the through-line, and it is why the owner's own suggestion opens the

section: a soft light on whoever is playing answers *is it my turn yet* the way

a lit room answers *is anyone home*. The other two are the same trade in

different places — a suit that is a drawn shape rather than a borrowed font

glyph, and a card that visibly travels rather than teleporting.

The existing legibility work is GHUB-0017's, not this section's. That item owns

the twelve remaining per-game passes; these three are about what every game

draws, whether or not it has had one.

- ✅ [GHUB-0152] **CardArt leaves the caller's painter in a state it did not set.**
  cardart.cpp: paintSlot and paintHighlight set pen, brush and font on
  the caller's QPainter and never restore them. Worse, the two paths
  through paintFace leave it in DIFFERENT states -- a cached blit
  touches nothing, while the fallback (any non-translate transform, or
  a card over 4096 device pixels) draws live and leaks the last font and
  ink pen. So a caller that works today breaks when a card is rotated
  or the window grows. Only CanastaView::paintCard wraps in
  save()/restore(); spiderview calls paintHighlight bare inside a paint
  loop. Same shape in chessart.cpp's paintPiece, which is shared with
  the hub tile, so it leaks onto two surfaces. Wrap each public entry
  point and document the postcondition.
  Resolved (2026-09-02): paintFace, paintBack, paintSlot,
  paintHighlight and ChessArt::paintPiece all hand the painter back as
  they found it, and both headers now state that as a postcondition
  callers may rely on.

  paintPiece takes its save() AFTER its two early returns rather than at
  the top -- both happen before the painter is touched, and a save above
  them would leave the state unbalanced on the way out.

  Six checks in uitest, and the shape of them is the point. Four went
  red; the two that stayed green are paintFace and paintBack through
  their CACHED path, which blits and touches no state either way. That
  is why the block draws paintFace a second time on a ROTATED painter:
  that forces the live fallback, which is the path that actually leaked,
  and it is the one that failed. Testing only the cached call would have
  proved nothing about the defect.

  QPainterStateGuard was tried first and is Qt 6.9; plain save/restore
  is what these functions take.
  **Layman:** Drawing a card can change the colours used by whatever is drawn next.
  Kind: fix.
  Source: review-code sweep 2026-08-31.

### 📚 Documentation

- ✅ [GHUB-0078] **The bump recipe now says why the save-format versions are not in it.**
  ~/.claude/standards/versioning.md section 7 requires an independent
  version line to be absent from the release recipe AND for the
  recipe to say so, in a $-prefixed comment key the recipe format
  defines as ignored -- because an unexplained absence reads as an
  omission and the next person auditing lockstep adds it.

  .claude/bump.json now carries $note_save_versions: ten games stamp
  their own quint32 save-format version, those move on a different
  clock from a release, and a release that walked them would silently
  discard every player's saved game.

  Verified after the edit: post_check still reports version 0.4.0
  consistent across CMakeLists.txt, README.md and CHANGELOG.md.
  Figure corrected (2026-09-08). This body records that
  .claude/bump.json's $note_save_versions said "ten games stamp". It says
  twelve now: there are twelve saveState() overrides in src/ and twelve
  view files carrying a quint32 stamp, Snake and Pinball being the only two
  of the fourteen that keep nothing.

  Found by the review-contract gate on docs/standards/versioning-overrides.md,
  whose § 4 carried the same ten and was contradicted by its own § 1
  ("Twelve of the fourteen games save"). All three lanes found it
  independently. GHUB-0075's body already carried the correction for the
  roadmap's own copy; this note is the same fact for the recipe's.

  The body above is left as written -- it is a record of what the file said
  when this item shipped, and a shipped record is not rewritten to match a
  later change.
  **Layman:** A note stops someone helpfully adding ten numbers to the release checklist that must never be there.
  Kind: chore.
  Source: in-session-2026-08-20.

- ✅ [GHUB-0146] **Canasta's discardCannotBeTaken comment is inverted.**
  The header describes it as though it were named discardCanBeTaken:
  it says the fourth seat is the one this returns true for, and the
  body returns FALSE for the fourth seat and true for the three before
  it. Both live callers follow the code and are correct, so this is
  the document's side -- but it is a loaded gun for the next author of
  an AI rule, in exactly the place CLAUDE.md already flags as the
  hardest quarter of a bug to notice.
  Resolved (2026-09-02): the whole comment block was inverted, not
  just the tail the finding quoted. Its opening two lines -- "whether
  what the current seat throws CAN be taken" and "FALSE only while the
  rule bars the seat that plays next" -- are the same inversion, so
  fixing only the sentence about the fourth seat would have left the
  block contradicting itself.

  Verified against the implementation: kSeats is 4 and the body is
  noMeldingFirstRound && m_turnsTaken + 1 < kSeats, so the first three
  seats get true and the fourth false.

  No test was needed. canastaFirstRoundSafeThrow already drives four
  real turns and asserts exactly { true, true, true, false }, so the
  polarity was locked the whole time -- it was only the prose that
  said otherwise. The comment now names the inverted reading as the
  trap and says what it costs: right three times a round, wrong on the
  fourth.
  **Layman:** A comment says the opposite of what the code does, in the trickiest corner of the rules.
  Kind: doc-fix.
  Source: review-code sweep 2026-08-31.

## P03 — Considered

Nothing here is agreed. 💭 means the scope, the value or the decision is still
open.

### 🖥 Legibility and accessibility

- 💭 [GHUB-0087] **The six board games shrink the board by a fifth to print a caption the status bar already carries.**
  Owner's call, not a defect. Measured at each game's own smallest
  window, board height lost to the reserved band:
    Reversi 268 -> 204 px (23.9%)   Minesweeper 268 -> 204 px (23.9%)
    Draughts 308 -> 244 px (20.8%)  Snake 268 -> 214 px (20.1%)
    Chess 348 -> 284 px (18.4%)     2048 268 -> 245 px (8.6%)

  What is bought with it is a sentence that is already on screen one line
  below, in the status bar, word for word. On a board game the pieces ARE
  the thing being read. Minesweeper is the sharpest case: its entire
  content is single digits in cells, and the switch shrinks the cells by
  a quarter to print the mine count the status bar was already printing.

  The counter-example is in the same build. **Pinball takes no band** --
  it grows the two numbers it was already drawing on the backglass, and
  the table gives up a sliver rather than a fifth. Nothing moves and
  nothing is covered. That is the shape worth considering for these six.

  Against it: the caption is far larger than the status bar text, and the
  status bar is not read during play (which is why the captions exist).
  So this is a real trade with a case on both sides, and it has never
  been made deliberately.
  Deferred by the owner (2026-08-22), staying considered rather than planned: he will judge it by eye when he has a chance. **Do not re-raise it as an open question** -- it is not waiting on analysis, and nothing here can decide it. Whether a caption is worth a fifth of the board is a judgement about reading a board slowly, which is the owner's to make and no test's. The picture to judge it on is Reversi at a small window with large play on, which `--shot` (GHUB-0090) will now produce without opening a window:
    QT_QPA_PLATFORM=offscreen ./build/gameshub --shot /tmp/reversi.png --game reversi --size 300x360 --legible
  **Layman:** Turning legibility on makes the pieces smaller -- is that the trade we want?
  Kind: accessibility.
  Source: in-session-2026-08-21 GHUB-0081 eyeball check.

- 💭 [GHUB-0089] **A tableau column that grows past the deal still fans off the bottom.**
  The residual GHUB-0083 and GHUB-0086 deliberately left standing, and
  it is filed as considered because the obvious fix has a price the
  owner should weigh rather than a session.

  Both games now solve card width against the DEALT board -- FreeCell's
  longest column is seven face-up cards, Klondike's is six face-down and
  one turned up. Play grows a column past that: in Klondike a turned card
  changes its fan step from 0.13 of a card height to 0.28, so a column of
  six down and one up costs 0.78 card heights of fan and the same seven
  cards all face up cost 1.68. Columns also collect cards -- a king and
  its run onto an emptied column is routine.

  Measured at Klondike's own minimum window (560x504, card 67.9 wide,
  width-bound): a fresh deal's deepest column ends about 34 px clear of
  the caption plate, and turning three of its six face-down cards puts it
  about 9 px past it.

  Sizing for the worst case is what this stops short of, and the cost is
  not small: FreeCell's smallest card already fell from 67.4 to 59.4 px
  sizing for a seven-card deal, and sizing for a column that can reach
  thirteen or more would take it well toward `CardArt::kFaceMinWidth` --
  at every window, for every deal, whether or not any column ever grows.
  The owner reads cards by their pip pattern, so that is his call.

  The alternative worth pricing first is a fan step that compresses when
  a column is too long for the table, which is what most solitaires do:
  the cards stay big and only an overlong column tightens. That keeps
  `cardWidth()` where it is and changes `fanStep()` into a function of
  the column's length and the room left.

  `dealtColumnsFitTheTable` in tests/uitest.cpp is explicit that it
  covers the deal and not growth, so this item is not silently covered.
  **Layman:** Klondike and FreeCell size their cards for the board they deal you; pile enough cards onto one column in play and its tail runs past the bottom edge again.
  Kind: fix.
  Source: in-session-2026-08-21 GHUB-0083/GHUB-0086 fix.

- 💭 [GHUB-0183] **The games themselves still tell a screen reader nothing.**
  GHUB-0070 delivered the floor -- the tiles and the toolbar have spoken
  names -- and the owner chose to stop there. This carries the rest.

  Every game is a custom-painted QWidget that draws itself and exposes
  nothing, so to assistive software the play area is an empty rectangle.

  The honest scope is never "make the collection accessible" but at most
  "five grid games could announce their state": Chess, Draughts, Reversi,
  Sudoku and 2048 are grid games with a small vocabulary. Card games mostly
  are not.

  Filed as CONSIDERED rather than planned, and the reason is unchanged from
  GHUB-0070. Nobody here uses a screen reader, and the effort competes with
  legibility work known to matter. What argues the other way is that the app
  is published to strangers, with OBS and Flathub queued.

  Two things to know before starting. Each game needs its own
  QAccessibleInterface and its own vocabulary, so this is per-game work
  rather than one change. And it cannot be verified on this machine -- no
  screen reader is installed, so a build that compiles and announces
  nothing looks identical to one that works. Getting a way to HEAR the
  result is part of the item, not a detail.
  **Layman:** Someone playing by ear can reach the games but cannot play them.
  Kind: accessibility.
  Source: GHUB-0070's deferred half, owner's call 2026-09-06.

### 🎨 Play

- 🚫 [GHUB-0174] **A second copy of the app opens its own window rather than handing over to the one already running.**
  Split out of GHUB-0067, which closed the DATA half: saves are now
  write-through, so two copies no longer overwrite each other and nothing is
  lost. What is left is convenience -- a second panel click, or `gameshub
  --game spider` while the hub is open, gives a second window instead of
  raising the first and switching it to Spider.

  Considered rather than planned because it is not clearly wanted.
  `--game <name>` starting a standalone window is documented and encouraged,
  and a guard would change that.

  If it is ever built, read finbreak's FIBR-0189 first: its guard held a
  socket the update relaunch had to release explicitly, or the replacement
  process saw a live owner and quietly exited. GHUB-0043 introduces exactly
  that relaunch here, so the two belong together rather than in whichever
  order they happen to be picked up.
  Full review 2026-12-04 found more under this item: hub-03 (Just
  opening a game rewrites its save within a second, so a second copy's
  newer position is lost), filed inside GHUB-0288; hub-17 (Score table
  is read-modify-write on a cached QSettings with no refresh, so a
  second copy can lose a best score; views also keep a stale table after
  Scores::clear), filed inside GHUB-0291. Work them together.
  Also holds runners-holdline-07 (full review 2026-12-04, LOW): the
  runner best-score table is read, changed and written back without a
  lock, so two running copies can lose a score —
  src/runner/runnerview.cpp:204. Moved here from GHUB-0323 per the
  2026-12-05 triage ("waits on GHUB-0174").
  2026-12-07: owner accepted the recommendation. Left as is: saves are
  already safe, and --game windows are intentional.
  **Layman:** Clicking the launcher twice gives you two Games windows instead of bringing the one you have to the front.
  Kind: feature.
  Source: in-session-2026-09-03, split out of GHUB-0067.

## The score book on a phone

A replacement for the paper score book the owner's family keeps at the table on
a Friday. It is NOT a companion to the desktop game and it does not play
Canasta: four people play with real cards, and the phone keeps the book. It
therefore does not reimplement the scoring -- they work each hand out
themselves, as they do now -- and the only numbers it shares with the game are
the opening minimums, guarded by scripts/scorepad-check.py.

- ✅ [GHUB-0118] **A phone joining the table shows a loading screen instead of an empty board.**
  Found by running two live clients rather than by reading the code. The
  Realtime Database socket genuinely takes a few seconds to come up --
  measured, the sequence is attached, connected=false, connected=true,
  then the first delivery -- and during that window a joining phone was
  rendering an empty board reading 0/0 against "? + ?". That is
  indistinguishable from failure at a table.

  It now shows a slow, large pulse and says what is happening, with a way
  out. Slow and large deliberately: a small fast spinner is harder for
  the owner to see and unpleasant besides, and the motion is dropped
  entirely under prefers-reduced-motion.

  A watcher that already holds last week's book is shown THAT rather than
  the spinner, and it refreshes in place when the live one lands. A stale
  board beats a spinner.

  Two bugs came out of the same testing, either of which would have
  stranded three of the four phones. A watcher's phone starts with no
  book, so it landed on the SETUP screen, which had no way to join at
  all -- there is now an "Or join the table" panel there. And the waiting
  screen was inside gameView(), so a phone in a room but holding no book
  fell through to setup regardless; it is its own view now, checked
  before the setup branch.
  **Layman:** While a phone is connecting it says so, rather than showing a blank scoreboard that looks broken.
  Kind: ux.
  Source: user-request-2026-08-24.

- ✅ [GHUB-0119] **A short address for the score book, blocked at the registrar.**
  The owner asked for csc.antsprojectshub.co.za instead of
  milnet01.github.io/games-hub/scorepad/. Everything on our side is
  ready: the subdomain is unused, the domain already resolves to GitHub
  Pages by A record, so it is one CNAME -- host `csc`, target
  `milnet01.github.io` -- plus the custom domain field in the repo's
  Pages settings.

  Blocked at TrueHost, who registered the domain: the Manage page offers
  Overview, Auto Renew, Nameservers, Registrar Lock, Contact Information,
  Private Nameservers, Cloudflare Push and AI Website Builder, and no DNS
  record editor.

  That was first written up here as TrueHost not offering record editing
  without a hosting package, and that is WRONG. Their support chat gave
  the real cause on 2026-08-24: "the domain's DNS zone is not available
  in the Client Area, so the support team must restore or create it
  before this option will work". The zone is missing or broken rather
  than withheld, the editor is expected back with it, and support have
  taken the CNAME as a ticket.

  Which introduces the risk this bullet now exists to guard. A zone that
  is RECREATED rather than restored may come back without the records
  that are serving the site today, and nothing warns anyone before the
  site goes dark. Captured 2026-08-24 while still live, and these are the
  whole exposure: A on the apex to 185.199.108.153, .109.153, .110.153
  and .111.153, and www as CNAME to milnet01.github.io. There are no MX
  records at all, so no email rides on this zone -- which is the single
  biggest thing that could have gone wrong here and does not apply.

  Three routes, and the ordering is deliberate. A support ticket asking
  TrueHost to add the one record: no risk, a day or two. Cloudflare Push,
  which would give full DNS control free and forever, but moves DNS for
  the WHOLE domain including the live website and the email -- NOT
  recommended, and it was declined here rather than deferred, because
  risking a working site for a shorter address to a Canasta scorepad is
  not a trade worth offering. Or leave it, which costs nothing: the
  address is typed once per phone and then lives on a home screen.

  Two things to know if this is picked up. Setting a custom domain on
  this repo makes the score book answer at csc.../scorepad/ rather than
  at the root, since Pages serves the whole repository -- landing the
  root on the score book needs either a redirect at the repo root or a
  Pages-from-workflow deploy publishing scorepad/ alone. And the working
  address keeps working either way, so nothing has to be switched over in
  a hurry.
  2026-12-07: unblocked. The owner added CNAME canasta ->
  milnet01.github.io in TrueHost's DNS Manager (verified on
  ns1.cloudoon.com and 1.1.1.1). Pages custom domain set to
  canasta.antsprojectshub.co.za (GitHub committed CNAME, be71f53). A
  root index.html forwards the bare address to scorepad/ (9a208d8, live
  on the next push). Left: the https certificate, then enforce https.
  2026-12-08: unblocked. DNS, custom domain and enforced https are done
  (owner OK 2026-12-07). Left: push 9a208d8, then check the bare address
  opens the score book.
  2026-12-16: shipped. https://canasta.antsprojectshub.co.za/ answers
  200 and forwards to scorepad/, which serves "Canasta Score Book".
  **Layman:** The score book works, but its web address is long; a shorter one needs a change the domain provider will not let us make ourselves.
  Kind: chore.
  Source: user-request-2026-08-24.

### 🧰 Tests

- ✅ [GHUB-0235] **The Windows test box builds with exactly the flags CI's Windows leg uses.**
  scripts/wintest-build.ps1 hand-copies ci.yml's Configure line. It
  reads only the werror value out of ci.yml (via wintest-ci.sh), so when
  GHUB-0043 added -DGAMESHUB_UPDATER=ON to ci.yml the box kept building
  without it: a green wintest run on 96cbe62 never compiled
  src/update/updater.cpp, the file whose Windows break it was run to
  check. Fixed by hand in ac6e3bf (the ps1 now passes the flag), but the
  copy will drift again on the next flag.
  Fix: have wintest-ci.sh read the whole Windows Configure line's -D flags
  out of ci.yml, as it reads werror, and pass them through -- or fail
  loudly when ci.yml's Windows configure carries a flag the script does
  not pass. Check: add a dummy -D flag to ci.yml's Configure and see the
  wintest run either use it or refuse.
  Done 2026-11-10 in 6df1455. wintest-ci.sh reads every -D flag off
  the build job's Configure step at the commit under test, with the
  Windows matrix row filled in, and refuses what it cannot pass through.
  Checked: the reader passes a made-up -DGHUB_DUMMY=1 through and
  refuses a spaced value and an unset matrix key; the old reader sent
  werror alone. A wintest run on 6df1455 configured with CI's exact line
  and passed 10/10.
  **Layman:** The spare Windows computer that checks a change before it is pushed tests the same build CI does, rather than a slightly different one.
  Kind: fix.
  Source: found-2026-11-05-building-GHUB-0043.

### 🎨 More games, if wanted

- 💭 [GHUB-0021] **More card games, none of which need a new asset.**
  Beyond the
  queue above the traditional catalogue is enormous and entirely free, roughly
  cheapest first: **War**, **Go Fish**, **Old Maid**, **Beggar-my-neighbour**
  (trivial rules, and the first genuinely child-friendly games here);
  **Crazy Eights** (the public-domain game Uno was built from — free under its
  own name, but do not use Uno's name, colours or card faces); **Sevens**, also
  called Fan Tan; **Whist** and **Euchre**, both reusing the Hearts shape;
  then **Rummy 500**, **Cassino**, **Pinochle**, **Bezique**, **Scopa** and
  **Briscola**, each needing its own scoring. All reuse `src/cards/`.
  **Layman:** A long list of traditional card games that would be cheap to add.
  Kind: research.
  Source: user-request-2026-08-10.

- 💭 [GHUB-0022] **Board games, on the same test and the same answer.**
  **Nine Men's Morris**, **Fox and Geese** and **Alquerque** are small and
  close in shape to the Draughts board already built. **Gomoku** and **Four in
  a Row** (Connect Four's game under a generic name) are small.
  **Backgammon** needs dice, a doubling cube and a real opponent — medium to
  large, and the most likely to actually be played. **Mancala** and
  **Dominoes** look like nothing else on the tile grid. **Snakes and Ladders**
  (the ancient *Moksha Patam*) and **Pachisi** are pure race games and suit
  children. **Go** has tiny rules and an opponent that is a research project —
  ship it only if a weak opponent is acceptable, and say so on the tile.
  **Halma**, **Hnefatafl**, **Shogi** and **Xiangqi** are deeper cuts, all
  free.
  **Layman:** A long list of traditional board games that would be safe to add.
  Kind: research.
  Source: user-request-2026-08-10.
  Three things this list does not say, added 2026-08-20 after the
  owner asked whether Backgammon was safe. It is — it is on the
  Standing rules "Safe, public domain" list by name — but the reason
  it is safe is not the whole licensing question.

  **The standing rules cover assets and rule TEXT, and not third-party
  CODE or data.** That is the gap, and it bites hardest on exactly the
  two games here with the hardest opponents. GNU Backgammon is a GNU
  project and therefore GPL, and its trained neural-net weights are
  the reason a strong backgammon bot is hard to write; GNU Go is GPL
  too. Lifting either the code or the weights into this MIT repository
  would be a licence violation, and "it is only a data file" is the
  form the mistake takes. A weak opponent written from scratch is
  compatible; a strong one borrowed is not. Same test as the assets
  rule, applied to code.

  **Backgammon would be the first game here with dice, and the dice
  land on a trap already documented.** cards/card.cpp explains why the
  shuffle is hand-written: the standard pins what mt19937 emits but
  not how std::shuffle or std::uniform_int_distribution consume it, so
  two implementations differ from identical state. A die roll must
  therefore come from rng() directly (rng() % 6) rather than
  std::uniform_int_distribution<int>(1, 6). It does not matter for a
  local game against the computer; it decides whether two machines can
  ever agree on a roll.

  **Every two-player game on this list grows GHUB-0080.** Backgammon,
  Nine Men's Morris, Gomoku, Four in a Row, Halma, Hnefatafl, Shogi
  and Xiangqi are all two-player, so each one added is another game
  that could take a human opponent — and GHUB-0080's scope is
  deliberately the games that already have one. Worth deciding
  together rather than separately.

  Also worth knowing when picking from this list: any new game should
  arrive with a rules core, because six of the fourteen do not have
  one and are untestable for it (GHUB-0066). A fresh game is the cheap
  time to get that right.

- 📋 [GHUB-0221] **An original falling-block game, in the genre but not a copy of any one game.**
  The mechanic is free to use: pieces fall into a pit, the
  player steers and turns them, and filled rows clear. What is
  protected is a particular game's name and its look taken whole.
  In Tetris Holding v. Xio (US, 2012) the clone lost because it
  copied the narrow 10x20 pit, the seven four-square pieces drawn
  as bricks, the next-piece preview, the landing outline and the
  row-clear look, all together.

  So this game differs on purpose:
  - Its own name, with no "-tris" in it.
  - Pieces of three or five squares, not the seven four-square ones.
  - A wider, shallower pit.
  - A rule of its own beyond filling rows, for example matching
    patterns.
  - Its own art and sounds; not the folk tune the famous game uses.

  Built for the owner: large squares, an unhurried pace, a pause
  key, and each shape marked by a pattern as well as a colour so it
  can be read slowly. A rules core plus a view, like every game.

  Not legal advice. Before it ships in a public release, a short
  check with someone who knows copyright law is cheap insurance.
  **Layman:** A game where shapes fall and you fit them together, with its own name, shapes and look.
  Kind: feature.
  Source: user-request-2026-11-04.

### 🧹 Decided against, with reasons

Kept because the reasoning is the useful part: without it these get proposed
again.

- 💭 [GHUB-0023] **Cutting the pack, in Canasta — not built, deliberately.**
  At
  a table the cut stops the dealer stacking the deck and breaks up cards left
  clumped from the last hand. Neither can happen here, because every deal is a
  fresh random ordering, so a cut would be an animation that changes nothing
  and putting one on screen implies it matters. What *does* rotate is the deal:
  each hand a different seat deals and the player to their left leads, so the
  advantage moves round the table as it should. If a cut is ever wanted it
  belongs in the house-rules dialog as honest decoration, labelled as such.
  **Layman:** Cutting the cards would look right but change nothing, so it was left
  out.
  Kind: investigate.
  Source: user-request-2026-08-10.

- 💭 [GHUB-0024] **Choosing your colour, in Chess or Draughts — scope, not oversight.**
  Both put the human on the side that moves first, White and Red,
  and neither offers a swap or a board flip. That keeps `advance()` a single
  path with one `m_human`, which is the shape every engine game in the hub
  shares. Worth adding one day, but add it to *both* games at once and to that
  shared shape rather than special-casing Chess.
  **Layman:** You always play the side that moves first; changing that touches both
  games at once.
  Kind: enhancement.
  Source: in-session-2026-08-10.

## Standing rules — choosing what to add

Narration, not work. No bullet here takes a status.

**Game rules cannot be copyrighted; names and specific artwork can.** That is
the whole test, and it is why every game here is either centuries old or has a
generic name.

**Avoid** — actively enforced trademarks: Tetris (the most aggressively
defended, including the look), Scrabble, Monopoly, Connect Four, Uno, Yahtzee,
Battleship, Pac-Man, Space Invaders, Bejeweled.

**A rename often fixes it**, because only the name is owned: Battleship's
pencil-and-paper ancestor is fine as *Sea Battle*; Yahtzee derives from the
public-domain dice game *Yacht*; Breakout and Pong are Atari names but the
genres are free.

**Safe** — public domain: Chess, Draughts, Backgammon, Go, Gomoku, Nine Men's
Morris, Mancala, Dominoes, Cribbage, Canasta, Gin Rummy, Whist, Euchre,
Blackjack, Spades, Sudoku, Hangman, Mahjong solitaire, and every solitaire
variant.

**Two standing rules for anything added:**

1. **No third-party assets.** Art is drawn with QPainter, sounds are
   synthesised by `tools/make_sounds.py`. This is what keeps the whole
   repository original under one MIT licence — do not introduce a downloaded
   image, font or sound sample without changing the licensing story first.
2. **Do not copy rule text verbatim** from a published rulebook. The rules are
   free; a particular author's wording is not.
