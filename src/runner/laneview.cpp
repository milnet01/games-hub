#include "laneview.h"

#include "effects.h"
#include "legibility.h"
#include "runner/bands.h"
#include "runner/biomes.h"
#include "runner/runnerart.h"
#include "runner/runnerchrome.h"
#include "runner/framepacer.h"
#include "runner/laneart.h"
#include "runner/runnerview.h"
#include "sound.h"

#include <QFocusEvent>
#include <QKeyEvent>
#include <QLinearGradient>
#include <QMouseEvent>
#include <QPainter>
#include <QPainterPath>
#include <QRadialGradient>
#include <QSignalBlocker>
#include <QtConcurrent/QtConcurrentRun>

#include <algorithm>
#include <bit>
#include <cmath>
#include <cstdint>
#include <numbers>

// One set of gem shapes for both courses and the art that draws them.
static_assert(RunnerChrome::kGemShapes == RunnerCourse::kGemShapes
              && RunnerChrome::kGemShapes == LaneCourse::kGemShapes);

namespace {
// The sharpest the scene is painted, in pixels to a canvas unit: 1920 by
// 1080. A frame costs by the pixel, and painted at 4K one took about 50 ms.
constexpr double kSceneScaleCap = 3.0;
using Course = LaneCourse;
using LaneArt::kHaze;

// The canvas everything is drawn on, scaled to fit the widget.
constexpr double kCanvasW = 640.0;
constexpr double kCanvasH = 360.0;
// The camera: this high above the path and this far behind the runner, in
// metres, and this far from its picture plane, in canvas units. Together
// they put the runner's feet a little above the bottom of the canvas, room
// for the lane signs under them, and the far end of the course just under
// the horizon.
constexpr double kHorizon = 106.0;
constexpr double kCameraHeight = 3.4;
constexpr double kCameraBack = 7.0;
constexpr double kFocal = 432.0;
// Nothing nearer the camera than this is drawn.
constexpr double kNearest = 1.2 - kCameraBack;
// Metres between lane centres, and from the middle to a kerb's outer edge.
constexpr double kLaneWidth = 1.6;
constexpr double kPathHalf = 1.5 * kLaneWidth;
constexpr double kKerbWidth = 0.38;
constexpr double kKerbHeight = 0.2;
// Flagstones are this long along the path.
constexpr double kFlagstone = 2.2;
// The camera follows the runner across this share of the way, so a lane
// switch is felt without the path swinging about.
constexpr double kCameraFollow = 0.35;
// A row is signed this many seconds before it reaches the runner.
constexpr double kSignSeconds = 2.6;
// A coin missed is no longer drawn this far behind the runner, in metres.
constexpr double kCoinGone = -1.5;
// Metres the runner's legs swing through one radian of stride phase, so a
// footfall (dust in tick, drawn feet in paintRunner) comes every pi of phase.
constexpr double kStrideMetres = 0.9;

using namespace RunnerChrome;

// A fixed pseudo-random number in 0..1 for a piece of the course's look, so
// the same stretch looks the same every time it comes past.
double tileHash(long long tile, int salt)
{
    return fraction(std::uint32_t(std::uint64_t(tile) * 2654435761ULL) ^ (std::uint32_t(salt) * 40503U));
}

// `c` seen through `amount` of the haze, 0 to 1.
QColor hazed(const QColor& c, double amount)
{
    const double a = std::clamp(amount, 0.0, 1.0);
    return QColor::fromRgbF(float(c.redF() * (1.0 - a) + kHaze.redF() * a),
                            float(c.greenF() * (1.0 - a) + kHaze.greenF() * a),
                            float(c.blueF() * (1.0 - a) + kHaze.blueF() * a), c.alphaF());
}

QPolygonF quad(QPointF a, QPointF b, QPointF c, QPointF d)
{
    return QPolygonF({ a, b, c, d });
}

// Scenery away from the path is a little hazed even near by, more with
// distance, and lost in the haze at the far end.
double airAt(double ahead, double clear)
{
    return std::clamp(ahead / 140.0, 0.0, 0.45) + (1.0 - clear) * 0.55;
}
}

LaneView::LaneView(QWidget* parent)
    : GameView(parent)
{
    setMinimumSize(LaneView::minimumSizeHint());
    setFocusPolicy(Qt::StrongFocus);
    // Every pixel is painted on every frame, so the window's background need
    // not be filled under it first: that fill cost 2.5 to 5 ms a frame at
    // 3840x2160 (GHUB-0345). uitest's runnerViewsCoverEveryPixel holds it to that.
    setAttribute(Qt::WA_OpaquePaintEvent);

    m_pacer = new FramePacer(this, [this](double dt) { tick(dt); });
    m_dressDelay.setSingleShot(true);
    connect(&m_dressDelay, &QTimer::timeout, this, &LaneView::dressLayers);
    connect(&m_dressing, &QFutureWatcherBase::finished, this, qOverload<>(&QWidget::update));

    m_table = RunnerView::highScores();
    scatterLeaves();
    buildActions();
    newGame();
}

LaneView::~LaneView()
{
    m_warm.waitForFinished();
    m_dressing.waitForFinished();
}

void LaneView::buildActions()
{
    auto* newAction = new QAction(tr("New Game"), this);
    newAction->setShortcut(QKeySequence::New);
    connect(newAction, &QAction::triggered, this, &LaneView::newGame);
    m_actions.append(newAction);

    m_pause = new QAction(tr("Pause"), this);
    m_pause->setCheckable(true);
    // P, as in every game that pauses. Space jumps here, so it cannot pause.
    m_pause->setShortcut(QKeySequence(Qt::Key_P));
    connect(m_pause, &QAction::toggled, this, [this] {
        releaseKeys();
        runClock();
        refresh();
        update();
        setFocus();
    });
    m_actions.append(m_pause);

    // A lower top speed, kept in the settings and shared by both runners.
    m_relaxed = new QAction(tr("Relaxed pace"), this);
    m_relaxed->setCheckable(true);
    m_relaxed->setToolTip(tr("A lower top speed, with best scores of its own"));
    followStoredPace();
    connect(m_relaxed, &QAction::toggled, this, &LaneView::choosePace);
    m_actions.append(m_relaxed);
}

void LaneView::followStoredPace()
{
    const bool stored = RunnerView::relaxedPace();
    if (m_relaxed->isChecked() != stored) {
        const QSignalBlocker quiet(m_relaxed);
        m_relaxed->setChecked(stored);
    }
    m_course.setRelaxed(stored);
}

void LaneView::foundGem(int shape)
{
    // A gem belongs to the season where it was found; a --shot run keeps
    // nothing.
    const Biomes::Look season = Biomes::at(m_course.distance()).main();
    const bool fresh = !m_heldForShot && RunnerView::keepGem(season, shape);
    if (fresh)
        m_gems |= 1U << unsigned(int(season) * Course::kGemShapes + shape);
    const int have = std::popcount(RunnerView::gemsIn(m_gems, season));
    m_banner = gemFound(Biomes::name(season), have, fresh);
    m_bannerAge = 0.0;
}

void LaneView::followGoals()
{
    const auto tally = tallyOf(m_course);
    const unsigned met = m_goals.update(tally);
    if (met == 0)
        return;
    for (int i = 0; i < RunGoals::kGoals; ++i) {
        if ((met & (1U << unsigned(i))) == 0U)
            continue;
        m_banner = tr("Goal met: %1!").arg(goalText(m_goals.goals()[size_t(i)]));
        // Kept at once, so a run left unfinished still counts what it met.
        if (!m_heldForShot)
            RunnerView::addGoalsMet(1);
    }
    if (m_goals.renew(tally, m_goalRng)) {
        m_course.completedGoals();
        // The base rise takes the place of the last goal's banner.
        m_banner = tr("All three met! Base x%1").arg(m_course.perks().base());
    }
    m_bannerAge = 0.0;
    if (!m_heldForShot)
        Sound::instance().play(Sound::kWin);
}

void LaneView::choosePace(bool relaxed)
{
    RunnerView::setRelaxedPace(relaxed);
    m_course.setRelaxed(relaxed);
    if (m_course.phase() == Course::Phase::Ready && !m_heldForShot)
        m_table = RunnerView::highScores(relaxed);
    // A run keeps the pace it began with, so the banner says when this one
    // takes effect.
    if (m_course.relaxed() == relaxed)
        m_banner = relaxed ? tr("Relaxed pace") : tr("Full pace");
    else
        m_banner = relaxed ? tr("Relaxed pace from the next run") : tr("Full pace from the next run");
    m_bannerAge = 0.0;
    refresh();
    update();
    setFocus();
}

void LaneView::newGame()
{
    m_course.newGame();
    m_course.takeEvents();
    // Three goals afresh, sized by the goals met over all runs so far.
    m_goalsMetBefore = RunnerView::goalsMet();
    m_gems = RunnerView::gemsFound();
    m_goals.pick(RunGoals::levelFor(m_goalsMetBefore), m_goalRng);
    // The other game may have set a record while this one sat unused (the
    // two Ruin Runners share a table).
    if (!m_heldForShot)
        m_table = RunnerView::highScores(m_course.relaxed());
    m_recorded = false;
    m_rank = -1;
    m_particles.clear();
    m_popups.clear();
    m_shake = m_flash = m_hitStop = 0.0;
    m_cameraX = laneX(m_course.lane()) * kCameraFollow;
    m_stride = 0.0;
    m_seasonAge = m_bannerAge = 10.0;
    m_landAge = 10.0;
    m_lookShown = Biomes::at(m_course.distance()).main();
    m_banner.clear();
    releaseKeys();
    m_pause->setEnabled(true);
    m_pause->setChecked(false);
    runClock();
    setFocus();
    refresh();
    update();
}

void LaneView::scatterLeaves()
{
    m_leaves.clear();
    for (int i = 0; i < 9; ++i) {
        Leaf l;
        l.at = QPointF(randomFraction(m_fx) * kCanvasW, randomFraction(m_fx) * kCanvasH);
        l.angle = randomFraction(m_fx) * 360.0;
        l.spin = (randomFraction(m_fx) - 0.5) * 160.0;
        l.fall = 14.0 + 16.0 * randomFraction(m_fx);
        l.sway = 0.8 + 1.4 * randomFraction(m_fx);
        m_leaves.push_back(l);
    }
}

void LaneView::releaseKeys()
{
    m_slideKey = m_slideButton = false;
    m_course.setSlide(false);
}

void LaneView::activate()
{
    if (!m_warm.isValid())
        m_warm = QtConcurrent::run([] {
            for (int i = 1; i < Biomes::kLooks; ++i)
                LaneArt::art(Biomes::Look(i));
        });
    m_active = true;
    // The other game may have set a record while this one sat unused (the
    // two Ruin Runners share a table).
    followStoredPace();
    m_gems = RunnerView::gemsFound();
    if (m_course.phase() == Course::Phase::Ready) {
        const int met = RunnerView::goalsMet();
        if (RunGoals::levelFor(met) != RunGoals::levelFor(m_goalsMetBefore))
            m_goals.pick(RunGoals::levelFor(met), m_goalRng);
        m_goalsMetBefore = met;
    }
    if (!m_course.over() && !m_heldForShot)
        m_table = RunnerView::highScores(m_course.relaxed());
    setFocus();
    runClock();
    refresh();
}

void LaneView::deactivate()
{
    m_active = false;
    releaseKeys();
    runClock();
    releaseArt();
}

void LaneView::releaseArt()
{
    // As RunnerView::releaseArt: the window's art is let go on leaving and
    // made again by the next paint (GHUB-0057).
    m_scene = QImage();
    m_margins.clear();
    m_backdrop = {};
    m_backdropFor = {};
    m_sceneSky = {};
    m_sceneOverlay = {};
    m_mote = QImage();
    m_seasonsReady = false;
    m_dressDelay.stop();
    m_dressing.cancel();
    m_dressing.setFuture(QFuture<Seasons>());
    RunnerView::giveBackFreedMemory();
}

void LaneView::runClock()
{
    if (m_active && !m_pause->isChecked() && !m_heldForShot) {
        m_pacer->start();
    } else
        m_pacer->stop();
}

void LaneView::gameOver()
{
    if (m_recorded)
        return;
    m_recorded = true;
    m_pause->setEnabled(false);
    m_bestBefore = m_table.isEmpty() ? 0 : m_table.first();
    // A --shot run stores nothing (GHUB-0287).
    m_rank = RunnerView::recordScore(m_course.score(), !m_heldForShot, &m_table, m_course.relaxed());
}

bool LaneView::advanceForShot(int turns)
{
    // One turn is one second of running with the course's own pilot at the
    // keys, driven through the course alone, so no sound plays and no effect
    // is left in the air. The clock is held from here on, so the picture is
    // of this moment and a seeded shot is the same every time: the clock
    // moves by wall time, and the slow first paint would carry the run on.
    m_heldForShot = true;
    runClock();
    if (turns > 0)
        m_course.start();
    for (int f = 0; f < turns * 60 && !m_course.over(); ++f) {
        const Course::Input in = m_course.pilot();
        if (in.steer != 0)
            m_course.steer(in.steer);
        if (in.jump)
            m_course.jump();
        m_course.setSlide(in.slide);
        m_course.advance(1.0 / 60.0);
        followGoals();
    }
    m_course.takeEvents();
    m_particles.clear();
    m_popups.clear();
    m_shake = m_flash = m_hitStop = 0.0;
    m_seasonAge = m_bannerAge = 10.0;
    m_landAge = 10.0;
    m_lookShown = Biomes::at(m_course.distance()).main();
    m_cameraX = laneX(m_course.lane()) * kCameraFollow;
    m_stride = m_course.distance() / kStrideMetres;
    if (m_course.over())
        gameOver();
    refresh();
    update();
    return true;
}

void LaneView::runUnattendedForTest(double seconds)
{
    m_course.start();
    m_course.setSlide(false);
    const int frames = int(std::ceil(seconds * 60.0));
    for (int f = 0; f < frames && !m_course.over(); ++f) {
        m_course.advance(1.0 / 60.0);
        readEvents();
        followGoals();
    }
    refresh();
}

void LaneView::tick(double dt)
{
    // A knock holds the picture for a few frames. The course waits too, so
    // the hold costs the player no time.
    if (m_hitStop > 0.0) {
        m_hitStop = std::max(0.0, m_hitStop - dt);
        update();
        return;
    }
    m_time += dt;

    m_course.setSlide(m_slideKey || m_slideButton);
    m_course.advance(dt);
    readEvents();
    followGoals();
    m_landAge += dt;

    // A banner names each new season as the run enters it (GHUB-0260).
    const Biomes::Look look = Biomes::at(m_course.distance()).main();
    if (look != m_lookShown) {
        m_lookShown = look;
        m_seasonAge = 0.0;
    }

    m_cameraX += (laneX(m_course.lane()) * kCameraFollow - m_cameraX) * std::min(1.0, dt * 8.0);

    // Dust where a foot comes down, and a trail of it under a slide.
    const double stride = m_course.distance() / kStrideMetres;
    const bool onGround = m_course.phase() == Course::Phase::Running && !m_course.airborne();
    if (onGround && !m_course.sliding()) {
        for (int i = 0; i < 2; ++i) {
            const double phase = i * std::numbers::pi;
            if (std::sin(m_stride + phase) > 0.0 && std::sin(stride + phase) <= 0.0)
                burst(project(laneX(m_course.lane()) + (i == 0 ? -0.13 : 0.13), 0, 0), kPath.lighter(115), 3,
                      35.0, 0.0);
        }
    } else if (onGround && randomFraction(m_fx) < 0.6) {
        burst(project(laneX(m_course.lane()), 0, 0.1), kPath.lighter(110), 1, 50.0, 10.0);
    }
    m_stride = stride;

    for (Particle& q : m_particles) {
        q.at += q.velocity * dt;
        q.velocity *= 0.97;
        q.velocity.ry() += 260.0 * dt;
        q.life -= dt;
    }
    std::erase_if(m_particles, [](const Particle& q) { return q.life <= 0.0; });
    for (Popup& u : m_popups) {
        u.age += dt;
        u.at.ry() -= 30.0 * dt;
    }
    std::erase_if(m_popups, [](const Popup& u) { return u.age >= 0.9; });

    // Leaves drift down and sway, faster and outwards as the pace rises; one
    // that leaves the picture starts again at the top.
    const double rush = m_course.phase() == Course::Phase::Running ? m_course.speed() * 2.0 : 0.0;
    for (Leaf& l : m_leaves) {
        l.at.ry() += (l.fall + rush) * dt;
        l.at.rx() += std::sin(m_time * l.sway + l.spin) * 16.0 * dt + (l.at.x() - kCanvasW / 2.0) * rush * dt / 300.0;
        l.angle += l.spin * dt;
        if (l.at.y() > kCanvasH + 10.0 || l.at.x() < -20.0 || l.at.x() > kCanvasW + 20.0) {
            l.at = QPointF(randomFraction(m_fx) * kCanvasW, -10.0);
            l.fall = 14.0 + 16.0 * randomFraction(m_fx);
        }
    }

    m_shake = std::max(0.0, m_shake - dt * 2.5);
    m_flash = std::max(0.0, m_flash - dt * 3.0);
    m_bannerAge += dt;
    m_seasonAge += dt;

    refresh();
    update();
}

void LaneView::readEvents()
{
    for (const Course::Event& e : m_course.takeEvents()) {
        const QPointF at = project(laneX(e.lane), e.height, 0.0);
        switch (e.kind) {
        case Course::EventKind::Started:
        case Course::EventKind::Switched:
            break;
        case Course::EventKind::Jumped:
            Sound::instance().play(Sound::kJump);
            burst(at, kPath, 8, 60.0, 0.0);
            break;
        case Course::EventKind::Landed:
            m_landAge = 0.0;
            burst(at, kPath.lighter(110), 10, 70.0, 0.0);
            break;
        case Course::EventKind::Coin:
            Sound::instance().play(coinSound(m_course.perks().multiplier()));
            burst(at, kGold, 12, 90.0, 20.0);
            burst(at, QColor(255, 255, 230), 5, 60.0, 30.0);
            m_popups.push_back({ at, QStringLiteral("+%1").arg(e.value), 0.0, kGold });
            break;
        case Course::EventKind::Hit:
        case Course::EventKind::Fell:
            Sound::instance().play(Sound::kThud);
            burst(at, QColor(0xff, 0xb0, 0x60), 22, 160.0, 40.0);
            burst(at, QColor(255, 255, 255), 8, 90.0, 40.0);
            m_shake = 1.0;
            m_flash = 1.0;
            m_hitStop = effects::motion(kHitStopSeconds);
            if (m_course.hearts() > 0) {
                m_banner = m_course.hearts() == 1 ? tr("Ouch! Last heart.")
                                                  : tr("Ouch! %1 hearts left.").arg(m_course.hearts());
                m_bannerAge = 0.0;
            }
            break;
        case Course::EventKind::Milestone:
            m_banner = tr("%1 metres!").arg(e.value);
            m_bannerAge = 0.0;
            break;
        case Course::EventKind::GameOver:
            Sound::instance().play(Sound::kLose);
            gameOver();
            break;
        case Course::EventKind::HeartTaken:
            if (e.value == 0)
                Sound::instance().play(Sound::kPop);
            m_banner = e.value == 0 ? tr("Heart restored!") : tr("Full hearts! +%1 coins").arg(e.value);
            m_bannerAge = 0.0;
            break;
        case Course::EventKind::PickedUp:
            Sound::instance().play(Sound::kPop);
            burst(at, kPickupRim, 16, 120.0, 30.0);
            burst(at, QColor(255, 255, 255), 8, 80.0, 30.0);
            m_banner = powerStarted(RunPerks::Power(e.value));
            m_bannerAge = 0.0;
            break;
        case Course::EventKind::PowerEnded:
            m_banner = powerEnded(RunPerks::Power(e.value));
            m_bannerAge = 0.0;
            break;
        case Course::EventKind::NearMiss:
            // A spark where the shave was, and what it paid.
            burst(at, QColor(255, 255, 255), 14, 150.0, 30.0);
            burst(at, kPickupRim.lighter(130), 10, 110.0, 30.0);
            m_popups.push_back({ at - QPointF(0, 14), tr("Close! +%1").arg(e.value), 0.0, QColor(255, 255, 255) });
            break;
        case Course::EventKind::Multiplier:
            m_banner = tr("Multiplier up: %1 times!").arg(e.value);
            m_bannerAge = 0.0;
            break;
        case Course::EventKind::ShieldBroke:
            Sound::instance().play(Sound::kZap);
            burst(at, kShieldBlue.lighter(150), 26, 180.0, 40.0);
            burst(at, QColor(255, 255, 255), 10, 120.0, 40.0);
            m_shake = 0.6;
            m_hitStop = effects::motion(kHitStopSeconds);
            m_banner = tr("The shield took the knock!");
            m_bannerAge = 0.0;
            break;
        case Course::EventKind::GemTaken:
            // A teal sparkle; whether it is kept waits for the obstacle.
            Sound::instance().play(Sound::kPop);
            burst(at, kGem, 16, 120.0, 30.0);
            burst(at, QColor(255, 255, 255), 8, 90.0, 30.0);
            break;
        case Course::EventKind::GemFound:
            Sound::instance().play(Sound::kWin);
            burst(at, kGem.lighter(130), 20, 150.0, 40.0);
            foundGem(e.value);
            break;
        case Course::EventKind::GemLost:
            m_banner = tr("The gem was lost in the knock.");
            m_bannerAge = 0.0;
            break;
        }
    }
}

void LaneView::burst(QPointF at, const QColor& colour, int count, double speed, double lift)
{
    burstDust(m_particles, m_fx, at, colour, effects::particles(count), speed, lift, 2.0, 2.5);
}

void LaneView::refresh()
{
    QString state;
    if (m_course.over())
        state = tr("Game over");
    else if (m_pause->isChecked())
        state = tr("Paused");
    else if (m_course.phase() == Course::Phase::Ready)
        state = tr("Press Space to start");
    else
        state = tr("%1 m").arg(m_course.metres());

    const int best = std::max(m_table.isEmpty() ? 0 : m_table.first(), m_course.score());
    const QString status = tr("%1   Score %2   Hearts %3   Best %4")
                               .arg(state)
                               .arg(m_course.score())
                               .arg(m_course.hearts())
                               .arg(best);
    if (status != m_statusShown) {
        m_statusShown = status;
        Q_EMIT statusChanged(status);
    }
}

std::array<LaneView::Sign, LaneCourse::kLanes> LaneView::signs() const
{
    std::array<Sign, Course::kLanes> out {};
    out.fill(Sign::None);
    if (m_course.phase() != Course::Phase::Running)
        return out;
    // The next row, found the way the pilot finds it.
    const auto& obstacles = m_course.obstacles();
    const auto next = std::find_if(obstacles.begin(), obstacles.end(), [](const Course::Obstacle& o) {
        return o.far() > -Course::kRunnerDepth / 2.0;
    });
    // The runner can hide a trunk straight ahead on the middle dais.
    for (const Course::Ledge& l : m_course.ledges()) {
        if (l.root && l.rootCentre() > Course::kRunnerDepth && l.rootCentre() <= m_course.speed() * kSignSeconds
            && (next == obstacles.end() || l.rootCentre() < next->z)) {
            out[size_t(l.lane)] = Sign::Jump;
            return out;
        }
    }
    if (next == obstacles.end() || next->z < Course::kRunnerDepth || next->z > m_course.speed() * kSignSeconds)
        return out;
    for (const Course::Obstacle& o : obstacles) {
        if (o.row != next->row)
            continue;
        switch (o.kind) {
        case Course::Kind::Root:
        case Course::Kind::Pit:
        case Course::Kind::Crumble:
        case Course::Kind::Log:
        case Course::Kind::Boulder: out[size_t(o.lane)] = Sign::Jump; break;
        case Course::Kind::Lintel: out[size_t(o.lane)] = Sign::Slide; break;
        // Sign the lane at arrival, even while a vine or block is moving.
        case Course::Kind::Vine:
        case Course::Kind::Block:
        case Course::Kind::Slider: out[size_t(o.lane)] = Sign::GoRound; break;
        }
    }
    return out;
}

// ---- geometry ----

double LaneView::scale() const
{
    const double band = captionBand(QRectF(rect()));
    return std::max(0.2, std::min((width() - 16.0) / kCanvasW, (height() - 16.0 - band) / kCanvasH));
}

QRectF LaneView::canvasRect() const
{
    const double s = scale();
    const double w = kCanvasW * s;
    const double h = kCanvasH * s;
    const double band = captionBand(QRectF(rect()));
    return { (width() - w) / 2.0, (height() - band - h) / 2.0, w, h };
}

QPointF LaneView::project(double across, double up, double ahead) const
{
    const double d = std::max(ahead, kNearest) + kCameraBack;
    return { kCanvasW / 2.0 + kFocal * (across - m_cameraX) / d, kHorizon + kFocal * (kCameraHeight - up) / d };
}

double LaneView::sizeAt(double ahead)
{
    return kFocal / (std::max(ahead, kNearest) + kCameraBack);
}

double LaneView::laneX(double lane)
{
    return (lane - 1.0) * kLaneWidth;
}

double LaneView::clearness(double ahead)
{
    // Out of the haze over the far quarter of the course, so a row is never
    // seen to appear from nothing.
    return std::clamp((Course::kSightDepth - 2.0 - ahead) / 22.0, 0.0, 1.0);
}

double LaneView::outlineWidth() const
{
    return Legibility::instance().enabled() ? 2.4 : 1.6;
}

QFont LaneView::canvasFont(double units, bool bold) const
{
    QFont f = font();
    f.setBold(bold);
    const double grow = Legibility::instance().enabled() ? 1.25 : 1.0;
    f.setPixelSize(std::max(10, int(std::lround(units * grow * scale()))));
    return f;
}

void LaneView::resizeEvent(QResizeEvent* event)
{
    GameView::resizeEvent(event);
    m_backdrop = {};
    m_backdropFor = {};
}

QRect LaneView::sceneCovered() const
{
    const QRectF f = canvasRect();
    const qreal dpr = devicePixelRatioF();
    const QPointF corner(std::round(f.left() * dpr) / dpr, std::round(f.top() * dpr) / dpr);
    const QRectF sceneRect(corner, QSizeF(m_scene.size()) * (scale() / m_scenePixels));
    return QRect(QPoint(int(std::ceil(sceneRect.left())), int(std::ceil(sceneRect.top()))),
                 QPoint(int(std::floor(sceneRect.right())) - 1, int(std::floor(sceneRect.bottom())) - 1));
}

// ---- painted once per size ----

void LaneView::buildLayers()
{
    const qreal dpr = devicePixelRatioF();
    {
        const QRectF canvas = canvasRect();
        const double s = scale();
        m_backdropCanvas = canvas;
        m_margins.clear();
        m_backdrop[0].clear();
        for (const QRect& strip : QRegion(rect()).subtracted(QRegion(sceneCovered()))) {
            // The whole window's sky, seen through this strip.
            QImage piece(std::max(1, int(std::ceil(strip.width() * dpr))),
                         std::max(1, int(std::ceil(strip.height() * dpr))), QImage::Format_RGB32);
            piece.setDevicePixelRatio(dpr);
            QPainter p(&piece);
            p.translate(-QPointF(strip.topLeft()));
            LaneArt::paintSky(p, QRectF(rect()), canvas, canvas.top() + kHorizon * s, s);
            p.end();
            m_margins.push_back(strip);
            m_backdrop[0].push_back(std::move(piece));
        }
        m_backdropFor = QSize(int(width() * dpr), int(height() * dpr));
    }

    // The scene's layers are drawn at the scene's own size, where the canvas
    // is the whole picture.
    const double s = m_scenePixels;
    const QRectF f(QPointF(0, 0), QSizeF(m_scene.size()));
    m_sceneSky[0] = QImage(m_scene.size(), QImage::Format_RGB32);
    {
        QPainter p(&m_sceneSky[0]);
        LaneArt::paintSky(p, f, f, kHorizon * s, s);
    }

    // Over the scene: shafts of low sun, the leaves framing the top, and a
    // soft darkening towards the corners that draws the eye down the path.
    m_sceneOverlay[0] = QImage(m_scene.size(), QImage::Format_ARGB32_Premultiplied);
    m_sceneOverlay[0].fill(Qt::transparent);
    QPainter p(&m_sceneOverlay[0]);
    p.setRenderHint(QPainter::Antialiasing, true);
    p.setPen(Qt::NoPen);
    const QPointF sun(f.center().x() + 50 * s, f.top() + (kHorizon - 42) * s);
    for (int i = 0; i < 6; ++i) {
        const double a = std::numbers::pi * (0.18 + 0.13 * i);
        const double spread = 0.035 + 0.02 * (i % 2);
        const double len = f.height() * 1.4;
        const QPointF a1 = sun + QPointF(std::cos(a - spread), std::sin(a - spread)) * len;
        const QPointF a2 = sun + QPointF(std::cos(a + spread), std::sin(a + spread)) * len;
        QLinearGradient ray(sun, (a1 + a2) / 2.0);
        ray.setColorAt(0.0, QColor(255, 226, 170, 54));
        ray.setColorAt(1.0, QColor(255, 226, 170, 0));
        p.setBrush(ray);
        p.drawPolygon(QPolygonF({ sun, a1, a2 }));
    }
    p.save();
    p.setClipRect(f);
    LaneArt::paintCanopy(p, f, s);
    p.restore();
    QRadialGradient vignette(f.center() + QPointF(0, f.height() * 0.1), std::hypot(f.width(), f.height()) * 0.62);
    vignette.setColorAt(0.55, QColor(10, 5, 0, 0));
    vignette.setColorAt(1.0, QColor(10, 5, 0, 150));
    p.setBrush(vignette);
    p.drawRect(f);
    p.end();

    m_mote = RunnerArt::softDot(std::max(4, int(std::lround(8.0 * s))), QColor(255, 255, 255, 230));

    // Wait for resizing to settle before handing copies to a worker.
    m_seasonsReady = false;
    m_dressing.cancel();
    ++m_dressingGeneration;
    constexpr int settleMs = 100;
    m_dressDelay.start(settleMs);
}

void LaneView::dressLayers()
{
    const double s = m_scenePixels;
    m_dressing.setFuture(QtConcurrent::run([backdrop = m_backdrop[0], sky = m_sceneSky[0], overlay = m_sceneOverlay[0], s,
                                            generation = m_dressingGeneration] {
        Seasons out;
        out.generation = generation;
        for (int i = 1; i < Biomes::kLooks; ++i) {
            const auto look = Biomes::Look(i);
            const auto at = size_t(i);
            out.backdrop[at] = backdrop;
            for (QImage& piece : out.backdrop[at])
                Biomes::colour(piece, look, Biomes::Part::Sky, 0.0);
            out.sky[at] = sky;
            Biomes::colour(out.sky[at], look, Biomes::Part::Sky, 0.0);
            out.overlay[at] = overlay;
            Biomes::colour(out.overlay[at], look, Biomes::Part::Scenery, 3.0 * s);
        }
        return out;
    }));
}

// ---- painting ----

void LaneView::paintEvent(QPaintEvent*)
{
    const QRectF f = canvasRect();
    const double s = scale();
    const qreal dpr = devicePixelRatioF();

    // The scene: everything on the canvas, painted at no more than
    // kSceneScaleCap pixels to a canvas unit.
    m_scenePixels = std::min(s * dpr, kSceneScaleCap);
    const QSize scenePx(int(std::ceil(kCanvasW * m_scenePixels)), int(std::ceil(kCanvasH * m_scenePixels)));
    const QSize want(int(width() * dpr), int(height() * dpr));
    if (m_backdropFor != want || m_scene.size() != scenePx || m_backdropCanvas != f) {
        m_scene = QImage(scenePx, QImage::Format_RGB32);
        buildLayers();
    }
    // A held shot waits for the seasons, so it is the same every time.
    if (!m_seasonsReady && m_heldForShot) {
        if (m_dressDelay.isActive()) {
            m_dressDelay.stop();
            dressLayers();
        }
        m_dressing.waitForFinished();
    }
    if (!m_seasonsReady && !m_dressDelay.isActive() && m_dressing.isFinished()) {
        const Seasons dressed = m_dressing.result();
        if (dressed.generation == m_dressingGeneration) {
            for (int i = 1; i < Biomes::kLooks; ++i) {
                m_backdrop[size_t(i)] = dressed.backdrop[size_t(i)];
                m_sceneSky[size_t(i)] = dressed.sky[size_t(i)];
                m_sceneOverlay[size_t(i)] = dressed.overlay[size_t(i)];
            }
            m_seasonsReady = true;
        }
    }
    const auto seasonIndex = [&](Biomes::Look look) { return m_seasonsReady ? size_t(look) : size_t(0); };
    QPointF shake;
    if (m_shake > 0.0) {
        const double amount = effects::shake(5.0 * m_shake * m_shake * m_scenePixels / s);
        shake = QPointF(std::sin(m_time * 71.0) * amount, std::cos(m_time * 53.0) * amount);
    }

    // The sky, the ground and everything standing on it are most of a
    // frame's cost, so they are painted in bands of rows, one to a core, at
    // once (GHUB-0261). Each band paints onto its own rows of m_scene and
    // reads nothing another band writes; the hazed art made on first use is
    // made under a lock. The picture matches one painter's but for a few
    // shades of rounding in a gradient. Nothing here draws text.
    // The season here, and while it changes, the next laid over it
    // (GHUB-0260). The art of every season in sight is made before any band
    // reads it.
    // The hazed copies of a season out of sight are let go (GHUB-0363).
    const Biomes::Place place = Biomes::at(m_course.distance());
    std::array<bool, Biomes::kLooks> inSight {};
    for (const Biomes::Place& seen : { place, Biomes::at(m_course.distance() + Course::kSightDepth) }) {
        LaneArt::art(seen.from);
        LaneArt::art(seen.to);
        inSight[size_t(seen.from)] = inSight[size_t(seen.to)] = true;
    }
    LaneArt::releaseHaze(inSight);
    const auto drawSeasonBlend = [&](QPainter& q, const std::array<QImage, Biomes::kLooks>& images, QPointF at) {
        q.drawImage(at, images[seasonIndex(place.from)]);
        if (place.blend > 0.0) {
            q.setOpacity(place.blend);
            q.drawImage(at, images[seasonIndex(place.to)]);
            q.setOpacity(1.0);
        }
    };
    const auto backdrop = [&](QPainter& q, std::size_t look) {
        for (std::size_t i = 0; i < m_margins.size() && i < m_backdrop[look].size(); ++i)
            q.drawImage(QPointF(m_margins[i].topLeft()), m_backdrop[look][i]);
    };
    Bands::paint(m_scene, [&](QPainter& q) {
        q.setRenderHint(QPainter::Antialiasing, true);
        q.setRenderHint(QPainter::SmoothPixmapTransform, true);
        drawSeasonBlend(q, m_sceneSky, QPointF(0, 0));
        q.translate(shake);
        q.scale(m_scenePixels, m_scenePixels);
        q.setClipRect(QRectF(0, 0, kCanvasW, kCanvasH));
        paintGround(q);
        paintWorld(q);
    });

    {
        QPainter q(&m_scene);
        q.setRenderHint(QPainter::Antialiasing, true);
        q.setRenderHint(QPainter::SmoothPixmapTransform, true);
        q.save();
        q.translate(shake);
        q.scale(m_scenePixels, m_scenePixels);
        q.setClipRect(QRectF(0, 0, kCanvasW, kCanvasH));
        const int step = m_course.perks().guardianStep();
        if (step) {
            // Between the lane signs, just behind the runner's left shoulder.
            const double x = project(laneX(m_course.lane() - 0.5), 0, -0.6).x();
            RunnerArt::paintGuardian(q, { x, kCanvasH - (step == 1 ? 35 : 75) },
                                     m_course.distance() / kStrideMetres, false);
        }
        paintEffects(q);
        paintAir(q);
        paintStreaks(q);
        paintLeaves(q);
        q.restore();
        drawSeasonBlend(q, m_sceneOverlay, QPointF(0, 0));
    }

    QPainter p(this);
    p.setRenderHint(QPainter::Antialiasing, true);
    p.setRenderHint(QPainter::SmoothPixmapTransform, true);
    // At the scene's own size this is a plain copy, on a whole pixel; past
    // the cap it is stretched. The image keeps a pixel ratio of 1, since a
    // painter opened on it later would scale by any other.
    const QPointF corner(std::round(f.left() * dpr) / dpr, std::round(f.top() * dpr) / dpr);
    const QRectF sceneRect(corner, QSizeF(m_scene.size()) * (s / m_scenePixels));
    // The backdrop everywhere the scene does not wholly cover. The view is
    // opaque, so a pixel neither paints shows whatever was there before --
    // which, clipped to f instead, was a row and a column at some sizes.
    const QRect covered = sceneCovered();
    p.save();
    p.setClipRegion(QRegion(rect()).subtracted(QRegion(covered)));
    backdrop(p, seasonIndex(place.from));
    if (place.blend > 0.0) {
        p.setOpacity(place.blend);
        backdrop(p, seasonIndex(place.to));
        p.setOpacity(1.0);
    }
    p.restore();
    p.drawImage(sceneRect, m_scene);

    // The lane signs are read to choose a move, so they too are painted at
    // the window's own sharpness rather than stretched with the capped scene
    // (GHUB-0406). Like the scene's overlay, they do not shake.
    p.save();
    p.setClipRect(f);
    p.translate(corner);
    p.scale(s, s);
    paintSigns(p);
    p.restore();

    // The coin pop-ups are words, so they are painted here at the window's
    // own sharpness rather than into the capped scene (GHUB-0319).
    p.save();
    p.setClipRect(f);
    p.translate(corner + shake * (s / m_scenePixels));
    p.scale(s, s);
    paintPopups(p);
    p.restore();

    // Beyond the canvas, the scenery is dimmed, so nothing past its edges
    // looks playable.
    p.setPen(Qt::NoPen);
    p.setBrush(QColor(0, 0, 0, 120));
    p.drawRect(QRectF(0, 0, f.left(), height()));
    p.drawRect(QRectF(f.right(), 0, width() - f.right(), height()));

    if (m_flash > 0.0)
        p.fillRect(rect(), QColor(255, 80, 40, int(80 * effects::flash(m_flash))));

    paintHud(p);
    paintOverlay(p);
    paintStatusCaption(p, QRectF(rect()));
    m_pacer->painted();
}

void LaneView::paintGround(QPainter& p) const
{
    const double outline = outlineWidth();
    const double far = Course::kSightDepth;
    const double near = kNearest;
    const double travelled = m_course.distance();

    // Mortar first, seen between the flagstones, misting into the haze.
    QLinearGradient mortar(QPointF(0, kHorizon), QPointF(0, kCanvasH));
    mortar.setColorAt(0.0, kHaze);
    mortar.setColorAt(0.15, hazed(QColor(0x7a, 0x62, 0x40), 0.4));
    mortar.setColorAt(1.0, QColor(0x5a, 0x44, 0x2a));
    p.setPen(Qt::NoPen);
    p.setBrush(mortar);
    p.drawPolygon(quad(project(-kPathHalf, 0, near), project(kPathHalf, 0, near), project(kPathHalf, 0, far),
                       project(-kPathHalf, 0, far)));

    // Flagstones, laid in courses that alternate by half a lane like brick,
    // each a shade of its own; a few cracked or mossed. They keep their
    // place on the course, so the same stones come past each time.
    const double gap = 0.06;
    const long long firstRow = (long long)std::floor((travelled + near) / kFlagstone);
    const long long lastRow = (long long)std::floor((travelled + far * 0.8) / kFlagstone);
    for (long long row = lastRow; row >= firstRow; --row) {
        const double z0 = double(row) * kFlagstone - travelled;
        const double z1 = z0 + kFlagstone;
        const double clear = clearness(z0);
        const double fog = std::max(1.0 - clear, std::clamp((z0 - 20.0) / 70.0, 0.0, 0.5));
        const bool shifted = (row % 2) != 0;
        const bool ice = Biomes::at(travelled + z0).main() == Biomes::Look::Winter;
        const int stones = shifted ? 4 : 3;
        for (int i = 0; i < stones; ++i) {
            double x0 = -kPathHalf + i * kLaneWidth - (shifted ? kLaneWidth / 2.0 : 0.0);
            double x1 = x0 + kLaneWidth;
            x0 = std::max(x0, -kPathHalf);
            x1 = std::min(x1, kPathHalf);
            const double ga = std::max(z0 + gap, near);
            const double gb = z1 - gap;
            if (gb <= ga)
                continue;
            const double shade = tileHash(row * 7 + i, 3);
            const QColor surface = ice ? QColor(0x9a, 0xd1, 0xf5) : kPath;
            QColor stone = surface.lighter(92 + int(shade * 22));
            if (tileHash(row * 7 + i, 4) < 0.15)
                stone = stone.darker(112);
            p.setBrush(hazed(stone, fog));
            const QPolygonF flag = quad(project(x0 + gap, 0, ga), project(x1 - gap, 0, ga), project(x1 - gap, 0, gb),
                                        project(x0 + gap, 0, gb));
            p.drawPolygon(flag);
            if (z0 > 30.0)
                continue;
            // The near lip of the stone catches the light; its far edge is
            // in its own shadow.
            p.setBrush(hazed(stone.lighter(122), fog));
            p.drawPolygon(quad(project(x0 + gap, 0, ga), project(x1 - gap, 0, ga), project(x1 - gap, 0, ga + 0.09),
                               project(x0 + gap, 0, ga + 0.09)));
            p.setBrush(QColor(0, 0, 0, int(45 * clear)));
            p.drawPolygon(quad(project(x0 + gap, 0, gb - 0.12), project(x1 - gap, 0, gb - 0.12),
                               project(x1 - gap, 0, gb), project(x0 + gap, 0, gb)));
            // A worn, lighter middle where feet have passed.
            const double mx = (x0 + x1) / 2.0;
            p.setBrush(hazed(stone.lighter(104), fog));
            p.drawPolygon(quad(project(mx - 0.4, 0, ga + 0.4), project(mx + 0.4, 0, ga + 0.4),
                               project(mx + 0.4, 0, gb - 0.4), project(mx - 0.4, 0, gb - 0.4)));
            const double mark = tileHash(row * 7 + i, 5);
            if (ice) {
                p.setBrush(QColor(255, 255, 255, 145));
                p.drawPolygon(quad(project(x0 + 0.1, 0, ga + 0.1), project(x0 + 0.3, 0, ga + 0.1),
                                   project(x1 - 0.1, 0, gb - 0.1), project(x1 - 0.3, 0, gb - 0.1)));
            } else if (mark < 0.12) {
                p.setPen(QPen(QColor(0x5a, 0x44, 0x2a, 160), std::max(0.6, sizeAt(z0) * 0.03)));
                p.drawPolyline(QPolygonF({ project(x0 + 0.3, 0, ga + 0.3), project(mx, 0, ga + 0.9),
                                           project(mx + 0.2, 0, gb - 0.6), project(x1 - 0.3, 0, gb - 0.2) }));
                p.setPen(Qt::NoPen);
            } else if (mark < 0.2) {
                p.setBrush(QColor(0x4e, 0x8c, 0x34, 170));
                p.drawPolygon(quad(project(x0 + gap, 0, ga), project(x0 + 0.5, 0, ga), project(x0 + 0.3, 0, ga + 0.8),
                                   project(x0 + gap, 0, ga + 0.6)));
            }
        }
    }
    // Beyond the stones, the path is one hazed sweep.
    QLinearGradient distance(QPointF(0, kHorizon), QPointF(0, project(0, 0, far * 0.8).y()));
    distance.setColorAt(0.0, kHaze);
    distance.setColorAt(1.0, hazed(kPath, 0.6));
    p.setBrush(distance);
    p.drawPolygon(quad(project(-kPathHalf, 0, far * 0.8), project(kPathHalf, 0, far * 0.8),
                       project(kPathHalf, 0, far), project(-kPathHalf, 0, far)));

    // Kerbs: a raised edge of stone each side, its inner face in shadow.
    for (int side = -1; side <= 1; side += 2) {
        const double inner = side * kPathHalf;
        const double outer = side * (kPathHalf + kKerbWidth);
        p.setPen(Qt::NoPen);
        QLinearGradient face(QPointF(0, kHorizon), QPointF(0, kCanvasH));
        face.setColorAt(0.0, kHaze);
        face.setColorAt(0.2, hazed(QColor(0x8a, 0x80, 0x6a), 0.3));
        face.setColorAt(1.0, QColor(0x6a, 0x60, 0x4c));
        p.setBrush(face);
        p.drawPolygon(quad(project(inner, 0, near), project(inner, kKerbHeight, near), project(inner, kKerbHeight, far),
                           project(inner, 0, far)));
        QLinearGradient top(QPointF(0, kHorizon), QPointF(0, kCanvasH));
        top.setColorAt(0.0, kHaze);
        top.setColorAt(0.2, hazed(QColor(0xc4, 0xba, 0xa0), 0.3));
        top.setColorAt(1.0, QColor(0xb0, 0xa6, 0x8c));
        p.setBrush(top);
        p.drawPolygon(quad(project(inner, kKerbHeight, near), project(outer, kKerbHeight, near),
                           project(outer, kKerbHeight, far), project(inner, kKerbHeight, far)));
        // Joints in the kerb, at every half flagstone.
        const double pitch = kFlagstone / 2.0;
        const double offset = std::fmod(travelled, pitch);
        for (int i = 0;; ++i) {
            const double z = near + pitch - offset + i * pitch;
            if (z > 40.0)
                break;
            QColor c(0x4a, 0x40, 0x30);
            c.setAlphaF(float(0.7 * clearness(z)));
            p.setPen(QPen(c, std::max(0.5, sizeAt(z) * 0.03)));
            p.drawLine(project(inner, 0, z), project(inner, kKerbHeight, z));
            p.drawLine(project(inner, kKerbHeight, z), project(outer, kKerbHeight, z));
        }
        p.setPen(QPen(kOutline, outline));
        p.drawLine(project(inner, kKerbHeight, near), project(inner, kKerbHeight, far * 0.85));
    }

    for (const Course::Obstacle& o : m_course.obstacles()) {
        if (o.far() <= near)
            continue;
        if (o.kind == Course::Kind::Pit)
            paintPit(p, o);
        if (o.kind != Course::Kind::Crumble)
            continue;
        const double cx = laneX(o.lane);
        const double half = kLaneWidth * 0.47;
        p.setOpacity(clearness(o.z));
        p.setPen(QPen(kOutline, outline * 1.3));
        p.setBrush(o.spent ? kOutline : QColor(0xd6, 0xd8, 0xdc));
        p.drawPolygon(quad(project(cx - half, 0, o.z), project(cx + half, 0, o.z),
                           project(cx + half, 0, o.far()), project(cx - half, 0, o.far())));
        p.setPen(QPen(kOutline, outline * (1.5 + o.stand / RunnerCourse::kCrumbleSeconds)));
        for (double z = o.z; z < o.far() - 0.01; z += kFlagstone) {
            const double end = std::min(z + kFlagstone, o.far());
            p.drawLine(project(cx - half, 0, z), project(cx + half, 0, z));
            p.drawPolyline(QPolygonF({ project(cx - 0.25, 0, z), project(cx + 0.25, 0, (z + end) / 2),
                                       project(cx - 0.1, 0, (z + end) / 2), project(cx + 0.3, 0, end) }));
        }
        p.setOpacity(1.0);
    }
}

void LaneView::paintPit(QPainter& p, const Course::Obstacle& o) const
{
    const double outline = outlineWidth();
    const double holeDepth = 1.4;
    const double x0 = laneX(o.lane) - kLaneWidth / 2.0 + 0.06;
    const double x1 = laneX(o.lane) + kLaneWidth / 2.0 - 0.06;
    const double z0 = std::max(o.z, kNearest);
    const double z1 = o.far();
    p.setOpacity(clearness(o.z));

    const QPolygonF hole = quad(project(x0, 0, z0), project(x1, 0, z0), project(x1, 0, z1), project(x0, 0, z1));
    p.setPen(Qt::NoPen);
    p.setBrush(QColor(0x06, 0x03, 0x02));
    p.drawPolygon(hole);
    // The inside: the far wall, lit, and whichever side wall faces the
    // camera, in shadow, so the holeDepth reads.
    p.save();
    QPainterPath clip;
    clip.addPolygon(hole);
    p.setClipPath(clip, Qt::IntersectClip);
    QLinearGradient far(project(0, 0, z1), project(0, -holeDepth, z1));
    far.setColorAt(0.0, QColor(0x7a, 0x56, 0x30));
    far.setColorAt(1.0, QColor(0x10, 0x08, 0x04));
    p.setBrush(far);
    p.drawPolygon(quad(project(x0, 0, z1), project(x1, 0, z1), project(x1, -holeDepth, z1), project(x0, -holeDepth, z1)));
    p.setBrush(QColor(0x2a, 0x1a, 0x0c));
    if (m_cameraX > x0)
        p.drawPolygon(quad(project(x0, 0, z0), project(x0, 0, z1), project(x0, -holeDepth, z1), project(x0, -holeDepth, z0)));
    if (m_cameraX < x1)
        p.drawPolygon(quad(project(x1, 0, z0), project(x1, 0, z1), project(x1, -holeDepth, z1), project(x1, -holeDepth, z0)));
    p.restore();

    p.setPen(QPen(kOutline, outline));
    p.setBrush(Qt::NoBrush);
    p.drawPolygon(hole);
    // Pale lips, so the edges stand out against the dark.
    p.setPen(QPen(kPath.lighter(140), std::max(1.5, sizeAt(o.z) * 0.07), Qt::SolidLine, Qt::RoundCap));
    p.drawLine(project(x0, 0, z0), project(x1, 0, z0));
    p.drawLine(project(x0, 0, z1), project(x1, 0, z1));
    if (o.spent) {
        // A plank across a pit that has cost a heart.
        const double mid = laneX(o.lane);
        QLinearGradient wood(project(mid - 0.35, 0, z0), project(mid + 0.35, 0, z0));
        wood.setColorAt(0.0, QColor(0x8a, 0x5a, 0x2c));
        wood.setColorAt(1.0, QColor(0xb0, 0x7a, 0x44));
        p.setPen(QPen(kOutline, outline));
        p.setBrush(wood);
        p.drawPolygon(quad(project(mid - 0.35, 0.04, z0 - 0.3), project(mid + 0.35, 0.04, z0 - 0.3),
                           project(mid + 0.35, 0.04, z1 + 0.3), project(mid - 0.35, 0.04, z1 + 0.3)));
    }
    p.setOpacity(1.0);
}

void LaneView::paintWorld(QPainter& p) const
{
    // Everything that stands on the course, far to near, so the near hides
    // the far: scenery, obstacles, coins and the runner, in one order.
    enum class Thing { Scenery, Obstacle, Ledge, Coin, Pickup, Gem, Heart, Runner };
    struct Item {
        double z = 0.0;
        Thing thing = Thing::Scenery;
        size_t index = 0;
        double x = 0.0;
        const LaneArt::Sprite* sprite = nullptr;
    };
    std::vector<Item> items;
    items.reserve(96);

    const double travelled = m_course.distance();
    // Each thing is in the season of the place it stands, so the next season
    // comes into sight from the far end of the path (GHUB-0260). In a
    // change, each takes one season or the other.
    std::array<const LaneArt::Set*, Biomes::kLooks> sets {};
    const auto setAt = [&](double metres, long long tile, int salt) -> const LaneArt::Set& {
        const Biomes::Place here = Biomes::at(metres);
        const Biomes::Look look = here.blend > tileHash(tile, salt) ? here.to : here.from;
        const LaneArt::Set*& set = sets[size_t(look)];
        if (set == nullptr)
            set = &LaneArt::art(look);
        return *set;
    };
    // Trees and ruins, then smaller plants between them, along both sides.
    const auto line = [&](double pitch, int salt, double from, double spread, bool plants) {
        const long long first = (long long)std::floor((travelled - 3.0) / pitch);
        const long long last = (long long)std::floor((travelled + Course::kSightDepth) / pitch);
        for (long long t = first; t <= last; ++t) {
            const double ahead = double(t) * pitch - travelled;
            if (ahead < -3.0 || ahead > Course::kSightDepth)
                continue;
            for (int side = -1; side <= 1; side += 2) {
                const long long tile = t * 2 + (side > 0 ? 1 : 0);
                const double roll = tileHash(tile, salt);
                const LaneArt::Set& art = setAt(double(t) * pitch, tile, salt + 2);
                const LaneArt::Sprite* sprite = nullptr;
                if (plants)
                    sprite = roll < 0.25 ? nullptr : &art.plants[size_t(roll * 97) % art.plants.size()];
                else if (roll < 0.24)
                    sprite = &art.ruins[size_t(roll * 997) % art.ruins.size()];
                else
                    sprite = &art.trees[size_t(roll * 97) % art.trees.size()];
                if (sprite == nullptr)
                    continue;
                const double x = side * (kPathHalf + kKerbWidth + from + spread * tileHash(tile, salt + 1));
                items.push_back({ ahead, Thing::Scenery, 0, x, sprite });
            }
        }
    };
    line(5.0, 1, 1.4, 2.6, false);
    line(2.5, 7, 0.45, 0.5, true);

    const auto& obstacles = m_course.obstacles();
    for (size_t i = 0; i < obstacles.size(); ++i)
        if (obstacles[i].kind != Course::Kind::Pit && obstacles[i].kind != Course::Kind::Crumble
            && obstacles[i].far() > kNearest)
            // An obstacle the runner has reached is drawn after it: a lintel
            // overhead hides the runner's head, not the other way round.
            items.push_back({ Course::liveNear(obstacles[i]) > 0.0 ? Course::liveNear(obstacles[i]) : -0.5,
                              Thing::Obstacle, i });
    // A ledge is long: sorted by its far end, so all that stands on it or
    // before it is drawn after it.
    const auto& ledges = m_course.ledges();
    for (size_t i = 0; i < ledges.size(); ++i) {
        if (ledges[i].far() > kNearest)
            items.push_back({ ledges[i].far(), Thing::Ledge, i });
        if (ledges[i].heart && ledges[i].heartZ() > kCoinGone)
            items.push_back({ ledges[i].heartZ(), Thing::Heart, i });
    }
    const auto& coins = m_course.coins();
    // A coin missed is gone once behind the runner, rather than swelling
    // past the camera.
    for (size_t i = 0; i < coins.size(); ++i)
        if (!coins[i].taken && coins[i].z > kCoinGone)
            items.push_back({ coins[i].z * (1.0 - pulled(coins[i])), Thing::Coin, i });
    const auto& pickups = m_course.pickups();
    for (size_t i = 0; i < pickups.size(); ++i)
        if (!pickups[i].taken && pickups[i].z > kCoinGone)
            items.push_back({ pickups[i].z, Thing::Pickup, i });
    // A gem sits just before its root.
    for (size_t i = 0; i < obstacles.size(); ++i)
        if (obstacles[i].gem >= 0 && !obstacles[i].gemTaken && obstacles[i].z - Course::kGemBefore > kCoinGone)
            items.push_back({ obstacles[i].z - Course::kGemBefore, Thing::Gem, i });
    items.push_back({ 0.0, Thing::Runner });

    std::stable_sort(items.begin(), items.end(), [](const Item& a, const Item& b) { return a.z > b.z; });

    const double pixels = m_scenePixels;
    for (const Item& item : items) {
        switch (item.thing) {
        case Thing::Scenery: {
            const double k = sizeAt(item.z);
            const QPointF base = project(item.x, 0, item.z);
            const double w = item.sprite->widthMetres * k;
            const double h = item.sprite->heightMetres * k;
            LaneArt::draw(p, *item.sprite, QRectF(base.x() - w / 2.0, base.y() - h, w, h),
                          airAt(item.z, clearness(item.z)), h * pixels);
            break;
        }
        case Thing::Obstacle: paintObstacle(p, obstacles[item.index]); break;
        case Thing::Ledge: paintLedge(p, ledges[item.index]); break;
        case Thing::Coin: paintCoin(p, coins[item.index]); break;
        case Thing::Pickup: paintPickup(p, pickups[item.index]); break;
        case Thing::Gem: paintGem(p, obstacles[item.index]); break;
        case Thing::Heart: {
            const auto& l = ledges[item.index];
            const QPointF centre = project(laneX(l.lane), l.top + 1.65, item.z);
            RunnerChrome::paintHeart(p, centre, 0.95 * sizeAt(item.z));
            break;
        }
        case Thing::Runner:
            paintRunner(p);
            paintShield(p);
            break;
        }
    }
}

void LaneView::paintObstacle(QPainter& p, const Course::Obstacle& o, double floor) const
{
    const double outline = outlineWidth();
    // A boulder is drawn where it has rolled to.
    const double z0 = std::max(Course::liveNear(o), kNearest);
    const double z1 = Course::liveFar(o);
    const double pixels = m_scenePixels;
    const LaneArt::Set& art = LaneArt::art();
    p.setOpacity(clearness(Course::liveNear(o)));

    // A box between x0..x1 across, y0..y1 up and z0..z1 ahead: the faces
    // the camera can see, darkest at the side, lightest on top. Returns the
    // front face, for the carving.
    const auto box = [&](double x0, double x1, double y0, double y1, const QColor& colour, const QColor& top,
                         const QColor& side) {
        p.setPen(QPen(kOutline, outline));
        if (y1 < kCameraHeight) {
            p.setBrush(top);
            p.drawPolygon(quad(project(x0, y1, z0), project(x1, y1, z0), project(x1, y1, z1), project(x0, y1, z1)));
        }
        p.setBrush(side);
        if (x0 > m_cameraX)
            p.drawPolygon(quad(project(x0, y0, z0), project(x0, y1, z0), project(x0, y1, z1), project(x0, y0, z1)));
        if (x1 < m_cameraX)
            p.drawPolygon(quad(project(x1, y0, z0), project(x1, y1, z0), project(x1, y1, z1), project(x1, y0, z1)));
        const QRectF front(project(x0, y1, z0), project(x1, y0, z0));
        p.setBrush(colour);
        p.drawRect(front);
        return front;
    };
    const auto carved = [&](const LaneArt::Sprite& face, const QRectF& front) {
        LaneArt::draw(p, face, front, 0.0, front.height() * pixels);
        p.setPen(QPen(kOutline, outline * 1.2));
        p.setBrush(Qt::NoBrush);
        p.drawRect(front);
    };

    // A soft shadow on the path under anything standing. A sliding block is
    // drawn where it has slid to.
    const double cx = laneX(Course::laneNow(o));
    p.setPen(Qt::NoPen);
    p.setBrush(QColor(0, 0, 0, 70));
    if (o.kind != Course::Kind::Log && floor == 0.0)
        p.drawPolygon(quad(project(cx - kLaneWidth * 0.5, 0, z0 - 0.2), project(cx + kLaneWidth * 0.5, 0, z0 - 0.2),
                           project(cx + kLaneWidth * 0.46, 0, z1 + 0.4), project(cx - kLaneWidth * 0.46, 0, z1 + 0.4)));

    const size_t look = size_t(o.look) % 4;
    switch (o.kind) {
    case Course::Kind::Crumble:
    case Course::Kind::Pit:
        break;   // part of the ground
    case Course::Kind::Vine: {
        const double anchor = laneX((o.from + o.lane) / 2.0);
        RunnerArt::paintVine(p, project(anchor, 5.0, z0), project(cx, 0.18, z0), kLaneWidth * 0.9 * sizeAt(z0), outline);
        break;
    }
    case Course::Kind::Log: {
        const double half = kLaneWidth * 0.48;
        RunnerArt::paintLog(p, QRectF(project(cx - half, Course::kRootHeight, z0), project(cx + half, 0, z0)),
                            o.z / m_course.speed(), outline);
        break;
    }
    case Course::Kind::Root: {
        // A fallen trunk across the lane; its cut ends show pale wood.
        const double half = kLaneWidth * 0.46;
        const QRectF front = box(cx - half, cx + half, floor, floor + Course::kRootHeight, kRoot, QColor(0xf4, 0x9a, 0x50),
                                 QColor(0xe8, 0xb8, 0x80));
        carved(art.trunkFaces[look], front);
        break;
    }
    case Course::Kind::Boulder: {
        // A round stone rolling at the runner: carved bands turn down its
        // face as it comes, so the roll reads.
        const double r = Course::kBoulderSize / 2.0;
        const double zc = (z0 + z1) / 2.0;
        const QPointF c = project(cx, r, zc);
        const double pr = r * sizeAt(zc);
        QRadialGradient body(c + QPointF(-pr * 0.35, -pr * 0.4), pr * 1.5);
        body.setColorAt(0.0, kStone.lighter(130));
        body.setColorAt(0.6, kStone);
        body.setColorAt(1.0, kStone.darker(170));
        p.setPen(QPen(kOutline, outline));
        p.setBrush(body);
        p.drawEllipse(c, pr, pr);
        const double turn = m_course.distance() * (1.0 + Course::kRollShare) / r + o.look;
        p.setPen(QPen(kStone.darker(200), std::max(0.8, pr * 0.12), Qt::SolidLine, Qt::RoundCap));
        for (int k = 0; k < 3; ++k) {
            const double a = turn + k * 2.0 * std::numbers::pi / 3.0;
            if (std::sin(a) <= 0.0)
                continue;   // round the back
            const double dy = -pr * std::cos(a);
            const double half = std::sqrt(std::max(0.0, pr * pr - dy * dy)) * 0.92;
            p.drawLine(c + QPointF(-half, dy), c + QPointF(half, dy));
        }
        break;
    }
    case Course::Kind::Block:
    case Course::Kind::Slider: {
        const double half = kLaneWidth * 0.43;
        const QRectF front = box(cx - half, cx + half, 0.0, Course::kBlockHeight, kStone, QColor(0x5c, 0xa0, 0x3a),
                                 kStone.darker(140));
        carved(art.blockFaces[look], front);
        break;
    }
    case Course::Kind::Lintel: {
        // A gateway: two carved posts and a slab across them.
        const double half = kLaneWidth * 0.48;
        const double post = kLaneWidth * 0.11;
        const double top = Course::kLintelClearance + 1.5;
        for (int side = -1; side <= 1; side += 2) {
            const double a = side < 0 ? cx - half : cx + half - post;
            const QRectF face = box(a, a + post, 0.0, top, kWall, kWall.lighter(125), kWall.darker(140));
            p.setPen(QPen(kWall.darker(170), std::max(0.6, sizeAt(z0) * 0.03)));
            p.drawLine(QPointF(face.center().x(), face.top() + 2), QPointF(face.center().x(), face.bottom() - 2));
        }
        const QRectF slab = box(cx - half, cx + half, Course::kLintelClearance, top, kWall, kWall.lighter(125),
                                kWall.darker(140));
        carved(art.gateFaces[look], slab);
        break;
    }
    }
    p.setOpacity(1.0);
}

void LaneView::paintLedge(QPainter& p, const Course::Ledge& l) const
{
    const double outline = outlineWidth();
    const double z0 = std::max(l.z, kNearest);
    const double z1 = l.far();
    if (z1 <= z0)
        return;
    p.setOpacity(clearness(l.z));
    const double cx = laneX(l.lane);
    const double x0 = cx - kLaneWidth * 0.45;
    const double x1 = cx + kLaneWidth * 0.45;
    const QColor stone(0xb4, 0x9c, 0x78);
    p.setPen(QPen(kOutline, outline));
    // The sides the camera can see, then the top, lit, then the face.
    p.setBrush(stone.darker(150));
    if (x0 > m_cameraX)
        p.drawPolygon(quad(project(x0, 0, z0), project(x0, l.top, z0), project(x0, l.top, z1), project(x0, 0, z1)));
    if (x1 < m_cameraX)
        p.drawPolygon(quad(project(x1, 0, z0), project(x1, l.top, z0), project(x1, l.top, z1), project(x1, 0, z1)));
    p.setBrush(stone.lighter(118));
    p.drawPolygon(quad(project(x0, l.top, z0), project(x1, l.top, z0), project(x1, l.top, z1), project(x0, l.top, z1)));
    // Joints across the top, every couple of metres, so its speed reads.
    p.setPen(QPen(stone.darker(135), std::max(0.6, sizeAt(z0) * 0.02)));
    const double first = std::ceil((m_course.distance() + z0) / 2.0) * 2.0 - m_course.distance();
    for (double z = first; z < z1; z += 2.0)
        p.drawLine(project(x0, l.top, z), project(x1, l.top, z));
    if (l.z >= kNearest) {
        const QRectF front(project(x0, l.top, z0), project(x1, 0, z0));
        p.setPen(QPen(kOutline, outline * 1.2));
        p.setBrush(stone);
        p.drawRect(front);
        // A mortar line across the face, and a pale lip along its top edge,
        // so the step up can be read from far off.
        p.setPen(QPen(stone.darker(150), std::max(0.6, sizeAt(z0) * 0.025)));
        p.drawLine(QPointF(front.left(), front.center().y()), QPointF(front.right(), front.center().y()));
        p.setPen(QPen(QColor(0xf6, 0xe8, 0xc4), std::max(1.0, sizeAt(z0) * 0.05), Qt::SolidLine, Qt::RoundCap));
        p.drawLine(front.topLeft(), front.topRight());
    }
    if (l.root) {
        Course::Obstacle trunk;
        trunk.kind = Course::Kind::Root;
        trunk.lane = l.lane;
        trunk.z = l.far() - Course::kRootDepth;
        trunk.depth = Course::kRootDepth;
        trunk.look = l.look;
        paintObstacle(p, trunk, l.top);
    }
    p.setOpacity(1.0);
}

void LaneView::paintCoin(QPainter& p, const Course::Coin& c) const
{
    // A coin a magnet has caught flies to the runner's middle.
    const double e = pulled(c);
    const double z = c.z * (1.0 - e);
    const double lane = c.lane + (m_course.lane() - c.lane) * e;
    const double height = c.height + (m_course.height() + Course::kStandHeight / 2.0 - c.height) * e;
    const double k = sizeAt(z);
    const QPointF at = project(laneX(lane), height, z);
    const double turn = std::abs(std::cos(m_time * 3.0 + c.z * 0.5));
    const double ry = (c.highRoute ? 0.33 : 0.26) * k;
    const double rx = ry * (0.3 + 0.7 * turn);
    // Fades as it passes the runner, gone by kCoinGone.
    const double passing = z >= 0.0 ? 1.0 : std::clamp(1.0 - z / kCoinGone, 0.0, 1.0);
    p.setOpacity(clearness(z) * passing);
    // A soft glow, the rim, the face, and a stamped star.
    QRadialGradient glow(at, ry * 2.2);
    glow.setColorAt(0.0, QColor(255, 220, 120, c.highRoute ? 170 : 90));
    glow.setColorAt(1.0, QColor(255, 220, 120, 0));
    p.setPen(Qt::NoPen);
    p.setBrush(glow);
    p.drawEllipse(at, ry * 2.2, ry * 2.2);
    p.setPen(QPen(kOutline, std::min(outlineWidth(), std::max(0.6, ry * 0.2))));
    p.setBrush(QColor(0xc8, 0x8a, 0x10));
    p.drawEllipse(at, rx, ry);
    QRadialGradient shine(at + QPointF(-rx * 0.3, -ry * 0.35), ry * 1.1);
    shine.setColorAt(0.0, QColor(0xff, 0xf4, 0xb0));
    shine.setColorAt(0.5, kGold);
    shine.setColorAt(1.0, c.highRoute ? kGold : QColor(0xd8, 0x98, 0x18));
    p.setPen(Qt::NoPen);
    p.setBrush(shine);
    p.drawEllipse(at, rx * 0.78, ry * 0.78);
    if (rx > 3.0) {
        QPainterPath star;
        for (int i = 0; i < 10; ++i) {
            const double a = -std::numbers::pi / 2.0 + i * std::numbers::pi / 5.0;
            const double r = (i % 2 == 0) ? 0.45 : 0.2;
            const QPointF pt = at + QPointF(std::cos(a) * rx * r, std::sin(a) * ry * r);
            if (i == 0)
                star.moveTo(pt);
            else
                star.lineTo(pt);
        }
        star.closeSubpath();
        p.setBrush(QColor(0xc0, 0x80, 0x10, 170));
        p.drawPath(star);
    }
    // Now and then a glint crosses it.
    const double glint = std::fmod(m_time * 0.7 + c.z * 0.13, 1.0);
    if (glint < 0.12) {
        const double g = std::sin(glint / 0.12 * std::numbers::pi) * ry * 0.9;
        const QPointF gc = at + QPointF(rx * 0.35, -ry * 0.4);
        p.setPen(QPen(QColor(255, 255, 240, 230), std::max(0.6, ry * 0.12), Qt::SolidLine, Qt::RoundCap));
        p.drawLine(gc - QPointF(g, 0), gc + QPointF(g, 0));
        p.drawLine(gc - QPointF(0, g), gc + QPointF(0, g));
    }
    p.setOpacity(1.0);
}

void LaneView::paintGem(QPainter& p, const Course::Obstacle& o) const
{
    const double z = o.z - Course::kGemBefore;
    const double k = sizeAt(z);
    // Held still, where the line it marks passes, in a soft teal glow.
    const QPointF at = project(laneX(o.lane), Course::kGemHeight, z);
    const double r = 0.3 * k;
    const double passing = z >= 0.0 ? 1.0 : std::clamp(1.0 - z / kCoinGone, 0.0, 1.0);
    p.setOpacity(clearness(z) * passing);
    QRadialGradient glow(at, r * 2.4);
    glow.setColorAt(0.0, QColor(kGem.red(), kGem.green(), kGem.blue(), 130));
    glow.setColorAt(1.0, QColor(kGem.red(), kGem.green(), kGem.blue(), 0));
    p.setPen(Qt::NoPen);
    p.setBrush(glow);
    p.drawEllipse(at, r * 2.4, r * 2.4);
    const double glint = 0.5 + 0.5 * std::sin(m_time * 4.0 + o.z);
    RunnerChrome::paintGem(p, at, r, o.gem, std::min(outlineWidth(), std::max(0.6, r * 0.12)), glint);
    p.setOpacity(1.0);
}

void LaneView::paintPickup(QPainter& p, const Course::Pickup& u) const
{
    const double k = sizeAt(u.z);
    // It bobs gently over the path, in a soft magenta glow.
    const QPointF at = project(laneX(u.lane), u.height + 0.2 + 0.08 * std::sin(m_time * 3.0 + u.z), u.z);
    const double r = 0.34 * k;
    const double passing = u.z >= 0.0 ? 1.0 : std::clamp(1.0 - u.z / kCoinGone, 0.0, 1.0);
    p.setOpacity(clearness(u.z) * passing);
    QRadialGradient glow(at, r * 2.2);
    glow.setColorAt(0.0, QColor(kPickupRim.red(), kPickupRim.green(), kPickupRim.blue(), 120));
    glow.setColorAt(1.0, QColor(kPickupRim.red(), kPickupRim.green(), kPickupRim.blue(), 0));
    p.setPen(Qt::NoPen);
    p.setBrush(glow);
    p.drawEllipse(at, r * 2.2, r * 2.2);
    RunnerChrome::paintPickup(p, at, r, u.power, std::min(outlineWidth(), std::max(0.6, r * 0.12)));
    p.setOpacity(1.0);
}

void LaneView::paintShield(QPainter& p) const
{
    const double left = m_course.perks().left(RunPerks::Power::Shield);
    if (left <= 0.0)
        return;
    const double k = sizeAt(0.0);
    const bool low = m_course.sliding() || m_course.over();
    const QPointF centre = project(laneX(m_course.lane()), m_course.height() + (low ? 0.4 : 0.88), 0.0);
    paintShieldBubble(p, centre, (low ? 0.7 : 0.62) * k, (low ? 0.5 : 1.02) * k,
                      1.0 - 0.6 * powerWarning(left, m_time), outlineWidth());
}

void LaneView::paintRunner(QPainter& p) const
{
    const double outline = outlineWidth();
    const double x = laneX(m_course.lane());
    const double k = sizeAt(0.0);

    // The shadow stays on the path or the ledge below, shrinking as the
    // runner rises.
    const double floor = m_course.floorBelow();
    const QPointF ground = project(x, floor, 0);
    const double lift = std::clamp(1.0 - (m_course.height() - floor) / 2.0, 0.3, 1.0);
    QRadialGradient shadow(ground, 0.4 * k * lift);
    shadow.setColorAt(0.0, QColor(0, 0, 0, int(130 * lift)));
    shadow.setColorAt(1.0, QColor(0, 0, 0, 0));
    p.setPen(Qt::NoPen);
    p.setBrush(shadow);
    p.drawEllipse(ground, 0.4 * k * lift, 0.13 * k * lift);

    if (m_course.hurtLeft() > 0.0 && std::fmod(m_course.hurtLeft(), 0.2) < 0.1)
        p.setOpacity(0.35);

    const QColor skin(0xf2, 0xc4, 0x90);
    const QColor hair(0x3a, 0x24, 0x18);
    const QColor tunic(0xf2, 0x8a, 0x22);
    const QColor trousers(0x3c, 0x4c, 0x70);
    const QColor boot(0x5a, 0x38, 0x1c);
    const QColor sole(0xc8, 0xa4, 0x78);
    const QColor scarf(0x1c, 0xc8, 0xb4);
    const QColor leather(0x7a, 0x4a, 0x24);

    const bool sliding = m_course.sliding() || m_course.over();
    const bool flying = m_course.airborne() && !sliding;
    const bool running = m_course.phase() == Course::Phase::Running;
    const double stride = m_course.distance() / kStrideMetres;

    // Drawn in metres about the feet, y up, then placed and leant into a
    // switch.
    p.save();
    p.translate(project(x, m_course.height(), 0));
    p.scale(k, -k);
    p.rotate(effects::motion(std::clamp((m_course.targetLane() - m_course.lane()) * 14.0, -10.0, 10.0)));
    if (m_landAge < 0.16 && !sliding) {
        const double squash = effects::motion(1.0 - m_landAge / 0.16);
        p.scale(1.0 + 0.08 * squash, 1.0 - 0.12 * squash);
    }
    const double o = outline / k;
    const auto limb = [&](QPointF a, QPointF b, double w, const QColor& c) {
        p.setPen(QPen(kOutline, w + 2.0 * o, Qt::SolidLine, Qt::RoundCap, Qt::RoundJoin));
        p.drawLine(a, b);
        p.setPen(QPen(c, w, Qt::SolidLine, Qt::RoundCap, Qt::RoundJoin));
        p.drawLine(a, b);
        // Light down the sun's side.
        p.setPen(QPen(c.lighter(130), w * 0.3, Qt::SolidLine, Qt::RoundCap));
        p.drawLine(a + QPointF(w * 0.22, 0), b + QPointF(w * 0.22, 0));
    };

    const double bob = running && !sliding && !flying ? std::abs(std::sin(stride)) * 0.035 : 0.0;
    const double hipY = (sliding ? 0.32 : 0.92) + bob;
    const double shoulderY = (sliding ? 0.78 : 1.42) + bob;
    const double headY = (sliding ? 0.92 : 1.57) + bob;

    // Legs: from behind, a foot lifted is a foot drawn higher and shorter,
    // and its sole shows.
    for (int i = 0; i < 2; ++i) {
        const double side = i == 0 ? -1.0 : 1.0;
        double footUp = 0.0;
        if (flying)
            footUp = 0.32;
        else if (running && !sliding)
            footUp = std::max(0.0, std::sin(stride + i * std::numbers::pi)) * 0.34;
        const QPointF hip(side * 0.1, hipY);
        const QPointF foot(side * 0.13, sliding ? 0.06 : footUp);
        const QPointF knee((hip.x() + foot.x()) / 2.0 + side * 0.03, (hip.y() + foot.y()) / 2.0 + footUp * 0.3);
        limb(hip, knee, 0.15, trousers);
        limb(knee, foot, 0.13, trousers);
        limb(foot, foot + QPointF(0, 0.05), 0.16, boot);
        if (footUp > 0.1) {
            p.setPen(QPen(kOutline, o));
            p.setBrush(sole);
            p.drawRoundedRect(QRectF(foot.x() - 0.075, foot.y() - 0.04, 0.15, 0.07), 0.03, 0.03);
        }
    }

    // Arms swing against the legs.
    for (int i = 0; i < 2; ++i) {
        const double side = i == 0 ? -1.0 : 1.0;
        const double swing = running && !sliding ? std::sin(stride + i * std::numbers::pi) * 0.1 : 0.0;
        const QPointF shoulder(side * 0.2, shoulderY - 0.04);
        const QPointF elbow(side * 0.27, shoulderY - 0.26 + swing);
        const QPointF hand(side * (flying ? 0.42 : 0.24), shoulderY - (flying ? 0.2 : 0.46) + swing * 1.6);
        limb(shoulder, elbow, 0.1, tunic.darker(108));
        limb(elbow, hand, 0.085, skin);
    }

    // The tunic, lit from the right, with a belt and a satchel strap.
    QPainterPath body;
    body.moveTo(-0.17, hipY - 0.07);
    body.lineTo(0.17, hipY - 0.07);
    body.lineTo(0.22, shoulderY);
    body.quadTo(0.0, shoulderY + 0.05, -0.22, shoulderY);
    body.closeSubpath();
    QLinearGradient cloth(QPointF(-0.22, 0), QPointF(0.22, 0));
    cloth.setColorAt(0.0, tunic.darker(125));
    cloth.setColorAt(0.65, tunic);
    cloth.setColorAt(1.0, tunic.lighter(118));
    p.setPen(QPen(kOutline, o));
    p.setBrush(cloth);
    p.drawPath(body);
    p.setPen(QPen(tunic.darker(140), o * 0.8));
    p.drawLine(QPointF(0.0, hipY), QPointF(0.0, shoulderY - 0.05));
    p.setPen(QPen(kOutline, o));
    p.setBrush(leather);
    p.drawRect(QRectF(-0.175, hipY - 0.01, 0.35, 0.06));
    p.setBrush(kGold);
    p.drawRect(QRectF(-0.03, hipY - 0.005, 0.06, 0.05));
    p.setPen(QPen(leather, 0.045, Qt::SolidLine, Qt::FlatCap));
    p.drawLine(QPointF(-0.19, shoulderY - 0.02), QPointF(0.16, hipY + 0.02));
    p.setPen(QPen(kOutline, o));
    p.setBrush(leather);
    p.drawRoundedRect(QRectF(0.11, hipY - 0.1, 0.13, 0.13), 0.03, 0.03);

    // The pack on its back, a rolled blanket strapped over it.
    {
        const double mid = (hipY + shoulderY) / 2.0 + 0.03;
        p.setPen(QPen(kOutline, o));
        QLinearGradient hide(QPointF(-0.16, 0), QPointF(0.16, 0));
        hide.setColorAt(0.0, leather.darker(120));
        hide.setColorAt(0.7, leather);
        hide.setColorAt(1.0, leather.lighter(122));
        p.setBrush(hide);
        p.drawRoundedRect(QRectF(-0.16, mid - 0.2, 0.32, 0.4), 0.06, 0.06);
        p.setBrush(leather.lighter(112));
        p.drawRoundedRect(QRectF(-0.15, mid + 0.04, 0.3, 0.15), 0.05, 0.05);
        p.setBrush(kGold.darker(115));
        p.drawRect(QRectF(-0.025, mid + 0.02, 0.05, 0.05));
        QLinearGradient roll(QPointF(0, shoulderY - 0.02), QPointF(0, shoulderY + 0.1));
        roll.setColorAt(0.0, QColor(0xa8, 0x94, 0x6c));
        roll.setColorAt(1.0, QColor(0xd8, 0xc8, 0xa0));
        p.setBrush(roll);
        p.drawRoundedRect(QRectF(-0.2, shoulderY - 0.03, 0.4, 0.11), 0.055, 0.055);
        p.setPen(QPen(leather.darker(140), 0.025));
        p.drawLine(QPointF(-0.1, shoulderY - 0.03), QPointF(-0.1, shoulderY + 0.08));
        p.drawLine(QPointF(0.1, shoulderY - 0.03), QPointF(0.1, shoulderY + 0.08));
    }

    // The scarf, streaming back towards the camera, which from behind is
    // down and out to one side.
    QPainterPath tail;
    const QPointF neck(0.04, shoulderY + 0.02);
    tail.moveTo(neck);
    for (int i = 1; i <= 4; ++i)
        tail.lineTo(neck + QPointF(0.05 * i + std::sin(m_time * 14.0 + i * 1.3) * 0.025 * i, -0.09 * i));
    p.setBrush(Qt::NoBrush);
    p.setPen(QPen(kOutline, 0.08 + 2.0 * o, Qt::SolidLine, Qt::RoundCap, Qt::RoundJoin));
    p.drawPath(tail);
    p.setPen(QPen(scarf, 0.08, Qt::SolidLine, Qt::RoundCap, Qt::RoundJoin));
    p.drawPath(tail);
    limb(QPointF(-0.13, shoulderY + 0.01), QPointF(0.13, shoulderY + 0.01), 0.08, scarf);

    // The back of the head: hair with a sheen, the ears showing.
    p.setPen(QPen(kOutline, o));
    p.setBrush(skin);
    p.drawEllipse(QPointF(-0.13, headY), 0.035, 0.05);
    p.drawEllipse(QPointF(0.13, headY), 0.035, 0.05);
    QRadialGradient sheen(QPointF(0.05, headY + 0.06), 0.16);
    sheen.setColorAt(0.0, hair.lighter(170));
    sheen.setColorAt(1.0, hair);
    p.setBrush(sheen);
    p.drawEllipse(QPointF(0, headY), 0.13, 0.14);
    // A tail of hair that swings with the stride.
    {
        const double swing = running && !sliding ? std::sin(stride) * 0.05 : std::sin(m_time * 2.0) * 0.01;
        QPainterPath hairTail;
        hairTail.moveTo(0.0, headY - 0.06);
        hairTail.quadTo(QPointF(swing * 0.5, headY - 0.16), QPointF(swing, headY - 0.25));
        p.setBrush(Qt::NoBrush);
        p.setPen(QPen(kOutline, 0.07 + 2.0 * o, Qt::SolidLine, Qt::RoundCap));
        p.drawPath(hairTail);
        p.setPen(QPen(hair, 0.07, Qt::SolidLine, Qt::RoundCap));
        p.drawPath(hairTail);
        p.setPen(QPen(hair.lighter(160), 0.02, Qt::SolidLine, Qt::RoundCap));
        p.drawPath(hairTail.translated(0.015, 0));
    }

    p.restore();
    p.setOpacity(1.0);
}

void LaneView::paintLeaves(QPainter& p) const
{
    // Leaves fall where the season has them, in its colours.
    const Biomes::Look look = Biomes::at(m_course.distance()).main();
    const Biomes::Weather weather = Biomes::weather(look);
    if (weather != Biomes::Weather::Motes && weather != Biomes::Weather::Leaves)
        return;
    p.setPen(Qt::NoPen);
    int which = 0;
    for (const Leaf& l : m_leaves) {
        const QColor colour = Biomes::leafColour(look, which++);
        p.save();
        p.translate(l.at);
        p.rotate(l.angle);
        p.setBrush(colour);
        p.drawEllipse(QPointF(0, 0), 4.5, 2.0);
        p.setPen(QPen(colour.darker(150), 0.6));
        p.drawLine(QPointF(-4, 0), QPointF(4, 0));
        p.restore();
    }
}

void LaneView::paintAir(QPainter& p) const
{
    // What drifts in the air is the season's (GHUB-0260): motes in the
    // jungle, leaves in autumn, snow, and dust in the dry season.
    const Biomes::Place place = Biomes::at(m_course.distance());
    const QRectF area(0, 0, kCanvasW, kCanvasH);
    RunnerArt::paintWeather(p, place.from, 1.0 - place.blend, m_time, 0.0, area, 1.0, m_mote);
    if (place.blend > 0.0)
        RunnerArt::paintWeather(p, place.to, place.blend, m_time, 0.0, area, 1.0, m_mote);
}

void LaneView::paintEffects(QPainter& p) const
{
    paintParticles(p, m_particles);
}

void LaneView::paintStreaks(QPainter& p) const
{
    // From past half the climb to the cruise they fade in, rushing out
    // from the far end of the path over the sky and the sides, never across
    // the path itself. Each is placed by the distance run, so a held shot
    // shows the same streaks every time.
    const double pace = (m_course.speed() - Course::kStartSpeed) / (Course::kCruiseSpeed - Course::kStartSpeed);
    const double strength = effects::motion(std::clamp((pace - 0.55) / 0.45, 0.0, 1.0));
    if (strength <= 0.0 || m_course.phase() != Course::Phase::Running)
        return;
    const QPointF far(kCanvasW / 2.0, kHorizon);
    const int count = effects::particles(22);
    // What drifts in the air may leave the painter faded.
    p.save();
    p.setOpacity(1.0);
    for (int i = 0; i < count; ++i) {
        const auto n = std::uint32_t(i);
        const double a = fraction(n * 2654435761U + 17U);
        const double b = fraction(n * 2246822519U + 5U);
        // Upwards and out to either side, a little below level at most.
        const double angle = -std::numbers::pi - 0.25 + a * (std::numbers::pi + 0.5);
        const QPointF way(std::cos(angle), std::sin(angle));
        const double out = 60.0 + std::fmod(m_course.distance() * (6.0 + 4.0 * b) + a * 997.0, 280.0);
        const double length = 20.0 + out * 0.25;
        const QPointF from = far + way * out;
        const QPointF to = far + way * (out + length);
        const int alpha = int(170 * strength * std::min(1.0, (out - 60.0) / 80.0));
        QLinearGradient trail(from, to);
        trail.setColorAt(0.0, QColor(255, 255, 255, 0));
        trail.setColorAt(1.0, QColor(255, 255, 255, alpha));
        p.setPen(QPen(QBrush(trail), 1.7, Qt::SolidLine, Qt::RoundCap));
        p.drawLine(from, to);
    }
    p.restore();
}

void LaneView::paintPopups(QPainter& p) const
{
    QFont f = font();
    f.setBold(true);
    f.setPixelSize(Legibility::instance().enabled() ? 18 : 14);
    RunnerChrome::paintPopups(p, m_popups, f);
}

void LaneView::paintSign(QPainter& p, QPointF c, double r, Sign sign, double outline)
{
    // A round badge: dark with a gold rim and a gold arrow for something to
    // jump or slide, red with a white cross for a block to go round.
    QRadialGradient fill(c + QPointF(-r * 0.3, -r * 0.3), r * 1.3);
    if (sign == Sign::GoRound) {
        fill.setColorAt(0.0, QColor(0xe8, 0x50, 0x40));
        fill.setColorAt(1.0, QColor(0x98, 0x1c, 0x18));
    } else {
        fill.setColorAt(0.0, QColor(0x3a, 0x44, 0x66));
        fill.setColorAt(1.0, QColor(0x14, 0x1a, 0x30));
    }
    p.setPen(QPen(kOutline, outline * 1.4));
    p.setBrush(fill);
    p.drawEllipse(c, r, r);
    p.setPen(QPen(sign == Sign::GoRound ? QColor(0xff, 0xe8, 0xe0) : kGold, r * 0.14));
    p.setBrush(Qt::NoBrush);
    p.drawEllipse(c, r * 0.86, r * 0.86);
    if (sign == Sign::GoRound) {
        p.setPen(QPen(QColor(255, 255, 255), r * 0.26, Qt::SolidLine, Qt::RoundCap));
        p.drawLine(c + QPointF(-r * 0.36, -r * 0.36), c + QPointF(r * 0.36, r * 0.36));
        p.drawLine(c + QPointF(r * 0.36, -r * 0.36), c + QPointF(-r * 0.36, r * 0.36));
        return;
    }
    const double d = sign == Sign::Slide ? 1.0 : -1.0;
    QPainterPath arrow;
    arrow.moveTo(c + QPointF(0, d * r * 0.62));
    arrow.lineTo(c + QPointF(-r * 0.5, d * r * 0.02));
    arrow.lineTo(c + QPointF(-r * 0.2, d * r * 0.02));
    arrow.lineTo(c + QPointF(-r * 0.2, -d * r * 0.58));
    arrow.lineTo(c + QPointF(r * 0.2, -d * r * 0.58));
    arrow.lineTo(c + QPointF(r * 0.2, d * r * 0.02));
    arrow.lineTo(c + QPointF(r * 0.5, d * r * 0.02));
    arrow.closeSubpath();
    p.setPen(QPen(kOutline, outline));
    p.setBrush(kGold);
    p.drawPath(arrow);
}

void LaneView::paintSigns(QPainter& p) const
{
    // Under each lane, a sign for what the next row holds in it, for the
    // last couple of seconds before the row arrives.
    const std::array<Sign, Course::kLanes> now = signs();
    if (std::all_of(now.begin(), now.end(), [](Sign s) { return s == Sign::None; }))
        return;
    const double r = Legibility::instance().enabled() ? 18.0 : 15.0;
    const double pulse = 1.0 + 0.06 * std::sin(m_time * 9.0);
    for (int lane = 0; lane < Course::kLanes; ++lane) {
        if (now[size_t(lane)] == Sign::None)
            continue;
        const QPointF c(project(laneX(lane), 0, -0.6).x(), kCanvasH - r - 3.0);
        paintSign(p, c, r * pulse, now[size_t(lane)], outlineWidth());
    }
}

void LaneView::paintHud(QPainter& p) const
{
    const int best = std::max(m_table.isEmpty() ? 0 : m_table.first(), m_course.score());
    // The start card sits over the line under the score, so it waits for the run.
    const bool ready = m_course.phase() == Course::Phase::Ready;
    RunnerChrome::paintScoreStrip(
        p, { .strip = hudStripRect(),
             .s = scale(),
             .legible = Legibility::instance().enabled(),
             .hearts = m_course.hearts(),
             .maxHearts = Course::kHearts,
             .guardianStep = m_course.over() ? 0 : m_course.perks().guardianStep(),
             .score = tr("Score %1").arg(m_course.score()),
             .best = (m_course.relaxed() ? tr("Relaxed best %1") : tr("Best %1")).arg(best),
             .under = ready ? QString() : tr("%1 m   %2 coins").arg(m_course.metres()).arg(m_course.coinsTaken()),
             .big = canvasFont(17),
             .small = canvasFont(13, false),
             .powers = { m_course.perks().left(RunPerks::Power::Shield),
                         m_course.perks().left(RunPerks::Power::Magnet),
                         m_course.perks().left(RunPerks::Power::Double) },
             .time = m_time,
             .multiplier = m_course.perks().multiplier(),
             .base = m_course.perks().base(),
             .chain = m_course.perks().chain() });
    // The set of the season the runner is in (GHUB-0425).
    const Biomes::Look season = Biomes::at(m_course.distance()).main();
    paintGemSet(p, hudStripRect(), scale(), RunnerView::gemsIn(m_gems, season));
}

QRectF LaneView::hudStripRect() const
{
    const QRectF f = canvasRect();
    const double s = scale();
    return QRectF(f.left() + 10 * s, f.top() + 6 * s, f.width() - 20 * s, 26 * s);
}

QRectF LaneView::panelRect(double heightUnits, double centre) const
{
    const QRectF f = canvasRect();
    const double s = scale();
    const bool legible = Legibility::instance().enabled();
    const double panelW = std::min(f.width() - 30 * s, 400 * s);
    const double h = std::min(f.height() - 20 * s, heightUnits * s * (legible ? 1.2 : 1.0));
    return QRectF(f.center().x() - panelW / 2.0, f.top() + centre * s - h / 2.0, panelW, h);
}

QRectF LaneView::readyPanelRect() const
{
    // Higher than the others, so the runner waiting below stays in view, but
    // never over the score plate: the taller legible card would reach it.
    QRectF r = panelRect(readyUnits(), 126.0);
    const double s = scale();
    const double plateBottom = scorePlaqueRect().bottom();
    if (r.top() < plateBottom + 2 * s)
        r.moveTop(plateBottom + 2 * s);
    r.setBottom(std::min(r.bottom(), canvasRect().bottom() - 4 * s));
    return r;
}

double LaneView::readyUnits() const
{
    // The title, two lines of keys, the signs' legend, the goals' heading
    // and three goals, and the line to start; one line more when it names the
    // Relaxed pace.
    return 237.0 + (m_course.relaxed() ? 20.0 : 0.0);
}

QRectF LaneView::summaryRect() const
{
    // Below the score plate, as wide as two columns need, in the middle of
    // the room left.
    const QRectF f = canvasRect();
    const double s = scale();
    const double w = std::min(f.width() - 30 * s, RunnerChrome::kRunSummaryWidthUnits * s);
    const double top = scorePlaqueRect().bottom() + 4 * s;
    const double room = f.bottom() - 4 * s - top;
    const double h = std::min(room, RunnerChrome::kRunSummaryUnits * s * (Legibility::instance().enabled() ? 1.2 : 1.0));
    return QRectF(f.center().x() - w / 2.0, top + (room - h) / 2.0, w, h);
}

QRectF LaneView::scorePlaqueRect() const
{
    const double s = scale();
    const QRectF strip = hudStripRect();
    const bool ready = m_course.phase() == Course::Phase::Ready;
    return QRectF(strip.left(), strip.top() - 2 * s, strip.width(), RunnerChrome::scorePlaqueHeight(strip, s, !ready));
}

void LaneView::paintPanel(QPainter& p, const QRectF& r) const
{
    RunnerChrome::paintPanel(p, r, RunnerChrome::runnerPanel());
}

void LaneView::paintOverlay(QPainter& p) const
{
    const QRectF f = canvasRect();
    const double s = scale();
    const bool legible = Legibility::instance().enabled();

    const auto line = [&](const QRectF& r, const QString& text, double size, const QColor& c,
                          bool bold = true) {
        p.setFont(canvasFont(size, bold));
        shadowedText(p, r, Qt::AlignCenter | Qt::TextWordWrap, text, c, 220);
    };

    if (m_seasonAge < 3.0 && !m_course.over() && !m_pause->isChecked()) {
        QString hint;
        switch (m_lookShown) {
        case Biomes::Look::Jungle: hint = tr("Vines sweep the marked lanes"); break;
        case Biomes::Look::Autumn: hint = tr("Jump or dodge falling logs"); break;
        case Biomes::Look::Winter: hint = tr("Ice slows lane changes"); break;
        case Biomes::Look::Dry: hint = tr("Hop off cracked tiles"); break;
        }
        line(QRectF(f.left(), f.top() + 62 * s, f.width(), 36 * s), Biomes::name(m_lookShown), 24, kGold);
        line(QRectF(f.left(), f.top() + 99 * s, f.width(), 28 * s), hint, 18, kInk);
    } else if (m_bannerAge < 1.8 && !m_banner.isEmpty() && !m_course.over() && !m_pause->isChecked()) {
        const double fade = std::clamp(std::min(m_bannerAge * 5.0, (1.8 - m_bannerAge) * 2.5), 0.0, 1.0);
        p.save();
        p.setOpacity(fade);
        line(RunnerChrome::bannerRect(f, 64, s, canvasFont(26, true), m_banner), m_banner, 26, kGold);
        p.restore();
    }

    // Panels sit in the sky, above the path, so the runner stays in view.
    if (m_course.over()) {
        paintRunSummary(p, { .panel = summaryRect(),
                             .s = s,
                             .legible = legible,
                             .score = m_course.score(),
                             .rank = m_rank,
                             .bestBefore = m_bestBefore,
                             .relaxed = m_course.relaxed(),
                             .caught = m_course.perks().caught(),
                             .table = m_table,
                             .goals = m_goals.goals(),
                             .font = [this](double units, bool bold) { return canvasFont(units, bold); } });
        return;
    }

    const bool paused = m_pause->isChecked();
    if (paused || m_course.phase() == Course::Phase::Ready) {
        // Higher than the others, so the runner waiting below shows under it.
        const QRectF panel = readyPanelRect();
        paintPanel(p, panel);
        // Rows in canvas units, scaled to the card's own height.
        const double u = panel.height() / readyUnits();
        double y = panel.top() + 6 * u;
        const auto row = [&](double units) {
            const QRectF r(panel.left(), y, panel.width(), units * u);
            y += units * u;
            return r;
        };
        line(row(32), paused ? tr("Paused") : tr("Ruin Runner Lanes"), 28, kGold);
        line(row(20), tr("Left and Right change lane."), 15, kInk, false);
        line(row(20), tr("Space or Up jumps.  Down slides."), 15, kInk, false);
        if (m_course.relaxed())
            line(row(20), tr("Relaxed pace: a lower top speed"), 15, kGold);
        // What the signs under the lanes mean.
        const QRectF legendRow = row(48);
        const double r = 12 * u;
        const std::array<Sign, 3> legend { Sign::Jump, Sign::Slide, Sign::GoRound };
        const std::array<QString, 3> words { tr("Jump"), tr("Slide"), tr("Go round") };
        const double third = panel.width() / 3.0;
        for (size_t i = 0; i < legend.size(); ++i) {
            const double cx = panel.left() + third * (double(i) + 0.5);
            paintSign(p, QPointF(cx, legendRow.top() + 2 * u + r), r, legend[i], outlineWidth());
            line(QRectF(cx - third / 2.0, legendRow.top() + 4 * u + 2.0 * r, third, 18 * u), words[i], 13, kInk,
                 false);
        }
        line(row(20), goalsHeading(m_goalsMetBefore), 15, kGold);
        const double inset = panel.width() * 0.16;
        for (const RunGoals::Goal& g : m_goals.goals())
            paintGoalLine(p, row(19).adjusted(inset, 0, -inset / 2.0, 0), g, canvasFont(14, false), s);
        line(row(26), paused ? tr("Press P to carry on") : tr("Press Space to start"), 17, kGold);
    }
}

// ---- input ----

void LaneView::keyPressEvent(QKeyEvent* event)
{
    if (m_pause->isChecked()) {
        GameView::keyPressEvent(event);
        return;
    }
    switch (event->key()) {
    case Qt::Key_Space:
    case Qt::Key_Up:
    case Qt::Key_W:
    case Qt::Key_Return:
    case Qt::Key_Enter:
        if (event->isAutoRepeat())
            break;
        if (m_course.over()) {
            newGame();
            break;
        }
        m_course.jump();
        break;
    case Qt::Key_Left:
    case Qt::Key_A:
    case Qt::Key_Right:
    case Qt::Key_D:
        // One lane a press; a held key does not sweep across.
        if (!event->isAutoRepeat() && !m_course.over())
            m_course.steer(event->key() == Qt::Key_Left || event->key() == Qt::Key_A ? -1 : 1);
        break;
    case Qt::Key_Down:
    case Qt::Key_S:
        m_slideKey = true;
        break;
    default:
        GameView::keyPressEvent(event);
        return;
    }
    m_course.setSlide(m_slideKey || m_slideButton);
    readEvents();
    update();
}

void LaneView::keyReleaseEvent(QKeyEvent* event)
{
    if (event->isAutoRepeat()) {
        GameView::keyReleaseEvent(event);
        return;
    }
    switch (event->key()) {
    case Qt::Key_Down:
    case Qt::Key_S:
        m_slideKey = false;
        break;
    default:
        GameView::keyReleaseEvent(event);
        return;
    }
    m_course.setSlide(m_slideKey || m_slideButton);
}

void LaneView::mousePressEvent(QMouseEvent* event)
{
    setFocus();
    if (m_pause->isChecked())
        return;
    if (event->button() == Qt::LeftButton) {
        if (m_course.over()) {
            newGame();
            return;
        }
        // The left third of the play steers left, the right third right, and
        // the middle jumps.
        const QRectF f = canvasRect();
        const double across = (event->position().x() - f.left()) / f.width();
        if (across < 1.0 / 3.0)
            m_course.steer(-1);
        else if (across > 2.0 / 3.0)
            m_course.steer(1);
        else
            m_course.jump();
    } else if (event->button() == Qt::RightButton) {
        m_slideButton = true;
    }
    m_course.setSlide(m_slideKey || m_slideButton);
    readEvents();
    update();
}

void LaneView::mouseReleaseEvent(QMouseEvent* event)
{
    if (event->button() == Qt::RightButton) {
        m_slideButton = false;
        m_course.setSlide(m_slideKey || m_slideButton);
    }
    GameView::mouseReleaseEvent(event);
}

void LaneView::focusOutEvent(QFocusEvent* event)
{
    releaseKeys();
    GameView::focusOutEvent(event);
}

// How to play (GHUB-0016). Written for this collection from what this file
// and lanecourse.cpp do: the points are RunnerCourse::kCoinPoints and a metre
// each, the hearts kHearts, the keys keyPressEvent() and buildActions().
QString LaneView::rulesText() const
{
    return tr(
        "<h3>The aim</h3>"
        "<p>Run into the jungle ruins along three lanes for as long as you can. "
        "Change lane, jump and slide past what is in your way, pick up coins, and "
        "beat your best score. The best scores are shared with Ruin Runner.</p>"

        "<h3>How it plays</h3>"
        "<ul>"
        "<li>The run waits until you press Space.</li>"
        "<li>The runner keeps running on its own. The pace starts gently and rises "
        "the longer the run lasts, up to a top speed.</li>"
        "<li>Further in, the rows come closer together, and more of them fill two "
        "or three lanes. A row never fills all three with blocks, so there is "
        "always a way through.</li>"
        "<li>In autumn, a growing shadow warns of a falling log. Jump it or change lane. "
        "Later, logs can cover two lanes.</li>"
        "<li>Winter ice slows lane changes. Start across early.</li>"
        "<li>In the dry season, jump the cracked tiles or change lane before they give way.</li>"
        "<li>When the jungle returns, avoid swinging vines. The signs show the lanes "
        "they will sweep as you arrive.</li>"
        "<li>Go round the tall carved blocks by changing lane.</li>"
        "<li>Jump over fallen trunks and pits.</li>"
        "<li>Further in, a grey boulder rolls down a lane at you, faster than the "
        "path comes: jump it sooner than it looks, or change lane.</li>"
        "<li>Later still, a carved block slides across from the next lane. The sign "
        "under the lanes shows where it will stop; go round it there.</li>"
        "<li>Slide under the gateways. Each has a gold band along its lower edge.</li>"
        "<li>Large bright coins lead up a row of stone platforms in one lane. "
        "Jump onto the first, then jump the trunks and gaps for extra coins. "
        "For an easier way through, take either other lane.</li>"
        "<li>Every row leaves a way through. A line of coins often leads to it.</li>"
        "<li>Now and then a gem sits low just before a fallen trunk: a teal jewel, "
        "round, a diamond or a triangle. Only a jump begun late takes it, and it is "
        "yours only if you then clear that trunk without a knock; run into it and "
        "the gem is lost. Each season has a set of the three shapes to find, shown "
        "under your best score: a filled gem for one found, an outline for one still "
        "to find. Gems are kept between runs and shared by both Ruin Runners.</li>"
        "<li>Now and then a round token with a pink rim ends that line. Run into it: "
        "a shield (a blue crest) takes the next knock without costing a heart; a magnet "
        "(a horseshoe) pulls in coins from every lane; a cross and a 2 make every coin pay "
        "twice. Each lasts a few seconds, shown under the hearts as a ring that empties "
        "and the seconds left. The token there pulses as it is about to end.</li>"
        "<li>A couple of seconds before a row arrives, a sign under each lane says "
        "what is in it: an arrow up to jump, an arrow down to slide, a red cross to "
        "go round. A lane with no sign is clear.</li>"
        "<li>Obstacles come in short patterns with a beat of their own, such as a "
        "steady three or a quick pair. The run starts with easy ones and works up to "
        "hard ones, and after each hard pattern comes a breather with coins.</li>"
        "<li>Every jump is the same height. A jump pressed just before landing "
        "happens as soon as you land.</li>"
        "<li>You have %1 hearts. Each hit or fall costs one, and the runner "
        "flickers for a moment, when nothing can hurt it. Lose the last heart and the run ends.</li>"
        "<li>The stone guardian steps closer with each hit or fall, even if a shield takes it. "
        "A third stumble catches you, even with hearts left. Each %7 seconds without a stumble "
        "puts it one step farther back.</li>"
        "<li>A rare heart on an upper ledge restores one heart, or pays %8 coins if full. "
        "On a high route, stay up all the way to the last ledge to take it.</li>"
        "</ul>"

        "<h3>Scoring</h3>"
        "<ul>"
        "<li>One point for every metre run.</li>"
        "<li>%2 points for every coin.</li>"
        "<li>%4 points for a near miss: passing very close to something without "
        "touching it. A spark and the words Close! show it.</li>"
        "<li>%5 coins in a row, or a near miss, raise the score multiplier by one, "
        "up to %6 times at the starting base. A bar beside the score "
        "fills with the coins in the row. Coins and near misses pay times the "
        "multiplier. A missed coin starts the row again. A hit without a shield "
        "puts the multiplier back to its base.</li>"
        "<li>Your %3 best scores are kept, and shown when a run ends, with how far "
        "short of your best the run came.</li>"
        "<li>Each run sets three goals, listed at the start and when paused: collect so many "
        "coins, run so far, make so many near misses, and the like. An empty ring "
        "marks a goal still to do, and a gold disc with a tick one met. A banner "
        "cheers each goal as you meet it, and the end of the run shows how far each "
        "came. Meet all three to raise the base and the maximum by one for the "
        "rest of the run and get three fresh goals at the same level. Both runners "
        "count goals together to set the level of your next run.</li>"
        "</ul>"

        "<h3>Controls</h3>"
        "<ul>"
        "<li>Left or A, Right or D: change lane, one lane a press.</li>"
        "<li>Space, Up, W or Enter: jump.</li>"
        "<li>Down or S: slide, for as long as you hold it. In the air it drops you faster.</li>"
        "<li>A left click on the left or right third of the play changes lane; in the "
        "middle it jumps. Holding the right mouse button slides.</li>"
        "<li>P, or the Pause button: pause, and press again to carry on.</li>"
        "<li>The Relaxed pace button: a lower top speed, for more time to read the path. "
        "Its best scores are kept apart from the full pace's. Pressed before a run it "
        "takes effect at once; during a run, from the next one. It is remembered, and "
        "both Ruin Runners share it.</li>"
        "<li>When a run ends, Space or a click starts the next.</li>"
        "<li>New Game button, or Ctrl+N: start again.</li>"
        "<li>If you leave for another game, this one pauses until you come back.</li>"
        "</ul>")
        .arg(Course::kHearts)
        .arg(RunnerCourse::kCoinPoints)
        .arg(RunnerChrome::kTableSize)
        .arg(RunPerks::kNearMissPoints)
        .arg(RunPerks::kChainCoins)
        .arg(RunPerks::kMaxMultiplier)
        .arg(RunPerks::kGuardianCalmSeconds)
        .arg(RunPerks::kHeartCoins);
}
