#pragma once

#include "dealseed.h"

#include <QPoint>

#include <deque>
#include <random>
#include <vector>

// Snake on a walled grid: eat, grow, and do not run into anything.
//
// The rules only. No widget, no timer, no sound — the view owns how fast the
// snake moves and what it looks like, and this owns what is legal. That split
// is what lets gameshub_selftest check the rules with no display attached
// (GHUB-0066); before it existed, Snake was the one game in the collection
// that nothing anywhere tested.
class SnakeBoard
{
public:
    static constexpr int kWidth = 24;
    static constexpr int kHeight = 18;
    // Three segments in the middle, heading right.
    static constexpr int kStartLength = 3;
    static constexpr int kFoodScore = 10;

    // The ways to play (GHUB-0436). Walls is the classic game. Wrap has no
    // walls: the snake leaves one edge and comes in at the opposite one.
    // Blocks lays stone blocks to steer round. Bonus adds a gold star now and
    // then, worth more than an apple, that is gone after a few steps.
    enum class Mode { Walls, Wrap, Blocks, Bonus };
    // How many stone blocks Blocks lays, as short straight pieces.
    static constexpr int kBlockPieces = 9;
    // Bonus: a star follows every few apples, and stays for a few steps.
    static constexpr int kBonusScore = 50;
    static constexpr int kApplesPerBonus = 4;
    static constexpr int kBonusSteps = 40;

    // What one step did. Died and Won are terminal: stepping again does
    // nothing. Won is the apple that fills the last free square (GHUB-0402).
    enum class Step { Moved, Ate, AteBonus, Died, Won };

    SnakeBoard() { newGame(); }

    // A new game in the mode last set.
    void newGame();
    // Takes effect at the next newGame().
    void setMode(Mode mode) { m_mode = mode; }
    Mode mode() const { return m_mode; }

    // A turn is BUFFERED rather than applied at once, so a quick double-tap
    // round a corner is not swallowed by the one-turn-per-step rule. Refuses a
    // reversal — turning straight into your own neck is never what the player
    // meant — and refuses anything that is not one square along an axis.
    // Returns whether the turn was taken.
    bool turn(QPoint direction);

    Step step();

    const std::deque<QPoint>& snake() const { return m_snake; }
    QPoint head() const { return m_snake.front(); }
    QPoint food() const { return m_food; }
    // The stone blocks, in Blocks; none in any other mode.
    const std::vector<QPoint>& blocks() const { return m_blocks; }
    bool blocked(QPoint p) const;
    // The gold star, in Bonus, while one is on the board.
    bool hasBonus() const { return m_bonusLeft > 0; }
    QPoint bonus() const { return m_bonus; }
    // Steps until the star goes; 0 when there is none.
    int bonusStepsLeft() const { return m_bonusLeft; }
    QPoint direction() const { return m_direction; }
    // The turn `step()` will take. Not the same as direction() until it does.
    QPoint pending() const { return m_turns.empty() ? m_direction : m_turns.front(); }
    int score() const { return m_score; }
    bool dead() const { return m_dead; }
    bool won() const { return m_won; }
    // The game has ended, either way.
    bool over() const { return m_dead || m_won; }
    // The snake fills every square not taken by a block, and there is nowhere
    // left to put food: the game is won, and the food is left where it was.
    bool boardFull() const { return int(m_snake.size()) >= kWidth * kHeight - int(m_blocks.size()); }

    // The way a careful player would turn next: towards the star while there
    // is one, else the food, and never into a wall, a block or the body while
    // another way is open. Drives the shots and the tests that need the snake
    // to reach its food.
    QPoint pilot() const;
    // Where moving `direction` from `from` lands: off the grid in Walls and
    // the other walled modes, round to the far edge in Wrap.
    QPoint ahead(QPoint from, QPoint direction) const;

    static bool inBounds(QPoint p)
    {
        return p.x() >= 0 && p.y() >= 0 && p.x() < kWidth && p.y() < kHeight;
    }
    bool occupies(QPoint p) const;

private:
    // Picks from the free squares only, so the food never lands under the
    // snake, a block or the star.
    void placeFood();
    // A star on a free square that is not the food.
    void placeBonus();
    // Blocks' stones: never on the snake's starting lane, and never leaving a
    // square that cannot be reached or that is a dead end.
    void placeBlocks();
    bool blocksAreFair() const;
    // The squares a new piece of food or a star could take.
    std::vector<QPoint> freeSquares() const;
    // Whether moving the head onto `next` ends the game. The tail square is
    // about to be vacated, so it is safe -- unless `next` is the food or the
    // star, when the snake grows and the tail stays put.
    bool kills(QPoint next) const;

    std::deque<QPoint> m_snake;
    QPoint m_direction { 1, 0 };
    // Up to two turns waiting, so a corner taken as a quick double-tap is not
    // swallowed. A single slot could not do it: the second tap overwrote the
    // first, so Right-Up-Right dropped the Up and the snake never turned. Each
    // entry is checked against the one BEFORE it rather than against
    // m_direction, which is what makes Right-Up-Left legal -- checking a queued
    // turn against the applied direction refused it as a reversal.
    static constexpr std::size_t kMaxTurns = 2;
    std::deque<QPoint> m_turns;
    QPoint m_food;
    Mode m_mode = Mode::Walls;
    std::vector<QPoint> m_blocks;
    QPoint m_bonus;
    int m_bonusLeft = 0;
    int m_applesSinceBonus = 0;

    std::mt19937 m_rng { dealSeed() };
    int m_score = 0;
    bool m_dead = false;
    bool m_won = false;
};
