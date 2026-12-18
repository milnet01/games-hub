#include "mahjongboard.h"

#include <algorithm>
#include <cstdlib>
#include <tuple>

namespace mahjong {

namespace {

// One patch of a layer: `rows` drawn in whole tiles, '#' for a tile, set
// `dx` and `dy` half-tiles from the corner so a layer can sit across two
// rows or columns of the one below.
struct Patch {
    int z, dx, dy;
    std::vector<const char*> rows;
};

std::vector<Slot> slotsOf(const std::vector<Patch>& patches)
{
    std::vector<Slot> slots;
    for (const Patch& patch : patches)
        for (std::size_t row = 0; row < patch.rows.size(); ++row)
            for (int col = 0; patch.rows[row][col] != '\0'; ++col)
                if (patch.rows[row][col] == '#')
                    slots.push_back({ patch.dx + 2 * col, patch.dy + 2 * int(row), patch.z });
    std::sort(slots.begin(), slots.end(),
              [](const Slot& a, const Slot& b) { return std::tie(a.z, a.y, a.x) < std::tie(b.z, b.y, b.x); });
    return slots;
}

// Every shape sits on a footprint twelve tiles wide and six deep.
std::vector<Slot> buildLayout(HeapShape shape)
{
    const char* full = "############";
    switch (shape) {
    case HeapShape::Steps:
        // Four layers, each centred on the one below. The third sits half a
        // tile down, across two rows of the second. A save stores this order,
        // so it never changes.
        return slotsOf({
            { 0, 0, 0, { full, full, full, full, full, full } },
            { 1, 2, 2, { "##########", "##########", "##########", "##########" } },
            { 2, 4, 3, { "########", "########", "########" } },
            { 3, 8, 4, { "####", "####" } },
        });
    case HeapShape::FourTowers:
        // A tower of three in each corner, each capped by a tile across all
        // four of its top, and a keep in the middle.
        return slotsOf({
            { 0, 0, 0, { full, full, full, full, full, full } },
            { 1, 0, 0, { "##........##", "##.######.##", "...######...",
                          "...######...", "##.######.##", "##........##" } },
            { 2, 0, 0, { "##........##", "##........##", "....####....",
                          "....####....", "##........##", "##........##" } },
            { 3, 1, 1, { "#.........#", "", "", "", "#.........#" } },
            { 3, 0, 0, { "", "", ".....##.....", ".....##....." } },
        });
    case HeapShape::Causeway:
        // Two piers two layers high, joined by a raised road with a ridge.
        return slotsOf({
            { 0, 0, 0, { "####....####", "####....####", full, full, "####....####", "####....####" } },
            { 1, 0, 0, { "####....####", "####....####", full, full, "####....####", "####....####" } },
            { 2, 0, 0, { "", "", full, full } },
            { 3, 0, 1, { "", "", "..########.." } },
        });
    case HeapShape::Crossroads:
        // A cross on every layer, each smaller than the one below.
        return slotsOf({
            { 0, 0, 0, { "...######...", full, full, full, full, "...######..." } },
            { 1, 0, 0, { "....####....", ".##########.", ".##########.",
                          ".##########.", ".##########.", "....####...." } },
            { 2, 0, 0, { "", "....####....", "..########..", "..########..", "....####...." } },
            { 3, 0, 0, { "", "", "....####....", "....####...." } },
            { 4, 0, 0, { "", "", ".....##.....", ".....##....." } },
        });
    }
    return {};
}

// Which slots touch which, worked out once per shape: the tiles lying on
// each, the tiles it lies on, and its neighbours either side on its own layer.
struct Neighbours {
    std::vector<int> above, below, left, right;
};

std::vector<Neighbours> neighboursIn(const std::vector<Slot>& slots)
{
    std::vector<Neighbours> out(slots.size());
    for (std::size_t i = 0; i < slots.size(); ++i)
        for (std::size_t j = 0; j < slots.size(); ++j) {
            const Slot& a = slots[i];
            const Slot& b = slots[j];
            const bool overlapX = std::abs(a.x - b.x) < 2;
            const bool overlapY = std::abs(a.y - b.y) < 2;
            if (b.z == a.z + 1 && overlapX && overlapY)
                out[i].above.push_back(int(j));
            else if (b.z == a.z - 1 && overlapX && overlapY)
                out[i].below.push_back(int(j));
            else if (b.z == a.z && overlapY && b.x == a.x - 2)
                out[i].left.push_back(int(j));
            else if (b.z == a.z && overlapY && b.x == a.x + 2)
                out[i].right.push_back(int(j));
        }
    return out;
}

const std::vector<Neighbours>& neighbours(HeapShape shape)
{
    static const std::array<std::vector<Neighbours>, kShapes> tables = [] {
        std::array<std::vector<Neighbours>, kShapes> out;
        for (int i = 0; i < kShapes; ++i)
            out[std::size_t(i)] = neighboursIn(layout(HeapShape(i)));
        return out;
    }();
    return tables[std::size_t(shape)];
}

using Occupied = std::array<bool, kTiles>;

bool anyOf(const std::vector<int>& slots, const Occupied& occupied)
{
    return std::any_of(slots.begin(), slots.end(),
                       [&](int s) { return occupied[std::size_t(s)]; });
}

bool freeIn(const Neighbours& n, int slot, const Occupied& occupied)
{
    return occupied[std::size_t(slot)] && !anyOf(n.above, occupied)
        && (!anyOf(n.left, occupied) || !anyOf(n.right, occupied));
}

Occupied occupiedBy(const std::array<Face, kTiles>& faces)
{
    Occupied occupied {};
    for (int i = 0; i < kTiles; ++i)
        occupied[std::size_t(i)] = faces[std::size_t(i)] != 0;
    return occupied;
}

} // namespace


const std::vector<Slot>& layout(HeapShape shape)
{
    static const std::array<std::vector<Slot>, kShapes> layouts = [] {
        std::array<std::vector<Slot>, kShapes> out;
        for (int i = 0; i < kShapes; ++i)
            out[std::size_t(i)] = buildLayout(HeapShape(i));
        return out;
    }();
    return layouts[std::size_t(shape)];
}

int layoutWidth(HeapShape shape)
{
    int w = 0;
    for (const Slot& s : layout(shape))
        w = std::max(w, s.x + 2);
    return w;
}

int layoutHeight(HeapShape shape)
{
    int h = 0;
    for (const Slot& s : layout(shape))
        h = std::max(h, s.y + 2);
    return h;
}

int layoutLayers(HeapShape shape)
{
    int z = 0;
    for (const Slot& s : layout(shape))
        z = std::max(z, s.z + 1);
    return z;
}

void Board::deal(std::mt19937& rng, HeapShape shape)
{
    m_shape = shape;
    std::vector<int> all(kTiles);
    for (int i = 0; i < kTiles; ++i)
        all[std::size_t(i)] = i;
    m_faces.fill(0);
    // A full heap always fills within a handful of tries; the loop is the
    // retry fill() leaves to its caller.
    while (!fill(all, fullSet(), rng)) { }
}

int Board::remaining() const
{
    return int(std::count_if(m_faces.begin(), m_faces.end(), [](Face f) { return f != 0; }));
}

bool Board::uncovered(int slot) const
{
    return !anyOf(neighbours(m_shape)[std::size_t(slot)].above, occupiedBy(m_faces));
}

bool Board::sideOpen(int slot) const
{
    const Occupied occupied = occupiedBy(m_faces);
    const Neighbours& n = neighbours(m_shape)[std::size_t(slot)];
    return !anyOf(n.left, occupied) || !anyOf(n.right, occupied);
}

bool Board::take(int a, int b)
{
    if (a == b || !isFree(a) || !isFree(b) || !matches(at(a), at(b)))
        return false;
    m_faces[std::size_t(a)] = 0;
    m_faces[std::size_t(b)] = 0;
    return true;
}

std::vector<Pair> Board::freePairs() const
{
    std::vector<int> open;
    for (int i = 0; i < kTiles; ++i)
        if (isFree(i))
            open.push_back(i);
    std::vector<Pair> pairs;
    for (std::size_t i = 0; i < open.size(); ++i)
        for (std::size_t j = i + 1; j < open.size(); ++j)
            if (matches(at(open[i]), at(open[j])))
                pairs.emplace_back(open[i], open[j]);
    return pairs;
}

std::optional<Pair> Board::hint() const
{
    const std::vector<Pair> pairs = freePairs();
    if (pairs.empty())
        return std::nullopt;
    return pairs.front();
}

bool Board::reshuffle(std::mt19937& rng)
{
    std::vector<int> slots;
    std::vector<Face> tiles;
    for (int i = 0; i < kTiles; ++i)
        if (present(i)) {
            slots.push_back(i);
            tiles.push_back(at(i));
        }
    // A sparse heap can be impossible to deal, so the tries are bounded.
    for (int attempt = 0; attempt < 200; ++attempt)
        if (fill(slots, tiles, rng))
            return true;
    return false;
}

bool Board::fill(const std::vector<int>& slots, const std::vector<Face>& tiles,
                 std::mt19937& rng)
{
    // The tiles into matching pairs: shuffled within each group, then the
    // pairs shuffled among themselves.
    std::vector<std::vector<Face>> groups(kLastFace + 1);
    for (Face f : tiles)
        groups[std::size_t(matchGroup(f))].push_back(f);
    std::vector<std::pair<Face, Face>> pairs;
    for (std::vector<Face>& group : groups) {
        if (group.size() % 2 != 0)
            return false;
        shuffleInPlace(group, rng);
        for (std::size_t i = 0; i < group.size(); i += 2)
            pairs.emplace_back(group[i], group[i + 1]);
    }
    shuffleInPlace(pairs, rng);

    // Then play the empty places forward: take any two that are free, and the
    // next pair is what lies there. Taken in the same order, the heap clears.
    Occupied occupied {};
    for (int s : slots)
        occupied[std::size_t(s)] = true;
    std::array<Face, kTiles> faces = m_faces;
    std::vector<Pair> order;
    for (const auto& [first, second] : pairs) {
        std::vector<int> open;
        for (int s : slots)
            if (freeIn(neighbours(m_shape)[std::size_t(s)], s, occupied))
                open.push_back(s);
        if (open.size() < 2)
            return false;
        const int i = pickIndex(rng, open.size());
        int j = pickIndex(rng, open.size() - 1);
        if (j >= i)
            ++j;
        const int a = open[std::size_t(i)];
        const int b = open[std::size_t(j)];
        faces[std::size_t(a)] = first;
        faces[std::size_t(b)] = second;
        occupied[std::size_t(a)] = false;
        occupied[std::size_t(b)] = false;
        order.emplace_back(a, b);
    }
    m_faces = faces;
    m_solution = std::move(order);
    return true;
}

bool Board::restore(const std::array<Face, kTiles>& faces, HeapShape shape)
{
    if (int(shape) < 0 || int(shape) >= kShapes)
        return false;
    std::array<int, kLastFace + 1> count {};
    for (Face f : faces) {
        if (f > kLastFace)
            return false;
        if (f != 0 && ++count[f] > copiesOf(f))
            return false;
    }
    std::array<int, kLastFace + 1> group {};
    for (Face f = 1; f <= kLastFace; ++f)
        group[std::size_t(matchGroup(f))] += count[f];
    if (std::any_of(group.begin(), group.end(), [](int n) { return n % 2 != 0; }))
        return false;

    const Occupied occupied = occupiedBy(faces);
    for (int i = 0; i < kTiles; ++i)
        if (occupied[std::size_t(i)])
            for (int under : neighbours(shape)[std::size_t(i)].below)
                if (!occupied[std::size_t(under)])
                    return false;

    m_faces = faces;
    m_shape = shape;
    m_solution.clear();
    return true;
}

} // namespace mahjong
