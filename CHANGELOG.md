# Changelog

Genre: record

Notable changes to the Games hub. Newest first, in the shape
[Keep a Changelog](https://keepachangelog.com/en/1.1.0/) sets out.

Started 2026-08-11, so it does not reach back to the first fourteen games —
`ROADMAP.md` and the git log carry that history.

## [Unreleased]

### Added

- **Canopy Chase: a new arcade game** (GHUB-0485)
  Fly a hover-bike through a glowing alien jungle and shoot the gold riders
  before they escape. Left and Right steer, Up and Down change speed, Space
  fires. Red plants stand in rows with one gap, and a light on the dash shows
  which side is open. Each wave is faster with the plants closer together. A
  crash costs one of three lives and gives a short shield. The five best
  scores are kept. It keeps 60 frames a second in a large window by drawing
  the scene at a capped size and stretching it.

- **Ruin Runners: new dangers arrive one at a time** (GHUB-0487)
  Further into a run, a boulder rolls at you faster than the ground comes, and
  side-on a crumbling floor gives way if you stand on it. In Lanes a block
  slides into its lane as you come. Each is met first on its own, with a rest
  before and after.

- **Ruin Runners: ledges to jump onto** (GHUB-0491)
  Some rests hold a ledge with a line of coins: side-on a shelf at one of two
  heights, in Lanes a raised block in one lane. Late in a run, ditches widen so
  a jump needs timing, and a duck can follow straight after a jump.

### Changed

- **Ruin Runners: a stone guardian chases you, and rare hearts heal** (GHUB-0490)
  Every stumble, even one a shield takes, brings the guardian a step closer,
  and a third stumble close together catches you, whatever hearts are left.
  It falls back after twelve quiet seconds. "Guardian near" and "Guardian
  close!" show under the hearts. Far apart, late in a run, a heart waits on a
  high ledge or at the end of a high route: it gives back a lost heart, or
  pays coins when your hearts are full.

- **Ruin Runners: goals raise your multiplier, and a high route appears** (GHUB-0489)
  Meet all three of a run's goals and the score multiplier's base rises by one
  for the rest of the run, and three fresh goals appear. A knock puts the
  multiplier back to the base rather than to one. Now and then, late in a run,
  large bright coins lead up onto a high route of three ledges with roots to
  jump and more coins; the ground below stays a safe way through.

- **Ruin Runners: each season plays differently** (GHUB-0488)
  Autumn drops logs onto the path, with a growing shadow first. On winter ice
  a duck lasts a moment after you let go, and in Lanes a lane change takes
  longer. The dry season brings many more crumbling floors, and cracked tiles
  in Lanes. When the jungle comes round again, vines swing across the path. A
  banner names each season's danger, and each is met first on its own.

- **Ruin Runners keep getting harder for the whole run** (GHUB-0486)
  The pace and the obstacles no longer level off. Difficulty rises in waves,
  each ending in an easier stretch to catch your breath.

## [1.4.0] - 2026-12-23

**Theme:** Getting it to other people

### Added

- **Sea Battle: hide your fleet and hunt the computer's** (GHUB-0462)
  Two seas of ten by ten squares and five ships each. Drag a ship to move it,
  click it to turn it, or use the arrow keys, R and Space; Place for Me lays
  the fleet for you. Then call squares in turn until one fleet is sunk. Easy
  fires at random and finishes a ship it hits; Hard works out where the ships
  left could lie. The computer never looks at your hidden ships. Salvo gives
  one shot a turn for each ship you have afloat. A miss is a ring and a hit a
  cross, the last shot is marked and said in words under the seas, and the
  ships sunk are listed beside them. A game left half way comes back, and the
  level and the salvo switch are kept.

- **Twisty Cube: a guide that shows how to solve the 3×3** (GHUB-0448)
  Press Guide, or the H key, and an arrow on the cube shows the next turn.
  Drag along it to make the turn. The words beside or under the cube say what
  the turns are for, one layer at a time, until the cube is solved. Make a
  different turn and the guide goes on from there. The choice is kept. Other
  shapes have no guide yet, and say so. A solve the guide helped with sets no
  best time, and the cube says so (GHUB-0465).

- **Sudoku: hints that name the trick, Undo and Redo, and Auto Marks**
  (GHUB-0447)
  Press Hint, or the H key, and it names the trick to use and rings where to
  look; press again to see what to notice; press again for the digit and the
  reason. Where a digit takes several steps, keep pressing. A wrong digit is
  shown first. Undo (Ctrl+Z) and Redo (Ctrl+Y) go back and forth through every
  change, pencil marks included, even after closing the game. Auto Marks
  writes the pencil marks and keeps them up to date, and the choice is kept.

- **Minesweeper: No-Guess Boards, and a Hint that says why** (GHUB-0446)
  Turn on No-Guess Boards and every new field can be cleared by thinking
  alone, with the same number of mines. The choice is kept, and best times
  on those fields are kept apart. If the game ever fails to find such a
  board it says so. Press Hint, or the H key, to see which numbers to read;
  press again for a square they settle, with a tick if it is safe or a
  cross if it is a mine; press again to read why. When nothing is certain
  the hint says you have to guess.

- **Chess and Draughts: taken pieces and a move list beside the board**
  (GHUB-0444)
  The pieces each side has taken stand beside the board, drawn as they are on
  it, with every move so far listed below and the newest one lit. Turn the
  mouse wheel over a long list to look back. Draughts squares now show the
  numbers its list uses. Move Dots, Taken Pieces and Move List on the toolbar
  each turn one thing on or off, and each choice is kept. In a window too
  narrow for them the board stays as it was.

- **Chess, Draughts and Reversi: a Hint in three steps** (GHUB-0443)
  Press Hint, or the H key, once and a ring shows which piece to look at.
  Press again to see where it goes, and again to read why, such as "It takes
  the rook, and nothing can take back." In Reversi the first press shows
  which quarter of the board to look in. The words are large, sit beside the
  board and stay until you move. Hints are counted and cost nothing.

- **Mahjong Solitaire: four shapes of heap** (GHUB-0442)
  Steps, Four Towers, Causeway and Crossroads on the toolbar lay the heap
  out in that shape and deal a new one. Every shape can be cleared, and
  each keeps the tiles as large as before. The choice is kept, and a saved
  game comes back in its own shape.

- **Hearts: three computer levels, Undo, and a line saying why** (GHUB-0441)
  Easy, Medium and Hard on the toolbar choose how the computers play, and
  the choice is kept. Easy players are hasty and give points away the way
  a beginner does; Medium play as before; Hard players count the cards,
  hunt the queen of spades and run out of short suits. With Say Why on,
  each computer card comes with a large line on the table, such as "West
  played the 9 of clubs: it stays under the 10 of clubs", and the computer
  waits while you read it. Undo, or Ctrl+Z, takes back your last card
  until you play the next one.
- **Solitaire, Spider, FreeCell and Pyramid: a win that celebrates, and statistics** (GHUB-0440)
  Winning sends the finished cards falling from their piles, one by one,
  bouncing across the table; any key or click skips it. Then a large panel
  on the table shows your games played and won, win rate, wins in a row,
  most wins in a row and best time, and Enter or a click deals again. The
  new Statistics button shows the same panel at any time. A game counts
  once you move a card. The figures are kept, and clearing the scores
  clears them too. The Effects setting sets how many cards fall; Off
  shows the panel at once.
- **Solitaire and FreeCell: Winnable Deals Only** (GHUB-0439)
  Turn it on and every new deal is one the computer has already found a
  way to win, so no game is lost before the first card moves. The status
  line says "Winnable deal" while it holds. The choice is kept.
- **Solitaire, Spider, FreeCell and Pyramid: a Hint that says why** (GHUB-0438)
  The new Hint button, or the H key, puts a ring round a card, then round
  where it can go, and says in words on the table why that move helps:
  "Move the 9 of hearts onto the 10 of spades: it frees the buried ace of
  spades." Each hint is counted beside the score and costs nothing. No card
  changes size for it.
- **Snake: a gliding snake, a burst on each apple, and a choice of speed** (GHUB-0435)
  The snake now slides smoothly from square to square instead of jumping,
  with a rounded body that narrows to its tail. Each apple bursts into
  sparks with a ring and its points rising from it. Slow, Medium and Fast
  choose how fast a new game sets off, and the choice is kept.
- **2048: sliding tiles, bursts, more board sizes and a mark on every tile** (GHUB-0437)
  Tiles now slide to where they go, joined tiles swell as they meet, and
  the new tile grows in. A new biggest tile from 128 up bursts with sparks,
  bigger for bigger tiles, and from 2048 its number is shown across the
  board as the game carries on. Boards of 3 × 3, 5 × 5 and 6 × 6 join the
  4 × 4, each with its own best score, and the choice is kept. Every tile
  has a small die in its corner counting its doublings, so no tile is told
  by colour alone, and tiles past 2048 have colours of their own.
- **Snake: Wrap, Blocks and Bonus** (GHUB-0436)
  Three new ways to play beside the classic Walls. In Wrap the snake leaves
  one edge and comes back in at the other, shown by a dashed bright edge. In
  Blocks, stone blocks marked with a cross stand on the board, never in the
  snake's way at the start and never shutting off a square. In Bonus a gold
  star worth 50 points follows every four apples, with a ring that shrinks
  as its time runs out. Each way keeps its own best score, and the choice is
  kept.

- **Hold the Line: formations, the Brood Mother, and pick-ups** (GHUB-0434)
  Each wave now comes in its own shape: the wall, the arrowhead, the lattice
  and twin flocks, named on the banner as the wave starts. Every fifth wave
  brings the Brood Mother, a large attacker over an escort of pods: only her
  glowing side can be hurt, her armour turns shots aside, and the glow moves
  to her other side after three hits. Gold marks under her count the hits
  still needed. One attacker in twelve, and the Brood Mother, drops a
  pick-up to catch with the cannon: a shield that stops one bomb, a wider
  shot, or slower bombs. Each lasts 15 seconds, shown at the bottom right
  with a bar that drains.

- **Hold the Line: hits you can feel, a bonus ship, and chains** (GHUB-0433)
  Each kind of attacker now bursts with its own sound, light for the
  jellyfish and a heavy clank for the armoured pod, and the picture holds
  for a split second as a hit lands (less with Effects on Gentle, none with
  Off). Fell attackers quickly one after another for a chain: each kill
  scores its points times the chain, up to five times, shown at the bottom
  left with a bar for the time left. Now and then a gold shell drifts across
  above the wave; it drops nothing, and shooting it scores a bonus.

- **Pinball: nudge the table, with a tilt warning** (GHUB-0430)
  The Up arrow shoves the table: the ball lifts and moves towards the
  middle, and the cabinet shakes (as far as the Effects setting allows). A
  second shove within half a second pushes nothing. Shove too often and
  WARNING shows on the table; once more and it tilts: the flippers stop and
  that ball's bonus is lost, until the ball is gone. The game always goes on
  with the next ball. One nudge every three seconds or so is always safe.

- **Pinball: a lock and multiball** (GHUB-0429)
  A round hole on the upper right, marked LOCK, holds a slow ball: that
  ball is locked and a new one waits in the launch lane. Lock a second and
  multiball begins: both locked balls come out and a third is launched.
  While it lasts the hole is the jackpot, worth 10,000, and throws the ball
  back out. The ball is over only when the last ball on the table is lost.
  Balls bounce off one another.

- **Pinball: missions, a finale and an end-of-ball bonus** (GHUB-0428)
  Four missions are offered one at a time, written on the table below the
  bumpers with how far each has got: light all three lanes, knock down the
  three drop targets, spin the spinner 30 times, and hit all three bumpers.
  Each scores 5,000. With all four done, a 30-second finale begins, in which
  every lane, bumper, slingshot and drop target scores 1,000 more; then the
  missions start again, worth more each round. Lanes, targets, bumpers and
  missions also build a bonus, counted in large figures on the table as each
  ball is lost. How to launch, the best score and the game over are written
  on the table too.

- **Pinball: a livelier table** (GHUB-0431)
  The ball leaves a short fading trail, and a glint on it turns as it
  rolls. Every hit throws sparks, and the points it scored rise large from
  the spot and fade slowly. Lamps glow brightest at their centre, like
  bulbs under plastic. While the table waits for a new game, its lamps run
  a light show of rings spreading from the middle. The Effects setting
  reaches all of it: Gentle halves the sparks and trail, and Off drops
  them, but the points still show.

- **Pinball: lanes to light, drop targets, a spinner and a kickback** (GHUB-0427)
  Each top lane lights as the ball rolls over it, and pressing a flipper
  moves the lit lanes along. Light all three and the multiplier lamps under
  them go up a step, to 5× at most, and the end-of-ball bonus is
  multiplied by it. Three orange drop targets on the right fall when hit; all
  three down lights the kickback, and a moment later a light runs along
  them and stands them up again. A spinner across the upper left turns as
  the ball passes through. A new outlane runs down the far left edge: a
  ball that goes down it is lost unless the red arrow at its foot is lit,
  when the kickback fires it back into play. The kickback is lit at the
  start of each game.

- **Pinball: a ball saver and a skill shot** (GHUB-0426)
  For ten seconds after each new ball reaches the table, a green glow and a
  shrinking bar over the drain show the ball saver is on; a ball lost then
  comes back to the launch lane, once a ball. Three lanes now sit at the
  top of the table. While the ball waits, one of them is lit gold and the
  gold lane moves along. The plunger meter, now running up the launch lane,
  has a mark for each lane: pull to the gold mark and the ball drops into
  that lane for a 5,000-point skill shot, called out in large words on the
  table. The soft half of the plunger now aims across the lanes, so a
  middling pull launches a little more gently than before; a full pull is
  as strong as ever, and fills a little more slowly.

- **Ruin Runner and Ruin Runner Lanes: rare gems, a set to find in every season** (GHUB-0425)
  Now and then a teal gem sits low just before something to jump. Only a
  jump begun late takes it, and it counts only if that obstacle is then
  cleared without a knock; running into it loses the gem. Gems come in
  three shapes, round, a diamond and a triangle, and each season has its own
  set of the three. Under the best score, the season's set shows a filled
  gem for each one found and an outline for each still to find. Gems are
  kept between runs and shared by both Ruin Runners.

- **Ruin Runner and Ruin Runner Lanes: obstacles in patterns you can learn** (GHUB-0423)
  Obstacles now come in short patterns with a beat of their own: two of a
  kind well apart, a steady three, a quick pair, long-short and short-long,
  and further in three on the beat or two quick pairs. A run opens on the
  easy ones and climbs to the hard ones, and after each hard pattern comes a
  breather with coins. Every gap is still at least as long as before, so a
  careful player can always get through.

- **Ruin Runner and Ruin Runner Lanes: three goals a run, and a summary at the end** (GHUB-0421)
  Each run sets three small goals, listed on the start card, such as
  "Collect 30 coins" or "Make 3 near misses". A banner cheers each one as
  it is met. When the run ends, the panel shows the score and how far short
  of the best it came, the best scores beside this run's goals, and how far
  each goal came. Goals grow as more are met; the count is kept between
  runs and shared by both Ruin Runners.

- **Ruin Runner and Ruin Runner Lanes: a Relaxed pace** (GHUB-0424)
  A new Relaxed pace button lowers the top speed to three quarters, for
  more time to read the path. Its best scores are kept in a list of their
  own, so they never compete with full-pace runs, and "Relaxed best" shows
  at the top right. Pressed before a run it takes effect at once; during a
  run, from the next one. The choice is remembered, and both Ruin Runners
  share it.

- **Ruin Runner and Ruin Runner Lanes: a livelier run** (GHUB-0422)
  The picture holds for a moment when the runner is knocked, so the knock
  is felt. Near top speed, light streaks rush past. The landing squash and
  the Lanes runner's lean into a lane change now follow the "Shake, flashes
  and bursts" setting: Gentle halves them, and Off turns them all off.

- **Ruin Runner and Ruin Runner Lanes: near misses and a score multiplier** (GHUB-0420)
  Passing very close to something without touching it pays a near-miss
  bonus, shown by a spark and the word "Close!". Ten coins in a row, or a
  near miss, raise a score multiplier, up to five times, shown large beside
  the score with a bar that fills with the coins in the row. A hit puts it
  back to one. The coin chime climbs a step each time the multiplier rises.

- **Ruin Runner and Ruin Runner Lanes: shield, magnet and double-coin pick-ups** (GHUB-0419)
  Now and then a round token with a pink rim lies on the path. A shield
  takes the next knock without costing a heart, a magnet pulls nearby coins
  to you, and a double makes every coin pay twice. Each lasts a few
  seconds. Under the hearts, a large badge shows each one running: its
  token, a ring that empties, and the seconds left; it pulses softly in its
  last seconds. Tokens lie only where running into one is already safe.

- **One choice for how lively the effects are** (GHUB-0418)
  Preferences has a new setting, "Shake, flashes and bursts": Off, Gentle
  or Full. It reaches the screen shake, the flashes and the bursts of
  sparks and dust in Ruin Runner, Ruin Runner Lanes and Hold the Line, the
  confetti when Twisty Cube is solved, and Pinball's lamps when the score
  moves. Off keeps a soft colour pulse, so a hit is still seen without
  anything shaking. Full, the look until now, is the default, and the
  choice is remembered.

- **Ruin Runner and Ruin Runner Lanes: seasons along the run** (GHUB-0260)
  A run passes from the jungle into autumn woods, then snowfall, then the
  dry season, and round again. The leaves turn orange and gold, snow
  settles on trees, ruins and the grass, or everything dries to straw. The
  sky warms or cools, and leaves, snowflakes or dust drift past. A banner
  names each season as you enter it. In Lanes the next season comes into
  view at the far end of the path. Obstacles and coins keep their colours
  in every season.

- **Mahjong: Japanese Riichi rules** (GHUB-0244)
  The European Mahjong Association's riichi rules join the Rule set menu.
  The tiles have no flowers, and fourteen stay back as a dead wall that
  shows the dora: bonus tiles that add to a win. A hand needs at least one
  named pattern, a yaku, to win. Call "riichi" when one tile from winning
  with nothing claimed and at least four tiles left in the wall: you stake
  1,000 points and must throw every tile
  you draw unless it wins. You cannot win on a thrown tile you have
  already thrown or let pass. Wins pay from han and minipoints, several
  players may win on one tile, and a drawn hand pays the players who were
  ready. Everyone starts on 30,000 points; a full game is the East and
  South rounds, and the final scores add a bonus by place. The computers
  declare riichi too. Riichi, the dora, and why you cannot win are all
  written on the table.

- **Mahjong: Chinese Official rules** (GHUB-0243)
  The tournament rules join Hong Kong in Mahjong's Rule set menu. A hand
  needs 8 points to win, scored from 81 named patterns; flowers count a
  point each but not toward the 8. Seven pairs, thirteen orphans and the
  knitted hands win as well as four sets and a pair. Patterns that the rule
  book says cannot be scored together are not. Every loser pays 8 points,
  and whoever threw the winning tile pays the hand's points too. The deal
  passes after every hand, so a full game is sixteen hands. The rules
  screen now says in one plain sentence what each pattern is, under both
  rule sets.

- **Twisty Cube** (GHUB-0253)
  A twisty puzzle in six shapes: cubes from 2×2 to 5×5, a pyramid, and a
  twelve-sided puzzle. Drag a sticker to turn its layer, or turn the whole
  puzzle round to see the far side; the keyboard does both. Every colour
  carries a mark of its own, such as a circle, a star or a heart, printed
  on the sticker so it turns with its piece. Every scramble is made of
  real turns, and the tests play each one back to prove it solves. The
  stickers are glossy and catch the light, a turn snaps into place, and a
  solve spins the puzzle in a shower of confetti. The clock starts on your
  first turn, and the best time for each shape is kept.

- **Ruin Runner Lanes** (GHUB-0241)
  Ruin Runner seen from behind the runner, heading into the ruins along
  three lanes. Change lane round tall carved blocks, jump fallen trunks
  and pits, and slide under gateways. Every row leaves a way through, and
  a sign under each lane says what the next row holds before it arrives.
  The path, the jungle, the ruins and the obstacles are painted with
  shading and texture, with sun rays and drifting leaves. Scored like Ruin
  Runner and kept in the same table of five best scores. Every course can
  be cleared: a perfect runner is tested and never hit.

- **Ruin Runner** (GHUB-0240)
  An endless runner through jungle ruins, seen from the side. Jump roots,
  carved stones and pits, and duck under walls that come down from above.
  The pace starts gently and rises the longer you last. A gold badge at
  the right edge says whether the next obstacle needs a jump or a duck,
  before it comes into view, and some coins follow the curve of a good
  jump. Three hearts, with a moment's safety after each hit. The score is
  the metres run plus five for every coin, and your five best scores are
  kept. `P` pauses. Every obstacle is large and outlined, and every
  course can be cleared: the game is tested by a perfect runner that is
  never hit.

- **Mahjong, four players** (GHUB-0239)
  The traditional table game against three computer players, by Hong
  Kong rules. Draw and throw tiles, claim a thrown tile for a set, and go
  out with four sets and a pair. A hand needs 3 fan to win. Every scoring
  feature of a win is written out in words with its value, and each
  player's running total is on the table. The last tile thrown is drawn
  large and said in words, with who took it. When you can claim a tile
  the game waits for you, however long you take. Every button shows its
  number key. A full game goes round four winds; an East round is the
  shorter choice. The rule set and the length are remembered. Chinese
  Official and Japanese Riichi rule sets are in the same menu (entries
  below). The tiles are Mahjong Solitaire's.

- **Mahjong Solitaire** (GHUB-0238)
  Clear a heap of 144 tiles in four layers by taking matching pairs. A
  tile can be taken when nothing lies on it and one of its sides is open.
  Every heap is dealt so that it can be cleared. Hint lights up a pair you
  can take, Undo puts pairs back, and Shuffle deals the tiles left onto the
  same places when no pair is free. The tiles are large and drawn by
  pattern rather than small print: circles, bamboo sticks and red diamonds
  laid out like the pips on a playing card, winds with a letter and an
  arrow, and a flame, a tree and a frame for the dragons. Tiles you cannot
  take yet are shaded a little, and that can be turned off.

- **Hold the Line** (GHUB-0237)
  A wave of attackers marches sideways and down towards a city at night.
  Shoot them from a cannon along the ground before they land, from behind
  four shelters that wear away under fire. Three kinds of attacker, each
  worth its own points, a bonus for every wave cleared, and each wave a
  little lower and faster than the last. It starts slowly and waits for
  you to move, `P` pauses, and your five best scores are kept and shown
  when a game ends. Everything is large and clearly outlined, and its look
  and sounds are its own.

- **Noughts and Crosses** (GHUB-0236)
  Three in a row on a 3 by 3 grid. Play the computer on Easy, which makes
  mistakes you can win from, or Hard, which never loses. Or choose Two
  players and take turns with someone at the same screen. The marks are
  large, a line is drawn through the winning three, and a sentence under
  the board always says whose turn it is. Who goes first swaps every game,
  and the opponent you choose is remembered.

- **Every game explains how to play it** (GHUB-0016)
  Help → How to play, or F1, opens the rules of the game on screen:
  what you are aiming for, how it plays here, and which keys and clicks
  do what. Large play makes the words larger there too.

- **The downloads can update themselves, once the signing key exists**
  The Linux AppImage and the Windows zip can check GitHub once a day for a
  new version, if you agree on first launch, and Help → Check for updates
  asks at any time. A new version is shown with what changed in every
  version you missed. On Linux, Update now downloads it, checks its
  signature, replaces the file and restarts, keeping your game; on Windows
  it opens the download page. Nothing is checked, and no menu entry shows,
  until a release is signed with the project's key, which does not exist
  yet. A copy built or installed any other way has none of this
  (GHUB-0043).

- **Sudoku plays with the mouse alone** (GHUB-0223)
  A row of large digit keys, 1 to 9 and Erase, sits under the grid.
  Click a square, then a key. In pencil mode the keys write notes. The
  grid is a little smaller to make room.

### Changed

- **Board, puzzle and card games: pieces settle, and a good move shines**
  (GHUB-0449)
  A piece, disc, flag, digit or tile settles as it lands, and cards run a
  touch past their place and back. A short glint crosses a piece you take, a
  card reaching its home pile, a Sudoku row, column or box you complete, a
  cleared Minesweeper field, a pair of Mahjong tiles and a winning line in
  Noughts and Crosses. Effects in Preferences softens both or turns them off.
  Nothing takes longer than it did.

- **Sudoku: each level is rated by how a person would solve it** (GHUB-0447)
  Hard puzzles now always need more than the simplest steps, and never a
  guess. Easy and Medium play as before. Best times are kept.

- **Chess: Easy and Medium make mistakes people make** (GHUB-0445)
  They used to pick at random among moves close to the best. Now on some
  turns they look less far ahead, or miss a queen, rook, bishop or knight
  attacking from a distance, and Easy is quick to take a piece. They still
  take what is left for nothing and never miss a checkmate they can give at
  once. Both are easier to beat than before, Easy the most. Hard plays
  exactly as it did.

- **Solitaire: a hint's reason keeps off the cards at 4K** (GHUB-0458)
  When a column has grown to the foot of the window, a long reason used to
  shrink and sit over it. It now moves to the widest patch of free table,
  as FreeCell's does, and stays at its full size.

- **Hearts: the cards grow with the window** (GHUB-0456)
  Your hand, the trick and the other players' stacks used to stop growing
  at a small size, so at 4K your cards were about a twentieth of the
  screen wide. They now grow with the window, nearly four times as large
  at 4K and half again as large at about 1390x1130, and the players' names
  and card counts grow with them. A wide hand overlaps a little, leaving
  every card's pips in view.

- **Canasta: Expert guards a big discard pile harder** (GHUB-0108)
  The bigger the discard pile, the more an Expert computer prefers to throw
  a card the other players have already thrown away themselves, so it is
  less likely to hand you a large pile. Easy, Medium and Hard play as
  before.

- **Pinball: a held flipper catches the ball** (GHUB-0432)
  Hold a flipper up and a ball rolling down towards it now settles at the
  flipper's base, ready to aim, instead of skating up the flipper and off
  its end. A ball dropping hard onto a raised flipper still bounces off, as
  on a real table. Checked at the same time and left as they were: a fast
  ball never passes through a flipper, and a hit nearer the tip sends the
  ball off harder.

- **Ruin Runner: the score strip and message boxes look like Lanes'** (GHUB-0416)
  The hearts, score and best now sit on dark rounded plates, so they read
  over the leaves, and the hearts are glossy. The start, pause and game-over
  boxes gain the thin inner gold rim Lanes has. Lanes and Hold the Line
  look as before.
- **Pyramid: cards grow about 8% in a narrow window** (GHUB-0411)
  When the window's width, not its height, limits the cards, they now
  use the room the widest row needs instead of leaving a spare band.
  At 3840x2160 and at the smallest window nothing changes.
- **Mahjong: the help names Enter and Space between hands** (GHUB-0378)
  The Controls section now says Enter or Space also goes on to the next
  hand once a hand is over, as the keys already did.

- **Mahjong: claim buttons are sized for the text they show** (GHUB-0370)
  Each button is now measured in the same size of type it is drawn in, so
  a button is a touch wider than before and a long label keeps its room.

- **Hearts: the status line says the same as the caption on the table** (GHUB-0368)
  The line under the board now reads like the caption over the cards, for
  example "Choose 3 cards to pass left — 2 chosen." and who led which suit,
  where it used to word them a little differently.

- **Ruin Runner Lanes gets harder as a run goes on** (GHUB-0259)
  Past the first few hundred metres, rows of obstacles come closer
  together and more of them fill two or three lanes, until about 1,500
  metres in. There is still always a way through, and still time to cross
  two lanes after each row.

- **Ruin Runner and Ruin Runner Lanes look richer** (GHUB-0262)
  The side-on run now has layers of scenery that pass at different
  speeds: mountains, temples and ruins in the haze, jungle, and ferns in
  front. Shafts of low sun and drifting motes light it. The path is laid in
  worn, cracked and mossed stones over earth. Stones, roots and walls are
  carved, mossed and shadowed, coins glint, and the runner carries a pack,
  kicks up dust and lands with a squash. In Lanes the runner gains the
  pack, a swinging tail of hair and the landing squash, motes drift in the
  sunlight, and the near flagstones catch the light. Every obstacle keeps
  its dark outline and its own colour.

- **2048 saves your best score the moment you pass it** (GHUB-0231)
  Before, the best was saved only when the board got stuck, so a game
  left with New Game lost the best the status line had been showing.
  Now neither New Game nor Undo can lose it.

- **Pinball's right Shift key works the right flipper** (GHUB-0234)
  Left Shift works the left flipper and right Shift the right one.
  Before, both Shift keys worked the left flipper.

- **Pinball's hint names the Shift keys** (GHUB-0379)
  It now reads "Z / M, Shift or ← → for the flippers".

- **Canasta's House rules give no bonus for going out concealed** (GHUB-0233)
  A House set that has never been edited now scores going out concealed
  as an ordinary going out, as the family plays it. Classic keeps its
  bonus, and a House value you have set yourself is kept.

- **P pauses Sudoku; pencil marks move to N** (GHUB-0226)
  P now pauses in every game that pauses: Minesweeper, Sudoku and Hold
  the Line. Sudoku's pause had no key before. Pencil mode, which was P,
  is now N, for Notes. If your fingers reach for P to write a pencil
  mark, use N instead: this is the one change in this release that stops
  something you did before from working.

### Fixed

- **Minesweeper and Sudoku: a hint's words cover as little as they can**
  (GHUB-0463)
  When the reason has to stand on the board, it takes the place that hides the
  fewest numbers, and its words no longer touch the edges of their plate.

- **Chess: the letters and numbers round the board stand on its frame**
  (GHUB-0460)
  On a large screen they hung half off a thin frame. The frame now grows with
  the board, in Draughts and Reversi too.

- **Twisty Cube: no scramble wastes turns just carrying the puzzle round**
  (GHUB-0464)
  About one 3×3 scramble in a hundred, and one 2×2 in nine, passed back
  through solved on the way, so it was shorter than it looked.

- **Solitaire and FreeCell: a hint about a buried card says "the" once**
  (GHUB-0459)
  It read "it frees the buried the 3 of diamonds".

- **Twisty Cube: a drag along the edge of a face turns the layer you meant**
  (GHUB-0448)
  A drag that began on a corner sticker could turn the layer crossing it.

- **Sudoku: a puzzle with a pencilled 1 is no longer lost on closing**
  (GHUB-0447)
  A saved puzzle with a 1 among its pencil marks was refused when the game
  was opened again, and a new puzzle took its place.

- **FreeCell at full screen: a hint's reason no longer covers the longest column** (GHUB-0455)
  On a large screen the columns reach the foot of the window. The sentence
  now goes to the free felt under the shorter columns, or beside the last
  one, wherever it can be set largest.
- **Solitaire, Spider, FreeCell and Pyramid: a hint's reason is easy to read** (GHUB-0453)
  The sentence saying why a hint helps is now set at about half again the
  height of a card's corner index, and larger under large play. It sits on
  free felt below the cards, and never over the stock or Pyramid's waste.
  While the hint's ring shows, the gold keyboard ring is hidden, so only
  one ring is on the table; an arrow key puts the hint's ring out.

- **Pinball: the words on the table no longer cover the bumpers or the balls** (GHUB-0451)
  Callouts such as MULTIBALL! now show at most two lines at a time, in a
  band below the bumpers, and every ball is drawn over them. The lock
  that starts multiball is announced as MULTIBALL! rather than as a
  confusing "BALL 0 LOCKED". A finished mission's points rise from the
  hit, like any other score. A bumper struck again while its points
  still show adds to them, rather than stacking a second number that
  left a dark smudge.
- **A best score that could not be saved is no longer called a new best** (GHUB-0401)
  When the settings folder cannot be written, a game used to celebrate a
  new best that would be forgotten on restart. It now does not, and the
  hub shows its "Settings cannot be saved" message, which now names best
  scores too.
- **Ruin Runner Lanes: the signs under the lanes are sharp on a 4K screen** (GHUB-0406)
  The jump, slide and go-round signs were stretched with the scenery on a
  large screen and looked soft. They are now drawn at the screen's own
  sharpness, like the score.
- **Ruin Runner: the grass along the path stays green in every season** (GHUB-0322)
  In autumn the grass beside the path turned the orange of the roots you
  jump, and in the dry season the gold of the coins. It now keeps its
  green and only takes the season's light, so roots and coins stand out.
  The trees and plants above the path still change colour.
- **Score book: a game filed before anyone reached the target is unfinished** (GHUB-0330)
  Past games used to give the win to whoever was ahead, even when the
  game was put away early. Such a game now reads "unfinished" and counts
  as nobody's win. Games filed with no target on record keep their old
  reading.

- **Score book: sharing gives up after about ten seconds with no signal** (GHUB-0331)
  Share used to sit on "Connecting" with nothing to press. It now stops
  and says the phone is offline. Phones following a table also read
  "Someone else is keeping score" in place of all four initials run
  together.

- **Score book: shared tables expire after about 30 days** (GHUB-0273)
  A table that has not been written to for about 30 days can no longer be
  read. The score book's README carries the updated database rules to
  paste into the console.

- **Score book: the sharing library is bundled** (GHUB-0272)
  It is bundled locally with the score book instead of loaded from a
  remote address, so sharing works offline once the book is installed.

- **Canasta: Rules in force describes the Classic freezing card correctly** (GHUB-0398)
  With the House option off, the card that freezes the pile lies across
  the middle of it, as a cross. The list said it lay square with the
  rest. It now says what is drawn.

- **Canasta: the Medium computer keeps the cards its opening leaves out** (GHUB-0404)
  Medium opened on just enough to meet the minimum, then laid the cards it
  had kept back on the same turn. It now holds them for the pile, as Hard
  does.

- **Canasta: Undo stops at the end of a hand** (GHUB-0304)
  After a computer went out, Ctrl+Z in the next hand could rewind into the
  finished hand and take its score away. Once the next hand is dealt there
  is nothing to undo.

- **Mahjong: a save that no longer loads says so** (GHUB-0315)
  A rules change can make a half-played game's save fail to load. The
  table used to deal a new game without a word. It now says on the board
  that the saved game was played under older rules, or could not be read,
  and keeps the old save until you make a move.

- **Snake: a snake that fills the whole board wins** (GHUB-0402)
  Eating the apple on the last free square used to leave the game running
  until the head ran into the old apple's square and died. It now ends the
  game there as a win.

- **Hub: headings stay larger than the text under a pixel-sized system font** (GHUB-0377)
  The tile names, the "Pick a game" heading, the filter buttons and the
  notices grew by points, which a pixel-sized font does not have, so they
  could come out smaller than the body text. They now grow in whichever
  unit the font uses. The donate dialog no longer says "three" places.

- **Ruin Runner: the runner's shadow follows where a fall begins** (runners-holdline-38)
  The shadow now goes out only where the runner would really fall, a few
  units inside the rim, instead of the moment it touches it. The help
  texts of the two runners and of Hold the Line now write their numbers
  (hearts, points, scores kept) as digits, read from the game itself.

- **Canasta: Restore Defaults in the House rules gives the House set** (GHUB-0384)
  The button used to put back the Classic rules, so the House rules you
  started with were gone after one click. It now restores the House set a
  new profile begins with.

- **Canasta: a new game or next hand lets go of anything you were holding** (GHUB-0369)
  Starting a new game with Ctrl+N while dragging a card kept the drag, and
  dealing the next hand kept any cards you had picked up. Both now start
  from a clean table.

- **Ruin Runner and Lanes: about 300 MB handed back when you leave them**
  At 4K the two runners hold the largest pictures of any game, and kept them
  for the rest of the session once opened. They are now let go when you go
  back to the games, and painted again, the same, when you return
  (GHUB-0057).

- **Chess: Hard answers in less than half the time**
  Hard often started a deeper look it could not finish and then threw it
  away. It now skips one it will not finish, and its moves are found faster
  too. Over ten middlegame positions a move took 57 ms on average instead of
  142, and in forty games against Medium it won as often as before
  (GHUB-0353).

- **Hold the Line: the computer rests once a game is over**
  Behind the game-over panel the whole 4K window was redrawn sixty times a
  second, keeping a processor core busy for as long as the panel showed.
  The stars now stop once the last spark has faded, and a new game starts
  them again (GHUB-0357).

- **Score book: a past game put back in play deals from the right player**
  Filed games did not keep who dealt first, so a game put back from Past
  games dealt from whoever was first dealer in the book now. Each filed game
  now keeps its first dealer and gets it back. Games filed earlier have none
  and load as before (GHUB-0329).

- **Ruin Runner Lanes: about 90 MB less memory after a long run at 4K**
  The scenery each season is drawn with in the distant haze stayed in
  memory for good once that season had passed, about 30 MB a season. It is
  now let go when the season is out of sight, and made again when it comes
  round (GHUB-0363).

- **The volume slider no longer rewrites the settings file at every step**
  Dragging it from silent to full wrote the whole settings file 101 times,
  each write waiting on the disk, so a drag could stutter. The sound now
  changes as you drag and the level is stored once, when you let go
  (GHUB-0354).

- **Smoother animation on a 4K screen** (GHUB-0345)
  At 3840 by 2160, dealing, dragging and sliding cards drew slower than the
  screen refreshes in most card games, because the cloth was painted again
  for every frame. It is now painted once, and a card game's frame takes
  about half the time it did. Mahjong Solitaire's hint and the pair you take
  no longer redraw the whole heap, Twisty Cube's clock no longer redraws the
  puzzle twice a second, and both Ruin Runners draw a little faster. A
  chess piece sliding home redraws only the squares it crosses, about a
  seventh of the work.

- **Reversi and Draughts: the computer thinks faster** (GHUB-0346, GHUB-0175)
  On Hard, Reversi's computer takes about a third of the time it did to
  choose a move, and Draughts' about a fifth. It plays exactly the same
  moves as before.

- **Mahjong: the table no longer slows on your turn under Riichi** (GHUB-0351)
  When riichi was on offer, each picture of the table worked out your
  possible moves well over a hundred times, which at 4K cost about a third
  of the frame. It now works them out once per move.

- **Klondike late in a game at 4K: cards no longer redrawn every frame** (GHUB-0352)
  At 3840 by 2160 a whole pack of Klondike's card faces was more than the
  picture store held, so with most of the pack face up every frame threw
  the store away and drew each card afresh. It now holds two packs at the
  size in play; drawing a pack of faces takes a tenth of the time it did.

- **Ruin Runner Lanes: about 130 MB less memory at 4K** (GHUB-0347)
  The sky beyond the edges of the path was painted, and kept in each
  season's colours, at the size of the whole window, though only its edges
  ever show. Only the edges are painted now, which also makes the first
  picture after a change of window size about three times quicker.

- **Score book: A+ and A- no longer send the book to the table** (GHUB-0350)
  Changing the text size on the scorer's phone sent the whole, unchanged
  book to every phone watching. The size is now kept on that phone only.

- **Score book: four small fixes**
  Four of the five findings in GHUB-0329; one is still open. The score book no longer clears other websites' saved files when it
  updates. Two phones with storage blocked are no longer mistaken for one
  when scoring is taken over. A phone that cannot save the book now says
  so on the game screen, rather than losing it when the page closes.
  Cancelling Start a new game on Past games now stays on Past games.

- **Score book: an initial typed with a space counts as the same person** (GHUB-0328)
  "A " and "A" showed as two people in the Past games Players table. Spaces
  are now trimmed when you type, and games already filed are counted the
  same way.

- **Score book: a hand saved just before the scorer's page closed now reaches the table** (GHUB-0327)
  A hand recorded moments before the scorer's phone closed the page, or
  lost signal, never reached the other phones until the next edit. The
  scorer's phone now sends its book again when it comes back.

- **Score book: phones following a game no longer show the setup screen** (GHUB-0326)
  While the scorer was on Players & settings, every following phone showed
  the seat boxes and the Start button. They now keep the board, with a
  line saying the scorer is changing the players.

- **Score book: a scorer that is replaced keeps its own book** (GHUB-0325)
  When another phone took over scoring, the old scorer's book was replaced
  by the new one's, which could be out of date. The old scorer now puts its
  own book aside first and can get it back by stopping sharing. Take over
  scoring now asks before it acts, and says when this phone last heard
  from the table.

- **Score book: joining a shared game no longer wipes this phone's own book** (GHUB-0324)
  Joining another phone's game replaced this phone's whole book, past
  games and all. Now the phone puts its own book aside first. Stop
  sharing offers it back. Choose Cancel and it stays put aside, with a
  Put my book back button on the game screen.

- **Ruin Runner and Hold the Line: small fixes from the December review** (GHUB-0320, GHUB-0323)
  The two Ruin Runners and Hold the Line show the right Best score when you
  come back to them after another game set a record. The wave banner no
  longer draws over the pause card. Your shot no longer slips through a
  shelter one block thick. A pit's rock and roots stay put as it scrolls
  past, instead of shimmering. A bomb that misses bursts at the ground
  line, not under it. The runs play the same whatever the frame rate, as
  each step is now a whole fixed slice with the remainder carried over.

- **Ruin Runner Lanes: coin pop-ups are sharp at 4K** (GHUB-0319)
  The "+5" that rises from a coin was painted into the reduced scene
  picture and stretched, so it looked soft on a large screen. It is now
  painted at the window's own sharpness, as in Ruin Runner.

- **Ruin Runner Lanes: a pit in the safe moment after a hit costs no heart** (GHUB-0318)
  The rules say nothing can hurt the runner for a moment after a hit, but
  a pit in that moment took a second heart. The runner now scrambles out
  of it unharmed.

- **Ruin Runner Lanes: the start card no longer covers the score plate** (GHUB-0317)
  The card that waits for Space sat over the "0 m  0 coins" line under the
  score, and in large play it reached the Score line itself. The line now
  waits for the run, and the card keeps below the plate.

- **Mahjong: a long discard pool under Riichi is no longer cut short early** (GHUB-0316)
  A pool that had been sized to show every tile could still hide the
  first two behind a "+2" when a riichi tile lay sideways in it. The
  tiles are now sized with that room counted.

- **Mahjong: small save and recovery fixes** (GHUB-0314)
  Mahjong Solitaire refuses a save with extra bytes on the end, as the
  table does. A table game too long to be restored is no longer saved, and
  a computer seat whose chosen and fallback moves are both refused tries
  its other legal moves instead of stalling the table.

- **Mahjong: after a kong, the tile picked is the one you drew** (GHUB-0313)
  The pick used to stay on the same place in your hand, which after a kong
  was a different tile.

- **Mahjong: the score sheet starts from the starting points** (GHUB-0312)
  Under Riichi the running totals began at 0 instead of 30,000, so they
  disagreed with the plates. They now start where the plates do, and a
  finished game ends on a Final row that includes any riichi sticks left.

- **Best scores survive two copies of the hub** (GHUB-0291)
  With two copies open, a best score saved by one is no longer replaced by
  a lower score from the other.

- **2048: the largest numbers fit their tiles** (GHUB-0311)
  Tiles of 16384 and up are drawn small enough to fit, where 131072 used
  to run off both edges of its tile.

- **Minesweeper: the clock stops when the field is won or lost** (GHUB-0309)
  The time on the status line stays at the time the game ended.

- **Pinball: the plunger no longer charges by itself after you come back** (GHUB-0309)
  Leaving the table with Space held no longer leaves the plunger pulling
  back on its own when you return.

- **Board games: small fixes** (GHUB-0308)
  Chess sees a threefold repetition when the only pawn that could take en
  passant is pinned. A click beside the chess board puts a lifted piece
  back down, as the rules say, and a chess game over 1,024 moves long can
  be resumed. A drawn Reversi game no longer plays the losing jingle.

- **Sudoku: the clock stops when the puzzle is solved** (GHUB-0307)
  The time on the status line stays at your solving time instead of
  creeping on after the last digit.

- **Pinball: Play Again starts with both flippers down** (GHUB-0306)
  A flipper key let go of while the game-over box was open no longer keeps
  that flipper raised in the next game.

- **Solitaire games: small fixes** (GHUB-0302)
  Resizing the window while cards are flying now lands them in place
  instead of sending them to where the piles used to be (Klondike,
  Spider, FreeCell, Pyramid). In a long game, picking a card up and
  putting it back no longer loses your oldest Undo step (Klondike,
  Spider, FreeCell). Klondike no longer plays the deal sound when the
  stock and the waste are both empty.

- **Hearts: a game won while you were on another page still counts** (GHUB-0299)
  If the last hand finished while the hub showed another game and the app
  was then closed, the win never reached your best score. It is now
  recorded the moment the game ends.

- **FreeCell: a card dropped back where it was is not a move** (GHUB-0298)
  Dragging a card off a free cell or a foundation and letting go over the
  same place counted a move and added a useless Undo step. The card now
  just goes back.

- **Spider: the deal no longer shows the hidden cards** (GHUB-0297)
  Every card flying out in the opening deal was drawn face up, so the
  cards that land face down could be read on the way. They now fly face
  down.

- **Canasta: the table says why a move is out of turn** (GHUB-0296)
  Trying to meld or throw before drawing, or to draw a second time, did
  nothing at all. The table now says "Draw first" or "You have already
  drawn this turn".

- **Canasta: the computer no longer spoils a natural canasta with a wild card** (GHUB-0295)
  When the computer's own natural cards were about to finish a canasta,
  it added a wild card as well, turning a 500-point natural canasta into
  a 300-point mixed one. It now keeps the wild card.

- **Spider: Deal Row while holding cards puts them back first** (GHUB-0294)
  Dealing a row while a run was picked up dealt under it, and Undo then
  lost the held cards and the game could no longer be saved. The run now
  goes back to its column before the row is dealt.

- **Klondike: a foundation card dropped back where it was no longer scores** (GHUB-0293)
  Dragging the top card of a foundation and letting go over the same
  foundation added ten points every time. The card now just goes back.

- **Hearts: a computer now leads a Hold hand** (GHUB-0292)
  On every fourth hand, where nobody passes, a computer holding the two of
  clubs never played it, and the table sat still. It now leads once the
  deal has landed.

- **A damaged save is refused rather than resumed into a game that cannot go on** (GHUB-0283)
  A save is now checked for what it holds, not just how much.
  Spider refuses a stock that is not whole rows of ten.
  Klondike refuses foundations or face-up runs out of order.
  2048 refuses a board with no move left.
  Sudoku refuses a puzzle with a second solution, or pencil marks under a digit.
  Reversi, Draughts and Chess refuse an empty centre square, an uncrowned man on its crowning row, and a level the game does not have.
  Hearts refuses a turn on a seat with no card to play, and a full trick saved before it was collected is now collected.
  Canasta checks every card against the pack and bounds its rule numbers and scores. Its saves now carry their own layout, so a future rule cannot misread them; saves from older builds still load, but older builds cannot read the new ones.

- **Undo no longer counts the same win twice** (GHUB-0286)
  In Chess and Draughts, undoing a won game and winning it again added a
  second win to "Games won". A game now counts its win once; a new game
  starts the count afresh. In Twisty Cube, pressing Undo while the solving
  turn was still turning left a scrambled puzzle locked as solved, with a
  best time recorded. Undo now leaves the solved puzzle solved.

- **A Hold the Line screenshot no longer writes a best score** (GHUB-0287)
  Photographing the game with `--turns` played it to the end and stored
  the pilot's score in your five best. A screenshot run now shows its
  rank on the panel and stores nothing. Ruin Runner and its lanes
  version are guarded the same way.

- **Hub: a damaged volume setting no longer silences the games** (GHUB-0290)
  A stored volume that was not a number was read as zero, so every sound
  was off while the sound switch said on. It now keeps the default volume.
  Starring a game or choosing a filter on a store that cannot be written
  now shows the "settings cannot be saved" message, as saves do. An
  announcement, such as a game-over box, is dropped if you leave the game
  and come back before it arrives.

- **Hub: the "Settings cannot be saved" warning stays on screen** (GHUB-0289)
  It now sits on the play surface until you click it away, instead of only
  in the status bar, where a running game overwrote it at once.

- **Hub: opening a saved game no longer rewrites its save** (GHUB-0285, GHUB-0288)
  A save this version cannot read was replaced by a fresh deal, or
  deleted, when you opened the game and left without a move. Now it is
  kept. And a game that resumed wrote itself back within a second, over a
  newer position a second copy of the app had saved; now it waits for
  your move.

- **Hub: a muted start now reads "Muted"** (GHUB-0284)
  A player who had muted sound launched with an unchecked sound button that
  still read "Sound". The label now matches the stored mute.

- **Score book: a shared game holding damaged data no longer freezes the phones following it** (GHUB-0267)
  A room whose data had the wrong shape stopped every watching phone on
  its last screen. The phone now reads what it can and shows the error
  line otherwise.

- **Ruin Runner Lanes no longer freezes on a computer with few cores** (GHUB-0264)
  Getting the next season's scenery ready could stop the game for good on
  a computer with four processor cores. The work no longer waits on
  itself.

- **Ruin Runner and Ruin Runner Lanes keep up with a 4K screen** (GHUB-0263)
  On a 4K screen the score and words are about 100 pixels tall, and the
  letters were drawn from their outlines every frame. They are now kept
  ready-made, as smaller text always was. A 4K frame takes about 12.6 ms
  side-on and 14.6 ms in Lanes, down from 15.4 and 17.6, so both now
  draw 60 frames a second.

- **Ruin Runner and Ruin Runner Lanes run smoothly at 60 frames a second** (GHUB-0261)
  Both runners ticked 62.5 times a second against a 60 Hz screen, so a
  frame landed late several times a second and the picture stuttered. On
  Linux they now wait for the screen to be ready before each frame. Lanes
  also draws its scene across several processor cores at once, and draws
  each tree once instead of twice, so a frame takes about 5 ms instead of
  13 in a normal-sized window.

- **Ruin Runner and Ruin Runner Lanes no longer slow down on a big screen** (GHUB-0258)
  Both runners moved on a fixed step each frame, so when a frame took
  longer to draw, the whole game ran in slow motion. Filling a 4K screen,
  Lanes ran at about a third of its speed. Now the run keeps real time:
  a slow frame skips a picture instead. Lanes also paints its play
  area at no more than 1080p and stretches it to fit, which halves the
  time a 4K frame takes. The score and words stay sharp.

- **Solitaire's score can no longer be raised by moving cards back and forth** (GHUB-0228)
  Taking a card down off a foundation now costs 15 points, and moving
  cards between columns scores nothing. Before, moving one card down
  and up again, or between two columns, added points every time, so
  the score and the best score could grow without limit. A card moved
  from the waste into a column still scores 5.

- **Minesweeper's clock waits for your first real dig** (GHUB-0225)
  Clicking a flagged square before you had dug anywhere started the
  clock, though nothing opened. Now the clock starts with the first dig
  that opens a square.

- **Snake's Pause button always tells the truth** (GHUB-0230)
  New Game now lifts a pause, so the button no longer reads Paused over
  a moving snake. A game you paused stays paused when you come back to
  it, and arrow keys pressed while paused are ignored instead of being
  saved up to steer the snake the moment play resumes.

- **Changing Spider's number of suits deals like New Game** (GHUB-0229)
  The new deal now flies onto the table, and any cards still flying
  from the old deal land first. A saved game switched to a new suit
  count no longer saves the untouched new deal as if it were a game in
  progress.

- **Pinball's Launch button makes the launch sound, and flippers stay up while held** (GHUB-0232)
  The Launch button now sounds like Space and a click do. Letting go
  of the mouse lowers only the flipper the mouse raised, so a flipper
  you are holding with a key stays up.

- **Sudoku's notes no longer change out of sight** (GHUB-0224)
  In pencil mode, a square that holds a digit now takes no notes. Before,
  notes typed there were hidden under the digit and came back when it
  was cleared.

### Security

- **Downloads: the bundled Qt moves to 6.12.1** (GHUB-0213)
  The Linux and Windows downloads now carry Qt 6.12.1 instead of 6.11.3.
  6.11.3 had a published flaw in its networking code, which the update
  check uses: a hostile server could make the app run out of memory.
  6.12.1 fixes it.

- **Downloads: the tools that install Qt for the builds are updated and locked** (GHUB-0265)
  Three of the Python packages used to install Qt while building the
  downloads had published security advisories, and are updated. Every
  package that step installs is now locked to exact files by checksum
  (GHUB-0269).

## [1.3.0] - 2026-11-04

**Theme:** Getting around the app

### Added

- **A Games menu goes straight from one game to another** (GHUB-0061)
  The menu bar now has a Games menu listing every game. Pick one and it
  opens at once, from inside another game or from the tiles. Inside a
  game, the menu also offers All Games, which goes back to the tiles.

- **Games you have left half-played are marked** (GHUB-0062)
  Their tiles carry a gold "In progress" badge, and the Games menu adds
  "in progress" after their names. When one carries on where you left
  it, a notice says so across the top of the board for a few seconds,
  not only in the status bar.

- **Buttons above the tiles show one kind of game, or your favourites** (GHUB-0167)
  A row of buttons sits over the tiles: All, Board, Cards, Puzzle,
  Arcade and Favourites. The lit one is in force. Each tile has a star
  in its corner; click it, or press F on the tile, to keep that game
  in Favourites. Your stars and your chosen button are still there
  next time.

- **One window shows every app-wide setting** (GHUB-0068)
  Settings → Preferences holds sound, its volume, large play, and
  whether the app asks now and then for support. Changes apply at once
  and are remembered. The volume is new: it used to be fixed at half.
  The toolbar switches are still there.

### Changed

- **The window stays the size and place you leave it** (GHUB-0060)
  Opening a game, or going back to the tiles, no longer resizes the
  window or moves it across the screen. One size now serves every game.
  Your first start after updating opens at the size the tiles screen
  had. A game that needs more room, such as Canasta, still widens the
  window while it is open, and gives your size back when you leave it.

- **Pyramid's draw slides to the waste instead of jumping there** (GHUB-0216)
  A card you draw now travels from the stock to the waste. A redeal
  sends the pile back to the stock face down, as Klondike's does.

- **The turn light is a glow alone, with no ring round it** (GHUB-0217)
  In Hearts, Canasta, Chess, Draughts and Reversi, the gold ring drawn
  round the light of whoever's turn it is has gone. The glow still shows
  the turn, and is still stronger in large play.

- **On a card, the keyboard cursor no longer covers the card's edge** (GHUB-0218)
  In Klondike, Spider, FreeCell, Pyramid, Hearts and Canasta, the gold
  frame is now a slim line just outside the card, so the corner number
  and suit stay in full view. The board games keep their frame.

- **The keyboard cursor stays hidden until you use the keys** (GHUB-0219)
  The gold frame that marks your place appears when you press a key, and
  goes away when you click. Playing with the mouse shows no frame at
  all. Sudoku keeps its highlighted square, since a click uses it too.

- **Hearts shows the scores on the table between hands** (GHUB-0220)
  When a hand ends, the middle of the table lists each player's points
  for that hand and their total, and says to press Next Hand. It stays
  there after you close the Hand over box, and after a restart. Before,
  a game resumed at that point showed an empty table. The number beside
  each name counts the cards in hand, so it read as a score of nought.

## [1.2.0] - 2026-10-20

**Theme:** The card games, by keyboard and in motion

### Added

- **Every game now shows its moves instead of jumping to the result** (GHUB-0065)
  In Chess the computer's piece slides to its square, a castle's rook
  slides beside the king, and a taken piece stays put until the taker
  arrives. In Draughts a jump travels its route one hop at a time, and
  each man it takes stays until the jumper has passed over it. In
  Reversi each captured disc turns over, nearest first, so you can trace
  every line the move took.
  In Klondike a drawn card flies to the waste, and a recycled waste goes
  back to the stock. In Pyramid a taken pair flies off the table. In
  Spider a dealt row flies out card by card, and a run it finishes
  leaves for the stock corner.
  New Game deals in motion in Klondike, Spider, FreeCell, Pyramid and
  Hearts, and in Hearts every new hand does. A game you simply open
  shows its table at once, and any click or key finishes a deal still
  running.

- **Klondike, Spider and FreeCell move cards by clicking as well as dragging** (GHUB-0069)
  Click a card to pick it up with the cards under it, then click the pile
  it should go to. A pile that will not take it leaves it in your hand;
  clicking where it came from, or on the empty table, puts it back.
  Clicking the stock while holding a card puts it back and deals.
  Dragging and double-clicking a card home work as before. Picking a
  card up and closing the game no longer keeps a deal you never played.

- **Every card game can be played without a mouse**
  Arrow keys move a gold cursor between the piles and up and down a
  column, Space lifts a card and Space drops it, Escape puts it back.
  In FreeCell, Up from a column reaches the cell or foundation above it.
  In Pyramid the cursor stops only on cards you can take: Space picks
  one, and Space on its partner takes the pair.
  In Hearts the cursor walks your whole hand: Space picks a card for the
  pass and Enter sends the three, then Space or Enter plays a card. A card
  you cannot play says why, on the table.
  In Canasta the cursor walks your hand, and Up reaches your melds and
  then the stock and the pile. Space does what a click does there, and
  Enter lays the picked cards down; throwing a card away is Space on the
  pile, so Enter never throws one by mistake.
  The card-game half of GHUB-0168.

### Changed

- **Minesweeper makes a sound only when a click does something** (GHUB-0209)
  Clicking a square that is already open, a number whose flags do not
  match it, or a number with nothing left to open is now silent, and so is
  trying to flag an open square. The sound itself now tells you the click
  worked. A middle-click that opens squares now sounds as a dig does.

### Fixed

- **In FreeCell, double-clicking a card buried under others no longer sends the column's top card home instead** (GHUB-0201)

- **FreeCell's run highlight reads the move limit right after a card goes to a cell** (GHUB-0200)
  Parking the last card of a column in a cell, or sending it to a
  foundation, now frees that column at once. The gold-or-red colour that
  says whether a run fits used to under-count the limit until the next
  card was picked up.

- **A release's name now appears in its title on the releases page** (GHUB-0199)
  Each release carries a name as well as a number, but the step that
  publishes it always wrote "Games X.Y.Z". 1.1.0 was renamed by hand.

## [1.1.0] - 2026-09-27

**Theme:** Play without a mouse

### Added

- **Chess, Reversi, Draughts and Minesweeper can be played without a mouse**
  Arrow keys move a gold cursor around the board, Space or Return plays
  the square under it. Chess and Draughts take Escape to put a lifted
  piece back down; Minesweeper takes F to plant a flag. The cursor is
  thicker with Large play switched on, and a resumed game puts it back
  where you left it. The first slice of GHUB-0168, which covers ten
  games -- the card games are still mouse-only, and how they should take
  the keyboard is still the owner's to decide.

- **A soft gold light settles on whoever is playing** (GHUB-0063)
  Hearts, Canasta, Chess, Draughts and Reversi now light the seat whose
  turn it is, so you can see whose move it is without reading anything.
  When the turn passes the leaving light fades out as the arriving one
  fades in, which reads as the turn passing rather than jumping. The
  light is stronger under the Large switch, and it carries a gold
  outline as well as a glow, so it does not rely on seeing the colour.
  Canasta's old static glow is replaced by it. The three board games
  give up a little board height to make room for the light below and
  above the frame.

- **Draughts can end in a draw: forty moves each with no capture and no man moved.** (GHUB-0169)
  Two lone kings used to shuffle for ever. The board now counts down the
  last ten moves each before the draw, the computer steers away from a
  draw in a game it is winning, and a game saved by an earlier build
  still loads.

- **The window title says which version you are running** (GHUB-0189)
  The title bar reads "Games 1.0.0" on the tile grid, and
  "Pyramid — Games 1.0.0" with a game open. You no longer need a terminal
  to find out which build you have, which is the thing to quote if you
  ever report a problem.

### Changed

- **The club, diamond, heart and spade on every card are drawn by the game, not borrowed from a font** (GHUB-0064)
  They used to be typed characters, so their weight and shape were
  whatever the computer's font supplied, and they could differ between
  Windows and Linux. Each is now an outline the game draws itself, sized
  to match the symbols you are used to, so a card's pip pattern looks the
  same everywhere. The court cards are unchanged.

- **The project builds each of its files once instead of two or three times** (GHUB-0187)
  Nothing about the program changes; it is the same code built more
  sensibly. A build from scratch takes about half as long, which is what
  every automated check on GitHub pays. It also means a rules file that
  reaches for a window no longer compiles at all, where before only one of
  the three builds would have objected.

### Fixed

- **The sound effects are cleaned up when the app closes** (GHUB-0058)
  Each sound the app had played was left behind when it closed. It was
  harmless, but the memory checker counted every one as a leak, which
  would have hidden a real one among them. They are now removed as the
  app shuts down.

- **A drawn chess game no longer plays the losing jingle** (GHUB-0190)
  Stalemate, repetition, the fifty-move rule and bare kings all
  sounded like a defeat. A draw now plays no jingle, as a drawn
  game of Draughts already did.

- **Chess, Klondike and Spider show the setting a resumed game is actually playing** (GHUB-0186)
  Each worked out which toolbar button to tick by reading the button's
  wording, so translating the app would have ticked the wrong one with
  nothing to say so — the toolbar would have claimed a difficulty, a draw
  count or a suit count the game was not using. They now match on a hidden
  name instead. Nothing you see has changed. Canasta was fixed the same way
  earlier.

- **On every ten, the "10" no longer prints on top of one of the pips** (GHUB-0188)
  The corner "10" ran into the card's own top-left suit symbol, in every
  game that shows cards, so the pattern you read a ten by had a numeral
  sitting in the middle of it. The pips have not moved -- the numeral is
  what gives way, exactly as on a real deck, and only on cards big enough
  to show pips at all. On a small card, where the corner index is all
  there is, it stays full size.

### Security

- **Every tool that builds the downloads is now pinned to exact code** (GHUB-0196)
  The step that installs Qt used a third-party action that was pinned,
  but it fetched part of itself by a label its author could move. It is
  replaced by a project script that installs a fixed version of the
  installer with fixed versions of its dependencies.

- **The downloads now carry Qt 6.11.3 in place of 6.8.3** (GHUB-0193)
  Qt's own list of known vulnerabilities names 6.8.3, and by the time
  of this release it named 6.11.2 as well. None of those advisories
  reaches a part of Qt this app uses, but the downloads should not carry
  a version with published fixes it lacks. SECURITY.md § Bundled Qt records the
  check.

- **Something now watches for out-of-date build tools, and Qt is checked before every release** (GHUB-0055)
  Dependabot now proposes updates to the pinned GitHub actions once a
  month, and only once a release is a week old. The Qt version the builds
  use is written once per workflow instead of five times, and CI fails if
  the test builds and the download builds ever name different ones.
  Cutting a release now starts by checking that Qt against Qt's list of
  known vulnerabilities, with the date recorded in SECURITY.md. The first
  check found advisories against the Qt the downloads carry; none reaches
  this app, and the upgrade is planned. SECURITY.md's link to Qt's
  security page was dead and now points at the live one.

- **The checks on the workflows that publish downloads now run on every push, not just on one PC** (GHUB-0051)
  actionlint, yamllint and zizmor used to run only from a pre-push
  hook each clone had to switch on, and could skip. A lint job in
  CI now runs all three, at pinned versions, on every push and pull
  request; the local pipeline runs that same job.

- **The Windows compiler's warnings are now fatal too, as the Linux one's already were** (GHUB-0185)
  GHUB-0053 turned warnings on for both compilers but made them stop the
  build on Linux only, because nobody had looked at what the Windows
  compiler objects to. It objected to 28 things, all of them harmless in
  themselves — 27 places where a name was reused inside another of the same
  name, and one number that did not fit the type it was stored in. All
  cleared, and both halves of the build now refuse to finish on a warning.
  The local Windows test script was configuring this off while the
  automated build configured it on, so it now reads the setting from the
  same place rather than keeping its own copy.

## [1.0.0] - 2026-09-08

### Added

- **You can check that a downloaded release is the file this repository built.** (GHUB-0054)
  Every file published from now on carries a signed record of the
  repository, commit and workflow run behind it. Check one with
  `gh attestation verify <file> --repo milnet01/games-hub`; the README
  says how. Version 0.6.0 and earlier were published before that record
  existed, so the check fails on those as well. This is the half of the
  item that needs no key of its own -- the signature and the checksum
  file ride with the in-app updater instead.

### Fixed

- **Canasta's table holds its shape when the window changes shape** (GHUB-0153)
  The top of a card you had hovered was not clickable, and a strip of
  felt below it was. Space and Return could play a move while cards were
  still in the air. On a window taller than it is wide the table lost
  width as the window grew, which could shrink a card below the size its
  face is drawn at; the score plates went narrow and their type went
  large, until a team's name and what it needs to open printed on top of
  one another. A discard that freezes the pack flew flat to the middle of
  the pile and then jumped sideways and turned. A finished canasta
  vanished from its stack while one of its cards was flying to it. And
  the CANASTA! flourish was sized in a unit that let the screen decide
  whether the word fitted.

- **Canasta's rules windows no longer let the hand play on behind them, and the House rules form fits a small screen** (GHUB-0154)
  Opening House rules or Rules in force now stops the computer players
  until you close it, so a slow read can no longer let the hand finish
  unwatched. The House rules form scrolls instead of pushing its buttons
  off the bottom of the screen. Changing the rule set settles the table
  straight away rather than waiting for the next move, and picking a new
  target now says the target changed instead of claiming the rule set
  did. A resumed game's toolbar shows the rule set, target and level it
  is actually playing.

- **cardart.h's header comment named three of the card games that use it.** (GHUB-0029)
  It has served six since Canasta, FreeCell and Pyramid arrived, and it
  is where kFaceMinWidth lives -- so a reader going there to understand
  that threshold was told the wrong set of callers on the first line. It
  now names no set at all, which is the part that went stale.

### Security

- **The build now asks the compiler for warnings and for hardening, having asked for neither.** (GHUB-0053)
  `-Wall -Wextra` on GCC and `/W4` on MSVC, for every build. They are
  fatal only under `-DGAMESHUB_WERROR=ON`, which CI sets on the Linux leg,
  so a local build stays workable while the gate stays honest. Turning
  them on found three real things and no noise: a dead chess helper, and
  two Wall aggregates leaving a member unwritten. Clang then found six
  dead constants, one of them a second copy of Pyramid's redeal limit
  sitting beside the one the rules actually use.

  Release builds also harden -- stack protector, `_FORTIFY_SOURCE=3`, full
  RELRO, a non-executable stack and a position-independent executable;
  `/GS`, `/guard:cf` and `/DYNAMICBASE` on Windows. None of it fixes a bug.
  It decides whether a bug that does exist becomes a crash rather than
  something worse, in a binary handed to people who cannot inspect it.
  Verified on the built binary with `readelf` rather than assumed from the
  flags -- PIE in particular needs `check_pie_supported()` and silently
  does not apply without it.

## [0.6.0] - 2026-09-06

### Added

- **Canasta can take a move back** (GHUB-0018)
  An Undo button, one step: the draw, the lay-down or the discard. A
  mis-clicked discard ends your turn, so the computers have already
  answered by the time you notice -- undo takes their replies back with
  yours, the way Chess and Reversi already do.

- **A Canasta take-the-pile check that thinks of positions nobody thought of** (GHUB-0020)
  Four bugs in one week were legal takes the engine refused, all around
  wild cards, and every one passed a suite that only checked positions
  somebody had imagined. The self-test now builds hundreds of random
  positions and tries every lay-down in each, holding the engine to two
  rules taken from the rulebook rather than from the code. No defect was
  found; the check is proved to bite by injecting one.

- **The hub's toolbar switches now say what they are to a screen reader** (GHUB-0070)
  Back, Sound and Large play are labelled with an arrow or an emoji plus
  their current state, which is right to look at and wrong to listen to.
  Each now has a spoken name and description of its own. The game tiles
  were already named; the games themselves still are not.

- **Canasta can tell you which rules are in force** (GHUB-0019)
  A "Rules in force" button on Canasta's toolbar opens a panel naming, in
  plain words, every rule that differs from Classic. The House set exists
  because families play their own variant, and until now nothing on screen
  said which of those rules were switched on. The panel reads the rules the
  hand is actually being played by, and grows its text with the legibility
  switch.

- **Tests that stop the recent round of fixes coming back.** (GHUB-0140)
  Resuming a game and leaving no longer deletes it, in every game that
  saves; Hearts has a way on from the end of a hand that is not starting
  over; a long FreeCell column stays on screen and stays clickable; and
  Sudoku's buttons show what is actually switched on. Each test was checked
  by putting the original fault back and watching it fail.

- **A change that would make older saved games unreadable now fails the tests instead of reaching a player.** (GHUB-0075)
  A save each game wrote is committed under tests/saves/ and restored by
  the suite. A refused old save is not a crash -- the app runs and the
  half-finished game is simply gone -- so nothing used to catch it.

- **--turns plays a game forward before the screenshot is taken.** (GHUB-0166)
  Reaches anything that only exists once a hand has been played, such as a
  frozen pack or a finished canasta. A game that has no notion of a turn
  refuses rather than photographing the deal.

- **--seed pins the shuffle, so two screenshots of one card game can be compared.** (GHUB-0093)
  Reaches every deal, board and computer seat. Without it the deal is random
  per launch, so a before-and-after pixel count measured the shuffle.

### Changed

- **The build uses two tools already on this machine and gets much faster.** (GHUB-0178)
  Rebuilding from scratch drops from about a minute and a half to about
  two seconds. Nothing about the program changes -- it is the same build,
  just not repeating work it has already done. Turn it off with
  -DGAMESHUB_FAST_BUILD=OFF if a build ever looks odd.

- **Sudoku opens faster, and resuming a saved puzzle much faster.** (GHUB-0160)
  It was building a whole puzzle it then threw away -- two to open the game
  and three to restore a save.

- **Pyramid says "Redeal" on the stock instead of a symbol.** (GHUB-0160)
  The symbol was the only place on the table that said a redeal was left,
  and a symbol the computer has no font for draws as nothing at all -- so
  the cue could simply disappear. The word is sized to fit the slot.

- **Hard and Expert keep a rank back as the key to a pile worth taking.** (GHUB-0129)
  They used to prune their opening to hold a rank in hand and then lay the
  same cards on the same turn. How long they wait now depends on how many of
  that rank are still unaccounted for. Easy and Medium play as before.

- **SECURITY.md now says which half of the project it is describing.**
  Its no-network and no-personal-data claims are about the desktop
  game. The phone score book talks to a hosted database, and has its
  own section and its own reporting advice.

### Fixed

- **Bit-packing across nine files no longer trips a stricter code checker** (GHUB-0182)
  Housekeeping with no change to how anything plays: a newer version of
  one of the code checkers flagged the way saved games and card art pack
  values into single numbers. Nothing was wrong with the results; the
  code now says what it means clearly enough that the stricter checker
  agrees.

- **The large-play switch no longer hides behind the toolbar's overflow arrow** (GHUB-0184)
  The sound and large-play switches now sit at the left of the toolbar,
  ahead of whatever the game you are in adds. A toolbar with too much in
  it hides whatever is furthest right, and these two were furthest right
  -- so in Canasta, which has the most buttons, the large-play switch was
  the first thing to disappear on a narrower window.

- **A game's end-of-game box can no longer open over a game you have already left** (GHUB-0179)
  Nine games posted their congratulation or game-over dialog on a short
  delay. A posted single-shot cannot be cancelled, so leaving the page
  inside that delay opened the box over whichever game the hub moved to.
  Delayed announcements now run through GameView::announceLater(), which
  drops the announcement if the hub has left.

- **Piling cards onto one column in Klondike or Spider no longer pushes the bottom of it off the screen.** (GHUB-0089)
  The cards are sized for the board you are dealt, and a column you build
  up in play can grow longer than that. Rather than making every card
  smaller on every deal, an over-long column now packs its own cards
  closer together. FreeCell already did this; the other two now match.

- **Coming back to a 2048 game you had not scored in yet, then leaving, threw it away.** (GHUB-0177)
  The same fault six other games had fixed a few days earlier. 2048 was
  missed because it also asks whether you have scored, and the score only
  moves when two tiles join -- so an early game where you have only slid
  looked to it like a game nobody had started.

- **Notes for developers that described how the project used to work.** (GHUB-0145)
  The chess engine has not run on the drawing thread since it was moved to a
  background one, but two comments still said so, and both used it to justify
  a limit on how hard the computer thinks. The build spec also described the
  release checks incompletely enough that copying them would have reproduced
  a bug they exist to catch. Nothing a player sees changes.

- **Everything the third code analyser could see is now dealt with, and it is switched on for good.** (GHUB-0170)
  Two of them mattered to a saved game: Canasta accepted a corrupted card
  after having decided to reject it, and taking a move back in Draughts or
  Reversi read a value nobody had set. The rest were tidying that makes the
  next real problem easier to spot. Draughts also stops copying the whole
  board at every step while it looks for a jump.

- **Small defects across card drawing, sound, the donation prompt and the checking scripts.** (GHUB-0162)
  Card faces could be drawn from the wrong cache entry on a screen set to
  a fractional scale such as 150%. Both card caches now have a memory
  ceiling rather than only an entry count, and are emptied before the
  application shuts down. A sound that will not load now says so instead
  of playing silence, the donation prompt is no longer skipped when
  --game names a game that does not exist, and the three checking scripts
  no longer accept spellings of the source they cannot actually read.

- **Taking back the move that reached 2048 takes the win back with it.** (GHUB-0160)
  The game went on believing the target had been reached, on a board with no
  2048 tile on it.

- **Restarting a solved Sudoku puts the clock back on.** (GHUB-0160)
  The clock had been stopped when the puzzle was solved and Restart never
  started it again, so it sat at zero while the board played on.

- **Delete in Sudoku's pencil mode now clears that cell's marks.** (GHUB-0160)
  It did nothing at all, while still making the sound of something happening.

- **Sudoku remembers the difficulty you chose.** (GHUB-0160)
  Minesweeper already did. Sudoku started every session on Easy whatever you
  had been playing.

- **Taking back a Draughts move no longer leaves the gold marker on it.** (GHUB-0160)
  Undo restored the board but left the highlight pointing at a move that had
  just been taken back.

- **Putting a FreeCell run back where it came from no longer costs you a move.** (GHUB-0160)
  Moves are the score in FreeCell, so picking a run up and setting it
  straight back down was spending it for nothing.

- **Hearts no longer plays a card sound when no card was played.** (GHUB-0160)
  A computer play that the rules refused still made the noise, so the table
  sounded as though it had moved when it had not.

- **A tied game of Hearts is no longer announced as your win.** (GHUB-0160)
  Finishing level with a computer player was reported as "You win!" and
  written into your best scores. It now says who tied and on what, and
  records nothing.

- **A Spider column that has taken every dealt row now stays on the table.** (GHUB-0160)
  Cards were sized for a shorter column than the game actually deals, so a
  full one ran off the bottom and under the caption.

- **Clicking the bottom of Spider's last column no longer deals a row.** (GHUB-0160)
  The stock sits over that column's tail and was being tested first.

- **Double-clicking a buried Solitaire card no longer plays a different card.** (GHUB-0160)
  It sent the top of that column instead, which is a move you did not ask
  for. A click that does not land on the top card now does nothing.

- **Solitaire and Spider no longer lock up if you leave mid-drag.** (GHUB-0160)
  A run picked up and not put down had been lifted off its pile. Leaving
  the game, dealing again or undoing left those cards nowhere, and no card
  could be picked up afterwards.

- **A crash no longer loses the game you were in, and two copies of the app stop overwriting each other.** (GHUB-0067)
  Progress reached the disk only on the way out, so a crash, a kill or a
  power cut lost the one game being played -- and two copies settled by
  whichever exited last rather than whichever moved last. The open game and
  its window size are now banked on a one-second tick, so at most a second
  of play is at risk and the most recent move wins.

- **A frozen Canasta pack keeps showing its sideways card however deep it is buried.** (GHUB-0172)
  The pile draws only its top few cards, so the card lying across it
  vanished once that many discards landed on top -- while the pack stayed
  frozen. It is now laid at the deepest position still drawn, under the
  stack, so its arm shows for as long as the freeze lasts.

- **A ball wedged beside a flipper no longer bounces there for ever.** (GHUB-0173)
  A slingshot was kicking from its back as readily as its face, so a ball
  in the inlane was fired at the wall opposite and returned, endlessly. The
  kick now fires on the playfield-facing side only, as a real sling's rubber
  does, and gravity takes the ball down to the flipper.

- **Canasta AI: several judgement terms rest on figures that are not what they claim.** (GHUB-0149)
  The pack count follows the deck count, the run-it-dead judgement measures
  both sides the same way, the pair-keeping open works on more than one hand
  shape, and the freeze budget survives saving and reopening a game.

- **The legibility threshold check could never run on Windows, and reddened master.** (GHUB-0171)
  The check shelled out to a grep pipeline, which cmd.exe cannot run.
  It is a Python scan now, so it behaves the same on both platforms.

- **The Hearts sentence no longer sits on top of the card you just played.** (GHUB-0147)
  With large play on, the plate carrying what the game is telling you
  grew upward out of the gap it was given and covered your own card in
  the trick. It now moves into the empty felt beside the trick when
  that gap is too small, so the sentence is still there and the card is
  still visible.

- **The score book's instructions now describe a setup that works.** (GHUB-0143)
  It said to open the page as a file, which cannot install the offline
  shell or the home-screen icon -- both need the folder to be served.
  It also now says to bump the cache name after an edit, and is honest
  about which numbers the drift check compares.

- **Sharing the score book is safer to join and to leave.** (GHUB-0141)
  A shared book whose names arrived in an unexpected form could freeze
  a watching phone. Sharing now checks a code is free before claiming
  it, instead of possibly landing on a game already in progress.
  Taking over scoring stands the previous scorer down rather than
  leaving two. And a connection that fails says so instead of leaving
  the button looking like it did nothing.

- **The score book's offline cache no longer swallows the live database traffic.** (GHUB-0142)
  On a network that will not carry a live connection, the database
  falls back to ordinary web requests -- and those were being cached
  and replayed for ever, so sharing stopped working on that phone with
  no way back short of clearing its site data. Only the score book's
  own files and the pinned Firebase library are cached now.

- **Draughts asks which way you meant to jump when two routes finish in the same place.** (GHUB-0131)
  Where a piece can reach one square by two different jump routes,
  taking different men, the board used to play whichever it happened to
  find first -- and drew the same dot twice, so nothing told you a
  choice existed. That square is now ringed, and clicking it moves the
  dots to the squares the two routes differ at so you can say which you
  meant.

- **A Canasta hand-size change now applies at the next hand, as the game says.** (GHUB-0150)
  Changing the pack size, the jokers or the hand size mid-game waited
  for a whole new game rather than the next hand, so correcting a house
  rule meant abandoning the game you were in.

- **A Canasta take can no longer leave you with nothing you are allowed to do.** (GHUB-0148)
  Where the deal had turned a red three into the pack, taking it could
  leave you on one card with no canasta -- unable to go out, and so
  unable to throw your last card either. The turn simply could not be
  finished. The same miscount could also let a side go out without the
  canasta the rules require.

- **The game tiles tell a screen reader which game they open.** (GHUB-0132)
  Each tile paints a picture and carries no text, so a screen reader
  found fourteen unnamed buttons on the first page of the app. They
  now carry a name and a description, and show their blurb on hover.

- **The Support dialog no longer comes up microscopic on some systems.** (GHUB-0134)
  Where the system font size is set in pixels rather than points, the
  dialog shrank its own text to about 2pt -- worst of all with large
  play turned on, the setting meant to make it bigger. The web
  addresses in it are also no longer greyed down.

- **Large play now makes Reversi's move dots bigger and brighter.** (GHUB-0133)
  They ignored the switch, and because the caption takes height off
  the board they actually came out SMALLER with large play on -- on
  the only marks that show where you may put a disc. Reversi also
  keeps the "turn passes" sentence on screen until a disc is actually
  played; it used to vanish after a third of a second, and a pass is
  the one move that leaves the board looking unchanged.

- **Closing the window stops the game you were on.** (GHUB-0164)
  Every other way of leaving a game stopped its clock and closing the
  window did not, so a pinball could still drain -- and take a score
  with it -- after you had shut the app.

- **Canasta says why when you click a pack that has nothing in it.** (GHUB-0164)
  It did nothing at all, which reads as the board being stuck rather
  than as a rule. The Lay Down button also stops keeping its highlight
  after the pointer has left the window.

- **Canasta marks all four black threes as the finish they are.** (GHUB-0164)
  Laying all four together is the one way to finish without keeping a
  card back to throw, and the hand never lit them up, so the move was
  invisible unless you already knew it was there.

- **Opening one game no longer stops every other game's window being made small.** (GHUB-0135)
  Canasta needs a wide window, and once you had opened it no other
  game's window could be shrunk back down for the rest of the session
  -- and the enlarged size was then remembered. Only the game you are
  looking at decides how small the window can be.

- **A mistyped option prints an error and exits instead of opening a dialog on Windows.** (GHUB-0158)
  --help and any bad option went through Qt's own reporting, which on
  Windows is a message box -- so the app waited for someone to close
  a dialog rather than exiting. --size is also bounded now, instead of
  attempting an enormous image for a silly number.

- **Taking a screenshot no longer changes your settings.** (GHUB-0136)
  --shot wrote the large-play setting and the remembered window size
  as a side effect of photographing a game, so answering a question
  about the app changed what you had chosen. It now stores nothing.

- **The toolbar's large-play button follows the switch however it was moved.** (GHUB-0157)
  Turning large play on any other way -- the --legible option does it
  before the window exists -- left the button reading "Normal" and
  unchecked, next to large play plainly on.

- **The app says so when it cannot save your settings.** (GHUB-0156)
  A full disk or a read-only settings folder lost every saved game and
  remembered window size in silence. The status line now says once
  that games and window sizes will not be remembered. A window size
  that cannot be read also falls back to the normal opening size
  rather than leaving the window unsized.

- **A damaged best score no longer locks you out of ever beating it.** (GHUB-0156)
  A stored best that was not a number read back as zero. In the games
  where smaller is better -- Minesweeper and Sudoku times, Spider and
  FreeCell moves, the Hearts total -- zero is a score nobody can beat,
  so every later result was refused. It now reads as no record at all,
  and the next result simply sets it.

- **The score book's A+ and A- now scale the numbers, not just the buttons.**
  Every size on the page is relative to the root, which the control
  was not changing -- so the running total, the deal and the opening
  minimum stayed fixed. Joining a shared game also no longer discards
  the book already on the phone.

- **2048 and Snake update the on-board caption when a move is refused or the game is paused.**

- **Snake keeps the second tap when you take a corner quickly.**

- **Pinball's flippers keep time, and the backglass stops covering the table.**
  The flippers were advanced once per frame but measured per physics
  step, so an identical swing gave a different kick depending on the
  timing, and a ball resting near the tip could be knocked through the
  blade toward the drain. The score strip sat over the top of the
  playfield, and large play made it cover more.

- **Sudoku's Pencil and Show Errors buttons agree with the puzzle they are above.**
  After resuming they displayed the opposite of what was in force, so
  the first press appeared to do nothing.

- **The mute switch is remembered between sessions.**

- **Hearts stops covering the card you just played, and Close no longer ends the match.**
  The caption plate could sit over your own trick card at wide, short
  windows. Declining the hand-over box left the match unplayable, and
  it survived a restart; there is a Next Hand button now.

- **Canasta remembers both of its remaining house rules, and its difficulty.**
  The freeze-card T and stacking canastas were lost on every resume
  while the toolbar still said House, and the chosen difficulty was
  never stored at all. Resuming also dropped the Expert-partner
  setting.

- **Pyramid's stock and waste no longer cover the bottom row.**
  They were drawn over the only row a fresh deal exposes, and a click
  in the overlap dealt from the stock instead of taking the card.

- **Resuming a saved game and leaving it no longer deletes it.**
  Klondike, Spider, FreeCell, Pyramid, Reversi and Draughts read a
  just-restored game as untouched and cleared the stored one, so
  opening a save and pressing Back lost it.

- **The computer no longer plays your move.**
  In Chess, Reversi and Draughts a search scheduled just before New
  Game, Undo or a level change could still fire and play a move for
  you -- after which the board sat waiting for a side that would never
  move. Reversi could also declare the game over twice and count the
  win twice.

### Security

- **Canasta bounds its saved hand size and validates the cards it reads back.**
  A saved game could claim a hand larger than the pack, which dealt
  past the end of the stock, and its card reader accepted any suit,
  rank or deck at all.

- **A crafted Pyramid save can no longer report itself won.**
  The pack check accepted a subset, so a table missing 24 cards
  loaded, and one with every card removed and no pairs taken banked a
  best score on load.

- **The release no longer builds from a moving tag.**
  linuxdeploy and its Qt plugin were fetched from a rolling tag,
  unverified, and assemble the published AppImage. Both are pinned to
  dated releases and checked against a SHA-256, and the smoke-test
  container can no longer write to the workspace.

## [0.5.0] - 2026-08-31

### Added

- **Cards you send home now travel there instead of teleporting**
  Double-click a card home in Klondike or FreeCell and you can see
  which one went and where it landed. In Spider, a completed run leaves
  its column as thirteen cards flying off one after another, rather
  than simply not being there any more. Only Canasta did this before.
  This is the first half of GHUB-0065, which stays open: the deals,
  the board games and Klondike's stock are still to come.

- **Saved games are now tested against damaged and tampered save files** (GHUB-0052)
  Loading a saved game is the only thing the app reads that it did not
  write. A new harness corrupts each game's own save thousands of ways
  and requires every game to refuse it cleanly, run under the
  compiler's memory-error and undefined-behaviour detectors. It found
  two real defects on its first two runs.

- **Sudoku comes back where you left it, clock included.** (GHUB-0009)
  A part-solved puzzle reopens with your answers, your pencil marks, the
  square you were on and the time you had spent on it. Pause already
  covered walking away for a minute; this covers closing the app. The
  clock does not quietly reset, which matters because the game records
  your best time.

- **Hearts comes back where you left it.** (GHUB-0007)
  Close the app mid-hand and Hearts reopens with the same cards, the same
  trick on the table, the same running scores and any cards you had
  already lifted for the pass still lifted. There is no save button — it
  just happens, like the other games that do this.

- **The test suite can now measure how long a frame takes to draw.** (GHUB-0049)
  `gameshub_uitest --bench` prints what four surfaces cost to draw, so a
  change meant to speed something up can be shown to have done it. It
  reports figures rather than failing against a threshold — a frame time
  is a property of the machine, not of this code. It found the Canasta
  slowdown above within minutes of existing.

- **Canasta house rule: you win by reaching the target, and both sides reaching it is a draw** (GHUB-0123)
  On by default in House rules, off in Classic. The game is won by
  getting to the target score rather than by being ahead when somebody
  does -- so a hand that carries both sides past 5000 is a draw, however
  far apart the two totals are, and the table says so instead of naming a
  winner. An exact tie at the target is the same thing and is now a draw
  too, where before it dealt another hand.

- **Canasta: going out the way the family plays it** (GHUB-0120)
  A new House rule, on by default. The round ends when you throw
  your last card away -- laying your whole hand down and stopping is
  no longer a way out. The one exception is finishing on all four
  black threes: everything else goes onto melds, the four threes go
  down together, nothing is thrown, and they earn their 20 instead of
  being caught in your hand. Classic Canasta is unchanged and still
  lets you meld out with anything.

- **Canasta: a stacked canasta names itself by the colour of its top card** (GHUB-0097)
  Red for a canasta with no wild card in it, black for one built with a joker or a two.

- **Canasta house rule: finished canastas stack on the red threes, turned about** (GHUB-0096)
  A completed canasta leaves the meld row, squares up and lies on the team's red threes -- across, then upright, then across -- so the stack can be counted by its edges. Each one slides along far enough to keep its own name badge readable. On in House rules, off in Classic.

- **Canasta house rule: the card that freezes the pack lies as a T** (GHUB-0095)
  One end against the pile rather than squarely across its middle. On in House rules, off in Classic.

- **The app can take a picture of itself** (GHUB-0090)
  `gameshub --shot picture.png --game hearts --size 1400x620 --legible` writes a picture of a game and exits, without opening a window or needing a screen. Chiefly a development tool: until now the only way to check that a layout looked right was to open it and look.

- **A written answer to "what would make this 1.0?"** (GHUB-0077)
  `docs/standards/versioning-overrides.md` names what a change here can break —
  your saved games, your settings, the command line — and lists the six things
  that have to be true before the version stops starting with a zero.

- **Every game now answers the Large play switch** (GHUB-0071)
  Chess, Reversi, Draughts, Minesweeper, Solitaire, Spider, FreeCell,
  Pyramid, Hearts, Snake, 2048 and Pinball join Canasta and Sudoku, so
  the switch reaches the whole collection. Nine of them previously drew
  no words at all on their own board — not the score, not whose turn it
  is, not "game over" — and now say it on the play surface instead of
  only in the status bar. Hearts names the suit that was led. Minesweeper's
  neighbour counts, Chess's board coordinates, both games' last-move
  highlights, 2048's tile numbers and Pinball's score all grow with it.

- **A way to support the project, in the Help menu** (GHUB-0041)
  Help → Support this project… opens a panel that explains itself
  before it asks, with one named button per donation link and the web
  address spelled out underneath, so you can see where a button will
  take you before it takes you there. Every 150th time you start the
  game it offers the same panel unprompted, and that one carries a
  switch to stop it asking.

### Changed

- **Undo works while the computer is still thinking** (GHUB-0047)
  In Chess, Reversi and Draughts, Undo used to do nothing until the
  computer had finished. It could not be pressed then anyway, because
  the window was frozen. It now takes the move back and abandons
  whatever the computer was working out.

- **Taking a move back in the card games no longer copies the whole table** (GHUB-0056)
  Undo now takes the stored piles rather than copying them, and the
  four solitaires keep their history in a container built for it. The
  measured win is in evicting the oldest position once the history is
  full: 20x cheaper. Neither was perceptible on a single move.

- **The Expert computer can now tell who threw each card, so it is harder to fish.** (GHUB-0124)
  Throwing away a card that others have already discarded is usually safe
  — they are unlikely to be holding a pair of it. A crafty player exploits
  that by feeding the same rank into the pile one card at a time, so it
  looks safe when it is really bait. The pack now remembers which player
  threw each card, and Expert counts how many DIFFERENT players let a rank
  go rather than how many cards are there. Two players discarding a king
  still reads as safe; the same player discarding two does not.

  Saved games from an older version still load. They simply do not carry
  who threw what, so the computer plays that hand without the new
  knowledge rather than refusing the save.

- **Every game's rules are now checked by the test suite.** (GHUB-0066)
  Six games — Klondike, Spider, FreeCell, Pyramid, Snake and 2048 — kept
  their rules mixed into the drawing code, which meant the automated
  checks could not reach them at all. They have been separated, and each
  now has its rules checked: cards are counted after every move, so a
  card can no longer go missing unnoticed, and each game's own rules
  (what may sit on what, what may be picked up, when a run comes off the
  table) are tested against positions set up on purpose. Doing this found
  the two bugs fixed above.

- **The Windows build no longer rides on an unmaintained third-party action.** (GHUB-0031)
  `ilammy/msvc-dev-cmd` still declares Node 20, which GitHub is retiring,
  and has had no release since January 2024 — so there was no version to
  bump to. Both workflows now run `scripts/setup-msvc.ps1`, which does the
  same job directly: find Visual Studio, run its `vcvarsall.bat`, export
  the variables it changed. One shared script, so the release cannot drift
  from what CI proved, and one less third-party action in workflows that
  publish binaries strangers download.

- **Canasta: the hardest computer now fishes** (GHUB-0103)
  The family's tactic. Holding three or more of a rank, it throws them out
  one at a time until a pair is left, hoping the player who discards to it
  reads that rank as safe and follows with it -- which hands it the pack.
  It only bothers when the pack is worth taking and when cards of that rank
  are still unaccounted for, since nobody can follow with a card that no
  longer exists. Expert only; it inverted the difficulty ladder when the
  level below was given it too.

- **Canasta: with the pick-up pile nearly gone the computer stops waiting for a frozen pack** (GHUB-0104)
  The other side of the same coin. If the hand is one worth having, it
  plays its cards out rather than holding them back for a frozen pack that
  may never come round again -- cards held that late are cards caught in
  your hand when the scores are counted.

- **Canasta: losing badly, the computer runs the pack dead instead of letting the hand score** (GHUB-0114)
  With "a hand nobody goes out on scores nothing" turned on -- the House
  default -- a hand the pick-up pile kills is void and neither side banks
  it. So when the computer is well behind late in a hand it now stops
  trying to finish: it will not go out, and it leaves the pack alone and
  draws instead, because drawing is what empties the pile and taking the
  pack is not. Under Classic rules, where such a hand is scored where it
  stands, none of this applies and it plays on as before.

- **Canasta: under the minus rule the computer treats its first canasta as insurance** (GHUB-0107)
  With "a side with no canasta counts nothing in its favour" turned on --
  the House default -- ending a hand without one does not merely lose the
  bonus: everything that side has on the table is taken OFF its score
  instead of added. So the first canasta is worth far more than the 300 it
  pays. The computer now puts cards down towards it rather than holding
  them back for the pack, and finishes the canasta nearest to done first
  even though that spends a joker where waiting might have made a
  500-point one. Under Classic rules nothing changes.

- **Canasta: the computer spends a black three where it blocks something** (GHUB-0109)
  A black three on top stops the next player taking the pack for one turn.
  The computer already saved them for a fat pack; it now also weighs whether
  the player to its left could actually take the pack at all. Thrown at a
  side that has not opened yet and has a long way to go, the block buys
  almost nothing, and the card is better kept.

- **Canasta: the computer now freezes the pack for a reason** (GHUB-0101)
  It used to freeze whenever it happened to be able to. Now it wants one of
  three reasons: their side is in and ours is not, so the pack is theirs to
  lose; we are holding back a pair of a rank we have already put down, and
  the freeze makes that pair the only key to it; or our hand is so full of
  cards that would hand them the pack that freezing is what makes it safe
  to throw at all. It freezes about a quarter less often as a result, and
  when it does there is something behind it.

- **Canasta: two limits on how freely the computer freezes the pack** (GHUB-0113)
  It will not freeze more than twice in a hand -- each freeze throws away a
  wild card worth 20 or 50 -- and it will not freeze a pack that was
  already coming back to its own side, which a freeze locks it out of just
  as surely as everyone else.

- **Canasta: the computer opens small, keeps the pair, and freezes the pack** (GHUB-0122)
  The owner's play, and the computer now makes it. Holding four eights and
  a joker against an opening bar of 50, it lays the joker and TWO eights --
  70, over the bar -- instead of all four eights, which is only 40 and does
  not clear it at all. The other two eights stay in its hand, and it then
  freezes the pack, which from that moment only a matching pair can take.
  It also stops over-melding generally: it lays the least the opening asks
  for whether or not the pack is frozen, where before it only held back on
  a frozen one.

- **Canasta: the computer stops hoarding once its hand runs short** (GHUB-0104)
  While the pack is frozen the computer keeps matching cards back rather
  than melding them away, because a frozen pack can only be taken with a
  pair out of your hand. It now stops doing that once its hand is down to
  two-thirds of a deal: with few cards left there are too few draws to
  come to turn a single card into a pair, and the points are worth more on
  the table than caught in your hand at the end.

- **Canasta: the computer stops being careful at a side that cannot open** (GHUB-0121)
  While the other side still has to open, they can only take the pack
  by opening off it -- the meld they take with has to be worth their
  opening minimum as well. That is a high bar, and it gets higher the
  further behind they are. The computer was throwing safe cards at
  them anyway. It now grades how careful to be by the bar they face:
  barely at all at 15 or 50, noticeably at 90, heavily at 120. Only
  the Hard and Expert players read the table this way.

- **Canasta speaks the table's own words: jokers, and the pack** (GHUB-0102)
  The game called them "wild cards" and called the discard pile a
  "pile". At a real table both have different names: a joker is a
  joker whether it is the 50-point one (the big joker) or a two (the
  small joker), and the discard pile is the pack. Every message,
  caption and House rule row now says it that way, and the House
  rules window explains the two sizes once.

- **Canasta: the computer plays for the minus, and milks a pack that keeps feeding it** (GHUB-0099)
  Two judgements that pull opposite ways, added together so neither runs away with the hand (GHUB-0099, GHUB-0100). When the House minus rule is on and the other side has no canasta, every point they have on the table is worth two to us -- so the computer now presses to end the hand rather than pricing that at the flat 100 the going-out bonus is worth. And when the pack keeps coming back to it, it stays in and keeps milking instead of going out at the first legal chance. Both are worked out in points and weighed against each other, so a big minus beats a fat pack and a fat pack beats a small one. With Classic rules and an ordinary pack neither applies and the computer plays exactly as before.

- **Canasta: catching them a minus is now the House default, and the game says so** (GHUB-0098)
  A side that ends the hand with no canasta has its own melds counted against it. On by default in House rules, and named in the words the owner's family uses when it happens.

- **Canasta explains a refused move on the table instead of in the status bar** (GHUB-0040)
  When the game will not let you do something it now says why on an amber
  panel just above your hand, and the sentence stays there until you make
  a move of your own. Every click used to wipe it — including the clicks
  you make while doing what it told you.

### Fixed

- **The window no longer freezes while the computer works out its move** (GHUB-0047)
  Chess, Reversi and Draughts now think in the background. On a
  middlegame position at the hardest level the window went from being
  unresponsive for 420ms at a stretch — no repaint, no resize — to 8ms,
  which is what it gives when it is doing nothing at all.

- **A Canasta save claiming an absurd number of packs overflowed the check meant to catch it** (GHUB-0052)
  The check that a saved Canasta game still holds a whole pack
  multiplied out a pack size taken straight from the file, with no
  limit on it. Found only under the undefined-behaviour detector; an
  ordinary build passed the same file.

- **A damaged Canasta save could change your rule set and then call itself corrupt** (GHUB-0052)
  Canasta wrote parts of a save into the live game as it read them, so
  a truncated file could switch you between House and Classic rules, or
  leave the mutant's table in place, while reporting that it had kept
  your game. It now reads the whole file before changing anything.

- **Undo in FreeCell and Klondike no longer makes the card disappear.**
  (GHUB-0126)
  Moving a card and then pressing Undo removed it from the table
  altogether. The game could then no longer be saved: both games check
  that the whole pack is present, so closing the app after an undo threw
  the game away and dealt a fresh one next time.

- **Starting Snake with the right arrow no longer kills you instantly.** (GHUB-0125)
  The snake was drawn facing right but built back to front, so its head
  was behind its own body. Pressing the right arrow to start ran it
  straight into itself and the game ended before it began. Any other
  arrow was fine, which is why nobody had caught it.

- **The card games draw far faster, and Canasta stops slowing down as the
  hand fills up.** (GHUB-0048)
  A resting Canasta table was costing 24 milliseconds to draw against its
  own 16-millisecond clock — so the game could never keep up, and it got
  worse the more cards were on the table. It now costs 8. FreeCell was the
  slowest board in the collection at 19 milliseconds and is now 3; Pyramid
  11 to 3, Hearts 6 to 2, Spider 5 to 2, Klondike 6 to 3. Cards are drawn
  once and kept rather than redrawn from scratch sixty times a second.
  A card is only ever reused at the size and angle it was drawn for, so
  nothing goes soft: a card in a fanned hand, which sits at an angle, is
  still drawn fresh every time, and nothing you read by its pip pattern is
  ever resampled.

- **Canasta: a frozen pile no longer shows the freezing card twice, or above cards thrown after it** (GHUB-0094)
  The wild card that freezes the pack is drawn once, lying sideways at the depth it was actually thrown at, so a later discard covers it instead of sliding underneath.

- **Hearts draws East's stack of cards fully inside the window** (GHUB-0092)
  The pile on the right fanned outwards and lost the edge of its front card off the side of the window. It now fans towards the middle of the table, the way the pile on the left already did, so the two sides match.

- **Hearts keeps the cards you have chosen to pass out from under the caption** (GHUB-0085)
  A chosen card lifts out of the hand to show it is chosen, and used to lift straight under the caption plate, losing the top of its gold outline.

- **Hearts no longer prints its caption on top of the card you just played** (GHUB-0084)
  On wide, short windows the sentence explaining the trick sat on the seat-0 card -- yours -- while the other three stayed visible.

- **Captions break between their own phrases instead of mid-sentence** (GHUB-0088)
  At a small window the sentence on the board used to split wherever the width ran out -- Reversi read "You 2 - 2" on one line and "Computer" on the next. It now breaks between the phrases the sentence is already made of, and no longer leaves a line's trailing spaces pressed against the edge of its plate.

- **FreeCell and Klondike size their cards for the board they actually deal.** (GHUB-0083)
  Both solved card width against a height budget that assumed a
  shorter column than the deal makes, so FreeCell hid the bottom card
  of five of its eight columns behind the caption, and at wide, short
  windows both games ran the tail of every column off the bottom edge
  — with the legibility switch off as well as on. Covers GHUB-0086.

- **Pyramid and Spider draw their stock pile inside the caption band, and the plate hides it.** (GHUB-0082)
  With the legibility switch on, both games drew their stock (and
  Pyramid its waste) underneath the caption's opaque plate, so at
  their smallest windows the pile you draw from was not on screen at
  all. Both piles now sit above the caption.

- **Snake and Hearts kept playing after you switched away** (GHUB-0074)
  Leaving Snake mid-game ran the snake into a wall while you were in another
  game; leaving Hearts finished the hand without you. Coming back picks
  either up where you left it.

- **Pinball kept playing after you switched to another game** (GHUB-0073)
  The ball carried on rolling, and could drain while you were elsewhere.

- **Turning Large play off in Canasta left the window enlarged** (GHUB-0072)
  Only inside the hub, which is the only place you would ever see it.

- **Every game can be made small enough to sit beside your work** (GHUB-0042)
  The window could not be made shorter than about 1170 pixels — taller
  than a 1080p screen — because the grid of fourteen game tiles set the
  floor for every page, not just its own. The grid now scrolls, so each
  game asks only for the room it needs: the largest is Canasta at
  900x740 with large play on. The README's opening promise now says
  what that means, and a test holds the game to it.

## [0.4.0] - 2026-08-19

A release about being able to read the board and being remembered: a
legibility switch that two games now answer, a Canasta computer that knows
when its discard is safe, and settings that survive finishing a game.

### Added

- **Canasta shows each team's opening minimum on its own score plate, and names the first round on the table**
  Both on the play area rather than the status bar. The centre strip says
  "FIRST ROUND — your throw is safe", and switches to "FIRST ROUND ENDS —
  the next seat can take" on the last seat of the round, which is the moment
  the protection stops.

- **The computer plays the first round knowing its throw cannot be taken, and both teams' opening minimums are on the table.** (GHUB-0035)
  Under house rules nobody can take the pile in the first round, so the computer stops wasting its black threes there - and each team's "points needed to open" now shows on its own score plate.

- **Canasta now answers the legibility switch — melds show a face instead of a sliver** (GHUB-0038)
  Turning on Large makes Canasta's window a little bigger and every card
  on the table with it, so the melded cards are drawn large enough to show
  their pips rather than just a letter in the corner. Turning it off puts
  the window back where it was.

- **A Canasta hand nobody goes out on can now be scored as dead.** (GHUB-0032)
  When the stock runs out and nobody has gone out, the round can now count for nothing instead of handing a big score to whoever sat on a frozen pile.

- **A legibility switch in the hub toolbar, read by Canasta and Sudoku so far** (GHUB-0037)
  Reads "🔍 Normal" or "🔍 Large", sits beside the sound switch, and
  is remembered between sessions. **Two of the fourteen games answer it
  in this release** — Canasta and Sudoku, described above. The rest
  ignore it for now and are being done one at a time, each shown to the
  owner before the next is started. 2048's unreadable tiles were fixed
  for everyone rather than behind the switch; that one is below.

### Changed

- **The House rules set now has "nobody lays down in the first round" ticked by default**
  Only affects a profile that has never saved house rules — a stored choice
  stays a choice.

- **Sudoku's pencil marks grow and embolden under the legibility switch (GHUB-0039)**
  The second of the fourteen per-game passes. Sudoku's contrast was
  never the problem — the pencil ink measures 4.88:1 — so the pass is
  about size: a mark grows from a fifth of a cell to the largest that
  still fits beside its eight neighbours, and is drawn bold. That size is
  solved against the font in use rather than fixed, so it is as large as
  each platform's digits allow. Nothing else moves, and no minimum window
  size changes.

### Fixed

- **Canasta's rule set and Minesweeper's difficulty are remembered between sessions.** (GHUB-0034)
  Both were already saved, but only inside a game still in progress —
  so finishing a hand under House rules, or winning on Expert, put you
  back on Classic and Intermediate.

- **The Canasta AI no longer feeds the meld you are one card from finishing.** (GHUB-0033)
  The computer used to throw away the card that completed your canasta. Now it works out which of your melds is furthest from finishing and throws into that one instead.

- **2048's numbers were unreadable on nine of its twelve tiles** (GHUB-0037)
  The ink was picked from the tile's NUMBER, so every tile from 8
  upward got near-white text on a mid-orange or mid-yellow square —
  as low as 1.50:1 where 3:1 is the minimum anyone can read. It is
  now picked from how bright the tile actually is, and every tile
  clears 4.9:1. Fixed for everyone rather than hidden behind the new
  switch: a tile nobody can read is a bug, not a preference.

- **The pre-push check no longer skips itself on a release (GHUB-0027)**
  Pushing a release sends the branch and its tag together, and the
  check that builds and tests everything first was reading only the
  last of the two. A tag on its own looks like no change at all, so
  the check quietly decided there was nothing to do and waved the
  release through. It now looks at everything being pushed. A new
  branch was skipped the same way and is fixed with it. There is a
  new test that pushes to a scratch copy and confirms which checks
  each kind of push runs.

## [0.3.1] - 2026-08-12

A release about the checks rather than the games: nothing you can see has
changed, but a broken download can no longer reach the releases page.

### Fixed

- **The release checks now start the downloaded build, not just ask it its version** (GHUB-0026)
  Both downloads are opened and run headless before they are published,
  and the check passes only if the game is still running afterwards with
  no error box on screen. The old check asked the file for its version
  number, which it answers before the graphics layer is even loaded — so
  a download that could not open a window would have passed. Both
  downloads now also carry the offscreen display plugin the check runs on.

## [0.3.0] - 2026-08-12

The first release. Fourteen games that had only ever run from a build
directory on one machine now download as a single file on Linux or Windows,
and eight of them remember where you left off.

### Added

- **Games downloads as one file, for Linux and for Windows** (GHUB-0025)
  No compiler, no build steps, nothing to install: grab the AppImage on
  Linux or the zip on Windows and run it. Both carry their own copy of Qt,
  so they work on a machine that has never had it, and both ship the
  licence texts that bundling Qt requires. Every push is now built and
  tested on both operating systems too, so a change that breaks Windows is
  caught by the machine rather than by whoever downloads it next.

- **Minesweeper, Reversi, Draughts and 2048 remember where you left off** (GHUB-0010)
  Close one of them mid-game and it is exactly as you left it next time you
  open it — no save dialog, nothing to press. Minesweeper keeps your clock
  and stays paused if you paused it; Draughts still shows where the computer
  last moved. A finished game leaves nothing behind, so you never resume onto
  your own final score.

- **Klondike, Spider, FreeCell and Pyramid save and resume** (GHUB-0008)
  Close a game of patience part way through and it is waiting where you
  left it next time you open it. A shared card codec does all four, and
  checks the cards coming back really are the pack that was dealt before
  it puts them on the table.

- Chess remembers a game in progress — the board, whose move it is, the moves
  behind it and the strength all come back when you reopen it (GHUB-0006).
