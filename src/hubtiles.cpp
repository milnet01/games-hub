#include "hubtiles.h"

#include "cards/card.h"
#include "chess/chessart.h"
#include "chess/chessview.h"
#include "draughts/draughtsview.h"
#include "freecell/freecellview.h"
#include "canasta/canastaview.h"
#include "hearts/heartsview.h"
#include "holdline/holdlineview.h"
#include "canopy/canopyart.h"
#include "klondike/klondikeview.h"
#include "minesweeper/minesweeperview.h"
#include "noughts/noughtsview.h"
#include "runner/laneview.h"
#include "runner/runnerview.h"
#include "twisty/twistyart.h"
#include "twisty/twistyview.h"
#include "mahjong/mahjongart.h"
#include "mahjong/mahjongtableview.h"
#include "mahjong/mahjongview.h"
#include "pinball/pinballview.h"
#include "pyramid/pyramidview.h"
#include "reversi/reversiview.h"
#include "spider/spiderview.h"
#include "snake/snakeview.h"
#include "sudoku/sudokuview.h"
#include "twenty48/twenty48view.h"
#include <QApplication>
#include <QButtonGroup>
#include <QDialog>
#include <QDialogButtonBox>
#include <QTextBrowser>
#include <QCursor>
#include <QHBoxLayout>
#include <QKeyEvent>
#include <QMouseEvent>
#include <QEvent>
#include <QFontMetricsF>
#include <QGridLayout>
#include <QLabel>
#include <QMenu>
#include <QMenuBar>
#include <QPainter>
#include <QPainterPath>
#include <QPushButton>
#include <QScrollArea>
#include <QSettings>
#include <QTimer>
#include <QSizePolicy>
#include <QStackedWidget>
#include <QStatusBar>
#include <QStyleOption>
#include <QToolBar>
#include <QVBoxLayout>

#include <numbers>

namespace hubtiles {

// ---------------------------------------------------------------------------
// Tile miniatures
// ---------------------------------------------------------------------------

namespace {
void drawFelt(QPainter& p, const QRectF& r, const QColor& top, const QColor& bottom)
{
    QLinearGradient g(r.topLeft(), r.bottomLeft());
    g.setColorAt(0, top);
    g.setColorAt(1, bottom);
    QPainterPath path;
    path.addRoundedRect(r, 8, 8);
    p.fillPath(path, g);
}
} // namespace

void reversiTile(QPainter& p, const QRectF& r)
{
    drawFelt(p, r, QColor(0x2a, 0x91, 0x60), QColor(0x14, 0x60, 0x3c));
    const double cell = r.width() / 4.0;
    p.setPen(QPen(QColor(0x0d, 0x3d, 0x27), 1));
    for (int i = 1; i < 4; ++i) {
        p.drawLine(QPointF(r.left() + i * cell, r.top()), QPointF(r.left() + i * cell, r.bottom()));
        p.drawLine(QPointF(r.left(), r.top() + i * cell), QPointF(r.right(), r.top() + i * cell));
    }
    p.setPen(Qt::NoPen);
    const double rad = cell * 0.36;
    const bool white[4] = { true, false, false, true };
    int k = 0;
    for (int row = 1; row <= 2; ++row)
        for (int col = 1; col <= 2; ++col, ++k) {
            p.setBrush(white[k] ? QColor(0xf4, 0xf3, 0xee) : QColor(0x22, 0x24, 0x26));
            p.drawEllipse(QPointF(r.left() + col * cell, r.top() + row * cell), rad, rad);
        }
}

void chessTile(QPainter& p, const QRectF& r)
{
    // A corner of the board with the two pieces that read fastest at this size.
    const double cell = r.width() / 4.0;
    for (int row = 0; row < 4; ++row)
        for (int col = 0; col < 4; ++col)
            p.fillRect(QRectF(r.left() + col * cell, r.top() + row * cell, cell, cell),
                       ((row + col) % 2) ? ChessArt::kDarkSquare : ChessArt::kLightSquare);

    ChessArt::paintPiece(p, QRectF(r.left() + cell * 0.55, r.top() + cell * 1.55, cell, cell),
                         chess::PieceType::King, chess::Colour::White);
    ChessArt::paintPiece(p, QRectF(r.left() + cell * 2.45, r.top() + cell * 0.55, cell, cell),
                         chess::PieceType::Knight, chess::Colour::Black);
}

void noughtsTile(QPainter& p, const QRectF& r)
{
    // The hash, two crosses and a nought, and the line through three crosses.
    drawFelt(p, r, QColor(0x23, 0x84, 0x55), QColor(0x14, 0x5b, 0x39));
    const double cell = r.width() / 3.0;
    p.setPen(QPen(QColor(0xe8, 0xf0, 0xe0), std::max(2.0, cell * 0.06), Qt::SolidLine, Qt::RoundCap));
    for (int i = 1; i < 3; ++i) {
        p.drawLine(QPointF(r.left() + i * cell, r.top() + cell * 0.15),
                   QPointF(r.left() + i * cell, r.bottom() - cell * 0.15));
        p.drawLine(QPointF(r.left() + cell * 0.15, r.top() + i * cell),
                   QPointF(r.right() - cell * 0.15, r.top() + i * cell));
    }
    const double pen = std::max(2.5, cell * 0.12);
    const auto box = [&](int row, int col) {
        return QRectF(r.left() + col * cell, r.top() + row * cell, cell, cell)
            .adjusted(cell * 0.24, cell * 0.24, -cell * 0.24, -cell * 0.24);
    };
    p.setBrush(Qt::NoBrush);
    p.setPen(QPen(QColor(0xff, 0x8a, 0x75), pen, Qt::SolidLine, Qt::RoundCap));
    for (int i = 0; i < 3; ++i) {
        const QRectF b = box(i, i);
        p.drawLine(b.topLeft(), b.bottomRight());
        p.drawLine(b.topRight(), b.bottomLeft());
    }
    p.setPen(QPen(QColor(0x8f, 0xd8, 0xff), pen, Qt::SolidLine, Qt::RoundCap));
    p.drawEllipse(box(0, 2));
    p.drawEllipse(box(1, 0));
    p.setPen(QPen(QColor(0xff, 0xff, 0xff), pen * 0.8, Qt::SolidLine, Qt::RoundCap));
    p.drawLine(r.topLeft() + QPointF(cell * 0.3, cell * 0.3),
               r.bottomRight() - QPointF(cell * 0.3, cell * 0.3));
}

void mahjongTile(QPainter& p, const QRectF& r)
{
    // Three tiles, the top one lying across the two below. All circles: at
    // this size they read best of the suits.
    drawFelt(p, r, QColor(0x1c, 0x6b, 0x7e), QColor(0x0d, 0x40, 0x4e));
    const double w = r.width() * 0.30;
    const double h = w * 1.3;
    const double d = w * 0.12;
    const auto tile = [&](QPointF at, int pips) {
        const QRectF face(at, QSizeF(w, h));
        p.setPen(Qt::NoPen);
        p.setBrush(QColor(0x17, 0x4a, 0x36));
        p.drawRoundedRect(face.translated(d, d), w * 0.1, w * 0.1);
        p.setBrush(QColor(0xd6, 0xca, 0xa8));
        p.drawRoundedRect(face.translated(d * 0.4, d * 0.4), w * 0.1, w * 0.1);
        p.setBrush(QColor(0xfb, 0xf7, 0xea));
        p.setPen(QPen(QColor(0x8a, 0x7a, 0x58), 1.0));
        p.drawRoundedRect(face, w * 0.1, w * 0.1);
        p.setPen(Qt::NoPen);
        const double rad = w * (pips == 1 ? 0.26 : 0.15);
        for (int i = 0; i < pips; ++i) {
            const QPointF c(face.center().x(),
                            face.top() + h * (pips == 1 ? 0.5 : 0.25 + 0.5 * i / (pips - 1)));
            p.setBrush(QColor(0x1d, 0x4f, 0xb0));
            p.drawEllipse(c, rad, rad);
            p.setBrush(QColor(0xfb, 0xf7, 0xea));
            p.drawEllipse(c, rad * 0.55, rad * 0.55);
        }
    };
    const double left = r.center().x() - w - d;
    const double top = r.center().y() - h * 0.35;
    tile(QPointF(left, top), 2);
    tile(QPointF(left + w, top), 3);
    tile(QPointF(left + w * 0.5 - d, top - h * 0.5 - d), 1);
}

void mahjongTableTile(QPainter& p, const QRectF& r)
{
    // Four upright tiles from the shared art, a winning set and a wind: what
    // a hand at the table looks like.
    drawFelt(p, r, QColor(0x23, 0x84, 0x55), QColor(0x14, 0x5b, 0x39));
    const double w = r.width() * 0.2;
    const double h = w * 1.3;
    const double left = r.center().x() - w * 2.0;
    const double top = r.center().y() - h * 0.5;
    const mahjong::Face faces[] = { mahjong::Face(mahjong::kCirclesFirst + 4), mahjong::Face(mahjong::kCirclesFirst + 4),
                                    mahjong::Face(mahjong::kCirclesFirst + 4), mahjong::kWindFirst };
    for (int i = 0; i < 4; ++i) {
        const QRectF face(left + i * w, top, w - 2.0, h);
        p.setPen(Qt::NoPen);
        p.setBrush(mahjong::kTileBackDark);
        p.drawRoundedRect(face.translated(w * 0.08, w * 0.08), w * 0.1, w * 0.1);
        p.setBrush(mahjong::kFaceTop);
        p.setPen(QPen(QColor(0x8a, 0x7a, 0x58), 1.0));
        p.drawRoundedRect(face, w * 0.1, w * 0.1);
        mahjong::paintTileFace(p, face, faces[i], false, QFont());
    }
}

void draughtsTile(QPainter& p, const QRectF& r)
{
    // A corner of a chequerboard with two counters on it.
    const double cell = r.width() / 4.0;
    for (int row = 0; row < 4; ++row)
        for (int col = 0; col < 4; ++col)
            p.fillRect(QRectF(r.left() + col * cell, r.top() + row * cell, cell, cell),
                       ((row + col) % 2) ? QColor(0x6b, 0x46, 0x2c) : QColor(0xd9, 0xbe, 0x96));
    p.setPen(Qt::NoPen);
    p.setBrush(QColor(0xb5, 0x3a, 0x30));
    p.drawEllipse(QPointF(r.left() + cell * 1.5, r.top() + cell * 2.5), cell * 0.34, cell * 0.34);
    p.setBrush(QColor(0xef, 0xe9, 0xdd));
    p.drawEllipse(QPointF(r.left() + cell * 2.5, r.top() + cell * 1.5), cell * 0.34, cell * 0.34);
}

void minesweeperTile(QPainter& p, const QRectF& r)
{
    QPainterPath path;
    path.addRoundedRect(r, 8, 8);
    p.fillPath(path, QColor(0x4a, 0x51, 0x58));

    const double cell = r.width() / 4.0;
    for (int row = 0; row < 4; ++row) {
        for (int col = 0; col < 4; ++col) {
            const QRectF c(r.left() + col * cell + 1, r.top() + row * cell + 1, cell - 2, cell - 2);
            const bool dug = (row + col) % 3 == 0;
            p.fillRect(c, dug ? QColor(0x33, 0x38, 0x3d) : QColor(0x6b, 0x74, 0x7d));
            if (!dug) {
                p.setPen(QPen(QColor(0x8a, 0x95, 0x9f), 1));
                p.drawLine(c.topLeft(), c.topRight());
                p.drawLine(c.topLeft(), c.bottomLeft());
            }
        }
    }
    // One mine, centre-ish, so the tile is unmistakable.
    const QPointF mine(r.left() + cell * 2.5, r.top() + cell * 1.5);
    const double rad = cell * 0.3;
    p.setPen(QPen(QColor(0x1a, 0x1c, 0x1e), 2));
    for (int i = 0; i < 4; ++i) {
        const double a = i * std::numbers::pi / 4;
        p.drawLine(mine - QPointF(std::cos(a), std::sin(a)) * rad * 1.6,
                   mine + QPointF(std::cos(a), std::sin(a)) * rad * 1.6);
    }
    p.setPen(Qt::NoPen);
    p.setBrush(QColor(0x1a, 0x1c, 0x1e));
    p.drawEllipse(mine, rad, rad);
}

namespace {
// Shared by the two solitaires and Hearts: a small fan of cards.
void cardFan(QPainter& p, const QRectF& r, const QList<QPair<QString, bool>>& faces, double spread)
{
    drawFelt(p, r, QColor(0x1e, 0x6b, 0x46), QColor(0x11, 0x4a, 0x30));

    const double w = r.width() * 0.34;
    const double h = w * 1.4;
    const int n = int(faces.size());
    for (int i = 0; i < n; ++i) {
        p.save();
        p.translate(r.center().x(), r.center().y() + h * 0.12);
        p.rotate((i - (n - 1) / 2.0) * spread);
        const QRectF card(-w / 2, -h / 2, w, h);
        QPainterPath path;
        path.addRoundedRect(card, 3, 3);
        p.fillPath(path, QColor(0xfa, 0xfa, 0xf7));
        p.setPen(QPen(QColor(0x00, 0x00, 0x00, 60), 1));
        p.drawPath(path);

        QFont f = p.font();
        f.setPointSizeF(std::max(6.0, w * 0.42));
        f.setBold(true);
        p.setFont(f);
        p.setPen(faces[i].second ? QColor(0xc0, 0x30, 0x30) : QColor(0x20, 0x20, 0x20));
        p.drawText(card, Qt::AlignCenter, faces[i].first);
        p.restore();
    }
}
} // namespace

void klondikeTile(QPainter& p, const QRectF& r)
{
    cardFan(p, r, { { QStringLiteral("♠"), false }, { rankLabel(kAce), true },
                    { QStringLiteral("♦"), true } }, 16);
}

void freecellTile(QPainter& p, const QRectF& r)
{
    cardFan(p, r, { { rankLabel(kAce), false }, { rankLabel(2), true },
                    { rankLabel(3), false } }, 14);
}

void pyramidTile(QPainter& p, const QRectF& r)
{
    drawFelt(p, r, QColor(0x1c, 0x6b, 0x7e), QColor(0x0d, 0x40, 0x4e));
    // A little stack of three rows, which is the game at a glance.
    const double w = r.width() * 0.24;
    const double h = w * 1.4;
    for (int row = 0; row < 3; ++row) {
        for (int i = 0; i <= row; ++i) {
            const double rowWidth = w * 0.56 * row + w;
            const QRectF card(r.center().x() - rowWidth / 2 + i * w * 0.56,
                              r.top() + r.height() * 0.16 + row * h * 0.46, w, h);
            QPainterPath path;
            path.addRoundedRect(card, 2, 2);
            p.fillPath(path, QColor(0xfa, 0xfa, 0xf7));
            p.setPen(QPen(QColor(0, 0, 0, 60), 1));
            p.drawPath(path);
        }
    }
}

void sudokuTile(QPainter& p, const QRectF& r)
{
    p.fillRect(r, QColor(0xf6, 0xf3, 0xe8));
    const double cell = r.width() / 3.0;
    for (int br = 0; br < 3; ++br)
        for (int bc = 0; bc < 3; ++bc)
            if ((br + bc) % 2 == 0)
                p.fillRect(QRectF(r.left() + bc * cell, r.top() + br * cell, cell, cell),
                           QColor(0xe9, 0xe4, 0xd4));
    p.setPen(QPen(QColor(0x3c, 0x38, 0x30), 2));
    for (int i = 0; i <= 3; ++i) {
        p.drawLine(QPointF(r.left() + i * cell, r.top()), QPointF(r.left() + i * cell, r.bottom()));
        p.drawLine(QPointF(r.left(), r.top() + i * cell), QPointF(r.right(), r.top() + i * cell));
    }
    QFont f = p.font();
    f.setBold(true);
    f.setPointSizeF(cell * 0.42);
    p.setFont(f);
    const char* digits[9] = { "5", "", "9", "", "7", "", "2", "", "6" };
    for (int i = 0; i < 9; ++i) {
        if (!*digits[i])
            continue;
        // Row and column as integers before either meets `cell`. The division
        // is deliberate -- it is a 3x3 grid -- but written inline against a
        // double it reads as a lost fraction, and a checker cannot tell the
        // two apart either.
        const int row = i / 3;
        const int column = i % 3;
        p.setPen(i % 2 ? QColor(0x1f, 0x6f, 0xb2) : QColor(0x22, 0x26, 0x2b));
        p.drawText(QRectF(r.left() + column * cell, r.top() + row * cell, cell, cell),
                   Qt::AlignCenter, QString::fromUtf8(digits[i]));
    }
}

void spiderTile(QPainter& p, const QRectF& r)
{
    cardFan(p, r, { { rankLabel(kKing), false }, { rankLabel(kQueen), false },
                    { rankLabel(kJack), false }, { rankLabel(10), false } }, 11);
}

void heartsTile(QPainter& p, const QRectF& r)
{
    // The heart goes last so it lands on top of the fan — it is the tile's
    // whole identity.
    cardFan(p, r, { { QStringLiteral("♠"), false }, { rankLabel(kQueen), false },
                    { QStringLiteral("♥"), true } }, 15);
}

void canastaTile(QPainter& p, const QRectF& r)
{
    // A meld with a joker in it: the one card no other game in the hub has.
    cardFan(p, r, { { rankLabel(kKing), false }, { rankLabel(kKing), true },
                    { QStringLiteral("★"), false } }, 14);
}

void snakeTile(QPainter& p, const QRectF& r)
{
    const double cell = r.width() / 5.0;
    for (int x = 0; x < 5; ++x)
        for (int y = 0; y < 5; ++y)
            p.fillRect(QRectF(r.left() + x * cell, r.top() + y * cell, cell, cell),
                       ((x + y) % 2) ? QColor(0x18, 0x38, 0x28) : QColor(0x14, 0x30, 0x22));
    p.setPen(Qt::NoPen);
    const QPoint body[5] = { { 1, 3 }, { 1, 2 }, { 2, 2 }, { 3, 2 }, { 3, 1 } };
    for (int i = 0; i < 5; ++i) {
        p.setBrush(QColor::fromHsvF(0.33f, 0.55f, float(0.85 - i * 0.07)));
        p.drawRoundedRect(QRectF(r.left() + body[i].x() * cell + cell * 0.08,
                                 r.top() + body[i].y() * cell + cell * 0.08,
                                 cell * 0.84, cell * 0.84),
                          cell * 0.26, cell * 0.26);
    }
    p.setBrush(QColor(0xe8, 0x51, 0x4f));
    p.drawEllipse(QPointF(r.left() + cell * 3.5, r.top() + cell * 3.5), cell * 0.28, cell * 0.28);
}

// A corner of the sea: a ship with a hit on it, and a miss beside it.
void seaBattleTile(QPainter& p, const QRectF& r)
{
    p.save();
    p.setRenderHint(QPainter::Antialiasing, true);
    drawFelt(p, r, QColor(0x22, 0x66, 0x96), QColor(0x10, 0x3a, 0x5e));
    const double cell = r.width() / 4.0;
    p.setPen(QPen(QColor(0xa8, 0xd4, 0xf0, 110), 1));
    for (int i = 1; i < 4; ++i) {
        p.drawLine(QPointF(r.left() + i * cell, r.top()), QPointF(r.left() + i * cell, r.bottom()));
        p.drawLine(QPointF(r.left(), r.top() + i * cell), QPointF(r.right(), r.top() + i * cell));
    }
    // The ship, three squares long on the second row, its bow to the right.
    const double top = r.top() + cell * 1.18;
    const double bottom = r.top() + cell * 1.82;
    const double left = r.left() + cell * 0.15;
    const double bow = r.left() + cell * 2.9;
    QPainterPath hull;
    hull.moveTo(left, top);
    hull.lineTo(bow - cell * 0.5, top);
    hull.quadTo(bow - cell * 0.1, top, bow, (top + bottom) / 2);
    hull.quadTo(bow - cell * 0.1, bottom, bow - cell * 0.5, bottom);
    hull.lineTo(left, bottom);
    hull.closeSubpath();
    QLinearGradient steel(0, top, 0, bottom);
    steel.setColorAt(0, QColor(0xb4, 0xbe, 0xc8));
    steel.setColorAt(1, QColor(0x5a, 0x66, 0x72));
    p.setPen(QPen(QColor(0x12, 0x18, 0x1e), 1.2));
    p.setBrush(steel);
    p.drawPath(hull);
    // A hit: a red cross on the ship's middle square.
    const QRectF hit(r.left() + cell * 1.25, r.top() + cell * 1.25, cell * 0.5, cell * 0.5);
    p.setPen(QPen(QColor(0xff, 0x55, 0x33), cell * 0.14, Qt::SolidLine, Qt::RoundCap));
    p.drawLine(hit.topLeft(), hit.bottomRight());
    p.drawLine(hit.topRight(), hit.bottomLeft());
    // A miss: a pale ring two rows down.
    p.setPen(QPen(QColor(0xec, 0xf7, 0xff), cell * 0.08));
    p.setBrush(Qt::NoBrush);
    p.drawEllipse(QPointF(r.left() + cell * 2.5, r.top() + cell * 3.5), cell * 0.22, cell * 0.22);
    p.restore();
}

void twenty48Tile(QPainter& p, const QRectF& r)
{
    QPainterPath path;
    path.addRoundedRect(r, 8, 8);
    p.fillPath(path, QColor(0xbb, 0xad, 0xa0));

    const double gap = r.width() * 0.05;
    const double cell = (r.width() - gap * 3) / 2.0;
    const int values[4] = { 2, 4, 8, 16 };
    const QColor colours[4] = { QColor(0xee, 0xe4, 0xda), QColor(0xed, 0xe0, 0xc8),
                                QColor(0xf2, 0xb1, 0x79), QColor(0xf5, 0x95, 0x63) };
    QFont f = p.font();
    f.setBold(true);
    f.setPointSizeF(cell * 0.36);
    p.setFont(f);
    for (int i = 0; i < 4; ++i) {
        // As above: the 2x2 grid's row and column, integer before they scale.
        const int row = i / 2;
        const int column = i % 2;
        const QRectF box(r.left() + gap + column * (cell + gap),
                         r.top() + gap + row * (cell + gap), cell, cell);
        QPainterPath tile;
        tile.addRoundedRect(box, 5, 5);
        p.fillPath(tile, colours[i]);
        p.setPen(values[i] <= 4 ? QColor(0x77, 0x6e, 0x65) : QColor(0xf9, 0xf6, 0xf2));
        p.drawText(box, Qt::AlignCenter, QString::number(values[i]));
    }
}

void pinballTile(QPainter& p, const QRectF& r)
{
    QPainterPath path;
    path.addRoundedRect(r, 8, 8);
    QLinearGradient g(r.topLeft(), r.bottomLeft());
    g.setColorAt(0, QColor(0x24, 0x2c, 0x50));
    g.setColorAt(1, QColor(0x12, 0x16, 0x2c));
    p.fillPath(path, g);

    // Two bumpers and a ball, with the flippers hinted at the bottom.
    p.setPen(Qt::NoPen);
    p.setBrush(QColor(0xe8, 0x51, 0x4f));
    p.drawEllipse(QPointF(r.left() + r.width() * 0.34, r.top() + r.height() * 0.30), r.width() * 0.10, r.width() * 0.10);
    p.setBrush(QColor(0xf2, 0xb1, 0x3c));
    p.drawEllipse(QPointF(r.left() + r.width() * 0.64, r.top() + r.height() * 0.42), r.width() * 0.09, r.width() * 0.09);

    p.setPen(QPen(QColor(0xcf, 0xd6, 0xe0), std::max(2.0, r.width() * 0.05), Qt::SolidLine, Qt::RoundCap));
    p.drawLine(QPointF(r.left() + r.width() * 0.22, r.bottom() - r.height() * 0.22),
               QPointF(r.left() + r.width() * 0.44, r.bottom() - r.height() * 0.13));
    p.drawLine(QPointF(r.right() - r.width() * 0.22, r.bottom() - r.height() * 0.22),
               QPointF(r.right() - r.width() * 0.44, r.bottom() - r.height() * 0.13));

    p.setPen(Qt::NoPen);
    QRadialGradient ball(QPointF(r.left() + r.width() * 0.5, r.top() + r.height() * 0.62), r.width() * 0.12);
    ball.setColorAt(0, QColor(0xff, 0xff, 0xff));
    ball.setColorAt(1, QColor(0x88, 0x90, 0x9a));
    p.setBrush(ball);
    p.drawEllipse(QPointF(r.left() + r.width() * 0.5, r.top() + r.height() * 0.62), r.width() * 0.09, r.width() * 0.09);
}

void holdLineTile(QPainter& p, const QRectF& r)
{
    // Night sky, two attackers, and the cannon firing up at them.
    QPainterPath path;
    path.addRoundedRect(r, 8, 8);
    QLinearGradient g(r.topLeft(), r.bottomLeft());
    g.setColorAt(0, QColor(0x08, 0x08, 0x1c));
    g.setColorAt(0.7, QColor(0x1c, 0x10, 0x3a));
    g.setColorAt(1, QColor(0x36, 0x16, 0x3c));
    p.fillPath(path, g);

    const double w = r.width();
    const auto at = [&](double x, double y) { return QPointF(r.left() + w * x, r.top() + r.height() * y); };
    p.setPen(Qt::NoPen);
    p.setBrush(QColor(255, 255, 255, 170));
    for (const QPointF& s : { at(0.12, 0.15), at(0.82, 0.10), at(0.68, 0.30), at(0.25, 0.48), at(0.90, 0.55) })
        p.drawEllipse(s, w * 0.012, w * 0.012);

    // A manta, wings spread.
    QPainterPath manta;
    const QPointF m = at(0.32, 0.30);
    const double u = w * 0.016;
    manta.moveTo(m + QPointF(0, -10 * u));
    manta.cubicTo(m + QPointF(6 * u, -8 * u), m + QPointF(10 * u, -3 * u), m + QPointF(15 * u, -4 * u));
    manta.cubicTo(m + QPointF(10 * u, 3 * u), m + QPointF(5 * u, 5 * u), m + QPointF(0, 7 * u));
    manta.cubicTo(m + QPointF(-5 * u, 5 * u), m + QPointF(-10 * u, 3 * u), m + QPointF(-15 * u, -4 * u));
    manta.cubicTo(m + QPointF(-10 * u, -3 * u), m + QPointF(-6 * u, -8 * u), m + QPointF(0, -10 * u));
    p.setPen(QPen(QColor(0x0a, 0x0c, 0x1c), std::max(1.0, u * 1.2)));
    p.setBrush(QColor(0x3c, 0xe0, 0xe8));
    p.drawPath(manta);

    // A pod, its eye looking down at the cannon.
    const QPointF pod = at(0.70, 0.40);
    p.setBrush(QColor(0xff, 0xb0, 0x30));
    p.drawEllipse(pod, 12 * u, 10 * u);
    p.setBrush(QColor(0xfa, 0xf6, 0xf0));
    p.drawEllipse(pod, 5.4 * u, 4.6 * u);
    p.setPen(Qt::NoPen);
    p.setBrush(QColor(0xe0, 0x20, 0x30));
    p.drawEllipse(pod + QPointF(-1.5 * u, 1.2 * u), 2.8 * u, 2.8 * u);

    // The shot.
    p.setPen(QPen(QColor(0x9c, 0xf6, 0xff, 110), std::max(3.0, w * 0.05), Qt::SolidLine, Qt::RoundCap));
    p.drawLine(at(0.5, 0.52), at(0.5, 0.64));
    p.setPen(QPen(QColor(0xf0, 0xff, 0xff), std::max(1.5, w * 0.02), Qt::SolidLine, Qt::RoundCap));
    p.drawLine(at(0.5, 0.52), at(0.5, 0.64));

    // The cannon on the ground.
    p.setPen(QPen(QColor(0x6a, 0xd8, 0xff), std::max(1.0, w * 0.015)));
    p.drawLine(at(0.04, 0.88), at(0.96, 0.88));
    p.setPen(QPen(QColor(0x0a, 0x0c, 0x1c), std::max(1.0, u)));
    p.setBrush(QColor(0xc0, 0xcc, 0xdc));
    p.drawRect(QRectF(at(0.5, 0.70) - QPointF(2.5 * u, 0), QSizeF(5 * u, 8 * u)));
    QPainterPath hull;
    hull.moveTo(at(0.34, 0.87));
    hull.lineTo(at(0.40, 0.78));
    hull.lineTo(at(0.60, 0.78));
    hull.lineTo(at(0.66, 0.87));
    hull.closeSubpath();
    p.drawPath(hull);
}

void canopyTile(QPainter& p, const QRectF& r)
{
    p.save();
    QPainterPath path;
    path.addRoundedRect(r, 8, 8);
    p.setClipPath(path, Qt::IntersectClip);
    QLinearGradient sky(r.topLeft(), r.bottomLeft());
    sky.setColorAt(0, QColor(27, 14, 85));
    sky.setColorAt(0.46, CanopyArt::kHaze);
    sky.setColorAt(1, QColor(9, 13, 40));
    p.fillRect(r, sky);
    p.translate(r.center().x(), r.bottom());
    const double scale = std::min(r.width(), r.height()) / 245;
    p.scale(scale, scale);
    for (int side : { -1, 1 }) {
        p.setPen(QPen(CanopyArt::kMint, 6));
        p.drawLine(113 * side, 0, 34 * side, -120);
        for (int i = 0; i < 4; ++i)
            p.drawLine((104 + 25 * i) * side, -113, (122 + 31 * i) * side, -187 + 20 * i);
    }
    CanopyArt::paintRider(p);
    p.restore();
}

void runnerTile(QPainter& p, const QRectF& r)
{
    // Dawn over the ruins, a carved stone on the path, and the runner leaping
    // it along a line of coins.
    QPainterPath frame;
    frame.addRoundedRect(r, 8, 8);
    QLinearGradient sky(r.topLeft(), r.bottomLeft());
    sky.setColorAt(0, QColor(0x1d, 0x2c, 0x4a));
    sky.setColorAt(0.6, QColor(0xb0, 0x86, 0x70));
    sky.setColorAt(0.75, QColor(0xd8, 0xa0, 0x6e));
    p.fillPath(frame, sky);
    p.save();
    p.setClipPath(frame);

    const double w = r.width();
    const auto at = [&](double x, double y) { return QPointF(r.left() + w * x, r.top() + r.height() * y); };
    const double u = w * 0.026;
    const QColor ink(0x14, 0x0c, 0x06);

    // A stepped temple on the skyline, and the tree line.
    p.setPen(Qt::NoPen);
    p.setBrush(QColor(0x40, 0x52, 0x50));
    for (int i = 0; i < 4; ++i)
        p.drawRect(QRectF(at(0.62 + 0.035 * i, 0.62 - 0.06 * (i + 1)), QSizeF(w * (0.28 - 0.07 * i), r.height() * 0.065)));
    p.setBrush(QColor(0x24, 0x44, 0x2c));
    p.drawRect(QRectF(at(0.0, 0.64), QSizeF(w, r.height() * 0.12)));
    for (int i = 0; i < 7; ++i)
        p.drawEllipse(at(0.07 + 0.15 * i, 0.64), w * 0.09, w * 0.06);

    // The path.
    p.setBrush(QColor(0xc9, 0xa8, 0x6a));
    p.drawRect(QRectF(at(0.0, 0.76), QSizeF(w, r.height() * 0.08)));
    p.setBrush(QColor(0x4a, 0x30, 0x1a));
    p.drawRect(QRectF(at(0.0, 0.84), QSizeF(w, r.height() * 0.16)));
    p.setPen(QPen(ink, std::max(1.0, u * 0.6)));
    p.drawLine(at(0.0, 0.76), at(1.0, 0.76));

    // The stone.
    p.setBrush(QColor(0xa6, 0xb4, 0xbe));
    p.drawRoundedRect(QRectF(at(0.50, 0.62), QSizeF(w * 0.14, r.height() * 0.14)), u * 0.6, u * 0.6);

    // Coins along the jump.
    p.setBrush(QColor(0xff, 0xd0, 0x3a));
    for (int i = 0; i < 4; ++i) {
        const double x = 0.70 + 0.09 * i;
        const double y = 0.40 + 0.06 * i;
        p.drawEllipse(at(x, y), u * 1.1, u * 1.1);
    }

    // The runner, mid-leap: orange tunic, teal scarf.
    // Over the stone, at the top of the jump.
    const QPointF hip = at(0.57, 0.36);
    const auto limb = [&](QPointF a, QPointF b, double width, const QColor& c) {
        p.setPen(QPen(ink, width + 2.0 * std::max(1.0, u * 0.5), Qt::SolidLine, Qt::RoundCap));
        p.drawLine(a, b);
        p.setPen(QPen(c, width, Qt::SolidLine, Qt::RoundCap));
        p.drawLine(a, b);
    };
    const QColor trousers(0x3c, 0x4c, 0x70);
    limb(hip, hip + QPointF(-3 * u, 4 * u), 1.6 * u, trousers);
    limb(hip + QPointF(-3 * u, 4 * u), hip + QPointF(-8 * u, 3 * u), 1.4 * u, trousers);
    limb(hip, hip + QPointF(4 * u, 2 * u), 1.6 * u, trousers);
    limb(hip + QPointF(4 * u, 2 * u), hip + QPointF(4 * u, 7 * u), 1.4 * u, trousers);
    const QPointF shoulder = hip + QPointF(1.5 * u, -6 * u);
    limb(shoulder, shoulder + QPointF(-8 * u, -1 * u), 1.4 * u, QColor(0x1c, 0xc8, 0xb4));
    limb(hip, shoulder, 3.4 * u, QColor(0xf2, 0x8a, 0x22));
    limb(shoulder, shoulder + QPointF(4 * u, -5 * u), 1.2 * u, QColor(0xf2, 0xc4, 0x90));
    p.setPen(QPen(ink, std::max(1.0, u * 0.5)));
    p.setBrush(QColor(0xf2, 0xc4, 0x90));
    p.drawEllipse(shoulder + QPointF(0.8 * u, -2.6 * u), 2.0 * u, 2.0 * u);
    p.restore();
}

void laneTile(QPainter& p, const QRectF& r)
{
    // The same dawn as Ruin Runner, seen from behind the runner: three lanes
    // running into the ruins, a carved block in one and coins in another.
    QPainterPath frame;
    frame.addRoundedRect(r, 8, 8);
    QLinearGradient sky(r.topLeft(), r.bottomLeft());
    sky.setColorAt(0, QColor(0x1d, 0x2c, 0x4a));
    sky.setColorAt(0.38, QColor(0xc9, 0x9c, 0x7a));
    sky.setColorAt(0.39, QColor(0x2c, 0x4c, 0x2a));
    sky.setColorAt(1.0, QColor(0x16, 0x2a, 0x14));
    p.fillPath(frame, sky);
    p.save();
    p.setClipPath(frame);

    const double w = r.width();
    const double h = r.height();
    const auto at = [&](double x, double y) { return QPointF(r.left() + w * x, r.top() + h * y); };
    const double u = w * 0.026;
    const QColor ink(0x14, 0x0c, 0x06);
    // Across -1..1 at the near edge, `depth` 0 near to 1 at the horizon.
    const auto onPath = [&](double across, double depth) {
        const double narrow = 1.0 - 0.9 * depth;
        return at(0.5 + across * 0.46 * narrow, 0.98 - 0.6 * depth);
    };

    // The temple ahead.
    p.setPen(Qt::NoPen);
    p.setBrush(QColor(0x6a, 0x6a, 0x72));
    for (int i = 0; i < 3; ++i)
        p.drawRect(QRectF(at(0.40 + 0.03 * i, 0.38 - 0.05 * (i + 1)), QSizeF(w * (0.20 - 0.06 * i), h * 0.05)));

    // The path and its lanes.
    p.setBrush(QColor(0xc9, 0xa8, 0x6a));
    p.drawPolygon(QPolygonF({ onPath(-1, 0), onPath(1, 0), onPath(1, 1), onPath(-1, 1) }));
    p.setPen(QPen(QColor(0x6a, 0x50, 0x30), std::max(1.0, u * 0.5)));
    p.drawLine(onPath(-1.0 / 3.0, 0), onPath(-1.0 / 3.0, 1));
    p.drawLine(onPath(1.0 / 3.0, 0), onPath(1.0 / 3.0, 1));

    // A carved block in the right lane.
    const QPointF b0 = onPath(0.42, 0.45);
    const QPointF b1 = onPath(0.9, 0.45);
    const double bh = (b1.x() - b0.x()) * 1.4;
    p.setPen(QPen(ink, std::max(1.0, u * 0.5)));
    p.setBrush(QColor(0xa6, 0xb4, 0xbe));
    p.drawRect(QRectF(b0.x(), b0.y() - bh, b1.x() - b0.x(), bh));
    p.setBrush(QColor(0x5c, 0xa0, 0x3a));
    p.drawRect(QRectF(b0.x(), b0.y() - bh - u, b1.x() - b0.x(), u));

    // Coins down the left lane.
    p.setBrush(QColor(0xff, 0xd0, 0x3a));
    for (int i = 0; i < 4; ++i) {
        const double depth = 0.15 + 0.15 * i;
        const double size = u * 1.3 * (1.0 - 0.8 * depth);
        p.drawEllipse(onPath(-2.0 / 3.0, depth) - QPointF(0, size * 2), size, size);
    }

    // The runner from behind, in the middle lane: legs, orange tunic, teal
    // scarf, dark hair.
    const QPointF feet = onPath(0, 0.06);
    const auto limb = [&](QPointF a, QPointF b, double width, const QColor& c) {
        p.setPen(QPen(ink, width + 2.0 * std::max(1.0, u * 0.5), Qt::SolidLine, Qt::RoundCap));
        p.drawLine(a, b);
        p.setPen(QPen(c, width, Qt::SolidLine, Qt::RoundCap));
        p.drawLine(a, b);
    };
    const QColor trousers(0x3c, 0x4c, 0x70);
    const QPointF hip = feet - QPointF(0, 8 * u);
    limb(hip + QPointF(-1.2 * u, 0), feet + QPointF(-1.6 * u, 0), 1.8 * u, trousers);
    limb(hip + QPointF(1.2 * u, 0), feet + QPointF(1.6 * u, -3 * u), 1.8 * u, trousers);
    const QPointF shoulder = hip - QPointF(0, 6 * u);
    limb(shoulder + QPointF(-2.4 * u, 0), hip + QPointF(-3.4 * u, -1 * u), 1.2 * u, QColor(0xf2, 0xc4, 0x90));
    limb(shoulder + QPointF(2.4 * u, 0), hip + QPointF(3.4 * u, -2 * u), 1.2 * u, QColor(0xf2, 0xc4, 0x90));
    limb(hip, shoulder, 4.6 * u, QColor(0xf2, 0x8a, 0x22));
    limb(shoulder + QPointF(-2 * u, 0), shoulder + QPointF(2 * u, 0), 1.2 * u, QColor(0x1c, 0xc8, 0xb4));
    p.setPen(QPen(ink, std::max(1.0, u * 0.5)));
    p.setBrush(QColor(0x3a, 0x24, 0x18));
    p.drawEllipse(shoulder - QPointF(0, 2.4 * u), 1.9 * u, 2.0 * u);
    p.restore();
}

} // namespace hubtiles
