#pragma once

#include <QPainter>
#include <QRectF>
#include <QString>

#include <functional>
#include <vector>

class QTimer;
class QWidget;

// The two small touches every board, puzzle and card game shares (GHUB-0449):
// a piece settles as it lands, squashing and coming back, and a glint crosses
// a place where something went well. The Effects setting scales both, and with
// it Off neither plays.
//
// Purely a picture over a board that is already right. Nothing waits for one,
// so none can hold up a press. A place is a key the game picks, and `place`
// says where that key lies NOW, so a resize mid-way strands nothing. A game
// calls clear() whenever the position is replaced (undo, new game, restore)
// or the hub leaves it. The timer runs only while something plays, and each
// tick repaints only the places that change.
class Settle
{
public:
    using Place = std::function<QRectF(int key)>;

    // `roundness` is a glint's corner radius as a share of half its shorter
    // side: 0 for a square, 1 for a disc.
    Settle(QWidget* owner, Place place, double roundness = 0.0);

    static constexpr double kLandSeconds = 0.22;
    static constexpr double kGlintSeconds = 0.45;

    // Something lands on `key`, `after` seconds from now.
    void land(int key, double after = 0.0);
    // A glint crosses `key`, `after` seconds from now.
    void glint(int key, double after = 0.0, double seconds = kGlintSeconds);

    // What was still waiting starts now: the slide it waited for was cut short.
    void hurry();
    // Whatever `key` was playing stops: what stood there has gone.
    void drop(int key);
    void clear();

    bool playing() const { return !m_beats.empty(); }
    // For a test: how many of each are waiting or playing.
    int landings() const;
    int glints() const;

    // How large to draw what stands on `key` this frame: 1 when it is still.
    double scaleAt(int key) const;
    // `box` at that size, about its own centre.
    QRectF settled(const QRectF& box, int key) const;
    void paintGlints(QPainter& p) const;
    // Text in `box`, drawn at the size settled() gave that box. The painter is
    // scaled, not the font, so a letter keeps its shape through the squash.
    static void drawTextSettled(QPainter& p, const QRectF& box, const QRectF& settled, int flags, const QString& text);

    // One glint, `t` of the way across `r` (0 to 1).
    static void paintGlint(QPainter& p, const QRectF& r, double t, double roundness = 0.0);

private:
    struct Beat {
        int key = 0;
        bool glint = false;
        double wait = 0.0;    // seconds until it starts
        double seconds = 0.0; // how long it plays
        double done = 0.0;    // 0 to 1
    };
    void add(const Beat& beat);
    void tick();
    void repaint(int key) const;

    QWidget* m_owner;
    Place m_place;
    double m_roundness;
    QTimer* m_timer = nullptr;
    std::vector<Beat> m_beats;
};
