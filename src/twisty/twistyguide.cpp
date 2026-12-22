#include "twistyguide.h"

#include <algorithm>
#include <array>
#include <cmath>
#include <functional>
#include <queue>
#include <string_view>
#include <unordered_map>
#include <utility>

namespace twisty {

namespace {

// Faces in the order build() makes them.
enum Face { Up, Down, Front, Back, Right, Left };
constexpr int kFaces = 6;

using Perm = std::vector<int>; // where the sticker at each position goes

// Turning a side clockwise, seen from outside it. A cube's layers come three to
// an axis, right, up and front last; the far side of an axis is seen from
// behind, so its clockwise is the axis' anticlockwise.
Move sideMove(int face)
{
    static constexpr std::array<Move, kFaces> kMoves { {
        { 5, true }, { 3, false }, { 8, true }, { 6, false }, { 2, true }, { 0, false },
    } };
    return kMoves[std::size_t(face)];
}

Move opposite(Move m) { return { m.layer, !m.clockwise }; }

Perm permOf(const Puzzle& puzzle, Move move)
{
    const std::vector<int>& step = puzzle.layers()[std::size_t(move.layer)].step;
    if (move.clockwise)
        return step;
    Perm back(step.size());
    for (std::size_t i = 0; i < step.size(); ++i)
        back[std::size_t(step[i])] = int(i);
    return back;
}

Perm then(const Perm& first, const Perm& second)
{
    Perm both(first.size());
    for (std::size_t i = 0; i < first.size(); ++i)
        both[i] = second[std::size_t(first[i])];
    return both;
}

int centreOf(const Puzzle& puzzle, int face)
{
    const std::vector<Sticker>& stickers = puzzle.stickers();
    for (std::size_t i = 0; i < stickers.size(); ++i)
        if (stickers[i].face == face && (stickers[i].centre - stickers[i].normal).length() < 0.1)
            return int(i);
    return -1;
}

// The stickers of each piece, by where they are on the cube. A centre is a
// piece of one, an edge of two and a corner of three.
std::vector<std::vector<int>> piecesOf(const Puzzle& puzzle)
{
    std::vector<std::vector<int>> pieces(27);
    for (int s = 0; s < int(puzzle.stickers().size()); ++s) {
        int cell = 0;
        for (int l = 0; l < int(puzzle.layers().size()); ++l)
            if (puzzle.inLayer(l, s))
                cell = cell * 3 + l % 3;
        pieces[std::size_t(cell)].push_back(s);
    }
    std::erase_if(pieces, [](const std::vector<int>& p) { return p.empty(); });
    return pieces;
}

// The twenty-four ways to hold a cube, as where each sticker goes.
std::vector<Perm> holds(const Puzzle& puzzle)
{
    std::array<Perm, 3> whole;
    for (int axis = 0; axis < 3; ++axis)
        whole[std::size_t(axis)] = then(then(permOf(puzzle, { axis * 3, true }), permOf(puzzle, { axis * 3 + 1, true })),
                                        permOf(puzzle, { axis * 3 + 2, true }));
    Perm still(puzzle.stickers().size());
    for (std::size_t i = 0; i < still.size(); ++i)
        still[i] = int(i);
    std::vector<Perm> found { still };
    for (std::size_t i = 0; i < found.size(); ++i)
        for (const Perm& turn : whole) {
            Perm next = then(found[i], turn);
            if (std::find(found.begin(), found.end(), next) == found.end())
                found.push_back(std::move(next));
        }
    return found;
}

// The cube as the method sees it. Stickers are named by where they sit on a
// solved cube, so a sticker's colour is its home face.
struct Position {
    std::vector<int> at;   // where each sticker is
    std::vector<int> goal; // where it belongs, as the centres stand now
    std::vector<std::vector<int>> pieces;
    std::vector<Perm> holds;
    std::array<int, kFaces> centre {};
};

Position positionOf(const Puzzle& puzzle)
{
    Position p;
    p.pieces = piecesOf(puzzle);
    p.holds = holds(puzzle);
    p.at.resize(puzzle.stickers().size());
    for (std::size_t i = 0; i < p.at.size(); ++i)
        p.at[i] = int(i);
    for (const std::vector<Move>* moves : { &puzzle.scrambleMoves(), &puzzle.history() })
        for (const Move move : *moves)
            p.at = then(p.at, permOf(puzzle, move));
    for (int f = 0; f < kFaces; ++f)
        p.centre[std::size_t(f)] = centreOf(puzzle, f);
    for (const Perm& hold : p.holds)
        if (std::all_of(p.centre.begin(), p.centre.end(),
                        [&](int c) { return hold[std::size_t(c)] == p.at[std::size_t(c)]; }))
            p.goal = hold;
    return p;
}

// A run of turns used as one: a single turn, or one of the method's sequences.
struct Trick {
    std::vector<Move> moves;
    Perm perm;
    bool lone = false; // a turn of the last side, to line the next sequence up
};

// Reads "R U R' U2" on a cube held so that the method's down is the first side,
// spun `spin` quarter turns about that.
Trick trick(const Puzzle& puzzle, const Position& p, int first, int spin, std::string_view text)
{
    const auto faceAt = [&](int sticker) { return puzzle.stickers()[std::size_t(sticker)].face; };
    // Any hold that puts the first side's centre at the method's down.
    const Perm& hold = *std::find_if(p.holds.begin(), p.holds.end(), [&](const Perm& h) {
        return h[std::size_t(p.centre[Down])] == p.at[std::size_t(p.centre[std::size_t(first)])];
    });
    static constexpr std::array<int, 4> kRound { Front, Right, Back, Left };
    static constexpr std::array<char, 4> kRoundLetters { 'F', 'R', 'B', 'L' };
    const auto real = [&](char letter) {
        int face = letter == 'U' ? Up : letter == 'D' ? Down : -1;
        for (std::size_t i = 0; i < kRound.size(); ++i)
            if (letter == kRoundLetters[i])
                face = kRound[(i + std::size_t(spin)) % 4];
        return faceAt(hold[std::size_t(p.centre[std::size_t(face)])]);
    };
    Trick t;
    for (std::size_t i = 0; i < text.size(); ++i) {
        if (text[i] == ' ')
            continue;
        Move move = sideMove(real(text[i]));
        const char mark = i + 1 < text.size() ? text[i + 1] : ' ';
        if (mark == '\'')
            move = opposite(move);
        t.moves.push_back(move);
        if (mark == '2')
            t.moves.push_back(move);
        if (mark != ' ')
            ++i;
    }
    t.perm = permOf(puzzle, t.moves.front());
    for (std::size_t i = 1; i < t.moves.size(); ++i)
        t.perm = then(t.perm, permOf(puzzle, t.moves[i]));
    return t;
}

std::vector<Trick> tricks(const Puzzle& puzzle, const Position& p, int first, bool lineUp,
                          std::initializer_list<std::string_view> texts)
{
    std::vector<Trick> all;
    if (lineUp)
        for (const std::string_view text : {
            "U", // untranslated: turn notation
            "U'", // untranslated: turn notation
        }) {
            all.push_back(trick(puzzle, p, first, 0, text));
            all.back().lone = true;
        }
    for (const std::string_view text : texts)
        for (int spin = 0; spin < 4; ++spin)
            all.push_back(trick(puzzle, p, first, spin, text));
    return all;
}

struct Route {
    std::vector<const Trick*> steps;
    std::vector<int> ends; // where the watched stickers finish
    int turns = 0;
};

// The fewest turns that take the watched stickers to where `there` holds.
std::optional<Route> shortest(const std::vector<int>& from, const std::vector<Trick>& tricks,
                              const std::function<bool(const std::vector<int>&)>& there)
{
    struct Seen {
        std::vector<int> spots;
        int turns = 0;
        int before = -1;
        const Trick* by = nullptr;
        bool settled = false;
    };
    const auto key = [](const std::vector<int>& spots) {
        std::uint32_t k = 0;
        for (const int s : spots)
            k = k * 54 + std::uint32_t(s);
        return k;
    };
    std::vector<Seen> seen { { from, 0, -1, nullptr, false } };
    std::unordered_map<std::uint32_t, int> index { { key(from), 0 } };
    using Entry = std::pair<int, int>; // turns, then place in `seen`
    std::priority_queue<Entry, std::vector<Entry>, std::greater<>> open;
    open.emplace(0, 0);
    while (!open.empty()) {
        const int i = open.top().second;
        open.pop();
        if (seen[std::size_t(i)].settled)
            continue;
        seen[std::size_t(i)].settled = true;
        if (there(seen[std::size_t(i)].spots)) {
            Route route;
            route.ends = seen[std::size_t(i)].spots;
            route.turns = seen[std::size_t(i)].turns;
            for (int j = i; seen[std::size_t(j)].by != nullptr; j = seen[std::size_t(j)].before)
                route.steps.push_back(seen[std::size_t(j)].by);
            std::reverse(route.steps.begin(), route.steps.end());
            return route;
        }
        for (const Trick& t : tricks) {
            std::vector<int> spots = seen[std::size_t(i)].spots;
            for (int& s : spots)
                s = t.perm[std::size_t(s)];
            const int turns = seen[std::size_t(i)].turns + int(t.moves.size());
            const auto [at, fresh] = index.try_emplace(key(spots), int(seen.size()));
            if (fresh)
                seen.push_back({ std::move(spots), turns, i, &t, false });
            else if (turns < seen[std::size_t(at->second)].turns) {
                Seen& old = seen[std::size_t(at->second)];
                old.turns = turns;
                old.before = i;
                old.by = &t;
            } else {
                continue;
            }
            open.emplace(turns, at->second);
        }
    }
    return std::nullopt;
}

} // namespace

std::optional<Move> Guide::next() const
{
    if (!m_back.empty())
        return m_back.back();
    if (set().goal == Goal::Solved)
        return std::nullopt;
    return set().moves[std::size_t(m_done)];
}

int Guide::sideTurned(const Puzzle& puzzle, Move move)
{
    for (int f = 0; f < kFaces; ++f)
        if (sideMove(f).layer == move.layer)
            return puzzle.colourAt(centreOf(puzzle, f));
    return -1;
}

std::vector<int> Guide::stickersOf(const Puzzle& puzzle, const std::vector<int>& piece)
{
    for (const std::vector<int>& cell : piecesOf(puzzle)) {
        const bool same = cell.size() == piece.size()
            && std::all_of(cell.begin(), cell.end(), [&](int s) {
                   return std::find(piece.begin(), piece.end(), puzzle.colourAt(s)) != piece.end();
               });
        if (same)
            return cell;
    }
    return {};
}

void Guide::start(const Puzzle& puzzle)
{
    // The side at the bottom, unless another already has its cross.
    m_first = puzzle.colourAt(centreOf(puzzle, Down));
    const Position p = positionOf(puzzle);
    int most = 0;
    for (int colour = 0; colour < kFaces; ++colour) {
        int edges = 0;
        int corners = 0;
        for (const std::vector<int>& piece : p.pieces) {
            const bool of = std::any_of(piece.begin(), piece.end(),
                                        [&](int s) { return puzzle.stickers()[std::size_t(s)].face == colour; });
            const bool home = std::all_of(piece.begin(), piece.end(),
                                          [&](int s) { return p.at[std::size_t(s)] == p.goal[std::size_t(s)]; });
            edges += of && home && piece.size() == 2;
            corners += of && home && piece.size() == 3;
        }
        if (edges == 4 && 1 + corners > most) {
            most = 1 + corners;
            m_first = colour;
        }
    }
    plan(puzzle);
}

void Guide::follow(const Puzzle& puzzle, Move made)
{
    const std::optional<Move> asked = next();
    if (puzzle.solved() || !asked) {
        plan(puzzle);
        return;
    }
    if (made == *asked) {
        if (!m_back.empty()) {
            m_back.pop_back();
            return;
        }
        if (++m_done < int(set().moves.size()))
            return;
        m_done = 0;
        if (++m_set == m_sets.size())
            plan(puzzle);
        return;
    }
    if (m_back.empty() && m_done > 0 && made == opposite(set().moves[std::size_t(m_done - 1)])) {
        --m_done; // an undo, or as good as one
        return;
    }
    // Between sets every finished part is in place, so any position will do to
    // start from. Half-way through they are not, and one wrong turn is cheaper
    // to take back than to work round; several are not.
    constexpr std::size_t kMostTakenBack = 3;
    if ((m_done == 0 && m_back.empty()) || m_back.size() == kMostTakenBack) {
        plan(puzzle);
        return;
    }
    m_back.push_back(opposite(made));
}

void Guide::plan(const Puzzle& puzzle)
{
    m_sets.clear();
    m_set = 0;
    m_done = 0;
    m_back.clear();
    if (puzzle.solved()) {
        m_sets.push_back({});
        return;
    }

    const Position p = positionOf(puzzle);
    const int last = lastColour();
    const auto colour = [&](int sticker) { return puzzle.stickers()[std::size_t(sticker)].face; };
    const auto home = [&](const std::vector<int>& piece) {
        return std::all_of(piece.begin(), piece.end(),
                           [&](int s) { return p.at[std::size_t(s)] == p.goal[std::size_t(s)]; });
    };
    // The sticker of `c` on a piece, or -1.
    const auto stickerOf = [&](const std::vector<int>& piece, int c) {
        const auto it = std::find_if(piece.begin(), piece.end(), [&](int s) { return colour(s) == c; });
        return it == piece.end() ? -1 : *it;
    };
    const auto coloursOf = [&](const std::vector<int>& piece) {
        std::vector<int> colours;
        for (const int s : piece)
            colours.push_back(colour(s));
        // The side being built first, so the words name it first.
        std::sort(colours.begin(), colours.end(),
                  [this](int a, int b) { return std::pair(a != m_first, a) < std::pair(b != m_first, b); });
        return colours;
    };
    // The pieces of one size with a sticker of `c`.
    const auto piecesWith = [&](std::size_t size, int c) {
        std::vector<std::vector<int>> found;
        for (const std::vector<int>& piece : p.pieces)
            if (piece.size() == size && stickerOf(piece, c) >= 0)
                found.push_back(piece);
        return found;
    };
    const auto append = [](Set& set, const Trick& t) { set.moves.insert(set.moves.end(), t.moves.begin(), t.moves.end()); };

    // --- The first side's cross: any turns at all, for whichever edge is
    // nearest, so long as the edges already there end up back in place.
    const std::vector<std::vector<int>> cross = piecesWith(2, m_first);
    if (!std::all_of(cross.begin(), cross.end(), home)) {
        std::vector<int> watched;
        std::vector<int> goals;
        std::vector<bool> placed;
        for (const std::vector<int>& piece : cross) {
            const int s = stickerOf(piece, m_first);
            watched.push_back(p.at[std::size_t(s)]);
            goals.push_back(p.goal[std::size_t(s)]);
            placed.push_back(home(piece));
        }
        const std::vector<Trick> all = tricks(puzzle, p, m_first, false, {
            "F", // untranslated: turn notation
            "F'", // untranslated: turn notation
        });
        std::vector<Trick> any = all;
        for (const std::string_view text : {
            "U", // untranslated: turn notation
            "U'", // untranslated: turn notation
            "D", // untranslated: turn notation
            "D'", // untranslated: turn notation
        })
            any.push_back(trick(puzzle, p, m_first, 0, text));
        const auto route = shortest(watched, any, [&](const std::vector<int>& spots) {
            bool more = false;
            for (std::size_t i = 0; i < spots.size(); ++i) {
                if (placed[i] && spots[i] != goals[i])
                    return false;
                more = more || (!placed[i] && spots[i] == goals[i]);
            }
            return more;
        });
        Set set;
        set.goal = Goal::FirstCross;
        for (const Trick* t : route->steps)
            append(set, *t);
        for (std::size_t i = 0; i < cross.size(); ++i)
            if (!placed[i] && route->ends[i] == goals[i] && set.piece.empty())
                set.piece = coloursOf(cross[i]);
        m_sets.push_back(std::move(set));
        return;
    }

    // --- Its corners, then the edges of the layer between: the piece nearest
    // home, by sequences that leave every finished piece alone.
    std::vector<int> finished; // where the finished stickers are
    const auto finish = [&](const std::vector<std::vector<int>>& pieces) {
        for (const std::vector<int>& piece : pieces)
            if (home(piece))
                for (const int s : piece)
                    finished.push_back(p.at[std::size_t(s)]);
    };
    const auto placeNearest = [&](Goal goal, const std::vector<std::vector<int>>& pieces, std::vector<Trick> usable) {
        std::erase_if(usable, [&](const Trick& t) {
            return std::any_of(finished.begin(), finished.end(), [&t](int at) { return t.perm[std::size_t(at)] != at; });
        });
        Set best;
        for (const std::vector<int>& piece : pieces) {
            if (home(piece))
                continue;
            const int s = piece.front();
            const auto route = shortest({ p.at[std::size_t(s)] }, usable, [&](const std::vector<int>& spots) {
                return spots.front() == p.goal[std::size_t(s)];
            });
            if (!route || (!best.moves.empty() && route->turns >= int(best.moves.size())))
                continue;
            best = {};
            best.goal = goal;
            best.piece = coloursOf(piece);
            for (const Trick* t : route->steps)
                append(best, *t);
        }
        m_sets.push_back(std::move(best));
    };
    finish(cross);
    const std::vector<std::vector<int>> corners = piecesWith(3, m_first);
    finish(corners);
    if (!std::all_of(corners.begin(), corners.end(), home)) {
        placeNearest(Goal::FirstCorner, corners,
                     tricks(puzzle, p, m_first, true, {
            "R U R'", // untranslated: turn notation
            "R U' R'", // untranslated: turn notation
            "R U2 R'", // untranslated: turn notation
            "F' U' F", // untranslated: turn notation
            "F' U F", // untranslated: turn notation
            "F' U2 F", // untranslated: turn notation
        }));
        return;
    }
    std::vector<std::vector<int>> middle;
    for (const std::vector<int>& piece : p.pieces)
        if (piece.size() == 2 && stickerOf(piece, m_first) < 0 && stickerOf(piece, last) < 0)
            middle.push_back(piece);
    finish(middle);
    if (!std::all_of(middle.begin(), middle.end(), home)) {
        placeNearest(Goal::MiddleEdge, middle,
                     tricks(puzzle, p, m_first, true, {
            "U R U' R' U' F' U F", // untranslated: turn notation
            "U' F' U F U R U' R'", // untranslated: turn notation
        }));
        return;
    }

    // --- The last side, by sequences that touch nothing else.
    const std::vector<std::vector<int>> lastEdges = piecesWith(2, last);
    const std::vector<std::vector<int>> lastCorners = piecesWith(3, last);
    const int lastSide = puzzle.stickers()[std::size_t(p.at[std::size_t(p.centre[std::size_t(last)])])].face;
    const auto facing = [&](const std::vector<int>& spots) {
        return int(std::count_if(spots.begin(), spots.end(),
                                 [&](int s) { return puzzle.stickers()[std::size_t(s)].face == lastSide; }));
    };
    std::vector<int> spots;
    std::vector<int> goals;
    const auto watch = [&](const std::vector<std::vector<int>>& pieces) {
        spots.clear();
        goals.clear();
        for (const std::vector<int>& piece : pieces) {
            const int s = stickerOf(piece, last);
            spots.push_back(p.at[std::size_t(s)]);
            goals.push_back(p.goal[std::size_t(s)]);
        }
    };
    // One set for each sequence, with the turns that line it up before it, and
    // any left over at the end with the last.
    const auto addSets = [&](Goal goal, const std::optional<Route>& route, int faces) {
        Set set;
        set.goal = goal;
        set.facing = faces;
        for (std::size_t i = 0; i < route->steps.size(); ++i) {
            append(set, *route->steps[i]);
            const bool more = std::any_of(route->steps.begin() + std::ptrdiff_t(i) + 1, route->steps.end(),
                                          [](const Trick* t) { return !t->lone; });
            if (route->steps[i]->lone || !more)
                continue;
            m_sets.push_back(set);
            set.moves.clear();
        }
        m_sets.push_back(std::move(set));
        for (std::size_t i = 0; i < m_sets.size(); ++i)
            m_sets[i].setsAfter = int(m_sets.size() - 1 - i);
    };
    const auto allHome = [&](const std::vector<int>& at) { return at == goals; };

    watch(lastEdges);
    if (const int now = facing(spots); now < 4) {
        const std::vector<Trick> usable = tricks(puzzle, p, m_first, false, {
            "F R U R' U' F'", // untranslated: turn notation
            "F U R U' R' F'", // untranslated: turn notation
        });
        const auto route = shortest(spots, usable, [&](const std::vector<int>& at) { return facing(at) > now; });
        addSets(Goal::LastCross, route, facing(route->ends));
        return;
    }
    watch(lastCorners);
    if (facing(spots) < 4) {
        const std::vector<Trick> usable = tricks(puzzle, p, m_first, false, {
            "R U R' U R U2 R'", // untranslated: turn notation
            "R U2 R' U' R U' R'", // untranslated: turn notation
        });
        addSets(Goal::LastFace, shortest(spots, usable, [&](const std::vector<int>& at) { return facing(at) == 4; }), 4);
        return;
    }
    if (!allHome(spots)) {
        const std::vector<Trick> usable = tricks(puzzle, p, m_first, true,
                                                 {
            "R' F R' B2 R F' R' B2 R2", // untranslated: turn notation
            "R2 B2 R F R' B2 R F' R", // untranslated: turn notation
        });
        addSets(Goal::LastCorners, shortest(spots, usable, allHome), 4);
        return;
    }
    watch(lastEdges);
    const std::vector<Trick> usable = tricks(puzzle, p, m_first, false,
                                             {
            "R U' R U R U R U' R' U' R2", // untranslated: turn notation
            "R2 U R U R' U' R' U' R' U R'", // untranslated: turn notation
        });
    addSets(Goal::LastEdges, shortest(spots, usable, allHome), 4);
}

} // namespace twisty
