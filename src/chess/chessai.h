#pragma once

#include "chessboard.h"

// The opponent. Negamax with alpha-beta over copied boards, the same shape as
// Reversi and Draughts use — a chess board is small and free of heap state, so
// copying one per node stays cheaper than writing an unmake.
namespace chess {

// The values are stored (in the save blob and in the chess-level-N object
// names): add a level at the end only, never reorder.
enum class Level { Easy, Medium, Hard };

// Material plus piece-square tables, in centipawns and always from White's
// point of view.
int evaluate(const Board& board);

// Fixed-depth search for the side to move. Deterministic, so the self-test can
// assert on what it finds. `score` is from the searching side's point of view.
bool searchBestMove(const Board& board, int depth, Move& out, int* score = nullptr);

// Picks the move actually played in the game. Deepens until it runs out of its
// node budget, then chooses among the moves the level treats as good enough.
// Easy and Medium go wrong as a person does (GHUB-0445): on some turns they
// look less far ahead, or do not notice a piece attacking from a distance, and
// Easy is quick to take. They then play the best move they can see. Hard has
// none of that. `seed` settles the slips and breaks ties; the view draws it from dealSeed() as the search starts.
bool chooseMove(const Board& board, Level level, Move& out, unsigned seed);

} // namespace chess
