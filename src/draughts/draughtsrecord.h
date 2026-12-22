#pragma once

#include "draughtsboard.h"

#include <cstddef>
#include <string>
#include <vector>

// The moves of a game of draughts from a known position (GHUB-0444): what the
// move list shows and the taken pieces are counted from. It is worked out by
// playing the moves again, so it cannot disagree with them.
class DraughtsRecord
{
public:
    // The whole game: the opening position, Red to move.
    DraughtsRecord() { reset(); }
    void reset() { startFrom(DraughtsBoard {}, Side::Red); }
    // From a position whose earlier moves are not known, as a save from before
    // the record existed holds.
    void startFrom(const DraughtsBoard& board, Side toMove);

    void add(const DraughtsMove& move) { m_moves.push_back(move); }
    // Undo: forgets every move after the first `count`.
    void truncate(std::size_t count);

    const DraughtsBoard& start() const { return m_start; }
    Side first() const { return m_first; }
    const std::vector<DraughtsMove>& moves() const { return m_moves; }
    // False when the moves before start() are missing.
    bool fromTheOpening() const;

    // Whether every move is legal in its turn and the last leaves `board` with
    // `toMove` to play. A saved record is trusted only when this holds.
    bool leadsTo(const DraughtsBoard& board, Side toMove) const;

    struct Taken {
        int men = 0;
        int kings = 0;
    };
    // The pieces `side` has lost. Those lost before start() count as men: which
    // of them were kings is not known.
    Taken lostBy(Side side) const;

private:
    DraughtsBoard m_start;
    Side m_first = Side::Red;
    std::vector<DraughtsMove> m_moves;
};

// The dark squares numbered 1 to 32, as English draughts numbers them: from the
// first player's side, which is Red's here.
int draughtsSquareNumber(Square s);

// "22-18" for a step, "22x15" for a capture, however many jumps it makes.
std::string draughtsNotation(const DraughtsMove& move);
