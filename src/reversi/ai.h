#pragma once

#include "board.h"

#include <optional>

// The values are stored (in saves, as the key of the best score and as the
// toolbar index): add a level at the end only, never reorder.
enum class Difficulty { Easy, Medium, Hard };

// Best move for p, or nullopt when p has to pass. `seed` breaks ties; the view
// draws it from dealSeed() as the search starts.
std::optional<Move> chooseMove(const Board& b, Player p, Difficulty d, unsigned seed);
