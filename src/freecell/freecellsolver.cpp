#include "freecell/freecellsolver.h"

#include <algorithm>
#include <array>
#include <cstdint>
#include <unordered_set>
#include <utility>

namespace freecellsolver {
namespace {

constexpr int kColumns = FreeCellTable::kColumns;
constexpr int kCells = FreeCellTable::kCells;
constexpr std::size_t kMaxPath = 400;

using Code = std::uint8_t;
constexpr Code kNone = 255;
Code codeOf(const Card& c) { return Code(int(c.suit) * 13 + c.rank - 1); }
int rankOf(Code c) { return c % 13 + 1; }
int suitOf(Code c) { return c / 13; }
bool redOf(Code c) { return isRed(Suit(suitOf(c))); }
Card cardOf(Code c) { return Card { Suit(suitOf(c)), rankOf(c), true, 0 }; }

struct State {
    std::array<int, 4> home {};
    std::array<std::vector<Code>, kColumns> col;
    std::array<Code, kCells> cell { kNone, kNone, kNone, kNone };
};

bool goesHome(const State& s, Code c) { return s.home[std::size_t(suitOf(c))] == rankOf(c) - 1; }

bool safeHome(const State& s, Code c)
{
    if (!goesHome(s, c))
        return false;
    const int r = rankOf(c);
    if (r <= 2)
        return true;
    for (int suit = 0; suit < 4; ++suit)
        if (isRed(Suit(suit)) != redOf(c) && s.home[std::size_t(suit)] < r - 1)
            return false;
    return true;
}

bool follows(Code upper, Code lower)
{
    return rankOf(upper) == rankOf(lower) + 1 && redOf(upper) != redOf(lower);
}

int runLength(const std::vector<Code>& col)
{
    if (col.empty())
        return 0;
    int run = 1;
    for (int i = int(col.size()) - 1; i > 0 && follows(col[std::size_t(i - 1)], col[std::size_t(i)]); --i)
        ++run;
    return run;
}

// FreeCellTable::maxMoveSize, on this position.
int maxMove(const State& s, bool toEmpty)
{
    int free = 0;
    for (Code c : s.cell)
        free += c == kNone ? 1 : 0;
    int empty = 0;
    for (const std::vector<Code>& c : s.col)
        empty += c.empty() ? 1 : 0;
    if (toEmpty && empty > 0)
        --empty;
    return (free + 1) * (1 << empty);
}

std::uint64_t mix(std::uint64_t h, std::uint64_t v)
{
    h ^= v + 0x9e3779b97f4a7c15ULL + (h << 6) + (h >> 2);
    return h;
}

std::uint64_t hashOf(const State& s)
{
    std::uint64_t h = 1469598103934665603ULL;
    for (int v : s.home)
        h = mix(h, std::uint64_t(v));
    std::array<Code, kCells> cells = s.cell;
    std::sort(cells.begin(), cells.end());
    for (Code c : cells)
        h = mix(h, c);
    std::array<std::uint64_t, kColumns> cols {};
    for (int i = 0; i < kColumns; ++i) {
        std::uint64_t c = 77;
        for (Code x : s.col[std::size_t(i)])
            c = mix(c, x);
        cols[std::size_t(i)] = c;
    }
    std::sort(cols.begin(), cols.end());
    for (std::uint64_t c : cols)
        h = mix(h, c);
    return h;
}

class Search
{
public:
    explicit Search(long budget)
        : m_budget(budget)
    {
    }

    Verdict run(const State& s)
    {
        if (dfs(s))
            return Verdict::Winnable;
        return m_nodes >= m_budget ? Verdict::OutOfBudget : Verdict::NoneFound;
    }

    std::vector<Move> path;
    long nodes() const { return m_nodes; }

private:
    void autoHome(State& s)
    {
        bool again = true;
        while (again) {
            again = false;
            for (Code& c : s.cell)
                if (c != kNone && safeHome(s, c)) {
                    path.push_back({ Move::Kind::CellToHome, cardOf(c), -1, -1, -1 });
                    ++s.home[std::size_t(suitOf(c))];
                    c = kNone;
                    again = true;
                }
            for (int i = 0; i < kColumns; ++i) {
                std::vector<Code>& col = s.col[std::size_t(i)];
                if (!col.empty() && safeHome(s, col.back())) {
                    path.push_back({ Move::Kind::ColumnToHome, cardOf(col.back()), i, int(col.size()) - 1, -1 });
                    ++s.home[std::size_t(suitOf(col.back()))];
                    col.pop_back();
                    again = true;
                }
            }
        }
    }

    bool tryChild(const State& next, const Move& m)
    {
        path.push_back(m);
        if (dfs(next))
            return true;
        path.pop_back();
        return false;
    }

    bool dfs(State s)
    {
        // A win is a few hundred moves at most; deeper is a wander, and the
        // stack is the limit on how deep this can go.
        if (path.size() > kMaxPath)
            return false;
        const std::size_t mark = path.size();
        autoHome(s);
        if (s.home[0] + s.home[1] + s.home[2] + s.home[3] == FreeCellTable::kPackSize)
            return true;
        if (++m_nodes >= m_budget || !m_seen.insert(hashOf(s)).second) {
            path.resize(mark);
            return false;
        }

        // 1. Home, from a cell or a column.
        for (int k = 0; k < kCells; ++k) {
            const Code c = s.cell[std::size_t(k)];
            if (c == kNone || !goesHome(s, c))
                continue;
            State n = s;
            ++n.home[std::size_t(suitOf(c))];
            n.cell[std::size_t(k)] = kNone;
            if (tryChild(n, { Move::Kind::CellToHome, cardOf(c), -1, -1, -1 }))
                return true;
        }
        for (int i = 0; i < kColumns; ++i) {
            const std::vector<Code>& col = s.col[std::size_t(i)];
            if (col.empty() || !goesHome(s, col.back()))
                continue;
            State n = s;
            ++n.home[std::size_t(suitOf(col.back()))];
            n.col[std::size_t(i)].pop_back();
            if (tryChild(n, { Move::Kind::ColumnToHome, cardOf(col.back()), i, int(col.size()) - 1, -1 }))
                return true;
        }
        // 2. A run onto a column that takes it: only one card of the run fits.
        for (int t = 0; t < kColumns; ++t) {
            const std::vector<Code>& to = s.col[std::size_t(t)];
            if (to.empty())
                continue;
            for (int i = 0; i < kColumns; ++i) {
                const std::vector<Code>& from = s.col[std::size_t(i)];
                if (i == t || from.empty())
                    continue;
                const int run = runLength(from);
                for (int k = int(from.size()) - run; k < int(from.size()); ++k) {
                    if (!follows(to.back(), from[std::size_t(k)]))
                        continue;
                    if (int(from.size()) - k > maxMove(s, false))
                        break;
                    State n = s;
                    std::vector<Code>& src = n.col[std::size_t(i)];
                    n.col[std::size_t(t)].insert(n.col[std::size_t(t)].end(), src.begin() + k, src.end());
                    src.resize(std::size_t(k));
                    if (tryChild(n, { Move::Kind::ColumnToColumn, cardOf(from[std::size_t(k)]), i, k, t }))
                        return true;
                    break;
                }
            }
        }
        // 3. A cell's card onto a column that takes it.
        for (int k = 0; k < kCells; ++k) {
            const Code c = s.cell[std::size_t(k)];
            if (c == kNone)
                continue;
            for (int t = 0; t < kColumns; ++t) {
                const std::vector<Code>& to = s.col[std::size_t(t)];
                if (to.empty() || !follows(to.back(), c))
                    continue;
                State n = s;
                n.col[std::size_t(t)].push_back(c);
                n.cell[std::size_t(k)] = kNone;
                if (tryChild(n, { Move::Kind::CellToColumn, cardOf(c), -1, -1, t }))
                    return true;
            }
        }
        // 4. Into a space: the longest run that fits, from a column it does
        // not empty, then a cell's card. One space is as good as another.
        int space = -1;
        for (int t = kColumns - 1; t >= 0; --t)
            if (s.col[std::size_t(t)].empty())
                space = t;
        if (space >= 0) {
            for (int i = 0; i < kColumns; ++i) {
                const std::vector<Code>& from = s.col[std::size_t(i)];
                const int run = std::min(runLength(from), maxMove(s, true));
                if (run == 0 || run == int(from.size()))
                    continue;
                const int k = int(from.size()) - run;
                State n = s;
                std::vector<Code>& src = n.col[std::size_t(i)];
                n.col[std::size_t(space)].assign(src.begin() + k, src.end());
                src.resize(std::size_t(k));
                if (tryChild(n, { Move::Kind::ColumnToColumn, cardOf(from[std::size_t(k)]), i, k, space }))
                    return true;
            }
            for (int k = 0; k < kCells; ++k) {
                const Code c = s.cell[std::size_t(k)];
                if (c == kNone)
                    continue;
                State n = s;
                n.col[std::size_t(space)].push_back(c);
                n.cell[std::size_t(k)] = kNone;
                if (tryChild(n, { Move::Kind::CellToColumn, cardOf(c), -1, -1, space }))
                    return true;
            }
        }
        // 5. A column's top card into a free cell.
        const auto free = std::find(s.cell.begin(), s.cell.end(), kNone);
        if (free != s.cell.end()) {
            for (int i = 0; i < kColumns; ++i) {
                const std::vector<Code>& from = s.col[std::size_t(i)];
                if (from.empty())
                    continue;
                State n = s;
                n.cell[std::size_t(free - s.cell.begin())] = from.back();
                n.col[std::size_t(i)].pop_back();
                if (tryChild(n, { Move::Kind::ColumnToCell, cardOf(from.back()), i, int(from.size()) - 1, -1 }))
                    return true;
            }
        }
        path.resize(mark);
        return false;
    }

    long m_budget;
    long m_nodes = 0;
    std::unordered_set<std::uint64_t> m_seen;
};

} // namespace

Result solve(const FreeCellTable& table, long nodeBudget)
{
    State s;
    for (int f = 0; f < FreeCellTable::kFoundations; ++f) {
        const std::vector<Card>& pile = table.foundations()[std::size_t(f)];
        if (!pile.empty())
            s.home[std::size_t(int(pile.back().suit))] = pile.back().rank;
    }
    for (int i = 0; i < kColumns; ++i)
        for (const Card& c : table.columns()[std::size_t(i)])
            s.col[std::size_t(i)].push_back(codeOf(c));
    for (int k = 0; k < kCells; ++k) {
        const std::vector<Card>& cell = table.cells()[std::size_t(k)];
        if (!cell.empty())
            s.cell[std::size_t(k)] = codeOf(cell.back());
    }
    Search search(nodeBudget);
    Result r;
    r.verdict = search.run(s);
    r.nodes = search.nodes();
    if (r.verdict == Verdict::Winnable)
        r.path = std::move(search.path);
    return r;
}

bool dealWinnable(FreeCellTable& table)
{
    for (int i = 0; i < kDealTries; ++i) {
        table.deal();
        if (solve(table, kDealBudget).verdict == Verdict::Winnable)
            return true;
    }
    return false;
}

} // namespace freecellsolver
