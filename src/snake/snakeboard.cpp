#include "snakeboard.h"

#include <algorithm>
#include <cstdlib>
#include <limits>
#include <vector>

void SnakeBoard::newGame()
{
    m_snake.clear();
    const int midRow = kHeight / 2;
    // push_BACK: the head is the rightmost segment and the body trails behind
    // it. push_front would put the head at the left end of a snake heading
    // right, and its first step would drive into its own neck (GHUB-0066).
    for (int i = 0; i < kStartLength; ++i)
        m_snake.push_back(QPoint(kWidth / 2 - i, midRow));

    m_direction = { 1, 0 };
    m_turns.clear();
    m_score = 0;
    m_dead = false;
    m_won = false;
    placeFood();
}

bool SnakeBoard::occupies(QPoint p) const
{
    return std::find(m_snake.begin(), m_snake.end(), p) != m_snake.end();
}

bool SnakeBoard::turn(QPoint direction)
{
    // Exactly one square, along one axis. Anything else is not a direction this
    // game has, and letting one through would move the head two squares at once
    // — straight over a body segment without the collision test seeing it.
    const int steps = std::abs(direction.x()) + std::abs(direction.y());
    if (steps != 1)
        return false;
    if (m_turns.size() >= kMaxTurns)
        return false;
    // Reversing straight into your own neck is never what the player meant.
    // Harmless at length one, where there is no neck to hit. Measured against
    // the last turn already queued, because that is the direction this one
    // actually follows.
    const QPoint previous = m_turns.empty() ? m_direction : m_turns.back();
    if (direction + previous == QPoint(0, 0) && m_snake.size() > 1)
        return false;
    // A repeat of where we are already going changes nothing, so it does not
    // take a slot the next real turn needs -- but it IS a turn the player made,
    // and the view reads this return value to know the game has started.
    if (direction == previous)
        return true;
    m_turns.push_back(direction);
    return true;
}

SnakeBoard::Step SnakeBoard::step()
{
    if (m_dead)
        return Step::Died;
    if (m_won)
        return Step::Won;

    if (!m_turns.empty()) {
        m_direction = m_turns.front();
        m_turns.pop_front();
    }
    const QPoint next = m_snake.front() + m_direction;
    const bool eating = next == m_food;
    if (kills(next)) {
        m_dead = true;
        return Step::Died;
    }

    m_snake.push_front(next);
    if (!eating) {
        m_snake.pop_back();
        return Step::Moved;
    }

    m_score += kFoodScore;
    // The last free square is eaten: nothing is left to eat, so the game ends
    // as a win rather than running on until the head meets its own body.
    if (boardFull()) {
        m_won = true;
        return Step::Won;
    }
    placeFood();
    return Step::Ate;
}

bool SnakeBoard::kills(QPoint next) const
{
    if (!inBounds(next))
        return true;
    const auto tailEnd = next == m_food ? m_snake.end() : std::prev(m_snake.end());
    return std::find(m_snake.begin(), tailEnd, next) != tailEnd;
}

QPoint SnakeBoard::pilot() const
{
    // Of the three ways that are not straight back, the one that survives and
    // ends nearest the food. A deadly way costs more than any distance.
    constexpr int kDeadly = 1000;
    const QPoint heading = pending();
    QPoint best = heading;
    int bestCost = std::numeric_limits<int>::max();
    for (const QPoint d : { QPoint(1, 0), QPoint(0, 1), QPoint(-1, 0), QPoint(0, -1) }) {
        if (d + heading == QPoint(0, 0) && m_snake.size() > 1)
            continue;
        const QPoint next = head() + d;
        const int cost = (kills(next) ? kDeadly : 0) + std::abs(m_food.x() - next.x())
            + std::abs(m_food.y() - next.y());
        if (cost < bestCost) {
            bestCost = cost;
            best = d;
        }
    }
    return best;
}

void SnakeBoard::placeFood()
{
    std::vector<QPoint> free;
    free.reserve(std::size_t(kWidth) * kHeight);
    for (int x = 0; x < kWidth; ++x) {
        for (int y = 0; y < kHeight; ++y) {
            if (!occupies(QPoint(x, y)))
                free.emplace_back(x, y);
        }
    }

    // Board full: there is nowhere to put it. step() ends the game as a win
    // before calling this, so this guard only keeps pick() off an empty range.
    if (free.empty())
        return;
    std::uniform_int_distribution<std::size_t> pick(0, free.size() - 1);
    m_food = free[pick(m_rng)];
}
