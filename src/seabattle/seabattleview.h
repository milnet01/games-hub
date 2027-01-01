#pragma once

#include "dealseed.h"
#include "gameview.h"
#include "seabattlegame.h"

#include <QPointF>
#include <QRectF>

#include <optional>
#include <random>

class QActionGroup;
class QTimer;

// Sea Battle (GHUB-0462): hide your fleet and hunt the computer's. The rules
// are seabattle::Game; this view places ships, fires, and speaks each shot on
// the board, with the ships of both fleets listed beside it.
class SeaBattleView : public GameView
{
    Q_OBJECT

public:
    explicit SeaBattleView(QWidget* parent = nullptr);

    QList<QAction*> gameActions() override { return m_actions; }
    QString rulesText() const override;
    double smallestCardWidth() const override { return 0.0; }
    void activate() override;
    // The computer's next shot is a posted single-shot; this invalidates it.
    void deactivate() override;
    QByteArray saveState() const override;
    bool restoreState(const QByteArray& blob) override;
    bool advanceForShot(int turns) override;

    // The pause before each of the computer's shots, long enough to read the
    // last one.
    static constexpr int kComputerPauseMs = 900;

    const seabattle::Game& gameForTest() const { return m_game; }
    seabattle::Level level() const { return m_level; }
    // The sentence on the board under the waters.
    QString shotSentence() const;
    QString promptSentence() const;

protected:
    void paintEvent(QPaintEvent* event) override;
    void mousePressEvent(QMouseEvent* event) override;
    void mouseMoveEvent(QMouseEvent* event) override;
    void mouseReleaseEvent(QMouseEvent* event) override;
    void keyPressEvent(QKeyEvent* event) override;
    bool canCancelWithEscape() const override
    {
        return m_game.phase() == seabattle::Phase::Placing && m_held >= 0;
    }
    QSize sizeHint() const override { return { 1100, 640 }; }
    QSize minimumSizeHint() const override { return { 640, 400 }; }

    // Where everything goes, worked out from the window alone.
    struct Layout {
        double cell = 0.0;
        QRectF grid[2];   // your waters, then the computer's
        QRectF title[2];
        QRectF column;    // the fleets, beside the waters
        QRectF message;   // the last shot and what to do now
        QRectF startButton;
        QRectF placeButton;
    };
    Layout layout() const;
    // The square of grid `side` under `pos`, if any.
    std::optional<seabattle::Square> squareAt(int side, QPointF pos) const;
    QPoint cursorCell() const { return { m_cursor.col, m_cursor.row }; }

private:
    friend void reviewChecks();
    void buildActions();
    void newGame();
    void startBattle();
    void placeForMe();
    // The one shot of yours, from a click and from the keyboard alike.
    void fireAt(seabattle::Square at);
    // Hands over to the computer when the turn is its, after a pause.
    void advance();
    void computerShot();
    void afterShot(const seabattle::ShotRecord& shot);
    void finish(bool loud);
    void refresh();
    void stepRipple();
    // Turns your ship `index`, about its stern, else about the square held.
    bool turnShip(int index, int about);
    void putBack();

    QString shipName(int index) const;
    QString squareName(seabattle::Square s) const;

    void paintWaters(QPainter& p, const Layout& l, int side) const;
    void paintShip(QPainter& p, const QRectF& grid, double cell, const seabattle::Ship& ship, bool sunk,
                   QColor tint = {}) const;
    void paintColumn(QPainter& p, const Layout& l) const;
    void paintMessage(QPainter& p, const Layout& l) const;
    void paintButton(QPainter& p, const QRectF& r, const QString& text, double cell) const;

    std::mt19937 m_rng { dealSeed() };
    seabattle::Game m_game { seabattle::randomFleet(m_rng), seabattle::randomFleet(m_rng), false };
    seabattle::Level m_level = seabattle::Level::Easy;
    bool m_salvoChosen = false;

    QList<QAction*> m_actions;
    QAction* m_startAction = nullptr;
    QAction* m_placeAction = nullptr;
    QActionGroup* m_levelGroup = nullptr;
    QActionGroup* m_salvoGroup = nullptr;

    // The keyboard cursor: on your waters while placing, on the computer's in
    // battle.
    seabattle::Square m_cursor { 0, 0 };
    // A ship lifted by the keyboard or dragged by the mouse, and where it was.
    int m_held = -1;
    seabattle::Ship m_heldFrom;
    seabattle::Ship m_heldNow;
    // The square of the held ship the pointer holds it by, and where the
    // press began.
    int m_grip = 0;
    QPointF m_pressAt;
    bool m_dragging = false;
    bool m_mouseHeld = false;
    // Said on the board until the next thing happens: a refusal, a note.
    QString m_note;

    // A placement the player has changed is worth keeping.
    bool m_touched = false;
    bool m_finished = false;
    // Stamped before the computer's shot is posted, bumped on teardown.
    quint64 m_generation = 0;
    bool m_thinking = false;
    bool m_paused = false;

    // The newest shot ripples out from its square.
    QTimer* m_rippleTimer = nullptr;
    double m_ripple = 1.0;
};
