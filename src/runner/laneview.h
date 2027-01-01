#pragma once

#include "dealseed.h"
#include "gameview.h"
#include "runner/biomes.h"
#include "runner/lanecourse.h"
#include "runner/runnerchrome.h"

#include <QColor>
#include <QFuture>
#include <QFutureWatcher>
#include <QImage>
#include <QPointF>
#include <QTimer>

#include <array>
#include <random>
#include <vector>

class QPainter;
class FramePacer;

// Ruin Runner Lanes (GHUB-0241): Ruin Runner seen from behind, three lanes
// into the screen. Draws LaneCourse in a faked perspective and feeds it
// input; every rule lives in the course. Shares Ruin Runner's table of best
// scores. The painted art is in laneart.*.
class LaneView : public GameView
{
    Q_OBJECT

public:
    explicit LaneView(QWidget* parent = nullptr);
    ~LaneView() override;

    QList<QAction*> gameActions() override { return m_actions; }
    QString rulesText() const override;
    double smallestCardWidth() const override { return 0.0; }
    void activate() override;
    // A pause, not a stop: activate() picks the run back up, unless the
    // player had paused it themselves. Lets go of the art (GHUB-0057).
    void deactivate() override;
    // Whether any of the art deactivate() lets go of is held, for the check.
    bool holdsArt() const { return !m_scene.isNull() || !m_sceneSky[0].isNull() || !m_backdrop[0].empty(); }
    // --shot: runs `turns` seconds with LaneCourse::pilot() at the keys,
    // synchronously and silently, and leaves no effect in the air.
    bool advanceForShot(int turns) override;

    // Runs `seconds` with nobody at the keys, through the same path the
    // clock takes, so a test can reach the end of a run without waiting.
    void runUnattendedForTest(double seconds);
    // One frame of the clock's own tick, for a check.
    void tickForTest(double seconds) { tick(seconds); }
    // Whether a season recolouring job has been submitted.
    bool dressingStartedForTest() const { return m_dressing.future().isValid(); }

    const LaneCourse& course() const { return m_course; }

    // Where the score plate and the start card sit, in widget pixels, so a
    // test can check that the card does not cover the plate (GHUB-0317).
    QRectF scorePlaqueRect() const;
    QRectF readyPanelRect() const;
    // Where the end-of-run summary sits, in widget pixels (GHUB-0421).
    QRectF summaryRect() const;

    // This run's three goals (GHUB-0421), and a seam to set them.
    const RunGoals& goals() const { return m_goals; }
    RunGoals& goalsForTest() { return m_goals; }

    // What a lane sign says about the next row: nothing in the lane, jump,
    // slide, or go round.
    enum class Sign { None, Jump, Slide, GoRound };
    // The signs for the next row or high trunk, left lane first.
    std::array<Sign, LaneCourse::kLanes> signs() const;

protected:
    void paintEvent(QPaintEvent* event) override;
    void resizeEvent(QResizeEvent* event) override;
    void keyPressEvent(QKeyEvent* event) override;
    void keyReleaseEvent(QKeyEvent* event) override;
    void mousePressEvent(QMouseEvent* event) override;
    void mouseReleaseEvent(QMouseEvent* event) override;
    void focusOutEvent(QFocusEvent* event) override;
    QSize sizeHint() const override { return { 900, 560 }; }
    QSize minimumSizeHint() const override { return { 480, 320 }; }

private:
    void buildActions();
    void newGame();
    void tick(double dt);
    void runClock();
    void refresh();
    void gameOver();
    // The player pressed the Relaxed pace button: keeps the choice and says
    // when it takes effect.
    void choosePace(bool relaxed);
    // Takes up the stored choice, which the other runner may have changed.
    void followStoredPace();
    // Brings the goals up to the run, and cheers each one met.
    void followGoals();
    // The start card's height in view units, line by line.
    double readyUnits() const;
    void readEvents();
    void releaseKeys();
    void burst(QPointF at, const QColor& colour, int count, double speed, double lift);
    void scatterLeaves();

    // The canvas: a fixed 640 x 360 drawing, scaled to the widget.
    double scale() const;
    QRectF canvasRect() const;
    // The window pixels the scene image wholly covers, once m_scene and
    // m_scenePixels are set for this size.
    QRect sceneCovered() const;
    // A point on the course, in metres (across, up, ahead of the runner),
    // to the canvas. The camera sits behind and above the runner.
    QPointF project(double across, double up, double ahead) const;
    // Canvas units a metre is drawn at, that far ahead.
    static double sizeAt(double ahead);
    // The middle of a lane, in metres across.
    static double laneX(double lane);
    // How much of a thing that far off shows through the haze: 0 to 1.
    static double clearness(double ahead);

    void buildLayers();
    void dressLayers();
    void paintGround(QPainter& p) const;
    void paintPit(QPainter& p, const LaneCourse::Obstacle& o) const;
    void paintWorld(QPainter& p) const;
    void paintObstacle(QPainter& p, const LaneCourse::Obstacle& o, double floor = 0.0) const;
    // A raised stone dais in one lane (GHUB-0491).
    void paintLedge(QPainter& p, const LaneCourse::Ledge& l) const;
    void paintCoin(QPainter& p, const LaneCourse::Coin& c) const;
    void paintPickup(QPainter& p, const LaneCourse::Pickup& u) const;
    // An obstacle's gem, still on the course (GHUB-0425).
    void paintGem(QPainter& p, const LaneCourse::Obstacle& o) const;
    void paintRunner(QPainter& p) const;
    // The shield's bubble round the runner, while one is on.
    void paintShield(QPainter& p) const;
    // How far a magnet has carried a coin to the runner, eased: 0 to 1.
    static double pulled(const LaneCourse::Coin& c) { return c.pull * c.pull * (3.0 - 2.0 * c.pull); }
    void paintLeaves(QPainter& p) const;
    // What drifts in the air, by season (GHUB-0260, GHUB-0262): motes, leaves,
    // snow or dust.
    void paintAir(QPainter& p) const;
    void paintEffects(QPainter& p) const;
    // Near the top pace, thin light streaks rush past (GHUB-0422).
    void paintStreaks(QPainter& p) const;
    void paintPopups(QPainter& p) const;
    void paintSigns(QPainter& p) const;
    static void paintSign(QPainter& p, QPointF centre, double radius, Sign sign, double outline);
    void paintHud(QPainter& p) const;
    void paintOverlay(QPainter& p) const;
    void paintPanel(QPainter& p, const QRectF& r) const;
    // A panel in the sky, `heightUnits` tall, its middle `centre` units down.
    QRectF panelRect(double heightUnits, double centre = 150.0) const;
    // The score plate: the hearts' row's height, plus the metres line when
    // the run has begun.
    QRectF hudStripRect() const;
    QFont canvasFont(double units, bool bold = true) const;
    double outlineWidth() const;

    QList<QAction*> m_actions;
    QAction* m_pause = nullptr;
    // This run's goals, picked afresh by newGame() from their own sequence;
    // the goals met over all runs before this one; and the best score
    // before this run, for the summary.
    RunGoals m_goals;
    std::mt19937 m_goalRng { dealSeed() };
    int m_goalsMetBefore = 0;
    int m_bestBefore = 0;
    // RunnerView::gemsFound() as last read, so painting never reads the
    // settings (GHUB-0425).
    unsigned m_gems = 0;
    // Shows a gem found in the run: keeps it, and says so.
    void foundGem(int shape);
    // The Relaxed pace (GHUB-0424), checked when chosen.
    QAction* m_relaxed = nullptr;
    // The run moves on by wall time, one frame at a time (GHUB-0258,
    // GHUB-0261).
    FramePacer* m_pacer = nullptr;
    // Set by advanceForShot: the run stays at the moment photographed.
    bool m_heldForShot = false;

    LaneCourse m_course;

    bool m_active = false;
    bool m_slideKey = false;
    bool m_slideButton = false;

    bool m_recorded = false;
    int m_rank = -1;
    QList<int> m_table;

    // Presentation only: none of this changes what happens in the run.
    using Particle = RunnerChrome::Particle; // canvas units
    using Popup = RunnerChrome::Popup;
    // A leaf drifting down through the picture.
    struct Leaf {
        QPointF at;
        double angle = 0.0;
        double spin = 0.0;
        double fall = 0.0;
        double sway = 0.0;
    };
    std::vector<Particle> m_particles;
    std::vector<Popup> m_popups;
    std::vector<Leaf> m_leaves;
    std::mt19937 m_fx { dealSeed() };

    double m_time = 0.0;
    double m_shake = 0.0;
    double m_flash = 0.0;
    // Seconds a knock still holds the picture, and the run with it.
    double m_hitStop = 0.0;
    // The camera follows the runner across, part of the way, smoothly.
    double m_cameraX = 0.0;
    // Where the runner's stride was last frame, to raise dust as a foot lands.
    double m_stride = 0.0;
    double m_bannerAge = 10.0;
    double m_seasonAge = 10.0;
    // Seconds since the runner last landed, for the squash as it does.
    double m_landAge = 10.0;
    QString m_banner;
    QString m_statusShown;

    // The play is painted into m_scene, at m_scenePixels to a canvas unit,
    // then stretched over the canvas: capped, so a 4K window costs no more
    // to paint than a 1080p one (GHUB-0258).
    QImage m_scene;
    double m_scenePixels = 1.0;
    // Painted once per size, one a season, the jungle first (GHUB-0260):
    // the sky the window shows beyond the canvas, and the scene's own sky
    // behind and light and leaves over. The window's sky is painted only in
    // the strips beyond the scene, one image a strip of m_margins: a
    // whole-window image a season was four 33 MB images at 4K, of which
    // only the edges ever showed (GHUB-0347).
    std::vector<QRect> m_margins;
    std::array<std::vector<QImage>, Biomes::kLooks> m_backdrop;
    QSize m_backdropFor;
    QRectF m_backdropCanvas;
    std::array<QImage, Biomes::kLooks> m_sceneSky;
    std::array<QImage, Biomes::kLooks> m_sceneOverlay;
    // A soft dot, for what drifts in the air.
    QImage m_mote;
    // The season the banner last named.
    Biomes::Look m_lookShown = Biomes::Look::Jungle;
    // Makes the seasons' art in the background when the game opens, so no
    // frame waits for it.
    QFuture<void> m_warm;
    // The sky, backdrop and overlay of the other seasons are coloured in the
    // background once the jungle's are painted, so a new window size never
    // waits for them; until they are ready, every season shows the jungle's.
    // Numbered, so a result is taken only for the size it was made for.
    struct Seasons {
        std::array<std::vector<QImage>, Biomes::kLooks> backdrop;
        std::array<QImage, Biomes::kLooks> sky;
        std::array<QImage, Biomes::kLooks> overlay;
        unsigned generation = 0;
    };
    // Lets go of everything above; the next paint makes it again.
    void releaseArt();
    unsigned m_dressingGeneration = 0;
    QTimer m_dressDelay;
    QFutureWatcher<Seasons> m_dressing;
    bool m_seasonsReady = false;
};
