#pragma once

#include "dealseed.h"

#include <array>
#include <random>
#include <vector>

// The sliding-tile number game: push everything one way, equal neighbours
// merge, a new tile appears, keep going until nothing can move.
//
// The rules only — no widget, no painting, no undo ACTION, just the position
// and what a push does to it. Extracted so gameshub_selftest can reach them
// (GHUB-0066); before that, 2048's rules were named nowhere in that file.
class Twenty48Board
{
public:
    // The classic board, four squares a side, and the default. Three to six
    // a side can be played too (GHUB-0437).
    static constexpr int kSize = 4;
    static constexpr int kCells = kSize * kSize;
    static constexpr int kMinSize = 3;
    static constexpr int kMaxSize = 6;
    static constexpr int kTarget = 2048;
    // A tile cannot exceed this on the classic board, and a save claiming one
    // did is refused. 2^17 is the largest tile a four-by-four board can
    // reach, and it takes perfect play to get there; anything above it can
    // only be a hand-edited save.
    static constexpr int kMaxTile = int(1u << 17u);
    // The same bound for a board `size` squares a side: one doubling more
    // than it has squares, capped below where an int would overflow.
    static int maxTile(int size);

    enum class Direction { Left, Right, Up, Down };

    // Where one tile went in the last slide, as square indices (row * size +
    // col). Two tiles that joined both end on the same square, `merged`.
    // `value` is the tile's value before the slide.
    struct TileMove {
        int from = 0;
        int to = 0;
        int value = 0;
        bool merged = false;
    };

    Twenty48Board() { newGame(); }

    // Clears the board and lays the opening two tiles, at the size it has.
    void newGame();
    // The same on a board `size` squares a side, held to the sizes offered.
    void newGame(int size);

    int size() const { return m_size; }
    int cellCount() const { return m_size * m_size; }

    // Slides and merges. Returns false when NOTHING moved, in which case the
    // score is left alone and no undo is banked — that is what stops a dead key
    // from wasting a turn, and it is why the caller must not spawn on a false.
    bool slide(Direction direction);
    // What the last slide that moved did, tile by tile, for the view to
    // animate; empty after anything else changes the board.
    const std::vector<TileMove>& lastMoves() const { return m_moves; }

    // A new tile on a free square: nine times out of ten a 2, once a 4, as in
    // the original. Does nothing on a full board.
    void spawn();
    // The square the last spawn() filled, or -1.
    int lastSpawn() const { return m_lastSpawn; }

    // False when the board is full AND no two neighbours match, which is the
    // only way this game ends.
    bool canMove() const;

    bool canUndo() const { return m_canUndo; }
    // Steps back to the position before the last slide that moved something.
    void undo();

    int at(int row, int col) const { return m_cells[std::size_t(row * m_size + col)]; }
    const std::vector<int>& cells() const { return m_cells; }
    int score() const { return m_score; }
    bool reachedTarget() const { return m_reachedTarget; }

    // Adopts a position from a save. 2048 has no pack to check against, so what
    // stands in is the arithmetic: every tile must be a power of two in range,
    // because nothing else can come out of a merge, and an empty board is not a
    // game in progress. False leaves this object untouched.
    // The classic board's form, four by four.
    bool restore(const std::array<int, kCells>& cells, int score, bool reachedTarget);
    // A board `size` squares a side; `cells` row by row.
    bool restore(int size, const std::vector<int>& cells, int score, bool reachedTarget);

    // A value some board could hold: empty, or a power of two in range.
    static bool isTile(int value) { return isTile(value, kMaxSize); }
    // The same, for a board `size` squares a side.
    static bool isTile(int value, int size)
    {
        return value == 0
            || (value >= 2 && value <= maxTile(size)
                && (unsigned(value) & unsigned(value - 1)) == 0);
    }

private:
    int m_size = kSize;
    std::vector<int> m_cells = std::vector<int>(std::size_t(kCells), 0);
    std::vector<int> m_previous = std::vector<int>(std::size_t(kCells), 0);
    std::vector<TileMove> m_moves;
    int m_lastSpawn = -1;
    int m_score = 0;
    int m_previousScore = 0;
    bool m_canUndo = false;
    bool m_reachedTarget = false;
    // Banked with the position. Undo restored the cells and the score and left
    // this set, so taking back the move that reached 2048 left the game still
    // believing it had been reached (GHUB-0160).
    bool m_previousReachedTarget = false;

    std::mt19937 m_rng { dealSeed() };
};
