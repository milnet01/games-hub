#include "ai.h"

#include <algorithm>
#include <climits>
#include <random>

namespace {

// Classic Reversi square values: corners are permanent, the squares next to
// them hand a corner to the opponent, so they are heavily penalised.
constexpr int kWeights[kCells] = {
    120, -20, 20,  5,  5, 20, -20, 120,
    -20, -40, -5, -5, -5, -5, -40, -20,
     20,  -5, 15,  3,  3, 15,  -5,  20,
      5,  -5,  3,  3,  3,  3,  -5,   5,
      5,  -5,  3,  3,  3,  3,  -5,   5,
     20,  -5, 15,  3,  3, 15,  -5,  20,
    -20, -40, -5, -5, -5, -5, -40, -20,
    120, -20, 20,  5,  5, 20, -20, 120,
};

int searchDepth(Difficulty d)
{
    switch (d) {
    case Difficulty::Easy:   return 1;
    case Difficulty::Medium: return 4;
    case Difficulty::Hard:   return 6;
    }
    return 4;
}

// Score of the position from p's point of view.
int evaluate(const Board& b, Player p)
{
    const Player o = opponent(p);

    // Endgame: nothing matters but the final disc count.
    if (b.emptyCount() <= 10)
        return (b.count(p) - b.count(o)) * 100;

    int positional = 0;
    for (int r = 0; r < kSize; ++r) {
        for (int c = 0; c < kSize; ++c) {
            const Cell cell = b.at(r, c);
            if (cell == Cell::Empty)
                continue;
            const int w = kWeights[r * kSize + c];
            positional += (cell == static_cast<Cell>(p)) ? w : -w;
        }
    }

    // Mobility: keeping options open matters more than owning discs early on.
    const int mine = b.mobility(p);
    const int theirs = b.mobility(o);
    const int mobility = (mine + theirs) ? 100 * (mine - theirs) / (mine + theirs) : 0;

    return positional + mobility * 8;
}

int negamax(const Board& b, Player p, int depth, int alpha, int beta)
{
    if (depth <= 0)
        return evaluate(b, p);

    std::vector<Move> moves = b.legalMoves(p);
    if (moves.empty()) {
        // No move available: pass, unless the opponent is stuck too — then the
        // game is over and only the disc count counts. Depth still decreases so
        // a pass chain cannot recurse forever.
        if (b.legalMoves(opponent(p)).empty())
            return (b.count(p) - b.count(opponent(p))) * 1000;
        return -negamax(b, opponent(p), depth - 1, -beta, -alpha);
    }

    // Try promising squares first so alpha-beta prunes more of the tree.
    std::sort(moves.begin(), moves.end(), [](Move a, Move c) {
        return kWeights[a.row * kSize + a.col] > kWeights[c.row * kSize + c.col];
    });

    int best = INT_MIN + 1;
    for (Move m : moves) {
        Board next = b;
        next.play(p, m);
        best = std::max(best, -negamax(next, opponent(p), depth - 1, -beta, -alpha));
        alpha = std::max(alpha, best);
        if (alpha >= beta)
            break;
    }
    return best;
}

} // namespace

std::optional<Move> chooseMove(const Board& b, Player p, Difficulty d, unsigned seed)
{
    // Ties between equally good moves are broken from `seed`, so --seed
    // reaches the computer's choice and two runs at one seed play one game
    // (GHUB-0227). The view draws it from dealSeed() on the main thread as it
    // starts the search: a search abandoned mid-way still finishes on its
    // worker thread, and a draw made there would order the seeds by
    // scheduling. Local, so two searches on two threads share nothing. The
    // index is rng() % n rather than a std::uniform_int_distribution, which
    // maps one seed to different picks under different compilers
    // (code-traps.md).
    std::mt19937 rng { seed };
    const std::vector<Move> moves = b.legalMoves(p);
    if (moves.empty())
        return std::nullopt;

    const int depth = searchDepth(d);
    int best = INT_MIN + 1;
    std::vector<Move> bestMoves;

    for (Move m : moves) {
        Board next = b;
        next.play(p, m);
        // A window just below the best so far: a worse move fails low cheaply,
        // and one that ties still comes back exact, so the tied set the seed
        // picks from is what a full window gives (GHUB-0346). Clamped, since
        // best starts at the floor.
        const int alpha = std::max(best - 1, INT_MIN + 1);
        const int score = -negamax(next, opponent(p), depth - 1, -(INT_MAX - 1), -alpha);
        if (score > best) {
            best = score;
            bestMoves = { m };
        } else if (score == best) {
            bestMoves.push_back(m);
        }
    }

    // Pick randomly between equally-good moves so repeated games differ.
    return bestMoves[std::size_t(rng() % bestMoves.size())];
}
