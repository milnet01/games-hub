#pragma once

// What the arcade views (Ruin Runner, Ruin Runner Lanes and Hold the Line)
// draw and keep in common: the stored score table, hearts, particles, score
// popups, the panel and the game-over rows. Each game passes in what differs
// (its settings key, its colours, its sizes), so a fix lands in all of them
// (GHUB-0254). Only what the games draw identically is here; the rest stays
// with the game.

#include <QColor>
#include <QList>
#include <QPointF>
#include <QString>

#include <cstdint>
#include <random>
#include <vector>

class QFont;
class QPainter;
class QPainterPath;
class QRectF;

namespace RunnerChrome {

// The runners' palette, shared by their views and their art.
inline constexpr QColor kOutline { 0x14, 0x0c, 0x06 };
inline constexpr QColor kGold { 0xff, 0xd0, 0x3a };
inline constexpr QColor kPath { 0xc9, 0xa8, 0x6a };
inline constexpr QColor kRoot { 0xe0, 0x74, 0x2c };
inline constexpr QColor kStone { 0xa6, 0xb4, 0xbe };
inline constexpr QColor kWall { 0x8e, 0x7c, 0xa6 };
inline constexpr QColor kPanelEdge { 0xff, 0xc8, 0x5a };
inline constexpr QColor kInk { 0xfb, 0xf4, 0xe6 };

// The last step of every hash in the runners' art: spreads the bits of `h`.
// Callers differ only in how they build `h` from their inputs and in the
// offset they add, and those offsets stay as they were so the art does not
// change.
inline std::uint32_t mix32(std::uint32_t h)
{
    h ^= h >> 15U;
    h *= 0x2c1b3c6dU;
    h ^= h >> 12U;
    h *= 0x297a2d39U;
    h ^= h >> 15U;
    return h;
}

// A fixed number in 0..1 from `h` once mixed.
inline double fraction(std::uint32_t h)
{
    return double(mix32(h)) / 4294967296.0;
}

// The next random fraction, 0 up to but not including 1.
inline double randomFraction(std::mt19937& rng)
{
    return double(rng()) / (double(std::mt19937::max()) + 1.0);
}

// A line drawn twice: dark and wide, then its colour on top, so every limb
// and root carries an outline whatever it crosses.
void outlinedLine(QPainter& p, QPointF a, QPointF b, double width, const QColor& colour, double outline);

QPainterPath heartPath(QPointF centre, double size);

// ---- the saved score table ----

constexpr int kTableSize = 5;

// The table saved under `key`, best first, at most kTableSize long.
QList<int> highScores(const QString& key);
// Enters a finished run's score in the table under `key`. Returns where it
// landed, or -1 when it did not make the table. `store` false (a --shot run)
// fills `table` and the rank but writes nothing.
int recordScore(const QString& key, int score, bool store, QList<int>* table);

// ---- effects ----

// Presentation only: none of this changes what happens in a run.
struct Particle {
    QPointF at;       // view units
    QPointF velocity; // units a second
    double life = 0.0;
    double maxLife = 1.0;
    double size = 2.0;
    QColor colour;
};
struct Popup {
    QPointF at;
    QString text;
    double age = 0.0;
    QColor colour;
};

// A burst of dust from `at`, kicked up and sideways, as the runners make it.
// `sizeBase` and `sizeSpread` are the smallest and the extra radius of a speck.
void burstDust(std::vector<Particle>& out, std::mt19937& rng, QPointF at, const QColor& colour, int count,
               double speed, double lift, double sizeBase, double sizeSpread);

// Each particle as a dot that fades and shrinks with its life.
void paintParticles(QPainter& p, const std::vector<Particle>& particles);

// The runners' score popups (the three games' own fonts are set here).
void paintPopups(QPainter& p, const std::vector<Popup>& popups, QFont base);

// ---- panels ----

// The runners' panel: a dark fill and a gold edge, with a second thin rim
// inside when `rim`.
void paintPanel(QPainter& p, const QRectF& r, bool rim);

// The game-over table rows from `y`: each score as "n." and the number, the
// player's own (index `rank`) in bold and `gold`. Returns the y under the
// last row.
double paintScoreRows(QPainter& p, const QRectF& panel, double y, double rowH, double s,
                      const QList<int>& table, int rank, const QColor& ink, const QColor& gold,
                      const QFont& plain, const QFont& bold);

} // namespace RunnerChrome
