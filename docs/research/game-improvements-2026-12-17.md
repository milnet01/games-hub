# Game improvements from research — 2026-12-17

Genre: record

What published work and the genres' best games suggest for each game, and
which roadmap item carries each idea. The items are in ROADMAP.md, section
"Livelier games — from research, 2026-12-17". Ideas are genre mechanics only:
no name, art, sound or layout is taken from any one game.

Most sources were read as abstracts or designer articles; few full papers
opened. Where a row rests on genre practice alone, it says so.

## Across every game

- **A moderate amount of feedback beats none and beats a flood.** Kao,
  "The effects of juiciness in an action RPG", Entertainment Computing 34,
  2020 (doi 10.1016/j.entcom.2020.100359): both no juice and extreme juice
  lowered play time and experience. Hence one Effects setting.
- **Hit-stop, sound that matches the hit, and camera kick carry impact.**
  Lin et al., "What Features Influence Impact Feel?", 2022,
  https://arxiv.org/abs/2208.06155.
- **Good feedback is coherent and says what happened.** Hicks, Dickinson,
  Holopainen, Gerling, "Good Game Feel", DiGRA 2018,
  https://dl.digra.org/index.php/dl/article/view/936.
- **Tune, then amplify, then remove friction.** Pichlmair and Johansen,
  "Designing Game Feel. A Survey", 2020, https://arxiv.org/abs/2011.09201.
- **Low vision:** no meaning in colour alone; high contrast; a game-speed
  option; a way to calm background movement; no flicker.
  https://gameaccessibilityguidelines.com/full-list/

## The two runners

- **Rhythm first, obstacles second.** Smith, Treanor, Whitehead, Mateas,
  "Rhythm-Based Level Generation for 2D Platformers", FDG 2009. Hand-built
  chunks with an easy-to-hard ladder: Thompson, "Keep Running", Game
  Developer. A rest after each hard stretch.
- **Near misses are the strongest pull to play on** (a match-3 study in the
  Journal of Gambling Studies, https://pmc.ncbi.nlm.nih.gov/articles/PMC5445157/);
  reward them honestly, never fake them.
- **Lower difficulty raised retention** in a 300,000-player field trial
  (Ascarza, Netzer, Runge, 2023 draft). Hence a Relaxed pace.
- Genre practice: shield, magnet and double-score pick-ups with a visible
  timer; a combo multiplier lost on a hit; three goals a run; rare gems on a
  risky line; a run summary saying what was nearly beaten.

## Pinball

- **Early, reliable wins and visible consequences.** Lockhart, "Casual
  pinball", Game Developer, 2014. Modes easy to understand though not easy to
  finish.
- **Lights brighter in the centre; a fixed full-table view; accessibility
  modes; rare, mechanical sounds.** Adams, "The Unique Design Challenge of
  Pinball Simulations", Game Developer, 2005.
- **Sub-steps stop a fast ball passing through a flipper; flipper friction
  turns slide into spin, which is how a player catches the ball.**
  Gustafsson, "Pinball physics", 2016, https://blog.voxagon.se/2016/02/25/pinball-physics.html.
- Genre practice: ball saver, skill shot, rollover lanes, drop targets,
  spinner, kickback, missions leading to a final mode, multiball, nudge
  with a tilt warning, callouts on the table.

## Arcade

- **Every bomb pattern leaves a way to survive; each wave a small puzzle;
  bright, outlined shots; few bullets.** "Designing smart, meaningful
  shmups", Game Developer.
- Snake: movement style drove experience more than anything else in one
  small study (University of Glasgow, unverified). Speed choice, wrap and
  obstacle modes are genre practice.
- 2048: undo and grid sizes are common additions (Wikipedia, secondary).

## Card games

- **About 18% of Klondike deals can never be won.** Blake and Gent, "The
  Winnability of Klondike Solitaire and Many Other Patience Games",
  https://arxiv.org/abs/1906.12314. Hence a winnable-deals option.
- **Opponents weakened and varied on purpose were more fun.** Carleton
  College "Breaking Hearts" project, 2025 (student work).
- **Daily rewards help some players and feel like a chore to others**
  (Frommel and Mandryk, CHI PLAY 2022): anything daily stays optional.

## Board games

- **Human-like play at a chosen strength feels better than the best move
  plus noise.** McIlroy-Young et al., "Aligning Superhuman AI with Human
  Behavior: Chess as a Model System", KDD 2020, https://arxiv.org/abs/2006.01855.
- **A hint that fades its help: piece, then square, then reason.**
- **Adaptive difficulty did not raise enjoyment in one pre-registered study**
  (Royal Society Open Science, 2023): keep levels visible and chosen.

## Puzzles

- **No-guess Minesweeper: a human-style solver opens the board from the
  first click and mines move until it solves.** Tatham,
  https://www.chiark.greenend.org.uk/~sgtatham/quasiblog/mines-solver/.
- **Sudoku difficulty is best rated by simulating a human solver.** Pelánek,
  2014, https://arxiv.org/abs/1403.7373. The same technique list names hints.
- **Frequent hints lower motivation**: hints are asked for, and graduated.
- **A cube tutor that shows the next step on the cube itself raised
  learners' scores by a quarter.** Ren et al., "Rubikon", DIS 2025,
  https://arxiv.org/abs/2503.12619.
