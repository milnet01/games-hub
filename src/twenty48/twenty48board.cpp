#include "twenty48board.h"

#include <algorithm>
#include <vector>

int Twenty48Board::maxTile(int size)
{
    const int doublings = std::min(size * size + 1, 30);
    return int(1u << unsigned(doublings));
}

void Twenty48Board::newGame(int size)
{
    m_size = std::clamp(size, kMinSize, kMaxSize);
    newGame();
}

void Twenty48Board::newGame()
{
    m_cells.assign(std::size_t(cellCount()), 0);
    m_previous.assign(std::size_t(cellCount()), 0);
    m_moves.clear();
    m_lastSpawn = -1;
    m_score = 0;
    m_previousScore = 0;
    m_canUndo = false;
    m_reachedTarget = false;
    spawn();
    spawn();
}

bool Twenty48Board::slide(Direction direction)
{
    const std::vector<int> before = m_cells;
    const int beforeScore = m_score;
    const bool beforeReachedTarget = m_reachedTarget;
    m_moves.clear();
    m_lastSpawn = -1;

    // Every direction is the same operation over a line; only the traversal
    // order changes, so the merge logic is written once.
    const bool horizontal = direction == Direction::Left || direction == Direction::Right;
    const bool forward = direction == Direction::Left || direction == Direction::Up;
    // Equal tiles at the largest value any board allows stay apart: joined,
    // they would overflow.
    const int largest = maxTile(kMaxSize);

    std::vector<int> line(static_cast<std::size_t>(m_size));
    std::vector<int> tiles;
    tiles.reserve(std::size_t(m_size));
    for (int index = 0; index < m_size; ++index) {
        // The line's squares, front first: the front is where tiles go.
        for (int i = 0; i < m_size; ++i) {
            const int along = forward ? i : m_size - 1 - i;
            line[std::size_t(i)] = horizontal ? index * m_size + along : along * m_size + index;
        }
        tiles.clear();
        for (int square : line)
            if (before[std::size_t(square)] != 0)
                tiles.push_back(square);

        // Compact towards the front, merging equal neighbours ONCE each,
        // front to back: 2 2 2 2 becomes 4 4, never 8.
        for (int square : line)
            m_cells[std::size_t(square)] = 0;
        int slot = 0;
        for (std::size_t i = 0; i < tiles.size(); ++i) {
            const int value = before[std::size_t(tiles[i])];
            const int to = line[std::size_t(slot++)];
            if (i + 1 < tiles.size() && before[std::size_t(tiles[i + 1])] == value && value < largest) {
                const int joined = value * 2;
                m_cells[std::size_t(to)] = joined;
                m_score += joined;
                if (joined >= kTarget)
                    m_reachedTarget = true;
                m_moves.push_back({ tiles[i], to, value, true });
                m_moves.push_back({ tiles[i + 1], to, value, true });
                ++i;
            } else {
                m_cells[std::size_t(to)] = value;
                m_moves.push_back({ tiles[i], to, value, false });
            }
        }
    }

    if (m_cells == before) {
        m_score = beforeScore;
        m_reachedTarget = beforeReachedTarget;
        m_moves.clear();
        return false;
    }

    m_previous = before;
    m_previousScore = beforeScore;
    m_previousReachedTarget = beforeReachedTarget;
    m_canUndo = true;
    return true;
}

void Twenty48Board::spawn()
{
    std::vector<int> free;
    free.reserve(std::size_t(cellCount()));
    for (int i = 0; i < cellCount(); ++i) {
        if (m_cells[std::size_t(i)] == 0)
            free.push_back(i);
    }
    if (free.empty())
        return;

    std::uniform_int_distribution<std::size_t> pick(0, free.size() - 1);
    // One in ten new tiles is a 4, as in the original.
    std::uniform_int_distribution<int> four(0, 9);
    m_lastSpawn = free[pick(m_rng)];
    m_cells[std::size_t(m_lastSpawn)] = (four(m_rng) == 0) ? 4 : 2;
}

bool Twenty48Board::canMove() const
{
    for (int value : m_cells) {
        if (value == 0)
            return true;
    }
    for (int row = 0; row < m_size; ++row) {
        for (int col = 0; col < m_size; ++col) {
            const int v = at(row, col);
            if (col + 1 < m_size && at(row, col + 1) == v)
                return true;
            if (row + 1 < m_size && at(row + 1, col) == v)
                return true;
        }
    }
    return false;
}

void Twenty48Board::undo()
{
    if (!m_canUndo)
        return;
    m_cells = m_previous;
    m_score = m_previousScore;
    m_reachedTarget = m_previousReachedTarget;
    m_canUndo = false;
    m_moves.clear();
    m_lastSpawn = -1;
}

bool Twenty48Board::restore(const std::array<int, kCells>& cells, int score, bool reachedTarget)
{
    return restore(kSize, std::vector<int>(cells.begin(), cells.end()), score, reachedTarget);
}

bool Twenty48Board::restore(int size, const std::vector<int>& cells, int score, bool reachedTarget)
{
    if (score < 0 || size < kMinSize || size > kMaxSize || int(cells.size()) != size * size)
        return false;

    int tiles = 0;
    // The largest score these tiles could have earned. A tile of value v is
    // built by merges worth v * (log2(v) - 1) altogether, so summing that over
    // the board bounds the score from above -- and it over-counts a 4 that was
    // spawned rather than merged, which keeps it an upper bound rather than an
    // exact one. Derived from the position being restored rather than picked as
    // a round number, and it is what stops a save claiming a score near INT_MAX
    // that the very next merge would overflow.
    long long earned = 0;
    for (int value : cells) {
        if (!isTile(value, size))
            return false;
        if (value == 0)
            continue;
        ++tiles;
        int steps = 0;
        for (int v = value; v > 1; v /= 2)
            ++steps;
        if (steps >= 2)
            earned += 1LL * value * (steps - 1);
    }
    if (score > earned)
        return false;
    // An empty board is not a game in progress, and restoring one would leave
    // the player staring at nothing with no way to move.
    if (tiles == 0)
        return false;

    m_size = size;
    m_cells = cells;
    m_previous = cells;
    m_moves.clear();
    m_lastSpawn = -1;
    m_score = score;
    m_previousScore = score;
    m_reachedTarget = reachedTarget;
    m_previousReachedTarget = reachedTarget;
    m_canUndo = false;
    return true;
}
