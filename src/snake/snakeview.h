#pragma once

#include "gameview.h"
#include "snake/snakeboard.h"

#include <QElapsedTimer>
#include <QPixmap>
#include <QPoint>
#include <QPointF>

#include <random>
#include <vector>

class QActionGroup;
class QTimer;

// Snake on a walled grid: eat, grow, and do not run into anything.
class SnakeView : public GameView
{
    Q_OBJECT

public:
    explicit SnakeView(QWidget* parent = nullptr);

    QList<QAction*> gameActions() override { return m_actions; }
    // How to play, as the hub's Help window shows it (GHUB-0016).
    QString rulesText() const override;
    // No cards on this board. Said out loud because the base now answers
    // -1 for "nobody answered", so a game that simply forgot is no longer
    // indistinguishable from one with nothing to measure.
    double smallestCardWidth() const override { return 0.0; }
    void activate() override;
    // A pause, not a stop: activate() picks the game back up. Without it the
    // snake keeps moving on a board nobody is watching and runs into a wall
    // while you are in another game.
    void deactivate() override;
    // One turn is one step, steered by the board's pilot.
    bool advanceForShot(int turns) override;

    // How fast a new game sets off (GHUB-0435). Every apple still speeds it
    // up from there, to the same top speed.
    enum class StartSpeed { Slow, Medium, Fast };
    StartSpeed startSpeed() const { return m_startSpeed; }
    // The step time each choice starts at, in milliseconds.
    static int startIntervalMs(StartSpeed speed);

    // The way to play, kept across a restart (GHUB-0436); each keeps its own
    // best score, under its own key. Walls keeps the key Snake always had.
    SnakeBoard::Mode mode() const { return m_board.mode(); }
    static QString bestKeyFor(SnakeBoard::Mode mode);

    // Whether a turn is waiting for the next step. For the UI test, which
    // checks that a key pressed while paused is not saved up (GHUB-0230).
    bool hasQueuedTurn() const { return m_board.pending() != m_board.direction(); }

    // For the UI test: one step on demand, the rules underneath, the clock's
    // current step time, and how many sparks are in the air.
    void stepForTest() { step(); }
    SnakeBoard& boardForTest() { return m_board; }
    int stepIntervalMs() const { return m_speedMs; }
    int sparksShown() const { return int(m_sparks.size()); }
    // Where segment `index` is drawn, in cells, `progress` of the way
    // through the current step: 0 where it was, 1 where it now is.
    QPointF segmentShownAt(int index, double progress) const;

    // The grid's size belongs to the rules, not to the drawing. Kept here as
    // the names the view already used so the painter reads the same.
    static constexpr int kGridWidth = SnakeBoard::kWidth;
    static constexpr int kGridHeight = SnakeBoard::kHeight;

protected:
    void paintEvent(QPaintEvent* event) override;
    void keyPressEvent(QKeyEvent* event) override;
    QSize sizeHint() const override { return { 720, 560 }; }
    QSize minimumSizeHint() const override { return { 360, 300 }; }

private:
    void buildActions();
    void newGame();
    void step();
    void gameOver();
    void refresh();
    void setStartSpeed(StartSpeed speed);
    void setMode(SnakeBoard::Mode mode);
    QString bestKey() const { return bestKeyFor(m_board.mode()); }

    // The step clock and the frame clock run and stop together.
    void startClocks();
    void stopClocks();
    // Moves the sparks and the meal's ring on, and repaints the glide.
    void tickFrame();
    // How far through the current step the drawing is, 0 to 1.
    double glideProgress() const;
    // Sparks, a ring and the points rising, from the square eaten.
    void mealBurst(QPoint cell, int points, bool star);

    QRect boardRect() const;
    double cellSize() const;
    void paintBackground(QPainter& p, const QRect& board, double cell);
    void paintFood(QPainter& p, const QRect& board, double cell) const;
    void paintBlocks(QPainter& p, const QRect& board, double cell) const;
    void paintStar(QPainter& p, const QRect& board, double cell) const;
    void paintOpenEdges(QPainter& p, const QRect& board, double cell) const;
    void paintSnake(QPainter& p, const QRect& board, double cell) const;
    void paintMealEffects(QPainter& p, const QRect& board, double cell) const;

    QList<QAction*> m_actions;
    QTimer* m_timer = nullptr;
    QTimer* m_frameTimer = nullptr;
    QAction* m_pause = nullptr;
    QActionGroup* m_speedGroup = nullptr;
    QActionGroup* m_modeGroup = nullptr;

    // The rules. Everything below is the clock and the presentation: how fast
    // the snake moves, whether it has been set going, and whether the hub has
    // paused it.
    SnakeBoard m_board;
    StartSpeed m_startSpeed = StartSpeed::Medium;
    int m_speedMs = 130;
    bool m_running = false;
    bool m_started = false;

    // The glide: where each segment stood before the last step, in cells,
    // and how long ago that step was. The rules still move a whole square.
    std::vector<QPointF> m_from;
    QElapsedTimer m_sinceStep;
    QElapsedTimer m_sinceFrame;

    // A meal's burst, in cells and seconds.
    struct Spark {
        QPointF at;
        QPointF velocity;
        QColor colour;
        double age = 0.0;
        double life = 0.6;
    };
    std::vector<Spark> m_sparks;
    // The ring and the points that rise from an apple as it is eaten.
    struct Meal {
        QPointF at;
        int points = 0;
        double age = 0.0;
    };
    std::vector<Meal> m_meals;
    std::mt19937 m_sparkRng { dealSeed() };

    // The wood frame and the chequer, drawn once per size.
    QPixmap m_background;
    QRect m_backgroundBoard;
};
