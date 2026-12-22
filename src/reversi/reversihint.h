#pragma once

#include "board.h"

// Why a move is worth playing, worked out from the board (GHUB-0443), as
// chess/chesshint.h does for Chess.
enum class ReversiWhy {
    None,         // not a legal move
    Corner,
    Wins,         // it ends the game with more discs than the other side
    OnlyMove,     // nothing else is allowed
    GoAgain,      // the other side is left with no move, so the turn comes back
    DeniesCorner, // the other side could take a corner now, and after this none
    FewReplies,   // the other side has `count` squares after it, where it had `before`
    Edge,         // on an edge, and it opens no corner to the other side
    MostDiscs,    // turns `count` discs, more than any other move
    Searched,     // none of the above; the search preferred it
};

struct ReversiReason {
    ReversiWhy why = ReversiWhy::None;
    int count = 0;
    int before = 0;
};

// The first reason in the order above that is true of `move` for `p`.
ReversiReason reasonFor(const Board& board, Player p, Move move);
