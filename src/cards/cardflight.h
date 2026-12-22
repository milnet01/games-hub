#pragma once

#include "cards/card.h"

#include <QPointF>
#include <QTimer>

#include <limits>
#include <vector>

// One card travelling from where it was to where it now is.
//
// Motion is information: it answers *what just changed and where did it go*,
// which a redraw of the finished position cannot, because by the time you look
// the change is over. That is GHUB-0065, and it matters most for a card that
// leaves on its own -- a double-click sending one home, a completed Spider run
// harvesting itself -- where the player never touched the destination and has
// nothing to look at.
//
// Presentation only. A rules core has no business knowing that a card takes
// time to arrive, so this sits in GAME_VIEW_SOURCES even though it needs
// nothing from QtWidgets -- the same reasoning legibility.cpp carries.
//
// Shared rather than written a fourth time, because Canasta already paid for
// the traps; docs/design.md records them. Two are handled here. suppressAt()
// consumes ONE flight per answer, so two identical cards arriving together
// suppress two destination copies rather than one twice -- routine rather than
// exotic wherever a game shuffles more than one pack. And a flight carries a
// destination captured when the card left, so anything that moves the layout
// must clear the flights or a card lands where its target used to be; that one
// cannot be fixed here and is the caller's to honour.
namespace cardflight {

struct Flight {
    Card card;
    QPointF from;
    QPointF to;
    double progress = 0.0;   // 0 at `from`, 1 at `to`
    double delay = 0.0;      // seconds still to wait before setting off
    double speed = 3.0;      // progress per second
    int destination = -1;    // whatever key the game identifies a pile by
    // Drawn only once `delay` is down to this. For the second leg of a card
    // whose first leg is still in the air, which would otherwise be on screen
    // twice: a dealt Spider card that finishes a run lands, then leaves with it.
    double appearsWithin = std::numeric_limits<double>::infinity();
};

// How long a card should linger before setting off when several leave at once,
// so a run reads as a sequence rather than a single smear.
inline constexpr double kStagger = 0.055;

// The flight timer's tick, and the seconds each tick advances the flights by.
// Every view that animates cards runs its timer at this rate.
inline constexpr int kFrameMs = 16;
inline constexpr double kFrameSeconds = kFrameMs / 1000.0;

// Moves every flight on by dt seconds and drops the ones that have arrived.
// Returns true while anything is still in the air.
bool advance(std::vector<Flight>& flights, double dt);

// Where a flight is now. Eased at both ends: a card that starts and stops
// abruptly reads as a jump rather than a journey, which is the whole point.
QPointF positionOf(const Flight& flight);

// The same journey in the same time, ending with a settle: the card runs
// `past` beyond its place, in the flight's own units, and comes back to it
// (GHUB-0449). With `past` zero, which is Effects Off, it is positionOf().
QPointF settlingPositionOf(const Flight& flight, double past);
// How far past a card of this height runs, as the Effects setting has it.
double settleReach(double cardHeight);

// True if `card` is still on its way to `destination`, in which case the
// destination must not draw it yet -- otherwise the card is on screen twice and
// the eye sees it arrive before it has.
//
// `consumed` is per-repaint scratch. Size it to the flights and clear it at the
// top of every paintEvent; it is what makes the match one-per-flight.
bool suppressAt(const std::vector<Flight>& flights, std::vector<char>& consumed,
                int destination, const Card& card);

// The flight timer every card view runs, made on first use: each tick moves
// the flights on, stops the timer once nothing is in the air, and repaints
// `owner`. Starts it when there is something to fly. A template so that this
// header still needs nothing from QtWidgets -- `owner` is any widget.
//
// Chess and Draughts keep their own, since they clear more than the flights
// when a move lands and repaint only the stretch of board it crosses.
template <class Widget>
void startFlightTimer(QTimer*& timer, Widget* owner, std::vector<Flight>& flights)
{
    if (timer == nullptr) {
        timer = new QTimer(owner);
        // 16ms is the frame budget the bench in gameshub_uitest measures.
        timer->setInterval(kFrameMs);
        QObject::connect(timer, &QTimer::timeout, owner, [timer, owner, &flights] {
            if (!advance(flights, kFrameSeconds))
                timer->stop();
            owner->update();
        });
    }
    if (!flights.empty())
        timer->start();
}

// Drops every flight and stops the timer: what a view does when the layout is
// about to move or the position is replaced, since a flight carries a
// destination captured when it left. `timer` may be null (never started).
inline void landFlights(std::vector<Flight>& flights, QTimer* timer)
{
    flights.clear();
    if (timer != nullptr)
        timer->stop();
}

} // namespace cardflight
