#pragma once

// What the arcade views (Ruin Runner, Ruin Runner Lanes and Hold the Line)
// draw and keep in common: the stored score table, hearts, particles, score
// popups, shadowed text, the panel, the runners' score strip and the game-over
// rows. Each game passes in what differs (its settings key, its colours, its
// sizes), so a fix lands in all of them (GHUB-0254, GHUB-0416). What still
// differs in look or behaviour stays with the game.

#include <QColor>
#include <QFont>
#include <QList>
#include <QPointF>
#include <QRectF>
#include <QString>

#include <cstdint>
#include <random>
#include <vector>

class QPainter;
class QPainterPath;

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

// ---- text ----

// `text` in `colour` over a dark copy of it set 1.5 pixels down and right,
// so it reads over any scenery. `flags` are Qt alignment and wrap flags.
void shadowedText(QPainter& p, const QRectF& r, int flags, const QString& text, const QColor& colour,
                  int shadowAlpha = 200);

// ---- panels ----

// How a message box (start card, pause, game over) is drawn.
struct PanelStyle {
    QColor top;    // the fill's gradient, top to bottom
    QColor bottom;
    QColor edge;
    double edgeWidth = 2.5;
    bool rim = false;  // a second thin rim inside the edge
    bool glow = false; // a soft glow outside the edge
};

// Both runners' box: dark brown, a gold edge and a thin rim inside it.
PanelStyle runnerPanel();

void paintPanel(QPainter& p, const QRectF& r, const PanelStyle& style);

// ---- the runners' score strip ----

// What the strip along the top of a runner shows. Each part sits on a dark
// rounded plaque so it reads over the leaves: the hearts on the left, the
// score in the middle with `under` beneath it, the best on the right.
struct ScoreStrip {
    QRectF strip; // the top line, widget pixels
    double s = 1.0;
    bool legible = false;
    int hearts = 0;
    int maxHearts = 0;
    QString score;
    QString best;
    QString under; // empty: no second line, and the score's plaque stays one line tall
    QFont big;
    QFont small;
};

void paintScoreStrip(QPainter& p, const ScoreStrip& strip);

// The height of the score's plaque: one line, or two with the line under it.
double scorePlaqueHeight(const QRectF& strip, double s, bool withUnder);

// The game-over table rows from `y`: each score as "n." and the number, the
// player's own (index `rank`) in bold and `gold`. Returns the y under the
// last row.
double paintScoreRows(QPainter& p, const QRectF& panel, double y, double rowH, double s,
                      const QList<int>& table, int rank, const QColor& ink, const QColor& gold,
                      const QFont& plain, const QFont& bold);

} // namespace RunnerChrome
