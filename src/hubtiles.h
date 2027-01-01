#pragma once

#include <QPainter>
#include <QRectF>

// The miniature each hub tile paints of its game. Each draws into `r` and
// leaves the painter's state as it found it.
namespace hubtiles {

void chessTile(QPainter& p, const QRectF& r);
void reversiTile(QPainter& p, const QRectF& r);
void draughtsTile(QPainter& p, const QRectF& r);
void noughtsTile(QPainter& p, const QRectF& r);
void seaBattleTile(QPainter& p, const QRectF& r);
void minesweeperTile(QPainter& p, const QRectF& r);
void klondikeTile(QPainter& p, const QRectF& r);
void spiderTile(QPainter& p, const QRectF& r);
void freecellTile(QPainter& p, const QRectF& r);
void pyramidTile(QPainter& p, const QRectF& r);
void sudokuTile(QPainter& p, const QRectF& r);
void mahjongTile(QPainter& p, const QRectF& r);
void heartsTile(QPainter& p, const QRectF& r);
void canastaTile(QPainter& p, const QRectF& r);
void mahjongTableTile(QPainter& p, const QRectF& r);
void snakeTile(QPainter& p, const QRectF& r);
void twenty48Tile(QPainter& p, const QRectF& r);
void pinballTile(QPainter& p, const QRectF& r);
void holdLineTile(QPainter& p, const QRectF& r);
void canopyTile(QPainter& p, const QRectF& r);
void runnerTile(QPainter& p, const QRectF& r);
void laneTile(QPainter& p, const QRectF& r);

} // namespace hubtiles
