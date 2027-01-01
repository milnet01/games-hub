#pragma once

#include "dealseed.h"
#include "gameview.h"
#include "runner/runnerart.h"
#include "runner/runnerchrome.h"
#include "runner/runnercourse.h"

#include <QColor>
#include <QFutureWatcher>
#include <QImage>
#include <QPoint>
#include <QPointF>

#include <array>
#include <random>
#include <vector>

class QPainter;
class FramePacer;

// Ruin Runner: run through the jungle ruins, jumping and ducking, for a high
// score. Draws RunnerCourse and feeds it input; every rule lives in the course.
class RunnerView : public GameView
{
    Q_OBJECT

public:
    explicit RunnerView(QWidget* parent = nullptr);
    ~RunnerView() override;

    QList<QAction*> gameActions() override { return m_actions; }
    // How to play, as the hub's Help window shows it (GHUB-0016).
    QString rulesText() const override;
    // No cards on this course.
    double smallestCardWidth() const override { return 0.0; }
    void activate() override;
    // A pause, not a stop: activate() picks the run back up, unless the
    // player had paused it themselves. Lets go of the art (GHUB-0057).
    void deactivate() override;
    // Whether any of the art deactivate() lets go of is held, for the check.
    bool holdsArt() const { return !m_scene.isNull() || !m_looks[0].sky.isNull(); }
    // --shot: runs `turns` seconds with RunnerCourse::pilot() at the keys,
    // synchronously and silently, and leaves no effect in the air.
    bool advanceForShot(int turns) override;

    // Runs `seconds` with nobody at the keys, straight through the course and
    // readEvents() rather than the clock's tick(), so a test can reach the
    // end of a run without waiting.
    void runUnattendedForTest(double seconds);
    // One frame of the clock's own tick, for a check.
    void tickForTest(double seconds) { tick(seconds); }

    // The saved table, best first, at most kTableSize long. The view from
    // behind (LaneView) shares it. Runs at the Relaxed pace (GHUB-0424) keep
    // a table of their own, so they never compete with full-pace runs.
    static QList<int> highScores(bool relaxed = false);
    // The number a pit's scenery (rock edges, roots) is drawn from: a world
    // position, so it stays put while the pit scrolls (GHUB-0320).
    static long long pitSceneryKey(double obstacleX, double distance);
    // Enters a finished run's score in the table. Returns where it landed,
    // or -1 if it missed the table or the write failed.
    // `store` false (a --shot run) fills `table` and the rank but writes nothing.
    // `relaxed` picks the Relaxed pace's table.
    static int recordScore(int score, bool store = true, QList<int>* table = nullptr, bool relaxed = false);
    // Whether the player chose the Relaxed pace, kept in the settings and
    // shared by both runners.
    static bool relaxedPace();
    static void setRelaxedPace(bool relaxed);
    // How many goals (GHUB-0421) have been met over all runs of both
    // runners, kept in the settings; it sets how big the next goals are.
    static int goalsMet();
    static void addGoalsMet(int count);
    // The gems found (GHUB-0425) over all runs of both runners, kept in the
    // settings: one bit a season and shape, bit season * kGemShapes + shape.
    static unsigned gemsFound();
    // Keeps a gem of `shape` found in `season`. Returns whether it is new.
    static bool keepGem(Biomes::Look season, int shape);
    // The bits of gemsFound() for one season, bit 0 for shape 0.
    static unsigned gemsIn(unsigned found, Biomes::Look season);
    static constexpr int kTableSize = RunnerChrome::kTableSize;
    // Hands memory the program has freed back to the system, where the C
    // library would otherwise keep it. Both runners call it on leaving.
    static void giveBackFreedMemory();

    const RunnerCourse& course() const { return m_course; }

    // Where the score plate and the start card sit, in widget pixels, so a
    // test can check that the card does not cover the plate (GHUB-0416).
    QRectF scorePlaqueRect() const;
    QRectF readyPanelRect() const;
    // Where the end-of-run summary sits, in widget pixels (GHUB-0421).
    QRectF summaryRect() const;

    // This run's three goals (GHUB-0421), and a seam to set them.
    const RunGoals& goals() const { return m_goals; }
    RunGoals& goalsForTest() { return m_goals; }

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

    // Course units -> widget pixels.
    double scale() const;
    QRectF courseRect() const;

    // What the art is painted for at this size (GHUB-0262).
    RunnerArt::Viewport artFrame() const;
    // Everything on the course but its words, in scene pixels. Run in bands
    // at once, so it reads members and writes nothing.
    void paintScene(QPainter& q, QPoint shake) const;
    void paintPits(QPainter& p) const;
    // GHUB-0487: cracked slabs over a crumbling floor, and rolling boulders.
    void paintCrumbles(QPainter& p) const;
    void paintBoulders(QPainter& p) const;
    // Floating stone ledges (GHUB-0491), with their shadows on the ground.
    void paintLedges(QPainter& p) const;
    void paintCoins(QPainter& p) const;
    void paintPickups(QPainter& p) const;
    // The gems still on the course (GHUB-0425).
    void paintGems(QPainter& p) const;
    void paintRunner(QPainter& p) const;
    // The shield's bubble round the runner, while one is on.
    void paintShield(QPainter& p) const;
    void paintAir(QPainter& p) const;
    void paintWarnings(QPainter& p) const;
    void paintEffects(QPainter& p) const;
    // Near the top pace, thin light streaks rush past (GHUB-0422).
    void paintStreaks(QPainter& p) const;
    void paintPopups(QPainter& p) const;
    void paintHud(QPainter& p) const;
    void paintOverlay(QPainter& p) const;
    void paintPanel(QPainter& p, const QRectF& r) const;
    QFont courseFont(double units, bool bold = true) const;
    double outlineWidth() const;
    // The top line of the score strip.
    QRectF hudStripRect() const;
    // A message box `heightUnits` tall, right of the runner.
    QRectF panelRect(double heightUnits) const;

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

    RunnerCourse m_course;

    bool m_active = false;
    bool m_duckKey = false;
    bool m_duckButton = false;

    // The game over has been recorded in the table.
    bool m_recorded = false;
    // Where this run's score landed in the table, or -1.
    int m_rank = -1;
    // highScores() as last read, so painting never reads the settings.
    QList<int> m_table;

    // Presentation only: none of this changes what happens in the run.
    using Particle = RunnerChrome::Particle; // course units
    using Popup = RunnerChrome::Popup;
    std::vector<Particle> m_particles;
    std::vector<Popup> m_popups;
    // The scatter of particles. From dealSeed() like every other random
    // thing here, so --seed pins it too.
    std::mt19937 m_fx { dealSeed() };

    double m_time = 0.0;
    double m_shake = 0.0;
    double m_flash = 0.0;
    // Seconds a knock still holds the picture, and the run with it.
    double m_hitStop = 0.0;
    // Seconds since a banner went up, and what it says.
    double m_bannerAge = 10.0;
    double m_seasonAge = 10.0;
    QString m_banner;
    QString m_statusShown;

    // Seconds since the runner last landed, for the squash as it does.
    double m_landAge = 10.0;
    // The stride last kicked up dust.
    long long m_stride = 0;

    // The art for this size, and the picture the course is painted into,
    // no sharper than kSceneScaleCap (runnerview.cpp) however large the window.
    // One set a season (GHUB-0260), the jungle first; the obstacles, motes
    // and shadows are the jungle set's.
    std::array<RunnerArt::Layers, Biomes::kLooks> m_looks;
    // The season the banner last named.
    Biomes::Look m_lookShown = Biomes::Look::Jungle;
    // The other seasons' art is coloured in the background once the
    // jungle's is painted, so a new window size never waits for it; until
    // it is ready, every season shows the jungle's.
    using Seasons = std::array<RunnerArt::Layers, Biomes::kLooks - 1>;
    QFutureWatcher<Seasons> m_dressing;
    bool m_seasonsReady = false;
    const RunnerArt::Layers& looks(Biomes::Look look) const;
    // Lets go of the art and the scene picture; the next paint makes them again.
    void releaseArt();
    QImage m_scene;
};
