#pragma once

#include "dealseed.h"

#include "cards/card.h"
#include "cards/hint.h"

#include <array>
#include <deque>
#include <optional>
#include <random>
#include <vector>

// FreeCell: every card face up from the start, four cells to park singles in,
// and almost every deal winnable.
//
// The rules only — no widget, no drag geometry, no painting. Which pile the
// player dropped on is the view's business; whether the cards may go there is
// this. Extracted so gameshub_selftest can reach the rules (GHUB-0066), which
// it never could while they lived inside the widget.
class FreeCellTable
{
public:
    static constexpr int kColumns = 8;
    static constexpr int kCells = 4;
    static constexpr int kFoundations = 4;
    static constexpr int kPackSize = 52;

    enum class PileKind { Cell, Foundation, Column };

    FreeCellTable() { deal(); }

    void deal();

    const std::array<std::vector<Card>, kColumns>& columns() const { return m_columns; }
    const std::array<std::vector<Card>, kCells>& cells() const { return m_cells; }
    const std::array<std::vector<Card>, kFoundations>& foundations() const
    {
        return m_foundations;
    }
    const std::vector<Card>& pile(PileKind kind, int index) const;
    int moves() const { return m_moves; }
    bool won() const;

    // How many cards may move as a unit: one, doubled for every empty column,
    // times one more than the free cells. This is the rule that makes FreeCell
    // a planning game rather than a shuffling one.
    int maxMoveSize(bool toEmptyColumn) const;
    // The length of the alternating-colour, descending run at the foot of a
    // column. Only a run like that can be picked up together.
    int orderedRunLength(int column) const;
    // The lowest index in a column the player may take hold of.
    int firstMovableIndex(int column) const;
    bool canStack(const Card& moving, int column) const;
    bool canPlaceOnFoundation(const Card& moving, int foundation) const;

    // Picks cards up off a pile, ready to be dropped somewhere. Returns them,
    // or an empty vector if that is not a hold the rules allow.
    //
    // The undo snapshot is taken HERE, before the cards leave the pile, and
    // that is the whole point of doing it in one place. The view used to
    // snapshot at DROP time -- by which point the drag had already erased the
    // cards from their column -- so undoing a completed move restored a table
    // that had never held them and the cards were simply gone. FreeCell's own
    // save then refused to reload, because it demands the whole pack back, so
    // the player lost the game as well as the card (GHUB-0126).
    std::vector<Card> lift(PileKind kind, int index, int from);
    // Puts a lifted run back where it came from, and drops the snapshot lift()
    // banked: nothing happened, so there is nothing to undo.
    void putBack(PileKind kind, int index, const std::vector<Card>& run);

    // Each returns false and moves nothing when the drop is not legal; the run
    // stays in the caller's hands for putBack().
    bool dropOnCell(const std::vector<Card>& run, int cell);
    bool dropOnFoundation(const std::vector<Card>& run, int foundation);
    // `limit` is filled with maxMoveSize when the run is refused for being too
    // long, so the view can say how many cards would fit.
    bool dropOnColumn(const std::vector<Card>& run, int column, int* limit = nullptr);

    // Sends the top card of a pile to whichever foundation will take it.
    bool sendToFoundation(PileKind kind, int index);

    // A move the Hint suggests (GHUB-0438): the card at `fromIndex` of pile
    // (fromKind, fromPile), with any run under it, goes to pile (toKind,
    // toPile). why None means no move here looks useful.
    struct Hint {
        HintWhy why = HintWhy::None;
        PileKind fromKind = PileKind::Column;
        int fromPile = -1;
        int fromIndex = -1;
        PileKind toKind = PileKind::Column;
        int toPile = -1;
        Card card;  // the card to take: the top of the run that moves
        Card onto;  // the card it lands on, when it lands on one
        Card freed; // FreesBuried, DigsToward, ToCell: the buried card it is for
    };
    // The most useful move here: a card home, then digging out the buried
    // card a home pile needs next, then a card out of a cell, then a run
    // joined onto a longer one.
    Hint hint() const;

    bool canUndo() const { return !m_history.empty(); }
    // A run in hand counts one: its lift banked a snapshot before it left.
    std::size_t undoDepth() const { return m_history.size(); }
    void undo();

    // Adopts a position from a save. FreeCell never takes a card out of play,
    // so the whole pack must come back -- nothing missing and nothing doubled.
    // False leaves this object alone.
    bool restore(const std::array<std::vector<Card>, kColumns>& columns,
                 const std::array<std::vector<Card>, kCells>& cells,
                 const std::array<std::vector<Card>, kFoundations>& foundations, int moves);

private:
    struct Snapshot {
        std::array<std::vector<Card>, kColumns> columns;
        std::array<std::vector<Card>, kCells> cells;
        std::array<std::vector<Card>, kFoundations> foundations;
        int moves = 0;
    };

    std::vector<Card>& pileAt(PileKind kind, int index);
    void pushUndo();
    void dropUndo();

    std::array<std::vector<Card>, kColumns> m_columns;
    std::array<std::vector<Card>, kCells> m_cells;
    std::array<std::vector<Card>, kFoundations> m_foundations;

    // The column a run was lifted from, or -1. The view holds the run while it
    // is in the air (FreeCell uncovers nothing, so it does not need the table
    // to), but the run's own column then reads EMPTY to maxMoveSize and doubles
    // the supermove limit. A column whose cards are in your hand is not a free
    // staging area.
    int m_liftedColumn = -1;
    // The pile of any kind a run was lifted from (m_liftedPile -1: none), so a
    // drop back on its own cell or foundation is refused like one on its own
    // column (GHUB-0298).
    PileKind m_liftedKind = PileKind::Column;
    int m_liftedPile = -1;
    bool liftedFrom(PileKind kind, int index) const
    {
        return m_liftedPile == index && m_liftedKind == kind;
    }

    std::deque<Snapshot> m_history;
    // The oldest step the last pushUndo() trimmed at the cap, for dropUndo()
    // to restore when that push is taken back.
    std::optional<Snapshot> m_trimmed;
    std::mt19937 m_rng { dealSeed() };
    int m_moves = 0;
};
