#include "klondike/klondikesolver.h"

#include <algorithm>
#include <array>
#include <cstdint>
#include <unordered_set>
#include <utility>

namespace klondikesolver {
namespace {

constexpr int kColumns = KlondikeTable::kColumns;
constexpr std::size_t kMaxPath = 400;

// A card as one byte: suit * 13 + rank - 1.
using Code = std::uint8_t;
Code codeOf(const Card& c) { return Code(int(c.suit) * 13 + c.rank - 1); }
int rankOf(Code c) { return c % 13 + 1; }
int suitOf(Code c) { return c / 13; }
bool redOf(Code c) { return isRed(Suit(suitOf(c))); }
Card cardOf(Code c) { return Card { Suit(suitOf(c)), rankOf(c), true, 0 }; }

struct State {
    std::array<int, 4> home {};                   // cards on each suit's home pile
    std::array<std::vector<Code>, kColumns> col;  // bottom first
    std::array<int, kColumns> hidden {};          // face-down cards at the bottom
    std::vector<Code> talon;                      // in the order the stock turns them
    int turned = 0;                               // how many of talon are on the waste
};

bool goesHome(const State& s, Code c) { return s.home[std::size_t(suitOf(c))] == rankOf(c) - 1; }

bool stacksOn(const State& s, Code c, int column)
{
    const std::vector<Code>& to = s.col[std::size_t(column)];
    if (to.empty())
        return rankOf(c) == kKing;
    return redOf(to.back()) != redOf(c) && rankOf(to.back()) == rankOf(c) + 1;
}

// Safe to send home at once: nothing still out could ever need to go on it.
bool safeHome(const State& s, Code c)
{
    if (!goesHome(s, c))
        return false;
    const int r = rankOf(c);
    if (r <= 2)
        return true;
    const bool red = redOf(c);
    for (int suit = 0; suit < 4; ++suit)
        if (isRed(Suit(suit)) != red && s.home[std::size_t(suit)] < r - 1)
            return false;
    return true;
}

void revealTop(State& s, int column)
{
    std::vector<Code>& c = s.col[std::size_t(column)];
    int& h = s.hidden[std::size_t(column)];
    if (h > 0 && h == int(c.size()))
        --h;
}

// The talon positions the waste top can reach by turning the stock, counted
// as the number of cards turned (a card is playable at turned - 1).
std::vector<int> reachable(const State& s, int draw)
{
    std::vector<int> out;
    const int n = int(s.talon.size());
    if (n == 0)
        return out;
    std::vector<char> seen(std::size_t(n) + 1, 0);
    int at = s.turned;
    while (!seen[std::size_t(at)]) {
        seen[std::size_t(at)] = 1;
        if (at > 0)
            out.push_back(at);
        at = at == n ? 0 : std::min(n, at + draw);
    }
    return out;
}

std::uint64_t mix(std::uint64_t h, std::uint64_t v)
{
    h ^= v + 0x9e3779b97f4a7c15ULL + (h << 6) + (h >> 2);
    return h;
}

// The same position whichever order its columns stand in hashes the same.
std::uint64_t hashOf(const State& s)
{
    std::uint64_t h = 1469598103934665603ULL;
    for (int v : s.home)
        h = mix(h, std::uint64_t(v));
    std::array<std::uint64_t, kColumns> cols {};
    for (int i = 0; i < kColumns; ++i) {
        std::uint64_t c = std::uint64_t(s.hidden[std::size_t(i)]) + 77;
        for (Code x : s.col[std::size_t(i)])
            c = mix(c, x);
        cols[std::size_t(i)] = c;
    }
    std::sort(cols.begin(), cols.end());
    for (std::uint64_t c : cols)
        h = mix(h, c);
    h = mix(h, std::uint64_t(s.turned) + 1000);
    for (Code x : s.talon)
        h = mix(h, x);
    return h;
}

class Search
{
public:
    Search(int draw, long budget)
        : m_draw(draw)
        , m_budget(budget)
    {
    }

    Verdict run(State s)
    {
        const bool won = dfs(s);
        if (won)
            return Verdict::Winnable;
        return m_nodes >= m_budget ? Verdict::OutOfBudget : Verdict::NoneFound;
    }

    std::vector<Move> path;
    long nodes() const { return m_nodes; }

private:
    // Sends every safe card home, recording each, and returns how many.
    int autoHome(State& s)
    {
        int moved = 0;
        bool again = true;
        while (again) {
            again = false;
            for (int c = 0; c < kColumns; ++c) {
                std::vector<Code>& col = s.col[std::size_t(c)];
                if (col.empty() || int(col.size()) <= s.hidden[std::size_t(c)] || !safeHome(s, col.back()))
                    continue;
                path.push_back({ Move::Kind::TableauToFoundation, cardOf(col.back()), c, int(col.size()) - 1, -1 });
                ++s.home[std::size_t(suitOf(col.back()))];
                col.pop_back();
                revealTop(s, c);
                ++moved;
                again = true;
            }
        }
        return moved;
    }

    bool dfs(State s)
    {
        // A win is a few hundred moves at most; deeper is a wander, and the
        // stack is the limit on how deep this can go.
        if (path.size() > kMaxPath)
            return false;
        const std::size_t mark = path.size();
        autoHome(s);
        if (s.home[0] + s.home[1] + s.home[2] + s.home[3] == KlondikeTable::kPackSize)
            return true;
        if (++m_nodes >= m_budget || !m_seen.insert(hashOf(s)).second) {
            path.resize(mark);
            return false;
        }

        // A run's top card: the first face-up one in its column.
        const auto runStart = [&s](int c) { return s.hidden[std::size_t(c)]; };
        const auto tryChild = [this](const State& next, const Move& m) {
            path.push_back(m);
            if (dfs(next))
                return true;
            path.pop_back();
            return false;
        };

        // 1. A column's top card home when that turns a card over.
        for (int c = 0; c < kColumns; ++c) {
            const std::vector<Code>& col = s.col[std::size_t(c)];
            if (col.empty() || int(col.size()) - 1 != runStart(c) || runStart(c) == 0 || !goesHome(s, col.back()))
                continue;
            State n = s;
            ++n.home[std::size_t(suitOf(col.back()))];
            n.col[std::size_t(c)].pop_back();
            revealTop(n, c);
            if (tryChild(n, { Move::Kind::TableauToFoundation, cardOf(col.back()), c, int(col.size()) - 1, -1 }))
                return true;
        }
        // 2. A run that turns a hidden card over, onto a column or (a king's) a space.
        for (int c = 0; c < kColumns; ++c) {
            const std::vector<Code>& col = s.col[std::size_t(c)];
            const int from = runStart(c);
            if (from == 0 || from >= int(col.size()))
                continue;
            bool triedSpace = false; // one space is as good as another
            for (int t = 0; t < kColumns; ++t) {
                if (t == c || !stacksOn(s, col[std::size_t(from)], t))
                    continue;
                if (s.col[std::size_t(t)].empty() && std::exchange(triedSpace, true))
                    continue;
                State n = s;
                std::vector<Code>& src = n.col[std::size_t(c)];
                n.col[std::size_t(t)].insert(n.col[std::size_t(t)].end(), src.begin() + from, src.end());
                src.resize(std::size_t(from));
                revealTop(n, c);
                if (tryChild(n, { Move::Kind::TableauToTableau, cardOf(col[std::size_t(from)]), c, from, t }))
                    return true;
            }
        }
        // 3. A talon card home, then onto a column.
        for (bool toColumn : { false, true }) {
            for (int at : reachable(s, m_draw)) {
                const Code card = s.talon[std::size_t(at - 1)];
                bool triedSpace = false;
                for (int t = toColumn ? 0 : -1; t < (toColumn ? kColumns : 0); ++t) {
                    if (toColumn ? !stacksOn(s, card, t) : !goesHome(s, card))
                        continue;
                    if (toColumn && s.col[std::size_t(t)].empty() && std::exchange(triedSpace, true))
                        continue;
                    State n = s;
                    n.talon.erase(n.talon.begin() + (at - 1));
                    n.turned = at - 1;
                    if (toColumn)
                        n.col[std::size_t(t)].push_back(card);
                    else
                        ++n.home[std::size_t(suitOf(card))];
                    const Move m { toColumn ? Move::Kind::StockToTableau : Move::Kind::StockToFoundation, cardOf(card),
                                   -1, at - 1, t };
                    if (tryChild(n, m))
                        return true;
                }
            }
        }
        // 4. Any column's top card home.
        for (int c = 0; c < kColumns; ++c) {
            const std::vector<Code>& col = s.col[std::size_t(c)];
            if (col.empty() || int(col.size()) <= runStart(c) || !goesHome(s, col.back()))
                continue;
            if (int(col.size()) - 1 == runStart(c) && runStart(c) > 0)
                continue; // tried in 1
            State n = s;
            ++n.home[std::size_t(suitOf(col.back()))];
            n.col[std::size_t(c)].pop_back();
            if (tryChild(n, { Move::Kind::TableauToFoundation, cardOf(col.back()), c, int(col.size()) - 1, -1 }))
                return true;
        }
        // 5. Part of a run moved so the card it uncovers can go home.
        for (int c = 0; c < kColumns; ++c) {
            const std::vector<Code>& col = s.col[std::size_t(c)];
            for (int i = runStart(c) + 1; i < int(col.size()); ++i) {
                if (!goesHome(s, col[std::size_t(i - 1)]))
                    continue;
                for (int t = 0; t < kColumns; ++t) {
                    if (t == c || !stacksOn(s, col[std::size_t(i)], t))
                        continue;
                    State n = s;
                    std::vector<Code>& src = n.col[std::size_t(c)];
                    n.col[std::size_t(t)].insert(n.col[std::size_t(t)].end(), src.begin() + i, src.end());
                    src.resize(std::size_t(i));
                    if (tryChild(n, { Move::Kind::TableauToTableau, cardOf(col[std::size_t(i)]), c, i, t }))
                        return true;
                }
            }
        }
        // 6. A whole column that is not a king's moved, to make a space.
        for (int c = 0; c < kColumns; ++c) {
            const std::vector<Code>& col = s.col[std::size_t(c)];
            if (col.empty() || runStart(c) != 0 || rankOf(col.front()) == kKing)
                continue;
            for (int t = 0; t < kColumns; ++t) {
                if (t == c || s.col[std::size_t(t)].empty() || !stacksOn(s, col.front(), t))
                    continue;
                State n = s;
                std::vector<Code>& src = n.col[std::size_t(c)];
                n.col[std::size_t(t)].insert(n.col[std::size_t(t)].end(), src.begin(), src.end());
                src.clear();
                if (tryChild(n, { Move::Kind::TableauToTableau, cardOf(col.front()), c, 0, t }))
                    return true;
            }
        }
        path.resize(mark);
        return false;
    }

    int m_draw;
    long m_budget;
    long m_nodes = 0;
    std::unordered_set<std::uint64_t> m_seen;
};

} // namespace

Result solve(const KlondikeTable& table, long nodeBudget)
{
    State s;
    for (int f = 0; f < KlondikeTable::kFoundations; ++f) {
        const std::vector<Card>& pile = table.foundations()[std::size_t(f)];
        if (!pile.empty())
            s.home[std::size_t(int(pile.back().suit))] = pile.back().rank;
    }
    for (int c = 0; c < kColumns; ++c) {
        int hidden = 0;
        for (const Card& card : table.tableau()[std::size_t(c)]) {
            s.col[std::size_t(c)].push_back(codeOf(card));
            hidden += card.faceUp ? 0 : 1;
        }
        s.hidden[std::size_t(c)] = hidden;
    }
    // The waste bottom first, then the stock from the card it turns next.
    for (const Card& card : table.waste())
        s.talon.push_back(codeOf(card));
    for (auto it = table.stock().rbegin(); it != table.stock().rend(); ++it)
        s.talon.push_back(codeOf(*it));
    s.turned = int(table.waste().size());

    Search search(table.drawCount(), nodeBudget);
    Result r;
    r.verdict = search.run(s);
    r.nodes = search.nodes();
    if (r.verdict == Verdict::Winnable)
        r.path = std::move(search.path);
    return r;
}

bool dealWinnable(KlondikeTable& table)
{
    for (int i = 0; i < kDealTries; ++i) {
        table.deal();
        if (solve(table, kDealBudget).verdict == Verdict::Winnable)
            return true;
    }
    return false;
}

} // namespace klondikesolver
