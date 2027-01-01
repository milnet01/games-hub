#pragma once

#include "boardhint.h"
#include "dealseed.h"
#include "gameview.h"
#include "twistyart.h"
#include "twistyguide.h"
#include "twistypuzzle.h"

#include "gameclock.h"
#include <QElapsedTimer>
#include <QRegion>

#include <deque>
#include <optional>
#include <random>

class QActionGroup;
class QTimer;

// Twisty Cube (GHUB-0253): a twisty puzzle in one of six shapes, drawn in 3D.
// Drag a sticker to turn its layer, drag anywhere else to turn the puzzle
// round. The rules are twisty::Puzzle; this is the drawing, the clock and the
// input.
class TwistyView : public GameView
{
    Q_OBJECT

public:
    explicit TwistyView(QWidget* parent = nullptr);

    QList<QAction*> gameActions() override { return m_actions; }
    QString rulesText() const override;
    double smallestCardWidth() const override { return 0.0; }
    void activate() override;
    void deactivate() override;
    bool advanceForShot(int turns) override;

    // The scramble, the turns since, the clock and the view.
    QByteArray saveState() const override;
    bool restoreState(const QByteArray& blob) override;

    const twisty::Puzzle& puzzle() const { return m_puzzle; }
    void setShape(twisty::Shape shape);
    // Turns one layer, shown turning. The entry point for tests: a player's
    // turn (drag or key) goes straight to queueTurn().
    void playTurn(twisty::Move move) { queueTurn(move); }
    // Turns the layer through `sticker` the way `direction` (screen pixels)
    // points: the one press for a drag and for Shift and an arrow key.
    bool turnFrom(int sticker, const QPointF& direction);
    // The sticker under `point`, or -1.
    int stickerAt(const QPointF& point) const;
    // Where a sticker's centre is drawn, for a check that drags it.
    QPointF stickerCentre(int sticker) const;
    int cursorSticker() const { return m_cursor; }
    // The guide, on or off: the next turn as an arrow, and why (GHUB-0448).
    void setGuide(bool on);
    // What it says, empty when it is off or has nothing to say yet.
    QString guideText() const { return m_guideWords.sentence(); }
    const twisty::Guide& guide() const { return m_guide; }
    // The arrow on show, if there is one.
    std::optional<twisty::TurnArrow> guideArrow() const;
    // Where the words go.
    QRectF guideRoom() const;
    QRectF guidePlate() const { return m_guideWords.plate(); }
    // The part of the window the puzzle is in.
    QRectF puzzleArea() const;
    bool animating() const { return m_anim.has_value() || m_reveal.has_value(); }
    // Finishes every turn in flight at once.
    void settle();

protected:
    // What the half-second clock tick repaints: the plate the clock is on and,
    // under the legibility switch, the caption that repeats it (GHUB-0345).
    // Protected so the tests can check it covers the change.
    QRegion clockRegion() const;
    void paintEvent(QPaintEvent* event) override;
    void mousePressEvent(QMouseEvent* event) override;
    void mouseMoveEvent(QMouseEvent* event) override;
    void mouseReleaseEvent(QMouseEvent* event) override;
    void keyPressEvent(QKeyEvent* event) override;
    QSize sizeHint() const override { return { 760, 680 }; }
    QSize minimumSizeHint() const override { return { 380, 380 }; }

private:
    friend void reviewChecks();
    struct Anim {
        twisty::Move move;
        double t = 0.0;
        double durationMs = 0.0; // always set by whoever starts the turn
    };

    void buildActions();
    void newScramble(bool animate);
    void queueTurn(twisty::Move move);
    void startNext();
    void onFrame();
    void finishAnim();
    void onSolved();
    void undo();
    void refresh();
    // The cube is not where the guide last saw it: work it out afresh.
    void restartGuide();
    void showGuideWords();
    QString guideWords() const;
    // After the player has turned the whole puzzle round.
    void viewTurned();

    const twisty::Puzzle& shown() const { return m_reveal ? *m_reveal : m_puzzle; }
    // Everything under the clock's plate.
    QRectF playArea() const;
    twisty::Camera camera() const;
    twisty::Spin spin() const;
    void outlines(std::vector<QPolygonF>& outline, std::vector<bool>& facing) const;
    void moveCursor(const QPointF& direction);
    void keepCursorInSight();
    int centreSticker() const;
    qint64 elapsedMs() const { return m_clock.elapsedMs(); }
    QString timeText(qint64 ms) const;
    QString shapeName(twisty::Shape shape) const;
    QString bestKey() const;
    void paintHud(QPainter& p) const;
    QRectF hudPlate() const;

    QList<QAction*> m_actions;
    QActionGroup* m_shapeGroup = nullptr;
    QAction* m_pauseAction = nullptr;
    QAction* m_guideAction = nullptr;

    std::mt19937 m_rng { dealSeed() };
    twisty::Puzzle m_puzzle;
    // While a new scramble is being shown turning, the puzzle as it stands
    // part-way through it. The real one is already scrambled.
    std::optional<twisty::Puzzle> m_reveal;
    size_t m_revealNext = 0;

    bool m_guideOn = false;
    // The guide has shown an arrow since the scramble, so this solve sets no
    // best time (GHUB-0465).
    bool m_guided = false;
    twisty::Guide m_guide;
    BoardHint m_guideWords { this }; // holds the sentence, and draws its plate

    std::optional<Anim> m_anim;
    std::deque<twisty::Move> m_queue;
    QTimer* m_frame = nullptr;
    QElapsedTimer m_frameClock;
    // The puzzle's spin on a solve, 0 to 1; negative when not celebrating.
    double m_celebrate = -1.0;
    // Confetti in the colours of the puzzle just solved.
    struct Bit {
        QPointF at;
        QPointF velocity; // pixels a second
        double angle = 0.0;
        double spin = 0.0; // degrees a second
        int face = 0;
    };
    std::vector<Bit> m_confetti;
    void throwConfetti();

    // The camera angles; the constructor sets both (defaultYaw(), kDefaultPitch).
    double m_yaw = 0.0;
    double m_pitch = 0.0;
    int m_cursor = -1;

    enum class Drag { None, Pending, Turned, Orbit };
    Drag m_drag = Drag::None;
    int m_pressSticker = -1;
    QPointF m_pressPos;
    QPointF m_lastPos;

    QTimer* m_tick = nullptr;
    GameClock m_clock; // starts on the first turn; stopped when solved
    bool m_solved = false;
};
