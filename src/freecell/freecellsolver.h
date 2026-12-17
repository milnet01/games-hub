#pragma once

#include "cards/card.h"
#include "freecell/freecelltable.h"

#include <vector>

// A search for a way to win a FreeCell deal (GHUB-0439). Almost every deal
// can be won, so "winnable deals only" here is a guarantee rather than a
// filter that bites often.
//
// A depth-first search with a node budget, which leaves out moves that
// rarely matter, so Winnable is a proof, with the moves in `path`, and
// anything else means only that none was found.
namespace freecellsolver {

struct Move {
    enum class Kind {
        ColumnToHome,
        CellToHome,     // the cell holding `card`
        ColumnToColumn, // the run from `index` of column `from` onto column `to`
        CellToColumn,   // the cell holding `card`, onto column `to`
        ColumnToCell,   // the top of column `from`, into any free cell
    };
    Kind kind = Kind::ColumnToHome;
    Card card;
    int from = -1;
    int index = -1;
    int to = -1;
};

enum class Verdict { Winnable, NoneFound, OutOfBudget };

struct Result {
    Verdict verdict = Verdict::NoneFound;
    std::vector<Move> path;
    long nodes = 0;
};

Result solve(const FreeCellTable& table, long nodeBudget);

// What "winnable deals only" spends: the search on one deal, and how many
// deals it tries before it keeps one it could not prove. Most winnable deals
// are proved in a few hundred positions and a few take a million, so many
// small searches find a proof sooner than one large one. One search takes a
// few milliseconds, so a new deal never holds the window long (GHUB-0439).
inline constexpr long kDealBudget = 5000;
inline constexpr int kDealTries = 12;

// Deals `table` afresh until a deal is proved winnable, at most kDealTries
// times. False when none was: the last deal stands, unproved.
bool dealWinnable(FreeCellTable& table);

} // namespace freecellsolver
