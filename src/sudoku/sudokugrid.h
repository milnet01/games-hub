#pragma once

#include "dealseed.h"
#include "sudokusolver.h"

#include <QDataStream>

#include <array>
#include <cstdint>
#include <random>
#include <vector>

// Sudoku generation and solving, free of widgets (it uses QDataStream to save itself). Puzzles are made by filling a
// grid completely and then removing clues while a unique solution survives —
// which is what makes a puzzle solvable by reasoning rather than guessing.
class SudokuGrid
{
public:
    static constexpr int kSize = 9;
    static constexpr int kCells = kSize * kSize;

    enum class Level { Easy, Medium, Hard };

    // Deliberately does NOT generate. Every user either calls generate() or
    // load()s a save immediately after, so generating here was thrown away
    // every time: two puzzles built to open the game and three to restore one
    // save (GHUB-0160). An empty grid is what the callers overwrite.
    SudokuGrid() = default;

    // A puzzle of the level asked for, by the hardest technique a person needs
    // for it: Easy takes single squares alone, Medium no more than a pair, and
    // Hard always something past the singles, but never a guess (GHUB-0447).
    void generate(Level level);
    static bool fitsLevel(sudoku::Technique hardest, Level level);

    int given(int row, int col) const { return m_puzzle[index(row, col)]; }
    int solution(int row, int col) const { return m_solution[index(row, col)]; }
    int value(int row, int col) const { return m_working[index(row, col)]; }
    bool isClue(int row, int col) const { return m_puzzle[index(row, col)] != 0; }

    // Setting a cell is refused on a clue; 0 clears it.
    void set(int row, int col, int value);

    // Pencil marks, one bit per digit 1-9. Only an empty square takes them.
    std::uint16_t marks(int row, int col) const { return m_marks[index(row, col)]; }
    void toggleMark(int row, int col, int digit);
    void clearMarks(int row, int col);

    // Automatic pencil marks: every digit the row, column and box still allow,
    // less those the player has struck out. They follow the grid by themselves.
    // The player's own marks above are kept apart and never touched by them.
    sudoku::Notes autoMarks() const;
    // False when the grid already rules that digit out, so nothing changed.
    bool toggleStruck(int row, int col, int digit);
    void clearStruck(int row, int col);

    // One change to one square, taken back or made again: digit, marks and
    // struck-out marks together. They return the square, or -1 with nothing to
    // do. A new change drops what could have been made again.
    int undo();
    int redo();
    bool canUndo() const { return !m_done.empty(); }
    bool canRedo() const { return !m_undone.empty(); }

    const std::array<int, kCells>& digits() const { return m_working; }
    // The first square whose digit is not the puzzle's one answer, or -1.
    int wrongSquare() const;
    // Whether every digit struck out is really not the answer to its square.
    bool struckAreRight() const;

    // True when the digit clashes with another in its row, column or box.
    bool conflicts(int row, int col) const;
    bool solved() const;
    int emptyCount() const;

    void restart();

    static int index(int row, int col) { return row * kSize + col; }

    // Counts solutions up to `limit`, which is how uniqueness is checked.
    static int countSolutions(std::array<int, kCells> grid, int limit);

    // The puzzle, its solution, what has been written into it and the pencil
    // marks. Written through QDataStream, so the format IS the member order
    // below; a new member goes at the END and bumps the view's version.
    void save(QDataStream& out) const;
    // False on a grid the game could not have produced -- a solution that is
    // not a completed Sudoku, a clue that disagrees with it, an entry sitting
    // on top of a clue, pencil marks under a digit, a puzzle with more than
    // one solution. Nothing is written to this object unless every check
    // passes, so a corrupt blob leaves the puzzle on screen alone. This is
    // what a game with no move log has instead of replaying the moves.
    bool load(QDataStream& in);

    // The struck-out marks and the changes that can be undone, for a save's
    // tail. A tail that does not lead to the grid just loaded is dropped whole:
    // the puzzle is worth more than its history.
    void saveHistory(QDataStream& out) const;
    bool loadHistory(QDataStream& in);

private:
    struct Square {
        int value = 0;
        std::uint16_t marks = 0;
        std::uint16_t struck = 0;
        bool operator==(const Square&) const = default;
    };
    struct Change {
        int cell = 0;
        Square before;
        Square after;
    };
    Square square(int cell) const;
    void put(int cell, const Square& to);
    void change(int cell, const Square& to);
    void dig(Level level);
    bool possible(int cell, const Square& s) const;

    bool fill(std::array<int, kCells>& grid, int pos, std::mt19937& rng);
    static bool allowed(const std::array<int, kCells>& grid, int row, int col, int value);

    std::array<int, kCells> m_solution {};
    std::array<int, kCells> m_puzzle {};
    std::array<int, kCells> m_working {};
    std::array<std::uint16_t, kCells> m_marks {};
    std::array<std::uint16_t, kCells> m_struck {};
    std::vector<Change> m_done;
    std::vector<Change> m_undone;
    std::mt19937 m_rng { dealSeed() };
};
