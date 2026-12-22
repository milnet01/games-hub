#include "reversihint.h"

#include <algorithm>

namespace {

bool isCorner(Move m)
{
    return (m.row == 0 || m.row == kSize - 1) && (m.col == 0 || m.col == kSize - 1);
}

bool canTakeACorner(const Board& board, Player p)
{
    const std::vector<Move> moves = board.legalMoves(p);
    return std::any_of(moves.begin(), moves.end(), isCorner);
}

// Few enough squares to call the other side short of choice.
constexpr int kFewSquares = 4;

} // namespace

ReversiReason reasonFor(const Board& board, Player p, Move move)
{
    if (!board.isLegal(p, move))
        return {};
    if (isCorner(move))
        return { ReversiWhy::Corner };

    const Player foe = opponent(p);
    const std::vector<Move> legal = board.legalMoves(p);
    Board after = board;
    const int turned = after.play(p, move);
    const int before = board.mobility(foe);
    const int count = after.mobility(foe);

    if (after.gameOver() && after.count(p) > after.count(foe))
        return { ReversiWhy::Wins };
    if (legal.size() == 1)
        return { ReversiWhy::OnlyMove };
    if (count == 0 && after.mobility(p) > 0)
        return { ReversiWhy::GoAgain };

    const bool cornerOpen = canTakeACorner(after, foe);
    if (!cornerOpen && canTakeACorner(board, foe))
        return { ReversiWhy::DeniesCorner };
    if (count > 0 && count <= kFewSquares && count < before)
        return { ReversiWhy::FewReplies, count, before };
    const bool edge = move.row == 0 || move.row == kSize - 1 || move.col == 0 || move.col == kSize - 1;
    if (edge && !cornerOpen)
        return { ReversiWhy::Edge };
    const bool most = std::all_of(legal.begin(), legal.end(), [&](Move m) {
        return m == move || board.flipCount(p, m) < turned;
    });
    if (most)
        return { ReversiWhy::MostDiscs, turned };
    return { ReversiWhy::Searched };
}
