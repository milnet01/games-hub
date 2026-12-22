#pragma once

#include "chessboard.h"

// Why a move is worth playing, worked out from the board (GHUB-0443). The view
// puts it into words. A reason is given only when the position bears it out, so
// what the player is told is always true of the board in front of them.
namespace chess {

enum class HintWhy {
    None,          // there is no legal move
    Mate,          // the move is checkmate
    EndsCheck,     // the king is in check now; `count` legal moves end it
    OnlyMove,      // nothing else is allowed
    Promotes,      // a pawn reaches the far side and becomes `piece`
    WinsFree,      // takes `piece`, and nothing can take back
    WinsBigger,    // takes `piece`, worth more than the piece that takes it
    MovesToSafety, // the moving `piece` stood to be lost where it was
    GuardsPiece,   // `piece` on `at` stood to be lost, and no longer does
    ChecksAndHits, // gives check, and threatens to win `piece` on `at` too
    HitsTwo,       // threatens to win `piece` on `at`, and another as well
    GivesCheck,
    Hits,          // threatens to win `piece` on `at`
    EvenSwap,      // takes `piece`; taken back, the two are worth the same
    Castles,
    ClearRun,      // no enemy pawn ahead of this pawn on its own or a next file
    MoreSquares,   // the piece reaches `count` squares, where it reached `before`
    TakesCentre,   // a pawn lands on one of the four middle squares
    OpensLine,     // `piece` on `at` reaches more squares once this pawn moves
    Searched,      // none of the above; the search preferred it
};

struct HintReason {
    HintWhy why = HintWhy::None;
    PieceType piece = PieceType::None;
    Square at {};
    int count = 0;
    int before = 0;
};

// What `by` gains, in pawns, by starting to take on `at` with its cheapest
// piece, each side taking back only while it pays. 0 when it gains nothing.
int exchangeGain(const Board& board, Square at, Colour by);

// The first reason in the order above that is true of `move`, a legal move for
// the side to move.
HintReason reasonFor(const Board& board, const Move& move);

} // namespace chess
