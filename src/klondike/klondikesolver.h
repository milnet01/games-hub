#pragma once

#include "cards/card.h"
#include "klondike/klondiketable.h"

#include <vector>

// A search for a way to win a Klondike deal (GHUB-0439), so "winnable deals
// only" can refuse a deal before it is shown. About one deal in five cannot be
// won however it is played.
//
// It is a depth-first search with a node budget, and it leaves out moves that
// rarely matter (a card back off a home pile, a run shuffled between columns
// that turns nothing over) to stay quick. So Winnable is a proof, with the
// moves that win in `path`, and anything else means only that none was found.
namespace klondikesolver {

struct Move {
    enum class Kind {
        StockToFoundation, // turn the stock until `card` is on the waste, then send it home
        StockToTableau,    // turn the stock until `card` is on the waste, then onto column `to`
        TableauToFoundation,
        TableauToTableau,  // the run from `index` of column `from` onto column `to`
    };
    Kind kind = Kind::TableauToFoundation;
    Card card;
    int from = -1;
    int index = -1;
    int to = -1;
};

enum class Verdict { Winnable, NoneFound, OutOfBudget };

struct Result {
    Verdict verdict = Verdict::NoneFound;
    std::vector<Move> path; // Winnable: the moves, in order, from the table given
    long nodes = 0;         // positions looked at
};

// Searches from `table` as it stands, turning the stock `table.drawCount()`
// at a time with unlimited turns of the waste, as KlondikeTable plays it.
Result solve(const KlondikeTable& table, long nodeBudget);

// What "winnable deals only" spends: the search on one deal, and how many
// deals it tries before it keeps one it could not prove. Most winnable deals
// are proved in a few hundred positions and a few take a million, so many
// small searches find a proof sooner than one large one. One search takes a
// few milliseconds, so a new deal never holds the window long (GHUB-0439).
inline constexpr long kDealBudget = 5000;
inline constexpr int kDealTries = 12;

// Deals `table` afresh until a deal is proved winnable, at most kDealTries
// times. False when none was: the last deal stands, unproved.
bool dealWinnable(KlondikeTable& table);

} // namespace klondikesolver
