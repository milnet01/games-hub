#pragma once

#include "gameview.h"
#include "settle.h"
#include "mahjongboard.h"

#include <QRegion>

class QActionGroup;
#include <QTimer>

#include <array>
#include <optional>
#include <random>
#include <vector>

// Mahjong solitaire (GHUB-0238): clear a heap of 144 tiles by taking free
// pairs that match. Every deal can be cleared; a hint, an undo and a shuffle
// for when no pair is free.
class MahjongView : public GameView
{
    Q_OBJECT

public:
    explicit MahjongView(QWidget* parent = nullptr);

    QList<QAction*> gameActions() override { return m_actions; }
    QString rulesText() const override;
    // Tiles, not cards, said rather than inherited.
    double smallestCardWidth() const override { return 0.0; }
    // A taken pair fading out, and the hint's glow, both run on a QTimer.
    void deactivate() override;
    QByteArray saveState() const override;
    bool restoreState(const QByteArray& blob) override;
    // A taken pair still fading out.
    bool hasPendingAnimation() const override { return !m_fades.empty() || m_settle.playing(); }
    // GHUB-0449: what is settling or glinting, for a test.
    const Settle& settleForTest() const { return m_settle; }
    // Under the legibility switch the plate carries the sentence and the
    // counts, and the line under the heap gives way to it, so large play does
    // not cost the tiles their height.
    QString captionText() const override;
    // For --shot: takes `turns` pairs, the hint's choice each time, at once
    // and silently, so a picture can show a heap part-cleared.
    bool advanceForShot(int turns) override;
    // Every tile in the heap is this wide. Large play holds it to
    // mahjong::kTileMinWidth (GHUB-0248).
    double smallestTileWidth() const { return tileWidth(); }
    // Sized so large play's tiles clear mahjong::kTileMinWidth.
    QSize minimumSizeHint() const override;

protected:
    void paintEvent(QPaintEvent* event) override;
    void mousePressEvent(QMouseEvent* event) override;
    // Arrow keys move between free tiles; Space or Return picks the one under
    // the cursor; Escape puts a picked tile down; H hints; S shuffles.
    void keyPressEvent(QKeyEvent* event) override;
    QSize sizeHint() const override { return { 1100, 760 }; }

    // Protected so a test can click a tile and read the cursor without its
    // own copy of the geometry (the reason ReversiView gives).
    QRectF faceRect(int slot) const;
    // Every pixel a tile can mark: its face and depth, the shadow it casts,
    // the height a taken tile lifts to as it fades, and the hint's glow.
    QRectF tileInk(int slot) const;
    // What one animation tick repaints: the fading and hinted tiles, not the
    // heap (GHUB-0345). Protected so the tests can check it covers the change.
    QRegion animatedRegion() const;
    int cursorSlot() const { return m_cursor; }
    int pickedSlot() const { return m_picked; }
    const mahjong::Board& board() const { return m_board; }

private:
    void buildActions();
    void newGame();
    void undo();
    void showHint();
    void shuffle();
    // The one place a press on a tile is handled, for the click and the keys.
    // Both callers start a new game first once the game is won, so this
    // never sees a won board.
    void pressAt(int slot);
    // Removes a matched pair. animate false (the shot path) also skips the
    // take and win sounds, not only the fade.
    void take(int a, int b, bool animate = true);
    void refresh();
    void step();
    void settleCursor();
    void stepCursor(int dx, int dy);
    void setDimHeld(bool dim);
    // GHUB-0442: picks the heap's shape and deals a new heap in it.
    void setShape(mahjong::HeapShape shape);
    // Makes `shape` the one the toolbar shows and the setting keeps.
    void keepShape(mahjong::HeapShape shape);

    // The sentence under the heap: what to do next, or why a press did nothing.
    QString boardSentence() const;
    QString noPairSentence() const;
    double tileWidth() const;
    // One depth step of the heap, as a fraction of a tile width; tileWidth()
    // sizes the heap with the same ratio.
    static constexpr double kDepthRatio = 0.11;
    double depth() const { return tileWidth() * kDepthRatio; }
    QPointF origin() const;
    QRectF sentenceRect() const;
    int slotAt(QPointF pos) const;
    void paintTile(QPainter& p, int slot, mahjong::Face face, double alpha, double lift) const;

    QList<QAction*> m_actions;
    QAction* m_undoAction = nullptr;
    QAction* m_dimAction = nullptr;
    QActionGroup* m_shapeGroup = nullptr;
    // The shape the next heap is dealt in. Stored.
    mahjong::HeapShape m_shape = mahjong::HeapShape::Steps;

    mahjong::Board m_board;
    std::vector<std::array<mahjong::Face, mahjong::kTiles>> m_history;
    std::mt19937 m_rng;

    int m_picked = -1;
    int m_cursor = -1;
    QString m_message;
    QString m_counts;
    bool m_won = false;
    bool m_resumed = false;
    // Held tiles drawn a shade darker, so the free ones stand out. Stored.
    bool m_dimHeld = true;

    // A hinted pair glows for a while. Stepped, never clocked.
    std::optional<mahjong::Pair> m_hint;
    double m_hintLeftMs = 0.0;

    // A taken pair lifts and fades where it lay, 0 to 1.
    struct Fade {
        int slot;
        mahjong::Face face;
        double done;
    };
    std::vector<Fade> m_fades;
    // A tile settles as it is picked, keyed by its slot (GHUB-0449).
    Settle m_settle { this, [this](int slot) { return tileInk(slot); } };
    QTimer* m_timer = nullptr;
};
