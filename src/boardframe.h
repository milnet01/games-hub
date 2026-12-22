#pragma once

#include <QRectF>

#include <algorithm>
#include <cmath>

// The wooden frame round a board of squares, as thick as its squares ask for
// (GHUB-0460): a fixed one is a hairline at 4K, and Chess's letters, which
// grow with the board, fell off it.
struct BoardFrame {
    double share; // of a square
    int least;    // pixels, for a small window

    // Clear of the window's edge, outside the frame.
    static constexpr int kMargin = 4;

    int widthFor(double cell) const { return std::max(least, int(std::lround(cell * share))); }
    // The frame's outer edge round a `board` of `cells` squares across.
    QRectF around(const QRectF& board, int cells) const
    {
        const double w = widthFor(board.width() / cells);
        return board.adjusted(-w, -w, w, w);
    }
    // The largest square, in whole pixels, that leaves room for its own frame
    // on both sides of a board `cells` across.
    int largestCell(int room, int cells) const
    {
        int cell = std::max(1, room / cells);
        while (cell > 1 && cell * cells + 2 * (widthFor(cell) + kMargin) > room)
            --cell;
        return cell;
    }
};
