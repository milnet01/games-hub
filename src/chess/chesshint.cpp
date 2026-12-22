#include "chesshint.h"

#include <algorithm>
#include <cstdlib>
#include <vector>

namespace chess {

namespace {

// Material in pawns, as Board::material() counts it. A king is only here to be
// the last piece anyone takes with.
int worth(PieceType type)
{
    switch (type) {
    case PieceType::Pawn:   return 1;
    case PieceType::Knight:
    case PieceType::Bishop: return 3;
    case PieceType::Rook:   return 5;
    case PieceType::Queen:  return 9;
    case PieceType::King:   return 100;
    case PieceType::None:   break;
    }
    return 0;
}

int squaresFrom(const Board& board, Square from, Colour side)
{
    const std::vector<Move> moves = board.legalMoves(side);
    return int(std::count_if(moves.begin(), moves.end(), [&](const Move& m) { return m.from == from; }));
}

struct Standing {
    PieceType piece = PieceType::None;
    Square at;
};

// The pieces of `side`, king aside, dearest first.
std::vector<Standing> piecesOf(const Board& board, Colour side)
{
    std::vector<Standing> out;
    for (int row = 0; row < kRanks; ++row)
        for (int col = 0; col < kFiles; ++col)
            if (board.at(row, col).is(side) && board.at(row, col).type != PieceType::King)
                out.push_back({ board.at(row, col).type, { row, col } });
    std::stable_sort(out.begin(), out.end(),
                     [](const Standing& a, const Standing& b) { return worth(a.piece) > worth(b.piece); });
    return out;
}

// The pieces the moved piece now threatens to win and did not before, dearest
// first. None when the moved piece can itself be won where it stands.
std::vector<Standing> newThreats(const Board& before, const Board& after, const Move& move)
{
    const Colour mine = before.toMove();
    const Colour theirs = other(mine);
    if (exchangeGain(after, move.to, theirs) > 0)
        return {};
    const std::vector<Move> takes = after.legalCaptures(mine);
    std::vector<Standing> out;
    for (const Standing& target : piecesOf(after, theirs)) {
        const bool reached = std::any_of(takes.begin(), takes.end(), [&](const Move& m) {
            return m.from == move.to && m.to == target.at;
        });
        if (reached && exchangeGain(after, target.at, mine) > 0 && exchangeGain(before, target.at, mine) == 0)
            out.push_back(target);
    }
    return out;
}

bool clearOfEnemyPawns(const Board& board, Square pawn, Colour side)
{
    const int step = side == Colour::White ? -1 : 1;
    for (int row = pawn.row + step; row >= 0 && row < kRanks; row += step) {
        for (int col = std::max(0, pawn.col - 1); col <= std::min(kFiles - 1, pawn.col + 1); ++col) {
            const Piece p = board.at(row, col);
            if (p.is(other(side)) && p.type == PieceType::Pawn)
                return false;
        }
    }
    return true;
}

} // namespace

int exchangeGain(const Board& board, Square at, Colour by)
{
    const Piece victim = board.at(at);
    if (!victim.is(other(by)))
        return 0;
    const std::vector<Move> takes = board.legalCaptures(by);
    const Move* cheapest = nullptr;
    for (const Move& m : takes) {
        if (m.to == at
            && (cheapest == nullptr || worth(board.at(m.from).type) < worth(board.at(cheapest->from).type)))
            cheapest = &m;
    }
    if (cheapest == nullptr)
        return 0;
    Board next = board;
    next.apply(*cheapest);
    return std::max(0, worth(victim.type) - exchangeGain(next, at, other(by)));
}

HintReason reasonFor(const Board& board, const Move& move)
{
    const Colour mine = board.toMove();
    const Colour theirs = other(mine);
    const std::vector<Move> legal = board.legalMoves();
    if (std::find(legal.begin(), legal.end(), move) == legal.end())
        return {};

    Board after = board;
    after.apply(move);
    const PieceType mover = board.at(move.from).type;
    const bool checks = after.inCheck();

    if (checks && after.legalMoves().empty())
        return { HintWhy::Mate };
    if (board.inCheck())
        return { HintWhy::EndsCheck, PieceType::None, {}, int(legal.size()) };
    if (legal.size() == 1)
        return { HintWhy::OnlyMove };
    if (move.promotion != PieceType::None)
        return { HintWhy::Promotes, move.promotion };

    const PieceType taken = move.enPassant ? PieceType::Pawn : board.at(move.to).type;
    bool takenBack = false;
    if (taken != PieceType::None) {
        const std::vector<Move> replies = after.legalMoves();
        takenBack = std::any_of(replies.begin(), replies.end(), [&](const Move& m) { return m.to == move.to; });
        if (!takenBack)
            return { HintWhy::WinsFree, taken };
        if (worth(taken) > worth(mover))
            return { HintWhy::WinsBigger, taken };
    }

    // A side in check must answer that first, so a piece it cannot take this
    // moment is not yet safe.
    if (!checks) {
        for (const Standing& piece : piecesOf(board, mine)) {
            const bool moved = piece.at == move.from;
            if (exchangeGain(board, piece.at, theirs) > 0
                && exchangeGain(after, moved ? move.to : piece.at, theirs) == 0)
                return { moved ? HintWhy::MovesToSafety : HintWhy::GuardsPiece, piece.piece, piece.at };
        }
    }

    const std::vector<Standing> threats = newThreats(board, after, move);
    if (checks)
        return threats.empty() ? HintReason { HintWhy::GivesCheck }
                               : HintReason { HintWhy::ChecksAndHits, threats.front().piece, threats.front().at };
    if (!threats.empty())
        return { threats.size() > 1 ? HintWhy::HitsTwo : HintWhy::Hits, threats.front().piece, threats.front().at };
    if (takenBack && worth(taken) == worth(mover))
        return { HintWhy::EvenSwap, taken };
    if (move.castle)
        return { HintWhy::Castles };

    if (mover == PieceType::Pawn) {
        if (clearOfEnemyPawns(after, move.to, mine))
            return { HintWhy::ClearRun };
        const bool middle = (move.to.row == 3 || move.to.row == 4) && (move.to.col == 3 || move.to.col == 4);
        if (middle)
            return { HintWhy::TakesCentre, PieceType::Pawn };
        // One square more is not a line opened: a rook behind any pawn that
        // steps gains that much.
        HintReason best { HintWhy::None, PieceType::None, {}, 1, 0 };
        for (const Standing& piece : piecesOf(board, mine)) {
            if (piece.at == move.from)
                continue;
            const int before = squaresFrom(board, piece.at, mine);
            const int count = squaresFrom(after, piece.at, mine);
            if (count - before > best.count - best.before)
                best = { HintWhy::OpensLine, piece.piece, piece.at, count, before };
        }
        if (best.why != HintWhy::None)
            return best;
    } else if (mover != PieceType::King) {
        const int before = squaresFrom(board, move.from, mine);
        const int count = squaresFrom(after, move.to, mine);
        if (count > before)
            return { HintWhy::MoreSquares, mover, move.from, count, before };
    }
    return { HintWhy::Searched };
}

} // namespace chess
