#pragma once

// Why a solitaire's Hint picks the move it does (GHUB-0438). The rules core
// names the reason and the cards in it; the view puts it into words, so no
// sentence is built where tr() cannot reach it.
enum class HintWhy {
    None,          // nothing on the table helps and the stock has nothing to give
    ToFoundation,  // the card goes up on its home pile
    TurnsOver,     // the move turns over the face-down card under it
    FreesBuried,   // the move uncovers `freed`, the next card a home pile needs
    DigsToward,    // the move takes a card off the pile `freed` is buried in
    EmptiesColumn, // the move leaves a column empty for a king or a long run
    Builds,        // the move joins the card onto a longer run
    BuildsSuit,    // Spider: onto the next card up in its own suit
    FinishesRun,   // Spider: the move completes a king-to-ace run
    FromWaste,     // the waste card plays onto the table
    FromCell,      // FreeCell: the card comes back out of its free cell
    ToCell,        // FreeCell: parked in a free cell to free `freed`
    FillsSpace,    // Spider: an empty column must be filled before a row is dealt
    DrawStock,     // turn a card (or three) from the stock
    RecycleWaste,  // turn the waste back over to make a new stock
    DealRow,       // Spider: deal a row onto every column
    PairsTo13,     // Pyramid: two cards that add up to 13
    KingAlone,     // Pyramid: a king goes on its own
};
