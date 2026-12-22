#include "draughtsrecord.h"

#include <algorithm>

namespace {

constexpr int kPiecesASide = 12;

} // namespace

void DraughtsRecord::startFrom(const DraughtsBoard& board, Side toMove)
{
    m_start = board;
    m_first = toMove;
    m_moves.clear();
}

void DraughtsRecord::truncate(std::size_t count)
{
    if (count < m_moves.size())
        m_moves.resize(count);
}

bool DraughtsRecord::fromTheOpening() const
{
    return m_first == Side::Red && m_start.cells() == DraughtsBoard {}.cells();
}

bool DraughtsRecord::leadsTo(const DraughtsBoard& board, Side toMove) const
{
    DraughtsBoard b = m_start;
    Side side = m_first;
    for (const DraughtsMove& m : m_moves) {
        const std::vector<DraughtsMove> legal = b.legalMoves(side);
        const bool allowed = std::any_of(legal.begin(), legal.end(), [&](const DraughtsMove& l) {
            return l.from == m.from && l.steps == m.steps && l.captured == m.captured;
        });
        if (!allowed)
            return false;
        b.apply(m);
        side = other(side);
    }
    return side == toMove && b.cells() == board.cells();
}

DraughtsRecord::Taken DraughtsRecord::lostBy(Side side) const
{
    Taken lost;
    lost.men = kPiecesASide - m_start.count(side);
    DraughtsBoard b = m_start;
    for (const DraughtsMove& m : m_moves) {
        for (const Square& s : m.captured) {
            const Piece p = b.at(s.row, s.col);
            if (belongsTo(p, side))
                ++(isKing(p) ? lost.kings : lost.men);
        }
        b.apply(m);
    }
    return lost;
}

int draughtsSquareNumber(Square s)
{
    return (kBoardSize - 1 - s.row) * (kBoardSize / 2) + (kBoardSize - 1 - s.col) / 2 + 1;
}

std::string draughtsNotation(const DraughtsMove& move)
{
    return std::to_string(draughtsSquareNumber(move.from)) + (move.isCapture() ? 'x' : '-')
        + std::to_string(draughtsSquareNumber(move.destination()));
}
