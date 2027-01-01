#include "spidertable.h"

#include "cards/cardcodec.h"

#include <algorithm>
#include <utility>

namespace {
constexpr std::size_t kMaxHistory = 200;
}

void SpiderTable::deal(int suits)
{
    if (validSuitCount(suits))
        m_suits = suits;

    // Two full packs; the suit count only limits which suits appear.
    std::vector<Card> deck = makeDeck(2, m_suits);
    shuffleCards(deck, m_rng);

    for (std::vector<Card>& c : m_columns)
        c.clear();
    m_stock.clear();
    m_held.clear();
    m_heldFrom = -1;
    m_history.clear();
    m_completed = 0;
    m_moves = 0;

    // The classic deal: 54 cards out, the first four columns getting six.
    std::size_t next = 0;
    for (int col = 0; col < kColumns; ++col) {
        const int count = (col < 4) ? 6 : 5;
        for (int i = 0; i < count; ++i) {
            Card c = deck[next++];
            c.faceUp = (i == count - 1);
            m_columns[std::size_t(col)].push_back(c);
        }
    }
    m_stock.assign(deck.begin() + std::ptrdiff_t(next), deck.end());
    for (Card& c : m_stock)
        c.faceUp = false;
}

int SpiderTable::movableRunLength(int column) const
{
    const std::vector<Card>& col = m_columns[std::size_t(column)];
    if (col.empty())
        return 0;

    int run = 1;
    for (int i = int(col.size()) - 1; i > 0; --i) {
        const Card& lower = col[std::size_t(i)];
        const Card& upper = col[std::size_t(i - 1)];
        if (!upper.faceUp || upper.suit != lower.suit || upper.rank != lower.rank + 1)
            break;
        ++run;
    }
    return run;
}

bool SpiderTable::canDrop(const Card& moving, int column) const
{
    const std::vector<Card>& col = m_columns[std::size_t(column)];
    if (col.empty())
        return true;   // any card may start an empty column
    const Card& top = col.back();
    return top.faceUp && top.rank == moving.rank + 1;
}

bool SpiderTable::canLift(int column, int index) const
{
    if (column < 0 || column >= kColumns)
        return false;
    const std::vector<Card>& col = m_columns[std::size_t(column)];
    if (index < 0 || index >= int(col.size()))
        return false;
    return index >= int(col.size()) - movableRunLength(column);
}

void SpiderTable::pushUndo()
{
    m_history.push_back({ m_columns, m_stock, m_completed, m_moves });
    // The step the cap pushes out is kept until the next push, so a lift that
    // is put back can return it (GHUB-0302).
    m_trimmed.reset();
    if (m_history.size() > kMaxHistory) {
        m_trimmed = std::move(m_history.front());
        m_history.pop_front();
    }
}

void SpiderTable::dropUndo()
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

std::vector<Card> SpiderTable::lift(int column, int index)
{
    if (holding() || !canLift(column, index))
        return {};

    pushUndo();
    std::vector<Card>& col = m_columns[std::size_t(column)];
    m_held.assign(col.begin() + index, col.end());
    col.erase(col.begin() + index, col.end());
    m_heldFrom = column;
    return m_held;
}

void SpiderTable::putBack()
{
    if (!holding())
        return;
    std::vector<Card>& col = m_columns[std::size_t(m_heldFrom)];
    for (const Card& c : m_held)
        col.push_back(c);
    m_held.clear();
    m_heldFrom = -1;
    dropUndo();
}

SpiderTable::Drop SpiderTable::dropOn(int column)
{
    if (!holding() || column < 0 || column >= kColumns)
        return Drop::Refused;
    if (column == m_heldFrom || !canDrop(m_held.front(), column))
        return Drop::Refused;

    for (const Card& c : m_held)
        m_columns[std::size_t(column)].push_back(c);
    m_held.clear();

    // Turn over whatever the run was covering.
    std::vector<Card>& source = m_columns[std::size_t(m_heldFrom)];
    if (!source.empty() && !source.back().faceUp)
        source.back().faceUp = true;
    m_heldFrom = -1;

    ++m_moves;
    return harvest(column) ? Drop::Completed : Drop::Moved;
}

bool SpiderTable::harvest(int column)
{
    std::vector<Card>& col = m_columns[std::size_t(column)];
    if (int(col.size()) < kRunLength)
        return false;

    // A complete run is King down to Ace, one suit, all face up.
    const int start = int(col.size()) - kRunLength;
    for (int i = 0; i < kRunLength; ++i) {
        const Card& c = col[std::size_t(start) + std::size_t(i)];
        if (!c.faceUp || c.rank != kKing - i || c.suit != col[std::size_t(start)].suit)
            return false;
    }

    col.erase(col.begin() + start, col.end());
    ++m_completed;
    if (!col.empty() && !col.back().faceUp)
        col.back().faceUp = true;
    return true;
}

bool SpiderTable::canDealRow() const
{
    // Not while a run is held: the row would go under it, and the deal's undo
    // snapshot would hold the table without the held cards (GHUB-0294).
    if (m_stock.empty() || holding())
        return false;
    for (const std::vector<Card>& col : m_columns) {
        if (col.empty())
            return false;
    }
    return true;
}

bool SpiderTable::dealRow(std::vector<int>* harvested)
{
    if (harvested != nullptr)
        harvested->clear();
    if (!canDealRow())
        return false;

    pushUndo();
    for (int col = 0; col < kColumns && !m_stock.empty(); ++col) {
        Card c = m_stock.back();
        m_stock.pop_back();
        c.faceUp = true;
        m_columns[std::size_t(col)].push_back(c);
    }
    for (int col = 0; col < kColumns; ++col) {
        if (harvest(col) && harvested != nullptr)
            harvested->push_back(col);
    }
    return true;
}

void SpiderTable::undo()
{
    if (m_history.empty())
        return;
    // The snapshot is destroyed on the line below, so take its piles rather
    // than copying them. Copy-assigning here allocates eleven vectors and then
    // frees the originals a line later, every single undo.
    Snapshot& s = m_history.back();
    m_columns = std::move(s.columns);
    m_stock = std::move(s.stock);
    m_completed = s.completed;
    m_moves = s.moves;
    m_history.pop_back();
    m_held.clear();
    m_heldFrom = -1;
}

bool SpiderTable::restore(const std::array<std::vector<Card>, kColumns>& columns,
                          const std::vector<Card>& stock, int suits, int completed, int moves)
{
    constexpr int kMaxSavedMoves = 10'000'000; // leave room to count moves after a restore
    if (!validSuitCount(suits) || completed < 0 || completed > kRunsToWin
        || moves < 0 || moves > kMaxSavedMoves)
        return false;

    std::vector<Card> all;
    all.reserve(kPackCards);
    cardcodec::gather(all, columns);
    cardcodec::gather(all, stock);
    if (all.size() != std::size_t(kPackCards - kRunLength * completed)
        || !cardcodec::fitsPack(all, 2, suits))
        return false;
    // Each removed run takes one of every rank in a single suit.
    for (Suit suit : { Suit::Clubs, Suit::Diamonds, Suit::Hearts, Suit::Spades }) {
        std::array<int, kRunLength> counts {};
        for (const Card& card : all)
            if (card.suit == suit)
                ++counts[std::size_t(card.rank - kAce)];
        if (!std::all_of(counts.begin(), counts.end(), [&](int n) { return n == counts.front(); }))
            return false;
    }
    // The stock is dealt a row of ten at a time, so it only ever holds whole
    // rows. A short one would read as empty on screen and still deal.
    if (stock.size() % std::size_t(kColumns) != 0)
        return false;

    // Once a column turns face up it stays face up to the end of the column,
    // and movableRunLength() walks from the top assuming the same. A save could
    // otherwise bury a face-down card above a face-up one and let a run be
    // lifted through cards nobody has turned over.
    for (const std::vector<Card>& column : columns) {
        bool seenFaceUp = false;
        for (const Card& c : column) {
            if (c.faceUp)
                seenFaceUp = true;
            else if (seenFaceUp)
                return false;
        }
        if (!column.empty() && !seenFaceUp)
            return false;
    }

    m_columns = columns;
    m_stock = stock;
    m_suits = suits;
    m_completed = completed;
    m_moves = moves;
    m_history.clear();
    m_held.clear();
    m_heldFrom = -1;
    return true;
}

// ---------------------------------------------------------------------------
// Hint (GHUB-0438)
// ---------------------------------------------------------------------------

SpiderTable::Hint SpiderTable::hint() const
{
    const auto make = [this](HintWhy why, int from, int index, int to) {
        Hint h;
        h.why = why;
        h.fromColumn = from;
        h.fromIndex = index;
        h.toColumn = to;
        h.card = m_columns[std::size_t(from)][std::size_t(index)];
        if (!m_columns[std::size_t(to)].empty())
            h.onto = m_columns[std::size_t(to)].back();
        return h;
    };
    // Every rule below moves a column's whole same-suit run: part of one
    // leaves a card of its own suit behind, which gains nothing.
    const auto runStart = [this](int col) { return int(m_columns[std::size_t(col)].size()) - movableRunLength(col); };
    const auto onTop = [this](int t, const Card& c, bool sameSuit) {
        const std::vector<Card>& to = m_columns[std::size_t(t)];
        return !to.empty() && to.back().faceUp && to.back().rank == c.rank + 1
            && (!sameSuit || to.back().suit == c.suit);
    };

    for (int pass = 0; pass < 4; ++pass) {
        for (int col = 0; col < kColumns; ++col) {
            const std::vector<Card>& c = m_columns[std::size_t(col)];
            if (c.empty())
                continue;
            const int s = runStart(col);
            const Card& top = c[std::size_t(s)];
            const bool turnsOver = s > 0 && !c[std::size_t(s - 1)].faceUp;
            for (int t = 0; t < kColumns; ++t) {
                if (t == col)
                    continue;
                switch (pass) {
                case 0: // finishes a king-to-ace run
                    if (onTop(t, top, true) && c.back().rank == kAce
                        && movableRunLength(t) + movableRunLength(col) >= kRunLength)
                        return make(HintWhy::FinishesRun, col, s, t);
                    break;
                case 1: // builds in one suit
                    // A whole column moved while the stock still has rows
                    // leaves a space the next hint fills again from a run,
                    // which this would then put back: so not while it does.
                    if (onTop(t, top, true) && (s > 0 || m_stock.empty()))
                        return make(HintWhy::BuildsSuit, col, s, t);
                    break;
                case 2: // turns over a hidden card
                    // Not a move that only empties a column: the next hint
                    // fills that space again, and the two take turns for ever.
                    if (onTop(t, top, false) && turnsOver)
                        return make(HintWhy::TurnsOver, col, s, t);
                    break;
                default: // into a space, if it turns a card over
                    if (m_columns[std::size_t(t)].empty() && turnsOver)
                        return make(HintWhy::TurnsOver, col, s, t);
                    break;
                }
            }
        }
    }
    if (canDealRow()) {
        Hint h;
        h.why = HintWhy::DealRow;
        return h;
    }
    // A row is dealt only onto full columns, so a space is filled first, with
    // a run that leaves something behind it.
    if (!m_stock.empty()) {
        int space = -1;
        for (int t = kColumns - 1; t >= 0; --t)
            if (m_columns[std::size_t(t)].empty())
                space = t;
        // A run whose column has more under it first; failing that, a lone
        // top card, which splits the fewest cards of one suit.
        for (int col = 0; space >= 0 && col < kColumns; ++col)
            if (runStart(col) > 0)
                return make(HintWhy::FillsSpace, col, runStart(col), space);
        for (int col = 0; space >= 0 && col < kColumns; ++col)
            if (m_columns[std::size_t(col)].size() >= 2)
                return make(HintWhy::FillsSpace, col, int(m_columns[std::size_t(col)].size()) - 1, space);
    }
    return {};
}
