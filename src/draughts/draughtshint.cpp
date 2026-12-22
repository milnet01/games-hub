#include "draughtshint.h"

#include <algorithm>
#include <climits>

namespace {

// The most pieces `side` could take in one move. Taking is compulsory, so 0
// also says its next move is a plain step.
int mostTaken(const DraughtsBoard& board, Side side)
{
    int most = 0;
    for (const DraughtsMove& m : board.legalMoves(side))
        most = std::max(most, int(m.captured.size()));
    return most;
}

bool samePlay(const DraughtsMove& a, const DraughtsMove& b)
{
    return a.from == b.from && a.steps == b.steps && a.captured == b.captured;
}

} // namespace

DraughtsReason reasonFor(const DraughtsBoard& board, Side side, const DraughtsMove& move)
{
    const std::vector<DraughtsMove> legal = board.legalMoves(side);
    if (std::none_of(legal.begin(), legal.end(), [&](const DraughtsMove& m) { return samePlay(m, move); }))
        return {};

    const int taken = int(move.captured.size());
    const Side foe = other(side);
    DraughtsBoard after = board;
    after.apply(move);
    if (!after.hasAnyMove(foe))
        return { DraughtsWhy::Wins, taken };
    if (legal.size() == 1)
        return { DraughtsWhy::OnlyMove, taken };
    const Square end = move.destination();
    if (!isKing(board.at(move.from.row, move.from.col)) && isKing(after.at(end.row, end.col)))
        return { DraughtsWhy::Crowns, taken };

    const int lost = mostTaken(after, foe);
    if (taken > 0) {
        if (lost == 0)
            return { DraughtsWhy::TakesSafe, taken };
        const bool most = std::all_of(legal.begin(), legal.end(), [&](const DraughtsMove& m) {
            return samePlay(m, move) || int(m.captured.size()) < taken;
        });
        return { most ? DraughtsWhy::TakesMost : DraughtsWhy::Searched, taken };
    }
    if (lost == 0)
        return { mostTaken(board, foe) > 0 ? DraughtsWhy::Rescues : DraughtsWhy::Safe };

    // Every reply is a capture. What comes back after the one that costs most?
    int worst = INT_MAX;
    for (const DraughtsMove& reply : after.legalMoves(foe)) {
        DraughtsBoard next = after;
        next.apply(reply);
        worst = std::min(worst, mostTaken(next, side) - int(reply.captured.size()));
    }
    if (worst > 0)
        return { DraughtsWhy::Shot };
    return { worst == 0 ? DraughtsWhy::EvenSwap : DraughtsWhy::Searched };
}
