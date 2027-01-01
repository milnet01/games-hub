#include "freecelltable.h"

#include "cards/cardcodec.h"

#include <algorithm>
#include <utility>

namespace {
// The undo history is bounded so a long game does not keep every position it
// ever held.
constexpr std::size_t kMaxHistory = 300;
}

void FreeCellTable::deal()
{
    m_liftedColumn = -1;
    m_liftedPile = -1;
    std::vector<Card> deck = makeDeck(1, 4);
    shuffleCards(deck, m_rng);

    for (std::vector<Card>& c : m_columns)
        c.clear();
    for (std::vector<Card>& c : m_cells)
        c.clear();
    for (std::vector<Card>& f : m_foundations)
        f.clear();
    m_history.clear();
    m_moves = 0;

    // All 52 face up across eight columns: four of seven, four of six.
    for (std::size_t i = 0; i < deck.size(); ++i) {
        Card c = deck[i];
        c.faceUp = true;
        m_columns[i % kColumns].push_back(c);
    }
}

std::vector<Card>& FreeCellTable::pileAt(PileKind kind, int index)
{
    switch (kind) {
    case PileKind::Cell: return m_cells[std::size_t(index)];
    case PileKind::Foundation: return m_foundations[std::size_t(index)];
    case PileKind::Column: break;
    }
    return m_columns[std::size_t(index)];
}

const std::vector<Card>& FreeCellTable::pile(PileKind kind, int index) const
{
    return const_cast<FreeCellTable*>(this)->pileAt(kind, index);
}

bool FreeCellTable::won() const
{
    int total = 0;
    for (const std::vector<Card>& f : m_foundations)
        total += int(f.size());
    return total == kPackSize;
}

int FreeCellTable::maxMoveSize(bool toEmptyColumn) const
{
    int freeCells = 0;
    for (const std::vector<Card>& c : m_cells) {
        if (c.empty())
            ++freeCells;
    }
    int emptyColumns = 0;
    for (int i = 0; i < kColumns; ++i) {
        // A column only looks empty because its cards are in the player's hand.
        if (i == m_liftedColumn)
            continue;
        if (m_columns[std::size_t(i)].empty())
            ++emptyColumns;
    }

    // Moving *into* an empty column cannot also use that column as a staging
    // area, so it does not count towards the multiplier.
    if (toEmptyColumn && emptyColumns > 0)
        --emptyColumns;

    return (freeCells + 1) * int(1u << unsigned(std::min(emptyColumns, kColumns)));
}

int FreeCellTable::orderedRunLength(int column) const
{
    const std::vector<Card>& col = m_columns[std::size_t(column)];
    if (col.empty())
        return 0;
    int run = 1;
    for (int i = int(col.size()) - 1; i > 0; --i) {
        const Card& lower = col[std::size_t(i)];
        const Card& upper = col[std::size_t(i - 1)];
        if (upper.rank != lower.rank + 1 || isRed(upper) == isRed(lower))
            break;
        ++run;
    }
    return run;
}

int FreeCellTable::firstMovableIndex(int column) const
{
    return int(m_columns[std::size_t(column)].size()) - orderedRunLength(column);
}

bool FreeCellTable::canStack(const Card& moving, int column) const
{
    const std::vector<Card>& target = m_columns[std::size_t(column)];
    if (target.empty())
        return true;
    const Card& top = target.back();
    return isRed(top) != isRed(moving) && top.rank == moving.rank + 1;
}

bool FreeCellTable::canPlaceOnFoundation(const Card& moving, int foundation) const
{
    const std::vector<Card>& target = m_foundations[std::size_t(foundation)];
    if (target.empty())
        return moving.rank == kAce;
    return target.back().suit == moving.suit && target.back().rank + 1 == moving.rank;
}

void FreeCellTable::pushUndo()
{
    m_history.push_back({ m_columns, m_cells, m_foundations, m_moves });
    // The step the cap pushes out is kept until the next push, so a lift that
    // is put back can return it (GHUB-0302).
    m_trimmed.reset();
    if (m_history.size() > kMaxHistory) {
        m_trimmed = std::move(m_history.front());
        m_history.pop_front();
    }
}

void FreeCellTable::dropUndo()
{
    if (!m_history.empty())
        m_history.pop_back();
    // A lift at the cap pushed the oldest step out; nothing happened, so it
    // goes back (GHUB-0302).
    if (m_trimmed) {
        m_history.push_front(std::move(*m_trimmed));
        m_trimmed.reset();
    }
}

std::vector<Card> FreeCellTable::lift(PileKind kind, int index, int from)
{
    std::vector<Card>& source = pileAt(kind, index);
    if (from < 0 || from >= int(source.size()))
        return {};
    m_liftedColumn = kind == PileKind::Column ? index : -1;
    if (kind == PileKind::Column) {
        // Only a run in alternating colours moves together.
        if (from < firstMovableIndex(index))
            return {};
    } else if (from != int(source.size()) - 1) {
        // A cell holds one card, and a foundation only ever gives back its top.
        return {};
    }

    pushUndo();
    m_liftedKind = kind;
    m_liftedPile = index;
    std::vector<Card> run(source.begin() + from, source.end());
    source.erase(source.begin() + from, source.end());
    return run;
}

void FreeCellTable::putBack(PileKind kind, int index, const std::vector<Card>& run)
{
    std::vector<Card>& source = pileAt(kind, index);
    for (const Card& c : run)
        source.push_back(c);
    m_liftedColumn = -1;
    m_liftedPile = -1;
    dropUndo();
}

bool FreeCellTable::dropOnCell(const std::vector<Card>& run, int cell)
{
    // Back on the cell it came from is not a move (GHUB-0298), as
    // dropOnColumn() refuses its own column.
    if (liftedFrom(PileKind::Cell, cell))
        return false;
    if (run.size() != 1 || !m_cells[std::size_t(cell)].empty())
        return false;
    m_cells[std::size_t(cell)].push_back(run.front());
    // Only once the drop has landed: a refused one goes back to its column,
    // and until then that column still is not free (GHUB-0200).
    m_liftedColumn = -1;
    m_liftedPile = -1;
    ++m_moves;
    return true;
}

bool FreeCellTable::dropOnFoundation(const std::vector<Card>& run, int foundation)
{
    if (liftedFrom(PileKind::Foundation, foundation))
        return false;
    if (run.size() != 1 || !canPlaceOnFoundation(run.front(), foundation))
        return false;
    m_foundations[std::size_t(foundation)].push_back(run.front());
    m_liftedColumn = -1; // as dropOnCell (GHUB-0200)
    m_liftedPile = -1;
    ++m_moves;
    return true;
}

bool FreeCellTable::dropOnColumn(const std::vector<Card>& run, int column, int* limit)
{
    // Setting a run back down on the column it came from is not a move, and
    // moves ARE the score here -- so counting it let a player spend their score
    // picking a run up and putting it straight back (GHUB-0160). Refusing sends
    // the view down its existing put-back path, which also drops the undo
    // snapshot the lift banked, so nothing is recorded either.
    if (column == m_liftedColumn)
        return false;
    if (run.empty() || !canStack(run.front(), column))
        return false;

    const int allowed = maxMoveSize(m_columns[std::size_t(column)].empty());
    if (int(run.size()) > allowed) {
        if (limit != nullptr)
            *limit = allowed;
        return false;
    }

    for (const Card& c : run)
        m_columns[std::size_t(column)].push_back(c);
    m_liftedColumn = -1;
    m_liftedPile = -1;
    ++m_moves;
    return true;
}

bool FreeCellTable::sendToFoundation(PileKind kind, int index)
{
    std::vector<Card>& source = pileAt(kind, index);
    if (source.empty())
        return false;
    for (int f = 0; f < kFoundations; ++f) {
        if (!canPlaceOnFoundation(source.back(), f))
            continue;
        pushUndo();
        m_foundations[std::size_t(f)].push_back(source.back());
        source.pop_back();
        ++m_moves;
        return true;
    }
    return false;
}

void FreeCellTable::undo()
{
    if (m_history.empty())
        return;
    m_liftedColumn = -1;
    m_liftedPile = -1;
    // The snapshot is destroyed on the line below, so take its piles rather
    // than copying them. Copy-assigning here allocates sixteen vectors and
    // then frees the originals a line later, every single undo.
    Snapshot& s = m_history.back();
    m_columns = std::move(s.columns);
    m_cells = std::move(s.cells);
    m_foundations = std::move(s.foundations);
    m_moves = s.moves;
    m_history.pop_back();
}

bool FreeCellTable::restore(const std::array<std::vector<Card>, kColumns>& columns,
                            const std::array<std::vector<Card>, kCells>& cells,
                            const std::array<std::vector<Card>, kFoundations>& foundations,
                            int moves)
{
    // Even at one move a second, a million moves takes over eleven days.
    constexpr int kMaxSavedMoves = 1'000'000;
    if (moves < 0 || moves > kMaxSavedMoves)
        return false;
    for (const std::vector<Card>& c : cells) {
        // A cell holds one card or none. Nothing else is a position the rules
        // could have produced.
        if (c.size() > 1)
            return false;
    }

    // FreeCell never takes a card out of play, so the whole pack must come
    // back: nothing missing and nothing doubled.
    std::vector<Card> all;
    all.reserve(kPackSize);
    cardcodec::gather(all, columns);
    cardcodec::gather(all, cells);
    cardcodec::gather(all, foundations);
    if (!cardcodec::matchesPack(all, 1, 4))
        return false;

    // A foundation is an Ace upward in one suit with no gaps. Nothing checked
    // these at all, so a save could stand a King alone on one -- and the game
    // then goes on accepting cards by rank against a pile the rules could never
    // have built.
    for (const std::vector<Card>& f : foundations) {
        for (std::size_t i = 0; i < f.size(); ++i) {
            if (f[i].rank != int(i) + kAce || f[i].suit != f.front().suit)
                return false;
        }
    }

    m_columns = columns;
    m_cells = cells;
    m_foundations = foundations;
    m_moves = moves;
    m_liftedColumn = -1;
    m_liftedPile = -1;
    m_history.clear();
    return true;
}

// ---------------------------------------------------------------------------
// Hint (GHUB-0438)
// ---------------------------------------------------------------------------

FreeCellTable::Hint FreeCellTable::hint() const
{
    const auto homeFor = [this](const Card& c) {
        for (int f = 0; f < kFoundations; ++f)
            if (canPlaceOnFoundation(c, f))
                return f;
        return -1;
    };
    const auto make = [this](HintWhy why, PileKind fromKind, int fromPile, int fromIndex, PileKind toKind,
                             int toPile) {
        Hint h;
        h.why = why;
        h.fromKind = fromKind;
        h.fromPile = fromPile;
        h.fromIndex = fromIndex;
        h.toKind = toKind;
        h.toPile = toPile;
        h.card = pile(fromKind, fromPile)[std::size_t(fromIndex)];
        if (toKind == PileKind::Column && !m_columns[std::size_t(toPile)].empty())
            h.onto = m_columns[std::size_t(toPile)].back();
        return h;
    };
    int freeCell = -1;
    for (int c = kCells - 1; c >= 0; --c)
        if (m_cells[std::size_t(c)].empty())
            freeCell = c;

    // A card home, from a cell first: it gives the cell back as well.
    for (int c = 0; c < kCells; ++c) {
        const std::vector<Card>& cell = m_cells[std::size_t(c)];
        if (!cell.empty() && homeFor(cell.back()) >= 0)
            return make(HintWhy::ToFoundation, PileKind::Cell, c, 0, PileKind::Foundation, homeFor(cell.back()));
    }
    for (int col = 0; col < kColumns; ++col) {
        const std::vector<Card>& c = m_columns[std::size_t(col)];
        if (!c.empty() && homeFor(c.back()) >= 0)
            return make(HintWhy::ToFoundation, PileKind::Column, col, int(c.size()) - 1, PileKind::Foundation,
                        homeFor(c.back()));
    }

    // Dig out the card a home pile needs next, the shallowest buried first.
    struct Buried {
        int column;
        int index;
    };
    std::vector<Buried> buried;
    for (int col = 0; col < kColumns; ++col) {
        const std::vector<Card>& c = m_columns[std::size_t(col)];
        for (int i = 0; i + 1 < int(c.size()); ++i)
            if (homeFor(c[std::size_t(i)]) >= 0)
                buried.push_back({ col, i });
    }
    std::stable_sort(buried.begin(), buried.end(), [this](const Buried& a, const Buried& b) {
        return m_columns[std::size_t(a.column)].size() - std::size_t(a.index)
            < m_columns[std::size_t(b.column)].size() - std::size_t(b.index);
    });
    for (const Buried& b : buried) {
        const std::vector<Card>& c = m_columns[std::size_t(b.column)];
        // The run on top of it, no deeper than the card itself.
        const int from = std::max(b.index + 1, firstMovableIndex(b.column));
        const int count = int(c.size()) - from;
        const HintWhy why = from == b.index + 1 ? HintWhy::FreesBuried : HintWhy::DigsToward;
        for (bool intoSpace : { false, true })
            for (int t = 0; t < kColumns; ++t) {
                if (t == b.column || m_columns[std::size_t(t)].empty() != intoSpace)
                    continue;
                if (count <= maxMoveSize(intoSpace) && canStack(c[std::size_t(from)], t)) {
                    Hint h = make(why, PileKind::Column, b.column, from, PileKind::Column, t);
                    h.freed = c[std::size_t(b.index)];
                    return h;
                }
            }
        // Only a lone card: one taken off a longer run would go straight back
        // onto it with the next hint.
        if (freeCell >= 0 && count == 1) {
            Hint h = make(HintWhy::ToCell, PileKind::Column, b.column, int(c.size()) - 1, PileKind::Cell, freeCell);
            h.freed = c[std::size_t(b.index)];
            return h;
        }
    }

    // A card back out of its cell, onto a column that takes it.
    for (int cell = 0; cell < kCells; ++cell) {
        const std::vector<Card>& from = m_cells[std::size_t(cell)];
        if (from.empty())
            continue;
        for (int t = 0; t < kColumns; ++t)
            if (!m_columns[std::size_t(t)].empty() && canStack(from.back(), t))
                return make(HintWhy::FromCell, PileKind::Cell, cell, 0, PileKind::Column, t);
    }

    // A whole run joined onto a longer one; a run that was a column's last
    // cards leaves a space behind it.
    for (int col = 0; col < kColumns; ++col) {
        const std::vector<Card>& c = m_columns[std::size_t(col)];
        if (c.empty())
            continue;
        const int from = firstMovableIndex(col);
        const int count = int(c.size()) - from;
        for (int t = 0; t < kColumns; ++t)
            if (t != col && !m_columns[std::size_t(t)].empty() && count <= maxMoveSize(false)
                && canStack(c[std::size_t(from)], t))
                return make(from == 0 ? HintWhy::EmptiesColumn : HintWhy::Builds, PileKind::Column, col, from,
                            PileKind::Column, t);
    }
    return {};
}
