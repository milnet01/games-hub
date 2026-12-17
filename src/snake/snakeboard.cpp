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
    m_bonusLeft = 0;
    m_applesSinceBonus = 0;
    m_blocks.clear();
    if (m_mode == Mode::Blocks)
        placeBlocks();
    placeFood();
}

bool SnakeBoard::blocked(QPoint p) const
{
    return std::find(m_blocks.begin(), m_blocks.end(), p) != m_blocks.end();
}

QPoint SnakeBoard::ahead(QPoint from, QPoint direction) const
{
    const QPoint next = from + direction;
    if (m_mode != Mode::Wrap)
        return next;
    return { (next.x() + kWidth) % kWidth, (next.y() + kHeight) % kHeight };
}

std::vector<QPoint> SnakeBoard::freeSquares() const
{
    std::vector<QPoint> free;
    free.reserve(std::size_t(kWidth) * kHeight);
    for (int x = 0; x < kWidth; ++x) {
        for (int y = 0; y < kHeight; ++y) {
            const QPoint p(x, y);
            if (!occupies(p) && !blocked(p) && !(hasBonus() && p == m_bonus))
                free.push_back(p);
        }
    }
    return free;
}

void SnakeBoard::placeBonus()
{
    std::vector<QPoint> free = freeSquares();
    std::erase(free, m_food);
    if (free.empty())
        return;
    std::uniform_int_distribution<std::size_t> pick(0, free.size() - 1);
    m_bonus = free[pick(m_rng)];
    m_bonusLeft = kBonusSteps;
}

void SnakeBoard::placeBlocks()
{
    // Short straight pieces at random, laid again until the layout is fair.
    // Two hundred tries is far more than a fair one takes; should every try
    // fail, the game is played on an open board rather than an unfair one.
    std::uniform_int_distribution<int> length(2, 4);
    std::uniform_int_distribution<int> across(0, 1);
    std::uniform_int_distribution<int> columns(0, kWidth - 1);
    std::uniform_int_distribution<int> rows(0, kHeight - 1);
    const QPoint start = m_snake.front();
    const auto inStartLane = [&](QPoint p) {
        return std::abs(p.y() - start.y()) <= 1 && p.x() >= start.x() - kStartLength;
    };
    for (int attempt = 0; attempt < 200; ++attempt) {
        m_blocks.clear();
        for (int piece = 0; piece < kBlockPieces; ++piece) {
            const QPoint step = across(m_rng) ? QPoint(1, 0) : QPoint(0, 1);
            QPoint p(columns(m_rng), rows(m_rng));
            for (int n = length(m_rng); n > 0; --n, p += step) {
                if (inBounds(p) && !inStartLane(p) && !occupies(p) && !blocked(p))
                    m_blocks.push_back(p);
            }
        }
        if (blocksAreFair())
            return;
    }
    m_blocks.clear();
}

bool SnakeBoard::blocksAreFair() const
{
    // Every open square has two open ways out, so none is a dead end that
    // traps whatever goes in, and every one is reached from the head, so no
    // food can land where the snake cannot go.
    const auto open = [this](QPoint p) { return inBounds(p) && !blocked(p); };
    const QPoint ways[] = { QPoint(1, 0), QPoint(-1, 0), QPoint(0, 1), QPoint(0, -1) };
    int openSquares = 0;
    for (int x = 0; x < kWidth; ++x) {
        for (int y = 0; y < kHeight; ++y) {
            if (!open(QPoint(x, y)))
                continue;
            ++openSquares;
            int exits = 0;
            for (const QPoint d : ways)
                exits += open(QPoint(x, y) + d) ? 1 : 0;
            if (exits < 2)
                return false;
        }
    }
    std::vector<bool> seen(std::size_t(kWidth) * kHeight, false);
    const auto index = [](QPoint p) { return std::size_t(p.y()) * kWidth + std::size_t(p.x()); };
    std::vector<QPoint> todo { m_snake.front() };
    seen[index(m_snake.front())] = true;
    int reached = 1;
    while (!todo.empty()) {
        const QPoint p = todo.back();
        todo.pop_back();
        for (const QPoint d : ways) {
            const QPoint n = p + d;
            if (!open(n) || seen[index(n)])
                continue;
            seen[index(n)] = true;
            ++reached;
            todo.push_back(n);
        }
    }
    return reached == openSquares;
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
    const QPoint next = ahead(m_snake.front(), m_direction);
    const bool eatingStar = hasBonus() && next == m_bonus;
    const bool eating = next == m_food;
    if (kills(next)) {
        m_dead = true;
        return Step::Died;
    }

    m_snake.push_front(next);
    // The star's time runs down with every step that does not eat it.
    if (hasBonus() && !eatingStar)
        --m_bonusLeft;
    if (!eating && !eatingStar) {
        m_snake.pop_back();
        return Step::Moved;
    }

    m_score += eatingStar ? kBonusScore : kFoodScore;
    if (eatingStar)
        m_bonusLeft = 0;
    // The last free square is eaten: nothing is left to eat, so the game ends
    // as a win rather than running on until the head meets its own body.
    if (boardFull()) {
        m_won = true;
        return Step::Won;
    }
    if (eatingStar)
        return Step::AteBonus;
    placeFood();
    // Apples eaten while a star shows do not count towards the next one.
    if (m_mode == Mode::Bonus && !hasBonus() && ++m_applesSinceBonus >= kApplesPerBonus) {
        m_applesSinceBonus = 0;
        placeBonus();
    }
    return Step::Ate;
}

bool SnakeBoard::kills(QPoint next) const
{
    if (!inBounds(next) || blocked(next))
        return true;
    const bool grows = next == m_food || (hasBonus() && next == m_bonus);
    const auto tailEnd = grows ? m_snake.end() : std::prev(m_snake.end());
    return std::find(m_snake.begin(), tailEnd, next) != tailEnd;
}

QPoint SnakeBoard::pilot() const
{
    // Of the three ways that are not straight back, the one that survives and
    // ends nearest the star or the food. A deadly way costs more than any
    // distance. Through the edge counts as near in Wrap.
    constexpr int kDeadly = 1000;
    const QPoint target = hasBonus() ? m_bonus : m_food;
    const auto apart = [this](int a, int b, int span) {
        const int d = std::abs(a - b);
        return m_mode == Mode::Wrap ? std::min(d, span - d) : d;
    };
    const QPoint heading = pending();
    QPoint best = heading;
    int bestCost = std::numeric_limits<int>::max();
    for (const QPoint d : { QPoint(1, 0), QPoint(0, 1), QPoint(-1, 0), QPoint(0, -1) }) {
        if (d + heading == QPoint(0, 0) && m_snake.size() > 1)
            continue;
        const QPoint next = ahead(head(), d);
        const int cost = (kills(next) ? kDeadly : 0) + apart(target.x(), next.x(), kWidth)
            + apart(target.y(), next.y(), kHeight);
        if (cost < bestCost) {
            bestCost = cost;
            best = d;
        }
    }
    return best;
}

void SnakeBoard::placeFood()
{
    const std::vector<QPoint> free = freeSquares();
    if (free.empty()) {
        // Only the star is left uneaten: it becomes the last piece of food.
        if (hasBonus()) {
            m_food = m_bonus;
            m_bonusLeft = 0;
        }
        // Otherwise the board is full. step() ends the game as a win before
        // calling this, so this guard only keeps pick() off an empty range.
        return;
    }
    std::uniform_int_distribution<std::size_t> pick(0, free.size() - 1);
    m_food = free[pick(m_rng)];
}
