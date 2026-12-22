#include "sudokugrid.h"

#include <algorithm>
#include <numeric>
#include <utility>

namespace {

// By hand, not std::shuffle, which deals differently on two compilers from one
// seed; card.cpp says more.
template <std::size_t N>
void shuffleInts(std::array<int, N>& values, std::mt19937& rng)
{
    for (std::size_t i = N; i > 1; --i)
        std::swap(values[i - 1], values[rng() % i]);
}

// A click waits for the puzzle, so the search for one of the right level is
// counted.
constexpr int kPuzzleTries = 60;
// Older changes are left out of a save.
constexpr std::size_t kSavedChanges = 2000;

} // namespace

bool SudokuGrid::allowed(const std::array<int, kCells>& grid, int row, int col, int value)
{
    for (int i = 0; i < kSize; ++i) {
        if (grid[index(row, i)] == value || grid[index(i, col)] == value)
            return false;
    }
    const int boxRow = (row / 3) * 3;
    const int boxCol = (col / 3) * 3;
    for (int r = 0; r < 3; ++r)
        for (int c = 0; c < 3; ++c)
            if (grid[index(boxRow + r, boxCol + c)] == value)
                return false;
    return true;
}

bool SudokuGrid::fill(std::array<int, kCells>& grid, int pos, std::mt19937& rng)
{
    if (pos == kCells)
        return true;

    const int row = pos / kSize;
    const int col = pos % kSize;

    std::array<int, kSize> digits {};
    std::iota(digits.begin(), digits.end(), 1);
    shuffleInts(digits, rng);

    for (int d : digits) {
        if (!allowed(grid, row, col, d))
            continue;
        grid[std::size_t(pos)] = d;
        if (fill(grid, pos + 1, rng))
            return true;
        grid[std::size_t(pos)] = 0;
    }
    return false;
}

int SudokuGrid::countSolutions(std::array<int, kCells> grid, int limit)
{
    // Solve on the most constrained empty cell first; a plain left-to-right
    // scan is fast enough to write but far too slow on a sparse grid.
    int bestPos = -1;
    int bestCount = 10;
    for (int pos = 0; pos < kCells; ++pos) {
        if (grid[std::size_t(pos)] != 0)
            continue;
        const int row = pos / kSize;
        const int col = pos % kSize;
        int options = 0;
        for (int d = 1; d <= 9; ++d)
            if (allowed(grid, row, col, d))
                ++options;
        if (options < bestCount) {
            bestCount = options;
            bestPos = pos;
            if (options <= 1)
                break;
        }
    }

    if (bestPos < 0)
        return 1; // no empty cells: a complete solution
    if (bestCount == 0)
        return 0;

    const int row = bestPos / kSize;
    const int col = bestPos % kSize;
    int found = 0;
    for (int d = 1; d <= 9 && found < limit; ++d) {
        if (!allowed(grid, row, col, d))
            continue;
        grid[std::size_t(bestPos)] = d;
        found += countSolutions(grid, limit - found);
        grid[std::size_t(bestPos)] = 0;
    }
    return found;
}

bool SudokuGrid::fitsLevel(sudoku::Technique hardest, Level level)
{
    using sudoku::Technique;
    switch (level) {
    case Level::Easy:   return hardest <= Technique::NakedSingle;
    case Level::Medium: return hardest <= Technique::HiddenPair;
    case Level::Hard:   return hardest > Technique::NakedSingle && hardest < Technique::Trial;
    }
    return false;
}

void SudokuGrid::generate(Level level)
{
    for (int i = 0; i < kPuzzleTries; ++i) {
        dig(level);
        if (fitsLevel(sudoku::hardest(m_puzzle), level))
            break;
    }
    restart();
}

// One puzzle with a single answer and about the level's number of clues.
void SudokuGrid::dig(Level level)
{
    m_solution.fill(0);
    fill(m_solution, 0, m_rng);
    m_puzzle = m_solution;

    // How many clues to leave. Fewer clues means more deduction.
    const int target = (level == Level::Easy) ? 42 : (level == Level::Medium) ? 32 : 26;

    std::array<int, kCells> order {};
    std::iota(order.begin(), order.end(), 0);
    shuffleInts(order, m_rng);

    int clues = kCells;
    for (int pos : order) {
        if (clues <= target)
            break;
        const int saved = m_puzzle[std::size_t(pos)];
        if (saved == 0)
            continue;
        m_puzzle[std::size_t(pos)] = 0;
        // Keep the removal only if exactly one solution remains, so every
        // puzzle can be reasoned out rather than guessed.
        if (countSolutions(m_puzzle, 2) != 1)
            m_puzzle[std::size_t(pos)] = saved;
        else
            --clues;
    }
}

void SudokuGrid::restart()
{
    m_working = m_puzzle;
    m_marks.fill(0);
    m_struck.fill(0);
    m_done.clear();
    m_undone.clear();
}

SudokuGrid::Square SudokuGrid::square(int cell) const
{
    const auto i = std::size_t(cell);
    return { m_working[i], m_marks[i], m_struck[i] };
}

void SudokuGrid::put(int cell, const Square& to)
{
    const auto i = std::size_t(cell);
    m_working[i] = to.value;
    m_marks[i] = to.marks;
    m_struck[i] = to.struck;
}

// The one way a square changes, so nothing the player does escapes Undo.
void SudokuGrid::change(int cell, const Square& to)
{
    const Square from = square(cell);
    if (from == to)
        return;
    m_done.push_back({ cell, from, to });
    m_undone.clear();
    put(cell, to);
}

int SudokuGrid::undo()
{
    if (m_done.empty())
        return -1;
    const Change last = m_done.back();
    m_done.pop_back();
    m_undone.push_back(last);
    put(last.cell, last.before);
    return last.cell;
}

int SudokuGrid::redo()
{
    if (m_undone.empty())
        return -1;
    const Change next = m_undone.back();
    m_undone.pop_back();
    m_done.push_back(next);
    put(next.cell, next.after);
    return next.cell;
}

void SudokuGrid::clearMarks(int row, int col)
{
    Square to = square(index(row, col));
    to.marks = 0;
    change(index(row, col), to);
}

sudoku::Notes SudokuGrid::autoMarks() const
{
    sudoku::Notes notes = sudoku::notesFor(m_working);
    for (std::size_t i = 0; i < notes.size(); ++i)
        notes[i] &= std::uint16_t(~m_struck[i]);
    return notes;
}

bool SudokuGrid::toggleStruck(int row, int col, int digit)
{
    if (digit < 1 || digit > 9 || value(row, col) != 0)
        return false;
    const auto bit = std::uint16_t(1u << unsigned(digit - 1));
    // Only a mark the grid allows is there to strike out.
    if (!(sudoku::notesFor(m_working)[std::size_t(index(row, col))] & bit))
        return false;
    Square to = square(index(row, col));
    to.struck ^= bit;
    change(index(row, col), to);
    return true;
}

void SudokuGrid::clearStruck(int row, int col)
{
    Square to = square(index(row, col));
    to.struck = 0;
    change(index(row, col), to);
}

int SudokuGrid::wrongSquare() const
{
    for (int i = 0; i < kCells; ++i)
        if (m_working[std::size_t(i)] != 0 && m_working[std::size_t(i)] != m_solution[std::size_t(i)])
            return i;
    return -1;
}

bool SudokuGrid::struckAreRight() const
{
    for (std::size_t i = 0; i < m_struck.size(); ++i)
        if (m_working[i] == 0 && (m_struck[i] >> unsigned(m_solution[i] - 1) & 1u))
            return false;
    return true;
}

void SudokuGrid::set(int row, int col, int value)
{
    if (isClue(row, col))
        return;
    Square to = square(index(row, col));
    to.value = value;
    if (value != 0) // a digit clears its square's notes; emptying it does not
        to.marks = 0;
    change(index(row, col), to);
}

void SudokuGrid::toggleMark(int row, int col, int digit)
{
    // A square holding a digit takes no notes: they are drawn only on an empty
    // square, so they would change unseen and come back when the digit is
    // cleared (GHUB-0224).
    if (isClue(row, col) || value(row, col) != 0 || digit < 1 || digit > 9)
        return;
    Square to = square(index(row, col));
    to.marks ^= std::uint16_t(1u << unsigned(digit - 1));
    change(index(row, col), to);
}

bool SudokuGrid::conflicts(int row, int col) const
{
    const int v = value(row, col);
    if (v == 0)
        return false;

    for (int i = 0; i < kSize; ++i) {
        if (i != col && value(row, i) == v)
            return true;
        if (i != row && value(i, col) == v)
            return true;
    }
    const int boxRow = (row / 3) * 3;
    const int boxCol = (col / 3) * 3;
    for (int r = 0; r < 3; ++r) {
        for (int c = 0; c < 3; ++c) {
            const int rr = boxRow + r;
            const int cc = boxCol + c;
            if ((rr != row || cc != col) && value(rr, cc) == v)
                return true;
        }
    }
    return false;
}

bool SudokuGrid::solved() const
{
    return m_working == m_solution;
}

int SudokuGrid::emptyCount() const
{
    return int(std::count(m_working.begin(), m_working.end(), 0));
}

// ---------------------------------------------------------------------------
// Saving the puzzle
// ---------------------------------------------------------------------------

namespace {

// True when `grid` is a completed Sudoku: every row, column and box holds each
// digit 1-9 exactly once. This is the check that makes a restored puzzle a
// puzzle rather than an arbitrary blob of digits -- everything else about the
// save is measured against the solution, so if the solution is real the rest
// cannot be nonsense.
bool isCompleteSolution(const std::array<int, SudokuGrid::kCells>& grid)
{
    constexpr int kSize = SudokuGrid::kSize;
    for (int i = 0; i < kSize; ++i) {
        std::uint16_t row = 0;
        std::uint16_t col = 0;
        std::uint16_t box = 0;
        for (int j = 0; j < kSize; ++j) {
            const int r = grid[SudokuGrid::index(i, j)];
            const int c = grid[SudokuGrid::index(j, i)];
            const int b = grid[SudokuGrid::index((i / 3) * 3 + j / 3, (i % 3) * 3 + j % 3)];
            if (r < 1 || r > 9 || c < 1 || c > 9 || b < 1 || b > 9)
                return false;
            row |= std::uint16_t(1u << unsigned(r));
            col |= std::uint16_t(1u << unsigned(c));
            box |= std::uint16_t(1u << unsigned(b));
        }
        constexpr std::uint16_t kAllNine = 0x03fe;   // bits 1..9
        if (row != kAllNine || col != kAllNine || box != kAllNine)
            return false;
    }
    return true;
}

} // namespace

void SudokuGrid::save(QDataStream& out) const
{
    for (int v : m_solution)
        out << qint8(v);
    for (int v : m_puzzle)
        out << qint8(v);
    for (int v : m_working)
        out << qint8(v);
    for (std::uint16_t m : m_marks)
        out << quint16(m);
}

bool SudokuGrid::load(QDataStream& in)
{
    std::array<int, kCells> solution {};
    std::array<int, kCells> puzzle {};
    std::array<int, kCells> working {};
    std::array<std::uint16_t, kCells> marks {};

    auto readDigits = [&in](std::array<int, kCells>& into, int low) {
        for (int& v : into) {
            qint8 value = 0;
            in >> value;
            if (value < low || value > 9)
                return false;
            v = value;
        }
        return in.status() == QDataStream::Ok;
    };

    if (!readDigits(solution, 1) || !readDigits(puzzle, 0) || !readDigits(working, 0))
        return false;
    for (std::uint16_t& m : marks) {
        quint16 value = 0;
        in >> value;
        // One bit per digit, bit 0 for 1 to bit 8 for 9, as toggleMark() sets
        // them.
        if ((value & ~0x01ffu) != 0)
            return false;
        m = value;
    }
    if (in.status() != QDataStream::Ok)
        return false;

    if (!isCompleteSolution(solution))
        return false;

    for (int i = 0; i < kCells; ++i) {
        // A clue is a cell of the solution shown from the start, so it must
        // agree with it -- and the working grid must still show it, because
        // set() refuses to write over a clue.
        if (puzzle[i] != 0) {
            if (puzzle[i] != solution[i] || working[i] != puzzle[i] || marks[i] != 0)
                return false;
        }
        // set() clears a square's marks and toggleMark() refuses a filled one,
        // so marks never sit under a digit.
        if (working[i] != 0 && marks[i] != 0)
            return false;
    }
    // generate() keeps only puzzles with one solution; with two, the stored
    // one is a guess and solved() could refuse a correct grid.
    if (countSolutions(puzzle, 2) != 1)
        return false;

    m_solution = solution;
    m_puzzle = puzzle;
    m_working = working;
    m_marks = marks;
    m_struck.fill(0);
    m_done.clear();
    m_undone.clear();
    return true;
}

bool SudokuGrid::possible(int cell, const Square& s) const
{
    return m_puzzle[std::size_t(cell)] == 0 && s.value >= 0 && s.value <= 9 && (s.marks & ~0x01ffu) == 0
        && (s.struck & ~0x01ffu) == 0 && (s.value == 0 || s.marks == 0);
}

void SudokuGrid::saveHistory(QDataStream& out) const
{
    for (const std::uint16_t s : m_struck)
        out << quint16(s);
    const auto writeSquare = [&out](const Square& s) { out << quint8(s.value) << quint16(s.marks) << quint16(s.struck); };
    for (const std::vector<Change>* list : { &m_done, &m_undone }) {
        const std::size_t count = std::min(list->size(), kSavedChanges);
        out << quint32(count);
        for (std::size_t i = list->size() - count; i < list->size(); ++i) {
            const Change& c = (*list)[i];
            out << quint8(c.cell);
            writeSquare(c.before);
            writeSquare(c.after);
        }
    }
}

bool SudokuGrid::loadHistory(QDataStream& in)
{
    std::array<std::uint16_t, kCells> struck {};
    for (std::size_t i = 0; i < struck.size(); ++i) {
        quint16 value = 0;
        in >> value;
        if ((value & ~0x01ffu) != 0 || (value != 0 && m_puzzle[i] != 0))
            return false;
        struck[i] = value;
    }
    const auto readSquare = [&in] {
        quint8 value = 0;
        quint16 marks = 0;
        quint16 struckOut = 0;
        in >> value >> marks >> struckOut;
        return Square { value, marks, struckOut };
    };
    std::array<std::vector<Change>, 2> lists;
    for (std::size_t which = 0; which < lists.size(); ++which) {
        quint32 count = 0;
        in >> count;
        if (in.status() != QDataStream::Ok || count > kSavedChanges)
            return false;
        for (quint32 i = 0; i < count; ++i) {
            quint8 cell = 0;
            in >> cell;
            const Square before = readSquare();
            const Square after = readSquare();
            if (in.status() != QDataStream::Ok || cell >= kCells || !possible(cell, before) || !possible(cell, after))
                return false;
            lists[which].push_back({ cell, before, after });
        }
    }
    // Walk both ways from the grid as it stands: every change has to meet the
    // square the one after it left.
    const auto leadsHere = [&](const std::vector<Change>& list, bool back) {
        std::array<Square, kCells> at {};
        for (int i = 0; i < kCells; ++i) {
            at[std::size_t(i)] = square(i);
            at[std::size_t(i)].struck = struck[std::size_t(i)];
        }
        return std::all_of(list.rbegin(), list.rend(), [&at, back](const Change& c) {
            Square& s = at[std::size_t(c.cell)];
            const bool meets = s == (back ? c.after : c.before);
            s = back ? c.before : c.after;
            return meets;
        });
    };
    if (!leadsHere(lists[0], true) || !leadsHere(lists[1], false))
        return false;
    m_struck = struck;
    m_done = std::move(lists[0]);
    m_undone = std::move(lists[1]);
    return true;
}
