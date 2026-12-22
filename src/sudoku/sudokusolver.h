#pragma once

#include <array>
#include <cstdint>
#include <optional>
#include <utility>
#include <vector>

// Solves a Sudoku the way a person does, one named technique at a time
// (GHUB-0447). It rates the puzzles the game makes and gives its hints. Free of
// widgets, and it never sees the answer: only the digits written so far.
namespace sudoku {

constexpr int kSide = 9;
constexpr int kSquares = kSide * kSide;

using Digits = std::array<int, kSquares>;         // 0 for an empty square
using Notes = std::array<std::uint16_t, kSquares>; // bit d-1 for the digit d

// From the easiest to spot to the hardest. A puzzle is as hard as the hardest
// it needs.
enum class Technique {
    LastSquare,    // a row, column or box with one square left
    HiddenSingle,  // a digit with one place left in a row, column or box
    NakedSingle,   // a square with one digit left
    LockedDigit,   // a digit whose places in one unit all lie in another too
    NakedPair,     // two squares that hold two digits between them
    HiddenPair,    // two digits with only two places
    NakedTriple,
    HiddenTriple,
    XWing,         // a digit in the same two columns of two rows, or turned round
    YWing,         // a square of two digits, and two more that share one each
    Swordfish,     // the X-wing over three lines
    Trial,         // no technique: every digit but one fails when tried
};
constexpr int kTechniques = int(Technique::Trial) + 1;

// Rows are units 0 to 8, columns 9 to 17, boxes 18 to 26.
constexpr int kUnits = 27;
const std::array<int, kSide>& unitSquares(int unit);

// One step: either a digit for a square, or notes ruled out.
struct Step {
    Technique technique = Technique::LastSquare;
    std::vector<int> units;   // where to look; a wing's lines, then what they cross
    std::vector<int> squares; // the squares that make the pattern
    std::uint16_t digits = 0; // the digits the pattern is about
    int square = -1;          // where the digit goes, or -1
    int digit = 0;
    std::vector<std::pair<int, std::uint16_t>> removed; // a square, and the notes it loses

    bool places() const { return square >= 0; }
};

// The digits each empty square can take, by the digits already in its row,
// column and box.
Notes notesFor(const Digits& digits);

// A step of one technique that changes something, if there is one.
std::optional<Step> find(Technique technique, const Digits& digits, const Notes& notes);
// The easiest step that changes something, without Trial. Nothing when no
// technique here applies.
std::optional<Step> nextStep(const Digits& digits, const Notes& notes);
void apply(const Step& step, Digits& digits, Notes& notes);

// Whether the pattern a step names is really there, worked out afresh. True
// means every digit it places and every note it rules out follows from it.
bool holds(const Step& step, const Digits& digits, const Notes& notes);

// The steps that lead to the next digit, with every one left out that the
// digit does not need. Empty when the techniques run out before one.
// `notes` may hold fewer digits than notesFor(), where the player has ruled
// some out.
std::vector<Step> stepsToNextDigit(const Digits& digits, const Notes& notes);

// The hardest technique a puzzle needs, or Trial when these do not solve it.
Technique hardest(Digits puzzle);

} // namespace sudoku
