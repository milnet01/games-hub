#include "minesolver.h"

#include "minefield.h"

#include <algorithm>
#include <array>
#include <cstdlib>
#include <utility>

namespace minesolver {

namespace {

enum class Known : std::uint8_t { Unknown, Mine, Safe };

// The squares round one square, at most eight, without a heap allocation: the
// generator asks for them millions of times.
struct Ring {
    std::array<int, 8> at {};
    int count = 0;
    const int* begin() const { return at.data(); }
    const int* end() const { return at.data() + count; }
};

// The rules a person uses, and what they have settled so far.
class Reasoner
{
public:
    explicit Reasoner(const Sight& sight)
        : m_width(sight.width)
        , m_height(sight.height)
        , m_shown(sight.shown)
        , m_known(sight.shown.size(), Known::Unknown)
        , m_need(sight.shown.size(), 0)
        , m_unknown(sight.shown.size(), 0)
        , m_queued(sight.shown.size(), 0)
        , m_minesLeft(sight.mines)
        , m_unknownLeft(int(sight.shown.size()))
    {
        m_rings.reserve(m_shown.size());
        for (int cell = 0; cell < int(m_shown.size()); ++cell)
            m_rings.push_back(ringOf(cell));
        for (int cell = 0; cell < int(m_shown.size()); ++cell)
            if (m_shown[cell] != Sight::kCovered) {
                m_known[cell] = Known::Safe;
                --m_unknownLeft;
            }
        for (int cell = 0; cell < int(m_shown.size()); ++cell)
            if (m_shown[cell] != Sight::kCovered)
                readNumber(cell);
    }

    // The number under a square that a step proved safe.
    void uncover(int cell, int number)
    {
        if (m_shown[cell] != Sight::kCovered)
            return;
        if (m_known[cell] == Known::Unknown)
            settle(cell, Known::Safe);
        m_shown[cell] = std::int8_t(number);
        readNumber(cell);
    }

    // The next step, the simplest first, or nothing when these rules are stuck.
    // The caller applies it before asking again.
    bool next(Certain& out)
    {
        while (!m_simple.empty()) {
            const int cell = m_simple.back();
            m_simple.pop_back();
            m_queued[cell] &= ~1;
            if (oneNumber(cell, out))
                return true;
        }
        while (!m_pairs.empty()) {
            const int cell = m_pairs.back();
            if (twoNumbers(cell, out))
                return true; // left queued: it may settle more yet
            m_pairs.pop_back();
            m_queued[cell] &= ~2;
        }
        return byCount(out);
    }

    void apply(const Certain& step)
    {
        for (const int cell : step.cells)
            settle(cell, step.mine ? Known::Mine : Known::Safe);
    }

    Known known(int cell) const { return m_known[cell]; }
    int shown(int cell) const { return m_shown[cell]; }
    int need(int cell) const { return m_need[cell]; }
    int unknownRound(int cell) const { return m_unknown[cell]; }
    int minesLeft() const { return m_minesLeft; }
    int unknownLeft() const { return m_unknownLeft; }
    int size() const { return int(m_shown.size()); }
    const Ring& ring(int cell) const { return m_rings[cell]; }

    void addKnownMinesRound(int number, std::vector<int>& mines) const
    {
        for (const int cell : ring(number))
            if (m_known[cell] == Known::Mine && std::find(mines.begin(), mines.end(), cell) == mines.end())
                mines.push_back(cell);
    }

private:
    Ring ringOf(int cell) const
    {
        Ring ring;
        const int row = cell / m_width;
        const int col = cell % m_width;
        for (int r = std::max(0, row - 1); r <= std::min(m_height - 1, row + 1); ++r)
            for (int c = std::max(0, col - 1); c <= std::min(m_width - 1, col + 1); ++c)
                if (r != row || c != col)
                    ring.at[std::size_t(ring.count++)] = r * m_width + c;
        return ring;
    }

    bool touches(int a, int b) const
    {
        return std::abs(a / m_width - b / m_width) <= 1 && std::abs(a % m_width - b % m_width) <= 1;
    }

    void queue(int cell)
    {
        if (!(m_queued[cell] & 1))
            m_simple.push_back(cell);
        if (!(m_queued[cell] & 2))
            m_pairs.push_back(cell);
        m_queued[cell] = 3;
    }

    void readNumber(int cell)
    {
        int need = m_shown[cell];
        int unknown = 0;
        for (const int n : ring(cell)) {
            need -= m_known[n] == Known::Mine;
            unknown += m_known[n] == Known::Unknown;
        }
        m_need[cell] = need;
        m_unknown[cell] = unknown;
        queue(cell);
    }

    void settle(int cell, Known as)
    {
        if (m_known[cell] != Known::Unknown)
            return;
        m_known[cell] = as;
        --m_unknownLeft;
        if (as == Known::Mine)
            --m_minesLeft;
        for (const int n : ring(cell)) {
            if (m_shown[n] == Sight::kCovered)
                continue;
            --m_unknown[n];
            if (as == Known::Mine)
                --m_need[n];
            queue(n);
        }
    }

    void collectUnknown(int number, std::vector<int>& cells) const
    {
        for (const int n : ring(number))
            if (m_known[n] == Known::Unknown)
                cells.push_back(n);
    }

    bool oneNumber(int cell, Certain& out) const
    {
        if (m_unknown[cell] == 0)
            return false;
        const bool full = m_need[cell] == 0;
        if (!full && m_need[cell] != m_unknown[cell])
            return false;
        out = {};
        out.why = full ? Why::NumberFull : Why::NumberNeedsAll;
        out.mine = !full;
        out.numbers = { cell };
        collectUnknown(cell, out.cells);
        return true;
    }

    // Two numbers that share covered squares. If `more` needs so many mines
    // beyond what `fewer` needs that every square it does not share must be
    // one, then those squares are mines, and the shared ones hold every mine
    // `fewer` still needs.
    bool twoNumbers(int cell, Certain& out) const
    {
        if (m_unknown[cell] == 0)
            return false;
        const int row = cell / m_width;
        const int col = cell % m_width;
        for (int r = std::max(0, row - 2); r <= std::min(m_height - 1, row + 2); ++r)
            for (int c = std::max(0, col - 2); c <= std::min(m_width - 1, col + 2); ++c) {
                const int other = r * m_width + c;
                if (other == cell || m_shown[other] == Sight::kCovered || m_unknown[other] == 0)
                    continue;
                if (compare(cell, other, out) || compare(other, cell, out))
                    return true;
            }
        return false;
    }

    bool compare(int more, int fewer, Certain& out) const
    {
        int shared = 0;
        for (const int n : ring(more))
            shared += m_known[n] == Known::Unknown && touches(n, fewer);
        const int moreAlone = m_unknown[more] - shared;
        const int fewerAlone = m_unknown[fewer] - shared;
        if (shared == 0 || m_need[more] - m_need[fewer] != moreAlone || moreAlone + fewerAlone == 0)
            return false;
        // One step says one thing: the safe squares first, the mines when it
        // is asked again.
        const bool safe = fewerAlone > 0;
        const int from = safe ? fewer : more;
        const int against = safe ? more : fewer;
        out = {};
        out.why = safe ? Why::SharedSafe : Why::SharedMine;
        out.mine = !safe;
        out.numbers = { from, against };
        for (const int n : ring(from))
            if (m_known[n] == Known::Unknown && !touches(n, against))
                out.cells.push_back(n);
        return true;
    }

    bool byCount(Certain& out) const
    {
        if (m_unknownLeft == 0 || m_minesLeft != 0)
            return false;
        out = {};
        out.why = Why::AllMinesFound;
        for (int cell = 0; cell < size(); ++cell)
            if (m_known[cell] == Known::Unknown)
                out.cells.push_back(cell);
        return true;
    }

    int m_width;
    int m_height;
    std::vector<std::int8_t> m_shown;
    std::vector<Known> m_known;
    std::vector<int> m_need;    // mines a number still has to place
    std::vector<int> m_unknown; // squares round a number not yet settled
    std::vector<std::uint8_t> m_queued;
    std::vector<int> m_simple;
    std::vector<int> m_pairs;
    std::vector<Ring> m_rings;
    int m_minesLeft;
    int m_unknownLeft;
};

// ---------------------------------------------------------------------------
// Every layout: what the rules above cannot settle, by trying them all.
// ---------------------------------------------------------------------------

struct Sum {
    int number = -1;            // the square whose number this is
    int need = 0;
    std::vector<int> groups;
};

// One stretch of covered squares whose numbers bear on each other. Squares
// round exactly the same numbers are one group: only how many are mines counts.
struct Stretch {
    std::vector<std::vector<int>> groups;
    std::vector<Sum> sums;
    int cells = 0;
};

class Layouts
{
public:
    Layouts(const Stretch& stretch, long long& budget)
        : m_stretch(stretch)
        , m_budget(budget)
        , m_left(stretch.sums.size())
        , m_room(stretch.sums.size(), 0)
        , m_of(stretch.groups.size())
        , m_count(stretch.groups.size(), 0)
        , empty(stretch.groups.size(), std::vector<char>(std::size_t(stretch.cells) + 1, 0))
        , mined(empty)
    {
        for (std::size_t s = 0; s < stretch.sums.size(); ++s) {
            m_left[s] = stretch.sums[s].need;
            for (const int g : stretch.sums[s].groups) {
                m_room[s] += int(stretch.groups[std::size_t(g)].size());
                m_of[std::size_t(g)].push_back(int(s));
            }
        }
    }

    // Looks at every layout. False when the budget ran out first.
    bool all() { return walk(0, 0); }

private:
    bool walk(std::size_t g, int mines)
    {
        if (--m_budget < 0)
            return false;
        if (g == m_stretch.groups.size()) {
            for (std::size_t i = 0; i < m_count.size(); ++i) {
                if (m_count[i] > 0)
                    mined[i][std::size_t(mines)] = 1;
                if (m_count[i] < int(m_stretch.groups[i].size()))
                    empty[i][std::size_t(mines)] = 1;
            }
            return true;
        }
        const int size = int(m_stretch.groups[g].size());
        for (int n = 0; n <= size; ++n) {
            bool fits = true;
            for (const int s : m_of[g]) {
                m_left[std::size_t(s)] -= n;
                m_room[std::size_t(s)] -= size;
                fits = fits && m_left[std::size_t(s)] >= 0 && m_left[std::size_t(s)] <= m_room[std::size_t(s)];
            }
            m_count[g] = n;
            const bool within = !fits || walk(g + 1, mines + n);
            for (const int s : m_of[g]) {
                m_left[std::size_t(s)] += n;
                m_room[std::size_t(s)] += size;
            }
            if (!within)
                return false;
        }
        return true;
    }

    const Stretch& m_stretch;
    long long& m_budget;
    std::vector<int> m_left;
    std::vector<int> m_room;
    std::vector<std::vector<int>> m_of;
    std::vector<int> m_count;

public:
    // By group, then by how many mines the whole stretch holds: whether some
    // layout leaves a square of the group empty, or puts a mine on one.
    std::vector<std::vector<char>> empty;
    std::vector<std::vector<char>> mined;
};

// The stretches the given numbers make between them.
std::vector<Stretch> stretchesOf(const Reasoner& r, const std::vector<int>& numbers)
{
    std::vector<int> cells;
    for (const int number : numbers)
        for (const int n : r.ring(number))
            if (r.known(n) == Known::Unknown)
                cells.push_back(n);
    std::sort(cells.begin(), cells.end());
    cells.erase(std::unique(cells.begin(), cells.end()), cells.end());

    std::vector<std::vector<int>> readBy(cells.size());
    for (int i = 0; i < int(numbers.size()); ++i)
        for (const int n : r.ring(numbers[std::size_t(i)]))
            if (r.known(n) == Known::Unknown)
                readBy[std::size_t(std::lower_bound(cells.begin(), cells.end(), n) - cells.begin())].push_back(i);

    std::vector<Stretch> found;
    std::vector<char> numberDone(numbers.size(), 0);
    std::vector<char> cellDone(cells.size(), 0);
    for (std::size_t start = 0; start < cells.size(); ++start) {
        if (cellDone[start])
            continue;
        Stretch s;
        std::vector<std::vector<int>> groupReadBy;
        std::vector<int> mine; // the numbers of this stretch, nearest first
        const auto take = [&](std::size_t cell) {
            if (cellDone[cell])
                return;
            cellDone[cell] = 1;
            ++s.cells;
            const auto same = std::find(groupReadBy.begin(), groupReadBy.end(), readBy[cell]);
            if (same != groupReadBy.end()) {
                s.groups[std::size_t(same - groupReadBy.begin())].push_back(cells[cell]);
            } else {
                groupReadBy.push_back(readBy[cell]);
                s.groups.push_back({ cells[cell] });
            }
            for (const int i : readBy[cell])
                if (!numberDone[std::size_t(i)]) {
                    numberDone[std::size_t(i)] = 1;
                    mine.push_back(i);
                }
        };
        take(start);
        for (std::size_t i = 0; i < mine.size(); ++i)
            for (const int n : r.ring(numbers[std::size_t(mine[i])]))
                if (r.known(n) == Known::Unknown)
                    take(std::size_t(std::lower_bound(cells.begin(), cells.end(), n) - cells.begin()));
        for (const int i : mine) {
            Sum sum;
            sum.number = numbers[std::size_t(i)];
            sum.need = r.need(sum.number);
            for (std::size_t g = 0; g < s.groups.size(); ++g)
                if (std::find(groupReadBy[g].begin(), groupReadBy[g].end(), i) != groupReadBy[g].end())
                    sum.groups.push_back(int(g));
            s.sums.push_back(std::move(sum));
        }
        found.push_back(std::move(s));
    }
    return found;
}

// Whether the numbers alone rule out `mine` on `cell`. False when it could be
// so, and when the budget ran out before it was settled.
bool ruledOut(const Reasoner& r, const std::vector<int>& numbers, int cell, bool mine, long long budget)
{
    for (const Stretch& s : stretchesOf(r, numbers))
        for (std::size_t g = 0; g < s.groups.size(); ++g) {
            if (std::find(s.groups[g].begin(), s.groups[g].end(), cell) == s.groups[g].end())
                continue;
            Layouts layouts(s, budget);
            if (!layouts.all())
                return false;
            const std::vector<char>& can = mine ? layouts.mined[g] : layouts.empty[g];
            return std::none_of(can.begin(), can.end(), [](char c) { return c != 0; });
        }
    return false;
}

constexpr long long kLayoutBudget = 400000;
constexpr long long kTrimBudget = 20000;

// Leaves out each number the proof stands without, so the hint lights as few
// as it can. The farthest go first.
void trimNumbers(const Reasoner& r, int width, int cell, bool mine, std::vector<int>& numbers)
{
    const auto far = [width, cell](int n) {
        return std::max(std::abs(n / width - cell / width), std::abs(n % width - cell % width));
    };
    std::stable_sort(numbers.begin(), numbers.end(), [&far](int a, int b) { return far(a) > far(b); });
    for (std::size_t i = 0; i < numbers.size();) {
        std::vector<int> fewer = numbers;
        fewer.erase(fewer.begin() + std::ptrdiff_t(i));
        if (ruledOut(r, fewer, cell, !mine, kTrimBudget))
            numbers = std::move(fewer);
        else
            ++i;
    }
    std::reverse(numbers.begin(), numbers.end());
}

// Tries every layout. Returns whether it saw them all.
bool everyLayout(const Reasoner& r, int width, const std::vector<bool>& flagged, Certain& out)
{
    std::vector<int> numbers;
    for (int cell = 0; cell < r.size(); ++cell)
        if (r.shown(cell) != Sight::kCovered && r.unknownRound(cell) > 0)
            numbers.push_back(cell);
    const std::vector<Stretch> stretches = stretchesOf(r, numbers);

    long long budget = kLayoutBudget;
    bool complete = true;
    std::vector<Layouts> layouts;
    layouts.reserve(stretches.size());
    // How many mines each stretch can hold. One the search did not finish may
    // hold any number, which rules nothing out.
    std::vector<std::vector<char>> holds;
    std::vector<char> finished;
    int away = r.unknownLeft(); // squares no number touches
    for (const Stretch& s : stretches) {
        layouts.emplace_back(s, budget);
        finished.push_back(layouts.back().all());
        complete = complete && finished.back();
        std::vector<char> can(std::size_t(s.cells) + 1, finished.back() ? 0 : 1);
        if (finished.back())
            for (std::size_t g = 0; g < s.groups.size(); ++g)
                for (std::size_t k = 0; k < can.size(); ++k)
                    can[k] = can[k] || layouts.back().empty[g][k] || layouts.back().mined[g][k];
        holds.push_back(std::move(can));
        away -= s.cells;
    }

    // The mine totals the stretches other than `skip` can hold between them.
    const auto totals = [&holds](std::size_t skip) {
        std::vector<char> sum { 1 };
        for (std::size_t i = 0; i < holds.size(); ++i) {
            if (i == skip)
                continue;
            std::vector<char> wider(sum.size() + holds[i].size() - 1, 0);
            for (std::size_t a = 0; a < sum.size(); ++a)
                for (std::size_t b = 0; sum[a] && b < holds[i].size(); ++b)
                    wider[a + b] = wider[a + b] || holds[i][b];
            sum = std::move(wider);
        }
        return sum;
    };
    // What is left over has to fit on the squares no number touches.
    const int left = r.minesLeft();
    const auto possible = [left, away](const std::vector<char>& here, const std::vector<char>& others) {
        for (std::size_t a = 0; a < here.size(); ++a)
            for (std::size_t b = 0; here[a] && b < others.size(); ++b)
                if (others[b] && int(a + b) <= left && int(a + b) >= left - away)
                    return true;
        return false;
    };
    const auto none = [](const std::vector<char>& can) {
        return std::none_of(can.begin(), can.end(), [](char c) { return c != 0; });
    };

    std::optional<Certain> mine;
    for (std::size_t i = 0; i < stretches.size(); ++i) {
        if (!finished[i])
            continue;
        const std::vector<char> others = totals(i);
        for (std::size_t g = 0; g < stretches[i].groups.size(); ++g) {
            const std::vector<char>& mined = layouts[i].mined[g];
            const std::vector<char>& empty = layouts[i].empty[g];
            const bool safe = !possible(mined, others);
            if (!safe && (mine || possible(empty, others)))
                continue;
            Certain found;
            found.mine = !safe;
            for (const int cell : stretches[i].groups[g])
                if (safe || !flagged[std::size_t(cell)])
                    found.cells.push_back(cell);
            if (found.cells.empty())
                continue;
            if (none(safe ? mined : empty)) {
                found.why = Why::EveryLayout;
                for (const Sum& sum : stretches[i].sums)
                    found.numbers.push_back(sum.number);
                trimNumbers(r, width, found.cells.front(), found.mine, found.numbers);
            } else {
                found.why = Why::EveryLayoutCounting;
                found.numbers = numbers;
            }
            if (safe) {
                out = std::move(found);
                return complete;
            }
            mine = std::move(found);
        }
    }

    // The squares no number touches: all safe, or all mines, or neither.
    if (away > 0) {
        const std::vector<char> all = totals(stretches.size());
        bool canBeMine = false;
        bool canBeEmpty = false;
        for (int t = 0; t < int(all.size()); ++t)
            if (all[std::size_t(t)] && t <= left && t >= left - away) {
                canBeMine = canBeMine || t < left;
                canBeEmpty = canBeEmpty || t > left - away;
            }
        if (!canBeMine || (!canBeEmpty && !mine)) {
            Certain found;
            found.why = Why::EveryLayoutCounting;
            found.mine = canBeMine;
            found.numbers = numbers;
            for (int cell = 0; cell < r.size(); ++cell) {
                const Ring& ring = r.ring(cell);
                if (r.known(cell) == Known::Unknown && (!found.mine || !flagged[std::size_t(cell)])
                    && std::none_of(ring.begin(), ring.end(), [&r](int n) { return r.shown(n) != Sight::kCovered; }))
                    found.cells.push_back(cell);
            }
            if (!found.cells.empty()) {
                out = std::move(found);
                return complete;
            }
        }
    }
    if (mine)
        out = std::move(*mine);
    return complete;
}

struct Played {
    int opened = 0;
    std::vector<char> open;
    std::vector<int> stuckMines; // unsettled mines beside an open number
};

std::vector<std::int8_t> numbersOf(int width, int height, const std::vector<bool>& mines)
{
    std::vector<std::int8_t> numbers(mines.size(), 0);
    for (int row = 0; row < height; ++row)
        for (int col = 0; col < width; ++col) {
            if (!mines[std::size_t(row * width + col)])
                continue;
            for (int r = std::max(0, row - 1); r <= std::min(height - 1, row + 1); ++r)
                for (int c = std::max(0, col - 1); c <= std::min(width - 1, col + 1); ++c)
                    if (r != row || c != col)
                        ++numbers[std::size_t(r * width + c)];
        }
    return numbers;
}

Played play(int width, int height, int count, const std::vector<bool>& mines, int first)
{
    const std::vector<std::int8_t> numbers = numbersOf(width, height, mines);
    Sight blank { width, height, count, std::vector<std::int8_t>(mines.size(), Sight::kCovered) };
    Reasoner r(blank);
    Played played;
    played.open.assign(mines.size(), 0);
    std::vector<int> toOpen { first };
    Certain step;
    while (true) {
        while (!toOpen.empty()) {
            const int cell = toOpen.back();
            toOpen.pop_back();
            if (played.open[std::size_t(cell)])
                continue;
            played.open[std::size_t(cell)] = 1;
            ++played.opened;
            r.uncover(cell, numbers[std::size_t(cell)]);
            if (numbers[std::size_t(cell)] == 0) // the field spreads through blanks by itself
                for (const int n : r.ring(cell))
                    toOpen.push_back(n);
        }
        if (!r.next(step))
            break;
        r.apply(step);
        if (!step.mine)
            toOpen = step.cells;
    }
    for (int cell = 0; cell < r.size(); ++cell) {
        if (!mines[std::size_t(cell)] || r.known(cell) != Known::Unknown)
            continue;
        const Ring& ring = r.ring(cell);
        if (std::any_of(ring.begin(), ring.end(), [&r](int n) { return r.shown(n) != Sight::kCovered; }))
            played.stuckMines.push_back(cell);
    }
    return played;
}

} // namespace

Sight Sight::of(const Minefield& field)
{
    Sight sight { field.width(), field.height(), field.mines(), {} };
    sight.shown.reserve(field.squares().size());
    for (const Minefield::Square& s : field.squares())
        sight.shown.push_back(s.revealed ? std::int8_t(s.neighbours) : kCovered);
    return sight;
}

Hint hintFor(const Sight& sight, const std::vector<bool>& flagged)
{
    Hint hint;
    if (std::all_of(sight.shown.begin(), sight.shown.end(), [](std::int8_t n) { return n == Sight::kCovered; })) {
        hint.nothingDug = true;
        return hint;
    }

    Reasoner r(sight);
    // Each mine worked out on the way, with the numbers that settled it, so
    // a hint resting on one can show why it is a mine.
    std::vector<std::vector<int>> proof(sight.shown.size());
    std::optional<Certain> mine;
    Certain step;
    bool found = false;
    while (r.next(step)) {
        for (const int number : step.numbers)
            r.addKnownMinesRound(number, step.mines);
        if (!step.mine) {
            found = true;
            break;
        }
        for (const int cell : step.cells) {
            std::vector<int>& why = proof[std::size_t(cell)];
            why = step.numbers;
            for (const int known : step.mines)
                why.insert(why.end(), proof[std::size_t(known)].begin(), proof[std::size_t(known)].end());
            std::sort(why.begin(), why.end());
            why.erase(std::unique(why.begin(), why.end()), why.end());
        }
        r.apply(step);
        if (!mine) {
            Certain shown = step;
            std::erase_if(shown.cells, [&flagged](int cell) { return flagged[std::size_t(cell)]; });
            if (!shown.cells.empty())
                mine = std::move(shown);
        }
    }
    if (!found) {
        step = {};
        hint.mustGuess = everyLayout(r, sight.width, flagged, step);
        found = !step.cells.empty() && !step.mine;
        if (found || (!mine && !step.cells.empty())) {
            for (const int number : step.numbers)
                r.addKnownMinesRound(number, step.mines);
        } else if (mine) {
            step = std::move(*mine);
        }
    }
    if (step.cells.empty())
        return hint;

    // This one rests on every mine worked out so far.
    if (step.why == Why::AllMinesFound)
        for (int cell = 0; cell < r.size(); ++cell)
            if (r.known(cell) == Known::Mine && !proof[std::size_t(cell)].empty()
                && std::find(step.mines.begin(), step.mines.end(), cell) == step.mines.end())
                step.mines.push_back(cell);

    hint.mustGuess = false;
    hint.cell = step.cells.front();
    for (const int known : step.mines)
        for (const int number : flagged[std::size_t(known)] ? std::vector<int> {} : proof[std::size_t(known)])
            if (std::find(step.numbers.begin(), step.numbers.end(), number) == step.numbers.end()
                && std::find(hint.behind.begin(), hint.behind.end(), number) == hint.behind.end())
                hint.behind.push_back(number);
    hint.step = std::move(step);
    return hint;
}

bool solves(int width, int height, const std::vector<bool>& mines, int first)
{
    const int count = int(std::count(mines.begin(), mines.end(), true));
    return play(width, height, count, mines, first).opened == int(mines.size()) - count;
}

std::optional<std::vector<bool>> noGuessLayout(int width, int height, int mines, int first,
                                               std::mt19937& rng, int tries)
{
    const auto pick = [&rng](std::size_t n) { return std::size_t(rng() % n); };
    std::vector<int> free;
    for (int cell = 0; cell < width * height; ++cell)
        if (std::abs(cell / width - first / width) > 1 || std::abs(cell % width - first % width) > 1)
            free.push_back(cell);
    if (mines > int(free.size()))
        return std::nullopt;

    std::vector<bool> best;
    Played bestPlay;
    int sinceBetter = 0;
    for (int i = 0; i < tries; ++i) {
        std::vector<bool> layout;
        // Now and then no single move helps: start on a fresh field.
        if (best.empty() || sinceBetter > 300) {
            for (std::size_t n = free.size(); n > 1; --n)
                std::swap(free[n - 1], free[pick(n)]);
            layout.assign(std::size_t(width * height), false);
            for (int m = 0; m < mines; ++m)
                layout[std::size_t(free[std::size_t(m)])] = true;
            best.clear();
            sinceBetter = 0;
        } else {
            layout = best;
            std::vector<int> from = bestPlay.stuckMines;
            if (from.empty()) // a corner the numbers never reach
                for (int cell = 0; cell < width * height; ++cell)
                    if (layout[std::size_t(cell)] && !bestPlay.open[std::size_t(cell)])
                        from.push_back(cell);
            if (from.empty())
                return std::nullopt;
            layout[std::size_t(from[pick(from.size())])] = false;
            int to = free[pick(free.size())];
            while (layout[std::size_t(to)] || best[std::size_t(to)])
                to = free[pick(free.size())];
            layout[std::size_t(to)] = true;
        }
        Played played = play(width, height, mines, layout, first);
        if (played.opened == width * height - mines)
            return layout;
        ++sinceBetter;
        if (best.empty() || played.opened >= bestPlay.opened) {
            if (played.opened > bestPlay.opened)
                sinceBetter = 0;
            best = std::move(layout);
            bestPlay = std::move(played);
        }
    }
    return std::nullopt;
}

} // namespace minesolver
