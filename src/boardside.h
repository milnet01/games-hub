#pragma once

#include <QColor>
#include <QList>
#include <QRect>
#include <QRectF>
#include <QString>

#include <functional>
#include <vector>

class QAction;
class QFont;
class QPainter;
class QWheelEvent;
class QWidget;

// What Chess and Draughts can show beside the board (GHUB-0444): the pieces
// taken and the moves so far, with a third switch for the marks that say where
// a lifted piece can go. Each switch is kept under the game's own settings
// group. The column takes the free room beside the board first, and only then
// a little of the board, never past kSmallestShare or kSmallestCell.
class BoardSide
{
public:
    // `group` is the settings group, such as "chess". `changed` runs after a
    // switch is turned, for the owner to repaint and say what it must.
    BoardSide(QWidget* owner, const QString& group, std::function<void()> changed);

    const QList<QAction*>& actions() const { return m_actions; }
    bool dots() const { return m_dots; }
    bool taken() const { return m_taken; }
    bool moves() const { return m_moves; }
    bool wanted() const { return m_taken || m_moves; }

    struct Place {
        QRect board;
        QRectF column; // empty when it is not wanted, or there is no room
    };
    // Where the board and the column go. `natural` is the board with the whole
    // of `window` to itself; `outer` is the room its frame needs on each side.
    Place place(const QRect& natural, int cells, int outer, const QSize& window) const;

    // One kind of piece a side has taken, and how many.
    struct Pile {
        std::function<void(QPainter&, const QRectF&)> paint;
        int count = 0;
    };
    struct Content {
        std::vector<Pile> byYou;
        std::vector<Pile> byComputer;
        QColor tray;             // the board's own dark square
        int plies = 0;
        bool secondFirst = false; // the second player made the first move listed
        bool fromTheStart = true; // false when the earlier moves are not known
        std::function<QString(int)> move;
        QString widestMove; // the rows are sized for this
    };
    // Paints the column. With `forHint`, the list gives up its foot, and the
    // room left free there comes back for the hint's sentence.
    QRectF paint(QPainter& p, const QRectF& column, double cell, const Content& content, const QFont& base,
                 bool legible, bool forHint) const;

    // The wheel looks back through a list longer than the column. Returns
    // whether it moved.
    bool scroll(const QWheelEvent& event, const QRectF& column, int plies, bool secondFirst = false);
    void showNewest() { m_rowsBack = 0; }

    static constexpr double kSmallestShare = 0.75;
    static constexpr int kSmallestCell = 56;

private:
    void addSwitch(const QString& label, const QString& tip, const QString& key, bool& value);
    double paintTray(QPainter& p, const QRectF& column, double top, double cell, const QString& title,
                     const std::vector<Pile>& piles, const QColor& tray, const QFont& heading) const;
    void paintMoves(QPainter& p, const QRectF& area, double cell, const Content& content, const QFont& heading) const;

    QWidget* m_owner;
    QString m_group;
    std::function<void()> m_changed;
    QList<QAction*> m_actions;
    bool m_dots = true;
    bool m_taken = true;
    bool m_moves = true;
    int m_rowsBack = 0;
    // How many rows the last paint had room for, which bounds the wheel.
    mutable int m_rowsShown = 0;
};
