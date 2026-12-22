#pragma once

#include "boardhint.h"
#include "gameview.h"
#include "settle.h"
#include "minefield.h"

#include "gameclock.h"

#include <memory>

class QActionGroup;
class QTimer;

class MinesweeperView : public GameView
{
    Q_OBJECT

public:
    explicit MinesweeperView(QWidget* parent = nullptr);

    QList<QAction*> gameActions() override { return m_actions; }
    // How to play, as this game plays it (GHUB-0016).
    QString rulesText() const override;
    // No cards on this board. Said out loud because the base now answers
    // -1 for "nobody answered", so a game that simply forgot is no longer
    // indistinguishable from one with nothing to measure.
    double smallestCardWidth() const override { return 0.0; }
    // GHUB-0446: the hint on show, and how many this field has asked for.
    const BoardHint& hintForTest() const { return m_hint; }
    int hintsUsed() const { return m_hintsUsed; }
    // How many layouts a no-guess board may try, so a check can have none found.
    void setNoGuessTriesForTest(int tries) { m_noGuessTries = tries; }

    void activate() override;
    void deactivate() override;
    QByteArray saveState() const override;
    bool restoreState(const QByteArray& blob) override;

    struct Level {
        const char* name;
        int width;
        int height;
        int mines;
    };

    // GHUB-0449: what is settling or glinting, for a test.
    const Settle& settleForTest() const { return m_settle; }
    // A flag settling or a cleared field glinting (GHUB-0205).
    bool hasPendingAnimation() const override { return m_settle.playing(); }

protected:
    void paintEvent(QPaintEvent* event) override;
    void mousePressEvent(QMouseEvent* event) override;
    void mouseReleaseEvent(QMouseEvent* event) override;
    // GHUB-0168. Arrow keys move the cursor, Space or Return digs, F flags.
    // Flagging needs a key of its own because the mouse flags with the RIGHT
    // button, and a board you can dig but not flag is not playable. Sudoku is
    // the pattern; the focus policy set in the constructor is what makes any of
    // it reachable.
    void keyPressEvent(QKeyEvent* event) override;
    QSize sizeHint() const override { return { 560, 520 }; }
    QSize minimumSizeHint() const override { return { 300, 280 }; }

    // Where the keyboard cursor is, as (column, row). Protected so a test can
    // read it without a copy of the geometry, the same reason the board games
    // expose boardRect().
    QPoint cursorCell() const { return { m_cursorCol, m_cursorRow }; }
    const Minefield& field() const { return *m_field; }
    QRect fieldRect() const;

private:
    void buildActions();
    void newGame(int levelIndex);
    void refresh();
    void announceEnd(int seconds);
    double cellSize() const;
    bool cellAt(QPointF pos, int& row, int& col) const;
    // What a dig on one cell does -- reveal, or chord an already-open number.
    // Reached by a left click and by Space alike, so the two cannot drift
    // apart. Flagging is one call and needs no such function.
    void digAt(int row, int col);
    // One press of Hint; any change to the field puts it away.
    void showHint();
    void paintHintMarks(QPainter& p, const QRectF& r, double cell) const;
    void setNoGuess(bool on);
    QString bestTimeKey() const;

    BoardHint m_hint { this };
    // GHUB-0449. Keyed by square, row * width + column; kWholeField is the
    // glint across a cleared field.
    static constexpr int kWholeField = -1;
    Settle m_settle { this, [this](int key) {
                         const QRectF r(fieldRect());
                         if (key == kWholeField || !m_field)
                             return r;
                         const double cell = cellSize();
                         return QRectF(r.x() + key % m_field->width() * cell, r.y() + key / m_field->width() * cell,
                                       cell, cell);
                     } };
    void toggleFlagAt(int row, int col);
    int m_hintsUsed = 0;
    // The player's choice for new fields; the field knows what it is itself.
    bool m_noGuess = false;
    int m_noGuessTries = -1;
    QAction* m_noGuessAction = nullptr;

    QList<QAction*> m_actions;
    QAction* m_pauseAction = nullptr;
    QActionGroup* m_levelGroup = nullptr;
    std::unique_ptr<Minefield> m_field;
    int m_level = 1;
    // The keyboard cursor. Clamped by newGame(), because the levels are
    // different sizes and Expert's board is not Beginner's. Saved from blob
    // version 2 (GHUB-0168); an older save keeps the cursor on screen.
    int m_cursorRow = 0;
    int m_cursorCol = 0;
    QTimer* m_tick = nullptr;
    // Starts on the first dig. Paused covers the field, so walking away does
    // not cost a time and does not hand out a free look at the board. Stopped
    // when the field is won or lost: the time is banked then and stays.
    GameClock m_clock;
    qint64 elapsedMs() const { return m_clock.elapsedMs(); }
    bool m_announced = false;
};
