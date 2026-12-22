#include "sudokusolver.h"

#include <algorithm>
#include <bit>

namespace sudoku {

namespace {

constexpr std::uint16_t bit(int digit) { return std::uint16_t(1u << unsigned(digit - 1)); }
int count(std::uint16_t notes) { return std::popcount(notes); }
int onlyDigit(std::uint16_t notes) { return std::countr_zero(notes) + 1; }

int rowOf(int square) { return square / kSide; }
int columnOf(int square) { return kSide + square % kSide; }
int boxOf(int square) { return 2 * kSide + square / (3 * kSide) * 3 + square % kSide / 3; }

bool inUnit(int square, int unit)
{
    return rowOf(square) == unit || columnOf(square) == unit || boxOf(square) == unit;
}

bool sees(int a, int b)
{
    return a != b && (rowOf(a) == rowOf(b) || columnOf(a) == columnOf(b) || boxOf(a) == boxOf(b));
}

bool has(const std::vector<int>& list, int value)
{
    return std::find(list.begin(), list.end(), value) != list.end();
}

std::vector<int> places(const Notes& notes, int unit, int digit)
{
    std::vector<int> found;
    for (const int square : unitSquares(unit))
        if (notes[std::size_t(square)] & bit(digit))
            found.push_back(square);
    return found;
}

std::vector<int> emptyIn(const Digits& digits, int unit)
{
    std::vector<int> found;
    for (const int square : unitSquares(unit))
        if (digits[std::size_t(square)] == 0)
            found.push_back(square);
    return found;
}

void rule(Step& step, const Notes& notes, int square, std::uint16_t out)
{
    out = std::uint16_t(out & notes[std::size_t(square)]);
    if (out != 0)
        step.removed.emplace_back(square, out);
}

// Every way to choose `size` of `from`, handed to `use` until it says stop.
template <typename Use>
bool choose(const std::vector<int>& from, int size, std::vector<int>& taken, std::size_t start, const Use& use)
{
    if (int(taken.size()) == size)
        return use(taken);
    for (std::size_t i = start; i < from.size(); ++i) {
        taken.push_back(from[i]);
        if (choose(from, size, taken, i + 1, use))
            return true;
        taken.pop_back();
    }
    return false;
}

using Found = std::optional<Step>;

Found lastSquare(const Digits& digits, const Notes& notes)
{
    for (int unit = 0; unit < kUnits; ++unit) {
        const std::vector<int> empty = emptyIn(digits, unit);
        if (empty.size() == 1 && count(notes[std::size_t(empty[0])]) == 1) {
            const int digit = onlyDigit(notes[std::size_t(empty[0])]);
            return Step { Technique::LastSquare, { unit }, {}, bit(digit), empty[0], digit, {} };
        }
    }
    return std::nullopt;
}

Found hiddenSingle(const Notes& notes)
{
    // Boxes first: they are the easiest to scan.
    for (int i = 0; i < kUnits; ++i) {
        const int unit = (i + 2 * kSide) % kUnits;
        for (int digit = 1; digit <= kSide; ++digit) {
            const std::vector<int> at = places(notes, unit, digit);
            if (at.size() == 1)
                return Step { Technique::HiddenSingle, { unit }, {}, bit(digit), at[0], digit, {} };
        }
    }
    return std::nullopt;
}

Found nakedSingle(const Notes& notes)
{
    for (int square = 0; square < kSquares; ++square)
        if (count(notes[std::size_t(square)]) == 1) {
            const int digit = onlyDigit(notes[std::size_t(square)]);
            return Step { Technique::NakedSingle, {}, { square }, bit(digit), square, digit, {} };
        }
    return std::nullopt;
}

Found lockedDigit(const Notes& notes)
{
    for (int unit = kUnits - 1; unit >= 0; --unit)
        for (int digit = 1; digit <= kSide; ++digit) {
            const std::vector<int> at = places(notes, unit, digit);
            if (at.size() < 2 || at.size() > 3)
                continue;
            for (const int other : { rowOf(at[0]), columnOf(at[0]), boxOf(at[0]) }) {
                if (other == unit || !std::all_of(at.begin(), at.end(), [other](int s) { return inUnit(s, other); }))
                    continue;
                Step step { Technique::LockedDigit, { unit, other }, at, bit(digit), -1, 0, {} };
                for (const int square : unitSquares(other))
                    if (!inUnit(square, unit))
                        rule(step, notes, square, bit(digit));
                if (!step.removed.empty())
                    return step;
            }
        }
    return std::nullopt;
}

Found nakedSet(const Digits& digits, const Notes& notes, int size)
{
    Found found;
    for (int unit = 0; unit < kUnits && !found; ++unit) {
        std::vector<int> taken;
        choose(emptyIn(digits, unit), size, taken, 0, [&](const std::vector<int>& squares) {
            std::uint16_t held = 0;
            for (const int square : squares)
                held |= notes[std::size_t(square)];
            if (count(held) != size)
                return false;
            Step step { size == 2 ? Technique::NakedPair : Technique::NakedTriple, { unit }, squares, held, -1, 0, {} };
            for (const int square : unitSquares(unit))
                if (!has(squares, square))
                    rule(step, notes, square, held);
            if (step.removed.empty())
                return false;
            found = std::move(step);
            return true;
        });
    }
    return found;
}

Found hiddenSet(const Notes& notes, int size)
{
    Found found;
    for (int unit = 0; unit < kUnits && !found; ++unit) {
        std::vector<int> open;
        for (int digit = 1; digit <= kSide; ++digit)
            if (!places(notes, unit, digit).empty())
                open.push_back(digit);
        std::vector<int> taken;
        choose(open, size, taken, 0, [&](const std::vector<int>& chosen) {
            std::uint16_t held = 0;
            for (const int digit : chosen)
                held |= bit(digit);
            std::vector<int> squares;
            for (const int square : unitSquares(unit))
                if (notes[std::size_t(square)] & held)
                    squares.push_back(square);
            if (int(squares.size()) != size)
                return false;
            Step step { size == 2 ? Technique::HiddenPair : Technique::HiddenTriple, { unit }, squares, held, -1, 0, {} };
            for (const int square : squares)
                rule(step, notes, square, std::uint16_t(~held));
            if (step.removed.empty())
                return false;
            found = std::move(step);
            return true;
        });
    }
    return found;
}

// An X-wing, or a swordfish with three lines.
Found fish(const Notes& notes, int size)
{
    Found found;
    for (const bool rows : { true, false })
        for (int digit = 1; digit <= kSide && !found; ++digit) {
            std::vector<int> lines;
            for (int i = 0; i < kSide; ++i) {
                const int unit = rows ? i : kSide + i;
                const int n = int(places(notes, unit, digit).size());
                if (n >= 2 && n <= size)
                    lines.push_back(unit);
            }
            std::vector<int> taken;
            choose(lines, size, taken, 0, [&](const std::vector<int>& chosen) {
                std::vector<int> squares;
                std::vector<int> across;
                for (const int unit : chosen)
                    for (const int square : places(notes, unit, digit)) {
                        squares.push_back(square);
                        const int cross = rows ? columnOf(square) : rowOf(square);
                        if (!has(across, cross))
                            across.push_back(cross);
                    }
                if (int(across.size()) != size)
                    return false;
                Step step { size == 2 ? Technique::XWing : Technique::Swordfish, chosen, squares, bit(digit), -1, 0, {} };
                step.units.insert(step.units.end(), across.begin(), across.end());
                for (const int unit : across)
                    for (const int square : unitSquares(unit))
                        if (!has(squares, square))
                            rule(step, notes, square, bit(digit));
                if (step.removed.empty())
                    return false;
                found = std::move(step);
                return true;
            });
        }
    return found;
}

Found yWing(const Notes& notes)
{
    for (int middle = 0; middle < kSquares; ++middle) {
        const std::uint16_t own = notes[std::size_t(middle)];
        if (count(own) != 2)
            continue;
        for (int a = 0; a < kSquares; ++a) {
            const std::uint16_t first = notes[std::size_t(a)];
            if (!sees(a, middle) || count(first) != 2 || count(first & own) != 1)
                continue;
            const std::uint16_t shared = std::uint16_t(first & ~own);
            const std::uint16_t wanted = std::uint16_t(shared | (own & ~first));
            for (int b = a + 1; b < kSquares; ++b) {
                if (!sees(b, middle) || notes[std::size_t(b)] != wanted)
                    continue;
                Step step { Technique::YWing, {}, { middle, a, b }, shared, -1, 0, {} };
                for (int square = 0; square < kSquares; ++square)
                    if (square != middle && sees(square, a) && sees(square, b))
                        rule(step, notes, square, shared);
                if (!step.removed.empty())
                    return step;
            }
        }
    }
    return std::nullopt;
}

} // namespace

const std::array<int, kSide>& unitSquares(int unit)
{
    static const auto all = [] {
        std::array<std::array<int, kSide>, kUnits> units {};
        std::array<std::size_t, kUnits> next {};
        for (int square = 0; square < kSquares; ++square)
            for (const int u : { rowOf(square), columnOf(square), boxOf(square) })
                units[std::size_t(u)][next[std::size_t(u)]++] = square;
        return units;
    }();
    return all[std::size_t(unit)];
}

Notes notesFor(const Digits& digits)
{
    std::array<std::uint16_t, kUnits> used {};
    for (int square = 0; square < kSquares; ++square)
        if (digits[std::size_t(square)] != 0)
            for (const int unit : { rowOf(square), columnOf(square), boxOf(square) })
                used[std::size_t(unit)] |= bit(digits[std::size_t(square)]);
    Notes notes {};
    for (int square = 0; square < kSquares; ++square)
        if (digits[std::size_t(square)] == 0)
            notes[std::size_t(square)] = std::uint16_t(
                0x1ff & ~(used[std::size_t(rowOf(square))] | used[std::size_t(columnOf(square))]
                          | used[std::size_t(boxOf(square))]));
    return notes;
}

std::optional<Step> find(Technique technique, const Digits& digits, const Notes& notes)
{
    switch (technique) {
    case Technique::LastSquare:   return lastSquare(digits, notes);
    case Technique::HiddenSingle: return hiddenSingle(notes);
    case Technique::NakedSingle:  return nakedSingle(notes);
    case Technique::LockedDigit:  return lockedDigit(notes);
    case Technique::NakedPair:    return nakedSet(digits, notes, 2);
    case Technique::HiddenPair:   return hiddenSet(notes, 2);
    case Technique::NakedTriple:  return nakedSet(digits, notes, 3);
    case Technique::HiddenTriple: return hiddenSet(notes, 3);
    case Technique::XWing:        return fish(notes, 2);
    case Technique::YWing:        return yWing(notes);
    case Technique::Swordfish:    return fish(notes, 3);
    case Technique::Trial:        break;
    }
    return std::nullopt;
}

std::optional<Step> nextStep(const Digits& digits, const Notes& notes)
{
    for (int t = 0; t < int(Technique::Trial); ++t)
        if (Found f = find(Technique(t), digits, notes))
            return f;
    return std::nullopt;
}

void apply(const Step& step, Digits& digits, Notes& notes)
{
    for (const auto& [square, out] : step.removed)
        notes[std::size_t(square)] &= std::uint16_t(~out);
    if (!step.places())
        return;
    digits[std::size_t(step.square)] = step.digit;
    notes[std::size_t(step.square)] = 0;
    for (int square = 0; square < kSquares; ++square)
        if (sees(square, step.square))
            notes[std::size_t(square)] &= std::uint16_t(~bit(step.digit));
}

bool holds(const Step& step, const Digits& digits, const Notes& notes)
{
    const auto note = [&notes](int square) { return notes[std::size_t(square)]; };
    // The squares of a unit that can take any of the step's digits.
    const auto takers = [&](int unit) {
        std::vector<int> found;
        for (const int square : unitSquares(unit))
            if (note(square) & step.digits)
                found.push_back(square);
        return found;
    };
    const auto within = [](const std::vector<int>& some, const std::vector<int>& all) {
        return std::all_of(some.begin(), some.end(), [&all](int square) { return has(all, square); });
    };
    const auto all = [&step](const auto& test) {
        return std::all_of(step.removed.begin(), step.removed.end(),
                           [&test](const auto& r) { return test(r.first, r.second); });
    };
    const auto onlyStepDigits = [&step](std::uint16_t out) { return (out & ~step.digits) == 0; };

    switch (step.technique) {
    case Technique::LastSquare:
        return emptyIn(digits, step.units[0]) == std::vector<int> { step.square } && note(step.square) == bit(step.digit);
    case Technique::HiddenSingle:
        return takers(step.units[0]) == std::vector<int> { step.square };
    case Technique::NakedSingle:
        return note(step.square) == bit(step.digit);
    case Technique::LockedDigit:
        return within(takers(step.units[0]), step.squares)
            && std::all_of(step.squares.begin(), step.squares.end(),
                           [&step](int square) { return inUnit(square, step.units[1]); })
            && all([&](int square, std::uint16_t out) {
                   return onlyStepDigits(out) && inUnit(square, step.units[1]) && !inUnit(square, step.units[0]);
               });
    case Technique::NakedPair:
    case Technique::NakedTriple:
        return count(step.digits) == int(step.squares.size())
            && std::all_of(step.squares.begin(), step.squares.end(),
                           [&](int square) { return inUnit(square, step.units[0]) && onlyStepDigits(note(square)); })
            && all([&](int square, std::uint16_t out) {
                   return onlyStepDigits(out) && inUnit(square, step.units[0]) && !has(step.squares, square);
               });
    case Technique::HiddenPair:
    case Technique::HiddenTriple:
        return count(step.digits) == int(step.squares.size()) && within(takers(step.units[0]), step.squares)
            && all([&](int square, std::uint16_t out) { return (out & step.digits) == 0 && has(step.squares, square); });
    case Technique::XWing:
    case Technique::Swordfish: {
        const std::size_t size = step.units.size() / 2;
        for (std::size_t i = 0; i < size; ++i)
            for (const int square : takers(step.units[i]))
                if (std::none_of(step.units.begin() + std::ptrdiff_t(size), step.units.end(),
                                 [square](int unit) { return inUnit(square, unit); }))
                    return false;
        return all([&](int square, std::uint16_t out) {
            const auto in = [square](int unit) { return inUnit(square, unit); };
            return onlyStepDigits(out)
                && std::none_of(step.units.begin(), step.units.begin() + std::ptrdiff_t(size), in)
                && std::any_of(step.units.begin() + std::ptrdiff_t(size), step.units.end(), in);
        });
    }
    case Technique::YWing: {
        const int middle = step.squares[0];
        const int a = step.squares[1];
        const int b = step.squares[2];
        // Whichever digit the middle takes, one wing is left with the shared one.
        return sees(middle, a) && sees(middle, b) && count(note(middle)) == 2
            && note(a) == ((note(middle) & note(a)) | step.digits) && note(b) == ((note(middle) & note(b)) | step.digits)
            && ((note(a) | note(b)) & note(middle)) == note(middle) && count(note(a)) == 2 && count(note(b)) == 2
            && all([&](int square, std::uint16_t out) {
                   return onlyStepDigits(out) && sees(square, a) && sees(square, b);
               });
    }
    case Technique::Trial:
        return false;
    }
    return false;
}

std::vector<Step> stepsToNextDigit(const Digits& digits, const Notes& notes)
{
    std::vector<Step> steps;
    Digits d = digits;
    Notes n = notes;
    while (steps.empty() || !steps.back().places()) {
        std::optional<Step> step = nextStep(d, n);
        if (!step)
            return {};
        apply(*step, d, n);
        steps.push_back(std::move(*step));
    }
    // Leave out each step the rest stands without, the latest first.
    for (std::size_t skip = steps.size() - 1; skip-- > 0;) {
        std::vector<Step> fewer = steps;
        fewer.erase(fewer.begin() + std::ptrdiff_t(skip));
        d = digits;
        n = notes;
        bool stands = true;
        for (const Step& step : fewer) {
            stands = stands && holds(step, d, n);
            apply(step, d, n);
        }
        if (stands)
            steps = std::move(fewer);
    }
    return steps;
}

Technique hardest(Digits puzzle)
{
    Notes notes = notesFor(puzzle);
    Technique most = Technique::LastSquare;
    while (std::find(puzzle.begin(), puzzle.end(), 0) != puzzle.end()) {
        const std::optional<Step> step = nextStep(puzzle, notes);
        if (!step)
            return Technique::Trial;
        most = std::max(most, step->technique);
        apply(*step, puzzle, notes);
    }
    return most;
}

} // namespace sudoku
