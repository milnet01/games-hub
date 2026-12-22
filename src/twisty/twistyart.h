#pragma once

#include "twistypuzzle.h"

#include <QColor>
#include <QPointF>
#include <QPolygonF>
#include <QRectF>
#include <QString>

#include <vector>

class QPainter;

// Drawing Twisty Cube (GHUB-0253): the colours, the mark each colour carries,
// and the puzzle itself in 3D with QPainter. Shared by the game and its tile.
namespace twisty {

// Every colour carries a mark of its own, so a face can be told apart without
// judging colour alone (owner's ask). A colour keeps its mark on every shape.
enum class Mark { Circle, Square, Triangle, Plus, Diamond, Star, Ring, Heart, Cross, Hexagon, Bars, Drop, Count };

struct Paint {
    QColor fill;
    QColor ink; // the mark's colour: dark on a light sticker, white on a dark one
    Mark mark = Mark::Circle;
};

// The colour a face of `shape` starts in.
const Paint& paintFor(Shape shape, int face);

// Where the eye is. The puzzle sits at the origin; the view turns it by
// `yaw` about the vertical and then tips it by `pitch` towards the viewer.
struct Camera {
    double yaw = -35.0;  // degrees
    double pitch = 28.0; // degrees
    QPointF centre;
    double scale = 100.0;   // pixels per puzzle unit at the centre's depth
    double distance = 10.0; // eye to centre, in puzzle units

    Vec3 toCamera(const Vec3& world) const;
    Vec3 eye() const;    // in world space
    Vec3 up() const;     // the screen's up, in world space
    QPointF project(const Vec3& world) const;

    // Sized so the whole of `puzzle` fits `area` at any orientation.
    static Camera fitting(const Puzzle& puzzle, const QRectF& area, double yaw, double pitch);
};

// A layer part-way through a turn.
struct Spin {
    int layer = -1;
    double angle = 0.0; // radians, the right-hand rule about the layer's axis
};

// What one paint put on screen, so a click can be traced back to a sticker.
struct Drawn {
    std::vector<QPolygonF> outline; // per sticker, in screen pixels
    std::vector<bool> facing;       // per sticker: facing the eye, so seen
};

// Paints the puzzle. `cursor` is a sticker to frame in gold, or -1. `marks`
// is false only where the stickers are too small for a mark to be anything
// but a speck: the hub's tile.
void paintPuzzle(QPainter& p, const Puzzle& puzzle, const Camera& camera, Spin spin,
                 int cursor, bool legible, Drawn* drawn = nullptr, bool marks = true);

// The puzzle's soft shadow on a floor just below it, shaped by its outline.
void paintShadow(QPainter& p, const Puzzle& puzzle, const Camera& camera);

// An arrow the way a layer of a cube turns (GHUB-0448), in screen pixels. It lies
// along the edge of the layer on the faces that can be seen, so it shows even
// when the side being turned faces away, and dragging along it makes the turn.
// Looking square on at a layer behind the cube nothing of it can be seen; there
// it curves round the outside, and `onPuzzle` is false.
struct TurnArrow {
    QPolygonF outline;
    QPointF from; // on the first sticker it crosses
    QPointF towards; // a little further along
    bool onPuzzle = true;
};
TurnArrow turnArrow(const Puzzle& cube, const Camera& camera, Move move);
void paintTurnArrow(QPainter& p, const TurnArrow& arrow);
// A bright frame round some stickers, those of them that can be seen.
void paintPieceRing(QPainter& p, const Puzzle& puzzle, const Camera& camera, const std::vector<int>& stickers);

// The hub's tile: a 3x3 cube part-way through a turn.
void paintTile(QPainter& p, const QRectF& r);

} // namespace twisty
