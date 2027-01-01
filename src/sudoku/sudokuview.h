#pragma once

#include "boardhint.h"
#include "gameview.h"
#include "settle.h"
#include "sudokugrid.h"

#include "gameclock.h"
#include <QFont>

#include <vector>

class QPainter;
class QTimer;

class SudokuView : public GameView
{
    Q_OBJECT

public:
    explicit SudokuView(QWidget* parent = nullptr);

    QList<QAction*> gameActions() override { return m_actions; }
    // How to play, as this game plays it (GHUB-0016).
    QString rulesText() const override;
    // No cards on this board. Said out loud because the base now answers
    // -1 for "nobody answered", so a game that simply forgot is no longer
    // indistinguishable from one with nothing to measure.
    double smallestCardWidth() const override { return 0.0; }
    void activate() override;
    void deactivate() override;

    // Come back to a puzzle part way through (GHUB-0009). Pause already covers
    // walking away for a minute; this covers closing the app. The grid writes
    // itself; this adds the level, the cursor, the two toggles and the clock,
    // because a time that restarted at zero would be a score you never earned.
    QByteArray saveState() const override;
    bool restoreState(const QByteArray& blob) override;
    QString refusedSaveText() const override
    {
        return tr("This save could not be read. Start playing to replace it.");
    }

    // Named for the contract rather than exposing the font: GHUB-0017 §9 makes
    // whichever per-game pass lands responsible for its own layout being
    // checkable, and what a pencil mark owes is to be as large as it can be
    // while nine of them still sit in one cell without touching. The size is
    // the point of the pass; marksFitCell() is what stops the size growing
    // past the layout that has to hold it — Canasta's cardsFitTable() plays
    // exactly this part against its own floor.
    double markPointSize() const;
    bool marksFitCell() const;
    bool marksFitAt(double pointSize) const;

    // Where things are, so a check can click them (GHUB-0223). A square, and a
    // key of the digit row under the grid: 1 to 9, and 0 for Erase.
    QRectF cellRect(int row, int col) const;
    QRectF padKeyRect(int digit) const;
    int valueAt(int row, int col) const { return m_grid.value(row, col); }
    bool isClueAt(int row, int col) const { return m_grid.isClue(row, col); }
    // GHUB-0447: the hint on show, how many this puzzle has asked for, and the
    // pencil marks drawn in a square.
    const BoardHint& hintForTest() const { return m_hint; }
    int hintsUsed() const { return m_hintsUsed; }
    std::uint16_t marksShownAt(int row, int col) const;

    // GHUB-0449: what is settling or glinting, for a test.
    const Settle& settleForTest() const { return m_settle; }
    // A digit settling or a line glinting (GHUB-0205).
    bool hasPendingAnimation() const override { return m_settle.playing(); }

protected:
    void paintEvent(QPaintEvent* event) override;
    void mousePressEvent(QMouseEvent* event) override;
    void keyPressEvent(QKeyEvent* event) override;
    QSize sizeHint() const override { return { 560, 600 }; }
    QSize minimumSizeHint() const override { return { 340, 380 }; }

private:
    void buildActions();
    // `remember` is false for the opening deal: the level came from the settings a
    // moment before, so writing it back changes nothing and, under a refused
    // --shot, was the one write a photograph made to the player's store (GHUB-0338).
    void newGame(SudokuGrid::Level level, bool remember = true);
    void resetSession();
    void enter(int digit);
    void refresh(const QString& message = {});
    void checkSolved();

    QRect boardRect() const;
    double cellSize() const;
    QFont markFont() const;
    void paintPad(QPainter& p) const;
    void paintMarks(QPainter& p, const QRectF& box, int square, std::uint16_t marks) const;
    void paintHintDigit(QPainter& p, const QFont& digitFont) const;

    // GHUB-0447. A hint may need several steps before a digit is certain; each
    // is shown in three presses, and the next press goes on to the step after.
    struct HintPart {
        sudoku::Step step;
        sudoku::Notes notes {}; // what each square can still take, before it
        BoardHint::Answer answer;
    };
    void showHint();
    std::vector<HintPart> hintParts() const;
    // The step on show, or null when the hint is off or is words alone.
    const HintPart* hintPart() const;
    void clearHint();
    void step(int square);

    BoardHint m_hint { this };
    // GHUB-0449. A digit settles into its square, keyed by index(); a row,
    // column or box just completed glints, keyed after the squares in that
    // order, and the whole grid last of all.
    static constexpr int kRowKey = SudokuGrid::kCells;
    static constexpr int kColKey = kRowKey + SudokuGrid::kSize;
    static constexpr int kBoxKey = kColKey + SudokuGrid::kSize;
    static constexpr int kGridKey = kBoxKey + SudokuGrid::kSize;
    QRectF settlePlace(int key) const;
    void glintCompleted();
    Settle m_settle { this, [this](int key) { return settlePlace(key); } };
    std::vector<HintPart> m_hintParts;
    std::size_t m_hintAt = 0;
    int m_hintsUsed = 0;
    // The game keeps the pencil marks itself (sudoku/autoMarks).
    bool m_autoMarks = false;

    QList<QAction*> m_actions;
    SudokuGrid m_grid;
    SudokuGrid::Level m_level = SudokuGrid::Level::Easy;

    int m_row = 4;
    int m_col = 4;
    // Pencil mode writes small candidate digits instead of an answer.
    bool m_pencil = false;
    bool m_highlightErrors = true;
    bool m_solved = false;
    bool m_announced = false;
    // A ticking clock alone must not replace a save from a newer version.
    enum class SaveStatus { Fresh, Refused, Playing };
    SaveStatus m_saveStatus = SaveStatus::Fresh;

    // Paused covers the grid, so a puzzle left on screen does not quietly cost
    // you your time. Stopped on the solving move.
    GameClock m_clock;
    qint64 elapsedMs() const { return m_clock.elapsedMs(); }
    QAction* m_pauseAction = nullptr;
    // Held so restoreState() can put them back in step with the board it just
    // loaded. Without a handle, Pencil and Show Errors came back showing the
    // opposite of what was in force, and the first press then did nothing --
    // pressing Pencil to turn it OFF left it on.
    QAction* m_pencilAction = nullptr;
    QAction* m_errorsAction = nullptr;
    QActionGroup* m_levelGroup = nullptr;
    QTimer* m_tick = nullptr;
};
