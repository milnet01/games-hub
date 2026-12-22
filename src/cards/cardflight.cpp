#include "cards/cardflight.h"

#include "effects.h"

#include <algorithm>
#include <cmath>
#include <numbers>

namespace cardflight {

bool advance(std::vector<Flight>& flights, double dt)
{
    for (Flight& f : flights) {
        if (f.delay > 0.0) {
            f.delay -= dt;
            // Spend what is left of dt on the journey rather than losing it, or
            // a staggered run gains a frame of lag per card.
            if (f.delay < 0.0) {
                f.progress += f.speed * -f.delay;
                f.delay = 0.0;
            }
            continue;
        }
        f.progress += f.speed * dt;
    }
    flights.erase(std::remove_if(flights.begin(), flights.end(),
                                 [](const Flight& f) { return f.progress >= 1.0; }),
                  flights.end());
    return !flights.empty();
}

QPointF positionOf(const Flight& flight)
{
    const double t = std::clamp(flight.progress, 0.0, 1.0);
    // Smoothstep. Linear motion is legible but reads as mechanical; easing both
    // ends makes the card look like it was picked up and put down.
    const double eased = t * t * (3.0 - 2.0 * t);
    return flight.from + (flight.to - flight.from) * eased;
}

QPointF settlingPositionOf(const Flight& flight, double past)
{
    const QPointF way = flight.to - flight.from;
    const double length = std::hypot(way.x(), way.y());
    if (past <= 0.0 || length <= 0.0)
        return positionOf(flight);
    // The journey takes the first four fifths, and the settle begins just
    // before it ends, so the card never stops between the two.
    constexpr double kArrives = 0.80;
    constexpr double kSettles = 0.70;
    const double t = std::clamp(flight.progress, 0.0, 1.0);
    const double u = std::min(1.0, t / kArrives);
    double along = length * u * u * (3.0 - 2.0 * u);
    if (t > kSettles) {
        const double wave = std::sin(std::numbers::pi * (t - kSettles) / (1.0 - kSettles));
        along += past * wave * wave;
    }
    return flight.from + way * (along / length);
}

double settleReach(double cardHeight)
{
    return effects::motion(cardHeight * 0.05);
}

bool suppressAt(const std::vector<Flight>& flights, std::vector<char>& consumed,
                int destination, const Card& card)
{
    if (consumed.size() < flights.size())
        consumed.resize(flights.size(), 0);
    for (std::size_t i = 0; i < flights.size(); ++i) {
        if (consumed[i])
            continue;
        if (flights[i].destination != destination || !(flights[i].card == card))
            continue;
        consumed[i] = 1;
        return true;
    }
    return false;
}

} // namespace cardflight
