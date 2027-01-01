#pragma once

// What the arcade views (Ruin Runner, Ruin Runner Lanes, Canopy Chase and Hold the Line)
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

#include "runner/rungoals.h"
#include "runner/runperks.h"

#include <array>
#include <cstdint>
#include <functional>
#include <random>
#include <vector>

class QPainter;
class QPainterPath;

namespace RunnerChrome {

// How long a knock holds the picture at full strength (GHUB-0422): a few
// frames, through effects::motion. The course waits with it, so the hold
// costs the player no time.
inline constexpr double kHitStopSeconds = 0.07;

// The runners' palette, shared by their views and their art.
inline constexpr QColor kOutline { 0x14, 0x0c, 0x06 };
inline constexpr QColor kGold { 0xff, 0xd0, 0x3a };
inline constexpr QColor kPath { 0xc9, 0xa8, 0x6a };
inline constexpr QColor kRoot { 0xe0, 0x74, 0x2c };
inline constexpr QColor kStone { 0xa6, 0xb4, 0xbe };
inline constexpr QColor kWall { 0x8e, 0x7c, 0xa6 };
inline constexpr QColor kPanelEdge { 0xff, 0xc8, 0x5a };
inline constexpr QColor kInk { 0xfb, 0xf4, 0xe6 };
inline constexpr QColor kGuardianEye { 0x25, 0xff, 0x63 };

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
// The ledge prize, with a bright rim over a dark outline.
void paintHeart(QPainter& p, QPointF centre, double size);

// ---- the saved score table ----

constexpr int kTableSize = 5;

// The table saved under `key`, best first, at most kTableSize long.
QList<int> highScores(const QString& key);
// Enters a finished run's score in the table under `key`. Returns where it
// landed, or -1 if it missed the table or the write failed. `store` false (a --shot run)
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

// Space for a runner message below the score strip.
QRectF bannerRect(const QRectF& canvas, double top, double scale, const QFont& font, const QString& text);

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

// ---- pick-ups (GHUB-0419) ----

// Every pick-up wears a magenta rim, a colour no scenery, obstacle or coin
// uses, round a pale face. Its emblem is a shape of its own (a crest, a
// horseshoe magnet, a cross and a 2), so none is told apart by colour alone.
inline constexpr QColor kPickupRim { 0xff, 0x3c, 0xd2 };
inline constexpr QColor kShieldBlue { 0x2e, 0x6b, 0xff };

// A pick-up `radius` across its rim, centred on `centre`, with a dark outline
// `outline` wide. Draws no text, so a scene band may call it.
void paintPickup(QPainter& p, QPointF centre, double radius, RunPerks::Power power, double outline);

// The shield round a runner while one is on: a pale blue bubble `rx` by `ry`.
// `strength` (0 to 1) fades it, for the warning that it is ending.
void paintShieldBubble(QPainter& p, QPointF centre, double rx, double ry, double strength, double outline);

// How far through its warning pulse a power with `left` seconds is: 0 until
// its last RunPerks::kWarnSeconds, then a smooth rise and fall twice a second,
// never a hard blink. The Effects setting softens it but never puts it out.
double powerWarning(double left, double time);

// The coin's chime for a `multiplier`: a whole tone higher for each step it
// has risen, so a long row of coins is heard climbing (GHUB-0420).
QString coinSound(int multiplier);

// The banner when a power starts, and when it runs out.
QString powerStarted(RunPerks::Power power);
QString powerEnded(RunPerks::Power power);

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
    int guardianStep = 0; // zero hides the warning
    QString score;
    QString best;
    QString under; // empty: no second line, and the score's plaque stays one line tall
    QFont big;
    QFont small;
    // Seconds each pick-up's power has left, by RunPerks::Power; 0 when off.
    // Each one on shows under the hearts as its token, a ring that empties
    // as it runs down, and the whole seconds left.
    std::array<double, RunPerks::kPowers> powers {};
    // The run's clock, for the pulse of a power about to end.
    double time = 0.0;
    // The score multiplier (GHUB-0420) and its base beside the score,
    // with the coins in the current row as a bar of
    // RunPerks::kChainCoins steps under it.
    int multiplier = 1;
    int base = 0; // zero for games without a multiplier
    int chain = 0;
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

// ---- gems (GHUB-0425) ----

// Every gem is a deep teal, a colour no scenery, obstacle, coin or pick-up
// uses, with a dark outline. The three of a set differ by shape: round, a
// diamond and a triangle, so none is told apart by colour alone.
inline constexpr QColor kGem { 0x1e, 0xe6, 0xc8 };
inline constexpr int kGemShapes = 3;

// A gem of `shape` (0 to kGemShapes - 1), about `radius` across, with a
// dark outline `outline` wide and a glint of `glint` (0 to 1). Draws no
// text, so a scene band may call it.
void paintGem(QPainter& p, QPointF centre, double radius, int shape, double outline, double glint = 0.0);
// A gem not yet found: its shape in outline over a dark fill.
void paintGemSlot(QPainter& p, QPointF centre, double radius, int shape, double outline);

// The set of the season the runner is in, under the best score on the
// right of `strip`: a slot a shape, filled where `found` has its bit.
void paintGemSet(QPainter& p, const QRectF& strip, double s, unsigned found);

// The banner when a gem is found in `season` (a Biomes name), now
// `have` of kGemShapes there; `fresh` false when it was found before.
QString gemFound(const QString& season, int have, bool fresh);

// ---- goals and the run's summary (GHUB-0421) ----

// What a goal asks, in words: "Collect 30 coins".
QString goalText(const RunGoals::Goal& goal);
// How far a goal has come: "18 of 30", or "Met!" once met.
QString goalProgress(const RunGoals::Goal& goal);

// A goal's mark, `radius` across: a gold disc with a dark tick once met, an
// empty pale ring before, so the two differ in shape as well as colour.
void paintGoalMark(QPainter& p, QPointF centre, double radius, bool met, double outline);

// One goal in `row`: its mark at the left, then its words in `font`.
void paintGoalLine(QPainter& p, const QRectF& row, const RunGoals::Goal& goal, const QFont& font, double s);

// The end of a run, in a panel: the score and how near it came to the best,
// the table of best scores beside the run's goals and how far each came,
// and how to run again.
struct RunSummary {
    QRectF panel; // widget pixels
    double s = 1.0;
    bool legible = false;
    int score = 0;
    // Where it landed in `table`, or -1.
    int rank = -1;
    // The best score before this run: 0 when there was none.
    int bestBefore = 0;
    bool relaxed = false;
    bool caught = false; // otherwise the runner ran out of hearts
    QList<int> table;
    std::array<RunGoals::Goal, RunGoals::kGoals> goals {};
    // The view's font, `units` tall in its own units.
    std::function<QFont(double units, bool bold)> font;
};
// How tall the summary is, in the view's units, before the legible size.
inline constexpr double kRunSummaryUnits = 250.0;
// How wide it is at most, in the view's units: two columns.
inline constexpr double kRunSummaryWidthUnits = 580.0;
void paintRunSummary(QPainter& p, const RunSummary& summary);
// The line under the score: a new best, or how far short of the best.
QString scoreVersusBest(int score, int rank, int bestBefore);
// The start card's heading over the goals, with how many have been met
// over all runs once there are some.
QString goalsHeading(int metBefore);

} // namespace RunnerChrome
