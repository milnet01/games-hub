#pragma once

#include <QFutureWatcher>
#include <QRect>
#include <QRectF>
#include <QSize>
#include <QString>

#include <functional>
#include <vector>

class QFont;
class QPainter;
class QWidget;

// The Hint that Chess, Draughts and Reversi share (GHUB-0443). Each press gives
// a little more help: which piece to look at, then where it goes, then why. The
// rings and the sentence stay until the position changes, so there is no hurry
// to read them. The move is worked out on another thread, so asking never
// freezes the window.
class BoardHint
{
public:
    enum class Step { Off, Thinking, Which, Where, Why };

    // What a hint says, in full; the steps show it a part at a time. The two
    // rects are in board squares, (column, row, columns, rows).
    struct Answer {
        QRect which;
        QRect where;
        QString whichText;
        QString whereText;
        QString whyText;
        // Squares the reason rests on, ringed more finely at every step, and
        // what proves those in turn, finer still and only beside the reason.
        std::vector<QRect> basis;
        std::vector<QRect> behind;
        // For the view to mark: squares the reason warns of, and whether
        // `where` is one more of them rather than the place to go.
        std::vector<QRect> warned;
        bool avoid = false;
    };

    explicit BoardHint(QWidget* owner);

    // One press of Hint. The first starts `work` on a worker thread, so it may
    // hold copies and nothing else; later ones show the next step. Returns
    // whether this press asked a new question.
    bool press(std::function<Answer()> work);
    // Shows an answer that needed no search, from its first step.
    void begin(Answer answer);
    // Puts one sentence up at once, with no rings, until clear(): something the
    // player has to be told where they are looking.
    void tell(const QString& text);
    // The position changed or the game was left: puts everything away, and
    // drops an answer still being worked out.
    void clear();

    Step step() const { return m_step; }
    // The sentence on show, empty when there is none.
    QString sentence() const;
    const Answer& answer() const { return m_answer; }

    // A press hides the keyboard cursor, so one frame shows and not two; the
    // next key that moves the cursor brings it back beside the rings.
    bool hidesCursor() const { return m_hidesCursor; }
    void cursorMoved() { m_hidesCursor = false; }

    // `grid` is the board in squares: columns, then rows.
    void paintRings(QPainter& p, const QRectF& board, QSize grid, bool legible) const;
    // The sentence on a plate: on the one of `free` where it is largest, or,
    // when it fits none, on the part of the board where it hides least. No ring
    // is hidden while there is another place. `worth` is what each square has
    // to read, row by row, from 0 for nothing; empty when no square matters
    // more than another (GHUB-0463).
    void paintSentence(QPainter& p, const std::vector<QRectF>& free, const QRectF& board, QSize grid,
                       const QRectF& surface, bool legible, const std::vector<int>& worth = {}) const;
    // The room left and right of a board whose frame is `frame`, on `surface`.
    static std::vector<QRectF> besideBoard(const QRectF& frame, const QRectF& surface);

    // Where the last paintSentence() put its plate, for a test.
    QRectF plate() const { return m_plate; }

private:
    void show(Step step);
    // The board-high area whose foot the plate stands on when no felt has room.
    QRectF leastHiding(const QString& text, const QFont& words, const QRectF& board, QSize grid,
                       const std::vector<int>& worth) const;

    QWidget* m_owner;
    QFutureWatcher<Answer>* m_search = nullptr;
    // Bumped by clear(), so an answer about an older position is dropped.
    quint64 m_generation = 0;
    Step m_step = Step::Off;
    Answer m_answer;
    bool m_hidesCursor = false;
    mutable QRectF m_plate;
};
