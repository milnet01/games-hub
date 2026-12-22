#pragma once

#include "draughtsboard.h"

// Why a move is worth playing, worked out from the board (GHUB-0443), as
// chess/chesshint.h does for Chess.
enum class DraughtsWhy {
    None,      // there is no legal move
    Wins,      // the other side is left with no move
    OnlyMove,  // nothing else is allowed; `taken` pieces if it is a capture
    Crowns,    // a man reaches the far side
    TakesSafe, // taking is compulsory; this takes `taken`, and nothing is taken back
    TakesMost, // ... and no other capture takes as many
    Rescues,   // the other side could take now, and after this it cannot
    Shot,      // however the other side takes, more is taken back
    EvenSwap,  // however the other side takes, at least as much is taken back
    Safe,      // the other side can take nothing after it
    Searched,  // none of the above; the search preferred it
};

struct DraughtsReason {
    DraughtsWhy why = DraughtsWhy::None;
    int taken = 0;
};

// The first reason in the order above that is true of `move`, a legal move for
// `side`.
DraughtsReason reasonFor(const DraughtsBoard& board, Side side, const DraughtsMove& move);
