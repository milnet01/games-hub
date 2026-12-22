#pragma once

#include <cstdint>
#include <optional>
#include <random>
#include <vector>

class Minefield;

// Works a minefield out the way a careful person does, from the numbers on show
// and nothing else (GHUB-0446). It lays the no-guess boards and gives the
// hints, so a board it calls solvable is one its hints can lead you through.
// Free of Qt, like the field itself.
namespace minesolver {

// What the player can see: the size, how many mines there are, and the numbers
// uncovered so far. There is no way to put a hidden mine in here.
struct Sight {
    static constexpr std::int8_t kCovered = -1;

    int width = 0;
    int height = 0;
    int mines = 0;
    std::vector<std::int8_t> shown; // a number, or kCovered; row by row

    static Sight of(const Minefield& field);
};

// Why a square is certain. The first four rest on one or two numbers; the next
// on the count of mines; the last two on trying every way to lay them.
enum class Why {
    None,
    NumberFull,    // numbers[0] touches all its mines already
    NumberNeedsAll, // numbers[0] has as many covered squares left as mines left
    SharedSafe,    // all numbers[0] still needs is in the squares it shares with numbers[1]
    SharedMine,    // numbers[0] needs more than it can share with numbers[1]
    AllMinesFound, // every mine on the board is worked out
    EveryLayout,   // no way of laying mines round the numbers allows anything else
    EveryLayoutCounting, // the same, counting the mines left as well
};

struct Certain {
    Why why = Why::None;
    bool mine = false;
    std::vector<int> cells;     // every square this one step settles
    std::vector<int> numbers;   // the numbers it reads, the one the sentence names first
    std::vector<int> mines;     // squares round those numbers already known to be mines
};

struct Hint {
    Certain step;
    int cell = -1;              // the square to point at; -1 when nothing is certain
    // The numbers that prove those of step.mines the player has no flag on,
    // where they are not in step.numbers already.
    std::vector<int> behind;   // may be long: each mine can rest on others
    bool nothingDug = false;    // no number is out yet, and the first dig is safe
    // Nothing was found, and every possible layout was looked at: a guess is
    // needed. False means the search stopped at its limit first.
    bool mustGuess = false;
};

// The next certain square: a safe one if there is any, else a mine that
// `flagged` does not hold.
Hint hintFor(const Sight& sight, const std::vector<bool>& flagged);

// Whether careful play from a first dig at `first` opens every safe square.
bool solves(int width, int height, const std::vector<bool>& mines, int first);

// The most layouts noGuessLayout() tries. A dig waits for it, so it is a count
// and not a time: one seed lays one board on every machine.
constexpr int kLayoutTries = 1000;

// A layout with `mines` mines, none on `first` or beside it, that solves().
// It starts from a random one and moves the mines the solver sticks on. Empty
// when `tries` layouts did not find one.
std::optional<std::vector<bool>> noGuessLayout(int width, int height, int mines, int first,
                                               std::mt19937& rng, int tries = kLayoutTries);

} // namespace minesolver
