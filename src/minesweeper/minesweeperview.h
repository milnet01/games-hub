#pragma once

#include "gameview.h"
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

private:
    void buildActions();
    void newGame(int levelIndex);
    void refresh();
    void announceEnd(int seconds);
    QRect fieldRect() const;
    double cellSize() const;
    bool cellAt(QPointF pos, int& row, int& col) const;
    // What a dig on one cell does -- reveal, or chord an already-open number.
    // Reached by a left click and by Space alike, so the two cannot drift
    // apart. Flagging is one call and needs no such function.
    void digAt(int row, int col);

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
