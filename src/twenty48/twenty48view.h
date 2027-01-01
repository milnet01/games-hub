#pragma once

#include "gameview.h"
#include "twenty48/twenty48board.h"

#include <QColor>
#include <QElapsedTimer>
#include <QFont>
#include <QHash>
#include <QPointF>

#include <random>
#include <vector>

class QActionGroup;
class QTimer;

// The tile palette and the ink that reads on it. Declared here rather than kept
// in twenty48view.cpp's anonymous namespace so tests/uitest.cpp can assert the
// contrast the player actually gets.
QColor tileColour(int value);
QColor inkFor(int value);

// A mark on each tile as well as its colour, so no value is told by colour
// alone (GHUB-0437): a small die in the corner whose pips count the power of
// two, one to six, and whose face says which run of six it is in — ivory,
// then dark, gold, red and blue. 2 is one pip on ivory, 64 six; 128 starts
// again at one pip on the dark die.
struct TileMark {
    int pips = 0;
    int tier = 0;
};
TileMark tileMark(int value);

// The WCAG 2.2 formulae. Exported alongside, because a test that re-derives
// them is checking its own arithmetic and stays green over a wrong inkFor().
// scripts/legibility-check.py holds the only other copy, in Python.
double relativeLuminance(const QColor& c);
double contrastRatio(const QColor& a, const QColor& b);

// The sliding-tile number game: push everything one way, equal neighbours
// merge, a new tile appears, keep going until nothing can move.
class Twenty48View : public GameView
{
    Q_OBJECT

public:
    explicit Twenty48View(QWidget* parent = nullptr);

    QList<QAction*> gameActions() override { return m_actions; }
    // How to play, as the hub's Help window shows it (GHUB-0016).
    QString rulesText() const override;
    // No cards on this board. Said out loud because the base now answers
    // -1 for "nobody answered", so a game that simply forgot is no longer
    // indistinguishable from one with nothing to measure.
    double smallestCardWidth() const override { return 0.0; }
    void activate() override;
    // Settles any slide or burst, so a game left mid-move draws nothing.
    void deactivate() override;
    QByteArray saveState() const override;
    // A slide, a pop or a burst still playing (GHUB-0437).
    bool hasPendingAnimation() const override;
    // One turn is one push, tried down, left, right and up in that order,
    // which keeps the big tiles in a corner as a careful player does.
    bool advanceForShot(int turns) override;

    // How many squares a side the board has: 3 to 6, 4 by default, kept
    // across a restart (GHUB-0437). Each size keeps its own best score; 4
    // keeps the key 2048 always had.
    int gridSize() const { return m_board.size(); }
    static QString bestKeyFor(int size);
    // For the UI test: sparks in the air.
    int sparksShown() const { return int(m_sparks.size()); }
    bool restoreState(const QByteArray& blob) override;

    // The board's shape belongs to the rules. Kept under the names the view
    // and its tests already used.
    static constexpr int kSize = Twenty48Board::kSize;
    static constexpr int kCells = Twenty48Board::kCells;
    static constexpr int kTarget = Twenty48Board::kTarget;

protected:
    void paintEvent(QPaintEvent* event) override;
    void keyPressEvent(QKeyEvent* event) override;
    QSize sizeHint() const override { return { 520, 560 }; }
    QSize minimumSizeHint() const override { return { 300, 340 }; }
    // The face a tile's number is drawn in. Solved against the font in use
    // rather than scaled by a tuned ratio while the legibility switch is on —
    // how tall a platform draws a digit is a property of the platform.
    // Protected so a test can measure it.
    QFont tileFont(int value, double cell) const;

private:
    friend void reviewChecks();
    using Direction = Twenty48Board::Direction;

    void buildActions();
    void newGame();
    void setGridSize(int size);
    QString bestKey() const { return bestKeyFor(m_board.size()); }
    // Starts the slide, pop and bursts for the push just made.
    void startAnimation(int highestBefore);
    void stopAnimation();
    void tickFrame();
    void paintTile(QPainter& p, const QRectF& box, int value, double scale) const;
    void paintMark(QPainter& p, const QRectF& box, int value) const;
    // tileFont(), remembered per value at one cell size: the glide repaints
    // every frame, and the font is solved against its metrics.
    QFont cachedTileFont(int value, double cell) const;
    void undo();
    // Slides, and on a push that actually moved something lays a new tile and
    // asks whether the board is now stuck.
    void push(Direction direction);
    void checkEnd();
    void refresh(const QString& message = {});
    int at(int row, int col) const { return m_board.at(row, col); }

    QList<QAction*> m_actions;
    QAction* m_undoAction = nullptr;
    QActionGroup* m_sizeGroup = nullptr;
    QTimer* m_frameTimer = nullptr;

    // The push being shown: every tile slides from its old square to its new
    // one, then joined tiles pop and the new tile grows in. Measured from
    // m_since; the rules have already moved.
    bool m_animating = false;
    QElapsedTimer m_since;
    QElapsedTimer m_sinceFrame;
    std::vector<Twenty48Board::TileMove> m_moves;
    int m_spawned = -1;
    // Sparks from a milestone tile, in board squares and seconds.
    struct Spark {
        QPointF at;
        QPointF velocity;
        QColor colour;
        double age = 0.0;
        double life = 0.8;
    };
    std::vector<Spark> m_sparks;
    // A milestone's ring, where it was made, sized by its value.
    struct Ring {
        QPointF at;
        double size = 1.0;
        double age = 0.0;
    };
    std::vector<Ring> m_rings;
    // The words over the board when a tile reaches 2048 or beyond.
    QString m_banner;
    double m_bannerAge = 0.0;
    std::mt19937 m_sparkRng { dealSeed() };

    mutable QHash<int, QFont> m_fonts;
    mutable double m_fontsCell = 0.0;
    mutable bool m_fontsLegible = false;

    // The rules. The view owns only presentation and its own flags: whether
    // the "no moves left" box has been shown, the resumed and best-saved flags
    // below, and the undo ACTION's enabled state.
    Twenty48Board m_board;
    bool m_finished = false;
    // Set by restoreState(), cleared by newGame(). Twenty48Board::restore()
    // clears the undo history, and the score only moves on a merge -- so a
    // resumed early game answers "nothing has happened here" to both halves of
    // saveState()'s test and saves an empty blob, which the hub reads as
    // "delete the stored game". Other games carry the same flag for the same
    // reason.
    bool m_resumed = false;
    // The best is saved as the score passes it (GHUB-0231, owner's call
    // 2026-11-04), so by the time the board sticks there is nothing left to
    // record. This remembers that this game set it, for the stuck box's
    // wording. Cleared by newGame().
    bool m_setBest = false;
};
