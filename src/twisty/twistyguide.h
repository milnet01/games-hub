#pragma once

#include "twistypuzzle.h"

#include <optional>
#include <vector>

// The beginner's way to solve the 3x3 cube, layer by layer (GHUB-0448): what to
// turn next, and what the turns are for. No widget and no words, like the
// puzzle itself.
//
// It works from the position alone, so it can start anywhere. The first side is
// whichever is at the bottom when it starts, or one the player has already made
// a cross on, and it stays that colour however the cube is turned.
namespace twisty {

class Guide
{
public:
    // The parts of the method, in the order they are done.
    enum class Goal {
        FirstCross,  // an edge of the first side, beside its centre
        FirstCorner, // a corner of the first side
        MiddleEdge,  // an edge of the layer between
        LastCross,   // more of the last side's edges show its colour
        LastFace,    // the whole last side shows its colour
        LastCorners, // the last side's corners are in their places
        LastEdges,   // and its edges, which solves the cube
        Solved,
    };

    // Turns that belong together: only after the last one is the claim true, so
    // a player who stops half-way sees finished parts out of place.
    struct Set {
        Goal goal = Goal::Solved;
        std::vector<Move> moves;
        // The piece it places, by its colours, for the first three goals.
        std::vector<int> piece;
        // LastCross: how many of the last side's edges show its colour after.
        int facing = 0;
        // How many more sets this goal takes when this one is done.
        int setsAfter = 0;
    };

    static bool covers(Shape shape) { return shape == Shape::Cube3; }

    // Works out what to do from where `puzzle` stands. It must be a covered
    // shape.
    void start(const Puzzle& puzzle);
    // The player turned `made`, and `puzzle` is how it stands now. The turn the
    // guide asked for moves it on. A different one half-way through a set is
    // to be turned back; anywhere else the guide starts again from there.
    void follow(const Puzzle& puzzle, Move made);

    const Set& set() const { return m_sets[m_set]; }
    // How many turns of the set are done.
    int done() const { return m_done; }
    // Nothing once the cube is solved.
    std::optional<Move> next() const;
    // The next turn takes a wrong one back.
    bool goingBack() const { return !m_back.empty(); }

    int firstColour() const { return m_first; }
    int lastColour() const { return m_first ^ 1; } // faces are numbered in opposite pairs

    // Which side `move` turns, by the colour of its centre, or -1 for a slice
    // between two sides.
    static int sideTurned(const Puzzle& puzzle, Move move);
    // Where the stickers of the piece with these colours are now.
    static std::vector<int> stickersOf(const Puzzle& puzzle, const std::vector<int>& piece);

private:
    void plan(const Puzzle& puzzle);

    int m_first = 1;
    std::vector<Set> m_sets { Set {} };
    std::size_t m_set = 0;
    int m_done = 0;
    std::vector<Move> m_back; // turns that take wrong ones back, the next one last
};

} // namespace twisty
