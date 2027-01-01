// Headless checks for every game's rules. Run via `ctest` or by executing
// gameshub_selftest directly; exits non-zero on the first failure.

#include "canasta/canastaai.h"
#include "canasta/canastaengine.h"
#include "cards/card.h"
#include "cards/cardcodec.h"
#include "dealseed.h"
#include "chess/chessai.h"
#include "chess/chessboard.h"
#include "chess/chesshint.h"
#include "hearts/heartsengine.h"
#include "draughts/draughtsboard.h"
#include "draughts/draughtshint.h"
#include "draughts/draughtsrecord.h"
#include "minesweeper/minefield.h"
#include "minesweeper/minesolver.h"
#include "holdline/holdlinefield.h"
#include "canopy/canopyfield.h"
#include "noughts/noughtsboard.h"
#include "mahjong/mahjongboard.h"
#include "mahjong/mahjongofficial.h"
#include "mahjong/mahjongriichi.h"
#include "mahjong/mahjongplayer.h"
#include "mahjong/mahjongtable.h"
#include "pinball/pinballtable.h"
#include "spider/spidertable.h"
#include "sudoku/sudokugrid.h"
#include "sudoku/sudokusolver.h"
#include "reversi/ai.h"
#include "reversi/board.h"
#include "reversi/reversihint.h"
#include "runner/lanecourse.h"
#include "runner/runnercourse.h"
#include "runner/pacing.h"
#include "runner/rhythm.h"
#include "runner/seasons.h"
#include "runner/rungoals.h"
#include "seabattle/seabattlegame.h"
#include "snake/snakeboard.h"
#include "freecell/freecellsolver.h"
#include "freecell/freecelltable.h"
#include "klondike/klondikesolver.h"
#include "klondike/klondiketable.h"
#include "pyramid/pyramidtable.h"
#include "twenty48/twenty48board.h"
#include "twisty/twistyguide.h"
#include "twisty/twistypuzzle.h"
#include "update/ed25519.h"
#include "update/updatelogic.h"

#include <QBuffer>
#include <QFile>
#include <QTemporaryDir>
#include <QTimeZone>
#include <span>

#include <chrono>
#include <cmath>
#include <cstdio>
#include <algorithm>
#include <numbers>
#include <limits>
#include <array>
#include <bit>
#include <optional>
#include <map>

#include <QByteArray>
#include <QDataStream>
#include <QIODevice>
#include <deque>
#include <functional>
#include <random>
#include <set>
#include <cstdint>
#include <type_traits>
#include <string>
#include <tuple>
#include <utility>
#include <vector>

namespace {

int g_failures = 0;

void check(bool ok, const char* what)
{
    std::printf("%s  %s\n", ok ? "PASS" : "FAIL", what);
    if (!ok)
        ++g_failures;
}

// Pins the deal seed for the length of a test, so a rare FAIL can be replayed:
// the seed is the one written at the call, not one drawn when the run began
// (GHUB-0341, tests-05). Unpins on the way out, as every check after must keep
// its random boards.
struct SeedPin
{
    explicit SeedPin(unsigned seed) { pinDealSeed(seed); }
    ~SeedPin() { unpinDealSeed(); }
    SeedPin(const SeedPin&) = delete;
    SeedPin& operator=(const SeedPin&) = delete;
};

void section(const char* name)
{
    std::printf("\n-- %s --\n", name);
}

// ---------------------------------------------------------------------------
// Reversi
// ---------------------------------------------------------------------------

void reversiRules()
{
    const Board b;
    check(b.count(Player::Black) == 2 && b.count(Player::White) == 2,
          "reversi: opening has two discs each");
    check(b.emptyCount() == 60, "reversi: opening leaves 60 empty squares");
    check(b.legalMoves(Player::Black).size() == 4, "reversi: black opens with four moves");
    check(!b.isLegal(Player::Black, { 0, 0 }), "reversi: a corner is not legal at the start");

    Board c;
    const int flipped = c.play(Player::Black, { 2, 3 });
    check(flipped == 1, "reversi: d3 flips exactly one disc");
    check(c.at(3, 3) == Cell::Black, "reversi: the bracketed white disc became black");
    check(c.play(Player::Black, { 0, 0 }) == 0, "reversi: an illegal move is rejected");
}

void reversiGamesTerminate()
{
    std::mt19937 rng { 12345 };
    for (int game = 0; game < 200; ++game) {
        Board b;
        Player p = Player::Black;
        int plies = 0;

        while (!b.gameOver() && plies < 200) {
            const std::vector<Move> moves = b.legalMoves(p);
            if (!moves.empty()) {
                std::uniform_int_distribution<std::size_t> pick(0, moves.size() - 1);
                b.play(p, moves[pick(rng)]);
            }
            p = opponent(p);
            ++plies;
        }

        if (plies >= 200 || b.count(Player::Black) + b.count(Player::White) + b.emptyCount() != kCells) {
            check(false, "reversi: a random game broke the invariants");
            return;
        }
    }
    check(true, "reversi: 200 random games terminate with consistent disc counts");
}

void reversiEngineStrength()
{
    const SeedPin pin(1); // GHUB-0341, tests-05: a FAIL here replays
    std::mt19937 rng { 999 };
    int wins = 0;
    constexpr int kGames = 8; // GHUB-0341, tests-06: 20 games cost 2 s for a 2-game margin

    for (int game = 0; game < kGames; ++game) {
        Board b;
        Player p = Player::Black;
        const Player engine = (game % 2 == 0) ? Player::Black : Player::White;

        while (!b.gameOver()) {
            const std::vector<Move> moves = b.legalMoves(p);
            if (!moves.empty()) {
                if (p == engine) {
                    b.play(p, *chooseMove(b, p, Difficulty::Medium, dealSeed()));
                } else {
                    std::uniform_int_distribution<std::size_t> pick(0, moves.size() - 1);
                    b.play(p, moves[pick(rng)]);
                }
            }
            p = opponent(p);
        }
        if (b.count(engine) > b.count(opponent(engine)))
            ++wins;
    }

    std::printf("      engine won %d of %d against random play\n", wins, kGames);
    check(wins >= kGames - 2, "reversi: medium engine beats random play almost every game");

    Board b;
    b.play(Player::Black, { 2, 3 });
    const auto start = std::chrono::steady_clock::now();
    const std::optional<Move> m = chooseMove(b, Player::White, Difficulty::Hard, dealSeed());
    const auto ms = std::chrono::duration_cast<std::chrono::milliseconds>(
                        std::chrono::steady_clock::now() - start).count();
    std::printf("      hard search took %lld ms\n", static_cast<long long>(ms));
    check(m.has_value() && ms < 2000, "reversi: hard search answers in under two seconds");
}

// ---------------------------------------------------------------------------
// Minesweeper
// ---------------------------------------------------------------------------

// Whether a field's first click kept Minesweeper's promise: never a mine. A
// first click that clears the whole field has WON, which keeps it too -- so
// the test is "not lost", never "still playing".
bool firstClickSafe(const Minefield& field, int row, int col)
{
    return field.state() != Minefield::State::Lost && !field.at(row, col).mine;
}

// GHUB-0105. An opening click can clear the whole field, and that is a win,
// not a mine. Seed 127920 is the first of three in 200,000 that do it on a 9x9
// field with ten mines, found by pinning each seed and clicking the centre.
// minesweeperRules() builds 200 random fields a run, so a check that counted
// a win as a failure went red now and then with nothing wrong.
//
// The seed means the same field on every compiler only because placeMines()
// shuffles by hand. It used std::shuffle when this check was first written,
// and the seed picked then won on Linux and not on the Windows runner.
//
// The pin is released on return (tests-08), so the order in main() no longer
// matters to the checks after it.
void minesweeperFirstClickMayWin()
{
    const SeedPin pin(127920); // released on return, so nothing after it is pinned
    Minefield g(9, 9, 10);
    g.reveal(4, 4);
    // The fixture first: if placement or the shuffle ever changes, this seed
    // may stop winning, and the check below would then pass on a field that
    // is merely still in play.
    check(g.state() == Minefield::State::Won,
          "minesweeper: seed 127920's first click clears the field");
    check(firstClickSafe(g, 4, 4),
          "minesweeper: a first click that wins the game counts as a safe one");
}

void minesweeperRules()
{
    Minefield f(9, 9, 10);
    check(f.state() == Minefield::State::Playing, "minesweeper: starts playable");
    check(f.minesRemaining() == 10, "minesweeper: counts ten mines to find");

    // The opening click must never be a mine, however many times we try.
    for (int attempt = 0; attempt < 200; ++attempt) {
        Minefield g(9, 9, 10);
        g.reveal(4, 4);
        if (!firstClickSafe(g, 4, 4)) {
            check(false, "minesweeper: the first click hit a mine");
            return;
        }
        if (g.at(4, 4).neighbours != 0) {
            check(false, "minesweeper: the first click was not in a blank area");
            return;
        }
    }
    check(true, "minesweeper: 200 opening clicks are all safe and open a blank area");

    Minefield g(9, 9, 10);
    g.toggleFlag(0, 0);
    check(g.at(0, 0).flagged && g.minesRemaining() == 9, "minesweeper: flagging counts down");
    g.reveal(0, 0);
    check(!g.at(0, 0).revealed, "minesweeper: a flagged square cannot be dug");
    g.toggleFlag(0, 0);
    check(!g.at(0, 0).flagged, "minesweeper: flags toggle off");
}

// GHUB-0209. The view sounds a click only when it changed the board, and it
// learns that from these return values -- so each no-op the owner named must
// answer false: a square already open, a number whose flags fall short, a
// number with nothing left to open, a flag on an open square. A 5x5 board
// built by hand: a mine in the top-left corner to chord around, and a safe
// bottom-right corner walled in by three mines, so the cascade cannot reach
// it and the game is still in play when the last checks run.
void minesweeperClicksSayWhetherTheyChangedTheBoard()
{
    std::vector<Minefield::Square> squares(25);
    for (const auto& [r, c] : { std::pair { 0, 0 }, { 3, 3 }, { 3, 4 }, { 4, 3 } })
        squares[std::size_t(r * 5 + c)].mine = true;
    Minefield f(5, 5, 4);
    check(f.restore(squares), "minesweeper sound: the hand-built board restores");

    check(f.reveal(1, 1), "minesweeper sound: digging a hidden square changes the board");
    check(!f.reveal(1, 1), "minesweeper sound: digging an open square does not");
    check(!f.chord(1, 1), "minesweeper sound: a number short of flags opens nothing");
    check(!f.toggleFlag(1, 1), "minesweeper sound: an open square takes no flag");
    check(f.toggleFlag(0, 0), "minesweeper sound: flagging a hidden square changes the board");
    check(!f.reveal(0, 0), "minesweeper sound: digging a flagged square does not");
    check(f.chord(1, 1), "minesweeper sound: a number whose flags match opens its neighbours");
    check(f.state() == Minefield::State::Playing,
          "minesweeper sound: the walled-in corner keeps the game in play");
    check(!f.chord(1, 1), "minesweeper sound: a number with nothing left to open opens nothing");
    check(!f.chord(2, 2), "minesweeper sound: a number whose mine is unflagged opens nothing");
}

// GHUB-0446: a no-guess board of every size opens whole from its first dig,
// played on the real field by nothing but the hints, which never miss and never
// need a guess. The first dig is in the middle, a corner or anywhere.
void minesweeperNoGuessBoardsNeedNoGuess()
{
    struct Size { int width, height, mines, boards; };
    for (const Size size : { Size { 9, 9, 10, 200 }, Size { 16, 16, 40, 100 }, Size { 30, 16, 99, 60 } }) {
        int won = 0;
        int laid = 0;
        int rightCount = 0;
        for (int i = 0; i < size.boards; ++i) {
            const SeedPin pin(unsigned(1000 + i));
            std::mt19937 rng { unsigned(i) };
            Minefield field(size.width, size.height, size.mines);
            field.askNoGuess(true);
            int row = i % 3 == 0 ? size.height / 2 : 0;
            int col = i % 3 == 0 ? size.width / 2 : 0;
            if (i % 3 == 2) {
                row = int(rng() % unsigned(size.height));
                col = int(rng() % unsigned(size.width));
            }
            field.reveal(row, col);
            laid += field.noGuess() && firstClickSafe(field, row, col) && field.at(row, col).neighbours == 0;
            rightCount += std::count_if(field.squares().begin(), field.squares().end(),
                                        [](const Minefield::Square& s) { return s.mine; }) == size.mines;
            for (int turn = 0; turn < 2000 && field.state() == Minefield::State::Playing; ++turn) {
                std::vector<bool> flagged;
                for (const Minefield::Square& s : field.squares())
                    flagged.push_back(s.flagged);
                const minesolver::Hint hint = minesolver::hintFor(minesolver::Sight::of(field), flagged);
                if (hint.cell < 0)
                    break;
                if (hint.step.mine)
                    field.toggleFlag(hint.cell / size.width, hint.cell % size.width);
                else
                    field.reveal(hint.cell / size.width, hint.cell % size.width);
            }
            won += field.state() == Minefield::State::Won;
        }
        std::printf("      no-guess %dx%d with %d mines: %d of %d cleared by hints alone\n", size.width, size.height,
                    size.mines, won, size.boards);
        check(laid == size.boards, "minesweeper no-guess: every seed lays a board that promises no guess");
        check(rightCount == size.boards, "minesweeper no-guess: the number of mines is unchanged");
        check(won == size.boards, "minesweeper no-guess: certain squares alone clear every board");
    }

    const SeedPin pin(4);
    Minefield refused(30, 16, 99);
    refused.askNoGuess(true, 0);
    refused.reveal(8, 15);
    check(refused.minesPlaced() && !refused.noGuess() && refused.state() == Minefield::State::Playing,
          "minesweeper no-guess: when the search gives up the board still plays, and does not claim to be one");
}

// Ordinary boards, dug at random where nothing is certain: every square a hint
// calls safe is, every one it calls a mine is, and what its sentence claims of
// the numbers holds on the real field. "Nothing is certain" is checked against
// a brute force over every layout.
void minesweeperHintsAreNeverWrong()
{
    using minesolver::Why;
    std::mt19937 rng(446);
    std::array<int, 8> seen {};
    int wrong = 0;
    int falseReason = 0;
    int hints = 0;
    int repeatedFlag = 0;
    int falseGuess = 0;
    int guesses = 0;
    for (int game = 0; game < 700; ++game) {
        const SeedPin pin(unsigned(9000 + game));
        const bool small = game % 2 == 0;
        const int width = small ? 5 : 16;
        const int height = small ? 5 : 16;
        Minefield field(width, height, small ? 6 : 48);
        field.reveal(int(rng() % unsigned(height)), int(rng() % unsigned(width)));
        while (field.state() == Minefield::State::Playing) {
            std::vector<bool> flagged;
            for (const Minefield::Square& s : field.squares())
                flagged.push_back(s.flagged);
            const minesolver::Sight sight = minesolver::Sight::of(field);
            const minesolver::Hint hint = minesolver::hintFor(sight, flagged);
            const auto mineAt = [&](int cell) { return field.at(cell / width, cell % width).mine; };
            if (hint.cell < 0) {
                ++guesses;
                std::vector<int> covered;
                for (int i = 0; i < width * height; ++i)
                    if (sight.shown[std::size_t(i)] == minesolver::Sight::kCovered)
                        covered.push_back(i);
                if (small && hint.mustGuess && covered.size() <= 16) {
                    // Every layout of the mines on the covered squares that
                    // gives the numbers on show.
                    unsigned ever = 0;
                    unsigned always = ~0u;
                    for (unsigned set = 0; set < 1u << covered.size(); ++set) {
                        if (std::popcount(set) != field.mines())
                            continue;
                        std::vector<int> count(std::size_t(width * height), 0);
                        for (std::size_t b = 0; b < covered.size(); ++b)
                            if (set >> b & 1u)
                                for (int r = covered[b] / width - 1; r <= covered[b] / width + 1; ++r)
                                    for (int c = covered[b] % width - 1; c <= covered[b] % width + 1; ++c)
                                        if (field.inBounds(r, c))
                                            ++count[std::size_t(r * width + c)];
                        bool fits = true;
                        for (int i = 0; i < width * height && fits; ++i)
                            fits = sight.shown[std::size_t(i)] == minesolver::Sight::kCovered
                                || sight.shown[std::size_t(i)] == count[std::size_t(i)];
                        if (fits) {
                            ever |= set;
                            always &= set;
                        }
                    }
                    // The player may have flagged a certain mine already.
                    for (std::size_t b = 0; b < covered.size(); ++b)
                        if (!(ever >> b & 1u) || ((always >> b & 1u) && !flagged[std::size_t(covered[b])]))
                            ++falseGuess;
                }
                // Guess somewhere safe, so the game goes on to later positions.
                std::vector<int> safe;
                for (const int cell : covered)
                    if (!mineAt(cell))
                        safe.push_back(cell);
                const int cell = safe[rng() % safe.size()];
                if (field.at(cell / width, cell % width).flagged)
                    field.toggleFlag(cell / width, cell % width);
                field.reveal(cell / width, cell % width);
                continue;
            }
            ++hints;
            ++seen[std::size_t(hint.step.why)];
            const int main = hint.step.numbers.empty() ? 0 : hint.step.numbers[0];
            const auto beside = [width](int a, int b) {
                return a != b && std::abs(a / width - b / width) <= 1 && std::abs(a % width - b % width) <= 1;
            };
            for (const int cell : hint.step.cells)
                wrong += mineAt(cell) != hint.step.mine;
            for (const int cell : hint.step.mines)
                wrong += !mineAt(cell);
            for (const int cell : hint.step.numbers)
                falseReason += sight.shown[std::size_t(cell)] == minesolver::Sight::kCovered;
            int covered = 0;
            int mines = 0;
            int alone = 0;
            int aloneMines = 0;
            for (int i = 0; i < width * height; ++i) {
                if (!beside(i, main) || sight.shown[std::size_t(i)] != minesolver::Sight::kCovered)
                    continue;
                ++covered;
                const bool known = std::find(hint.step.mines.begin(), hint.step.mines.end(), i) != hint.step.mines.end();
                mines += known;
                if (hint.step.numbers.size() == 2 && !known && !beside(i, hint.step.numbers[1])) {
                    ++alone;
                    aloneMines += mineAt(i);
                }
            }
            const int shown = sight.shown[std::size_t(main)];
            if (hint.step.why == Why::NumberFull)
                falseReason += mines != shown;
            if (hint.step.why == Why::NumberNeedsAll)
                falseReason += covered != shown;
            if (hint.step.why == Why::SharedSafe)
                falseReason += alone == 0 || aloneMines != 0;
            if (hint.step.why == Why::SharedMine)
                falseReason += alone == 0 || aloneMines != alone;
            if (hint.step.mine)
                repeatedFlag += flagged[std::size_t(hint.cell)];
            // Now and then a wrong flag, which must mislead the hint no more
            // than it misleads the numbers.
            if (hint.step.mine || rng() % 40 == 0) {
                field.toggleFlag(hint.cell / width, hint.cell % width);
            } else {
                if (flagged[std::size_t(hint.cell)])
                    field.toggleFlag(hint.cell / width, hint.cell % width);
                field.reveal(hint.cell / width, hint.cell % width);
            }
        }
    }
    std::printf("      %d hints, %d guesses; by reason:", hints, guesses);
    for (const int n : seen)
        std::printf(" %d", n);
    std::printf("\n");
    check(hints > 5000 && wrong == 0, "minesweeper hint: no square called safe or a mine is anything else");
    check(falseReason == 0, "minesweeper hint: every reason holds on the real field");
    check(repeatedFlag == 0, "minesweeper hint: a mine already flagged is not pointed out again");
    check(guesses > 50 && falseGuess == 0, "minesweeper hint: it says to guess only when no square is certain");
    check(std::all_of(seen.begin() + 1, seen.end(), [](int n) { return n > 0; }),
          "minesweeper hint: random play meets every kind of reason");

    // Only what is on show can reach the solver: moving the hidden mines
    // changes nothing it is given.
    const SeedPin pin(12);
    Minefield field(9, 9, 10);
    check(minesolver::hintFor(minesolver::Sight::of(field), std::vector<bool>(81)).nothingDug,
          "minesweeper hint: before the first dig it says any square will do");
}

void minesweeperWinAndLoss()
{
    // Clearing every safe square wins; the field is small enough to brute force.
    Minefield f(5, 5, 3);
    f.reveal(2, 2);
    for (int r = 0; r < 5; ++r)
        for (int c = 0; c < 5; ++c)
            if (!f.at(r, c).mine)
                f.reveal(r, c);
    check(f.state() == Minefield::State::Won, "minesweeper: clearing every safe square wins");

    // The opening click can win the game outright, and often enough to matter:
    // 25 squares, 3 mines, and first-click safety clears a 2x2 corner, so the
    // flood fill reaches every safe square in 2.7% of deals — measured over
    // 200,000. reveal() returns early unless the state is Playing, so digging a
    // mine afterwards is a no-op and the field stays Won. That is this check
    // failing about one run in thirty-seven, and on 2026-08-19 it took down a
    // documentation-only commit's Windows leg, which is a bad way to spend a
    // morning.
    //
    // Minefield seeds itself from std::random_device and exposes no way to pin
    // it, so there is no seed to fix. Deal until the field is still playable —
    // and say so if it never is, rather than reporting a check that never ran.
    bool checked = false;
    for (int attempt = 0; attempt < 100 && !checked; ++attempt) {
        Minefield g(5, 5, 3);
        g.reveal(0, 0);
        if (g.state() != Minefield::State::Playing)
            continue;
        for (int r = 0; r < 5 && !checked; ++r)
            for (int c = 0; c < 5 && !checked; ++c)
                if (g.at(r, c).mine) {
                    g.reveal(r, c);
                    checked = true;
                }
        check(g.state() == Minefield::State::Lost, "minesweeper: digging a mine loses");
    }
    check(checked, "minesweeper: and a still-playable field was found to check it on");
}

// ---------------------------------------------------------------------------
// Cards
// ---------------------------------------------------------------------------

void deckRules()
{
    const std::vector<Card> one = makeDeck(1, 4);
    check(one.size() == 52, "cards: a single deck holds 52 cards");

    std::map<std::pair<int, int>, int> seen;
    for (const Card& c : one)
        ++seen[{ int(c.suit), c.rank }];
    check(seen.size() == 52, "cards: every card in a deck is distinct");

    const std::vector<Card> spider = makeDeck(2, 1);
    check(spider.size() == 104, "cards: two decks hold 104 cards");
    bool oneSuit = true;
    for (const Card& c : spider)
        if (c.suit != spider.front().suit)
            oneSuit = false;
    check(oneSuit, "cards: a one-suit deck really uses one suit");

    const std::vector<Card> two = makeDeck(2, 2);
    std::map<int, int> suits;
    for (const Card& c : two)
        ++suits[int(c.suit)];
    bool evenSplit = suits.size() == 2;
    for (const auto& entry : suits)
        evenSplit = evenSplit && entry.second == 52;
    check(evenSplit, "cards: a two-suit deck splits evenly, 52 of each");
}

// The codec the four solitaires save through. A solitaire has no move log to
// replay the way Chess does, so these two things are the whole of its safety:
// a pile comes back exactly as it went in, and a pile that cannot be a real
// deal is refused rather than restored into a game nobody can win.
void cardCodecRoundTrip()
{
    std::vector<Card> deck = makeDeck(1, 4);
    std::mt19937 rng(7);
    shuffleCards(deck, rng);
    // Which way up a card lies is half of Klondike's position, so it has to
    // survive the trip as much as the card itself does.
    for (std::size_t i = 0; i < deck.size(); i += 3)
        deck[i].faceUp = true;

    QByteArray blob;
    {
        QDataStream out(&blob, QIODevice::WriteOnly);
        out.setVersion(QDataStream::Qt_6_0);
        cardcodec::writePile(out, deck);
    }

    std::vector<Card> back;
    QDataStream in(blob);
    in.setVersion(QDataStream::Qt_6_0);
    check(cardcodec::readPile(in, back), "codec: a pile reads back");
    check(back.size() == deck.size(), "codec: with every card still in it");

    bool identical = back.size() == deck.size();
    for (std::size_t i = 0; i < back.size() && identical; ++i) {
        identical = back[i] == deck[i] && back[i].faceUp == deck[i].faceUp
            && back[i].deck == deck[i].deck;
    }
    check(identical, "codec: in the same order, each card the same way up");
}

void cardCodecRefusals()
{
    // A length beyond any real deal must not be trusted into an allocation.
    QByteArray absurd;
    {
        QDataStream out(&absurd, QIODevice::WriteOnly);
        out.setVersion(QDataStream::Qt_6_0);
        out << qint32(cardcodec::kMaxPileSize + 1);
    }
    std::vector<Card> pile;
    QDataStream tooLong(absurd);
    tooLong.setVersion(QDataStream::Qt_6_0);
    check(!cardcodec::readPile(tooLong, pile), "codec: an impossible pile length is refused");

    // A pile that promises four cards and carries one.
    QByteArray cut;
    {
        QDataStream out(&cut, QIODevice::WriteOnly);
        out.setVersion(QDataStream::Qt_6_0);
        out << qint32(4);
        cardcodec::writeCard(out, Card { Suit::Spades, kAce, true, 0 });
    }
    std::vector<Card> partial;
    QDataStream truncated(cut);
    truncated.setVersion(QDataStream::Qt_6_0);
    check(!cardcodec::readPile(truncated, partial), "codec: a truncated pile is refused");

    // A rank no pack holds.
    QByteArray impossible;
    {
        QDataStream out(&impossible, QIODevice::WriteOnly);
        out.setVersion(QDataStream::Qt_6_0);
        out << qint32(1) << qint8(0) << qint8(kKing + 1) << qint8(1) << qint8(0);
    }
    std::vector<Card> nonsense;
    QDataStream badRank(impossible);
    badRank.setVersion(QDataStream::Qt_6_0);
    check(!cardcodec::readPile(badRank, nonsense), "codec: a card above a King is refused");
}

void cardCodecPackCheck()
{
    const std::vector<Card> deck = makeDeck(1, 4);
    check(cardcodec::matchesPack(deck, 1, 4), "codec: a whole pack is the pack it was dealt from");

    std::vector<Card> missing = deck;
    missing.pop_back();
    check(!cardcodec::matchesPack(missing, 1, 4), "codec: one card short is not");
    check(cardcodec::fitsPack(missing, 1, 4), "codec: but it does still fit inside the pack");

    // The failure a state save has to catch: a card that turns up twice.
    std::vector<Card> doubled = missing;
    doubled.push_back(doubled.front());
    check(doubled.size() == deck.size(), "codec: the doubled pack is still 52 cards");
    check(!cardcodec::matchesPack(doubled, 1, 4),
          "codec: a card appearing twice is not a one-deck pack");

    check(cardcodec::matchesPack(makeDeck(2, 4), 2, 4), "codec: two packs match two packs");
    check(!cardcodec::fitsPack(makeDeck(2, 4), 1, 4), "codec: and do not fit inside one");

    // Spider's one-suit pack holds eight of every spade and nothing else.
    const std::vector<Card> spades = makeDeck(2, 1);
    check(cardcodec::matchesPack(spades, 2, 1), "codec: Spider's one-suit pack matches itself");
    check(!cardcodec::fitsPack(spades, 2, 4), "codec: but not a four-suit one");
}

// ---------------------------------------------------------------------------
// Hearts
// ---------------------------------------------------------------------------

void heartsRules()
{
    HeartsEngine e;
    int cards = 0;
    for (int p = 0; p < HeartsEngine::kPlayers; ++p)
        cards += int(e.hand(p).size());
    check(cards == 52, "hearts: the deal uses all 52 cards");
    check(e.hand(0).size() == 13, "hearts: each player holds 13 cards");
    check(e.phase() == HeartsEngine::Phase::Passing
              && e.passDirection() == HeartsEngine::PassDirection::Left,
          "hearts: the first hand passes left");

    for (int p = 0; p < HeartsEngine::kPlayers; ++p)
        e.setPass(p, e.chooseAiPass(p));
    e.executePass();
    check(e.phase() == HeartsEngine::Phase::Playing, "hearts: passing starts the play phase");

    int after = 0;
    for (int p = 0; p < HeartsEngine::kPlayers; ++p)
        after += int(e.hand(p).size());
    check(after == 52, "hearts: passing neither loses nor duplicates cards");

    // The two of clubs must lead the first trick.
    const std::vector<Card> opening = e.legalPlays(e.currentPlayer());
    check(opening.size() == 1 && opening.front().suit == Suit::Clubs && opening.front().rank == 2,
          "hearts: the first lead is forced to the two of clubs");
}

// Plays whole games with the built-in AI in every seat. Any rules bug — a
// stuck turn, a lost card, a mis-scored hand — shows up as a failure here.
void heartsFullGames()
{
    const SeedPin pin(1); // GHUB-0341, tests-05: a FAIL here replays
    for (int game = 0; game < 20; ++game) {
        HeartsEngine e;
        int guard = 0;

        while (e.phase() != HeartsEngine::Phase::GameOver && guard++ < 4000) {
            if (e.phase() == HeartsEngine::Phase::Passing) {
                for (int p = 0; p < HeartsEngine::kPlayers; ++p)
                    e.setPass(p, e.chooseAiPass(p));
                e.executePass();
                continue;
            }
            if (e.phase() == HeartsEngine::Phase::HandOver) {
                e.nextHand();
                continue;
            }
            if (e.trickComplete()) {
                e.collectTrick();
                continue;
            }

            const int seat = e.currentPlayer();
            const Card c = e.chooseAiCard(seat);
            if (!e.playCard(seat, c)) {
                check(false, "hearts: the AI produced an illegal card");
                return;
            }
        }

        if (guard >= 4000) {
            check(false, "hearts: a game failed to finish");
            return;
        }

        int total = 0;
        for (int p = 0; p < HeartsEngine::kPlayers; ++p)
            total += e.total(p);
        // Every hand adds either 26 (normal) or 78 (a moon shot) to the table.
        if (total % 26 != 0) {
            check(false, "hearts: hand points did not add up to a multiple of 26");
            return;
        }
    }
    check(true, "hearts: 20 full AI games finish with consistent scores");
}

// refusalFor is the engine's own answer to "why not that card", which the view
// used to re-derive by hand (canasta-core-hearts-09). Probed at every card of
// every seat through whole games: a card is refused exactly when it is not
// legal, and each reason holds the facts it names.
void heartsRefusalsAgreeWithTheRules()
{
    using R = HeartsEngine::Refusal;
    const SeedPin pin(3);
    bool agrees = true;
    bool reasonsHold = true;
    std::array<int, 6> seen {};
    for (int game = 0; game < 4; ++game) {
        HeartsEngine e;
        int guard = 0;
        while (e.phase() != HeartsEngine::Phase::GameOver && guard++ < 4000) {
            if (e.phase() == HeartsEngine::Phase::Passing) {
                for (int p = 0; p < HeartsEngine::kPlayers; ++p)
                    e.setPass(p, e.chooseAiPass(p));
                e.executePass();
                continue;
            }
            if (e.phase() == HeartsEngine::Phase::HandOver) {
                e.nextHand();
                continue;
            }
            if (e.trickComplete()) {
                e.collectTrick();
                continue;
            }
            for (int p = 0; p < HeartsEngine::kPlayers; ++p) {
                for (const Card& c : e.hand(p)) {
                    const R why = e.refusalFor(p, c);
                    ++seen[std::size_t(why)];
                    agrees = agrees && ((why == R::None) == e.isLegal(p, c));
                    const bool leading = e.trick().empty();
                    switch (why) {
                    case R::None:
                        break;
                    case R::NotYourTurn:
                        reasonsHold = reasonsHold && p != e.currentPlayer();
                        break;
                    case R::TwoOfClubsLeads:
                        reasonsHold = reasonsHold && leading && e.tricksPlayed() == 0;
                        break;
                    case R::HeartsNotBroken:
                        reasonsHold = reasonsHold && leading && c.suit == Suit::Hearts
                            && !e.heartsBroken();
                        break;
                    case R::MustFollow:
                        reasonsHold = reasonsHold && !leading
                            && c.suit != e.trick().front().second.suit;
                        break;
                    case R::NoPointsFirstTrick:
                        reasonsHold = reasonsHold && e.tricksPlayed() == 0;
                        break;
                    }
                }
            }
            const int seat = e.currentPlayer();
            e.playCard(seat, e.chooseAiCard(seat));
        }
    }
    check(agrees, "hearts: refusalFor names a reason for exactly the cards that are not legal");
    check(reasonsHold, "hearts: and each reason holds the facts it names");
    check(seen[std::size_t(R::NotYourTurn)] > 0 && seen[std::size_t(R::TwoOfClubsLeads)] > 0
              && seen[std::size_t(R::HeartsNotBroken)] > 0 && seen[std::size_t(R::MustFollow)] > 0,
          "hearts: the games probed reach the four common reasons");
}

// winner() is the lowest total, and std::min_element returns the FIRST such
// seat -- which is seat 0, the human. So a shared low was announced as "You
// win!" and recorded as a best score, in the player's favour and silently
// (GHUB-0160). winnerIsShared() is what the view asks before announcing one.
void heartsTieIsNotAWin()
{
    HeartsEngine e;
    e.newGame();
    // Everyone is on nothing before a card is played, which is the cleanest
    // shared low there is -- and winner() still names seat 0.
    check(e.winner() == 0, "hearts: winner() names the first seat holding the lowest total");
    check(e.winnerIsShared(), "hearts: and says so when that total is shared");

    // A seat out of range is answered rather than indexed.
    check(e.total(-1) == 0 && e.total(99) == 0 && e.handPoints(4) == 0,
          "hearts: a seat that does not exist reads as nothing rather than off the end");
    check(e.hand(-1).empty() && e.pass(9).empty() && !e.passReady(7),
          "hearts: and its hand, pass and readiness are empty rather than undefined");
}

void heartsMoonShot()
{
    // Verify the moon rule directly: 26 to one player must become 26 to each
    // of the other three, and nothing to the shooter. The games are seeded, so
    // a moon turns up at the same game on every run and the rule is checked
    // every run, not on the runs that happened to deal one (GHUB-0341, tests-03).
    bool sawMoon = false;
    bool shooterKept = true;
    bool othersTook26 = true;
    for (unsigned seed = 1; seed <= 400 && !sawMoon; ++seed) {
        const SeedPin pin(seed);
        HeartsEngine g;
        int guard = 0;
        std::array<int, HeartsEngine::kPlayers> before {};
        while (g.phase() != HeartsEngine::Phase::GameOver && guard++ < 4000) {
            if (g.phase() == HeartsEngine::Phase::Passing) {
                for (int p = 0; p < HeartsEngine::kPlayers; ++p)
                    g.setPass(p, g.chooseAiPass(p));
                g.executePass();
                continue;
            }
            if (g.phase() == HeartsEngine::Phase::HandOver) {
                g.nextHand();
                continue;
            }
            if (g.trickComplete()) {
                for (int p = 0; p < HeartsEngine::kPlayers; ++p)
                    before[std::size_t(p)] = g.total(p);
                g.collectTrick();
                // The hand is scored by its last trick, and a hand that ends the
                // game is never seen in HandOver, so look here.
                if (g.phase() == HeartsEngine::Phase::HandOver
                    || g.phase() == HeartsEngine::Phase::GameOver) {
                    for (int p = 0; p < HeartsEngine::kPlayers; ++p) {
                        if (g.handPoints(p) != 26)
                            continue;
                        sawMoon = true;
                        for (int q = 0; q < HeartsEngine::kPlayers; ++q) {
                            if (q == p)
                                shooterKept = shooterKept && g.total(q) == before[std::size_t(q)];
                            else
                                othersTook26 = othersTook26 && g.total(q) == before[std::size_t(q)] + 26;
                        }
                    }
                }
                continue;
            }
            g.playCard(g.currentPlayer(), g.chooseAiCard(g.currentPlayer()));
        }
    }
    check(sawMoon, "hearts: a moon shot is played in the seeded games");
    check(shooterKept, "hearts: a moon shot costs the shooter nothing");
    check(othersTook26, "hearts: and gives each of the other three 26");
}

// ---------------------------------------------------------------------------
// Draughts
// ---------------------------------------------------------------------------

void draughtsRules()
{
    const DraughtsBoard b;
    check(b.count(Side::Red) == 12 && b.count(Side::White) == 12,
          "draughts: both sides start with twelve pieces");

    const std::vector<DraughtsMove> opening = b.legalMoves(Side::Red);
    check(opening.size() == 7, "draughts: red has seven opening moves");
    bool allForward = true;
    for (const DraughtsMove& m : opening)
        if (m.destination().row >= m.from.row)
            allForward = false;
    check(allForward, "draughts: men only move forwards");

    // Every move must land on a dark square.
    bool onDark = true;
    for (const DraughtsMove& m : opening)
        if (!DraughtsBoard::isPlayable(m.destination().row, m.destination().col))
            onDark = false;
    check(onDark, "draughts: play stays on the dark squares");
}

// Taking is compulsory, and a chain of jumps must be played to its end.
void draughtsCaptures()
{
    std::mt19937 rng { 4242 };
    bool sawCapture = false;
    bool sawMultiJump = false;
    bool captureForced = false;

    for (int game = 0; game < 60; ++game) {
        DraughtsBoard b;
        Side side = Side::Red;
        int plies = 0;

        while (plies < 300) {
            const std::vector<DraughtsMove> moves = b.legalMoves(side);
            if (moves.empty())
                break;

            // If any capture exists, legalMoves must return captures only.
            const bool anyCapture = std::any_of(moves.begin(), moves.end(),
                                                [](const DraughtsMove& m) { return m.isCapture(); });
            if (anyCapture) {
                sawCapture = true;
                const bool allCaptures = std::all_of(
                    moves.begin(), moves.end(), [](const DraughtsMove& m) { return m.isCapture(); });
                if (!allCaptures) {
                    check(false, "draughts: a quiet move was offered while a capture existed");
                    return;
                }
                captureForced = true;
            }
            for (const DraughtsMove& m : moves)
                if (m.captured.size() > 1)
                    sawMultiJump = true;

            std::uniform_int_distribution<std::size_t> pick(0, moves.size() - 1);
            const DraughtsMove chosen = moves[pick(rng)];

            // A capture must remove exactly as many pieces as it claims.
            const int before = b.count(other(side));
            b.apply(chosen);
            const int after = b.count(other(side));
            if (before - after != int(chosen.captured.size())) {
                check(false, "draughts: a capture removed the wrong number of pieces");
                return;
            }

            side = other(side);
            ++plies;
        }
    }

    check(sawCapture && captureForced, "draughts: captures occur and are compulsory");
    check(sawMultiJump, "draughts: multi-jump chains are generated");
}

void draughtsTwoChainsCanEndOnOneSquare()
{
    // The position GHUB-0131 is about, proved real before anything is asserted
    // about how the board offers it. A red MAN on (5,2) can take the two white
    // men to its left -- (4,1) then (2,1) -- or the two to its right -- (4,3)
    // then (2,3) -- and either way it finishes on (1,2). English draughts lets
    // you play either, and they take DIFFERENT men, so the choice changes the
    // position.
    //
    // A MAN, not a king, and that is the whole reason the case exists. A king
    // at (1,2) could carry on capturing backwards, so the chain would have to
    // be played to its end and the two routes would finish on different
    // squares. A man captures forwards only, so both stop there. Found by
    // fuzzing 276,598 random positions, in which this shape turned up once.
    std::vector<Piece> cells(kBoardCells, Piece::Empty);
    const auto put = [&cells](int row, int col, Piece p) {
        cells[std::size_t(row * kBoardSize + col)] = p;
    };
    put(5, 2, Piece::RedMan);
    put(4, 1, Piece::WhiteMan);
    put(2, 1, Piece::WhiteMan);
    put(4, 3, Piece::WhiteMan);
    put(2, 3, Piece::WhiteMan);

    DraughtsBoard b;
    check(b.restore(cells), "draughts: the crafted position is one the rules could reach");

    const std::vector<DraughtsMove> moves = b.legalMoves(Side::Red);
    std::vector<DraughtsMove> converging;
    for (const DraughtsMove& m : moves)
        if (m.destination() == Square { 1, 2 })
            converging.push_back(m);

    check(converging.size() == 2, "draughts: two chains finish on the very same square");
    if (converging.size() == 2) {
        check(converging[0].captured.size() == 2 && converging[1].captured.size() == 2,
              "draughts: each of them takes two men");
        const bool sameMen = converging[0].captured[0] == converging[1].captured[0]
            && converging[0].captured[1] == converging[1].captured[1];
        check(!sameMen, "draughts: and they take different men, so the choice matters");
    }
}

// The draw, GHUB-0169: forty moves by each side with no capture and no man
// moved. Two kings stepping out and back are the shortest way there, and the
// red man is on the board to be moved when a check wants progress.
void draughtsFortyQuietMovesDraw()
{
    const auto put = [](std::vector<Piece>& cells, int row, int col, Piece p) {
        cells[std::size_t(row * kBoardSize + col)] = p;
    };
    std::vector<Piece> cells(kBoardCells, Piece::Empty);
    put(cells, 7, 0, Piece::RedKing);
    put(cells, 5, 6, Piece::RedMan);
    put(cells, 0, 7, Piece::WhiteKing);

    // Plays the legal move from `from` to `to`, so every ply below is one the
    // rules would actually offer rather than one applied blind.
    const auto play = [](DraughtsBoard& b, Side side, Square from, Square to) {
        for (const DraughtsMove& m : b.legalMoves(side)) {
            if (m.from == from && m.destination() == to) {
                b.apply(m);
                return true;
            }
        }
        return false;
    };
    // Red out, White out, Red back, White back: four plies, round and round.
    const auto shuffle = [&play](DraughtsBoard& b, int ply) {
        switch (ply % 4) {
        case 0:  return play(b, Side::Red, { 7, 0 }, { 6, 1 });
        case 1:  return play(b, Side::White, { 0, 7 }, { 1, 6 });
        case 2:  return play(b, Side::Red, { 6, 1 }, { 7, 0 });
        default: return play(b, Side::White, { 1, 6 }, { 0, 7 });
        }
    };

    DraughtsBoard b;
    check(b.restore(cells), "draughts: the two-king position loads");
    check(b.pliesWithoutProgress() == 0, "draughts: a board loaded with no count starts at nought");
    bool legal = true;
    for (int ply = 0; ply < kDrawPlies - 1; ++ply)
        if (!shuffle(b, ply))
            legal = false;
    check(legal, "draughts: every king step in the shuffle is a legal move");
    check(!b.drawn(), "draughts: one ply short of forty moves each is not yet a draw");
    shuffle(b, kDrawPlies - 1);
    check(b.drawn(), "draughts: forty moves each with no capture and no man moved is a draw");

    DraughtsBoard man;
    man.restore(cells);
    for (int ply = 0; ply < kDrawPlies - 2; ++ply)
        shuffle(man, ply);
    check(play(man, Side::Red, { 5, 6 }, { 4, 5 }) && man.pliesWithoutProgress() == 0,
          "draughts: a man moving starts the count again, even two plies from the draw");

    // A KING capturing, so this is the capture half of the rule and not the
    // man half again.
    std::vector<Piece> taking(kBoardCells, Piece::Empty);
    put(taking, 4, 3, Piece::RedKing);
    put(taking, 3, 4, Piece::WhiteMan);
    put(taking, 0, 1, Piece::WhiteKing);
    DraughtsBoard capture;
    check(capture.restore(taking, kDrawPlies - 1),
          "draughts: a board loads with its count one ply short of the draw");
    const std::vector<DraughtsMove> takes = capture.legalMoves(Side::Red);
    check(takes.size() == 1 && takes.front().isCapture(), "draughts: the king has one capture");
    if (!takes.empty())
        capture.apply(takes.front());
    check(capture.pliesWithoutProgress() == 0 && !capture.drawn(),
          "draughts: a king capturing starts the count again, even on the last ply");

    DraughtsBoard bounds;
    check(!bounds.restore(cells, kDrawPlies),
          "draughts: a count the game would already have been drawn at is refused");
    check(!bounds.restore(cells, -1), "draughts: and so is a negative count");
}

// The search has to know the game can end this way, or a side that is ahead
// steps its king into a draw it was winning. Red is a man up. On the last quiet
// ply every king step draws and the man's one step keeps the game alive.
//
// Easy is the level with teeth. Without the rule its two-ply search prefers a
// king step, because the man's step gives up an edge square worth more than
// the advancement it gains. Medium and Hard push the man anyway -- they see it
// march on towards a crown -- so they pass with or without the rule.
void draughtsEngineSeesTheDraw()
{
    std::vector<Piece> cells(kBoardCells, Piece::Empty);
    cells[std::size_t(6 * kBoardSize + 3)] = Piece::RedKing;
    cells[std::size_t(6 * kBoardSize + 7)] = Piece::RedMan;
    cells[std::size_t(0 * kBoardSize + 1)] = Piece::WhiteKing;
    DraughtsBoard b;
    check(b.restore(cells, kDrawPlies - 1), "draughts: the last-quiet-ply position loads");

    bool movesTheMan = true;
    for (DraughtsLevel level : { DraughtsLevel::Easy, DraughtsLevel::Medium, DraughtsLevel::Hard }) {
        DraughtsMove m;
        if (!chooseDraughtsMove(b, Side::Red, level, m, dealSeed()) || !(m.from == Square { 6, 7 }))
            movesTheMan = false;
    }
    check(movesTheMan, "draughts: at every level the engine moves the man rather than draw");
}

void draughtsEngine()
{
    const SeedPin pin(1); // GHUB-0341, tests-05: a FAIL here replays
    // The engine should beat random play convincingly.
    std::mt19937 rng { 77 };
    int wins = 0;
    constexpr int kGames = 8;

    for (int game = 0; game < kGames; ++game) {
        DraughtsBoard b;
        Side side = Side::Red;
        const Side engine = (game % 2 == 0) ? Side::Red : Side::White;
        int plies = 0;
        Side loser = Side::Red;

        while (plies < 300) {
            const std::vector<DraughtsMove> moves = b.legalMoves(side);
            if (moves.empty()) {
                loser = side;
                break;
            }
            if (side == engine) {
                DraughtsMove m;
                chooseDraughtsMove(b, side, DraughtsLevel::Medium, m, dealSeed());
                b.apply(m);
            } else {
                std::uniform_int_distribution<std::size_t> pick(0, moves.size() - 1);
                b.apply(moves[pick(rng)]);
            }
            side = other(side);
            ++plies;
        }
        if (plies < 300 && loser != engine)
            ++wins;
    }

    std::printf("      engine won %d of %d against random play\n", wins, kGames);
    check(wins >= kGames - 1, "draughts: the engine beats random play");
}

// GHUB-0346 and GHUB-0175 made the Reversi and Draughts searches faster: a
// narrow window at the root, counting moves without listing them, and a board
// that copies without allocating. None of that may change a single move, so
// these are games the computer plays against itself at every level, hashed
// move by move, with the hashes recorded from the code before the change. A
// different hash means the computer now plays differently.
std::uint64_t engineHashMix(std::uint64_t h, int v)
{
    h ^= std::uint64_t(std::uint32_t(v));
    return h * 1099511628211ull;
}

std::uint64_t reversiSelfPlayHash(Difficulty level, int plies)
{
    std::uint64_t h = 1469598103934665603ull;
    Board b;
    Player p = Player::Black;
    for (int ply = 0; ply < plies && !b.gameOver(); ++ply) {
        const std::optional<Move> m = chooseMove(b, p, level, 7u + unsigned(ply));
        if (m) {
            b.play(p, *m);
            h = engineHashMix(h, m->row * kSize + m->col);
        } else {
            h = engineHashMix(h, -1);
        }
        p = opponent(p);
    }
    return h;
}

std::uint64_t draughtsSelfPlayHash(DraughtsBoard b, DraughtsLevel level, int plies)
{
    std::uint64_t h = 1469598103934665603ull;
    Side side = Side::Red;
    for (int ply = 0; ply < plies && !b.drawn(); ++ply) {
        DraughtsMove m;
        if (!chooseDraughtsMove(b, side, level, m, 3u + unsigned(ply)))
            break;
        b.apply(m);
        h = engineHashMix(h, m.from.row * kBoardSize + m.from.col);
        for (const Square& s : m.steps)
            h = engineHashMix(h, s.row * kBoardSize + s.col);
        side = other(side);
    }
    return h;
}

DraughtsBoard threeKingsEach()
{
    std::vector<Piece> cells(kBoardCells, Piece::Empty);
    for (int at : { 5 * 8 + 2, 6 * 8 + 5, 7 * 8 + 0 })
        cells[std::size_t(at)] = Piece::RedKing;
    for (int at : { 0 * 8 + 1, 1 * 8 + 4, 2 * 8 + 7 })
        cells[std::size_t(at)] = Piece::WhiteKing;
    DraughtsBoard b;
    b.restore(cells);
    return b;
}

void boardEnginesPlayTheRecordedGames()
{
    check(reversiSelfPlayHash(Difficulty::Easy, 70) == 0xde37c5785c7480b4ull
              && reversiSelfPlayHash(Difficulty::Medium, 70) == 0xfbcabd3f9429d12eull
              && reversiSelfPlayHash(Difficulty::Hard, 20) == 0x6f1b78ae3a2caf76ull,
          "reversi: the engine plays the recorded games at every level");
    check(draughtsSelfPlayHash(DraughtsBoard {}, DraughtsLevel::Easy, 150) == 0xd4ac618da733a6bfull
              && draughtsSelfPlayHash(DraughtsBoard {}, DraughtsLevel::Medium, 150) == 0x891b8d09d483577aull
              && draughtsSelfPlayHash(DraughtsBoard {}, DraughtsLevel::Hard, 30) == 0xe7be8218c91d9043ull
              && draughtsSelfPlayHash(threeKingsEach(), DraughtsLevel::Hard, 8) == 0x2cd97f592e517af5ull,
          "draughts: the engine plays the recorded games at every level");

    // The counts the searches now take in place of building a list must
    // agree with the list, over positions random play reaches.
    std::mt19937 rng { 2346 };
    bool mobilityAgrees = true;
    bool anyMoveAgrees = true;
    for (int game = 0; game < 40; ++game) {
        Board rb;
        Player p = Player::Black;
        for (int ply = 0; ply < 70 && !rb.gameOver(); ++ply) {
            for (Player q : { Player::Black, Player::White })
                if (rb.mobility(q) != int(rb.legalMoves(q).size()))
                    mobilityAgrees = false;
            const std::vector<Move> moves = rb.legalMoves(p);
            if (!moves.empty())
                rb.play(p, moves[std::size_t(rng() % moves.size())]);
            p = opponent(p);
        }
        DraughtsBoard db;
        Side side = Side::Red;
        for (int ply = 0; ply < 200; ++ply) {
            for (Side s : { Side::Red, Side::White })
                if (db.hasAnyMove(s) == db.legalMoves(s).empty())
                    anyMoveAgrees = false;
            const std::vector<DraughtsMove> moves = db.legalMoves(side);
            if (moves.empty())
                break;
            db.apply(moves[std::size_t(rng() % moves.size())]);
            side = other(side);
        }
    }
    check(mobilityAgrees, "reversi: mobility() counts exactly the legal moves");
    check(anyMoveAgrees, "draughts: hasAnyMove() says whether a legal move exists");
}

// ---------------------------------------------------------------------------
// Chess
// ---------------------------------------------------------------------------

// The moves Chess's engine plays from the opening at each level, hashed. A
// speed-up of the search or the move generator must leave them as they are
// (boards-19); a change that means to play differently records new values.
std::uint64_t chessSelfPlayHash(chess::Level level, int plies)
{
    std::uint64_t h = 1469598103934665603ull;
    chess::ChessGame game;
    for (int ply = 0; ply < plies && !game.isOver(); ++ply) {
        chess::Move m;
        if (!chess::chooseMove(game.board(), level, m, 11u + unsigned(ply)))
            break;
        h = engineHashMix(h, ((m.from.row * 8 + m.from.col) * 64 + m.to.row * 8 + m.to.col) * 8
                                 + int(m.promotion));
        game.play(m);
    }
    return h;
}

void chessEnginePlaysTheRecordedGames()
{
    // Recorded 2026-12-07 with the move generator as it stood before
    // boards-19 sped up its legality test, and Hard after boards-18 stopped
    // it starting a pass it could not finish. Easy and Medium recorded again
    // for GHUB-0445, which changed how they go wrong; Hard did not move.
    check(chessSelfPlayHash(chess::Level::Easy, 80) == 0xd73172c092b7a301ull
              && chessSelfPlayHash(chess::Level::Medium, 80) == 0xb42d12227164c953ull
              && chessSelfPlayHash(chess::Level::Hard, 30) == 0x30c959441952ba13ull,
          "chess: the engine plays the recorded games at every level");
}

// Counting every leaf of the move tree to a fixed depth is the standard way to
// prove a move generator: one wrong castling, en-passant or pin rule and the
// totals stop matching the published numbers for these positions.
long long perft(const chess::Board& board, int depth)
{
    if (depth == 0)
        return 1;
    long long total = 0;
    for (const chess::Move& m : board.legalMoves()) {
        chess::Board next = board;
        next.apply(m);
        total += perft(next, depth - 1);
    }
    return total;
}

chess::Board fen(const char* text)
{
    chess::Board b;
    if (!b.setFromFen(text))
        check(false, "chess: a test position failed to parse");
    return b;
}

// Finds a move by the squares it runs between, so the checks below read like
// chess rather than like array indices.
bool play(chess::ChessGame& game, const char* from, const char* to,
          chess::PieceType promotion = chess::PieceType::None)
{
    for (const chess::Move& m : game.legalMoves()) {
        if (chess::squareName(m.from) == from && chess::squareName(m.to) == to
            && m.promotion == promotion) {
            game.play(m);
            return true;
        }
    }
    return false;
}

void chessMoveGeneration()
{
    const auto start = std::chrono::steady_clock::now();

    const chess::Board opening;
    check(perft(opening, 1) == 20, "chess: twenty opening moves");
    check(perft(opening, 2) == 400, "chess: 400 positions after one move each");
    check(perft(opening, 3) == 8902, "chess: 8,902 positions at depth three");
    check(perft(opening, 4) == 197281, "chess: 197,281 positions at depth four");

    // A middlegame with both castlings, pins and a capturable en passant.
    const chess::Board tangled =
        fen("r3k2r/p1ppqpb1/bn2pnp1/3PN3/1p2P3/2N2Q1p/PPPBBPPP/R3K2R w KQkq - 0 1");
    check(perft(tangled, 1) == 48, "chess: 48 moves in a tangled middlegame");
    check(perft(tangled, 2) == 2039, "chess: 2,039 at depth two there");
    check(perft(tangled, 3) == 97862, "chess: 97,862 at depth three there");

    // An endgame that turns on en passant and a promotion race.
    const chess::Board race = fen("8/2p5/3p4/KP5r/1R3p1k/8/4P1P1/8 w - - 0 1");
    check(perft(race, 3) == 2812, "chess: 2,812 in the promotion race");
    check(perft(race, 4) == 43238, "chess: 43,238 at depth four there");

    // Promotions under check, with both sides able to queen.
    const chess::Board promotions =
        fen("r3k2r/Pppp1ppp/1b3nbN/nP6/BBP1P3/q4N2/Pp1P2PP/R2Q1RK1 w kq - 0 1");
    check(perft(promotions, 3) == 9467, "chess: 9,467 with promotions available");

    const auto ms = std::chrono::duration_cast<std::chrono::milliseconds>(
        std::chrono::steady_clock::now() - start).count();
    std::printf("      move generation checked in %lld ms\n", (long long)ms);
}

void chessSpecialMoves()
{
    // Castling, both sides, with the rook landing beside the king.
    chess::Board b = fen("r3k2r/8/8/8/8/8/8/R3K2R w KQkq - 0 1");
    int castles = 0;
    for (const chess::Move& m : b.legalMoves())
        if (m.castle)
            ++castles;
    check(castles == 2, "chess: both castlings are offered when nothing is in the way");

    for (const chess::Move& m : b.legalMoves()) {
        if (!m.castle || chess::squareName(m.to) != "g1")
            continue;
        chess::Board after = b;
        after.apply(m);
        check(after.at(7, 6).type == chess::PieceType::King
                  && after.at(7, 5).type == chess::PieceType::Rook
                  && after.at(7, 7).empty(),
              "chess: castling moves the rook as well as the king");
        check(!after.canCastle(chess::Colour::White, true)
                  && !after.canCastle(chess::Colour::White, false),
              "chess: castling gives up both rights");
    }

    // Castling out of, through, or into check is all illegal.
    // Counted by the castles themselves, not by the size of the whole move list:
    // a size comparison still passes when the checked king castles, since the
    // checked list is shorter for other reasons (GHUB-0334).
    int castlesInCheck = 0;
    for (const chess::Move& m : fen("r3k2r/8/8/8/4r3/8/8/R3K2R w KQkq - 0 1").legalMoves())
        if (m.castle)
            ++castlesInCheck;
    check(castlesInCheck == 0, "chess: a checked king may not castle");
    int throughCheck = 0;
    for (const chess::Move& m : fen("r3k2r/8/8/8/5r2/8/8/R3K2R w KQkq - 0 1").legalMoves())
        if (m.castle && chess::squareName(m.to) == "g1")
            ++throughCheck;
    check(throughCheck == 0, "chess: a king may not castle through an attacked square");

    // En passant, taken the move after the double step and not later.
    chess::ChessGame game;
    game.setFromFen("4k3/8/8/8/4p3/8/3P4/4K3 w - - 0 1");
    check(play(game, "d2", "d4"), "chess: a pawn may open with a double step");
    check(chess::squareName(game.board().enPassantTarget()) == "d3",
          "chess: the double step leaves an en passant square");
    check(play(game, "e4", "d3"), "chess: en passant is available the move after");
    check(game.board().at(4, 3).empty() && game.board().at(5, 3).type == chess::PieceType::Pawn,
          "chess: en passant removes the pawn that ran past");

    // Promotion offers all four pieces.
    const chess::Board promoting = fen("4k3/P7/8/8/8/8/8/4K3 w - - 0 1");
    int promotions = 0;
    for (const chess::Move& m : promoting.legalMoves())
        if (m.promotion != chess::PieceType::None)
            ++promotions;
    check(promotions == 4, "chess: a promoting pawn may become any of four pieces");

    chess::ChessGame promotion;
    promotion.setFromFen("4k3/P7/8/8/8/8/8/4K3 w - - 0 1");
    check(play(promotion, "a7", "a8", chess::PieceType::Knight),
          "chess: underpromotion is playable");
    check(promotion.board().at(0, 0).type == chess::PieceType::Knight,
          "chess: the promoted pawn becomes the piece chosen");
}

void chessFenRefusesAPositionTheRulesCannotReach()
{
    // setFromFen checked that the letters FIT the board and nothing about
    // whether they made a position. A board with no black king can never be
    // checkmate, so a game derived from one runs for ever with the engine
    // unable to see the end of it.
    chess::Board board;
    const std::string opening = "rnbqkbnr/pppppppp/8/8/8/8/PPPPPPPP/RNBQKBNR w KQkq - 0 1";
    check(board.setFromFen(opening), "chess: the opening position loads");

    const auto refused = [&board, &opening](const char* fen, const char* what) {
        chess::Board fresh;
        fresh.setFromFen(opening);
        const bool took = fresh.setFromFen(fen);
        check(!took, what);
        // And refusing one leaves the position already loaded alone, which is
        // the rule every restoreState() in this project follows.
        return fresh.fen() == board.fen();
    };

    bool untouched = true;
    untouched &= refused("4k3/8/8/8/8/8/8/8 w - - 0 1", "chess: a position with no white king is refused");
    untouched &= refused("8/8/8/8/8/8/8/4K3 w - - 0 1", "chess: one with no black king is refused");
    untouched &= refused("4k3/8/8/8/8/8/8/3KK3 w - - 0 1",
                         "chess: and one with two white kings is refused");
    // GHUB-0308 (boards-06): the header promises false on anything it cannot
    // parse, so a side that is neither w nor b, and an en passant square on a
    // rank no double step can leave, are refused rather than defaulted.
    untouched &= refused("4k3/8/8/8/8/8/8/4K3 x - - 0 1",
                         "chess: a side to move that is neither w nor b is refused");
    untouched &= refused("4k3/8/8/8/4p3/8/3P4/4K3 w - e4 0 1",
                         "chess: an en passant square on the fourth rank is refused");
    untouched &= refused("4k3/8/8/8/4p3/8/3P4/4K3 w - d3 0 1",
                         "chess: and so is one on the third rank with White to move");
    // Black is in check from the rook up an open e-file while WHITE is to move,
    // so Black must have moved into check on the turn before. No game reaches it.
    untouched &= refused("4k3/8/8/8/8/8/4R3/4K3 w - - 0 1",
                         "chess: a position where the side not to move is in check is refused");
    check(untouched, "chess: and a refused position leaves the board alone");
}

void chessEndings()
{
    check(fen("rnb1kbnr/pppp1ppp/8/4p3/6Pq/5P2/PPPPP2P/RNBQKBNR w KQkq - 0 1").isCheckmate(),
          "chess: checkmate is recognised");
    check(fen("7k/5Q2/6K1/8/8/8/8/8 b - - 0 1").isStalemate(),
          "chess: stalemate is recognised, and is not mate");
    check(!fen("7k/5Q2/6K1/8/8/8/8/8 b - - 0 1").isCheckmate(),
          "chess: a stalemated king is not in check");

    check(fen("4k3/8/8/8/8/8/8/4K3 w - - 0 1").insufficientMaterial(),
          "chess: bare kings cannot mate");
    check(fen("4k3/8/8/8/8/8/8/4KB2 w - - 0 1").insufficientMaterial(),
          "chess: king and bishop cannot mate");
    check(fen("4k3/8/8/8/8/8/8/4KN2 w - - 0 1").insufficientMaterial(),
          "chess: king and knight cannot mate");
    check(!fen("4k3/8/8/8/8/8/8/4KR2 w - - 0 1").insufficientMaterial(),
          "chess: king and rook can mate");
    check(!fen("4k1n1/8/8/8/8/8/8/4KN2 w - - 0 1").insufficientMaterial(),
          "chess: two knights are not an automatic draw");

    // Threefold repetition: shuffle the knights back to where they started.
    chess::ChessGame game;
    const char* shuffle[8][2] = { { "g1", "f3" }, { "g8", "f6" }, { "f3", "g1" }, { "f6", "g8" },
                                 { "g1", "f3" }, { "g8", "f6" }, { "f3", "g1" }, { "f6", "g8" } };
    bool played = true;
    for (const auto& step : shuffle)
        played = played && play(game, step[0], step[1]);
    check(played, "chess: the knights can shuffle back and forth");
    check(game.repetitionCount() == 3, "chess: the opening position has now occurred three times");

    // GHUB-0308 (boards-07): a double step beside a pinned pawn offers no
    // capture, so it is the same position as the one the king shuffle comes
    // back to (FIDE 9.2), and the third time it stands is a threefold.
    {
        chess::ChessGame pinned;
        pinned.setFromFen("8/8/8/8/R3p2k/8/3P4/4K3 w - - 0 1");
        const char* steps[9][2] = { { "d2", "d4" }, { "h4", "h5" }, { "e1", "e2" },
                                    { "h5", "h4" }, { "e2", "e1" }, { "h4", "h5" },
                                    { "e1", "e2" }, { "h5", "h4" }, { "e2", "e1" } };
        bool ok = true;
        for (const auto& step : steps)
            ok = ok && play(pinned, step[0], step[1]);
        check(ok, "chess: the kings shuffle round a pinned pawn");
        check(pinned.repetitionCount() == 3,
              "chess: an en passant the pin forbids does not split a threefold");
    }
    check(game.result() == chess::Result::Draw
              && game.drawReason() == chess::DrawReason::Repetition,
          "chess: threefold repetition is a draw");

    chess::ChessGame fifty;
    // The rook stands on d2, not e2. On e2 it gives check up an open e-file to
    // the king on e8 with WHITE to move -- which means Black had just moved
    // into check, so the position is one the rules cannot reach. setFromFen
    // refuses that now (GHUB-0159) and used to accept it.
    fifty.setFromFen("4k3/8/8/8/8/8/3R4/4K3 w - - 100 60");
    check(fifty.result() == chess::Result::Draw
              && fifty.drawReason() == chess::DrawReason::FiftyMove,
          "chess: a hundred quiet plies is a draw");

    chess::ChessGame mate;
    mate.setFromFen("rnb1kbnr/pppp1ppp/8/4p3/6Pq/5P2/PPPPP2P/RNBQKBNR w KQkq - 0 1");
    check(mate.result() == chess::Result::BlackWins, "chess: the mated side loses");

    // Undo has to put the position back exactly, rights and clocks included.
    chess::ChessGame undone;
    const std::string before = undone.board().fen();
    check(play(undone, "e2", "e4"), "chess: e4 is legal");
    check(undone.undo() && undone.board().fen() == before,
          "chess: undo restores the position exactly");
}

void chessEngine()
{
    const SeedPin pin(1); // GHUB-0341, tests-05: a FAIL here replays
    const auto start = std::chrono::steady_clock::now();

    // A back-rank mate in one: anything but Re8 is a wasted move.
    chess::Move found;
    int score = 0;
    check(chess::searchBestMove(fen("6k1/5ppp/8/8/8/8/8/4R1K1 w - - 0 1"), 2, found, &score),
          "chess: the engine returns a move");
    check(chess::squareName(found.from) == "e1" && chess::squareName(found.to) == "e8",
          "chess: the engine finds mate in one");

    // It must also see the mate coming and stop it.
    check(chess::searchBestMove(fen("6k1/5ppp/8/8/8/8/6PP/4R1K1 b - - 0 1"), 3, found, &score),
          "chess: the engine answers as Black");
    // Whatever it plays, White must have no mate in one afterwards. (The old
    // check tested the destination against h6, which is a good defence, so Kh8,
    // which loses to Re8#, passed it; GHUB-0333.)
    {
        chess::Board afterReply = fen("6k1/5ppp/8/8/8/8/6PP/4R1K1 b - - 0 1");
        afterReply.apply(found);
        bool mateInOne = false;
        for (const chess::Move& w : afterReply.legalMoves()) {
            chess::Board next = afterReply;
            next.apply(w);
            if (next.isCheckmate())
                mateInOne = true;
        }
        check(!mateInOne, "chess: the engine does not walk into mate on the back rank");
    }

    // And it should take a free queen.
    check(chess::searchBestMove(fen("4k3/8/8/3q4/4B3/8/8/4K3 w - - 0 1"), 2, found, &score),
          "chess: the engine returns a capture");
    check(chess::squareName(found.from) == "e4" && chess::squareName(found.to) == "d5",
          "chess: the engine takes an undefended queen");

    // Against random play it should win, not merely survive.
    std::mt19937 rng { 20260810 };
    int wins = 0;
    constexpr int kGames = 4;
    for (int game = 0; game < kGames; ++game) {
        chess::ChessGame g;
        const chess::Colour engine = (game % 2 == 0) ? chess::Colour::White : chess::Colour::Black;
        while (!g.isOver() && g.history().size() < 250) {
            const std::vector<chess::Move> moves = g.legalMoves();
            if (g.toMove() == engine) {
                chess::Move m;
                chess::searchBestMove(g.board(), 3, m);
                g.play(m);
            } else {
                std::uniform_int_distribution<std::size_t> pick(0, moves.size() - 1);
                g.play(moves[pick(rng)]);
            }
        }
        const chess::Result want =
            engine == chess::Colour::White ? chess::Result::WhiteWins : chess::Result::BlackWins;
        if (g.result() == want)
            ++wins;
        else if (g.result() != chess::Result::Draw)
            check(false, "chess: the engine lost to random play");
    }

    const auto ms = std::chrono::duration_cast<std::chrono::milliseconds>(
        std::chrono::steady_clock::now() - start).count();
    std::printf("      engine won %d of %d against random play in %lld ms\n", wins, kGames,
                (long long)ms);
    check(wins >= kGames - 1, "chess: the engine beats random play");
}

// GHUB-0443: a hint's reason has to be true of the board. Each row is a
// position, a move in it, and the first reason that holds -- with a near miss
// beside it where a looser rule would have claimed the same thing.
void chessHintReasonsAreTrue()
{
    using W = chess::HintWhy;
    using P = chess::PieceType;
    const struct {
        const char* fen;
        const char* from;
        const char* to;
        W why;
        P piece;
        const char* at; // empty when the reason names no square
        const char* what;
    } rows[] = {
        { "6k1/5ppp/8/8/8/8/8/4R1K1 w - - 0 1", "e1", "e8", W::Mate, P::None, "", "checkmate" },
        { "4k3/8/8/8/8/8/4r3/4K3 w - - 0 1", "e1", "e2", W::EndsCheck, P::None, "", "a move out of check" },
        { "7k/P7/8/8/8/8/8/K7 w - - 0 1", "a7", "a8", W::Promotes, P::Queen, "", "a pawn becoming a queen" },
        { "4k3/8/8/3q4/4B3/8/8/4K3 w - - 0 1", "e4", "d5", W::WinsFree, P::Queen, "",
          "taking a queen nothing defends" },
        { "4k3/8/4p3/3q4/4B3/8/8/4K3 w - - 0 1", "e4", "d5", W::WinsBigger, P::Queen, "",
          "taking a defended queen with a bishop" },
        { "4k3/8/4p3/3n4/4B3/8/8/4K3 w - - 0 1", "e4", "d5", W::EvenSwap, P::Knight, "",
          "a knight for a bishop is an even swap, not a win" },
        { "4k3/8/8/8/8/2p5/8/N3K3 w - - 0 1", "a1", "b3", W::MoreSquares, P::Knight, "",
          "a knight leaving the corner" },
        { "4k3/8/8/1p6/N7/8/8/4K3 w - - 0 1", "a4", "c3", W::MovesToSafety, P::Knight, "a4",
          "a knight stepping away from a pawn" },
        { "4k3/8/8/8/8/8/8/R3K3 w - - 0 1", "e1", "f2", W::Searched, P::None, "",
          "a king move no rule speaks for" },
        { "4k3/8/8/8/4r3/8/8/1B2K1N1 w - - 0 1", "g1", "e2", W::EndsCheck, P::None, "",
          "blocking a check" },
        { "r3k3/8/8/1N6/8/8/8/4K3 w - - 0 1", "b5", "c7", W::ChecksAndHits, P::Rook, "a8",
          "a knight fork of king and rook" },
        { "4k3/8/8/8/8/8/8/R3K3 w - - 0 1", "a1", "a8", W::GivesCheck, P::None, "", "a plain check" },
        { "r5k1/5ppp/8/8/8/4K3/8/7B w - - 0 1", "h1", "g2", W::MoreSquares, P::Bishop, "",
          "a bishop that already hit the rook claims no new threat" },
        { "r5k1/5ppp/8/8/8/4K3/8/5B2 w - - 0 1", "f1", "g2", W::Hits, P::Rook, "a8",
          "a bishop newly attacking a rook" },
        { "4k3/8/8/8/8/8/PP6/4K2R w K - 0 1", "e1", "g1", W::Castles, P::None, "", "castling" },
        { "4k3/8/8/P7/8/8/8/4K3 w - - 0 1", "a5", "a6", W::ClearRun, P::None, "", "a pawn with a clear run" },
        { "rnbqkbnr/pppppppp/8/8/8/8/PPPPPPPP/RNBQKBNR w KQkq - 0 1", "e2", "e4", W::TakesCentre, P::Pawn, "",
          "a pawn to the middle" },
        { "rnbqkbnr/pppppppp/8/8/8/8/PPPPPPPP/RNBQKBNR w KQkq - 0 1", "e2", "e3", W::OpensLine, P::Bishop, "f1",
          "a pawn that lets the bishop out" },
        { "rnbqkbnr/pppppppp/8/8/8/8/PPPPPPPP/RNBQKBNR w KQkq - 0 1", "a2", "a3", W::Searched, P::None, "",
          "a pawn that opens nothing says so" },
    };
    for (const auto& row : rows) {
        const chess::Board b = fen(row.fen);
        bool found = false;
        chess::HintReason got;
        for (const chess::Move& m : b.legalMoves()) {
            if (chess::squareName(m.from) == row.from && chess::squareName(m.to) == row.to) {
                got = chess::reasonFor(b, m);
                found = true;
                break; // a promotion's first choice is the queen
            }
        }
        const bool right = found && got.why == row.why && (row.piece == P::None || got.piece == row.piece)
            && (*row.at == '\0' || chess::squareName(got.at) == row.at);
        if (!right)
            std::printf("      %s%s: reason %d, piece %d, square %s\n", row.from, row.to, int(got.why),
                        int(got.piece), chess::squareName(got.at).c_str());
        check(right, (std::string("chess hint: ") + row.what).c_str());
    }

    // Guarding: the knight on e4 is attacked by a rook and
    // has no guard until the pawn steps up.
    const chess::Board guarded = fen("4r1k1/8/8/8/4N3/8/3P4/1K6 w - - 0 1");
    for (const chess::Move& m : guarded.legalMoves()) {
        if (chess::squareName(m.from) == "d2" && chess::squareName(m.to) == "d3") {
            const chess::HintReason got = chess::reasonFor(guarded, m);
            check(got.why == W::GuardsPiece && got.piece == P::Knight && chess::squareName(got.at) == "e4",
                  "chess hint: a pawn that guards a threatened knight");
        }
    }
    check(chess::exchangeGain(guarded, { 4, 4 }, chess::Colour::Black) == 3,
          "chess hint: an unguarded knight is three pawns to the rook that takes it");

    // Every move of a few games: a claim a player could check at a glance is
    // checked here by other means than the rule that made it.
    std::mt19937 rng { 443 };
    int lies = 0;
    int asked = 0;
    for (int game = 0; game < 12; ++game) {
        chess::ChessGame g;
        while (!g.isOver() && g.history().size() < 80) {
            const std::vector<chess::Move> moves = g.legalMoves();
            for (const chess::Move& m : moves) {
                const chess::HintReason r = chess::reasonFor(g.board(), m);
                chess::Board next = g.board();
                next.apply(m);
                const bool mate = next.inCheck() && next.legalMoves().empty();
                bool takenBack = false;
                for (const chess::Move& reply : next.legalMoves())
                    takenBack = takenBack || reply.to == m.to;
                const bool took = !g.board().at(m.to).empty() || m.enPassant;
                ++asked;
                if (r.why == W::None || (r.why == W::Mate) != mate || (r.why == W::WinsFree && (!took || takenBack))
                    || (r.why == W::GivesCheck && !next.inCheck())
                    || (r.why == W::EndsCheck) != (g.board().inCheck() && !mate)
                    || (r.why == W::EvenSwap && !took) || (r.why == W::MoreSquares && r.count <= r.before))
                    ++lies;
            }
            g.play(moves[std::size_t(rng() % moves.size())]);
        }
    }
    check(asked > 5000 && lies == 0, "chess hint: no reason in a dozen games is false of its board");
}

// GHUB-0444: the taken pieces and the move list come from the game's history.
void chessKeepsWhatWasTaken()
{
    using P = chess::PieceType;
    chess::ChessGame g;
    g.setFromFen("4k3/1P6/8/4pP2/8/8/3q4/R3K2R w KQ e6 0 1");
    check(g.taken().empty(), "chess taken: nothing at the start");
    check(play(g, "e1", "d2") && g.taken().size() == 1 && g.taken()[0].type == P::Queen
              && g.taken()[0].colour == chess::Colour::Black && g.notationAt(0) == "Ke1xd2",
          "chess taken: a queen taken is listed as Black's");
    g.undo();
    check(g.taken().empty(), "chess taken: Undo gives it back");

    chess::ChessGame passing;
    passing.setFromFen("4k3/8/8/4pP2/8/8/8/4K3 w - e6 0 1");
    check(play(passing, "f5", "e6") && passing.taken().size() == 1 && passing.taken()[0].type == P::Pawn
              && passing.notationAt(0) == "f5xe6",
          "chess taken: a pawn taken in passing counts");

    chess::ChessGame promoted;
    promoted.setFromFen("r3k3/1P6/8/8/8/8/8/4K3 w - - 0 1");
    check(play(promoted, "b7", "b8", P::Queen) && promoted.taken().empty() && promoted.notationAt(0) == "b7-b8=Q+",
          "chess taken: a promotion takes nothing, and the list marks its check");
    check(play(promoted, "a8", "b8") && promoted.taken().size() == 1 && promoted.taken()[0].type == P::Queen
              && promoted.taken()[0].colour == chess::Colour::White,
          "chess taken: a promoted pawn falls as the queen it was");

    chess::ChessGame castled;
    castled.setFromFen("4k3/8/8/8/8/8/8/4K2R w K - 0 1");
    check(play(castled, "e1", "g1") && castled.taken().empty() && castled.notationAt(0) == "O-O",
          "chess taken: castling takes nothing");

    chess::ChessGame mated;
    mated.setFromFen("6k1/5ppp/8/8/8/8/8/4R1K1 w - - 0 1");
    check(play(mated, "e1", "e8") && mated.notationAt(0) == "Re1-e8#", "chess moves: checkmate is marked");

    // Over a random game, what is missing from the board is what was taken,
    // but for pawns that became something else.
    std::mt19937 rng { 444 };
    bool adds = true;
    for (int game = 0; game < 10; ++game) {
        chess::ChessGame r;
        while (!r.isOver() && r.history().size() < 200) {
            const std::vector<chess::Move> moves = r.legalMoves();
            r.play(moves[std::size_t(rng() % moves.size())]);
            adds = adds
                && int(r.taken().size()) + r.board().pieceCount(chess::Colour::White)
                        + r.board().pieceCount(chess::Colour::Black)
                    == 32;
        }
    }
    check(adds, "chess taken: taken and standing always make thirty-two");
}

// How often `level` plays `wanted` in `fen`, out of `seeds` tries.
int chessFinds(const char* fen, const char* wanted, chess::Level level, int seeds)
{
    chess::Board b;
    if (!b.setFromFen(fen))
        return -1;
    int found = 0;
    for (int seed = 0; seed < seeds; ++seed) {
        chess::Move m;
        if (chess::chooseMove(b, level, m, 900u + unsigned(seed)) && b.notation(m) == wanted)
            ++found;
    }
    return found;
}

struct ChessScore {
    int strong = 0; // half-points
    int weak = 0;
};

// Two levels play `games` against each other, changing sides. A game not over
// after `plies` goes to whoever is a clear piece ahead.
ChessScore chessMatch(chess::Level strong, chess::Level weak, int games, int plies)
{
    ChessScore score;
    for (int n = 0; n < games; ++n) {
        const chess::Colour strongSide = n % 2 == 0 ? chess::Colour::White : chess::Colour::Black;
        chess::ChessGame game;
        for (int ply = 0; ply < plies && !game.isOver(); ++ply) {
            chess::Move m;
            const chess::Level level = game.toMove() == strongSide ? strong : weak;
            if (!chess::chooseMove(game.board(), level, m, 7000u + unsigned(n * 1000 + ply)))
                break;
            game.play(m);
        }
        const chess::Board& b = game.board();
        int lead = b.material(strongSide) - b.material(chess::other(strongSide));
        if (game.isOver())
            lead = b.isCheckmate() ? (b.toMove() == strongSide ? -100 : 100) : 0;
        score.strong += lead >= 3 ? 2 : (lead > -3 ? 1 : 0);
        score.weak += lead <= -3 ? 2 : (lead < 3 ? 1 : 0);
    }
    return score;
}

// GHUB-0445: Easy and Medium go wrong the way people do. They take what is
// there to be taken and see a mate in one, but look less far ahead and miss an
// attack from across the board.
void chessLevelsSlipAsPeopleDo()
{
    constexpr int kSeeds = 60;
    constexpr chess::Level kLevels[] = { chess::Level::Easy, chess::Level::Medium, chess::Level::Hard };

    struct Known {
        const char* what;
        const char* fen;
        const char* move;
    };
    // What nobody misses.
    constexpr Known kPlain[] = {
        { "a queen left for a pawn", "4k3/pp3ppp/8/3q4/4P3/8/PP3PPP/4K3 w - - 0 1", "e4xd5" },
        { "a rook nothing defends", "6k1/pp3ppp/8/8/3r4/8/PP1Q1PPP/6K1 w - - 0 1", "Qd2xd4" },
        { "a knight nothing defends", "6k1/pp3ppp/8/4n3/8/8/PP3PPP/4R1K1 w - - 0 1", "Re1xe5" },
        { "a mate in one", "6k1/5ppp/8/8/8/8/5PPP/4R1K1 w - - 0 1", "Re1-e8" },
    };
    for (const Known& k : kPlain) {
        bool all = true;
        for (const chess::Level level : kLevels)
            all = all && chessFinds(k.fen, k.move, level, level == chess::Level::Hard ? 2 : kSeeds) > 0
                && chessFinds(k.fen, k.move, level, level == chess::Level::Hard ? 2 : kSeeds)
                    == (level == chess::Level::Hard ? 2 : kSeeds);
        check(all, QStringLiteral("chess levels: every level always sees %1").arg(QLatin1String(k.what)).toUtf8().constData());
    }

    // What takes looking ahead: the nearer the deeper level's reach, the more
    // often it is found.
    constexpr Known kDeep[] = {
        { "a pawn fork a move ahead", "6k1/5ppp/8/2n1b3/8/8/3P1PPP/3R2K1 w - - 0 1", "d2-d4" },
        { "a quiet mate in two", "kbK5/pp6/1P6/8/8/8/8/R7 w - - 0 1", "Ra1-a6" },
    };
    int found[3] = { 0, 0, 0 };
    for (const Known& k : kDeep) {
        const int easy = chessFinds(k.fen, k.move, chess::Level::Easy, kSeeds);
        const int medium = chessFinds(k.fen, k.move, chess::Level::Medium, kSeeds);
        const int hard = chessFinds(k.fen, k.move, chess::Level::Hard, 2) * kSeeds / 2;
        std::printf("      chess levels, %s: found %d, %d and %d times in %d\n", k.what, easy, medium, hard, kSeeds);
        found[0] += easy;
        found[1] += medium;
        found[2] += hard;
        check(easy * 4 < medium * 3 && medium <= hard && hard == kSeeds,
              QStringLiteral("chess levels: %1 is missed most by Easy and never by Hard")
                  .arg(QLatin1String(k.what)).toUtf8().constData());
    }
    check(found[0] > 0 && found[1] < found[2], "chess levels: Easy finds some of them, and Medium misses some");

    // A bishop in the far corner attacks a knight nothing defends.
    int dropped[3] = { 0, 0, 0 };
    chess::Board threatened;
    check(threatened.setFromFen("6k1/1b3pp1/7p/8/4N3/8/5PPP/3R2K1 w - - 0 1"), "chess levels: the threat is set up");
    for (int i = 0; i < 3; ++i) {
        const int tries = kLevels[i] == chess::Level::Hard ? 2 : kSeeds * 2;
        for (int seed = 0; seed < tries; ++seed) {
            chess::Move m;
            chess::chooseMove(threatened, kLevels[i], m, unsigned(seed));
            chess::Board next = threatened;
            next.apply(m);
            dropped[i] += int(chess::exchangeGain(next, { 4, 4 }, chess::Colour::Black) > 0);
        }
    }
    std::printf("      chess levels: a far-off threat missed %d and %d times in %d\n", dropped[0], dropped[1], kSeeds * 2);
    check(dropped[0] > dropped[1] && dropped[1] > 0 && dropped[2] == 0,
          "chess levels: Easy often misses a far-off threat, Medium now and then, Hard never");
    check(dropped[0] < kSeeds, "chess levels: and Easy sees it more often than not");

    // Over positions from real games: how often a level leaves a piece to be
    // taken for nothing, when a move that loses nothing was there.
    int left[3] = { 0, 0, 0 };
    int byPawn = 0;
    int asked = 0;
    bool legal = true;
    for (unsigned g = 0; g < 6; ++g) {
        chess::ChessGame game;
        for (int ply = 0; ply < 60 && !game.isOver(); ++ply) {
            const chess::Board& b = game.board();
            const std::vector<chess::Move> moves = b.legalMoves();
            // In pawns, less what the move itself takes.
            const auto lost = [&b](const chess::Move& m) {
                const chess::Colour foe = chess::other(b.toMove());
                chess::Board next = b;
                next.apply(m);
                int most = 0;
                for (int s = 0; s < 64; ++s)
                    most = std::max(most, chess::exchangeGain(next, { s / 8, s % 8 }, next.toMove()));
                return next.isCheckmate() ? 0 : most - (b.material(foe) - next.material(foe));
            };
            chess::Move good;
            chess::searchBestMove(b, 2, good);
            if (ply >= 6 && ply % 4 == 0 && !b.inCheck() && lost(good) <= 0) {
                ++asked;
                for (int i = 0; i < 2; ++i) {
                    for (unsigned seed = 0; seed < 3; ++seed) {
                        chess::Move m;
                        const bool any = chess::chooseMove(b, kLevels[i], m, g * 1000 + unsigned(ply) * 10 + seed);
                        legal = legal && any && std::find(moves.begin(), moves.end(), m) != moves.end();
                        if (lost(m) < 2)
                            continue;
                        ++left[i];
                        chess::Board next = b;
                        next.apply(m);
                        const std::vector<chess::Move> takes = next.legalCaptures();
                        byPawn += int(std::any_of(takes.begin(), takes.end(), [&next, &m](const chess::Move& t) {
                            return t.to == m.to && next.at(t.from).type == chess::PieceType::Pawn
                                && next.at(t.to).type != chess::PieceType::Pawn;
                        }));
                    }
                }
            }
            // The game goes on by a move the levels have no part in.
            game.play(ply < 6 ? moves[std::size_t((g * 7 + unsigned(ply) * 5) % moves.size())] : good);
        }
    }
    std::printf("      chess levels: a piece left to be taken %d times by Easy, %d by Medium, in %d; %d to a pawn\n",
                left[0], left[1], asked * 3, byPawn);
    check(asked > 30 && legal, "chess levels: every move played was a legal one");
    check(left[0] * 5 < asked * 3, "chess levels: even Easy mostly keeps its pieces");

    const ChessScore low = chessMatch(chess::Level::Medium, chess::Level::Easy, 8, 80);
    const ChessScore high = chessMatch(chess::Level::Hard, chess::Level::Medium, 2, 80);
    std::printf("      chess levels: Medium %d, Easy %d; Hard %d, Medium %d, in half-points\n", low.strong, low.weak,
                high.strong, high.weak);
    check(low.strong > low.weak, "chess levels: Medium beats Easy over a match");
    check(high.strong > high.weak, "chess levels: Hard beats Medium over a match");
}

DraughtsBoard draughtsPosition(std::initializer_list<std::pair<Square, Piece>> pieces)
{
    std::vector<Piece> cells(kBoardCells, Piece::Empty);
    for (const auto& [at, piece] : pieces)
        cells[std::size_t(at.row * kBoardSize + at.col)] = piece;
    DraughtsBoard b;
    check(b.restore(cells), "draughts hint: a test position loads");
    return b;
}

DraughtsReason draughtsReason(const DraughtsBoard& b, Square from, Square to)
{
    for (const DraughtsMove& m : b.legalMoves(Side::Red))
        if (m.from == from && m.destination() == to)
            return reasonFor(b, Side::Red, m);
    return {};
}

void draughtsHintReasonsAreTrue()
{
    using W = DraughtsWhy;
    constexpr Piece R = Piece::RedMan;
    constexpr Piece W1 = Piece::WhiteMan;
    // Taking one of two ways, with a white man placed to take back or not.
    const DraughtsBoard twoWays = draughtsPosition(
        { { { 5, 2 }, R }, { { 5, 6 }, R }, { { 6, 7 }, R }, { { 4, 3 }, W1 }, { { 4, 5 }, W1 }, { { 0, 1 }, W1 } });
    const DraughtsReason safeTake = draughtsReason(twoWays, { 5, 2 }, { 3, 4 });
    check(safeTake.why == W::TakesSafe && safeTake.taken == 1, "draughts hint: a capture nothing answers");
    const DraughtsBoard onlyTake = draughtsPosition({ { { 5, 2 }, R }, { { 4, 3 }, W1 }, { { 0, 1 }, W1 } });
    const DraughtsReason only = draughtsReason(onlyTake, { 5, 2 }, { 3, 4 });
    check(only.why == W::OnlyMove && only.taken == 1, "draughts hint: the one legal capture");
    check(draughtsReason(draughtsPosition({ { { 1, 2 }, R }, { { 7, 0 }, R }, { { 2, 7 }, W1 } }), { 1, 2 }, { 0, 1 })
                  .why
              == W::Crowns,
          "draughts hint: a man reaching the far side");
    check(draughtsReason(draughtsPosition({ { { 5, 2 }, R }, { { 4, 3 }, W1 } }), { 5, 2 }, { 3, 4 }).why == W::Wins,
          "draughts hint: taking the last piece wins");
    // White on 2,5 keeps Red from taking first. The white man on 3,4 can take the red man on 4,3 until 5,2 is filled.
    const DraughtsBoard threatened
        = draughtsPosition({ { { 4, 3 }, R }, { { 6, 1 }, R }, { { 3, 4 }, W1 }, { { 2, 5 }, W1 } });
    check(draughtsReason(threatened, { 6, 1 }, { 5, 2 }).why == W::Rescues,
          "draughts hint: a man that closes the gap behind a threatened one");
    check(draughtsReason(threatened, { 6, 1 }, { 5, 0 }).why != W::Rescues,
          "draughts hint: one that leaves it threatened makes no such claim");
    const DraughtsBoard open = draughtsPosition({ { { 6, 1 }, R }, { { 7, 6 }, R }, { { 1, 6 }, W1 } });
    check(draughtsReason(open, { 6, 1 }, { 5, 2 }).why == W::Safe, "draughts hint: a step nothing can take");
    // White takes the offered man and lands where the red man on 6,3 takes it.
    const DraughtsBoard swap
        = draughtsPosition({ { { 5, 2 }, R }, { { 6, 3 }, R }, { { 7, 2 }, R }, { { 3, 2 }, W1 }, { { 0, 7 }, W1 } });
    check(draughtsReason(swap, { 5, 2 }, { 4, 3 }).why == W::EvenSwap, "draughts hint: a man offered one for one");

    // Over whole games, against a count made a second way.
    std::mt19937 rng { 443 };
    int lies = 0;
    int asked = 0;
    for (int game = 0; game < 30; ++game) {
        DraughtsBoard b;
        Side side = Side::Red;
        for (int ply = 0; ply < 120 && !b.drawn() && b.hasAnyMove(side); ++ply) {
            const std::vector<DraughtsMove> moves = b.legalMoves(side);
            for (const DraughtsMove& m : moves) {
                const DraughtsReason r = reasonFor(b, side, m);
                DraughtsBoard next = b;
                next.apply(m);
                const std::vector<DraughtsMove> replies = next.legalMoves(other(side));
                const bool canTake = !replies.empty() && replies.front().isCapture();
                ++asked;
                if (r.why == W::None || (r.why == W::Wins) != replies.empty()
                    || ((r.why == W::TakesSafe || r.why == W::Safe || r.why == W::Rescues) && canTake)
                    || ((r.why == W::Shot || r.why == W::EvenSwap) && !canTake)
                    || (r.why == W::OnlyMove && moves.size() != 1) || r.taken != int(m.captured.size()))
                    ++lies;
            }
            b.apply(moves[std::size_t(rng() % moves.size())]);
            side = other(side);
        }
    }
    check(asked > 5000 && lies == 0, "draughts hint: no reason in thirty games is false of its board");
}

// GHUB-0444: the record behind the move list and the taken pieces.
void draughtsRecordFollowsTheGame()
{
    check(draughtsSquareNumber({ 7, 6 }) == 1 && draughtsSquareNumber({ 7, 0 }) == 4
              && draughtsSquareNumber({ 6, 7 }) == 5 && draughtsSquareNumber({ 0, 1 }) == 32,
          "draughts moves: squares are numbered 1 to 32 from Red's side");
    check(draughtsNotation({ { 5, 2 }, { { 4, 3 } }, {} }) == "11-15"
              && draughtsNotation({ { 5, 2 }, { { 3, 4 }, { 1, 2 } }, { { 4, 3 }, { 2, 3 } } }) == "11x27",
          "draughts moves: a step is written with a dash, a run of jumps with a cross");

    std::mt19937 rng { 444 };
    bool counts = true;
    bool follows = true;
    bool undoes = true;
    int kingsLost = 0;
    int longest = 0;
    for (int game = 0; game < 40; ++game) {
        DraughtsBoard b;
        DraughtsRecord record;
        Side side = Side::Red;
        while (!b.drawn() && b.hasAnyMove(side)) {
            const std::vector<DraughtsMove> moves = b.legalMoves(side);
            const DraughtsMove m = moves[std::size_t(rng() % moves.size())];
            const DraughtsBoard was = b;
            b.apply(m);
            record.add(m);
            side = other(side);
            longest = std::max(longest, int(m.captured.size()));
            for (const Side s : { Side::Red, Side::White }) {
                const DraughtsRecord::Taken lost = record.lostBy(s);
                counts = counts && lost.men + lost.kings + b.count(s) == 12;
            }
            follows = follows && record.leadsTo(b, side) && !record.leadsTo(was, side);
            DraughtsRecord back = record;
            back.truncate(record.moves().size() - 1);
            undoes = undoes && back.leadsTo(was, other(side));
        }
        kingsLost += record.lostBy(Side::Red).kings + record.lostBy(Side::White).kings;
    }
    check(counts, "draughts taken: taken and standing always make twelve a side");
    check(kingsLost > 0 && longest > 1, "draughts taken: kings and runs of jumps came up");
    check(follows, "draughts moves: the record always leads to the board it was kept beside");
    check(undoes, "draughts moves: dropping the last move leads to the board before it");

    // A save from before the record: the count is right, the kings unknown.
    const DraughtsBoard late = threeKingsEach();
    DraughtsRecord resumed;
    resumed.startFrom(late, Side::White);
    check(!resumed.fromTheOpening() && resumed.lostBy(Side::Red).men == 9 && resumed.leadsTo(late, Side::White),
          "draughts taken: a position with no moves behind it still counts what is missing");
    check(DraughtsRecord {}.fromTheOpening(), "draughts moves: a new game's record is whole");
    DraughtsRecord wrong;
    wrong.add({ { 5, 0 }, { { 3, 0 } }, {} });
    check(!wrong.leadsTo(DraughtsBoard {}, Side::White), "draughts moves: a move the rules forbid is not believed");
}

void reversiHintReasonsAreTrue()
{
    using W = ReversiWhy;
    std::mt19937 rng { 443 };
    std::array<int, 10> seen {};
    int lies = 0;
    for (int game = 0; game < 60; ++game) {
        Board b;
        Player p = Player::Black;
        while (!b.gameOver()) {
            const std::vector<Move> moves = b.legalMoves(p);
            if (moves.empty()) {
                p = opponent(p);
                continue;
            }
            const auto corners = [](const std::vector<Move>& of) {
                return std::count_if(of.begin(), of.end(), [](Move m) {
                    return (m.row == 0 || m.row == kSize - 1) && (m.col == 0 || m.col == kSize - 1);
                });
            };
            for (const Move m : moves) {
                const ReversiReason r = reasonFor(b, p, m);
                ++seen[std::size_t(r.why)];
                Board next = b;
                const int turned = next.play(p, m);
                const std::vector<Move> now = b.legalMoves(opponent(p));
                const std::vector<Move> then = next.legalMoves(opponent(p));
                bool lie = false;
                switch (r.why) {
                case W::None: lie = true; break;
                case W::Corner: lie = corners({ m }) != 1; break;
                case W::Wins: lie = !next.gameOver() || next.count(p) <= next.count(opponent(p)); break;
                case W::OnlyMove: lie = moves.size() != 1; break;
                case W::GoAgain: lie = !then.empty() || next.legalMoves(p).empty(); break;
                case W::DeniesCorner: lie = corners(now) == 0 || corners(then) != 0; break;
                case W::FewReplies:
                    lie = r.count != int(then.size()) || r.before != int(now.size()) || r.count >= r.before;
                    break;
                case W::Edge:
                    lie = corners(then) != 0
                        || !(m.row == 0 || m.row == kSize - 1 || m.col == 0 || m.col == kSize - 1);
                    break;
                case W::MostDiscs:
                    lie = r.count != turned;
                    for (const Move other : moves)
                        lie = lie || (!(other == m) && b.flipCount(p, other) >= turned);
                    break;
                case W::Searched: break;
                }
                lies += lie ? 1 : 0;
            }
            b.play(p, moves[std::size_t(rng() % moves.size())]);
            p = opponent(p);
        }
    }
    check(lies == 0, "reversi hint: no reason in sixty games is false of its board");
    check(std::count(seen.begin() + 1, seen.end(), 0) == 0,
          "reversi hint: and every kind of reason came up somewhere in them");
    check(reasonFor(Board {}, Player::Black, { 0, 0 }).why == W::None, "reversi hint: an illegal move gets no reason");
}

// ---------------------------------------------------------------------------
// Sudoku
// ---------------------------------------------------------------------------

// A generated puzzle is only worth playing if it has exactly one solution —
// otherwise it cannot be reasoned out, only guessed at.
void sudokuGeneration()
{
    const struct { const char* name; SudokuGrid::Level level; } kLevels[] = {
        { "easy", SudokuGrid::Level::Easy },
        { "medium", SudokuGrid::Level::Medium },
        { "hard", SudokuGrid::Level::Hard },
    };

    for (const auto& entry : kLevels) {
        SudokuGrid grid;
        grid.generate(entry.level);

        int clues = 0;
        std::array<int, SudokuGrid::kCells> puzzle {};
        bool cluesMatchSolution = true;
        for (int r = 0; r < SudokuGrid::kSize; ++r) {
            for (int c = 0; c < SudokuGrid::kSize; ++c) {
                const int g = grid.given(r, c);
                puzzle[std::size_t(SudokuGrid::index(r, c))] = g;
                if (g != 0) {
                    ++clues;
                    if (g != grid.solution(r, c))
                        cluesMatchSolution = false;
                }
            }
        }

        std::printf("      %s: %d clues\n", entry.name, clues);
        if (!cluesMatchSolution) {
            check(false, "sudoku: a clue disagreed with the solution");
            return;
        }
        if (SudokuGrid::countSolutions(puzzle, 3) != 1) {
            check(false, "sudoku: a generated puzzle did not have a unique solution");
            return;
        }
    }
    check(true, "sudoku: every difficulty generates a puzzle with one solution");

    // The solution grid itself must be a valid, complete Sudoku.
    SudokuGrid grid;
    grid.generate(SudokuGrid::Level::Medium);
    bool valid = true;
    for (int i = 0; i < SudokuGrid::kSize && valid; ++i) {
        int rowSeen = 0;
        int colSeen = 0;
        for (int j = 0; j < SudokuGrid::kSize; ++j) {
            rowSeen |= 1 << grid.solution(i, j);
            colSeen |= 1 << grid.solution(j, i);
        }
        // Bits 1..9 all set, and nothing in bit 0 (an empty cell).
        if (rowSeen != 0b1111111110 || colSeen != 0b1111111110)
            valid = false;
    }
    check(valid, "sudoku: the solution has every digit once per row and column");

    // Clues are locked; player entries are not.
    int lockedRow = -1;
    int lockedCol = -1;
    for (int r = 0; r < SudokuGrid::kSize && lockedRow < 0; ++r)
        for (int c = 0; c < SudokuGrid::kSize && lockedRow < 0; ++c)
            if (grid.isClue(r, c)) {
                lockedRow = r;
                lockedCol = c;
            }
    const int before = grid.value(lockedRow, lockedCol);
    grid.set(lockedRow, lockedCol, before == 1 ? 2 : 1);
    check(grid.value(lockedRow, lockedCol) == before, "sudoku: a clue cannot be overwritten");

    // GHUB-0224. Notes are hidden under a written digit, so a square holding
    // one takes no notes: they would change unseen and come back when the
    // digit is cleared.
    int openRow = -1;
    int openCol = -1;
    for (int r = 0; r < SudokuGrid::kSize && openRow < 0; ++r)
        for (int c = 0; c < SudokuGrid::kSize && openRow < 0; ++c)
            if (!grid.isClue(r, c)) {
                openRow = r;
                openCol = c;
            }
    grid.set(openRow, openCol, 5);
    grid.toggleMark(openRow, openCol, 3);
    check(grid.marks(openRow, openCol) == 0, "sudoku: a square holding a digit takes no notes");
    grid.set(openRow, openCol, 0);
    check(grid.marks(openRow, openCol) == 0,
          "sudoku: and clearing the digit brings back no hidden notes");
    grid.toggleMark(openRow, openCol, 3);
    check(grid.marks(openRow, openCol) == (1u << 2), "sudoku: an empty square still takes notes");
}

// ---------------------------------------------------------------------------
// Pinball
// ---------------------------------------------------------------------------

// The launch must actually deliver the ball into the play field. This is the
// check that the original table failed: a weak plunger left the ball short of
// the dome, and it fell back down an open-bottomed lane straight into the
// drain, losing a ball before the player ever touched a flipper.
// The flipper's sweep rate, measured rather than restated (GHUB-0165). The
// timing fix moved the blade into the substep loop; before it, a whole frame's
// travel was applied in ONE substep, so the blade snapped to its target almost
// at once and collideFlipper read an angular speed about 7.7x the true one.
//
// This is what a return to that would break, and it is measured off the public
// angle rather than computed from the constant, so restating the constant
// cannot make it pass. What it does NOT check is how a swing FEELS, which no
// test here can; that is the owner's to judge.
void pinballFlipperSweep()
{
    PinballTable table;
    table.newGame();

    const double before = table.leftFlipper().angle;
    table.setFlipper(true, true);
    const double slice = 0.01;
    table.advance(slice);
    const double rate = std::abs(table.leftFlipper().angle - before) / slice;
    std::printf("      pinball flipper sweep: %.1f rad/s\n", rate);
    check(rate > 15.0 && rate < 21.0,
          "pinball: the blade sweeps at its own rate rather than a frame's worth per slice");

    // And it arrives, in a time a player would call a flick rather than a
    // stretch. The travel is rest to active; at the rate above that is about a
    // twentieth of a second.
    table.advance(0.2);
    check(std::abs(table.leftFlipper().angle - table.leftFlipper().activeAngle) < 1e-6,
          "pinball: and reaches the top of its swing well inside a fifth of a second");

    // Released, it comes back. A blade that only travelled one way would hold
    // every ball it caught.
    table.setFlipper(true, false);
    table.advance(0.2);
    check(std::abs(table.leftFlipper().angle - table.leftFlipper().restAngle) < 1e-6,
          "pinball: and returns to rest when the key comes up");
}

void pinballLaunch()
{
    for (int strength = 0; strength <= 10; ++strength) {
        PinballTable t;
        for (int i = 0; i < strength; ++i)
            t.chargePlunger(1.0 / 60.0);
        t.launch();

        bool reached = false;
        for (int frame = 0; frame < 600 && !reached; ++frame) { // up to 10 seconds
            t.advance(1.0 / 60.0);
            if (t.ballInPlayfield())
                reached = true;
        }

        if (!reached) {
            std::printf("      plunger charge %d never reached the play field\n", strength);
            check(false, "pinball: every launch strength reaches the play field");
            return;
        }
        if (t.ballsLeft() != 3) {
            std::printf("      plunger charge %d lost a ball during the launch\n", strength);
            check(false, "pinball: the launch never costs a ball");
            return;
        }
    }
    check(true, "pinball: all 11 plunger strengths reach the play field without losing a ball");
}

// The ball must stay inside the table: no tunnelling through a wall, and no
// escaping out of the sides or the top.
void pinballContainment()
{
    PinballTable t;
    t.chargePlunger(0.2);
    t.launch();

    double worstX = 0;
    double worstY = 0;
    for (int frame = 0; frame < 3000; ++frame) { // ~50 seconds of play
        t.advance(1.0 / 60.0);
        const QPointF b = t.ball();
        worstX = std::max(worstX, std::max(-b.x(), b.x() - PinballTable::kWidth));
        worstY = std::max(worstY, -b.y());
        if (t.gameOver())
            break;
    }

    std::printf("      furthest escape: %.1f horizontal, %.1f above the table\n", worstX, worstY);
    check(worstX < 20.0 && worstY < 20.0, "pinball: the ball never escapes the table");
}

// A slingshot carries its rubber on the playfield-facing side; its back is
// plain wood. Behind a sling the ball is in the inlane, where the sling's
// outward normal points into the outer wall and the wall's points back at the
// sling -- so a kick fired from that side pumps the ball between the two for
// ever rather than letting it fall to the flipper (GHUB-0173).
void pinballNoPumpBehindSling()
{
    // Sweep the pocket behind each sling: every start must leave it.
    auto sweep = [](int x0, int x1, bool left) {
        int stuck = 0, tried = 0;
        for (int x = x0; x <= x1; x += 5) {
            for (int y = 500; y <= 590; y += 5) {
                for (int d = 0; d < 9; ++d) {
                    const double a = d * 0.7854;
                    const QPointF v = d == 8 ? QPointF(0, 0)
                                             : QPointF(200 * std::cos(a), 200 * std::sin(a));
                    PinballTable t;
                    t.placeBall({ double(x), double(y) }, v);
                    bool out = false;
                    for (int frame = 0; frame < 600 && !out; ++frame) { // ten seconds
                        t.advance(1.0 / 60.0);
                        const QPointF b = t.ball();
                        out = b.y() > 600.0 || (left ? b.x() > 120.0 : b.x() < 280.0);
                    }
                    ++tried;
                    if (!out)
                        ++stuck;
                }
            }
        }
        std::printf("      %s pocket: %d of %d starts never leave in 10s\n",
                    left ? "left " : "right", stuck, tried);
        return stuck;
    };
    const int trapped = sweep(30, 90, true) + sweep(310, 370, false);
    check(trapped == 0,
          "pinball: a ball behind a slingshot falls away instead of bouncing there for ever");

    // And the face still kicks, or the fix above has quietly removed the
    // slingshots rather than aiming them.
    auto face = [](QPointF from, QPointF into) {
        PinballTable t;
        t.placeBall(from, into);
        const double before = std::hypot(into.x(), into.y());
        double best = 0;
        for (int frame = 0; frame < 60; ++frame) {
            t.advance(1.0 / 60.0);
            best = std::max(best, std::hypot(t.velocity().x(), t.velocity().y()));
        }
        const int hits = t.takeSlingHits();
        std::printf("      sling face: %d hits, %.0f in, %.0f out\n", hits, before, best);
        return hits > 0 && best > before;
    };
    check(face({ 112, 516 }, { -177, 93 }), "pinball: the left slingshot still kicks off its face");
    check(face({ 286, 517 }, { 180, 86 }), "pinball: the right slingshot still kicks off its face");
}

// Pins what one contact does to the ball, kind by kind, so the three
// collision routines can be merged without moving the feel (GHUB-0412).
// Each case places the ball just inside an obstacle and advances one physics
// slice (1/480 s); the outgoing velocity and score gained are the pins.
void pinballBounceRestitution()
{
    struct Case {
        const char* name;
        QPointF at, in;
        int flipper; // 0 none, 1 left flipper at rest, 2 left flipper swinging, 3 right at rest
        QPointF expect;
        int expectScore;
    };
    const Case cases[] = {
        { "wall 0.62", { 28, 400 }, { -300, 0 }, 0, { 186.0, 1.875 }, 0 },
        { "dome 0.66", { 200, 28 }, { 0, -300 }, 0, { 38.708730659, 193.716056828 }, 0 },
        { "bumper 1.5 + kick", { 105, 292 }, { 300, 0 }, 0, { -349.999691628, 1.944802372 }, 100 },
        { "sling 0.7 + kick", { 96.5, 524 }, { -100, 0 }, 0, { 247.519968620, -179.783165415 }, 50 },
        // A still blade keeps 5/7 of the ball's slide along it (GHUB-0432).
        { "flipper rest 1.55", { 150, 652 }, { 0, 200 }, 1, { 110.054714455, -48.018121264 }, 0 },
        { "flipper swing 1.55 + assist", { 150, 652 }, { 0, 200 }, 2, { 902.006186508, -1520.192511294 }, 0 },
        { "right flipper rest 1.55", { 250, 652 }, { 0, 200 }, 3, { -110.054714455, -48.018121264 }, 0 },
        { "gate 0.3 from above", { 369, 183 }, { 0, 100 }, 0, { 0.0, -30.5625 }, 0 },
    };
    for (const Case& c : cases) {
        PinballTable t;
        t.placeBall(c.at, c.in);
        if (c.flipper == 2)
            t.setFlipper(true, true);
        t.advance(1.0 / 480.0);
        const QPointF v = t.velocity();
        std::printf("      PIN %s: %.9f %.9f score %d\n", c.name, v.x(), v.y(), t.score());
        check(std::abs(v.x() - c.expect.x()) < 1e-6 && std::abs(v.y() - c.expect.y()) < 1e-6
                  && t.score() == c.expectScore,
              (std::string("pinball: bounce pinned: ") + c.name).c_str());
    }
}

// GHUB-0432: the flipper measured against published pinball physics
// (Gustafsson 2016). Three things a player feels: a fast ball never passes
// through a blade, a hit nearer the tip sends the ball off faster, and a
// held flipper can catch a ball coming down the inlane.

// The table runs about eight physics slices to a 16 ms frame. Every fast shot
// at either blade -- at rest, held up, or swinging into the ball -- must end on
// the side it came from.
void pinballFlipperNeverTunnelled()
{
    int crossed = 0, tried = 0;
    for (int mode = 0; mode < 3; ++mode) {
        for (const bool left : { true, false }) {
            for (int i = 0; i <= 20; ++i) {
                for (int a = -4; a <= 4; ++a) {
                    PinballTable t;
                    if (mode == 1) {
                        t.setFlipper(left, true);
                        t.advance(0.2);
                    }
                    const PinballTable::Flipper& f = left ? t.leftFlipper() : t.rightFlipper();
                    const QPointF blade = t.flipperTip(f) - f.pivot;
                    const QPointF onBlade = f.pivot + blade * (0.05 + 0.9 * i / 20.0);
                    const double heading = std::numbers::pi / 2 + a * 0.15;
                    const QPointF v(std::cos(heading) * 1700.0, std::sin(heading) * 1700.0);
                    t.placeBall(onBlade - v * (40.0 / 1700.0), v);
                    if (mode == 2)
                        t.setFlipper(left, true);
                    // Which side of the blade the ball is on, while it is over the blade.
                    auto side = [&t, &f](bool& over) {
                        const QPointF ab = t.flipperTip(f) - f.pivot;
                        const QPointF ap = t.ball() - f.pivot;
                        const double along = (ap.x() * ab.x() + ap.y() * ab.y())
                                             / (ab.x() * ab.x() + ab.y() * ab.y());
                        over = along > 0.02 && along < 0.98;
                        return ab.x() * ap.y() - ab.y() * ap.x();
                    };
                    // A crossing is the ball changing sides in one slice while
                    // over the blade; rolling round an end to the far side is not.
                    bool wasOver = false;
                    double was = side(wasOver);
                    for (int slice = 0; slice < 240; ++slice) {
                        t.advance(1.0 / 480.0);
                        bool over = false;
                        const double now = side(over);
                        if (over && wasOver && (now > 0) != (was > 0)) {
                            ++crossed;
                            break;
                        }
                        was = now;
                        wasOver = over;
                    }
                    ++tried;
                }
            }
        }
    }
    std::printf("      pinball: %.1f physics slices a 16 ms frame; %d of %d fast shots crossed a blade\n",
                0.016 * 480.0, crossed, tried);
    check(crossed == 0, "pinball: no ball at top speed passes through a flipper");
}

// A ball resting on the blade, flipped from a point further out, leaves
// faster: the blade's surface moves faster the further from the pivot. The
// top speed is the table's cap, which the outer part of the blade reaches.
void pinballFlipperStrongerTowardTip()
{
    std::vector<double> exits;
    for (int i = 1; i <= 10; ++i) {
        PinballTable t;
        const PinballTable::Flipper& f = t.leftFlipper();
        const QPointF blade = t.flipperTip(f) - f.pivot;
        const double length = std::hypot(blade.x(), blade.y());
        QPointF up(blade.y() / length, -blade.x() / length);
        if (up.y() > 0)
            up = -up;
        t.placeBall(f.pivot + blade * (i / 10.0 - 0.02) + up * 18.5, { 0, 0 });
        t.setFlipper(true, true);
        t.advance(24.0 / 480.0);
        exits.push_back(std::hypot(t.velocity().x(), t.velocity().y()));
        std::printf("      pinball: flipped from %.2f of the blade, leaves at %.0f\n",
                    i / 10.0 - 0.02, exits.back());
    }
    bool rising = true;
    for (size_t i = 1; i < exits.size(); ++i)
        rising = rising && exits[i] >= exits[i - 1] - 1.0;
    check(rising && exits.back() > exits.front() * 2.0,
          "pinball: a flipper hits harder the nearer the tip the ball sits");
}

void pinballFallingBladeDoesNotKick()
{
    PinballTable t;
    t.setFlipper(true, true);
    t.advance(0.1);
    const auto& f = t.leftFlipper();
    const QPointF blade = t.flipperTip(f) - f.pivot;
    const QPointF up = QPointF(blade.y(), -blade.x()) / std::hypot(blade.x(), blade.y());
    t.setFlipper(true, false);
    t.placeBall(f.pivot + blade * 0.5 + up * 17.9, {});
    t.advance(0.0001);
    check(t.velocity().y() >= 0.0, "pinball: a retreating blade gives no upward kick");
}

// A held flipper catches: a ball rolling down the inlane onto a raised blade
// comes to rest in the crook at its base. Before GHUB-0432 the blade was
// frictionless, so a ball arriving at 600 skated up the blade, off its tip and
// into the drain. 800 is about what a ball dropped from the bumpers reaches;
// faster than that it bounces off the rubber, as on a real table, so 1000 is
// reported and not asserted.
void pinballHeldFlipperCatches()
{
    int caught = 0, tried = 0;
    for (const bool left : { true, false }) {
        for (int speed = 200; speed <= 1000; speed += 200) {
            const bool asserted = speed <= 800;
            PinballTable t;
            t.setFlipper(left, true);
            t.advance(0.2);
            // Each starts rolling on its inlane guide.
            const QPointF start = left ? QPointF(PinballTable::kOutlaneX + 16.0, 572) : QPointF(PinballTable::kLaneX - 26.0, 548);
            const double dir = left ? 1.0 : -1.0;
            t.placeBall(start, { dir * speed * 0.68, speed * 0.73 });
            for (int frame = 0; frame < 180; ++frame)
                t.advance(1.0 / 60.0);
            const PinballTable::Flipper& f = left ? t.leftFlipper() : t.rightFlipper();
            const bool held = t.ballsLeft() == 3
                              && std::hypot(t.ball().x() - f.pivot.x(), t.ball().y() - f.pivot.y()) < 40.0
                              && std::hypot(t.velocity().x(), t.velocity().y()) < 20.0;
            std::printf("      pinball: %s inlane ball at %d %s\n", left ? "left" : "right", speed,
                        held ? "caught" : "lost");
            if (asserted) {
                caught += held ? 1 : 0;
                ++tried;
            }
        }
    }
    check(caught == tried, "pinball: a held flipper catches a ball rolling down its inlane");
}

// GHUB-0426: the skill shot. The top lane on offer moves along while the ball
// waits; a launch charged to that lane's mark drops into it and scores the
// bonus. A launch into another lane, or past them all, scores none.
namespace {
using PinEvent = PinballTable::Event;

// Charges the plunger to `charge` in small pulls, as holding Space does.
void chargeTo(PinballTable& t, double charge)
{
    while (t.plunger() < charge - 1e-9)
        t.chargePlunger(0.0005);
}

// Launches at `charge` with `lane` on offer and plays four seconds; answers
// the skill-shot points scored and the lanes rolled over, in order.
std::pair<int, std::vector<int>> pinballSkillLaunch(int lane, double charge)
{
    PinballTable t;
    while (t.skillLane() != lane)
        t.advance(1.0 / 60.0);
    chargeTo(t, charge);
    t.launch();
    int skill = 0;
    std::vector<int> lanes;
    for (int frame = 0; frame < 240; ++frame) {
        t.advance(1.0 / 60.0);
        for (const PinEvent& e : t.takeEvents()) {
            if (e.kind == PinEvent::Kind::SkillShot)
                skill += e.points;
            if (e.kind == PinEvent::Kind::Rollover)
                for (int i = 0; i < PinballTable::kTopLanes; ++i)
                    if (t.rollovers()[size_t(i)].at == e.at)
                        lanes.push_back(i);
        }
    }
    return { skill, lanes };
}
} // namespace

void pinballSkillShot()
{
    PinballTable waiting;
    std::vector<int> offered;
    for (int frame = 0; frame < 300; ++frame) {
        waiting.advance(1.0 / 60.0);
        if (offered.empty() || offered.back() != waiting.skillLane())
            offered.push_back(waiting.skillLane());
    }
    check(offered.size() >= 4 && offered[0] != offered[1] && offered[1] != offered[2],
          "pinball: the skill-shot lane moves along while the ball waits");

    bool allHit = true;
    for (int lane = 0; lane < PinballTable::kTopLanes; ++lane) {
        const auto [skill, lanes] = pinballSkillLaunch(lane, PinballTable::skillCharge(lane));
        std::printf("      pinball: lane %d at charge %.2f: skill %d, first lane %d\n", lane,
                    PinballTable::skillCharge(lane), skill, lanes.empty() ? -1 : lanes.front());
        allHit = allHit && skill == PinballTable::kSkillShotPoints && !lanes.empty()
                 && lanes.front() == lane;
    }
    check(allHit, "pinball: a launch charged to a lane's mark drops into it and scores the skill shot");

    // Aimed at lane 0 with lane 2 on offer: it rolls over lane 0 and earns nothing.
    const auto [wrong, wrongLanes] = pinballSkillLaunch(2, PinballTable::skillCharge(0));
    check(wrong == 0 && !wrongLanes.empty() && wrongLanes.front() == 0,
          "pinball: a launch into a lane that is not on offer scores no skill shot");

    // A full plunge rides the dome past every lane.
    const auto [full, fullLanes] = pinballSkillLaunch(1, 1.0);
    check(full == 0, "pinball: a full plunge passes the lanes and scores no skill shot");
}

// GHUB-0426: the ball saver. It waits, full, while the ball is in the lane,
// counts down once the ball reaches the play field, and gives back the first
// ball lost inside that time -- to the plunger, once.
void pinballBallSaver()
{
    PinballTable t;
    for (int frame = 0; frame < 300; ++frame)
        t.advance(1.0 / 60.0);
    check(t.ballSaveLeft() == PinballTable::kBallSaveSeconds,
          "pinball: the ball saver waits, full, while the ball sits in the lane");

    t.launch();
    while (!t.ballInPlayfield())
        t.advance(1.0 / 60.0);
    t.advance(1.0);
    check(t.ballSaveLeft() > 0.0 && t.ballSaveLeft() < PinballTable::kBallSaveSeconds,
          "pinball: once the ball is in play the saver counts down");

    t.takeEvents();
    t.placeBall({ 200, 700 }, { 0, 400 });
    t.advance(0.2);
    bool saved = false;
    for (const PinEvent& e : t.takeEvents())
        saved = saved || e.kind == PinEvent::Kind::BallSaved;
    check(saved && t.ballsLeft() == 3 && t.ballInLane() && t.ballSaveLeft() == 0.0,
          "pinball: a ball lost while the saver runs comes back to the plunger");

    t.launch();
    while (!t.ballInPlayfield())
        t.advance(1.0 / 60.0);
    t.placeBall({ 200, 700 }, { 0, 400 });
    t.advance(0.2);
    check(t.ballsLeft() == 2, "pinball: the saver saves one ball, not every ball");
    check(t.ballSaveLeft() == PinballTable::kBallSaveSeconds,
          "pinball: the next ball comes with a fresh saver");

    // Run out: held in play past the saver's time, then lost.
    PinballTable late;
    late.launch();
    for (int frame = 0; frame < 60 * 11; ++frame) {
        late.placeBall({ 200, 200 }, { 0, 0 });
        late.advance(1.0 / 60.0);
    }
    check(late.ballSaveLeft() == 0.0, "pinball: the saver runs out");
    late.placeBall({ 200, 700 }, { 0, 400 });
    late.advance(0.2);
    check(late.ballsLeft() == 2, "pinball: a ball lost after the saver ran out is lost");
}

// GHUB-0427: the top lanes light as the ball rolls over them; all three lit
// raise the multiplier on every point for the rest of the ball, and the
// flippers move the lit lanes along so a player can steer the gap.
namespace {
// The ball dropped through a top lane's rollover.
void rollThrough(PinballTable& t, int lane)
{
    const QPointF at = t.rollovers()[size_t(lane)].at;
    t.placeBall(at - QPointF(0, 4), { 0, 300 });
    t.advance(1.0 / 60.0);
}

// A table with its ball in play and the saver spent, so a loss is a loss.
PinballTable pinballInPlay()
{
    PinballTable t;
    t.launch();
    for (int frame = 0; frame < 60 * 11; ++frame) {
        t.placeBall({ 200, 200 }, { 0, 0 });
        t.advance(1.0 / 60.0);
    }
    t.takeEvents();
    return t;
}

int pinballCount(const std::vector<PinEvent>& events, PinEvent::Kind kind)
{
    return int(std::count_if(events.begin(), events.end(), [kind](const PinEvent& e) { return e.kind == kind; }));
}
} // namespace

void pinballTopLanes()
{
    PinballTable t = pinballInPlay();
    rollThrough(t, 0);
    rollThrough(t, 2);
    check(t.rollovers()[0].lit && !t.rollovers()[1].lit && t.rollovers()[2].lit,
          "pinball: a top lane lights when the ball rolls over it");

    t.setFlipper(false, true);
    t.setFlipper(false, false);
    check(t.rollovers()[0].lit && t.rollovers()[1].lit && !t.rollovers()[2].lit,
          "pinball: the right flipper moves the lit lanes one to the right");
    t.setFlipper(true, true);
    t.setFlipper(true, false);
    check(t.rollovers()[0].lit && !t.rollovers()[1].lit && t.rollovers()[2].lit,
          "pinball: the left flipper moves them back to the left");

    t.takeEvents();
    rollThrough(t, 1);
    const std::vector<PinEvent> events = t.takeEvents();
    check(pinballCount(events, PinEvent::Kind::LanesComplete) == 1 && t.multiplier() == 2
              && !t.rollovers()[0].lit && !t.rollovers()[1].lit && !t.rollovers()[2].lit,
          "pinball: lighting all three lanes raises the multiplier and clears the lanes");

    const int before = t.score();
    rollThrough(t, 1);
    check(t.score() - before == PinballTable::kRolloverPoints,
          "pinball: with the multiplier at 2, a lane still scores its own points");

    for (int i = 0; i < 20; ++i)
        for (int lane = 0; lane < PinballTable::kTopLanes; ++lane)
            rollThrough(t, lane);
    check(t.multiplier() == PinballTable::kMaxMultiplier, "pinball: the multiplier stops at its top");

    t.placeBall({ 200, 700 }, { 0, 400 });
    t.advance(0.2);
    check(t.multiplier() == 1, "pinball: the next ball starts again at 1");
}

// GHUB-0427: the drop bank. Each target drops when hit; the last one down
// lights the kickback, and after a pause a sweep runs along the bank raising
// each target -- except one the ball is lying against, which waits.
void pinballDropBank()
{
    PinballTable t = pinballInPlay();
    const int n = int(t.dropTargets().size());
    int dropped = 0;
    for (int i = 0; i < n; ++i) {
        const PinballTable::DropTarget& d = t.dropTargets()[size_t(i)];
        const QPointF mid = (d.a + d.b) / 2.0;
        t.placeBall(mid - QPointF(22, 0), { 500, 0 });
        t.advance(1.0 / 60.0);
        dropped += t.dropTargets()[size_t(i)].down ? 1 : 0;
    }
    const std::vector<PinEvent> events = t.takeEvents();
    check(dropped == n && pinballCount(events, PinEvent::Kind::DropTarget) == n,
          "pinball: each drop target falls when the ball hits it");
    check(pinballCount(events, PinEvent::Kind::DropBank) == 1, "pinball: the last target down completes the bank");

    // Lie the ball against the middle target's place while the bank resets.
    const PinballTable::DropTarget& middle = t.dropTargets()[1];
    const QPointF along = (middle.b - middle.a) / std::hypot(middle.b.x() - middle.a.x(), middle.b.y() - middle.a.y());
    const QPointF face = along.y() > 0 ? QPointF(-along.y(), along.x()) : QPointF(along.y(), -along.x());
    const QPointF rest = (middle.a + middle.b) / 2.0 + face * 14.0;
    bool sweepSeen = false;
    for (int frame = 0; frame < 150; ++frame) {
        t.placeBall(rest, { 0, 0 });
        t.advance(1.0 / 60.0);
        sweepSeen = sweepSeen || (t.bankSweep() > 0.0 && t.bankSweep() < 1.0);
    }
    check(sweepSeen && !t.dropTargets()[0].down && t.dropTargets()[1].down && !t.dropTargets()[2].down,
          "pinball: the reset sweep raises every target but the one the ball lies against");
    t.placeBall({ 200, 200 }, { 0, 0 });
    t.advance(1.0 / 60.0);
    check(!t.dropTargets()[1].down && t.bankSweep() < 0.0,
          "pinball: and raises that one once the ball has gone");
}

// GHUB-0427: the spinner turns as the ball passes through it, longer for a
// faster ball, scores each half turn, and never slows the ball.
void pinballSpinner()
{
    auto spins = [](double speed) {
        PinballTable t = pinballInPlay();
        const PinballTable::Spinner& s = t.spinner();
        const QPointF mid = (s.a + s.b) / 2.0;
        t.placeBall(mid + QPointF(0, 4), { 0, -speed });
        t.advance(1.0 / 60.0);
        // Gravity alone changes it over the frame.
        const double after = t.velocity().y() - PinballTable::kGravity / 60.0;
        t.placeBall({ 200, 200 }, { 0, 0 });
        int halves = 0;
        for (int frame = 0; frame < 600; ++frame) {
            t.placeBall({ 200, 200 }, { 0, 0 });
            t.advance(1.0 / 60.0);
            halves += pinballCount(t.takeEvents(), PinEvent::Kind::Spinner);
        }
        std::printf("      pinball: ball at %.0f spins the spinner %d half turns\n", speed, halves);
        return std::pair { halves, std::abs(after + speed) < 2.0 && t.spinner().rate == 0.0 };
    };
    const auto [slow, slowOk] = spins(400.0);
    const auto [fast, fastOk] = spins(1200.0);
    check(slow > 0 && fast > slow, "pinball: the spinner turns longer for a faster ball");
    check(slowOk && fastOk, "pinball: the spinner leaves the ball's speed alone and comes to rest");
}

// GHUB-0427: the kickback. Lit at the start, it fires a ball at the foot of
// the left outlane back into play; once used, the next outlane ball is lost,
// until the drop bank lights it again.
void pinballKickback()
{
    PinballTable t = pinballInPlay();
    check(t.kickbackLit(), "pinball: the kickback starts lit");
    t.placeBall({ 32, 560 }, { 0, 300 });
    bool kicked = false;
    double highest = 1e9;
    double furthest = 0.0;
    for (int frame = 0; frame < 180; ++frame) {
        t.advance(1.0 / 60.0);
        kicked = kicked || pinballCount(t.takeEvents(), PinEvent::Kind::Kickback) > 0;
        highest = std::min(highest, t.ball().y());
        furthest = std::max(furthest, t.ball().x());
    }
    std::printf("      pinball: kicked ball rose to %.0f and reached x %.0f\n", highest, furthest);
    check(kicked && t.ballsLeft() == 3 && highest < 300.0 && furthest > 150.0,
          "pinball: the kickback fires an outlane ball back into play");
    check(!t.kickbackLit(), "pinball: a used kickback goes out");

    t.placeBall({ 32, 560 }, { 0, 300 });
    t.advance(1.0);
    check(t.ballsLeft() == 2, "pinball: with the kickback out, the outlane loses the ball");

    PinballTable relit = pinballInPlay();
    relit.placeBall({ 32, 560 }, { 0, 300 });
    relit.advance(0.5);
    for (const PinballTable::DropTarget& d : relit.dropTargets()) {
        relit.placeBall((d.a + d.b) / 2.0 - QPointF(22, 0), { 500, 0 });
        relit.advance(1.0 / 60.0);
    }
    check(relit.kickbackLit(), "pinball: completing the drop bank lights the kickback again");
}

// GHUB-0428: the missions. One is offered at a time, in order; each is done
// by something the table already counts; all four open a finale in which
// every hit scores more; the finale ends on its clock or with the ball, and
// the missions start again worth more.
namespace {
void hitBumper(PinballTable& t, int which)
{
    const QPointF centre = t.bumpers()[size_t(which)].centre;
    t.placeBall(centre - QPointF(0, 40), { 0, 300 });
    t.advance(1.0 / 60.0);
}

void dropBank(PinballTable& t)
{
    for (size_t i = 0; i < t.dropTargets().size(); ++i) {
        const PinballTable::DropTarget& d = t.dropTargets()[i];
        t.placeBall((d.a + d.b) / 2.0 - QPointF(22, 0), { 500, 0 });
        t.advance(1.0 / 60.0);
    }
}

// Fast passes through the spinner, each left to spin down, until the
// spinner mission is done; answers how many passes it took.
int spinUntilDone(PinballTable& t)
{
    int passes = 0;
    while (t.mission() == int(PinballTable::Mission::Spinner) && passes < 20) {
        const PinballTable::Spinner& s = t.spinner();
        t.placeBall((s.a + s.b) / 2.0 + QPointF(0, 4), { 0, -1200 });
        t.advance(1.0 / 60.0);
        for (int frame = 0; frame < 240; ++frame) {
            t.placeBall({ 200, 200 }, { 0, 0 });
            t.advance(1.0 / 60.0);
        }
        ++passes;
    }
    return passes;
}

void finishMissions(PinballTable& t)
{
    for (int lane = 0; lane < PinballTable::kTopLanes; ++lane)
        rollThrough(t, lane);
    dropBank(t);
    spinUntilDone(t);
    for (int b = 0; b < int(t.bumpers().size()); ++b)
        hitBumper(t, b);
}
} // namespace

void pinballMissions()
{
    using Mission = PinballTable::Mission;
    PinballTable resetting = pinballInPlay();
    dropBank(resetting);
    for (int lane = 0; lane < PinballTable::kTopLanes; ++lane)
        rollThrough(resetting, lane);
    check(resetting.mission() == int(Mission::Bank) && resetting.missionProgress() == 0,
          "pinball: a bank still resetting shows zero progress");

    PinballTable t = pinballInPlay();
    check(t.mission() == int(Mission::Lanes) && t.missionGoal() == PinballTable::kTopLanes
              && t.missionProgress() == 0,
          "pinball: a game opens on its first mission, lighting the three lanes");
    rollThrough(t, 0);
    check(t.missionProgress() == 1, "pinball: a lit lane counts towards the lanes mission");
    t.takeEvents();
    const int before = t.score();
    rollThrough(t, 1);
    rollThrough(t, 2);
    std::vector<PinEvent> events = t.takeEvents();
    check(pinballCount(events, PinEvent::Kind::MissionComplete) == 1 && t.mission() == int(Mission::Bank)
              && t.score() - before >= PinballTable::kMissionPoints,
          "pinball: lighting all three lanes finishes the mission and offers the next");

    dropBank(t);
    check(t.mission() == int(Mission::Spinner), "pinball: clearing the drop bank finishes the second mission");

    const int passes = spinUntilDone(t);
    std::printf("      pinball: the spinner mission took %d fast passes\n", passes);
    check(passes >= 2 && t.mission() == int(Mission::Bumpers),
          "pinball: the spinner mission takes more than one pass, then is done");

    hitBumper(t, 0);
    hitBumper(t, 0);
    check(t.missionProgress() == 1, "pinball: one bumper hit twice counts once towards hitting each bumper");
    t.takeEvents();
    hitBumper(t, 1);
    hitBumper(t, 2);
    events = t.takeEvents();
    check(t.finaleRunning() && pinballCount(events, PinEvent::Kind::FinaleStart) == 1
              && t.finaleLeft() == PinballTable::kFinaleSeconds,
          "pinball: hitting every bumper finishes the last mission and opens the finale");

    const int beforeLane = t.score();
    rollThrough(t, 0);
    check(t.score() - beforeLane == PinballTable::kRolloverPoints + PinballTable::kFinaleHitPoints,
          "pinball: in the finale a lane scores 1,000 more");

    t.takeEvents();
    for (int frame = 0; frame < 60 * 31; ++frame) {
        t.placeBall({ 200, 200 }, { 0, 0 });
        t.advance(1.0 / 60.0);
    }
    events = t.takeEvents();
    check(!t.finaleRunning() && t.mission() == int(Mission::Lanes) && t.round() == 2
              && pinballCount(events, PinEvent::Kind::FinaleEnd) == 1,
          "pinball: the finale runs out and the missions start again");
    for (int lane = 0; lane < PinballTable::kTopLanes; ++lane)
        rollThrough(t, lane);
    int missionPoints = 0;
    for (const PinEvent& e : t.takeEvents())
        if (e.kind == PinEvent::Kind::MissionComplete)
            missionPoints = e.points;
    check(missionPoints == 2 * PinballTable::kMissionPoints, "pinball: the second lap's missions are worth double");

    PinballTable drained = pinballInPlay();
    finishMissions(drained);
    drained.takeEvents();
    drained.placeBall({ 200, 700 }, { 0, 400 });
    drained.advance(0.2);
    events = drained.takeEvents();
    check(events.size() >= 2 && events[events.size() - 2].kind == PinEvent::Kind::FinaleEnd
              && events.back().kind == PinEvent::Kind::Bonus,
          "pinball: the bonus stays visible after the finale ends");
    check(drained.finaleRunning() == false && drained.round() == 2 && drained.mission() == int(Mission::Lanes),
          "pinball: losing the ball ends the finale, never the missions' progress");
}

// GHUB-0428: the end-of-ball bonus. Lanes, drop targets, bumpers and missions
// add to it; the lit-lanes multiplier multiplies it, not every point; it is
// counted as the ball is lost and starts again at nothing.
void pinballEndOfBallBonus()
{
    PinballTable t = pinballInPlay();
    for (int lane = 0; lane < PinballTable::kTopLanes; ++lane)
        rollThrough(t, lane);
    check(t.multiplier() == 2
              && t.bonus() == PinballTable::kTopLanes * PinballTable::kBonusPerLane + PinballTable::kBonusPerMission,
          "pinball: lanes and a mission add to the bonus, and the lit lanes raise its multiplier");
    hitBumper(t, 0);
    const int bonus = t.bonus();
    check(bonus == PinballTable::kTopLanes * PinballTable::kBonusPerLane + PinballTable::kBonusPerMission
                       + PinballTable::kBonusPerBumper,
          "pinball: a bumper adds to the bonus");

    t.takeEvents();
    const int before = t.score();
    t.placeBall({ 200, 700 }, { 0, 400 });
    t.advance(0.2);
    int counted = 0;
    int times = 0;
    for (const PinEvent& e : t.takeEvents())
        if (e.kind == PinEvent::Kind::Bonus) {
            counted = e.points;
            times = e.times;
        }
    check(counted == 2 * bonus && times == 2 && t.score() - before == counted,
          "pinball: the bonus is counted as the ball is lost, times the multiplier");
    check(t.bonus() == 0 && t.multiplier() == 1, "pinball: the next ball starts with no bonus, at 1x");

    // The last ball's bonus counts too.
    PinballTable last = pinballInPlay();
    for (int ball = 0; ball < 2; ++ball) {
        last.placeBall({ 200, 700 }, { 0, 400 });
        last.advance(0.2);
        last.launch();
        for (int frame = 0; frame < 60 * 11; ++frame) {
            last.placeBall({ 200, 200 }, { 0, 0 });
            last.advance(1.0 / 60.0);
        }
    }
    rollThrough(last, 0);
    const int lastBefore = last.score();
    last.placeBall({ 200, 700 }, { 0, 400 });
    last.advance(0.2);
    check(last.gameOver() && last.score() - lastBefore == PinballTable::kBonusPerLane,
          "pinball: the last ball's bonus is counted before the game ends");
}

// GHUB-0429: the lock and multiball. A slow ball dropping into the saucer is
// locked and a new ball is served; the second lock kicks both locked balls
// out and launches a third. The ball ends only when the last of them drains.
namespace {
void dropInSaucer(PinballTable& t)
{
    t.placeBall(PinballTable::kSaucer + QPointF(0, -6), { 0, 60 });
    t.advance(1.0 / 60.0);
}

// Plays `frames` with every ball high on the table held still, side by side,
// so none drains but one sent to the drain.
void holdBalls(PinballTable& t, int frames)
{
    for (int frame = 0; frame < frames; ++frame) {
        for (size_t i = 0; i < t.balls().size(); ++i)
            if (t.balls()[i].at.y() < 650.0 && !t.balls()[i].inLane)
                t.placeBall(i, { 130.0 + 45.0 * double(i), 200.0 }, { 0, 0 });
        t.advance(1.0 / 60.0);
    }
}

// Sends the first ball still in play to the drain.
void drainOne(PinballTable& t)
{
    t.placeBall(0, { 200, 700 }, { 0, 400 });
    holdBalls(t, 12);
}
} // namespace

// The lock number the first Lock event in `events` carries, or -1 for none.
int pinballLockNumber(const std::vector<PinEvent>& events)
{
    for (const PinEvent& e : events)
        if (e.kind == PinEvent::Kind::Lock)
            return e.locked;
    return -1;
}

void pinballLockAndMultiball()
{
    PinballTable t = pinballInPlay();
    check(t.locked() == 0 && !t.multiball(), "pinball: a game starts with no ball locked");
    dropInSaucer(t);
    std::vector<PinEvent> events = t.takeEvents();
    check(pinballCount(events, PinEvent::Kind::Lock) == 1 && t.locked() == 1 && t.balls().size() == 1
              && t.ballInLane() && t.ballsLeft() == 3,
          "pinball: a slow ball dropping into the saucer is locked, and a new ball waits on the plunger");
    check(pinballLockNumber(events) == 1, "pinball: the first lock is reported as ball 1 locked");

    PinballTable skim = pinballInPlay();
    skim.placeBall(PinballTable::kSaucer - QPointF(30, 0), { 1400, 0 });
    for (int frame = 0; frame < 3; ++frame)
        skim.advance(1.0 / 120.0);
    check(skim.locked() == 0, "pinball: a fast ball skims over the saucer");

    // The lock is kept when the ball after it is lost.
    PinballTable kept = pinballInPlay();
    dropInSaucer(kept);
    holdBalls(kept, 60 * 11);
    check(kept.ballSaveLeft() == PinballTable::kBallSaveSeconds,
          "pinball: a lock serves a full saver that waits for launch");
    kept.launch();
    holdBalls(kept, 60);
    check(kept.ballSaveLeft() > 0 && kept.ballSaveLeft() < PinballTable::kBallSaveSeconds,
          "pinball: the fresh saver counts down in play");
    holdBalls(kept, 60 * 10);
    kept.placeBall({ 200, 700 }, { 0, 400 });
    kept.advance(0.2);
    check(kept.ballsLeft() == 2 && kept.locked() == 1, "pinball: a locked ball stays locked when the next ball is lost");

    t.launch();
    holdBalls(t, 60 * 11); // let the fresh saver expire before testing drains
    dropInSaucer(t);
    events = t.takeEvents();
    check(pinballCount(events, PinEvent::Kind::MultiballStart) == 1 && t.multiball() && t.locked() == 0,
          "pinball: the second lock starts multiball");
    check(pinballLockNumber(events) == PinballTable::kLocksForMultiball,
          "pinball: the lock that starts multiball is reported as the last ball locked, not as none");
    holdBalls(t, 120);
    check(t.balls().size() == 3 && t.inSaucer() == 0 && t.ballsLeft() == 3,
          "pinball: in multiball three balls are in play");

    const int before = t.score();
    t.takeEvents();
    t.placeBall(0, PinballTable::kSaucer + QPointF(0, -6), { 0, 60 });
    t.advance(1.0 / 60.0);
    events = t.takeEvents();
    check(pinballCount(events, PinEvent::Kind::Jackpot) == 1 && t.score() - before >= PinballTable::kJackpotPoints,
          "pinball: in multiball the saucer scores the jackpot");
    holdBalls(t, 90);
    check(t.balls().size() == 3, "pinball: and kicks the ball back out");

    drainOne(t);
    check(t.balls().size() == 2 && t.multiball() && t.ballsLeft() == 3 && !t.takeBallLost(),
          "pinball: a ball draining in multiball is no ball lost while others play");
    t.takeEvents();
    drainOne(t);
    events = t.takeEvents();
    check(t.balls().size() == 1 && !t.multiball() && pinballCount(events, PinEvent::Kind::MultiballEnd) == 1
              && t.ballsLeft() == 3,
          "pinball: multiball ends when one ball is left");
    drainOne(t);
    check(t.ballsLeft() == 2 && t.takeBallLost() && t.ballInLane(),
          "pinball: the ball ends only when the last ball drains");
}

void pinballKicksClearOfSaucer()
{
    PinballTable t = pinballInPlay();
    dropInSaucer(t);
    t.launch();
    holdBalls(t, 60 * 11); // let the fresh saver expire before testing drains
    dropInSaucer(t);
    check(t.multiball() && t.inSaucer() == 2 && t.balls().size() == 1,
          "pinball saucer: multiball starts with two balls waiting to be kicked");
    t.takeEvents();

    // Hold the launched ball aside and let the saucer kicks play out.
    for (int frame = 0; frame < 96; ++frame) {
        t.placeBall(0, { 130, 200 }, { 0, 0 });
        t.advance(1.0 / 60.0);
    }
    const int jackpots = pinballCount(t.takeEvents(), PinEvent::Kind::Jackpot);
    check(t.balls().size() == 3 && t.inSaucer() == 0 && jackpots == 0,
          qPrintable(QStringLiteral("pinball saucer: both kicked balls stay out (in play: %1, queued: %2, jackpots: %3)")
                         .arg(t.balls().size()).arg(t.inSaucer()).arg(jackpots)));

    for (int ball = 0; ball < 3 && !t.balls().empty(); ++ball)
        drainOne(t);
    check(t.ballsLeft() == 2 && t.takeBallLost(),
          qPrintable(QStringLiteral("pinball saucer: draining all three balls costs one turn (%1 turns left)")
                         .arg(t.ballsLeft())));
    // Each remaining turn has a saver that returns the ball once.
    for (int drain = 0; drain < 4 && !t.gameOver() && !t.balls().empty(); ++drain)
        drainOne(t);
    check(t.gameOver(), "pinball saucer: the game ends after the remaining balls drain");
}

// GHUB-0429: the lock can be reached. Shots from both flippers' reach, as in
// pinballToysKeepTheBallUp: how many drop into the saucer within two seconds.
void pinballLockReachable()
{
    int shots = 0, locks = 0;
    for (int side = 0; side < 2; ++side) {
        for (int ix = 0; ix < 12; ++ix) {
            for (int ia = 0; ia < 30; ++ia) {
                PinballTable t = pinballInPlay();
                const double heading = -1.45 + ia * 0.035 + (side == 0 ? 0.0 : -0.4);
                const QPointF from = side == 0 ? QPointF(120.0 + ix * 6, 600.0 - ix * 4)
                                               : QPointF(280.0 - ix * 6, 600.0 - ix * 4);
                t.placeBall(from, { std::cos(heading) * 1300.0, std::sin(heading) * 1300.0 });
                ++shots;
                for (int frame = 0; frame < 120 && t.locked() == 0; ++frame)
                    t.advance(1.0 / 60.0);
                locks += t.locked() > 0 ? 1 : 0;
            }
        }
    }
    std::printf("      pinball: %d of %d shots from the flippers dropped into the lock\n", locks, shots);
    check(locks > 0, "pinball: shots from the flippers reach the lock");
}

// GHUB-0430: the nudge and the tilt. A nudge lifts the ball and pushes it
// towards the middle; a second inside the cooldown pushes nothing; nudging
// too often warns, then tilts: the flippers go dead and the bonus is lost
// for that ball, and only that ball.
void pinballNudgeAndTilt()
{
    using Kind = PinEvent::Kind;
    PinballTable t;
    t.launch();
    while (!t.ballInPlayfield())
        t.advance(1.0 / 60.0);
    t.takeEvents();
    t.placeBall({ 60, 400 }, { 0, 0 });
    t.nudge();
    std::vector<PinEvent> events = t.takeEvents();
    check(pinballCount(events, Kind::Nudge) == 1 && t.velocity().y() <= -PinballTable::kNudgeLift + 1.0
              && t.velocity().x() > 0.0,
          "pinball: a nudge lifts the ball and pushes it towards the middle");

    const QPointF pushed = t.velocity();
    t.nudge();
    events = t.takeEvents();
    check(pinballCount(events, Kind::Nudge) == 0 && t.velocity() == pushed
              && pinballCount(events, Kind::TiltWarning) == 1,
          "pinball: a second nudge inside the cooldown pushes nothing, and warns of a tilt");

    rollThrough(t, 0);
    check(t.bonus() > 0, "pinball: (the ball has a bonus to lose)");
    t.nudge();
    events = t.takeEvents();
    t.setFlipper(true, true);
    check(pinballCount(events, Kind::Tilt) == 1 && t.tilted() && t.bonus() == 0 && !t.leftFlipper().pressed,
          "pinball: a third quick nudge tilts: the flippers go dead and the bonus is lost");
    rollThrough(t, 1);
    check(t.bonus() == 0, "pinball: a tilted ball gathers no bonus");

    // The saver is still running: a tilted ball is lost all the same.
    check(t.ballSaveLeft() > 0.0, "pinball: (the ball saver is still running)");
    t.placeBall({ 200, 700 }, { 0, 400 });
    t.advance(0.2);
    events = t.takeEvents();
    check(t.ballsLeft() == 2 && !t.gameOver() && pinballCount(events, Kind::BallSaved) == 0
              && pinballCount(events, Kind::Bonus) == 0,
          "pinball: the tilted ball is lost, saver or not, and counts no bonus");
    t.launch();
    while (!t.ballInPlayfield())
        t.advance(1.0 / 60.0);
    t.setFlipper(true, true);
    check(!t.tilted() && t.leftFlipper().pressed, "pinball: the next ball plays with its flippers, never the game lost");
    t.setFlipper(true, false);

    // A nudge every three seconds or so never warns.
    PinballTable calm = pinballInPlay();
    int warnings = 0;
    for (int i = 0; i < 12; ++i) {
        calm.placeBall({ 200, 200 }, { 0, 0 });
        calm.nudge();
        warnings += pinballCount(calm.takeEvents(), Kind::TiltWarning);
        for (int frame = 0; frame < 186; ++frame) {
            calm.placeBall({ 200, 200 }, { 0, 0 });
            calm.advance(1.0 / 60.0);
        }
    }
    check(warnings == 0 && !calm.tilted(), "pinball: a nudge every three seconds never warns or tilts");
}

// GHUB-0427: no new toy feeds the drain. Shots from the left flipper's reach
// at the drop bank, and at the bumpers for comparison: how many come back down
// and drain within a second and a fifth of the hit, with nobody flipping.
void pinballToysKeepTheBallUp()
{
    int bankHits = 0, bankDrains = 0, bumperHits = 0, bumperDrains = 0;
    for (int ix = 0; ix < 12; ++ix) {
        for (int ia = 0; ia < 30; ++ia) {
            PinballTable t;
            t.launch();
            while (!t.ballInPlayfield())
                t.advance(1.0 / 60.0);
            t.takeEvents();
            const double heading = -1.45 + ia * 0.035;
            t.placeBall({ 120.0 + ix * 6, 600.0 - ix * 4 },
                        { std::cos(heading) * 1300.0, std::sin(heading) * 1300.0 });
            int hitAt = -1;
            bool bumper = false;
            bool drained = false;
            for (int slice = 0; slice < 200; ++slice) {
                t.advance(1.0 / 120.0);
                for (const PinEvent& e : t.takeEvents()) {
                    if (hitAt < 0 && (e.kind == PinEvent::Kind::DropTarget || e.kind == PinEvent::Kind::Bumper)) {
                        hitAt = slice;
                        bumper = e.kind == PinEvent::Kind::Bumper;
                    }
                    if (e.kind == PinEvent::Kind::BallSaved && hitAt >= 0 && slice - hitAt < 144)
                        drained = true;
                }
            }
            if (hitAt < 0)
                continue;
            (bumper ? bumperHits : bankHits) += 1;
            (bumper ? bumperDrains : bankDrains) += drained ? 1 : 0;
        }
    }
    std::printf("      pinball: drop bank %d hits, %d drained within 1.2 s; bumpers %d hits, %d drained\n",
                bankHits, bankDrains, bumperHits, bumperDrains);
    check(bankHits > 50 && bankDrains * 10 < bankHits,
          "pinball: the drop bank rarely sends the ball straight to the drain");
}

// Bumpers must score, or the table is scenery.
void pinballScoring()
{
    int scored = 0;
    for (int attempt = 0; attempt < 12; ++attempt) {
        PinballTable t;
        t.chargePlunger(attempt * 0.02);
        t.launch();
        for (int frame = 0; frame < 900; ++frame) {
            t.advance(1.0 / 60.0);
            if (t.gameOver())
                break;
        }
        if (t.score() > 0)
            ++scored;
    }
    std::printf("      %d of 12 launches hit something worth points\n", scored);
    check(scored >= 8, "pinball: a launched ball reliably reaches the scoring area");
}


// ---------------------------------------------------------------------------
// Snake
//
// Until GHUB-0066 these rules lived inside the widget, so nothing anywhere
// could reach them -- Snake was the one game in the collection with no
// coverage at all, in this file OR the UI test.
// ---------------------------------------------------------------------------

void snakeSeedFixesTheLayout()
{
    const SeedPin pin(1);
    SnakeBoard board;
    check(board.food() == QPoint(22, 0), "snake seed: first apple at (22,0)");
    board.setMode(SnakeBoard::Mode::Blocks);
    board.newGame();
    check(board.blocks().size() == 27 && board.blocks().front() == QPoint(12, 4)
              && board.blocks().back() == QPoint(8, 2), "snake seed: blocks from (12,4) to (8,2)");
}

void snakeStartsLegal()
{
    section("Snake");

    SnakeBoard board;
    check(int(board.snake().size()) == SnakeBoard::kStartLength,
          "snake: a new game is three segments long");
    check(board.score() == 0 && !board.dead(), "snake: with nothing scored and nothing hit");

    bool allInside = true;
    for (QPoint p : board.snake())
        allInside = allInside && SnakeBoard::inBounds(p);
    check(allInside, "snake: every segment starts inside the walls");
    check(!board.occupies(board.food()), "snake: and the food is never under the snake");
}

void snakeRefusesAReversal()
{
    SnakeBoard board;   // heading right
    check(!board.turn({ -1, 0 }), "snake: turning back into your own neck is refused");
    check(board.pending() == QPoint(1, 0), "snake: and the buffered turn is left alone");
    check(board.turn({ 0, -1 }), "snake: turning across is allowed");
    check(board.pending() == QPoint(0, -1), "snake: and is what the next step takes");

    // The corner double-tap the header promises. A single-slot buffer could not
    // do it: the second tap overwrote the first, so the Up was discarded and the
    // snake carried straight on. Up is already queued from the check above.
    check(board.turn({ 1, 0 }), "snake: a second turn queues behind the first");
    check(board.pending() == QPoint(0, -1), "snake: the first is still what steps next");
    board.step();
    check(board.direction() == QPoint(0, -1), "snake: and the first turn is the one taken");
    board.step();
    check(board.direction() == QPoint(1, 0),
          "snake: with the second taken on the step after, not swallowed");
    // Checked against the turn ahead of it in the queue, not against the
    // direction in force -- Right, then Up, then Left is a legal path.
    check(board.turn({ 0, -1 }), "snake: turning up from right is allowed");
    check(board.turn({ -1, 0 }), "snake: and left from that queued up, which is not a reversal");
    // Two squares at once would step the head straight over a body segment
    // without the collision test ever seeing it.
    check(!board.turn({ 2, 0 }) && !board.turn({ 1, 1 }) && !board.turn({ 0, 0 }),
          "snake: a direction that is not one square along an axis is refused");
}

void snakeDiesAtTheWall()
{
    // Straight at the right-hand wall from the middle. Whatever it eats on the
    // way, it dies on the step that would take the head out of the grid, and
    // not one step earlier.
    SnakeBoard board;
    const int startX = board.head().x();
    int steps = 0;
    while (!board.dead() && steps < SnakeBoard::kWidth * 2) {
        ++steps;
        board.step();
    }
    check(board.dead(), "snake: driving at the wall ends the game");
    check(steps == SnakeBoard::kWidth - startX,
          "snake: on the step that leaves the grid, and not before");
}

// GHUB-0436. Wrap has no walls: driving off the right edge comes back in at
// the left, on the same row, alive.
void snakeWrapComesRoundTheEdge()
{
    SnakeBoard board;
    board.setMode(SnakeBoard::Mode::Wrap);
    board.newGame();
    const int row = board.head().y();
    bool crossed = false;
    for (int steps = 0; steps < SnakeBoard::kWidth && !board.over(); ++steps) {
        const QPoint before = board.head();
        board.step();
        crossed = crossed || (before.x() == SnakeBoard::kWidth - 1 && board.head() == QPoint(0, row));
    }
    check(crossed && !board.dead(), "snake wrap: off the right edge, in at the left, still alive");
}

// GHUB-0436. Blocks never trap the snake at its start and never wall food
// off: the starting lane is clear, every open square can be reached from the
// head, and none is a dead end. Checked over many layouts.
void snakeBlocksAreFair()
{
    SnakeBoard board;
    board.setMode(SnakeBoard::Mode::Blocks);
    int laid = 0;
    int fair = 0;
    int clearStart = 0;
    const int kLayouts = 60;
    for (int game = 0; game < kLayouts; ++game) {
        board.newGame();
        laid += board.blocks().empty() ? 0 : 1;
        const QPoint head = board.head();
        // Straight on from the start, and the rows beside it, are open.
        bool lane = true;
        for (int x = head.x() - SnakeBoard::kStartLength; x < SnakeBoard::kWidth; ++x)
            for (int dy = -1; dy <= 1; ++dy)
                lane = lane && !board.blocked(QPoint(x, head.y() + dy));
        clearStart += lane ? 1 : 0;

        const auto open = [&](QPoint p) { return SnakeBoard::inBounds(p) && !board.blocked(p); };
        std::vector<QPoint> todo { head };
        std::vector<bool> seen(std::size_t(SnakeBoard::kWidth * SnakeBoard::kHeight), false);
        seen[std::size_t(head.y() * SnakeBoard::kWidth + head.x())] = true;
        int reached = 1;
        while (!todo.empty()) {
            const QPoint p = todo.back();
            todo.pop_back();
            for (const QPoint d : { QPoint(1, 0), QPoint(-1, 0), QPoint(0, 1), QPoint(0, -1) }) {
                const QPoint n = p + d;
                if (!open(n) || seen[std::size_t(n.y() * SnakeBoard::kWidth + n.x())])
                    continue;
                seen[std::size_t(n.y() * SnakeBoard::kWidth + n.x())] = true;
                ++reached;
                todo.push_back(n);
            }
        }
        bool noDeadEnd = true;
        for (int x = 0; x < SnakeBoard::kWidth; ++x)
            for (int y = 0; y < SnakeBoard::kHeight; ++y) {
                if (!open(QPoint(x, y)))
                    continue;
                int ways = 0;
                for (const QPoint d : { QPoint(1, 0), QPoint(-1, 0), QPoint(0, 1), QPoint(0, -1) })
                    ways += open(QPoint(x, y) + d) ? 1 : 0;
                noDeadEnd = noDeadEnd && ways >= 2;
            }
        const int openSquares = SnakeBoard::kWidth * SnakeBoard::kHeight - int(board.blocks().size());
        if (reached == openSquares && noDeadEnd && !board.blocked(board.food()))
            ++fair;
    }
    std::printf("      snake blocks: %d of %d layouts laid blocks, %d fair, %d with a clear start\n", laid,
                kLayouts, fair, clearStart);
    check(laid == kLayouts, "snake blocks: every game lays blocks");
    check(clearStart == kLayouts, "snake blocks: never on the snake's starting lane");
    check(fair == kLayouts, "snake blocks: every open square is reachable, none a dead end, food never in a block");
}

// GHUB-0436. Bonus: after a few apples a star comes, worth more than an
// apple, and goes again if it is not eaten in time. Played over many seeds
// (GHUB-0454): the deal is otherwise random per run, so a check that holds
// for most boards passed or failed by the run.
void snakeBonusComesAndGoes()
{
    constexpr int kSeeds = 200;
    int comes = 0;
    int freeSquare = 0;
    int goes = 0;
    int eats = 0;
    for (unsigned seed = 1; seed <= unsigned(kSeeds); ++seed) {
        const SeedPin pin(seed);
        SnakeBoard board;
        board.setMode(SnakeBoard::Mode::Bonus);
        board.newGame();
        int apples = 0;
        for (int steps = 0; steps < 3000 && !board.hasBonus() && !board.over(); ++steps) {
            board.turn(board.pilot());
            if (board.step() == SnakeBoard::Step::Ate)
                ++apples;
        }
        if (seed == 1)
            check(board.hasBonus() && board.bonus() == QPoint(8, 17), "snake seed: first star on free square 161");
        comes += board.hasBonus() && apples == SnakeBoard::kApplesPerBonus;
        freeSquare += board.bonusStepsLeft() == SnakeBoard::kBonusSteps && !board.occupies(board.bonus())
            && board.bonus() != board.food();

        // Steers by `cost` of each way that is not straight back, a deadly way
        // costing most.
        const auto steer = [](SnakeBoard& b, const auto& cost) {
            QPoint best = b.pending();
            int bestCost = 1 << 20;
            for (const QPoint d : { QPoint(1, 0), QPoint(0, 1), QPoint(-1, 0), QPoint(0, -1) }) {
                const QPoint n = b.head() + d;
                const bool deadly = !SnakeBoard::inBounds(n) || (b.occupies(n) && n != b.snake().back());
                const int c = (deadly ? 1000 : 0) + cost(n);
                if (d + b.pending() != QPoint(0, 0) && c < bestCost) {
                    bestCost = c;
                    best = d;
                }
            }
            b.turn(best);
        };
        const auto towards = [](QPoint from, QPoint to) { return std::abs(to.x() - from.x()) + std::abs(to.y() - from.y()); };

        // Circle towards the tail. Chasing apples can trap the growing snake
        // before the star's time runs out.
        SnakeBoard leave = board;
        int lasted = 0;
        bool eaten = false;
        while (leave.hasBonus() && !leave.over() && lasted <= SnakeBoard::kBonusSteps) {
            steer(leave, [&](QPoint n) { return (n == leave.bonus() ? 500 : 0) + towards(n, leave.snake().back()); });
            eaten = leave.step() == SnakeBoard::Step::AteBonus || eaten;
            ++lasted;
        }
        goes += !eaten && !leave.hasBonus() && lasted == SnakeBoard::kBonusSteps;

        // Chased, it scores its own points and grows the snake by one. The
        // chase steps round the apple: eating it on the way would add its own
        // points and length.
        const int before = board.score();
        const std::size_t length = board.snake().size();
        SnakeBoard::Step last = SnakeBoard::Step::Moved;
        for (int steps = 0; steps < 200 && board.hasBonus() && !board.over(); ++steps) {
            steer(board, [&](QPoint n) { return (n == board.food() ? 500 : 0) + towards(n, board.bonus()); });
            last = board.step();
        }
        eats += last == SnakeBoard::Step::AteBonus && board.score() == before + SnakeBoard::kBonusScore
            && board.snake().size() == length + 1;
    }
    std::printf("      snake bonus: of %d seeds, a star came %d, on a free square %d, went %d, eaten %d\n", kSeeds,
                comes, freeSquare, goes, eats);
    check(comes == kSeeds, "snake bonus: a star comes after every few apples");
    check(freeSquare == kSeeds, "snake bonus: on a free square, with its full time to run");
    check(goes == kSeeds, "snake bonus: a star left alone goes after its steps run out");
    check(eats == kSeeds, "snake bonus: eating the star scores its points and grows the snake");
}

// GHUB-0435. The pilot steers the shots and the view's tests to the food, so
// it has to get there: ten apples from a fresh board, nearly always.
void snakePilotReachesFood()
{
    // It looks one step ahead, so an unlucky run of apples can shut it in now
    // and then: many games are judged, never one.
    constexpr int kGames = 2000;
    int reached = 0;
    for (int game = 0; game < kGames; ++game) {
        SnakeBoard board;
        int eaten = 0;
        for (int steps = 0; steps < 2000 && eaten < 10 && !board.over(); ++steps) {
            board.turn(board.pilot());
            if (board.step() == SnakeBoard::Step::Ate)
                ++eaten;
        }
        reached += eaten == 10 && !board.dead();
    }
    std::printf("      snake: the pilot ate ten apples in %d games of %d\n", reached, kGames);
    check(reached >= kGames * 9 / 10, "snake: the pilot eats ten apples without crashing, nine games in ten");
}

void snakeFillingTheBoardWins()
{
    // GHUB-0402. Follow one fixed tour of every square, so the snake eats each
    // apple without ever crashing and fills the grid. Rows 0 to 17 snake back
    // and forth over columns 0 to 22, and column 23 is the way back up. The
    // start (head at column 12 on row 9, heading right) already lies on it.
    const auto tour = [](QPoint h) -> QPoint {
        if (h.x() == SnakeBoard::kWidth - 1)
            return h.y() == 0 ? QPoint(-1, 0) : QPoint(0, -1);
        if (h.y() % 2 == 0)
            return h.x() > 0 ? QPoint(-1, 0) : QPoint(0, 1);
        if (h.x() < SnakeBoard::kWidth - 2 || h.y() == SnakeBoard::kHeight - 1)
            return QPoint(1, 0);
        return QPoint(0, 1);
    };
    const int cells = SnakeBoard::kWidth * SnakeBoard::kHeight;
    SnakeBoard board;
    int steps = 0;
    while (!board.dead() && !board.boardFull() && steps < cells * cells) {
        board.turn(tour(board.head()));
        board.step();
        ++steps;
    }
    check(board.boardFull() && !board.dead(), "snake: the tour fills the board without a crash");
    // A full board is the end of the game: stepping on must never kill it.
    for (int i = 0; i < cells * 2 && !board.dead(); ++i) {
        board.turn(tour(board.head()));
        board.step();
    }
    check(!board.dead(), "snake: a snake that fills the board does not die afterwards");
    check(board.won() && board.over(), "snake: filling the board wins the game");
    check(board.step() == SnakeBoard::Step::Won, "snake: and a won game stays won");
}

void snakePlaysByItsOwnRules()
{
    const SeedPin pin(1); // GHUB-0341, tests-05: a FAIL here replays
    // The property check the rules were extracted for. Play a lot of random
    // legal games and, before every single step, work out from the CURRENT
    // position what that step must do. Then take it and hold the core to it.
    std::mt19937 rng(20260825);
    const QPoint kDirs[4] = { { 1, 0 }, { -1, 0 }, { 0, 1 }, { 0, -1 } };

    bool deathAlwaysEarned = true;
    bool lengthAlwaysRight = true;
    bool scoreAlwaysRight = true;
    bool neverOverlaps = true;
    bool alwaysInside = true;
    bool foodAlwaysFree = true;
    int deaths = 0;
    int meals = 0;
    int selfDeaths = 0;
    int longest = 0;

    for (int game = 0; game < 60; ++game) {
        SnakeBoard board;
        for (int move = 0; move < 400 && !board.dead(); ++move) {
            // Mostly steer TOWARDS the food, sometimes at random. A pure
            // random walk almost never eats -- measured, 8 meals in 60 games --
            // so it never grows, never gets long enough to run into itself, and
            // leaves the paths this check exists for untouched. Death is still
            // never avoided: nothing here looks at where the body is.
            QPoint want = kDirs[rng() % 4];
            if (rng() % 100 < 75) {
                const QPoint gap = board.food() - board.head();
                if (gap.x() != 0 && (gap.y() == 0 || (rng() % 2) == 0))
                    want = { gap.x() > 0 ? 1 : -1, 0 };
                else if (gap.y() != 0)
                    want = { 0, gap.y() > 0 ? 1 : -1 };
            }
            board.turn(want);

            const std::deque<QPoint> before = board.snake();
            const QPoint food = board.food();
            const int scoreBefore = board.score();
            const QPoint next = before.front() + board.pending();

            const bool eating = next == food;
            const auto tailEnd = eating ? before.end() : std::prev(before.end());
            const bool shouldDie
                = !SnakeBoard::inBounds(next) || std::find(before.begin(), tailEnd, next) != tailEnd;

            const SnakeBoard::Step result = board.step();

            if ((result == SnakeBoard::Step::Died) != shouldDie)
                deathAlwaysEarned = false;
            if (result == SnakeBoard::Step::Died) {
                ++deaths;
                if (SnakeBoard::inBounds(next))
                    ++selfDeaths;
                continue;
            }
            longest = std::max(longest, int(board.snake().size()));

            if (result == SnakeBoard::Step::Ate) {
                ++meals;
                if (board.snake().size() != before.size() + 1)
                    lengthAlwaysRight = false;
                if (board.score() != scoreBefore + SnakeBoard::kFoodScore)
                    scoreAlwaysRight = false;
            } else {
                if (board.snake().size() != before.size())
                    lengthAlwaysRight = false;
                if (board.score() != scoreBefore)
                    scoreAlwaysRight = false;
            }

            std::vector<QPoint> seen(board.snake().begin(), board.snake().end());
            std::sort(seen.begin(), seen.end(),
                      [](QPoint a, QPoint b) { return std::pair(a.x(), a.y()) < std::pair(b.x(), b.y()); });
            if (std::adjacent_find(seen.begin(), seen.end()) != seen.end())
                neverOverlaps = false;
            for (QPoint p : board.snake())
                alwaysInside = alwaysInside && SnakeBoard::inBounds(p);
            if (!board.boardFull() && board.occupies(board.food()))
                foodAlwaysFree = false;
        }
    }

    std::printf("      snake: 60 games, %d deaths, %d meals, %d of them by running into "
                "itself, longest snake %d\n",
                deaths, meals, selfDeaths, longest);
    check(deaths > 0 && meals > 0, "snake: the random games actually ate and died");
    // Without this the run could be all wall deaths, and the tail-square rule
    // -- the subtlest thing in this file -- would never once be exercised.
    check(selfDeaths > 0, "snake: and some of them died by running into themselves");
    check(deathAlwaysEarned,
          "snake: it dies exactly when it leaves the grid or meets itself, never otherwise");
    check(lengthAlwaysRight, "snake: and grows by one square only when it eats");
    check(scoreAlwaysRight, "snake: scoring ten only when it eats");
    check(neverOverlaps, "snake: no square is ever occupied twice");
    check(alwaysInside, "snake: and no segment is ever outside the walls");
    check(foodAlwaysFree, "snake: food is never left under the snake");
}


// ---------------------------------------------------------------------------
// 2048
//
// Named nowhere in this file until GHUB-0066: the rules lived inside the
// widget, so the self-test could not link them.
// ---------------------------------------------------------------------------

namespace {

// A board built by hand, so a merge can be checked against a position rather
// than hunted for in a real game. Reads row by row, top to bottom.
Twenty48Board boardFrom(const std::array<int, Twenty48Board::kCells>& cells, int score = 0)
{
    Twenty48Board board;
    const bool ok = board.restore(cells, score, false);
    check(ok, "2048: the hand-built position is one the game could reach");
    return board;
}

std::array<int, Twenty48Board::kCells> cellsOf(const Twenty48Board& board)
{
    std::array<int, Twenty48Board::kCells> cells {};
    std::copy_n(board.cells().begin(), cells.size(), cells.begin());
    return cells;
}

} // namespace

// GHUB-0437: a slide says where each tile went, so the view can slide it
// there, and which pairs joined, so it can pop them.
void twenty48SlideReportsItsMoves()
{
    Twenty48Board board = boardFrom({ 2, 2, 0, 4,
                                      0, 0, 0, 0,
                                      0, 0, 0, 0,
                                      0, 0, 0, 0 });
    board.slide(Twenty48Board::Direction::Left);
    const std::vector<Twenty48Board::TileMove>& moves = board.lastMoves();
    const auto has = [&](int from, int to, int value, bool merged) {
        return std::any_of(moves.begin(), moves.end(), [&](const Twenty48Board::TileMove& m) {
            return m.from == from && m.to == to && m.value == value && m.merged == merged;
        });
    };
    std::printf("      2048: %d moves recorded\n", int(moves.size()));
    check(moves.size() == 3 && has(0, 0, 2, true) && has(1, 0, 2, true) && has(3, 1, 4, false),
          "2048: a slide records each tile's square before and after, and the pair that joined");
    board.spawn();
    const int spawned = board.lastSpawn();
    check(spawned >= 2 && spawned < Twenty48Board::kCells && board.cells()[std::size_t(spawned)] != 0,
          "2048: and the square the new tile landed on");
    board.undo();
    check(board.lastMoves().empty() && board.lastSpawn() == -1, "2048: undo leaves nothing to animate");
}

// GHUB-0437: three to six squares a side, each a whole game by the same rules.
void twenty48OtherSizes()
{
    for (const int size : { 3, 5, 6 }) {
        Twenty48Board board;
        board.newGame(size);
        int tiles = 0;
        for (int v : board.cells())
            tiles += v != 0 ? 1 : 0;
        std::mt19937 rng(17u);
        bool legal = true;
        for (int move = 0; move < 400 && board.canMove(); ++move) {
            if (board.slide(Twenty48Board::Direction(rng() % 4)))
                board.spawn();
            for (int v : board.cells())
                legal = legal && Twenty48Board::isTile(v, size);
        }
        std::printf("      2048 %dx%d: score %d after random play\n", size, size, board.score());
        check(board.size() == size && int(board.cells().size()) == size * size && tiles == 2 && legal,
              "2048: a board of another size starts with two tiles and plays by the same rules");
    }
    Twenty48Board board;
    board.newGame(9);
    check(board.size() == Twenty48Board::kMaxSize, "2048: a size past the largest offered is held to it");
    std::vector<int> five(25, 0);
    five[0] = 2;
    check(board.restore(5, five, 0, false) && board.size() == 5, "2048: a five-by-five position restores");
    check(!board.restore(5, std::vector<int>(16, 0), 0, false), "2048: but not with a four-by-four's squares");
    std::vector<int> three(9, 0);
    three[0] = 2048;
    check(!board.restore(3, three, 0, false), "2048: nor a tile a three-by-three could never hold");
}

void twenty48MergesOnce()
{
    section("2048");

    // Four twos in a row become two fours, never an eight. Getting this wrong
    // is the classic 2048 bug and it doubles the player's score.
    Twenty48Board board = boardFrom({ 2, 2, 2, 2,
                                      0, 0, 0, 0,
                                      0, 0, 0, 0,
                                      0, 0, 0, 0 });
    check(board.slide(Twenty48Board::Direction::Left), "2048: a row of four twos moves");
    check(board.at(0, 0) == 4 && board.at(0, 1) == 4 && board.at(0, 2) == 0
              && board.at(0, 3) == 0,
          "2048: and merges into two fours, not one eight");
    check(board.score() == 8, "2048: scoring each merge, so eight rather than sixteen");

    // The merge is front to back, so 4 2 2 makes 4 4 and not 8.
    Twenty48Board pair = boardFrom({ 4, 2, 2, 0,
                                     0, 0, 0, 0,
                                     0, 0, 0, 0,
                                     0, 0, 0, 0 });
    pair.slide(Twenty48Board::Direction::Left);
    check(pair.at(0, 0) == 4 && pair.at(0, 1) == 4,
          "2048: a merge takes the pair it meets first, leaving the four alone");

    // And the merged tile cannot merge again in the same push.
    Twenty48Board chain = boardFrom({ 2, 2, 4, 0,
                                      0, 0, 0, 0,
                                      0, 0, 0, 0,
                                      0, 0, 0, 0 });
    chain.slide(Twenty48Board::Direction::Left);
    check(chain.at(0, 0) == 4 && chain.at(0, 1) == 4,
          "2048: a tile just made by a merge does not merge again in the same push");
}

void twenty48ReachesItsTarget()
{
    // Random play tops out around 256, so the one rule that decides the game
    // has been WON is unreachable that way and needs a position.
    Twenty48Board board = boardFrom({ 1024, 1024, 0, 0,
                                      0, 0, 0, 0,
                                      0, 0, 0, 0,
                                      0, 0, 0, 0 });
    check(!board.reachedTarget(), "2048: two 1024s is not yet the target");
    board.slide(Twenty48Board::Direction::Left);
    check(board.at(0, 0) == Twenty48Board::kTarget && board.reachedTarget(),
          "2048: merging them reaches it, and the board says so");
    // And it stays reached: the game carries on afterwards rather than ending.
    board.slide(Twenty48Board::Direction::Right);
    check(board.reachedTarget(), "2048: which is not forgotten on the next push");
}

// Undo restored the cells and the score and left m_reachedTarget alone, so
// taking back the very move that reached 2048 left the game still believing it
// had been reached -- on a board with no 2048 tile on it (GHUB-0160).
void twenty48UndoTakesBackTheTarget()
{
    Twenty48Board board = boardFrom({ 1024, 1024, 0, 0,
                                      0, 0, 0, 0,
                                      0, 0, 0, 0,
                                      0, 0, 0, 0 });
    check(!board.reachedTarget(), "2048: two 1024s is not yet the target");
    board.slide(Twenty48Board::Direction::Left);
    check(board.reachedTarget(), "2048: merging them reaches it");
    board.undo();
    check(!board.reachedTarget(),
          "2048: and taking that move back takes the target back with it");
    check(board.at(0, 0) == 1024 && board.at(0, 1) == 1024,
          "2048: leaving the two tiles that were there before");
}

void twenty48DeadPushCostsNothing()
{
    // A push that moves nothing must not spawn, must not score and must not
    // bank an undo -- otherwise a dead key hands the player a free tile.
    Twenty48Board board = boardFrom({ 2, 4, 8, 16,
                                      4, 8, 16, 32,
                                      8, 16, 32, 64,
                                      16, 32, 64, 128 });
    const auto before = cellsOf(board);
    check(!board.slide(Twenty48Board::Direction::Left), "2048: a push that moves nothing says so");
    check(cellsOf(board) == before, "2048: and leaves the board exactly as it was");
    check(board.score() == 0, "2048: and scores nothing");
    check(!board.canUndo(), "2048: and banks no undo, so a dead key is not a free tile");
    check(!board.canMove(), "2048: a full board with no equal neighbours is the end of the game");
}

void twenty48UndoStepsBack()
{
    Twenty48Board board = boardFrom({ 2, 2, 0, 0,
                                      0, 0, 0, 0,
                                      0, 0, 0, 0,
                                      0, 0, 0, 0 });
    const auto before = cellsOf(board);
    check(!board.canUndo(), "2048: a restored board offers no undo into a game it never played");
    check(board.slide(Twenty48Board::Direction::Left), "2048: the push moves");
    check(board.canUndo() && board.score() == 4, "2048: which banks an undo and scores");
    board.undo();
    check(cellsOf(board) == before && board.score() == 0,
          "2048: and undo puts back both the board and the score");
    check(!board.canUndo(), "2048: undo does not stack");
}

void twenty48RefusesABoardItCouldNotReach()
{
    Twenty48Board board;
    std::array<int, Twenty48Board::kCells> cells {};
    cells[0] = 3;
    check(!board.restore(cells, 0, false), "2048: a tile that is not a power of two is refused");
    cells[0] = 2;
    check(!board.restore(cells, -1, false), "2048: and so is a negative score");
    std::array<int, Twenty48Board::kCells> empty {};
    check(!board.restore(empty, 0, false), "2048: an empty board is not a game in progress");
    check(board.restore(cells, 0, false), "2048: a board of powers of two is accepted");
}

void twenty48PlaysByItsOwnRules()
{
    const SeedPin pin(1); // GHUB-0341, tests-05: a FAIL here replays
    // Push at random until the board is stuck, many times over, checking after
    // every push that nothing impossible has happened.
    std::mt19937 rng(20260825);
    const Twenty48Board::Direction kDirs[4] = {
        Twenty48Board::Direction::Left, Twenty48Board::Direction::Right,
        Twenty48Board::Direction::Up, Twenty48Board::Direction::Down
    };

    bool tilesAlwaysPowers = true;
    bool scoreNeverFalls = true;
    bool deadPushCostsNothing = true;
    bool endsOnlyWhenStuck = true;
    int games = 0;
    int stuck = 0;
    int highest = 0;

    for (int game = 0; game < 200; ++game) {
        ++games;
        Twenty48Board board;
        int pushes = 0;
        while (board.canMove() && pushes < 2000) {
            ++pushes;
            const auto before = cellsOf(board);
            const int scoreBefore = board.score();
            const Twenty48Board::Direction dir = kDirs[rng() % 4];

            if (!board.slide(dir)) {
                if (cellsOf(board) != before || board.score() != scoreBefore)
                    deadPushCostsNothing = false;
                continue;
            }
            board.spawn();

            if (board.score() < scoreBefore)
                scoreNeverFalls = false;
            for (int v : board.cells()) {
                if (!Twenty48Board::isTile(v))
                    tilesAlwaysPowers = false;
                highest = std::max(highest, v);
            }
        }
        if (!board.canMove()) {
            ++stuck;
            // Stuck means genuinely stuck: no empty square and no equal
            // neighbours anywhere.
            for (int i = 0; i < Twenty48Board::kCells; ++i) {
                if (board.cells()[std::size_t(i)] == 0)
                    endsOnlyWhenStuck = false;
            }
        }
    }

    std::printf("      2048: %d games, %d played to a stuck board, highest tile %d\n", games,
                stuck, highest);
    check(stuck > 0, "2048: the random games actually played themselves out");
    check(tilesAlwaysPowers, "2048: every tile on the board is always a power of two");
    check(scoreNeverFalls, "2048: the score never goes down");
    check(deadPushCostsNothing, "2048: a push that moves nothing changes nothing");
    check(endsOnlyWhenStuck, "2048: the game ends only on a board with no empty square left");
}

// ---------------------------------------------------------------------------
// Noughts and Crosses
// ---------------------------------------------------------------------------

noughts::Board noughtsFrom(const char* rows)
{
    // Nine characters, row by row: X, O, or anything else for empty.
    std::array<noughts::Mark, noughts::kCells> cells {};
    for (int i = 0; i < noughts::kCells; ++i)
        cells[std::size_t(i)] = rows[i] == 'X' ? noughts::Mark::Cross
            : rows[i] == 'O'                   ? noughts::Mark::Nought
                                               : noughts::Mark::Empty;
    noughts::Board board;
    const bool ok = board.restore(cells, noughts::Mark::Cross)
        || board.restore(cells, noughts::Mark::Nought);
    check(ok, "noughts: a test position is one a game could reach");
    return board;
}

void noughtsSeesEveryLine()
{
    using noughts::Mark;
    bool everyLine = true;
    for (const noughts::Line& line : noughts::kLines) {
        // Crosses on the line, and noughts on two cells off it so the counts
        // are ones a game could reach: three crosses, two noughts. Placed in
        // ONE restore, whose answer is checked (tests-07): a lead of two is
        // refused, and ignoring the refusal left no noughts on the board.
        std::array<Mark, noughts::kCells> cells {};
        cells.fill(Mark::Empty);
        for (int cell : line)
            cells[std::size_t(cell)] = Mark::Cross;
        int placed = 0;
        for (int cell = 0; cell < noughts::kCells && placed < 2; ++cell) {
            if (cells[std::size_t(cell)] == Mark::Empty) {
                cells[std::size_t(cell)] = Mark::Nought;
                ++placed;
            }
        }
        noughts::Board board;
        if (!board.restore(cells, Mark::Cross))
            everyLine = false;
        if (board.winner() != Mark::Cross || board.winningLine() != line)
            everyLine = false;
    }
    check(everyLine, "noughts: all eight lines win, and the line drawn is the one that won");

    const noughts::Board drawn = noughtsFrom("XOXXOOOXX");
    check(drawn.full() && drawn.winner() == Mark::Empty && drawn.over(),
          "noughts: a full board with no line is a draw");
    check(!noughtsFrom("XO       ").over(), "noughts: a board with room and no line is not over");

    noughts::Board won = noughtsFrom("XXXOO    ");
    check(!won.play(5, Mark::Nought), "noughts: nobody moves once a line is made");
    noughts::Board taken = noughtsFrom("X        ");
    check(!taken.play(0, Mark::Nought), "noughts: a taken cell refuses a second mark");
    check(taken.toMove(Mark::Cross) == Mark::Nought
              && noughtsFrom("XO       ").toMove(Mark::Cross) == Mark::Cross
              && noughtsFrom("O        ").toMove(Mark::Nought) == Mark::Cross,
          "noughts: whose turn it is follows from who started");
}

void noughtsRefusesABoardNoGameReaches()
{
    using noughts::Mark;
    const auto cellsOf = [](const char* rows) {
        std::array<Mark, noughts::kCells> cells {};
        for (int i = 0; i < noughts::kCells; ++i)
            cells[std::size_t(i)] = rows[i] == 'X' ? Mark::Cross
                : rows[i] == 'O'                   ? Mark::Nought
                                                   : Mark::Empty;
        return cells;
    };
    noughts::Board board;
    check(!board.restore(cellsOf("XX       "), Mark::Cross),
          "noughts: two crosses to no noughts is refused");
    check(!board.restore(cellsOf("O        "), Mark::Cross),
          "noughts: the side that did not start cannot be ahead");
    check(!board.restore(cellsOf("XXXOOO   "), Mark::Cross),
          "noughts: both sides in a row at once is refused");
    check(!board.restore(cellsOf("XXXOO O  "), Mark::Cross),
          "noughts: a move after the winning one is refused");
    std::array<Mark, noughts::kCells> junk = cellsOf("         ");
    junk[4] = Mark(7);
    check(!board.restore(junk, Mark::Cross), "noughts: a mark that is not one is refused");
    check(board.cells() == cellsOf("         "), "noughts: and a refusal leaves the board alone");
    check(board.restore(cellsOf("XO X     "), Mark::Cross),
          "noughts: a position a game reaches is accepted");
}

void noughtsHardTakesAndBlocks()
{
    using noughts::Mark;
    // A win on the table is taken rather than a block or a slower win.
    const std::vector<int> win = noughts::bestMoves(noughtsFrom("XX OO    "), Mark::Cross);
    check(win == std::vector<int> { 2 }, "noughts: hard takes a win that is there");
    // Nothing to win, so it blocks the one line that would lose, and the
    // block holds the draw.
    const std::vector<int> block = noughts::bestMoves(noughtsFrom("OO  X    "), Mark::Cross);
    check(block == std::vector<int> { 2 }, "noughts: hard blocks a line about to be made");
    check(noughts::bestMoves(noughtsFrom("XXXOO    "), Mark::Nought).empty(),
          "noughts: there is no move once the game is over");
}

// The roadmap's promise, proved rather than sampled: the hard level against
// every line of play the other side could choose, with it moving first and
// second, and following EVERY move it counts as best rather than the one a
// seed would pick.
void noughtsHardNeverLoses()
{
    using noughts::Mark;
    int finished = 0;
    int lost = 0;
    int won = 0;
    const std::function<void(const noughts::Board&, Mark, Mark)> play =
        [&](const noughts::Board& board, Mark toMove, Mark hard) {
            if (board.over()) {
                ++finished;
                if (board.winner() == other(hard))
                    ++lost;
                else if (board.winner() == hard)
                    ++won;
                return;
            }
            const std::vector<int> moves =
                toMove == hard ? noughts::bestMoves(board, hard) : board.emptyCells();
            for (int cell : moves) {
                noughts::Board next = board;
                next.play(cell, toMove);
                play(next, other(toMove), hard);
            }
        };
    play(noughts::Board(), Mark::Cross, Mark::Cross);   // hard opens
    play(noughts::Board(), Mark::Cross, Mark::Nought);  // hard replies
    std::printf("      noughts: hard played %d whole games, won %d, lost %d\n", finished, won,
                lost);
    check(finished > 0, "noughts: the search played whole games");
    check(lost == 0, "noughts: hard never loses, whoever starts and whatever the other side plays");
    check(won > 0, "noughts: and it wins when the other side slips");
}

void noughtsEasyMakesMistakes()
{
    using noughts::Mark;
    // Easy against hard, many seeded games, easy opening half of them. Hard
    // never loses, so the question is whether easy ever loses: a level that
    // only ever draws is a second hard level.
    std::mt19937 rng(20261111);
    int easyLost = 0;
    int games = 0;
    for (int game = 0; game < 200; ++game, ++games) {
        noughts::Board board;
        const Mark easy = (game % 2 == 0) ? Mark::Cross : Mark::Nought;
        Mark toMove = Mark::Cross;
        while (!board.over()) {
            const noughts::Level level =
                toMove == easy ? noughts::Level::Easy : noughts::Level::Hard;
            const int cell = noughts::chooseMove(board, toMove, level, rng);
            if (!board.play(cell, toMove))
                break;
            toMove = other(toMove);
        }
        if (board.winner() == other(easy))
            ++easyLost;
    }
    std::printf("      noughts: easy lost %d of %d games against hard\n", easyLost, games);
    check(easyLost > 0, "noughts: easy makes mistakes a player can win from");
    check(easyLost < games, "noughts: and it is not throwing every game");
}

// ---------------------------------------------------------------------------
// Mahjong solitaire (GHUB-0238)
// ---------------------------------------------------------------------------

namespace {

void mahjongHoldsTheWholeSet()
{
    using namespace mahjong;
    using mahjong::Board; // the global Board is Reversi's
    const std::vector<Face> set = fullSet();
    check(int(set.size()) == kTiles, "mahjong: the set is 144 tiles");
    check(int(layout().size()) == kTiles, "mahjong: and the heap has a place for each");

    std::map<int, int> groups;
    for (Face f : set)
        ++groups[matchGroup(f)];
    check(std::all_of(groups.begin(), groups.end(), [](const auto& g) { return g.second % 2 == 0; }),
          "mahjong: every tile has a partner in the set");
    check(groups[kFlowerFirst] == 4 && groups[kSeasonFirst] == 4,
          "mahjong: the four flowers match each other, and so do the four seasons");
    check(matches(kFlowerFirst, kFlowerFirst + 3) && !matches(kFlowerFirst, kSeasonFirst),
          "mahjong: any flower takes any flower, but never a season");
    check(!matches(kCirclesFirst, kBambooFirst) && matches(kWindFirst + 2, kWindFirst + 2),
          "mahjong: a suit tile matches only its twin");

    // No two tiles on one layer overlap, and every upper tile rests on one.
    bool apart = true;
    for (std::size_t i = 0; i < layout().size(); ++i)
        for (std::size_t j = i + 1; j < layout().size(); ++j) {
            const Slot& a = layout()[i];
            const Slot& b = layout()[j];
            if (a.z == b.z && std::abs(a.x - b.x) < 2 && std::abs(a.y - b.y) < 2)
                apart = false;
        }
    check(apart, "mahjong: no two places on one layer overlap");
}

void mahjongFreeMeansUncoveredWithASideOpen()
{
    using namespace mahjong;
    using mahjong::Board; // the global Board is Reversi's
    std::mt19937 rng(7);
    Board board;
    board.deal(rng);
    // Slot 0 is the bottom layer's top-left corner; slot 1 is beside it.
    check(board.isFree(0), "mahjong: a corner tile with nothing on it is free");
    check(board.uncovered(1) && !board.sideOpen(1) && !board.isFree(1),
          "mahjong: the tile beside it is held by the tiles either side");
    const int top = kTiles - 1;
    int under = -1;
    for (int i = 0; i < kTiles; ++i) {
        const Slot& s = layout()[std::size_t(i)];
        const Slot& t = layout()[std::size_t(top)];
        if (s.z == t.z - 1 && std::abs(s.x - t.x) < 2 && std::abs(s.y - t.y) < 2)
            under = i;
    }
    check(under >= 0 && !board.uncovered(under), "mahjong: a tile with one lying on it is held");

    // A free pair that does not match is refused, and so is a held tile.
    const std::vector<Pair> pairs = board.freePairs();
    check(!pairs.empty(), "mahjong: a fresh heap has a pair to take");
    const auto [a, b] = pairs.front();
    // The held tile has to be the same face as a: refused only for being held, not
    // for failing to match (GHUB-0340, mahjong-44).
    int heldMatch = -1;
    for (int i = 0; i < kTiles && heldMatch < 0; ++i)
        if (i != a && !board.isFree(i) && matches(board.at(i), board.at(a)))
            heldMatch = i;
    check(heldMatch >= 0, "mahjong: a fresh heap holds a tile matching the free one");
    check(heldMatch >= 0 && !board.take(a, heldMatch), "mahjong: a held tile cannot be taken");
    check(!board.take(a, a), "mahjong: nor one tile twice");
    int other = -1;
    for (int i = 0; i < kTiles; ++i)
        if (board.isFree(i) && !matches(board.at(i), board.at(a)))
            other = i;
    check(other >= 0 && !board.take(a, other), "mahjong: two free tiles that differ are refused");
    check(board.remaining() == kTiles, "mahjong: and a refusal takes nothing");
    check(board.take(a, b) && board.remaining() == kTiles - 2, "mahjong: a free matching pair goes");
}

void mahjongEveryDealClears()
{
    using namespace mahjong;
    using mahjong::Board; // the global Board is Reversi's
    // The promise the roadmap makes: no deal is stuck through bad luck alone.
    // Each deal's own clearing is played back through take(), the player's
    // rule, so a solution the rules would refuse fails here.
    std::vector<Face> expected = fullSet();
    std::sort(expected.begin(), expected.end());
    int cleared = 0;
    int whole = 0;
    const int deals = 300;
    for (int seed = 1; seed <= deals; ++seed) {
        std::mt19937 rng { std::uint32_t(seed) };
        Board board;
        board.deal(rng);
        std::vector<Face> faces(board.faces().begin(), board.faces().end());
        std::sort(faces.begin(), faces.end());
        if (faces == expected)
            ++whole;
        bool ok = int(board.solution().size()) == kTiles / 2;
        for (const auto& [a, b] : board.solution())
            ok = ok && board.take(a, b);
        if (ok && board.cleared())
            ++cleared;
    }
    check(whole == deals, "mahjong: every deal lays out the whole set");
    check(cleared == deals, "mahjong: every deal clears, played by the rules");

    std::mt19937 one(42);
    std::mt19937 two(42);
    Board first;
    Board second;
    first.deal(one);
    second.deal(two);
    check(first.faces() == second.faces(), "mahjong: one seed deals one heap");
}

// GHUB-0442: every shape holds the whole set on the same footprint as the
// first, so the tiles are no smaller, and every deal of it clears.
void mahjongEveryShapeHoldsTheSetAndClears()
{
    using namespace mahjong;
    using mahjong::Board; // the global Board is Reversi's
    check(kShapes >= 4, "mahjong shapes: several to choose from");
    for (int i = 0; i < kShapes; ++i) {
        const HeapShape shape = HeapShape(i);
        const std::string name = "mahjong shape " + std::to_string(i) + ": ";
        const std::vector<Slot>& places = layout(shape);
        check(int(places.size()) == kTiles, (name + "a place for every tile").c_str());
        check(layoutWidth(shape) <= layoutWidth(HeapShape::Steps) && layoutHeight(shape) <= layoutHeight(HeapShape::Steps),
              (name + "no wider or taller than the first, so its tiles are as large").c_str());
        bool apart = true;
        bool resting = true;
        bool ordered = true;
        for (std::size_t a = 0; a < places.size(); ++a) {
            const Slot& s = places[a];
            bool under = s.z == 0;
            for (std::size_t b = 0; b < places.size(); ++b) {
                const Slot& t = places[b];
                const bool overlap = std::abs(s.x - t.x) < 2 && std::abs(s.y - t.y) < 2;
                if (b > a && t.z == s.z && overlap)
                    apart = false;
                if (t.z == s.z - 1 && overlap)
                    under = true;
            }
            resting = resting && under;
            if (a > 0) {
                const Slot& p = places[a - 1];
                ordered = ordered && std::tie(p.z, p.y, p.x) < std::tie(s.z, s.y, s.x);
            }
        }
        check(apart, (name + "no two places on one layer overlap").c_str());
        check(resting, (name + "every raised tile rests on one below").c_str());
        check(ordered, (name + "places are in drawing order: layer, row, column").c_str());

        int cleared = 0;
        const int deals = 60;
        for (int seed = 1; seed <= deals; ++seed) {
            std::mt19937 rng { std::uint32_t(seed) };
            Board board;
            board.deal(rng, shape);
            bool ok = board.shape() == shape && int(board.solution().size()) == kTiles / 2;
            for (const auto& [a, b] : board.solution())
                ok = ok && board.take(a, b);
            if (ok && board.cleared())
                ++cleared;
        }
        check(cleared == deals, (name + "every deal clears, played by the rules").c_str());

        std::mt19937 rng(5);
        Board dealt;
        dealt.deal(rng, shape);
        Board back;
        check(back.restore(dealt.faces(), shape) && back.shape() == shape && back.freePairs() == dealt.freePairs(),
              (name + "a dealt heap restores onto the same shape").c_str());
    }
}

void mahjongShuffleKeepsTheTilesAndClears()
{
    using namespace mahjong;
    using mahjong::Board; // the global Board is Reversi's
    int cleared = 0;
    int kept = 0;
    const int deals = 100;
    for (int seed = 1; seed <= deals; ++seed) {
        std::mt19937 rng { std::uint32_t(seed) };
        Board board;
        board.deal(rng);
        // Part-way through, the way a player would be when they ask for it.
        const std::vector<Pair> path = board.solution();
        for (std::size_t i = 0; i < std::size_t(10 + seed % 50); ++i)
            board.take(path[i].first, path[i].second);
        const std::array<Face, kTiles> before = board.faces();
        if (!board.reshuffle(rng))
            continue;
        std::vector<Face> was;
        std::vector<Face> now;
        bool samePlaces = true;
        for (int i = 0; i < kTiles; ++i) {
            samePlaces = samePlaces && (before[std::size_t(i)] != 0) == board.present(i);
            if (before[std::size_t(i)] != 0)
                was.push_back(before[std::size_t(i)]);
            if (board.present(i))
                now.push_back(board.at(i));
        }
        std::sort(was.begin(), was.end());
        std::sort(now.begin(), now.end());
        if (samePlaces && was == now)
            ++kept;
        bool ok = true;
        for (const auto& [a, b] : board.solution())
            ok = ok && board.take(a, b);
        if (ok && board.cleared())
            ++cleared;
    }
    check(kept == deals, "mahjong: a shuffle keeps the same tiles in the same places");
    check(cleared == deals, "mahjong: and leaves a heap that clears");

    // Two tiles, one on the other: no shuffle can help, and none is pretended.
    // Slot 72 is the second layer's first place, lying on slot 13 alone.
    check(layout()[72].z == 1 && layout()[72].x == layout()[13].x
              && layout()[72].y == layout()[13].y,
          "mahjong: slot 72 lies on slot 13, as the check below assumes");
    Board stuck;
    std::array<Face, kTiles> stack {};
    stack[13] = 5;
    stack[72] = 5;
    std::mt19937 rng(3);
    check(stuck.restore(stack, HeapShape::Steps) && stuck.freePairs().empty() && !stuck.reshuffle(rng)
              && stuck.faces() == stack,
          "mahjong: a stack of two cannot be shuffled free, and the board is left alone");
    Board pair;
    std::array<Face, kTiles> two {};
    two[0] = 5;
    two[1] = 5;
    check(pair.restore(two, HeapShape::Steps), "mahjong: two tiles side by side restore");
    check(pair.isFree(0) && pair.isFree(1) && pair.take(0, 1),
          "mahjong: and with no third tile beside them both are free");
}

void mahjongRefusesABoardNoGameReaches()
{
    using namespace mahjong;
    using mahjong::Board; // the global Board is Reversi's
    std::mt19937 rng(11);
    Board dealt;
    dealt.deal(rng);
    Board board;
    check(board.restore(dealt.faces(), HeapShape::Steps), "mahjong: a dealt heap restores");

    std::array<Face, kTiles> bad = dealt.faces();
    bad[0] = kLastFace + 1;
    check(!board.restore(bad, HeapShape::Steps), "mahjong: a face that is not a tile is refused");

    bad = dealt.faces();
    bad[0] = 0; // one tile gone, its partner still there
    check(!board.restore(bad, HeapShape::Steps), "mahjong: a tile whose partner is gone is refused");

    // Take a pair out from under the top layer: what lay on it is floating.
    bad = dealt.faces();
    const Slot& top = layout()[kTiles - 1];
    std::vector<int> under;
    for (int i = 0; i < kTiles; ++i) {
        const Slot& s = layout()[std::size_t(i)];
        if (s.z == top.z - 1 && std::abs(s.x - top.x) < 2 && std::abs(s.y - top.y) < 2)
            under.push_back(i);
    }
    // Swap two faces so one matching pair sits under the top tile, then empty it.
    const Face f = bad[std::size_t(under.front())];
    int partner = -1;
    for (int i = 0; i < kTiles; ++i)
        if (i != under.front() && matches(bad[std::size_t(i)], f))
            partner = i;
    bad[std::size_t(under.front())] = 0;
    bad[std::size_t(partner)] = 0;
    check(!board.restore(bad, HeapShape::Steps), "mahjong: a tile lying on an empty place is refused");

    std::array<Face, kTiles> five {};
    for (int i = 0; i < 6; ++i)
        five[std::size_t(i)] = kCirclesFirst;
    check(!board.restore(five, HeapShape::Steps), "mahjong: more of a tile than the set holds is refused");
    check(board.faces() == dealt.faces(), "mahjong: and a refusal leaves the board alone");
}

// ---------------------------------------------------------------------------
// Four-player Mahjong (GHUB-0239)
//
// The rules the spec's § 5 puts here. Each set-up hand is built tile by tile
// with Hand::arranged, so a check isolates the one rule it names.
// ---------------------------------------------------------------------------

namespace mj {

using mahjong::Face;

Face C(int n) { return Face(mahjong::kCirclesFirst + n - 1); }
Face B(int n) { return Face(mahjong::kBambooFirst + n - 1); }
Face D(int n) { return Face(mahjong::kCharactersFirst + n - 1); }
Face W(int n) { return Face(mahjong::kWindFirst + n - 1); }
Face Dr(int n) { return Face(mahjong::kDragonFirst + n - 1); }
Face F(int n) { return Face(mahjong::kFlowerFirst + n - 1); }
Face S(int n) { return Face(mahjong::kSeasonFirst + n - 1); }

std::vector<Face> tiles(std::initializer_list<std::pair<Face, int>> runs)
{
    std::vector<Face> out;
    for (const auto& [face, count] : runs)
        out.insert(out.end(), std::size_t(count), face);
    return out;
}

const mahjong::RuleSet& hk()
{
    return mahjong::ruleSet(mahjong::RuleSetId::HongKong);
}

bool offers(const mahjong::Hand& h, int seat, mahjong::Action action)
{
    for (const mahjong::Move& m : h.legalMoves(seat))
        if (m.action == action)
            return true;
    return false;
}

// Every seat still to answer a claim says Pass.
void passAll(mahjong::Hand& h)
{
    for (int s : h.waitingOn())
        h.play({ std::uint8_t(s), mahjong::Action::Pass, 0, 0 });
}

bool holdsTheWholeSet(const mahjong::Hand& h)
{
    std::vector<Face> all = h.everyTile();
    std::vector<Face> set = mahjong::fullSet();
    if (!h.rules().bonusTilesInPlay())
        set.erase(std::remove_if(set.begin(), set.end(), [](Face t) { return t >= mahjong::kFlowerFirst; }),
                  set.end());
    std::sort(all.begin(), all.end());
    std::sort(set.begin(), set.end());
    return all == set;
}

// Plays one move for whoever is to act, as the computer would. Returns false
// when there is nobody to ask.
bool playOne(mahjong::Game& g)
{
    const mahjong::Hand* h = g.hand();
    if (h->phase() == mahjong::Phase::Turn)
        return g.play(mahjong::chooseMove(*h, h->toMove()));
    const std::vector<int> waiting = h->waitingOn();
    if (waiting.empty())
        return false;
    return g.play(mahjong::chooseMove(*h, waiting.front()));
}

struct GameRun {
    bool ended = false;
    bool tilesHeld = true;
    bool zeroSum = true;
    bool dealMoved = true;
    bool minimumKept = true;
    int hands = 0;
    int won = 0;
    // GHUB-0244: the dead wall left at each drawn hand, the totals and the
    // sticks kept whole, the riichi declared, and where the game ended.
    bool deadWallKept = true;
    bool pointsKept = true;
    bool sticksShared = true;
    bool wentBelowZero = false;
    int riichi = 0;
    int dealsPassed = 0;
    int lastWind = 0;
};

// The tiles still in the wall, the dead wall among them.
int undrawn(const mahjong::Hand& h)
{
    std::size_t held = 0;
    for (int s = 0; s < mahjong::kSeats; ++s) {
        const mahjong::SeatTiles& t = h.seat(s);
        held += t.concealed.size() + t.bonus.size() + t.pool.size();
        for (const mahjong::Meld& m : t.melds)
            held += m.kind == mahjong::SetKind::Kong ? 4 : 3;
    }
    return int(h.everyTile().size() - held) - (h.offered() != 0 ? 1 : 0);
}

// A whole game, four computer seats, checking INV-1, INV-6 and INV-9 as it
// goes -- and GHUB-0243's INV-8, INV-9 and INV-11 under Chinese Official.
GameRun playGame(mahjong::Length length, std::uint32_t seed,
                 mahjong::RuleSetId rules = mahjong::RuleSetId::HongKong)
{
    GameRun run;
    const mahjong::RuleSet& set = mahjong::ruleSet(rules);
    mahjong::Game g(rules, length);
    for (int hand = 0; hand < 200 && !g.over(); ++hand) {
        const int dealer = g.dealer();
        const int passed = g.dealsPassed();
        g.startHand(seed * 1000u + std::uint32_t(hand));
        run.tilesHeld = run.tilesHeld && holdsTheWholeSet(*g.hand());
        for (int step = 0; step < 2000 && g.handInPlay(); ++step) {
            if (!playOne(g))
                break;
            if (!holdsTheWholeSet(*g.hand()))
                run.tilesHeld = false;
        }
        if (g.handInPlay())
            return run; // a hand that never ends
        ++run.hands;
        const mahjong::HandResult& r = g.results().back();
        int sum = 0;
        for (int p : r.payments)
            sum += p;
        // A riichi stake leaves the seats for the table, and sticks taken
        // come back: the payments sum to what the table lost.
        run.zeroSum = run.zeroSum && sum + r.sticksAfter - g.hand()->start().sticks == 0;
        bool dealerWon = false;
        if (!r.drawn) {
            ++run.won;
            run.minimumKept = run.minimumKept && r.score.qualifying >= set.minimumToWin();
            dealerWon = r.win.winner == dealer;
            for (const auto& other : r.alsoWon) {
                run.minimumKept = run.minimumKept && other.second.qualifying >= set.minimumToWin();
                dealerWon = dealerWon || other.first.winner == dealer;
            }
        } else {
            run.deadWallKept = run.deadWallKept && undrawn(*g.hand()) == set.table().deadWall;
        }
        for (const mahjong::Move& m : g.hand()->moves())
            run.riichi += m.action == mahjong::Action::Riichi ? 1 : 0;
        int points = g.sticks();
        for (int t : g.totals()) {
            points += t;
            run.wentBelowZero = run.wentBelowZero || t < 0;
        }
        const int whole = set.table().startingPoints * mahjong::kSeats;
        if (!g.over())
            run.pointsKept = run.pointsKept && points == whole;
        else // the sticks left are shared out, a tie rounding down
            run.sticksShared = g.sticks() == 0 && points <= whole && points > whole - 1000;
        run.lastWind = g.hand()->prevailingWind();
        mahjong::HandEnd end;
        end.drawn = r.drawn;
        end.dealerWon = dealerWon;
        end.dealerReady = r.drawn && r.ready[std::size_t(dealer)];
        const bool keeps = set.dealerKeepsDeal(end);
        run.dealMoved = run.dealMoved
            && (keeps ? g.dealer() == dealer && g.dealsPassed() == passed
                      : g.dealer() == (dealer + 1) % 4 && g.dealsPassed() == passed + 1)
            && g.prevailingWind() == std::min(4, g.dealsPassed() / 4 + 1);
    }
    run.ended = g.over();
    run.dealsPassed = g.dealsPassed();
    return run;
}

} // namespace mj

// INV-1, INV-6, INV-9 and INV-15: whole games between four computer seats.
void mahjongTableGamesEnd()
{
    using namespace mj;
    int hands = 0;
    int won = 0;
    bool ended = true;
    bool held = true;
    bool zero = true;
    bool dealt = true;
    bool minimum = true;
    // One property over six games folds to a single bool, so a failure used to
    // say which rule broke and not which game: name the seed (GHUB-0340, mahjong-43).
    const auto fold = [](bool& all, bool ok, const char* what, std::uint32_t seed) {
        if (!ok)
            std::printf("      mahjong table: %s failed on seed %u\n", what, unsigned(seed));
        all = all && ok;
    };
    for (std::uint32_t seed = 1; seed <= 6; ++seed) {
        const GameRun r = playGame(mahjong::Length::EastRound, seed);
        hands += r.hands;
        won += r.won;
        fold(ended, r.ended, "ended", seed);
        fold(held, r.tilesHeld, "tilesHeld", seed);
        fold(zero, r.zeroSum, "zeroSum", seed);
        fold(dealt, r.dealMoved, "dealMoved", seed);
        fold(minimum, r.minimumKept, "minimumKept", seed);
    }
    std::printf("      mahjong: %d of %d hands won across six East rounds\n", won, hands);
    check(ended, "mahjong table: every East round between computers ends (INV-15)");
    check(minimum, "mahjong table: and every win in them is worth at least 3 fan (INV-15)");
    check(hands > 0 && won * 5 >= hands, "mahjong table: at least one hand in five is won (INV-15)");
    check(held, "mahjong table: every tile is somewhere, once, after every move (INV-1)");
    check(zero, "mahjong table: every hand's payments sum to zero (INV-6)");
    check(dealt, "mahjong table: the deal passes only when the dealer does not win (INV-9)");

    bool fullEnded = true;
    bool fullDealt = true;
    int fullHands = 0;
    for (std::uint32_t seed = 11; seed <= 12; ++seed) {
        const GameRun r = playGame(mahjong::Length::FullGame, seed);
        fold(fullEnded, r.ended, "ended", seed);
        fold(fullDealt, r.dealMoved, "dealMoved", seed);
        fold(fullDealt, r.tilesHeld, "tilesHeld", seed);
        fold(fullDealt, r.zeroSum, "zeroSum", seed);
        fullHands += r.hands;
        fold(fullEnded, r.hands >= 16, "sixteen hands", seed);   // each game alone, not the two summed
    }
    check(fullEnded && fullHands >= 32,
          "mahjong table: a full game of four winds ends, after sixteen hands or more (INV-9)");
    check(fullDealt, "mahjong table: and the wind moves on every fourth pass of the deal (INV-9)");
}

// A hand keeps the seat to move's legal moves once worked out, since the table
// reads them well over a hundred times a paint (GHUB-0351). What it keeps must
// always be what working them out afresh gives. A copy of a hand keeps
// nothing, so a copy taken at each step is the fresh answer to hold it to.
// Riichi, because that is where the turn's list is dearest and offers riichi.
void mahjongKeptTurnMovesAreFresh()
{
    bool same = true;
    int turns = 0;
    bool offeredRiichi = false;
    for (std::uint32_t seed = 1; seed <= 3; ++seed) {
        mahjong::Game g(mahjong::RuleSetId::JapaneseRiichi, mahjong::Length::FullGame);
        for (int hand = 0; hand < 3 && !g.over(); ++hand) {
            g.startHand(seed * 100u + std::uint32_t(hand));
            for (int step = 0; step < 2000 && g.handInPlay(); ++step) {
                const mahjong::Hand& h = *g.hand();
                for (int s = 0; s < mahjong::kSeats; ++s) {
                    const std::vector<mahjong::Move> first = h.legalMoves(s);
                    const mahjong::Hand fresh = h;
                    if (first != fresh.legalMoves(s) || h.legalMoves(s) != fresh.legalMoves(s))
                        same = false;
                }
                if (h.phase() == mahjong::Phase::Turn) {
                    ++turns;
                    for (const mahjong::Move& m : h.legalMoves(h.toMove()))
                        offeredRiichi = offeredRiichi || m.action == mahjong::Action::Riichi;
                }
                const int seat = h.phase() == mahjong::Phase::Turn ? h.toMove() : h.waitingOn().front();
                g.play(mahjong::chooseMove(h, seat));
            }
        }
    }
    std::printf("      mahjong: kept moves checked on %d turns\n", turns);
    check(same && turns > 100 && offeredRiichi,
          "mahjong table: the legal moves a hand keeps are the ones worked out afresh, every step");
}

// INV-2: Win, then Kong or Pung, then Chow; two wins go to the first seat
// after the discarder.
void mahjongTableClaimsInOrder()
{
    using namespace mj;
    using mahjong::Action;
    {
        // Seat 1 can chow the Five of Circles, seat 3 can pung it.
        const std::array<std::vector<Face>, 4> hands { {
            tiles({ { C(5), 1 }, { B(1), 3 }, { B(4), 3 }, { D(1), 3 }, { D(4), 3 }, { W(4), 1 } }),
            tiles({ { C(4), 1 }, { C(6), 1 }, { B(2), 1 }, { B(8), 1 }, { D(2), 1 }, { D(8), 1 },
                    { W(1), 1 }, { W(2), 1 }, { W(3), 1 }, { Dr(1), 1 }, { Dr(2), 1 }, { Dr(3), 1 },
                    { B(5), 1 } }),
            tiles({ { B(7), 1 }, { D(7), 1 }, { B(3), 1 }, { D(3), 1 }, { D(5), 1 }, { B(9), 1 },
                    { D(9), 1 }, { C(1), 1 }, { C(9), 1 }, { W(1), 1 }, { W(2), 1 }, { W(3), 1 },
                    { Dr(1), 1 } }),
            tiles({ { C(5), 2 }, { B(6), 1 }, { D(6), 1 }, { C(2), 1 }, { C(8), 1 }, { B(9), 1 },
                    { D(9), 1 }, { C(1), 1 }, { C(9), 1 }, { Dr(2), 1 }, { Dr(3), 1 }, { W(4), 1 } }),
        } };
        mahjong::Hand h = mahjong::Hand::arranged(hk(), hands, tiles({ { C(3), 10 } }), 0, 0, 1);
        check(h.play({ 0, Action::Discard, C(5), 0 }), "mahjong table: the set-up discard is played");
        check(offers(h, 1, Action::Chow) && offers(h, 3, Action::Pung),
              "mahjong table: seat 1 may chow it and seat 3 may pung it, each alone");
        h.play({ 1, Action::Chow, C(5), std::uint8_t(C(4)) });
        h.play({ 3, Action::Pung, C(5), 0 });
        check(h.toMove() == 3 && !h.seat(3).melds.empty() && h.seat(3).melds.back().kind == mahjong::SetKind::Pung,
              "mahjong table: the pung beats the chow (INV-2)");
        check(h.seat(1).melds.empty(), "mahjong table: and the chow is not made");
    }
    {
        // Seats 2 and 3 both win on the Five of Diamonds.
        const std::array<std::vector<Face>, 4> hands { {
            tiles({ { D(5), 1 }, { B(1), 3 }, { B(4), 3 }, { C(1), 3 }, { C(4), 3 }, { W(4), 1 } }),
            tiles({ { B(7), 1 }, { C(8), 1 }, { B(2), 1 }, { B(8), 1 }, { C(2), 1 }, { C(6), 1 },
                    { W(4), 1 }, { W(2), 1 }, { W(3), 1 }, { Dr(3), 1 }, { B(5), 1 },
                    { C(9), 1 }, { B(9), 1 } }),
            tiles({ { D(1), 2 }, { D(2), 2 }, { D(3), 2 }, { D(7), 1 }, { D(8), 1 }, { D(9), 4 },
                    { D(5), 1 } }),
            tiles({ { W(1), 3 }, { W(2), 3 }, { Dr(1), 3 }, { Dr(2), 3 }, { D(5), 1 } }),
        } };
        mahjong::Hand h = mahjong::Hand::arranged(hk(), hands, tiles({ { C(3), 10 } }), 0, 0, 1);
        h.play({ 0, Action::Discard, D(5), 0 });
        check(offers(h, 2, Action::Win) && offers(h, 3, Action::Win),
              "mahjong table: seats 2 and 3 may each win on the discard");
        // Seat 3 answers first; the order of answering decides nothing.
        h.play({ 3, Action::Win, D(5), 0 });
        h.play({ 2, Action::Win, D(5), 0 });
        check(h.phase() == mahjong::Phase::Over && h.result().win.winner == 2
                  && h.result().alsoWon.empty(),
              "mahjong table: two wins go to the first seat after the discarder (INV-2)");
    }
}

// INV-3: only the seat after the discarder may chow.
void mahjongTableOnlyTheNextSeatChows()
{
    using namespace mj;
    using mahjong::Action;
    const auto table = [](int chower) {
        std::array<std::vector<Face>, 4> hands { {
            tiles({ { C(5), 1 }, { B(1), 3 }, { B(4), 3 }, { D(1), 3 }, { D(4), 3 }, { W(4), 1 } }),
            tiles({ { B(7), 1 }, { D(7), 1 }, { B(3), 1 }, { D(3), 1 }, { D(5), 1 }, { B(9), 1 },
                    { D(9), 1 }, { C(1), 1 }, { C(9), 1 }, { W(1), 1 }, { W(2), 1 }, { W(3), 1 },
                    { Dr(1), 1 } }),
            {},
            tiles({ { B(6), 1 }, { D(6), 1 }, { C(2), 1 }, { C(8), 1 }, { B(9), 1 }, { D(8), 1 },
                    { C(1), 1 }, { C(9), 1 }, { Dr(2), 1 }, { Dr(3), 1 }, { W(4), 1 }, { B(2), 1 },
                    { D(2), 1 } }),
        } };
        // The chower holds the Four and Six of Circles beside the same junk.
        hands[2] = hands[std::size_t(chower)];
        hands[std::size_t(chower)] =
            tiles({ { C(4), 1 }, { C(6), 1 }, { B(2), 1 }, { B(8), 1 }, { D(2), 1 }, { D(8), 1 },
                    { W(1), 1 }, { W(2), 1 }, { W(3), 1 }, { Dr(1), 1 }, { Dr(2), 1 }, { Dr(3), 1 },
                    { B(5), 1 } });
        mahjong::Hand h = mahjong::Hand::arranged(hk(), hands, tiles({ { C(3), 10 } }), 0, 0, 1);
        h.play({ 0, Action::Discard, C(5), 0 });
        return h;
    };
    check(offers(table(1), 1, Action::Chow), "mahjong table: the next seat is offered the chow");
    check(!offers(table(2), 2, Action::Chow), "mahjong table: the seat across is not (INV-3)");
}

// INV-4: a complete hand below the minimum cannot win.
void mahjongTableMinimumToWin()
{
    using namespace mj;
    using mahjong::Action;
    // Seat 1, South, all chows on a pair that scores nothing, waiting on the
    // Five or Eight of Circles.
    const std::vector<Face> waiting = tiles({ { C(1), 1 }, { C(2), 1 }, { C(3), 1 }, { B(4), 1 }, { B(5), 1 },
                                              { B(6), 1 }, { D(7), 1 }, { D(8), 1 }, { D(9), 1 },
                                              { C(6), 1 }, { C(7), 1 }, { B(2), 2 } });
    const std::vector<Face> junk = tiles({ { D(1), 3 }, { B(9), 3 }, { W(3), 1 }, { Dr(3), 1 }, { D(4), 1 },
                                           { W(2), 1 }, { C(5), 1 }, { W(4), 1 }, { Dr(1), 1 }, { Dr(2), 1 } });
    {
        // A flower not its own: won on the discard it is 2 fan.
        std::vector<Face> withFlower = waiting;
        withFlower.push_back(F(3));
        std::array<std::vector<Face>, 4> hands { { junk, withFlower, {}, {} } };
        mahjong::Hand h = mahjong::Hand::arranged(hk(), hands, tiles({ { C(3), 10 } }), 0, 0, 1);
        const auto w = h.winOn(1, C(5), 0, false);
        check(w && w->second.total == 2,
              "mahjong table: complete on the Five of Circles, with a flower not its own it is 2 fan");
        h.play({ 0, Action::Discard, C(5), 0 });
        check(!offers(h, 1, Action::Win), "mahjong table: so Win is not offered for it (INV-4)");
        check(!h.play({ 1, Action::Win, C(5), 0 }), "mahjong table: and a Win played anyway is refused");
    }
    {
        // No flower, self-drawn: 3 fan, and it may win.
        std::array<std::vector<Face>, 4> hands { { junk, waiting, {}, {} } };
        mahjong::Hand h = mahjong::Hand::arranged(hk(), hands, tiles({ { C(5), 1 }, { C(3), 10 } }), 0, 0, 1);
        h.play({ 0, Action::Discard, W(4), 0 });
        passAll(h);
        const auto w = h.winFor(1);
        check(h.toMove() == 1 && w && w->second.total == 3 && offers(h, 1, Action::Win),
              "mahjong table: self-drawn with no flower it is worth 3 and may win (INV-4)");
    }
}

// INV-5: the fan list, one hand per line.
void mahjongTableFanList()
{
    using namespace mj;
    using mahjong::Fan;
    using mahjong::Meld;
    using mahjong::SetKind;
    struct Fixture {
        const char* name;
        Fan fan;
        int value;
        std::vector<Face> concealed;
        std::vector<Meld> melds;
        std::function<void(mahjong::WinContext&)> how;
    };
    // South's hand in an East round, won on a discard from seat 0, holding a
    // flower not its own -- unless a fixture says otherwise.
    const auto plain = [](mahjong::WinContext&) {};
    const std::vector<Face> chows = tiles({ { C(1), 1 }, { C(2), 1 }, { C(3), 1 }, { B(4), 1 }, { B(5), 1 },
                                            { B(6), 1 }, { D(7), 1 }, { D(8), 1 }, { D(9), 1 },
                                            { C(5), 1 }, { C(6), 1 }, { C(7), 1 }, { B(2), 2 } });
    const std::vector<Fixture> fixtures {
        { "Self-drawn", Fan::SelfDrawn, 1, chows, {}, [](auto& w) { w.selfDrawn = true; w.payer = -1; } },
        { "Concealed hand", Fan::ConcealedHand, 1, chows, {}, plain },
        { "No flowers or seasons", Fan::NoBonusTiles, 1, chows, {}, [](auto& w) { w.bonus.clear(); } },
        { "Own flower", Fan::OwnFlower, 1, chows, {}, [](auto& w) { w.bonus = { F(2) }; } },
        { "Own season", Fan::OwnSeason, 1, chows, {}, [](auto& w) { w.bonus = { S(2) }; } },
        { "All four flowers", Fan::AllFourFlowers, 2, chows, {},
          [](auto& w) { w.bonus = { F(1), F(2), F(3), F(4) }; } },
        { "All four seasons", Fan::AllFourSeasons, 2, chows, {},
          [](auto& w) { w.bonus = { S(1), S(2), S(3), S(4) }; } },
        { "All chows", Fan::AllChows, 1, chows, {}, plain },
        { "Pung of a dragon", Fan::DragonPung, 1,
          tiles({ { Dr(1), 3 }, { C(1), 1 }, { C(2), 1 }, { C(3), 1 }, { B(4), 1 }, { B(5), 1 },
                  { B(6), 1 }, { D(7), 1 }, { D(8), 1 }, { D(9), 1 }, { B(2), 2 } }),
          {}, plain },
        { "Pung of your seat wind", Fan::SeatWindPung, 1,
          tiles({ { W(2), 3 }, { C(1), 1 }, { C(2), 1 }, { C(3), 1 }, { B(4), 1 }, { B(5), 1 },
                  { B(6), 1 }, { D(7), 1 }, { D(8), 1 }, { D(9), 1 }, { B(2), 2 } }),
          {}, plain },
        { "Pung of the prevailing wind", Fan::PrevailingWindPung, 1,
          tiles({ { W(1), 3 }, { C(1), 1 }, { C(2), 1 }, { C(3), 1 }, { B(4), 1 }, { B(5), 1 },
                  { B(6), 1 }, { D(7), 1 }, { D(8), 1 }, { D(9), 1 }, { B(2), 2 } }),
          {}, plain },
        { "Last tile of the wall", Fan::LastTile, 1, chows, {}, [](auto& w) { w.lastTile = true; } },
        { "Kong replacement", Fan::KongReplacement, 1, chows, {},
          [](auto& w) { w.kongReplacement = true; w.selfDrawn = true; w.payer = -1; } },
        { "Robbing a kong", Fan::RobbingAKong, 1, chows, {}, [](auto& w) { w.robbedKong = true; } },
        { "All pungs", Fan::AllPungs, 3,
          tiles({ { C(2), 3 }, { B(3), 3 }, { D(4), 3 }, { B(8), 2 } }),
          { { SetKind::Pung, C(7), false } }, plain },
        { "Mixed one suit", Fan::MixedOneSuit, 3,
          tiles({ { C(1), 1 }, { C(2), 1 }, { C(3), 1 }, { C(4), 1 }, { C(5), 1 }, { C(6), 1 },
                  { C(7), 1 }, { C(8), 1 }, { C(9), 1 }, { W(3), 3 }, { C(5), 2 } }),
          {}, plain },
        { "Small three dragons", Fan::SmallThreeDragons, 5,
          tiles({ { Dr(1), 3 }, { Dr(2), 3 }, { Dr(3), 2 }, { C(1), 1 }, { C(2), 1 }, { C(3), 1 },
                  { B(4), 1 }, { B(5), 1 }, { B(6), 1 } }),
          {}, plain },
        { "Pure one suit", Fan::PureOneSuit, 7,
          tiles({ { C(1), 1 }, { C(2), 1 }, { C(3), 1 }, { C(4), 1 }, { C(5), 1 }, { C(6), 1 },
                  { C(7), 1 }, { C(8), 1 }, { C(9), 1 }, { C(2), 3 }, { C(5), 2 } }),
          {}, plain },
        { "Big three dragons", Fan::BigThreeDragons, 8,
          tiles({ { Dr(1), 3 }, { Dr(2), 3 }, { Dr(3), 3 }, { C(1), 1 }, { C(2), 1 }, { C(3), 1 },
                  { B(5), 2 } }),
          {}, plain },
        { "Small four winds", Fan::SmallFourWinds, 10,
          tiles({ { W(1), 3 }, { W(2), 3 }, { W(3), 3 }, { W(4), 2 }, { C(1), 1 }, { C(2), 1 },
                  { C(3), 1 } }),
          {}, plain },
        { "Big four winds", Fan::BigFourWinds, 10,
          tiles({ { W(1), 3 }, { W(2), 3 }, { W(3), 3 }, { W(4), 3 }, { C(1), 2 } }), {}, plain },
        { "All honours", Fan::AllHonours, 10,
          tiles({ { W(1), 3 }, { W(2), 3 }, { Dr(1), 3 }, { Dr(2), 3 }, { W(3), 2 } }), {}, plain },
        { "All terminals", Fan::AllTerminals, 10,
          tiles({ { C(1), 3 }, { C(9), 3 }, { B(1), 3 }, { B(9), 3 }, { D(1), 2 } }), {}, plain },
        { "Thirteen orphans", Fan::ThirteenOrphans, 10,
          tiles({ { C(1), 2 }, { C(9), 1 }, { B(1), 1 }, { B(9), 1 }, { D(1), 1 }, { D(9), 1 },
                  { W(1), 1 }, { W(2), 1 }, { W(3), 1 }, { W(4), 1 }, { Dr(1), 1 }, { Dr(2), 1 },
                  { Dr(3), 1 } }),
          {}, plain },
        { "Nine gates", Fan::NineGates, 10,
          tiles({ { C(1), 3 }, { C(2), 1 }, { C(3), 1 }, { C(4), 1 }, { C(5), 2 }, { C(6), 1 },
                  { C(7), 1 }, { C(8), 1 }, { C(9), 3 } }),
          {}, plain },
        { "Four concealed pungs", Fan::FourConcealedPungs, 10,
          tiles({ { C(2), 3 }, { B(3), 3 }, { D(4), 3 }, { C(7), 3 }, { B(8), 2 } }), {},
          [](auto& w) { w.selfDrawn = true; w.payer = -1; } },
        { "Four kongs", Fan::FourKongs, 10, tiles({ { B(8), 2 } }),
          { { SetKind::Kong, C(2), false }, { SetKind::Kong, B(3), false }, { SetKind::Kong, D(4), true },
            { SetKind::Kong, C(7), false } },
          plain },
        { "Heavenly hand", Fan::HeavenlyHand, 10, chows, {},
          [](auto& w) { w.heavenly = true; w.selfDrawn = true; w.payer = -1; } },
        { "Earthly hand", Fan::EarthlyHand, 10, chows, {}, [](auto& w) { w.earthly = true; } },
    };
    std::set<int> covered;
    bool all = true;
    for (const Fixture& f : fixtures) {
        mahjong::WinContext how;
        how.seatWind = 2;
        how.prevailingWind = 1;
        how.bonus = { F(3) };
        how.winner = 1;
        how.payer = 0;
        how.winningTile = f.concealed.empty() ? f.melds.front().tile : f.concealed.back();
        f.how(how);
        const auto w = mahjong::bestWin(hk(), f.concealed, f.melds, how);
        bool found = false;
        if (w)
            for (const mahjong::ScoreItem& item : w->second.items)
                found = found || (item.fan == f.fan && item.value == f.value);
        if (!found) {
            std::printf("      mahjong fan list: %s not scored %d\n", f.name, f.value);
            all = false;
        }
        covered.insert(int(f.fan));
    }
    check(all, "mahjong table: every § 4.4 pattern and limit hand scores its listed fan (INV-5)");
    check(covered.size() == hk().fanList().size(), "mahjong table: and the fixtures cover every Hong Kong Fan");

    // The includes: Small three dragons does not add its two dragon pungs.
    mahjong::WinContext how;
    how.seatWind = 2;
    how.prevailingWind = 1;
    how.bonus = { F(3) };
    how.payer = 0;
    how.winner = 1;
    const auto small = mahjong::bestWin(
        hk(),
        tiles({ { Dr(1), 3 }, { Dr(2), 3 }, { Dr(3), 2 }, { C(1), 1 }, { C(2), 1 }, { C(3), 1 }, { B(4), 1 },
                { B(5), 1 }, { B(6), 1 } }),
        {}, how);
    bool pungItems = false;
    if (small)
        for (const mahjong::ScoreItem& item : small->second.items)
            pungItems = pungItems || item.fan == Fan::DragonPung;
    check(small && !pungItems && small->second.total == 6,
          "mahjong table: Small three dragons includes its dragon pungs: 5 and a concealed hand, 6 (INV-5)");

    // The limit: Pure one suit, All pungs and Self-drawn are 11, scored 10.
    how.selfDrawn = true;
    how.payer = -1;
    const auto capped = mahjong::bestWin(hk(), tiles({ { C(3), 3 }, { C(5), 3 }, { C(7), 3 }, { C(9), 2 } }),
                                         { { SetKind::Pung, C(1), false } }, how);
    int sum = 0;
    if (capped)
        for (const mahjong::ScoreItem& item : capped->second.items)
            sum += item.value;
    check(capped && sum == 11 && capped->second.total == 10 && !capped->second.limit,
          "mahjong table: a hand of 11 fan is scored 10 (INV-5)");
}

// INV-6: who pays.
void mahjongTablePayments()
{
    using namespace mj;
    mahjong::HandScore four;
    four.total = 4;
    four.points = mahjong::HongKongRules::pointsFor(4);
    mahjong::WinContext onDiscard;
    onDiscard.winner = 2;
    onDiscard.payer = 0;
    const std::array<int, 4> a = hk().settle(onDiscard, four);
    check(four.points == 16 && a == std::array<int, 4> { -16, 0, 16, 0 },
          "mahjong table: a 4-fan win on a discard moves 16 from the discarder only (INV-6)");
    mahjong::WinContext drawn;
    drawn.winner = 2;
    drawn.payer = -1;
    drawn.selfDrawn = true;
    const std::array<int, 4> b = hk().settle(drawn, four);
    check(b == std::array<int, 4> { -16, -16, 48, -16 },
          "mahjong table: self-drawn, it moves 16 from each other seat (INV-6)");
    check(mahjong::HongKongRules::pointsFor(3) == 8 && mahjong::HongKongRules::pointsFor(10) == 128
              && mahjong::HongKongRules::pointsFor(2) == 0,
          "mahjong table: § 4.5's table runs 8 at 3 fan to 128 at the limit, nothing below 3");
}

// INV-7: robbing a kong.
void mahjongTableRobbingAKong()
{
    using namespace mj;
    using mahjong::Action;
    const std::array<std::vector<Face>, 4> hands { {
        tiles({ { C(5), 1 }, { B(1), 3 }, { B(4), 3 }, { D(1), 3 }, { D(4), 3 }, { W(4), 1 } }),
        tiles({ { C(5), 2 }, { B(8), 1 }, { D(8), 1 }, { W(1), 1 }, { W(2), 1 }, { W(3), 1 }, { B(2), 1 },
                { D(2), 1 }, { C(2), 1 }, { B(6), 1 }, { D(6), 1 }, { Dr(3), 1 } }),
        tiles({ { C(1), 1 }, { C(2), 1 }, { C(3), 1 }, { C(4), 1 }, { C(6), 1 }, { C(7), 1 }, { C(8), 1 },
                { C(9), 1 }, { Dr(1), 3 }, { Dr(2), 2 } }),
        tiles({ { B(9), 1 }, { D(9), 1 }, { B(7), 1 }, { D(7), 1 }, { C(9), 1 }, { B(3), 1 }, { D(3), 1 },
                { W(1), 1 }, { W(2), 1 }, { W(3), 1 }, { Dr(3), 1 }, { B(5), 1 }, { D(5), 1 } }),
    } };
    // Seat 2 draws the North Wind, seat 3 the Five of Bamboo, seat 0 the One
    // of Bamboo, and seat 1 the last Five of Circles.
    mahjong::Hand h = mahjong::Hand::arranged(
        hk(), hands, tiles({ { W(4), 1 }, { B(5), 1 }, { B(1), 1 }, { C(5), 1 }, { C(3), 6 } }), 0, 0, 1);
    h.play({ 0, Action::Discard, C(5), 0 });
    // Seat 2 could win on it; the fixture declines, so seat 1 pungs.
    for (int s : h.waitingOn())
        h.play({ std::uint8_t(s), s == 1 ? Action::Pung : Action::Pass, s == 1 ? C(5) : Face(0), 0 });
    const bool punged = h.toMove() == 1;
    h.play({ 1, Action::Discard, Dr(3), 0 });
    passAll(h);
    for (int seat : { 2, 3, 0 }) {
        if (h.toMove() != seat)
            break;
        h.play({ std::uint8_t(seat), Action::Discard, h.seat(seat).drawn, 0 });
        passAll(h);
    }
    check(punged && h.toMove() == 1 && h.seat(1).drawn == C(5) && offers(h, 1, Action::AddedKong),
          "mahjong table: seat 1 draws the fourth Five of Circles to its pung");
    h.play({ 1, Action::AddedKong, C(5), 0 });
    const std::vector<mahjong::Move> rob = h.legalMoves(2);
    check(h.phase() == mahjong::Phase::Robbing && rob.size() == 2 && rob[0].action == Action::Win
              && rob[1].action == Action::Pass,
          "mahjong table: the seat waiting on it may win and nothing else (INV-7)");
    h.play({ 2, Action::Win, C(5), 0 });
    bool robbed = false;
    for (const mahjong::ScoreItem& item : h.result().score.items)
        robbed = robbed || item.fan == mahjong::Fan::RobbingAKong;
    check(h.phase() == mahjong::Phase::Over && h.result().win.winner == 2 && h.result().win.payer == 1 && robbed,
          "mahjong table: and the win carries Robbing a kong, paid by the one who added it (INV-7)");
}

// GHUB-0247: only the tile just drawn may be added to a pung. Seat 1 pungs
// with a third Five of Circles still in its hand, and may not add it.
void mahjongTableAddedKongNeedsTheDrawnTile()
{
    using namespace mj;
    using mahjong::Action;
    const std::array<std::vector<Face>, 4> hands { {
        tiles({ { C(5), 1 }, { B(1), 3 }, { B(4), 3 }, { D(1), 3 }, { D(4), 3 }, { W(4), 1 } }),
        tiles({ { C(5), 3 }, { B(8), 1 }, { D(8), 1 }, { W(1), 1 }, { W(2), 1 }, { W(3), 1 }, { B(2), 1 },
                { D(2), 1 }, { C(2), 1 }, { B(6), 1 }, { D(6), 1 } }),
        tiles({ { C(1), 1 }, { C(2), 1 }, { C(3), 1 }, { C(4), 1 }, { C(6), 1 }, { C(7), 1 }, { C(8), 1 },
                { C(9), 1 }, { Dr(1), 3 }, { Dr(2), 2 } }),
        tiles({ { B(9), 1 }, { D(9), 1 }, { B(7), 1 }, { D(7), 1 }, { C(9), 1 }, { B(3), 1 }, { D(3), 1 },
                { W(1), 1 }, { W(2), 1 }, { W(3), 1 }, { Dr(3), 1 }, { B(5), 1 }, { D(5), 1 } }),
    } };
    mahjong::Hand h = mahjong::Hand::arranged(hk(), hands, tiles({ { C(3), 6 } }), 0, 0, 1);
    h.play({ 0, Action::Discard, C(5), 0 });
    for (int s : h.waitingOn())
        h.play({ std::uint8_t(s), s == 1 ? Action::Pung : Action::Pass, s == 1 ? C(5) : Face(0), 0 });
    check(h.toMove() == 1 && h.seat(1).drawn == 0 && !offers(h, 1, Action::AddedKong),
          "mahjong table: a held copy cannot be added to a pung, only the drawn tile (GHUB-0247)");
}

// GHUB-0247: the last-tile fan is for drawing the wall's last tile. A win on
// a discard once the wall is empty does not score it.
void mahjongTableLastTileNeedsASelfDraw()
{
    using namespace mj;
    using mahjong::Action;
    const std::array<std::vector<Face>, 4> hands { {
        tiles({ { C(5), 1 }, { B(1), 3 }, { B(4), 3 }, { D(1), 3 }, { D(4), 3 }, { W(4), 1 } }),
        tiles({ { C(5), 2 }, { B(8), 1 }, { D(8), 1 }, { W(1), 1 }, { W(2), 1 }, { W(3), 1 }, { B(2), 1 },
                { D(2), 1 }, { C(2), 1 }, { B(6), 1 }, { D(6), 1 }, { Dr(3), 1 } }),
        tiles({ { C(1), 1 }, { C(2), 1 }, { C(3), 1 }, { C(4), 1 }, { C(6), 1 }, { C(7), 1 }, { C(8), 1 },
                { C(9), 1 }, { Dr(1), 3 }, { Dr(2), 2 } }),
        tiles({ { B(9), 1 }, { D(9), 1 }, { B(7), 1 }, { D(7), 1 }, { C(9), 1 }, { B(3), 1 }, { D(3), 1 },
                { W(1), 1 }, { W(2), 1 }, { W(3), 1 }, { Dr(3), 1 }, { B(5), 1 }, { D(5), 1 } }),
    } };
    // An empty wall: seat 0's discard is the hand's last chance.
    mahjong::Hand h = mahjong::Hand::arranged(hk(), hands, {}, 0, 0, 1);
    h.play({ 0, Action::Discard, C(5), 0 });
    const bool canWin = offers(h, 2, Action::Win);
    if (canWin)
        h.play({ 2, Action::Win, C(5), 0 });
    bool lastTile = false;
    if (h.phase() == mahjong::Phase::Over)
        for (const mahjong::ScoreItem& item : h.result().score.items)
            lastTile = lastTile || item.fan == mahjong::Fan::LastTile;
    check(canWin && h.phase() == mahjong::Phase::Over && h.result().win.winner == 2 && !lastTile,
          "mahjong table: a win on a discard after the wall is empty scores no last-tile fan (GHUB-0247)");
}

// GHUB-0247: a concealed kong clears the drawn tile, so an empty wall after
// it leaves no phantom tile named as drawn.
void mahjongTableConcealedKongClearsTheDrawnTile()
{
    using namespace mj;
    using mahjong::Action;
    const std::array<std::vector<Face>, 4> hands { {
        tiles({ { C(5), 3 }, { B(1), 3 }, { B(4), 3 }, { D(4), 3 }, { W(4), 1 } }),
        tiles({ { B(8), 1 }, { D(8), 1 }, { W(1), 1 }, { W(2), 1 }, { W(3), 1 }, { B(2), 1 }, { D(2), 1 },
                { C(2), 1 }, { B(6), 1 }, { D(6), 1 }, { Dr(3), 1 }, { C(9), 2 } }),
        tiles({ { C(1), 1 }, { C(2), 1 }, { C(3), 1 }, { C(4), 1 }, { C(6), 1 }, { C(7), 1 }, { C(8), 1 },
                { C(9), 1 }, { Dr(1), 3 }, { Dr(2), 2 } }),
        tiles({ { B(9), 1 }, { D(9), 1 }, { B(7), 1 }, { D(7), 1 }, { C(9), 1 }, { B(3), 1 }, { D(3), 1 },
                { W(1), 1 }, { W(2), 1 }, { W(3), 1 }, { Dr(3), 1 }, { B(5), 1 }, { D(5), 1 }, { W(4), 1 } }),
    } };
    // Seat 0 draws the fourth Five of Circles from the front. The kong's
    // replacement from the back is a flower, whose own replacement finds the
    // wall empty, so the hand is drawn with seat 0's tiles left as they are.
    mahjong::Hand h = mahjong::Hand::arranged(hk(), hands, { C(5), mahjong::kFlowerFirst }, 3, 0, 1);
    h.play({ 3, Action::Discard, W(4), 0 });
    passAll(h);
    const bool drewIt = h.toMove() == 0 && h.seat(0).drawn == C(5) && offers(h, 0, Action::ConcealedKong);
    h.play({ 0, Action::ConcealedKong, C(5), 0 });
    check(drewIt && h.phase() == mahjong::Phase::Over && h.seat(0).drawn == 0,
          "mahjong table: after a concealed kong no drawn tile is left naming a tile in the kong (GHUB-0247)");
}

// INV-8: an empty wall with no win draws the hand.
void mahjongTableDrawnHand()
{
    using namespace mj;
    using mahjong::Action;
    mahjong::Game g(mahjong::RuleSetId::HongKong, mahjong::Length::EastRound);
    g.startHand(4242);
    const int dealer = g.dealer();
    for (int step = 0; step < 2000 && g.handInPlay(); ++step) {
        const mahjong::Hand& h = *g.hand();
        const int seat = h.phase() == mahjong::Phase::Turn ? h.toMove() : h.waitingOn().front();
        mahjong::Move m = mahjong::chooseMove(h, seat);
        // Every win declined.
        if (m.action == Action::Win) {
            m = { std::uint8_t(seat), Action::Pass, 0, 0 };
            if (h.phase() == mahjong::Phase::Turn)
                for (const mahjong::Move& d : h.legalMoves(seat))
                    if (d.action == Action::Discard)
                        m = d;
        }
        g.play(m);
    }
    check(!g.handInPlay() && !g.results().empty(),
          "mahjong table: the declined-win hand ended and was recorded");
    if (g.results().empty())
        return;
    const mahjong::HandResult& r = g.results().back();
    check(r.drawn && g.hand()->wallLeft() == 0,
          "mahjong table: with every win declined the wall runs out and the hand is drawn");
    check(r.payments == std::array<int, 4> {} && g.totals() == std::array<int, 4> {},
          "mahjong table: no points move on a drawn hand (INV-8)");
    check(g.dealer() == dealer && g.dealsPassed() == 0, "mahjong table: and the dealer keeps the deal (INV-8)");
}

// The save's replay: the same game back, and a move that is not legal refused.
void mahjongTableReplays()
{
    using namespace mj;
    mahjong::Game g(mahjong::RuleSetId::HongKong, mahjong::Length::EastRound);
    for (int hand = 0; hand < 3 && !g.over(); ++hand) {
        g.startHand(77u + std::uint32_t(hand));
        for (int step = 0; step < 2000 && g.handInPlay(); ++step)
            playOne(g);
    }
    g.startHand(99);
    for (int step = 0; step < 30 && g.handInPlay(); ++step)
        playOne(g);
    const std::vector<mahjong::HandRecord> records = g.records();
    const auto back = mahjong::Game::replay(g.ruleSetId(), g.length(), g.firstDealer(), records);
    check(back && back->totals() == g.totals() && back->dealer() == g.dealer()
              && back->hand()->everyTile() == g.hand()->everyTile() && back->records().size() == records.size()
              && back->hand()->moves().size() == g.hand()->moves().size(),
          "mahjong table: a game replays from its seeds and moves to the same table");
    std::vector<mahjong::HandRecord> bad = records;
    for (mahjong::Move& m : bad.back().moves) {
        if (m.action == mahjong::Action::Discard) {
            // A tile nobody could hold five of.
            m.tile = mahjong::Face(mahjong::kFlowerFirst);
            break;
        }
    }
    check(!mahjong::Game::replay(g.ruleSetId(), g.length(), g.firstDealer(), bad),
          "mahjong table: a replay meeting a move that is not legal is refused");
}


// ---------------------------------------------------------------------------
// Chinese Official rules (GHUB-0243)
//
// The spec's § 5. Each fixture hand is built tile by tile; the winning tile
// is the last one listed, and the seat is South in an East round, winning on
// a discard from East with no flowers, unless a fixture says otherwise.
// ---------------------------------------------------------------------------

namespace mj {

const mahjong::RuleSet& co()
{
    return mahjong::ruleSet(mahjong::RuleSetId::ChineseOfficial);
}

using How = std::function<void(mahjong::WinContext&)>;

std::optional<std::pair<mahjong::WinContext, mahjong::HandScore>>
coWin(const std::vector<Face>& concealed, const std::vector<mahjong::Meld>& melds = {}, const How& how = {},
      const mahjong::RuleSet* rules = nullptr)
{
    mahjong::WinContext w;
    w.seatWind = 2;
    w.prevailingWind = 1;
    w.winner = 1;
    w.payer = 0;
    w.winningTile = concealed.empty() ? Face(0) : concealed.back();
    if (how)
        how(w);
    return mahjong::bestWin(rules ? *rules : co(), concealed, melds, w);
}

int countOf(const std::optional<std::pair<mahjong::WinContext, mahjong::HandScore>>& w, mahjong::Fan fan)
{
    if (!w)
        return 0;
    return int(std::count_if(w->second.items.begin(), w->second.items.end(),
                             [fan](const mahjong::ScoreItem& i) { return i.fan == fan; }));
}

std::string itemsOf(const std::optional<std::pair<mahjong::WinContext, mahjong::HandScore>>& w)
{
    if (!w)
        return "no win";
    std::string out;
    for (const mahjong::ScoreItem& i : w->second.items)
        out += std::to_string(int(i.fan)) + ":" + std::to_string(i.value) + " ";
    return out;
}

const How selfDraw = [](mahjong::WinContext& w) {
    w.selfDrawn = true;
    w.payer = -1;
};

// Four chows of three suits and a pair of the Two of Bamboo, on a discard.
std::vector<Face> chowHand()
{
    return tiles({ { C(1), 1 }, { C(2), 1 }, { C(3), 1 }, { B(4), 1 }, { B(5), 1 }, { B(6), 1 }, { D(7), 1 },
                   { D(8), 1 }, { D(9), 1 }, { B(2), 2 }, { C(5), 1 }, { C(6), 1 }, { C(7), 1 } });
}

// Nothing scores but the hand itself: two chows laid down, a pung of a
// middle number, an open wait, honours only in the pair.
const std::vector<mahjong::Meld> chickenMelds { { mahjong::SetKind::Chow, C(1), false },
                                                { mahjong::SetKind::Pung, B(5), false } };
std::vector<Face> chickenHand()
{
    return tiles({ { D(2), 1 }, { D(3), 1 }, { D(4), 1 }, { W(3), 2 }, { D(6), 1 }, { D(7), 1 }, { D(8), 1 } });
}

} // namespace mj

// INV-1: the list is § 4.4's, by value.
void officialFanList()
{
    using namespace mj;
    const std::vector<mahjong::ScoreItem> list = co().fanList();
    std::map<int, int> byValue;
    std::set<int> fans;
    for (const mahjong::ScoreItem& i : list) {
        ++byValue[i.value];
        fans.insert(int(i.fan));
    }
    const std::map<int, int> book { { 88, 7 }, { 64, 6 }, { 48, 2 }, { 32, 3 }, { 24, 9 }, { 16, 6 },
                                    { 12, 5 }, { 8, 10 }, { 6, 6 },  { 4, 4 },  { 2, 10 }, { 1, 13 } };
    check(list.size() == 81 && fans.size() == 81,
          "chinese official: the fan list holds 81 different patterns (INV-1)");
    check(byValue == book, "chinese official: and as many at each value as the rule book (INV-1)");
}

// INV-2: each pattern scores on a hand that holds it, and a near miss beside
// it does not.
void officialEveryPattern()
{
    using namespace mj;
    using mahjong::Fan;
    using mahjong::Meld;
    using mahjong::SetKind;
    struct Fixture {
        const char* name;
        Fan fan;
        std::vector<Face> concealed;
        std::vector<Meld> melds;
        How how;
        // One tile changed, or the way of winning changed: the pattern goes.
        std::vector<Face> near;
        How nearHow;
    };
    const std::vector<Face> chows = chowHand();
    const How set = [](auto&) {};
    const std::vector<Fixture> fixtures {
        { "Big four winds", Fan::BigFourWinds,
          tiles({ { W(1), 3 }, { W(2), 3 }, { W(3), 3 }, { C(1), 2 }, { W(4), 3 } }), {}, set,
          tiles({ { W(1), 3 }, { W(2), 3 }, { W(3), 3 }, { C(1), 2 }, { C(4), 3 } }), set },
        { "Big three dragons", Fan::BigThreeDragons,
          tiles({ { Dr(1), 3 }, { Dr(2), 3 }, { C(1), 1 }, { C(2), 1 }, { C(3), 1 }, { B(5), 2 }, { Dr(3), 3 } }),
          {}, set,
          tiles({ { Dr(1), 3 }, { Dr(2), 3 }, { C(1), 1 }, { C(2), 1 }, { C(3), 1 }, { B(5), 2 }, { W(3), 3 } }),
          set },
        { "All green", Fan::AllGreen,
          tiles({ { B(2), 2 }, { B(3), 2 }, { B(4), 2 }, { B(6), 3 }, { B(8), 3 }, { Dr(2), 2 } }), {}, set,
          tiles({ { B(2), 2 }, { B(3), 2 }, { B(4), 2 }, { B(6), 3 }, { B(8), 3 }, { Dr(1), 2 } }), set },
        { "Nine gates", Fan::NineGates,
          tiles({ { C(1), 3 }, { C(2), 1 }, { C(3), 1 }, { C(4), 1 }, { C(6), 1 }, { C(7), 1 }, { C(8), 1 },
                  { C(9), 3 }, { C(5), 2 } }),
          {}, set,
          tiles({ { C(2), 1 }, { C(3), 1 }, { C(4), 1 }, { C(5), 2 }, { C(6), 1 }, { C(7), 1 }, { C(8), 1 },
                  { C(9), 3 }, { C(1), 3 } }),
          set },
        { "Four kongs", Fan::FourKongs, tiles({ { B(8), 2 } }),
          { { SetKind::Kong, C(2), false }, { SetKind::Kong, B(3), false }, { SetKind::Kong, D(4), true },
            { SetKind::Kong, C(7), false } },
          set, {}, {} },
        { "Seven shifted pairs", Fan::SevenShiftedPairs,
          tiles({ { C(1), 2 }, { C(2), 2 }, { C(3), 2 }, { C(4), 2 }, { C(5), 2 }, { C(6), 2 }, { C(7), 2 } }), {},
          set,
          tiles({ { C(1), 2 }, { C(2), 2 }, { C(3), 2 }, { C(4), 2 }, { C(5), 2 }, { C(6), 2 }, { C(8), 2 } }),
          set },
        { "Thirteen orphans", Fan::ThirteenOrphans,
          tiles({ { C(1), 2 }, { C(9), 1 }, { B(1), 1 }, { B(9), 1 }, { D(1), 1 }, { D(9), 1 }, { W(1), 1 },
                  { W(2), 1 }, { W(3), 1 }, { W(4), 1 }, { Dr(1), 1 }, { Dr(2), 1 }, { Dr(3), 1 } }),
          {}, set, {}, {} },
        { "All terminals", Fan::AllTerminals,
          tiles({ { C(1), 3 }, { C(9), 3 }, { B(1), 3 }, { B(9), 3 }, { D(1), 2 } }), {}, set,
          tiles({ { C(1), 3 }, { C(9), 3 }, { B(1), 3 }, { B(9), 3 }, { W(1), 2 } }), set },
        { "Small four winds", Fan::SmallFourWinds,
          tiles({ { W(1), 3 }, { W(2), 3 }, { W(3), 3 }, { C(1), 1 }, { C(2), 1 }, { C(3), 1 }, { W(4), 2 } }),
          {}, set,
          tiles({ { W(1), 3 }, { W(2), 3 }, { W(3), 3 }, { C(1), 1 }, { C(2), 1 }, { C(3), 1 }, { Dr(1), 2 } }),
          set },
        { "Small three dragons", Fan::SmallThreeDragons,
          tiles({ { Dr(1), 3 }, { Dr(2), 3 }, { C(1), 1 }, { C(2), 1 }, { C(3), 1 }, { B(4), 1 }, { B(5), 1 },
                  { B(6), 1 }, { Dr(3), 2 } }),
          {}, set,
          tiles({ { Dr(1), 3 }, { Dr(2), 3 }, { C(1), 1 }, { C(2), 1 }, { C(3), 1 }, { B(4), 1 }, { B(5), 1 },
                  { B(6), 1 }, { W(3), 2 } }),
          set },
        { "All honours", Fan::AllHonours,
          tiles({ { W(1), 3 }, { W(2), 3 }, { Dr(1), 3 }, { Dr(2), 3 }, { W(3), 2 } }), {}, set,
          tiles({ { W(1), 3 }, { W(2), 3 }, { Dr(1), 3 }, { Dr(2), 3 }, { C(1), 2 } }), set },
        { "Four concealed pungs", Fan::FourConcealedPungs,
          tiles({ { C(2), 3 }, { B(3), 3 }, { D(4), 3 }, { B(8), 2 }, { C(7), 3 } }), {}, selfDraw,
          tiles({ { C(2), 3 }, { B(3), 3 }, { D(4), 3 }, { B(8), 2 }, { C(7), 3 } }), set },
        { "Pure terminal chows", Fan::PureTerminalChows,
          tiles({ { C(1), 2 }, { C(2), 2 }, { C(3), 2 }, { C(7), 2 }, { C(8), 2 }, { C(9), 2 }, { C(5), 2 } }), {},
          set,
          tiles({ { C(1), 2 }, { C(2), 2 }, { C(3), 2 }, { C(7), 2 }, { C(8), 2 }, { C(9), 2 }, { B(5), 2 } }),
          set },
        { "Quadruple chow", Fan::QuadrupleChow, tiles({ { C(2), 4 }, { C(3), 4 }, { B(5), 2 }, { C(4), 4 } }), {},
          set, tiles({ { C(2), 3 }, { C(3), 3 }, { C(4), 3 }, { B(7), 1 }, { B(8), 1 }, { B(9), 1 }, { B(5), 2 } }), set },
        { "Four shifted pungs", Fan::FourPureShiftedPungs,
          tiles({ { C(2), 3 }, { C(3), 3 }, { C(4), 3 }, { B(9), 2 }, { C(5), 3 } }), {}, set,
          tiles({ { C(2), 3 }, { C(3), 3 }, { C(4), 3 }, { B(9), 2 }, { C(6), 3 } }), set },
        { "Four shifted chows", Fan::FourPureShiftedChows,
          tiles({ { C(1), 1 }, { C(2), 2 }, { C(3), 3 }, { C(4), 3 }, { C(5), 2 }, { B(9), 2 }, { C(6), 1 } }), {},
          set,
          tiles({ { C(1), 1 }, { C(2), 2 }, { C(3), 3 }, { C(4), 2 }, { C(5), 1 }, { D(6), 1 }, { D(7), 1 },
                  { D(8), 1 }, { B(9), 2 } }),
          set },
        { "Three kongs", Fan::ThreeKongs, tiles({ { D(7), 1 }, { D(8), 1 }, { B(5), 2 }, { D(9), 1 } }),
          { { SetKind::Kong, C(2), false }, { SetKind::Kong, B(3), false }, { SetKind::Kong, D(4), false } }, set,
          {}, {} },
        { "All ones, nines and honours", Fan::AllTerminalsAndHonours,
          tiles({ { C(1), 3 }, { C(9), 3 }, { W(3), 3 }, { B(1), 2 }, { Dr(1), 3 } }), {}, set,
          tiles({ { C(1), 3 }, { C(9), 3 }, { W(3), 3 }, { B(1), 2 }, { B(7), 1 }, { B(8), 1 }, { B(9), 1 } }),
          set },
        { "Seven pairs", Fan::SevenPairs,
          tiles({ { C(1), 2 }, { C(3), 2 }, { C(5), 2 }, { B(2), 2 }, { B(7), 2 }, { D(4), 2 }, { W(3), 2 } }), {},
          set,
          tiles({ { C(1), 1 }, { C(2), 1 }, { C(3), 1 }, { B(2), 1 }, { B(3), 1 }, { B(4), 1 }, { D(3), 1 },
                  { D(4), 1 }, { D(5), 1 }, { W(1), 3 }, { Dr(1), 2 } }),
          set },
        { "Greater honours and knitted tiles", Fan::GreaterHonoursKnitted,
          tiles({ { C(1), 1 }, { C(4), 1 }, { C(7), 1 }, { B(2), 1 }, { B(5), 1 }, { B(8), 1 }, { D(3), 1 },
                  { W(1), 1 }, { W(2), 1 }, { W(3), 1 }, { W(4), 1 }, { Dr(1), 1 }, { Dr(2), 1 }, { Dr(3), 1 } }),
          {}, set,
          tiles({ { C(1), 1 }, { C(2), 1 }, { C(3), 1 }, { B(2), 1 }, { B(3), 1 }, { B(4), 1 }, { D(3), 1 },
                  { D(4), 1 }, { D(5), 1 }, { W(1), 3 }, { Dr(1), 2 } }),
          set },
        { "All even pungs", Fan::AllEvenPungs,
          tiles({ { C(2), 3 }, { B(4), 3 }, { D(6), 3 }, { B(2), 2 }, { C(8), 3 } }), {}, set,
          tiles({ { C(2), 3 }, { B(4), 3 }, { D(6), 3 }, { B(2), 2 }, { C(9), 3 } }), set },
        { "Pure one suit", Fan::PureOneSuit,
          tiles({ { C(1), 1 }, { C(2), 4 }, { C(3), 1 }, { C(4), 1 }, { C(5), 3 }, { C(6), 1 }, { C(7), 1 },
                  { C(8), 1 }, { C(9), 1 } }),
          {}, set,
          tiles({ { C(1), 1 }, { C(2), 1 }, { C(3), 1 }, { C(4), 1 }, { C(5), 3 }, { C(6), 1 }, { C(7), 1 },
                  { C(8), 1 }, { C(9), 1 }, { B(2), 3 } }),
          set },
        { "Pure triple chow", Fan::PureTripleChow,
          tiles({ { C(2), 2 }, { C(3), 2 }, { C(4), 2 }, { B(7), 1 }, { B(8), 1 }, { B(9), 1 }, { D(5), 2 } }),
          { { SetKind::Chow, C(2), false } }, set,
          tiles({ { C(2), 1 }, { C(3), 2 }, { C(4), 2 }, { C(5), 1 }, { B(7), 1 }, { B(8), 1 }, { B(9), 1 },
                  { D(5), 2 } }),
          set },
        { "Three shifted pungs", Fan::PureShiftedPungs,
          tiles({ { C(2), 3 }, { C(3), 3 }, { B(7), 1 }, { B(8), 1 }, { B(9), 1 }, { D(5), 2 }, { C(4), 3 } }), {},
          set,
          tiles({ { C(2), 3 }, { C(3), 3 }, { B(7), 1 }, { B(8), 1 }, { B(9), 1 }, { D(5), 2 }, { C(5), 3 } }),
          set },
        { "Upper tiles", Fan::UpperTiles,
          tiles({ { C(7), 1 }, { C(8), 1 }, { C(9), 4 }, { B(7), 1 }, { B(8), 3 }, { B(9), 1 }, { D(7), 1 },
                  { D(8), 1 }, { D(9), 1 } }),
          {}, set,
          tiles({ { C(7), 1 }, { C(8), 1 }, { C(9), 4 }, { B(7), 1 }, { B(8), 3 }, { B(9), 1 }, { D(6), 1 },
                  { D(7), 1 }, { D(8), 1 } }),
          set },
        { "Middle tiles", Fan::MiddleTiles,
          tiles({ { C(4), 1 }, { C(5), 4 }, { C(6), 1 }, { B(4), 1 }, { B(5), 3 }, { B(6), 1 }, { D(4), 1 },
                  { D(5), 1 }, { D(6), 1 } }),
          {}, set,
          tiles({ { C(4), 1 }, { C(5), 4 }, { C(6), 1 }, { B(4), 1 }, { B(5), 3 }, { B(6), 1 }, { D(5), 1 },
                  { D(6), 1 }, { D(7), 1 } }),
          set },
        { "Lower tiles", Fan::LowerTiles,
          tiles({ { C(1), 1 }, { C(2), 4 }, { C(3), 1 }, { B(1), 1 }, { B(2), 3 }, { B(3), 1 }, { D(1), 1 },
                  { D(2), 1 }, { D(3), 1 } }),
          {}, set,
          tiles({ { C(1), 1 }, { C(2), 4 }, { C(3), 1 }, { B(1), 1 }, { B(2), 3 }, { B(3), 1 }, { D(2), 1 },
                  { D(3), 1 }, { D(4), 1 } }),
          set },
        { "Pure straight", Fan::PureStraight,
          tiles({ { C(1), 1 }, { C(2), 1 }, { C(3), 1 }, { C(4), 1 }, { C(5), 1 }, { C(6), 1 }, { C(7), 1 },
                  { C(8), 1 }, { B(2), 3 }, { D(5), 2 }, { C(9), 1 } }),
          {}, set,
          tiles({ { C(1), 1 }, { C(2), 1 }, { C(3), 1 }, { C(4), 1 }, { C(5), 1 }, { C(6), 1 }, { C(7), 1 },
                  { C(8), 1 }, { B(2), 3 }, { D(5), 2 }, { C(6), 1 } }),
          set },
        { "Three-suited terminal chows", Fan::ThreeSuitedTerminalChows,
          tiles({ { C(1), 1 }, { C(2), 1 }, { C(3), 1 }, { C(7), 1 }, { C(8), 1 }, { C(9), 1 }, { B(1), 1 },
                  { B(2), 1 }, { B(3), 1 }, { B(7), 1 }, { B(8), 1 }, { B(9), 1 }, { D(5), 2 } }),
          {}, set,
          tiles({ { C(1), 1 }, { C(2), 1 }, { C(3), 1 }, { C(7), 1 }, { C(8), 1 }, { C(9), 1 }, { B(1), 1 },
                  { B(2), 1 }, { B(3), 1 }, { B(7), 1 }, { B(8), 1 }, { B(9), 1 }, { D(6), 2 } }),
          set },
        { "Three shifted chows", Fan::PureShiftedChows,
          tiles({ { C(1), 1 }, { C(2), 2 }, { C(3), 3 }, { C(4), 2 }, { B(7), 3 }, { D(5), 2 }, { C(5), 1 } }), {},
          set,
          tiles({ { C(1), 1 }, { C(2), 2 }, { C(3), 2 }, { C(4), 1 }, { D(3), 1 }, { D(4), 1 }, { D(5), 3 },
                  { B(7), 3 } }),
          set },
        { "All fives", Fan::AllFives,
          tiles({ { C(3), 1 }, { C(4), 1 }, { C(5), 4 }, { B(4), 1 }, { B(5), 3 }, { B(6), 1 }, { D(5), 3 } }), {},
          set,
          tiles({ { C(3), 1 }, { C(4), 1 }, { C(5), 4 }, { B(4), 1 }, { B(5), 3 }, { B(6), 1 }, { D(6), 3 } }),
          set },
        { "Triple pung", Fan::TriplePung,
          tiles({ { C(3), 3 }, { B(3), 3 }, { C(6), 1 }, { C(7), 1 }, { C(8), 1 }, { W(3), 2 }, { D(3), 3 } }), {},
          set,
          tiles({ { C(3), 3 }, { B(3), 3 }, { C(6), 1 }, { C(7), 1 }, { C(8), 1 }, { W(3), 2 }, { D(4), 3 } }),
          set },
        { "Three concealed pungs", Fan::ThreeConcealedPungs,
          tiles({ { C(2), 3 }, { B(5), 3 }, { D(8), 3 }, { C(4), 1 }, { C(5), 1 }, { C(6), 1 }, { W(3), 2 } }), {},
          set,
          tiles({ { C(2), 3 }, { B(5), 3 }, { C(4), 1 }, { C(5), 1 }, { C(6), 1 }, { W(3), 2 }, { D(8), 3 } }),
          set },
        { "Lesser honours and knitted tiles", Fan::LesserHonoursKnitted,
          tiles({ { C(1), 1 }, { C(4), 1 }, { C(7), 1 }, { B(2), 1 }, { B(5), 1 }, { B(8), 1 }, { D(3), 1 },
                  { D(6), 1 }, { W(1), 1 }, { W(2), 1 }, { W(3), 1 }, { W(4), 1 }, { Dr(1), 1 }, { Dr(2), 1 } }),
          {}, set,
          tiles({ { C(1), 1 }, { C(2), 1 }, { C(3), 1 }, { B(2), 1 }, { B(3), 1 }, { B(4), 1 }, { D(3), 1 },
                  { D(4), 1 }, { D(5), 1 }, { W(1), 3 }, { Dr(1), 2 } }),
          set },
        { "Knitted straight", Fan::KnittedStraight,
          tiles({ { C(1), 1 }, { C(4), 1 }, { C(7), 1 }, { B(2), 1 }, { B(5), 1 }, { B(8), 1 }, { D(3), 1 },
                  { D(6), 1 }, { Dr(1), 3 }, { C(5), 2 }, { D(9), 1 } }),
          {}, set,
          tiles({ { C(1), 1 }, { C(2), 1 }, { C(3), 1 }, { B(2), 1 }, { B(3), 1 }, { B(4), 1 }, { D(3), 1 },
                  { D(4), 1 }, { D(5), 1 }, { Dr(1), 3 }, { C(5), 2 } }),
          set },
        { "Upper four", Fan::UpperFour,
          tiles({ { C(6), 1 }, { C(7), 1 }, { C(8), 1 }, { B(7), 1 }, { B(8), 1 }, { B(9), 1 }, { D(6), 1 },
                  { D(7), 1 }, { D(8), 1 }, { B(6), 2 }, { C(9), 3 } }),
          {}, set,
          tiles({ { C(6), 1 }, { C(7), 1 }, { C(8), 1 }, { B(7), 1 }, { B(8), 1 }, { B(9), 1 }, { D(6), 1 },
                  { D(7), 1 }, { D(8), 1 }, { B(6), 2 }, { C(5), 3 } }),
          set },
        { "Lower four", Fan::LowerFour,
          tiles({ { C(1), 1 }, { C(2), 1 }, { C(3), 1 }, { B(2), 1 }, { B(3), 1 }, { B(4), 1 }, { D(1), 1 },
                  { D(2), 1 }, { D(3), 1 }, { B(1), 2 }, { C(4), 3 } }),
          {}, set,
          tiles({ { C(1), 1 }, { C(2), 1 }, { C(3), 1 }, { B(2), 1 }, { B(3), 1 }, { B(4), 1 }, { D(1), 1 },
                  { D(2), 1 }, { D(3), 1 }, { B(1), 2 }, { C(5), 3 } }),
          set },
        { "Big three winds", Fan::BigThreeWinds,
          tiles({ { W(1), 3 }, { W(3), 3 }, { C(1), 1 }, { C(2), 1 }, { C(3), 1 }, { B(5), 2 }, { W(4), 3 } }), {},
          set,
          tiles({ { W(1), 3 }, { W(3), 3 }, { C(1), 1 }, { C(2), 1 }, { C(3), 1 }, { B(5), 2 }, { Dr(1), 3 } }),
          set },
        { "Mixed straight", Fan::MixedStraight,
          tiles({ { C(1), 1 }, { C(2), 1 }, { C(3), 1 }, { B(4), 1 }, { B(5), 1 }, { B(6), 1 }, { D(7), 1 },
                  { D(8), 1 }, { W(3), 3 }, { C(5), 2 }, { D(9), 1 } }),
          {}, set,
          tiles({ { C(1), 1 }, { C(2), 1 }, { C(3), 1 }, { B(4), 1 }, { B(5), 1 }, { B(6), 1 }, { D(6), 1 },
                  { D(7), 1 }, { W(3), 3 }, { C(5), 2 }, { D(8), 1 } }),
          set },
        { "Reversible tiles", Fan::ReversibleTiles,
          tiles({ { C(1), 1 }, { C(2), 1 }, { C(3), 2 }, { C(4), 1 }, { C(5), 1 }, { B(4), 1 }, { B(5), 1 },
                  { B(6), 1 }, { Dr(3), 2 }, { B(8), 3 } }),
          {}, set,
          tiles({ { C(1), 1 }, { C(2), 1 }, { C(3), 2 }, { C(4), 1 }, { C(5), 1 }, { B(4), 1 }, { B(5), 1 },
                  { B(6), 1 }, { Dr(3), 2 }, { B(7), 3 } }),
          set },
        { "Mixed triple chow", Fan::MixedTripleChow,
          tiles({ { C(3), 1 }, { C(4), 1 }, { C(5), 1 }, { B(3), 1 }, { B(4), 1 }, { B(5), 1 }, { D(3), 1 },
                  { D(4), 1 }, { W(3), 3 }, { Dr(1), 2 }, { D(5), 1 } }),
          {}, set,
          tiles({ { C(3), 1 }, { C(4), 1 }, { C(5), 1 }, { B(3), 1 }, { B(4), 1 }, { B(5), 1 }, { D(4), 1 },
                  { D(5), 1 }, { W(3), 3 }, { Dr(1), 2 }, { D(6), 1 } }),
          set },
        { "Mixed shifted pungs", Fan::MixedShiftedPungs,
          tiles({ { C(3), 3 }, { B(4), 3 }, { C(7), 1 }, { C(8), 1 }, { C(9), 1 }, { W(3), 2 }, { D(5), 3 } }), {},
          set,
          tiles({ { C(3), 3 }, { B(4), 3 }, { C(7), 1 }, { C(8), 1 }, { C(9), 1 }, { W(3), 2 }, { D(6), 3 } }),
          set },
        { "Chicken hand", Fan::ChickenHand, chickenHand(), chickenMelds, set, chickenHand(), selfDraw },
        { "Last tile of the wall", Fan::LastTile, chows, {},
          [](auto& w) {
              selfDraw(w);
              w.lastTile = true;
          },
          chows, selfDraw },
        { "Won on the last discard", Fan::LastTileClaim, chows, {}, [](auto& w) { w.lastTileClaim = true; }, chows,
          set },
        { "Kong replacement", Fan::KongReplacement, chows, {},
          [](auto& w) {
              selfDraw(w);
              w.kongReplacement = true;
          },
          chows, selfDraw },
        { "Robbing a kong", Fan::RobbingAKong, chows, {}, [](auto& w) { w.robbedKong = true; }, chows, set },
        { "Two concealed kongs", Fan::TwoConcealedKongs,
          tiles({ { D(4), 1 }, { D(5), 1 }, { D(6), 1 }, { C(7), 1 }, { C(8), 1 }, { B(8), 2 }, { C(9), 1 } }),
          { { SetKind::Kong, C(2), true }, { SetKind::Kong, B(3), true } }, set, {}, {} },
        { "All pungs", Fan::AllPungs, tiles({ { C(2), 3 }, { B(3), 3 }, { D(4), 3 }, { B(8), 2 } }),
          { { SetKind::Pung, C(7), false } }, set,
          tiles({ { C(2), 3 }, { B(3), 1 }, { B(4), 1 }, { B(5), 1 }, { D(4), 3 }, { B(8), 2 } }), set },
        { "Mixed one suit", Fan::MixedOneSuit,
          tiles({ { C(1), 1 }, { C(2), 1 }, { C(3), 1 }, { C(4), 1 }, { C(6), 1 }, { C(7), 1 }, { C(8), 1 },
                  { C(9), 1 }, { W(3), 3 }, { C(5), 3 } }),
          {}, set,
          tiles({ { C(1), 1 }, { C(2), 1 }, { C(3), 1 }, { C(4), 1 }, { C(6), 1 }, { C(7), 1 }, { C(8), 1 },
                  { C(9), 1 }, { B(3), 3 }, { C(5), 3 } }),
          set },
        { "Mixed shifted chows", Fan::MixedShiftedChows,
          tiles({ { C(1), 1 }, { C(2), 1 }, { C(3), 1 }, { B(2), 1 }, { B(3), 1 }, { B(4), 1 }, { D(3), 1 },
                  { D(4), 1 }, { W(3), 3 }, { Dr(1), 2 }, { D(5), 1 } }),
          {}, set,
          tiles({ { C(1), 1 }, { C(2), 1 }, { C(3), 1 }, { B(2), 1 }, { B(3), 1 }, { B(4), 1 }, { D(4), 1 },
                  { D(5), 1 }, { W(3), 3 }, { Dr(1), 2 }, { D(6), 1 } }),
          set },
        { "All types", Fan::AllTypes,
          tiles({ { C(1), 1 }, { C(2), 1 }, { C(3), 1 }, { B(4), 1 }, { B(5), 1 }, { B(6), 1 }, { D(7), 3 },
                  { W(3), 3 }, { Dr(1), 2 } }),
          {}, set,
          tiles({ { C(1), 1 }, { C(2), 1 }, { C(3), 1 }, { B(4), 1 }, { B(5), 1 }, { B(6), 1 }, { D(7), 3 },
                  { W(3), 3 }, { W(4), 2 } }),
          set },
        { "Melded hand", Fan::MeldedHand, tiles({ { Dr(1), 2 } }),
          { { SetKind::Chow, C(1), false }, { SetKind::Pung, B(5), false }, { SetKind::Chow, D(2), false },
            { SetKind::Pung, W(3), false } },
          set, tiles({ { Dr(1), 2 } }), selfDraw },
        { "Two dragon pungs", Fan::TwoDragonPungs,
          tiles({ { Dr(1), 3 }, { C(1), 1 }, { C(2), 1 }, { C(3), 1 }, { B(4), 1 }, { B(5), 1 }, { B(6), 1 },
                  { D(5), 2 }, { Dr(2), 3 } }),
          {}, set,
          tiles({ { Dr(1), 3 }, { C(1), 1 }, { C(2), 1 }, { C(3), 1 }, { B(4), 1 }, { B(5), 1 }, { B(6), 1 },
                  { D(5), 2 }, { W(2), 3 } }),
          set },
        { "Outside hand", Fan::OutsideHand,
          tiles({ { C(1), 1 }, { C(2), 1 }, { C(3), 1 }, { B(7), 1 }, { B(8), 1 }, { B(9), 1 }, { D(1), 3 },
                  { W(3), 3 }, { C(9), 2 } }),
          {}, set,
          tiles({ { C(1), 1 }, { C(2), 1 }, { C(3), 1 }, { B(6), 1 }, { B(7), 1 }, { B(8), 1 }, { D(1), 3 },
                  { W(3), 3 }, { C(9), 2 } }),
          set },
        { "Fully concealed hand", Fan::FullyConcealed, chows, {}, selfDraw, chows, set },
        { "Two melded kongs", Fan::TwoMeldedKongs,
          tiles({ { D(4), 1 }, { D(5), 1 }, { D(6), 1 }, { C(7), 1 }, { C(8), 1 }, { B(8), 2 }, { C(9), 1 } }),
          { { SetKind::Kong, C(2), false }, { SetKind::Kong, B(3), false } }, set, {}, {} },
        { "Last of its kind", Fan::LastOfItsKind, chows, {}, [](auto& w) { w.lastOfItsKind = true; }, chows, set },
        { "Pung of dragons", Fan::DragonPung,
          tiles({ { Dr(1), 3 }, { C(1), 1 }, { C(2), 1 }, { C(3), 1 }, { B(4), 1 }, { B(5), 1 }, { B(6), 1 },
                  { D(7), 1 }, { D(8), 1 }, { D(9), 1 }, { B(2), 2 } }),
          {}, set,
          tiles({ { W(3), 3 }, { C(1), 1 }, { C(2), 1 }, { C(3), 1 }, { B(4), 1 }, { B(5), 1 }, { B(6), 1 },
                  { D(7), 1 }, { D(8), 1 }, { D(9), 1 }, { B(2), 2 } }),
          set },
        { "Pung of the round's wind", Fan::PrevailingWindPung,
          tiles({ { W(1), 3 }, { C(1), 1 }, { C(2), 1 }, { C(3), 1 }, { B(4), 1 }, { B(5), 1 }, { B(6), 1 },
                  { D(7), 1 }, { D(8), 1 }, { D(9), 1 }, { B(2), 2 } }),
          {}, set,
          tiles({ { W(4), 3 }, { C(1), 1 }, { C(2), 1 }, { C(3), 1 }, { B(4), 1 }, { B(5), 1 }, { B(6), 1 },
                  { D(7), 1 }, { D(8), 1 }, { D(9), 1 }, { B(2), 2 } }),
          set },
        { "Pung of your own wind", Fan::SeatWindPung,
          tiles({ { W(2), 3 }, { C(1), 1 }, { C(2), 1 }, { C(3), 1 }, { B(4), 1 }, { B(5), 1 }, { B(6), 1 },
                  { D(7), 1 }, { D(8), 1 }, { D(9), 1 }, { B(2), 2 } }),
          {}, set,
          tiles({ { W(4), 3 }, { C(1), 1 }, { C(2), 1 }, { C(3), 1 }, { B(4), 1 }, { B(5), 1 }, { B(6), 1 },
                  { D(7), 1 }, { D(8), 1 }, { D(9), 1 }, { B(2), 2 } }),
          set },
        { "Concealed hand", Fan::ConcealedHand, chows, {}, set, chows, selfDraw },
        { "All chows, no honours", Fan::AllChowsNoHonours, chows, {}, set,
          tiles({ { C(1), 1 }, { C(2), 1 }, { C(3), 1 }, { B(4), 1 }, { B(5), 1 }, { B(6), 1 }, { D(7), 1 },
                  { D(8), 1 }, { D(9), 1 }, { W(3), 2 }, { C(5), 1 }, { C(6), 1 }, { C(7), 1 } }),
          set },
        { "Tile hog", Fan::TileHog,
          tiles({ { C(3), 4 }, { C(4), 1 }, { C(5), 1 }, { B(6), 1 }, { B(7), 1 }, { B(8), 1 }, { W(3), 2 },
                  { D(2), 3 } }),
          {}, set,
          tiles({ { C(3), 3 }, { C(4), 1 }, { C(5), 1 }, { C(6), 1 }, { B(6), 1 }, { B(7), 1 }, { B(8), 1 },
                  { W(3), 2 }, { D(2), 3 } }),
          set },
        { "Double pung", Fan::DoublePung,
          tiles({ { C(3), 3 }, { D(6), 1 }, { D(7), 1 }, { D(8), 1 }, { C(5), 1 }, { C(6), 1 }, { C(7), 1 },
                  { W(3), 2 }, { B(3), 3 } }),
          {}, set,
          tiles({ { C(3), 3 }, { D(6), 1 }, { D(7), 1 }, { D(8), 1 }, { C(5), 1 }, { C(6), 1 }, { C(7), 1 },
                  { W(3), 2 }, { B(4), 3 } }),
          set },
        { "Two concealed pungs", Fan::TwoConcealedPungs,
          tiles({ { C(2), 3 }, { B(5), 3 }, { D(6), 1 }, { D(7), 1 }, { C(5), 1 }, { C(6), 1 }, { C(7), 1 },
                  { W(3), 2 }, { D(8), 1 } }),
          {}, set,
          tiles({ { C(2), 3 }, { D(6), 1 }, { D(7), 1 }, { D(8), 1 }, { C(5), 1 }, { C(6), 1 }, { C(7), 1 },
                  { W(3), 2 }, { B(5), 3 } }),
          set },
        { "Concealed kong", Fan::ConcealedKong,
          tiles({ { B(4), 1 }, { B(5), 1 }, { B(6), 1 }, { D(6), 1 }, { D(7), 1 }, { D(8), 1 }, { C(5), 1 },
                  { C(6), 1 }, { W(3), 2 }, { C(7), 1 } }),
          { { SetKind::Kong, C(2), true } }, set, {}, {} },
        { "All simples", Fan::AllSimples,
          tiles({ { C(2), 1 }, { C(3), 1 }, { C(4), 1 }, { B(4), 1 }, { B(5), 1 }, { B(6), 1 }, { D(6), 1 },
                  { D(7), 1 }, { D(8), 1 }, { C(5), 1 }, { C(6), 1 }, { B(8), 2 }, { C(7), 1 } }),
          {}, set,
          tiles({ { C(2), 1 }, { C(3), 1 }, { C(4), 1 }, { B(4), 1 }, { B(5), 1 }, { B(6), 1 }, { D(6), 1 },
                  { D(7), 1 }, { D(8), 1 }, { C(5), 1 }, { C(6), 1 }, { B(9), 2 }, { C(7), 1 } }),
          set },
        { "Pure double chow", Fan::PureDoubleChow,
          tiles({ { C(2), 2 }, { C(3), 2 }, { B(6), 1 }, { B(7), 1 }, { B(8), 1 }, { D(5), 3 }, { W(3), 2 },
                  { C(4), 2 } }),
          {}, set,
          tiles({ { C(2), 2 }, { C(3), 2 }, { B(6), 1 }, { B(7), 1 }, { B(8), 1 }, { D(5), 3 }, { W(3), 2 },
                  { C(4), 1 }, { C(1), 1 } }),
          set },
        { "Mixed double chow", Fan::MixedDoubleChow,
          tiles({ { C(2), 1 }, { C(3), 1 }, { C(4), 1 }, { B(2), 1 }, { B(3), 1 }, { D(6), 3 }, { C(7), 1 },
                  { C(8), 1 }, { C(9), 1 }, { W(3), 2 }, { B(4), 1 } }),
          {}, set,
          tiles({ { C(2), 1 }, { C(3), 1 }, { C(4), 1 }, { B(3), 1 }, { B(4), 1 }, { D(6), 3 }, { C(7), 1 },
                  { C(8), 1 }, { C(9), 1 }, { W(3), 2 }, { B(5), 1 } }),
          set },
        { "Short straight", Fan::ShortStraight,
          tiles({ { C(1), 1 }, { C(2), 1 }, { C(3), 1 }, { C(4), 1 }, { C(5), 1 }, { B(7), 3 }, { D(2), 1 },
                  { D(3), 1 }, { D(4), 1 }, { W(3), 2 }, { C(6), 1 } }),
          {}, set,
          tiles({ { C(1), 1 }, { C(2), 1 }, { C(3), 1 }, { C(5), 1 }, { C(6), 1 }, { B(7), 3 }, { D(2), 1 },
                  { D(3), 1 }, { D(4), 1 }, { W(3), 2 }, { C(7), 1 } }),
          set },
        { "Two terminal chows", Fan::TwoTerminalChows,
          tiles({ { C(1), 1 }, { C(2), 1 }, { C(3), 1 }, { C(7), 1 }, { C(8), 1 }, { B(5), 3 }, { D(2), 1 },
                  { D(3), 1 }, { D(4), 1 }, { W(3), 2 }, { C(9), 1 } }),
          {}, set,
          tiles({ { C(1), 1 }, { C(2), 1 }, { C(3), 1 }, { C(6), 1 }, { C(7), 1 }, { B(5), 3 }, { D(2), 1 },
                  { D(3), 1 }, { D(4), 1 }, { W(3), 2 }, { C(8), 1 } }),
          set },
        { "Pung of ones, nines or a wind", Fan::TerminalOrHonourPung,
          tiles({ { B(4), 1 }, { B(5), 1 }, { B(6), 1 }, { D(2), 1 }, { D(3), 1 }, { D(4), 1 }, { C(5), 1 },
                  { C(6), 1 }, { C(7), 1 }, { W(3), 2 }, { C(1), 3 } }),
          {}, set,
          tiles({ { B(4), 1 }, { B(5), 1 }, { B(6), 1 }, { D(2), 1 }, { D(3), 1 }, { D(4), 1 }, { C(5), 1 },
                  { C(6), 1 }, { C(7), 1 }, { W(3), 2 }, { C(2), 3 } }),
          set },
        { "Melded kong", Fan::MeldedKong,
          tiles({ { B(4), 1 }, { B(5), 1 }, { B(6), 1 }, { D(6), 1 }, { D(7), 1 }, { D(8), 1 }, { C(5), 1 },
                  { C(6), 1 }, { W(3), 2 }, { C(7), 1 } }),
          { { SetKind::Kong, C(2), false } }, set, {}, {} },
        { "One suit missing", Fan::OneVoidedSuit,
          tiles({ { C(1), 1 }, { C(2), 1 }, { C(3), 1 }, { C(5), 1 }, { C(6), 1 }, { C(7), 1 }, { B(4), 1 },
                  { B(5), 1 }, { B(6), 1 }, { W(3), 2 }, { B(8), 3 } }),
          {}, set,
          tiles({ { C(1), 1 }, { C(2), 1 }, { C(3), 1 }, { C(5), 1 }, { C(6), 1 }, { C(7), 1 }, { B(4), 1 },
                  { B(5), 1 }, { B(6), 1 }, { W(3), 2 }, { D(8), 3 } }),
          set },
        { "No honours", Fan::NoHonours,
          tiles({ { C(1), 1 }, { C(2), 1 }, { C(3), 1 }, { B(4), 1 }, { B(5), 1 }, { B(6), 1 }, { D(7), 3 },
                  { C(5), 1 }, { C(6), 1 }, { C(7), 1 }, { B(2), 2 } }),
          {}, set,
          tiles({ { C(1), 1 }, { C(2), 1 }, { C(3), 1 }, { B(4), 1 }, { B(5), 1 }, { B(6), 1 }, { D(7), 3 },
                  { C(5), 1 }, { C(6), 1 }, { C(7), 1 }, { W(2), 2 } }),
          set },
        { "Edge wait", Fan::EdgeWait,
          tiles({ { B(4), 1 }, { B(5), 1 }, { B(6), 1 }, { D(6), 1 }, { D(7), 1 }, { D(8), 1 }, { B(8), 3 },
                  { W(3), 2 }, { C(1), 1 }, { C(2), 1 }, { C(3), 1 } }),
          {}, set,
          tiles({ { B(4), 1 }, { B(5), 1 }, { B(6), 1 }, { D(6), 1 }, { D(7), 1 }, { D(8), 1 }, { B(8), 3 },
                  { W(3), 2 }, { C(4), 1 }, { C(5), 1 }, { C(3), 1 } }),
          set },
        { "Closed wait", Fan::ClosedWait,
          tiles({ { B(4), 1 }, { B(5), 1 }, { B(6), 1 }, { D(6), 1 }, { D(7), 1 }, { D(8), 1 }, { B(8), 3 },
                  { W(3), 2 }, { C(4), 1 }, { C(6), 1 }, { C(5), 1 } }),
          {}, set,
          tiles({ { B(4), 1 }, { B(5), 1 }, { B(6), 1 }, { D(6), 1 }, { D(7), 1 }, { D(8), 1 }, { B(8), 3 },
                  { W(3), 2 }, { C(6), 1 }, { C(7), 1 }, { C(5), 1 } }),
          set },
        { "Single wait", Fan::SingleWait,
          tiles({ { C(1), 1 }, { C(2), 1 }, { C(3), 1 }, { B(4), 1 }, { B(5), 1 }, { B(6), 1 }, { D(6), 1 },
                  { D(7), 1 }, { D(8), 1 }, { B(8), 3 }, { W(3), 2 } }),
          {}, set,
          tiles({ { C(1), 1 }, { C(2), 1 }, { C(3), 1 }, { B(4), 1 }, { B(5), 1 }, { B(6), 1 }, { D(6), 1 },
                  { D(7), 1 }, { D(8), 1 }, { B(8), 3 }, { C(4), 2 } }),
          set },
        { "Self-drawn", Fan::SelfDrawn, chickenHand(), chickenMelds, selfDraw, chickenHand(), set },
        { "Flower or season", Fan::Flower, chows, {}, [](auto& w) { w.bonus = { F(1), S(3) }; }, chows, set },
    };

    std::set<int> covered;
    bool all = true;
    bool nearAll = true;
    for (const Fixture& f : fixtures) {
        const auto w = coWin(f.concealed, f.melds, f.how);
        if (countOf(w, f.fan) == 0) {
            std::printf("      chinese official: %s not scored: %s\n", f.name, itemsOf(w).c_str());
            all = false;
        }
        covered.insert(int(f.fan));
        if (!f.near.empty() || f.nearHow) {
            const auto n = coWin(f.near.empty() ? f.concealed : f.near, f.melds, f.nearHow);
            // A near miss must itself be a complete hand: scoring nothing on a hand
            // that is not a win proves nothing about the pattern (GHUB-0340).
            if (!n.has_value()) {
                std::printf("      chinese official: %s near miss is not a complete hand\n", f.name);
                nearAll = false;
            } else if (countOf(n, f.fan) != 0) {
                std::printf("      chinese official: %s still scored by its near miss: %s\n", f.name,
                            itemsOf(n).c_str());
                nearAll = false;
            }
        }
    }
    check(all, "chinese official: every § 4.4 pattern scores on a hand that holds it (INV-2)");
    check(nearAll, "chinese official: and not on the near miss beside it (INV-2)");
    check(covered.size() == co().fanList().size(), "chinese official: and the fixtures cover every pattern");
}

// INV-3: a pattern a scored pattern's row rules out is struck.
void officialExclusions()
{
    using namespace mj;
    using mahjong::Fan;
    const auto& fives = mahjong::ChineseOfficialRules::excludes(Fan::AllFives);
    check(std::find(fives.begin(), fives.end(), Fan::NoHonours) != fives.end(),
          "chinese official: All fives directly excludes No honours");
    // South holds all four wind pungs, so its own wind is among them.
    const auto winds = coWin(tiles({ { W(1), 3 }, { W(2), 3 }, { W(3), 3 }, { C(1), 2 }, { W(4), 3 } }));
    check(countOf(winds, Fan::BigFourWinds) == 1 && countOf(winds, Fan::SeatWindPung) == 0
              && countOf(winds, Fan::BigThreeWinds) == 0 && countOf(winds, Fan::AllPungs) == 0
              && countOf(winds, Fan::TerminalOrHonourPung) == 0,
          "chinese official: Big four winds strikes Seat wind, Big three winds, All pungs (INV-3)");
    const auto drawn = coWin(chowHand(), {}, selfDraw);
    check(countOf(drawn, Fan::FullyConcealed) == 1 && countOf(drawn, Fan::SelfDrawn) == 0,
          "chinese official: Fully concealed strikes Self-drawn (INV-3)");
    const auto pairs = coWin(
        tiles({ { C(1), 2 }, { C(3), 2 }, { C(5), 2 }, { B(2), 2 }, { B(7), 2 }, { D(4), 2 }, { W(3), 2 } }));
    check(countOf(pairs, Fan::SevenPairs) == 1 && countOf(pairs, Fan::ConcealedHand) == 0,
          "chinese official: Seven pairs strikes Concealed hand (INV-3)");
    // Per pung, not per hand: a dragon pung leaves a pung of nines its point.
    const auto mixed = coWin(tiles({ { Dr(1), 3 }, { C(1), 1 }, { C(2), 1 }, { C(3), 1 }, { B(4), 1 }, { B(5), 1 },
                                     { B(6), 1 }, { D(5), 2 }, { C(9), 3 } }));
    check(countOf(mixed, Fan::DragonPung) == 1 && countOf(mixed, Fan::TerminalOrHonourPung) == 1,
          "chinese official: a dragon pung and a pung of nines both score (book, Two melded kongs)");
}

// INV-4: the account-once rule.
void officialAccountOnce()
{
    using namespace mj;
    using mahjong::Fan;
    const auto pairCount = [](const auto& w) {
        return countOf(w, Fan::PureDoubleChow) + countOf(w, Fan::MixedDoubleChow) + countOf(w, Fan::ShortStraight)
            + countOf(w, Fan::TwoTerminalChows);
    };
    // 2-3-4 and 5-6-7 in circles and diamonds: four two-chow patterns, a loop.
    const auto loop = coWin(tiles({ { C(2), 1 }, { C(3), 1 }, { C(4), 1 }, { C(5), 1 }, { C(6), 1 }, { C(7), 1 },
                                    { D(2), 1 }, { D(3), 1 }, { D(4), 1 }, { D(5), 1 }, { D(6), 1 }, { W(3), 2 },
                                    { D(7), 1 } }));
    check(pairCount(loop) == 3,
          "chinese official: four chows holding four two-chow patterns score three of them (INV-4)");
    // A pure straight and a second 1-2-3: the fourth chow joins it once.
    const auto straight = coWin(tiles({ { C(1), 2 }, { C(2), 2 }, { C(3), 2 }, { C(4), 1 }, { C(5), 1 }, { C(6), 1 },
                                        { C(7), 1 }, { C(8), 1 }, { B(5), 2 }, { C(9), 1 } }));
    check(countOf(straight, Fan::PureStraight) == 1 && pairCount(straight) == 1,
          "chinese official: a pure straight and a fourth chow score one two-chow pattern more (INV-4)");
}

// INV-5: a wait pattern needs one face alone to have finished the hand.
void officialWaits()
{
    using namespace mj;
    using mahjong::Fan;
    const auto edge = coWin(tiles({ { B(4), 1 }, { B(5), 1 }, { B(6), 1 }, { D(6), 1 }, { D(7), 1 }, { D(8), 1 },
                                    { B(8), 3 }, { W(3), 2 }, { C(1), 1 }, { C(2), 1 }, { C(3), 1 } }));
    const auto open = coWin(tiles({ { B(4), 1 }, { B(5), 1 }, { B(6), 1 }, { D(6), 1 }, { D(7), 1 }, { D(8), 1 },
                                    { B(8), 3 }, { W(3), 2 }, { C(4), 1 }, { C(5), 1 }, { C(3), 1 } }));
    check(edge && edge->first.waits == 1 && countOf(edge, Fan::EdgeWait) == 1,
          "chinese official: One-Two waiting only on the Three scores Edge wait (INV-5)");
    check(open && open->first.waits == 2 && countOf(open, Fan::EdgeWait) == 0 && countOf(open, Fan::ClosedWait) == 0,
          "chinese official: Four-Five waiting on Three or Six scores no wait (INV-5)");
}

// INV-6: 8 points to win, flowers aside.
void officialMinimum()
{
    using namespace mj;
    using mahjong::Action;
    // Seat 1, South: concealed hand, all chows, all simples and one mixed
    // double chow -- 7 points -- waiting on the Four or Seven of Diamonds.
    const std::vector<Face> waiting = tiles({ { C(2), 1 }, { C(3), 1 }, { C(4), 1 }, { B(2), 1 }, { B(3), 1 },
                                              { B(4), 1 }, { D(5), 1 }, { D(6), 1 }, { C(6), 1 }, { C(7), 1 },
                                              { C(8), 1 }, { B(5), 2 }, { F(1), 1 }, { S(2), 1 } });
    const std::vector<Face> junk = tiles({ { D(1), 3 }, { B(9), 3 }, { W(3), 1 }, { Dr(3), 1 }, { C(9), 1 },
                                           { W(2), 1 }, { D(7), 1 }, { W(4), 1 }, { Dr(1), 1 }, { Dr(2), 1 } });
    {
        std::array<std::vector<Face>, 4> hands { { junk, waiting, {}, {} } };
        mahjong::Hand h = mahjong::Hand::arranged(co(), hands, tiles({ { C(1), 10 } }), 0, 0, 1);
        const auto w = h.winOn(1, D(7), 0, false);
        check(w && w->second.qualifying == 7 && w->second.total == 9,
              "chinese official: a 7-point hand with two flowers totals 9, 7 toward the minimum");
        h.play({ 0, Action::Discard, D(7), 0 });
        check(!offers(h, 1, Action::Win), "chinese official: so Win is not offered for it (INV-6)");
    }
    {
        std::array<std::vector<Face>, 4> hands { { junk, waiting, {}, {} } };
        mahjong::Hand h = mahjong::Hand::arranged(co(), hands, tiles({ { D(7), 1 }, { C(1), 10 } }), 0, 0, 1);
        h.play({ 0, Action::Discard, W(4), 0 });
        passAll(h);
        const auto w = h.winFor(1);
        check(h.toMove() == 1 && w && w->second.qualifying == 9 && offers(h, 1, Action::Win),
              "chinese official: the same hand drawn yourself is fully concealed, 9, and may win (INV-6)");
    }
}

// INV-7: the shapes win under Chinese Official, and only Thirteen orphans
// under Hong Kong too.
void officialShapes()
{
    using namespace mj;
    const std::vector<Face> pairs =
        tiles({ { C(1), 2 }, { C(3), 2 }, { C(5), 2 }, { B(2), 2 }, { B(7), 2 }, { D(4), 2 }, { W(3), 2 } });
    const std::vector<Face> knitted = tiles({ { C(1), 1 }, { C(4), 1 }, { C(7), 1 }, { B(2), 1 }, { B(5), 1 },
                                              { B(8), 1 }, { D(3), 1 }, { D(6), 1 }, { Dr(1), 3 }, { C(5), 2 },
                                              { D(9), 1 } });
    const std::vector<Face> honours = tiles({ { C(1), 1 }, { C(4), 1 }, { C(7), 1 }, { B(2), 1 }, { B(5), 1 },
                                              { B(8), 1 }, { D(3), 1 }, { D(6), 1 }, { W(1), 1 }, { W(2), 1 },
                                              { W(3), 1 }, { W(4), 1 }, { Dr(1), 1 }, { Dr(2), 1 } });
    const std::vector<Face> orphans =
        tiles({ { C(1), 2 }, { C(9), 1 }, { B(1), 1 }, { B(9), 1 }, { D(1), 1 }, { D(9), 1 }, { W(1), 1 },
                { W(2), 1 }, { W(3), 1 }, { W(4), 1 }, { Dr(1), 1 }, { Dr(2), 1 }, { Dr(3), 1 } });
    bool official = true;
    bool hongKong = true;
    for (const auto* hand : { &pairs, &knitted, &honours }) {
        official = official && coWin(*hand).has_value();
        hongKong = hongKong && !coWin(*hand, {}, {}, &hk()).has_value();
    }
    check(official && coWin(orphans).has_value(),
          "chinese official: seven pairs, the knitted hands and thirteen orphans win (INV-7)");
    check(hongKong && coWin(orphans, {}, {}, &hk()).has_value(),
          "chinese official: under Hong Kong only thirteen orphans of them does (INV-7)");
}

// INV-8: 8 from every loser, the hand's points from whoever pays them.
void officialPayments()
{
    using namespace mj;
    mahjong::WinContext win;
    win.winner = 1;
    win.payer = 0;
    mahjong::HandScore ten;
    ten.points = 10;
    const std::array<int, 4> discard = co().settle(win, ten);
    check(discard == std::array<int, 4> { -18, 34, -8, -8 },
          "chinese official: a 10-point win on a discard takes 18 from the thrower and 8 from the others (INV-8)");
    win.payer = -1;
    const std::array<int, 4> drawn = co().settle(win, ten);
    check(drawn == std::array<int, 4> { -18, 54, -18, -18 },
          "chinese official: self-drawn, 18 from each (INV-8)");
}

// INV-9 and INV-11: whole games between four computer seats.
void officialGamesEnd()
{
    using namespace mj;
    int hands = 0;
    int won = 0;
    bool ended = true;
    bool held = true;
    bool zero = true;
    bool dealt = true;
    bool minimum = true;
    bool four = true;
    for (std::uint32_t seed = 1; seed <= 6; ++seed) {
        const GameRun r = playGame(mahjong::Length::EastRound, seed, mahjong::RuleSetId::ChineseOfficial);
        hands += r.hands;
        won += r.won;
        ended = ended && r.ended;
        held = held && r.tilesHeld;
        zero = zero && r.zeroSum;
        dealt = dealt && r.dealMoved;
        minimum = minimum && r.minimumKept;
        four = four && r.hands == 4;
    }
    std::printf("      chinese official: %d of %d hands won across six East rounds\n", won, hands);
    check(ended && four, "chinese official: every East round ends after exactly four hands (INV-9)");
    check(dealt, "chinese official: and the deal passes after every hand, won or drawn (INV-9)");
    check(minimum, "chinese official: every win is worth 8 points without flowers (INV-11)");
    check(hands > 0 && won * 5 >= hands, "chinese official: at least one hand in five is won (INV-11)");
    check(held, "chinese official: every tile is somewhere, once, after every move");
    check(zero, "chinese official: every hand's payments sum to zero (INV-8)");
}

// INV-10: the last discard, the last of its kind, and a flower after a kong.
void officialLastTiles()
{
    using namespace mj;
    using mahjong::Action;
    using mahjong::Fan;
    // Seat 1 waits on the Five of Circles between its Four and Six.
    const std::vector<Face> waiting = tiles({ { C(4), 1 }, { C(6), 1 }, { B(1), 1 }, { B(2), 1 }, { B(3), 1 },
                                              { D(7), 1 }, { D(8), 1 }, { D(9), 1 }, { W(3), 3 }, { Dr(1), 2 } });
    {
        // An empty wall: the discard is the last tile anyone can win on.
        const std::vector<Face> junk = tiles({ { D(1), 3 }, { B(9), 3 }, { W(4), 3 }, { Dr(3), 3 }, { C(5), 2 } });
        std::array<std::vector<Face>, 4> hands { { junk, waiting, {}, {} } };
        mahjong::Hand h = mahjong::Hand::arranged(co(), hands, {}, 0, 0, 1);
        const auto w = h.winOn(1, C(5), 0, false);
        check(w && countOf(w, Fan::LastTileClaim) == 1,
              "chinese official: a win on the discard after the wall empties is Won on the last discard (INV-10)");
    }
    {
        // Three Fives thrown and passed, then the fourth: the last of its kind.
        const std::vector<Face> east = tiles({ { C(5), 2 }, { D(1), 3 }, { B(9), 3 }, { W(4), 3 }, { Dr(3), 3 } });
        const std::vector<Face> west = tiles({ { C(5), 1 }, { D(2), 3 }, { B(8), 3 }, { W(1), 3 }, { Dr(2), 3 } });
        const std::vector<Face> north = tiles({ { C(5), 1 }, { D(3), 3 }, { B(7), 3 }, { W(2), 3 }, { C(9), 3 } });
        std::array<std::vector<Face>, 4> hands { { east, waiting, west, north } };
        // Each seat draws a tile it throws straight back.
        mahjong::Hand h = mahjong::Hand::arranged(co(), hands, tiles({ { C(1), 1 }, { C(2), 1 }, { C(3), 1 },
                                                                       { C(7), 1 }, { C(8), 1 } }),
                                                  0, 0, 1);
        h.play({ 0, Action::Discard, C(5), 0 });
        passAll(h);
        h.play({ 1, Action::Discard, C(1), 0 });
        passAll(h);
        h.play({ 2, Action::Discard, C(5), 0 });
        passAll(h);
        h.play({ 3, Action::Discard, C(5), 0 }); // two lie in the pools
        const auto two = h.winOn(1, C(5), 3, false);
        passAll(h);
        h.play({ 0, Action::Discard, C(5), 0 }); // the fourth, three in the pools
        const auto three = h.winOn(1, C(5), 0, false);
        check(two && countOf(two, Fan::LastOfItsKind) == 0 && three && countOf(three, Fan::LastOfItsKind) == 1,
              "chinese official: a Five whose other three are in the pools is Last of its kind; with two, not "
              "(INV-10)");
    }
    {
        // A kong whose replacement is a flower: the win on the flower's
        // replacement is self-drawn, not on a kong's replacement.
        const std::vector<Face> south = tiles({ { B(6), 4 }, { C(1), 1 }, { C(2), 1 }, { C(3), 1 }, { B(1), 1 },
                                                { B(2), 1 }, { B(3), 1 }, { D(7), 1 }, { D(8), 1 }, { W(3), 2 } });
        std::array<std::vector<Face>, 4> plain { { {}, south, {}, {} } };
        mahjong::Hand h = mahjong::Hand::arranged(co(), plain, tiles({ { C(1), 4 }, { D(9), 1 } }), 1, 0, 1);
        h.play({ 1, Action::ConcealedKong, B(6), 0 });
        const auto direct = h.winFor(1);
        mahjong::Hand f = mahjong::Hand::arranged(co(), plain, tiles({ { C(1), 4 }, { D(9), 1 }, { F(2), 1 } }), 1, 0,
                                                  1);
        f.play({ 1, Action::ConcealedKong, B(6), 0 });
        const auto flowered = f.winFor(1);
        check(direct && countOf(direct, Fan::KongReplacement) == 1,
              "chinese official: the tile replacing a kong wins as a kong's replacement (INV-10)");
        check(flowered && countOf(flowered, Fan::KongReplacement) == 0 && countOf(flowered, Fan::FullyConcealed) == 1,
              "chinese official: a flower's replacement after a kong is self-drawn instead (INV-10)");
    }
}

// ---------------------------------------------------------------------------
// Japanese Riichi rules (GHUB-0244)
//
// The spec's § 5. A hand read through bestWin is South's in an East round, won
// on a discard from East, its winning tile listed last, unless it says
// otherwise. A table hand is built with Hand::arranged on a wall ending in the
// fourteen-tile dead wall riichiWall() lays out; East deals.
// ---------------------------------------------------------------------------

namespace mj {

const mahjong::RuleSet& jr()
{
    return mahjong::ruleSet(mahjong::RuleSetId::JapaneseRiichi);
}

using Win = std::optional<std::pair<mahjong::WinContext, mahjong::HandScore>>;

Win jrWin(const std::vector<Face>& concealed, const std::vector<mahjong::Meld>& melds = {}, const How& how = {})
{
    return coWin(concealed, melds, how, &jr());
}

// The value of the win's first item of `fan`, or 0.
int valueIn(const Win& w, mahjong::Fan fan)
{
    if (!w)
        return 0;
    for (const mahjong::ScoreItem& i : w->second.items)
        if (i.fan == fan)
            return i.value;
    return 0;
}

mahjong::Meld claimed(mahjong::SetKind kind, Face t)
{
    return { kind, t, false };
}

mahjong::Meld hidden(mahjong::SetKind kind, Face t)
{
    return { kind, t, true };
}

How both(How a, How b)
{
    return [a, b](mahjong::WinContext& w) {
        a(w);
        b(w);
    };
}

const How riichiOn = [](mahjong::WinContext& w) { w.riichi = true; };

// A live wall, then the dead wall as Hand reads it. Counted from the last
// tile: the 1st to 4th are the kongs' replacements, the 5th the dora
// indicator and the 6th its ura, then each kan dora indicator and its ura.
// Every place not given holds a North wind.
std::vector<Face> riichiWall(std::vector<Face> live, Face dora, std::vector<Face> replacements = {},
                             std::vector<Face> kanDora = {}, Face ura = W(4))
{
    std::array<Face, 14> dead {};
    dead.fill(W(4));
    const auto fromLast = [&dead](int k) -> Face& { return dead[std::size_t(14 - k)]; };
    for (std::size_t i = 0; i < replacements.size(); ++i)
        fromLast(int(i) + 1) = replacements[i];
    fromLast(5) = dora;
    fromLast(6) = ura;
    for (std::size_t j = 0; j < kanDora.size(); ++j)
        fromLast(7 + 2 * int(j)) = kanDora[j];
    live.insert(live.end(), dead.begin(), dead.end());
    return live;
}

// Thirteen tiles that wait on nothing and pair nothing.
std::vector<Face> junk()
{
    return { C(1), C(4), C(7), B(2), B(5), B(8), D(3), D(6), D(9), W(1), W(2), W(4), Dr(1) };
}

std::vector<mahjong::Meld> withMeld(std::vector<mahjong::Meld> melds, mahjong::Meld more)
{
    melds.push_back(more);
    return melds;
}

std::vector<Face> plus(std::vector<Face> tiles, std::initializer_list<Face> more)
{
    tiles.insert(tiles.end(), more);
    return tiles;
}

// The seat to move throws the tile it drew, or its first tile when it drew
// none.
void throwDrawn(mahjong::Hand& h)
{
    const int s = h.toMove();
    if (s < 0)
        return;
    for (const mahjong::Move& m : h.legalMoves(s))
        if (m.action == mahjong::Action::Discard && (h.seat(s).drawn == 0 || m.tile == h.seat(s).drawn)) {
            h.play(m);
            return;
        }
}

// Plays on, passing every claim and throwing every drawn tile, until `seat`
// is to move or the hand is over.
void playUntil(mahjong::Hand& h, int seat)
{
    for (int step = 0; step < 400 && h.phase() != mahjong::Phase::Over; ++step) {
        if (h.phase() == mahjong::Phase::Turn) {
            if (h.toMove() == seat)
                return;
            throwDrawn(h);
        } else {
            passAll(h);
        }
    }
}

std::vector<Face> discardsOf(const mahjong::Hand& h, int seat, mahjong::Action action = mahjong::Action::Discard)
{
    std::vector<Face> out;
    for (const mahjong::Move& m : h.legalMoves(seat))
        if (m.action == action)
            out.push_back(m.tile);
    return out;
}

} // namespace mj

// INV-1: the yaku list and its open values, against § 4.7 written out again.
void riichiYakuList()
{
    using namespace mj;
    using mahjong::Fan;
    using mahjong::RiichiRules;
    constexpr int Y = RiichiRules::kYakuman;
    struct Row {
        Fan fan;
        int concealed;
        int open;
    };
    const std::vector<Row> book {
        { Fan::Riichi, 1, 0 },          { Fan::Ippatsu, 1, 0 },
        { Fan::FullyConcealed, 1, 0 },  { Fan::Pinfu, 1, 0 },
        { Fan::PureDoubleChow, 1, 0 },  { Fan::AllSimples, 1, 1 },
        { Fan::DragonPung, 1, 1 },      { Fan::SeatWindPung, 1, 1 },
        { Fan::PrevailingWindPung, 1, 1 }, { Fan::KongReplacement, 1, 1 },
        { Fan::RobbingAKong, 1, 1 },    { Fan::LastTile, 1, 1 },
        { Fan::LastTileClaim, 1, 1 },   { Fan::DoubleRiichi, 2, 0 },
        { Fan::SevenDifferentPairs, 2, 0 }, { Fan::MixedTripleChow, 2, 1 },
        { Fan::PureStraight, 2, 1 },    { Fan::HalfOutsideHand, 2, 1 },
        { Fan::TriplePung, 2, 2 },      { Fan::ThreeConcealedPungs, 2, 2 },
        { Fan::ThreeKongs, 2, 2 },      { Fan::AllPungs, 2, 2 },
        { Fan::SmallThreeDragons, 2, 2 }, { Fan::AllTerminalsAndHonours, 2, 2 },
        { Fan::TwicePureDoubleChow, 3, 0 }, { Fan::MixedOneSuit, 3, 2 },
        { Fan::FullOutsideHand, 3, 2 }, { Fan::BlessingOfMan, 5, 0 },
        { Fan::PureOneSuit, 6, 5 },     { Fan::ThirteenOrphans, Y, 0 },
        { Fan::NineGates, Y, 0 },       { Fan::HeavenlyHand, Y, 0 },
        { Fan::BlessingOfEarth, Y, 0 }, { Fan::FourConcealedPungs, Y, 0 },
        { Fan::FourKongs, Y, Y },       { Fan::AllGreen, Y, Y },
        { Fan::AllTerminals, Y, Y },    { Fan::AllHonours, Y, Y },
        { Fan::BigThreeDragons, Y, Y }, { Fan::SmallFourWinds, Y, Y },
        { Fan::BigFourWinds, Y, Y },
    };
    const std::vector<mahjong::ScoreItem> list = jr().fanList();
    bool same = list.size() == book.size();
    for (std::size_t i = 0; same && i < book.size(); ++i)
        same = list[i].fan == book[i].fan && list[i].value == book[i].concealed
            && RiichiRules::openValue(book[i].fan) == book[i].open;
    check(same, "riichi: the yaku list holds § 4.7's rows and yakuman, each with its han and open value (INV-1)");
}

// INV-2: each yaku on a hand holding it, and not on a near miss; a
// concealed-only row loses the item with a set claimed, an open row scores
// its open value.
void riichiEveryYaku()
{
    using namespace mj;
    using mahjong::Fan;
    using mahjong::RiichiRules;
    using K = mahjong::SetKind;
    struct Case {
        Fan fan;
        Win hit;
        Win miss;
        std::optional<Win> withAClaim; // none where the shape cannot hold a claimed set
    };
    const How draw = selfDraw;
    const How man = [](mahjong::WinContext& w) { w.firstGoRound = true; };

    // Pinfu: four chows, a pair of no value, won at either end of 5-6-7.
    const std::vector<Face> p = tiles({ { C(1), 1 }, { C(2), 1 }, { C(3), 1 }, { B(4), 1 }, { B(5), 1 },
                                        { B(6), 1 }, { D(7), 1 }, { D(8), 1 }, { D(9), 1 }, { B(2), 2 },
                                        { C(5), 1 }, { C(6), 1 }, { C(7), 1 } });
    // The same with 1-2-3 of circles claimed.
    const std::vector<Face> po(p.begin() + 3, p.end());
    const std::vector<mahjong::Meld> pm { claimed(K::Chow, C(1)) };
    const auto honourPung = [&](Fan fan, Face h) {
        const auto hand = [](Face pung) {
            return tiles({ { pung, 3 }, { C(1), 1 }, { C(2), 1 }, { C(3), 1 }, { B(4), 1 }, { B(5), 1 },
                           { B(6), 1 }, { B(2), 2 }, { D(7), 1 }, { D(8), 1 }, { D(9), 1 } });
        };
        const std::vector<Face> whole = hand(h);
        const std::vector<Face> rest(whole.begin() + 3, whole.end());
        return Case { fan, jrWin(whole), jrWin(hand(W(3))), jrWin(rest, { claimed(K::Pung, h) }) };
    };
    const std::vector<mahjong::Meld> kongs { hidden(K::Kong, C(2)), hidden(K::Kong, B(7)), hidden(K::Kong, D(4)) };
    const std::vector<mahjong::Meld> openKongs { claimed(K::Kong, C(2)), claimed(K::Kong, B(7)),
                                                 claimed(K::Kong, D(4)) };

    const std::vector<Case> cases {
        { Fan::Riichi, jrWin(p, {}, riichiOn), jrWin(p), jrWin(po, pm, riichiOn) },
        { Fan::Ippatsu, jrWin(p, {}, both(riichiOn, [](mahjong::WinContext& w) { w.ippatsu = true; })),
          jrWin(p, {}, riichiOn),
          jrWin(po, pm, both(riichiOn, [](mahjong::WinContext& w) { w.ippatsu = true; })) },
        { Fan::FullyConcealed, jrWin(p, {}, draw), jrWin(p), jrWin(po, pm, draw) },
        { Fan::Pinfu, jrWin(p),
          jrWin(tiles({ { C(5), 1 }, { C(6), 1 }, { C(7), 1 }, { B(4), 1 }, { B(5), 1 }, { B(6), 1 }, { D(7), 1 },
                        { D(8), 1 }, { D(9), 1 }, { B(2), 2 }, { C(1), 1 }, { C(2), 1 }, { C(3), 1 } }),
                {}, riichiOn),
          jrWin(po, pm, riichiOn) },
        { Fan::PureDoubleChow,
          jrWin(tiles({ { C(1), 2 }, { C(2), 2 }, { C(3), 2 }, { B(4), 1 }, { B(5), 1 }, { B(6), 1 }, { B(8), 2 },
                        { D(2), 1 }, { D(3), 1 }, { D(4), 1 } })),
          jrWin(tiles({ { C(1), 1 }, { C(2), 2 }, { C(3), 2 }, { C(4), 1 }, { B(4), 1 }, { B(5), 1 }, { B(6), 1 },
                        { B(8), 2 }, { D(2), 1 }, { D(3), 1 }, { D(4), 1 } })),
          jrWin(tiles({ { C(1), 1 }, { C(2), 1 }, { C(3), 1 }, { B(4), 1 }, { B(5), 1 }, { B(6), 1 }, { B(8), 2 },
                        { D(2), 1 }, { D(3), 1 }, { D(4), 1 } }),
                { claimed(K::Chow, C(1)) }) },
        { Fan::AllSimples,
          jrWin(tiles({ { C(2), 1 }, { C(3), 1 }, { C(4), 1 }, { B(4), 1 }, { B(5), 1 }, { B(6), 1 }, { D(5), 1 },
                        { D(6), 1 }, { D(7), 1 }, { C(6), 1 }, { C(7), 1 }, { B(3), 2 }, { C(8), 1 } })),
          jrWin(tiles({ { C(1), 1 }, { C(2), 1 }, { C(3), 1 }, { B(4), 1 }, { B(5), 1 }, { B(6), 1 }, { D(5), 1 },
                        { D(6), 1 }, { D(7), 1 }, { C(6), 1 }, { C(7), 1 }, { B(3), 2 }, { C(8), 1 } })),
          jrWin(tiles({ { B(4), 1 }, { B(5), 1 }, { B(6), 1 }, { D(5), 1 }, { D(6), 1 }, { D(7), 1 }, { C(6), 1 },
                        { C(7), 1 }, { B(3), 2 }, { C(8), 1 } }),
                { claimed(K::Chow, C(2)) }) },
        honourPung(Fan::DragonPung, Dr(1)),
        honourPung(Fan::SeatWindPung, W(2)),
        honourPung(Fan::PrevailingWindPung, W(1)),
        { Fan::KongReplacement,
          jrWin(po, { hidden(K::Kong, B(5)) },
                both(draw, [](mahjong::WinContext& w) { w.kongReplacement = true; })),
          jrWin(po, { hidden(K::Kong, B(5)) }, draw),
          jrWin(po, { claimed(K::Kong, B(5)) },
                both(draw, [](mahjong::WinContext& w) { w.kongReplacement = true; })) },
        { Fan::RobbingAKong, jrWin(p, {}, [](mahjong::WinContext& w) { w.robbedKong = true; }), jrWin(p),
          jrWin(po, pm, [](mahjong::WinContext& w) { w.robbedKong = true; }) },
        { Fan::LastTile, jrWin(p, {}, both(draw, [](mahjong::WinContext& w) { w.lastTile = true; })),
          jrWin(p, {}, draw), jrWin(po, pm, both(draw, [](mahjong::WinContext& w) { w.lastTile = true; })) },
        { Fan::LastTileClaim, jrWin(p, {}, [](mahjong::WinContext& w) { w.lastTileClaim = true; }), jrWin(p),
          jrWin(po, pm, [](mahjong::WinContext& w) { w.lastTileClaim = true; }) },
        { Fan::DoubleRiichi, jrWin(p, {}, [](mahjong::WinContext& w) { w.doubleRiichi = true; }),
          jrWin(p, {}, riichiOn), jrWin(po, pm, [](mahjong::WinContext& w) { w.doubleRiichi = true; }) },
        { Fan::SevenDifferentPairs,
          jrWin(tiles({ { C(1), 2 }, { C(4), 2 }, { B(2), 2 }, { B(7), 2 }, { D(3), 2 }, { W(1), 2 }, { Dr(2), 2 } })),
          jrWin(tiles({ { C(1), 4 }, { C(4), 2 }, { B(2), 2 }, { B(7), 2 }, { D(3), 2 }, { Dr(2), 2 } })),
          std::nullopt },
        { Fan::MixedTripleChow,
          jrWin(tiles({ { C(2), 1 }, { C(3), 1 }, { C(4), 1 }, { B(2), 1 }, { B(3), 1 }, { B(4), 1 }, { D(2), 1 },
                        { D(3), 1 }, { D(4), 1 }, { C(6), 1 }, { C(7), 1 }, { C(8), 1 }, { B(9), 2 } })),
          jrWin(tiles({ { C(2), 1 }, { C(3), 1 }, { C(4), 1 }, { B(2), 1 }, { B(3), 1 }, { B(4), 1 }, { D(3), 1 },
                        { D(4), 1 }, { D(5), 1 }, { C(6), 1 }, { C(7), 1 }, { C(8), 1 }, { B(9), 2 } })),
          jrWin(tiles({ { B(2), 1 }, { B(3), 1 }, { B(4), 1 }, { D(2), 1 }, { D(3), 1 }, { D(4), 1 }, { C(6), 1 },
                        { C(7), 1 }, { C(8), 1 }, { B(9), 2 } }),
                { claimed(K::Chow, C(2)) }) },
        { Fan::PureStraight,
          jrWin(tiles({ { C(1), 1 }, { C(2), 1 }, { C(3), 1 }, { C(4), 1 }, { C(5), 1 }, { C(6), 1 }, { C(7), 1 },
                        { C(8), 1 }, { C(9), 1 }, { B(2), 1 }, { B(3), 1 }, { B(4), 1 }, { D(5), 2 } })),
          jrWin(tiles({ { C(1), 1 }, { C(2), 1 }, { C(3), 1 }, { C(4), 1 }, { C(5), 1 }, { C(6), 2 }, { C(7), 1 },
                        { C(8), 1 }, { B(2), 1 }, { B(3), 1 }, { B(4), 1 }, { D(5), 2 } })),
          jrWin(tiles({ { C(4), 1 }, { C(5), 1 }, { C(6), 1 }, { C(7), 1 }, { C(8), 1 }, { C(9), 1 }, { B(2), 1 },
                        { B(3), 1 }, { B(4), 1 }, { D(5), 2 } }),
                { claimed(K::Chow, C(1)) }) },
        { Fan::HalfOutsideHand,
          jrWin(tiles({ { C(1), 1 }, { C(2), 1 }, { C(3), 1 }, { B(7), 1 }, { B(8), 1 }, { B(9), 1 }, { W(3), 3 },
                        { D(1), 1 }, { D(2), 1 }, { D(3), 1 }, { Dr(1), 2 } })),
          jrWin(tiles({ { C(1), 1 }, { C(2), 1 }, { C(3), 1 }, { B(7), 1 }, { B(8), 1 }, { B(9), 1 }, { W(3), 3 },
                        { D(2), 1 }, { D(3), 1 }, { D(4), 1 }, { Dr(1), 2 } })),
          jrWin(tiles({ { B(7), 1 }, { B(8), 1 }, { B(9), 1 }, { W(3), 3 }, { D(1), 1 }, { D(2), 1 }, { D(3), 1 },
                        { Dr(1), 2 } }),
                { claimed(K::Chow, C(1)) }) },
        { Fan::FullOutsideHand,
          jrWin(tiles({ { C(1), 1 }, { C(2), 1 }, { C(3), 1 }, { B(7), 1 }, { B(8), 1 }, { B(9), 1 }, { D(1), 3 },
                        { D(7), 1 }, { D(8), 1 }, { D(9), 1 }, { C(9), 2 } })),
          jrWin(tiles({ { C(1), 1 }, { C(2), 1 }, { C(3), 1 }, { B(7), 1 }, { B(8), 1 }, { B(9), 1 }, { D(1), 3 },
                        { D(6), 1 }, { D(7), 1 }, { D(8), 1 }, { C(9), 2 } })),
          jrWin(tiles({ { B(7), 1 }, { B(8), 1 }, { B(9), 1 }, { D(1), 3 }, { D(7), 1 }, { D(8), 1 }, { D(9), 1 },
                        { C(9), 2 } }),
                { claimed(K::Chow, C(1)) }) },
        { Fan::TriplePung,
          jrWin(tiles({ { C(5), 3 }, { B(5), 3 }, { D(5), 3 }, { C(1), 1 }, { C(2), 1 }, { C(3), 1 }, { W(3), 2 } })),
          jrWin(tiles({ { C(5), 3 }, { B(5), 3 }, { D(6), 3 }, { C(1), 1 }, { C(2), 1 }, { C(3), 1 }, { W(3), 2 } })),
          jrWin(tiles({ { B(5), 3 }, { D(5), 3 }, { C(1), 1 }, { C(2), 1 }, { C(3), 1 }, { W(3), 2 } }),
                { claimed(K::Pung, C(5)) }) },
        { Fan::ThreeConcealedPungs,
          jrWin(tiles({ { C(2), 3 }, { B(7), 3 }, { D(4), 3 }, { C(5), 1 }, { C(6), 1 }, { C(7), 1 }, { W(3), 2 } })),
          // Won on the discard that finishes the Four of Diamonds: that pung
          // was not held concealed.
          jrWin(tiles({ { C(2), 3 }, { B(7), 3 }, { D(4), 2 }, { C(5), 1 }, { C(6), 1 }, { C(7), 1 }, { W(3), 2 },
                        { D(4), 1 } })),
          jrWin(tiles({ { C(2), 3 }, { B(7), 3 }, { D(4), 3 }, { W(3), 2 } }), { claimed(K::Chow, C(5)) }) },
        { Fan::ThreeKongs, jrWin(tiles({ { C(5), 1 }, { C(6), 1 }, { C(7), 1 }, { W(3), 2 } }), kongs),
          jrWin(tiles({ { C(5), 1 }, { C(6), 1 }, { C(7), 1 }, { W(3), 2 } }),
                { hidden(K::Kong, C(2)), hidden(K::Kong, B(7)), hidden(K::Pung, D(4)) }),
          jrWin(tiles({ { C(5), 1 }, { C(6), 1 }, { C(7), 1 }, { W(3), 2 } }), openKongs) },
        { Fan::AllPungs,
          jrWin(tiles({ { C(2), 3 }, { B(7), 3 }, { D(4), 3 }, { C(9), 2 }, { W(3), 3 } })),
          jrWin(tiles({ { C(2), 3 }, { B(7), 3 }, { D(4), 1 }, { D(5), 1 }, { D(6), 1 }, { C(9), 2 }, { W(3), 3 } })),
          jrWin(tiles({ { B(7), 3 }, { D(4), 3 }, { C(9), 2 }, { W(3), 3 } }), { claimed(K::Pung, C(2)) }) },
        { Fan::SmallThreeDragons,
          jrWin(tiles({ { Dr(1), 3 }, { Dr(2), 3 }, { Dr(3), 2 }, { C(1), 1 }, { C(2), 1 }, { C(3), 1 }, { B(4), 1 },
                        { B(5), 1 }, { B(6), 1 } })),
          jrWin(tiles({ { Dr(1), 3 }, { Dr(2), 3 }, { W(3), 2 }, { C(1), 1 }, { C(2), 1 }, { C(3), 1 }, { B(4), 1 },
                        { B(5), 1 }, { B(6), 1 } })),
          jrWin(tiles({ { Dr(2), 3 }, { Dr(3), 2 }, { C(1), 1 }, { C(2), 1 }, { C(3), 1 }, { B(4), 1 }, { B(5), 1 },
                        { B(6), 1 } }),
                { claimed(K::Pung, Dr(1)) }) },
        { Fan::AllTerminalsAndHonours,
          jrWin(tiles({ { C(1), 3 }, { C(9), 3 }, { W(3), 3 }, { B(1), 2 }, { Dr(1), 3 } })),
          jrWin(tiles({ { C(1), 3 }, { C(8), 3 }, { W(3), 3 }, { B(1), 2 }, { Dr(1), 3 } })),
          jrWin(tiles({ { C(9), 3 }, { W(3), 3 }, { B(1), 2 }, { Dr(1), 3 } }), { claimed(K::Pung, C(1)) }) },
        { Fan::TwicePureDoubleChow,
          jrWin(tiles({ { C(1), 2 }, { C(2), 2 }, { C(3), 2 }, { B(4), 2 }, { B(5), 2 }, { B(6), 2 }, { D(9), 2 } })),
          jrWin(tiles({ { C(1), 2 }, { C(2), 2 }, { C(3), 2 }, { B(4), 1 }, { B(5), 2 }, { B(6), 2 }, { B(7), 1 },
                        { D(9), 2 } })),
          jrWin(tiles({ { C(1), 1 }, { C(2), 1 }, { C(3), 1 }, { B(4), 2 }, { B(5), 2 }, { B(6), 2 }, { D(9), 2 } }),
                { claimed(K::Chow, C(1)) }) },
        { Fan::MixedOneSuit,
          jrWin(tiles({ { C(1), 1 }, { C(2), 1 }, { C(3), 1 }, { C(4), 1 }, { C(5), 1 }, { C(6), 1 }, { C(7), 3 },
                        { W(3), 3 }, { C(9), 2 } })),
          jrWin(tiles({ { C(1), 1 }, { C(2), 1 }, { C(3), 1 }, { C(4), 1 }, { C(5), 1 }, { C(6), 1 }, { C(7), 3 },
                        { B(3), 3 }, { C(9), 2 } })),
          jrWin(tiles({ { C(4), 1 }, { C(5), 1 }, { C(6), 1 }, { C(7), 3 }, { W(3), 3 }, { C(9), 2 } }),
                { claimed(K::Chow, C(1)) }) },
        { Fan::BlessingOfMan, jrWin(p, {}, man), jrWin(p), jrWin(po, pm, man) },
        { Fan::PureOneSuit,
          jrWin(tiles({ { C(1), 2 }, { C(2), 1 }, { C(3), 2 }, { C(4), 2 }, { C(5), 1 }, { C(6), 1 }, { C(7), 1 },
                        { C(8), 1 }, { C(9), 3 } })),
          jrWin(tiles({ { C(1), 2 }, { C(2), 1 }, { C(3), 2 }, { C(4), 2 }, { C(5), 1 }, { B(6), 1 }, { B(7), 1 },
                        { B(8), 1 }, { C(9), 3 } })),
          jrWin(tiles({ { C(1), 2 }, { C(3), 1 }, { C(4), 1 }, { C(5), 1 }, { C(6), 1 }, { C(7), 1 }, { C(8), 1 },
                        { C(9), 3 } }),
                { claimed(K::Chow, C(2)) }) },

        // The yakuman.
        { Fan::ThirteenOrphans,
          jrWin(tiles({ { C(9), 1 }, { B(1), 1 }, { B(9), 1 }, { D(1), 1 }, { D(9), 1 }, { W(1), 1 }, { W(2), 1 },
                        { W(3), 1 }, { W(4), 1 }, { Dr(1), 1 }, { Dr(2), 1 }, { Dr(3), 1 }, { C(1), 2 } })),
          jrWin(tiles({ { C(1), 1 }, { C(2), 1 }, { C(3), 1 }, { B(4), 1 }, { B(5), 1 }, { B(6), 1 }, { D(7), 1 },
                        { D(8), 1 }, { D(9), 1 }, { C(5), 1 }, { C(6), 1 }, { C(7), 1 }, { W(1), 2 } })),
          std::nullopt },
        { Fan::NineGates,
          jrWin(tiles({ { C(1), 3 }, { C(2), 1 }, { C(3), 1 }, { C(4), 1 }, { C(5), 1 }, { C(6), 1 }, { C(7), 1 },
                        { C(8), 1 }, { C(9), 3 }, { C(5), 1 } })),
          jrWin(tiles({ { C(1), 3 }, { C(5), 1 }, { C(6), 1 }, { C(7), 1 }, { C(8), 1 }, { C(9), 3 }, { C(5), 1 } }),
                { claimed(K::Chow, C(2)) }),
          jrWin(tiles({ { C(1), 3 }, { C(5), 1 }, { C(6), 1 }, { C(7), 1 }, { C(8), 1 }, { C(9), 3 }, { C(5), 1 } }),
                { claimed(K::Chow, C(2)) }) },
        { Fan::HeavenlyHand,
          jrWin(p, {}, both(both(draw, man), [](mahjong::WinContext& w) { w.seatWind = 1; })),
          jrWin(p, {}, both(draw, man)), jrWin(po, pm, both(both(draw, man), [](mahjong::WinContext& w) {
                                             w.seatWind = 1;
                                         })) },
        { Fan::BlessingOfEarth, jrWin(p, {}, both(draw, man)), jrWin(p, {}, draw),
          jrWin(po, pm, both(draw, man)) },
        { Fan::FourConcealedPungs,
          jrWin(tiles({ { C(2), 3 }, { B(7), 3 }, { D(4), 3 }, { W(3), 3 }, { C(9), 2 } })),
          jrWin(tiles({ { C(2), 3 }, { B(7), 3 }, { D(4), 3 }, { C(9), 2 }, { W(3), 3 } })),
          jrWin(tiles({ { B(7), 3 }, { D(4), 3 }, { W(3), 3 }, { C(9), 2 } }), { claimed(K::Pung, C(2)) }) },
        { Fan::FourKongs,
          jrWin(tiles({ { C(9), 2 } }), withMeld(kongs, hidden(K::Kong, W(3)))),
          jrWin(tiles({ { C(9), 2 } }), withMeld(kongs, hidden(K::Pung, W(3)))),
          jrWin(tiles({ { C(9), 2 } }), withMeld(openKongs, claimed(K::Kong, W(3)))) },
        { Fan::AllGreen,
          jrWin(tiles({ { B(2), 2 }, { B(3), 2 }, { B(4), 2 }, { B(6), 3 }, { Dr(2), 3 }, { B(8), 2 } })),
          jrWin(tiles({ { B(2), 2 }, { B(3), 2 }, { B(4), 2 }, { B(6), 3 }, { Dr(1), 3 }, { B(8), 2 } })),
          jrWin(tiles({ { B(2), 2 }, { B(3), 2 }, { B(4), 2 }, { B(6), 3 }, { B(8), 2 } }),
                { claimed(K::Pung, Dr(2)) }) },
        { Fan::AllTerminals,
          jrWin(tiles({ { C(1), 3 }, { C(9), 3 }, { B(1), 3 }, { D(9), 3 }, { B(9), 2 } })),
          jrWin(tiles({ { C(1), 3 }, { C(9), 3 }, { W(3), 3 }, { D(9), 3 }, { B(9), 2 } })),
          jrWin(tiles({ { C(9), 3 }, { B(1), 3 }, { D(9), 3 }, { B(9), 2 } }), { claimed(K::Pung, C(1)) }) },
        { Fan::AllHonours,
          jrWin(tiles({ { W(1), 3 }, { W(2), 3 }, { W(3), 3 }, { Dr(1), 3 }, { Dr(2), 2 } })),
          jrWin(tiles({ { W(1), 3 }, { W(2), 3 }, { W(3), 3 }, { C(1), 3 }, { Dr(2), 2 } })),
          jrWin(tiles({ { W(2), 3 }, { W(3), 3 }, { Dr(1), 3 }, { Dr(2), 2 } }), { claimed(K::Pung, W(1)) }) },
        { Fan::BigThreeDragons,
          jrWin(tiles({ { Dr(1), 3 }, { Dr(2), 3 }, { Dr(3), 3 }, { C(1), 1 }, { C(2), 1 }, { C(3), 1 }, { B(5), 2 } })),
          jrWin(tiles({ { Dr(1), 3 }, { Dr(2), 3 }, { Dr(3), 2 }, { C(1), 1 }, { C(2), 1 }, { C(3), 1 }, { B(4), 1 },
                        { B(5), 1 }, { B(6), 1 } })),
          jrWin(tiles({ { Dr(2), 3 }, { Dr(3), 3 }, { C(1), 1 }, { C(2), 1 }, { C(3), 1 }, { B(5), 2 } }),
                { claimed(K::Pung, Dr(1)) }) },
        { Fan::SmallFourWinds,
          jrWin(tiles({ { W(1), 3 }, { W(2), 3 }, { W(3), 3 }, { W(4), 2 }, { C(1), 1 }, { C(2), 1 }, { C(3), 1 } })),
          jrWin(tiles({ { W(1), 3 }, { W(2), 3 }, { W(3), 3 }, { B(5), 2 }, { C(1), 1 }, { C(2), 1 }, { C(3), 1 } })),
          jrWin(tiles({ { W(2), 3 }, { W(3), 3 }, { W(4), 2 }, { C(1), 1 }, { C(2), 1 }, { C(3), 1 } }),
                { claimed(K::Pung, W(1)) }) },
        { Fan::BigFourWinds,
          jrWin(tiles({ { W(1), 3 }, { W(2), 3 }, { W(3), 3 }, { W(4), 3 }, { C(5), 2 } })),
          jrWin(tiles({ { W(1), 3 }, { W(2), 3 }, { W(3), 3 }, { C(1), 1 }, { C(2), 1 }, { C(3), 1 }, { C(5), 2 } })),
          jrWin(tiles({ { W(2), 3 }, { W(3), 3 }, { W(4), 3 }, { C(5), 2 } }), { claimed(K::Pung, W(1)) }) },
    };

    const std::vector<mahjong::ScoreItem> list = jr().fanList();
    std::set<int> fixtureFans;
    std::set<int> listedFans;
    for (const Case& c : cases)
        fixtureFans.insert(int(c.fan));
    for (const mahjong::ScoreItem& i : list)
        listedFans.insert(int(i.fan));
    check(cases.size() == list.size() && fixtureFans == listedFans,
          "riichi: one fixture for every row of the yaku list (INV-2)");
    for (const Case& c : cases) {
        const auto row = std::find_if(list.begin(), list.end(), [&c](const mahjong::ScoreItem& i) { return i.fan == c.fan; });
        const int concealedValue = row == list.end() ? -1 : row->value;
        const int openValue = RiichiRules::openValue(c.fan);
        // Seven different pairs is the one fixture whose near miss is deliberately
        // not a win: a four of a kind is not two pairs, so there is no hand to score.
        const bool missMayBeNoWin = c.fan == Fan::SevenDifferentPairs;
        bool ok = (c.miss.has_value() || missMayBeNoWin) && valueIn(c.hit, c.fan) == concealedValue
            && countOf(c.miss, c.fan) == 0;
        if (c.withAClaim)
            ok = ok && (openValue == 0 ? countOf(*c.withAClaim, c.fan) == 0 : valueIn(*c.withAClaim, c.fan) == openValue);
        const std::string what = "riichi: yaku " + std::to_string(int(c.fan)) + " scores on its hand, not on a near "
            "miss, and claimed as § 4.7 says (INV-2) -- hit: " + itemsOf(c.hit) + "/ miss: " + itemsOf(c.miss);
        check(ok, what.c_str());
    }
}

// INV-3: the struck pairs, and two yakuman paying as one.
void riichiStrikes()
{
    using namespace mj;
    using mahjong::Fan;
    using K = mahjong::SetKind;
    const std::vector<Face> p = tiles({ { C(1), 1 }, { C(2), 1 }, { C(3), 1 }, { B(4), 1 }, { B(5), 1 },
                                        { B(6), 1 }, { D(7), 1 }, { D(8), 1 }, { D(9), 1 }, { B(2), 2 },
                                        { C(5), 1 }, { C(6), 1 }, { C(7), 1 } });
    const Win doubled = jrWin(p, {}, [](mahjong::WinContext& w) {
        w.riichi = true;
        w.doubleRiichi = true;
    });
    check(countOf(doubled, Fan::DoubleRiichi) == 1 && countOf(doubled, Fan::Riichi) == 0,
          "riichi: double riichi scores no Riichi beside it (INV-3)");
    const std::vector<Face> po(p.begin() + 3, p.end());
    const Win lastKong = jrWin(po, { { K::Kong, B(5), true } }, [](mahjong::WinContext& w) {
        w.selfDrawn = true;
        w.payer = -1;
        w.kongReplacement = true;
        w.lastTile = true;
    });
    check(countOf(lastKong, Fan::KongReplacement) == 1 && countOf(lastKong, Fan::LastTile) == 0,
          "riichi: a kong's replacement drawn as the wall's last tile scores no Last tile (INV-3)");
    const Win twice =
        jrWin(tiles({ { C(1), 2 }, { C(2), 2 }, { C(3), 2 }, { B(4), 2 }, { B(5), 2 }, { B(6), 2 }, { D(9), 2 } }));
    check(countOf(twice, Fan::TwicePureDoubleChow) == 1 && countOf(twice, Fan::PureDoubleChow) == 0
              && countOf(twice, Fan::SevenDifferentPairs) == 0,
          "riichi: Twice pure double chow scores no Pure double chow, nor Seven different pairs (INV-3)");
    const How man = [](mahjong::WinContext& w) { w.firstGoRound = true; };
    const Win alone = jrWin(p, {}, man);
    check(alone && alone->second.items.size() == 1 && countOf(alone, Fan::BlessingOfMan) == 1,
          "riichi: Blessing of man stands alone, no other yaku (INV-3)");
    const Win six = jrWin(tiles({ { C(1), 2 }, { C(2), 1 }, { C(3), 2 }, { C(4), 2 }, { C(5), 1 }, { C(6), 1 },
                                  { C(7), 1 }, { C(8), 1 }, { C(9), 3 } }),
                          {}, man);
    check(countOf(six, Fan::BlessingOfMan) == 0 && countOf(six, Fan::PureOneSuit) == 1 && six->second.total >= 6,
          "riichi: a hand worth 6 han of other yaku keeps them rather than Blessing of man (INV-3)");
    const Win two = jrWin(tiles({ { Dr(1), 3 }, { Dr(2), 3 }, { Dr(3), 3 }, { W(1), 3 }, { W(2), 2 } }));
    check(countOf(two, Fan::AllHonours) == 1 && countOf(two, Fan::BigThreeDragons) == 1
              && two->second.points == 8000,
          "riichi: All honours with Big three dragons pays 8,000 basic points, as one yakuman (INV-3)");
}

// INV-4: minipoints.
void riichiMinipoints()
{
    using namespace mj;
    using K = mahjong::SetKind;
    const auto fuOf = [](const Win& w) { return w ? w->second.fu : -1; };
    // Pinfu and all simples.
    const std::vector<Face> s = tiles({ { C(2), 1 }, { C(3), 1 }, { C(4), 1 }, { B(4), 1 }, { B(5), 1 }, { B(6), 1 },
                                        { D(5), 1 }, { D(6), 1 }, { D(7), 1 }, { C(6), 1 }, { C(7), 1 }, { B(3), 2 },
                                        { C(8), 1 } });
    check(fuOf(jrWin(s, {}, selfDraw)) == 20, "riichi: pinfu self-drawn is 20 fu (INV-4)");
    check(fuOf(jrWin(s)) == 30, "riichi: pinfu on a discard is 30 fu (INV-4)");
    const std::vector<Face> open(s.begin() + 3, s.end());
    check(fuOf(jrWin(open, { { K::Chow, C(2), false } })) == 30,
          "riichi: the same with a chow claimed is 22, rounded to 30 (INV-4)");
    check(fuOf(jrWin(tiles({ { C(1), 2 }, { C(4), 2 }, { B(2), 2 }, { B(7), 2 }, { D(3), 2 }, { W(1), 2 },
                             { Dr(2), 2 } }))) == 25,
          "riichi: seven different pairs is 25 fu, not rounded (INV-4)");
    check(fuOf(jrWin(tiles({ { C(9), 3 }, { C(1), 1 }, { C(2), 1 }, { C(3), 1 }, { D(2), 1 }, { D(3), 1 },
                             { D(4), 1 }, { W(3), 2 }, { B(4), 1 }, { B(6), 1 }, { B(5), 1 } }),
                      {}, riichiOn)) == 40,
          "riichi: concealed on a discard, a closed wait and a concealed pung of nines: 20 + 10 + 2 + 8 = 40 (INV-4)");
    check(fuOf(jrWin(tiles({ { C(4), 3 }, { C(1), 1 }, { C(2), 1 }, { C(3), 1 }, { D(2), 1 }, { D(3), 1 },
                             { D(4), 1 }, { W(1), 2 }, { B(4), 1 }, { B(6), 1 }, { B(5), 1 } }),
                      {}, both(selfDraw, [](mahjong::WinContext& w) { w.seatWind = 1; }))) == 30,
          "riichi: a pair of East held by the dealer in the East round adds 2, not 4 (INV-4)");
}

// INV-5: basic points and who pays them.
void riichiPayments()
{
    using mahjong::RiichiRules;
    const auto basic = &RiichiRules::basicPoints;
    check(basic(1, 30) == 240 && basic(4, 30) == 2000 && basic(3, 60) == 2000 && basic(3, 30) == 960
              && basic(5, 30) == 2000 && basic(6, 30) == 3000 && basic(8, 30) == 4000 && basic(11, 30) == 6000
              && basic(13, 30) == 6000 && basic(RiichiRules::kYakuman, 0) == 8000,
          "riichi: basic points follow the table, 1,920 raised to 2,000 and 13 han a sanbaiman (INV-5)");
    check(RiichiRules::tierFor(13, 30) == mahjong::Limit::Sanbaiman,
          "riichi: 13 han is no yakuman (INV-5)");
    const mahjong::RuleSet& rules = mahjong::ruleSet(mahjong::RuleSetId::JapaneseRiichi);
    const auto pay = [&rules](int winner, int payer, int basicPoints) {
        mahjong::WinContext w;
        w.winner = winner;
        w.seatWind = winner + 1; // seat 0 deals
        w.payer = payer;
        mahjong::HandScore s;
        s.points = basicPoints;
        const std::array<int, 4> p = rules.settle(w, s);
        return std::make_pair(p, p[0] + p[1] + p[2] + p[3]);
    };
    bool sums = true;
    const auto paid = [&](int winner, int payer, int b) {
        const auto r = pay(winner, payer, b);
        sums = sums && r.second == 0;
        return r.first;
    };
    check(paid(1, 0, 240)[1] == 1000 && paid(0, 1, 240)[0] == 1500,
          "riichi: 1 han 30 fu on a discard pays 1,000, or 1,500 to the dealer (INV-5)");
    const std::array<int, 4> drawn = paid(1, -1, 240);
    const std::array<int, 4> dealerDrawn = paid(0, -1, 240);
    check(drawn == std::array<int, 4> { -500, 1100, -300, -300 }
              && dealerDrawn == std::array<int, 4> { 1500, -500, -500, -500 },
          "riichi: self-drawn, 300 from each and 500 from the dealer; the dealer takes 500 from each (INV-5)");
    check(paid(1, 0, 2000)[1] == 8000 && paid(1, 0, 6000)[1] == 24000 && paid(1, 0, 8000)[1] == 32000
              && paid(0, 1, 8000)[0] == 48000,
          "riichi: a mangan pays 8,000, a sanbaiman 24,000, a yakuman 32,000 or 48,000 to the dealer (INV-5)");
    check(sums, "riichi: every payment sums to zero (INV-5)");
}

// INV-6: dora alone never win.
void riichiNeedsAYaku()
{
    using namespace mj;
    using mahjong::Action;
    // South waits on the Six of Circles between its Five and Seven, with a
    // pung of the Four of Bamboo the indicator makes dora: three dora, no yaku.
    const std::vector<Face> south = tiles({ { C(1), 1 }, { C(2), 1 }, { C(3), 1 }, { B(4), 3 }, { D(7), 1 },
                                            { D(8), 1 }, { D(9), 1 }, { W(3), 2 }, { C(5), 1 }, { C(7), 1 } });
    {
        std::array<std::vector<Face>, 4> hands { { plus(junk(), { C(6) }), south, junk(), junk() } };
        mahjong::Hand h = mahjong::Hand::arranged(jr(), hands, riichiWall({ Dr(3), Dr(3) }, B(3)), 0, 0, 1);
        const Win w = h.winOn(1, C(6), 0, false);
        h.play({ 0, Action::Discard, C(6), 0 });
        check(w && w->second.qualifying == 0 && !offers(h, 1, Action::Win),
              "riichi: a complete hand with three dora and no yaku is offered no Win (INV-6)");
    }
    {
        // Four live tiles, the least a riichi may leave (GHUB-0405).
        std::array<std::vector<Face>, 4> hands { { junk(), plus(south, { Dr(3) }), plus(junk(), { C(6) }), junk() } };
        mahjong::Hand h
            = mahjong::Hand::arranged(jr(), hands, riichiWall({ Dr(3), Dr(3), Dr(3), Dr(3) }, B(3)), 1, 0, 1);
        h.play({ 1, Action::Riichi, Dr(3), 0 });
        passAll(h);
        h.play({ 2, Action::Discard, C(6), 0 });
        check(offers(h, 1, Action::Win), "riichi: the same tiles after riichi are offered Win (INV-6)");
    }
}

// INV-7: the dora.
void riichiDora()
{
    using namespace mj;
    using mahjong::Action;
    using mahjong::RiichiRules;
    check(RiichiRules::doraFrom(C(9)) == C(1) && RiichiRules::doraFrom(Dr(1)) == Dr(3)
              && RiichiRules::doraFrom(Dr(3)) == Dr(2) && RiichiRules::doraFrom(Dr(2)) == Dr(1)
              && RiichiRules::doraFrom(W(4)) == W(1) && RiichiRules::doraFrom(B(4)) == B(5),
          "riichi: an indicator points to the next tile: 9 to 1, red to white to green to red, north to east (INV-7)");
    {
        // East draws the fourth Five of Circles and makes a concealed kong.
        const std::vector<Face> east = tiles({ { C(5), 3 }, { C(1), 1 }, { C(7), 1 }, { B(2), 1 }, { B(5), 1 },
                                               { B(8), 1 }, { D(3), 1 }, { D(6), 1 }, { D(9), 1 }, { W(1), 1 },
                                               { W(2), 1 } });
        std::array<std::vector<Face>, 4> hands { { east, junk(), junk(), plus(junk(), { Dr(2) }) } };
        mahjong::Hand h = mahjong::Hand::arranged(
            jr(), hands, riichiWall({ C(5), Dr(3), Dr(3) }, B(3), { C(8) }, { D(1) }), 3, 0, 1);
        h.play({ 3, Action::Discard, Dr(2), 0 });
        passAll(h);
        const std::size_t before = h.doraIndicators().size();
        h.play({ 0, Action::ConcealedKong, C(5), 0 });
        check(before == 1 && h.doraIndicators() == std::vector<Face> { B(3), D(1) } && h.seat(0).drawn == C(8),
              "riichi: a concealed kong turns the next indicator face up, and draws the last tile (INV-7)");
    }
    {
        // East pungs a Five, later adds its own fourth, and South robs it.
        const std::vector<Face> east = tiles({ { C(5), 3 }, { C(1), 1 }, { C(7), 1 }, { B(2), 1 }, { B(5), 1 },
                                               { B(8), 1 }, { D(3), 1 }, { D(6), 1 }, { D(9), 1 }, { W(1), 1 },
                                               { W(2), 1 } });
        const std::vector<Face> south = tiles({ { C(3), 1 }, { C(4), 1 }, { B(1), 1 }, { B(2), 1 }, { B(3), 1 },
                                                { D(7), 1 }, { D(8), 1 }, { D(9), 1 }, { W(3), 3 }, { Dr(1), 2 } });
        std::array<std::vector<Face>, 4> hands { { east, south, junk(), plus(junk(), { C(5) }) } };
        mahjong::Hand h = mahjong::Hand::arranged(
            jr(), hands, riichiWall({ W(4), W(4), W(4), Dr(3), Dr(3), Dr(3) }, B(3)), 3, 0, 1);
        h.play({ 3, Action::Discard, C(5), 0 });
        h.play({ 0, Action::Pung, C(5), 0 });
        passAll(h);
        h.play({ 0, Action::Discard, W(1), 0 });
        playUntil(h, 0);
        h.play({ 0, Action::AddedKong, C(5), 0 });
        const bool robbable = offers(h, 1, Action::Win);
        h.play({ 1, Action::Win, C(5), 0 });
        passAll(h);
        check(robbable && h.phase() == mahjong::Phase::Over && h.doraIndicators().size() == 1,
              "riichi: an added kong that is robbed turns no indicator (INV-7)");
    }
    {
        const std::vector<Face> p = tiles({ { C(1), 1 }, { C(2), 1 }, { C(3), 1 }, { B(4), 1 }, { B(5), 1 },
                                            { B(6), 1 }, { D(7), 1 }, { D(8), 1 }, { D(9), 1 }, { B(2), 2 },
                                            { C(5), 1 }, { C(6), 1 }, { C(7), 1 } });
        const How ura = [](mahjong::WinContext& w) {
            w.doraIndicators = { W(1) };
            w.uraIndicators = { B(1) }; // points at the pair of Twos
        };
        check(valueIn(jrWin(p, {}, both(ura, riichiOn)), mahjong::Fan::UraDora) == 2
                  && countOf(jrWin(p, {}, ura), mahjong::Fan::UraDora) == 0,
              "riichi: the ura indicators score for a riichi winner and not for one without riichi (INV-7)");
    }
}

// INV-8: fourteen tiles stay in the dead wall.
void riichiDeadWall()
{
    using namespace mj;
    using mahjong::Action;
    // East holds four Ones and three Twos of Circles, draws, and makes two
    // kongs, the second on its first replacement.
    const std::vector<Face> east = tiles({ { C(1), 4 }, { C(2), 3 }, { W(1), 1 }, { W(2), 1 }, { W(3), 1 },
                                           { W(4), 1 }, { Dr(1), 1 }, { Dr(2), 1 } });
    std::array<std::vector<Face>, 4> hands { { east, junk(), junk(), plus(junk(), { Dr(3) }) } };
    mahjong::Hand h = mahjong::Hand::arranged(
        jr(), hands, riichiWall({ B(1), B(9), D(1), C(9), B(1), B(9), D(1), C(9) }, B(3), { C(2), D(2) }), 3, 0, 1);
    h.play({ 3, Action::Discard, Dr(3), 0 });
    passAll(h);
    const bool first = h.play({ 0, Action::ConcealedKong, C(1), 0 });
    const bool second = h.play({ 0, Action::ConcealedKong, C(2), 0 });
    for (int step = 0; step < 200 && h.phase() != mahjong::Phase::Over; ++step) {
        if (h.phase() == mahjong::Phase::Turn)
            throwDrawn(h);
        else
            passAll(h);
    }
    check(first && second && h.result().drawn && undrawn(h) == 14,
          "riichi: a hand with two kongs ends with fourteen tiles left in the wall (INV-8)");
}

// INV-9: furiten refuses a win on a thrown tile, and only that.
void riichiFuriten()
{
    using namespace mj;
    using mahjong::Action;
    using mahjong::Furiten;
    // South waits on the Three and Six of Bamboo; a Six makes the same chow in
    // all three suits, a Three nothing.
    const std::vector<Face> south = tiles({ { C(4), 1 }, { C(5), 1 }, { C(6), 1 }, { D(4), 1 }, { D(5), 1 },
                                            { D(6), 1 }, { D(1), 1 }, { D(2), 1 }, { D(3), 1 }, { B(4), 1 },
                                            { B(5), 1 }, { Dr(2), 2 } });
    const std::vector<Face> wall = riichiWall({ W(4), W(4), W(4), W(4), W(4), W(4), W(4), B(6), W(4), W(4) }, Dr(3));
    {
        // South throws a Three that West pungs; North throws a Six.
        std::array<std::vector<Face>, 4> hands { { junk(), plus(south, { B(3) }), plus(junk(), { B(3), B(3) }),
                                                   plus(junk(), { B(6) }) } };
        std::vector<Face> w = riichiWall({ W(4), W(4), B(6), W(4) }, Dr(3));
        mahjong::Hand h = mahjong::Hand::arranged(jr(), hands, w, 1, 0, 1);
        h.play({ 1, Action::Discard, B(3), 0 });
        h.play({ 2, Action::Pung, B(3), 0 });
        passAll(h);
        h.play({ 2, Action::Discard, W(1), 0 });
        playUntil(h, 3);
        h.play({ 3, Action::Discard, B(6), 0 });
        const bool refused = !offers(h, 1, Action::Win) && h.furiten(1) == Furiten::OwnDiscard;
        playUntil(h, 1);
        check(refused && h.seat(1).drawn == B(6) && offers(h, 1, Action::Win),
              "riichi: having thrown a winning tile another seat claimed, no Win on a thrown one, "
              "but Win on a drawn one (INV-9)");
    }
    {
        // West throws a Three South cannot win on; North throws a Six.
        std::array<std::vector<Face>, 4> hands { { junk(), south, plus(junk(), { B(3), B(6) }),
                                                   plus(junk(), { B(6) }) } };
        mahjong::Hand h = mahjong::Hand::arranged(jr(), hands, wall, 2, 0, 1);
        h.play({ 2, Action::Discard, B(3), 0 });
        passAll(h);
        h.play({ 3, Action::Discard, B(6), 0 });
        const bool refused = !offers(h, 1, Action::Win) && h.furiten(1) == Furiten::Passed;
        playUntil(h, 1);
        throwDrawn(h); // South's next draw ends it
        playUntil(h, 2);
        h.play({ 2, Action::Discard, B(6), 0 });
        check(refused && offers(h, 1, Action::Win),
              "riichi: having passed a winning tile, no Win on a thrown one until its next draw (INV-9)");
    }
    {
        // South declares riichi, then lets a Three go.
        std::array<std::vector<Face>, 4> hands { { junk(), plus(south, { W(3) }), plus(junk(), { B(3), B(6) }),
                                                   plus(junk(), { B(6) }) } };
        mahjong::Hand h = mahjong::Hand::arranged(jr(), hands, wall, 1, 0, 1);
        h.play({ 1, Action::Riichi, W(3), 0 });
        passAll(h);
        h.play({ 2, Action::Discard, B(3), 0 });
        const bool offered = offers(h, 1, Action::Win);
        passAll(h);
        h.play({ 3, Action::Discard, B(6), 0 });
        const bool first = !offers(h, 1, Action::Win) && h.furiten(1) == Furiten::PassedAfterRiichi;
        playUntil(h, 1);
        throwDrawn(h);
        playUntil(h, 2);
        h.play({ 2, Action::Discard, B(6), 0 });
        const bool still = !offers(h, 1, Action::Win);
        playUntil(h, 1);
        check(offered && first && still && h.seat(1).drawn == B(6) && offers(h, 1, Action::Win),
              "riichi: having passed a winning tile after riichi, no Win on a thrown one to the end, "
              "but Win on a drawn one (INV-9)");
    }
}

// INV-10: riichi.
void riichiDeclaring()
{
    using namespace mj;
    using mahjong::Action;
    // East waits on the Four or Seven of Circles.
    const std::vector<Face> ready = tiles({ { C(1), 1 }, { C(2), 1 }, { C(3), 1 }, { B(4), 1 }, { B(5), 1 },
                                            { B(6), 1 }, { D(7), 1 }, { D(8), 1 }, { D(9), 1 }, { W(3), 2 },
                                            { C(5), 1 }, { C(6), 1 } });
    const std::vector<Face> live { W(4), Dr(3), Dr(3), Dr(3), B(9), Dr(3), Dr(3), Dr(3) };
    {
        std::array<std::vector<Face>, 4> hands { { ready, junk(), junk(), plus(junk(), { C(4), Dr(2) }) } };
        mahjong::Hand h = mahjong::Hand::arranged(jr(), hands, riichiWall(live, B(3)), 3, 0, 1);
        h.play({ 3, Action::Discard, Dr(2), 0 });
        passAll(h);
        check(discardsOf(h, 0, Action::Riichi) == std::vector<Face> { W(4) },
              "riichi: a ready concealed hand may declare with each throw that keeps it ready, and no other (INV-10)");
        h.play({ 0, Action::Riichi, W(4), 0 });
        playUntil(h, 3);
        h.play({ 3, Action::Discard, C(4), 0 });
        const std::vector<mahjong::Move> answers = h.legalMoves(0);
        check(answers.size() == 2 && answers[0].action == Action::Win && answers[1].action == Action::Pass,
              "riichi: after the declaration a thrown tile offers Win and Pass only, no chow (INV-10)");
        h.play({ 0, Action::Pass, 0, 0 });
        passAll(h);
        check(h.toMove() == 0 && discardsOf(h, 0) == std::vector<Face> { B(9) },
              "riichi: and the only tile it may throw is the one it drew (INV-10)");
    }
    {
        // East chows a thrown Two first.
        std::vector<Face> chowing = ready;
        chowing.erase(std::find(chowing.begin(), chowing.end(), C(2)));
        chowing.push_back(W(4));
        std::array<std::vector<Face>, 4> hands { { chowing, junk(), junk(), plus(junk(), { C(2) }) } };
        mahjong::Hand h = mahjong::Hand::arranged(jr(), hands, riichiWall(live, B(3)), 3, 0, 1);
        h.play({ 3, Action::Discard, C(2), 0 });
        h.play({ 0, Action::Chow, C(2), std::uint8_t(C(1)) });
        passAll(h);
        check(h.toMove() == 0 && !offers(h, 0, Action::Riichi), "riichi: with a chow claimed, none (INV-10)");
    }
    {
        std::array<std::vector<Face>, 4> hands { { ready, junk(), junk(), plus(junk(), { Dr(2) }) } };
        mahjong::Hand h = mahjong::Hand::arranged(jr(), hands, riichiWall({ W(4) }, B(3)), 3, 0, 1);
        h.play({ 3, Action::Discard, Dr(2), 0 });
        passAll(h);
        check(h.toMove() == 0 && h.wallLeft() == 0 && !offers(h, 0, Action::Riichi),
              "riichi: with the live wall empty, none (INV-10)");
    }
    {
        // GHUB-0405: riichi needs at least four tiles left in the live wall.
        // East draws one of the given tiles, so three or four stay behind.
        const auto offeredWithLeft = [&ready](int left) {
            std::array<std::vector<Face>, 4> hands { { ready, junk(), junk(), plus(junk(), { Dr(2) }) } };
            std::vector<Face> wall { W(4) };
            wall.insert(wall.end(), std::size_t(left), Dr(3));
            mahjong::Hand h = mahjong::Hand::arranged(jr(), hands, riichiWall(wall, B(3)), 3, 0, 1);
            h.play({ 3, Action::Discard, Dr(2), 0 });
            passAll(h);
            return h.toMove() == 0 && h.wallLeft() == left && offers(h, 0, Action::Riichi);
        };
        check(!offeredWithLeft(1) && !offeredWithLeft(3),
              "riichi: with one or three tiles left in the live wall, none (GHUB-0405)");
        check(offeredWithLeft(4), "riichi: with four left, it is offered (GHUB-0405)");
    }
    {
        // South wins on the declaring throw, a North wind, with the same chow
        // in all three suits.
        const std::vector<Face> south = tiles({ { C(2), 1 }, { C(3), 1 }, { C(4), 1 }, { B(2), 1 }, { B(3), 1 },
                                                { B(4), 1 }, { D(2), 1 }, { D(3), 1 }, { D(4), 1 }, { C(7), 1 },
                                                { C(8), 1 }, { C(9), 1 }, { W(4), 1 } });
        std::array<std::vector<Face>, 4> hands { { plus(ready, { W(4) }), south, junk(), junk() } };
        mahjong::Hand h = mahjong::Hand::arranged(jr(), hands, riichiWall(live, Dr(3)), 0, 0, 1);
        h.play({ 0, Action::Riichi, W(4), 0 });
        h.play({ 1, Action::Win, W(4), 0 });
        passAll(h);
        check(h.phase() == mahjong::Phase::Over && h.result().payments[0] == -2600
                  && h.result().payments[1] == 2600 && h.result().sticksAfter == 0,
              "riichi: a win on the declaring throw stakes nothing: the declarer pays only the win (INV-10)");
    }
    {
        // East wins on South's Four before throwing again: ippatsu.
        std::array<std::vector<Face>, 4> hands { { plus(ready, { W(4) }), plus(junk(), { C(4) }), junk(), junk() } };
        mahjong::Hand h = mahjong::Hand::arranged(jr(), hands, riichiWall(live, Dr(3)), 0, 0, 1);
        h.play({ 0, Action::Riichi, W(4), 0 });
        passAll(h);
        h.play({ 1, Action::Discard, C(4), 0 });
        h.play({ 0, Action::Win, C(4), 0 });
        passAll(h);
        const bool ippatsu = countOf(Win(std::make_pair(h.result().win, h.result().score)), mahjong::Fan::Ippatsu) == 1;
        // The same, with West punging South's Red dragon in between.
        std::array<std::vector<Face>, 4> again { { plus(ready, { W(4) }), plus(junk(), { C(4) }),
                                                   plus(junk(), { Dr(1), C(4) }), junk() } };
        mahjong::Hand g = mahjong::Hand::arranged(jr(), again, riichiWall(live, Dr(3)), 0, 0, 1);
        g.play({ 0, Action::Riichi, W(4), 0 });
        passAll(g);
        g.play({ 1, Action::Discard, Dr(1), 0 });
        g.play({ 2, Action::Pung, Dr(1), 0 });
        passAll(g);
        g.play({ 2, Action::Discard, C(4), 0 });
        g.play({ 0, Action::Win, C(4), 0 });
        passAll(g);
        check(ippatsu && g.phase() == mahjong::Phase::Over
                  && countOf(Win(std::make_pair(g.result().win, g.result().score)), mahjong::Fan::Ippatsu) == 0,
              "riichi: a win before the declarer's next throw scores Ippatsu; with a pung claimed between, not "
              "(INV-10)");
    }
    {
        // After riichi, a concealed kong that keeps the waits is offered, and
        // one that changes them is not.
        const auto kongOffered = [&](const std::vector<Face>& hand13, Face fourth) {
            std::array<std::vector<Face>, 4> hands { { plus(hand13, { W(4) }), junk(), junk(), junk() } };
            mahjong::Hand h = mahjong::Hand::arranged(
                jr(), hands, riichiWall({ Dr(3), Dr(3), Dr(3), fourth, Dr(3) }, B(3)), 0, 0, 1);
            h.play({ 0, Action::Riichi, W(4), 0 });
            playUntil(h, 0);
            return h.seat(0).drawn == fourth && offers(h, 0, Action::ConcealedKong);
        };
        const std::vector<Face> keeps = tiles({ { B(2), 2 }, { B(5), 3 }, { C(1), 1 }, { C(2), 1 }, { C(3), 1 },
                                                { D(7), 1 }, { D(8), 1 }, { D(9), 1 }, { W(3), 2 } });
        const std::vector<Face> changes = tiles({ { B(1), 3 }, { B(2), 1 }, { B(3), 1 }, { C(1), 1 }, { C(2), 1 },
                                                  { C(3), 1 }, { D(7), 1 }, { D(8), 1 }, { D(9), 1 }, { W(3), 2 } });
        check(kongOffered(keeps, B(5)) && !kongOffered(changes, B(1)),
              "riichi: after riichi a concealed kong is offered only when the waits stay the same (INV-10)");
    }
}

// INV-11: several winners, swap-calling, added kongs, the fifth kong and
// robbing a concealed kong.
void riichiClaims()
{
    using namespace mj;
    using mahjong::Action;
    {
        // West and North both wait on the North wind.
        const std::vector<Face> west = tiles({ { C(2), 1 }, { C(3), 1 }, { C(4), 1 }, { B(2), 1 }, { B(3), 1 },
                                               { B(4), 1 }, { D(2), 1 }, { D(3), 1 }, { D(4), 1 }, { C(7), 1 },
                                               { C(8), 1 }, { C(9), 1 }, { W(4), 1 } });
        const std::vector<Face> north = tiles({ { C(5), 1 }, { C(6), 1 }, { C(7), 1 }, { B(5), 1 }, { B(6), 1 },
                                                { B(7), 1 }, { D(5), 1 }, { D(6), 1 }, { D(7), 1 }, { B(9), 3 },
                                                { W(4), 1 } });
        std::array<std::vector<Face>, 4> hands { { plus(junk(), { Dr(3) }), junk(), west, north } };
        mahjong::Hand h = mahjong::Hand::arranged(jr(), hands, riichiWall({ Dr(3) }, B(3)), 0, 0, 1);
        h.play({ 0, Action::Discard, W(4), 0 });
        h.play({ 3, Action::Win, W(4), 0 });
        h.play({ 2, Action::Win, W(4), 0 });
        passAll(h);
        const mahjong::HandResult& r = h.result();
        check(h.phase() == mahjong::Phase::Over && r.win.winner == 2 && r.alsoWon.size() == 1
                  && r.alsoWon[0].first.winner == 3 && r.payments[2] > 0 && r.payments[3] > 0
                  && r.payments[0] == -(r.payments[2] + r.payments[3]),
              "riichi: two seats waiting on one tile both win it, and both are paid (INV-11)");
    }
    {
        // South chows East's Three of Circles with its Four and Five.
        const std::vector<Face> south = tiles({ { C(3), 1 }, { C(4), 2 }, { C(5), 1 }, { C(6), 1 }, { B(2), 1 },
                                                { B(5), 1 }, { B(8), 1 }, { D(3), 1 }, { D(6), 1 }, { D(9), 1 },
                                                { W(1), 1 }, { W(2), 1 } });
        std::array<std::vector<Face>, 4> hands { { plus(junk(), { C(3) }), south, junk(), junk() } };
        mahjong::Hand h = mahjong::Hand::arranged(jr(), hands, riichiWall({ Dr(3) }, B(3)), 0, 0, 1);
        h.play({ 0, Action::Discard, C(3), 0 });
        h.play({ 1, Action::Chow, C(3), std::uint8_t(C(3)) });
        passAll(h);
        const std::vector<Face> may = discardsOf(h, 1);
        const auto has = [&may](Face t) { return std::find(may.begin(), may.end(), t) != may.end(); };
        check(h.toMove() == 1 && !has(C(3)) && !has(C(6)) && has(C(4)),
              "riichi: after claiming the 3 for 4-5, neither the 3 nor the 6 may be thrown, and the 4 may (INV-11)");
    }
    {
        // East pungs a Five, then adds the fourth it has held since the deal.
        const std::vector<Face> east = tiles({ { C(5), 3 }, { C(1), 1 }, { C(7), 1 }, { B(2), 1 }, { B(5), 1 },
                                               { B(8), 1 }, { D(3), 1 }, { D(6), 1 }, { D(9), 1 }, { W(1), 1 },
                                               { W(2), 1 } });
        std::array<std::vector<Face>, 4> hands { { east, junk(), junk(), plus(junk(), { C(5) }) } };
        mahjong::Hand h = mahjong::Hand::arranged(
            jr(), hands, riichiWall({ Dr(3), Dr(3), Dr(3), Dr(2), Dr(3) }, B(3)), 3, 0, 1);
        h.play({ 3, Action::Discard, C(5), 0 });
        h.play({ 0, Action::Pung, C(5), 0 });
        passAll(h);
        h.play({ 0, Action::Discard, W(1), 0 });
        playUntil(h, 0);
        check(h.seat(0).drawn == Dr(2) && offers(h, 0, Action::AddedKong),
              "riichi: an added kong may use a fourth tile held since the deal (INV-11)");
    }
    {
        // East and South make two concealed kongs each; West then holds four
        // Ones of Diamonds.
        const std::vector<Face> east = tiles({ { C(1), 4 }, { C(2), 4 }, { W(1), 1 }, { W(2), 1 }, { W(3), 1 },
                                               { W(4), 1 }, { Dr(1), 1 } });
        const std::vector<Face> south = tiles({ { C(3), 4 }, { C(4), 4 }, { B(1), 1 }, { B(2), 1 }, { B(3), 1 },
                                                { W(1), 1 }, { Dr(2), 1 } });
        const std::vector<Face> west = tiles({ { D(1), 4 }, { B(5), 1 }, { B(8), 1 }, { D(6), 1 }, { D(9), 1 },
                                               { C(7), 1 }, { W(1), 1 }, { W(2), 1 }, { W(4), 1 }, { Dr(1), 1 } });
        std::array<std::vector<Face>, 4> hands { { east, south, west, plus(junk(), { Dr(3) }) } };
        mahjong::Hand h = mahjong::Hand::arranged(
            jr(), hands, riichiWall({ B(9), B(9), B(9), B(9), B(9), B(9), B(9), B(9) }, B(3)), 3, 0, 1);
        h.play({ 3, Action::Discard, Dr(3), 0 });
        passAll(h);
        bool four = h.play({ 0, Action::ConcealedKong, C(1), 0 }) && h.play({ 0, Action::ConcealedKong, C(2), 0 });
        throwDrawn(h);
        passAll(h);
        four = four && h.play({ 1, Action::ConcealedKong, C(3), 0 }) && h.play({ 1, Action::ConcealedKong, C(4), 0 });
        throwDrawn(h);
        passAll(h);
        check(four && h.toMove() == 2 && !offers(h, 2, Action::ConcealedKong),
              "riichi: after four kongs in the deal, no fifth is offered (INV-11)");
    }
    {
        // East makes a concealed kong of East winds. South waits on it with
        // Thirteen orphans; West waits on it for a pung.
        const std::vector<Face> east = tiles({ { W(1), 3 }, { C(1), 1 }, { C(4), 1 }, { C(7), 1 }, { B(2), 1 },
                                               { B(5), 1 }, { B(8), 1 }, { D(3), 1 }, { D(6), 1 }, { D(9), 1 },
                                               { W(2), 1 } });
        const std::vector<Face> orphans = tiles({ { C(1), 1 }, { C(9), 1 }, { B(1), 1 }, { B(9), 1 }, { D(1), 1 },
                                                  { D(9), 1 }, { W(2), 1 }, { W(3), 1 }, { W(4), 1 }, { Dr(1), 1 },
                                                  { Dr(2), 1 }, { Dr(3), 2 } });
        const std::vector<Face> west = tiles({ { W(1), 2 }, { C(5), 2 }, { C(2), 1 }, { C(3), 1 }, { C(4), 1 },
                                               { B(5), 1 }, { B(6), 1 }, { B(7), 1 }, { D(2), 1 }, { D(3), 1 },
                                               { D(4), 1 } });
        std::array<std::vector<Face>, 4> hands { { east, orphans, west, plus(junk(), { B(9) }) } };
        mahjong::Hand h = mahjong::Hand::arranged(jr(), hands, riichiWall({ W(1), Dr(3) }, B(3)), 3, 0, 1);
        h.play({ 3, Action::Discard, B(9), 0 });
        passAll(h);
        h.play({ 0, Action::ConcealedKong, W(1), 0 });
        check(h.phase() == mahjong::Phase::Robbing && offers(h, 1, Action::Win) && h.legalMoves(2).empty(),
              "riichi: a concealed kong may be robbed for Thirteen orphans, and for nothing else (INV-11)");
    }
}

// INV-12: a drawn hand's payments, and the sticks.
void riichiDrawnHand()
{
    using namespace mj;
    using mahjong::Action;
    const std::vector<Face> ready = tiles({ { C(1), 1 }, { C(2), 1 }, { C(3), 1 }, { B(4), 1 }, { B(5), 1 },
                                            { B(6), 1 }, { D(7), 1 }, { D(8), 1 }, { D(9), 1 }, { W(3), 2 },
                                            { C(5), 1 }, { C(6), 1 } });
    const auto drawnWith = [&](std::array<bool, 4> readySeats) {
        std::array<std::vector<Face>, 4> hands {};
        for (std::size_t s = 0; s < 4; ++s)
            hands[s] = readySeats[s] ? ready : junk();
        hands[0].push_back(Dr(3));
        mahjong::Hand h = mahjong::Hand::arranged(jr(), hands, riichiWall({ Dr(3), Dr(3), Dr(3) }, B(3)), 0, 0, 1);
        h.play({ 0, Action::Discard, Dr(3), 0 });
        playUntil(h, -1);
        return h.result();
    };
    const mahjong::HandResult one = drawnWith({ true, false, false, false });
    const mahjong::HandResult two = drawnWith({ true, true, false, false });
    const mahjong::HandResult three = drawnWith({ true, true, true, false });
    const mahjong::HandResult none = drawnWith({ false, false, false, false });
    const mahjong::HandResult all = drawnWith({ true, true, true, true });
    check(one.drawn && one.payments == std::array<int, 4> { 3000, -1000, -1000, -1000 },
          "riichi: at a drawn hand one ready seat takes 1,000 from each other (INV-12)");
    check(two.payments == std::array<int, 4> { 1500, 1500, -1500, -1500 },
          "riichi: two ready seats take 1,500 each (INV-12)");
    check(three.payments == std::array<int, 4> { 1000, 1000, 1000, -3000 },
          "riichi: three ready seats take 1,000 each (INV-12)");
    check(none.drawn && all.drawn && none.payments == std::array<int, 4> {}
              && all.payments == std::array<int, 4> {},
          "riichi: with none or all ready, nothing moves (INV-12)");
    mahjong::HandEnd end;
    end.drawn = true;
    end.dealerReady = one.ready[0];
    const bool keeps = jr().dealerKeepsDeal(end);
    end.dealerReady = false;
    check(jr().countersAfter(0, end) == 1 && keeps && !jr().dealerKeepsDeal(end),
          "riichi: a drawn hand adds a counter, and the dealer keeps the deal only when ready (INV-12)");

    // East declares riichi and the hand is drawn: the stick stays on the table.
    std::array<std::vector<Face>, 4> hands { { plus(ready, { Dr(3) }), junk(), junk(), junk() } };
    mahjong::Hand h
        = mahjong::Hand::arranged(jr(), hands, riichiWall({ Dr(3), Dr(3), Dr(3), Dr(3) }, B(3)), 0, 0, 1);
    h.play({ 0, Action::Riichi, Dr(3), 0 });
    playUntil(h, -1);
    check(h.result().drawn && h.result().sticksAfter == 1000 && h.result().payments[0] == 2000,
          "riichi: a stake made in a drawn hand stays on the table (INV-12)");
    // The next hand, with that stick on the table: its winner takes it.
    const auto southWins = [&](int sticks) {
        const std::vector<Face> south = tiles({ { C(2), 1 }, { C(3), 1 }, { C(4), 1 }, { B(2), 1 }, { B(3), 1 },
                                                { B(4), 1 }, { D(2), 1 }, { D(3), 1 }, { D(4), 1 }, { C(7), 1 },
                                                { C(8), 1 }, { C(9), 1 }, { W(4), 1 } });
        std::array<std::vector<Face>, 4> table { { plus(junk(), { Dr(3) }), south, junk(), junk() } };
        mahjong::HandStart start;
        start.sticks = sticks;
        mahjong::Hand g = mahjong::Hand::arranged(jr(), table, riichiWall({ Dr(3) }, B(3)), 0, 0, 1, start);
        g.play({ 0, Action::Discard, W(4), 0 });
        g.play({ 1, Action::Win, W(4), 0 });
        passAll(g);
        return g.result();
    };
    const mahjong::HandResult with = southWins(1000);
    const mahjong::HandResult without = southWins(0);
    check(with.payments[1] == without.payments[1] + 1000 && with.sticksAfter == 0,
          "riichi: and goes to the next hand's winner (INV-12)");
}

// INV-13: counters.
void riichiCounters()
{
    using namespace mj;
    using mahjong::Action;
    const auto settled = [](int winner, int payer, int counters) {
        mahjong::WinContext w;
        w.winner = winner;
        w.seatWind = winner + 1;
        w.payer = payer;
        w.counters = counters;
        mahjong::HandScore s;
        s.points = 240;
        return jr().settle(w, s);
    };
    check(settled(1, 0, 2)[1] == settled(1, 0, 0)[1] + 600,
          "riichi: two counters add 600 to a win on a discard (INV-13)");
    const std::array<int, 4> two = settled(1, -1, 2);
    const std::array<int, 4> none = settled(1, -1, 0);
    check(two[0] == none[0] - 200 && two[2] == none[2] - 200 && two[3] == none[3] - 200,
          "riichi: and 200 more from each payer on a self-draw (INV-13)");
    const auto twoWinners = [](int counters) {
        const std::vector<Face> west = tiles({ { C(2), 1 }, { C(3), 1 }, { C(4), 1 }, { B(2), 1 }, { B(3), 1 },
                                               { B(4), 1 }, { D(2), 1 }, { D(3), 1 }, { D(4), 1 }, { C(7), 1 },
                                               { C(8), 1 }, { C(9), 1 }, { W(4), 1 } });
        const std::vector<Face> north = tiles({ { C(5), 1 }, { C(6), 1 }, { C(7), 1 }, { B(5), 1 }, { B(6), 1 },
                                                { B(7), 1 }, { D(5), 1 }, { D(6), 1 }, { D(7), 1 }, { B(9), 3 },
                                                { W(4), 1 } });
        std::array<std::vector<Face>, 4> hands { { plus(junk(), { Dr(3) }), junk(), west, north } };
        mahjong::HandStart start;
        start.counters = counters;
        mahjong::Hand h = mahjong::Hand::arranged(jr(), hands, riichiWall({ Dr(3) }, B(3)), 0, 0, 1, start);
        h.play({ 0, Action::Discard, W(4), 0 });
        h.play({ 2, Action::Win, W(4), 0 });
        h.play({ 3, Action::Win, W(4), 0 });
        passAll(h);
        return h.result().payments;
    };
    const std::array<int, 4> with = twoWinners(2);
    const std::array<int, 4> plain = twoWinners(0);
    check(with[0] == plain[0] - 1200 && with[2] == plain[2] + 600 && with[3] == plain[3] + 600,
          "riichi: with two winners the discarder pays each of them the counters (INV-13)");
    mahjong::HandEnd others;
    mahjong::HandEnd dealer;
    dealer.dealerWon = true;
    check(jr().countersAfter(2, others) == 0 && jr().countersAfter(2, dealer) == 3,
          "riichi: the counters are 0 after another seat's win, and one more after the dealer's (INV-13)");
}

// INV-14: liability for a third dragon set.
void riichiLiability()
{
    using namespace mj;
    using mahjong::Action;
    // East claims a Red from North, a Green from South and, unless
    // `thirdConcealed`, a White from West, then waits on the Five of
    // Diamonds. South deals.
    const auto play = [](bool thirdConcealed, bool onNorthsThrow, int counters) {
        const std::vector<Face> east = thirdConcealed
            ? tiles({ { Dr(1), 2 }, { Dr(2), 2 }, { Dr(3), 3 }, { C(1), 1 }, { C(2), 1 }, { C(3), 1 }, { D(5), 1 },
                      { W(2), 1 }, { W(4), 1 } })
            : tiles({ { Dr(1), 2 }, { Dr(2), 2 }, { Dr(3), 2 }, { C(1), 1 }, { C(2), 1 }, { C(3), 1 }, { D(5), 1 },
                      { W(2), 1 }, { W(4), 1 }, { B(9), 1 } });
        const std::vector<Face> south = { Dr(2), C(4), C(7), B(2), B(5), B(8), D(3), D(6), D(9), W(1), B(1), C(9), D(1) };
        const std::vector<Face> west = { Dr(3), C(4), C(7), B(2), B(5), B(8), D(3), D(6), D(9), W(1), B(1), C(9), D(1) };
        const std::vector<Face> north = { Dr(1), D(5), C(4), C(7), B(2), B(5), B(8), D(3), D(6), D(9), W(1), B(1),
                                          C(9), D(1) };
        std::array<std::vector<Face>, 4> hands { { east, south, west, north } };
        mahjong::HandStart start;
        start.counters = counters;
        // Every tile drawn before East's is one nobody wants; East's is the
        // Five. Six draws come before it after three claims, four after two.
        std::vector<Face> live(thirdConcealed ? 4 : 6, C(8));
        live.insert(live.end(), { D(5), C(8), C(8) });
        mahjong::Hand h = mahjong::Hand::arranged(jr(), hands, riichiWall(live, B(3)), 3, 1, 1, start);
        h.play({ 3, Action::Discard, Dr(1), 0 });
        h.play({ 0, Action::Pung, Dr(1), 0 });
        passAll(h);
        h.play({ 0, Action::Discard, W(4), 0 });
        passAll(h);
        h.play({ 1, Action::Discard, Dr(2), 0 });
        h.play({ 0, Action::Pung, Dr(2), 0 });
        passAll(h);
        h.play({ 0, Action::Discard, W(2), 0 });
        if (!thirdConcealed) {
            playUntil(h, 2);
            h.play({ 2, Action::Discard, Dr(3), 0 });
            h.play({ 0, Action::Pung, Dr(3), 0 });
            passAll(h);
            h.play({ 0, Action::Discard, B(9), 0 });
        }
        if (onNorthsThrow) {
            playUntil(h, 3);
            h.play({ 3, Action::Discard, D(5), 0 });
            h.play({ 0, Action::Win, D(5), 0 });
            passAll(h);
        } else {
            playUntil(h, 0);
            h.play({ 0, Action::Win, h.seat(0).drawn, 0 });
        }
        return h.result();
    };
    const mahjong::HandResult drawn = play(false, false, 0);
    check(drawn.payments == std::array<int, 4> { 32000, 0, -32000, 0 },
          "riichi: Big three dragons self-drawn after West fed the third set: West pays it all (INV-14)");
    const mahjong::HandResult thrown = play(false, true, 1);
    check(thrown.payments == std::array<int, 4> { 32300, 0, -16000, -16300 },
          "riichi: won on North's throw, West and North pay half each, and North alone the counters (INV-14)");
    const mahjong::HandResult concealed = play(true, false, 0);
    check(concealed.payments == std::array<int, 4> { 32000, -16000, -8000, -8000 },
          "riichi: with one dragon pung concealed, nobody is liable (INV-14)");
}

// INV-15 and INV-17, with INV-8's and INV-12's game checks: whole games
// between four computer seats.
void riichiGamesEnd()
{
    using namespace mj;
    const mahjong::RuleSetId id = mahjong::RuleSetId::JapaneseRiichi;
    int hands = 0;
    int won = 0;
    int riichi = 0;
    int belowZero = 0;
    bool ended = true;
    bool east = true;
    bool full = true;
    bool held = true;
    bool zero = true;
    bool dealt = true;
    bool yaku = true;
    bool deadWall = true;
    bool points = true;
    bool shared = true;
    // Each property folds over every game to one bool; name the seed of a game
    // that breaks one, so the failure points at a game (GHUB-0340, mahjong-43).
    const auto fold = [](bool& all, bool ok, const char* what, std::uint32_t seed) {
        if (!ok)
            std::printf("      riichi: %s failed on seed %u\n", what, unsigned(seed));
        all = all && ok;
    };
    const auto add = [&](const GameRun& r, std::uint32_t seed) {
        hands += r.hands;
        won += r.won;
        riichi += r.riichi;
        belowZero += r.wentBelowZero ? 1 : 0;
        fold(ended, r.ended, "ended", seed);
        fold(held, r.tilesHeld, "tilesHeld", seed);
        fold(zero, r.zeroSum, "zeroSum", seed);
        fold(dealt, r.dealMoved, "dealMoved", seed);
        fold(yaku, r.minimumKept, "minimumKept", seed);
        fold(deadWall, r.deadWallKept, "deadWallKept", seed);
        fold(points, r.pointsKept, "pointsKept", seed);
        fold(shared, r.sticksShared, "sticksShared", seed);
    };
    for (std::uint32_t seed = 1; seed <= 4; ++seed) {
        const GameRun r = playGame(mahjong::Length::EastRound, seed, id);
        add(r, seed);
        fold(east, r.dealsPassed == 4 && r.lastWind == 1, "East round length", seed);
    }
    for (std::uint32_t seed = 11; seed <= 12; ++seed) {
        const GameRun r = playGame(mahjong::Length::FullGame, seed, id);
        add(r, seed);
        fold(full, r.dealsPassed == 8 && r.lastWind == 2, "full game length", seed);
    }
    std::printf("      riichi: %d of %d hands won, %d riichi declared, %d games went below zero\n", won, hands,
                riichi, belowZero);
    check(ended, "riichi: every game between computers ends, a bust ending none (INV-15)");
    check(east, "riichi: an East round ends when the deal has passed four times (INV-15)");
    check(full, "riichi: a full game ends in the South round, the deal passed eight times (INV-15)");
    check(yaku, "riichi: every win has a yaku (INV-17)");
    check(hands > 0 && won * 5 >= hands, "riichi: at least one hand in five is won (INV-17)");
    check(riichi > 0, "riichi: the computers declare riichi (INV-17)");
    check(held, "riichi: every tile is somewhere, once, after every move (INV-8)");
    check(deadWall, "riichi: every drawn hand leaves fourteen tiles in the wall (INV-8)");
    check(points, "riichi: the totals and the sticks stay at 120,000 between hands (INV-12)");
    check(zero && shared, "riichi: the payments sum to the sticks the table lost, and the last are shared out (INV-12)");
    check(dealt, "riichi: the dealer keeps the deal after winning, or when ready at a drawn hand (INV-15)");
    check(jr().finalScores({ 40000, 30000, 30000, 20000 }) == std::array<int, 4> { 25000, 0, 0, -25000 },
          "riichi: the final scores add the placement bonus, tied seats sharing theirs (INV-15)");
}

} // namespace

// ---------------------------------------------------------------------------
// Pyramid
//
// Named nowhere in this file until GHUB-0066: the rules lived inside the
// widget and the self-test could not link them.
// ---------------------------------------------------------------------------

namespace {

using PT = PyramidTable;

// Everything on the table right now, taken cards excluded. What the test adds
// to this is the cards it has watched leave, and the two together must be the
// pack.
std::vector<Card> pyramidOnTable(const PT& table)
{
    std::vector<Card> present;
    for (const PT::Slot& slot : table.pyramid()) {
        if (!slot.removed)
            present.push_back(slot.card);
    }
    cardcodec::gather(present, table.stock());
    cardcodec::gather(present, table.waste());
    return present;
}

} // namespace

void pyramidDealsAWholePack()
{
    const SeedPin pin(1); // GHUB-0341, tests-05: a FAIL here replays
    section("Pyramid");

    PT table;
    check(int(table.pyramid().size()) == PT::kPyramidCards,
          "pyramid: the deal lays twenty-eight cards");
    check(int(table.stock().size()) == 52 - PT::kPyramidCards,
          "pyramid: and the rest go to the stock");
    check(table.waste().empty() && table.pairs() == 0 && table.redeals() == 0,
          "pyramid: with nothing taken and no redeal spent");
    check(cardcodec::matchesPack(pyramidOnTable(table), 1, 4),
          "pyramid: and between them they are exactly one pack");

    // Only the bottom row can be reached at the start; everything above it is
    // holding up two cards.
    int exposed = 0;
    for (int slot = 0; slot < PT::kPyramidCards; ++slot) {
        if (table.isExposed(slot))
            ++exposed;
    }
    check(exposed == PT::kRows, "pyramid: only the bottom row starts exposed");
}

void pyramidRefusesACoveredCard()
{
    PT table;
    // The apex is covered by the whole pyramid, so it can never be taken first
    // however well it would pair.
    check(!table.isExposed(0), "pyramid: the apex starts covered");
    check(!table.available(PT::Source::Pyramid, 0), "pyramid: and so cannot be picked up");
    // Whether it was refused for being covered is only shown when the apex IS a
    // King, which a dealt table gives one time in thirteen: so put one there
    // (GHUB-0341, tests-14).
    {
        std::vector<PT::Slot> pyramid = table.pyramid();
        std::vector<Card> stock = table.stock();
        bool placed = false;
        for (std::size_t i = 1; i < pyramid.size() && !placed; ++i) {
            if (pyramid[i].card.rank == kKing) {
                std::swap(pyramid[0].card, pyramid[i].card);
                placed = true;
            }
        }
        for (std::size_t i = 0; i < stock.size() && !placed; ++i) {
            if (stock[i].rank == kKing) {
                std::swap(pyramid[0].card, stock[i]);
                pyramid[0].card.faceUp = true;
                placed = true;
            }
        }
        if (pyramid[0].card.rank == kKing)
            placed = true;
        check(placed && table.restore(pyramid, stock, table.waste(), 0, 0)
                  && table.pyramid()[0].card.rank == kKing,
              "pyramid: the apex can be made a King");
    }
    check(!table.isExposed(0) && !table.takeKing(PT::Source::Pyramid, 0),
          "pyramid: a covered card is refused even if it is a King");

    // Its two supports are the bottom of the second row.
    const int left = PT::slotIndex(1, 0);
    const int right = PT::slotIndex(1, 1);
    check(!table.isExposed(left) && !table.isExposed(right),
          "pyramid: the row below it is covered too");
}

void pyramidPairsMustMakeThirteen()
{
    // Built by hand rather than hunted for in a deal, so the arithmetic can be
    // checked exactly -- and built out of REAL pack cards, because restore()
    // refuses a pyramid holding the same card twice and would otherwise leave
    // the dealt table in place with every check below quietly testing that.
    std::vector<Card> deck = makeDeck(1, 4);
    auto lift = [&deck](Suit suit, int rank) {
        const auto it = std::find_if(deck.begin(), deck.end(), [&](const Card& c) {
            return c.suit == suit && c.rank == rank;
        });
        Card c = *it;
        deck.erase(it);
        c.faceUp = true;
        return c;
    };
    // The bottom row is slots 21..27.
    const Card five = lift(Suit::Clubs, 5);
    const Card eight = lift(Suit::Hearts, 8);
    const Card otherFive = lift(Suit::Spades, 5);
    const Card thirdFive = lift(Suit::Diamonds, 5);
    const Card king = lift(Suit::Clubs, kKing);

    std::vector<PT::Slot> pyramid;
    pyramid.reserve(PT::kPyramidCards);
    auto fill = [&pyramid, &deck](int from, int count) {
        for (int i = 0; i < count; ++i) {
            Card c = deck[std::size_t(from + i)];
            c.faceUp = true;
            pyramid.push_back({ c, false });
        }
    };
    fill(0, 21);
    pyramid.push_back({ five, false });        // 21
    pyramid.push_back({ eight, false });       // 22
    pyramid.push_back({ otherFive, false });   // 23
    pyramid.push_back({ thirdFive, false });   // 24
    pyramid.push_back({ king, false });        // 25
    fill(21, 2);                               // 26, 27

    PT table;
    // The stock takes the rest of the pack. restore() checks that the cards
    // still in play come to 52 less two per pair taken, so a 28-card table with
    // an empty stock is refused -- it is 24 cards short and cannot be won, and
    // accepting it let a crafted save report itself cleared. The pyramid layout
    // below is unchanged; only the cards nobody has dealt yet move.
    const std::vector<Card> rest(deck.begin() + 23, deck.end());
    check(table.restore(pyramid, rest, {}, 0, 0),
          "pyramid: the hand-built position is accepted");

    // The two shapes a crafted save takes. fitsPack is a subset test and
    // accepted both: the first loses 24 cards and cannot be won, the second
    // reports itself cleared the moment it loads and banks a best score.
    {
        PT shortTable;
        check(!shortTable.restore(pyramid, {}, {}, 0, 0),
              "pyramid: a table with the stock missing is refused");
        std::vector<PT::Slot> emptied = pyramid;
        for (PT::Slot& s : emptied)
            s.removed = true;
        PT clearedTable;
        check(!clearedTable.restore(emptied, rest, {}, 0, 0),
              "pyramid: and so is one claiming to be cleared with no pairs taken");
    }

    check(!table.takePair(PT::Source::Pyramid, 23, PT::Source::Pyramid, 24),
          "pyramid: five and five make ten, so they are refused");
    check(!table.takePair(PT::Source::Pyramid, 21, PT::Source::Pyramid, 21),
          "pyramid: and a card cannot be paired with itself");

    const int above = PT::slotIndex(PT::kRows - 2, 0);
    check(!table.isExposed(above), "pyramid: the card those two hold up starts covered");

    check(table.takePair(PT::Source::Pyramid, 21, PT::Source::Pyramid, 22),
          "pyramid: five and eight make thirteen, so they go");
    check(table.pyramid()[21].removed && table.pyramid()[22].removed,
          "pyramid: and both of them leave the table");
    check(table.pairs() == 1, "pyramid: counted as one pair");
    check(table.isExposed(above), "pyramid: which exposes the card they were holding up");

    check(!table.takeKing(PT::Source::Pyramid, 23), "pyramid: a five is not a King");
    check(table.takeKing(PT::Source::Pyramid, 25), "pyramid: a King is thirteen on its own");
    check(table.pyramid()[25].removed, "pyramid: and goes alone");
    check(table.pairs() == 2, "pyramid: counted like a pair, because it clears the same thirteen");
}

void pyramidExposesOnBothSupports()
{
    PT table;
    // Clear the two left-hand cards of the bottom row and the card they hold up
    // must become reachable -- and only then.
    const int leftSlot = PT::slotIndex(PT::kRows - 1, 0);
    const int rightSlot = PT::slotIndex(PT::kRows - 1, 1);
    const int above = PT::slotIndex(PT::kRows - 2, 0);

    std::vector<Card> deck = makeDeck(1, 4);
    std::swap(deck[leftSlot], deck[kKing - 1]);
    std::swap(deck[rightSlot], deck[2 * kKing - 1]);
    std::vector<PT::Slot> pyramid;
    for (int i = 0; i < PT::kPyramidCards; ++i)
        pyramid.push_back({ deck[std::size_t(i)], false });
    const std::vector<Card> stock(deck.begin() + PT::kPyramidCards, deck.end());
    pyramid[std::size_t(leftSlot)].removed = true;
    std::swap(pyramid[leftSlot], pyramid[above]);
    check(!table.restore(pyramid, stock, {}, 1, 0), "pyramid: refuse a covered missing king");
    std::swap(pyramid[leftSlot], pyramid[above]);
    std::swap(pyramid[leftSlot].card, pyramid[above].card);
    check(!table.restore(pyramid, stock, {}, 1, 0), "pyramid: refuse a lone missing non-king");
    std::swap(pyramid[leftSlot].card, pyramid[above].card);
    check(table.restore(pyramid, stock, {}, 1, 0),
          "pyramid: a position with one support gone is legal");
    check(!table.isExposed(above), "pyramid: one support gone leaves the card above covered");

    pyramid[std::size_t(rightSlot)].removed = true;
    check(table.restore(pyramid, stock, {}, 2, 0),
          "pyramid: and so is one with both gone");
    check(table.isExposed(above), "pyramid: both supports gone exposes it");
}

void pyramidStockAndRedeals()
{
    PT table;
    const int stockAtDeal = int(table.stock().size());

    check(table.drawFromStock(), "pyramid: a card turns from the stock");
    check(int(table.stock().size()) == stockAtDeal - 1 && table.waste().size() == 1,
          "pyramid: and lands face up on the waste");
    check(table.waste().back().faceUp, "pyramid: face up, because it is now playable");

    // Only the top of the waste is reachable.
    table.drawFromStock();
    check(table.available(PT::Source::Waste, int(table.waste().size()) - 1),
          "pyramid: the top of the waste is available");
    check(!table.available(PT::Source::Waste, 0),
          "pyramid: the card buried under it is not");

    // Empty the stock, then redeal twice, then no more.
    while (!table.stock().empty())
        table.drawFromStock();
    check(table.waste().size() == std::size_t(stockAtDeal),
          "pyramid: turning the whole stock puts every card on the waste");

    check(table.drawFromStock() && table.redeals() == 1,
          "pyramid: an empty stock turns the waste back over");
    check(table.waste().empty() && int(table.stock().size()) == stockAtDeal,
          "pyramid: and the waste is empty again");
    bool allDown = true;
    for (const Card& c : table.stock())
        allDown = allDown && !c.faceUp;
    check(allDown, "pyramid: face down, as a stock is");

    while (!table.stock().empty())
        table.drawFromStock();
    check(table.drawFromStock() && table.redeals() == PT::kMaxRedeals,
          "pyramid: a second redeal is allowed");
    while (!table.stock().empty())
        table.drawFromStock();
    check(!table.drawFromStock(), "pyramid: a third is refused");
    check(table.redeals() == PT::kMaxRedeals, "pyramid: and spends nothing");
}

void pyramidUndoStepsBack()
{
    PT table;
    check(!table.canUndo(), "pyramid: a fresh deal has nothing to undo");
    const std::vector<Card> before = pyramidOnTable(table);
    table.drawFromStock();
    check(table.canUndo(), "pyramid: turning a card banks an undo");
    table.undo();
    check(pyramidOnTable(table) == before, "pyramid: and undo puts the table back exactly");
    check(!table.canUndo(), "pyramid: with nothing left to undo");
}

void pyramidPlaysOutWithoutLosingACard()
{
    // The property the bullet asked for: play legal moves at random until the
    // game is stuck or cleared, and after EVERY move the cards still on the
    // table plus the cards taken off it must be exactly one pack.
    std::mt19937 rng(20260825);
    bool packAlwaysWhole = true;
    bool onlyExposedTaken = true;
    int games = 0;
    int cleared = 0;
    int totalTaken = 0;

    for (int game = 0; game < 120; ++game) {
        ++games;
        PT table;
        std::vector<Card> taken;

        for (int move = 0; move < 400; ++move) {
            // Every take available right now.
            struct Move { PT::Source a; int ai; PT::Source b; int bi; bool king; };
            std::vector<Move> moves;
            std::vector<std::pair<PT::Source, int>> open;
            for (int slot = 0; slot < PT::kPyramidCards; ++slot) {
                if (table.isExposed(slot))
                    open.emplace_back(PT::Source::Pyramid, slot);
            }
            if (!table.waste().empty())
                open.emplace_back(PT::Source::Waste, int(table.waste().size()) - 1);

            for (std::size_t i = 0; i < open.size(); ++i) {
                if (table.cardAt(open[i].first, open[i].second).rank == kKing) {
                    moves.push_back({ open[i].first, open[i].second, open[i].first, open[i].second,
                                      true });
                    continue;
                }
                for (std::size_t j = i + 1; j < open.size(); ++j) {
                    if (table.cardAt(open[i].first, open[i].second).rank
                            + table.cardAt(open[j].first, open[j].second).rank
                        == PT::kPairTotal) {
                        moves.push_back({ open[i].first, open[i].second, open[j].first,
                                          open[j].second, false });
                    }
                }
            }

            // Half the time turn a card instead, so the stock and the redeals
            // are exercised rather than left standing. With nothing to take,
            // turning is the only thing left; when that fails too the game is
            // stuck and this deal is over.
            if (moves.empty() || (rng() % 2) == 0) {
                if (table.drawFromStock()) {
                    // A draw or a redeal moves cards too, and loses one just as
                    // easily as a take does (tests-17).
                    std::vector<Card> afterDraw = pyramidOnTable(table);
                    cardcodec::gather(afterDraw, taken);
                    if (!cardcodec::matchesPack(afterDraw, 1, 4))
                        packAlwaysWhole = false;
                    continue;
                }
                if (moves.empty())
                    break;
                // Nothing left to turn, but there is still a take: fall through.
            }

            const Move& m = moves[rng() % moves.size()];
            if (!table.available(m.a, m.ai) || (!m.king && !table.available(m.b, m.bi)))
                onlyExposedTaken = false;

            const Card first = table.cardAt(m.a, m.ai);
            const Card second = table.cardAt(m.b, m.bi);
            const bool ok = m.king ? table.takeKing(m.a, m.ai)
                                   : table.takePair(m.a, m.ai, m.b, m.bi);
            if (!ok) {
                onlyExposedTaken = false;
                break;
            }
            taken.push_back(first);
            if (!m.king)
                taken.push_back(second);
            ++totalTaken;

            std::vector<Card> all = pyramidOnTable(table);
            cardcodec::gather(all, taken);
            if (!cardcodec::matchesPack(all, 1, 4))
                packAlwaysWhole = false;

            if (table.cleared())
                break;
        }
        if (table.cleared())
            ++cleared;
    }

    std::printf("      pyramid: %d games, %d cleared, %d takes\n", games, cleared, totalTaken);
    check(totalTaken > 0, "pyramid: the random games actually took cards off the table");
    check(packAlwaysWhole,
          "pyramid: the cards on the table plus the cards taken are always exactly one pack");
    check(onlyExposedTaken, "pyramid: and nothing was ever taken that was not available");
}


// ---------------------------------------------------------------------------
// FreeCell
//
// Named nowhere in this file until GHUB-0066.
// ---------------------------------------------------------------------------

namespace {

using FC = FreeCellTable;

std::vector<Card> freecellOnTable(const FC& table)
{
    std::vector<Card> all;
    cardcodec::gather(all, table.columns());
    cardcodec::gather(all, table.cells());
    cardcodec::gather(all, table.foundations());
    return all;
}

} // namespace

void freecellDealsAWholePack()
{
    section("FreeCell");

    FC table;
    check(cardcodec::matchesPack(freecellOnTable(table), 1, 4),
          "freecell: the deal is exactly one pack");

    int sevens = 0;
    int sixes = 0;
    bool allFaceUp = true;
    for (const std::vector<Card>& col : table.columns()) {
        if (col.size() == 7)
            ++sevens;
        else if (col.size() == 6)
            ++sixes;
        for (const Card& c : col)
            allFaceUp = allFaceUp && c.faceUp;
    }
    check(sevens == 4 && sixes == 4, "freecell: four columns of seven and four of six");
    check(allFaceUp, "freecell: every card face up, which is the whole game");
    check(table.moves() == 0 && !table.canUndo() && !table.won(),
          "freecell: with nothing moved and nothing to undo");
}

void freecellMoveSizeIsTheRule()
{
    // One card, doubled for every empty column, times one more than the free
    // cells. Getting this wrong turns FreeCell into a different game.
    FC table;
    check(table.maxMoveSize(false) == 5,
          "freecell: four free cells and no empty column moves five cards");

    // Empty the columns and cells by hand and count again.
    std::array<std::vector<Card>, FC::kColumns> columns;
    std::array<std::vector<Card>, FC::kCells> cells;
    std::array<std::vector<Card>, FC::kFoundations> foundations;
    std::vector<Card> deck = makeDeck(1, 4);
    for (Card& c : deck)
        c.faceUp = true;
    // Everything into two columns, leaving six empty and every cell free.
    for (std::size_t i = 0; i < deck.size(); ++i)
        columns[i % 2].push_back(deck[i]);
    check(!table.restore(columns, cells, foundations, std::numeric_limits<int>::max()),
          "freecell: refuse a move count that would overflow");
    check(table.restore(columns, cells, foundations, 0),
          "freecell: the hand-built position is one the rules could reach");
    check(table.maxMoveSize(false) == 5 * (1 << 6),
          "freecell: six empty columns double it six times over");
    check(table.maxMoveSize(true) == 5 * (1 << 5),
          "freecell: and moving INTO an empty column cannot also stage through it");

    // Fill every cell: the multiplier collapses to the empty columns alone.
    for (int i = 0; i < FC::kCells; ++i) {
        cells[std::size_t(i)].push_back(columns[0].back());
        columns[0].pop_back();
    }
    check(table.restore(columns, cells, foundations, 0), "freecell: with the cells full");
    check(table.maxMoveSize(false) == 1 * (1 << 6),
          "freecell: no free cell leaves one card times the empty columns");

    // A column whose cards are in your hand is not a staging area.
    //
    // The view lifts a run before the drop is tested, so the run's OWN column
    // read empty here and doubled the limit -- the highlight painted red for a
    // move that then succeeded, because the paint-time hint and the drop were
    // asking the same function two different questions. The table records the
    // lifted column and excludes it.
    //
    // One card alone in column 0 is always a movable run, so lifting it empties
    // that column and nothing else changes.
    for (auto& column : columns)
        column.clear();
    for (auto& cell : cells)
        cell.clear();
    columns[0].push_back(deck.front());
    for (std::size_t i = 1; i < deck.size(); ++i)
        columns[1].push_back(deck[i]);
    check(table.restore(columns, cells, foundations, 0),
          "freecell: one card alone, six columns empty, every cell free");

    const int before = table.maxMoveSize(false);
    check(before == 5 * (1 << 6), "freecell: which is the six-empty-column figure again");
    const std::vector<Card> held = table.lift(FC::PileKind::Column, 0, 0);
    check(held.size() == 1, "freecell: and that one card lifts");
    check(table.columns()[0].empty(), "freecell: leaving its column looking empty");
    check(table.maxMoveSize(false) == before,
          "freecell: but the limit does not move, because the hand is not a free column");
    table.putBack(FC::PileKind::Column, 0, held);
}

void freecellALiftedColumnIsForgottenOnceTheDropLands()
{
    // Why this exists (GHUB-0200): dropOnCell and dropOnFoundation never reset
    // m_liftedColumn -- only dropOnColumn, putBack, undo, deal and restore did.
    // So after the last card of a column went to a cell or a foundation, that
    // now-genuinely-empty column was still excluded by maxMoveSize, and the move
    // limit (and the gold/red run highlight built on it) read low until the next
    // lift() happened to reset it.
    //
    // Contract:
    //   INV-1  After a lone card leaves its column for a cell, the column counts
    //          as empty: maxMoveSize(false) == (free cells + 1) * 2^(empty
    //          columns), with the vacated column among those empty ones.
    //   INV-2  The same holds when the lone card leaves for a foundation.
    //   INV-3  The two drops are separate code paths, so each is asserted on
    //          its own; a fix to one leaves the other red.
    //   INV-4  A REFUSED cell drop changes nothing: the held run's column still
    //          does not count as empty.
    //   INV-5  Likewise for a refused foundation drop.
    //
    // Position: column 0 holds one card, columns 1-7 hold the other 51, every
    // cell free and no other column empty, so the only empty column afterwards
    // is the one just vacated.
    const std::vector<Card> pack = [] {
        std::vector<Card> deck = makeDeck(1, 4);
        for (Card& c : deck)
            c.faceUp = true;
        return deck;
    }();

    // Builds the position with `lone` by itself in column 0.
    // `inCell`, when given, is parked in cell 0 and kept out of the columns.
    auto build = [&pack](FC& table, const Card& lone, const Card* inCell = nullptr) {
        std::array<std::vector<Card>, FC::kColumns> columns;
        std::array<std::vector<Card>, FC::kCells> cells;
        std::array<std::vector<Card>, FC::kFoundations> foundations;
        columns[0].push_back(lone);
        if (inCell != nullptr)
            cells[0].push_back(*inCell);
        std::size_t next = 0;
        for (const Card& c : pack) {
            if (c.suit == lone.suit && c.rank == lone.rank)
                continue;
            if (inCell != nullptr && c.suit == inCell->suit && c.rank == inCell->rank)
                continue;
            columns[1 + next % (FC::kColumns - 1)].push_back(c);
            ++next;
        }
        return table.restore(columns, cells, foundations, 0);
    };

    // INV-1: a cell drop.
    {
        FC table;
        check(build(table, pack.front()), "freecell: the lone-card position is reachable (cell)");
        check(table.maxMoveSize(false) == 5,
              "freecell: before the move, four free cells and no empty column is five");
        const std::vector<Card> held = table.lift(FC::PileKind::Column, 0, 0);
        check(held.size() == 1, "freecell: the lone card lifts (cell)");
        check(table.dropOnCell(held, 0), "freecell: and drops into a free cell");
        check(table.columns()[0].empty(), "freecell: leaving column 0 really empty");
        const int got = table.maxMoveSize(false);
        std::printf("      cell drop: expected 8 (3 free cells, 1 empty column), got %d\n", got);
        check(got == (1 + 3) * 2,
              "freecell: after a column-emptying cell drop the limit counts that column");
    }

    // INV-2: a foundation drop. A lone Ace is what a foundation will take.
    {
        FC table;
        Card ace = pack.front();
        for (const Card& c : pack) {
            if (c.rank == kAce) {
                ace = c;
                break;
            }
        }
        check(build(table, ace), "freecell: the lone-Ace position is reachable (foundation)");
        const std::vector<Card> held = table.lift(FC::PileKind::Column, 0, 0);
        check(held.size() == 1, "freecell: the lone Ace lifts");
        check(table.dropOnFoundation(held, 0), "freecell: and drops on an empty foundation");
        check(table.columns()[0].empty(), "freecell: leaving column 0 really empty (foundation)");
        const int got = table.maxMoveSize(false);
        std::printf("      foundation drop: expected 10 (4 free cells, 1 empty column), got %d\n",
                    got);
        check(got == (1 + 4) * 2,
              "freecell: after a column-emptying foundation drop the limit counts that column");
    }

    // INV-4: a REFUSED drop leaves the run in the caller's hands (the keyboard
    // path keeps it there), so its column must still read as lifted. Clearing
    // the marker before the refusal would count that column as empty.
    //
    // Cell 0 is already occupied, so dropOnCell must refuse. Free cells: 3, no
    // other column empty, the held run's column excluded: (3 + 1) * 1 = 4. If
    // the marker were wrongly cleared the figure would be (3 + 1) * 2 = 8.
    {
        FC table;
        const Card parked = pack.back();
        const Card lone = pack.front();
        check(build(table, lone, &parked), "freecell: the occupied-cell position is reachable");
        const std::vector<Card> held = table.lift(FC::PileKind::Column, 0, 0);
        check(held.size() == 1, "freecell: the lone card lifts (refused cell drop)");
        check(!table.dropOnCell(held, 0), "freecell: an occupied cell refuses the drop");
        const int got = table.maxMoveSize(false);
        std::printf("      refused cell drop: expected 4 (3 free cells, held column not empty),"
                    " got %d\n", got);
        check(got == (3 + 1) * 1,
              "freecell: a refused cell drop still excludes the held run's column");
        table.putBack(FC::PileKind::Column, 0, held);
    }

    // INV-5: the same for a refused foundation drop. A lone non-Ace cannot go
    // on an empty foundation. All 4 cells free: (4 + 1) * 1 = 5, not 10.
    {
        FC table;
        Card lone = pack.front();
        for (const Card& c : pack) {
            if (c.rank != kAce) {
                lone = c;
                break;
            }
        }
        check(build(table, lone), "freecell: the lone non-Ace position is reachable");
        const std::vector<Card> held = table.lift(FC::PileKind::Column, 0, 0);
        check(held.size() == 1, "freecell: the lone card lifts (refused foundation drop)");
        check(!table.dropOnFoundation(held, 0),
              "freecell: an empty foundation refuses a card that is not an Ace");
        const int got = table.maxMoveSize(false);
        std::printf("      refused foundation drop: expected 5 (4 free cells, held column not"
                    " empty), got %d\n", got);
        check(got == (4 + 1) * 1,
              "freecell: a refused foundation drop still excludes the held run's column");
        table.putBack(FC::PileKind::Column, 0, held);
    }
}

// GHUB-0298 (solitaire-08). A card dropped back on the cell or foundation it
// was lifted from counted a move and kept a useless undo step.
void freecellDropOnItsOwnPileIsNotAMove()
{
    std::vector<Card> pack = makeDeck(1, 4);
    const auto take = [&pack](Suit suit, int rank) {
        const auto it = std::find_if(pack.begin(), pack.end(), [&](const Card& c) {
            return c.suit == suit && c.rank == rank;
        });
        Card c = *it;
        pack.erase(it);
        c.faceUp = true;
        return c;
    };
    std::array<std::vector<Card>, FC::kColumns> columns;
    std::array<std::vector<Card>, FC::kCells> cells;
    std::array<std::vector<Card>, FC::kFoundations> foundations;
    foundations[0] = { take(Suit::Clubs, kAce), take(Suit::Clubs, 2) };
    cells[0] = { take(Suit::Hearts, kKing) };
    for (std::size_t i = 0; i < pack.size(); ++i) {
        Card c = pack[i];
        c.faceUp = true;
        columns[i % FC::kColumns].push_back(c);
    }
    FC table;
    check(table.restore(columns, cells, foundations, 0),
          "freecell: a card in a cell and two on a foundation is a position");

    std::vector<Card> run = table.lift(FC::PileKind::Cell, 0, 0);
    check(run.size() == 1, "freecell: the cell's card lifts");
    check(!table.dropOnCell(run, 0) && table.moves() == 0,
          "freecell: dropping it back on its own cell is not a move");
    table.putBack(FC::PileKind::Cell, 0, run);

    run = table.lift(FC::PileKind::Foundation, 0, 1);
    check(run.size() == 1, "freecell: the foundation's top lifts");
    check(!table.dropOnFoundation(run, 0) && table.moves() == 0,
          "freecell: dropping it back on its own foundation is not a move");
    table.putBack(FC::PileKind::Foundation, 0, run);
    check(!table.canUndo(), "freecell: and neither leaves an undo step behind");
}

void freecellStacksAlternateAndDescend()
{
    std::array<std::vector<Card>, FC::kColumns> columns;
    std::array<std::vector<Card>, FC::kCells> cells;
    std::array<std::vector<Card>, FC::kFoundations> foundations;
    std::vector<Card> deck = makeDeck(1, 4);
    auto lift = [&deck](Suit suit, int rank) {
        const auto it = std::find_if(deck.begin(), deck.end(), [&](const Card& c) {
            return c.suit == suit && c.rank == rank;
        });
        Card c = *it;
        deck.erase(it);
        c.faceUp = true;
        return c;
    };

    const Card blackEight = lift(Suit::Spades, 8);
    const Card redSeven = lift(Suit::Hearts, 7);
    const Card blackSix = lift(Suit::Clubs, 6);
    const Card otherBlackSeven = lift(Suit::Clubs, 7);
    const Card redSix = lift(Suit::Diamonds, 6);

    // A card sitting ABOVE the run, so the run is shorter than the column. It
    // has to be a BLACK nine: a red one would legally continue the black eight
    // and the run would simply be four cards long.
    const Card blackNine = lift(Suit::Clubs, 9);
    columns[0] = { blackNine, blackEight, redSeven, blackSix };
    columns[1] = { otherBlackSeven };
    columns[2] = { redSix };
    for (std::size_t i = 0; i < deck.size(); ++i)
        columns[3 + (i % 5)].push_back(deck[i]);

    FC table;
    check(table.restore(columns, cells, foundations, 0),
          "freecell: the hand-built position is one the rules could reach");

    check(table.orderedRunLength(0) == 3,
          "freecell: black eight, red seven, black six is a run of three");
    check(table.orderedRunLength(1) == 1, "freecell: a lone card is a run of one");
    check(table.firstMovableIndex(0) == 1,
          "freecell: and the black nine above them is not part of it");

    check(table.canStack(redSix, 1), "freecell: a red six goes on a black seven");
    check(!table.canStack(redSeven, 1), "freecell: a red seven does not go on a black seven");
    check(!table.canStack(blackSix, 1), "freecell: nor does a black six -- same colour");

    // Taking hold above the run is refused outright. Checked on a copy,
    // because a successful lift would take the cards off the table and bank an
    // undo -- an assertion with a side effect is one that changes what the
    // checks after it are looking at.
    {
        FC probe = table;
        check(probe.lift(FC::PileKind::Column, 0, 0).empty(),
              "freecell: a card above the run cannot be picked up");
        check(!probe.canUndo(), "freecell: and a refused lift banks nothing");
        check(probe.columns()[0].size() == 4, "freecell: leaving the column as it was");

        FC ok = table;
        check(ok.lift(FC::PileKind::Column, 0, 1).size() == 3,
              "freecell: taking hold at the top of the run lifts all three");
    }
}

void freecellFoundationsGoUpInSuit()
{
    FC table;
    const Card aceOfSpades { .suit = Suit::Spades, .rank = kAce, .faceUp = true };
    const Card twoOfSpades { .suit = Suit::Spades, .rank = 2, .faceUp = true };
    const Card twoOfHearts { .suit = Suit::Hearts, .rank = 2, .faceUp = true };

    check(table.canPlaceOnFoundation(aceOfSpades, 0), "freecell: an empty foundation takes an Ace");
    check(!table.canPlaceOnFoundation(twoOfSpades, 0),
          "freecell: and nothing else, however tempting");

    std::array<std::vector<Card>, FC::kColumns> columns;
    std::array<std::vector<Card>, FC::kCells> cells;
    std::array<std::vector<Card>, FC::kFoundations> foundations;
    foundations[0] = { aceOfSpades };
    std::vector<Card> deck = makeDeck(1, 4);
    for (Card& c : deck) {
        if (!(c.suit == Suit::Spades && c.rank == kAce))
            columns[deck.size() % FC::kColumns].push_back(c);
    }
    // Spread the rest so no column is absurd.
    for (std::vector<Card>& col : columns)
        col.clear();
    int at = 0;
    for (const Card& c : deck) {
        if (c.suit == Suit::Spades && c.rank == kAce)
            continue;
        Card faceUp = c;
        faceUp.faceUp = true;
        columns[std::size_t(at++ % FC::kColumns)].push_back(faceUp);
    }
    check(table.restore(columns, cells, foundations, 1),
          "freecell: the hand-built position is one the rules could reach");
    check(table.canPlaceOnFoundation(twoOfSpades, 0), "freecell: the two of the suit follows");
    check(!table.canPlaceOnFoundation(twoOfHearts, 0), "freecell: a two of another suit does not");
}

void freecellUndoDoesNotLoseACard()
{
    // The bug this extraction found (GHUB-0126). The view lifted a run off its
    // pile when the drag began and only snapshotted at DROP time, so undoing a
    // finished move restored a table the cards had never been on -- and they
    // were gone. FreeCell's own save then refused to reload, because it
    // demands the whole pack back.
    FC table;
    const std::vector<Card> before = freecellOnTable(table);

    // Park a card in a cell, the one move legal in every deal.
    std::vector<Card> run = table.lift(FC::PileKind::Column, 0,
                                       int(table.columns()[0].size()) - 1);
    check(run.size() == 1, "freecell: the bottom card of a column lifts on its own");
    check(table.dropOnCell(run, 0), "freecell: and parks in a free cell");
    check(cardcodec::matchesPack(freecellOnTable(table), 1, 4),
          "freecell: the pack is still whole with a card in a cell");

    check(table.canUndo(), "freecell: the move banked an undo");
    table.undo();
    check(cardcodec::matchesPack(freecellOnTable(table), 1, 4),
          "freecell: and undoing it does not lose the card off the table");
    check(freecellOnTable(table) == before, "freecell: it puts every pile back exactly");

    // A drag that is put back down where it came from must leave NOTHING to
    // undo -- otherwise the undo stack fills up with moves nobody made.
    std::vector<Card> abandoned = table.lift(FC::PileKind::Column, 1,
                                             int(table.columns()[1].size()) - 1);
    check(!abandoned.empty(), "freecell: a card lifts");
    table.putBack(FC::PileKind::Column, 1, abandoned);
    check(freecellOnTable(table) == before, "freecell: putting it back changes nothing");
    check(!table.canUndo(), "freecell: and banks no undo, because nothing happened");
}

void freecellPlaysOutWithoutLosingACard()
{
    // Play legal moves at random and hold the pack to account after every one.
    std::mt19937 rng(20260825);
    bool packAlwaysWhole = true;
    bool runLimitRespected = true;
    int moves = 0;
    int foundationCards = 0;

    for (int game = 0; game < 60; ++game) {
        FC table;
        for (int move = 0; move < 300; ++move) {
            // Anything that can go home, goes home a third of the time.
            if ((rng() % 3) == 0) {
                bool sent = false;
                for (int c = 0; c < FC::kCells && !sent; ++c)
                    sent = table.sendToFoundation(FC::PileKind::Cell, c);
                for (int c = 0; c < FC::kColumns && !sent; ++c)
                    sent = table.sendToFoundation(FC::PileKind::Column, c);
                if (sent) {
                    ++moves;
                    if (!cardcodec::matchesPack(freecellOnTable(table), 1, 4))
                        packAlwaysWhole = false;
                    continue;
                }
            }

            const int from = int(rng() % FC::kColumns);
            if (table.columns()[std::size_t(from)].empty())
                continue;
            const int first = table.firstMovableIndex(from);
            const int take = first + int(rng() % std::size_t(table.columns()[std::size_t(from)].size() - std::size_t(first)));

            std::vector<Card> run = table.lift(FC::PileKind::Column, from, take);
            if (run.empty())
                continue;

            const int to = int(rng() % FC::kColumns);
            int limit = 0;
            bool placed = false;
            // The limit worked out here from the cells and columns, not read back
            // from maxMoveSize: the table reports its own number as the limit, so
            // comparing the two proved nothing about the number (GHUB-0335).
            int expected = 0;
            if (to != from) {
                int freeCells = 0;
                for (const std::vector<Card>& cell : table.cells())
                    freeCells += cell.empty() ? 1 : 0;
                int emptyColumns = 0;
                for (int c = 0; c < FC::kColumns; ++c)
                    emptyColumns += (c != from && table.columns()[std::size_t(c)].empty()) ? 1 : 0;
                if (table.columns()[std::size_t(to)].empty() && emptyColumns > 0)
                    --emptyColumns;
                expected = (freeCells + 1) << emptyColumns;
                // The table's own figure against the one worked out here, on every
                // attempt, not only on a refusal for length: a number that is off
                // by one only shows as a refusal when a run of exactly that size is
                // tried, which random play rarely does.
                if (table.maxMoveSize(table.columns()[std::size_t(to)].empty()) != expected)
                    runLimitRespected = false;
                placed = table.dropOnColumn(run, to, &limit);
            }
            if (!placed && limit > 0 && (limit != expected || int(run.size()) <= expected))
                runLimitRespected = false;
            if (placed && int(run.size()) > expected)
                runLimitRespected = false;
            if (!placed && run.size() == 1)
                placed = table.dropOnCell(run, int(rng() % FC::kCells));
            if (!placed)
                table.putBack(FC::PileKind::Column, from, run);
            else
                ++moves;

            if (!cardcodec::matchesPack(freecellOnTable(table), 1, 4))
                packAlwaysWhole = false;
        }
        for (const std::vector<Card>& f : table.foundations())
            foundationCards += int(f.size());
    }

    std::printf("      freecell: 60 games, %d moves made, %d cards sent home\n", moves,
                foundationCards);
    check(moves > 0 && foundationCards > 0, "freecell: the random games actually played");
    check(packAlwaysWhole, "freecell: the whole pack is on the table after every single move");
    check(runLimitRespected, "freecell: a run within the limit is never refused for being too long");
}


// ---------------------------------------------------------------------------
// Klondike
//
// The patience everyone means by "Solitaire". Named once in this file before
// GHUB-0066, and its rules not at all.
// ---------------------------------------------------------------------------

namespace {

using KT = KlondikeTable;

std::vector<Card> klondikeOnTable(const KT& table)
{
    std::vector<Card> all;
    cardcodec::gather(all, table.stock());
    cardcodec::gather(all, table.waste());
    cardcodec::gather(all, table.foundations());
    cardcodec::gather(all, table.tableau());
    // A held run has left its pile and is in the player's hand, but it has not
    // left the GAME -- so it counts towards the pack.
    cardcodec::gather(all, table.held());
    return all;
}

} // namespace

void klondikeDealsAWholePack()
{
    section("Klondike");
    {
        std::array<std::vector<Card>, KT::kColumns> piles;
        std::array<std::vector<Card>, KT::kFoundations> homes;
        auto pack = makeDeck(1, 4);
        std::vector<Card> stock;
        for (int rank : { 5, 1, 7 }) {
            const auto it = std::find_if(pack.begin(), pack.end(), [rank](Card c) { return c.rank == rank; });
            stock.push_back(*it);
            pack.erase(it);
        }
        piles[0] = pack;
        auto ten = std::find_if(piles[0].begin(), piles[0].end(), [](Card c) { return c.rank == 10; });
        std::iter_swap(ten, piles[0].end() - 1);
        piles[0].back().faceUp = true;
        KT draw;
        check(draw.restore(stock, {}, homes, piles, 3, 0) && draw.hint().why == HintWhy::None,
              "draw three skips a buried ace");
    }

    KT table;
    check(cardcodec::matchesPack(klondikeOnTable(table), 1, 4),
          "klondike: the deal is exactly one pack");
    check(int(table.stock().size()) == 24, "klondike: twenty-four left in the stock");
    check(table.waste().empty() && table.score() == 0 && !table.won(),
          "klondike: with nothing turned and nothing scored");

    bool columnsRight = true;
    bool onlyTheLastFaceUp = true;
    for (int col = 0; col < KT::kColumns; ++col) {
        const std::vector<Card>& column = table.tableau()[std::size_t(col)];
        if (int(column.size()) != col + 1)
            columnsRight = false;
        for (int i = 0; i < int(column.size()); ++i) {
            if (column[std::size_t(i)].faceUp != (i == int(column.size()) - 1))
                onlyTheLastFaceUp = false;
        }
    }
    check(columnsRight, "klondike: columns of one to seven");
    check(onlyTheLastFaceUp, "klondike: with only the last card of each turned up");
}

// GHUB-0293 (solitaire-01). A foundation card dropped back on its own
// foundation scored kScoreToFoundation again, as often as you liked.
void klondikeFoundationCardCannotScoreTwice()
{
    std::array<std::vector<Card>, KT::kColumns> tableau;
    std::array<std::vector<Card>, KT::kFoundations> foundations;
    std::vector<Card> stock = makeDeck(1, 4);
    for (const int rank : { kAce, 2 }) {
        const auto it = std::find_if(stock.begin(), stock.end(), [rank](const Card& c) {
            return c.suit == Suit::Clubs && c.rank == rank;
        });
        Card c = *it;
        stock.erase(it);
        c.faceUp = true;
        foundations[0].push_back(c);
    }
    KT table;
    check(!KT().restore(stock, {}, foundations, tableau, 1, INT_MAX), "klondike refuses overflowing scores");
    tableau[0].push_back(stock.back());
    stock.pop_back();
    check(!KT().restore(stock, {}, foundations, tableau, 1, 0), "klondike refuses a hidden top");
    stock.push_back(tableau[0].back());
    tableau[0].clear();
    check(table.restore(stock, {}, foundations, tableau, 1, 0),
          "klondike: two clubs up on a foundation is a reachable position");
    const std::size_t depth = table.undoDepth();
    check(!table.lift(KT::PileKind::Foundation, 0, 1).empty(),
          "klondike: the foundation's top card lifts");
    check(!table.dropOnFoundation(0),
          "klondike: and dropping it back on its own foundation is refused");
    table.putBack();
    check(table.score() == 0 && table.undoDepth() == depth
              && table.foundations()[0].size() == 2,
          "klondike: so the score and the undo history are unchanged");
}

void klondikeStackingRules()
{
    KT table;
    const Card redQueen { .suit = Suit::Hearts, .rank = kQueen, .faceUp = true };
    const Card blackJack { .suit = Suit::Spades, .rank = kJack, .faceUp = true };
    const Card redJack { .suit = Suit::Diamonds, .rank = kJack, .faceUp = true };
    const Card king { .suit = Suit::Clubs, .rank = kKing, .faceUp = true };
    const Card ace { .suit = Suit::Clubs, .rank = kAce, .faceUp = true };

    // An empty column takes a King and nothing else. This is the rule people
    // most often get wrong, and it decides whether a deal is winnable.
    std::array<std::vector<Card>, KT::kColumns> tableau;
    std::array<std::vector<Card>, KT::kFoundations> foundations;
    std::vector<Card> stock = makeDeck(1, 4);
    auto lift = [&stock](Suit suit, int rank) {
        const auto it = std::find_if(stock.begin(), stock.end(), [&](const Card& c) {
            return c.suit == suit && c.rank == rank;
        });
        Card c = *it;
        stock.erase(it);
        c.faceUp = true;
        return c;
    };
    tableau[0] = { lift(Suit::Hearts, kQueen) };
    tableau[1] = { lift(Suit::Clubs, kKing) };
    // Column 2 stays empty.
    check(table.restore(stock, {}, foundations, tableau, 1, 0),
          "klondike: the hand-built position is one the rules could reach");

    check(table.canStackOnTableau(king, 2), "klondike: an empty column takes a King");
    check(!table.canStackOnTableau(blackJack, 2), "klondike: and nothing else, however useful");
    check(table.canStackOnTableau(blackJack, 0), "klondike: a black Jack goes on a red Queen");
    check(!table.canStackOnTableau(redJack, 0), "klondike: a red Jack does not");
    check(!table.canStackOnTableau(redQueen, 0), "klondike: nor does an equal rank");

    check(table.canPlaceOnFoundation(ace, 0), "klondike: a foundation starts on an Ace");
    check(!table.canPlaceOnFoundation(king, 0), "klondike: and on nothing else");
}

void savedGamesRefuseTheImpossible()
{
    section("Saved games");

    // Each of these is a position the RULES cannot produce, reaching a core
    // restore() directly rather than through a forged blob -- no byte offsets to
    // go stale, and the check says which invariant it is about.

    // 2048: a score the tiles on the board could never have earned. Bounded
    // below only, a save could claim a score near INT_MAX and the next merge
    // would overflow it.
    {
        std::array<int, Twenty48Board::kCells> cells {};
        cells[0] = 4;
        Twenty48Board board;
        check(board.restore(cells, 4, false), "2048: a four earns four");
        check(!board.restore(cells, 5, false), "2048: and never five");
        check(!board.restore(cells, 2000000000, false),
              "2048: a score no board could have earned is refused");
        check(!board.restore(cells, -1, false), "2048: nor a negative one");

        std::array<int, Twenty48Board::kCells> beyond {};
        beyond[0] = 1 << 18;
        check(!board.restore(beyond, 0, false),
              "2048: nor a tile past anything a four-by-four can reach");
    }

    // FreeCell: a foundation that is not an Ace upward in one suit. Nothing
    // validated these at all.
    {
        std::array<std::vector<Card>, FreeCellTable::kColumns> columns;
        std::array<std::vector<Card>, FreeCellTable::kCells> cells;
        std::array<std::vector<Card>, FreeCellTable::kFoundations> foundations;
        std::vector<Card> pack = makeDeck(1, 4);
        for (Card& c : pack)
            c.faceUp = true;

        // A King standing alone where an Ace belongs. The pack is still whole,
        // so the existing check passes it.
        const auto it = std::find_if(pack.begin(), pack.end(), [](const Card& c) {
            return c.suit == Suit::Spades && c.rank == kKing;
        });
        foundations[0] = { *it };
        pack.erase(it);
        for (std::size_t i = 0; i < pack.size(); ++i)
            columns[i % FreeCellTable::kColumns].push_back(pack[i]);

        FreeCellTable table;
        check(!table.restore(columns, cells, foundations, 0),
              "freecell: a foundation that does not start on an Ace is refused");
    }

    // Klondike and Spider: a face-down card sitting ABOVE a face-up one. Both
    // canLift() and movableRunLength() walk from the top assuming that cannot
    // happen -- canLift says so in as many words.
    {
        std::array<std::vector<Card>, KT::kColumns> tableau;
        std::array<std::vector<Card>, KT::kFoundations> foundations;
        std::vector<Card> pack = makeDeck(1, 4);
        for (std::size_t i = 0; i < pack.size(); ++i) {
            pack[i].faceUp = false;
            tableau[i % KT::kColumns].push_back(pack[i]);
        }
        for (std::vector<Card>& column : tableau)
            column.back().faceUp = true;
        KT good;
        check(good.restore({}, {}, foundations, tableau, 1, 0),
              "klondike: face-down columns each topped by one face-up card are reachable");

        tableau[0].front().faceUp = true;   // face up, with face-down cards on top of it
        KT bad;
        check(!bad.restore({}, {}, foundations, tableau, 1, 0),
              "klondike: a face-down card above a face-up one is refused");
    }
}

void klondikeRefusesMovesThatChangeNothing()
{
    // Three moves that change nothing and used to be accepted anyway. Each
    // scored, and two banked an undo snapshot as well -- so repeating one
    // inflated the stored top score and pushed real positions out of the
    // 200-deep history. Spider already refused the first of them.
    std::array<std::vector<Card>, KT::kColumns> tableau;
    std::array<std::vector<Card>, KT::kFoundations> foundations;
    std::vector<Card> pack = makeDeck(1, 4);
    auto take = [&pack](Suit suit, int rank) {
        const auto it = std::find_if(pack.begin(), pack.end(), [&](const Card& c) {
            return c.suit == suit && c.rank == rank;
        });
        Card c = *it;
        pack.erase(it);
        c.faceUp = true;
        return c;
    };

    // A black Jack on a red Queen: once the Jack is lifted, the column it came
    // from will legally take it back, which is what made the no-op reachable.
    tableau[0] = { take(Suit::Hearts, kQueen), take(Suit::Spades, kJack) };
    foundations[0] = { take(Suit::Clubs, kAce) };

    // The rest parked out of the way, with the stock and waste left EMPTY --
    // which is the state the third check is about. The whole pack has to come
    // back or restore() refuses the position.
    int col = 1;
    // Face down, since face-up cards in a column must form a legal run.
    for (Card& c : pack) {
        c.faceUp = false;
        tableau[std::size_t(col)].push_back(c);
        col = 1 + (col % (KT::kColumns - 1));
    }

    for (int i = 1; i < KT::kColumns; ++i)
        tableau[std::size_t(i)].back().faceUp = true;

    KT table;
    check(table.restore({}, {}, foundations, tableau, 1, 0),
          "klondike: the exhausted-stock position is one the rules could reach");
    const int scoreBefore = table.score();
    check(!table.canUndo(), "klondike: and nothing to undo yet");

    check(!table.lift(KT::PileKind::Tableau, 0, 1).empty(), "klondike: the Jack lifts off");
    check(!table.dropOnTableau(0),
          "klondike: and is refused a drop back onto the column it came from");
    table.putBack();
    check(table.score() == scoreBefore, "klondike: so putting it straight back scores nothing");
    check(!table.canUndo(), "klondike: and banks no undo state");

    check(!table.sendToFoundation(KT::PileKind::Foundation, 0),
          "klondike: an Ace on a foundation does not hop to the next empty one");
    check(table.score() == scoreBefore, "klondike: which would otherwise pay every time");

    check(table.stock().empty() && table.waste().empty(),
          "klondike: the position has nothing left to turn");
    table.dealFromStock();
    check(!table.canUndo(), "klondike: turning an empty stock banks no undo state");
    check(table.score() == scoreBefore, "klondike: and scores nothing");
}

// GHUB-0228: no round trip may pay. A card taken back down from a foundation
// scored a tableau move and then scored the foundation again on its return,
// and a run moved between two columns that both took it scored each way --
// so the score, and the stored best with it, could be raised without limit.
void klondikeScoreCannotBePumped()
{
    std::array<std::vector<Card>, KT::kColumns> tableau;
    std::array<std::vector<Card>, KT::kFoundations> foundations;
    std::vector<Card> pack = makeDeck(1, 4);
    auto take = [&pack](Suit suit, int rank) {
        const auto it = std::find_if(pack.begin(), pack.end(), [&](const Card& c) {
            return c.suit == suit && c.rank == rank;
        });
        Card c = *it;
        pack.erase(it);
        c.faceUp = true;
        return c;
    };

    // The two of clubs on its foundation fits the red three in column 0. The
    // red seven in column 1 fits the black eight in column 2 as well.
    foundations[0] = { take(Suit::Clubs, kAce), take(Suit::Clubs, 2) };
    tableau[0] = { take(Suit::Hearts, 3) };
    tableau[1] = { take(Suit::Spades, 8), take(Suit::Hearts, 7) };
    tableau[2] = { take(Suit::Clubs, 8) };
    // The waste's top card, a black six, fits the red seven.
    const std::vector<Card> waste = { take(Suit::Spades, 6) };
    int col = 3;
    // Face down, since face-up cards in a column must form a legal run.
    for (Card& c : pack) {
        c.faceUp = false;
        tableau[std::size_t(col)].push_back(c);
        col = 3 + ((col - 2) % (KT::kColumns - 3));
    }

    for (int i = 3; i < KT::kColumns; ++i)
        tableau[std::size_t(i)].back().faceUp = true;

    KT table;
    check(table.restore({}, waste, foundations, tableau, 1, 100),
          "klondike score: the test position is one the rules could reach");
    const int start = table.score();

    // Down from the foundation and straight back up.
    check(!table.lift(KT::PileKind::Foundation, 0, 1).empty() && table.dropOnTableau(0),
          "klondike score: the two of clubs comes down onto the red three");
    check(!table.lift(KT::PileKind::Tableau, 0, 1).empty() && table.dropOnFoundation(0),
          "klondike score: and goes back up");
    std::printf("      foundation round trip: %d -> %d\n", start, table.score());
    check(table.score() < start, "klondike score: a foundation round trip costs, never pays");

    // Between two columns that both take the seven, and back.
    const int beforeShuffle = table.score();
    check(!table.lift(KT::PileKind::Tableau, 1, 1).empty() && table.dropOnTableau(2),
          "klondike score: the red seven moves to the other black eight");
    check(!table.lift(KT::PileKind::Tableau, 2, 1).empty() && table.dropOnTableau(1),
          "klondike score: and back");
    check(table.score() == beforeShuffle, "klondike score: moving between columns scores nothing");

    // A real move still pays: the waste's six onto the seven.
    const int beforeWaste = table.score();
    check(!table.lift(KT::PileKind::Waste, 0, 0).empty() && table.dropOnTableau(1),
          "klondike score: the six comes off the waste onto the seven");
    check(table.score() == beforeWaste + KT::kScoreTableauMove,
          "klondike score: and a card off the waste still scores");
}

void klondikeFaceDownCardsAreOutOfReach()
{
    KT table;
    // The seventh column is six face down and one turned up.
    const int deep = KT::kColumns - 1;
    check(table.tableau()[std::size_t(deep)].size() == 7, "klondike: the last column is seven deep");
    check(!table.canLift(KT::PileKind::Tableau, deep, 0),
          "klondike: a face-down card cannot be picked up");
    check(table.canLift(KT::PileKind::Tableau, deep, 6),
          "klondike: the one turned up can");
    check(!table.canLift(KT::PileKind::Stock, 0, 0),
          "klondike: and the stock is turned, never dragged");
}

void klondikeTurningUncoversTheCardBelow()
{
    // Column 1 is one face down and one up; move the top card away and the one
    // under it must turn, and score for it. The first seeded deal whose top card
    // there has a column to land on gives a move that can be made for real
    // (GHUB-0341, tests-15).
    const int col = 1;
    int dest = -1;
    unsigned seed = 1;
    for (; seed <= 400 && dest < 0; ++seed) {
        pinDealSeed(seed);
        const KT probe;
        const Card top = probe.tableau()[std::size_t(col)].back();
        for (int c = 0; c < KT::kColumns && dest < 0; ++c)
            if (c != col && probe.canStackOnTableau(top, c))
                dest = c;
    }
    --seed;
    check(dest >= 0, "klondike: a seeded deal lets column 1's card move to another column");
    pinDealSeed(seed);
    KT table;
    unpinDealSeed();
    const int before = table.score();
    std::vector<Card> run = table.lift(KT::PileKind::Tableau, col, 1);
    check(run.size() == 1, "klondike: the turned-up card lifts on its own");
    check(!table.tableau()[std::size_t(col)].back().faceUp,
          "klondike: leaving a face-down card at the foot of the column");

    // An abandoned lift is not a move.
    table.putBack();
    check(table.score() == before, "klondike: an abandoned lift scores nothing");
    check(!table.canUndo(), "klondike: and banks no undo");

    // Landing it for real turns the card below up, and that is what scores.
    run = table.lift(KT::PileKind::Tableau, col, 1);
    check(run.size() == 1 && dest >= 0 && table.dropOnTableau(dest),
          "klondike: the card lands on the column it fits");
    check(table.tableau()[std::size_t(col)].size() == 1 && table.tableau()[std::size_t(col)].back().faceUp,
          "klondike: and the card it was covering turns face up");
    check(table.score() == before + KT::kScoreTurnUp,
          "klondike: turning it up is worth exactly the turn-up bonus");
}

void klondikeUndoDoesNotLoseACard()
{
    // The defect measured in FreeCell as GHUB-0126 had the identical shape
    // here: the drag lifted the run off its pile and the snapshot was taken at
    // DROP time, of a table the cards had already left.
    KT table;
    const std::vector<Card> before = klondikeOnTable(table);

    table.dealFromStock();
    check(cardcodec::matchesPack(klondikeOnTable(table), 1, 4),
          "klondike: turning a card keeps the pack whole");
    check(table.canUndo(), "klondike: and banks an undo");
    table.undo();
    check(klondikeOnTable(table) == before, "klondike: which puts the table back exactly");

    // A lift, then an undo without ever dropping: the cards must still be
    // accounted for at every point.
    std::vector<Card> run = table.lift(KT::PileKind::Tableau, 0, 0);
    check(run.size() == 1, "klondike: the first column's single card lifts");
    check(cardcodec::matchesPack(klondikeOnTable(table), 1, 4),
          "klondike: the pack is whole even with a run in the air");
    table.putBack();
    check(klondikeOnTable(table) == before, "klondike: and putting it back changes nothing");
    check(!table.canUndo(), "klondike: with no undo banked for a move nobody made");
}

void klondikePlaysOutWithoutLosingACard()
{
    // Random legal play, holding the pack to account after every move -- and
    // after an UNDO, which is where the lost card lived.
    std::mt19937 rng(20260825);
    bool packAlwaysWhole = true;
    bool undoAlwaysExact = true;
    int moves = 0;
    int undos = 0;
    int home = 0;

    for (int game = 0; game < 60; ++game) {
        KT table;
        for (int move = 0; move < 400; ++move) {
            const int roll = int(rng() % 10);

            if (roll < 2) {
                // Undo, and the pack must survive it.
                if (!table.canUndo())
                    continue;
                table.undo();
                ++undos;
                if (!cardcodec::matchesPack(klondikeOnTable(table), 1, 4))
                    undoAlwaysExact = false;
                continue;
            }
            if (roll < 4) {
                table.dealFromStock();
                ++moves;
            } else if (roll < 6) {
                if (table.autoFinishStep())
                    ++moves;
            } else {
                const int from = int(rng() % KT::kColumns);
                const std::vector<Card>& column = table.tableau()[std::size_t(from)];
                if (column.empty())
                    continue;
                const int index = int(rng() % column.size());
                if (!table.canLift(KT::PileKind::Tableau, from, index))
                    continue;
                std::vector<Card> run = table.lift(KT::PileKind::Tableau, from, index);
                if (run.empty())
                    continue;
                const int to = int(rng() % KT::kColumns);
                if (!table.dropOnTableau(to))
                    table.putBack();
                else
                    ++moves;
            }

            if (!cardcodec::matchesPack(klondikeOnTable(table), 1, 4))
                packAlwaysWhole = false;
        }
        for (const std::vector<Card>& f : table.foundations())
            home += int(f.size());
    }

    std::printf("      klondike: 60 games, %d moves, %d undos, %d cards sent home\n", moves,
                undos, home);
    check(moves > 0 && undos > 0 && home > 0, "klondike: the random games actually played");
    check(packAlwaysWhole, "klondike: the whole pack is accounted for after every move");
    check(undoAlwaysExact, "klondike: and after every undo, which is where a card used to vanish");
}


// ---------------------------------------------------------------------------
// Spider
//
// The last of the six games GHUB-0066 named. Six mentions in this file before
// it, all of them about the widget.
// ---------------------------------------------------------------------------

namespace {

using ST = SpiderTable;

std::vector<Card> spiderOnTable(const ST& table)
{
    std::vector<Card> all;
    cardcodec::gather(all, table.columns());
    cardcodec::gather(all, table.stock());
    cardcodec::gather(all, table.held());
    return all;
}

} // namespace

void spiderDealsTwoPacks()
{
    section("Spider");
    {
        auto pack = makeDeck(2, 4);
        pack.erase(pack.begin() + 1, pack.begin() + 14);
        for (Card& card : pack)
            card.faceUp = true;
        std::array<std::vector<Card>, ST::kColumns> piles;
        piles[0] = pack;
        check(!ST().restore(piles, {}, 4, 1, 0), "spider requires a complete missing suit");
    }

    for (int suits : { 1, 2, 4 }) {
        ST table;
        table.deal(suits);
        check(table.suits() == suits, "spider: the suit count is taken");

        int dealt = 0;
        bool columnsRight = true;
        bool onlyTheLastFaceUp = true;
        for (int col = 0; col < ST::kColumns; ++col) {
            const std::vector<Card>& column = table.columns()[std::size_t(col)];
            dealt += int(column.size());
            if (int(column.size()) != (col < 4 ? 6 : 5))
                columnsRight = false;
            for (int i = 0; i < int(column.size()); ++i) {
                if (column[std::size_t(i)].faceUp != (i == int(column.size()) - 1))
                    onlyTheLastFaceUp = false;
            }
        }
        check(dealt == 54, "spider: fifty-four cards go out");
        check(columnsRight, "spider: six to the first four columns and five to the rest");
        check(onlyTheLastFaceUp, "spider: with only the last of each turned up");
        check(int(table.stock().size()) == ST::kPackCards - 54,
              "spider: and fifty in the stock, which is five more rows");
        check(cardcodec::matchesPack(spiderOnTable(table), 2, suits),
              "spider: between them exactly two packs");
    }
}

void spiderStacksByRankButMovesBySuit()
{
    // The rule that IS Spider: any card may land on the rank above it, but only
    // a same-suit run may be picked up as a unit. Confusing the two makes the
    // four-suit game trivial.
    ST table;
    std::vector<Card> deck = makeDeck(2, 4);
    auto lift = [&deck](Suit suit, int rank) {
        const auto it = std::find_if(deck.begin(), deck.end(), [&](const Card& c) {
            return c.suit == suit && c.rank == rank;
        });
        Card c = *it;
        deck.erase(it);
        c.faceUp = true;
        return c;
    };

    std::array<std::vector<Card>, ST::kColumns> columns;
    // A same-suit run of three, with a different suit sitting above it.
    columns[0] = { lift(Suit::Hearts, 10), lift(Suit::Spades, 9), lift(Suit::Spades, 8),
                   lift(Suit::Spades, 7) };
    columns[1] = { lift(Suit::Diamonds, 8) };
    // Column 2 stays empty.
    int at = 3;
    for (const Card& c : deck)
        columns[std::size_t(at++ % (ST::kColumns - 3)) + 3].push_back(c);
    for (int i = 3; i < ST::kColumns; ++i)
        columns[std::size_t(i)].back().faceUp = true;
    check(table.restore(columns, {}, 4, 0, 0),
          "spider: the hand-built position is one the rules could reach");

    check(table.movableRunLength(0) == 3, "spider: three spades in order move together");
    check(!table.canLift(0, 0), "spider: the heart above them does not come with them");
    check(table.canLift(0, 1), "spider: but the run itself may be taken hold of");

    const Card spadeSeven { .suit = Suit::Spades, .rank = 7, .faceUp = true };
    check(table.canDrop(spadeSeven, 1),
          "spider: a seven lands on ANY eight -- Spider stacks by rank alone");
    check(table.canDrop(spadeSeven, 2), "spider: and any card may start an empty column");
    const Card spadeNine { .suit = Suit::Spades, .rank = 9, .faceUp = true };
    check(!table.canDrop(spadeNine, 1), "spider: but a nine does not go on an eight");
}

void spiderHarvestsAFullRun()
{
    // Thirteen of a suit in order come off the table, and only then.
    ST table;
    std::vector<Card> deck = makeDeck(2, 4);
    auto lift = [&deck](Suit suit, int rank) {
        const auto it = std::find_if(deck.begin(), deck.end(), [&](const Card& c) {
            return c.suit == suit && c.rank == rank;
        });
        Card c = *it;
        deck.erase(it);
        c.faceUp = true;
        return c;
    };

    std::array<std::vector<Card>, ST::kColumns> columns;
    // King down to two in column 0, the Ace waiting on column 1.
    for (int rank = kKing; rank >= 2; --rank)
        columns[0].push_back(lift(Suit::Clubs, rank));
    columns[1].push_back(lift(Suit::Clubs, kAce));
    int at = 2;
    for (const Card& c : deck)
        columns[std::size_t(at++ % (ST::kColumns - 2)) + 2].push_back(c);
    for (int i = 2; i < ST::kColumns; ++i)
        columns[std::size_t(i)].back().faceUp = true;
    check(table.restore(columns, {}, 4, 0, 0),
          "spider: the hand-built position is one the rules could reach");
    check(table.completed() == 0, "spider: twelve of a suit is not a run");
    check(table.columns()[0].size() == 12, "spider: and stays on the table");

    std::vector<Card> run = table.lift(1, 0);
    check(run.size() == 1, "spider: the Ace lifts");
    check(table.dropOn(0) == ST::Drop::Completed,
          "spider: and landing it finishes the run, which comes off the table");
    check(table.completed() == 1, "spider: counted");
    check(table.columns()[0].empty(), "spider: leaving the column empty");
    check(int(spiderOnTable(table).size()) == ST::kPackCards - ST::kRunLength,
          "spider: thirteen cards fewer on the table, and gone for good");
}

void spiderRowNeedsEveryColumnOccupied()
{
    ST table;
    check(table.canDealRow(), "spider: a fresh deal can take a new row");

    // Empty one column and the deal must refuse: a row dealt over an empty
    // column buries it beyond recovery.
    // Its cards go face up onto column 1, so the stock stays whole rows.
    std::array<std::vector<Card>, ST::kColumns> columns = table.columns();
    std::vector<Card> stock = table.stock();
    for (Card c : columns[0]) {
        c.faceUp = true;
        columns[1].push_back(c);
    }
    columns[0].clear();
    check(!ST().restore(columns, stock, table.suits(), 0, INT_MAX), "spider refuses overflowing moves");
    columns[2].back().faceUp = false;
    check(!ST().restore(columns, stock, table.suits(), 0, 0), "spider refuses a hidden top");
    columns[2].back().faceUp = true;
    check(table.restore(columns, stock, table.suits(), 0, 0),
          "spider: a position with an empty column is legal");
    check(!table.canDealRow(), "spider: but no row may be dealt over it");
    check(!table.dealRow(), "spider: and asking anyway does nothing");
    check(!table.canUndo(), "spider: and banks no undo for the row it did not deal");
}

// GHUB-0294 (solitaire-02). A row dealt while a run was held went under it,
// and the held cards were in no pile when the deal's undo snapshot was taken.
void spiderNoRowWhileARunIsHeld()
{
    ST table;
    check(!table.lift(0, int(table.columns()[0].size()) - 1).empty(),
          "spider: a fresh deal's top card lifts");
    check(!table.canDealRow() && !table.dealRow(),
          "spider: and no row may be dealt while it is held");
    table.putBack();
    check(table.canDealRow(), "spider: once it is put back the row may be dealt");
}

void spiderDealtRowSaysWhichRunsItFinished()
{
    // A row can finish a run on its own, and the view has to know WHICH column
    // it came off to show it leaving (GHUB-0065). Built rather than searched
    // for: King down to Two of clubs in column 0, and the Ace of clubs the
    // card the row deals onto it.
    ST table;
    std::vector<Card> deck = makeDeck(2, 4);
    auto lift = [&deck](Suit suit, int rank) {
        const auto it = std::find_if(deck.begin(), deck.end(), [&](const Card& c) {
            return c.suit == suit && c.rank == rank;
        });
        Card c = *it;
        deck.erase(it);
        c.faceUp = true;
        return c;
    };

    std::array<std::vector<Card>, ST::kColumns> columns;
    for (int rank = kKing; rank >= 2; --rank)
        columns[0].push_back(lift(Suit::Clubs, rank));
    // The row deals off the back of the stock, column 0 first.
    const Card ace = lift(Suit::Clubs, kAce);
    std::vector<Card> stock(deck.end() - (ST::kColumns - 1), deck.end());
    deck.erase(deck.end() - (ST::kColumns - 1), deck.end());
    stock.push_back(ace);
    int at = 0;
    for (const Card& c : deck)
        columns[std::size_t(at++ % (ST::kColumns - 1)) + 1].push_back(c);
    for (int i = 1; i < ST::kColumns; ++i)
        columns[std::size_t(i)].back().faceUp = true;
    check(table.restore(columns, stock, 4, 0, 0),
          "spider: the hand-built row position is one the rules could reach");

    std::vector<int> harvested;
    check(table.dealRow(&harvested), "spider: the row deals");
    check(harvested == std::vector<int> { 0 },
          "spider: and says the run it finished came off column 0, and only that one");
    check(table.completed() == 1 && table.columns()[0].empty(),
          "spider: which it did take off the table");

    harvested = { 7 };
    check(!table.dealRow(&harvested) && harvested.empty(),
          "spider: a row that cannot deal reports nothing finished");
}

void spiderPlaysOutWithoutLosingACard()
{
    // Random legal play. The pack shrinks by exactly thirteen every time a run
    // is completed, and by nothing else -- which is the invariant a
    // finished-run game has instead of "the whole pack comes back".
    std::mt19937 rng(20260825);
    bool packAlwaysRight = true;
    bool undoAlwaysRight = true;
    int moves = 0;
    int undos = 0;
    int runs = 0;

    for (int game = 0; game < 60; ++game) {
        ST table;
        table.deal(1);   // one suit, so runs actually complete
        for (int move = 0; move < 500; ++move) {
            const int roll = int(rng() % 10);
            if (roll < 2) {
                if (!table.canUndo())
                    continue;
                table.undo();
                ++undos;
                if (int(spiderOnTable(table).size())
                    != ST::kPackCards - ST::kRunLength * table.completed())
                    undoAlwaysRight = false;
                continue;
            }
            if (roll < 4) {
                if (table.dealRow())
                    ++moves;
            } else {
                const int from = int(rng() % ST::kColumns);
                const std::vector<Card>& column = table.columns()[std::size_t(from)];
                if (column.empty())
                    continue;
                const int index = int(rng() % column.size());
                if (!table.canLift(from, index))
                    continue;
                std::vector<Card> run = table.lift(from, index);
                if (run.empty())
                    continue;
                const ST::Drop result = table.dropOn(int(rng() % ST::kColumns));
                if (result == ST::Drop::Refused)
                    table.putBack();
                else
                    ++moves;
                if (result == ST::Drop::Completed)
                    ++runs;
            }

            const std::vector<Card> present = spiderOnTable(table);
            if (int(present.size()) != ST::kPackCards - ST::kRunLength * table.completed())
                packAlwaysRight = false;
            if (!cardcodec::fitsPack(present, 2, table.suits()))
                packAlwaysRight = false;
        }
    }

    std::printf("      spider: 60 games, %d moves, %d undos, %d runs completed\n", moves, undos,
                runs);
    check(moves > 0 && undos > 0, "spider: the random games actually played");
    // The run count is REPORTED, not asserted. Spider is hard enough that
    // random play finishes no runs at all -- measured, 0 in 60 games -- so a
    // threshold here would be a check that only ever passed by luck. The
    // harvest is proved against a built position in spiderHarvestsAFullRun
    // instead, which is where a rule that rare belongs.
    check(packAlwaysRight,
          "spider: the table always holds two packs less thirteen for every run completed");
    check(undoAlwaysRight, "spider: and that survives an undo");
}

// ---------------------------------------------------------------------------
// Canasta
// ---------------------------------------------------------------------------

namespace ca = canasta;

Card cd(Suit s, int rank) { return Card { s, rank, false, 0 }; }
Card joker(bool red) { return Card { red ? Suit::Hearts : Suit::Spades, kJoker, false, 0 }; }

// Builds a stock that deals exactly `hands` to the four seats. Cards come off
// the back, so the deal order is reversed onto the tail; `up` becomes the first
// card of the discard pile and `below` is what is left to draw.
std::vector<Card> canastaStock(const std::array<std::vector<Card>, 4>& hands, int dealer,
                              const std::vector<Card>& below, const Card& up)
{
    const int first = (dealer + 1) % ca::kSeats;
    std::vector<Card> order;
    for (std::size_t i = 0; i < hands[std::size_t(first)].size(); ++i)
        for (int s = 0; s < ca::kSeats; ++s)
            order.push_back(hands[std::size_t((first + s) % ca::kSeats)][i]);

    std::vector<Card> stock = below;
    stock.push_back(up);
    stock.insert(stock.end(), order.rbegin(), order.rend());
    return stock;
}

// Eleven cards of no interest, for the seats a check is not about.
std::vector<Card> filler(int rank)
{
    std::vector<Card> v;
    for (int i = 0; i < 11; ++i)
        v.push_back(cd(i % 2 == 0 ? Suit::Clubs : Suit::Spades, rank));
    return v;
}

// GHUB-0283 (solitaire-05). The stock is dealt ten at a time, one card to
// each column, so it only ever holds whole rows. A stock of 47 reads as four
// rows on screen while a fifth, short one is still there to deal.
void spiderRefusesAStockThatIsNotWholeRows()
{
    ST table;
    std::array<std::vector<Card>, ST::kColumns> columns = table.columns();
    std::vector<Card> stock = table.stock();
    check(ST().restore(columns, stock, table.suits(), 0, 0),
          "spider restore: a fresh deal is taken back");
    for (int i = 0; i < 3; ++i) {
        Card c = stock.back();
        stock.pop_back();
        c.faceUp = true;
        columns[0].push_back(c);
    }
    check(!ST().restore(columns, stock, table.suits(), 0, 0),
          "spider restore: a stock that is not whole rows of ten is refused");
}

// GHUB-0438 helpers: one card out of `deck`, face up.
Card takeCard(std::vector<Card>& deck, Suit suit, int rank, bool faceUp = true)
{
    const auto it = std::find_if(deck.begin(), deck.end(),
                                 [&](const Card& c) { return c.suit == suit && c.rank == rank; });
    Card c = *it;
    deck.erase(it);
    c.faceUp = faceUp;
    return c;
}


// GHUB-0439: a solver's win is played out on the real table, move by move,
// so a wrong "winnable" fails here rather than in front of the player.
bool klondikeReplayWins(KT table, const std::vector<klondikesolver::Move>& path)
{
    using Kind = klondikesolver::Move::Kind;
    for (const klondikesolver::Move& m : path) {
        if (m.kind == Kind::StockToFoundation || m.kind == Kind::StockToTableau) {
            for (int turns = 0; table.waste().empty() || !(table.waste().back() == m.card); ++turns) {
                if (turns > 3 * KT::kPackSize)
                    return false;
                table.dealFromStock();
            }
            const bool ok = m.kind == Kind::StockToFoundation
                ? table.sendToFoundation(KT::PileKind::Waste, 0)
                : !table.lift(KT::PileKind::Waste, 0, int(table.waste().size()) - 1).empty()
                    && table.dropOnTableau(m.to);
            if (!ok)
                return false;
        } else if (m.kind == Kind::TableauToFoundation) {
            const std::vector<Card>& col = table.tableau()[std::size_t(m.from)];
            if (col.empty() || !(col.back() == m.card) || !table.sendToFoundation(KT::PileKind::Tableau, m.from))
                return false;
        } else if (table.lift(KT::PileKind::Tableau, m.from, m.index).empty() || !table.dropOnTableau(m.to)) {
            return false;
        }
    }
    return table.won();
}

bool freecellReplayWins(FC table, const std::vector<freecellsolver::Move>& path)
{
    using Kind = freecellsolver::Move::Kind;
    const auto cellOf = [&table](const Card& card) {
        for (int k = 0; k < FC::kCells; ++k)
            if (!table.cells()[std::size_t(k)].empty() && table.cells()[std::size_t(k)].back() == card)
                return k;
        return -1;
    };
    for (const freecellsolver::Move& m : path) {
        bool ok = false;
        switch (m.kind) {
        case Kind::ColumnToHome: ok = table.sendToFoundation(FC::PileKind::Column, m.from); break;
        case Kind::CellToHome: ok = cellOf(m.card) >= 0 && table.sendToFoundation(FC::PileKind::Cell, cellOf(m.card)); break;
        case Kind::ColumnToColumn: {
            const std::vector<Card> run = table.lift(FC::PileKind::Column, m.from, m.index);
            ok = !run.empty() && run.front() == m.card && table.dropOnColumn(run, m.to);
            break;
        }
        case Kind::CellToColumn: {
            const int k = cellOf(m.card);
            const std::vector<Card> run = k < 0 ? std::vector<Card> {} : table.lift(FC::PileKind::Cell, k, 0);
            ok = !run.empty() && table.dropOnColumn(run, m.to);
            break;
        }
        case Kind::ColumnToCell: {
            int k = 0;
            while (k < FC::kCells && !table.cells()[std::size_t(k)].empty())
                ++k;
            const std::vector<Card> run =
                table.lift(FC::PileKind::Column, m.from, int(table.columns()[std::size_t(m.from)].size()) - 1);
            ok = k < FC::kCells && !run.empty() && table.dropOnCell(run, k);
            break;
        }
        }
        if (!ok)
            return false;
    }
    return table.won();
}

// GHUB-0439: the solvers find wins on real deals that replay to a win, and
// find none where no move is left.
void solversFindRealWins()
{
    section("Winnable deals");
    for (int draw : { 1, 3 }) {
        int winnable = 0;
        int replayed = 0;
        long most = 0;
        long slowestUs = 0;
        for (unsigned seed = 1; seed <= 40; ++seed) {
            const SeedPin pin(seed);
            KT table;
            table.setDrawCount(draw);
            table.deal();
            const auto t0 = std::chrono::steady_clock::now();
            const klondikesolver::Result r = klondikesolver::solve(table, klondikesolver::kDealBudget);
            slowestUs = std::max<long>(slowestUs, long(std::chrono::duration_cast<std::chrono::microseconds>(
                                                       std::chrono::steady_clock::now() - t0).count()));
            if (r.verdict != klondikesolver::Verdict::Winnable)
                continue;
            ++winnable;
            most = std::max(most, r.nodes);
            replayed += klondikeReplayWins(table, r.path) ? 1 : 0;
        }
        std::printf("      klondike draw %d: %d of 40 deals proved winnable, most nodes %ld, slowest %ld us\n", draw,
                    winnable, most, slowestUs);
        check(winnable > 0 && replayed == winnable,
              draw == 1 ? "klondike solver: every draw-1 win it finds plays out to a win on the table"
                        : "klondike solver: every draw-3 win it finds plays out to a win on the table");
    }
    {
        int winnable = 0;
        int replayed = 0;
        long most = 0;
        long slowestUs = 0;
        for (unsigned seed = 1; seed <= 40; ++seed) {
            const SeedPin pin(seed);
            FC table;
            const auto t0 = std::chrono::steady_clock::now();
            const freecellsolver::Result r = freecellsolver::solve(table, freecellsolver::kDealBudget);
            slowestUs = std::max<long>(slowestUs, long(std::chrono::duration_cast<std::chrono::microseconds>(
                                                       std::chrono::steady_clock::now() - t0).count()));
            if (r.verdict != freecellsolver::Verdict::Winnable)
                continue;
            ++winnable;
            most = std::max(most, r.nodes);
            replayed += freecellReplayWins(table, r.path) ? 1 : 0;
        }
        std::printf("      freecell: %d of 40 deals proved winnable, most nodes %ld, slowest %ld us\n", winnable,
                    most, slowestUs);
        check(winnable > 0 && replayed == winnable, "freecell solver: every win it finds plays out to a win on the table");
    }

    // What the option deals is a deal the search proved, and the proof plays.
    int proved = 0;
    for (unsigned seed = 1; seed <= 10; ++seed) {
        const SeedPin pin(seed);
        KT k;
        FC f;
        if (klondikesolver::dealWinnable(k)
            && klondikeReplayWins(k, klondikesolver::solve(k, klondikesolver::kDealBudget).path))
            ++proved;
        if (freecellsolver::dealWinnable(f)
            && freecellReplayWins(f, freecellsolver::solve(f, freecellsolver::kDealBudget).path))
            ++proved;
    }
    std::printf("      winnable deals only: %d of 20 deals dealt proved and played out\n", proved);
    check(proved == 20, "winnable deals only: every deal it gives is one the search wins on the table");

    // No move at all: the aces lie under kings and twos nothing takes.
    {
        std::vector<Card> deck = makeDeck(1, 4);
        std::array<std::vector<Card>, KT::kColumns> tableau;
        const std::array<Suit, 4> aceSuits { Suit::Spades, Suit::Hearts, Suit::Diamonds, Suit::Clubs };
        const std::array<Suit, 4> kingSuits { Suit::Diamonds, Suit::Clubs, Suit::Spades, Suit::Hearts };
        for (int i = 0; i < 4; ++i)
            tableau[std::size_t(i)] = { takeCard(deck, aceSuits[std::size_t(i)], kAce, false),
                                        takeCard(deck, kingSuits[std::size_t(i)], kKing) };
        const std::array<Suit, 3> twoSuits { Suit::Clubs, Suit::Diamonds, Suit::Hearts };
        std::array<Card, 3> twos {};
        for (int i = 0; i < 3; ++i)
            twos[std::size_t(i)] = takeCard(deck, twoSuits[std::size_t(i)], 2);
        for (std::size_t i = 0; i < deck.size(); ++i) {
            Card c = deck[i];
            c.faceUp = false;
            tableau[4 + i % 3].push_back(c);
        }
        for (int i = 0; i < 3; ++i)
            tableau[std::size_t(4 + i)].push_back(twos[std::size_t(i)]);
        KT stuck;
        check(stuck.restore({}, {}, {}, tableau, 1, 0), "klondike solver: the stuck position restores");
        check(klondikesolver::solve(stuck, 1000).verdict == klondikesolver::Verdict::NoneFound,
              "klondike solver: a deal with no move at all is not called winnable");
    }
    {
        std::vector<Card> deck = makeDeck(1, 4);
        std::array<std::vector<Card>, FC::kCells> cells;
        const std::array<Suit, 4> suits { Suit::Spades, Suit::Hearts, Suit::Diamonds, Suit::Clubs };
        for (int k = 0; k < FC::kCells; ++k)
            cells[std::size_t(k)] = { takeCard(deck, suits[std::size_t(k)], kKing) };
        // Every column topped by a black card, so none takes another's top.
        std::array<Card, FC::kColumns> tops {};
        const std::array<int, 4> ranks { kQueen, kJack, 10, 9 };
        for (int i = 0; i < FC::kColumns; ++i)
            tops[std::size_t(i)] = takeCard(deck, i % 2 == 0 ? Suit::Spades : Suit::Clubs, ranks[std::size_t(i / 2)]);
        std::array<std::vector<Card>, FC::kColumns> columns;
        for (std::size_t i = 0; i < deck.size(); ++i)
            columns[i % FC::kColumns].push_back(deck[i]);
        for (int i = 0; i < FC::kColumns; ++i)
            columns[std::size_t(i)].push_back(tops[std::size_t(i)]);
        FC stuck;
        check(stuck.restore(columns, cells, {}, 0), "freecell solver: the stuck position restores");
        check(freecellsolver::solve(stuck, 1000).verdict == freecellsolver::Verdict::NoneFound,
              "freecell solver: a deal with no move at all is not called winnable");
    }
}

// GHUB-0438: every hint, on many deals, names a move the table then takes.
// Followed hint after hint until none is left, so the later, rarer rules
// (the stock, an emptied column, a free cell) are reached too.
void solitaireHintsAreLegalMoves()
{
    int illegal = 0;
    int followed = 0;
    int klondikeWins = 0;
    int freecellWins = 0;
    std::array<int, 4> atCap {};
    for (unsigned seed = 1; seed <= 60; ++seed) {
        const SeedPin pin(seed);
        KT k;
        for (int step = 0; step < 600 && !k.won(); ++step) {
            const KT::Hint h = k.hint();
            if (h.why == HintWhy::None)
                break;
            ++followed;
            if (h.why == HintWhy::DrawStock || h.why == HintWhy::RecycleWaste) {
                k.dealFromStock();
                continue;
            }
            k.lift(h.fromKind, h.fromPile, h.fromIndex);
            const bool ok = h.toKind == KT::PileKind::Foundation ? k.dropOnFoundation(h.toPile)
                                                                : k.dropOnTableau(h.toPile);
            if (!ok) {
                ++illegal;
                k.putBack();
                break;
            }
        }
        klondikeWins += k.won() ? 1 : 0;
        atCap[0] += !k.won() && k.hint().why != HintWhy::None ? 1 : 0;

        FC f;
        for (int step = 0; step < 400 && !f.won(); ++step) {
            const FC::Hint h = f.hint();
            if (h.why == HintWhy::None)
                break;
            ++followed;
            const std::vector<Card> run = f.lift(h.fromKind, h.fromPile, h.fromIndex);
            bool ok = !run.empty();
            if (ok && h.toKind == FC::PileKind::Foundation)
                ok = f.dropOnFoundation(run, h.toPile);
            else if (ok && h.toKind == FC::PileKind::Cell)
                ok = f.dropOnCell(run, h.toPile);
            else if (ok)
                ok = f.dropOnColumn(run, h.toPile);
            if (!ok) {
                ++illegal;
                break;
            }
        }
        freecellWins += f.won() ? 1 : 0;
        atCap[1] += !f.won() && f.hint().why != HintWhy::None ? 1 : 0;

        ST s;
        for (int step = 0; step < 1000 && !s.won(); ++step) {
            const ST::Hint h = s.hint();
            if (h.why == HintWhy::None)
                break;
            ++followed;
            if (h.why == HintWhy::DealRow) {
                illegal += s.dealRow() ? 0 : 1;
                continue;
            }
            s.lift(h.fromColumn, h.fromIndex);
            if (s.dropOn(h.toColumn) == ST::Drop::Refused) {
                ++illegal;
                s.putBack();
                break;
            }
        }
        atCap[2] += !s.won() && s.hint().why != HintWhy::None ? 1 : 0;

        PT p;
        for (int step = 0; step < 200 && !p.cleared(); ++step) {
            const PT::Hint h = p.hint();
            if (h.why == HintWhy::None)
                break;
            ++followed;
            bool ok = false;
            if (h.why == HintWhy::KingAlone)
                ok = p.takeKing(h.first, h.firstIndex);
            else if (h.why == HintWhy::PairsTo13)
                ok = p.takePair(h.first, h.firstIndex, h.second, h.secondIndex);
            else
                ok = p.drawFromStock();
            if (!ok) {
                ++illegal;
                break;
            }
        }
        atCap[3] += !p.cleared() && p.hint().why != HintWhy::None ? 1 : 0;
    }
    std::printf("      hints still offering a move at the step cap: Klondike %d, FreeCell %d, Spider %d, Pyramid %d\n",
                atCap[0], atCap[1], atCap[2], atCap[3]);
    std::printf("      hints followed: %d moves over 60 deals of each; Klondike won %d, FreeCell won %d\n", followed,
                klondikeWins, freecellWins);
    check(illegal == 0, "solitaire hints: every hint on 60 deals of each game is a move the table takes");
    check(atCap == std::array<int, 4> {}, "solitaire hints: followed one after another, they never go round in a circle");
}

// GHUB-0438: Klondike's hint names the move and why, and the move is legal.
void klondikeHintSaysWhy()
{
    {
        KT table;
        std::vector<Card> stock = makeDeck(1, 4);
        std::array<std::vector<Card>, KT::kColumns> tableau;
        tableau[0] = { takeCard(stock, Suit::Spades, kKing, false), takeCard(stock, Suit::Hearts, 7) };
        tableau[1] = { takeCard(stock, Suit::Clubs, 8) };
        for (Card& c : stock)
            c.faceUp = false;
        check(table.restore(stock, {}, {}, tableau, 1, 0), "klondike hint: the hand-built position restores");
        const KT::Hint h = table.hint();
        check(h.why == HintWhy::TurnsOver && h.fromKind == KT::PileKind::Tableau && h.fromPile == 0
                  && h.fromIndex == 1 && h.toPile == 1 && h.card.rank == 7 && h.onto.rank == 8,
              "klondike hint: a run that turns over a hidden card comes first, and names both cards");
        table.lift(h.fromKind, h.fromPile, h.fromIndex);
        check(table.dropOnTableau(h.toPile) && table.tableau()[0].back().faceUp,
              "klondike hint: and the move it names is one the table takes");
    }
    {
        KT table;
        std::vector<Card> stock = makeDeck(1, 4);
        std::array<std::vector<Card>, KT::kFoundations> foundations;
        for (int r = kAce; r <= 5; ++r)
            foundations[0].push_back(takeCard(stock, Suit::Hearts, r));
        std::array<std::vector<Card>, KT::kColumns> tableau;
        tableau[0] = { takeCard(stock, Suit::Hearts, 6), takeCard(stock, Suit::Spades, 5) };
        tableau[1] = { takeCard(stock, Suit::Diamonds, 6) };
        for (Card& c : stock)
            c.faceUp = false;
        check(table.restore(stock, {}, foundations, tableau, 1, 0), "klondike hint: the second position restores");
        const KT::Hint h = table.hint();
        check(h.why == HintWhy::FreesBuried && h.fromIndex == 1 && h.toPile == 1 && h.freed.rank == 6
                  && h.freed.suit == Suit::Hearts,
              "klondike hint: moving the 5 frees the buried 6 of hearts to go home");
    }
    {
        KT table;
        std::vector<Card> stock = makeDeck(1, 4);
        for (Card& c : stock)
            c.faceUp = false;
        check(table.restore(stock, {}, {}, {}, 1, 0), "klondike hint: a table with every card in the stock restores");
        check(table.hint().why == HintWhy::DrawStock, "klondike hint: with nothing on the table, turn the stock");
    }
}

// GHUB-0438: FreeCell's hint digs out the card a home pile needs next.
void freecellHintSaysWhy()
{
    std::vector<Card> deck = makeDeck(1, 4);
    std::array<std::vector<Card>, FC::kFoundations> foundations;
    for (int r = kAce; r <= kKing; ++r) {
        foundations[0].push_back(takeCard(deck, Suit::Diamonds, r));
        foundations[1].push_back(takeCard(deck, Suit::Clubs, r));
    }
    for (int r = kAce; r <= 7; ++r)
        foundations[2].push_back(takeCard(deck, Suit::Hearts, r));
    std::array<std::vector<Card>, FC::kColumns> columns;
    columns[0] = { takeCard(deck, Suit::Spades, kAce), takeCard(deck, Suit::Hearts, 9) };
    columns[1] = { takeCard(deck, Suit::Spades, 10) };
    columns[2] = { takeCard(deck, Suit::Hearts, 8), takeCard(deck, Suit::Spades, kQueen),
                   takeCard(deck, Suit::Spades, kKing) };
    columns[3] = { takeCard(deck, Suit::Hearts, 10), takeCard(deck, Suit::Hearts, kJack),
                   takeCard(deck, Suit::Hearts, kQueen), takeCard(deck, Suit::Hearts, kKing) };
    columns[4] = { takeCard(deck, Suit::Spades, 2), takeCard(deck, Suit::Spades, 3), takeCard(deck, Suit::Spades, 4),
                   takeCard(deck, Suit::Spades, 5) };
    columns[5] = { takeCard(deck, Suit::Spades, 6), takeCard(deck, Suit::Spades, 7), takeCard(deck, Suit::Spades, 8) };
    columns[6] = { takeCard(deck, Suit::Spades, 9), takeCard(deck, Suit::Spades, kJack) };
    FC table;
    check(deck.empty() && table.restore(columns, {}, foundations, 0), "freecell hint: the hand-built position restores");
    const FC::Hint h = table.hint();
    check(h.why == HintWhy::FreesBuried && h.fromPile == 0 && h.fromIndex == 1 && h.toPile == 1
              && h.freed.suit == Suit::Spades && h.freed.rank == kAce && h.onto.rank == 10,
          "freecell hint: moving the 9 onto the 10 frees the buried ace of spades");
    const std::vector<Card> run = table.lift(h.fromKind, h.fromPile, h.fromIndex);
    check(table.dropOnColumn(run, h.toPile) && table.hint().why == HintWhy::ToFoundation,
          "freecell hint: the move is legal, and the next hint sends the ace home");
}

// GHUB-0438: Spider's hint builds in one suit before it builds by rank, and
// fills a space before it can deal.
void spiderHintSaysWhy()
{
    const auto position = [](const std::vector<std::pair<Suit, int>>& c1, bool hiddenUnder) {
        std::vector<Card> deck = makeDeck(2, 4);
        std::array<std::vector<Card>, ST::kColumns> columns;
        columns[0] = { takeCard(deck, Suit::Diamonds, 5, !hiddenUnder), takeCard(deck, Suit::Spades, 7) };
        for (const auto& [suit, rank] : c1)
            columns[1].push_back(takeCard(deck, suit, rank));
        columns[2] = { takeCard(deck, Suit::Hearts, 8) };
        for (Card& c : deck)
            c.faceUp = false;
        ST table;
        check(table.restore(columns, deck, 4, 0, 0), "spider hint: the hand-built position restores");
        return table;
    };
    const ST suited = position({ { Suit::Spades, 8 } }, true);
    const ST::Hint a = suited.hint();
    check(a.why == HintWhy::BuildsSuit && a.fromColumn == 0 && a.fromIndex == 1 && a.toColumn == 1,
          "spider hint: the 7 of spades goes on the 8 of spades, not the 8 of hearts");
    const ST plain = position({ { Suit::Clubs, kQueen } }, true);
    const ST::Hint b = plain.hint();
    check(b.why == HintWhy::TurnsOver && b.toColumn == 2 && b.onto.suit == Suit::Hearts,
          "spider hint: with no 8 of its suit, the 8 of hearts, to turn over the card under it");
    const ST blocked = position({ { Suit::Clubs, kQueen } }, false);
    const ST::Hint c = blocked.hint();
    check(c.why == HintWhy::FillsSpace && c.fromColumn == 0 && c.toColumn == 3,
          "spider hint: with nothing to gain, fill a space so a row can be dealt");
}

// GHUB-0438: Pyramid's hint finds the pair that makes 13, and says when
// nothing is left.
void pyramidHintSaysWhy()
{
    const auto position = [](int secondRank, bool stockLeft) {
        std::vector<Card> deck = makeDeck(1, 4);
        std::vector<PT::Slot> pyramid(PT::kPyramidCards);
        const std::array<std::pair<Suit, int>, 7> bottom = { { { Suit::Clubs, 5 }, { Suit::Hearts, secondRank },
                                                               { Suit::Spades, 2 }, { Suit::Spades, 3 },
                                                               { Suit::Spades, 4 }, { Suit::Diamonds, 2 },
                                                               { Suit::Diamonds, 3 } } };
        for (int i = 0; i < 7; ++i)
            pyramid[std::size_t(PT::slotIndex(6, i))].card = takeCard(deck, bottom[std::size_t(i)].first,
                                                                     bottom[std::size_t(i)].second);
        const Card queen = takeCard(deck, Suit::Clubs, kQueen);
        // No king left uncovered: every one goes into a covered slot.
        std::stable_partition(deck.begin(), deck.end(), [](const Card& c) { return c.rank == kKing; });
        for (int slot = 0; slot < PT::slotIndex(6, 0); ++slot) {
            pyramid[std::size_t(slot)].card = deck.front();
            deck.erase(deck.begin());
        }
        std::vector<Card> waste;
        if (!stockLeft) {
            waste = deck;
            waste.push_back(queen);
            deck.clear();
        } else {
            deck.push_back(queen);
        }
        PT table;
        check(table.restore(pyramid, deck, waste, 0, stockLeft ? 0 : PT::kMaxRedeals),
              "pyramid hint: the hand-built position restores");
        return table;
    };
    const PT pair = position(8, true);
    const PT::Hint a = pair.hint();
    check(a.why == HintWhy::PairsTo13 && a.firstIndex == PT::slotIndex(6, 0) && a.secondIndex == PT::slotIndex(6, 1)
              && a.card.rank + a.other.rank == PT::kPairTotal,
          "pyramid hint: the 5 and the 8 make 13");
    check(position(7, true).hint().why == HintWhy::DrawStock, "pyramid hint: with no pair, turn the stock");
    check(position(7, false).hint().why == HintWhy::None,
          "pyramid hint: with no pair, no stock and no redeal left, nothing helps");
}

// GHUB-0283 (solitaire-04). A foundation is built up from the Ace in one
// suit, and a face-up run in the tableau descends by one in alternating
// colours. Play cannot make anything else, and a save that does is a deal
// nobody can finish: [2H, AH] on a foundation leaves no heart a place to go.
void klondikeRestoreChecksFoundationsAndRuns()
{
    std::vector<Card> pack = makeDeck(1, 4);
    auto take = [&pack](Suit suit, int rank) {
        const auto it = std::find_if(pack.begin(), pack.end(), [&](const Card& c) {
            return c.suit == suit && c.rank == rank;
        });
        Card c = *it;
        pack.erase(it);
        c.faceUp = true;
        return c;
    };
    const Card aceH = take(Suit::Hearts, kAce);
    const Card twoH = take(Suit::Hearts, 2);
    const Card twoS = take(Suit::Spades, 2);
    const Card fiveH = take(Suit::Hearts, 5);
    const Card fourS = take(Suit::Spades, 4);
    const Card fourD = take(Suit::Diamonds, 4);

    // Everything else face down in the stock, so only the cards under test
    // carry a rule.
    std::vector<Card> stock = pack;
    for (Card& c : stock)
        c.faceUp = false;

    auto restores = [&](std::vector<Card> foundation, std::vector<Card> column) {
        std::array<std::vector<Card>, KT::kFoundations> foundations;
        std::array<std::vector<Card>, KT::kColumns> tableau;
        foundations[0] = std::move(foundation);
        tableau[0] = std::move(column);
        std::vector<Card> rest = stock;
        // Whatever the case leaves out goes face down at the back of the stock.
        for (const Card& c : { aceH, twoH, twoS, fiveH, fourS, fourD }) {
            bool used = std::find(foundations[0].begin(), foundations[0].end(), c)
                            != foundations[0].end()
                        || std::find(tableau[0].begin(), tableau[0].end(), c) != tableau[0].end();
            if (!used) {
                Card down = c;
                down.faceUp = false;
                rest.push_back(down);
            }
        }
        return KT().restore(rest, {}, foundations, tableau, 1, 0);
    };

    check(restores({ aceH, twoH }, { fiveH, fourS }),
          "klondike restore: an Ace-up foundation and an alternating run are taken back");
    check(!restores({ twoH, aceH }, {}),
          "klondike restore: a foundation out of order is refused");
    check(!restores({ aceH, twoS }, {}),
          "klondike restore: a foundation of two suits is refused");
    check(!restores({}, { fiveH, fourD }),
          "klondike restore: a face-up run in one colour is refused");
    check(!restores({}, { fourS, fiveH }),
          "klondike restore: a face-up run that climbs is refused");
}

void canastaDeckAndValues()
{
    const std::vector<Card> deck = makeDeck(2, 4, 4);
    check(deck.size() == 108, "canasta: the pack is 108 cards");
    check(std::count_if(deck.begin(), deck.end(), isJoker) == 4, "canasta: four jokers");

    int red = 0;
    int blue = 0;
    for (const Card& c : deck)
        (c.deck == 0 ? blue : red)++;
    check(red == 54 && blue == 54, "canasta: two packs of 54, one red-backed and one blue");
    check(std::count_if(deck.begin(), deck.end(),
                        [](const Card& c) { return isJoker(c) && c.deck == 1; })
              == 2,
          "canasta: each pack brings its own two jokers");

    // Every other game must be untouched by jokers existing at all.
    const std::vector<Card> plain = makeDeck(1, 4);
    check(plain.size() == 52 && std::none_of(plain.begin(), plain.end(), isJoker),
          "canasta: a single pack still has no jokers in it");

    const ca::Rules r;
    check(ca::cardValue(joker(true), r) == 50, "canasta: a joker is 50");
    check(ca::cardValue(cd(Suit::Spades, 2), r) == 20, "canasta: a two is 20");
    check(ca::cardValue(cd(Suit::Spades, kAce), r) == 20, "canasta: an ace is 20");
    check(ca::cardValue(cd(Suit::Spades, kKing), r) == 10, "canasta: a king is 10");
    check(ca::cardValue(cd(Suit::Spades, 8), r) == 10, "canasta: an eight is 10");
    check(ca::cardValue(cd(Suit::Spades, 7), r) == 5, "canasta: a seven is 5");
    check(ca::cardValue(cd(Suit::Spades, 4), r) == 5, "canasta: a four is 5");
    check(ca::cardValue(cd(Suit::Spades, 3), r) == 5, "canasta: a black three is 5");
    check(ca::cardValue(cd(Suit::Hearts, 3), r) == 100, "canasta: a red three is 100");

    check(ca::isWild(joker(false)) && ca::isWild(cd(Suit::Clubs, 2)),
          "canasta: jokers and twos are the wild cards");
    check(!ca::isWild(cd(Suit::Clubs, kAce)), "canasta: an ace is not wild");
    check(ca::isRedThree(cd(Suit::Diamonds, 3)) && !ca::isRedThree(cd(Suit::Clubs, 3)),
          "canasta: only the red threes are red threes");
}

void canastaOpeningBands()
{
    const ca::Rules r;
    check(ca::openRequirementFor(-200, r) == 15, "canasta: a side in the red opens on 15");
    check(ca::openRequirementFor(0, r) == 50, "canasta: from nothing you open on 50");
    check(ca::openRequirementFor(1495, r) == 50, "canasta: 1495 still opens on 50");
    check(ca::openRequirementFor(1500, r) == 90, "canasta: 1500 opens on 90");
    check(ca::openRequirementFor(2995, r) == 90, "canasta: 2995 still opens on 90");
    check(ca::openRequirementFor(3000, r) == 120, "canasta: 3000 opens on 120");
    check(ca::openRequirementFor(9000, r) == 120, "canasta: the top band does not keep rising");
}

void canastaMeldShapes()
{
    const ca::Rules r;

    ca::Meld natural { kKing, { cd(Suit::Spades, kKing), cd(Suit::Hearts, kKing),
                                cd(Suit::Clubs, kKing), cd(Suit::Diamonds, kKing),
                                cd(Suit::Spades, kKing), cd(Suit::Hearts, kKing),
                                cd(Suit::Clubs, kKing) } };
    check(natural.isCanasta(r) && natural.isNatural(r),
          "canasta: seven kings with no wilds is a natural canasta");
    check(natural.value(r) == 70, "canasta: seven kings are worth 70 in card values");

    ca::Meld mixed = natural;
    mixed.cards.back() = joker(true);
    check(mixed.isCanasta(r) && !mixed.isNatural(r),
          "canasta: a joker in the seven makes it a mixed canasta");
    check(mixed.wilds() == 1 && mixed.naturals() == 6, "canasta: wilds and naturals are counted");

    ca::Meld blacks { 3, { cd(Suit::Spades, 3), cd(Suit::Clubs, 3), cd(Suit::Spades, 3),
                           cd(Suit::Clubs, 3), cd(Suit::Spades, 3), cd(Suit::Clubs, 3),
                           cd(Suit::Spades, 3) } };
    check(!blacks.isCanasta(r), "canasta: black threes never make a canasta");

    ca::Team t;
    t.melds = { natural };
    check(t.hasCanasta(r), "canasta: a team with a canasta knows it");
    check(t.meldOfRank(kKing) != nullptr && t.meldOfRank(5) == nullptr,
          "canasta: melds are found by rank");
}

void canastaScoringTable()
{
    const ca::Rules r;

    ca::Team t;
    t.opened = true;
    // A natural canasta of aces: 7 x 20 in card values, plus the 500 bonus.
    t.melds = { ca::Meld { kAce,
                           { cd(Suit::Spades, kAce), cd(Suit::Hearts, kAce),
                             cd(Suit::Clubs, kAce), cd(Suit::Diamonds, kAce),
                             cd(Suit::Spades, kAce), cd(Suit::Hearts, kAce),
                             cd(Suit::Clubs, kAce) } } };
    check(ca::handScoreFor(t, {}, {}, false, false, r) == 640,
          "canasta: a natural ace canasta scores 140 plus the 500 bonus");

    // The same seven with a joker in it: 6 x 20 + 50 in cards, 300 bonus.
    ca::Team mixedTeam = t;
    mixedTeam.melds[0].cards.back() = joker(false);
    check(ca::handScoreFor(mixedTeam, {}, {}, false, false, r) == 470,
          "canasta: swapping a card for a joker gives the mixed bonus instead");

    // Red threes: a bonus to a side that opened, the same against one that did not.
    ca::Team reds;
    reds.opened = true;
    reds.redThrees = { cd(Suit::Hearts, 3), cd(Suit::Diamonds, 3) };
    check(ca::handScoreFor(reds, {}, {}, false, false, r) == 200,
          "canasta: two red threes are worth 200 to a side that melded");
    reds.opened = false;
    check(ca::handScoreFor(reds, {}, {}, false, false, r) == -200,
          "canasta: the same two count against a side that never melded");

    reds.opened = true;
    reds.redThrees.push_back(cd(Suit::Hearts, 3));
    reds.redThrees.push_back(cd(Suit::Diamonds, 3));
    check(ca::handScoreFor(reds, {}, {}, false, false, r) == 800,
          "canasta: all four red threes are 800, not 400");

    // Going out, concealed or not, and cards left in hand coming off.
    ca::Team out = t;
    check(ca::handScoreFor(out, {}, {}, true, false, r) == 740,
          "canasta: going out adds 100");
    check(ca::handScoreFor(out, {}, {}, true, true, r) == 840,
          "canasta: going out concealed adds 200 instead");
    check(ca::handScoreFor(out, { cd(Suit::Spades, kKing) }, { joker(true) }, false, false, r)
              == 640 - 10 - 50,
          "canasta: cards still in either partner's hand are deducted");
}

// Enough spare cards under the up-card that the pack still totals 108, so the
// card-conservation checks mean what they say.
const int kBelowCount = 63;

std::vector<Card> spare() { return std::vector<Card>(kBelowCount, cd(Suit::Clubs, 9)); }

// Taking the pile: what it costs, and the two things that stop you.
void canastaBlackThreeFinishIsHighlighted()
{
    // meldableRanks() drives the green highlight on the player's own hand, and
    // it skipped rank 3 outright -- so the one lay-down allowed to empty a hand
    // under goingOutNeedsADiscard, all four black threes together, was never
    // marked. The highlight IS the affordance here, and the owner reads the
    // board rather than the status bar, so an unmarked finish is an invisible
    // one.
    const auto marksBlackThrees = [](std::vector<Card> seatZero) {
        while (seatZero.size() < 11)
            seatZero.push_back(cd(Suit::Hearts, 9));
        std::array<std::vector<Card>, 4> hands;
        hands[0] = seatZero;
        hands[1] = filler(9);
        hands[2] = filler(10);
        hands[3] = filler(kJack);

        ca::Engine e;
        e.newGameFromStock(canastaStock(hands, 0, spare(), cd(Suit::Diamonds, 5)), 0);
        const std::vector<int> ranks = e.meldableRanks(0);
        return std::find(ranks.begin(), ranks.end(), 3) != ranks.end();
    };

    check(marksBlackThrees({ cd(Suit::Clubs, 3), cd(Suit::Spades, 3),
                             cd(Suit::Clubs, 3), cd(Suit::Spades, 3) }),
          "canasta: all four black threes are marked as the finish they are");
    // Three of them are meldable on the way out as well, and are deliberately
    // not marked: they would then be lit on every turn where they are not a
    // finish, which is worse than not lighting them at all.
    check(!marksBlackThrees({ cd(Suit::Clubs, 3), cd(Suit::Spades, 3),
                              cd(Suit::Clubs, 3) }),
          "canasta: three of them are not that finish and stay unmarked");
    check(!marksBlackThrees({ cd(Suit::Hearts, 9) }),
          "canasta: and a hand with none of them is unaffected");
}

void canastaRedThreesInThePileAreCountedBeforeTheTake()
{
    // Red threes taken with the pile go straight down and earn no replacement,
    // so the hand ends shorter than validateTake's arithmetic said. Land on two
    // by that arithmetic and one in fact, with no canasta, and the seat is
    // stranded: it may not go out, so it may not discard its last card, and
    // every meld refuses. Nothing legal remains and the turn cannot end -- the
    // hang docs/design.md calls the expensive symptom: it does not fail, it
    // stops.
    //
    // Only the deal ever puts a red three in the pile. A drawn one goes down at
    // once, so it can never be discarded.
    std::array<std::vector<Card>, 4> hands;
    hands[0] = filler(9);
    // Ten layable cards and one spare: three sevens to match the up-card, three
    // aces and four kings. 11 - 10 + 2 - 1 = 2 by the old sum, and one once the
    // red three has gone down.
    hands[1] = { cd(Suit::Spades, 7), cd(Suit::Hearts, 7), cd(Suit::Clubs, 7),
                 cd(Suit::Spades, kAce), cd(Suit::Hearts, kAce), cd(Suit::Clubs, kAce),
                 cd(Suit::Spades, kKing), cd(Suit::Hearts, kKing), cd(Suit::Clubs, kKing),
                 cd(Suit::Diamonds, kKing), cd(Suit::Spades, 9) };
    hands[2] = filler(10);
    hands[3] = filler(kJack);

    // The turn-up is a red three, so the deal covers it with the next card off
    // the stock -- which is the last of `below`, and is what ends up on top.
    std::vector<Card> below = spare();
    below.back() = cd(Suit::Diamonds, 7);

    ca::Engine e;
    e.newGameFromStock(canastaStock(hands, 0, below, cd(Suit::Hearts, 3)), 0);

    check(e.currentSeat() == 1, "canasta: the seat left of the dealer leads");
    check(e.pile().size() == 2, "canasta: the red three turn-up was covered, not left on top");
    check(std::count_if(e.pile().begin(), e.pile().end(), ca::isRedThree) == 1,
          "canasta: and the red three is in the pile, which is the only way one gets there");

    const std::vector<Card> layDown = { cd(Suit::Spades, 7), cd(Suit::Hearts, 7),
                                        cd(Suit::Clubs, 7),
                                        cd(Suit::Spades, kAce), cd(Suit::Hearts, kAce),
                                        cd(Suit::Clubs, kAce),
                                        cd(Suit::Spades, kKing), cd(Suit::Hearts, kKing),
                                        cd(Suit::Clubs, kKing), cd(Suit::Diamonds, kKing) };

    check(!e.takePile(layDown),
          "canasta: a take that would strand the seat on one card is refused");
    check(e.hand(1).size() == 11, "canasta: and the refusal leaves the hand alone");
    check(e.pile().size() == 2, "canasta: and the pile where it was");
}

void canastaPileRules()
{
    // Seat 1 leads when seat 0 deals. Two sevens to match the up-card, and
    // three aces so the take clears the 50 needed to open.
    std::array<std::vector<Card>, 4> hands;
    hands[0] = filler(9);
    hands[1] = { cd(Suit::Spades, 7), cd(Suit::Hearts, 7), cd(Suit::Spades, kAce),
                 cd(Suit::Hearts, kAce), cd(Suit::Clubs, kAce), cd(Suit::Clubs, 4),
                 cd(Suit::Clubs, 5), cd(Suit::Clubs, 6), cd(Suit::Clubs, 8),
                 cd(Suit::Spades, 10), cd(Suit::Spades, 2) };
    hands[2] = filler(10);
    hands[3] = filler(kJack);

    ca::Engine e;
    e.newGameFromStock(canastaStock(hands, 0, spare(), cd(Suit::Diamonds, 7)), 0);
    check(e.currentSeat() == 1, "canasta: the player left of the dealer starts");
    check(e.phase() == ca::Engine::Phase::Draw, "canasta: a turn opens on the draw");
    check(e.cardsInPlay() == 108, "canasta: the deal accounts for all 108 cards");
    check(!e.pileFrozen(), "canasta: an ordinary up-card does not freeze the pile");

    check(!e.canTakePile({ cd(Suit::Spades, 7) }),
          "canasta: one matching card is not enough to take the pile");
    // Three sevens is 15, well short of the 50 this side needs to open.
    check(!e.canTakePile({ cd(Suit::Spades, 7), cd(Suit::Hearts, 7) }),
          "canasta: a take that does not reach the opening minimum is refused");
    // The same take with three aces alongside is 15 + 60.
    const std::vector<Card> opening { cd(Suit::Spades, 7), cd(Suit::Hearts, 7),
                                      cd(Suit::Spades, kAce), cd(Suit::Hearts, kAce),
                                      cd(Suit::Clubs, kAce) };
    check(e.canTakePile(opening), "canasta: laying aces alongside makes the same take legal");

    check(e.takePile(opening), "canasta: taking the pile to open succeeds");
    check(e.cardsInPlay() == 108, "canasta: taking the pile loses no cards");
    check(e.team(1).opened, "canasta: the side is now open");
    check(e.pile().empty(), "canasta: the pile is gone once taken");
    check(e.team(1).meldOfRank(7) != nullptr && e.team(1).meldOfRank(7)->size() == 3,
          "canasta: the top card joined the meld it was taken with");
    check(e.team(1).meldOfRank(kAce) != nullptr, "canasta: the aces went down as well");

    check(e.discard(cd(Suit::Spades, 2)), "canasta: a wild card can be discarded");
    check(e.pileFrozen(), "canasta: discarding a wild freezes the pile");
    check(e.currentSeat() == 2, "canasta: the turn passes to the left");
    check(e.drawFromStock(), "canasta: the next seat draws");
    check(!e.canTakePileAtAll(),
          "canasta: a wild card on top cannot be melded, so the pile is safe");

    // A black three blocks the pile without freezing it.
    std::array<std::vector<Card>, 4> blackTop = hands;
    ca::Engine blocked;
    blocked.newGameFromStock(canastaStock(blackTop, 0, spare(), cd(Suit::Spades, 3)), 0);
    check(!blocked.pileFrozen(), "canasta: a black three does not freeze the pile");
    check(!blocked.canTakePileAtAll(), "canasta: but a black three on top blocks it");
}

// The card that froze the pile, and where it sits in it. The table draws that
// card sideways, and what it needs is the DEPTH rather than the identity:
// found by a reverse search for a wild and painted one place under the top
// card, it was drawn twice over when the freezing throw was the most recent
// one, and climbed back over every discard thrown after it (GHUB-0094).
//
// The double-draw itself is structural now -- one pass down the stack, one
// branch per card, so no card can take both -- and what is checkable here is
// the index those branches are chosen by.
void canastaFrozenPileDepth()
{
    std::array<std::vector<Card>, 4> hands;
    hands[0] = filler(9);
    hands[1] = { cd(Suit::Spades, 7), cd(Suit::Hearts, 7), cd(Suit::Spades, kAce),
                 cd(Suit::Hearts, kAce), cd(Suit::Clubs, kAce), cd(Suit::Clubs, 4),
                 cd(Suit::Clubs, 5), cd(Suit::Clubs, 6), cd(Suit::Clubs, 8),
                 cd(Suit::Spades, 10), cd(Suit::Spades, 2) };
    hands[2] = filler(10);
    hands[3] = filler(kJack);

    ca::Engine e;
    e.newGameFromStock(canastaStock(hands, 0, spare(), cd(Suit::Diamonds, 7)), 0);
    check(e.freezeCardIndex() < 0, "canasta: an unfrozen pile names no freezing card");

    const std::vector<Card> opening { cd(Suit::Spades, 7), cd(Suit::Hearts, 7),
                                      cd(Suit::Spades, kAce), cd(Suit::Hearts, kAce),
                                      cd(Suit::Clubs, kAce) };
    check(e.takePile(opening), "canasta: the pile is taken to open");
    check(e.discard(cd(Suit::Spades, 2)), "canasta: and a wild is thrown to freeze it");
    check(e.pileFrozen(), "canasta: the pile is frozen");
    check(e.freezeCardIndex() == int(e.pile().size()) - 1,
          "canasta: the freezing card is the top card while it is the last thing thrown");

    // The next seat throws something ordinary on top of it.
    check(e.drawFromStock(), "canasta: the next seat draws");
    const Card thrown = e.hand(e.currentSeat()).front();
    check(!ca::isWild(thrown), "canasta: with an ordinary card to throw");
    const int before = e.freezeCardIndex();
    check(e.discard(thrown), "canasta: which goes on the pile");
    check(e.freezeCardIndex() == before,
          "canasta: the freezing card keeps the place it was thrown at");
    check(e.freezeCardIndex() < int(e.pile().size()) - 1,
          "canasta: so a card thrown after it covers it rather than sliding underneath");
}

// Catching them a minus: the owner's family's name for the rule that turns a
// side's own melds against it for want of a canasta (GHUB-0098). The game says
// the phrase out loud, so the phrase and the arithmetic have to be one thing.
void canastaCaughtAMinus()
{
    ca::Team bare;
    bare.opened = true;
    // Four kings down and no canasta anywhere: 40 in card values.
    bare.melds = { ca::Meld { kKing,
                              { cd(Suit::Spades, kKing), cd(Suit::Hearts, kKing),
                                cd(Suit::Clubs, kKing), cd(Suit::Diamonds, kKing) } } };

    ca::Rules classic = ca::Rules::classic();
    check(!ca::caughtAMinus(bare, classic),
          "canasta: nobody is caught a minus while the rule is off");

    ca::Rules minus = classic;
    minus.canastaNeededToScore = true;
    check(ca::caughtAMinus(bare, minus), "canasta: a side with no canasta is caught a minus");

    // The phrase and the score are the same claim, so they are checked as one.
    const int kind = ca::handScoreFor(bare, {}, {}, false, false, classic);
    const int cruel = ca::handScoreFor(bare, {}, {}, false, false, minus);
    check(kind == 40, "canasta: those kings are worth 40 to a side that is not caught");
    check(cruel == -40, "canasta: and the same 40 against one that is");
    check(cruel < kind, "canasta: so being caught a minus always costs, never pays");

    // Seven of them is a canasta, and a canasta is the whole defence.
    ca::Team safe = bare;
    safe.melds[0].cards = { cd(Suit::Spades, kKing),   cd(Suit::Hearts, kKing),
                            cd(Suit::Clubs, kKing),    cd(Suit::Diamonds, kKing),
                            cd(Suit::Spades, kKing),   cd(Suit::Hearts, kKing),
                            cd(Suit::Clubs, kKing) };
    check(safe.melds[0].isCanasta(minus), "canasta: seven kings is a canasta");
    check(!ca::caughtAMinus(safe, minus), "canasta: which is what stops the minus");
    check(ca::handScoreFor(safe, {}, {}, false, false, minus) > 0,
          "canasta: and the side scores in its own favour again");
}

// A hand that dies with the stock gone and nobody out. Four hands sharing no
// rank with the up-card and nothing behind it to draw, so the very first turn
// finds an empty stock and a pile nobody can take. Classic scores that where it
// stands; the house rule voids it and the next hand is dealt from the same
// totals.
void canastaPendingSizesTakeEffectOnTheNextHand()
{
    // The header promises the three numbers that shaped the deal -- pack size,
    // jokers and hand size -- carry on as dealt and take effect "from the next
    // hand", and says why: nobody should have to abandon a game to correct a
    // house rule. nextHand() dealt straight off m_rules and only newGame()
    // consumed m_pendingRules, so in practice they waited for a new GAME.
    std::array<std::vector<Card>, 4> hands;
    hands[0] = filler(4);
    hands[1] = filler(5);
    hands[2] = filler(6);
    hands[3] = filler(7);

    // Nothing under the turn-up ends the hand at once, which is the cheapest
    // way to reach HandOver.
    ca::Engine e;
    e.newGameFromStock(canastaStock(hands, 0, {}, cd(Suit::Spades, 9)), 0);
    check(e.phase() == ca::Engine::Phase::HandOver, "canasta: the hand is over");
    check(e.rules().handSize == 11, "canasta: dealt at the standard eleven");

    ca::Rules bigger = ca::Rules::classic();
    bigger.handSize = 13;
    e.applyRules(bigger);
    check(e.rules().handSize == 11,
          "canasta: a hand size changed mid-game leaves the cards already dealt alone");
    check(e.pendingRules().handSize == 13, "canasta: and is held as pending");

    e.nextHand();
    check(e.rules().handSize == 13, "canasta: it takes effect on the very next hand");
    check(int(e.hand(0).size()) == 13, "canasta: which is dealt at the new size");
}

void canastaDeadHand()
{
    std::array<std::vector<Card>, 4> hands;
    hands[0] = filler(4);
    hands[1] = filler(5);
    hands[2] = filler(6);
    hands[3] = filler(7);
    const Card up = cd(Suit::Spades, 9);

    ca::Engine scored;
    scored.newGameFromStock(canastaStock(hands, 0, {}, up), 0);
    check(scored.phase() == ca::Engine::Phase::HandOver,
          "canasta: an empty stock nobody can take the pile against ends the hand");
    check(scored.wentOutSeat() < 0, "canasta: and it ends with nobody having gone out");
    check(scored.team(0).score == -110 && scored.team(1).score == -110,
          "canasta: classic scores that hand where it stands");

    ca::Rules rules = ca::Rules::classic();
    rules.openMinUnder1500 = 90;
    hands[1][0] = cd(Suit::Clubs, kAce);
    hands[1][1] = cd(Suit::Hearts, kAce);
    hands[1][2] = joker(true);
    for (int rank = 4; rank <= 11; ++rank)
        hands[1][std::size_t(rank - 1)] = cd(Suit::Clubs, rank);
    ca::Engine live { rules };
    live.newGameFromStock(canastaStock(hands, 0, {}, cd(Suit::Diamonds, kAce)), 0);
    check(live.canTakePileAtAll(), "canasta: a joker on three aces saves the last turn");
    rules.noMeldingFirstRound = true;
    live.applyRules(rules);
    check(!live.rules().noMeldingFirstRound && live.takePile({ hands[1][0], hands[1][1], hands[1][2] })
              && live.discard(hands[1][3]) && live.rules().noMeldingFirstRound,
          "canasta: a blocking edit waits until the next turn");
    hands[1] = filler(5);

    ca::Rules dead = ca::Rules::classic();
    dead.deadHandIfNobodyGoesOut = true;
    ca::Engine e;
    e.setRules(dead);
    e.newGameFromStock(canastaStock(hands, 0, {}, up), 0);
    check(e.phase() == ca::Engine::Phase::HandOver, "canasta: the dead hand ends the same way");
    check(e.wentOutSeat() < 0, "canasta: still with nobody out");
    check(e.team(0).handScore == 0 && e.team(1).handScore == 0,
          "canasta: but the house rule scores it nothing either way");
    check(e.team(0).score == 0 && e.team(1).score == 0,
          "canasta: so neither total moves and the next hand is dealt level");
}

// Winning by REACHING the target rather than by being ahead when somebody does
// (GHUB-0123). A hand that carries both sides past it is a draw under the house
// rule, however far apart the two totals are.
//
// Built on the dead-hand position, which scores a hand instantly with nobody
// out, so the totals are exactly the cards the four seats were caught holding
// and the target can be put wherever the check needs it.
void canastaWinningIsReachingTheTarget()
{
    // Team 0 is caught with 22 low cards, team 1 with 22 kings, so both totals
    // are negative and one side is plainly ahead of the other.
    std::array<std::vector<Card>, 4> apart;
    apart[0] = filler(4);
    apart[1] = filler(kKing);
    apart[2] = filler(6);
    apart[3] = filler(kKing);
    const Card up = cd(Suit::Spades, 9);

    ca::Rules classic = ca::Rules::classic();
    classic.targetScore = -300; // both sides clear it in one hand
    ca::Engine ahead;
    ahead.setRules(classic);
    ahead.newGameFromStock(canastaStock(apart, 0, {}, up), 0);
    check(ahead.team(0).score == -110 && ahead.team(1).score == -220,
          "canasta: one hand puts both sides over the target, on different totals");
    check(ahead.phase() == ca::Engine::Phase::GameOver,
          "canasta: which ends the game");
    check(ahead.winner() == 0, "canasta: classic hands it to the higher score");

    ca::Rules house = classic;
    house.bothReachingTargetIsADraw = true;
    ca::Engine drawn;
    ahead.applyRules(house);
    check(ahead.winner() == 0, "canasta: changing rules cannot change a finished win");
    drawn.setRules(house);
    drawn.newGameFromStock(canastaStock(apart, 0, {}, up), 0);
    check(drawn.phase() == ca::Engine::Phase::GameOver,
          "canasta: the house rule ends the same game");
    check(drawn.winner() == ca::Engine::kDraw,
          "canasta: but calls it a draw, because both sides reached the target");
    check(ca::Engine::kDraw != 0 && ca::Engine::kDraw != 1 && ca::Engine::kDraw != -1,
          "canasta: and a draw is neither team, nor a game still running");

    // One side over it and the other not: nothing about this rule applies.
    house.targetScore = -200;
    ca::Engine won;
    won.setRules(house);
    won.newGameFromStock(canastaStock(apart, 0, {}, up), 0);
    check(won.phase() == ca::Engine::Phase::GameOver && won.winner() == 0,
          "canasta: one side over the target on its own still wins outright");

    // The exact tie, which is the same position read the same way: both sides
    // reached it. Classic plays another hand rather than declare a joint
    // winner, and that is what the house rule replaces.
    std::array<std::vector<Card>, 4> level;
    level[0] = filler(4);
    level[1] = filler(5);
    level[2] = filler(6);
    level[3] = filler(7);

    ca::Rules tieClassic = ca::Rules::classic();
    tieClassic.targetScore = -300;
    ca::Engine again;
    again.setRules(tieClassic);
    again.newGameFromStock(canastaStock(level, 0, {}, up), 0);
    check(again.team(0).score == again.team(1).score,
          "canasta: a hand that leaves the two sides level");
    check(again.phase() == ca::Engine::Phase::HandOver,
          "canasta: classic deals another rather than declare a joint winner");

    ca::Rules tieHouse = tieClassic;
    tieHouse.bothReachingTargetIsADraw = true;
    ca::Engine tied;
    tied.setRules(tieHouse);
    tied.newGameFromStock(canastaStock(level, 0, {}, up), 0);
    check(tied.phase() == ca::Engine::Phase::GameOver
              && tied.winner() == ca::Engine::kDraw,
          "canasta: the house rule calls the same tie a draw and stops there");
}

// Nothing safe left to throw: the computer has to feed one of the melds facing
// it, and the least damaging is the one with furthest to go. Checked on a
// hand-built table rather than a position played into existence.
// The house rule that bars melding for one round round bars taking the pile
// with it, so for three seats a discard cannot be punished — and the fourth
// seat is the exception, because the turn after it is the first seat playing a
// second time. The computer has to know which of those two it is sitting in.
void canastaFirstRoundSafeThrow()
{
    ca::Rules r = ca::Rules::classic();
    r.noMeldingFirstRound = true;

    // Where the window opens and shuts. Driven by playing real turns rather
    // than by poking the counter, so the arithmetic is checked against the
    // engine's own idea of whose turn it is.
    {
        std::array<std::vector<Card>, 4> hands;
        for (int s = 0; s < ca::kSeats; ++s)
            hands[std::size_t(s)] = filler(9 + s);

        ca::Engine e { r };
        e.newGameFromStock(canastaStock(hands, 0, spare(), cd(Suit::Diamonds, 5)), 0);

        const bool expected[ca::kSeats] = { true, true, true, false };
        for (int turn = 0; turn < ca::kSeats; ++turn) {
            check(e.discardCannotBeTaken() == expected[turn],
                  turn < 3 ? "canasta: inside the first round a throw cannot be taken"
                           : "canasta: except on the last seat of the round, whose throw the "
                             "first seat can take on its second turn");
            check(!e.meldingAllowed(),
                  "canasta: and no seat in the first round may lay anything down");
            check(e.drawFromStock(), "canasta: the first round is draw and discard");
            check(e.discard(e.hand(e.currentSeat()).front()),
                  "canasta: and the turn ends on the throw");
        }
        check(e.meldingAllowed(),
              "canasta: the round over, the first seat plays again and may lay down");
        check(!e.discardCannotBeTaken(),
              "canasta: and from then on every throw is live");
    }

    // With the rule off there is no window at all, which is what stops the
    // block above passing on a build that ignores the rule and always says yes.
    {
        std::array<std::vector<Card>, 4> hands;
        for (int s = 0; s < ca::kSeats; ++s)
            hands[std::size_t(s)] = filler(9 + s);

        ca::Engine plain;
        plain.newGameFromStock(canastaStock(hands, 0, spare(), cd(Suit::Diamonds, 5)), 0);
        check(!plain.discardCannotBeTaken(),
              "canasta: without the house rule the very first throw is already live");
        check(plain.meldingAllowed(), "canasta: and the first seat may open straight away");
    }

    // What the computer does with the knowledge. A black three's only worth is
    // stopping the next seat taking the pile, so throwing one while nothing can
    // be taken spends the block and buys nothing. Seat 1 holds exactly one and
    // ten cards it has no use for, so there is always something else to throw.
    const auto handWithBlackThree = [] {
        std::vector<Card> v { cd(Suit::Spades, 3) };
        const int junk[] = { 4, 5, 6, 7, 8, 9, 10, kJack, kQueen, kKing };
        for (int rank : junk)
            v.push_back(cd(Suit::Diamonds, rank));
        return v;
    };

    for (ca::Level level : { ca::Level::Medium, ca::Level::Hard, ca::Level::Expert }) {
        std::array<std::vector<Card>, 4> hands;
        hands[0] = filler(9);
        hands[1] = handWithBlackThree();
        hands[2] = filler(10);
        hands[3] = filler(kJack);

        // An up-card of a rank nobody in this hand holds. With a matching rank
        // on the pile, Expert's "they have parted with it, so it is safe" bonus
        // is worth +50 and simply outbids the black three, which makes the two
        // halves below differ by more than the rule they are meant to isolate.
        ca::Engine e { r };
        e.newGameFromStock(canastaStock(hands, 0, spare(), cd(Suit::Diamonds, kAce)), 0);
        check(e.currentSeat() == 1, "canasta: seat 1 leads");
        ca::Ai ai { level };
        e.drawFromStock();
        ai.playAndDiscard(e);
        check(!ca::isBlackThree(e.pile().back()),
              "canasta: the computer keeps its black three while nobody can take the pile");
    }

    // The other half of knowing the throw is free: every judgement about
    // HANDING THE PILE OVER is measuring a risk that cannot happen, so it is
    // dropped rather than obeyed. Expert is the level that shows it — a rank
    // already sitting in the pile reads to it as one the others have parted
    // with, and therefore safe, worth +50. Nothing can be taken, so that is
    // worth nothing, and the king it would have thrown is ten points the hand
    // should keep over a four.
    //
    // This is the ONLY safety term with any force in the first round: nobody
    // has melded, because the same rule forbids it, so discardRisk is zero for
    // every rank in the hand. A test built on discardRisk would assert nothing.
    {
        const auto kingMatchingPile = [] {
            std::vector<Card> v { cd(Suit::Diamonds, kKing) };
            const int junk[] = { 4, 5, 6, 7, 8, 9, 10, kJack, kQueen, kAce };
            for (int rank : junk)
                v.push_back(cd(Suit::Clubs, rank));
            return v;
        };
        std::array<std::vector<Card>, 4> hands;
        hands[0] = filler(9);
        hands[1] = kingMatchingPile();
        hands[2] = filler(10);
        hands[3] = filler(kJack);

        ca::Engine e { r };
        e.newGameFromStock(canastaStock(hands, 0, spare(), cd(Suit::Spades, kKing)), 0);
        ca::Ai first { ca::Level::Expert };
        e.drawFromStock();
        first.playAndDiscard(e);
        check(e.pile().back().rank != kKing,
              "canasta: inside the first round the computer stops reading the pile for "
              "safety, because there is no danger to read");

        // Same position, rule off. Now the pile can be taken, the reading means
        // something again, and the king goes — which is what stops the check
        // above passing on a computer that never throws a king anyway.
        ca::Engine plain;
        plain.newGameFromStock(canastaStock(hands, 0, spare(), cd(Suit::Spades, kKing)), 0);
        ca::Ai second { ca::Level::Expert };
        plain.drawFromStock();
        second.playAndDiscard(plain);
        check(plain.pile().back().rank == kKing,
              "canasta: with the pile live it throws the rank the others have already "
              "let go of");
    }

    // And the same seat, same hand, with the rule off: the block is worth
    // something again, so the black three goes. Without this half the check
    // above passes on a computer that simply never throws a black three.
    for (ca::Level level : { ca::Level::Medium, ca::Level::Hard, ca::Level::Expert }) {
        std::array<std::vector<Card>, 4> hands;
        hands[0] = filler(9);
        hands[1] = handWithBlackThree();
        hands[2] = filler(10);
        hands[3] = filler(kJack);

        ca::Engine plain;
        plain.newGameFromStock(canastaStock(hands, 0, spare(), cd(Suit::Diamonds, kAce)), 0);
        ca::Ai ai { level };
        plain.drawFromStock();
        ai.playAndDiscard(plain);
        check(ca::isBlackThree(plain.pile().back()),
              "canasta: with the pile live again it throws the black three to block it");
    }
}

void canastaLeastDamagingDiscard()
{
    const auto meldOf = [](int rank, int n) {
        ca::Meld m;
        m.rank = rank;
        for (int i = 0; i < n; ++i)
            m.cards.push_back(cd(i % 2 == 0 ? Suit::Spades : Suit::Hearts, rank));
        return m;
    };
    const ca::Rules r = ca::Rules::classic();

    // Three melds on the other side: three fours, six fives, five sevens.
    ca::Team them;
    them.melds.push_back(meldOf(4, 3));
    them.melds.push_back(meldOf(5, 6));
    them.melds.push_back(meldOf(7, 5));

    const double four = ca::discardRisk(them, 4, 20, false, r);
    const double five = ca::discardRisk(them, 5, 20, false, r);
    const double seven = ca::discardRisk(them, 7, 20, false, r);
    check(four < seven && seven < five,
          "canasta: the least damaging throw is the meld with furthest to go");
    check(ca::discardRisk(them, 9, 20, false, r) == 0.0,
          "canasta: a rank they have not melded costs nothing to throw");
    check(ca::discardRisk(them, 5, 20, true, r) == 0.0,
          "canasta: a frozen pile needs a pair, so even their best meld is safe to feed");
    // The bigger the pile the more it costs to hand over, whatever the meld.
    check(ca::discardRisk(them, 4, 40, false, r) > four,
          "canasta: and a bigger pile costs more to hand over");

    // Once a canasta has closed the rank against them it is the safest card there is.
    ca::Rules safe = r;
    safe.canastaMakesRankSafe = true;
    ca::Team closed;
    closed.melds.push_back(meldOf(6, 7));
    check(ca::discardRisk(closed, 6, 20, false, safe) < 0.0,
          "canasta: a rank they have closed is the safest throw in the hand");
    check(ca::discardRisk(closed, 6, 20, false, r) > 0.0,
          "canasta: without that house rule it still hands them the pile");
}

// Playing for the minus, against being fed (GHUB-0099 and GHUB-0100). They are
// one judgement written as two numbers, and both come back in POINTS so that
// Ai::closingOut can weigh them against each other rather than order them: a
// minus on the table argues for ending the hand now, a pack that keeps coming
// back argues for staying in it. Checked here on hand-built positions, the way
// discardRisk and handScoreFor already are.
void canastaMinusAgainstMilking()
{
    const auto meldOf = [](int rank, int n) {
        ca::Meld m;
        m.rank = rank;
        for (int i = 0; i < n; ++i)
            m.cards.push_back(cd(i % 2 == 0 ? Suit::Spades : Suit::Hearts, rank));
        return m;
    };
    const ca::Rules classic = ca::Rules::classic();
    ca::Rules house = classic;
    house.canastaNeededToScore = true;

    // Five kings and a red three showing, and no canasta to protect them.
    ca::Team theirs;
    theirs.opened = true;
    theirs.melds.push_back(meldOf(kKing, 5));
    theirs.redThrees.push_back(cd(Suit::Hearts, 3));

    check(ca::minusOnOffer(theirs, classic) == 0,
          "canasta: with the minus rule off there is nothing on offer, however much they show");
    check(ca::minusOnOffer(theirs, house) == 2 * (50 + 100),
          "canasta: with it on, every point they show is worth two to us");
    check(ca::minusOnOffer(theirs, house) == 3 * house.goingOutBonus,
          "canasta: which here is three times the bonus going out used to be priced at");

    ca::Team safe = theirs;
    safe.melds.push_back(meldOf(7, 7));
    check(safe.hasCanasta(house), "canasta: once they have a canasta down");
    check(ca::minusOnOffer(safe, house) == 0, "canasta: the minus is off the table");

    // An unopened side is docked its red threes whatever happens, so only the
    // melds swing — there is nothing to win in the threes.
    ca::Team unopened = theirs;
    unopened.opened = false;
    check(ca::minusOnOffer(unopened, house) == 2 * 50,
          "canasta: and an unopened side only swings by its melds");

    // Being fed. Our side has nines down, so every nine thrown into the pack is
    // one we can take it on.
    ca::Team mine;
    mine.opened = true;
    mine.melds.push_back(meldOf(9, 3));

    const auto packOf = [](int nines, int queens) {
        std::vector<Card> v;
        for (int i = 0; i < nines; ++i)
            v.push_back(cd(Suit::Clubs, 9));
        for (int i = 0; i < queens; ++i)
            v.push_back(cd(Suit::Clubs, kQueen));
        return v;
    };
    const std::vector<Card> fed = packOf(4, 8);
    const std::vector<Card> starved = packOf(1, 11);
    const std::vector<Card> thin = packOf(5, 0);
    const std::vector<Card> nothing;
    const std::vector<Card> noPair { cd(Suit::Spades, 4), cd(Suit::Hearts, 5),
                                     cd(Suit::Clubs, 6) };
    const std::vector<Card> aPair { cd(Suit::Spades, kQueen), cd(Suit::Hearts, kQueen) };
    const std::vector<Card> twoWilds { cd(Suit::Spades, 2), cd(Suit::Hearts, 2) };

    check(ca::packWorthStayingFor(thin, noPair, mine, false, classic) == 0,
          "canasta: a thin pack is not worth staying in for, however takeable");
    check(ca::packWorthStayingFor(starved, noPair, mine, false, classic) == 0,
          "canasta: nor one we have almost none of down");
    check(ca::packWorthStayingFor(fed, noPair, mine, false, classic) > 0,
          "canasta: a pack we have a quarter of melded keeps feeding us");
    check(ca::packWorthStayingFor(fed, noPair, mine, false, classic)
              == 12 * classic.highCardValue,
          "canasta: and it is worth its points, so it can be weighed against a minus");

    // Frozen wants two naturals out of hand, so it is only coming back if we
    // are holding the pair that takes it.
    check(ca::packWorthStayingFor(fed, noPair, mine, true, classic) == 0,
          "canasta: frozen against us with no pair, the pack is not coming back");
    check(ca::packWorthStayingFor(fed, aPair, mine, true, classic) > 0,
          "canasta: unless we are holding a pair, which is what takes a frozen pack");
    check(ca::packWorthStayingFor(fed, twoWilds, mine, true, classic) == 0,
          "canasta: and two wild cards are not that pair, since it wants naturals");

    // An unopened side is in the frozen position whether or not anyone froze it.
    ca::Team unopenedMine = mine;
    unopenedMine.opened = false;
    check(ca::packWorthStayingFor(fed, noPair, unopenedMine, false, classic) == 0,
          "canasta: an unopened side is in the same position as a frozen pack");
    check(ca::packWorthStayingFor(nothing, aPair, mine, false, classic) == 0,
          "canasta: and an empty pack is worth nothing at all");
}

// Frozen and unfrozen, from identical positions. The only difference between
// the two runs is whether seat 1 threw a wild card or an ordinary one.
// GHUB-0020. Four separate bugs on 2026-08-11 were positions where a take the
// player could see was legal got REFUSED, all in the same corner: where wild
// cards go. Every one passed the suite, because the suite checked positions
// somebody had thought of.
//
// So this thinks of none. It builds the same reachable position several hundred
// times over -- seat 3 on its draw, its side already opened, a known card on
// top -- and randomises the two things those bugs lived in: how many naturals
// of the top rank the hand holds, and how many wild cards sit beside them.
//
// The oracles are taken from the RULES, never from validateTake, which is the
// whole point: an oracle written by reading the code under test agrees with its
// bugs. Two of them are unconditional at this position and need no arithmetic
// at all -- two naturals of the top rank always take the pile, and a natural
// plus a wild takes it exactly when the pile is not frozen. The rest are
// properties the engine owes itself whatever the rules say.
//
// The position is narrowed on purpose so those two sentences stay true without
// qualification. The side has already opened, so no opening minimum applies;
// the top card is a plain natural, so no three and no wild changes the rules;
// and the top rank is never an ace, because the opening meld IS aces and a side
// holding a meld of the top rank can take the pile by extending it.
void canastaTakeLegalityIsNotImagined()
{
    // Fixed seed: a randomised check that cannot be re-run on the position that
    // failed is a bug report nobody can act on.
    std::mt19937 rng(20260906);
    const std::vector<int> topRanks { 4, 5, 6, 7, 8, 10, kJack, kQueen, kKing };
    const std::vector<Suit> suits { Suit::Spades, Suit::Hearts, Suit::Clubs, Suit::Diamonds };

    int positions = 0;
    int pairCases = 0;
    int wildCases = 0;
    int subsetsTried = 0;
    QStringList refusedALegalPair;
    QStringList gotTheWildRuleWrong;
    QStringList atAllDisagrees;
    QStringList brokeItsPromise;
    QStringList movedOnARefusal;

    const auto blob = [](const ca::Engine& e) {
        QByteArray out;
        QDataStream stream(&out, QIODevice::WriteOnly);
        e.save(stream);
        return out;
    };

    for (int trial = 0; trial < 300; ++trial) {
        const int top = topRanks[rng() % topRanks.size()];
        const bool freeze = (rng() % 2) == 0;
        const int wantNaturals = int(rng() % 3);  // 0, 1 or 2 of the top rank
        const int wantWilds = int(rng() % 3);

        std::array<std::vector<Card>, 4> hands;
        hands[0] = filler(kQueen);
        // Seat 1 opens with four aces, then throws a two to freeze or a four
        // not to. Its partner is seat 3, so seat 3's side is the opened one.
        hands[1] = { cd(Suit::Spades, kAce),  cd(Suit::Hearts, kAce),
                     cd(Suit::Clubs, kAce),   cd(Suit::Diamonds, kAce),
                     cd(Suit::Spades, 2),     cd(Suit::Clubs, 4),
                     cd(Suit::Clubs, 5),      cd(Suit::Clubs, 6),
                     cd(Suit::Clubs, 8),      cd(Suit::Spades, 9),
                     cd(Suit::Spades, kJack) };
        // Seat 2 holds the card that ends up on top.
        hands[2] = filler(kKing);
        hands[2][0] = cd(Suit::Diamonds, top);

        // Seat 3's hand is the randomised one. Threes are kept out of it
        // entirely: a red three is melded on the deal and would change the hand
        // underneath the check.
        std::vector<Card> mine;
        std::vector<Card> naturalsOfTop;
        std::vector<Card> myWilds;
        for (int i = 0; i < wantNaturals; ++i) {
            const Card c = cd(suits[std::size_t(i)], top);
            naturalsOfTop.push_back(c);
            mine.push_back(c);
        }
        for (int i = 0; i < wantWilds; ++i) {
            const Card c = (rng() % 2 == 0) ? joker(i % 2 == 0) : cd(suits[std::size_t(i)], 2);
            myWilds.push_back(c);
            mine.push_back(c);
        }
        while (mine.size() < 11) {
            const int rank = topRanks[rng() % topRanks.size()];
            if (rank == top)
                continue;  // only the two above decide how many of the top rank there are
            mine.push_back(cd(suits[rng() % suits.size()], rank));
        }
        hands[3] = mine;

        ca::Engine e;
        e.newGameFromStock(canastaStock(hands, 0, spare(), cd(Suit::Diamonds, 7)), 0);
        e.drawFromStock();
        const bool opened = e.meldCards({ cd(Suit::Spades, kAce), cd(Suit::Hearts, kAce),
                                          cd(Suit::Clubs, kAce), cd(Suit::Diamonds, kAce) });
        e.discard(freeze ? cd(Suit::Spades, 2) : cd(Suit::Clubs, 4));
        e.drawFromStock();
        e.discard(cd(Suit::Diamonds, top));

        // Only positions that actually arrived are judged. A trial that did not
        // reach the seat is skipped rather than asserted about, and `positions`
        // is what says how many really ran -- a sweep that reaches nothing
        // passes every assertion it makes.
        const bool ready = opened && e.currentSeat() == 3 && e.team(1).opened
            && e.phase() == ca::Engine::Phase::Draw && !e.pile().empty()
            && e.pile().back().rank == top && e.pileFrozen() == freeze;
        if (!ready)
            continue;
        ++positions;

        const QString where = QStringLiteral("trial %1 (top %2, %3, %4 natural, %5 wild)")
                                  .arg(trial).arg(top)
                                  .arg(freeze ? QStringLiteral("frozen") : QStringLiteral("open"))
                                  .arg(wantNaturals).arg(wantWilds);

        // Oracle 1. Two naturals of the top rank take the pile. Always -- this
        // is the one way that a frozen pile does not stop.
        if (naturalsOfTop.size() >= 2) {
            ++pairCases;
            if (!e.canTakePile({ naturalsOfTop[0], naturalsOfTop[1] }))
                refusedALegalPair << where;
        }

        // Oracle 2. A natural plus a wild takes it exactly when the pile is not
        // frozen. That IS what freezing means, so both directions are asserted.
        if (!naturalsOfTop.empty() && !myWilds.empty()) {
            ++wildCases;
            if (e.canTakePile({ naturalsOfTop[0], myWilds[0] }) == freeze)
                gotTheWildRuleWrong << where;
        }

        // Every one-and two-card lay-down from the hand. At this position that
        // is every take there is: the side holds no meld of the top rank, so
        // nothing can be taken by extending, and a bigger lay-down is only ever
        // needed to reach an opening minimum this side has already met.
        bool someSubsetWorks = false;
        const std::vector<Card>& hand = e.hand(3);
        const QByteArray before = blob(e);
        for (std::size_t i = 0; i < hand.size(); ++i) {
            for (std::size_t j = i; j < hand.size(); ++j) {
                std::vector<Card> lay { hand[i] };
                if (j != i)
                    lay.push_back(hand[j]);
                ++subsetsTried;
                const bool says = e.canTakePile(lay);
                someSubsetWorks = someSubsetWorks || says;

                // Property. Asking must not change anything, and doing must
                // agree with saying -- a "can I?" that lies in either direction
                // is the defect whether or not the rule behind it is right.
                ca::Engine copy = e;
                const bool did = copy.takePile(lay);
                if (did != says)
                    brokeItsPromise << where;
                if (!did && blob(copy) != before)
                    movedOnARefusal << where;
            }
        }

        // Property. The engine's own summary of the same question has to match
        // the sweep. canTakePileAtAll is what decides whether a hand can carry
        // on once the stock has gone, so a disagreement here strands a game.
        if (e.canTakePileAtAll() != someSubsetWorks)
            atAllDisagrees << where;
    }

    const auto report = [](const QStringList& bad, const char* what) {
        if (!bad.isEmpty())
            std::printf("        %s: %s%s\n", what,
                        qPrintable(bad.first()),
                        bad.size() > 1
                            ? qPrintable(QStringLiteral(" (+%1 more)").arg(bad.size() - 1))
                            : "");
    };
    std::printf("        %d positions, %d with a natural pair, %d with a natural and a wild, "
                "%d lay-downs tried\n",
                positions, pairCases, wildCases, subsetsTried);
    report(refusedALegalPair, "REFUSED A LEGAL PAIR");
    report(gotTheWildRuleWrong, "WILD RULE WRONG");
    report(atAllDisagrees, "canTakePileAtAll DISAGREES");
    report(brokeItsPromise, "SAID ONE THING AND DID ANOTHER");
    report(movedOnARefusal, "MOVED ON A REFUSAL");

    // Asserted first, because every check below is vacuous over an empty sweep
    // -- and a generator that stops reaching the position is exactly how this
    // check would go quietly useless.
    check(positions > 200, "canasta: the take sweep reached the position it is about");
    check(pairCases > 30 && wildCases > 30,
          "canasta: and reached both of the cases its oracles are about");
    check(refusedALegalPair.isEmpty(), "canasta: two naturals of the top rank always take the pile");
    check(gotTheWildRuleWrong.isEmpty(),
          "canasta: a natural and a wild take it exactly when the pile is not frozen");
    check(atAllDisagrees.isEmpty(), "canasta: canTakePileAtAll agrees with trying every lay-down");
    check(brokeItsPromise.isEmpty(), "canasta: every take it allows succeeds, and no other does");
    check(movedOnARefusal.isEmpty(), "canasta: and a refused take leaves the table untouched");
}

void canastaFrozenPile()
{
    std::array<std::vector<Card>, 4> hands;
    hands[0] = filler(kQueen);
    // Seat 1 opens with four aces, then throws either a two or a four.
    hands[1] = { cd(Suit::Spades, kAce), cd(Suit::Hearts, kAce), cd(Suit::Clubs, kAce),
                 cd(Suit::Diamonds, kAce), cd(Suit::Spades, 2), cd(Suit::Clubs, 4),
                 cd(Suit::Clubs, 5), cd(Suit::Clubs, 6), cd(Suit::Clubs, 8),
                 cd(Suit::Spades, 9), cd(Suit::Spades, kJack) };
    // Seat 2 has a ten to throw and nothing else of interest.
    hands[2] = { cd(Suit::Diamonds, 10), cd(Suit::Spades, kQueen), cd(Suit::Spades, kQueen),
                 cd(Suit::Spades, kQueen), cd(Suit::Hearts, kQueen), cd(Suit::Hearts, kQueen),
                 cd(Suit::Hearts, kQueen), cd(Suit::Clubs, kQueen), cd(Suit::Clubs, kQueen),
                 cd(Suit::Clubs, kQueen), cd(Suit::Diamonds, kQueen) };
    // Seat 3 is seat 1's partner, so its side is already open. Two tens and a
    // joker: enough to take an unfrozen pile, not enough for a frozen one.
    hands[3] = { cd(Suit::Spades, 10), cd(Suit::Hearts, 10), joker(true),
                 cd(Suit::Spades, kJack), cd(Suit::Spades, kJack), cd(Suit::Spades, kJack),
                 cd(Suit::Hearts, kJack), cd(Suit::Hearts, kJack), cd(Suit::Hearts, kJack),
                 cd(Suit::Clubs, kJack), cd(Suit::Clubs, kJack) };

    for (int frozen = 0; frozen < 2; ++frozen) {
        ca::Engine e;
        e.newGameFromStock(canastaStock(hands, 0, spare(), cd(Suit::Diamonds, 9)), 0);

        e.drawFromStock();
        const bool opened = e.meldCards({ cd(Suit::Spades, kAce), cd(Suit::Hearts, kAce),
                                          cd(Suit::Clubs, kAce), cd(Suit::Diamonds, kAce) });
        e.discard(frozen ? cd(Suit::Spades, 2) : cd(Suit::Clubs, 4));
        e.drawFromStock();
        e.discard(cd(Suit::Diamonds, 10));

        // Seat 3 is left on its draw, because taking the pile IS the draw.
        const bool ready = opened && e.currentSeat() == 3 && e.team(1).opened
            && e.phase() == ca::Engine::Phase::Draw && !e.pile().empty()
            && e.pile().back().rank == 10 && e.pileFrozen() == (frozen != 0);
        check(ready, frozen ? "canasta: reached a frozen pile with a ten on top"
                            : "canasta: reached an open pile with a ten on top");

        const std::vector<Card> pair { cd(Suit::Spades, 10), cd(Suit::Hearts, 10) };
        const std::vector<Card> oneAndWild { cd(Suit::Spades, 10), joker(true) };

        check(!e.canTakePile({ cd(Suit::Spades, 10) }),
              frozen ? "canasta: frozen, one card cannot take the pile"
                     : "canasta: open, one card still cannot take the pile");
        check(e.canTakePile(pair) == true,
              frozen ? "canasta: frozen, two matching cards take it"
                     : "canasta: open, two matching cards take it");
        // This is the whole difference freezing makes.
        check(e.canTakePile(oneAndWild) == (frozen == 0),
              frozen ? "canasta: frozen, a card plus a wild is NOT enough"
                     : "canasta: open, a card plus a wild is enough");
    }
}

void canastaWildCardRules()
{
    std::array<std::vector<Card>, 4> hands;
    hands[0] = filler(9);
    hands[1] = { cd(Suit::Spades, kAce), cd(Suit::Hearts, kAce), cd(Suit::Clubs, kAce),
                 cd(Suit::Diamonds, kAce), cd(Suit::Spades, kQueen), cd(Suit::Hearts, kQueen),
                 cd(Suit::Spades, 2), joker(true), cd(Suit::Hearts, 2), cd(Suit::Clubs, 2),
                 cd(Suit::Spades, 3) };
    hands[2] = filler(10);
    hands[3] = filler(kJack);

    ca::Engine e;
    e.newGameFromStock(canastaStock(hands, 0, spare(), cd(Suit::Diamonds, 5)), 0);
    check(e.drawFromStock(), "canasta: seat one draws");

    // A wild card has no rank of its own, so on its own it is not a meld.
    check(!e.canMeldCards({ cd(Suit::Spades, 2) }),
          "canasta: a wild card alone is not a meld");
    // GHUB-0305 (canasta-core-hearts-28): naming the meld as wild cards
    // does not get round Classic's refusal of a meld made of wilds alone.
    check(!e.canMeldCards({ cd(Suit::Spades, 2), joker(true), cd(Suit::Hearts, 2) }, kJoker),
          "canasta: under Classic three wild cards are no meld, even named as one");

    // Across two ranks it is placed rather than refused, and it goes where it
    // is needed: three aces are already a meld, two queens are not.
    check(e.canMeldCards({ cd(Suit::Spades, kAce), cd(Suit::Hearts, kAce),
                           cd(Suit::Clubs, kAce), cd(Suit::Spades, kQueen),
                           cd(Suit::Hearts, kQueen), cd(Suit::Spades, 2) }),
          "canasta: a wild card across two ranks is placed, not refused");

    check(e.meldCards({ cd(Suit::Spades, kAce), cd(Suit::Hearts, kAce), cd(Suit::Clubs, kAce),
                        cd(Suit::Diamonds, kAce) }),
          "canasta: four aces are 80, enough to open on 50");
    // meldOfRank is null when the meld never went down: read it through a guard so
    // a broken meldCards prints a FAIL rather than crashing the binary (GHUB-0339).
    const auto aceMeld = [&e]() { return e.team(1).meldOfRank(kAce); };
    check(aceMeld() != nullptr && aceMeld()->size() == 4, "canasta: the meld holds four");

    check(e.meldCards({ cd(Suit::Spades, 2) }, kAce),
          "canasta: a wild card joins a meld when you say which one");
    check(aceMeld() != nullptr && aceMeld()->size() == 5 && aceMeld()->wilds() == 1,
          "canasta: the wild card landed on the aces");

    check(e.meldCards({ joker(true), cd(Suit::Hearts, 2) }, kAce),
          "canasta: two more wilds bring it to seven");
    check(aceMeld() != nullptr && aceMeld()->isCanasta(e.rules()),
          "canasta: seven cards is a canasta");
    check(aceMeld() != nullptr && !aceMeld()->isNatural(e.rules()),
          "canasta: with three wilds in it, a mixed one");

    check(!e.canMeldCards({ cd(Suit::Clubs, 2) }, kAce),
          "canasta: a meld never holds more than three wild cards");
    check(!e.canMeldCards({ cd(Suit::Spades, kQueen), cd(Suit::Hearts, kQueen) }),
          "canasta: two of a rank is not a meld");
    check(!e.canMeldCards({ cd(Suit::Spades, 3) }),
          "canasta: a black three cannot be melded on an ordinary turn");
}

void canastaRedThrees()
{
    std::array<std::vector<Card>, 4> hands;
    hands[0] = filler(9);
    hands[1] = { cd(Suit::Hearts, 3), cd(Suit::Diamonds, 3), cd(Suit::Clubs, kKing),
                 cd(Suit::Hearts, kKing), cd(Suit::Diamonds, kKing), cd(Suit::Spades, 2),
                 cd(Suit::Clubs, 4), cd(Suit::Clubs, 5), cd(Suit::Clubs, 6), cd(Suit::Clubs, 8),
                 cd(Suit::Spades, 10) };
    hands[2] = filler(10);
    hands[3] = filler(kJack);

    ca::Engine e;
    e.newGameFromStock(canastaStock(hands, 0, spare(), cd(Suit::Diamonds, 9)), 0);

    check(e.team(1).redThrees.size() == 2, "canasta: red threes dealt go down at once");
    check(e.hand(1).size() == 11, "canasta: each is replaced, keeping the hand at eleven");
    check(std::none_of(e.hand(1).begin(), e.hand(1).end(), ca::isRedThree),
          "canasta: no red three is left in a hand");
    check(e.cardsInPlay() == 108, "canasta: placing red threes loses no cards");

    // A red three can never be thrown away -- and it never reaches a hand to be:
    // one drawn goes down at once and is replaced. (canDiscard() answering no to
    // a card that is not held proved nothing, so what is checked is the draw;
    // load() refuses a hand holding one, so the discard rule itself has no way
    // in -- GHUB-0341, tests-18.) The next draw off the stock is a red three.
    {
        std::array<std::vector<Card>, 4> hands2;
        hands2[0] = filler(9);
        hands2[1] = filler(kJack);
        hands2[2] = filler(10);
        hands2[3] = filler(kQueen);
        std::vector<Card> below = spare();
        below.back() = cd(Suit::Hearts, 3);
        ca::Engine d;
        d.newGameFromStock(canastaStock(hands2, 0, below, cd(Suit::Diamonds, 9)), 0);
        const std::size_t down = d.team(d.currentSeat() % 2 == 0 ? 0 : 1).redThrees.size();
        const int seat = d.currentSeat();
        check(d.drawFromStock(), "canasta: a draw whose top card is a red three goes through");
        check(d.team(seat % 2).redThrees.size() == down + 1
                  && std::none_of(d.hand(seat).begin(), d.hand(seat).end(), ca::isRedThree)
                  && !d.canDiscard(cd(Suit::Hearts, 3)),
              "canasta: a red three is laid down at once, never held, so never discardable");
    }
    check(e.drawFromStock(), "canasta: the dealt table draws on");
}

void canastaGoingOut()
{
    // Seven kings is both the opening and the canasta; four fours and the drawn
    // card are what is left to clear.
    std::array<std::vector<Card>, 4> hands;
    hands[0] = filler(9);
    hands[1] = { cd(Suit::Spades, kKing), cd(Suit::Hearts, kKing), cd(Suit::Clubs, kKing),
                 cd(Suit::Diamonds, kKing), cd(Suit::Spades, kKing), cd(Suit::Hearts, kKing),
                 cd(Suit::Clubs, kKing), cd(Suit::Spades, 4), cd(Suit::Hearts, 4),
                 cd(Suit::Clubs, 4), cd(Suit::Diamonds, 4) };
    hands[2] = filler(10);
    hands[3] = filler(kJack);

    ca::Engine e;
    e.newGameFromStock(canastaStock(hands, 0, spare(), cd(Suit::Diamonds, 9)), 0);
    check(e.drawFromStock(), "canasta: seat one draws");

    check(e.meldCards({ cd(Suit::Spades, kKing), cd(Suit::Hearts, kKing), cd(Suit::Clubs, kKing),
                        cd(Suit::Diamonds, kKing), cd(Suit::Spades, kKing),
                        cd(Suit::Hearts, kKing), cd(Suit::Clubs, kKing) }),
          "canasta: seven kings go down in one opening");
    check(e.team(1).hasCanasta(e.rules()), "canasta: that is a canasta");

    check(e.meldCards({ cd(Suit::Spades, 4), cd(Suit::Hearts, 4), cd(Suit::Clubs, 4),
                        cd(Suit::Diamonds, 4) }),
          "canasta: the fours go down too");
    check(e.hand(1).size() == 1, "canasta: one card left in hand");
    check(e.discard(e.hand(1).front()), "canasta: discarding the last card goes out");
    check(e.phase() == ca::Engine::Phase::HandOver || e.phase() == ca::Engine::Phase::GameOver,
          "canasta: going out ends the hand");
    check(e.wentOutSeat() == 1, "canasta: the seat that went out is recorded");
    check(e.wasConcealed(), "canasta: laying the whole hand down in one turn is concealed");
    check(e.team(1).handScore > e.team(0).handScore,
          "canasta: the side that went out beat the side left holding cards");
    check(e.cardsInPlay() == 108, "canasta: the pack survived the whole hand");

    // Without a canasta you may not strip your hand to one card either: there
    // would be nothing legal left to do with it.
    std::array<std::vector<Card>, 4> poor = hands;
    poor[1] = { cd(Suit::Spades, kKing), cd(Suit::Hearts, kKing), cd(Suit::Clubs, kKing),
                cd(Suit::Spades, kQueen), cd(Suit::Hearts, kQueen), cd(Suit::Clubs, kQueen),
                cd(Suit::Spades, 5), cd(Suit::Hearts, 5), cd(Suit::Clubs, 5),
                cd(Suit::Diamonds, 5), cd(Suit::Spades, 5) };
    ca::Engine p;
    p.newGameFromStock(canastaStock(poor, 0, spare(), cd(Suit::Diamonds, 9)), 0);
    check(p.drawFromStock(), "canasta: seat one draws");
    check(p.meldCards({ cd(Suit::Spades, kKing), cd(Suit::Hearts, kKing), cd(Suit::Clubs, kKing),
                        cd(Suit::Spades, kQueen), cd(Suit::Hearts, kQueen),
                        cd(Suit::Clubs, kQueen) }),
          "canasta: kings and queens are 60, enough to open");
    check(!p.canMeldCards({ cd(Suit::Spades, 5), cd(Suit::Hearts, 5), cd(Suit::Clubs, 5),
                            cd(Suit::Diamonds, 5), cd(Suit::Spades, 5) }),
          "canasta: without a canasta you must keep a card to discard");
}

// Full games at every level, all four seats on autopilot. This is the check
// that matters: it proves the rules never deadlock, never lose a card, and
// always reach a winner.
void canastaFullGames()
{
    const ca::Level levels[3] = { ca::Level::Easy, ca::Level::Medium, ca::Level::Hard };
    const char* names[3] = { "easy", "medium", "hard" };

    for (int li = 0; li < 3; ++li) {
        int completed = 0;
        int hands = 0;
        int canastas = 0;
        int concealed = 0;
        long turns = 0;
        int worstHandTurns = 0;

        for (int game = 0; game < 6; ++game) {
            ca::Engine e;
            std::array<ca::Ai, ca::kSeats> ai { ca::Ai { levels[li] }, ca::Ai { levels[li] },
                                                ca::Ai { levels[li] }, ca::Ai { levels[li] } };
            for (int s = 0; s < ca::kSeats; ++s)
                ai[std::size_t(s)].seed(unsigned(game * 97 + s * 13 + li));
            e.newGame(unsigned(game * 7919 + li));

            bool sane = true;
            int handTurns = 0;
            // Generous ceiling: a real game is a few hundred turns, so this only
            // ever trips on a rule that has stopped making progress.
            for (long guard = 0; guard < 40000; ++guard) {
                if (e.phase() == ca::Engine::Phase::GameOver)
                    break;
                if (e.phase() == ca::Engine::Phase::HandOver) {
                    ++hands;
                    worstHandTurns = std::max(worstHandTurns, handTurns);
                    handTurns = 0;
                    for (int t = 0; t < ca::kTeams; ++t)
                        for (const ca::Meld& m : e.team(t).melds)
                            if (m.isCanasta(e.rules()))
                                ++canastas;
                    if (e.wasConcealed())
                        ++concealed;
                    e.nextHand();
                    continue;
                }
                if (e.cardsInPlay() != 108) {
                    sane = false;
                    break;
                }
                const int seat = e.currentSeat();
                ai[std::size_t(seat)].draw(e);
                if (e.phase() == ca::Engine::Phase::Play)
                    ai[std::size_t(seat)].playAndDiscard(e);
                // A turn must either finish or end the hand; if the seat has not
                // changed and we are still mid-turn, nothing is progressing.
                if (e.phase() == ca::Engine::Phase::Play && e.currentSeat() == seat) {
                    sane = false;
                    break;
                }
                ++turns;
                ++handTurns;
            }

            if (!sane)
                break;
            if (e.phase() == ca::Engine::Phase::GameOver) {
                ++completed;
                const int w = e.winner();
                if (w < 0 || e.team(w).score < e.rules().targetScore)
                    completed = -1000;
            }
        }

        std::printf("      %-6s %d/6 games finished, %d hands, %ld turns, %d canastas, "
                    "%d concealed, longest hand %d turns\n",
                    names[li], completed, hands, turns, canastas, concealed, worstHandTurns);
        check(completed == 6, "canasta: every game reaches a winner over the target");
        check(canastas > 0, "canasta: canastas actually get built");
    }
}

// The three levels have to be three strengths, not three labels. Hard and Easy
// play a match; Canasta carries a lot of luck, so the bar is only that Hard
// comes out ahead over a run of games.
// One level against another over a run of games. Canasta carries a lot of luck,
// so the bar is a clear majority rather than a clean sweep, and the margin is
// printed because it says more than the win count does.
int canastaMatch(ca::Level strong, ca::Level weak, const char* what, int games)
{
    int wins = 0;
    long margin = 0;

    for (int game = 0; game < games; ++game) {
        ca::Engine e;
        // Team 0 (seats 0 and 2) plays the stronger level; team 1 the weaker.
        std::array<ca::Ai, ca::kSeats> ai { ca::Ai { strong }, ca::Ai { weak },
                                            ca::Ai { strong }, ca::Ai { weak } };
        for (int s = 0; s < ca::kSeats; ++s)
            ai[std::size_t(s)].seed(unsigned(game * 31 + s));
        e.newGame(unsigned(game * 104729 + 7));

        for (long guard = 0; guard < 40000; ++guard) {
            if (e.phase() == ca::Engine::Phase::GameOver)
                break;
            if (e.phase() == ca::Engine::Phase::HandOver) {
                e.nextHand();
                continue;
            }
            const int seat = e.currentSeat();
            ai[std::size_t(seat)].draw(e);
            if (e.phase() == ca::Engine::Phase::Play)
                ai[std::size_t(seat)].playAndDiscard(e);
        }
        if (e.winner() == 0)
            ++wins;
        margin += e.team(0).score - e.team(1).score;
    }

    std::printf("      %s: won %d of %d, average margin %+ld\n", what, wins, games,
                margin / games);
    return wins;
}

// Whether the level that is supposed to be stronger has gone BACKWARDS: more
// than two standard deviations below an even split. Wins over `games` even
// matches vary by sqrt(games)/2, so two of those is sqrt(games).
//
// This is a deliberately weak claim, and it is the strongest one the top of the
// ladder can support — see canastaLevelsDiffer.
bool notTheWeakerPlayer(int wins, int games)
{
    return double(wins) >= double(games) / 2.0 - std::sqrt(double(games));
}

void canastaLevelsDiffer()
{
    // The ladder has to be a ladder. Each rung is checked against the one below
    // it, because a level that is only a label is worse than no level at all —
    // this is how Hard was found to be WEAKER than Medium, which is what a
    // player moving up to it would have run into.
    //
    // What it may CLAIM is bounded by what it can measure, and the top of the
    // ladder is close. Measured 2026-08-24 (GHUB-0110): Expert beats Hard by
    // about 1.75 points of win rate — 621 of 1200 games — which would need some
    // 3300 games to stand at two sigma and clears a bare majority at 240 as much
    // by luck as by strength. Asking for that majority made this check fail a
    // rules-CORRECT change (GHUB-0104) and a rules-WRONG one (GHUB-0101)
    // identically, and a check that cannot tell those apart is not measuring the
    // change, it is measuring the noise.
    //
    // So the top two rungs assert only that the stronger level has not fallen
    // behind. What a single new judgement actually DOES is locked by a
    // hand-built position instead — canastaAiHoldsWhileFrozen and
    // canastaFirstRoundSafeThrow are the pattern — which says why the play is
    // right rather than whether it got lucky. Owner's call, 2026-08-24.
    //
    // The two rungs against Easy keep the stricter claim. They win by miles, so
    // the sample carries it, and a level that has decayed to Easy still reddens.
    check(canastaMatch(ca::Level::Medium, ca::Level::Easy, "medium v easy", 24) * 2 > 24,
          "canasta: medium beats easy");
    check(canastaMatch(ca::Level::Hard, ca::Level::Easy, "hard v easy", 24) * 2 > 24,
          "canasta: hard beats easy");
    check(notTheWeakerPlayer(canastaMatch(ca::Level::Hard, ca::Level::Medium, "hard v medium", 120),
                             120),
          "canasta: hard has not fallen behind medium");
    check(notTheWeakerPlayer(canastaMatch(ca::Level::Expert, ca::Level::Hard, "expert v hard", 240),
                             240),
          "canasta: expert has not fallen behind hard");
}

// Two rule sets, because the owner's family plays its own. A house set has to
// drive the engine as well as the classic one does.
// GHUB-0019. The panel that tells a player which rules are in force is only
// worth opening if it names ALL of them, and rulesInForce() is forty near
// identical lines -- exactly the shape where a copy-paste reads the wrong
// field and nothing notices.
//
// So every field is changed on its own, and each must add exactly one line.
// A field with no sentence adds none; a sentence wired to the wrong field
// adds none when its own field moves. `name` is deliberately absent: it is
// the set's label, not a rule.
//
// A field added to Rules and to neither this list nor rulesInForce() is still
// invisible -- C++ cannot enumerate a struct. Adding one here is the step that
// makes the omission fail loudly, so add it here first.
void canastaRulesInForceNamesEveryRule()
{
    const ca::Rules classic = ca::Rules::classic();
    check(ca::rulesInForce(classic).isEmpty(),
          "canasta: Classic differs from Classic in nothing, so it names nothing");

    int covered = 0;
    QStringList missed;
    const auto onlyChange = [&](const char* field, const ca::Rules& changed) {
        ++covered;
        const QStringList named = ca::rulesInForce(changed);
        if (named.size() != 1)
            missed << QString::fromUtf8(field);
    };
    const auto withInt = [&](const char* field, int ca::Rules::*member, int to) {
        ca::Rules r = classic;
        r.*member = to;
        onlyChange(field, r);
    };
    const auto withFlag = [&](const char* field, bool ca::Rules::*member) {
        ca::Rules r = classic;
        r.*member = !(classic.*member);
        onlyChange(field, r);
    };

    withInt("targetScore", &ca::Rules::targetScore, 1500);
    withInt("handSize", &ca::Rules::handSize, 13);
    withInt("decks", &ca::Rules::decks, 3);
    withInt("jokers", &ca::Rules::jokers, 6);
    withInt("canastaSize", &ca::Rules::canastaSize, 6);
    withInt("minMeldSize", &ca::Rules::minMeldSize, 4);
    withInt("maxWildsPerMeld", &ca::Rules::maxWildsPerMeld, 2);
    withInt("minNaturalsPerMeld", &ca::Rules::minNaturalsPerMeld, 3);
    withInt("openMinBelowZero", &ca::Rules::openMinBelowZero, 20);
    withInt("openMinUnder1500", &ca::Rules::openMinUnder1500, 30);
    withInt("openMinUnder3000", &ca::Rules::openMinUnder3000, 100);
    withInt("openMinAbove3000", &ca::Rules::openMinAbove3000, 150);
    withInt("redThreeValue", &ca::Rules::redThreeValue, 200);
    withInt("allRedThreesValue", &ca::Rules::allRedThreesValue, 1000);
    withInt("naturalCanastaBonus", &ca::Rules::naturalCanastaBonus, 400);
    withInt("mixedCanastaBonus", &ca::Rules::mixedCanastaBonus, 250);
    withInt("goingOutBonus", &ca::Rules::goingOutBonus, 150);
    withInt("concealedGoingOutBonus", &ca::Rules::concealedGoingOutBonus, 300);
    withInt("jokerValue", &ca::Rules::jokerValue, 40);
    withInt("wildTwoValue", &ca::Rules::wildTwoValue, 25);
    withInt("aceValue", &ca::Rules::aceValue, 15);
    withInt("highCardValue", &ca::Rules::highCardValue, 15);
    withInt("lowCardValue", &ca::Rules::lowCardValue, 10);
    withInt("blackThreeValue", &ca::Rules::blackThreeValue, 10);

    withFlag("requireCanastaToGoOut", &ca::Rules::requireCanastaToGoOut);
    withFlag("goingOutNeedsADiscard", &ca::Rules::goingOutNeedsADiscard);
    withFlag("blackThreeBlocksPile", &ca::Rules::blackThreeBlocksPile);
    withFlag("wildCardMeldsAllowed", &ca::Rules::wildCardMeldsAllowed);
    withFlag("unfrozenPileTakeableWithWild", &ca::Rules::unfrozenPileTakeableWithWild);
    withFlag("unfrozenPileTakeableByExtending", &ca::Rules::unfrozenPileTakeableByExtending);
    withFlag("pileFrozenUntilOpened", &ca::Rules::pileFrozenUntilOpened);
    withFlag("wildsFewerThanNaturals", &ca::Rules::wildsFewerThanNaturals);
    withFlag("canastaNeededToScore", &ca::Rules::canastaNeededToScore);
    withFlag("canastaMakesRankSafe", &ca::Rules::canastaMakesRankSafe);
    withFlag("noMeldingFirstRound", &ca::Rules::noMeldingFirstRound);
    withFlag("pileMeldCountsToOpen", &ca::Rules::pileMeldCountsToOpen);
    withFlag("deadHandIfNobodyGoesOut", &ca::Rules::deadHandIfNobodyGoesOut);
    withFlag("bothReachingTargetIsADraw", &ca::Rules::bothReachingTargetIsADraw);
    withFlag("freezeCardMakesATee", &ca::Rules::freezeCardMakesATee);
    withFlag("canastasStackOnRedThrees", &ca::Rules::canastasStackOnRedThrees);

    if (!missed.isEmpty())
        std::printf("        NOT NAMED: %s\n", qPrintable(missed.join(QStringLiteral(", "))));
    std::printf("        rules covered: %d\n", covered);
    check(missed.isEmpty(), "canasta: every rule in force is named, and named by its own field");

    // The House set the app ships. Read here rather than described, because a
    // count would go stale the next time a house default changes.
    ca::Rules house = classic;
    house.canastaNeededToScore = true;
    house.noMeldingFirstRound = true;
    house.goingOutNeedsADiscard = true;
    house.bothReachingTargetIsADraw = true;
    house.deadHandIfNobodyGoesOut = true;
    house.freezeCardMakesATee = true;
    house.canastasStackOnRedThrees = true;
    const QStringList named = ca::rulesInForce(house);
    check(named.size() == 7, "canasta: a House set with seven changes names seven rules");
    for (const QString& line : named)
        std::printf("        %s\n", qPrintable(line));
}

void canastaHouseRules()
{
    ca::Rules house;
    house.name = QStringLiteral("House");
    house.targetScore = 1500;
    house.handSize = 13;
    house.canastaSize = 6;
    house.openMinUnder1500 = 30;
    house.naturalCanastaBonus = 400;
    house.mixedCanastaBonus = 250;
    house.blackThreeBlocksPile = false;
    house.requireCanastaToGoOut = false;

    ca::Engine e { house };
    e.newGame(4242);
    check(e.rules().handSize == 13, "canasta: a house rule set is what gets dealt");
    check(e.hand(0).size() == 13, "canasta: thirteen cards each when the house says so");
    check(e.openRequirement(0) == 30, "canasta: the house opening minimum is used");
    check(e.cardsInPlay() == 108, "canasta: the pack is still whole");

    std::array<ca::Ai, ca::kSeats> ai { ca::Ai { ca::Level::Medium }, ca::Ai { ca::Level::Medium },
                                        ca::Ai { ca::Level::Medium }, ca::Ai { ca::Level::Medium } };
    bool finished = false;
    for (long guard = 0; guard < 40000 && !finished; ++guard) {
        if (e.phase() == ca::Engine::Phase::GameOver) {
            finished = true;
            break;
        }
        if (e.phase() == ca::Engine::Phase::HandOver) {
            e.nextHand();
            continue;
        }
        if (e.cardsInPlay() != 108)
            break;
        const int seat = e.currentSeat();
        ai[std::size_t(seat)].draw(e);
        if (e.phase() == ca::Engine::Phase::Play)
            ai[std::size_t(seat)].playAndDiscard(e);
    }
    check(finished, "canasta: a full game plays out under house rules too");

    // Six-card canastas, because the house said six.
    ca::Meld six { kKing, { cd(Suit::Spades, kKing), cd(Suit::Hearts, kKing),
                            cd(Suit::Clubs, kKing), cd(Suit::Diamonds, kKing),
                            cd(Suit::Spades, kKing), cd(Suit::Hearts, kKing) } };
    check(six.isCanasta(house), "canasta: a house canasta is whatever size the house says");
    check(!six.isCanasta(ca::Rules::classic()), "canasta: and the classic rules still want seven");
}

// A meld has to be readable at a glance, so wild cards go to the front of it
// wherever they arrive from. Nothing in the rules depends on the order, which
// is why this is checked on the meld rather than on the painting.
void canastaMeldOrder()
{
    std::array<std::vector<Card>, 4> hands;
    hands[0] = filler(9);
    // Seat 1 opens with four aces, then adds a joker and a two to them.
    hands[1] = { cd(Suit::Spades, kAce), cd(Suit::Hearts, kAce), cd(Suit::Clubs, kAce),
                 cd(Suit::Diamonds, kAce), joker(true), cd(Suit::Spades, 2),
                 cd(Suit::Clubs, 5), cd(Suit::Clubs, 8), cd(Suit::Spades, kJack),
                 cd(Suit::Hearts, kJack), cd(Suit::Clubs, kQueen) };
    hands[2] = filler(10);
    hands[3] = filler(kKing);

    ca::Engine e;
    e.newGameFromStock(canastaStock(hands, 0, spare(), cd(Suit::Diamonds, 9)), 0);
    e.drawFromStock();
    check(e.meldCards({ cd(Suit::Spades, kAce), cd(Suit::Hearts, kAce), cd(Suit::Clubs, kAce),
                        cd(Suit::Diamonds, kAce) }),
          "canasta: four aces go down");
    check(e.meldCards({ joker(true), cd(Suit::Spades, 2) }, kAce),
          "canasta: a joker and a two join them");

    const ca::Meld* m = e.team(1).meldOfRank(kAce);
    const bool built = m != nullptr && m->size() == 6;
    check(built, "canasta: the aces meld is six cards");
    if (built) {
        check(isJoker(m->cards[0]), "canasta: the joker is at the front of the meld");
        check(m->cards[1].rank == 2, "canasta: then the two");
        check(m->cards[2].rank == kAce && m->cards[5].rank == kAce,
              "canasta: and the real cards follow");
    }
}

// The computer opening. Reported from a game where the other side needed only
// 50 and sat on it for a whole hand: the opening was built one rank at a time
// and without regard to the house rule on wild cards, so anything that had to
// be assembled from a complete meld plus a wild-boosted pair never went down —
// and what it did build was refused by the engine, silently, every turn.
void canastaAiOpens()
{
    std::array<std::vector<Card>, 4> hands;
    hands[0] = filler(9);
    // Three fours are 15 and a pair of queens with a two is 40. Neither opens
    // 50 alone; together they are 55.
    hands[1] = { cd(Suit::Spades, 4),  cd(Suit::Hearts, 4), cd(Suit::Diamonds, 4),
                 cd(Suit::Spades, kQueen), cd(Suit::Hearts, kQueen), cd(Suit::Clubs, 2),
                 cd(Suit::Spades, 6),  cd(Suit::Hearts, 7), cd(Suit::Diamonds, 8),
                 cd(Suit::Clubs, 10),  cd(Suit::Spades, kJack) };
    hands[2] = filler(5);
    hands[3] = filler(kKing);

    for (int strict = 0; strict < 2; ++strict) {
        ca::Rules r = ca::Rules::classic();
        // The rule that broke it: a pair may take one wild card, not two.
        r.wildsFewerThanNaturals = strict != 0;
        ca::Engine e { r };
        e.newGameFromStock(canastaStock(hands, 0, spare(), cd(Suit::Diamonds, 9)), 0);

        ca::Ai ai { ca::Level::Medium };
        e.drawFromStock();
        ai.playAndDiscard(e);

        check(e.team(1).opened,
              strict ? "canasta: the computer opens by combining, under the house rule"
                     : "canasta: the computer opens by combining");
        const ca::Meld* fours = e.team(1).meldOfRank(4);
        const ca::Meld* queens = e.team(1).meldOfRank(kQueen);
        check(fours != nullptr && queens != nullptr,
              "canasta: laying the fours and the queens down together");
        if (queens != nullptr)
            check(queens->wilds() == 1, "canasta: with the wild card on the pair that needed it");
    }
}

// Opening AND taking the pile in one move, with the wild cards needed by the
// ranks going down beside the take rather than by the take itself. Reported
// from a real hand: a seven on the pile, two sevens in hand — already a meld —
// and 120 of queens, eights and wilds that the game refused, because a take
// handed every wild to the top card's rank whether it needed them or not.
void canastaTakeAndOpenTogether()
{
    std::array<std::vector<Card>, 4> hands;
    hands[0] = filler(9);
    // Seat 1 has a seven to throw.
    hands[1] = { cd(Suit::Spades, 7), cd(Suit::Clubs, kKing), cd(Suit::Hearts, kKing),
                 cd(Suit::Diamonds, kKing), cd(Suit::Spades, kKing), cd(Suit::Clubs, 4),
                 cd(Suit::Hearts, 4), cd(Suit::Diamonds, 4), cd(Suit::Spades, 4),
                 cd(Suit::Clubs, 5), cd(Suit::Hearts, 5) };
    // Seat 2 is the one with the hand: joker, a two, two queens, three eights
    // and two sevens.
    hands[2] = { joker(true), cd(Suit::Hearts, 2), cd(Suit::Hearts, kQueen),
                 cd(Suit::Spades, kQueen), cd(Suit::Clubs, 8), cd(Suit::Diamonds, 8),
                 cd(Suit::Spades, 8), cd(Suit::Clubs, 7), cd(Suit::Diamonds, 7),
                 cd(Suit::Diamonds, 6), cd(Suit::Spades, 10) };
    hands[3] = filler(kJack);

    ca::Rules r = ca::Rules::classic();
    r.wildsFewerThanNaturals = true;
    r.openMinUnder1500 = 120; // the band that hand was in, without the score
    ca::Engine e { r };
    e.newGameFromStock(canastaStock(hands, 0, spare(), cd(Suit::Diamonds, 9)), 0);

    e.drawFromStock();
    e.discard(cd(Suit::Spades, 7));
    const bool ready = e.currentSeat() == 2 && e.pile().back().rank == 7 && !e.team(0).opened
        && e.openRequirement(0) == 120;
    check(ready, "canasta: a seven on the pile, 120 needed to open");

    // Joker 50, two 20, two queens 20, three eights 30 — 120 exactly, with the
    // two sevens taking the pile and counting nothing toward it.
    const std::vector<Card> lot { joker(true),           cd(Suit::Hearts, 2),
                                  cd(Suit::Hearts, kQueen), cd(Suit::Spades, kQueen),
                                  cd(Suit::Clubs, 8),    cd(Suit::Diamonds, 8),
                                  cd(Suit::Spades, 8),   cd(Suit::Clubs, 7),
                                  cd(Suit::Diamonds, 7) };
    check(e.canTakePile(lot), "canasta: the pile comes with the lay-down that opens you");
    check(e.takePile(lot), "canasta: and it is taken");

    const ca::Meld* sevens = e.team(0).meldOfRank(7);
    const ca::Meld* queens = e.team(0).meldOfRank(kQueen);
    const ca::Meld* eights = e.team(0).meldOfRank(8);
    const bool built = sevens != nullptr && queens != nullptr && eights != nullptr;
    check(built, "canasta: three melds go down at once");
    if (built) {
        // The sevens were already a meld, so they took no wild; both wilds went
        // where they were needed, and the pair of queens is the only rank that
        // needed one.
        check(sevens->size() == 3 && sevens->wilds() == 0,
              "canasta: the sevens take the pile on their own");
        check(queens->size() == 3 && queens->wilds() == 1,
              "canasta: a wild goes to the queens, which were two");
        check(eights->size() == 4 && eights->wilds() == 1,
              "canasta: and the other joins the eights");
    }
    check(e.team(0).opened, "canasta: which is what opens the side");
}

// Feeding the table while the pile is frozen. Reported as a partner's mistake,
// and it was one: every card laid down is a rank the opposition will then never
// throw, so while the pile is frozen and out of reach a side keeps its hand to
// itself. The exception is a canasta, which is worth more than any pile.
void canastaAiHoldsWhileFrozen()
{
    std::array<std::vector<Card>, 4> hands;
    hands[0] = filler(9);
    // Seat 1 opens with four aces, then holds two sevens and a spare ace.
    hands[1] = { cd(Suit::Spades, kAce), cd(Suit::Hearts, kAce), cd(Suit::Clubs, kAce),
                 cd(Suit::Diamonds, kAce), cd(Suit::Spades, kAce), cd(Suit::Spades, 7),
                 cd(Suit::Hearts, 7), cd(Suit::Clubs, 7), cd(Suit::Spades, 2),
                 cd(Suit::Clubs, 5), cd(Suit::Hearts, 8) };
    hands[2] = filler(10);
    hands[3] = filler(kJack);

    for (int frozen = 0; frozen < 2; ++frozen) {
        ca::Engine e;
        // A wild card as the up-card freezes the pile from the start.
        e.newGameFromStock(canastaStock(hands, 0, spare(),
                                        frozen ? cd(Suit::Hearts, 2) : cd(Suit::Diamonds, 9)),
                           0);
        check(e.pileFrozen() == (frozen != 0),
              frozen ? "canasta: the pile starts frozen" : "canasta: the pile starts open");

        ca::Ai ai { ca::Level::Medium };
        e.drawFromStock();
        ai.playAndDiscard(e);

        const ca::Meld* aces = e.team(1).meldOfRank(kAce);
        check(aces != nullptr && aces->size() >= 4, "canasta: it opens either way");
        // The sevens are the tell: three of them stand as a meld on their own,
        // and the question is only whether it lays them down now.
        const ca::Meld* sevens = e.team(1).meldOfRank(7);
        check((sevens == nullptr) == (frozen != 0),
              frozen ? "canasta: and holds its sevens back while the pile is frozen"
                     : "canasta: and lays its sevens down while the pile is open");
    }
}

// Holding a rank back on an OPEN pile (GHUB-0129). chooseMelds prunes the
// groups an opening does not need, because a rank the opposition can see is a
// rank they stop throwing -- and the extend pass then found the same cards
// standing on their own and laid them anyway, on the same turn, so at Hard the
// prune decided nothing at all.
//
// The pile is deliberately NOT frozen here: canastaAiHoldsWhileFrozen owns that
// half. Medium holds back only what its opening trimmed (GHUB-0404).
void canastaAiHoldsTheKeyOnAnOpenPile()
{
    // The reading itself, on figures. A rank the table can still feed is worth
    // waiting on a thinner pile for; one with a single card left is a long shot
    // the pile has to be worth. Four is the floor, and is where this began as a
    // flat figure.
    check(ca::packWorthHoldingFor(1) > ca::packWorthHoldingFor(2),
          "canasta: one card of a rank unseen needs a bigger pile than two do");
    check(ca::packWorthHoldingFor(3) == 4 && ca::packWorthHoldingFor(8) == 4,
          "canasta: and past three unseen it settles at the floor");

    std::array<std::vector<Card>, 4> hands;
    hands[0] = filler(9);
    // Seat 1 opens on aces and holds three sevens -- a meld standing on its own,
    // which is the whole question.
    hands[1] = { cd(Suit::Spades, kAce),  cd(Suit::Hearts, kAce), cd(Suit::Clubs, kAce),
                 cd(Suit::Diamonds, kAce), cd(Suit::Spades, kAce), cd(Suit::Spades, 7),
                 cd(Suit::Hearts, 7),      cd(Suit::Clubs, 7),     cd(Suit::Spades, 2),
                 cd(Suit::Clubs, 5),       cd(Suit::Hearts, 8) };
    hands[2] = filler(10);
    hands[3] = filler(kJack);

    ca::Rules freeOpening = ca::Rules::classic();
    freeOpening.openMinUnder1500 = 0;
    ca::Engine freeGame { freeOpening };
    freeGame.newGameFromStock(canastaStock(hands, 1, spare(), cd(Suit::Diamonds, 9)), 1);
    for (int seat : { 2, 3, 0 }) {
        freeGame.drawFromStock();
        freeGame.discard(freeGame.hand(seat).front());
    }
    freeGame.drawFromStock();
    ca::Ai { ca::Level::Medium }.playAndDiscard(freeGame);
    check(freeGame.team(1).opened, "canasta: Medium opens at zero");

    ca::Rules strict = ca::Rules::classic();
    strict.minNaturalsPerMeld = 4;
    strict.openMinUnder1500 = 0;
    auto plan = hands;
    plan[3] = filler(8);
    for (int i = 0; i < 3; ++i)
        plan[3][std::size_t(i)] = cd(Suit::Clubs, 4);
    plan[3][3] = cd(Suit::Clubs, 5);
    ca::Engine refused { strict };
    refused.newGameFromStock(canastaStock(plan, 0, spare(), cd(Suit::Diamonds, 9)), 0);
    refused.drawFromStock();
    refused.meldCards(std::vector<Card>(hands[1].begin(), hands[1].begin() + 5));
    refused.discard(hands[1].back());
    refused.drawFromStock();
    refused.discard(refused.hand(2).front());
    refused.drawFromStock();
    ca::Ai { ca::Level::Easy }.playAndDiscard(refused);
    check(refused.team(1).opened && !refused.team(1).meldOfRank(8)
              && refused.currentSeat() != 3,
          "canasta: a refused meld cancels later plans but still discards");

    for (int level = 0; level < 2; ++level) {
        const ca::Level playing = level == 0 ? ca::Level::Medium : ca::Level::Hard;
        ca::Engine e;
        // Dealer 1, so seat 1 plays LAST in the round and the three seats before
        // it grow the pile past the size a held rank is worth waiting for.
        e.newGameFromStock(canastaStock(hands, 1, spare(), cd(Suit::Diamonds, 9)), 1);
        check(!e.pileFrozen(), "canasta: the pile starts open");

        // Driven rather than played, so nothing takes the pile or melds early.
        for (int seat : { 2, 3, 0 }) {
            check(e.currentSeat() == seat, "canasta: the seats play in dealing order");
            check(e.drawFromStock(), "canasta: each draws");
            check(e.discard(e.hand(seat).front()), "canasta: and throws one on");
        }
        check(int(e.pile().size()) == 4, "canasta: which leaves four cards on the pile");

        ca::Ai ai { playing };
        e.drawFromStock();
        ai.playAndDiscard(e);

        const ca::Meld* aces = e.team(1).meldOfRank(kAce);
        check(aces != nullptr && aces->size() >= 4, "canasta: it opens either way");
        const ca::Meld* sevens = e.team(1).meldOfRank(7);
        // Medium keeps the sevens its opening left out, as Hard does (GHUB-0404).
        check(sevens == nullptr,
              playing == ca::Level::Hard
                  ? "canasta: Hard keeps its sevens as the key to a pile worth taking"
                  : "canasta: and Medium keeps the sevens its opening trimmed (GHUB-0404)");
    }
}

// The other half of holding while frozen (GHUB-0104): the release is keyed on
// HAND SIZE. A big hand has draws still to come, so a rank held back is a pair
// waiting to happen; a small one does not, and the points are better on the
// table than caught in it. One position proves both halves — the same sevens
// stay back on a hand of twelve and go down on a hand of seven.
void canastaAiPlaysOutWhenTheHandGetsSmall()
{
    std::array<std::vector<Card>, 4> hands;
    hands[0] = filler(9);
    // Four aces to open on, three sevens that stand as a meld on their own,
    // and four singles to throw.
    hands[1] = { cd(Suit::Spades, kAce), cd(Suit::Hearts, kAce), cd(Suit::Clubs, kAce),
                 cd(Suit::Diamonds, kAce), cd(Suit::Spades, 7),  cd(Suit::Hearts, 7),
                 cd(Suit::Clubs, 7),      cd(Suit::Clubs, 4),    cd(Suit::Clubs, 5),
                 cd(Suit::Clubs, 6),      cd(Suit::Clubs, 8) };
    hands[2] = filler(10);
    hands[3] = filler(kJack);

    ca::Engine e;
    // Every draw is an ace, so the second turn opens on a hand of seven that
    // still holds the sevens. A wild up-card freezes the pile from the start.
    const std::vector<Card> aces(kBelowCount, cd(Suit::Diamonds, kAce));
    e.newGameFromStock(canastaStock(hands, 0, aces, cd(Suit::Hearts, 2)), 0);
    check(e.pileFrozen(), "canasta: the pile starts frozen");

    ca::Ai ai { ca::Level::Medium };
    check(e.drawFromStock(), "canasta: seat 1 draws to a hand of twelve");
    ai.playAndDiscard(e);
    const ca::Meld* opened = e.team(1).meldOfRank(kAce);
    check(opened != nullptr && opened->size() == 5, "canasta: and opens on its aces");
    check(e.team(1).meldOfRank(7) == nullptr,
          "canasta: holding the sevens back, because the hand is still big");

    check(e.drawFromStock() && e.discard(cd(Suit::Clubs, 10)), "canasta: seat 2 throws a ten");
    check(e.drawFromStock() && e.discard(cd(Suit::Clubs, kJack)), "canasta: seat 3 throws a jack");
    check(e.drawFromStock() && e.discard(cd(Suit::Clubs, 9)), "canasta: seat 0 throws a nine");

    check(e.currentSeat() == 1, "canasta: and the turn comes back round");
    check(e.drawFromStock(), "canasta: seat 1 draws again");
    check(e.hand(1).size() == 7, "canasta: onto a hand of seven, two-thirds of a deal gone");
    const std::vector<Card>& h = e.hand(1);
    check(std::count_if(h.begin(), h.end(), [](const Card& c) { return c.rank == 7; }) == 3,
          "canasta: still holding its three sevens");
    check(e.pileFrozen(), "canasta: with the pile still frozen");

    ai.playAndDiscard(e);
    check(e.team(1).meldOfRank(7) != nullptr,
          "canasta: which now go down, because a small hand will not build the pair");
}

// The owner's opening play, whole (GHUB-0122). Holding four eights and a joker
// against a bar of 50, you open on the JOKER and two eights — 70, over the bar
// — rather than on the four eights, which is 40 and does not even clear it. The
// other two eights stay in hand, and then you freeze the pack that only your
// side now holds the key to.
//
// One position, because the play is one move: opening on the minimum, choosing
// what the minimum is made of, and freezing. Any of the three alone is a
// different and worse move.
void canastaAiOpensOnAJokerToKeepThePair()
{
    std::array<std::vector<Card>, 4> hands;
    // Seat 0, 2 and 3 are driven by hand, so their cards only have to be
    // something to throw.
    hands[0] = filler(kKing);
    hands[1] = { cd(Suit::Spades, 8), cd(Suit::Hearts, 8), cd(Suit::Clubs, 8),
                 joker(true),         cd(Suit::Spades, 2), cd(Suit::Clubs, 2),
                 cd(Suit::Clubs, 4),  cd(Suit::Clubs, 5),  cd(Suit::Clubs, 6),
                 cd(Suit::Clubs, 9),  cd(Suit::Clubs, 10) };
    hands[2] = filler(10);
    hands[3] = filler(kJack);

    // Draws go seat 1, 2, 3, 0, then seat 1 again — and the stock is drawn from
    // the back, so the fifth from the end is seat 1's second draw. It is the
    // fourth eight; everything else is a nine nobody can use.
    // Queens, deliberately: seat 1 holds none, so no draw of its own hands it
    // a second pair the wild-card branch could open on instead.
    std::vector<Card> below(kBelowCount, cd(Suit::Clubs, kQueen));
    below[kBelowCount - 5] = cd(Suit::Diamonds, 8);

    ca::Engine e;
    e.newGameFromStock(canastaStock(hands, 0, below, cd(Suit::Diamonds, 7)), 0);
    check(!e.pileFrozen(), "canasta: the pack starts open");

    ca::Ai ai { ca::Level::Hard };
    check(e.drawFromStock(), "canasta: seat 1 draws");
    ai.playAndDiscard(e);
    check(!e.team(1).opened,
          "canasta: three eights and a joker cannot open on 50, so it does not");

    check(e.drawFromStock() && e.discard(cd(Suit::Clubs, 10)), "canasta: seat 2 throws a ten");
    check(e.drawFromStock() && e.discard(cd(Suit::Clubs, kJack)), "canasta: seat 3 throws a jack");
    check(e.drawFromStock() && e.discard(cd(Suit::Clubs, kKing)), "canasta: seat 0 throws a king");

    check(e.currentSeat() == 1 && e.pile().size() == 5,
          "canasta: the turn comes back round to a pack of five");
    check(e.drawFromStock(), "canasta: seat 1 draws its fourth eight");
    const std::vector<Card>& h = e.hand(1);
    check(std::count_if(h.begin(), h.end(), [](const Card& c) { return c.rank == 8; }) == 4,
          "canasta: so it holds four of them");

    ai.playAndDiscard(e);

    const ca::Meld* eights = e.team(1).meldOfRank(8);
    check(eights != nullptr && eights->size() == 3 && eights->wilds() == 1,
          "canasta: which opens on the joker and TWO eights, not on all four");
    const std::vector<Card>& after = e.hand(1);
    check(std::count_if(after.begin(), after.end(), [](const Card& c) { return c.rank == 8; }) == 2,
          "canasta: leaving the pair that takes a frozen pack in hand");
    check(e.pileFrozen(),
          "canasta: and freezing the pack, which only that pair now opens");
}

// The two limits on freezing, checked on figures rather than on a hand played
// into existence (GHUB-0113). Reaching a third freeze needs the pack taken
// twice in between, and the position where a freeze would cost us our own
// access needs a whole hand built to arrive at it.
void canastaFreezeLimits()
{
    check(ca::freezeBudgetLeft(0) && ca::freezeBudgetLeft(1),
          "canasta: two freezes a hand are allowed");
    check(!ca::freezeBudgetLeft(2) && !ca::freezeBudgetLeft(3),
          "canasta: and a third is not, however many wild cards are spare");

    const ca::Rules r = ca::Rules::classic();
    // A pack of ten, four of them in a rank this side has melded — over the
    // quarter that makes the next throw into it likely ours.
    std::vector<Card> pack;
    for (int i = 0; i < 4; ++i)
        pack.push_back(cd(Suit::Spades, 6));
    for (int i = 0; i < 6; ++i)
        pack.push_back(cd(Suit::Hearts, kKing));
    const std::vector<Card> hand { cd(Suit::Spades, 9), cd(Suit::Hearts, 9) };

    ca::Team mine;
    mine.opened = true;
    ca::Meld sixes;
    sixes.rank = 6;
    for (int i = 0; i < 3; ++i)
        sixes.cards.push_back(cd(Suit::Clubs, 6));
    mine.melds.push_back(sixes);

    check(ca::freezeCostsUsThePack(pack, hand, mine, r),
          "canasta: freezing a pack already coming back to us costs us the pack");

    // The same pack with only one card in a rank we hold is not coming back,
    // so the freeze costs us nothing.
    std::vector<Card> theirs(10, cd(Suit::Hearts, kKing));
    theirs[0] = cd(Suit::Spades, 6);
    check(!ca::freezeCostsUsThePack(theirs, hand, mine, r),
          "canasta: a pack that is not coming back is free to freeze");

    // And a side that has not opened is already held to two naturals out of
    // hand, so a freeze takes nothing from it whatever the pack looks like.
    ca::Team shut = mine;
    shut.opened = false;
    check(!ca::freezeCostsUsThePack(pack, hand, shut, r),
          "canasta: a side that has not opened is shut out of the pack already");
}

// The three reasons to spend a wild card freezing the pack (GHUB-0101), on
// figures. A price on a wild card is a tuned threshold and GHUB-0110 settled
// that the ladder cannot measure one; a reason can be stated and checked.
void canastaFreezeReasons()
{
    const ca::Rules r = ca::Rules::classic();
    const auto meldOf = [](int rank, int n) {
        ca::Meld m;
        m.rank = rank;
        for (int i = 0; i < n; ++i)
            m.cards.push_back(cd(i % 2 == 0 ? Suit::Spades : Suit::Hearts, rank));
        return m;
    };

    // A hand of six that touches nothing either side has down.
    const std::vector<Card> quiet { cd(Suit::Clubs, 4), cd(Suit::Clubs, 5),
                                    cd(Suit::Clubs, 6), cd(Suit::Clubs, 9),
                                    cd(Suit::Spades, 9), cd(Suit::Clubs, 10) };

    ca::Team bare;
    ca::Team open;
    open.opened = true;
    open.melds.push_back(meldOf(kKing, 4));

    check(ca::freezeIsWorthTheWild(quiet, bare, open, r),
          "canasta: freeze when their side is in and ours is not");
    check(!ca::freezeIsWorthTheWild(quiet, open, bare, r),
          "canasta: but not merely because we can, with nothing to gain by it");

    // Fishing: two nines in hand against nines already on our own table.
    ca::Team fishing;
    fishing.opened = true;
    fishing.melds.push_back(meldOf(9, 3));
    check(ca::freezeIsWorthTheWild(quiet, fishing, bare, r),
          "canasta: freeze when holding back a pair of a rank we have melded");

    // Feeding: a hand where a third or more of the cards throw into their melds.
    const std::vector<Card> feeders { cd(Suit::Clubs, kKing), cd(Suit::Spades, kKing),
                                      cd(Suit::Clubs, 4),     cd(Suit::Clubs, 5),
                                      cd(Suit::Clubs, 6),     cd(Suit::Clubs, 10) };
    check(ca::feedPressure(feeders, open, r) >= 1.0 / 3.0,
          "canasta: two kings in six against their king meld is a third of the hand");
    check(ca::feedPressure(quiet, open, r) == 0.0,
          "canasta: and a hand touching nothing of theirs feeds them nothing");
    check(ca::freezeIsWorthTheWild(feeders, open, open, r),
          "canasta: freeze when this hand will keep feeding them whatever it throws");

    // A rank they have closed is no longer a feeder under that house rule, so
    // the same hand stops arguing for a freeze.
    ca::Rules safe = r;
    safe.canastaMakesRankSafe = true;
    ca::Team closed;
    closed.opened = true;
    closed.melds.push_back(meldOf(kKing, 7));
    check(ca::feedPressure(feeders, closed, safe) == 0.0,
          "canasta: a rank they have closed cannot be fed, so it is no reason to freeze");
}

// Counting the pack (GHUB-0106). Two packs means eight of every rank, and the
// ones this seat can see are the ones nobody else can be holding. Nothing
// checked this before, though both halves of it were already in use.
void canastaCountsThePack()
{
    const auto meldOf = [](int rank, int n) {
        ca::Meld m;
        m.rank = rank;
        for (int i = 0; i < n; ++i)
            m.cards.push_back(cd(i % 2 == 0 ? Suit::Spades : Suit::Hearts, rank));
        return m;
    };

    const std::vector<Card> hand { cd(Suit::Clubs, kKing), cd(Suit::Spades, kKing),
                                   cd(Suit::Clubs, 9) };
    const std::vector<Card> pack { cd(Suit::Hearts, kKing), cd(Suit::Diamonds, 4),
                                   cd(Suit::Clubs, 4) };
    ca::Team mine;
    mine.melds.push_back(meldOf(kKing, 3));
    ca::Team theirs;
    theirs.melds.push_back(meldOf(kKing, 2));

    check(ca::seenSoFar(hand, pack, mine, theirs, kKing) == 8,
          "canasta: two in hand, one in the pack, three down and two more theirs is all eight");
    check(ca::seenSoFar(hand, pack, mine, theirs, 4) == 2,
          "canasta: a rank counts wherever it shows, melded or not");
    check(ca::seenSoFar(hand, pack, mine, theirs, 7) == 0,
          "canasta: and a rank nobody has shown is not accounted for at all");

    // A rank with all eight visible cannot take the pack off anybody, so it is
    // the safest throw there is — and nothing safer exists, which is what makes
    // the top of this slope the cliff rather than needing one of its own.
    const int pileSize = 20;
    const double dead = ca::packCountSafety(0, pileSize);
    check(dead > ca::packCountSafety(1, pileSize),
          "canasta: a rank fully accounted for is safer than one with a card out");
    check(ca::packCountSafety(1, pileSize) > ca::packCountSafety(4, pileSize),
          "canasta: and the more are unaccounted for, the more the throw risks");
    check(ca::packCountSafety(4, pileSize) > ca::packCountSafety(8, pileSize),
          "canasta: past the cap it still worsens, because the penalty keeps running");
    check(ca::packCountSafety(4, 40) < ca::packCountSafety(4, 4),
          "canasta: and the bigger the pack, the more an unaccounted rank costs");
}

// What a black three is worth as a block (GHUB-0109). It stops the pack being
// taken for exactly one turn, so it is worth what would be taken in that turn:
// a fat pack, and a seat to the left that could actually take it.
void canastaBlackThreeTiming()
{
    check(ca::blackThreeWorth(9, 1.0) > ca::blackThreeWorth(2, 1.0),
          "canasta: a black three is worth more thrown at a fat pack than a thin one");
    check(ca::blackThreeWorth(9, 0.3) < ca::blackThreeWorth(9, 1.0),
          "canasta: and worth less against a side that could not take it anyway");

    // The seat to the left is always an opponent — partners sit opposite — so
    // how live that side is grades the block exactly as it grades a dangerous
    // throw. A side already in takes the pack on ordinary terms; one still out
    // has to open off it, and on the top band that is a long way off.
    ca::Team in;
    in.opened = true;
    const ca::Team out;
    check(ca::blackThreeWorth(9, ca::throwCaution(in, 50))
              > ca::blackThreeWorth(9, ca::throwCaution(out, 120)),
          "canasta: so the block is spent on a live seat, not on one still shut out");
}

// The first canasta as insurance rather than a bonus (GHUB-0107). Under
// canastaNeededToScore a side that ends the hand without one has its melds and
// its red threes taken OFF its score rather than added, so the first canasta is
// worth far more than the 300 it pays — and getting one down beats holding
// cards back for the pack.
//
// One position, played twice: the same frozen table under Classic and under the
// minus rule. The hand is nine cards, deliberately clear of the hand-size
// release GHUB-0104 ships, so the only thing that can move the lone ace is this.
// GHUB-0295 (canasta-core-hearts-15). The canasta-finishing pass sized the gap
// from the meld as it stood before the turn, so it spent a wild card on a meld
// the extend pass had already completed with naturals -- a 500-point natural
// canasta became a 300-point mixed one.
void canastaAiDoesNotSpendAWildOnANaturalCanasta()
{
    std::array<std::vector<Card>, 4> hands;
    hands[0] = filler(kKing);
    hands[1] = { cd(Suit::Spades, kAce), cd(Suit::Hearts, kAce), cd(Suit::Clubs, kAce),
                 cd(Suit::Spades, 7),    cd(Suit::Hearts, 7),    cd(Suit::Clubs, 7),
                 cd(Suit::Diamonds, 7),  cd(Suit::Spades, 7),    cd(Suit::Hearts, 7),
                 cd(Suit::Clubs, 7),     cd(Suit::Spades, 2) };
    hands[2] = filler(10);
    hands[3] = filler(kJack);

    for (const ca::Level level : { ca::Level::Hard, ca::Level::Expert }) {
        ca::Engine e;
        e.newGameFromStock(canastaStock(hands, 0, spare(), cd(Suit::Diamonds, 9)), 0);
        // Driven rather than played: six sevens down beside the opening aces.
        check(e.currentSeat() == 1 && e.drawFromStock(), "canasta: seat 1 draws");
        check(e.meldCards({ cd(Suit::Spades, kAce), cd(Suit::Hearts, kAce),
                            cd(Suit::Clubs, kAce), cd(Suit::Spades, 7), cd(Suit::Hearts, 7),
                            cd(Suit::Clubs, 7), cd(Suit::Diamonds, 7), cd(Suit::Spades, 7),
                            cd(Suit::Hearts, 7) }),
              "canasta: and opens on three aces and six sevens");
        check(e.discard(cd(Suit::Clubs, 9)), "canasta: and throws the nine it drew");
        for (const int seat : { 2, 3, 0 }) {
            check(e.currentSeat() == seat && e.drawFromStock(), "canasta: the others draw");
            check(e.discard(e.hand(seat).front()), "canasta: and throw");
        }
        // A seventh natural seven and a wild in hand.
        ca::Ai ai { level };
        check(e.currentSeat() == 1 && e.drawFromStock(), "canasta: seat 1 draws again");
        ai.playAndDiscard(e);
        const ca::Meld* sevens = e.team(1).meldOfRank(7);
        check(sevens != nullptr && sevens->naturals() == 7 && sevens->wilds() == 0,
              "canasta: the seventh natural seven makes a natural canasta, with no wild spent on it");
    }
}

// GHUB-0299 (canasta-core-hearts-25). Ai::draw said "took the pile" when
// neither the take nor the draw happened, and the view then animated a take.
void canastaAiDrawSaysWhatItDid()
{
    std::array<std::vector<Card>, 4> hands;
    hands[0] = filler(9);
    hands[1] = filler(kKing);
    hands[2] = filler(10);
    hands[3] = filler(kJack);
    ca::Engine e;
    e.newGameFromStock(canastaStock(hands, 0, spare(), cd(Suit::Diamonds, 9)), 0);
    check(e.drawFromStock(), "canasta: seat 1 draws, so its draw is done");
    const std::vector<Card> pile = e.pile();
    ca::Ai ai { ca::Level::Medium };
    check(!ai.draw(e) && e.pile().size() == pile.size(),
          "canasta: asked to draw again, the computer reports that it took no pile");
}

void canastaFirstCanastaIsInsurance()
{
    check(ca::closeFirstUnderAMinus(ca::Meld { 5, std::vector<Card>(6, cd(Suit::Spades, 5)) },
                                    ca::Meld { 6, std::vector<Card>(4, cd(Suit::Spades, 6)) }),
          "canasta: caught a minus, the meld nearest a canasta takes the wild card first");
    check(!ca::closeFirstUnderAMinus(ca::Meld { 6, std::vector<Card>(4, cd(Suit::Spades, 6)) },
                                     ca::Meld { 5, std::vector<Card>(6, cd(Suit::Spades, 5)) }),
          "canasta: and the one furthest away waits");

    std::array<std::vector<Card>, 4> hands;
    hands[0] = filler(kKing);
    // Three aces to open on — 60 clears the 50 bar — three sevens the trim
    // holds back, and five singles.
    hands[1] = { cd(Suit::Spades, kAce), cd(Suit::Hearts, kAce), cd(Suit::Clubs, kAce),
                 cd(Suit::Spades, 7),    cd(Suit::Hearts, 7),    cd(Suit::Clubs, 7),
                 cd(Suit::Clubs, 4),     cd(Suit::Clubs, 5),     cd(Suit::Clubs, 6),
                 cd(Suit::Clubs, 9),     cd(Suit::Clubs, 10) };
    hands[2] = filler(10);
    hands[3] = filler(kJack);

    // A wild up-card is covered by another card off the stock, so the deal eats
    // one more than usual and every draw shifts down by one: seat 1's second
    // draw is the SIXTH from the end, not the fifth.
    std::vector<Card> below(kBelowCount, cd(Suit::Clubs, kQueen));
    below[kBelowCount - 6] = cd(Suit::Diamonds, kAce);

    for (int minus = 0; minus < 2; ++minus) {
        ca::Rules rules = ca::Rules::classic();
        rules.canastaNeededToScore = minus != 0;
        ca::Engine e;
        e.setRules(rules);
        // A wild up-card freezes the pack from the start.
        e.newGameFromStock(canastaStock(hands, 0, below, cd(Suit::Hearts, 2)), 0);
        check(e.pileFrozen(), "canasta: the pack starts frozen");
        check(e.rules().canastaNeededToScore == (minus != 0),
              "canasta: with the minus rule set as the arm asks");

        ca::Ai ai { ca::Level::Medium };
        check(e.drawFromStock(), "canasta: seat 1 draws");
        ai.playAndDiscard(e);
        const ca::Meld* opened = e.team(1).meldOfRank(kAce);
        check(opened != nullptr && opened->size() == 3,
              "canasta: and opens on three aces, the least the bar asks for");

        check(e.drawFromStock() && e.discard(cd(Suit::Clubs, 10)), "canasta: seat 2 throws");
        check(e.drawFromStock() && e.discard(cd(Suit::Clubs, kJack)), "canasta: seat 3 throws");
        check(e.drawFromStock() && e.discard(cd(Suit::Clubs, kKing)), "canasta: seat 0 throws");

        check(e.currentSeat() == 1, "canasta: the turn comes back round");
        check(e.drawFromStock(), "canasta: seat 1 draws its fourth ace");
        check(e.hand(1).size() == 9,
              "canasta: onto a hand of nine, clear of the hand-size release");
        const std::vector<Card>& h = e.hand(1);
        check(std::count_if(h.begin(), h.end(), [](const Card& c) { return c.rank == kAce; }) == 1,
              "canasta: holding one ace against the three already down");
        check(e.pileFrozen(), "canasta: with the pack still frozen");

        ai.playAndDiscard(e);
        const ca::Meld* now = e.team(1).meldOfRank(kAce);
        check(now != nullptr && now->size() == (minus ? 4 : 3),
              minus ? "canasta: caught a minus, the lone ace goes down towards the canasta"
                    : "canasta: under Classic it stays in hand, because the pack is the prize");
        check(e.team(1).meldOfRank(7) == nullptr,
              "canasta: while the sevens stay back either way, having nothing down yet");
    }
}

// Running the pack dead rather than letting the hand score (GHUB-0114). The
// owner's tactic, and it is worth points under House and nothing at all under
// Classic — so the check asks the rule both ways round.
void canastaRunsThePackDead()
{
    ca::Rules house = ca::Rules::classic();
    house.deadHandIfNobodyGoesOut = true;

    check(ca::runTheHandDead(-110, 0, 6, house),
          "canasta: behind with the stock nearly gone, kill the hand rather than score it");
    check(!ca::runTheHandDead(-110, 0, 6, ca::Rules::classic()),
          "canasta: under Classic the hand is scored where it stands, so there is nothing to gain");
    check(!ca::runTheHandDead(-110, 0, 40, house),
          "canasta: and not with a stock nobody can empty in the turns left");
    check(!ca::runTheHandDead(400, 0, 6, house),
          "canasta: nor when the hand as it stands is ours");
    check(!ca::runTheHandDead(0, house.goingOutBonus, 6, house),
          "canasta: nor when it is theirs by less than the going-out bonus is worth");
    check(ca::runTheHandDead(0, house.goingOutBonus + 1, 6, house),
          "canasta: but a point past that is enough");

    // And the seat acts on it: a pack it could take, and it draws instead,
    // because taking the pack does not empty the stock and drawing does.
    //
    // The lead has to be ON THE TABLE. Built out of cards in hand it is not a
    // lead this seat can see: it knows its own cards exactly and the other
    // three only by their count, so a side holding points against three hands
    // that may hold as many is level, and Ai::killingTheHand says so
    // (GHUB-0149). Seat 0 therefore opens on a canasta of kings first.
    std::array<std::vector<Card>, 4> hands;
    hands[0] = std::vector<Card>(7, cd(Suit::Clubs, kKing));
    hands[0].push_back(cd(Suit::Spades, kAce)); // the ace it throws, for seat 1 to match
    for (int i = 0; i < 3; ++i)
        hands[0].push_back(cd(Suit::Hearts, 4));
    hands[1] = filler(kAce);
    hands[2] = filler(5);
    hands[3] = filler(6);
    const std::vector<Card> below(6, cd(Suit::Clubs, 9));

    for (int dead = 0; dead < 2; ++dead) {
        ca::Rules rules = ca::Rules::classic();
        rules.deadHandIfNobodyGoesOut = dead != 0;
        ca::Engine e;
        e.setRules(rules);
        // Dealer 3, so seat 0 leads and can put its kings down before seat 1
        // has to decide anything.
        e.newGameFromStock(canastaStock(hands, 3, below, cd(Suit::Hearts, kAce)), 3);

        check(e.currentSeat() == 0, "canasta: seat 0 leads");
        check(e.drawFromStock(), "canasta: and draws");
        check(e.meldCards(std::vector<Card>(7, cd(Suit::Clubs, kKing))),
              "canasta: opening on a canasta of kings, which is a lead seat 1 can see");
        check(e.discard(cd(Suit::Spades, kAce)), "canasta: throwing the ace");

        check(e.currentSeat() == 1 && e.stockCount() == 5,
              "canasta: seat 1 to play with five cards left in the stock");
        std::vector<Card> take;
        check(e.findPileTake(take),
              "canasta: and a pack it could take, opening on aces off the top card");

        ca::Ai ai { ca::Level::Hard };
        const bool took = ai.draw(e);
        check(took == (dead == 0),
              dead ? "canasta: running it dead, it leaves the pack and draws instead"
                   : "canasta: with the hand scored where it stands, it takes the pack");
    }
}

// Fishing (GHUB-0103): throwing one of three or more of a rank, one at a time,
// so the seat that discards to you reads it as safe, follows with it, and hands
// you the pack. Checked on figures — what the bait is worth is the judgement,
// and the position it pays off in is four turns away by construction.
void canastaFishing()
{
    check(ca::fishingWorth(2, 12, 4) == 0.0,
          "canasta: two of a rank is the key itself, and breaking it is not fishing");
    check(ca::fishingWorth(3, 12, 4) > 0.0,
          "canasta: three is bait, because one can go and a pair still stands");
    check(ca::fishingWorth(4, 12, 4) > 0.0, "canasta: and so is four");

    check(ca::fishingWorth(3, 3, 4) == 0.0,
          "canasta: but not at a pack too thin to be worth advertising for");
    check(ca::fishingWorth(3, 20, 4) > ca::fishingWorth(3, 6, 4),
          "canasta: and the fatter the pack, the more the bait is worth");

    check(ca::fishingWorth(3, 12, 0) == 0.0,
          "canasta: nobody holds one to follow with once all eight are accounted for");
    check(ca::fishingWorth(3, 12, 1) < ca::fishingWorth(3, 12, 3),
          "canasta: and the fewer left out there, the less likely the bait is taken");
    check(ca::fishingWorth(3, 12, 3) == ca::fishingWorth(3, 12, 6),
          "canasta: past three unaccounted for, one more changes nothing");
}

// What a discard's safety judgement is worth against this opponent
// (GHUB-0121). Checked on figures rather than on a position played into
// existence, the way discardRisk and openRequirementFor already are — the claim
// is about the shape of a curve, and a hand of cards is a poor way to state one.
void canastaThrowCaution()
{
    ca::Team opened;
    opened.opened = true;
    ca::Team shut; // has not opened

    // An opened side has to come back exactly 1.0, or every existing judgement
    // in chooseDiscard is silently rescaled by this change.
    check(std::abs(ca::throwCaution(opened, 50) - 1.0) < 1e-9,
          "canasta: an opened side weighs the throw exactly as it always did");
    check(std::abs(ca::throwCaution(opened, 120) - 1.0) < 1e-9,
          "canasta: whatever band they opened on");

    // The owner's reading: while they cannot open they can barely take the pack,
    // and how badly they are stuck is what grades it.
    check(ca::throwCaution(shut, 50) < ca::throwCaution(opened, 50),
          "canasta: an unopened side is less dangerous to throw at");
    check(ca::throwCaution(shut, 120) < ca::throwCaution(shut, 90)
              && ca::throwCaution(shut, 90) < ca::throwCaution(shut, 50)
              && ca::throwCaution(shut, 50) < ca::throwCaution(shut, 15),
          "canasta: 15 and 50 barely matter, 90 does, 120 most of all");

    // Never to nothing. Opening off the pack is hard rather than impossible,
    // and it is exactly how a side stuck all hand comes back in one move.
    check(ca::throwCaution(shut, 120) >= 0.30 * 0.999,
          "canasta: but caution never falls away altogether");
    check(ca::throwCaution(shut, 15) > 0.85,
          "canasta: and at the easiest band it barely moves at all");
}

// GHUB-0108. What seat 1 throws on the turn after `rounds` full rounds of the
// table in which every seat threw back what it drew. `thrown` is what those
// seats draw and throw, in turn from the first; past its end they throw nines,
// a rank seat 1 never holds, so the pack grows without telling it anything.
// Seat 1 then draws `draw` and plays its turn at `level`.
Card canastaThrowAfterRounds(ca::Level level, const ca::Rules& r, const std::vector<Card>& hand,
                             const Card& up, const std::vector<Card>& thrown, int rounds,
                             const Card& draw)
{
    std::array<std::vector<Card>, 4> hands;
    hands[0] = filler(4);
    hands[1] = hand;
    hands[2] = filler(4);
    hands[3] = filler(4);

    const int turns = rounds * ca::kSeats;
    std::vector<Card> drawn;
    for (int t = 0; t < turns; ++t)
        drawn.push_back(std::size_t(t) < thrown.size() ? thrown[std::size_t(t)]
                                                       : cd(Suit::Clubs, 9));
    drawn.push_back(draw);
    // Cards come off the back, so the first draw goes last.
    std::vector<Card> below(std::size_t(kBelowCount) - drawn.size(), cd(Suit::Clubs, 9));
    below.insert(below.end(), drawn.rbegin(), drawn.rend());

    ca::Engine e { r };
    e.newGameFromStock(canastaStock(hands, 0, below, up), 0);
    for (int t = 0; t < turns; ++t) {
        e.drawFromStock();
        e.discard(drawn[std::size_t(t)]);
    }
    e.drawFromStock();
    check(e.currentSeat() == 1 && !e.discardCannotBeTaken(),
          "canasta: seat 1 is to throw, and the throw is live");

    ca::Ai ai { level };
    ai.playAndDiscard(e);
    return e.pile().empty() ? Card {} : e.pile().back();
}

// GHUB-0108. A throw that hands over a pack of three is a nuisance; one that
// hands over forty can lose the hand. So Expert's reading of what the pile
// says about a rank -- "a rank the table has let go is one they do not hold"
// -- weighs more the bigger the pack. Only Expert's: weighting Hard's reading
// the same way made Hard play measurably worse. discardRisk already carries
// the pack's size, so it is not weighted again here.
void canastaThrowCareGrowsWithThePack()
{
    // Expert. The up-card was an ace and seat 1 holds a pair of them. Breaking
    // the pair costs more than throwing a seven, which is what a thin pack is
    // worth; with forty cards at stake, the rank the table has already let go
    // is the throw that cannot hand them over. The other side needs 120 here,
    // so neither side can open and nothing is laid down first.
    {
        const std::vector<Card> hand { cd(Suit::Spades, kAce),   cd(Suit::Hearts, kAce),
                                       cd(Suit::Diamonds, 7),    cd(Suit::Spades, kKing),
                                       cd(Suit::Hearts, kKing),  cd(Suit::Spades, kQueen),
                                       cd(Suit::Hearts, kQueen), cd(Suit::Spades, kJack),
                                       cd(Suit::Hearts, kJack),  cd(Suit::Spades, 10),
                                       cd(Suit::Hearts, 10) };
        ca::Rules r = ca::Rules::classic();
        r.openMinUnder1500 = 120;
        const Card thin = canastaThrowAfterRounds(ca::Level::Expert, r, hand,
                                                  cd(Suit::Diamonds, kAce), {}, 0,
                                                  cd(Suit::Clubs, 8));
        const Card fat = canastaThrowAfterRounds(ca::Level::Expert, r, hand,
                                                 cd(Suit::Diamonds, kAce), {}, 10,
                                                 cd(Suit::Clubs, 8));
        std::printf("      expert throws the %d on a pack of 1, the %d on a pack of 41\n",
                    thin.rank, fat.rank);
        check(thin.rank == 7, "canasta: expert keeps its pair of aces while the pack is thin");
        check(fat.rank == kAce,
              "canasta: and throws the rank the table let go once there are forty cards at stake");
    }
}

// Going out the house way (GHUB-0120): the last action is a thrown card, so a
// lay-down that empties the hand is refused however legal its melds are. The
// one exception is the hand that finishes on all four black threes — everything
// else onto melds, the threes down together, and nothing thrown.
//
// Both halves are proved from the same position under both rule sets, because
// "refused" says nothing on its own: the identical lay-down has to be ALLOWED
// with the rule off, or the check is only observing a malformed meld. The
// refusal message is asserted for the same reason.
void canastaHouseGoesOutOnAThrownCard()
{
    // Seven aces open and make a canasta in one move, so going out is legal
    // from here and this check is about the way out rather than about the
    // canasta requirement standing in front of it.
    const std::vector<Card> aces { cd(Suit::Spades, kAce),  cd(Suit::Hearts, kAce),
                                   cd(Suit::Clubs, kAce),   cd(Suit::Diamonds, kAce),
                                   cd(Suit::Spades, kAce),  cd(Suit::Hearts, kAce),
                                   cd(Suit::Clubs, kAce) };
    const std::vector<Card> threes { cd(Suit::Spades, 3), cd(Suit::Clubs, 3),
                                     cd(Suit::Spades, 3), cd(Suit::Clubs, 3) };
    const std::vector<Card> sevens { cd(Suit::Spades, 7), cd(Suit::Hearts, 7),
                                     cd(Suit::Clubs, 7), cd(Suit::Diamonds, 7) };

    // Cards come off the back, so the last card here is the one drawn first: an
    // ace, which extends the canasta and makes the remaining hand a lay-down
    // that empties itself in both arms.
    std::vector<Card> below(kBelowCount - 1, cd(Suit::Clubs, 9));
    below.push_back(cd(Suit::Diamonds, kAce));

    for (int house = 0; house < 2; ++house) {
        for (int blackThrees = 0; blackThrees < 2; ++blackThrees) {
            const std::vector<Card>& rest = blackThrees != 0 ? threes : sevens;

            std::array<std::vector<Card>, 4> hands;
            hands[0] = filler(10);
            hands[1] = aces;
            hands[1].insert(hands[1].end(), rest.begin(), rest.end());
            hands[2] = filler(kJack);
            hands[3] = filler(kKing);

            ca::Rules r = ca::Rules::classic();
            r.goingOutNeedsADiscard = house != 0;
            ca::Engine e(r);
            e.newGameFromStock(canastaStock(hands, 0, below, cd(Suit::Diamonds, 6)), 0);
            check(e.currentSeat() == 1, "canasta: seat 1 leads on the going-out check");
            e.drawFromStock();
            check(e.meldCards(aces), "canasta: seven aces open and make a canasta");

            // Everything still in hand, laid down at once. Under the classic
            // rule this is a legal way out; under the house rule only the black
            // threes earn it.
            std::vector<Card> out { cd(Suit::Diamonds, kAce) };
            out.insert(out.end(), rest.begin(), rest.end());
            check(e.hand(1).size() == out.size(),
                  "canasta: the lay-down being tested is the whole hand");

            // meldCards rather than canMeldCards: the const form validates into
            // a LOCAL error string and never touches m_error, so lastError()
            // after it is whatever some earlier move left behind. Playing the
            // move for real is also the stronger claim — the allowed arms end
            // the hand rather than merely being judged legal.
            const bool allowed = e.meldCards(out);
            const bool expected = house == 0 || blackThrees != 0;
            check(allowed == expected,
                  house == 0 ? "canasta: the classic game lets you meld out with anything"
                             : (blackThrees != 0
                                    ? "canasta: the house rule lets you finish on four black threes"
                                    : "canasta: but otherwise refuses a lay-down that empties "
                                      "the hand"));
            if (allowed)
                check(e.phase() != ca::Engine::Phase::Play && e.wentOutSeat() == 1,
                      "canasta: and the hand ends on it, with seat 1 out");
            else
                check(e.lastError().contains(QStringLiteral("throwing your last card")),
                      "canasta: and refuses it for that reason, not a malformed meld");
        }
    }
}

// What a side that has not opened may do with the pile, and what changing the
// rules mid-game does to the game.
//
// Classic Canasta lets an unopened side take the pile AS its opening — that is
// the strongest move in the game — but freezes it against them, so they need
// two natural cards matching the top rather than one and a wild. Both halves
// are checked here, because the first was reported as missing on the strength
// of having seen the second.
void canastaUnopenedPileAndLiveRules()
{
    std::array<std::vector<Card>, 4> hands;
    hands[0] = filler(9);
    hands[1] = { cd(Suit::Hearts, kKing), cd(Suit::Clubs, 4), cd(Suit::Hearts, 4),
                 cd(Suit::Diamonds, 4), cd(Suit::Spades, 5), cd(Suit::Hearts, 5),
                 cd(Suit::Clubs, 5), cd(Suit::Spades, 6), cd(Suit::Hearts, 6),
                 cd(Suit::Clubs, 6), cd(Suit::Spades, 8) };
    // Two kings AND one king with a wild, so both routes can be tried from the
    // same hand.
    hands[2] = { joker(true), cd(Suit::Clubs, 2), cd(Suit::Diamonds, kAce),
                 cd(Suit::Spades, kAce), cd(Suit::Spades, kKing), cd(Suit::Clubs, kKing),
                 cd(Suit::Diamonds, 10), cd(Suit::Clubs, 9), cd(Suit::Diamonds, 9),
                 cd(Suit::Clubs, 7), cd(Suit::Clubs, 3) };
    hands[3] = filler(kJack);

    ca::Engine e; // classic
    e.newGameFromStock(canastaStock(hands, 0, spare(), cd(Suit::Diamonds, 9)), 0);
    e.drawFromStock();
    e.discard(cd(Suit::Hearts, kKing));
    check(e.currentSeat() == 2 && !e.team(0).opened && e.pile().back().rank == kKing,
          "canasta: an unopened side is on lead with a king on the pile");

    // Two natural kings: legal in the classic game, and it opens the side off
    // the pile. This is the move that was seen being played.
    const std::vector<Card> pair { cd(Suit::Spades, kKing), cd(Suit::Clubs, kKing),
                                   cd(Suit::Diamonds, kAce), cd(Suit::Spades, kAce),
                                   joker(true) };
    ca::Rules side = ca::Rules::classic();
    side.pileMeldCountsToOpen = false;
    e.applyRules(side);
    auto spread = pair;
    spread.erase(spread.begin() + 2, spread.begin() + 4);
    for (int i = 1; i <= 3; ++i)
        hands[2][std::size_t(i)] = cd(Suit::Clubs, 4);
    ca::Engine spareWild { side };
    spareWild.newGameFromStock(canastaStock(hands, 0, spare(), cd(Suit::Diamonds, 9)), 0);
    spareWild.drawFromStock();
    spareWild.discard(cd(Suit::Hearts, kKing));
    spread.insert(spread.end(), hands[2].begin() + 1, hands[2].begin() + 4);
    check(spareWild.canTakePile(spread), "canasta: spare joker counts away from the kings");
    check(e.canTakePileAtAll(), "canasta: search completes a side pair with a wild");
    e.applyRules(ca::Rules::classic());
    check(e.canTakePile(pair), "canasta: classic lets an unopened side take the pile to open");

    // One king and a wild: refused in the classic game, because the pile is
    // frozen against a side that has not opened.
    check(!e.canTakePile({ cd(Suit::Spades, kKing), cd(Suit::Clubs, 2), cd(Suit::Diamonds, kAce),
                           cd(Suit::Spades, kAce), joker(true) }),
          "canasta: but not with one king and a wild card");

    // The rule change lands on the game in front of you rather than throwing it
    // away — same seat, same hands, same scores, and now the move is legal.
    ca::Rules live = ca::Rules::classic();
    live.pileFrozenUntilOpened = false;
    const int seatBefore = e.currentSeat();
    const std::size_t handBefore = e.hand(2).size();
    e.applyRules(live);
    check(e.currentSeat() == seatBefore && e.hand(2).size() == handBefore
              && e.cardsInPlay() == 108,
          "canasta: changing the rules keeps the hand exactly where it was");
    check(e.canTakePile({ cd(Suit::Spades, kKing), cd(Suit::Clubs, 2), cd(Suit::Diamonds, kAce),
                          cd(Suit::Spades, kAce), joker(true) }),
          "canasta: and the house rule takes effect on this hand, not the next one");

    // The three numbers that shaped the deal do not move under it.
    ca::Rules bigger = live;
    bigger.handSize = 15;
    bigger.decks = 3;
    e.applyRules(bigger);
    check(e.rules().handSize == 11 && e.rules().decks == 2 && e.cardsInPlay() == 108,
          "canasta: the deal's own numbers wait for the next deal");
    check(e.pendingRules().handSize == 15, "canasta: and are what the next game is dealt from");
}

// Which wild card lands where, when it decides whether a move is legal at all.
// Reported: 90 needed, a king on the pile, and a hand holding a joker, a two,
// two aces and a king. The kings take the pile and count nothing toward the
// opening, so the joker has to go on the ACES — 20 + 20 + 50 is the 90 — and
// the two goes on the kings. Placed the other way round it is 60 and refused.
void canastaWildValueGoesWhereItCounts()
{
    std::array<std::vector<Card>, 4> hands;
    hands[0] = filler(9);
    hands[1] = { cd(Suit::Hearts, kKing), cd(Suit::Clubs, 4), cd(Suit::Hearts, 4),
                 cd(Suit::Diamonds, 4), cd(Suit::Spades, 5), cd(Suit::Hearts, 5),
                 cd(Suit::Clubs, 5), cd(Suit::Spades, 6), cd(Suit::Hearts, 6),
                 cd(Suit::Clubs, 6), cd(Suit::Spades, 8) };
    hands[2] = { joker(true), cd(Suit::Clubs, 2), cd(Suit::Diamonds, kAce),
                 cd(Suit::Spades, kAce), cd(Suit::Spades, kKing), cd(Suit::Clubs, 10),
                 cd(Suit::Diamonds, 10), cd(Suit::Clubs, 9), cd(Suit::Diamonds, 9),
                 cd(Suit::Clubs, 7), cd(Suit::Clubs, 3) };
    hands[3] = filler(kJack);

    ca::Rules r = ca::Rules::classic();
    r.pileMeldCountsToOpen = false;  // the house rule that makes placement matter
    r.pileFrozenUntilOpened = false; // and the one that lets an unopened side take it
    r.openMinUnder1500 = 90;
    ca::Engine e { r };
    e.newGameFromStock(canastaStock(hands, 0, spare(), cd(Suit::Diamonds, 9)), 0);

    e.drawFromStock();
    e.discard(cd(Suit::Hearts, kKing));
    check(e.currentSeat() == 2 && e.pile().back().rank == kKing && e.openRequirement(0) == 90,
          "canasta: a king on the pile, 90 needed to open");

    const std::vector<Card> lot { joker(true), cd(Suit::Clubs, 2), cd(Suit::Diamonds, kAce),
                                  cd(Suit::Spades, kAce), cd(Suit::Spades, kKing) };
    check(e.canTakePile(lot), "canasta: the joker opens on the aces while the two takes the pile");
    check(e.takePile(lot), "canasta: and the move goes through");

    const ca::Meld* aces = e.team(0).meldOfRank(kAce);
    const ca::Meld* kings = e.team(0).meldOfRank(kKing);
    const bool built = aces != nullptr && kings != nullptr;
    check(built, "canasta: both melds go down");
    if (built) {
        check(aces->value(r) == 90, "canasta: the aces are the 90 that opens the side");
        check(kings->size() == 3, "canasta: and the kings are a meld with the pile's king in it");
    }
    check(e.team(0).opened, "canasta: the side is open");

    // And the classic rule the house one lifts: the pile is frozen against a
    // side that has not opened, so one king and a wild is not enough there.
    ca::Rules strict = r;
    strict.pileFrozenUntilOpened = true;
    ca::Engine frozen { strict };
    frozen.newGameFromStock(canastaStock(hands, 0, spare(), cd(Suit::Diamonds, 9)), 0);
    frozen.drawFromStock();
    frozen.discard(cd(Suit::Hearts, kKing));
    check(!frozen.canTakePile(lot),
          "canasta: classic keeps the pile frozen until a side has opened");
}

// A side that never made a canasta counts nothing in its favour. Reported from
// a hand where the other side was caught with two melds, a red three and both
// hands full, and still came out +45 — which is right in the classic game and
// wrong at the owner's table.
void canastaCanastaNeededToScore()
{
    // Their table: five sixes and five aces down, a red three, and sixteen
    // cards still in the two hands. No canasta anywhere.
    ca::Team them;
    them.opened = true;
    them.melds.push_back(ca::Meld { 6,
                                    { cd(Suit::Spades, 6), cd(Suit::Hearts, 6),
                                      cd(Suit::Clubs, 6), cd(Suit::Diamonds, 6),
                                      cd(Suit::Spades, 6) } });
    them.melds.push_back(ca::Meld { kAce,
                                    { cd(Suit::Spades, kAce), cd(Suit::Hearts, kAce),
                                      cd(Suit::Clubs, kAce), cd(Suit::Diamonds, kAce),
                                      cd(Suit::Spades, kAce) } });
    them.redThrees.push_back(cd(Suit::Hearts, 3));
    const std::vector<Card> west { cd(Suit::Spades, kKing), cd(Suit::Hearts, kQueen),
                                   cd(Suit::Clubs, 9) };
    const std::vector<Card> east { cd(Suit::Diamonds, 4) };

    const ca::Rules classic = ca::Rules::classic();
    ca::Rules house = classic;
    house.canastaNeededToScore = true;

    // Melded: five sixes at 5 and five aces at 20 is 125. In hand: 10 + 10 + 10
    // + 5 is 35. A red three is 100 either way; only its sign moves.
    check(ca::handScoreFor(them, west, east, false, false, classic) == 125 + 100 - 35,
          "canasta: classic pays a side that opened but never made a canasta");
    check(ca::handScoreFor(them, west, east, false, false, house) == -125 - 100 - 35,
          "canasta: the house rule takes their melds and their red three off them");

    // A canasta anywhere on the side and everything counts again, house rule or
    // not — the rule is about having one, not about how much is down.
    them.melds[0].cards.push_back(cd(Suit::Hearts, 6));
    them.melds[0].cards.push_back(cd(Suit::Clubs, 6));
    check(them.melds[0].isCanasta(house), "canasta: seven sixes are a canasta");
    const int melded = 7 * 5 + 5 * 20;
    check(ca::handScoreFor(them, west, east, false, false, house)
              == melded + house.naturalCanastaBonus + 100 - 35,
          "canasta: and with one, the same side scores as it always did");

    // The going-out side is unaffected by the rule, since it needs a canasta to
    // go out at all.
    check(ca::handScoreFor(them, west, east, true, false, house)
              == melded + house.naturalCanastaBonus + 100 - 35 + house.goingOutBonus,
          "canasta: going out still pays on top");
}

// Opening with wild cards spread across two ranks. Reported from a real hand:
// 90 needed, two jacks, two tens, a joker and a two — 110 in total, and no way
// to lay it down, because the engine refused a multi-rank lay-down containing a
// wild rather than working out where the wilds had to go.
void canastaWildsAcrossRanks()
{
    std::array<std::vector<Card>, 4> hands;
    hands[0] = filler(9);
    hands[1] = { joker(true), cd(Suit::Clubs, 2), cd(Suit::Clubs, kJack),
                 cd(Suit::Hearts, kJack), cd(Suit::Diamonds, 10), cd(Suit::Clubs, 10),
                 cd(Suit::Spades, kQueen), cd(Suit::Hearts, 8), cd(Suit::Clubs, 7),
                 cd(Suit::Diamonds, 6), cd(Suit::Spades, 4) };
    hands[2] = filler(5);
    hands[3] = filler(kKing);

    const std::vector<Card> lot { joker(true), cd(Suit::Clubs, 2), cd(Suit::Clubs, kJack),
                                  cd(Suit::Hearts, kJack), cd(Suit::Diamonds, 10),
                                  cd(Suit::Clubs, 10) };

    // The opening band that hand was in: 1500 to 2999 wants 90.
    ca::Rules r = ca::Rules::classic();
    r.wildsFewerThanNaturals = true; // the house set it was played under
    ca::Engine e { r };
    e.newGameFromStock(canastaStock(hands, 0, spare(), cd(Suit::Diamonds, 9)), 0);
    check(e.openRequirement(1) == 50, "canasta: a side on nothing needs 50");

    e.drawFromStock();
    check(e.canMeldCards(lot), "canasta: two ranks and two wilds can go down together");
    check(e.meldCards(lot), "canasta: and they do");

    const ca::Meld* jacks = e.team(1).meldOfRank(kJack);
    const ca::Meld* tens = e.team(1).meldOfRank(10);
    const bool split = jacks != nullptr && tens != nullptr && jacks->size() == 3
        && tens->size() == 3 && jacks->wilds() == 1 && tens->wilds() == 1;
    check(split, "canasta: one wild each, rather than both on one meld");
    check(e.team(1).opened, "canasta: which is what opens the side");
    check(split && jacks->value(r) + tens->value(r) == 110, "canasta: worth the 110 it looks worth");

    // The rule that a meld keeps more real cards than wild ones still binds:
    // two naturals cannot take two wilds however they are spread.
    ca::Engine tight { r };
    tight.newGameFromStock(canastaStock(hands, 0, spare(), cd(Suit::Diamonds, 9)), 0);
    tight.drawFromStock();
    check(!tight.canMeldCards({ joker(true), cd(Suit::Clubs, 2), cd(Suit::Clubs, kJack),
                                cd(Suit::Hearts, kJack) }),
          "canasta: two wilds on one pair of jacks is still refused");
}

// A meld holds more real cards than wild ones: three sixes carry two wilds, and
// the third wild waits for a fourth six. Checked in exactly that shape.
void canastaWildsFewerThanNaturals()
{
    std::array<std::vector<Card>, 4> hands;
    hands[0] = filler(9);
    // Four aces to open with, then sixes and wilds to build on.
    hands[1] = { cd(Suit::Spades, kAce), cd(Suit::Hearts, kAce), cd(Suit::Clubs, kAce),
                 cd(Suit::Diamonds, kAce), cd(Suit::Spades, 6), cd(Suit::Hearts, 6),
                 cd(Suit::Clubs, 6), cd(Suit::Diamonds, 6), joker(true), joker(false),
                 cd(Suit::Spades, 2) };
    hands[2] = filler(10);
    hands[3] = filler(kKing);

    const std::vector<Card> threeSixes { cd(Suit::Spades, 6), cd(Suit::Hearts, 6),
                                         cd(Suit::Clubs, 6) };

    for (int strict = 0; strict < 2; ++strict) {
        ca::Rules r = ca::Rules::classic();
        r.wildsFewerThanNaturals = strict != 0;
        ca::Engine e { r };
        e.newGameFromStock(canastaStock(hands, 0, spare(), cd(Suit::Diamonds, 9)), 0);

        e.drawFromStock();
        check(e.meldCards({ cd(Suit::Spades, kAce), cd(Suit::Hearts, kAce),
                            cd(Suit::Clubs, kAce), cd(Suit::Diamonds, kAce) }),
              "canasta: four aces open the side");
        check(e.meldCards(threeSixes), "canasta: and three sixes go down beside them");

        // Two wilds onto three sixes is fine either way: three beats two.
        check(e.meldCards({ joker(true), joker(false) }, 6),
              "canasta: two wilds join three sixes");
        // The third would make it three against three.
        check(e.canMeldCards({ cd(Suit::Spades, 2) }, 6) == (strict == 0),
              strict ? "canasta: a third wild is refused while the sixes are only three"
                     : "canasta: the classic game allows the third wild");

        // A fourth six changes the count, and then it is allowed.
        check(e.meldCards({ cd(Suit::Diamonds, 6) }, 6), "canasta: a fourth six goes down");
        check(e.canMeldCards({ cd(Suit::Spades, 2) }, 6),
              "canasta: and now the third wild is welcome");
    }
}

// A house rule with teeth: once a canasta is made it is finished, so it takes
// no more cards and the other side can throw that rank away safely.
void canastaClosedCanasta()
{
    std::array<std::vector<Card>, 4> hands;
    hands[0] = filler(9);
    // Seven aces: enough to open and make the canasta in one lay-down.
    hands[1] = { cd(Suit::Spades, kAce), cd(Suit::Hearts, kAce), cd(Suit::Clubs, kAce),
                 cd(Suit::Diamonds, kAce), cd(Suit::Spades, kAce), cd(Suit::Hearts, kAce),
                 cd(Suit::Clubs, kAce), cd(Suit::Diamonds, kAce), cd(Suit::Clubs, 5),
                 cd(Suit::Clubs, 8), cd(Suit::Spades, kQueen) };
    // Seat 2 throws an ace, which seat 3 — seat 1's partner — would love.
    hands[2] = { cd(Suit::Hearts, kAce), cd(Suit::Spades, 10), cd(Suit::Hearts, 10),
                 cd(Suit::Clubs, 10), cd(Suit::Diamonds, 10), cd(Suit::Spades, kJack),
                 cd(Suit::Hearts, kJack), cd(Suit::Clubs, kJack), cd(Suit::Diamonds, kJack),
                 cd(Suit::Spades, 9), cd(Suit::Hearts, 9) };
    hands[3] = { cd(Suit::Spades, kAce), cd(Suit::Clubs, kAce), cd(Suit::Spades, kKing),
                 cd(Suit::Hearts, kKing), cd(Suit::Clubs, kKing), cd(Suit::Diamonds, kKing),
                 cd(Suit::Spades, 7), cd(Suit::Hearts, 7), cd(Suit::Clubs, 7),
                 cd(Suit::Diamonds, 7), cd(Suit::Spades, 8) };

    const std::vector<Card> seven { cd(Suit::Spades, kAce), cd(Suit::Hearts, kAce),
                                    cd(Suit::Clubs, kAce), cd(Suit::Diamonds, kAce),
                                    cd(Suit::Spades, kAce), cd(Suit::Hearts, kAce),
                                    cd(Suit::Clubs, kAce) };

    for (int safe = 0; safe < 2; ++safe) {
        ca::Rules r = ca::Rules::classic();
        r.canastaMakesRankSafe = safe != 0;
        ca::Engine e { r };
        e.newGameFromStock(canastaStock(hands, 0, spare(), cd(Suit::Diamonds, 9)), 0);

        e.drawFromStock();
        check(e.meldCards(seven), "canasta: seven aces make a canasta in one go");
        check(e.team(1).meldOfRank(kAce) != nullptr && e.team(1).meldOfRank(kAce)->isCanasta(r),
              "canasta: and it is a canasta");
        e.discard(cd(Suit::Spades, kQueen));

        // Seat 2 throws the ace onto the pile.
        e.drawFromStock();
        e.discard(cd(Suit::Hearts, kAce));
        const bool ready = e.currentSeat() == 3 && e.pile().back().rank == kAce;
        check(ready, "canasta: an ace is thrown to the side holding the ace canasta");

        // Taking the pile is the draw, so that comes first. This is the whole
        // of the rule: the ace is a safe discard against a side holding an ace
        // canasta.
        check(e.canTakePile({ cd(Suit::Spades, kAce), cd(Suit::Clubs, kAce) }) == (safe == 0),
              safe ? "canasta: a rank your side has a canasta in cannot take the pile"
                   : "canasta: and without the rule it takes the pile as usual");

        // The canasta itself stays open either way — your own side goes on
        // adding to it, which is what separates this from closing the meld.
        e.drawFromStock();
        check(e.canMeldCards({ cd(Suit::Spades, kAce) }, kAce),
              safe ? "canasta: your own side still adds to that canasta"
                   : "canasta: a canasta takes another card in the classic game");
        check(e.meldCards({ cd(Suit::Spades, kAce) }, kAce)
                  && e.team(1).meldOfRank(kAce) != nullptr
                  && e.team(1).meldOfRank(kAce)->size() == 8,
              "canasta: and the canasta grows to eight");
    }
}

// Two of the owner's family's rules, both off in the classic set.
//
// The first holds the whole opening round open: nobody lays anything down until
// every seat has played once, so the pile has something in it before anyone can
// take it. The second stops the pile being what opens you — the meld that
// captures the top card counts nothing toward the minimum, so the minimum has
// to be made up from the other melds going down beside it.
void canastaFirstRoundAndPileOpening()
{
    std::array<std::vector<Card>, 4> hands;
    hands[0] = filler(9);
    // Seat 1 leads, and can open on its very first turn with four aces — worth
    // 80 against a minimum of 50 — unless the first-round rule stops it.
    hands[1] = { cd(Suit::Spades, kAce), cd(Suit::Hearts, kAce), cd(Suit::Clubs, kAce),
                 cd(Suit::Diamonds, kAce), cd(Suit::Diamonds, 6), cd(Suit::Clubs, 5),
                 cd(Suit::Clubs, 8), cd(Suit::Spades, kJack), cd(Suit::Hearts, kJack),
                 cd(Suit::Clubs, kJack), cd(Suit::Spades, kQueen) };
    hands[2] = filler(10);
    hands[3] = filler(kKing);

    const std::vector<Card> aces { cd(Suit::Spades, kAce), cd(Suit::Hearts, kAce),
                                   cd(Suit::Clubs, kAce), cd(Suit::Diamonds, kAce) };

    for (int held = 0; held < 2; ++held) {
        ca::Rules r = ca::Rules::classic();
        r.noMeldingFirstRound = held != 0;
        ca::Engine e { r };
        e.newGameFromStock(canastaStock(hands, 0, spare(), cd(Suit::Diamonds, 9)), 0);

        check(e.meldingAllowed() == (held == 0),
              held ? "canasta: the first round starts closed to melding"
                   : "canasta: classic lets you open on the first turn");
        e.drawFromStock();
        check(e.canMeldCards(aces) == (held == 0),
              held ? "canasta: four aces cannot open in the first round"
                   : "canasta: four aces open straight away in the classic game");

        // Round the table once. Everyone draws and throws; nobody lays down.
        e.discard(cd(Suit::Spades, kQueen));
        for (int i = 0; i < 3; ++i) {
            const int seat = e.currentSeat();
            check(e.meldingAllowed() == (held == 0),
                  held ? "canasta: still closed part way round the first round"
                       : "canasta: still open part way round the first round");
            e.drawFromStock();
            e.discard(e.hand(seat).front());
        }

        check(e.currentSeat() == 1, "canasta: the first round is back round to the leader");
        check(e.meldingAllowed(), "canasta: melding is open once every seat has played");
        e.drawFromStock();
        check(e.canMeldCards(aces), "canasta: and the aces go down on the second round");
    }

    // The pile rule, in the shape it was reported: a six is thrown, and the
    // next seat holds a joker and two sixes against a minimum of 50.
    hands[2] = { joker(true), cd(Suit::Spades, 6), cd(Suit::Hearts, 6), cd(Suit::Spades, kAce),
                 cd(Suit::Hearts, kAce), cd(Suit::Clubs, kAce), cd(Suit::Diamonds, kAce),
                 cd(Suit::Clubs, kJack), cd(Suit::Spades, kJack), cd(Suit::Hearts, kJack),
                 cd(Suit::Clubs, 9) };
    const std::vector<Card> sixes { joker(true), cd(Suit::Spades, 6), cd(Suit::Hearts, 6) };
    std::vector<Card> sixesAndAces = sixes;
    sixesAndAces.insert(sixesAndAces.end(), aces.begin(), aces.end());

    for (int strict = 0; strict < 2; ++strict) {
        ca::Rules r = ca::Rules::classic();
        r.pileMeldCountsToOpen = strict == 0;
        ca::Engine e { r };
        e.newGameFromStock(canastaStock(hands, 0, spare(), cd(Suit::Diamonds, 9)), 0);

        e.drawFromStock();
        e.discard(cd(Suit::Diamonds, 6));
        const bool ready = e.currentSeat() == 2 && e.phase() == ca::Engine::Phase::Draw
            && !e.pile().empty() && e.pile().back().rank == 6 && !e.team(0).opened;
        check(ready, "canasta: reached a six on the pile with an unopened side to play");

        // The sixes come to 65 with the top card, which opens you in the classic
        // game and counts for nothing under the house rule.
        check(e.canTakePile(sixes) == (strict == 0),
              strict ? "canasta: the pile meld alone cannot open you"
                     : "canasta: classic lets the pile meld open you");
        check(e.canTakePile(sixesAndAces),
              strict ? "canasta: but four aces beside it open you and the pile comes"
                     : "canasta: aces alongside take the pile too");
    }

    // Every house rule at once, played out by four computers, because the
    // failure that matters here is a hand that cannot legally continue. Said
    // without a count: the list grows, and a stale number reads as a claim that
    // the set is complete when it is not.
    ca::Rules house = ca::Rules::classic();
    house.name = QStringLiteral("House");
    house.targetScore = 3000;
    house.noMeldingFirstRound = true;
    house.pileMeldCountsToOpen = false;
    house.canastaMakesRankSafe = true;
    house.wildsFewerThanNaturals = true;
    house.canastaNeededToScore = true;
    // The house way out (GHUB-0120). It belongs here more than any of the
    // others: it REMOVES a legal move, and removing one is how a seat ends up
    // with nothing it may do — which this loop's guard is what catches.
    house.goingOutNeedsADiscard = true;

    std::array<ca::Ai, ca::kSeats> ai { ca::Ai { ca::Level::Hard }, ca::Ai { ca::Level::Hard },
                                        ca::Ai { ca::Level::Hard }, ca::Ai { ca::Level::Hard } };
    bool finished = false;
    bool whole = true;
    bool laidTooEarly = false;
    bool tookASafeRank = false;
    int handsPlayed = 0;
    std::array<int, ca::kTeams> handsOpened { 0, 0 };
    // Several games rather than one, because "a side never opened" is a claim
    // about a run of hands and one hand proves nothing either way.
    for (const unsigned seed : { 2718u, 31415u, 1618u, 1414u }) {
    ca::Engine e { house };
    e.newGame(seed);
    finished = false;
    for (long guard = 0; guard < 40000 && !finished; ++guard) {
        if (e.phase() == ca::Engine::Phase::GameOver) {
            // The last hand is scored straight into GameOver, so it is counted
            // here rather than below.
            ++handsPlayed;
            for (int t = 0; t < ca::kTeams; ++t)
                if (e.team(t).opened)
                    ++handsOpened[std::size_t(t)];
            finished = true;
            break;
        }
        if (e.phase() == ca::Engine::Phase::HandOver) {
            // A side that never opens all hand is the shape of failure that
            // does not announce itself: the engine refuses, the computer keeps
            // playing, and nothing on screen says why.
            ++handsPlayed;
            for (int t = 0; t < ca::kTeams; ++t)
                if (e.team(t).opened)
                    ++handsOpened[std::size_t(t)];
            e.nextHand();
            continue;
        }
        if (e.cardsInPlay() != 108) {
            whole = false;
            break;
        }
        if (!e.meldingAllowed() && (!e.team(0).melds.empty() || !e.team(1).melds.empty()))
            laidTooEarly = true;
        // A pile whose top card matches one of your own canastas must never be
        // takeable — that is the safe-discard rule, watched all game long.
        const int me = ca::teamOf(e.currentSeat());
        if (!e.pile().empty() && e.phase() == ca::Engine::Phase::Draw) {
            const ca::Meld* mine = e.team(me).meldOfRank(e.pile().back().rank);
            if (mine != nullptr && mine->isCanasta(house) && e.canTakePileAtAll())
                tookASafeRank = true;
        }
        const int seat = e.currentSeat();
        ai[std::size_t(seat)].draw(e);
        if (e.phase() == ca::Engine::Phase::Play)
            ai[std::size_t(seat)].playAndDiscard(e);
    }
    if (!finished)
        break;
    }
    check(finished, "canasta: a full game plays out under all five house rules");
    check(whole, "canasta: and the pack stays whole all the way through");
    check(!laidTooEarly, "canasta: nothing reached the table during a first round");
    check(!tookASafeRank, "canasta: and no side could ever take a pile topped by its own canasta");

    std::printf("      canasta: %d hands, opened by us %d, by them %d\n", handsPlayed,
                handsOpened[0], handsOpened[1]);
    check(handsPlayed > 0 && handsOpened[0] * 2 >= handsPlayed * 1
              && handsOpened[1] * 2 >= handsPlayed * 1,
          "canasta: both sides open in most hands rather than sitting on their cards");
}

// A game to 5000 is several sittings, so it has to survive being put away. The
// test is that a position written out and read back is the same position.

// The defence against being fished (GHUB-0124). Expert reads a rank already in
// the pile as one the others have parted with, and therefore safe to throw --
// which is exactly the belief a fisher feeds. The pack now records WHO threw
// each card, and the reading counts SOURCES rather than cards.
void canastaSeesWhoThrewIt()
{
    // Every seat holds filler of two ranks plus a card it will be told to
    // throw, so the discards below are forced rather than chosen. Built from
    // one real pack, since load() checks the cards are that pack (GHUB-0283).
    std::vector<Card> pool = makeDeck(2, 4, 4);
    const auto takeCard = [&pool](const Card& c) {
        pool.erase(std::find(pool.begin(), pool.end(), c));
    };
    const Card up = cd(Suit::Clubs, 9);
    takeCard(up);
    for (const Card& c : { cd(Suit::Spades, 8), cd(Suit::Hearts, kKing), cd(Suit::Diamonds, kKing),
                           cd(Suit::Hearts, kQueen), cd(Suit::Diamonds, kQueen) })
        takeCard(c);
    const auto handOf = [&pool](int rank, const std::vector<Card>& extra) {
        std::vector<Card> v;
        for (auto it = pool.begin(); it != pool.end() && v.size() + extra.size() < 11;) {
            if (it->rank == rank || it->rank == rank + 4) {
                v.push_back(*it);
                it = pool.erase(it);
            } else {
                ++it;
            }
        }
        for (const Card& c : extra)
            v.push_back(c);
        return v;
    };

    std::array<std::vector<Card>, 4> hands;
    // Seat 0 throws nothing of interest, but it still has a turn: the order is
    // 1, 2, 3, 0, 1, so seat 1's second king is the FIFTH throw and not the
    // fourth. Getting that wrong makes the discards fail while the counts
    // still look right, which is how this check first passed for the wrong
    // reason.
    hands[0] = handOf(4, { cd(Suit::Spades, 8) });
    // Seat 1 will throw two kings -- the fisher's signature.
    hands[1] = handOf(5, { cd(Suit::Hearts, kKing), cd(Suit::Diamonds, kKing) });
    // Seats 2 and 3 throw a queen each: the table genuinely letting one go.
    hands[2] = handOf(6, { cd(Suit::Hearts, kQueen) });
    hands[3] = handOf(7, { cd(Suit::Diamonds, kQueen) });

    ca::Engine e;
    e.newGameFromStock(canastaStock(hands, 0, pool, up), 0);
    check(e.currentSeat() == 1, "canasta: seat 1 leads");

    // Seat 1 throws a king, seats 2 and 3 a queen each, seat 0 an eight, and
    // then seat 1 its second king. Five throws, four seats, three ranks.
    const Card thrown[] = { cd(Suit::Hearts, kKing), cd(Suit::Hearts, kQueen),
                            cd(Suit::Diamonds, kQueen), cd(Suit::Spades, 8),
                            cd(Suit::Diamonds, kKing) };
    bool allThrown = true;
    for (const Card& c : thrown) {
        e.drawFromStock();
        allThrown = allThrown && e.discard(c);
    }
    check(allThrown, "canasta: the five discards all went");

    const auto inPile = [&e](int rank) {
        return int(std::count_if(e.pile().begin(), e.pile().end(),
                                 [rank](const Card& c) { return c.rank == rank; }));
    };
    check(inPile(kKing) == 2 && inPile(kQueen) == 2,
          "canasta: two kings and two queens are in the pack");
    check(e.pileRankSources(kKing) == 1,
          "canasta: but the two kings came from ONE seat, so they are one source");
    check(e.pileRankSources(kQueen) == 2,
          "canasta: while the two queens came from two, so they are two");
    check(e.pileRankSources(9) == 1,
          "canasta: and the deal's own up-card counts once, having come from no hand");
    check(e.pileThrownBy(0) == -1, "canasta: the up-card was thrown by nobody");

    // A seat reading the pack must not count its OWN discards. Its earlier throw
    // is still lying there, and reading it back as the table parting with the
    // rank is a seat believing its own bait -- which made Expert more willing to
    // throw the second of a pair, not less.
    int kingSeat = -1;
    for (int i = 0; i < int(e.pile().size()); ++i)
        if (e.pile()[std::size_t(i)].rank == kKing)
            kingSeat = e.pileThrownBy(i);
    check(kingSeat >= 0, "canasta: the kings were thrown by a seat at the table");
    check(e.pileRankSources(kKing, kingSeat) == 0,
          "canasta: and that seat reading the pack counts none of its own kings");
    check(e.pileRankSources(9, kingSeat) == 1,
          "canasta: while the up-card nobody threw still counts, whoever is asking");

    // Restoring a save keeps it. Nothing else in the engine would notice the
    // provenance going missing, and a hand resumed mid-play is exactly when a
    // fisher is halfway through baiting you.
    QByteArray blob;
    {
        QDataStream out(&blob, QIODevice::WriteOnly);
        out.setVersion(QDataStream::Qt_6_0);
        e.save(out);
    }
    ca::Engine resumed;
    {
        QDataStream in(blob);
        in.setVersion(QDataStream::Qt_6_0);
        check(resumed.load(in), "canasta: the position saves and reads back");
    }
    check(resumed.pileRankSources(kKing) == 1 && resumed.pileRankSources(kQueen) == 2,
          "canasta: and who threw what survives the round trip");
}

void canastaSaveAndResume()
{
    ca::Rules house = ca::Rules::classic();
    house.name = QStringLiteral("House");
    house.targetScore = 2000;
    house.canastaMakesRankSafe = true;
    house.wildsFewerThanNaturals = true;
    house.canastaNeededToScore = true;
    // Both default false, so a tail that stops short brings them back false and
    // the round-trip check below goes red. They were carried by no tail at all
    // until then, so a resumed House game silently lost them.
    house.freezeCardMakesATee = true;
    house.canastasStackOnRedThrees = true;

    ca::Engine e { house };
    e.newGame(1234);
    std::array<ca::Ai, ca::kSeats> ai { ca::Ai { ca::Level::Hard }, ca::Ai { ca::Level::Hard },
                                        ca::Ai { ca::Level::Hard }, ca::Ai { ca::Level::Hard } };
    // Far enough in that there are melds on the table and a pile to take.
    for (int turn = 0; turn < 40; ++turn) {
        if (e.phase() == ca::Engine::Phase::HandOver || e.phase() == ca::Engine::Phase::GameOver)
            break;
        const int seat = e.currentSeat();
        ai[std::size_t(seat)].draw(e);
        if (e.phase() == ca::Engine::Phase::Play)
            ai[std::size_t(seat)].playAndDiscard(e);
    }

    QByteArray blob;
    {
        QDataStream out(&blob, QIODevice::WriteOnly);
        out.setVersion(QDataStream::Qt_6_0);
        e.save(out);
    }
    check(!blob.isEmpty(), "canasta: a game in progress writes out");

    ca::Engine back;
    QDataStream in(blob);
    in.setVersion(QDataStream::Qt_6_0);
    check(back.load(in), "canasta: and reads back");

    bool same = back.currentSeat() == e.currentSeat() && back.phase() == e.phase()
        && back.stockCount() == e.stockCount() && back.pile() == e.pile()
        && back.dealer() == e.dealer() && back.pileFrozen() == e.pileFrozen()
        && back.rules().targetScore == house.targetScore && back.rules().canastaMakesRankSafe
        && back.rules().canastaNeededToScore && back.rules().freezeCardMakesATee
        && back.rules().canastasStackOnRedThrees
        && back.openRequirement(0) == e.openRequirement(0);
    for (int s = 0; s < ca::kSeats; ++s)
        same = same && back.hand(s) == e.hand(s);
    for (int t = 0; t < ca::kTeams; ++t) {
        same = same && back.team(t).score == e.team(t).score
            && back.team(t).opened == e.team(t).opened
            && back.team(t).melds.size() == e.team(t).melds.size()
            && back.team(t).redThrees.size() == e.team(t).redThrees.size();
        for (std::size_t i = 0; i < e.team(t).melds.size() && same; ++i)
            same = same && back.team(t).melds[i].cards == e.team(t).melds[i].cards;
    }
    check(same, "canasta: the resumed table is the same table");
    // The loop above was meant to leave melds on the table; say so, so a save
    // with none cannot pass the meld comparison by comparing nothing.
    check(!e.team(0).melds.empty() || !e.team(1).melds.empty(),
          "canasta: the saved position has melds on the table");
    check(back.cardsInPlay() == 108, "canasta: with the whole pack still in it");

    // And it carries on rather than merely looking right. A hand that had
    // already finished is dealt on, which is exactly what resuming into one
    // should do.
    // The turn has to change something: the pack is whole after a turn that did
    // nothing at all (GHUB-0341, tests-20).
    bool played = false;
    for (int turn = 0; turn < 20 && !played; ++turn) {
        if (back.phase() == ca::Engine::Phase::GameOver)
            break;
        if (back.phase() == ca::Engine::Phase::HandOver) {
            back.nextHand();
            continue;
        }
        const int seat = back.currentSeat();
        const int stockBefore = back.stockCount();
        const std::vector<Card> pileBefore = back.pile();
        ai[std::size_t(seat)].draw(back);
        if (back.phase() == ca::Engine::Phase::Play)
            ai[std::size_t(seat)].playAndDiscard(back);
        played = back.cardsInPlay() == 108
            && (back.stockCount() != stockBefore || back.pile() != pileBefore);
    }
    check(played || back.phase() == ca::Engine::Phase::GameOver,
          "canasta: and the resumed game plays on");

    // Junk must be refused rather than half-read.
    ca::Engine fresh;
    fresh.newGame(99);
    const std::vector<Card> before = fresh.hand(0);
    QByteArray rubbish = blob.left(blob.size() / 3);
    QDataStream bad(rubbish);
    bad.setVersion(QDataStream::Qt_6_0);
    check(!fresh.load(bad), "canasta: a truncated save is refused");
    check(fresh.hand(0) == before, "canasta: and refusing one changes nothing");
}

// Sorting a hand is cosmetic, so the two things worth proving are that the
// order is the one a player expects and that nothing is lost on the way.
void canastaHandSort()
{
    check(ca::sortsBefore(joker(true), cd(Suit::Spades, 2)), "canasta: jokers lead the fan");
    check(ca::sortsBefore(cd(Suit::Spades, 2), cd(Suit::Hearts, kAce)),
          "canasta: then the twos, the other wild card");
    check(ca::sortsBefore(cd(Suit::Hearts, kAce), cd(Suit::Clubs, kKing)),
          "canasta: aces above kings");
    check(ca::sortsBefore(cd(Suit::Clubs, kKing), cd(Suit::Clubs, 4)),
          "canasta: and downward from there");
    check(ca::sortsBefore(cd(Suit::Clubs, 4), cd(Suit::Spades, 3)),
          "canasta: black threes at the far end");
    check(!ca::sortsBefore(cd(Suit::Clubs, kKing), cd(Suit::Clubs, kKing)),
          "canasta: a card does not sort before itself");

    ca::Engine e;
    e.newGame(9001);
    const std::vector<Card> before = e.hand(0);
    e.sortHand(0);
    const std::vector<Card>& after = e.hand(0);

    check(after.size() == before.size(), "canasta: sorting keeps the hand the same size");
    std::vector<Card> pool = before;
    bool same = true;
    for (const Card& c : after) {
        auto it = std::find(pool.begin(), pool.end(), c);
        if (it == pool.end()) {
            same = false;
            break;
        }
        pool.erase(it);
    }
    check(same && pool.empty(), "canasta: sorting deals no new card and drops none");

    bool ordered = true;
    for (std::size_t i = 1; i < after.size(); ++i)
        if (ca::sortsBefore(after[i], after[i - 1]))
            ordered = false;
    check(ordered, "canasta: a sorted hand is in order");
    check(e.cardsInPlay() == 108, "canasta: the pack is still whole after a sort");
}

// ---------------------------------------------------------------------------
// Saved boards
// ---------------------------------------------------------------------------

// GHUB-0447: every technique, asked for at every position on the way through
// seeded puzzles, only ever says what the one answer bears out, and each hint's
// chain of steps ends on a right digit.
void sudokuTechniquesHold()
{
    using sudoku::Technique;
    std::array<int, sudoku::kTechniques> seen {};
    int wrong = 0;
    int unfounded = 0;
    int trusting = 0;
    int badChain = 0;
    int unfinished = 0;
    int longest = 0;
    for (int seed = 1; seed <= 150; ++seed) {
        const SeedPin pin(static_cast<unsigned>(seed));
        SudokuGrid grid;
        grid.generate(SudokuGrid::Level::Hard);
        const auto answer = [&grid](int square) { return grid.solution(square / 9, square % 9); };
        sudoku::Digits digits = grid.digits();
        sudoku::Notes notes = sudoku::notesFor(digits);
        while (std::optional<sudoku::Step> next = sudoku::nextStep(digits, notes)) {
            for (int t = 0; t < int(Technique::Trial); ++t) {
                std::optional<sudoku::Step> step = sudoku::find(Technique(t), digits, notes);
                if (!step)
                    continue;
                ++seen[std::size_t(t)];
                unfounded += !sudoku::holds(*step, digits, notes);
                wrong += step->places() && step->digit != answer(step->square);
                for (const auto& [square, out] : step->removed)
                    wrong += (out >> unsigned(answer(square) - 1) & 1u) != 0 || (out & ~notes[std::size_t(square)]) != 0;
                // The check itself: a step claiming more than its pattern gives.
                if (step->places()) {
                    step->digit = step->digit % 9 + 1;
                    step->digits = std::uint16_t(1u << unsigned(step->digit - 1));
                } else {
                    const int square = step->removed[0].first;
                    step->removed[0].second = std::uint16_t(1u << unsigned(answer(square) - 1));
                }
                trusting += sudoku::holds(*step, digits, notes);
            }
            const std::vector<sudoku::Step> chain = sudoku::stepsToNextDigit(digits, notes);
            sudoku::Digits d = digits;
            sudoku::Notes n = notes;
            for (const sudoku::Step& step : chain) {
                badChain += !sudoku::holds(step, d, n) || step.places() != (&step == &chain.back());
                sudoku::apply(step, d, n);
            }
            badChain += chain.empty() || chain.back().digit != answer(chain.back().square);
            longest = std::max(longest, int(chain.size()));
            sudoku::apply(*next, digits, notes);
        }
        for (int i = 0; i < sudoku::kSquares; ++i)
            unfinished += digits[std::size_t(i)] != answer(i);
    }
    std::printf("      sudoku techniques met:");
    for (const int n : seen)
        std::printf(" %d", n);
    std::printf("; longest chain %d\n", longest);
    check(std::all_of(seen.begin(), seen.end() - 1, [](int n) { return n > 0; }),
          "sudoku solver: the seeded puzzles meet every technique");
    check(wrong == 0, "sudoku solver: no technique places a wrong digit or rules out a right one");
    check(unfounded == 0, "sudoku solver: every pattern named is really on the grid");
    check(trusting == 0, "sudoku solver: and a step claiming the opposite is caught");
    check(badChain == 0, "sudoku solver: every hint's steps hold one after another, and end on a right digit");
    check(unfinished == 0, "sudoku solver: the techniques alone finish every Hard puzzle");
}

void sudokuLevelsAreRated()
{
    const struct { const char* name; SudokuGrid::Level level; } kLevels[] = {
        { "easy", SudokuGrid::Level::Easy }, { "medium", SudokuGrid::Level::Medium }, { "hard", SudokuGrid::Level::Hard },
    };
    for (const auto& entry : kLevels) {
        int fits = 0;
        int unique = 0;
        for (int seed = 1; seed <= 60; ++seed) {
            const SeedPin pin(static_cast<unsigned>(seed));
            SudokuGrid grid;
            grid.generate(entry.level);
            fits += SudokuGrid::fitsLevel(sudoku::hardest(grid.digits()), entry.level);
            unique += SudokuGrid::countSolutions(grid.digits(), 2) == 1;
        }
        std::printf("      sudoku %s: %d of 60 fit the level, %d have one answer\n", entry.name, fits, unique);
        check(fits == 60 && unique == 60, "sudoku: every puzzle fits its level and has one answer");
    }
}

// GHUB-0447: Undo and Redo go back and forth exactly, pencil marks and
// struck-out marks included, and a save keeps both or drops both.
void sudokuUndoGoesBackExactly()
{
    const SeedPin pin(7);
    std::mt19937 rng(447);
    SudokuGrid grid;
    grid.generate(SudokuGrid::Level::Medium);
    using Picture = std::tuple<std::array<int, SudokuGrid::kCells>, sudoku::Notes, sudoku::Notes>;
    const auto picture = [](const SudokuGrid& g) {
        sudoku::Notes marks {};
        for (int i = 0; i < SudokuGrid::kCells; ++i)
            marks[std::size_t(i)] = g.marks(i / 9, i % 9);
        return Picture { g.digits(), marks, g.autoMarks() };
    };
    check(!grid.canUndo() && grid.undo() == -1 && grid.redo() == -1, "sudoku undo: a new puzzle has nothing to undo");
    std::vector<Picture> seen { picture(grid) };
    for (int i = 0; i < 1500; ++i) {
        const int row = int(rng() % 9);
        const int col = int(rng() % 9);
        const int digit = int(rng() % 10);
        switch (rng() % 5) {
        case 0: grid.set(row, col, digit); break;
        case 1: grid.toggleMark(row, col, digit); break;
        case 2: grid.toggleStruck(row, col, digit); break;
        case 3: grid.clearMarks(row, col); break;
        default: grid.set(row, col, 0); break;
        }
        const Picture now = picture(grid);
        if (now != seen.back())
            seen.push_back(now);
    }
    int astray = 0;
    int back = 0;
    for (std::size_t i = seen.size(); i-- > 1; ++back)
        astray += grid.undo() < 0 || picture(grid) != seen[i - 1];
    std::printf("      sudoku undo: %d changes taken back, %d astray\n", back, astray);
    check(!grid.canUndo(), "sudoku undo: only what changed the grid can be undone");
    check(back > 200 && astray == 0 && picture(grid) == seen.front(), "sudoku undo: every change is taken back exactly");
    for (int i = 0; i < back / 2; ++i)
        grid.redo();

    QByteArray blob;
    {
        QDataStream out(&blob, QIODevice::WriteOnly);
        grid.save(out);
        grid.saveHistory(out);
    }
    const auto reload = [](const QByteArray& from, SudokuGrid& into) {
        QDataStream in(from);
        return std::pair { into.load(in), into.loadHistory(in) };
    };
    SudokuGrid kept;
    check(reload(blob, kept) == std::pair { true, true } && picture(kept) == picture(grid), "sudoku undo: the history is saved");
    int forward = 0;
    while (grid.redo() >= 0 && kept.redo() >= 0)
        forward += picture(kept) == picture(grid);
    check(forward == back - back / 2 && picture(grid) == seen.back(), "sudoku undo: and Redo goes on from there to the end");
    while (kept.undo() >= 0) { }
    check(picture(kept) == seen.front(), "sudoku undo: and Undo all the way back to the start");

    const int gridBytes = 81 * 3 + 81 * 2;
    int refused = 0;
    int lost = 0;
    for (int i = 0; i < 300; ++i) {
        QByteArray damaged = blob;
        if (i % 2 == 0)
            damaged.truncate(gridBytes + int(rng() % unsigned(blob.size() - gridBytes)));
        else
            damaged[gridBytes + 162 + 4 + int(rng() % 400)] = char(rng());
        SudokuGrid other;
        const auto [puzzle, history] = reload(damaged, other);
        lost += !puzzle;
        refused += !history;
        if (!history && (other.canUndo() || other.canRedo()))
            check(false, "sudoku undo: a refused history leaves nothing to undo");
    }
    check(lost == 0, "sudoku undo: a damaged history still leaves the puzzle");
    check(refused > 150, "sudoku undo: a history that does not lead to the grid is dropped");

    SudokuGrid ones;
    ones.generate(SudokuGrid::Level::Hard);
    for (int i = 0; i < SudokuGrid::kCells; ++i)
        for (const int digit : { 1, 9 })
            ones.toggleMark(i / 9, i % 9, digit);
    QByteArray marked;
    {
        QDataStream out(&marked, QIODevice::WriteOnly);
        ones.save(out);
    }
    QDataStream in(marked);
    SudokuGrid read;
    check(read.load(in) && picture(read) == picture(ones), "sudoku load: a pencilled 1 comes back, and so does a 9");
}

// GHUB-0283 (puzzles-arcade-08, puzzles-arcade-09). Builds a Sudoku blob by
// hand from a patterned solved grid, so each case changes one thing.
void sudokuLoadRefusesWhatTheGameCannotMake()
{
    std::array<int, SudokuGrid::kCells> solution {};
    for (int r = 0; r < 9; ++r)
        for (int c = 0; c < 9; ++c)
            solution[std::size_t(SudokuGrid::index(r, c))] = (r * 3 + r / 3 + c) % 9 + 1;

    auto loads = [](const std::array<int, SudokuGrid::kCells>& sol,
                    const std::array<int, SudokuGrid::kCells>& puzzle,
                    const std::array<int, SudokuGrid::kCells>& working,
                    const std::array<std::uint16_t, SudokuGrid::kCells>& marks) {
        QByteArray blob;
        {
            QDataStream out(&blob, QIODevice::WriteOnly);
            for (int v : sol) out << qint8(v);
            for (int v : puzzle) out << qint8(v);
            for (int v : working) out << qint8(v);
            for (std::uint16_t m : marks) out << quint16(m);
        }
        QDataStream in(blob);
        SudokuGrid grid;
        return grid.load(in);
    };

    // One clue taken out: still exactly one solution.
    std::array<int, SudokuGrid::kCells> puzzle = solution;
    puzzle[0] = 0;
    std::array<int, SudokuGrid::kCells> working = puzzle;
    std::array<std::uint16_t, SudokuGrid::kCells> marks {};
    check(loads(solution, puzzle, working, marks),
          "sudoku load: a one-gap puzzle is taken back");

    // The player filled the gap, and the square still carries pencil marks:
    // set() clears them, so the game never writes this.
    working[0] = solution[0];
    marks[0] = std::uint16_t(1u << 3);
    check(!loads(solution, puzzle, working, marks),
          "sudoku load: pencil marks on a filled square are refused");

    // An empty puzzle has countless solutions; the stored one is a guess.
    std::array<int, SudokuGrid::kCells> blank {};
    std::array<std::uint16_t, SudokuGrid::kCells> noMarks {};
    check(!loads(solution, blank, blank, noMarks),
          "sudoku load: a puzzle with more than one solution is refused");
}

// GHUB-0283 (boards-08). Positions no game reaches: Reversi never lifts a
// disc, so the four centre squares are always filled; a draughts man crowns
// the moment it reaches the far row, so none stands there uncrowned.
void boardsRefuseWhatTheGameCannotReach()
{
    const Board reversi;
    std::array<Cell, kCells> hollow = reversi.cells();
    hollow[std::size_t(3 * 8 + 3)] = Cell::Empty;
    hollow[0] = Cell::Black;   // still four discs, just not where they started
    check(!Board().restore(hollow),
          "saves: a Reversi board with an empty centre square is refused");

    const DraughtsBoard opening;
    for (const Piece man : { Piece::RedMan, Piece::WhiteMan }) {
        // Red crowns on row 0, White on the last row: put one man there in
        // place of an enemy man, so both counts stay legal.
        const int farRow = (man == Piece::RedMan) ? 0 : 7;
        const Piece enemy = (man == Piece::RedMan) ? Piece::WhiteMan : Piece::RedMan;
        std::vector<Piece> cells = opening.cells();
        for (Piece& p : cells) {
            if (p == man) {
                p = Piece::Empty;   // one off its home rows ...
                break;
            }
        }
        for (int col = 0; col < 8; ++col) {
            Piece& p = cells[std::size_t(farRow * 8 + col)];
            if (p == enemy) {
                p = man;            // ... onto its crowning row, uncrowned
                break;
            }
        }
        check(!DraughtsBoard().restore(cells),
              man == Piece::RedMan
                  ? "saves: a red man standing uncrowned on its crowning row is refused"
                  : "saves: a white man standing uncrowned on its crowning row is refused");
    }
}

// GHUB-0441. All-computer games, each seat at a level of its own: every card
// chosen is legal, and the stronger level takes fewer points. Seats 0 and 2
// play one level and 1 and 3 another, over seeded games, so a rung is the
// same on every run.
namespace {
struct HeartsLadder {
    int strong = 0; // points taken by seats 0 and 2
    int weak = 0;   // by seats 1 and 3
    bool legal = true;
    int games = 0;
};

HeartsLadder heartsMatch(HeartsEngine::Level strong, HeartsEngine::Level weak, int games)
{
    HeartsLadder out;
    for (int g = 0; g < games; ++g) {
        const SeedPin pin(unsigned(7000 + g));
        HeartsEngine e;
        for (int seat = 0; seat < HeartsEngine::kPlayers; ++seat)
            e.setSeatLevel(seat, seat % 2 == 0 ? strong : weak);
        e.newGame();
        int guard = 0;
        while (e.phase() != HeartsEngine::Phase::GameOver && guard++ < 4000) {
            if (e.phase() == HeartsEngine::Phase::Passing) {
                for (int p = 0; p < HeartsEngine::kPlayers; ++p)
                    e.setPass(p, e.chooseAiPass(p));
                e.executePass();
                continue;
            }
            if (e.phase() == HeartsEngine::Phase::HandOver) {
                e.nextHand();
                continue;
            }
            if (e.trickComplete()) {
                e.collectTrick();
                continue;
            }
            const int seat = e.currentPlayer();
            if (!e.playCard(seat, e.chooseAiCard(seat))) {
                out.legal = false;
                break;
            }
        }
        for (int seat = 0; seat < HeartsEngine::kPlayers; ++seat)
            (seat % 2 == 0 ? out.strong : out.weak) += e.total(seat);
        ++out.games;
    }
    return out;
}
} // namespace

void heartsLevelsDiffer()
{
    using L = HeartsEngine::Level;
    constexpr int kGames = 40;
    const HeartsLadder mediumEasy = heartsMatch(L::Medium, L::Easy, kGames);
    const HeartsLadder hardEasy = heartsMatch(L::Hard, L::Easy, kGames);
    const HeartsLadder hardMedium = heartsMatch(L::Hard, L::Medium, kGames);
    std::printf("      hearts levels over %d games, points taken: medium %d v easy %d, hard %d v easy %d, "
                "hard %d v medium %d\n",
                kGames, mediumEasy.strong, mediumEasy.weak, hardEasy.strong, hardEasy.weak, hardMedium.strong,
                hardMedium.weak);
    check(mediumEasy.legal && hardEasy.legal && hardMedium.legal, "hearts levels: every card each level plays is legal");
    check(mediumEasy.strong < mediumEasy.weak, "hearts levels: Medium takes fewer points than Easy");
    check(hardEasy.strong < hardEasy.weak, "hearts levels: Hard takes fewer points than Easy");
    check(hardMedium.strong < hardMedium.weak, "hearts levels: Hard takes fewer points than Medium");
}

// GHUB-0441. Each level's choice, and the reason it gives, on a hand-built
// position: a later trick, hearts unbroken unless said.
namespace {
HeartsEngine heartsAt(const std::array<std::vector<Card>, HeartsEngine::kPlayers>& hands,
                      const std::vector<std::pair<int, Card>>& trick, int leader, bool broken, bool& ok)
{
    const int held = int(hands[std::size_t((leader + int(trick.size())) % 4)].size());
    QByteArray blob;
    {
        QDataStream out(&blob, QIODevice::WriteOnly);
        for (const std::vector<Card>& h : hands)
            cardcodec::writePile(out, h);
        for (int i = 0; i < HeartsEngine::kPlayers; ++i)
            cardcodec::writePile(out, {});
        for (int i = 0; i < 2 * HeartsEngine::kPlayers; ++i)
            out << qint32(0);
        out << qint32(trick.size());
        for (const std::pair<int, Card>& played : trick) {
            out << qint8(played.first);
            cardcodec::writeCard(out, played.second);
        }
        out << qint8(HeartsEngine::Phase::Playing) << qint32(0) << qint8((leader + int(trick.size())) % 4)
            << qint8(leader) << qint8(leader) << qint8(HeartsEngine::kCardsPerHand - held) << qint8(broken ? 1 : 0);
    }
    QDataStream in(blob);
    HeartsEngine e;
    ok = e.load(in);
    return e;
}

Card hc(Suit s, int rank)
{
    return Card { s, rank, true };
}
} // namespace

void heartsLevelsGiveTheirReasons()
{
    using L = HeartsEngine::Level;
    using W = HeartsEngine::Why;
    const Suit C = Suit::Clubs;
    const Suit D = Suit::Diamonds;
    const Suit H = Suit::Hearts;
    const Suit S = Suit::Spades;
    bool ok = false;

    {
        const std::array<std::vector<Card>, 4> hands { {
            { hc(D, 2), hc(D, 3), hc(D, 4) }, { hc(D, 5), hc(D, 6) },
            { hc(C, 5), hc(D, 9), hc(D, kKing) }, { hc(D, 7), hc(D, 8), hc(D, 10) },
        } };
        HeartsEngine e = heartsAt(hands, { { 1, hc(S, 10) } }, 1, false, ok);
        e.setSeatLevel(2, L::Hard);
        const auto play = e.chooseAiPlay(2);
        check(ok && play.card == hc(C, 5) && play.why == W::ShedShortSuit,
              "hearts: shedding a short suit is distinct from shedding highest");
    }
    {
        const std::array<std::vector<Card>, 4> hands { {
            { hc(S, kQueen), hc(S, 9) }, { hc(D, 2) }, { hc(D, 3) }, { hc(D, 4) },
        } };
        HeartsEngine e = heartsAt(hands, { { 1, hc(S, 2) }, { 2, hc(S, 3) }, { 3, hc(S, 4) } }, 1, false, ok);
        e.setSeatLevel(0, L::Hard);
        const auto play = e.chooseAiPlay(0);
        check(ok && play.card == hc(S, 9) && play.why == W::KeepQueen,
              "hearts: keeping the queen has its own reason");
    }

    // West led the 10 of clubs; North holds the 2, 9 and jack of clubs.
    {
        const std::array<std::vector<Card>, 4> hands { {
            { hc(D, 2), hc(D, 3), hc(D, 4) },
            { hc(D, 5), hc(D, 6) },
            { hc(C, 2), hc(C, 9), hc(C, kJack) },
            { hc(D, 7), hc(D, 8), hc(D, 9) },
        } };
        HeartsEngine e = heartsAt(hands, { { 1, hc(C, 10) } }, 1, false, ok);
        check(ok, "hearts reasons: the ducking position loads");
        e.setSeatLevel(2, L::Medium);
        const HeartsEngine::AiPlay medium = e.chooseAiPlay(2);
        check(medium.card == hc(C, 9) && medium.why == W::Duck && medium.winning == hc(C, 10),
              "hearts reasons: Medium ducks with the 9 under the 10, and says so");
        e.setSeatLevel(2, L::Easy);
        const HeartsEngine::AiPlay easy = e.chooseAiPlay(2);
        check(easy.card == hc(C, kJack) && easy.why == W::GetRidOfHigh,
              "hearts reasons: Easy spends its jack while the trick has no points, a hasty player's mistake");
    }
    // West led the king of spades; North holds the queen and the 3.
    {
        const std::array<std::vector<Card>, 4> hands { {
            { hc(D, 2), hc(D, 3), hc(D, 4) },
            { hc(D, 5), hc(D, 6) },
            { hc(S, kQueen), hc(S, 3), hc(C, 4) },
            { hc(D, 7), hc(D, 8), hc(D, 9) },
        } };
        HeartsEngine e = heartsAt(hands, { { 1, hc(S, kKing) } }, 1, false, ok);
        e.setSeatLevel(2, L::Hard);
        const HeartsEngine::AiPlay hard = e.chooseAiPlay(2);
        check(ok && hard.card == hc(S, kQueen) && hard.why == W::QueenUnderSpade,
              "hearts reasons: Hard drops the queen under the king");
        e.setSeatLevel(2, L::Medium);
        check(e.chooseAiPlay(2).card == hc(S, kQueen) && e.chooseAiPlay(2).why == W::Duck,
              "hearts reasons: Medium plays the queen as its highest card under the king");
    }
    // North to lead, holding low spades, with the queen still out.
    {
        const std::array<std::vector<Card>, 4> hands { {
            { hc(S, kQueen), hc(D, 3), hc(D, 4) },
            { hc(D, 5), hc(D, 6), hc(D, 10) },
            { hc(S, 5), hc(S, 9), hc(D, 2) },
            { hc(D, 7), hc(D, 8), hc(D, 9) },
        } };
        HeartsEngine e = heartsAt(hands, {}, 2, false, ok);
        e.setSeatLevel(2, L::Hard);
        const HeartsEngine::AiPlay hard = e.chooseAiPlay(2);
        check(ok && hard.card == hc(S, 9) && hard.why == W::LeadSpadeForQueen,
              "hearts reasons: Hard leads a spade below the queen to draw her out");
        e.setSeatLevel(2, L::Medium);
        const HeartsEngine::AiPlay medium = e.chooseAiPlay(2);
        check(medium.card == hc(D, 2) && medium.why == W::LeadLow, "hearts reasons: Medium leads its lowest");
    }
    // East led a club; North has none, and holds the queen of spades and the ace of hearts.
    {
        const std::array<std::vector<Card>, 4> hands { {
            { hc(D, 2), hc(D, 3), hc(D, 4) },
            { hc(D, 5), hc(D, 6), hc(D, 10) },
            { hc(S, kQueen), hc(H, kAce), hc(D, 9) },
            { hc(D, 7), hc(D, 8) },
        } };
        HeartsEngine e = heartsAt(hands, { { 3, hc(C, 5) } }, 3, true, ok);
        // East led, so seat 0 then seats 1 and 2 follow; play seats 0 and 1 first.
        e.playCard(0, hc(D, 2));
        e.playCard(1, hc(D, 5));
        e.setSeatLevel(2, L::Medium);
        const HeartsEngine::AiPlay medium = e.chooseAiPlay(2);
        check(ok && medium.card == hc(S, kQueen) && medium.why == W::ShedQueen,
              "hearts reasons: Medium, out of clubs, gives the queen away");
        e.setSeatLevel(2, L::Easy);
        const HeartsEngine::AiPlay easy = e.chooseAiPlay(2);
        check(easy.card == hc(H, kAce) && easy.why == W::ShedHeart,
              "hearts reasons: Easy sheds its highest card, the ace of hearts, and keeps the queen");
    }
}

// GHUB-0283 (canasta-core-hearts-02, -05). A hand-written Hearts engine save,
// so each case changes exactly one thing about a position the game reaches.
namespace {
struct HeartsSave {
    std::array<std::vector<Card>, HeartsEngine::kPlayers> hands;
    std::array<std::vector<Card>, HeartsEngine::kPlayers> passes;
    std::vector<std::pair<int, Card>> trick;
    HeartsEngine::Phase phase = HeartsEngine::Phase::Playing;
    int current = 0;
    int leader = 0;
    int hand = 0;
    int tricksPlayed = 0;
};

HeartsSave heartsDealt()
{
    HeartsSave s;
    const std::vector<Card> pack = makeDeck(1, 4);
    for (std::size_t i = 0; i < pack.size(); ++i)
        s.hands[i / 13].push_back(pack[i]);
    return s;
}

// Seat `seat` plays its last card into the trick.
void heartsPlays(HeartsSave& s, int seat)
{
    s.trick.emplace_back(seat, s.hands[std::size_t(seat)].back());
    s.hands[std::size_t(seat)].pop_back();
}

bool heartsLoads(const HeartsSave& s)
{
    QByteArray blob;
    {
        QDataStream out(&blob, QIODevice::WriteOnly);
        for (const std::vector<Card>& h : s.hands)
            cardcodec::writePile(out, h);
        for (const std::vector<Card>& p : s.passes)
            cardcodec::writePile(out, p);
        for (int i = 0; i < 2 * HeartsEngine::kPlayers; ++i)
            out << qint32(0);   // totals, then this hand's points
        out << qint32(s.trick.size());
        for (const std::pair<int, Card>& played : s.trick) {
            out << qint8(played.first);
            cardcodec::writeCard(out, played.second);
        }
        out << qint8(s.phase) << qint32(s.hand) << qint8(s.current) << qint8(s.leader)
            << qint8(-1) << qint8(s.tricksPlayed) << qint8(0);
    }
    QDataStream in(blob);
    HeartsEngine engine;
    return engine.load(in);
}
} // namespace

void heartsLoadChecksWhoseTurnItIs()
{
    HeartsSave good = heartsDealt();
    good.leader = 1;
    heartsPlays(good, 1);
    good.current = 2;
    check(heartsLoads(good), "hearts load: seat 1 led and seat 2 is to play");

    HeartsSave wrongSeat = heartsDealt();
    wrongSeat.leader = 1;
    wrongSeat.trick.emplace_back(1, wrongSeat.hands[2].back());   // seat 2's card, said to be seat 1's
    wrongSeat.hands[2].pop_back();
    wrongSeat.current = 2;
    check(!heartsLoads(wrongSeat),
          "hearts load: a short seat that has no card on the table is refused");

    HeartsSave skipped = heartsDealt();
    skipped.leader = 1;
    heartsPlays(skipped, 1);
    heartsPlays(skipped, 3);
    skipped.current = 3;
    check(!heartsLoads(skipped), "hearts load: a trick that skips a seat is refused");

    HeartsSave wrongTurn = good;
    wrongTurn.current = 3;
    check(!heartsLoads(wrongTurn), "hearts load: the turn on a seat other than the next is refused");

    HeartsSave played = heartsDealt();
    for (std::vector<Card>& h : played.hands)
        h.clear();
    played.tricksPlayed = HeartsEngine::kCardsPerHand;
    check(!heartsLoads(played), "hearts load: thirteen tricks played and still playing is refused");
    played.phase = HeartsEngine::Phase::HandOver;
    check(heartsLoads(played), "hearts load: thirteen tricks played at the end of a hand loads");

    played.phase = HeartsEngine::Phase::Passing;
    check(!heartsLoads(played), "hearts: no passing after tricks");
    good.phase = HeartsEngine::Phase::Passing;
    check(!heartsLoads(good), "hearts: no passing with a card down");
    HeartsSave passing = heartsDealt();
    passing.phase = HeartsEngine::Phase::HandOver;
    check(!heartsLoads(passing), "hearts: hand over requires thirteen tricks");
    passing.phase = HeartsEngine::Phase::GameOver;
    check(!heartsLoads(passing), "hearts: game over requires thirteen tricks");
    passing.phase = HeartsEngine::Phase::Passing;
    passing.hand = 3;
    check(!heartsLoads(passing), "hearts: no passing on hold");
    passing.hand = 0;
    const std::vector<Card>& h1 = passing.hands[1];
    passing.passes[1] = { h1[0], h1[1], h1[2] };
    check(heartsLoads(passing), "hearts load: a pass of three different cards loads");
    passing.passes[1] = { h1[0], h1[0], h1[1] };
    check(!heartsLoads(passing), "hearts load: a pass naming one card twice is refused");
}

// GHUB-0283 (canasta-core-hearts-16, -17, -18). Each case edits one field of
// a real save in place, so the file still parses and only that field lies.
// The map below walks Engine::save()'s format to find where each field sits.
namespace {
struct CanastaMap {
    std::vector<std::pair<qint64, Card>> hand0;
    std::vector<std::pair<qint64, Card>> stock;
    qint64 phase = -1;
    qint64 team0Melds = -1;
    qint64 firstMeldRank = -1;
    int firstRank = -1;
    qint64 team0Score = -1;
};

CanastaMap canastaMapOf(const QByteArray& blob)
{
    CanastaMap m;
    QBuffer buf;
    buf.setData(blob);
    buf.open(QIODevice::ReadOnly);
    QDataStream in(&buf);
    in.setVersion(QDataStream::Qt_6_0);
    quint32 version = 0;
    in >> version;
    for (int set = 0; set < 2; ++set) {
        QString name;
        in >> name;
        qint32 n = 0;
        for (int i = 0; i < 24; ++i)
            in >> n;
        bool flag = false;
        for (int i = 0; i < 9; ++i)
            in >> flag;
    }
    const auto cards = [&](std::vector<std::pair<qint64, Card>>* into) {
        qint32 n = 0;
        in >> n;
        for (qint32 i = 0; i < n; ++i) {
            const qint64 at = buf.pos();
            qint8 suit = 0;
            qint16 rank = 0;
            bool up = false;
            qint8 deck = 0;
            in >> suit >> rank >> up >> deck;
            if (into != nullptr)
                into->emplace_back(at, Card { Suit(suit), int(rank), up, int(deck) });
        }
    };
    for (int seat = 0; seat < ca::kSeats; ++seat)
        cards(seat == 0 ? &m.hand0 : nullptr);
    for (int t = 0; t < ca::kTeams; ++t) {
        if (t == 0)
            m.team0Melds = buf.pos();
        qint32 melds = 0;
        in >> melds;
        for (qint32 i = 0; i < melds; ++i) {
            if (m.firstMeldRank < 0)
                m.firstMeldRank = buf.pos();
            qint32 rank = 0;
            in >> rank;
            if (m.firstRank < 0)
                m.firstRank = rank;
            cards(nullptr);
        }
        cards(nullptr);   // red threes
        if (t == 0)
            m.team0Score = buf.pos();
        qint32 score = 0;
        bool opened = false;
        in >> score >> score >> opened;
    }
    qint32 req = 0;
    for (int i = 0; i < ca::kTeams; ++i)
        in >> req;
    bool melded = false;
    for (int i = 0; i < ca::kSeats + 1; ++i)
        in >> melded;
    cards(&m.stock);
    cards(nullptr);
    m.phase = buf.pos();
    return m;
}

void putInt(QByteArray& blob, qint64 at, qint32 value)
{
    QByteArray bytes;
    QDataStream(&bytes, QIODevice::WriteOnly) << value;
    blob.replace(at, 4, bytes);
}

bool canastaLoads(const QByteArray& blob)
{
    QDataStream in(blob);
    in.setVersion(QDataStream::Qt_6_0);
    ca::Engine e;
    return e.load(in);
}

QByteArray canastaSaveOf(const ca::Engine& e)
{
    QByteArray blob;
    QDataStream out(&blob, QIODevice::WriteOnly);
    out.setVersion(QDataStream::Qt_6_0);
    e.save(out);
    return blob;
}
} // namespace

void canastaLoadChecksTheCardsNotJustTheCount()
{
    // A fresh deal: no melds yet, and a red three still in the stock.
    QByteArray fresh;
    CanastaMap freshMap;
    bool redThreeInStock = false;
    for (int seed = 1; seed < 100 && !redThreeInStock; ++seed) {
        ca::Engine e;
        e.newGame(std::uint32_t(seed));
        fresh = canastaSaveOf(e);
        freshMap = canastaMapOf(fresh);
        for (const auto& [at, c] : freshMap.stock)
            redThreeInStock = redThreeInStock || ca::isRedThree(c);
    }
    check(canastaLoads(fresh) && redThreeInStock, "canasta load: a fresh deal loads");
    ca::Engine invalid;
    ca::Rules malformed = ca::Rules::classic();
    malformed.minMeldSize = 0;
    invalid.newGame(7);
    invalid.setRules(malformed);
    check(!canastaLoads(canastaSaveOf(invalid)), "canasta load: refuse zero meld size");
    malformed = ca::Rules::classic();
    malformed.decks = 1;
    malformed.handSize = 20;
    invalid.setRules(malformed);
    check(!canastaLoads(canastaSaveOf(invalid)), "canasta load: refuse impossible next deal");
    const qint64 phase = freshMap.phase;
    for (int field : { 1, 4, 5 }) {
        QByteArray corrupt = fresh;
        putInt(corrupt, phase + field * 4, 2147483647);
        check(!canastaLoads(corrupt), "canasta load: refuse overflowing counters or invalid out seat");
    }
    QByteArray stuck = fresh;
    putInt(stuck, phase, int(ca::Engine::Phase::Play));
    putInt(stuck, phase + 12, 0);
    const int countAt = int(freshMap.hand0.front().first) - 4;
    const int rest = int(freshMap.hand0.size()) * 5;
    const QByteArray held = stuck.mid(countAt + 4, rest);
    stuck.remove(countAt + 4, rest);
    putInt(stuck, countAt, 0);
    const int stockAt = int(freshMap.stock.front().first) - rest - 4;
    putInt(stuck, stockAt, int(freshMap.stock.size() + freshMap.hand0.size()));
    stuck.insert(stockAt + 4, held);
    check(!canastaLoads(stuck), "canasta load: refuse Play with an empty hand");

    // One hand card made a copy of another: the count is unchanged.
    {
        QByteArray doubled = fresh;
        const qint64 from = freshMap.hand0[1].first;
        doubled.replace(freshMap.hand0[0].first, 5, fresh.mid(from, 5));
        check(freshMap.hand0[0].second != freshMap.hand0[1].second && !canastaLoads(doubled),
              "canasta load: a card doubled in place of another is refused");
    }
    // A red three swapped into a hand from the stock: same pack, but a hand
    // never holds one.
    {
        QByteArray swapped = fresh;
        for (const auto& [at, c] : freshMap.stock) {
            if (!ca::isRedThree(c))
                continue;
            const qint64 mine = freshMap.hand0[0].first;
            swapped.replace(mine, 5, fresh.mid(at, 5));
            swapped.replace(at, 5, fresh.mid(mine, 5));
            break;
        }
        check(!canastaLoads(swapped), "canasta load: a red three held in a hand is refused");
    }
    // A meld count below zero, on a team with no melds: nothing after it moves.
    {
        QByteArray negative = fresh;
        putInt(negative, freshMap.team0Melds, -1);
        check(!canastaLoads(negative), "canasta load: a negative meld count is refused");
    }
    // A score the next hand would overflow.
    {
        QByteArray huge = fresh;
        putInt(huge, freshMap.team0Score, 2147483000);
        check(!canastaLoads(huge), "canasta load: a team score near the int limit is refused");
    }
    // A rule number the same: a joker worth INT_MAX overflows the first sum.
    {
        ca::Rules wild = ca::Rules::classic();
        wild.jokerValue = 2147483647;
        ca::Engine e { wild };
        e.newGame(7);
        check(!canastaLoads(canastaSaveOf(e)), "canasta load: a joker worth INT_MAX is refused");
    }

    // Played on until a meld is down, then that meld's rank changed.
    ca::Engine played;
    played.newGame(1234);
    std::array<ca::Ai, ca::kSeats> ai { ca::Ai { ca::Level::Hard }, ca::Ai { ca::Level::Hard },
                                        ca::Ai { ca::Level::Hard }, ca::Ai { ca::Level::Hard } };
    for (int turn = 0; turn < 80 && canastaMapOf(canastaSaveOf(played)).firstMeldRank < 0; ++turn) {
        if (played.phase() != ca::Engine::Phase::Draw && played.phase() != ca::Engine::Phase::Play)
            break;
        const int seat = played.currentSeat();
        ai[std::size_t(seat)].draw(played);
        if (played.phase() == ca::Engine::Phase::Play)
            ai[std::size_t(seat)].playAndDiscard(played);
    }
    const QByteArray withMeld = canastaSaveOf(played);
    const CanastaMap meldMap = canastaMapOf(withMeld);
    check(meldMap.firstMeldRank >= 0 && canastaLoads(withMeld),
          "canasta load: a game with a meld down loads");
    QByteArray duplicate = withMeld;
    const int first = int(meldMap.firstMeldRank);
    QDataStream melds(withMeld.mid(first - 4));
    qint32 count = 0;
    melds >> count;
    putInt(duplicate, first - 4, count + 1);
    QByteArray extra = withMeld.mid(first, 8);
    putInt(extra, 4, 0);
    duplicate.insert(first, extra);
    check(!canastaLoads(duplicate), "canasta load: refuse two meld entries for the same rank");
    QByteArray misnamed = withMeld;
    putInt(misnamed, meldMap.firstMeldRank, meldMap.firstRank == kKing ? kQueen : kKing);
    check(!canastaLoads(misnamed), "canasta load: a meld whose rank is not its cards' is refused");
}

// Minesweeper, Reversi and Draughts keep no move log, so there is nothing to
// replay a save against. What stands in for that is each core's restore(),
// which is the same job cardcodec's pack check does for the solitaires: it has
// to refuse a board this game could never have reached. A save round-trip is
// checked through the widgets in the UI test; what is checked here is the
// refusing, because those paths need a board built deliberately wrong and no
// amount of playing produces one.
void savedBoardsAreRechecked()
{
    Minefield field(9, 9, 10);
    field.reveal(4, 4);
    std::vector<Minefield::Square> squares = field.squares();
    check(Minefield(9, 9, 10).restore(squares), "saves: a real minefield is taken back");

    // The numbers are recomputed rather than read, so moving a mine has to move
    // the count next to it as well.
    std::vector<Minefield::Square> renumbered = squares;
    for (Minefield::Square& s : renumbered)
        s.neighbours = 7;
    Minefield relaid(9, 9, 10);
    check(relaid.restore(renumbered) && relaid.at(4, 4).neighbours != 7,
          "saves: a minefield's numbers are worked out again, not believed");

    std::vector<Minefield::Square> extra = squares;
    for (Minefield::Square& s : extra)
        if (!s.mine && !s.revealed) {
            s.mine = true;
            break;
        }
    check(!Minefield(9, 9, 10).restore(extra),
          "saves: a minefield with the wrong number of mines is refused");
    check(!Minefield(9, 9, 10).restore(std::vector<Minefield::Square>(80)),
          "saves: a minefield of the wrong size is refused");

    // A square that is NOT a mine, so the mine count stays right and the only
    // thing wrong with the save is "dug and flagged" (tests-16). Square 0 was
    // a mine about one run in eight, and then the count refused it instead.
    std::vector<Minefield::Square> contradictory = squares;
    std::size_t safe = 0;
    while (safe < contradictory.size() && contradictory[safe].mine)
        ++safe;
    check(safe < contradictory.size(), "saves: the minefield has a square that is not a mine");
    if (safe < contradictory.size()) {
        contradictory[safe].revealed = true;
        contradictory[safe].flagged = true;
    }
    check(!Minefield(9, 9, 10).restore(contradictory),
          "saves: a square both dug and flagged is refused");

    Board reversi;
    check(Board().restore(reversi.cells()), "saves: the opening Reversi board is taken back");

    std::array<Cell, kCells> stripped {};
    check(!Board().restore(stripped),
          "saves: a Reversi board with fewer than the opening four discs is refused");

    std::array<Cell, kCells> impossible = reversi.cells();
    impossible[0] = Cell(9);
    check(!Board().restore(impossible),
          "saves: a Reversi square holding something that is not a disc is refused");

    const DraughtsBoard opening;
    check(DraughtsBoard().restore(opening.cells()),
          "saves: the opening draughts board is taken back");

    std::vector<Piece> onLight = opening.cells();
    onLight[0] = Piece::RedMan; // (0,0) is a light square, where nothing ever stands
    check(!DraughtsBoard().restore(onLight),
          "saves: a draughts piece on a light square is refused");

    std::vector<Piece> wipedOut = opening.cells();
    for (Piece& p : wipedOut)
        if (belongsTo(p, Side::White))
            p = Piece::Empty;
    check(!DraughtsBoard().restore(wipedOut),
          "saves: a draughts board with a side already wiped out is refused");
    pinballFlipperSweep();

    check(!DraughtsBoard().restore(std::vector<Piece>(32, Piece::Empty)),
          "saves: a draughts board of the wrong size is refused");
}

// GHUB-0227. Chess, Reversi and Draughts break ties between equally good
// moves at random. Under a pinned seed that choice must repeat, or two runs at
// one --seed play different games. Each opening has several equal moves, so
// across eight seeds the choice must also vary -- otherwise "repeats" would
// pass on an AI that never had a tie to break.
void boardAisBreakTiesFromTheSeed()
{
    // The seed is passed in, drawn by the view on the main thread as the
    // search starts (GHUB-0308), so the same seed must give the same move.
    const auto followsTheSeed = [](const char* game, const std::function<int(unsigned)>& choose) {
        bool repeats = true;
        std::set<int> seen;
        for (unsigned seed = 1; seed <= 8; ++seed) {
            const int first = choose(seed);
            if (choose(seed) != first)
                repeats = false;
            seen.insert(first);
        }
        std::printf("      %s: %zu different opening moves across 8 seeds\n", game, seen.size());
        check(repeats, (std::string(game) + ": one seed, one tie-break").c_str());
        check(seen.size() > 1, (std::string(game) + ": and the seed still varies it").c_str());
    };

    followsTheSeed("reversi", [](unsigned seed) {
        const std::optional<Move> m = chooseMove(Board {}, Player::Black, Difficulty::Easy, seed);
        return m ? m->row * 8 + m->col : -1;
    });
    followsTheSeed("chess", [](unsigned seed) {
        chess::Move m;
        if (!chess::chooseMove(chess::ChessGame {}.board(), chess::Level::Easy, m, seed))
            return -1;
        return ((m.from.row * 8 + m.from.col) * 8 + m.to.row) * 8 + m.to.col;
    });
    // The draughts opening has one best move at every level, so the tie comes
    // from a board that is the same turned half a circle: two kings a side,
    // each matched by its twin, so a move and its mirror always score alike.
    std::vector<Piece> cells(kBoardCells, Piece::Empty);
    cells[std::size_t(2 * kBoardSize + 1)] = Piece::RedKing;
    cells[std::size_t(5 * kBoardSize + 6)] = Piece::RedKing;
    cells[std::size_t(0 * kBoardSize + 7)] = Piece::WhiteKing;
    cells[std::size_t(7 * kBoardSize + 0)] = Piece::WhiteKing;
    DraughtsBoard mirrored;
    check(mirrored.restore(cells, 0), "draughts: the half-turn position loads");
    followsTheSeed("draughts", [&mirrored](unsigned seed) {
        DraughtsMove m;
        if (!chooseDraughtsMove(mirrored, Side::Red, DraughtsLevel::Easy, m, seed))
            return -1;
        const Square to = m.destination();
        return ((m.from.row * 8 + m.from.col) * 8 + to.row) * 8 + to.col;
    });
}

// ---------------------------------------------------------------------------
// The self-updater's decisions (GHUB-0043). No network: every rule here takes
// what it decides on as an argument.
// ---------------------------------------------------------------------------

std::span<const unsigned char> keyOf(const QByteArray& k)
{
    return { reinterpret_cast<const unsigned char*>(k.constData()),
             static_cast<std::size_t>(k.size()) };
}

// INV-4, the verifier half. RFC 8032 § 7.1's first three vectors, re-derived
// with OpenSSL on 2026-11-04 (the empty message with Python's cryptography,
// since OpenSSL will not sign zero bytes). The long message is the second
// key's, signed by OpenSSL, and is what crosses SHA-512's block edges.
void updateSignaturesAreChecked()
{
    struct Vector {
        const char* key;
        const char* message;
        const char* signature;
    };
    const Vector vectors[] = {
        { "d75a980182b10ab7d54bfed3c964073a0ee172f3daa62325af021a68f707511a", "",
          "e5564300c360ac729086e2cc806e828a84877f1eb8e5d974d873e06522490155"
          "5fb8821590a33bacc61e39701cf9b46bd25bf5f0595bbe24655141438e7a100b" },
        { "3d4017c3e843895a92b70aa74d1b7ebc9c982ccf2ec4968cc0cd55f12af4660c", "72",
          "92a009a9f0d4cab8720e820b5f642540a2b27b5416503f8fb3762223ebdb69da"
          "085ac1e43e15996e458f3613d0f11d8c387b2eaeb4302aeeb00d291612bb0c00" },
        { "fc51cd8e6218a1a38da47ed00230f0580816ed13ba3303ac5deb911548908025", "af82",
          "6291d657deec24024827e69c3abe01a30ce548a284743a445e3680d7db5ac3ac"
          "18ff9b538d16f290ae67f760984dc6594a7c15e9716ed28dc027beceea1ec40a" },
    };
    bool allVerify = true;
    bool tamperedMessageFails = true;
    bool tamperedSignatureFails = true;
    for (const Vector& v : vectors) {
        const QByteArray key = QByteArray::fromHex(v.key);
        const QByteArray message = QByteArray::fromHex(v.message);
        const QByteArray sig = QByteArray::fromHex(v.signature);
        allVerify = allVerify && update::signatureMatches(message, sig, keyOf(key));
        if (!message.isEmpty()) {
            QByteArray m = message;
            m[0] = char(m[0] ^ 0x01);
            tamperedMessageFails = tamperedMessageFails
                && !update::signatureMatches(m, sig, keyOf(key));
        }
        QByteArray s = sig;
        s[10] = char(s[10] ^ 0x01);
        tamperedSignatureFails = tamperedSignatureFails
            && !update::signatureMatches(message, s, keyOf(key));
    }
    check(allVerify, "update: RFC 8032's test signatures verify");
    check(tamperedMessageFails, "update: one changed byte of the file fails");
    check(tamperedSignatureFails, "update: one changed byte of the signature fails");

    const QByteArray key2 = QByteArray::fromHex(vectors[1].key);
    QByteArray longMessage;
    for (int i = 0; i < 1000; ++i)
        longMessage.append(char((i * 7 + 3) % 256));
    const QByteArray longSig = QByteArray::fromHex(
        "886a68bd48048abb1e43cb1c509cb12f6d4babff5da6476466b8507cd6fc1023"
        "602b08ab523ed9f81a59c9844df1f92d36d9db311be04dc634a9a4c2b56fe308");
    check(update::signatureMatches(longMessage, longSig, keyOf(key2)),
          "update: a message longer than a hash block verifies");

    // Fed in uneven pieces, as a download arrives: the result must not
    // depend on where the pieces break.
    bool piecesAgree = true;
    for (const int step : { 1, 7, 127, 128, 129, 300 }) {
        update::Ed25519Check c(keyOf(key2), keyOf(longSig));
        for (qsizetype at = 0; at < longMessage.size(); at += step) {
            const qsizetype n = std::min<qsizetype>(step, longMessage.size() - at);
            c.addData(reinterpret_cast<const unsigned char*>(longMessage.constData() + at),
                      static_cast<std::size_t>(n));
        }
        piecesAgree = piecesAgree && c.verified();
    }
    check(piecesAgree, "update: the check is the same however the file arrives");

    QBuffer device(&longMessage);
    check(device.open(QIODevice::ReadOnly), "update: (setup) the buffer opens");
    check(update::signatureMatches(device, longSig, keyOf(key2)),
          "update: a file is checked from its device");

    // S + L is the same signature spelled differently. TweetNaCl accepts it;
    // RFC 8032 § 5.1.7 does not, and neither does this.
    const unsigned char order[32] = { 0xed, 0xd3, 0xf5, 0x5c, 0x1a, 0x63, 0x12, 0x58,
                                      0xd6, 0x9c, 0xf7, 0xa2, 0xde, 0xf9, 0xde, 0x14,
                                      0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0x10 };
    QByteArray malleable = QByteArray::fromHex(vectors[1].signature);
    unsigned carry = 0;
    for (int i = 0; i < 32; ++i) {
        const unsigned sum = static_cast<unsigned char>(malleable[32 + i]) + order[i] + carry;
        malleable[32 + i] = char(sum & 0xff);
        carry = sum >> 8;
    }
    check(!update::signatureMatches(QByteArray::fromHex("72"), malleable, keyOf(key2)),
          "update: a second spelling of a valid signature is refused");

    check(!update::signatureMatches(QByteArray::fromHex("72"), longSig.left(63), keyOf(key2)),
          "update: a short signature is refused");
    check(!update::signatureMatches(QByteArray::fromHex("72"),
                                    QByteArray::fromHex(vectors[1].signature), {}),
          "update: an empty key verifies nothing");
}

// INV-4's binding half (GHUB-0268). Signed with RFC 8032 § 7.1's second
// key, whose secret is published, over the asset name, a newline, then the
// bytes. Before the binding, the zip's own signature passed under any name.
void updateSignaturesNameTheirFile()
{
    const QByteArray key = QByteArray::fromHex(
        "3d4017c3e843895a92b70aa74d1b7ebc9c982ccf2ec4968cc0cd55f12af4660c");
    const auto matches = [&](QByteArray bytes, const char* name, const char* sigHex) {
        QBuffer device(&bytes);
        device.open(QIODevice::ReadOnly);
        return update::releaseSignatureMatches(device, QString::fromLatin1(name),
                                               QByteArray::fromHex(sigHex), keyOf(key));
    };
    const QByteArray zip = QByteArray::fromHex("504b03042061207369676e65642057696e646f7773207a6970");
    const QByteArray image = QByteArray::fromHex("7f454c46020101004149020000000000002061207369676e656420417070496d616765");
    const char* zipName = "GamesHub-9.9.9-windows-x64.zip";
    const char* imageName = "GamesHub-9.9.9-x86_64.AppImage";

    check(matches(zip, zipName, "edf7af60c6ff2c33b562d1bf1fe738df16d0bdfbf5089f880d549a9c43fc910f9b57e2f0ca8808803762d57cc569d6101665453a068c54e40e49f740cd7fb20c"),
          "update: a file signed under its own name verifies");
    check(matches(image, imageName, "2c2a469250b25e5a8989aac9b023cd7107732df5ee97d70a38947ec7f594209b9c7af85e3b04482f6de8cae6e48246eaa1a4ac8a8143963152609a3ed686ce0b"),
          "update: so does the AppImage under its own name");
    check(!matches(zip, imageName, "edf7af60c6ff2c33b562d1bf1fe738df16d0bdfbf5089f880d549a9c43fc910f9b57e2f0ca8808803762d57cc569d6101665453a068c54e40e49f740cd7fb20c"),
          "update: the signed zip does not pass as the AppImage");
    check(!matches(image, imageName, "548e70852ed661016f78605ce50302951ea860269ac916140864eaa68d5f1e24db41c892fe31fd4fe8161461b82eb61b4686ef08e026be98548d2ab8c7460501"),
          "update: an older signed release does not pass as the newest");
    check(!matches(zip, imageName, "53d483b135dfc293634e0ad31396b5d492895e8214a36b1d2d7d6fa505704cd720c332ef8b78d5f76e190a0c81b6eb162bada396b5943fd6111c3f4759d4ed0b"),
          "update: a signature over the bytes alone is not enough");

    const auto isImage = [](QByteArray bytes) {
        QBuffer device(&bytes);
        device.open(QIODevice::ReadOnly);
        const bool yes = update::looksLikeAppImage(device);
        return yes && device.pos() == 0;
    };
    QByteArray plainElf = image;
    plainElf[8] = 'X';
    check(isImage(image), "update: a type-2 AppImage is recognised, device left at its start");
    check(!isImage(zip), "update: a zip is not an AppImage");
    check(!isImage(plainElf), "update: nor is an ELF without the AppImage mark");
    check(!isImage(image.left(10)), "update: nor is a file shorter than the mark");
}

// INV-3's version half: a tag is "v" and three numbers, and they compare as
// numbers.
void updateVersionsAreStrict()
{
    const auto v = update::parseTag(QStringLiteral("v1.4.0"));
    const auto v10 = update::parseTag(QStringLiteral("v1.10.0"));
    const auto v9 = update::parseTag(QStringLiteral("v1.9.0"));
    check(v && v->major == 1 && v->minor == 4 && v->patch == 0, "update: v1.4.0 is a version");
    bool refused = true;
    for (const char* tag : { "v1.4", "v1.4.0-rc.1", "latest", "1.4.0", "v01.4.0", "v1.4.0.1",
                             "v-1.4.0", "v1.4.0 ", "" })
        refused = refused && !update::parseTag(QString::fromLatin1(tag));
    check(refused, "update: anything else is not a version, never a guess");
    check(v10 && v9 && *v10 > *v9,
          "update: 1.10.0 is newer than 1.9.0");
}

// One release in the shape the GitHub API returns.
QString releaseJson(const QString& tag, const QStringList& assets, bool draft = false,
                    bool prerelease = false)
{
    QStringList list;
    for (const QString& a : assets)
        list << QStringLiteral(R"({"name":"%1","browser_download_url":"https://github.com/milnet01/games-hub/releases/download/%2/%1"})")
                    .arg(a, tag);
    return QStringLiteral(R"({"tag_name":"%1","name":"%2","body":"Notes for %2.","draft":%3,"prerelease":%4,"html_url":"https://github.com/milnet01/games-hub/releases/tag/%1","assets":[%5]})")
        .arg(tag, tag.mid(1), draft ? QStringLiteral("true") : QStringLiteral("false"),
             prerelease ? QStringLiteral("true") : QStringLiteral("false"),
             list.join(QLatin1Char(',')));
}

QStringList signedAssets(const QString& version)
{
    const QString img = QStringLiteral("GamesHub-%1-x86_64.AppImage").arg(version);
    const QString zip = QStringLiteral("GamesHub-%1-windows-x64.zip").arg(version);
    return { img, img + QStringLiteral(".sig"), zip, zip + QStringLiteral(".sig") };
}

std::optional<update::Offer> offerFrom(const QStringList& releases, const char* running,
                                       const QString& skipped = {}, bool automatic = true,
                                       update::Install install = update::Install::AppImage)
{
    const auto parsed = update::parseReleases(
        (QLatin1Char('[') + releases.join(QLatin1Char(',')) + QLatin1Char(']')).toUtf8());
    const auto version = update::parseVersion(QString::fromLatin1(running));
    // A fixture version that does not parse is a broken test, not an offer.
    check(version.has_value(), "update: the fixture's running version parses");
    if (!parsed || !version)
        return std::nullopt;
    return update::chooseOffer(*parsed, *version, install, skipped, automatic);
}

// INV-3: only a strictly newer, well-formed, signed release is offered.
void updateOffersOnlyANewerSignedRelease()
{
    const QString v140 = releaseJson(QStringLiteral("v1.4.0"), signedAssets(QStringLiteral("1.4.0")));
    const auto newer = offerFrom({ v140 }, "1.3.0");
    check(newer && newer->newest.version.toString() == QLatin1String("1.4.0")
              && newer->file.name == QLatin1String("GamesHub-1.4.0-x86_64.AppImage")
              && newer->signature.name == QLatin1String("GamesHub-1.4.0-x86_64.AppImage.sig"),
          "update: a newer signed release is offered, with its file and signature");
    check(!offerFrom({ v140 }, "1.4.0"), "update: the version already running is not offered");
    // SECURITY.md: downloads come from github.com and nowhere else.
    const QString download = QStringLiteral("https://github.com/milnet01/games-hub/releases/download");
    for (const char* elsewhere : { "https://example.org/x", "https://github.com.example.org/x",
                                   "https://user@github.com/x", "https://github.com:8443/x",
                                   "http://github.com/x" }) {
        const QString moved = QString(v140).replace(download, QString::fromLatin1(elsewhere));
        check(!offerFrom({ moved }, "1.3.0"),
              (std::string("update: a release whose files are at ") + elsewhere + " is not offered").c_str());
    }
    check(!offerFrom({ v140 }, "1.5.0"), "update: an older one is not offered");

    bool malformedIgnored = true;
    for (const char* tag : { "v1.4", "v1.4.0-rc.1", "latest" })
        malformedIgnored = malformedIgnored
            && !offerFrom({ releaseJson(QString::fromLatin1(tag), signedAssets(QStringLiteral("1.4.0"))) },
                          "1.3.0");
    check(malformedIgnored, "update: v1.4, v1.4.0-rc.1 and latest are not offered");
    check(!offerFrom({ releaseJson(QStringLiteral("v1.4.0"), signedAssets(QStringLiteral("1.4.0")), true) },
                     "1.3.0"),
          "update: a draft is not offered");
    check(!offerFrom({ releaseJson(QStringLiteral("v1.4.0"), signedAssets(QStringLiteral("1.4.0")), false, true) },
                     "1.3.0"),
          "update: a pre-release is not offered");
    check(!offerFrom({ releaseJson(QStringLiteral("v1.4.0"),
                                   { QStringLiteral("GamesHub-1.4.0-x86_64.AppImage") }) },
                     "1.3.0"),
          "update: a release with no .sig is not offered");
    check(!offerFrom({ releaseJson(QStringLiteral("v1.4.0"),
                                   { QStringLiteral("GamesHub-1.4.0-x86_64.AppImage.sig") }) },
                     "1.3.0"),
          "update: nor one with a .sig and no file");

    check(!offerFrom({ v140 }, "1.3.0", QStringLiteral("1.4.0"), true),
          "update: a skipped version is not offered automatically");
    check(offerFrom({ v140 }, "1.3.0", QStringLiteral("1.4.0"), false).has_value(),
          "update: but Help -> Check for updates still offers it");

    const auto zip = offerFrom({ v140 }, "1.3.0", {}, true, update::Install::Zip);
    check(zip && zip->file.name == QLatin1String("GamesHub-1.4.0-windows-x64.zip"),
          "update: the Windows download is offered the zip");

    const auto tens = offerFrom({ releaseJson(QStringLiteral("v1.10.0"), signedAssets(QStringLiteral("1.10.0"))) },
                                "1.9.0");
    check(tens.has_value(), "update: 1.10.0 is offered over 1.9.0, compared as numbers");

    // The newest is offered and every missed release's notes come with it,
    // newest first -- in whatever order the API listed them.
    const auto several = offerFrom(
        { releaseJson(QStringLiteral("v1.3.1"), {}), v140,
          releaseJson(QStringLiteral("v1.5.0"), signedAssets(QStringLiteral("1.5.0"))),
          releaseJson(QStringLiteral("v1.2.0"), {}) },
        "1.3.0");
    const QString notes = several ? update::notesMarkdown(several->missed) : QString();
    check(several && several->newest.version.toString() == QLatin1String("1.5.0")
              && several->missed.size() == 3,
          "update: the newest is offered, with every release since this one");
    check(notes.indexOf(QLatin1String("1.5.0")) < notes.indexOf(QLatin1String("1.4.0"))
              && notes.indexOf(QLatin1String("1.4.0")) < notes.indexOf(QLatin1String("1.3.1"))
              && notes.contains(QLatin1String("Notes for 1.3.1."))
              && !notes.contains(QLatin1String("1.2.0")),
          "update: their notes run newest first, and stop at this version");

    check(!update::parseReleases("{\"message\":\"rate limited\"}").has_value()
              && !update::parseReleases("not json").has_value(),
          "update: a reply that is not a list of releases is a failure, not \"none\"");
    check(!offerFrom({ v140 }, "1.3.0", {}, true, update::Install::Inert),
          "update: an inert install is offered nothing");
}

// INV-2: § 4.4's table, row by row after the first (which is CI's nm check).
void updateOnlyRealDownloadsUpdate()
{
    const QByteArray realKey(32, '\x01');
    const auto key = keyOf(realKey);
    using update::Install;
    using update::Platform;

    QTemporaryDir dir;
    const QString image = dir.path() + QStringLiteral("/GamesHub.AppImage");
    {
        QFile f(image);
        check(f.open(QIODevice::WriteOnly) && f.write("image") == 5,
              "update: (setup) a stand-in AppImage is written");
    }
    const QString mount = dir.path() + QStringLiteral("/.mount_Games");
    const QString inside = mount + QStringLiteral("/usr/bin/gameshub");

    check(update::detectInstall(Platform::Linux, image, mount, inside, {}) == Install::Inert
              && update::detectInstall(Platform::Windows, {}, {}, QStringLiteral("C:/g/gameshub.exe"), {})
                  == Install::Inert,
          "update: with no key compiled in, nothing updates (Linux or Windows)");
    check(update::detectInstall(Platform::Linux, image, mount, inside, key) == Install::AppImage,
          "update: a running AppImage installs its own updates");
    check(update::detectInstall(Platform::Linux, {}, {}, QStringLiteral("/usr/bin/gameshub"), key)
              == Install::Inert,
          "update: an installed copy with no AppImage around it is inert");
    check(update::detectInstall(Platform::Linux, dir.path() + QStringLiteral("/gone.AppImage"),
                                mount, inside, key)
              == Install::Inert,
          "update: $APPIMAGE naming no file is inert");
    check(update::detectInstall(Platform::Linux, image, mount,
                                QStringLiteral("/home/me/Games_Hub/build/gameshub"), key)
              == Install::Inert,
          "update: a build directory with $APPIMAGE left set is inert");
    check(update::detectInstall(Platform::Linux, image, mount,
                                mount + QStringLiteral("_other/usr/bin/gameshub"), key)
              == Install::Inert,
          "update: a path that only starts like $APPDIR is not inside it");
    check(update::detectInstall(Platform::Linux, image, {}, inside, key) == Install::Inert,
          "update: $APPIMAGE without $APPDIR is inert");
    check(update::detectInstall(Platform::Windows, {}, {}, QStringLiteral("C:/g/gameshub.exe"), key)
              == Install::Zip,
          "update: the Windows download offers its download page");
    check(update::detectInstall(Platform::Other, image, mount, inside, key) == Install::Inert,
          "update: any other platform is inert");
    check(update::detectInstall(Platform::Linux, image, mount, inside, keyOf(QByteArray(31, '\x01')))
              == Install::Inert,
          "update: a key that is not 32 bytes is no key");
}

// INV-7: at most once a day, measured from the last ATTEMPT.
void updateChecksAtMostDaily()
{
    const QDateTime now(QDate(2026, 11, 4), QTime(12, 0), QTimeZone::UTC);
    check(update::dailyCheckDue({}, now), "update: with no previous attempt a check is due");
    check(!update::dailyCheckDue(update::stampFor(now.addSecs(-23 * 3600)), now),
          "update: 23 hours after an attempt it is not");
    check(update::dailyCheckDue(update::stampFor(now.addSecs(-24 * 3600)), now),
          "update: 24 hours after, it is");
    check(update::dailyCheckDue(update::stampFor(now.addDays(3)), now),
          "update: a stamp in the future (a clock set back) does not stop checks for good");
    check(update::dailyCheckDue(QStringLiteral("yesterday-ish"), now),
          "update: an unreadable stamp counts as no attempt");
    check(update::stampFor(now) == QLatin1String("2026-11-04T12:00:00Z"),
          "update: the stamp is ISO-8601 UTC");
}

void updateOpensOnlyGitHubPages()
{
    check(update::isGitHubPage(QUrl(QStringLiteral("https://github.com/milnet01/games-hub/releases/tag/v1.4.0"))),
          "update: the release page on github.com may be opened");
    bool refused = true;
    for (const char* u : { "http://github.com/milnet01/games-hub", "https://github.com.example.org/x",
                           "https://user@github.com/x", "https://github.com:8443/x",
                           "javascript:alert(1)", "" })
        refused = refused && !update::isGitHubPage(QUrl(QString::fromLatin1(u)));
    check(refused, "update: nothing else is");
}

} // namespace

namespace {

// ---------------------------------------------------------------------------
// Hold the Line (GHUB-0237)
// ---------------------------------------------------------------------------

int holdLineShelterTotal(const HoldLineField& field)
{
    int total = 0;
    for (const HoldLineField::Shelter& s : field.shelters())
        for (const auto& row : s.blocks)
            for (int b : row)
                total += b;
    return total;
}

// Plays until the shot in the air has landed somewhere, or a second passes.
void holdLineLandTheShot(HoldLineField& field)
{
    for (int i = 0; i < 120 && field.shotInFlight(); ++i)
        field.advance(1.0 / 120.0);
}

// GHUB-0320 (runners-holdline-09): your own shot never steps over a shelter
// one block thick, wherever the row sits against the shot's steps.
void holdLineShotCannotSkipAThinShelter()
{
    section("Hold the Line: a thin shelter");
    int skipped = 0;
    int tried = 0;
    for (double dy = 0.0; dy < HoldLineField::kShotSpeed / 120.0; dy += 0.05) {
        HoldLineField field;
        const double centre = field.shelters()[0].topLeft.x() + HoldLineField::kShelterColumns * HoldLineField::kBlock / 2.0;
        field.layThinShelterForTest(0, HoldLineField::kShelterTop + dy);
        field.setCannonXForTest(centre);
        field.fire();
        bool hit = false;
        for (int i = 0; i < 240 && field.shotInFlight(); ++i) {
            field.advance(1.0 / 120.0);
            for (const HoldLineField::Event& e : field.takeEvents())
                hit = hit || (e.kind == HoldLineField::EventKind::ShelterHit && e.at.y() > 300.0);
        }
        ++tried;
        if (!hit)
            ++skipped;
    }
    check(tried > 50 && skipped == 0,
          "hold the line: a shot never passes through a shelter one block thick");
}

// GHUB-0323 (runners-holdline-49): a bomb that misses bursts at the ground
// the view draws, not below it.
void holdLineBombBurstsAtTheGround()
{
    section("Hold the Line: a missed bomb");
    HoldLineField field;
    field.setCannonXForTest(440.0);
    field.fire();   // starts the game
    field.layBombForTest(QPointF(5.0, 480.0), 250.0);
    double burstY = -1.0;
    for (int i = 0; i < 240 && burstY < 0.0; ++i) {
        field.advance(1.0 / 120.0);
        for (const HoldLineField::Event& e : field.takeEvents())
            if (e.kind == HoldLineField::EventKind::BombBurst)
                burstY = e.at.y();
    }
    check(burstY > 0.0 && burstY <= HoldLineField::kGroundY,
          "hold the line: a bomb that misses bursts at the ground line, not under it");
}

// GHUB-0323 (runners-holdline-11): advance() steps in whole fixed slices and
// carries the remainder, so a run does not depend on the frame rate.
void coresStepInWholeSlices()
{
    section("Fixed steps");
    const auto runnerAfter = [](bool lumpy) {
        RunnerCourse c;
        c.start();
        c.jump();
        if (lumpy)
            for (int i = 0; i < 100; ++i)
                c.advance(0.007);
        else
            c.advance(0.7);
        return std::pair { c.distance(), c.feetY() };
    };
    const auto laneAfter = [](bool lumpy) {
        LaneCourse c;
        c.start();
        c.jump();
        if (lumpy)
            for (int i = 0; i < 100; ++i)
                c.advance(0.007);
        else
            c.advance(0.7);
        return std::pair { c.distance(), c.height() };
    };
    const auto holdAfter = [](bool lumpy) {
        HoldLineField f;
        f.setMove(1);
        if (lumpy)
            for (int i = 0; i < 400; ++i)
                f.advance(0.007);
        else
            f.advance(2.8);
        return std::pair { f.cannonX(), double(f.marchCount()) };
    };
    const auto same = [](const std::pair<double, double>& a, const std::pair<double, double>& b) {
        return std::abs(a.first - b.first) < 1e-9 && std::abs(a.second - b.second) < 1e-9;
    };
    check(same(runnerAfter(true), runnerAfter(false)),
          "runner: a run in 0.007 s frames equals the same time in one call");
    check(same(laneAfter(true), laneAfter(false)),
          "lane runner: a run in 0.007 s frames equals the same time in one call");
    check(same(holdAfter(true), holdAfter(false)),
          "hold the line: a game in 0.007 s frames equals the same time in one call");
}

void holdLineStartsReady()
{
    section("Hold the Line");

    HoldLineField field;
    check(field.attackersLeft() == HoldLineField::kRows * HoldLineField::kColumns,
          "hold the line: a game opens with a full wave");
    check(field.lives() == HoldLineField::kLives && field.score() == 0 && field.wave() == 1,
          "hold the line: three cannons, no score, wave one");
    bool everyShelterStands = true;
    for (const HoldLineField::Shelter& s : field.shelters())
        for (int b : s.blocks[HoldLineField::kShelterRows - 1])
            everyShelterStands = everyShelterStands && b == HoldLineField::kBlockStrength;
    check(everyShelterStands, "hold the line: every shelter stands solid on the ground");

    const QPointF first = field.attackers().front().centre;
    field.advance(5.0);
    check(field.phase() == HoldLineField::Phase::Ready && field.attackers().front().centre == first
              && field.bombs().empty(),
          "hold the line: nothing moves until the player does");
}

void holdLineMarches()
{
    HoldLineField field;
    field.setMove(1);
    field.setMove(0);
    check(field.phase() == HoldLineField::Phase::Playing, "hold the line: moving starts the game");

    const QPointF before = field.attackers().front().centre;
    field.advance(field.marchInterval() + 0.01);
    const QPointF after = field.attackers().front().centre;
    check(after.x() - before.x() == HoldLineField::kMarchStep && after.y() == before.y(),
          "hold the line: the wave steps sideways together");

    // Keep marching until it reaches the edge and drops.
    bool dropped = false;
    for (int i = 0; i < 6000 && !dropped && !field.over(); ++i) {
        const QPointF was = field.attackers().front().centre;
        field.advance(0.01);
        const QPointF now = field.attackers().front().centre;
        if (now.y() > was.y()) {
            dropped = now.y() - was.y() == HoldLineField::kDropStep && now.x() == was.x();
            // Wait for the next step itself, not for one march interval: a
            // bomb that hits the cannon here holds the wave still through
            // the respawn pause, and a fixed wait then sees no step at all.
            for (int j = 0; j < 6000 && !field.over()
                            && field.attackers().front().centre == now; ++j)
                field.advance(0.01);
            dropped = dropped && field.attackers().front().centre.x() < now.x()
                      && field.attackers().front().centre.y() == now.y();
            break;
        }
    }
    check(dropped, "hold the line: at the edge it drops a step and turns back");
}

void holdLineShotsScoreAndWear()
{
    HoldLineField field;
    // The cannon starts under the middle column, between two shelters.
    check(field.fire(), "hold the line: the cannon fires");
    check(!field.fire(), "hold the line: only one shot of yours is in the air at a time");
    holdLineLandTheShot(field);
    check(field.score() == HoldLineField::kRowPoints[HoldLineField::kRows - 1]
              && field.attackersLeft() == HoldLineField::kRows * HoldLineField::kColumns - 1,
          "hold the line: a shot fells the lowest attacker over it, for its row's points");
    bool sawHit = false;
    for (const HoldLineField::Event& e : field.takeEvents())
        sawHit = sawHit || (e.kind == HoldLineField::EventKind::AttackerHit
                            && e.row == HoldLineField::kRows - 1);
    check(sawHit, "hold the line: and says so, naming the row");

    // Under the first shelter, a shot wears it and scores nothing.
    const double toShelter = field.cannonX() - field.shelters()[0].topLeft.x()
                             - HoldLineField::kShelterColumns * HoldLineField::kBlock / 2.0;
    field.setMove(-1);
    field.advance(toShelter / HoldLineField::kCannonSpeed);
    field.setMove(0);
    const int score = field.score();
    const int standing = holdLineShelterTotal(field);
    check(field.fire(), "hold the line: fires again once the first shot is spent");
    holdLineLandTheShot(field);
    check(holdLineShelterTotal(field) < standing && field.score() == score,
          "hold the line: a shot into a shelter wears it away and scores nothing");
}

// GHUB-0433: quick kills in a row make a chain, and each scores its row's
// points times the chain's links; a pause longer than kChainSeconds ends it.
void holdLineChainRewardsQuickKills()
{
    HoldLineField field;
    const int bottom = HoldLineField::kRowPoints[HoldLineField::kRows - 1];
    const int above = HoldLineField::kRowPoints[HoldLineField::kRows - 2];
    field.fire();
    holdLineLandTheShot(field);
    check(field.score() == bottom && field.chain() == 1, "hold the line: a first kill starts a chain of one");
    field.fire();
    holdLineLandTheShot(field);
    int chained = 0;
    for (const HoldLineField::Event& e : field.takeEvents())
        if (e.kind == HoldLineField::EventKind::AttackerHit)
            chained = e.chain;
    check(field.score() == bottom + 2 * above && chained == 2,
          "hold the line: a second kill soon after scores its points twice, as link two");
    field.advance(HoldLineField::kChainSeconds + 0.1);
    check(field.chain() == 0, "hold the line: the chain ends when no kill comes in time");
}

// GHUB-0433: the bonus ship comes by itself, crosses above the wave, drops
// nothing, and a shot that meets it scores its points.
void holdLineBonusShipCrosses()
{
    HoldLineField field;
    field.setMove(1);
    field.setMove(0);
    bool arrived = false;
    for (int i = 0; i < 120 * int(HoldLineField::kBonusShipEvery + 2) && !arrived && !field.over(); ++i) {
        field.clearBombsForTest(); // the cannon stands unhurt, so every second is play
        field.advance(1.0 / 120.0);
        arrived = field.bonusShip().live;
    }
    check(arrived, "hold the line: the bonus ship comes by after a spell of play");

    HoldLineField shot;
    shot.setCannonXForTest(HoldLineField::kCannonMinX + 10.0); // clear of the wave and the shelters
    // Far enough back that it is overhead when the shot reaches its height.
    shot.sendBonusShipForTest(shot.cannonX() - 50.0, 1);
    shot.holdBombsForTest(); // no attacker's bomb meets the shot on its way up (GHUB-0452)
    shot.fire();
    const int before = shot.score();
    bool hit = false;
    for (int i = 0; i < 240 && !hit; ++i) {
        shot.advance(1.0 / 120.0);
        for (const HoldLineField::Event& e : shot.takeEvents())
            hit = hit || (e.kind == HoldLineField::EventKind::BonusShipHit && e.points > 0);
    }
    check(hit && shot.score() - before == shot.bonusShipPoints() && !shot.bonusShip().live,
          "hold the line: a shot that meets the bonus ship scores its points and downs it");

    HoldLineField flown;
    flown.setMove(1);
    flown.setMove(0);
    flown.sendBonusShipForTest(-HoldLineField::kBonusShipHalfWidth, 1);
    bool left = false;
    for (int i = 0; i < 120 * 10 && !left; ++i) {
        flown.advance(1.0 / 120.0);
        for (const HoldLineField::Event& e : flown.takeEvents())
            left = left || e.kind == HoldLineField::EventKind::BonusShipLeft;
    }
    check(left && !flown.bonusShip().live, "hold the line: a bonus ship left alone flies off the far side");
}

// GHUB-0434 helpers: the events of one shot fired from `x`, flown until it
// lands, with no bomb in the air or dropped later to end it early (GHUB-0452).
std::vector<HoldLineField::Event> holdLineShootFrom(HoldLineField& field, double x)
{
    field.clearBombsForTest();
    field.holdBombsForTest();
    field.setCannonXForTest(x);
    field.fire();
    std::vector<HoldLineField::Event> seen;
    for (int i = 0; i < 240 && field.shotInFlight(); ++i) {
        field.advance(1.0 / 120.0);
        for (const HoldLineField::Event& e : field.takeEvents())
            seen.push_back(e);
    }
    return seen;
}

bool holdLineSaw(const std::vector<HoldLineField::Event>& events, HoldLineField::EventKind kind)
{
    return std::any_of(events.begin(), events.end(), [kind](const HoldLineField::Event& e) { return e.kind == kind; });
}

// GHUB-0434: waves one to four each start in their own formation, and every
// fifth brings the big attacker over an escort.
void holdLineWavesHaveTheirOwnFormations()
{
    std::vector<std::vector<bool>> shapes;
    bool plain = true;
    for (int wave = 1; wave < HoldLineField::kBossEvery; ++wave) {
        HoldLineField field;
        field.startWaveForTest(wave);
        std::vector<bool> shape;
        for (const HoldLineField::Attacker& a : field.attackers())
            shape.push_back(a.alive);
        shapes.push_back(shape);
        plain = plain && field.attackersLeft() > 0 && !field.boss().live;
    }
    bool distinct = true;
    for (size_t i = 0; i < shapes.size(); ++i)
        for (size_t j = i + 1; j < shapes.size(); ++j)
            distinct = distinct && shapes[i] != shapes[j];
    check(plain && distinct, "hold the line: waves one to four each start in their own formation");
    HoldLineField boss;
    boss.startWaveForTest(HoldLineField::kBossEvery);
    check(boss.boss().live && boss.boss().health > 0 && boss.attackersLeft() > 0,
          "hold the line: every fifth wave brings the big attacker, with an escort");
    check(HoldLineField::formationOf(1) == HoldLineField::formationOf(1 + HoldLineField::kBossEvery),
          "hold the line: after the big attacker the formations come round again");
}

void holdLineLoneBossMovesQuietly()
{
    HoldLineField field;
    field.startWaveForTest(HoldLineField::kBossEvery);
    const double interval = field.marchInterval();
    field.clearAttackersForTest();
    for (int i = 0; i < 60; ++i)
        field.advance(1.0 / 60.0);
    check(field.marchInterval() == interval && field.marchCount() == 1
              && !holdLineSaw(field.takeEvents(), HoldLineField::EventKind::Marched),
          "hold the line: the lone boss moves calmly without march sounds");
}

// GHUB-0434: only the big attacker's weak side takes a hit, and it swaps
// sides; felling it clears the wave and drops a pick-up.
void holdLineBossHasAWeakSide()
{
    HoldLineField field;
    field.startWaveForTest(HoldLineField::kBossEvery);
    field.clearAttackersForTest();
    for (int s = 0; s < HoldLineField::kShelters; ++s)
        field.layThinShelterForTest(s, HoldLineField::kGroundY + 10.0);
    field.placeBossForTest(240.0);
    const int weak = field.boss().weakSide;
    const int health = field.boss().health;
    std::vector<HoldLineField::Event> seen = holdLineShootFrom(field, 240.0 - 20.0 * weak);
    check(holdLineSaw(seen, HoldLineField::EventKind::BossDeflected) && field.boss().health == health,
          "hold the line: a shot on the big attacker's armoured side is turned aside");
    seen = holdLineShootFrom(field, 240.0 + 20.0 * weak);
    check(holdLineSaw(seen, HoldLineField::EventKind::BossHit) && field.boss().health == health - 1,
          "hold the line: its weak side takes the hit");
    for (int i = 1; i < HoldLineField::kBossHitsPerSide; ++i)
        holdLineShootFrom(field, 240.0 + 20.0 * weak);
    check(field.boss().weakSide == -weak, "hold the line: after its hits the weak side swaps");
    bool down = false;
    for (int i = 0; i < 100 && field.boss().live; ++i)
        down = holdLineSaw(holdLineShootFrom(field, 240.0 + 20.0 * field.boss().weakSide),
                           HoldLineField::EventKind::BossDown);
    check(down && field.phase() == HoldLineField::Phase::WaveCleared && !field.pickups().empty(),
          "hold the line: felling the big attacker clears its wave and drops a pick-up");
}

// GHUB-0434: the big attacker's wave keeps every bomb pattern survivable: it
// never has more bombs in the air than any other wave may.
void holdLineBossWaveKeepsTheBombCap()
{
    HoldLineField field;
    field.startWaveForTest(HoldLineField::kBossEvery);
    int most = 0;
    for (int i = 0; i < 60 * 40 && !field.over(); ++i) {
        field.advance(1.0 / 60.0);
        most = std::max(most, int(field.bombs().size()));
    }
    check(most > 0 && most <= HoldLineField::kMaxBombs,
          "hold the line: the big attacker's wave drops no more bombs at once than any other");
}

// GHUB-0434: every kDropEvery-th attacker felled drops a pick-up; a caught
// shield stops one bomb, a wider shot reaches further, slower bombs fall
// slower, and each runs out after its time.
void holdLinePickupsHelp()
{
    const SeedPin pin(1); // before the field, which takes its seed when it is built
    HoldLineField field;
    for (int s = 0; s < HoldLineField::kShelters; ++s)
        field.layThinShelterForTest(s, HoldLineField::kGroundY + 10.0);
    int dropped = 0;
    int felled = 0;
    for (int shot = 0; shot < 100 && felled < HoldLineField::kDropEvery; ++shot) {
        const HoldLineField::Attacker* aim = nullptr;
        for (const HoldLineField::Attacker& a : field.attackers())
            if (a.alive && (aim == nullptr || a.centre.y() > aim->centre.y() + 1.0
                            || (std::abs(a.centre.y() - aim->centre.y()) <= 1.0
                                && std::abs(a.centre.x() - 240.0) < std::abs(aim->centre.x() - 240.0))))
                aim = &a;
        for (const HoldLineField::Event& e : holdLineShootFrom(field, aim->centre.x())) {
            dropped += e.kind == HoldLineField::EventKind::PickupDropped ? 1 : 0;
            felled += e.kind == HoldLineField::EventKind::AttackerHit ? 1 : 0;
        }
    }
    check(felled == HoldLineField::kDropEvery && dropped == 1,
          "hold the line: the twelfth attacker felled drops a pick-up");

    HoldLineField shield;
    shield.fire();
    shield.layPickupForTest(QPointF(shield.cannonX(), HoldLineField::kCannonY), HoldLineField::Power::Shield);
    shield.advance(1.0 / 60.0);
    check(shield.powerLeft(HoldLineField::Power::Shield) > HoldLineField::kPowerSeconds - 0.1,
          "hold the line: the cannon catches a pick-up, and its power runs for its time");
    shield.clearBombsForTest();
    shield.layBombForTest(QPointF(shield.cannonX(), HoldLineField::kCannonY - 30.0), 200.0);
    bool spent = false;
    for (int i = 0; i < 60 && !spent; ++i) {
        shield.advance(1.0 / 60.0);
        spent = holdLineSaw(shield.takeEvents(), HoldLineField::EventKind::ShieldSpent);
    }
    check(spent && shield.lives() == HoldLineField::kLives && shield.powerLeft(HoldLineField::Power::Shield) == 0.0,
          "hold the line: a shield stops one bomb, and is spent");

    HoldLineField wide;
    for (int s = 0; s < HoldLineField::kShelters; ++s)
        wide.layThinShelterForTest(s, HoldLineField::kGroundY + 10.0);
    const double between = wide.attackers()[4].centre.x() + 20.0; // between two columns
    check(!holdLineSaw(holdLineShootFrom(wide, between), HoldLineField::EventKind::AttackerHit),
          "hold the line: a plain shot between two columns passes them by");
    wide.layPickupForTest(QPointF(wide.cannonX(), HoldLineField::kCannonY), HoldLineField::Power::WideShot);
    // Fired just after a march step, so the wave stands still while it flies.
    for (int i = 0; i < 240 && !holdLineSaw(wide.takeEvents(), HoldLineField::EventKind::Marched); ++i)
        wide.advance(1.0 / 120.0);
    check(holdLineSaw(holdLineShootFrom(wide, wide.attackers()[4].centre.x() + 20.0),
                      HoldLineField::EventKind::AttackerHit),
          "hold the line: the wider shot hits from there");

    HoldLineField slow;
    slow.fire();
    slow.layPickupForTest(QPointF(slow.cannonX(), HoldLineField::kCannonY), HoldLineField::Power::SlowBombs);
    slow.advance(1.0 / 60.0);
    slow.clearBombsForTest();
    slow.setCannonXForTest(HoldLineField::kCannonMaxX);
    slow.layBombForTest(QPointF(40.0, 200.0), 200.0);
    slow.advance(0.5);
    const double fell = slow.bombs().empty() ? 0.0 : slow.bombs().front().centre.y() - 200.0;
    check(std::abs(fell - 200.0 * HoldLineField::kSlowBombs * 0.5) < 2.0, "hold the line: slower bombs fall slower");
    bool ended = false;
    for (int i = 0; i < 60 * int(HoldLineField::kPowerSeconds + 1) && !ended && !slow.over(); ++i) {
        slow.clearBombsForTest();
        slow.advance(1.0 / 60.0);
        ended = holdLineSaw(slow.takeEvents(), HoldLineField::EventKind::PowerEnded);
    }
    check(ended && slow.powerLeft(HoldLineField::Power::SlowBombs) == 0.0, "hold the line: a power runs out after its time");
}

void holdLineEndsWhenUndefended()
{
    const SeedPin pin(1); // GHUB-0341, tests-05: a FAIL here replays
    // Nobody at the controls: the bombs or the landing end it, and the
    // lives never go below zero on the way.
    HoldLineField field;
    field.setMove(1);
    field.setMove(0);
    bool lostOne = false;
    bool livesSane = true;
    for (int i = 0; i < 20000 && !field.over(); ++i) {
        field.advance(0.05);
        lostOne = lostOne || field.lives() < HoldLineField::kLives;
        livesSane = livesSane && field.lives() >= 0;
    }
    check(field.over() && field.ending() != HoldLineField::Ending::None,
          "hold the line: an undefended game ends");
    check(livesSane, "hold the line: the lives never go below zero");
    const int score = field.score();
    field.advance(10.0);
    check(!field.fire() && field.score() == score, "hold the line: a finished game takes no more shots");
    check(lostOne || field.ending() == HoldLineField::Ending::Landed,
          "hold the line: it ended by a cannon lost or by the wave landing");
}

int holdLineFormationSize(int wave)
{
    int size = 0;
    for (int r = 0; r < HoldLineField::kRows; ++r)
        for (int c = 0; c < HoldLineField::kColumns; ++c)
            size += HoldLineField::inFormation(wave, r, c) ? 1 : 0;
    return size;
}

void holdLineClearsAWave()
{
    // A careful pilot: under the lowest attacker nearest it, firing only when
    // lined up. Bombs can still beat it, so it gets several games.
    bool cleared = false;
    bool bonusRight = false;
    bool lowerNext = false;
    for (int game = 0; game < 30 && !cleared; ++game) {
        HoldLineField field;
        for (int i = 0; i < 60 * 300 && !field.over() && !cleared; ++i) {
            const HoldLineField::Attacker* aim = nullptr;
            for (const HoldLineField::Attacker& a : field.attackers()) {
                if (!a.alive)
                    continue;
                if (aim == nullptr || a.centre.y() > aim->centre.y() + 1.0
                    || (std::abs(a.centre.y() - aim->centre.y()) <= 1.0
                        && std::abs(a.centre.x() - field.cannonX())
                               < std::abs(aim->centre.x() - field.cannonX())))
                    aim = &a;
            }
            const double gap = aim == nullptr ? 0.0 : aim->centre.x() - field.cannonX();
            field.setMove(std::abs(gap) < 3.0 ? 0 : (gap > 0 ? 1 : -1));
            if (std::abs(gap) < 6.0)
                field.fire();
            field.advance(1.0 / 60.0);
            for (const HoldLineField::Event& e : field.takeEvents())
                if (e.kind == HoldLineField::EventKind::WaveCleared) {
                    cleared = true;
                    bonusRight = e.points == HoldLineField::kWaveBonusPer;
                }
        }
        if (cleared) {
            field.advance(HoldLineField::kWavePause + 0.1);
            lowerNext = field.wave() == 2
                        && field.attackers().front().centre.y()
                               == HoldLineField::kFirstRowY + HoldLineField::kWaveLowering
                        && field.attackersLeft() == holdLineFormationSize(2);
        }
    }
    check(cleared, "hold the line: a wave can be cleared");
    check(bonusRight, "hold the line: clearing wave one pays its bonus");
    check(lowerNext, "hold the line: and the next wave arrives whole in its formation, one step lower");
}

// ----------------------------------------------------------------------------
// Ruin Runner (GHUB-0240)
// ----------------------------------------------------------------------------

// One sixtieth of a second of a player's input, then of play.
void runnerFrame(RunnerCourse& course, RunnerCourse::Input in)
{
    if (in.jump)
        course.jump();
    course.setDuck(in.duck);
    course.advance(1.0 / 60.0);
}

bool runnerSaw(const std::vector<RunnerCourse::Event>& events, RunnerCourse::EventKind kind)
{
    return std::any_of(events.begin(), events.end(),
                       [kind](const RunnerCourse::Event& e) { return e.kind == kind; });
}

void runnerStartsReady()
{
    section("Ruin Runner");

    RunnerCourse course;
    check(course.phase() == RunnerCourse::Phase::Ready && course.hearts() == RunnerCourse::kHearts
              && course.score() == 0,
          "ruin runner: a run opens Ready, with three hearts and no score");
    check(!course.obstacles().empty() && course.obstacles().front().x > RunnerCourse::kWidth,
          "ruin runner: the first obstacle is already laid, out of sight");
    if (course.obstacles().empty())
        return;
    const double firstAt = course.obstacles().front().x;
    course.advance(2.0);
    check(course.distance() == 0.0 && course.obstacles().front().x == firstAt,
          "ruin runner: nothing moves until the player does");
    check(!course.jump() && course.phase() == RunnerCourse::Phase::Running && !course.airborne(),
          "ruin runner: the first press starts the run rather than jumping");
    course.advance(1.0);
    check(course.distance() > 0.0 && course.obstacles().front().x < firstAt,
          "ruin runner: and then the course comes past");
}

void runnerJumpsAndDucks()
{
    RunnerCourse course;
    course.start();
    course.takeEvents();
    check(course.jump() && course.airborne(), "ruin runner: a jump leaves the ground");
    check(!course.jump(), "ruin runner: and there is no second jump in the air");
    course.advance(RunnerCourse::kAirTime / 2.0);
    const double apex = RunnerCourse::kJumpSpeed * RunnerCourse::kJumpSpeed / (2.0 * RunnerCourse::kGravity);
    check(std::abs(RunnerCourse::kGroundY - course.feetY() - apex) < 3.0,
          "ruin runner: the jump tops out at its fixed height");
    course.advance(RunnerCourse::kAirTime / 2.0 - 0.06);
    course.jump();   // pressed a moment before landing
    course.advance(0.1);
    const std::vector<RunnerCourse::Event> events = course.takeEvents();
    check(runnerSaw(events, RunnerCourse::EventKind::Landed) && course.airborne(),
          "ruin runner: a press just before landing jumps again on landing");
    course.advance(RunnerCourse::kAirTime);

    check(!course.airborne() && course.runnerBox().height() == RunnerCourse::kStandHeight,
          "ruin runner: back on the ground, standing");
    course.setDuck(true);
    check(course.runnerBox().height() == RunnerCourse::kDuckHeight
              && course.runnerBox().bottom() == RunnerCourse::kGroundY,
          "ruin runner: ducking lowers the runner, feet still on the ground");
    check(course.runnerBox().top() > RunnerCourse::kGroundY - RunnerCourse::kArchClearance
              && RunnerCourse::kGroundY - RunnerCourse::kStandHeight
                     < RunnerCourse::kGroundY - RunnerCourse::kArchClearance,
          "ruin runner: under a lintel's clearance when ducking, and not when standing");
    course.setDuck(false);
}

// GHUB-0491: a ledge is one-way. A jump from under it passes up through and
// lands on top; the runner drops off its far end, or through it with duck held.
void runnerLedgesAreOneWay()
{
    using C = RunnerCourse;
    const C::Ledge shelf { C::kRunnerX - 50.0, 400.0, C::kGroundY - C::kLedgeLow, 0 };
    double highest = C::kGroundY;
    const auto onShelf = [&](C& course) {
        course.start();
        course.setLedgesForTest({ shelf });
        course.jump();
        highest = C::kGroundY;
        for (int f = 0; f < 60 && !course.onLedge(); ++f) {
            runnerFrame(course, {});
            highest = std::min(highest, course.feetY());
        }
    };
    C course;
    onShelf(course);
    check(highest < shelf.top - 20.0 && course.onLedge() && !course.airborne()
              && std::abs(course.feetY() - shelf.top) < 0.01,
          "ruin runner: a jump from under a ledge passes up through it and lands on top");
    check(course.floorBelow() == shelf.top, "ruin runner: and the floor under the runner is the ledge");
    for (int f = 0; f < 4 * 60 && (course.onLedge() || course.airborne()); ++f)
        runnerFrame(course, {});
    check(!course.onLedge() && !course.airborne() && course.feetY() == C::kGroundY && course.hits() == 0,
          "ruin runner: off a ledge's far end the runner comes down to the ground unhurt");

    C ducker;
    onShelf(ducker);
    for (int f = 0; f < 60 && (ducker.onLedge() || ducker.airborne()); ++f)
        runnerFrame(ducker, { false, true });
    check(!ducker.onLedge() && ducker.feetY() == C::kGroundY,
          "ruin runner: holding duck on a ledge drops through it");

    // Seconds onto a ledge and off it agree with the jump's own arc.
    const double apex = C::kJumpSpeed * C::kJumpSpeed / (2.0 * C::kGravity);
    check(std::abs(C::secondsOnto(0.0) - C::kAirTime) < 1e-9 && C::kLedgeHigh < apex - 20.0
              && C::kLedgeLow - C::kStoneHeight > 20.0,
          "ruin runner: both ledge heights are within a jump's reach, and above every obstacle");
}

// Canopy Chase (GHUB-0485)
void canopyPilotIsNeverHit()
{
    section("Canopy Chase");
    constexpr int last = CanopyField::kDensestWave;
    constexpr int middle = (last + 1) / 2;
    std::array<int, last + 1> ticks {}, close {};
    for (unsigned seed = 1; seed <= 6; ++seed) {
        const SeedPin pin(seed);
        CanopyField field;
        const auto firstTrees = field.trees().size();
        int hits = 0;
        int waveCatches = 0;
        int bonus = 0;
        bool harder = true;
        bool paid = true;
        bool lighting = !field.isNight();
        bool clear = true;
        bool beyondSight = false;
        bool finder = true;
        int dayCatches = 0;
        // Score each tick separately: a wave can end between the two ticks of a frame.
        CanopyField::Input input;
        for (int tick = 0; tick < 300 * 120 && !field.over(); ++tick) {
            if (tick % 2 == 0)
                input = field.pilot();
            const int wave = field.wave();
            const double x = field.x();
            const double density = field.density();
            field.advance(1.0 / 120, input);
            if (wave <= last) {
                ++ticks[wave];
                constexpr double travel = CanopyField::kSpeed / 120;
                for (const auto& tree : field.trees()) {
                    if (tree.z <= 0 && tree.z > -travel) {
                        const double crossing = std::lerp(field.x(), x, -tree.z / travel);
                        if (std::abs(tree.x - crossing) <= 1.5)
                            ++close[wave];
                    }
                }
            }
            const int caught = int(field.takeHits().size());
            waveCatches += caught;
            hits += caught;
            if (wave % 2 == 1)
                dayCatches += caught;
            if (wave != field.wave()) {
                bonus = hits * CanopyField::kBonus;
                waveCatches = 0;
                harder = harder && (wave < CanopyField::kDensestWave ? field.density() > density
                                                                      : field.density() == density);
                lighting = lighting && field.isNight() == (field.wave() % 2 == 0);
            }
            paid = paid && field.caught() == waveCatches && field.score() == hits * CanopyField::kPoints + bonus;
            const auto& target = field.nearest();
            const double range = std::hypot(target.x - field.x(), target.z);
            for (const auto& rider : field.riders()) {
                beyondSight = beyondSight || rider.z > field.sight();
                finder = finder && range <= std::hypot(rider.x - field.x(), rider.z);
                for (const auto& tree : field.trees())
                    if (std::abs(rider.z - tree.z) < 1.5)
                        clear = clear && std::hypot(rider.x - tree.x, rider.z - tree.z) > tree.radius + 0.6;
            }
        }
        std::printf("      seed %u: wave %d, %d lives, caught %d day and %d night, %d points\n",
                    seed, field.wave(), field.lives(), dayCatches, hits - dayCatches, field.score());
        check(field.lives() == CanopyField::kLives && field.wave() > CanopyField::kDensestWave,
              "canopy: five minutes past the densest wave without a crash");
        check(harder && field.trees().size() > firstTrees,
              "canopy: tree density rises each wave then stays at its cap");
        check(lighting, "canopy: even waves head into night and odd waves into daylight");
        check(beyondSight, "canopy: a fugitive sprints beyond sight during the chase");
        check(finder, "canopy: the finder tracks the closest free fugitive even beyond sight");
        check(dayCatches > 0 && hits > dayCatches, "canopy: the pilot catches fugitives by day and at night");
        check(clear, "canopy: both fleeing bikes clear the trunks throughout the chase");
        check(paid && bonus > 0, "canopy: each catch counts and scores once, with a bonus at wave end");
    }
    const auto rate = [&](int wave) { return close[wave] * 60.0 * 120 / std::max(1, ticks[wave]); };
    for (int wave : { 1, middle, last })
        std::printf("      canopy: wave %d, %.1f close trunks/minute (%d in %.1f s)\n",
                    wave, rate(wave), close[wave], ticks[wave] / 120.0);
    check(rate(1) >= 40 && rate(1) < rate(middle) && rate(middle) < rate(last) && rate(last) >= 90,
          "canopy: close trunks increase from at least 40 per minute to at least 90");
}

void canopyRidesSteadilyAndFadesBetweenWaves()
{
    const SeedPin pin(3);
    CanopyField field;
    constexpr int ticks = 120;
    constexpr int wave = CanopyField::kEscape * ticks;
    bool steady = true;
    bool fades = true;
    double largest = 0;
    for (int tick = 1; tick <= 2 * wave + 8 * ticks; ++tick) {
        auto input = field.pilot();
        input.fire = false;
        const double before = field.darkness();
        field.advance(1.0 / ticks, input);
        steady = steady && std::abs(field.distance() - tick * 24.0 / ticks) < 1e-6;
        largest = std::max(largest, std::abs(field.darkness() - before));
        const double progress = std::min(1.0, (tick % wave) / (8.0 * ticks));
        const double expected = tick < wave ? 0 : tick < 2 * wave ? progress : 1 - progress;
        fades = fades && std::abs(field.darkness() - expected) < 1e-6
            && std::abs(field.sight() - std::lerp(72.0, 42.0, expected)) < 1e-6;
    }
    std::printf("      canopy: largest darkness step %.6f\n", largest);
    check(steady, "canopy: the bike covers 24 metres each second across waves");
    check(fades && largest < 0.0011, "canopy: darkness and sight fade over eight seconds in both directions");
}

void canopyCrashesAndEscapes()
{
    const SeedPin pin(3);
    CanopyField steer;
    steer.advance(0.1, { 1, false });
    const double first = steer.x();
    steer.advance(0.1, { 1, false });
    const double released = steer.x();
    steer.advance(0.1, {});
    check(first > 0 && released > 2 * first && steer.x() > released,
          "canopy: steering builds speed and coasts on release");
    steer.advance(2.0, { 1, false });
    check(steer.x() == CanopyField::kEdge && steer.x() >= 13,
          "canopy: the bike can steer across the forest to the right edge");
    CanopyField field;
    for (int frame = 0; frame < 60 * 90 && !field.over(); ++frame)
        field.advance(1.0 / 60, {});
    check(field.over() && field.lives() == 0, "canopy: three crashes end the chase");
    CanopyField coast;
    check(CanopyField::kRiders == 2 && coast.riders().size() == 2, "canopy: two fugitives start together");
    bool swapped = false;
    bool lost = false;
    bool returned = false;
    for (int frame = 0; frame < 60 * CanopyField::kEscape - 1; ++frame) {
        auto input = coast.pilot();
        input.fire = false;
        coast.advance(1.0 / 60, input);
        swapped = swapped || &coast.nearest() == &coast.riders().back();
        lost = lost || coast.nearest().z > coast.sight();
        returned = returned || (lost && coast.nearest().z < coast.sight());
    }
    check(swapped && returned, "canopy: the finder switches as fugitives pass and tracks them out of sight and back");
    check(coast.wave() == 1 && coast.riders().size() == 2 && coast.riders().front().age > CanopyField::kEscape - 1,
          "canopy: both original fugitives remain free until the escape deadline");
    auto last = coast.pilot();
    last.fire = false;
    coast.advance(1.0 / 60, last);
    check(CanopyField::kEscape == 25 && coast.wave() == 2 && coast.score() == 0,
          "canopy: both fugitives escape at 25 seconds and pay nothing");
    CanopyField chase;
    chase.placeTreeForTest(0, 4);
    chase.placeTreeForTest(0, 12);
    chase.advance(0.5, {});
    check(chase.lives() == 2 && chase.safety() > 0, "canopy: the first crash costs one life and gives brief safety");
    chase.advance(0.5, {});
    check(chase.lives() == 2 && chase.safety() > 0, "canopy: safety lasts through the next trunk");

    CanopyField fire;
    fire.advance(1.0 / 120, { 0, true });
    fire.advance(0.1, { 1, true });
    check(fire.x() > 0 && fire.bolts().size() == 1 && fire.bolts().front().x == 0,
          "canopy: the bolt holds its line as the bike steers and the gun reloads");

    // Replay a known scoring shot with a trunk between the bike and its target.
    CanopyField aim;
    bool blocked = false;
    for (int frame = 0; frame < 600; ++frame) {
        CanopyField shot = aim;
        shot.advance(1.0 / 60, { 0, true });
        const bool flying = shot.bolts().size() == 1 && shot.score() == 0;
        shot.advance(0.4, {});
        if (shot.score() == CanopyField::kPoints) {
            const double ahead = shot.distance() + shot.riders().front().z;
            shot.advance(1.0 / 60, {});
            check(shot.distance() + shot.riders().front().z > ahead,
                  "canopy: after a catch the remaining rider keeps moving forward past the trees");
            check(flying, "canopy: a bolt has to reach a rider before it scores");
            aim.placeTreeForTest(aim.x(), 6);
            aim.advance(1.0 / 60, { 0, true });
            aim.advance(0.4, {});
            blocked = aim.bolts().empty() && aim.score() == 0 && aim.takeHits().empty();
            break;
        }
        auto input = aim.pilot();
        input.fire = false;
        aim.advance(1.0 / 60, input);
    }
    check(blocked, "canopy: a trunk stops a bolt that would have hit a rider");
}

// Every course is fair: a player who follows the rules exactly is never hit,
// through the whole rise in pace, on any seed, and meets every kind of
// obstacle on the way.
void runnerPilotIsNeverHit()
{
    bool clean = true;
    bool everyKind = true;
    bool topPace = true;
    bool scoreAddsUp = true;
    bool milestones = true;
    bool ledges = true;
    for (unsigned seed = 1; seed <= 6; ++seed) {
        pinDealSeed(seed);
        RunnerCourse course;
        course.start();
        std::set<int> kinds;
        std::set<int> ledgeHeights;
        // Each ledge by its width, which is drawn at random: those passed by
        // and those ridden.
        std::set<long> passed;
        std::set<long> ridden;
        bool sawMilestone = false;
        int paid = 0;
        for (int f = 0; f < 240 * 60 && !course.over(); ++f) {
            runnerFrame(course, course.pilot());
            for (const RunnerCourse::Obstacle& o : course.obstacles())
                kinds.insert(int(o.kind));
            if (course.onLedge())
                ledgeHeights.insert(int(RunnerCourse::kGroundY - course.feetY()));
            for (const RunnerCourse::Ledge& l : course.ledges()) {
                const long key = std::lround(l.width * 1000.0);
                if (l.right() < RunnerCourse::kRunnerX)
                    passed.insert(key);
                else if (course.onLedge() && l.x <= RunnerCourse::kRunnerX)
                    ridden.insert(key);
            }
            for (const RunnerCourse::Event& e : course.takeEvents()) {
                sawMilestone = sawMilestone
                               || (e.kind == RunnerCourse::EventKind::Milestone
                                   && e.value == RunnerCourse::kMilestoneMetres);
                if (e.kind == RunnerCourse::EventKind::Coin || e.kind == RunnerCourse::EventKind::NearMiss)
                    paid += e.value;
            }
        }
        std::printf("      seed %u: %d m, %d coins, %d hits, pace %.0f, ledges at %zu heights\n", seed,
                    course.metres(), course.coinsTaken(), course.hits(), course.speed(), ledgeHeights.size());
        clean = clean && course.hits() == 0 && !course.over();
        everyKind = everyKind && kinds.size() == 8;
        topPace = topPace && course.speed() > RunnerCourse::kCruiseSpeed && course.speed() < RunnerCourse::kMaxSpeed;
        scoreAddsUp = scoreAddsUp && course.coinsTaken() > 0 && paid >= course.coinsTaken() * RunnerCourse::kCoinPoints
                      && course.score() == course.metres() + paid;
        milestones = milestones && sawMilestone;
        ledges = ledges && ledgeHeights.size() == 2 && !passed.empty()
                 && std::includes(ridden.begin(), ridden.end(), passed.begin(), passed.end());
    }
    unpinDealSeed();
    check(clean, "ruin runner: a perfect runner is never hit, on any seed, for four minutes");
    check(ledges, "ruin runner: and rides every ledge it passes, at both heights (GHUB-0491)");
    check(everyKind, "ruin runner: and meets roots, stones, pits, lintels, boulders, crumbling floors, logs and vines");
    check(topPace, "ruin runner: in four minutes the pace rises past its cruise, short of its cap");
    check(scoreAddsUp, "ruin runner: the score is the metres plus what each coin and near miss paid");
    check(milestones, "ruin runner: every hundred metres is announced");

    // The sizes that make that true at every pace, not just the ones a seed
    // happened to reach.
    bool gapsJumpable = true;
    for (double v = RunnerCourse::kStartSpeed; v <= RunnerCourse::kMaxSpeed; v += 5.0)
        gapsJumpable = gapsJumpable && RunnerCourse::gapWidth(v) < 0.6 * v * RunnerCourse::kAirTime;
    check(gapsJumpable, "ruin runner: every pit is well short of one jump wide");
}

void runnerHitsCostHearts()
{
    const SeedPin pin(1); // GHUB-0341, tests-05: a FAIL here replays
    // Nobody at the keys: the first root costs a heart, and the run goes on.
    RunnerCourse course;
    course.start();
    bool firstHitRight = false;
    bool safeAfterHit = true;
    while (!course.over() && course.runSeconds() < 120.0) {
        course.advance(1.0 / 60.0);
        const std::vector<RunnerCourse::Event> events = course.takeEvents();
        if (runnerSaw(events, RunnerCourse::EventKind::Hit) && course.hits() == 1) {
            firstHitRight = course.hearts() == RunnerCourse::kHearts - 1
                            // less at most the rest of the frame it landed in
                            && course.hurtLeft() > RunnerCourse::kHurtSeconds - 1.0 / 60.0
                            && course.phase() == RunnerCourse::Phase::Running;
            // Inside the safe spell nothing else can hurt.
            const int hits = course.hits();
            course.advance(RunnerCourse::kHurtSeconds - 0.05);
            safeAfterHit = course.hits() == hits;
            course.takeEvents();
        }
    }
    check(firstHitRight, "ruin runner: a hit costs one heart and the run goes on");
    check(safeAfterHit, "ruin runner: with a moment's safety after it");
    check(course.over() && course.hearts() == 0 && course.hits() == RunnerCourse::kHearts,
          "ruin runner: the third hit ends the run");
    const int score = course.score();
    course.advance(2.0);
    check(!course.jump() && course.score() == score, "ruin runner: a finished run stays finished");

    // Jumping everything but pits: the first pit swallows the runner, who
    // climbs out a heart down and runs on.
    pinDealSeed(3);
    RunnerCourse pits;
    unpinDealSeed();
    pits.start();
    bool fell = false;
    bool climbedOut = false;
    while (!pits.over() && pits.runSeconds() < 200.0 && !climbedOut) {
        RunnerCourse::Input in = pits.pilot();
        const auto next = std::find_if(pits.obstacles().begin(), pits.obstacles().end(),
                                       [](const RunnerCourse::Obstacle& o) {
                                           return !o.spent && o.right() > RunnerCourse::kRunnerX - RunnerCourse::kRunnerHalfWidth;
                                       });
        if (next != pits.obstacles().end() && next->kind == RunnerCourse::Kind::Gap)
            in.jump = false;
        runnerFrame(pits, in);
        if (!fell && runnerSaw(pits.takeEvents(), RunnerCourse::EventKind::Fell))
            fell = pits.hearts() == RunnerCourse::kHearts - 1 && pits.perks().guardianStep() == 1;
        if (fell && !pits.airborne() && pits.feetY() == RunnerCourse::kGroundY)
            climbedOut = pits.phase() == RunnerCourse::Phase::Running;
    }
    check(fell, "ruin runner: a pit costs a heart and brings the guardian closer");
    check(climbedOut, "ruin runner: and the runner climbs out and runs on");
}

// ----------------------------------------------------------------------------
// Ruin Runner pick-ups (GHUB-0419)
// ----------------------------------------------------------------------------

void runPerksTimeAndShield()
{
    section("Ruin Runner: pick-ups");

    using Power = RunPerks::Power;
    RunPerks perks;
    check(!perks.active(Power::Shield) && !perks.absorbKnock(),
          "pick-ups: with none taken, nothing is on and no knock is taken");
    const double magnet = RunPerks::kSeconds[size_t(Power::Magnet)];
    perks.grant(Power::Magnet);
    check(perks.active(Power::Magnet) && perks.left(Power::Magnet) == magnet,
          "pick-ups: a magnet taken runs for its full time");
    check(perks.advance(magnet - 0.5) == 0 && perks.active(Power::Magnet),
          "pick-ups: and is still on just before it ends");
    perks.grant(Power::Magnet);
    check(perks.left(Power::Magnet) == magnet, "pick-ups: taking one again starts it afresh");
    check(perks.advance(magnet + 0.1) == 1U << size_t(Power::Magnet) && !perks.active(Power::Magnet),
          "pick-ups: it ends, and says which ended");
    check(perks.advance(1.0) == 0, "pick-ups: and says so only once");
    perks.grant(Power::Shield);
    check(perks.absorbKnock() && !perks.active(Power::Shield) && !perks.absorbKnock(),
          "pick-ups: a shield takes one knock and is gone");
}

RunnerCourse::Pickup runnerPickupAtFeet(RunPerks::Power power)
{
    RunnerCourse::Pickup u;
    u.power = power;
    u.at = QPointF(RunnerCourse::kRunnerX + 4.0, RunnerCourse::kGroundY - 26.0);
    return u;
}

void runnerPickupsWork()
{
    const SeedPin pin(1);
    using Power = RunPerks::Power;
    using Kind = RunnerCourse::EventKind;

    // A shield: the root after it costs no heart; the root after that does.
    {
        RunnerCourse course;
        course.start();
        RunnerCourse::Obstacle root;
        root.kind = RunnerCourse::Kind::Root;
        root.width = RunnerCourse::kRootWidth;
        root.x = RunnerCourse::kRunnerX + 60.0;
        RunnerCourse::Obstacle second = root;
        second.x = root.x + 360.0;
        course.layForTest({ root, second }, {}, { runnerPickupAtFeet(Power::Shield) });
        bool picked = false;
        bool shielded = false;
        for (int f = 0; f < 4 * 60 && course.distance() < 600.0; ++f) {
            runnerFrame(course, {});
            for (const RunnerCourse::Event& e : course.takeEvents()) {
                picked = picked || (e.kind == Kind::PickedUp && e.value == int(Power::Shield));
                shielded = shielded || (e.kind == Kind::ShieldBroke && course.hearts() == RunnerCourse::kHearts);
            }
        }
        check(picked, "ruin runner: running over a shield takes it");
        check(shielded, "ruin runner: the shield takes the next knock, and no heart goes");
        check(course.hits() == 1 && course.hearts() == RunnerCourse::kHearts - 1,
              "ruin runner: and the knock after that costs a heart again");
    }

    // A magnet: a coin far above the runner's head comes to it.
    {
        const auto run = [](bool magnet) {
            RunnerCourse course;
            course.start();
            const RunnerCourse::Coin high { QPointF(RunnerCourse::kRunnerX + 120.0, RunnerCourse::kGroundY - 150.0) };
            std::vector<RunnerCourse::Pickup> pickups;
            if (magnet)
                pickups.push_back(runnerPickupAtFeet(Power::Magnet));
            course.layForTest({}, { high }, pickups);
            for (int f = 0; f < 2 * 60; ++f)
                runnerFrame(course, {});
            return course.coinsTaken();
        };
        check(run(false) == 0, "ruin runner: a coin far over the runner's head is out of reach");
        check(run(true) == 1, "ruin runner: until a magnet draws it in");
    }

    // A double: each coin pays twice, the metres once, until it ends.
    {
        RunnerCourse course;
        course.start();
        const RunnerCourse::Coin low { QPointF(RunnerCourse::kRunnerX + 100.0, RunnerCourse::kGroundY - 20.0) };
        course.layForTest({}, { low }, { runnerPickupAtFeet(Power::Double) });
        int paid = 0;
        for (int f = 0; f < 2 * 60; ++f) {
            runnerFrame(course, {});
            for (const RunnerCourse::Event& e : course.takeEvents())
                if (e.kind == Kind::Coin)
                    paid += e.value;
        }
        check(paid == 2 * RunnerCourse::kCoinPoints && course.score() == course.metres() + paid,
              "ruin runner: with a double on, a coin pays twice and the metres count once");
        bool ended = false;
        for (int f = 0; f < 12 * 60 && !ended; ++f) {
            runnerFrame(course, {});
            ended = runnerSaw(course.takeEvents(), Kind::PowerEnded);
        }
        check(ended && !course.perks().active(Power::Double), "ruin runner: and the double ends on time");
    }
}

// Pick-ups lie only on the ground between one jump and the next, so going for
// one is never a move the course's fairness does not already allow, and the
// perfect runner stays clean with them about.
void runnerPickupsAreLaidSafely()
{
    bool safe = true;
    bool enough = true;
    bool clean = true;
    std::set<int> powers;
    for (unsigned seed = 1; seed <= 3; ++seed) {
        pinDealSeed(seed);
        RunnerCourse course;
        course.start();
        std::set<long long> seen;
        for (int f = 0; f < 240 * 60 && !course.over(); ++f) {
            runnerFrame(course, course.pilot());
            course.takeEvents();
            for (const RunnerCourse::Pickup& u : course.pickups()) {
                if (!seen.insert(std::llround(course.distance() + u.at.x())).second)
                    continue;
                powers.insert(int(u.power));
                const double lead = RunnerCourse::jumpLead(course.speed()) + 23.0;
                for (const RunnerCourse::Obstacle& o : course.obstacles()) {
                    const bool clear = o.kind == RunnerCourse::Kind::Arch
                                           ? u.at.x() <= o.x - lead || u.at.x() >= o.right() + 23.0
                                           : u.at.x() <= o.centre() - lead || u.at.x() >= o.centre() + lead;
                    if (!clear)
                        std::printf("      seed %u: a pick-up at %.0f sits by an obstacle at %.0f\n", seed,
                                    u.at.x(), o.x);
                    safe = safe && clear;
                }
            }
        }
        std::printf("      seed %u: %zu pick-ups, %d hits\n", seed, seen.size(), course.hits());
        enough = enough && seen.size() >= 3;
        clean = clean && course.hits() == 0;
    }
    unpinDealSeed();
    check(enough, "ruin runner: a four-minute run lays several pick-ups");
    check(powers.size() == size_t(RunPerks::kPowers), "ruin runner: of every kind");
    check(safe, "ruin runner: each lies on the ground clear of every jump and duck");
    check(clean, "ruin runner: and the perfect runner, taking them, is still never hit");
}

// ----------------------------------------------------------------------------
// Ruin Runner near misses and the multiplier (GHUB-0420)
// ----------------------------------------------------------------------------

void runPerksMultiplier()
{
    section("Ruin Runner: near misses and the multiplier");

    RunPerks perks;
    bool rose = false;
    int paid = 0;
    bool roseEarly = false;
    for (int i = 0; i < RunPerks::kChainCoins; ++i) {
        paid += perks.coin(5, rose);
        roseEarly = roseEarly || (rose && i + 1 < RunPerks::kChainCoins);
    }
    check(paid == 5 * RunPerks::kChainCoins && rose && !roseEarly && perks.multiplier() == 2,
          "multiplier: a row of ten coins pays plain, then raises it to two");
    check(perks.coin(5, rose) == 10 && !rose, "multiplier: and the next coin pays twice");
    perks.coinMissed();
    check(perks.chain() == 0 && perks.multiplier() == 2,
          "multiplier: a coin passed by breaks the row, and the multiplier stays");
    check(perks.nearMiss(rose) == 2 * RunPerks::kNearMissPoints && rose && perks.multiplier() == 3,
          "multiplier: a near miss pays at it, then raises it");
    perks.grant(RunPerks::Power::Double);
    check(perks.coin(5, rose) == 5 * 3 * 2, "multiplier: a double doubles on top of it");
    check(perks.nearMiss(rose) == 3 * RunPerks::kNearMissPoints, "Double leaves near misses at the chain multiplier");
    for (int i = 0; i < 10; ++i)
        perks.nearMiss(rose);
    check(perks.multiplier() == RunPerks::kMaxMultiplier && !rose, "multiplier: it stops at five");
    perks.grant(RunPerks::Power::Shield);
    perks.absorbKnock();
    check(perks.multiplier() == RunPerks::kMaxMultiplier, "multiplier: a knock the shield takes keeps it");
    perks.absorbKnock();
    check(perks.multiplier() == 1 && perks.chain() == 0, "multiplier: a knock with no shield puts it back to one");
}

// One go at an obstacle laid ahead: nobody at the keys until its near edge
// is `startAhead` units from the runner's front, then a jump, or a duck
// held. Reports whether a near miss was paid and whether a heart went.
struct NearTrial {
    bool near = false;
    bool hit = false;
};

NearTrial runnerNearTrial(RunnerCourse::Kind kind, double startAhead)
{
    RunnerCourse course;
    course.start();
    RunnerCourse::Obstacle o;
    o.kind = kind;
    o.width = kind == RunnerCourse::Kind::Root   ? RunnerCourse::kRootWidth
              : kind == RunnerCourse::Kind::Arch ? RunnerCourse::kArchWidth
                                                 : RunnerCourse::gapWidth(course.speed());
    o.x = RunnerCourse::kRunnerX + RunnerCourse::kRunnerHalfWidth + 200.0;
    course.layForTest({ o });
    NearTrial out;
    bool acted = false;
    for (int f = 0; f < 3 * 60 && !course.obstacles().empty(); ++f) {
        const double ahead = course.obstacles().front().x - RunnerCourse::kRunnerX - RunnerCourse::kRunnerHalfWidth;
        RunnerCourse::Input in;
        if (!acted && ahead <= startAhead) {
            acted = true;
            in.jump = kind != RunnerCourse::Kind::Arch;
        }
        // The duck is let go the moment the lintel is past, as pilot() does.
        in.duck = acted && kind == RunnerCourse::Kind::Arch
                  && course.obstacles().front().right() > RunnerCourse::kRunnerX - RunnerCourse::kRunnerHalfWidth;
        runnerFrame(course, in);
        for (const RunnerCourse::Event& e : course.takeEvents())
            out.near = out.near || e.kind == RunnerCourse::EventKind::NearMiss;
        if (course.obstacles().front().right() < -40.0)
            break;
    }
    out.hit = course.hits() > 0;
    return out;
}

// A near miss is paid for a close shave and only for one: never with a hit,
// never for the wide clearance the perfect runner takes.
void runnerNearMissesAreHonest()
{
    struct Case {
        RunnerCourse::Kind kind;
        const char* name;
        double from;
        double to;
        double pilotAt; // where pilot() acts at the starting pace
    };
    const double v = RunnerCourse::kStartSpeed;
    const double side = RunnerCourse::kRunnerHalfWidth;
    const Case cases[] = {
        { RunnerCourse::Kind::Root, "root", -40.0, 220.0,
          RunnerCourse::jumpLead(v) - RunnerCourse::kRootWidth / 2.0 - side },
        { RunnerCourse::Kind::Arch, "lintel", -20.0, 80.0, v * 0.15 + 8.0 },
        { RunnerCourse::Kind::Gap, "pit", -20.0, 220.0,
          RunnerCourse::jumpLead(v) - RunnerCourse::gapWidth(v) / 2.0 - side },
    };
    for (const Case& c : cases) {
        bool someNear = false;
        bool neverWithHit = true;
        for (double at = c.from; at <= c.to; at += 1.0) {
            const NearTrial t = runnerNearTrial(c.kind, at);
            someNear = someNear || (t.near && !t.hit);
            neverWithHit = neverWithHit && !(t.near && t.hit);
        }
        const NearTrial pilot = runnerNearTrial(c.kind, c.pilotAt);
        check(someNear, (std::string("ruin runner: a close shave past a ") + c.name + " pays a near miss").c_str());
        check(neverWithHit, (std::string("ruin runner: and a ") + c.name + " that cost a heart never pays one").c_str());
        check(!pilot.near && !pilot.hit,
              (std::string("ruin runner: the perfect runner's wide clearance of a ") + c.name + " pays none").c_str());
    }
}

// The multiplier as the course keeps it: ten coins in a row raise it, the
// next pays more, and a knock puts it back.
void runnerMultiplierRisesAndFalls()
{
    const SeedPin pin(1);
    RunnerCourse course;
    course.start();
    std::vector<RunnerCourse::Coin> coins;
    for (int i = 0; i < RunPerks::kChainCoins + 1; ++i)
        coins.push_back({ QPointF(RunnerCourse::kRunnerX + 60.0 + i * 26.0, RunnerCourse::kGroundY - 20.0) });
    RunnerCourse::Obstacle root;
    root.kind = RunnerCourse::Kind::Root;
    root.width = RunnerCourse::kRootWidth;
    root.x = RunnerCourse::kRunnerX + 60.0 + (RunPerks::kChainCoins + 2) * 26.0;
    course.layForTest({ root }, coins);
    int risenTo = 0;
    int lastCoin = 0;
    bool fellBack = false;
    for (int f = 0; f < 4 * 60 && !fellBack; ++f) {
        runnerFrame(course, {});
        for (const RunnerCourse::Event& e : course.takeEvents()) {
            if (e.kind == RunnerCourse::EventKind::Multiplier)
                risenTo = e.value;
            if (e.kind == RunnerCourse::EventKind::Coin)
                lastCoin = e.value;
            if (e.kind == RunnerCourse::EventKind::Hit)
                fellBack = course.perks().multiplier() == 1;
        }
    }
    check(risenTo == 2, "ruin runner: ten coins in a row raise the multiplier to two");
    check(lastCoin == 2 * RunnerCourse::kCoinPoints, "ruin runner: and the next coin pays twice");
    check(fellBack, "ruin runner: a hit puts the multiplier back to one");
}

// ----------------------------------------------------------------------------
// Ruin Runner, three lanes (GHUB-0241)
// ----------------------------------------------------------------------------

void laneFrame(LaneCourse& course, LaneCourse::Input in)
{
    if (in.steer != 0)
        course.steer(in.steer);
    if (in.jump)
        course.jump();
    course.setSlide(in.slide);
    course.advance(1.0 / 60.0);
}

bool laneSaw(const std::vector<LaneCourse::Event>& events, LaneCourse::EventKind kind)
{
    return std::any_of(events.begin(), events.end(),
                       [kind](const LaneCourse::Event& e) { return e.kind == kind; });
}

// GHUB-0318: a pit within the safe moment after a block hit costs no second
// heart, and the runner still hops out of it.
void laneSafeMomentCoversPits()
{
    section("Ruin Runner, three lanes: pits and the safe moment");
    {
        RunnerCourse side;
        side.start();
        RunnerCourse::Obstacle root;
        root.kind = RunnerCourse::Kind::Root;
        root.x = RunnerCourse::kRunnerX + side.speed() * 0.2;
        root.width = RunnerCourse::kRootWidth;
        RunnerCourse::Obstacle gap;
        gap.kind = RunnerCourse::Kind::Gap;
        gap.x = root.right() + side.speed() * 0.3;
        gap.width = RunnerCourse::gapWidth(side.speed());
        side.layForTest({ root, gap });
        bool hopped = false;
        for (int frame = 0; frame < 90; ++frame) {
            runnerFrame(side, {});
            hopped = hopped || (side.airborne() && side.feetY() < RunnerCourse::kGroundY);
        }
        check(hopped && side.hearts() == RunnerCourse::kHearts - 1,
              "ruin runner: a protected pit still gives a hop but costs no second heart");
    }

    LaneCourse course;
    course.start();
    LaneCourse::Obstacle block;
    block.kind = LaneCourse::Kind::Block;
    block.lane = 1;
    block.z = 0.3;
    block.depth = 1.0;
    LaneCourse::Obstacle pit;
    pit.kind = LaneCourse::Kind::Pit;
    pit.lane = 1;
    pit.z = block.far() + course.speed() * 0.5;   // within kHurtSeconds of the block
    pit.depth = LaneCourse::pitDepth(course.speed());
    course.layForTest({ block, pit });
    const double stopAt = pit.far() + 1.0;
    bool hopped = false;
    for (int i = 0; i < 600 && course.distance() < stopAt; ++i) {
        course.advance(1.0 / 60.0);
        hopped = hopped || (course.hurtLeft() > 0.0 && course.airborne());
    }
    check(course.hits() == 1 && course.hearts() == LaneCourse::kHearts - 1,
          "lane runner: a pit inside the safe moment after a hit costs no second heart");
    check(hopped, "lane runner: and the runner still hops out of that pit");
}

void laneStartsReadyAndMoves()
{
    section("Ruin Runner, three lanes");

    LaneCourse course;
    check(course.phase() == LaneCourse::Phase::Ready && course.hearts() == LaneCourse::kHearts
              && course.score() == 0 && course.targetLane() == 1,
          "lane runner: a run opens Ready, in the middle lane, with three hearts");
    check(!course.obstacles().empty() && course.obstacles().front().z > 20.0,
          "lane runner: the first row is laid, well ahead");
    course.advance(1.0);
    check(course.distance() == 0.0, "lane runner: nothing moves until the player does");
    check(!course.steer(-1) && course.phase() == LaneCourse::Phase::Running && course.targetLane() == 1,
          "lane runner: the first press starts the run rather than steering");

    check(course.steer(-1) && course.targetLane() == 0, "lane runner: left heads for the left lane");
    check(!course.steer(-1) && course.targetLane() == 0, "lane runner: and there is no lane past it");
    course.advance(LaneCourse::kSwitchSeconds / 2.0);
    check(course.lane() > 0.0 && course.lane() < 1.0, "lane runner: a switch passes between the lanes");
    course.advance(LaneCourse::kSwitchSeconds);
    check(course.lane() == 0.0, "lane runner: and settles in the new lane");

    check(course.jump() && course.airborne() && !course.jump(), "lane runner: one jump, none in the air");
    course.advance(LaneCourse::kAirTime / 2.0);
    check(std::abs(course.height() - LaneCourse::kJumpHeight) < 0.05,
          "lane runner: the jump tops out at its fixed height");
    course.advance(LaneCourse::kAirTime / 2.0 + 0.02);
    check(!course.airborne() && laneSaw(course.takeEvents(), LaneCourse::EventKind::Landed),
          "lane runner: and comes down after its fixed time");
    check(LaneCourse::kSlideHeight < LaneCourse::kLintelClearance
              && LaneCourse::kStandHeight > LaneCourse::kLintelClearance,
          "lane runner: a slide fits under a lintel, standing does not");
    check(LaneCourse::kJumpHeight > LaneCourse::kRootHeight && LaneCourse::kJumpHeight < LaneCourse::kBlockHeight,
          "lane runner: a jump clears a root and never a block");
}

// GHUB-0259: a lane run gets harder as it goes on. Rows met late come
// closer together in time, and more of them fill two or three lanes, than
// rows met early, once wide rows have begun. Measured over the pilot's runs.
void laneRunGetsHarder()
{
    struct Window {
        double seconds = 0.0;
        int gaps = 0;
        int rows = 0;
        int wide = 0;
    };
    Window early;
    Window late;
    for (unsigned seed = 1; seed <= 6; ++seed) {
        pinDealSeed(seed);
        LaneCourse course;
        course.start();
        // Each row as first seen: a row is laid whole, so then it is all
        // there. Where it lies on the course, how wide it is, and the pace.
        struct Row {
            double at = 0.0;
            int width = 0;
            double pace = 0.0;
        };
        std::map<int, Row> seen;
        for (int f = 0; f < 240 * 60 && !course.over(); ++f) {
            laneFrame(course, course.pilot());
            std::map<int, Row> now;
            for (const LaneCourse::Obstacle& o : course.obstacles()) {
                Row& r = now[o.row];
                r.at = course.distance() + o.z;
                ++r.width;
                r.pace = course.speed();
            }
            for (const auto& [row, r] : now)
                seen.try_emplace(row, r);
            course.takeEvents();
        }
        const auto windowFor = [&](double at) -> Window* {
            if (at >= 400.0 && at < 900.0)
                return &early;
            return at >= 1600.0 ? &late : nullptr;
        };
        const Row* before = nullptr;
        for (const auto& [row, r] : seen) {
            if (Window* w = windowFor(r.at)) {
                ++w->rows;
                w->wide += r.width >= 2 ? 1 : 0;
                if (before != nullptr && windowFor(before->at) == w) {
                    w->seconds += (r.at - before->at) / r.pace;
                    ++w->gaps;
                }
            }
            before = &r;
        }
    }
    unpinDealSeed();
    const double earlyGap = early.seconds / std::max(1, early.gaps);
    const double lateGap = late.seconds / std::max(1, late.gaps);
    const double earlyWide = double(early.wide) / std::max(1, early.rows);
    const double lateWide = double(late.wide) / std::max(1, late.rows);
    std::printf("      rows 400-900 m: %.2f s apart, %.0f%% wide; past 1600 m: %.2f s apart, %.0f%% wide\n", earlyGap,
                100.0 * earlyWide, lateGap, 100.0 * lateWide);
    check(late.gaps > 20 && lateGap < earlyGap * 0.8, "lane runner: rows come closer together as a run goes on");
    check(late.rows > 20 && lateWide > earlyWide + 0.1, "lane runner: and more of them fill two or three lanes");
}

// GHUB-0486: neither runner levels off. A stretch well past 3000 m is laid
// tighter than one just past both ladders' tops, in both, and the pilot
// still runs it clean.
// What tightens is the room above the shortest fair gap, which never shrinks.
void runnersKeepGettingHarder()
{
    struct Window {
        double seconds = 0.0;
        int gaps = 0;
        double mean() const { return seconds / std::max(1, gaps); }
    };
    const auto windowOf = [](double metres, Window& mid, Window& late) -> Window* {
        if (metres >= 1600.0 && metres < 2000.0)
            return &mid;
        return metres >= 3000.0 && metres < 4500.0 ? &late : nullptr;
    };

    Window sideMid;
    Window sideLate;
    bool sideClean = true;
    bool sideCap = true;
    double sideWidest = 0.0;
    int sideDucks = 0;
    bool sideDucksTight = true;
    bool sideAfterDuck = true;
    for (unsigned seed = 1; seed <= 3; ++seed) {
        const SeedPin pin(seed);
        RunnerCourse course;
        course.start();
        // Each obstacle as first seen: where it lies on the course, and the pace.
        struct Seen {
            double left = 0.0;
            double right = 0.0;
            double pace = 0.0;
            RunnerCourse::Kind kind = RunnerCourse::Kind::Root;
            bool followUp = false;
        };
        std::map<long long, Seen> seen;
        for (int f = 0; f < 600 * 60 && !course.over(); ++f) {
            runnerFrame(course, course.pilot());
            course.takeEvents();
            for (const RunnerCourse::Obstacle& o : course.obstacles())
                seen.try_emplace(std::llround(course.distance() + o.x),
                                 Seen { course.distance() + o.x, course.distance() + o.right(), course.speed(), o.kind,
                                        o.followUp });
        }
        sideClean = sideClean && course.hits() == 0 && !course.over();
        sideCap = sideCap && course.speed() == RunnerCourse::kMaxSpeed;
        const Seen* before = nullptr;
        for (const auto& entry : seen) {
            const Seen& s = entry.second;
            const double metres = s.left / RunnerCourse::kUnitsPerMetre;
            if (s.kind == RunnerCourse::Kind::Gap && metres > 3000.0)
                sideWidest = std::max(sideWidest, (s.right - s.left) / (s.pace * RunnerCourse::kAirTime));
            // A lintel straight after a jump (GHUB-0491) comes before the
            // shortest fair gap would allow, and only past the ladder's top.
            if (s.followUp && before != nullptr) {
                ++sideDucks;
                const double gap = (s.left - before->right) / s.pace;
                sideDucksTight = sideDucksTight && s.kind == RunnerCourse::Kind::Arch
                                 && before->kind != RunnerCourse::Kind::Arch
                                 && metres > RunnerCourse::kHardestMetres && gap >= Pacing::kDuckAfterLanding - 0.02
                                 && gap < RunnerCourse::kAirTime + RunnerCourse::kRecoverSeconds;
            }
            if (before != nullptr && before->followUp)
                sideAfterDuck = sideAfterDuck
                                && (s.left - before->right) / s.pace
                                       >= RunnerCourse::kAirTime + RunnerCourse::kRecoverSeconds - 0.02;
            Window* w = s.followUp ? nullptr : windowOf(metres, sideMid, sideLate);
            if (w != nullptr && before != nullptr && !before->followUp) {
                w->seconds += (s.left - before->right) / s.pace - RunnerCourse::kAirTime - RunnerCourse::kRecoverSeconds;
                ++w->gaps;
            }
            before = &s;
        }
    }

    Window laneMid;
    Window laneLate;
    bool laneClean = true;
    bool laneCap = true;
    double laneDeepest = 0.0;
    int laneDucks = 0;
    bool laneDucksTight = true;
    bool laneAfterDuck = true;
    // Eight seeds, as the lanes' late tightening is small enough for three to
    // misread it.
    for (unsigned seed = 1; seed <= 8; ++seed) {
        const SeedPin pin(seed);
        LaneCourse course;
        course.start();
        struct Row {
            double near = 0.0;
            double far = 0.0;
            double pace = 0.0;
            double deepestPit = 0.0;
            int lintels = 0;
            bool jump = false;
            bool followUp = false;
        };
        std::map<int, Row> rows;
        for (int f = 0; f < 600 * 60 && !course.over(); ++f) {
            laneFrame(course, course.pilot());
            course.takeEvents();
            std::map<int, Row> now;
            for (const LaneCourse::Obstacle& o : course.obstacles()) {
                Row& r = now[o.row];
                r.near = course.distance() + o.z;
                r.far = std::max(r.far, course.distance() + o.far());
                r.pace = course.speed();
                if (o.kind == LaneCourse::Kind::Pit)
                    r.deepestPit = std::max(r.deepestPit, o.depth);
                r.lintels += o.kind == LaneCourse::Kind::Lintel ? 1 : 0;
                r.jump = r.jump || o.kind == LaneCourse::Kind::Root || o.kind == LaneCourse::Kind::Pit
                         || o.kind == LaneCourse::Kind::Boulder;
                r.followUp = o.followUp;
            }
            for (const auto& entry : now)
                rows.try_emplace(entry.first, entry.second);
        }
        laneClean = laneClean && course.hits() == 0 && !course.over();
        laneCap = laneCap && course.speed() == LaneCourse::kMaxSpeed;
        const Row* before = nullptr;
        for (const auto& entry : rows) {
            const Row& r = entry.second;
            if (r.near > 3000.0)
                laneDeepest = std::max(laneDeepest, r.deepestPit / (r.pace * LaneCourse::kAirTime));
            if (r.followUp && before != nullptr) {
                ++laneDucks;
                const double gap = (r.near - before->far) / r.pace;
                laneDucksTight = laneDucksTight && r.lintels == LaneCourse::kLanes && before->jump
                                 && r.near > LaneCourse::kHardestMetres && gap >= Pacing::kDuckAfterLanding - 0.02
                                 && gap < LaneCourse::kAirTime / 2.0 + LaneCourse::kHardRecoverSeconds;
            }
            // And after it the next row keeps the shortest fair gap.
            if (before != nullptr && before->followUp)
                laneAfterDuck = laneAfterDuck
                                && (r.near - before->far) / r.pace
                                       >= LaneCourse::kAirTime / 2.0 + LaneCourse::kHardRecoverSeconds - 0.02;
            Window* w = r.followUp ? nullptr : windowOf(r.near, laneMid, laneLate);
            if (w != nullptr && before != nullptr && !before->followUp) {
                w->seconds += (r.near - before->far) / r.pace - LaneCourse::kAirTime / 2.0 - LaneCourse::kHardRecoverSeconds;
                ++w->gaps;
            }
            before = &r;
        }
    }
    std::printf("      room above the fair gap: side-on %.2f s at 1600-2000 m, %.2f s past 3000 m; lanes %.2f s and %.2f s\n",
                sideMid.mean(), sideLate.mean(), laneMid.mean(), laneLate.mean());
    check(sideClean && laneClean, "runners: a perfect runner is never hit in ten minutes, in either runner");
    check(sideLate.gaps > 20 && sideLate.mean() < sideMid.mean() * 0.8,
          "ruin runner: obstacles past 3000 m come closer together than at 1600-2000 m");
    check(laneLate.gaps > 20 && laneLate.mean() < laneMid.mean() * 0.92,
          "lane runner: rows past 3000 m come closer together than at 1600-2000 m");
    check(sideCap && laneCap, "runners: in ten minutes the pace reaches its cap, in both, and stops there");
    std::printf("      widest ditch past 3000 m: %.2f of a jump side-on, %.2f in lanes; ducks after a jump: %d and %d\n",
                sideWidest, laneDeepest, sideDucks, laneDucks);
    check(sideWidest > 0.6 && laneDeepest > 0.6 && sideWidest <= Pacing::kWidestShare + 0.01
              && laneDeepest <= Pacing::kWidestShare + 0.01,
          "runners: past 3000 m the ditches widen until the jump must be timed, never past kWidestShare of it");
    check(sideDucks > 5 && sideDucksTight && laneDucks > 5 && laneDucksTight,
          "runners: late on, a jump is now and then followed straight away by a duck, sooner than a fair gap");
    check(sideAfterDuck && laneAfterDuck, "runners: and after that duck the next obstacle keeps the shortest fair gap");

    // The Relaxed pace far into a run, follow-ups and all.
    bool relaxedClean = true;
    {
        const SeedPin pin(4);
        RunnerCourse side;
        side.setRelaxed(true);
        side.start();
        LaneCourse lane;
        lane.setRelaxed(true);
        lane.start();
        for (int f = 0; f < 600 * 60 && !side.over() && !lane.over(); ++f) {
            runnerFrame(side, side.pilot());
            laneFrame(lane, lane.pilot());
            side.takeEvents();
            lane.takeEvents();
        }
        relaxedClean = side.hits() == 0 && lane.hits() == 0 && side.metres() > 3000 && lane.metres() > 3000;
    }
    check(relaxedClean, "runners: at the Relaxed pace a perfect runner is never hit past 3000 m, in either runner");

    // The pace rises more slowly past the cruise, and the cap still leaves an
    // obstacle in view for over a second before it reaches the runner.
    using RC = RunnerCourse;
    const auto gain = [](double from) {
        return Pacing::paceAfter(from, 1.0, RC::kCruiseSpeed, RC::kMaxSpeed, RC::kSpeedGain, RC::kLateSpeedGain) - from;
    };
    const double across = Pacing::paceAfter(RC::kCruiseSpeed - 1.0, 2.0, RC::kCruiseSpeed, RC::kMaxSpeed,
                                            RC::kSpeedGain, RC::kLateSpeedGain);
    check(gain(RC::kCruiseSpeed + 10.0) > 0.0 && gain(RC::kCruiseSpeed + 10.0) < gain(RC::kStartSpeed)
              && across > RC::kCruiseSpeed && across < RC::kCruiseSpeed + RC::kSpeedGain
              && gain(RC::kMaxSpeed) == 0.0,
          "runners: past its cruise the pace still rises, more slowly, and never past its cap");
    check((RunnerCourse::kWidth - RunnerCourse::kRunnerX) / RunnerCourse::kMaxSpeed > 1.0,
          "ruin runner: at the top pace an obstacle is in view for over a second");

    // The waves: the hardness keeps rising, and each breather is easier than
    // the stretch before it.
    bool rising = true;
    for (double m = 1000.0; m < 20000.0; m += 50.0)
        rising = rising && Pacing::rise(m + 50.0, 150.0, 1200.0) > Pacing::rise(m, 150.0, 1200.0);
    bool breathers = true;
    int waves = 0;
    for (double m = 150.0; m < 5000.0; m += 10.0) {
        if (Pacing::breather(m, 150.0) && !Pacing::breather(m - 10.0, 150.0)) {
            ++waves;
            breathers = breathers && Pacing::hardness(m, 150.0, 1200.0) < 0.6 * Pacing::hardness(m - 10.0, 150.0, 1200.0);
        }
    }
    check(rising, "runners: the hardness never stops rising");
    bool calmFarOut = true;
    for (double m = 150.0; m < 50000.0; m += 10.0)
        if (Pacing::breather(m, 150.0))
            calmFarOut = calmFarOut && Pacing::hardness(m, 150.0, 1200.0) <= Pacing::kBreatherMost;
    check(waves > 10 && breathers, "runners: it comes in waves, each ending in an easier breather");
    check(calmFarOut, "runners: a breather stays below the ladder's top however far the run goes");
    // 1400 m and 3200 m lie outside a breather in both courses.
    const bool outside = !Pacing::breather(1400.0, RC::kLadderFromMetres) && !Pacing::breather(3200.0, RC::kLadderFromMetres)
                         && !Pacing::breather(1400.0, LaneCourse::kTwoWideFromMetres)
                         && !Pacing::breather(3200.0, LaneCourse::kTwoWideFromMetres);
    check(outside && RC::hardness(3200.0) > RC::hardness(1400.0) && LaneCourse::hardness(3200.0) > LaneCourse::hardness(1400.0),
          "runners: both courses are harder at 3200 m than at 1400 m");

    // What a hardness past 1 asks for: the full rest and room up the ladder,
    // then less, the rest never under half.
    check(RC::restAt(100.0) == Rhythm::kRestSeconds && RC::restAt(1000.0) == Rhythm::kRestSeconds
              && RC::restAt(3200.0) < Rhythm::kRestSeconds && RC::restAt(40000.0) >= Rhythm::kRestSeconds / 2.0
              && LaneCourse::restAt(3200.0) < Rhythm::kRestSeconds
              && LaneCourse::restAt(40000.0) >= Rhythm::kRestSeconds / 2.0,
          "runners: a hard chunk's rest is whole up the ladder, shorter past it, never under half");
    check(RC::spreadAt(1000.0) == RC::kSpreadSeconds && RC::spreadAt(3200.0) < RC::kSpreadSeconds
              && RC::spreadAt(3200.0) > 0.0 && LaneCourse::spreadAt(3200.0) < LaneCourse::kHardSpreadSeconds
              && LaneCourse::spreadAt(3200.0) > 0.0,
          "runners: past the ladder's top the random room shrinks, never to none");
}

// GHUB-0491: the widest ditch, at the top pace and far into a run, is
// cleared only by a jump begun inside a short window, in both runners. Each
// take-off a step apart is tried on a fresh course with nothing else near.
void runnersWidestDitchNeedsTiming()
{
    constexpr double kStep = 1.0 / 120.0;
    int sideClears = 0;
    int sideTries = 0;
    for (int k = 0; k < 200; ++k) {
        RunnerCourse course;
        course.start();
        RunnerCourse::Obstacle gap;
        gap.kind = RunnerCourse::Kind::Gap;
        gap.x = RunnerCourse::kRunnerX + 400.0;
        gap.width = RunnerCourse::gapWidth(RunnerCourse::kMaxSpeed, 3.0);
        course.layForTest({ gap });
        course.setSpeedForTest(RunnerCourse::kMaxSpeed);
        for (int s = 0; s < k; ++s)
            course.advance(kStep);
        if (course.obstacles().front().x + RunnerCourse::kForgive < RunnerCourse::kRunnerX)
            break;   // past the near edge: no later take-off can be a jump over it
        ++sideTries;
        course.jump();
        for (int s = 0; s < 300 && course.obstacles().front().right() > RunnerCourse::kRunnerX - 40.0; ++s)
            course.advance(kStep);
        sideClears += course.hits() == 0 ? 1 : 0;
    }
    int laneClears = 0;
    int laneTries = 0;
    for (int k = 0; k < 200; ++k) {
        LaneCourse course;
        course.start();
        LaneCourse::Obstacle pit;
        pit.kind = LaneCourse::Kind::Pit;
        pit.lane = 1;
        pit.z = 10.0;
        pit.depth = LaneCourse::pitDepth(LaneCourse::kMaxSpeed, 3.0);
        course.layForTest({ pit });
        course.setSpeedForTest(LaneCourse::kMaxSpeed);
        for (int s = 0; s < k; ++s)
            course.advance(kStep);
        if (course.obstacles().front().z < 0.0)
            break;
        ++laneTries;
        course.jump();
        for (int s = 0; s < 300 && course.obstacles().front().far() > -1.0; ++s)
            course.advance(kStep);
        laneClears += course.hits() == 0 ? 1 : 0;
    }
    std::printf("      widest ditch at the top pace: side-on %d of %d take-offs clear (%.2f s), lanes %d of %d (%.2f s)\n",
                sideClears, sideTries, sideClears * kStep, laneClears, laneTries, laneClears * kStep);
    check(sideClears * kStep >= 0.15 && sideClears * kStep <= 0.4 && laneClears * kStep >= 0.15
              && laneClears * kStep <= 0.4,
          "runners: the widest ditch leaves a take-off window of 0.15 to 0.4 s, in both");

    // At every pace and hardness, never past kWidestShare of one jump.
    bool within = true;
    for (double h : { 0.0, 1.0, 1.5, 2.0, 3.0, 10.0 }) {
        for (double v = RunnerCourse::kStartSpeed; v <= RunnerCourse::kMaxSpeed; v += 5.0)
            within = within && RunnerCourse::gapWidth(v, h) <= Pacing::kWidestShare * v * RunnerCourse::kAirTime + 1e-9;
        for (double v = LaneCourse::kStartSpeed; v <= LaneCourse::kMaxSpeed; v += 0.25)
            within = within && LaneCourse::pitDepth(v, h) <= Pacing::kWidestShare * v * LaneCourse::kAirTime + 1e-9;
    }
    check(within, "runners: at every pace and hardness a ditch is at most kWidestShare of one jump");
}

// GHUB-0491: a lane ledge is a dais. A jump timed onto it lands on top, and
// the runner drops off its far end or its side unhurt; its face, met on the
// path, knocks like a block.
void laneLedgesAreDaises()
{
    using L = LaneCourse;
    const auto daisAhead = [](L& course, double top) {
        course.start();
        L::Ledge l;
        l.lane = 1;
        l.z = 8.0;
        l.depth = 12.0;
        l.top = top;
        course.setLedgesForTest({ l });
        course.layForTest({});
        course.setSpeedForTest(L::kCruiseSpeed);
    };
    bool landsBoth = true;
    bool offEnd = true;
    for (double top : { L::kLedgeLow, L::kLedgeHigh }) {
        L course;
        daisAhead(course, top);
        for (int f = 0; f < 120 && !course.onLedge(); ++f) {
            const L::Ledge& l = course.ledges().front();
            laneFrame(course, { 0, !course.airborne() && l.z + L::kLedgeLanding <= course.speed() * L::secondsOnto(top), false });
        }
        landsBoth = landsBoth && course.onLedge() && std::abs(course.height() - top) < 1e-9
                    && course.floorBelow() == top && course.hits() == 0;
        for (int f = 0; f < 3 * 60 && (course.onLedge() || course.airborne()); ++f)
            laneFrame(course, {});
        offEnd = offEnd && !course.onLedge() && course.height() == 0.0 && course.hits() == 0;
    }
    check(landsBoth, "lane runner: a jump timed onto a ledge lands on top, at either height");
    check(offEnd, "lane runner: and off its far end the runner comes down to the path unhurt");

    L side;
    daisAhead(side, L::kLedgeHigh);
    for (int f = 0; f < 120 && !side.onLedge(); ++f) {
        const L::Ledge& l = side.ledges().front();
        laneFrame(side, { 0, !side.airborne() && l.z + L::kLedgeLanding <= side.speed() * L::secondsOnto(l.top), false });
    }
    laneFrame(side, { 1, false, false });
    for (int f = 0; f < 60 && (side.onLedge() || side.airborne()); ++f)
        laneFrame(side, {});
    check(!side.onLedge() && side.height() == 0.0 && side.targetLane() == 2 && side.hits() == 0,
          "lane runner: changing lane off a ledge's side drops the runner to the path unhurt");

    L face;
    daisAhead(face, L::kLedgeLow);
    for (int f = 0; f < 60 && face.hits() == 0; ++f)
        laneFrame(face, {});
    check(face.hits() == 1 && face.ledges().front().spent,
          "lane runner: running into a ledge's face knocks, as a block does");
}

void lanePilotIsNeverHit()
{
    bool clean = true;
    bool everyKind = true;
    bool wideRows = true;
    bool topPace = true;
    bool scoreAddsUp = true;
    bool wayThrough = true;
    bool ledges = true;
    for (unsigned seed = 1; seed <= 6; ++seed) {
        pinDealSeed(seed);
        LaneCourse course;
        course.start();
        std::set<int> kinds;
        std::set<int> ledgeHeights;
        std::set<int> widths;
        // Each ledge by its depth, which is drawn at random: those passed by
        // and those ridden.
        std::set<long> passed;
        std::set<long> ridden;
        int paid = 0;
        for (int f = 0; f < 240 * 60 && !course.over(); ++f) {
            laneFrame(course, course.pilot());
            if (course.onLedge())
                ledgeHeights.insert(int(std::lround(course.height() * 100.0)));
            for (const LaneCourse::Ledge& l : course.ledges()) {
                const long key = std::lround(l.depth * 1000.0);
                if (l.far() < 0.0)
                    passed.insert(key);
                else if (course.onLedge() && l.z <= 0.0 && std::abs(l.lane - course.lane()) < 0.5)
                    ridden.insert(key);
            }
            std::map<int, std::vector<const LaneCourse::Obstacle*>> rows;
            for (const LaneCourse::Obstacle& o : course.obstacles()) {
                kinds.insert(int(o.kind));
                rows[o.row].push_back(&o);
            }
            for (const auto& row : rows) {
                const auto& members = row.second;
                widths.insert(int(members.size()));
                const bool full = int(members.size()) == LaneCourse::kLanes;
                const bool anyBlock = std::any_of(members.begin(), members.end(), [](const auto* o) {
                    return o->kind == LaneCourse::Kind::Block || o->kind == LaneCourse::Kind::Slider;
                });
                wayThrough = wayThrough && !(full && anyBlock);
            }
            for (const LaneCourse::Event& e : course.takeEvents())
                if (e.kind == LaneCourse::EventKind::Coin || e.kind == LaneCourse::EventKind::NearMiss)
                    paid += e.value;
        }
        std::printf("      seed %u: %d m, %d coins, %d hits, pace %.1f, ledges at %zu heights\n", seed,
                    course.metres(), course.coinsTaken(), course.hits(), course.speed(), ledgeHeights.size());
        ledges = ledges && ledgeHeights.size() == 2 && !passed.empty()
                 && std::includes(ridden.begin(), ridden.end(), passed.begin(), passed.end());
        clean = clean && course.hits() == 0 && !course.over();
        everyKind = everyKind && kinds.size() == 9;
        wideRows = wideRows && widths.count(2) == 1 && widths.count(3) == 1;
        topPace = topPace && course.speed() > LaneCourse::kCruiseSpeed && course.speed() < LaneCourse::kMaxSpeed;
        scoreAddsUp = scoreAddsUp && course.coinsTaken() > 0 && paid >= course.coinsTaken() * RunnerCourse::kCoinPoints
                      && course.score() == course.metres() + paid;
    }
    unpinDealSeed();
    check(clean, "lane runner: a perfect runner is never hit, on any seed, for four minutes");
    check(ledges, "lane runner: and rides every ledge it passes, at both heights (GHUB-0491)");
    check(everyKind, "lane runner: and meets roots, lintels, blocks, pits, boulders, sliding blocks, logs, vines and cracked tiles");
    check(wideRows, "lane runner: rows come one, two and three lanes wide");
    check(wayThrough, "lane runner: and a full row never holds a block, so there is always a way through");
    check(topPace, "lane runner: in four minutes the pace rises past its cruise, short of its cap");
    check(scoreAddsUp, "lane runner: the score is the metres plus what each coin and near miss paid, as side-on");

    bool pitsJumpable = true;
    for (double v = LaneCourse::kStartSpeed; v <= LaneCourse::kMaxSpeed; v += 0.5)
        pitsJumpable = pitsJumpable && LaneCourse::pitDepth(v) < 0.6 * v * LaneCourse::kAirTime;
    check(pitsJumpable, "lane runner: every pit is well short of one jump long");
}

void laneHitsCostHearts()
{
    // Nobody at the keys: the first block costs a heart, and the run goes on
    // until the third.
    pinDealSeed(2);
    LaneCourse course;
    unpinDealSeed();
    course.start();
    bool firstHitRight = false;
    bool safeAfterHit = true;
    while (!course.over() && course.runSeconds() < 300.0) {
        course.advance(1.0 / 60.0);
        if (laneSaw(course.takeEvents(), LaneCourse::EventKind::Hit) && course.hits() == 1) {
            firstHitRight = course.hearts() == LaneCourse::kHearts - 1
                            && course.hurtLeft() > LaneCourse::kHurtSeconds - 1.0 / 60.0
                            && course.phase() == LaneCourse::Phase::Running;
            const int hits = course.hits();
            course.advance(LaneCourse::kHurtSeconds - 0.05);
            safeAfterHit = course.hits() == hits;
            course.takeEvents();
        }
    }
    check(firstHitRight, "lane runner: a hit costs one heart and the run goes on");
    check(safeAfterHit, "lane runner: with a moment's safety after it");
    check(course.over() && course.hearts() == 0 && course.hits() == LaneCourse::kHearts,
          "lane runner: the third hit ends the run");
    const int score = course.score();
    course.advance(2.0);
    check(!course.jump() && !course.steer(1) && course.score() == score,
          "lane runner: a finished run stays finished");

    // The pilot, but never jumping a pit: the first pit swallows the runner,
    // who scrambles out a heart down and runs on.
    pinDealSeed(4);
    LaneCourse pits;
    unpinDealSeed();
    pits.start();
    bool fell = false;
    bool ranOn = false;
    while (!pits.over() && pits.runSeconds() < 200.0 && !ranOn) {
        LaneCourse::Input in = pits.pilot();
        for (const LaneCourse::Obstacle& o : pits.obstacles())
            if (o.kind == LaneCourse::Kind::Pit && o.lane == pits.targetLane() && o.far() > 0.0
                && o.z < 8.0)
                in.jump = false;
        laneFrame(pits, in);
        if (!fell && laneSaw(pits.takeEvents(), LaneCourse::EventKind::Fell))
            fell = pits.hearts() == LaneCourse::kHearts - 1 && pits.perks().guardianStep() == 1;
        if (fell && !pits.airborne())
            ranOn = pits.phase() == LaneCourse::Phase::Running && pits.height() == 0.0;
    }
    check(fell, "lane runner: a pit costs a heart and brings the guardian closer");
    check(ranOn, "lane runner: and the runner scrambles out and runs on");
}


// GHUB-0419: Lanes' pick-ups.
LaneCourse::Pickup lanePickupAtFeet(RunPerks::Power power)
{
    LaneCourse::Pickup u;
    u.power = power;
    u.lane = 1;
    u.z = 0.3;
    return u;
}

void lanePickupsWork()
{
    section("Ruin Runner, three lanes: pick-ups");
    const SeedPin pin(1);
    using Power = RunPerks::Power;
    using Kind = LaneCourse::EventKind;

    {
        LaneCourse course;
        course.start();
        LaneCourse::Obstacle block;
        block.kind = LaneCourse::Kind::Block;
        block.lane = 1;
        block.z = 4.0;
        block.depth = LaneCourse::kBlockDepth;
        block.row = 900;
        LaneCourse::Obstacle second = block;
        second.z = 16.0;
        second.row = 901;
        course.layForTest({ block, second }, {}, { lanePickupAtFeet(Power::Shield) });
        bool picked = false;
        bool shielded = false;
        for (int f = 0; f < 4 * 60 && course.distance() < 20.0; ++f) {
            laneFrame(course, {});
            for (const LaneCourse::Event& e : course.takeEvents()) {
                picked = picked || (e.kind == Kind::PickedUp && e.value == int(Power::Shield));
                shielded = shielded || (e.kind == Kind::ShieldBroke && course.hearts() == LaneCourse::kHearts);
            }
        }
        check(picked, "lane runner: running over a shield takes it");
        check(shielded, "lane runner: the shield takes the next knock, and no heart goes");
        check(course.hits() == 1 && course.hearts() == LaneCourse::kHearts - 1,
              "lane runner: and the knock after that costs a heart again");
    }

    {
        const auto run = [](bool magnet) {
            LaneCourse course;
            course.start();
            const LaneCourse::Coin aside { 0, 6.0 };
            std::vector<LaneCourse::Pickup> pickups;
            if (magnet)
                pickups.push_back(lanePickupAtFeet(Power::Magnet));
            course.layForTest({}, { aside }, pickups);
            for (int f = 0; f < 2 * 60; ++f)
                laneFrame(course, {});
            return course.coinsTaken();
        };
        check(run(false) == 0, "lane runner: a coin in the next lane is passed by");
        check(run(true) == 1, "lane runner: until a magnet draws it in");
    }

    {
        LaneCourse course;
        course.start();
        course.layForTest({}, { LaneCourse::Coin { 1, 4.0 } }, { lanePickupAtFeet(Power::Double) });
        int paid = 0;
        for (int f = 0; f < 2 * 60; ++f) {
            laneFrame(course, {});
            for (const LaneCourse::Event& e : course.takeEvents())
                if (e.kind == Kind::Coin)
                    paid += e.value;
        }
        check(paid == 2 * RunnerCourse::kCoinPoints && course.score() == course.metres() + paid,
              "lane runner: with a double on, a coin pays twice and the metres count once");
    }
}

// Each pick-up lies in a lane the next row leaves open, clear of every
// obstacle in its lane, so taking it is the move that row asks for anyway.
void lanePickupsAreLaidSafely()
{
    bool safe = true;
    bool enough = true;
    bool clean = true;
    std::set<int> powers;
    for (unsigned seed = 1; seed <= 3; ++seed) {
        pinDealSeed(seed);
        LaneCourse course;
        course.start();
        std::set<long long> seen;
        for (int f = 0; f < 240 * 60 && !course.over(); ++f) {
            laneFrame(course, course.pilot());
            course.takeEvents();
            for (const LaneCourse::Pickup& u : course.pickups()) {
                if (!seen.insert(std::llround((course.distance() + u.z) * 10.0)).second)
                    continue;
                powers.insert(int(u.power));
                // The first row beyond it, and anything in its lane near it.
                int nextRow = -1;
                double nextZ = 1e9;
                for (const LaneCourse::Obstacle& o : course.obstacles())
                    if (o.z > u.z && o.z < nextZ) {
                        nextZ = o.z;
                        nextRow = o.row;
                    }
                for (const LaneCourse::Obstacle& o : course.obstacles()) {
                    const bool blocks = o.lane == u.lane
                                        && (o.row == nextRow || (o.z - 0.5 <= u.z && u.z <= o.far() + 0.5));
                    if (blocks)
                        std::printf("      seed %u: a pick-up at %.1f in lane %d meets an obstacle at %.1f\n", seed,
                                    u.z, u.lane, o.z);
                    safe = safe && !blocks;
                }
            }
        }
        std::printf("      seed %u: %zu pick-ups, %d hits\n", seed, seen.size(), course.hits());
        enough = enough && seen.size() >= 3;
        clean = clean && course.hits() == 0;
    }
    unpinDealSeed();
    check(enough, "lane runner: a four-minute run lays several pick-ups");
    check(powers.size() == size_t(RunPerks::kPowers), "lane runner: of every kind");
    check(safe, "lane runner: each lies in a lane the next row leaves open");
    check(clean, "lane runner: and the perfect runner is still never hit");
}


// GHUB-0420: Lanes' near misses and multiplier.
struct LaneNearTrial {
    bool near = false;
    bool hit = false;
};

// Nobody at the keys until the obstacle's near face is `startAhead` metres
// off, then one move: a step aside for a block, a jump for a root.
LaneNearTrial laneNearTrial(LaneCourse::Kind kind, double startAhead)
{
    LaneCourse course;
    course.start();
    LaneCourse::Obstacle o;
    o.kind = kind;
    o.lane = 1;
    o.z = 12.0;
    o.depth = kind == LaneCourse::Kind::Block ? LaneCourse::kBlockDepth : LaneCourse::kRootDepth;
    o.row = 900;
    course.layForTest({ o });
    LaneNearTrial out;
    bool acted = false;
    for (int f = 0; f < 3 * 60 && !course.obstacles().empty(); ++f) {
        LaneCourse::Input in;
        if (!acted && course.obstacles().front().z <= startAhead) {
            acted = true;
            in.steer = kind == LaneCourse::Kind::Block ? 1 : 0;
            in.jump = kind != LaneCourse::Kind::Block;
        }
        laneFrame(course, in);
        for (const LaneCourse::Event& e : course.takeEvents())
            out.near = out.near || e.kind == LaneCourse::EventKind::NearMiss;
        if (course.obstacles().front().far() < -3.0)
            break;
    }
    out.hit = course.hits() > 0;
    return out;
}

void laneNearMissesAreHonest()
{
    section("Ruin Runner, three lanes: near misses and the multiplier");
    const double v = LaneCourse::kStartSpeed;
    struct Case {
        LaneCourse::Kind kind;
        const char* name;
        double pilotAt;
    };
    const Case cases[] = {
        { LaneCourse::Kind::Block, "block", 8.0 },
        { LaneCourse::Kind::Root, "root", LaneCourse::jumpLead(v) - LaneCourse::kRootDepth / 2.0 },
    };
    for (const Case& c : cases) {
        bool someNear = false;
        bool neverWithHit = true;
        for (double at = -0.5; at <= 6.0; at += 0.05) {
            const LaneNearTrial t = laneNearTrial(c.kind, at);
            someNear = someNear || (t.near && !t.hit);
            neverWithHit = neverWithHit && !(t.near && t.hit);
        }
        const LaneNearTrial pilot = laneNearTrial(c.kind, c.pilotAt);
        check(someNear, (std::string("lane runner: a close shave past a ") + c.name + " pays a near miss").c_str());
        check(neverWithHit, (std::string("lane runner: and a ") + c.name + " that cost a heart never pays one").c_str());
        check(!pilot.near && !pilot.hit,
              (std::string("lane runner: the perfect runner's wide clearance of a ") + c.name + " pays none").c_str());
    }

    // The multiplier: ten coins in a row raise it, a hit puts it back.
    const SeedPin pin(1);
    LaneCourse course;
    course.start();
    std::vector<LaneCourse::Coin> coins;
    for (int i = 0; i < RunPerks::kChainCoins + 1; ++i)
        coins.push_back({ 1, 2.0 + i * LaneCourse::kCoinPitch });
    LaneCourse::Obstacle block;
    block.kind = LaneCourse::Kind::Block;
    block.lane = 1;
    block.z = 2.0 + (RunPerks::kChainCoins + 2) * LaneCourse::kCoinPitch;
    block.depth = LaneCourse::kBlockDepth;
    block.row = 900;
    course.layForTest({ block }, coins);
    int risenTo = 0;
    int lastCoin = 0;
    bool fellBack = false;
    for (int f = 0; f < 6 * 60 && !fellBack; ++f) {
        laneFrame(course, {});
        for (const LaneCourse::Event& e : course.takeEvents()) {
            if (e.kind == LaneCourse::EventKind::Multiplier)
                risenTo = e.value;
            if (e.kind == LaneCourse::EventKind::Coin)
                lastCoin = e.value;
            if (e.kind == LaneCourse::EventKind::Hit)
                fellBack = course.perks().multiplier() == 1;
        }
    }
    check(risenTo == 2, "lane runner: ten coins in a row raise the multiplier to two");
    check(lastCoin == 2 * RunnerCourse::kCoinPoints, "lane runner: and the next coin pays twice");
    check(fellBack, "lane runner: a hit puts the multiplier back to one");
}

// ----------------------------------------------------------------------------
// Ruin Runner: rare gems on a risky line (GHUB-0425)
// ----------------------------------------------------------------------------

struct GemTrial {
    bool taken = false;
    bool found = false;
    bool lost = false;
    bool hit = false;
};

// One obstacle carrying a gem, at `pace`, and one jump when its near edge is
// `startAhead` from the runner's front; no jump when startAhead is below 0.
GemTrial runnerGemTrial(RunnerCourse::Kind kind, double pace, double startAhead)
{
    RunnerCourse course;
    course.start();
    course.setSpeedForTest(pace);
    RunnerCourse::Obstacle o;
    o.kind = kind;
    o.width = kind == RunnerCourse::Kind::Root ? RunnerCourse::kRootWidth : RunnerCourse::kStoneWidth;
    o.x = RunnerCourse::kRunnerX + RunnerCourse::kRunnerHalfWidth + 260.0;
    o.gem = 1;
    course.layForTest({ o });
    GemTrial out;
    bool acted = startAhead < 0.0;
    for (int f = 0; f < 3 * 60 && !course.obstacles().empty(); ++f) {
        const double ahead = course.obstacles().front().x - RunnerCourse::kRunnerX - RunnerCourse::kRunnerHalfWidth;
        RunnerCourse::Input in;
        if (!acted && ahead <= startAhead) {
            acted = true;
            in.jump = true;
        }
        runnerFrame(course, in);
        for (const RunnerCourse::Event& e : course.takeEvents()) {
            out.taken = out.taken || e.kind == RunnerCourse::EventKind::GemTaken;
            out.found = out.found || e.kind == RunnerCourse::EventKind::GemFound;
            out.lost = out.lost || e.kind == RunnerCourse::EventKind::GemLost;
        }
        if (course.obstacles().front().right() < -40.0)
            break;
    }
    out.hit = course.hits() > 0;
    return out;
}

GemTrial laneGemTrial(double pace, double startAhead)
{
    LaneCourse course;
    course.start();
    course.setSpeedForTest(pace);
    LaneCourse::Obstacle o;
    o.kind = LaneCourse::Kind::Root;
    o.lane = 1;
    o.z = 20.0;
    o.depth = LaneCourse::kRootDepth;
    o.row = 900;
    o.gem = 2;
    course.layForTest({ o });
    GemTrial out;
    bool acted = startAhead < 0.0;
    for (int f = 0; f < 4 * 60 && !course.obstacles().empty(); ++f) {
        LaneCourse::Input in;
        if (!acted && course.obstacles().front().z <= startAhead) {
            acted = true;
            in.jump = true;
        }
        laneFrame(course, in);
        for (const LaneCourse::Event& e : course.takeEvents()) {
            out.taken = out.taken || e.kind == LaneCourse::EventKind::GemTaken;
            out.found = out.found || e.kind == LaneCourse::EventKind::GemFound;
            out.lost = out.lost || e.kind == LaneCourse::EventKind::GemLost;
        }
        if (course.obstacles().front().far() < -3.0)
            break;
    }
    out.hit = course.hits() > 0;
    return out;
}

void runnersHideGems()
{
    section("Ruin Runner: gems");
    {
        LaneCourse course;
        course.start();
        LaneCourse::Obstacle root;
        root.kind = LaneCourse::Kind::Root;
        root.lane = 1;
        root.z = 1.1;
        root.depth = LaneCourse::kRootDepth;
        root.gem = 1;
        course.layForTest({ root });
        laneFrame(course, { .steer = 1 });
        for (int frame = 0; frame < 60; ++frame)
            laneFrame(course, {});
        check(course.hits() == 0 && course.gemsFound() == 0,
              "gems: steering clear without jumping earns no gem");
    }

    // At every pace a jump begun late finds the gem and clears; the jump the
    // perfect runner makes passes over it at the top pace; running straight
    // in takes it into a knock and loses it; and no gem is ever found with
    // a knock.
    bool reachable = true;
    bool honest = true;
    bool runInLoses = true;
    bool pilotPasses = true;
    for (const RunnerCourse::Kind kind : { RunnerCourse::Kind::Root, RunnerCourse::Kind::Stone }) {
        for (const double pace : { RunnerCourse::kStartSpeed, RunnerCourse::kRelaxedMaxSpeed, RunnerCourse::kMaxSpeed }) {
            int windows = 0;
            for (double lead = 0.0; lead <= 160.0; lead += 1.0) {
                const GemTrial t = runnerGemTrial(kind, pace, lead);
                honest = honest && !(t.found && t.hit) && !(t.found && t.lost);
                windows += t.found && !t.hit ? 1 : 0;
            }
            reachable = reachable && windows > 0;
            const GemTrial in = runnerGemTrial(kind, pace, -1.0);
            runInLoses = runInLoses && in.hit && !in.found;
            const double width = kind == RunnerCourse::Kind::Root ? RunnerCourse::kRootWidth : RunnerCourse::kStoneWidth;
            const double pilotLead = RunnerCourse::jumpLead(pace) - width / 2.0 - RunnerCourse::kRunnerHalfWidth;
            const GemTrial pilot = runnerGemTrial(kind, pace, pilotLead);
            std::printf("      ruin runner, %s at %.0f: %d late jumps find it; the pilot's %s\n",
                        kind == RunnerCourse::Kind::Root ? "root" : "stone", pace, windows,
                        pilot.taken ? "takes it" : "passes over");
            if (pace == RunnerCourse::kMaxSpeed)
                pilotPasses = pilotPasses && !pilot.taken && !pilot.hit;
        }
    }
    check(reachable, "gems: ruin runner, a late jump finds a gem and clears, at every pace");
    check(honest, "gems: ruin runner, a gem is never found with a knock");
    check(runInLoses, "gems: ruin runner, running straight in loses the gem to the knock");
    check(pilotPasses, "gems: ruin runner, the jump on time passes over the gem at the top pace");

    bool laneReachable = true;
    bool laneHonest = true;
    bool laneRunInLoses = true;
    bool lanePilotPasses = true;
    for (const double pace : { LaneCourse::kStartSpeed, LaneCourse::kRelaxedMaxSpeed, LaneCourse::kMaxSpeed }) {
        int windows = 0;
        for (double lead = 0.0; lead <= 8.0; lead += 0.05) {
            const GemTrial t = laneGemTrial(pace, lead);
            laneHonest = laneHonest && !(t.found && t.hit) && !(t.found && t.lost);
            windows += t.found && !t.hit ? 1 : 0;
        }
        laneReachable = laneReachable && windows > 0;
        const GemTrial in = laneGemTrial(pace, -1.0);
        laneRunInLoses = laneRunInLoses && in.hit && !in.found;
        const GemTrial pilot = laneGemTrial(pace, LaneCourse::jumpLead(pace) - LaneCourse::kRootDepth / 2.0);
        std::printf("      lane runner, root at %.1f: %d late jumps find it; the pilot's %s\n", pace, windows,
                    pilot.taken ? "takes it" : "passes over");
        if (pace == LaneCourse::kMaxSpeed)
            lanePilotPasses = lanePilotPasses && !pilot.taken && !pilot.hit;
    }
    check(laneReachable, "gems: lane runner, a late jump finds a gem and clears, at every pace");
    check(laneHonest, "gems: lane runner, a gem is never found with a knock");
    check(laneRunInLoses, "gems: lane runner, running straight in loses the gem to the knock");
    check(lanePilotPasses, "gems: lane runner, the jump on time passes over the gem at the top pace");

    // Rare: a few a run, on roots and stones only, of every shape, and the
    // course around them as fair as ever.
    bool fewSide = true;
    bool fewLanes = true;
    bool onJumpables = true;
    bool clean = true;
    std::set<int> shapes;
    for (unsigned seed = 1; seed <= 6; ++seed) {
        const SeedPin pin(seed);
        RunnerCourse side;
        LaneCourse lanes;
        side.start();
        lanes.start();
        std::set<long long> sideGems;
        std::set<long long> laneGems;
        int sideObstacles = 0;
        std::set<long long> sideSeen;
        for (int f = 0; f < 240 * 60; ++f) {
            runnerFrame(side, side.pilot());
            laneFrame(lanes, lanes.pilot());
            side.takeEvents();
            lanes.takeEvents();
            for (const RunnerCourse::Obstacle& o : side.obstacles()) {
                const long long at = std::llround(side.distance() + o.x);
                sideObstacles += sideSeen.insert(at).second ? 1 : 0;
                if (o.gem < 0)
                    continue;
                sideGems.insert(at);
                shapes.insert(o.gem);
                onJumpables = onJumpables && (o.kind == RunnerCourse::Kind::Root || o.kind == RunnerCourse::Kind::Stone);
            }
            for (const LaneCourse::Obstacle& o : lanes.obstacles()) {
                if (o.gem < 0)
                    continue;
                laneGems.insert(std::llround((lanes.distance() + o.z) * 10.0));
                shapes.insert(o.gem);
                onJumpables = onJumpables && o.kind == LaneCourse::Kind::Root;
            }
        }
        std::printf("      seed %u: %zu gems side-on among %d obstacles, %zu in lanes\n", seed, sideGems.size(),
                    sideObstacles, laneGems.size());
        fewSide = fewSide && sideGems.size() >= 2 && int(sideGems.size()) * 15 < sideObstacles;
        fewLanes = fewLanes && laneGems.size() >= 2 && laneGems.size() <= 12;
        clean = clean && side.hits() == 0 && lanes.hits() == 0;
    }
    check(fewSide && fewLanes, "gems: a few a run, rare among the obstacles, in both runners");
    check(onJumpables, "gems: only on what is jumped: roots and stones side-on, roots in lanes");
    check(shapes.size() == size_t(RunnerCourse::kGemShapes), "gems: of every shape");
    check(clean, "gems: and the perfect runner is still never hit");
}

// ----------------------------------------------------------------------------
// Ruin Runner: obstacles in learnable rhythms (GHUB-0423)
// ----------------------------------------------------------------------------

void rhythmLadder()
{
    section("Ruin Runner: rhythms");
    using Rhythm::Tier;
    bool shaped = true;
    std::set<int> tiers;
    for (const Rhythm::Chunk& c : Rhythm::chunks()) {
        tiers.insert(int(c.tier));
        shaped = shaped && c.count >= 1 && c.count <= Rhythm::kMostInChunk;
        for (int i = 0; i + 1 < c.count; ++i)
            shaped = shaped && c.beats[size_t(i)] >= 0.0 && c.beats[size_t(i)] <= 1.0;
    }
    check(shaped, "rhythm: every chunk lays one to four obstacles, each beat within the course's spread");
    check(tiers.size() == 3, "rhythm: the chunks run from easy through middling to hard");

    // The ladder: only easy chunks at first, hard ones more often the harder.
    const auto shares = [](double hardness) {
        std::mt19937 rng(7);
        std::array<int, 3> n {};
        for (int i = 0; i < 3000; ++i)
            ++n[size_t(Rhythm::chunks()[size_t(Rhythm::pick(hardness, rng))].tier)];
        return n;
    };
    const auto start = shares(0.0);
    const auto middle = shares(0.3);
    const auto top = shares(1.0);
    std::printf("      easy/middling/hard of 3000: at 0 %d/%d/%d, at 0.3 %d/%d/%d, at 1 %d/%d/%d\n", start[0], start[1],
                start[2], middle[0], middle[1], middle[2], top[0], top[1], top[2]);
    check(start[1] == 0 && start[2] == 0, "rhythm: an easy stretch lays easy chunks only");
    check(middle[1] > 0 && middle[2] == 0, "rhythm: middling chunks join before hard ones");
    check(top[2] > 1200 && top[2] > top[0], "rhythm: at the ladder's top, hard chunks are the likeliest");
    const auto past = shares(2.0);
    check(past[2] > top[2], "rhythm: past the ladder's top, hard chunks grow likelier still");
}

// GHUB-0487: new kinds of obstacle arrive one at a time, each first met
// alone with a rest either side, none before its distance, and mixed in after.
void runnersMeetNewKinds()
{
    section("Ruin Runners: new kinds of obstacle");
    using C = RunnerCourse;
    struct Seen {
        C::Kind kind;
        double left = 0.0;   // on the course, not the screen
        double right = 0.0;
        double pace = 0.0;
        int chunk = 0;
    };
    bool clean = true;
    bool notEarly = true;
    bool alone = true;
    bool restBefore = true;
    bool restAfter = true;
    bool mixedIn = true;
    const double rest = C::kAirTime + C::kRecoverSeconds + Rhythm::kRestSeconds;
    for (unsigned seed = 1; seed <= 6; ++seed) {
        const SeedPin pin(seed);
        C course;
        course.start();
        std::map<long long, Seen> seen;
        for (int f = 0; f < 200 * 60 && !course.over(); ++f) {
            runnerFrame(course, course.pilot());
            course.takeEvents();
            for (const C::Obstacle& o : course.obstacles())
                if (!o.followUp)
                    seen.try_emplace(std::llround(course.distance() + o.x),
                                     Seen { o.kind, course.distance() + o.x, course.distance() + o.right(),
                                            course.paceAhead(o.x - C::kRunnerX), o.chunk });
        }
        clean = clean && course.hits() == 0 && !course.over();
        std::vector<const Seen*> order;
        for (const auto& entry : seen)
            order.push_back(&entry.second);
        for (const auto& [kind, from] : { std::pair { C::Kind::Boulder, C::kBoulderFromMetres },
                                          std::pair { C::Kind::Crumble, C::kCrumbleFromMetres } }) {
            const auto first = std::find_if(order.begin(), order.end(), [kind](const Seen* s) { return s->kind == kind; });
            if (first == order.end() || first == order.begin() || first + 1 == order.end()) {
                mixedIn = false;
                continue;
            }
            const Seen& s = **first;
            notEarly = notEarly && (s.left - C::kRunnerX) / C::kUnitsPerMetre >= from;
            alone = alone && (*(first - 1))->chunk != s.chunk && (*(first + 1))->chunk != s.chunk;
            restBefore = restBefore && s.left - (*(first - 1))->right >= s.pace * rest - 1.0;
            restAfter = restAfter && (*(first + 1))->left - s.right >= s.pace * rest - 1.0;
            mixedIn = mixedIn && std::count_if(first + 1, order.end(), [kind](const Seen* o) { return o->kind == kind; }) > 0;
        }
    }
    check(clean, "ruin runner: a perfect runner is never hit by the new kinds, on any seed");
    check(notEarly, "ruin runner: no boulder or crumbling floor comes before its distance");
    check(alone, "ruin runner: each is first met alone, in a chunk of its own");
    check(restBefore && restAfter, "ruin runner: with a rest before it and after it");
    check(mixedIn, "ruin runner: and comes again, mixed in, later in the run");

    // A boulder closes faster than the ground, and reaches the runner when a
    // still obstacle at its x would.
    {
        C course;
        C::Obstacle b;
        b.kind = C::Kind::Boulder;
        b.width = C::kBoulderSize;
        b.x = C::kRunnerX + 300.0;
        course.layForTest({ b });
        course.start();
        const double before = C::liveX(course.obstacles().front());
        course.advance(0.5);
        const double moved = before - C::liveX(course.obstacles().front());
        const double ground = 300.0 - (course.obstacles().front().x - C::kRunnerX);
        check(std::abs(moved - ground * (1.0 + C::kRollShare)) < 1.0 && before > b.x,
              "ruin runner: a boulder rolls at the runner faster than the ground comes");
        C::Obstacle atRunner = b;
        atRunner.x = C::kRunnerX - C::kBoulderSize / 2.0;
        check(std::abs(C::liveX(atRunner) - atRunner.x) < 1e-9, "ruin runner: and is where its x says when it arrives");
    }
    // Every take-off a frame apart against a lone boulder: a window of them
    // clears it at every pace, not only the pilot's.
    double narrowest = 1.0;
    for (const double v : { C::kStartSpeed, C::kRelaxedMaxSpeed, C::kMaxSpeed }) {
        int clears = 0;
        for (int wait = 0; wait < 60; ++wait) {
            C course;
            C::Obstacle b;
            b.kind = C::Kind::Boulder;
            b.width = C::kBoulderSize;
            b.x = C::kRunnerX + v * 1.0;
            course.layForTest({ b });
            course.start();
            course.setSpeedForTest(v);
            for (int f = 0; f < 150; ++f) {
                runnerFrame(course, { f == wait, false });
                course.setSpeedForTest(v);
            }
            clears += course.hits() == 0 ? 1 : 0;
        }
        narrowest = std::min(narrowest, clears / 60.0);
    }
    std::printf("      narrowest boulder take-off window: %.2f s\n", narrowest);
    check(narrowest >= 0.25, "ruin runner: a boulder is cleared by a take-off window of a quarter second or more, at every pace");

    // A crumbling floor: stood on too long it gives way; one jump begun on it
    // within kCrumbleSeconds clears it, at every pace.
    {
        C course;
        C::Obstacle f;
        f.kind = C::Kind::Crumble;
        f.width = C::crumbleWidth(C::kStartSpeed);
        f.x = C::kRunnerX - 20.0;
        course.layForTest({ f });
        course.start();
        course.takeEvents();
        for (int i = 0; i < 40; ++i)
            runnerFrame(course, {});
        check(course.hits() == 1 && runnerSaw(course.takeEvents(), C::EventKind::Fell),
              "ruin runner: standing on a crumbling floor too long costs a heart");
    }
    bool hopsClear = true;
    bool lateFalls = true;
    for (const double v : { C::kStartSpeed, C::kRelaxedMaxSpeed, C::kMaxSpeed }) {
        for (double wait = 0.0; wait <= C::kCrumbleSeconds + 0.1; wait += 1.0 / 60.0) {
            C course;
            C::Obstacle f;
            f.kind = C::Kind::Crumble;
            f.width = C::crumbleWidth(v);
            f.x = C::kRunnerX - C::kRunnerHalfWidth + 2.0;
            course.layForTest({ f });
            course.start();
            course.setSpeedForTest(v);
            int frames = 0;
            bool jumped = false;
            for (int i = 0; i < 120; ++i) {
                const bool on = !course.airborne() && course.crumbleStand() > 0.0;
                frames += on ? 1 : 0;
                const bool press = !jumped && on && frames / 60.0 >= wait;
                jumped = jumped || press;
                runnerFrame(course, { press, false });
                course.setSpeedForTest(v);
            }
            if (wait <= C::kCrumbleSeconds - 1.5 / 60.0)
                hopsClear = hopsClear && course.hits() == 0;
            else if (wait > C::kCrumbleSeconds + 1.5 / 60.0)
                lateFalls = lateFalls && course.hits() == 1;
        }
    }
    check(hopsClear, "ruin runner: one jump begun on a crumbling floor in time clears it, at every pace");
    check(lateFalls, "ruin runner: and one begun too late is a fall");

    // Lanes.
    using L = LaneCourse;
    struct Row {
        std::vector<L::Kind> kinds;
        double near = 0.0;
        double far = 0.0;
        double pace = 0.0;
        int chunk = 0;
    };
    bool laneClean = true;
    bool laneNotEarly = true;
    bool laneAlone = true;
    bool laneRests = true;
    bool laneMixed = true;
    bool slidesFromOpen = true;
    for (unsigned seed = 1; seed <= 6; ++seed) {
        const SeedPin pin(seed);
        L course;
        course.start();
        std::map<int, Row> rows;
        for (int f = 0; f < 200 * 60 && !course.over(); ++f) {
            laneFrame(course, course.pilot());
            course.takeEvents();
            std::map<int, std::vector<const L::Obstacle*>> now;
            for (const L::Obstacle& o : course.obstacles())
                now[o.row].push_back(&o);
            for (const auto& [id, members] : now) {
                if (members.front()->followUp || rows.count(id) != 0)
                    continue;
                Row r;
                r.near = course.distance() + members.front()->z;
                r.pace = course.paceAhead(members.front()->z);
                r.chunk = members.front()->chunk;
                for (const L::Obstacle* o : members) {
                    for (const L::Obstacle* other : members)
                        slidesFromOpen = slidesFromOpen
                                         && (other == o || o->kind != L::Kind::Slider || other->from != o->from);
                    r.kinds.push_back(o->kind);
                    r.far = std::max(r.far, course.distance() + o->far());
                    if (o->kind == L::Kind::Slider)
                        slidesFromOpen = slidesFromOpen && o->from >= 0 && std::abs(o->from - o->lane) == 1
                                         && std::none_of(members.begin(), members.end(),
                                                         [o](const L::Obstacle* m) { return m->lane == o->from; });
                }
                rows.emplace(id, r);
            }
        }
        laneClean = laneClean && course.hits() == 0 && !course.over();
        std::vector<const Row*> order;
        for (const auto& entry : rows)
            order.push_back(&entry.second);
        for (const auto& [kind, from] : { std::pair { L::Kind::Boulder, L::kBoulderFromMetres },
                                          std::pair { L::Kind::Slider, L::kSliderFromMetres } }) {
            const auto has = [kind](const Row* r) { return std::count(r->kinds.begin(), r->kinds.end(), kind) > 0; };
            const auto first = std::find_if(order.begin(), order.end(), has);
            if (first == order.end() || first == order.begin() || first + 1 == order.end()) {
                laneMixed = false;
                continue;
            }
            const Row& r = **first;
            laneNotEarly = laneNotEarly && r.near >= from;
            laneAlone = laneAlone && r.kinds.size() == 1 && (*(first - 1))->chunk != r.chunk
                        && (*(first + 1))->chunk != r.chunk;
            laneRests = laneRests && r.near - (*(first - 1))->far >= r.pace * Rhythm::kRestSeconds
                        && (*(first + 1))->near - r.far >= r.pace * Rhythm::kRestSeconds;
            laneMixed = laneMixed && std::count_if(first + 1, order.end(), has) > 0;
        }
    }
    check(laneClean, "lane runner: a perfect runner is never hit by the new kinds, on any seed");
    check(laneNotEarly, "lane runner: no boulder or sliding block comes before its distance");
    check(laneAlone, "lane runner: each is first met alone, in a row and chunk of its own");
    check(laneRests, "lane runner: with a rest before it and after it");
    check(laneMixed, "lane runner: and comes again, mixed in, later in the run");
    check(slidesFromOpen,
          "lane runner: a sliding block starts beside its lane, in one its row leaves open and no other claims");

    // Two sliding blocks with one open lane between them: the first takes it,
    // and the second has none left, so it stands still.
    {
        const int slider = int(L::Kind::Slider);
        std::array<bool, L::kLanes> claimed {};
        const int first = L::slideFrom({ slider, -1, slider }, 0, 1, claimed);
        const int second = L::slideFrom({ slider, -1, slider }, 2, -1, claimed);
        check(first == 1 && second == -1, "lane runner: two sliding blocks never start in the same lane");
    }

    L::Obstacle s;
    s.kind = L::Kind::Slider;
    s.lane = 1;
    s.from = 0;
    s.depth = L::kBlockDepth;
    s.z = L::kSlideStartZ + 5.0;
    const double far = L::laneNow(s);
    s.z = (L::kSlideStartZ + L::kSlideEndZ) / 2.0;
    const double mid = L::laneNow(s);
    s.z = L::kSlideEndZ;
    const double settled = L::laneNow(s);
    check(far == 0.0 && mid > 0.0 && mid < 1.0 && settled == 1.0,
          "lane runner: a sliding block slides across into its lane and settles there");
    check(L::kSlideEndZ > L::kMaxSpeed * (2.0 * L::kSwitchSeconds + 0.7),
          "lane runner: it settles with time to cross two lanes and more at the top pace");

    L::Obstacle b;
    b.kind = L::Kind::Boulder;
    b.depth = L::kBoulderSize;
    b.z = L::kRollFromZ * 3.0;
    const double restingAhead = L::liveNear(b) - b.z;
    b.z = L::kRollFromZ * 2.0;
    const bool rests = std::abs(L::liveNear(b) - b.z - restingAhead) < 1e-9;
    b.z = L::kRollFromZ / 2.0;
    check(rests && std::abs(L::liveNear(b) - b.z - b.middle() * L::kRollShare) < 1e-9 && L::liveNear(b) > b.z,
          "lane runner: a boulder rests far off, then rolls at the runner faster than the path comes");
}

void runnersMeetSeasons()
{
    using C = RunnerCourse;
    using L = LaneCourse;
    using Biomes::Look;
    section("Ruin Runners: seasons");
    struct Row {
        double near;
        double far;
        double pace;
        int chunk;
        int pattern;
        int width;
        bool lesson;
    };
    bool clean = true;
    bool seasons = true;
    bool alone = true;
    bool wayThrough = true;
    bool wideLog = false;
    int dry = 0;
    int other = 0;
    int dryFloors = 0;
    int otherFloors = 0;
    for (unsigned seed = 1; seed <= 6; ++seed) {
        const SeedPin pin(seed);
        C side;
        L lanes;
        side.start();
        lanes.start();
        std::vector<Row> obstacles;
        std::vector<Row> rows;
        std::set<int> sideRoutes;
        std::set<int> laneRoutes;
        for (int frame = 0; frame < 600 * 60; ++frame) {
            runnerFrame(side, side.pilot());
            laneFrame(lanes, lanes.pilot());
            for (const auto& l : side.ledges())
                if (l.highRoute && l.x <= C::kRunnerX && l.right() >= C::kRunnerX)
                    sideRoutes.insert(side.metres());
            for (const auto& l : lanes.ledges())
                if (l.highRoute && l.z <= 0 && l.far() >= 0)
                    laneRoutes.insert(lanes.metres());
            if (runnerSaw(side.takeEvents(), C::EventKind::ShieldBroke)
                || laneSaw(lanes.takeEvents(), L::EventKind::ShieldBroke))
                clean = false;
            for (const auto& o : side.obstacles()) {
                const double at = (side.distance() + o.x - C::kRunnerX) / C::kUnitsPerMetre;
                if (!obstacles.empty() && at < obstacles.back().near + 0.01)
                    continue;
                const Look look = Biomes::at(at).main();
                const bool log = o.kind == C::Kind::Log;
                const bool vine = o.kind == C::Kind::Vine;
                const bool floor = o.kind == C::Kind::Crumble;
                seasons = seasons && (!log || look == Look::Autumn)
                          && (!vine || (look == Look::Jungle && at > Biomes::kMetresEach));
                if (at >= C::kCrumbleFromMetres) {
                    ++(look == Look::Dry ? dry : other);
                    if (floor)
                        ++(look == Look::Dry ? dryFloors : otherFloors);
                }
                obstacles.push_back({ at, at + o.width / C::kUnitsPerMetre,
                                      side.paceAhead(o.x - C::kRunnerX) / C::kUnitsPerMetre, o.chunk, o.pattern, 1,
                                      log || vine || (look == Look::Dry && floor)
                                          || (look == Look::Winter && o.kind == C::Kind::Arch) });
            }
            for (const auto& o : lanes.obstacles()) {
                if (o.row <= int(rows.size()))
                    continue;
                const double at = lanes.distance() + o.z;
                const Look look = Biomes::at(at).main();
                Row row { at, at, lanes.paceAhead(o.z), o.chunk, o.pattern, 0, false };
                int logs = 0;
                for (const auto& tile : lanes.obstacles()) {
                    if (tile.row != o.row)
                        continue;
                    ++row.width;
                    row.far = std::max(row.far, at + tile.depth);
                    const bool log = tile.kind == L::Kind::Log;
                    const bool vine = tile.kind == L::Kind::Vine;
                    const bool floor = tile.kind == L::Kind::Crumble;
                    logs += log;
                    seasons = seasons && (!log || look == Look::Autumn) && (!floor || look == Look::Dry)
                              && (!vine || (look == Look::Jungle && at > Biomes::kMetresEach));
                    row.lesson = row.lesson || log || vine || floor || (look == Look::Winter && tile.kind == L::Kind::Block);
                }
                if (row.lesson && look != Look::Winter)
                    wayThrough = wayThrough && row.width < L::kLanes && (logs < 2 || at > L::kHardestMetres);
                wideLog = wideLog || logs == 2;
                rows.push_back(row);
            }
        }
        clean = clean && side.hits() == 0 && lanes.hits() == 0 && !side.over() && !lanes.over();
        for (const auto* course : { &obstacles, &rows }) {
            std::set<Look> met;
            for (size_t i = 1; i + 1 < course->size(); ++i) {
                const Row& row = (*course)[i];
                const Look season = Biomes::at(row.near).main();
                if (!row.lesson || !met.insert(season).second)
                    continue;
                const Row& before = (*course)[i - 1];
                const Row& after = (*course)[i + 1];
                const auto& pattern = Rhythm::chunks()[size_t(row.pattern)];
                const double fair = course == &obstacles ? C::kAirTime + C::kRecoverSeconds
                                                         : L::kAirTime / 2.0 + L::kHardRecoverSeconds;
                const double rest = fair + Rhythm::kRestSeconds - 0.03;
                const auto& routes = course == &obstacles ? sideRoutes : laneRoutes;
                const auto route = routes.lower_bound(int(before.far));
                if (pattern.count != 1 || pattern.tier != Rhythm::Tier::Easy || row.width != 1
                    || (route != routes.end() && *route <= after.near)
                    || before.chunk == row.chunk || after.chunk == row.chunk
                    || (row.near - before.far) / before.pace < rest || (after.near - row.far) / row.pace < rest) {
                    std::printf("      seed %u, %s at %.1f m: season %d not alone\n", seed,
                                course == &obstacles ? "side" : "lanes", row.near, int(season));
                    alone = false;
                }
            }
            seasons = seasons && met.size() == Biomes::kLooks;
            alone = alone && met.size() == Biomes::kLooks;
        }
    }
    std::printf("      crumbling floors: dry %d/%d, elsewhere %d/%d\n", dryFloors, dry, otherFloors, other);
    check(seasons && clean, "seasons: all four challenges in season and ten clean minutes on every seed");
    check(alone, "seasons: each first challenge has an easy chunk to itself and a rest either side");
    check(wayThrough && wideLog, "seasons: signed rows leave a lane open and late logs span two lanes");
    check(dryFloors * other > 2 * otherFloors * dry, "seasons: crumbling floors more than twice as common in the dry");
}

void runnersSeasonTiming()
{
    using C = RunnerCourse;
    using L = LaneCourse;
    const SeedPin pin(3);
    bool sideLogs = true;
    bool sideVines = true;
    bool laneLogs = true;
    bool laneVines = true;
    bool tiles = true;
    for (const double share : { 0.75, 1.0 }) {
        const double v = C::kMaxSpeed * share;
        const double pace = L::kMaxSpeed * share;
        int jumps = 0;
        int ducks = 0;
        int leaps = 0;
        int changes = 0;
        int hops = 0;
        for (int wait = 0; wait <= 60; ++wait) {
            C log;
            C vine;
            L trunk;
            L sweep;
            L slab;
            for (auto* c : { &log, &vine }) {
                c->start();
                c->setSpeedForTest(v);
            }
            for (auto* c : { &trunk, &sweep, &slab }) {
                c->start();
                c->setSpeedForTest(pace);
            }
            log.layForTest({ { C::Kind::Log, C::kRunnerX + v, C::kStoneWidth } });
            C::Obstacle swinging { C::Kind::Vine, C::kRunnerX + v, C::kArchWidth };
            vine.layForTest({ swinging });
            sideVines = sideVines && std::abs(C::liveX(swinging) - swinging.x) > C::kRunnerHalfWidth;
            trunk.layForTest({ { L::Kind::Log, 1, pace, L::kRootDepth } });
            L::Obstacle hanging { L::Kind::Vine, 1, pace, L::kBlockDepth };
            hanging.from = 0;
            sweep.layForTest({ hanging });
            laneVines = laneVines && L::laneNow(hanging) < 0.5;
            hanging.z = -hanging.depth / 2.0;
            laneVines = laneVines && L::laneNow(hanging) == hanging.lane;
            slab.layForTest({ { L::Kind::Crumble, 1, 0.0, pace * L::kAirTime } });
            for (int f = 0; f < 100; ++f) {
                runnerFrame(log, { f == wait, false });
                runnerFrame(vine, { false, f >= wait && f < wait + 42 });
                laneFrame(trunk, { 0, f == wait, false });
                laneFrame(sweep, { f == wait ? 1 : 0, false, false });
                laneFrame(slab, { 0, f == wait, false });
            }
            jumps += log.hits() == 0;
            ducks += vine.hits() == 0;
            leaps += trunk.hits() == 0;
            changes += sweep.hits() == 0;
            hops += slab.hits() == 0;
        }
        std::printf("      %.0f%% pace, clear frames: logs %d/%d, vines %d/%d, cracked tiles %d\n",
                    share * 100, jumps, leaps, ducks, changes, hops);
        sideLogs = sideLogs && jumps >= 15 && jumps < 60;
        laneLogs = laneLogs && leaps >= 15 && leaps < 60;
        sideVines = sideVines && ducks >= 15 && ducks < 60;
        laneVines = laneVines && changes >= 30 && changes < 60;
        tiles = tiles && std::abs(hops - 60 * C::kCrumbleSeconds) <= 2;
    }
    check(sideLogs && laneLogs, "seasons: falling logs allow at least a quarter second to jump in both runners");
    check(sideVines && laneVines, "seasons: time to duck under a vine or steer out of its sweep");
    check(tiles, "seasons: a cracked lane gives the same time to hop as a crumbling floor");

    C side;
    L lanes;
    side.start();
    lanes.start();
    bool duck = true;
    bool steer = true;
    for (const int at : { 100, 500, 850, 1250 }) {
        while (side.metres() < at && !side.over())
            runnerFrame(side, side.pilot());
        while (lanes.metres() < at && !lanes.over())
            laneFrame(lanes, lanes.pilot());
        C slide = side;
        L change = lanes;
        slide.layForTest({});
        change.layForTest({});
        const bool ice = Biomes::at(at).main() == Biomes::Look::Winter;
        slide.setLedgesForTest({});
        change.setLedgesForTest({});
        change.steer(-1);
        change.steer(-1);
        change.advance(0.6);
        slide.setDuck(true);
        slide.setDuck(false);
        change.steer(1);
        change.steer(1);
        // At every frame after release or steering, is the next move
        // possible yet? Count the room left in the shortest recovery.
        int upright = 0;
        int across = 0;
        const double carry = ice ? C::kIceDuckSeconds : 0.0;
        const double cross = 2.0 * (L::kSwitchSeconds + (ice ? L::kIceSwitchExtra : 0.0));
        for (int f = 1; f <= 60; ++f) {
            runnerFrame(slide, {});
            laneFrame(change, {});
            const double t = f / 60.0;
            duck = duck && slide.ducking() == (t < carry);
            steer = steer && (change.lane() > 1.999) == (t >= cross);
            upright += !slide.ducking() && t < C::kRecoverSeconds + carry;
            across += change.lane() > 1.999 && t < L::recoverAt(at);
        }
        duck = duck && upright >= 30;
        steer = steer && across >= 20;
    }
    check(duck && steer, "seasons: only on ice do released ducks linger and lane changes take longer");
}

void runnerComesInRhythms()
{
    bool coinsAfterHard = true;
    struct Seen {
        RunnerCourse::Kind kind;
        double left = 0.0;   // on the course, not the screen
        double right = 0.0;
        double pace = 0.0;   // the pace it was laid for, as the course works it out
        int chunk = 0;
        int pattern = 0;
    };
    bool clean = true;
    bool whole = true;
    bool same = true;
    bool onBeat = true;
    bool rests = true;
    int earlyHard = 0;
    int lateHard = 0;
    int lateChunks = 0;
    double worstBeat = 0.0;
    const double fair = RunnerCourse::kAirTime + RunnerCourse::kRecoverSeconds;
    for (unsigned seed = 1; seed <= 8; ++seed) {
        const SeedPin pin(seed);
        RunnerCourse course;
        course.start();
        std::set<double> ground;
        std::map<long long, Seen> seen;
        for (int f = 0; f < 300 * 60 && !course.over(); ++f) {
            runnerFrame(course, course.pilot());
            course.takeEvents();
            for (const auto& coin : course.coins())
                if (coin.at.y() == RunnerCourse::kGroundY - 20.0)
                    ground.insert(course.distance() + coin.at.x());
            // A lintel laid straight after a chunk (GHUB-0491) is outside
            // the rhythm.
            for (const RunnerCourse::Obstacle& o : course.obstacles())
                if (!o.followUp)
                    seen.try_emplace(std::llround(course.distance() + o.x),
                                     Seen { o.kind, course.distance() + o.x, course.distance() + o.right(),
                                            course.paceAhead(o.x - RunnerCourse::kRunnerX), o.chunk, o.pattern });
        }
        clean = clean && course.hits() == 0 && !course.over();
        std::map<int, std::vector<const Seen*>> chunks;
        for (const auto& entry : seen)
            chunks[entry.second.chunk].push_back(&entry.second);
        const int lastChunk = chunks.rbegin()->first;
        const Seen* before = nullptr;
        double beforeRest = 0.0;
        for (const auto& [id, members] : chunks) {
            const Rhythm::Chunk& c = Rhythm::chunks()[size_t(members.front()->pattern)];
            const bool hard = c.tier == Rhythm::Tier::Hard;
            const double metres = members.front()->left / RunnerCourse::kUnitsPerMetre;
            if (metres < RunnerCourse::kLadderFromMetres)
                earlyHard += c.tier != Rhythm::Tier::Easy ? 1 : 0;
            if (metres > RunnerCourse::kHardestMetres) {
                ++lateChunks;
                lateHard += hard ? 1 : 0;
            }
            if (id != lastChunk)
                whole = whole && int(members.size()) == c.count;
            for (size_t i = 0; i < members.size(); ++i) {
                const Seen& o = *members[i];
                if (c.same)
                    same = same && o.kind == members.front()->kind;
                if (i + 1 < members.size() && int(i) + 1 < c.count) {
                    // The gap's share of the spread, as the beat says.
                    const double at = (o.left - RunnerCourse::kRunnerX) / RunnerCourse::kUnitsPerMetre;
                    const bool ice = o.kind == RunnerCourse::Kind::Arch && Biomes::at(at).main() == Biomes::Look::Winter;
                    const double extra = (members[i + 1]->left - o.right) / o.pace - fair
                                         - (ice ? RunnerCourse::kIceDuckSeconds : 0.0);
                    const double want = c.beats[i]
                                        * RunnerCourse::spreadAt((members.front()->left - RunnerCourse::kRunnerX)
                                                                 / RunnerCourse::kUnitsPerMetre);
                    worstBeat = std::max(worstBeat, std::abs(extra - want));
                    onBeat = onBeat && std::abs(extra - want) < 0.12;
                }
            }
            // A hard chunk is followed by a rest.
            if (before != nullptr && Rhythm::chunks()[size_t(before->pattern)].tier == Rhythm::Tier::Hard) {
                rests = rests && members.front()->left - before->right >= before->pace * (fair + beforeRest) - 0.5;
                const auto coin = ground.upper_bound(before->right);
                coinsAfterHard = coinsAfterHard && coin != ground.end() && *coin < members.front()->left;
            }
            before = members.back();
            beforeRest = RunnerCourse::restAt((members.front()->left - RunnerCourse::kRunnerX)
                                              / RunnerCourse::kUnitsPerMetre);
        }
    }
    std::printf("      beats kept to within %.3f s; %d of %d chunks past %d m hard\n", worstBeat, lateHard, lateChunks,
                RunnerCourse::kHardestMetres);
    check(clean, "ruin runner rhythm: a perfect runner is never hit, on any seed, for five minutes past the top pace");
    check(whole, "ruin runner rhythm: obstacles come in whole chunks");
    check(same, "ruin runner rhythm: a chunk of one kind keeps to that kind");
    check(onBeat, "ruin runner rhythm: each gap in a chunk keeps its beat");
    check(rests, "ruin runner rhythm: a hard chunk is followed by a rest");
    check(coinsAfterHard, "ruin runner rhythm: every hard rest has ground coins");
    check(earlyHard == 0, "ruin runner rhythm: the run opens on easy chunks only");
    check(lateChunks > 20 && lateHard * 3 > lateChunks, "ruin runner rhythm: and far in, hard chunks come often");
}

void laneComesInRhythms()
{
    bool coinsAfterHard = true;
    struct Row {
        double near = 0.0;   // on the course, not ahead of the runner
        double far = 0.0;
        double pace = 0.0;
        int chunk = 0;
        int pattern = 0;
        std::vector<std::pair<int, int>> fills;   // lane, kind
    };
    bool clean = true;
    bool same = true;
    bool onBeat = true;
    bool rests = true;
    int earlyHard = 0;
    double worstBeat = 0.0;
    for (unsigned seed = 1; seed <= 8; ++seed) {
        const SeedPin pin(seed);
        LaneCourse course;
        course.start();
        std::set<double> ground;
        std::map<int, Row> rows;
        for (int f = 0; f < 300 * 60 && !course.over(); ++f) {
            laneFrame(course, course.pilot());
            course.takeEvents();
            for (const auto& coin : course.coins())
                if (coin.height == LaneCourse::kCoinHeight)
                    ground.insert(course.distance() + coin.z);
            std::map<int, Row> now;
            for (const LaneCourse::Obstacle& o : course.obstacles()) {
                // A row of lintels laid straight after a chunk (GHUB-0491)
                // is outside the rhythm.
                if (o.followUp)
                    continue;
                Row& r = now[o.row];
                r.near = course.distance() + o.z;
                r.far = std::max(r.far, course.distance() + o.far());
                // The pace it was laid for, as the course works it out.
                r.pace = course.paceAhead(o.z);
                r.chunk = o.chunk;
                r.pattern = o.pattern;
                r.fills.emplace_back(o.lane, int(o.kind));
            }
            for (auto& entry : now) {
                std::sort(entry.second.fills.begin(), entry.second.fills.end());
                rows.try_emplace(entry.first, entry.second);
            }
        }
        clean = clean && course.hits() == 0 && !course.over();
        const Row* before = nullptr;
        const Row* first = nullptr;
        for (const auto& entry : rows) {
            const Row& r = entry.second;
            const bool sameChunk = before != nullptr && before->chunk == r.chunk;
            if (!sameChunk)
                first = &r;
            const Rhythm::Chunk& c = Rhythm::chunks()[size_t(r.pattern)];
            if (!sameChunk && r.near < LaneCourse::kTwoWideFromMetres)
                earlyHard += c.tier != Rhythm::Tier::Easy ? 1 : 0;
            if (c.same)
                same = same && r.fills == first->fills;
            if (before != nullptr) {
                const double fair = LaneCourse::kAirTime / 2.0 + LaneCourse::recoverAt(before->near);
                const double spread = LaneCourse::spreadAt(before->near);
                const double gap = (r.near - before->far) / before->pace;
                if (sameChunk) {
                    int at = 0;
                    for (auto it = rows.begin(); it != rows.end() && &it->second != before; ++it)
                        at = it->second.chunk == r.chunk ? at + 1 : 0;
                    const double want = at + 1 < c.count ? c.beats[size_t(at)] * spread : 99.0;
                    worstBeat = std::max(worstBeat, std::abs(gap - fair - want));
                    onBeat = onBeat && std::abs(gap - fair - want) < 0.12;
                } else if (Rhythm::chunks()[size_t(before->pattern)].tier == Rhythm::Tier::Hard) {
                    rests = rests && gap >= fair + LaneCourse::restAt(before->near) - 0.02;
                    const auto coin = ground.upper_bound(before->far);
                    coinsAfterHard = coinsAfterHard && coin != ground.end() && *coin < r.near;
                }
            }
            before = &r;
        }
    }
    std::printf("      lane beats kept to within %.3f s\n", worstBeat);
    check(clean, "lane runner rhythm: a perfect runner is never hit, on any seed, for five minutes past the top pace");
    check(same, "lane runner rhythm: a chunk of one shape repeats its row, lane for lane");
    check(onBeat, "lane runner rhythm: each gap in a chunk keeps its beat");
    check(rests, "lane runner rhythm: a hard chunk is followed by a rest");
    check(coinsAfterHard, "lane runner rhythm: every hard rest has ground coins");
    check(earlyHard == 0, "lane runner rhythm: the run opens on easy chunks only");
}

// ----------------------------------------------------------------------------
// Ruin Runner: three goals a run (GHUB-0421)
// ----------------------------------------------------------------------------

template <typename Course, typename Frame>
bool runnerCountsForGoals(Course& course, Frame frame)
{
    course.start();
    int jumped = 0;
    int picked = 0;
    int near = 0;
    int top = 1;
    for (int f = 0; f < 120 * 60 && !course.over(); ++f) {
        frame(course, course.pilot());
        for (const auto& e : course.takeEvents()) {
            jumped += e.kind == Course::EventKind::Jumped ? 1 : 0;
            picked += e.kind == Course::EventKind::PickedUp ? 1 : 0;
            near += e.kind == Course::EventKind::NearMiss ? 1 : 0;
            if (e.kind == Course::EventKind::Multiplier)
                top = std::max(top, e.value);
        }
    }
    const RunGoals::Tally t = tallyOf(course);
    std::printf("      %d jumps, %d pick-ups, %d near misses, multiplier up to %d\n", t.jumps, t.pickups,
                t.nearMisses, t.multiplier);
    return jumped > 0 && top > 1 && t.jumps == jumped && t.pickups == picked && t.nearMisses == near
           && t.multiplier == top && t.coins == course.coinsTaken() && t.metres == course.metres();
}

template <typename C>
void runnerStumblesAndHeals(const char* name)
{
    const SeedPin pin(2);
    const auto expect = [name](bool ok, const char* what) {
        check(ok, (std::string(name) + ": " + what).c_str());
    };
    C course;
    course.start();
    typename C::Obstacle obstacle;
    typename C::Pickup shield;
    typename C::Ledge shelf;
    if constexpr (std::is_same_v<C, RunnerCourse>) {
        obstacle.kind = C::Kind::Root;
        obstacle.x = C::kRunnerX + 60;
        obstacle.width = C::kRootWidth;
        shield = runnerPickupAtFeet(RunPerks::Power::Shield);
        shelf.x = C::kRunnerX + C::kStartSpeed * C::secondsOnto(C::kLedgeHigh) - C::kLedgeLanding;
        shelf.width = 120;
        shelf.top = C::kGroundY - C::kLedgeHigh;
    } else {
        obstacle.kind = C::Kind::Block;
        obstacle.lane = 1;
        obstacle.z = 3;
        obstacle.depth = C::kBlockDepth;
        shield = lanePickupAtFeet(RunPerks::Power::Shield);
        shelf.lane = 1;
        shelf.z = C::kStartSpeed * C::secondsOnto(C::kLedgeHigh) - C::kLedgeLanding;
        shelf.depth = 5;
        shelf.top = C::kLedgeHigh;
    }
    shelf.heart = true;
    const auto ride = [&](C run) {
        run.layForTest({});
        run.setLedgesForTest({ shelf });
        run.jump();
        run.advance(1.1);
        return run;
    };
    const C full = ride(course);
    expect(full.hearts() == C::kHearts && full.coinsTaken() == RunPerks::kHeartCoins
               && full.score() == full.metres() + RunPerks::kHeartCoins * RunnerCourse::kCoinPoints,
           "a heart at full health pays coins");
    shelf.highRoute = true;
    const C shortcut = ride(course);
    expect(shortcut.onLedge() && shortcut.coinsTaken() == 0 && shortcut.ledges().front().heart,
           "jumping straight to the last ledge misses the route heart");
    shelf.highRoute = false;
    course.layForTest({ obstacle });
    course.advance(0.6);
    expect(course.perks().guardianStep() == 1 && course.hearts() == 2, "one hit brings the guardian into view");
    const C healed = ride(course);
    expect(healed.hearts() == C::kHearts && healed.coinsTaken() == 0 && healed.perks().guardianStep() == 1,
           "a heart restores health without shaking off the guardian");
    course.advance(C::kHurtSeconds);
    course.layForTest({ obstacle });
    course.advance(0.6);
    expect(course.perks().guardianStep() == 2 && !course.over(), "two hits bring the guardian close");
    RunPerks calm;
    calm.absorbKnock();
    calm.advance(2.0);
    calm.absorbKnock();
    constexpr int ticks = 120;
    for (int i = 1; i < RunPerks::kGuardianCalmSeconds * ticks; ++i)
        calm.advance(1.0 / ticks);
    const bool stillClose = calm.guardianStep() == 2;
    calm.advance(1.0 / ticks);
    const bool droppedBack = calm.guardianStep() == 1;
    calm.advance(RunPerks::kGuardianCalmSeconds);
    expect(stillClose && droppedBack && calm.guardianStep() == 0, "each quiet interval buys one step back");
    course.advance(C::kHurtSeconds);
    course.layForTest({ obstacle }, {}, { shield });
    course.advance(0.6);
    expect(course.over() && course.perks().caught() && course.hearts() == 1 && course.hits() == 2,
           "a shield knock on the third stumble ends the run with a heart left");
    course.newGame();
    expect(!course.perks().caught() && !course.perks().guardianStep(), "a new run leaves the guardian behind");
}

template <typename Course, typename Frame>
bool highRoutesAreFair(Frame frame)
{
    constexpr bool side = std::is_same_v<Course, RunnerCourse>;
    const auto nearEdge = [](const auto& l) {
        if constexpr (side)
            return l.x - RunnerCourse::kRunnerX;
        else
            return l.z;
    };
    const auto farEdge = [](const auto& l) {
        if constexpr (side)
            return l.right() - RunnerCourse::kRunnerX;
        else
            return l.far();
    };
    constexpr double units = side ? RunnerCourse::kUnitsPerMetre : 1.0;
    int routes = 0;
    int routeHearts = 0;
    int singleHearts = 0;
    bool everySeed = true;
    for (unsigned seed = 1; seed <= 8; ++seed) {
        const SeedPin pin(seed);
        Course course;
        course.start();
        double last = 0.0;
        double lastHeart = 0.0;
        bool waitingForHeart = false;
        double end = 0.0;
        int before = 0;
        int ridden = 0;
        bool riding = false;
        for (int f = 0; f < 600 * 60; ++f) {
            frame(course, course.pilot());
            const auto events = course.takeEvents();
            const auto fail = [&](const char* reason) {
                std::printf("      seed %u at %d m: %s\n", seed, course.metres(), reason);
                return false;
            };
            if (course.over() || course.perks().caught() || course.perks().guardianStep() || course.hits()
                || std::any_of(events.begin(), events.end(), [](const auto& e) {
                       return e.kind == Course::EventKind::ShieldBroke;
                   }))
                return fail("pilot knocked");
            const auto& shelves = course.ledges();
            for (const auto& e : events) {
                if (e.kind != Course::EventKind::HeartTaken)
                    continue;
                if (!waitingForHeart || !course.onLedge() || e.value != RunPerks::kHeartCoins)
                    return fail("heart taken off its ledge, twice or without its coins");
                waitingForHeart = false;
            }
            for (const auto& l : shelves) {
                if (!l.heart)
                    continue;
                const double ahead = nearEdge(l) + (farEdge(l) - nearEdge(l)) * RunPerks::kHeartPosition;
                if (ahead < 0)
                    return fail("pilot missed a heart");
                const double at = (course.distance() + ahead) / units;
                if (std::abs(at - lastHeart) < 0.001)
                    continue;
                constexpr double top = side ? RunnerCourse::kGroundY - RunnerCourse::kLedgeHigh : LaneCourse::kLedgeHigh;
                if (waitingForHeart || at <= Course::kHardestMetres || Course::hardness(at) <= 1 || l.top != top || l.root
                    || (lastHeart > 0 && at - lastHeart < 1500))
                    return fail("heart too early, too frequent or off the last upper ledge");
                lastHeart = at;
                waitingForHeart = true;
                ++(l.highRoute ? routeHearts : singleHearts);
            }
            for (size_t i = 2; i < shelves.size(); ++i) {
                const auto& first = shelves[i - 2];
                const auto& middle = shelves[i - 1];
                const auto& final = shelves[i];
                if (!first.highRoute || !middle.highRoute || !final.highRoute)
                    continue;
                const double start = (course.distance() + nearEdge(first)) / units;
                if (start < last + 1.0)
                    continue;
                end = (course.distance() + farEdge(final)) / units;
                if (start - last < Pacing::kWaveMetres || start <= Course::kHardestMetres
                    || Course::hardness(start) <= 1 || Course::hardness(end) <= 1)
                    return fail("route too early, too frequent or in a breather");
                constexpr double top = side ? RunnerCourse::kGroundY - RunnerCourse::kLedgeHigh : LaneCourse::kLedgeHigh;
                if (nearEdge(middle) <= farEdge(first) || nearEdge(final) <= farEdge(middle)
                    || first.top != top || middle.top != top || final.top != top || !first.root
                    || std::count_if(course.coins().begin(), course.coins().end(),
                                     [](const auto& c) { return c.highRoute; }) < 15)
                    return fail("missing gap, height, obstacle or coin trail");
                if constexpr (!side)
                    if (first.lane != middle.lane || first.lane != final.lane)
                        return fail("route changes lane");
                last = start;
                ridden = 0;
                before = course.coinsTaken();
            }
            const double here = course.distance() / units;
            if (end > 0 && here >= last) {
                if (course.onLedge() && !riding) {
                    ++ridden;
                    if (ridden == 1) {
                        Course straight = course;
                        straight.advance(Course::kAirTime);
                        const auto knocks = straight.takeEvents();
                        if (!straight.hits() && std::none_of(knocks.begin(), knocks.end(), [](const auto& e) {
                                return e.kind == Course::EventKind::ShieldBroke;
                            }))
                            return fail("running into the first root cost nothing");
                    }
                    if constexpr (side) {
                        Course drop = course;
                        drop.setDuck(true);
                        drop.advance(Course::secondsOff(Course::kLedgeHigh));
                        if (drop.airborne() || drop.feetY() != Course::kGroundY || drop.hits())
                            return fail("unsafe drop through shelf");
                    }
                }
                riding = course.onLedge();
                for (const auto& o : course.obstacles())
                    if (nearEdge(o) <= 0 && farEdge(o) >= 0)
                        return fail("obstacle on the ground");
                if (here >= end) {
                    if (ridden != 3 || course.coinsTaken() - before < RunPerks::kChainCoins)
                        return fail("missed a landing or its coins");
                    ++routes;
                    end = 0;
                }
            }
        }
        everySeed = everySeed && lastHeart > 0 && (!waitingForHeart || lastHeart > course.distance() / units);
    }
    std::printf("      %d high routes in eight ten-minute runs, %d route hearts and %d other hearts\n",
                routes, routeHearts, singleHearts);
    check(everySeed && routeHearts > 0 && singleHearts > 0,
          side ? "ruin runner: pilot takes rare hearts on both lines"
               : "lane runner: pilot takes rare hearts on both lines");
    return routes >= 8 * 3;
}

template <typename Course>
bool goalSetsPay()
{
    std::mt19937 rng(3);
    Course course;
    RunGoals goals;
    goals.pick(2, rng);
    RunGoals::Tally tally;
    for (int set = 1; set <= RunPerks::kMaxMultiplier + 1; ++set) {
        tally.coins += 100;
        tally.metres += 1000;
        tally.nearMisses += 10;
        tally.pickups += 5;
        tally.jumps += 50;
        tally.multiplier = course.perks().base() + RunPerks::kMaxMultiplier - 1;
        goals.update(tally);
        if (goals.metCount() != RunGoals::kGoals)
            return false;
        course.completedGoals();
        if (course.perks().base() != set + 1 || course.topMultiplier() != set + 1 || !goals.renew(tally, rng))
            return false;
        for (const auto& g : goals.goals())
            if (g.met || g.progress || g.target != RunGoals::target(g.kind, 2))
                return false;
        const unsigned met = goals.update(tally);
        if (met != 0 || goals.metCount() != 0 || goals.renew(tally, rng)) {
            std::printf("      base %d, peak %d: unchanged tally, fresh goals met %d (bits %u)\n",
                        course.perks().base(), tally.multiplier, goals.metCount(), met);
            return false;
        }
        RunPerks perks = course.perks();
        bool rose = false;
        const int paid = perks.nearMiss(rose);
        if (paid != RunPerks::kNearMissPoints * (set + 1) || !rose || perks.absorbKnock() || perks.multiplier() != set + 1)
            return false;
    }
    course.newGame();
    return course.perks().base() == 1 && course.perks().multiplier() == 1;
}

void runnersKeepGoals()
{
    section("Ruin Runner: three goals a run");
    check(goalSetsPay<RunnerCourse>(), "ruin runner: each trio raises the base and the same tally meets no fresh goal");
    check(goalSetsPay<LaneCourse>(), "lane runner: each trio raises the base and the same tally meets no fresh goal");
    using Kind = RunGoals::Kind;

    // Three goals of different kinds, sized for the level, the same for a seed.
    bool different = true;
    bool sized = true;
    bool repeatable = true;
    std::set<int> kindsSeen;
    for (unsigned seed = 1; seed <= 20; ++seed) {
        std::mt19937 a(seed);
        std::mt19937 b(seed);
        RunGoals first;
        RunGoals again;
        first.pick(4, a);
        again.pick(4, b);
        std::set<int> kinds;
        for (int i = 0; i < RunGoals::kGoals; ++i) {
            const RunGoals::Goal& g = first.goals()[size_t(i)];
            kinds.insert(int(g.kind));
            kindsSeen.insert(int(g.kind));
            sized = sized && g.target == RunGoals::target(g.kind, 4) && g.progress == 0 && !g.met;
            repeatable = repeatable && g.kind == again.goals()[size_t(i)].kind;
        }
        different = different && kinds.size() == size_t(RunGoals::kGoals);
    }
    check(different, "run goals: a run has three goals, each of a different kind");
    check(sized, "run goals: each sized for the level, and none begun");
    check(repeatable, "run goals: one seed picks the same goals");
    check(kindsSeen.size() == size_t(RunGoals::kKinds), "run goals: every kind of goal comes up");

    // Goals grow with the level, which rises with goals met over all runs.
    bool grow = true;
    for (int k = 0; k < RunGoals::kKinds; ++k) {
        const Kind kind = Kind(k);
        grow = grow && RunGoals::target(kind, 0) >= 1
               && RunGoals::target(kind, RunGoals::kTopLevel) > RunGoals::target(kind, 0)
               && RunGoals::target(kind, RunGoals::kTopLevel + 5) == RunGoals::target(kind, RunGoals::kTopLevel);
    }
    check(grow, "run goals: every kind grows from the first level to the top, and stops there");
    check(RunGoals::target(Kind::Multiplier, RunGoals::kTopLevel) <= RunPerks::kMaxMultiplier,
          "run goals: a multiplier goal never asks past the top multiplier");
    check(RunGoals::levelFor(0) == 0 && RunGoals::levelFor(RunGoals::kMetPerLevel) == 1
              && RunGoals::levelFor(100000) == RunGoals::kTopLevel,
          "run goals: the level rises one for each few goals met, up to the top");

    // Progress follows the run, stops at the target, and a goal is met once.
    RunGoals goals;
    goals.setForTest({ RunGoals::Goal { Kind::Coins, 10 }, RunGoals::Goal { Kind::Metres, 100 },
                       RunGoals::Goal { Kind::Jumps, 3 } });
    RunGoals::Tally tally;
    tally.coins = 5;
    tally.metres = 40;
    const unsigned none = goals.update(tally);
    tally.coins = 12;
    const unsigned first = goals.update(tally);
    const unsigned again = goals.update(tally);
    check(none == 0 && goals.goals()[1].progress == 40, "run goals: progress follows the run");
    check(first == 1U && goals.goals()[0].met && goals.goals()[0].progress == 10 && goals.metCount() == 1,
          "run goals: a goal reached is met, its progress stopping at the target");
    check(again == 0, "run goals: and it is met only once");

    // The courses count what the goals ask for, as their events say.
    {
        const SeedPin pin(2);
        RunnerCourse side;
        check(runnerCountsForGoals(side, runnerFrame),
              "run goals: ruin runner counts its jumps, pick-ups, near misses and top multiplier");
        LaneCourse lanes;
        check(runnerCountsForGoals(lanes, laneFrame),
              "run goals: lane runner counts its jumps, pick-ups, near misses and top multiplier");
        side.newGame();
        lanes.newGame();
        const RunGoals::Tally s = tallyOf(side);
        const RunGoals::Tally l = tallyOf(lanes);
        check(s.jumps == 0 && s.pickups == 0 && s.nearMisses == 0 && s.multiplier == 1 && l.jumps == 0
                  && l.pickups == 0 && l.nearMisses == 0 && l.multiplier == 1,
              "run goals: and a new run starts its counts afresh");
    }
}

// ----------------------------------------------------------------------------
// Ruin Runner: the Relaxed pace (GHUB-0424)
// ----------------------------------------------------------------------------

// Both runners: the Relaxed pace rises to a lower cap, a run keeps the pace it
// started with, and the perfect runner is still never hit at it.
void runnersRelaxedPace()
{
    section("Ruin Runner: the Relaxed pace");

    check(RunnerCourse::kRelaxedMaxSpeed < RunnerCourse::kMaxSpeed
              && RunnerCourse::kRelaxedMaxSpeed > RunnerCourse::kStartSpeed
              && LaneCourse::kRelaxedMaxSpeed < LaneCourse::kMaxSpeed
              && LaneCourse::kRelaxedMaxSpeed > LaneCourse::kStartSpeed,
          "relaxed pace: its cap lies between the starting pace and the full one, in both runners");

    bool sideClean = true;
    bool sideCapped = true;
    bool laneClean = true;
    bool laneCapped = true;
    for (unsigned seed = 1; seed <= 3; ++seed) {
        const SeedPin pin(seed);
        RunnerCourse side;
        side.setRelaxed(true);
        side.start();
        for (int f = 0; f < 240 * 60 && !side.over(); ++f) {
            runnerFrame(side, side.pilot());
            side.takeEvents();
        }
        sideClean = sideClean && side.hits() == 0 && !side.over();
        sideCapped = sideCapped && side.relaxed() && side.speed() == RunnerCourse::kRelaxedMaxSpeed;

        LaneCourse lanes;
        lanes.setRelaxed(true);
        lanes.start();
        for (int f = 0; f < 240 * 60 && !lanes.over(); ++f) {
            laneFrame(lanes, lanes.pilot());
            lanes.takeEvents();
        }
        laneClean = laneClean && lanes.hits() == 0 && !lanes.over();
        laneCapped = laneCapped && lanes.relaxed() && lanes.speed() == LaneCourse::kRelaxedMaxSpeed;
    }
    check(sideCapped, "relaxed pace: ruin runner's pace rises to the relaxed cap and stops there");
    check(sideClean, "relaxed pace: and a perfect runner is never hit at it, on any seed");
    check(laneCapped, "relaxed pace: lane runner's pace rises to the relaxed cap and stops there");
    check(laneClean, "relaxed pace: and a perfect lane runner is never hit at it, on any seed");

    // The choice reaches a Ready run at once, and a running one only at the
    // next run, so a score always belongs to the pace it was run at.
    RunnerCourse side;
    side.setRelaxed(true);
    const bool readyTakesIt = side.relaxed();
    side.start();
    side.setRelaxed(false);
    const bool runKeepsIt = side.relaxed();
    side.newGame();
    check(readyTakesIt && runKeepsIt && !side.relaxed(),
          "relaxed pace: ruin runner takes the choice before a run, and mid-run only from the next");
    LaneCourse lanes;
    lanes.setRelaxed(true);
    const bool laneReady = lanes.relaxed();
    lanes.start();
    lanes.setRelaxed(false);
    const bool laneKeeps = lanes.relaxed();
    lanes.newGame();
    check(laneReady && laneKeeps && !lanes.relaxed(),
          "relaxed pace: lane runner takes the choice before a run, and mid-run only from the next");
}

// ---------------------------------------------------------------------------
// Twisty Cube (GHUB-0253)
// ---------------------------------------------------------------------------

const char* twistyName(twisty::Shape shape)
{
    switch (shape) {
    case twisty::Shape::Cube2: return "2x2";
    case twisty::Shape::Cube3: return "3x3";
    case twisty::Shape::Cube4: return "4x4";
    case twisty::Shape::Cube5: return "5x5";
    case twisty::Shape::Pyramid: return "pyramid";
    case twisty::Shape::Dodecahedron: return "dodecahedron";
    }
    return "?";
}

std::string twistyWhat(twisty::Shape shape, const char* what)
{
    return std::string("twisty ") + twistyName(shape) + ": " + what;
}

// Every mark points the way it did when solved, within rounding.
bool twistyMarksHome(const twisty::Puzzle& p)
{
    for (int i = 0; i < int(p.stickers().size()); ++i)
        if ((p.markUpAt(i) - p.stickers()[size_t(i)].up).length() > 1e-6)
            return false;
    return true;
}

// Every mark lies flat on its sticker and is unit length.
bool twistyMarksFlat(const twisty::Puzzle& p)
{
    for (int i = 0; i < int(p.stickers().size()); ++i) {
        const twisty::Vec3& up = p.markUpAt(i);
        if (std::abs(up.dot(p.stickers()[size_t(i)].normal)) > 1e-6 || std::abs(up.length() - 1.0) > 1e-6)
            return false;
    }
    return true;
}

// Every shape is cut into the stickers its puzzle has, the same number on
// every face, and every layer is a real turn: each step moves stickers, is a
// permutation, and comes back to where it started after a full turn.
void twistyShapesAreCutRight()
{
    const int expected[twisty::kShapeCount] = { 24, 54, 96, 150, 36, 132 };
    const int expectedLayers[twisty::kShapeCount] = { 6, 9, 12, 15, 8, 12 };
    for (int s = 0; s < twisty::kShapeCount; ++s) {
        const auto shape = twisty::Shape(s);
        const twisty::Puzzle puzzle(shape);
        const int n = int(puzzle.stickers().size());
        check(n == expected[s], twistyWhat(shape, "has the stickers its puzzle has").c_str());
        check(int(puzzle.layers().size()) == expectedLayers[s],
              twistyWhat(shape, "has the layers its puzzle has").c_str());

        std::vector<int> perFace(size_t(puzzle.faceCount()), 0);
        for (const twisty::Sticker& st : puzzle.stickers())
            ++perFace[size_t(st.face)];
        check(std::all_of(perFace.begin(), perFace.end(), [&](int c) { return c == perFace[0]; }),
              twistyWhat(shape, "every face has as many stickers as the others").c_str());

        bool permutations = true;
        bool moves = true;
        bool fullTurnIsNothing = true;
        for (size_t l = 0; l < puzzle.layers().size(); ++l) {
            const twisty::Layer& layer = puzzle.layers()[l];
            std::vector<int> hit(size_t(n), 0);
            int moved = 0;
            for (int i = 0; i < n; ++i) {
                const int to = layer.step[size_t(i)];
                if (to < 0 || to >= n) {
                    permutations = false;
                    continue;
                }
                ++hit[size_t(to)];
                moved += to != i ? 1 : 0;
            }
            permutations = permutations && std::all_of(hit.begin(), hit.end(), [](int h) { return h == 1; });
            moves = moves && moved > 0;
            twisty::Puzzle p(shape);
            for (int k = 0; k < layer.order; ++k)
                p.turn({ int(l), true });
            fullTurnIsNothing = fullTurnIsNothing && p.solved() && twistyMarksHome(p);
        }
        check(permutations, twistyWhat(shape, "every turn sends each sticker to exactly one place").c_str());
        check(moves, twistyWhat(shape, "every turn moves something").c_str());
        check(fullTurnIsNothing,
              twistyWhat(shape, "a full turn of any layer comes back solved, every mark upright").c_str());
    }
}

// The owner's rule: every scramble must be solvable. A scramble is real turns
// from solved, so playing them back in reverse must solve it -- checked on
// many seeds for every shape, since this is the property the game rests on.
// A fingerprint of one shape's layers: each layer's axis, turn order and
// bounds, and the axes themselves, rounded to 1e-4 so it reads the same on
// every compiler. FNV-1a over that text.
std::uint64_t twistyLayerHash(const twisty::Puzzle& p)
{
    std::string text;
    char buf[96];
    const auto bound = [&buf](double v) -> std::string {
        if (std::isinf(v))
            return v < 0 ? "-inf" : "inf";
        std::snprintf(buf, sizeof buf, "%lld", static_cast<long long>(std::llround(v * 1e4)));
        return buf;
    };
    for (const twisty::Vec3& a : p.axes()) {
        std::snprintf(buf, sizeof buf, "a%lld,%lld,%lld;", static_cast<long long>(std::llround(a.x * 1e4)),
                      static_cast<long long>(std::llround(a.y * 1e4)), static_cast<long long>(std::llround(a.z * 1e4)));
        text += buf;
    }
    for (const twisty::Layer& l : p.layers()) {
        std::snprintf(buf, sizeof buf, "l%d,%d,", l.axis, l.order);
        text += buf;
        text += bound(l.lo);
        text += ',';
        text += bound(l.hi);
        text += ';';
    }
    std::uint64_t h = 1469598103934665603ull;
    for (const char c : text) {
        h ^= static_cast<unsigned char>(c);
        h *= 1099511628211ull;
    }
    return h;
}

// GHUB-0311 (puzzles-arcade-11). A Twisty save names its shape by number and
// each turn by layer index, so the Shape enum's order and the order build()
// lays the layers down in ARE the save format. Reordering either replays a
// save as a different position, and nothing else would notice: the saves
// corpus holds one shape. These are the fingerprints of today's order.
void twistyLayerOrderIsPinned()
{
    const std::uint64_t expected[twisty::kShapeCount] = {
        0xc1bc7fb3ea960697ull, 0x9f2a48132002c6f9ull, 0x72ad7e1521b6667full,
        0x2651f1f5b44835ffull, 0xcfd13064c90598e7ull, 0x2fbcc5c469635763ull,
    };
    for (int s = 0; s < twisty::kShapeCount; ++s) {
        const auto shape = twisty::Shape(s);
        const std::uint64_t got = twistyLayerHash(twisty::Puzzle(shape));
        if (got != expected[s])
            std::printf("      %s: layer fingerprint 0x%016llx\n", twistyName(shape),
                        static_cast<unsigned long long>(got));
        check(got == expected[s],
              twistyWhat(shape, "its layers are built in the order its saves were written in").c_str());
    }
}

void twistyEveryScrambleSolves()
{
    for (int s = 0; s < twisty::kShapeCount; ++s) {
        const auto shape = twisty::Shape(s);
        bool scrambled = true;
        bool solves = true;
        bool lengths = true;
        bool flat = true;
        for (unsigned seed = 1; seed <= 40; ++seed) {
            std::mt19937 rng(seed);
            twisty::Puzzle p(shape);
            p.scramble(rng);
            scrambled = scrambled && !p.solved() && p.moveCount() == 0;
            lengths = lengths && int(p.scrambleMoves().size()) == p.scrambleLength();
            const std::vector<twisty::Move> moves = p.scrambleMoves();
            for (auto it = moves.rbegin(); it != moves.rend(); ++it)
                p.turn({ it->layer, !it->clockwise });
            flat = flat && twistyMarksFlat(p);
            solves = solves && p.solved() && twistyMarksHome(p);
        }
        check(scrambled, twistyWhat(shape, "a scramble leaves it unsolved with no moves counted").c_str());
        check(lengths, twistyWhat(shape, "a scramble is as long as the shape asks").c_str());
        check(flat, twistyWhat(shape, "after a scramble every mark still lies flat on its sticker").c_str());
        check(solves,
              twistyWhat(shape, "every scramble played back in reverse solves it, every mark upright").c_str());
    }

    // A mark is printed on its sticker, so a centre that stays put still
    // spins with its face, and a quarter turn takes it a quarter round.
    twisty::Puzzle cube(twisty::Shape::Cube3);
    int centre = -1;
    int layer = -1;
    for (int i = 0; i < int(cube.stickers().size()) && centre < 0; ++i) {
        for (int l = 0; l < int(cube.layers().size()); ++l) {
            if (cube.inLayer(l, i) && cube.layers()[size_t(l)].step[size_t(i)] == i) {
                centre = i;
                layer = l;
                break;
            }
        }
    }
    bool spun = false;
    if (centre >= 0) {
        cube.turn({ layer, true });
        spun = std::abs(cube.markUpAt(centre).dot(cube.stickers()[size_t(centre)].up)) < 1e-6;
    }
    check(spun, "twisty 3x3: a face's centre stays put but its mark turns a quarter round");
}

// One seed scrambles alike every time, so --seed can pin a picture.
// GHUB-0464. Turns that carry the whole puzzle round leave every face one
// colour, so a scramble opening with them was solved again part-way. Playing it
// back then locked the puzzle as solved with those turns still to go.
void twistyScrambleNeverPassesThroughSolved()
{
    for (int s = 0; s < twisty::kShapeCount; ++s) {
        const auto shape = twisty::Shape(s);
        int bad = 0;
        unsigned first = 0;
        constexpr unsigned kSeeds = 1000;
        for (unsigned seed = 1; seed <= kSeeds; ++seed) {
            std::mt19937 rng(seed);
            twisty::Puzzle p(shape);
            p.scramble(rng);
            twisty::Puzzle replay(shape);
            bool early = false;
            for (const twisty::Move& m : p.scrambleMoves()) {
                replay.turn(m);
                early = early || replay.solved();
            }
            if (early && bad++ == 0)
                first = seed;
        }
        if (bad > 0)
            std::printf("      %s: %d of %u scrambles pass through solved, seed %u first\n", twistyName(shape), bad,
                        kSeeds, first);
        check(bad == 0, twistyWhat(shape, "no scramble passes through solved on the way").c_str());
    }
}

void twistyScrambleFollowsTheSeed()
{
    std::mt19937 a(7);
    std::mt19937 b(7);
    twisty::Puzzle p(twisty::Shape::Cube3);
    twisty::Puzzle q(twisty::Shape::Cube3);
    p.scramble(a);
    q.scramble(b);
    check(p.scrambleMoves() == q.scrambleMoves(), "twisty: one seed, one scramble");
}

// Undo takes back exactly the last turn, and a turn on no layer is refused.
// The colour of the centre of the face a sticker is on.
int twistyCentreColour(const twisty::Puzzle& p, int sticker)
{
    const std::vector<twisty::Sticker>& all = p.stickers();
    for (std::size_t i = 0; i < all.size(); ++i)
        if (all[i].face == all[std::size_t(sticker)].face && (all[i].centre - all[i].normal).length() < 0.1)
            return p.colourAt(int(i));
    return -1;
}

// Whether what the guide said a set of turns would do is so.
bool twistyGuideToldTheTruth(const twisty::Puzzle& p, const twisty::Guide::Set& set, int last)
{
    using Goal = twisty::Guide::Goal;
    const auto home = [&p](const std::vector<int>& piece) {
        return !piece.empty()
            && std::all_of(piece.begin(), piece.end(), [&p](int s) { return p.colourAt(s) == twistyCentreColour(p, s); });
    };
    // The last side's own stickers, and the edges and corners they are on.
    int face = -1;
    int showing = 0;
    int edgesShowing = 0;
    bool cornersHome = true;
    for (int s = 0; s < int(p.stickers().size()); ++s)
        if (twistyCentreColour(p, s) == last)
            face = p.stickers()[std::size_t(s)].face;
    for (int s = 0; s < int(p.stickers().size()); ++s) {
        if (p.stickers()[std::size_t(s)].face != face)
            continue;
        // An edge is in three layers of which one is a middle one; a corner in none.
        int middles = 0;
        for (int l = 1; l < 9; l += 3)
            middles += p.inLayer(l, s) ? 1 : 0;
        const bool shows = p.colourAt(s) == last;
        showing += shows ? 1 : 0;
        edgesShowing += shows && middles == 1 ? 1 : 0;
        if (middles == 0) {
            std::vector<int> corner;
            for (int t = 0; t < int(p.stickers().size()); ++t) {
                bool same = true;
                for (int l = 0; l < 9; ++l)
                    same = same && p.inLayer(l, s) == p.inLayer(l, t);
                if (same)
                    corner.push_back(t);
            }
            cornersHome = cornersHome && corner.size() == 3 && home(corner);
        }
    }
    switch (set.goal) {
    case Goal::FirstCross:
    case Goal::FirstCorner:
    case Goal::MiddleEdge: return home(twisty::Guide::stickersOf(p, set.piece));
    case Goal::LastCross: return set.setsAfter > 0 || edgesShowing == set.facing;
    case Goal::LastFace: return set.setsAfter > 0 || showing == 9;
    case Goal::LastCorners: return set.setsAfter > 0 || (showing == 9 && cornersHome);
    case Goal::LastEdges: return set.setsAfter > 0 || p.solved();
    case Goal::Solved: return p.solved();
    }
    return false;
}

// Followed from any scramble, the guide solves the cube, and every set of turns
// does what it said it would (GHUB-0448).
void twistyGuideSolvesAndTellsTheTruth()
{
    using twisty::Guide;
    for (int s = 0; s < twisty::kShapeCount; ++s)
        check(Guide::covers(twisty::Shape(s)) == (twisty::Shape(s) == twisty::Shape::Cube3),
              twistyWhat(twisty::Shape(s), "the guide covers the 3x3 cube alone").c_str());

    constexpr int kMostTurns = 260;
    for (const bool wanders : { false, true }) {
        int solved = 0;
        int most = 0;
        int sets = 0;
        int lies = 0;
        int backwards = 0;
        int slices = 0;
        std::array<int, 8> met {};
        constexpr int kSeeds = 120;
        for (int seed = 0; seed < kSeeds; ++seed) {
            std::mt19937 rng { static_cast<unsigned>(seed) };
            twisty::Puzzle p(twisty::Shape::Cube3);
            p.scramble(rng);
            Guide guide;
            guide.start(p);
            int turns = 0;
            Guide::Goal reached = Guide::Goal::FirstCross;
            // Wandering stops at some point, or nobody would ever finish.
            const auto strays = [&] { return wanders && turns < 80 && rng() % 8 == 0; };
            while (!p.solved() && turns < kMostTurns) {
                const Guide::Set set = guide.set();
                const std::optional<twisty::Move> next = guide.next();
                if (!next)
                    break;
                twisty::Move made = *next;
                if (strays()) {
                    if (rng() % 3 == 0 && p.undo(&made)) {
                        made.clockwise = !made.clockwise;
                        guide.follow(p, made);
                        ++turns;
                        continue;
                    }
                    made = { int(rng() % 9), rng() % 2 == 0 };
                }
                const bool asked = made == *next;
                const bool ends = asked && !guide.goingBack() && guide.done() + 1 == int(set.moves.size());
                slices += asked && !guide.goingBack() && Guide::sideTurned(p, made) < 0 ? 1 : 0;
                const int last = guide.lastColour();
                p.turn(made);
                guide.follow(p, made);
                ++turns;
                if (ends) {
                    ++sets;
                    ++met[std::size_t(set.goal)];
                    lies += twistyGuideToldTheTruth(p, set, last) ? 0 : 1;
                    if (!wanders) {
                        backwards += set.goal < reached ? 1 : 0;
                        reached = set.goal;
                    }
                }
            }
            solved += p.solved() && !guide.next() ? 1 : 0;
            most = std::max(most, turns);
        }
        std::printf("      twisty guide%s: %d of %d solved, at most %d turns; %d sets, %d untrue\n",
                    wanders ? ", wandering off" : "", solved, kSeeds, most, sets, lies);
        check(solved == kSeeds, wanders ? "twisty guide: a player who turns something else still gets there"
                                        : "twisty guide: followed, it solves every scramble within its limit");
        check(lies == 0 && std::all_of(met.begin(), met.end() - 1, [](int n) { return n > 0; }),
              wanders ? "twisty guide: and what it says is still true"
                      : "twisty guide: every kind of claim is made, and every one is true");
        check(backwards == 0 && slices == 0, "twisty guide: it never undoes a stage, nor asks for a middle slice");
    }

    // A wrong turn half-way through a set is taken straight back.
    twisty::Puzzle p(twisty::Shape::Cube3);
    std::mt19937 rng(5);
    p.scramble(rng);
    Guide guide;
    guide.start(p);
    while (guide.done() == 0) {
        const twisty::Move move = *guide.next();
        p.turn(move);
        guide.follow(p, move);
    }
    const twisty::Move wanted = *guide.next();
    const twisty::Move wrong { (wanted.layer + 1) % 9, true };
    p.turn(wrong);
    guide.follow(p, wrong);
    check(guide.goingBack() && *guide.next() == twisty::Move { wrong.layer, false },
          "twisty guide: a wrong turn part-way is taken back");
    p.turn(*guide.next());
    guide.follow(p, *guide.next());
    check(!guide.goingBack() && *guide.next() == wanted, "twisty guide: and then it carries on where it was");
}

void twistyUndoAndRefusal()
{
    std::mt19937 rng(3);
    twisty::Puzzle p(twisty::Shape::Cube4);
    p.scramble(rng);
    const QByteArray before = p.encode();
    check(p.turn({ 5, true }) && p.moveCount() == 1, "twisty: a turn counts one move");
    twisty::Move undone;
    check(p.undo(&undone) && undone == twisty::Move { 5, true } && p.moveCount() == 0,
          "twisty: undo takes back that turn");
    bool same = true;
    twisty::Puzzle fresh(twisty::Shape::Cube4);
    fresh.decode(before);
    for (int i = 0; i < int(p.stickers().size()); ++i)
        same = same && p.colourAt(i) == fresh.colourAt(i);
    check(same, "twisty: and leaves the stickers as they were");
    check(!p.undo(), "twisty: undo stops at the scramble");
    check(!p.turn({ 99, true }) && !p.turn({ -1, true }) && p.moveCount() == 0,
          "twisty: a turn on no layer is refused");
}

// A save is the scramble and the turns, replayed from solved, so whatever it
// holds is reachable. Every refusal leaves the puzzle as it was.
void twistySavesReplayAndRefuse()
{
    for (int s = 0; s < twisty::kShapeCount; ++s) {
        const auto shape = twisty::Shape(s);
        std::mt19937 rng(11u + unsigned(s));
        twisty::Puzzle p(shape);
        p.scramble(rng);
        for (int i = 0; i < 9; ++i)
            p.turn({ int(rng() % unsigned(p.layers().size())), (rng() & 1u) != 0 });
        twisty::Puzzle back;
        bool same = back.decode(p.encode()) && back.shape() == shape && back.moveCount() == 9;
        for (int i = 0; same && i < int(p.stickers().size()); ++i)
            same = p.colourAt(i) == back.colourAt(i);
        check(same, twistyWhat(shape, "a save comes back to the same position and count").c_str());
    }

    twisty::Puzzle p(twisty::Shape::Cube3);
    std::mt19937 rng(5);
    p.scramble(rng);
    const QByteArray good = p.encode();
    const auto refused = [&](const QByteArray& blob) {
        twisty::Puzzle target(twisty::Shape::Cube2);
        return !target.decode(blob) && target.shape() == twisty::Shape::Cube2 && target.solved();
    };
    check(refused({}), "twisty: an empty save is refused");
    check(refused(good.left(good.size() - 1)), "twisty: a cut-short save is refused");
    check(refused(good + QByteArray(1, '\0')), "twisty: a save with bytes left over is refused");

    QByteArray badShape;
    {
        QDataStream out(&badShape, QIODevice::WriteOnly);
        out.setVersion(QDataStream::Qt_6_0);
        out << quint32(0x54575354) << quint16(1) << qint32(twisty::kShapeCount);
        out << quint32(0) << quint32(0);
    }
    check(refused(badShape), "twisty: a save naming no shape is refused");

    QByteArray badLayer;
    {
        QDataStream out(&badLayer, QIODevice::WriteOnly);
        out.setVersion(QDataStream::Qt_6_0);
        out << quint32(0x54575354) << quint16(1) << qint32(int(twisty::Shape::Cube3));
        out << quint32(1) << quint16(9) << quint8(1); // a 3x3 has layers 0 to 8
        out << quint32(0);
    }
    check(refused(badLayer), "twisty: a save turning a layer the shape lacks is refused");

    QByteArray tooLong;
    {
        QDataStream out(&tooLong, QIODevice::WriteOnly);
        out.setVersion(QDataStream::Qt_6_0);
        out << quint32(0x54575354) << quint16(1) << qint32(int(twisty::Shape::Cube3));
        out << quint32(twisty::Puzzle::kMaxMoves + 1);
    }
    check(refused(tooLong), "twisty: a save claiming too many turns is refused before reading them");
}

} // namespace


// GHUB-0302 (solitaire-10). At the history cap, a lift trimmed the oldest
// undo step to make room for its own snapshot, and putting the cards back
// dropped that snapshot -- so every pick-up-and-put-back lost a real step.
// The cap is file-local, so each check fills the history until it stops
// growing.
void solitaireHistoryCapSurvivesAPutBack()
{
    {
        std::vector<Card> pack = makeDeck(1, 4);
        std::array<std::vector<Card>, FC::kColumns> columns;
        for (std::size_t i = 0; i < pack.size(); ++i) {
            pack[i].faceUp = true;
            columns[i % FC::kColumns].push_back(pack[i]);
        }
        FC table;
        check(table.restore(columns, {}, {}, 0), "freecell cap: a dealt table loads");
        std::vector<Card> run = table.lift(FC::PileKind::Column, 0, int(columns[0].size()) - 1);
        check(table.dropOnCell(run, 0), "freecell cap: a card goes to a cell");
        int cell = 0;
        for (int i = 0; i < 1000; ++i) {
            run = table.lift(FC::PileKind::Cell, cell, 0);
            table.dropOnCell(run, 1 - cell);
            cell = 1 - cell;
        }
        const std::size_t full = table.undoDepth();
        run = table.lift(FC::PileKind::Cell, cell, 0);
        table.putBack(FC::PileKind::Cell, cell, run);
        check(table.undoDepth() == full,
              "freecell cap: at the cap, picking a card up and putting it back keeps every step");
    }
    {
        KT table;
        for (int i = 0; i < 1000; ++i)
            table.dealFromStock();
        if (table.waste().empty())
            table.dealFromStock();
        const std::size_t full = table.undoDepth();
        check(!table.lift(KT::PileKind::Waste, 0, int(table.waste().size()) - 1).empty(),
              "klondike cap: the waste's top lifts");
        table.putBack();
        check(table.undoDepth() == full,
              "klondike cap: at the cap, picking a card up and putting it back keeps every step");
    }
    {
        ST fresh;
        std::array<std::vector<Card>, ST::kColumns> columns = fresh.columns();
        for (const int empty : { 8, 9 }) {
            for (Card c : columns[std::size_t(empty)]) {
                c.faceUp = true;
                columns[0].push_back(c);
            }
            columns[std::size_t(empty)].clear();
        }
        ST table;
        check(table.restore(columns, fresh.stock(), fresh.suits(), 0, 0),
              "spider cap: two empty columns is a position");
        int at = 0;
        int to = 8;
        for (int i = 0; i < 1000; ++i) {
            table.lift(at, int(table.columns()[std::size_t(at)].size()) - 1);
            table.dropOn(to);
            at = to;
            to = to == 8 ? 9 : 8;
        }
        const std::size_t full = table.undoDepth();
        table.lift(at, int(table.columns()[std::size_t(at)].size()) - 1);
        table.putBack();
        check(table.undoDepth() == full,
              "spider cap: at the cap, picking a card up and putting it back keeps every step");
    }
}

// ---------------------------------------------------------------------------
// Sea Battle (GHUB-0462)
// ---------------------------------------------------------------------------

namespace sb = seabattle;

// Fires `side`'s shots until the turn passes, choosing each with `level`.
void seaBattleTurn(sb::Game& g, int side, sb::Level level, std::mt19937& rng)
{
    while (g.phase() == sb::Phase::Battle && g.toMove() == side) {
        const sb::Square s = g.choose(side, level, rng);
        g.fire(side, s.row, s.col);
    }
}

void seaBattleRules()
{
    std::mt19937 rng(7);
    sb::Game g(sb::randomFleet(rng), sb::randomFleet(rng), false);
    check(g.phase() == sb::Phase::Placing && g.fire(0, 0, 0) == sb::Outcome::Refused,
          "sea battle: no shot is fired while the ships are being placed");
    g.start();
    check(g.fire(1, 0, 0) == sb::Outcome::Refused, "sea battle: you fire first, and the computer waits its turn");
    check(g.fire(0, 0, 0) != sb::Outcome::Refused && g.toMove() == 1, "sea battle: one shot, and the turn passes");
    check(g.fire(1, 4, 4) != sb::Outcome::Refused && g.fire(0, 0, 0) == sb::Outcome::Refused,
          "sea battle: a square already shot is refused");
    check(g.fire(0, 10, 3) == sb::Outcome::Refused && g.fire(0, -1, 3) == sb::Outcome::Refused,
          "sea battle: a square off the grid is refused");

    // Sinking the patrol boat square by square says Hit, then Sunk.
    std::mt19937 r2(11);
    const sb::Fleet theirs = sb::randomFleet(r2);
    sb::Game h(sb::randomFleet(r2), theirs, false);
    h.start();
    const sb::Ship boat = theirs[4];
    std::vector<sb::Outcome> seen;
    for (int i = 0; i < boat.length; ++i) {
        const sb::Square q = boat.square(i);
        seen.push_back(h.fire(0, q.row, q.col));
        seaBattleTurn(h, 1, sb::Level::Easy, r2);
    }
    check(seen.size() == 2 && seen[0] == sb::Outcome::Hit && seen[1] == sb::Outcome::Sunk
              && h.waters(1).sunk(4) && h.waters(1).afloat() == 4,
          "sea battle: the last square of a ship sinks it, and the fleet has one fewer afloat");
    const sb::Square stern = boat.square(0);
    check(h.waters(1).seen().at(stern.row, stern.col) == sb::Mark::Sunk,
          "sea battle: a sunk ship's squares are marked sunk for the side that sank it");

    // A whole game ends with a winner and refuses another shot.
    std::mt19937 r3(5);
    sb::Game end(sb::randomFleet(r3), sb::randomFleet(r3), false);
    end.start();
    while (end.phase() == sb::Phase::Battle) {
        seaBattleTurn(end, 0, sb::Level::Hard, r3);
        seaBattleTurn(end, 1, sb::Level::Easy, r3);
    }
    check(end.phase() == sb::Phase::Over && end.winner() >= 0 && end.waters(1 - end.winner()).allSunk()
              && end.fire(end.toMove(), 0, 0) == sb::Outcome::Refused,
          "sea battle: a game ends when one fleet is sunk, and takes no shot after");
}

void seaBattleAutoPlacementIsLegal()
{
    int bad = 0;
    bool varied = false;
    std::mt19937 first(1);
    const sb::Fleet one = sb::randomFleet(first);
    for (unsigned seed = 1; seed <= 3000; ++seed) {
        std::mt19937 rng(seed);
        const sb::Fleet f = sb::randomFleet(rng);
        if (!sb::fleetIsLegal(f))
            ++bad;
        if (f != one)
            varied = true;
    }
    check(bad == 0, "sea battle: three thousand fleets laid by the game are all legal");
    check(varied, "sea battle: and they are not all the same fleet");
    sb::Fleet clash = one;
    clash[1] = clash[0];
    clash[1].length = sb::kLengths[1];
    check(!sb::fleetIsLegal(clash), "sea battle: two ships on one square are not a legal fleet");
}

// The computer never reads your hidden ships. Two games whose fleets differ
// only where it has not fired yet look the same to it, so it fires at the same
// squares in both, until a shot finds a difference.
void seaBattleComputerSeesOnlyItsShots()
{
    int disagreed = 0;
    int agreed = 0;
    for (unsigned seed = 1; seed <= 60; ++seed) {
        std::mt19937 fleets(seed);
        const sb::Fleet theirs = sb::randomFleet(fleets);
        const sb::Fleet a = sb::randomFleet(fleets);
        // The same fleet with only the smallest ship moved, so the two stay
        // alike from outside for many shots rather than parting at once.
        sb::Fleet b = a;
        for (;;) {
            const sb::Fleet other = sb::randomFleet(fleets);
            const sb::Ship moved = other[std::size_t(sb::kShips - 1)];
            if (!(moved == a[std::size_t(sb::kShips - 1)]) && sb::fits(a, sb::kShips - 1, moved)) {
                b[std::size_t(sb::kShips - 1)] = moved;
                break;
            }
        }
        for (const sb::Level level : { sb::Level::Easy, sb::Level::Hard }) {
            sb::Game ga(a, theirs, seed % 2 == 0);
            sb::Game gb(b, theirs, seed % 2 == 0);
            ga.start();
            gb.start();
            std::mt19937 ra(seed * 31);
            std::mt19937 rb(seed * 31);
            bool same = true;
            for (int turn = 0; turn < 200 && same && ga.phase() == sb::Phase::Battle; ++turn) {
                // Your side fires the same squares in both: the n-th square.
                while (ga.toMove() == 0 && ga.phase() == sb::Phase::Battle) {
                    const int n = int(ga.log().size());
                    ga.fire(0, (n * 7) % sb::kSize, (n * 3 + n / 10) % sb::kSize);
                    gb.fire(0, (n * 7) % sb::kSize, (n * 3 + n / 10) % sb::kSize);
                    if (ga.toMove() == 0 && ga.log().size() == std::size_t(n))
                        break; // a repeat square: no shot, and no progress
                }
                if (ga.toMove() == 0)
                    break;
                while (same && ga.toMove() == 1 && ga.phase() == sb::Phase::Battle) {
                    same = ga.waters(0).seen() == gb.waters(0).seen();
                    const sb::Square sa = ga.choose(1, level, ra);
                    const sb::Square sb_ = gb.choose(1, level, rb);
                    if (same && !(sa == sb_))
                        same = false, ++disagreed;
                    else if (same) {
                        ++agreed;
                        const sb::Outcome oa = ga.fire(1, sa.row, sa.col);
                        const sb::Outcome ob = gb.fire(1, sb_.row, sb_.col);
                        if (oa != ob)
                            same = false; // the shot found a difference: the views part here
                    }
                }
            }
        }
    }
    std::printf("      sea battle: %d computer shots matched on boards it could not tell apart\n", agreed);
    check(disagreed == 0 && agreed > 1000,
          "sea battle: the computer fires alike at fleets that differ only where it has not looked");

    // The same, put directly: a board built to look identical from outside.
    sb::Fleet a;
    sb::Fleet b;
    for (int i = 0; i < sb::kShips; ++i) {
        a[std::size_t(i)] = sb::Ship { 2 * i, 0, true, sb::kLengths[std::size_t(i)] };
        b[std::size_t(i)] = sb::Ship { 2 * i, 1, true, sb::kLengths[std::size_t(i)] };
    }
    std::mt19937 r(3);
    const sb::Fleet theirs = sb::randomFleet(r);
    sb::Game ga(a, theirs, false);
    sb::Game gb(b, theirs, false);
    ga.start();
    gb.start();
    // The computer's shots so far: a miss on every odd row, and a hit on the
    // carrier's second square, which both fleets share.
    const auto play = [](sb::Game& g, int row, int col, int& n) {
        g.fire(0, n / sb::kSize, n % sb::kSize);
        ++n;
        g.fire(1, row, col);
    };
    int na = 0;
    int nb = 0;
    for (int c = 0; c < sb::kSize; ++c) {
        play(ga, 1, c, na);
        play(gb, 1, c, nb);
    }
    play(ga, 0, 2, na);
    play(gb, 0, 2, nb);
    bool alike = ga.waters(0).seen() == gb.waters(0).seen();
    for (unsigned seed = 1; seed <= 100 && alike; ++seed) {
        for (const sb::Level level : { sb::Level::Easy, sb::Level::Hard }) {
            std::mt19937 x(seed);
            std::mt19937 y(seed);
            alike = alike && ga.choose(1, level, x) == gb.choose(1, level, y);
        }
    }
    check(alike, "sea battle: two hidden fleets with one public picture get the same next shot, at every level and seed");
}

// Easy, once it hits, fires beside its hits until the ship is sunk.
void seaBattleEasyFinishesAHit()
{
    int shots = 0;
    int wandered = 0;
    for (unsigned seed = 1; seed <= 100; ++seed) {
        std::mt19937 rng(seed);
        sb::Game g(sb::randomFleet(rng), sb::randomFleet(rng), false);
        g.start();
        while (g.phase() == sb::Phase::Battle) {
            seaBattleTurn(g, 0, sb::Level::Easy, rng);
            if (g.phase() != sb::Phase::Battle)
                break;
            const sb::Sightings& seen = g.waters(0).seen();
            // Is there an unsunk hit with an open square beside it?
            bool open = false;
            for (int r = 0; r < sb::kSize; ++r)
                for (int c = 0; c < sb::kSize; ++c)
                    if (seen.at(r, c) == sb::Mark::Hit)
                        for (const auto& d : { std::pair { -1, 0 }, std::pair { 1, 0 }, std::pair { 0, -1 }, std::pair { 0, 1 } })
                            if (sb::inBounds(r + d.first, c + d.second) && seen.at(r + d.first, c + d.second) == sb::Mark::Unknown)
                                open = true;
            const sb::Square s = g.choose(1, sb::Level::Easy, rng);
            if (open) {
                ++shots;
                bool beside = false;
                for (const auto& d : { std::pair { -1, 0 }, std::pair { 1, 0 }, std::pair { 0, -1 }, std::pair { 0, 1 } })
                    if (sb::inBounds(s.row + d.first, s.col + d.second)
                        && seen.at(s.row + d.first, s.col + d.second) == sb::Mark::Hit)
                        beside = true;
                if (!beside)
                    ++wandered;
            }
            g.fire(1, s.row, s.col);
        }
    }
    std::printf("      sea battle easy: %d shots chasing a hit, %d away from it\n", shots, wandered);
    check(shots > 500 && wandered == 0, "sea battle: Easy fires beside a hit until that ship is sunk");
}

// Hard beats Easy over many seeded games, each level firing first in half.
void seaBattleHardBeatsEasy()
{
    constexpr int kGames = 200;
    int hardWins = 0;
    std::array<long, 2> shotsToWin {};
    std::array<int, 2> wins {};
    for (int i = 0; i < kGames; ++i) {
        std::mt19937 rng(unsigned(1000 + i));
        sb::Game g(sb::randomFleet(rng), sb::randomFleet(rng), false);
        g.start();
        const int hardSide = i % 2;
        while (g.phase() == sb::Phase::Battle) {
            const int side = g.toMove();
            seaBattleTurn(g, side, side == hardSide ? sb::Level::Hard : sb::Level::Easy, rng);
        }
        const int level = g.winner() == hardSide ? 1 : 0;
        if (level == 1)
            ++hardWins;
        ++wins[std::size_t(level)];
        shotsToWin[std::size_t(level)] += long(std::count_if(g.log().begin(), g.log().end(),
                                                             [&](const sb::ShotRecord& s) { return s.side == g.winner(); }));
    }
    std::printf("      sea battle: Hard beat Easy %d of %d; shots to win, Easy %.1f, Hard %.1f\n", hardWins, kGames,
                wins[0] ? double(shotsToWin[0]) / wins[0] : 0.0, wins[1] ? double(shotsToWin[1]) / wins[1] : 0.0);
    check(hardWins >= kGames * 7 / 10, "sea battle: Hard beats Easy in at least seven games of ten");
}

void seaBattleSalvoGivesAShotPerShip()
{
    std::mt19937 rng(21);
    const sb::Fleet yours = sb::randomFleet(rng);
    const sb::Fleet theirs = sb::randomFleet(rng);
    sb::Game g(yours, theirs, true);
    g.start();
    check(g.shotsLeft() == 5, "sea battle salvo: a full fleet fires five shots");
    // Five misses from you, so the computer keeps all five ships.
    int missed = 0;
    for (int r = 0; r < sb::kSize && missed < 5; ++r)
        for (int c = 0; c < sb::kSize && missed < 5; ++c)
            if (sb::shipAt(theirs, r, c) < 0 && g.fire(0, r, c) == sb::Outcome::Miss)
                ++missed;
    check(g.toMove() == 1 && g.shotsLeft() == 5, "sea battle salvo: after five the computer fires its five");
    // The computer sinks your patrol boat, then fires the rest elsewhere.
    for (int i = 0; i < 2; ++i) {
        const sb::Square q = yours[4].square(i);
        g.fire(1, q.row, q.col);
    }
    int spent = 2;
    for (int r = 0; r < sb::kSize && spent < 5; ++r)
        for (int c = 0; c < sb::kSize && spent < 5; ++c)
            if (sb::shipAt(yours, r, c) < 0 && g.fire(1, r, c) != sb::Outcome::Refused)
                ++spent;
    check(g.toMove() == 0 && g.shotsLeft() == 4 && g.shotsPerTurn(0) == g.waters(0).afloat(),
          "sea battle salvo: with one ship lost you fire four, one for each ship afloat");

    sb::Game single(yours, sb::randomFleet(rng), false);
    single.start();
    check(single.shotsLeft() == 1 && single.shotsPerTurn(1) == 1, "sea battle: without salvo every turn is one shot");
}

void seaBattleSavesRoundTrip()
{
    std::mt19937 rng(33);
    sb::Game g(sb::randomFleet(rng), sb::randomFleet(rng), true);
    const QByteArray placing = g.save();
    const std::optional<sb::Game> fresh = sb::Game::load(placing);
    check(fresh && fresh->phase() == sb::Phase::Placing && fresh->waters(0).fleet() == g.waters(0).fleet(),
          "sea battle save: a fleet still being placed comes back as it was");
    g.start();
    for (int turn = 0; turn < 12; ++turn) {
        seaBattleTurn(g, 0, sb::Level::Easy, rng);
        seaBattleTurn(g, 1, sb::Level::Hard, rng);
    }
    const QByteArray blob = g.save();
    const std::optional<sb::Game> back = sb::Game::load(blob);
    check(back && back->save() == blob && back->log().size() == g.log().size() && back->toMove() == g.toMove()
              && back->shotsLeft() == g.shotsLeft() && back->waters(0).seen() == g.waters(0).seen()
              && back->waters(1).seen() == g.waters(1).seen() && back->salvo(),
          "sea battle save: a game in the middle comes back shot for shot");

    // A save with a shot repeated, or two ships on one square, is refused.
    QByteArray repeated = blob;
    // The last shot's square copied over the one before it, from the same side.
    const int n = int(g.log().size());
    int prev = -1;
    for (int i = n - 2; i >= 0 && prev < 0; --i)
        if (g.log()[std::size_t(i)].side == g.log().back().side)
            prev = i;
    if (prev >= 0) {
        const int at = repeated.size() - 3 * (n - prev);
        repeated[at + 1] = repeated[repeated.size() - 2];
        repeated[at + 2] = repeated[repeated.size() - 1];
    }
    check(prev >= 0 && !sb::Game::load(repeated), "sea battle save: a square shot twice is refused");
    QByteArray clash = blob;
    // Ship 1's stern moved onto ship 0's: header is 4 + 1 + 1 bytes.
    clash[6 + 3] = clash[6];
    clash[6 + 4] = clash[7];
    clash[6 + 5] = clash[8];
    check(!sb::Game::load(clash), "sea battle save: two ships on one square are refused");
    check(!sb::Game::load(blob.left(blob.size() - 1)) && !sb::Game::load(QByteArray()),
          "sea battle save: a cut-short save is refused");
}


int main()
{
    {
        chess::Board position;
        check(!position.setFromFen("8/8/8/3Pk3/8/8/8/4K3 w - e6"), "en passant needs a pawn");
        check(!position.setFromFen("4k3/8/4N3/3Pp3/8/8/8/4K3 w - e6"), "en passant needs an empty target");
        Twenty48Board board;
        std::vector<int> cells(36);
        cells[0] = 1 << 27;
        cells[1] = cells[2] = 2;
        check(board.restore(6, cells, 2147483646, true) && board.slide(Twenty48Board::Direction::Left)
                  && board.score() == 2147483647, "score saturates on merge");
        for (int i = 0; i < 36; ++i)
            cells[std::size_t(i)] = 2 << ((i + i / 6) % 2);
        cells[0] = cells[1] = 1 << 30;
        check(board.restore(6, cells, 0, true) && !board.canMove(), "capped neighbours give no move");
        cells.assign(16, 0);
        cells[0] = cells[1] = 131072;
        check(board.restore(4, cells, 0, true) && !board.slide(Twenty48Board::Direction::Left),
              "largest pair stays apart on four by four");
        check(!board.restore(4, cells, 0, false), "target flag must match tiles");
        const SeedPin seed(1);
        Twenty48Board opening;
        check(opening.at(1, 0) == 2 && opening.at(0, 3) == 4, "seed one opens on squares four and three");
    }
    section("Reversi");
    reversiRules();
    reversiGamesTerminate();
    reversiEngineStrength();
    boardAisBreakTiesFromTheSeed();

    section("Minesweeper");
    minesweeperRules();
    minesweeperClicksSayWhetherTheyChangedTheBoard();
    minesweeperWinAndLoss();
    minesweeperNoGuessBoardsNeedNoGuess();
    minesweeperHintsAreNeverWrong();

    section("Draughts");
    draughtsRules();
    draughtsCaptures();
    draughtsTwoChainsCanEndOnOneSquare();
    draughtsFortyQuietMovesDraw();
    draughtsEngineSeesTheDraw();
    draughtsEngine();
    boardEnginesPlayTheRecordedGames();
    chessEnginePlaysTheRecordedGames();

    section("Saved boards");
    savedBoardsAreRechecked();
    spiderRefusesAStockThatIsNotWholeRows();
    klondikeRestoreChecksFoundationsAndRuns();
    klondikeHintSaysWhy();
    freecellHintSaysWhy();
    spiderHintSaysWhy();
    pyramidHintSaysWhy();
    solitaireHintsAreLegalMoves();
    solversFindRealWins();
    sudokuLoadRefusesWhatTheGameCannotMake();
    boardsRefuseWhatTheGameCannotReach();
    heartsLoadChecksWhoseTurnItIs();
    heartsLevelsDiffer();
    heartsLevelsGiveTheirReasons();
    canastaLoadChecksTheCardsNotJustTheCount();

    section("Chess");
    chessMoveGeneration();
    chessSpecialMoves();
    chessFenRefusesAPositionTheRulesCannotReach();
    chessEndings();
    chessEngine();
    chessHintReasonsAreTrue();
    draughtsHintReasonsAreTrue();
    reversiHintReasonsAreTrue();
    chessKeepsWhatWasTaken();
    chessLevelsSlipAsPeopleDo();
    draughtsRecordFollowsTheGame();

    section("Sudoku");
    sudokuGeneration();
    sudokuTechniquesHold();
    sudokuLevelsAreRated();
    sudokuUndoGoesBackExactly();

    section("Pinball");
    pinballLaunch();
    pinballContainment();
    pinballScoring();
    pinballNoPumpBehindSling();
    pinballBounceRestitution();
    pinballFlipperNeverTunnelled();
    pinballFlipperStrongerTowardTip();
    pinballFallingBladeDoesNotKick();
    pinballHeldFlipperCatches();
    pinballSkillShot();
    pinballBallSaver();
    pinballTopLanes();
    pinballDropBank();
    pinballSpinner();
    pinballKickback();
    pinballMissions();
    pinballEndOfBallBonus();
    pinballLockAndMultiball();
    pinballKicksClearOfSaucer();
    pinballLockReachable();
    pinballNudgeAndTilt();
    pinballToysKeepTheBallUp();

    section("Cards");
    deckRules();
    cardCodecRoundTrip();
    cardCodecRefusals();
    cardCodecPackCheck();

    section("Hearts");
    heartsRules();
    heartsFullGames();
    heartsTieIsNotAWin();
    heartsRefusalsAgreeWithTheRules();
    heartsMoonShot();

    section("Canasta");
    canastaDeckAndValues();
    canastaOpeningBands();
    canastaMeldShapes();
    canastaScoringTable();
    canastaBlackThreeFinishIsHighlighted();
    canastaRedThreesInThePileAreCountedBeforeTheTake();
    canastaPileRules();
    canastaTakeLegalityIsNotImagined();
    canastaFrozenPile();
    canastaWildCardRules();
    canastaRedThrees();
    canastaGoingOut();
    canastaFullGames();
    canastaLevelsDiffer();
    canastaRulesInForceNamesEveryRule();
    canastaHouseRules();
    canastaPendingSizesTakeEffectOnTheNextHand();
    canastaDeadHand();
    canastaWinningIsReachingTheTarget();
    canastaFrozenPileDepth();
    canastaCaughtAMinus();
    canastaFirstRoundSafeThrow();
    canastaLeastDamagingDiscard();
    canastaMinusAgainstMilking();
    canastaMeldOrder();
    canastaAiOpens();
    canastaTakeAndOpenTogether();
    canastaAiHoldsWhileFrozen();
    canastaAiHoldsTheKeyOnAnOpenPile();
    canastaAiPlaysOutWhenTheHandGetsSmall();
    canastaAiOpensOnAJokerToKeepThePair();
    canastaFreezeLimits();
    canastaFreezeReasons();
    canastaCountsThePack();
    canastaBlackThreeTiming();
    canastaFirstCanastaIsInsurance();
    canastaAiDoesNotSpendAWildOnANaturalCanasta();
    canastaAiDrawSaysWhatItDid();
    canastaRunsThePackDead();
    canastaFishing();
    canastaThrowCaution();
    canastaThrowCareGrowsWithThePack();
    canastaHouseGoesOutOnAThrownCard();
    canastaUnopenedPileAndLiveRules();
    canastaWildValueGoesWhereItCounts();
    canastaCanastaNeededToScore();
    canastaWildsAcrossRanks();
    canastaWildsFewerThanNaturals();
    canastaClosedCanasta();
    canastaFirstRoundAndPileOpening();
    canastaHandSort();
    canastaSaveAndResume();
    canastaSeesWhoThrewIt();

    snakeSeedFixesTheLayout();
    snakeStartsLegal();
    snakeRefusesAReversal();
    snakeDiesAtTheWall();
    snakePlaysByItsOwnRules();
    snakeFillingTheBoardWins();
    snakePilotReachesFood();
    snakeWrapComesRoundTheEdge();
    snakeBlocksAreFair();
    snakeBonusComesAndGoes();

    twenty48MergesOnce();
    twenty48ReachesItsTarget();
    twenty48UndoTakesBackTheTarget();
    twenty48DeadPushCostsNothing();
    twenty48UndoStepsBack();
    twenty48RefusesABoardItCouldNotReach();
    twenty48PlaysByItsOwnRules();
    twenty48SlideReportsItsMoves();
    twenty48OtherSizes();

    noughtsSeesEveryLine();
    noughtsRefusesABoardNoGameReaches();
    noughtsHardTakesAndBlocks();
    noughtsHardNeverLoses();
    noughtsEasyMakesMistakes();

    mahjongHoldsTheWholeSet();
    mahjongFreeMeansUncoveredWithASideOpen();
    mahjongEveryDealClears();
    mahjongEveryShapeHoldsTheSetAndClears();
    mahjongShuffleKeepsTheTilesAndClears();
    mahjongRefusesABoardNoGameReaches();

    mahjongTableClaimsInOrder();
    mahjongTableOnlyTheNextSeatChows();
    mahjongTableMinimumToWin();
    mahjongTableFanList();
    mahjongTablePayments();
    mahjongTableRobbingAKong();
    mahjongTableAddedKongNeedsTheDrawnTile();
    mahjongTableLastTileNeedsASelfDraw();
    mahjongTableConcealedKongClearsTheDrawnTile();
    mahjongTableDrawnHand();
    mahjongTableReplays();
    mahjongTableGamesEnd();
    mahjongKeptTurnMovesAreFresh();

    officialFanList();
    officialEveryPattern();
    officialExclusions();
    officialAccountOnce();
    officialWaits();
    officialMinimum();
    officialShapes();
    officialPayments();
    officialGamesEnd();
    officialLastTiles();
    riichiYakuList();
    riichiEveryYaku();
    riichiStrikes();
    riichiMinipoints();
    riichiPayments();
    riichiNeedsAYaku();
    riichiDora();
    riichiDeadWall();
    riichiFuriten();
    riichiDeclaring();
    riichiClaims();
    riichiDrawnHand();
    riichiCounters();
    riichiLiability();
    riichiGamesEnd();

    holdLineStartsReady();
    holdLineShotCannotSkipAThinShelter();
    holdLineBombBurstsAtTheGround();
    coresStepInWholeSlices();
    holdLineMarches();
    holdLineShotsScoreAndWear();
    holdLineChainRewardsQuickKills();
    holdLineBonusShipCrosses();
    holdLineWavesHaveTheirOwnFormations();
    holdLineLoneBossMovesQuietly();
    holdLineBossHasAWeakSide();
    holdLineBossWaveKeepsTheBombCap();
    holdLinePickupsHelp();
    holdLineEndsWhenUndefended();
    holdLineClearsAWave();
    canopyPilotIsNeverHit();
    canopyRidesSteadilyAndFadesBetweenWaves();
    canopyCrashesAndEscapes();

    runnerStartsReady();
    runnerJumpsAndDucks();
    runnerLedgesAreOneWay();
    laneLedgesAreDaises();
    runnerPilotIsNeverHit();
    runnerHitsCostHearts();
    runPerksTimeAndShield();
    runnerPickupsWork();
    runnerPickupsAreLaidSafely();
    runPerksMultiplier();
    runnerNearMissesAreHonest();
    runnerMultiplierRisesAndFalls();

    laneStartsReadyAndMoves();
    laneSafeMomentCoversPits();
    lanePilotIsNeverHit();
    laneRunGetsHarder();
    runnersKeepGettingHarder();
    runnersWidestDitchNeedsTiming();
    laneHitsCostHearts();
    lanePickupsWork();
    lanePickupsAreLaidSafely();
    laneNearMissesAreHonest();
    runnersRelaxedPace();
    runnersKeepGoals();
    runnerStumblesAndHeals<RunnerCourse>("ruin runner");
    runnerStumblesAndHeals<LaneCourse>("lane runner");
    check(highRoutesAreFair<RunnerCourse>(runnerFrame), "ruin runner: pilot rides all three shelves over clear ground outside breathers");
    check(highRoutesAreFair<LaneCourse>(laneFrame), "lane runner: pilot rides all three daises over clear ground outside breathers");
    rhythmLadder();
    runnerComesInRhythms();
    runnersMeetNewKinds();
    runnersMeetSeasons();
    runnersSeasonTiming();
    laneComesInRhythms();
    runnersHideGems();

    pyramidDealsAWholePack();
    pyramidRefusesACoveredCard();
    pyramidPairsMustMakeThirteen();
    pyramidExposesOnBothSupports();
    pyramidStockAndRedeals();
    pyramidUndoStepsBack();
    pyramidPlaysOutWithoutLosingACard();

    freecellDealsAWholePack();
    freecellMoveSizeIsTheRule();
    freecellALiftedColumnIsForgottenOnceTheDropLands();
    freecellStacksAlternateAndDescend();
    freecellDropOnItsOwnPileIsNotAMove();
    freecellFoundationsGoUpInSuit();
    freecellUndoDoesNotLoseACard();
    freecellPlaysOutWithoutLosingACard();

    klondikeDealsAWholePack();
    klondikeStackingRules();
    klondikeFoundationCardCannotScoreTwice();
    savedGamesRefuseTheImpossible();
    klondikeRefusesMovesThatChangeNothing();
    klondikeScoreCannotBePumped();
    klondikeFaceDownCardsAreOutOfReach();
    klondikeTurningUncoversTheCardBelow();
    klondikeUndoDoesNotLoseACard();
    klondikePlaysOutWithoutLosingACard();

    spiderDealsTwoPacks();
    spiderStacksByRankButMovesBySuit();
    spiderHarvestsAFullRun();
    spiderRowNeedsEveryColumnOccupied();
    spiderNoRowWhileARunIsHeld();
    solitaireHistoryCapSurvivesAPutBack();
    spiderDealtRowSaysWhichRunsItFinished();
    spiderPlaysOutWithoutLosingACard();

    section("Twisty Cube");
    twistyShapesAreCutRight();
    twistyEveryScrambleSolves();
    twistyLayerOrderIsPinned();
    twistyScrambleNeverPassesThroughSolved();
    twistyScrambleFollowsTheSeed();
    twistyUndoAndRefusal();
    twistyGuideSolvesAndTellsTheTruth();
    twistySavesReplayAndRefuse();

    section("Self-update");
    updateSignaturesAreChecked();
    updateSignaturesNameTheirFile();
    updateVersionsAreStrict();
    updateOffersOnlyANewerSignedRelease();
    updateOnlyRealDownloadsUpdate();
    updateChecksAtMostDaily();
    updateOpensOnlyGitHubPages();

    // Pins its seed through a SeedPin, so it is released on return.
    section("Minesweeper, pinned");
    minesweeperFirstClickMayWin();

    section("Sea Battle");
    seaBattleRules();
    seaBattleAutoPlacementIsLegal();
    seaBattleComputerSeesOnlyItsShots();
    seaBattleEasyFinishesAHit();
    seaBattleHardBeatsEasy();
    seaBattleSalvoGivesAShotPerShip();
    seaBattleSavesRoundTrip();

    std::printf("\n%s\n", g_failures == 0 ? "All checks passed." : "FAILURES PRESENT.");
    return g_failures == 0 ? 0 : 1;
}
