#include "runnerview.h"

#include "effects.h"
#include "legibility.h"
#include "runner/bands.h"
#include "runner/framepacer.h"
#include "runner/runnerchrome.h"
#include "sound.h"

#include <QFocusEvent>
#include <QKeyEvent>
#include <QLinearGradient>
#include <QMouseEvent>
#include <QPainter>
#include <QPainterPath>
#include <QRadialGradient>
#include <QSettings>
#include <QSignalBlocker>
#include <QtConcurrent/QtConcurrentRun>

#include <algorithm>
#include <bit>
#include <cmath>
#include <cstdint>
#include <limits>
#include <numbers>

#if defined(__GLIBC__)
#include <malloc.h>
#endif

namespace {
using Course = RunnerCourse;

// The sharpest the scene is painted, in pixels to a course unit: about 1920
// by 1080, as Lanes is (GHUB-0258). A frame costs by the pixel.
constexpr double kSceneScaleCap = 3.0;

// Course units the runner's legs swing through one radian of stride phase, so
// a footfall (dust below, drawn feet in paintRunner) comes every pi of
// phase. The dust and the feet both read this, so they cannot drift apart.
constexpr double kStrideUnits = 16.0;

// A function for the reason scores.h's own keys are: nothing is built at
// static-initialisation time. The leaf starts "best_" so Scores::clear(),
// which matches by that shape, forgets the table with every other record.
QString tableKey(bool relaxed = false)
{
    return relaxed ? QStringLiteral("runner/best_relaxed")  // untranslated: settings key
                   : QStringLiteral("runner/best_scores");  // untranslated: settings key
}
QString relaxedKey() { return QStringLiteral("runner/relaxed_pace"); } // untranslated: settings key
QString goalsKey() { return QStringLiteral("runner/goals_met"); }      // untranslated: settings key
QString gemsKey() { return QStringLiteral("runner/gems_found"); }      // untranslated: settings key

using namespace RunnerChrome;

// A fixed pseudo-random number in 0..1 for a tile of scenery, so the same
// stretch of jungle looks the same every time it scrolls past. `tile` must be
// a fixed id of the thing (a world position), never a screen position.
double tileHash(long long tile, int salt)
{
    return fraction(std::uint32_t(std::uint64_t(tile) * 2654435761ULL) ^ (std::uint32_t(salt) * 40503U));
}

// A point `length` from `from`, at `angle` radians from straight down,
// positive towards the front (right).
QPointF limbEnd(QPointF from, double angle, double length)
{
    return from + QPointF(std::sin(angle) * length, std::cos(angle) * length);
}
}

RunnerView::RunnerView(QWidget* parent)
    : GameView(parent)
{
    setMinimumSize(RunnerView::minimumSizeHint());
    setFocusPolicy(Qt::StrongFocus);
    // Every pixel is painted on every frame, so the window's background need
    // not be filled under it first: that fill cost 2.5 to 5 ms a frame at
    // 3840x2160 (GHUB-0345). uitest's runnerViewsCoverEveryPixel holds it to that.
    setAttribute(Qt::WA_OpaquePaintEvent);

    m_pacer = new FramePacer(this, [this](double dt) { tick(dt); });
    connect(&m_dressing, &QFutureWatcherBase::finished, this, qOverload<>(&QWidget::update));

    m_table = highScores();
    buildActions();
    newGame();
}

RunnerView::~RunnerView()
{
    m_dressing.waitForFinished();
}

const RunnerArt::Layers& RunnerView::looks(Biomes::Look look) const
{
    return m_seasonsReady ? m_looks[size_t(look)] : m_looks[0];
}

void RunnerView::buildActions()
{
    auto* newAction = new QAction(tr("New Game"), this);
    newAction->setShortcut(QKeySequence::New);
    connect(newAction, &QAction::triggered, this, &RunnerView::newGame);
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
    connect(m_relaxed, &QAction::toggled, this, &RunnerView::choosePace);
    m_actions.append(m_relaxed);
}

void RunnerView::followStoredPace()
{
    const bool stored = relaxedPace();
    if (m_relaxed->isChecked() != stored) {
        const QSignalBlocker quiet(m_relaxed);
        m_relaxed->setChecked(stored);
    }
    m_course.setRelaxed(stored);
}

void RunnerView::foundGem(int shape)
{
    // A gem belongs to the season where it was found; a --shot run keeps
    // nothing.
    const Biomes::Look season = Biomes::at(m_course.distance() / Course::kUnitsPerMetre).main();
    const bool fresh = !m_heldForShot && keepGem(season, shape);
    if (fresh)
        m_gems |= 1U << unsigned(int(season) * Course::kGemShapes + shape);
    const int have = std::popcount(gemsIn(m_gems, season));
    m_banner = gemFound(Biomes::name(season), have, fresh);
    m_bannerAge = 0.0;
}

void RunnerView::followGoals()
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
            addGoalsMet(1);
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

void RunnerView::choosePace(bool relaxed)
{
    setRelaxedPace(relaxed);
    m_course.setRelaxed(relaxed);
    if (m_course.phase() == Course::Phase::Ready && !m_heldForShot)
        m_table = highScores(relaxed);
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

void RunnerView::newGame()
{
    m_course.newGame();
    m_course.takeEvents();
    // Three goals afresh, sized by the goals met over all runs so far.
    m_goalsMetBefore = goalsMet();
    m_gems = gemsFound();
    m_goals.pick(RunGoals::levelFor(m_goalsMetBefore), m_goalRng);
    // The other game may have set a record while this one sat unused (the
    // two Ruin Runners share a table).
    if (!m_heldForShot)
        m_table = highScores(m_course.relaxed());
    m_recorded = false;
    m_rank = -1;
    m_particles.clear();
    m_popups.clear();
    m_shake = m_flash = m_hitStop = 0.0;
    m_seasonAge = m_bannerAge = 10.0;
    m_landAge = 10.0;
    m_lookShown = Biomes::at(m_course.distance() / Course::kUnitsPerMetre).main();
    m_banner.clear();
    releaseKeys();
    m_pause->setEnabled(true);
    m_pause->setChecked(false);
    runClock();
    setFocus();
    refresh();
    update();
}

void RunnerView::releaseKeys()
{
    m_duckKey = m_duckButton = false;
    m_course.setDuck(false);
}

void RunnerView::activate()
{
    m_active = true;
    // The other game may have set a record while this one sat unused (the
    // two Ruin Runners share a table).
    followStoredPace();
    m_gems = gemsFound();
    if (m_course.phase() == Course::Phase::Ready) {
        const int met = goalsMet();
        if (RunGoals::levelFor(met) != RunGoals::levelFor(m_goalsMetBefore))
            m_goals.pick(RunGoals::levelFor(met), m_goalRng);
        m_goalsMetBefore = met;
    }
    if (!m_course.over() && !m_heldForShot)
        m_table = highScores(m_course.relaxed());
    setFocus();
    runClock();
    refresh();
}

void RunnerView::deactivate()
{
    m_active = false;
    // A key let go of while another game had focus never reaches this view.
    releaseKeys();
    runClock();
    releaseArt();
}

void RunnerView::releaseArt()
{
    // The art for this window size is the most memory any game holds at 4K
    // (GHUB-0057), and the next paint makes it again. A colouring still
    // running finishes on its own copy and is thrown away.
    m_looks = {};
    m_seasonsReady = false;
    m_dressing.setFuture(QFuture<Seasons>());
    m_scene = QImage();
    giveBackFreedMemory();
}

void RunnerView::giveBackFreedMemory()
{
#if defined(__GLIBC__)
    // glibc keeps freed blocks for reuse rather than handing them back, so
    // without this the memory let go of above still counts against the app.
    malloc_trim(0);
#endif
}

void RunnerView::runClock()
{
    // The clock runs while the page is shown and not paused, Ready included,
    // so the scarf and the coins move before the run starts.
    if (m_active && !m_pause->isChecked() && !m_heldForShot) {
        m_pacer->start();
    } else
        m_pacer->stop();
}

long long RunnerView::pitSceneryKey(double obstacleX, double distance)
{
    return std::llround(obstacleX + distance);
}

QList<int> RunnerView::highScores(bool relaxed)
{
    return RunnerChrome::highScores(tableKey(relaxed));
}

int RunnerView::recordScore(int score, bool store, QList<int>* result, bool relaxed)
{
    return RunnerChrome::recordScore(tableKey(relaxed), score, store, result);
}

bool RunnerView::relaxedPace()
{
    return QSettings().value(relaxedKey(), false).toBool();
}

void RunnerView::setRelaxedPace(bool relaxed)
{
    QSettings().setValue(relaxedKey(), relaxed);
}

int RunnerView::goalsMet()
{
    return std::max(0, QSettings().value(goalsKey(), 0).toInt());
}

void RunnerView::addGoalsMet(int count)
{
    QSettings().setValue(goalsKey(), std::min<qint64>(std::numeric_limits<int>::max(), qint64(goalsMet()) + count));
}

unsigned RunnerView::gemsFound()
{
    return QSettings().value(gemsKey(), 0U).toUInt();
}

bool RunnerView::keepGem(Biomes::Look season, int shape)
{
    const unsigned bit = 1U << unsigned(int(season) * Course::kGemShapes + shape);
    const unsigned found = gemsFound();
    if ((found & bit) != 0U)
        return false;
    QSettings().setValue(gemsKey(), found | bit);
    return true;
}

unsigned RunnerView::gemsIn(unsigned found, Biomes::Look season)
{
    return (found >> unsigned(int(season) * Course::kGemShapes)) & ((1U << unsigned(Course::kGemShapes)) - 1U);
}

void RunnerView::gameOver()
{
    if (m_recorded)
        return;
    m_recorded = true;
    m_pause->setEnabled(false);
    m_bestBefore = m_table.isEmpty() ? 0 : m_table.first();
    // A --shot run stores nothing (GHUB-0287).
    m_rank = recordScore(m_course.score(), !m_heldForShot, &m_table, m_course.relaxed());
}

bool RunnerView::advanceForShot(int turns)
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
        if (in.jump)
            m_course.jump();
        m_course.setDuck(in.duck);
        m_course.advance(1.0 / 60.0);
        followGoals();
    }
    m_course.takeEvents();
    m_particles.clear();
    m_popups.clear();
    m_shake = m_flash = m_hitStop = 0.0;
    m_seasonAge = m_bannerAge = 10.0;
    m_landAge = 10.0;
    m_lookShown = Biomes::at(m_course.distance() / Course::kUnitsPerMetre).main();
    if (m_course.over())
        gameOver();
    refresh();
    update();
    return true;
}

void RunnerView::runUnattendedForTest(double seconds)
{
    m_course.start();
    m_course.setDuck(false);
    const int frames = int(std::ceil(seconds * 60.0));
    for (int f = 0; f < frames && !m_course.over(); ++f) {
        m_course.advance(1.0 / 60.0);
        readEvents();
        followGoals();
    }
    refresh();
}

void RunnerView::tick(double dt)
{
    // A knock holds the picture for a few frames. The course waits too, so
    // the hold costs the player no time.
    if (m_hitStop > 0.0) {
        m_hitStop = std::max(0.0, m_hitStop - dt);
        update();
        return;
    }
    m_time += dt;

    m_course.setDuck(m_duckKey || m_duckButton);
    m_course.advance(dt);
    readEvents();
    followGoals();
    m_landAge += dt;

    // A banner names each new season as the run enters it (GHUB-0260).
    const Biomes::Look look = Biomes::at(m_course.distance() / Course::kUnitsPerMetre).main();
    if (look != m_lookShown) {
        m_lookShown = look;
        m_seasonAge = 0.0;
    }

    // A little dust kicked up at each footfall, and a stream of it under a
    // slide.
    if (m_course.phase() == Course::Phase::Running && !m_course.airborne()) {
        const QPointF heel(Course::kRunnerX - 2.0, Course::kGroundY);
        if (m_course.ducking()) {
            if (randomFraction(m_fx) < 0.5)
                burst(heel, kPath.lighter(115), 1, 40.0, 10.0);
        } else {
            const auto stride = (long long)std::floor(m_course.distance() / kStrideUnits / std::numbers::pi);
            if (stride != m_stride) {
                m_stride = stride;
                burst(heel, kPath.lighter(115), 3, 30.0, 0.0);
            }
        }
    }

    for (Particle& q : m_particles) {
        q.at += q.velocity * dt;
        q.velocity *= 0.97;
        q.velocity.ry() += 260.0 * dt;
        // Particles stay where they burst while the course moves past, which
        // reads as being left behind.
        if (m_course.phase() == Course::Phase::Running)
            q.at.rx() -= m_course.speed() * dt;
        q.life -= dt;
    }
    std::erase_if(m_particles, [](const Particle& q) { return q.life <= 0.0; });
    for (Popup& u : m_popups) {
        u.age += dt;
        u.at.ry() -= 30.0 * dt;
    }
    std::erase_if(m_popups, [](const Popup& u) { return u.age >= 0.9; });

    m_shake = std::max(0.0, m_shake - dt * 2.5);
    m_flash = std::max(0.0, m_flash - dt * 3.0);
    m_bannerAge += dt;
    m_seasonAge += dt;

    refresh();
    update();
}

void RunnerView::readEvents()
{
    for (const Course::Event& e : m_course.takeEvents()) {
        switch (e.kind) {
        case Course::EventKind::Started:
            break;
        case Course::EventKind::Jumped:
            Sound::instance().play(Sound::kJump);
            burst(e.at, kPath, 6, 50.0, 0.0);
            break;
        case Course::EventKind::Landed:
            m_landAge = 0.0;
            burst(e.at, kPath.lighter(110), 8, 60.0, 0.0);
            break;
        case Course::EventKind::Coin:
            Sound::instance().play(coinSound(m_course.perks().multiplier()));
            burst(e.at, kGold, 10, 70.0, 20.0);
            m_popups.push_back({ e.at, QStringLiteral("+%1").arg(e.value), 0.0, kGold });
            break;
        case Course::EventKind::Hit:
        case Course::EventKind::Fell:
            Sound::instance().play(Sound::kThud);
            burst(e.at, QColor(0xff, 0xb0, 0x60), 22, 140.0, 40.0);
            burst(e.at, QColor(255, 255, 255), 8, 80.0, 40.0);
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
            burst(e.at, kPickupRim, 16, 110.0, 30.0);
            burst(e.at, QColor(255, 255, 255), 8, 70.0, 30.0);
            m_banner = powerStarted(RunPerks::Power(e.value));
            m_bannerAge = 0.0;
            break;
        case Course::EventKind::PowerEnded:
            m_banner = powerEnded(RunPerks::Power(e.value));
            m_bannerAge = 0.0;
            break;
        case Course::EventKind::NearMiss:
            // A spark where the shave was, and what it paid.
            burst(e.at, QColor(255, 255, 255), 14, 150.0, 30.0);
            burst(e.at, kPickupRim.lighter(130), 10, 110.0, 30.0);
            m_popups.push_back({ e.at - QPointF(0, 14), tr("Close! +%1").arg(e.value), 0.0, QColor(255, 255, 255) });
            break;
        case Course::EventKind::Multiplier:
            m_banner = tr("Multiplier up: %1 times!").arg(e.value);
            m_bannerAge = 0.0;
            break;
        case Course::EventKind::ShieldBroke:
            Sound::instance().play(Sound::kZap);
            burst(e.at, kShieldBlue.lighter(150), 26, 170.0, 40.0);
            burst(e.at, QColor(255, 255, 255), 10, 110.0, 40.0);
            m_shake = 0.6;
            m_hitStop = effects::motion(kHitStopSeconds);
            m_banner = tr("The shield took the knock!");
            m_bannerAge = 0.0;
            break;
        case Course::EventKind::GemTaken:
            // A teal sparkle; whether it is kept waits for the obstacle.
            Sound::instance().play(Sound::kPop);
            burst(e.at, kGem, 16, 120.0, 30.0);
            burst(e.at, QColor(255, 255, 255), 8, 90.0, 30.0);
            break;
        case Course::EventKind::GemFound:
            Sound::instance().play(Sound::kWin);
            burst(e.at, kGem.lighter(130), 20, 150.0, 40.0);
            foundGem(e.value);
            break;
        case Course::EventKind::GemLost:
            m_banner = tr("The gem was lost in the knock.");
            m_bannerAge = 0.0;
            break;
        }
    }
}

void RunnerView::burst(QPointF at, const QColor& colour, int count, double speed, double lift)
{
    burstDust(m_particles, m_fx, at, colour, effects::particles(count), speed, lift, 1.5, 2.0);
}

void RunnerView::refresh()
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

// ---- geometry ----

double RunnerView::scale() const
{
    const double band = captionBand(QRectF(rect()));
    return std::max(0.2, std::min((width() - 16.0) / Course::kWidth,
                                  (height() - 16.0 - band) / Course::kHeight));
}

QRectF RunnerView::courseRect() const
{
    const double s = scale();
    const double w = Course::kWidth * s;
    const double h = Course::kHeight * s;
    const double band = captionBand(QRectF(rect()));
    return { (width() - w) / 2.0, (height() - band - h) / 2.0, w, h };
}

double RunnerView::outlineWidth() const
{
    return Legibility::instance().enabled() ? 2.4 : 1.6;
}

QFont RunnerView::courseFont(double units, bool bold) const
{
    QFont f = font();
    f.setBold(bold);
    const double grow = Legibility::instance().enabled() ? 1.25 : 1.0;
    f.setPixelSize(std::max(10, int(std::lround(units * grow * scale()))));
    return f;
}

void RunnerView::resizeEvent(QResizeEvent* event)
{
    GameView::resizeEvent(event);
    m_looks = {};
    m_seasonsReady = false;
}

// ---- painting ----

RunnerArt::Viewport RunnerView::artFrame() const
{
    const QRectF f = courseRect();
    const double s = scale();
    RunnerArt::Viewport a;
    a.pixels = std::min(s * devicePixelRatioF(), kSceneScaleCap);
    a.left = -f.left() / s;
    a.top = -f.top() / s;
    a.right = (width() - f.left()) / s;
    a.bottom = (height() - f.top()) / s;
    a.outline = outlineWidth();
    return a;
}

void RunnerView::paintEvent(QPaintEvent*)
{
    const QRectF f = courseRect();
    const double s = scale();
    const RunnerArt::Viewport frame = artFrame();
    if (m_looks[0].sky.isNull() || !(m_looks[0].frame == frame)) {
        m_looks[0] = RunnerArt::build(RunnerArt::jungle(), frame);
        m_seasonsReady = false;
        m_dressing.setFuture(QtConcurrent::run([jungle = m_looks[0]] {
            Seasons out;
            for (int i = 1; i < Biomes::kLooks; ++i)
                out[size_t(i - 1)] = RunnerArt::dressed(jungle, Biomes::Look(i));
            return out;
        }));
        m_scene = QImage(m_looks[0].sky.size(), QImage::Format_RGB32);
    }
    // A held shot waits for the seasons, so it is the same every time.
    if (!m_seasonsReady && m_heldForShot)
        m_dressing.waitForFinished();
    if (!m_seasonsReady && m_dressing.isFinished()) {
        const Seasons seasons = m_dressing.result();
        if (seasons[0].frame == m_looks[0].frame) {
            for (int i = 1; i < Biomes::kLooks; ++i)
                m_looks[size_t(i)] = seasons[size_t(i - 1)];
            m_seasonsReady = true;
        }
    }
    // A knock shakes the scene by whole pixels, so the art is still copied
    // rather than resampled.
    QPoint shake;
    if (m_shake > 0.0) {
        const double amount = effects::shake(5.0 * m_shake * m_shake * frame.pixels / s);
        shake = QPoint(int(std::lround(std::sin(m_time * 71.0) * amount)),
                       int(std::lround(std::cos(m_time * 53.0) * amount)));
    }

    // Painted in bands of rows, one to a core, at once, as Lanes is
    // (GHUB-0261).
    Bands::paint(m_scene, [&](QPainter& q) { paintScene(q, shake); });

    QPainter p(this);
    p.setRenderHint(QPainter::Antialiasing, true);
    p.setRenderHint(QPainter::SmoothPixmapTransform, true);
    // At the scene's own size this is a plain copy; past the cap it is
    // stretched.
    p.drawImage(QRectF(QPointF(0, 0), QSizeF(m_scene.size()) * (s / frame.pixels)), m_scene);

    // The words over the course are painted at the window's own sharpness.
    p.save();
    p.translate(QPointF(shake) * (s / frame.pixels));
    p.translate(f.topLeft());
    p.scale(s, s);
    p.save();
    p.setClipRect(QRectF(0, -f.top() / s, Course::kWidth, height() / s));
    paintPopups(p);
    p.restore();
    paintWarnings(p);
    p.restore();

    // Beyond the course, the scenery is dimmed, so the play reads as a
    // window and nothing past its edges looks playable.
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

void RunnerView::paintScene(QPainter& q, QPoint shake) const
{
    const RunnerArt::Layers& art = m_looks[0];
    const RunnerArt::Viewport& frame = art.frame;
    const int w = m_scene.width();
    const double scroll = m_course.distance();

    // One season, and while it changes, the next laid over it.
    const Biomes::Place place = Biomes::at(scroll / Course::kUnitsPerMetre);
    const auto seasons = [&](const auto& paint) {
        paint(looks(place.from));
        if (place.blend > 0.0) {
            q.setOpacity(place.blend);
            paint(looks(place.to));
            q.setOpacity(1.0);
        }
    };
    seasons([&](const RunnerArt::Layers& l) { q.drawImage(0, 0, l.sky); });
    q.translate(shake);
    seasons([&](const RunnerArt::Layers& l) {
        for (const RunnerArt::Strip& strip : l.back)
            RunnerArt::drawStrip(q, strip, frame, scroll, w);
        RunnerArt::drawStrip(q, l.ground, frame, scroll, w);
    });

    // The play stays inside the course, so an obstacle never shows before
    // it is laid, however wide the window.
    q.save();
    q.setClipRect(QRectF(-frame.left * frame.pixels, 0, Course::kWidth * frame.pixels, m_scene.height()));
    q.setRenderHint(QPainter::Antialiasing, true);
    q.setRenderHint(QPainter::SmoothPixmapTransform, true);
    const QTransform pixels = q.transform();
    q.scale(frame.pixels, frame.pixels);
    q.translate(-frame.left, -frame.top);
    const QTransform units = q.transform();
    if (place.main() == Biomes::Look::Winter) {
        const double y = Course::kGroundY;
        QLinearGradient ice(0, y, 0, y + 12);
        ice.setColorAt(0, Qt::white);
        ice.setColorAt(0.35, QColor(0x85, 0xc8, 0xf3));
        ice.setColorAt(1, QColor(0x43, 0x82, 0xc5, 90));
        q.fillRect(QRectF(0, y, Course::kWidth, 12), ice);
        q.setPen(QPen(Qt::white, 1.5));
        for (double x = -std::fmod(scroll, 74.0); x < Course::kWidth; x += 74.0) {
            q.drawLine(QPointF(x, y + 8), QPointF(x + 10, y + 2));
            q.drawLine(QPointF(x + 6, y + 8), QPointF(x + 16, y + 2));
        }
    }
    const int step = m_course.perks().guardianStep();
    if (step)
        RunnerArt::paintGuardian(q, { step == 1 ? 0.0 : 68.0, Course::kGroundY - 95 },
                                 m_course.distance() / kStrideUnits, true);
    paintPits(q);
    paintCrumbles(q);
    q.setTransform(pixels);
    for (const Course::Obstacle& o : m_course.obstacles()) {
        const size_t look = size_t(std::clamp(o.look, 0, 3));
        switch (o.kind) {
        case Course::Kind::Gap: break; // part of the ground
        case Course::Kind::Vine:
            q.setTransform(units);
            RunnerArt::paintVine(q, { o.centre(), frame.top },
                                 { Course::liveX(o) + o.width / 2, Course::kGroundY - Course::kArchClearance },
                                 o.width, frame.outline * 1.4);
            q.setTransform(pixels);
            break;
        case Course::Kind::Log:
            q.setTransform(units);
            RunnerArt::paintLog(q, { o.x, Course::kGroundY - Course::kRootHeight, o.width, Course::kRootHeight },
                                (o.x - Course::kRunnerX) / m_course.speed(), frame.outline * 1.4);
            q.setTransform(pixels);
            break;
        case Course::Kind::Root: RunnerArt::drawPiece(q, art.roots[look], frame, { o.x, Course::kGroundY }); break;
        case Course::Kind::Stone: RunnerArt::drawPiece(q, art.stones[look], frame, { o.x, Course::kGroundY }); break;
        case Course::Kind::Arch: RunnerArt::drawPiece(q, art.walls[look], frame, { o.x, Course::kGroundY }); break;
        case Course::Kind::Boulder:
        case Course::Kind::Crumble: break; // painted in course units
        }
    }
    q.setTransform(units);
    paintBoulders(q);
    paintLedges(q);
    q.setTransform(pixels);
    for (const Course::Ledge& l : m_course.ledges())
        if (l.root)
            RunnerArt::drawPiece(q, art.roots[size_t(l.look)], frame, { l.right() - Course::kRootWidth, l.top });
    q.setTransform(units);
    paintCoins(q);
    for (const Course::Ledge& l : m_course.ledges())
        if (l.heart)
            RunnerChrome::paintHeart(q, { l.heartX(), l.top - 52 }, 34);
    paintPickups(q);
    paintGems(q);
    paintRunner(q);
    paintShield(q);
    paintEffects(q);
    paintAir(q);
    paintStreaks(q);
    q.restore();

    seasons([&](const RunnerArt::Layers& l) {
        RunnerArt::drawStrip(q, l.front, frame, scroll, w);
        RunnerArt::drawStrip(q, l.vines, frame, scroll, w);
    });
    q.translate(-shake);
    q.drawImage(0, 0, art.light);
}

void RunnerView::paintCrumbles(QPainter& p) const
{
    // Pale flagstones split by bold dark cracks, a colour the path and the
    // scenery never use, so a crumbling floor reads from far off. The slab
    // under a runner standing on it shakes harder the nearer it is to giving
    // way; one that has given way is low, dark rubble.
    const double ground = Course::kGroundY;
    const double outline = m_looks[0].frame.outline;
    const double strain = std::clamp(m_course.crumbleStand() / Course::kCrumbleSeconds, 0.0, 1.0);
    for (const Course::Obstacle& o : m_course.obstacles()) {
        if (o.kind != Course::Kind::Crumble)
            continue;
        const int slabs = std::max(2, int(o.width / 34.0));
        const double w = o.width / slabs;
        // The dark under the slabs shows between them: there is nothing
        // beneath.
        if (!o.spent) {
            p.setPen(Qt::NoPen);
            p.setBrush(QColor(0x08, 0x05, 0x03));
            p.drawRect(QRectF(o.x, ground - 4.0, o.width, 18.0));
        }
        for (int i = 0; i < slabs; ++i) {
            const double left = o.x + i * w;
            const bool under = !o.spent && strain > 0.0 && Course::kRunnerX >= left && Course::kRunnerX < left + w;
            const double shake = under ? effects::motion(strain) * 1.6 * std::sin(m_time * 70.0 + i) : 0.0;
            const QRectF slab = o.spent ? QRectF(left + 1.0, ground + 2.0, w - 2.0, 8.0)
                                        : QRectF(left + 2.5, ground - 5.0 + shake, w - 5.0, 14.0);
            p.setPen(QPen(kOutline, outline * 1.3));
            p.setBrush(o.spent ? QColor(0x4e, 0x40, 0x32) : QColor(0xd6, 0xd8, 0xdc));
            p.drawRect(slab);
            if (o.spent)
                continue;
            // Two cracks a slab, in a zigzag the slab's place fixes.
            p.setPen(QPen(kOutline, outline * 1.6, Qt::SolidLine, Qt::RoundCap, Qt::RoundJoin));
            p.setBrush(Qt::NoBrush);
            for (int k = 0; k < 2; ++k) {
                const double a = tileHash(pitSceneryKey(o.x, m_course.distance()) * 13 + i * 2 + k, 50);
                QPainterPath crack;
                const double x0 = slab.left() + slab.width() * (0.2 + 0.6 * a);
                crack.moveTo(x0, slab.top());
                crack.lineTo(x0 + (k == 0 ? 4.0 : -4.0), slab.top() + slab.height() * 0.45);
                crack.lineTo(x0 + (k == 0 ? -1.0 : 2.0), slab.bottom());
                p.drawPath(crack);
            }
        }
    }
}

void RunnerView::paintBoulders(QPainter& p) const
{
    // A round stone, rolling: spokes carved across it turn as it comes, and
    // dust kicks up behind it, so it reads as moving before it arrives.
    const double outline = m_looks[0].frame.outline;
    const double r = Course::kBoulderSize / 2.0;
    for (const Course::Obstacle& o : m_course.obstacles()) {
        if (o.kind != Course::Kind::Boulder)
            continue;
        const double x = Course::liveX(o) + r;
        const QPointF c(x, Course::kGroundY - r);
        p.setPen(Qt::NoPen);
        for (int k = 0; k < 3; ++k) {
            const double puff = std::fmod(m_course.distance() * 0.02 + k / 3.0, 1.0);
            p.setBrush(QColor(0xd8, 0xc8, 0xa8, int(120 * (1.0 - puff))));
            p.drawEllipse(QPointF(x + r * (0.7 + 1.6 * puff), Course::kGroundY - 3.0 - 8.0 * puff), 3.0 + 5.0 * puff,
                          2.0 + 3.0 * puff);
        }
        p.setBrush(QColor(0, 0, 0, 70));
        p.drawEllipse(QPointF(x, Course::kGroundY), r, 3.0);
        QRadialGradient body(c + QPointF(-r * 0.35, -r * 0.4), r * 1.5);
        body.setColorAt(0.0, kStone.lighter(130));
        body.setColorAt(0.6, kStone);
        body.setColorAt(1.0, kStone.darker(170));
        p.setPen(QPen(kOutline, outline * 1.4));
        p.setBrush(body);
        p.drawEllipse(c, r, r);
        p.save();
        p.translate(c);
        // Rolling left along the ground turns it anticlockwise.
        p.rotate(x / r * 180.0 / std::numbers::pi);
        p.setPen(QPen(kStone.darker(200), outline * 1.1, Qt::SolidLine, Qt::RoundCap));
        for (int k = 0; k < 3; ++k) {
            p.rotate(60.0);
            p.drawLine(QPointF(-r * 0.62, 0.0), QPointF(r * 0.62, 0.0));
        }
        p.setBrush(Qt::NoBrush);
        p.drawEllipse(QPointF(0.0, 0.0), r * 0.28, r * 0.28);
        p.restore();
    }
}

void RunnerView::paintPits(QPainter& p) const
{
    const double ground = Course::kGroundY;
    const double bottom = m_looks[0].frame.bottom;
    const double outline = m_looks[0].frame.outline;
    for (const Course::Obstacle& o : m_course.obstacles()) {
        if (o.kind != Course::Kind::Gap)
            continue;
        const QRectF pit(o.x, ground - 1.0, o.width, bottom - ground + 2.0);
        QLinearGradient dark(pit.topLeft(), pit.bottomLeft());
        dark.setColorAt(0.0, QColor(0x18, 0x0e, 0x06));
        dark.setColorAt(0.3, QColor(0x06, 0x03, 0x01));
        dark.setColorAt(1.0, QColor(0x00, 0x00, 0x00));
        p.setPen(Qt::NoPen);
        p.setBrush(dark);
        p.drawRect(pit);
        // Rough rock down each side, catching a little light at the top.
        for (int side = 0; side < 2; ++side) {
            const double edge = side == 0 ? o.x : o.right();
            const double inward = side == 0 ? 1.0 : -1.0;
            QPainterPath rock;
            rock.moveTo(edge, ground);
            for (int k = 1; k <= 8; ++k)
                rock.lineTo(edge + inward * (2.0 + 4.0 * tileHash(pitSceneryKey(o.x, m_course.distance()) * 9 + k, 40 + side)), ground + k * 7.0);
            rock.lineTo(edge, ground + 56.0);
            rock.closeSubpath();
            QLinearGradient shade(QPointF(0, ground), QPointF(0, ground + 56.0));
            shade.setColorAt(0.0, QColor(0x5a, 0x40, 0x26));
            shade.setColorAt(1.0, QColor(0x10, 0x0a, 0x04));
            p.setBrush(shade);
            p.drawPath(rock);
        }
        // Roots dangling into the dark.
        p.setBrush(Qt::NoBrush);
        p.setPen(QPen(QColor(0x4a, 0x30, 0x18), 1.6, Qt::SolidLine, Qt::RoundCap));
        for (int k = 0; k < 2; ++k) {
            const double x = o.x + o.width * (0.25 + 0.5 * k);
            const double len = 10.0 + 16.0 * tileHash(pitSceneryKey(o.x, m_course.distance()) + k, 44);
            QPainterPath r;
            r.moveTo(x, ground);
            r.quadTo(x + 4.0, ground + len * 0.5, x - 1.0, ground + len);
            p.drawPath(r);
        }
        p.setPen(QPen(kOutline, outline * 1.5));
        p.drawLine(pit.topLeft(), QPointF(pit.left(), bottom));
        p.drawLine(pit.topRight(), QPointF(pit.right(), bottom));
        // Pale lips, so the edges stand out against the dark.
        p.setPen(QPen(kPath.lighter(130), 3.0, Qt::SolidLine, Qt::RoundCap));
        p.drawLine(QPointF(o.x - 6, ground + 1.5), QPointF(o.x - 1, ground + 1.5));
        p.drawLine(QPointF(o.right() + 1, ground + 1.5), QPointF(o.right() + 6, ground + 1.5));
        // One that has already cost a heart carries a plank, since the
        // runner crosses it as if it were ground.
        if (o.spent) {
            const QRectF plank(o.x - 6, ground - 4, o.width + 12, 8);
            p.setPen(QPen(kOutline, outline));
            p.setBrush(QColor(0x9a, 0x6a, 0x3a));
            p.drawRoundedRect(plank, 2, 2);
            p.setPen(QPen(QColor(0x6a, 0x44, 0x22), 0.9));
            p.drawLine(QPointF(plank.left() + 3, plank.center().y() - 1), QPointF(plank.right() - 3, plank.center().y() - 1.5));
            p.setPen(Qt::NoPen);
            p.setBrush(QColor(0x30, 0x24, 0x1c));
            p.drawEllipse(QPointF(plank.left() + 3.5, plank.center().y()), 1.0, 1.0);
            p.drawEllipse(QPointF(plank.right() - 3.5, plank.center().y()), 1.0, 1.0);
        }
    }
}

void RunnerView::paintLedges(QPainter& p) const
{
    const double outline = m_looks[0].frame.outline;
    const double ground = Course::kGroundY;
    for (const Course::Ledge& l : m_course.ledges()) {
        const QRectF slab(l.x, l.top, l.width, Course::kLedgeThick);
        // Its shadow on the ground below, so its height can be read.
        p.setPen(Qt::NoPen);
        p.setBrush(QColor(0, 0, 0, 70));
        p.drawEllipse(QPointF(slab.center().x(), ground), l.width * 0.46, 4.0);
        // A few stones hanging from its underside.
        QPainterPath under;
        under.moveTo(slab.left() + 4.0, slab.bottom() - 2.0);
        const int teeth = std::max(2, int(l.width / 26.0));
        for (int k = 0; k < teeth; ++k) {
            const double x = slab.left() + 4.0 + (slab.width() - 8.0) * (k + 0.5) / teeth;
            const double drop = 5.0 + 6.0 * tileHash(l.look * 31 + k, 52);
            under.lineTo(x - 5.0, slab.bottom() - 1.0);
            under.lineTo(x, slab.bottom() + drop);
            under.lineTo(x + 5.0, slab.bottom() - 1.0);
        }
        under.lineTo(slab.right() - 4.0, slab.bottom() - 2.0);
        under.closeSubpath();
        p.setPen(QPen(kOutline, outline));
        p.setBrush(QColor(0x5a, 0x48, 0x32));
        p.drawPath(under);
        // The slab: warm stone, lit from above.
        QLinearGradient stone(slab.topLeft(), slab.bottomLeft());
        stone.setColorAt(0.0, QColor(0xc8, 0xb0, 0x88));
        stone.setColorAt(1.0, QColor(0x7a, 0x62, 0x44));
        p.setPen(QPen(kOutline, outline * 1.3));
        p.setBrush(stone);
        p.drawRoundedRect(slab, 3.0, 3.0);
        // The joints between its blocks.
        p.setPen(QPen(QColor(0x5a, 0x46, 0x30), 1.0));
        for (double x = slab.left() + 22.0 + 8.0 * (l.look % 3); x < slab.right() - 12.0; x += 34.0)
            p.drawLine(QPointF(x, slab.top() + 4.0), QPointF(x, slab.bottom() - 2.0));
        // A pale walking edge, so where to land stands out.
        p.setPen(QPen(QColor(0xf6, 0xe8, 0xc4), 2.2, Qt::SolidLine, Qt::RoundCap));
        p.drawLine(QPointF(slab.left() + 3.0, slab.top() + 1.2), QPointF(slab.right() - 3.0, slab.top() + 1.2));
        // Moss along the top.
        p.setPen(Qt::NoPen);
        p.setBrush(QColor(0x5c, 0x8a, 0x3a));
        for (int k = 0; k < teeth; ++k)
            p.drawEllipse(QPointF(slab.left() + 8.0 + (slab.width() - 16.0) * tileHash(l.look * 17 + k, 53), slab.top() + 1.0),
                          4.0 + 3.0 * tileHash(l.look * 13 + k, 54), 2.0);
    }
}

void RunnerView::paintCoins(QPainter& p) const
{
    const double outline = m_looks[0].frame.outline;
    for (const Course::Coin& c : m_course.coins()) {
        if (c.taken)
            continue;
        const double r = Course::kCoinRadius * (c.highRoute ? 1.25 : 1.0);
        // A coin a magnet has caught flies to the runner's middle.
        const double e = c.pull * c.pull * (3.0 - 2.0 * c.pull);
        const QPointF spot = c.at + (m_course.middle() - c.at) * e;
        // A slow spin: the coin narrows and widens, never vanishing, and its
        // rim shows as it turns.
        const double turn = std::abs(std::cos(m_time * 3.0 + c.at.x() * 0.04));
        const double rx = r * (0.35 + 0.65 * turn);
        p.setOpacity(c.highRoute ? 1.0 : 0.5 + 0.2 * std::sin(m_time * 4.0 + c.at.x() * 0.05));
        p.drawImage(QRectF(spot - QPointF(r * 2.2, r * 2.2), QSizeF(r * 4.4, r * 4.4)), m_looks[0].glow);
        p.setOpacity(1.0);
        p.setPen(QPen(kOutline, outline));
        p.setBrush(kGold.darker(145));
        p.drawEllipse(spot + QPointF(0.6 + 2.0 * (1.0 - turn), 0), rx, r);
        QRadialGradient shine(spot + QPointF(-rx * 0.3, -r * 0.3), r * 1.2);
        shine.setColorAt(0.0, kGold.lighter(145));
        shine.setColorAt(1.0, c.highRoute ? kGold : kGold.darker(118));
        p.setBrush(shine);
        p.drawEllipse(spot, rx, r);
        p.setPen(QPen(kGold.darker(150), 1.2));
        p.setBrush(Qt::NoBrush);
        p.drawEllipse(spot, rx * 0.62, r * 0.62);
        if (rx > 5.0) {
            p.setPen(Qt::NoPen);
            p.setBrush(kGold.darker(140));
            p.drawPolygon(QPolygonF({ spot + QPointF(0, -r * 0.34), spot + QPointF(rx * 0.22, 0),
                                      spot + QPointF(0, r * 0.34), spot + QPointF(-rx * 0.22, 0) }));
        }
        // Now and then a glint crosses it.
        const double glint = std::fmod(m_time * 0.7 + c.at.x() * 0.017, 1.0);
        if (glint < 0.22) {
            const double k = std::sin(glint / 0.22 * std::numbers::pi);
            const QPointF at = spot + QPointF(-rx * 0.35, -r * 0.42);
            const double big = 7.5 * k;
            const double thin = 1.2 * k;
            p.setPen(Qt::NoPen);
            p.setBrush(QColor(255, 255, 245, 235));
            p.drawPolygon(QPolygonF({ at + QPointF(0, -big), at + QPointF(thin, -thin), at + QPointF(big, 0),
                                      at + QPointF(thin, thin), at + QPointF(0, big), at + QPointF(-thin, thin),
                                      at + QPointF(-big, 0), at + QPointF(-thin, -thin) }));
        }
    }
}

void RunnerView::paintGems(QPainter& p) const
{
    const double outline = m_looks[0].frame.outline;
    for (const Course::Obstacle& o : m_course.obstacles()) {
        if (o.gem < 0 || o.gemTaken)
            continue;
        // Held still, where the line it marks passes, in a soft teal glow,
        // with a glint that comes and goes.
        const QPointF at = Course::gemAt(o);
        const double r = Course::kGemRadius;
        QRadialGradient glow(at, r * 2.4);
        glow.setColorAt(0.0, QColor(kGem.red(), kGem.green(), kGem.blue(), 130));
        glow.setColorAt(1.0, QColor(kGem.red(), kGem.green(), kGem.blue(), 0));
        p.setPen(Qt::NoPen);
        p.setBrush(glow);
        p.drawEllipse(at, r * 2.4, r * 2.4);
        const double glint = 0.5 + 0.5 * std::sin(m_time * 4.0 + o.x * 0.03);
        paintGem(p, at, r * 0.85, o.gem, outline, glint);
    }
}

void RunnerView::paintPickups(QPainter& p) const
{
    const double outline = m_looks[0].frame.outline;
    const double r = Course::kPickupRadius;
    for (const Course::Pickup& u : m_course.pickups()) {
        if (u.taken)
            continue;
        // It bobs gently, in a soft magenta glow.
        const QPointF at = u.at + QPointF(0, std::sin(m_time * 3.0 + u.at.x() * 0.05) * 2.5);
        QRadialGradient glow(at, r * 2.2);
        glow.setColorAt(0.0, QColor(kPickupRim.red(), kPickupRim.green(), kPickupRim.blue(), 120));
        glow.setColorAt(1.0, QColor(kPickupRim.red(), kPickupRim.green(), kPickupRim.blue(), 0));
        p.setPen(Qt::NoPen);
        p.setBrush(glow);
        p.drawEllipse(at, r * 2.2, r * 2.2);
        paintPickup(p, at, r, u.power, outline);
    }
}

void RunnerView::paintShield(QPainter& p) const
{
    const double left = m_course.perks().left(RunPerks::Power::Shield);
    if (left <= 0.0)
        return;
    const bool low = m_course.ducking() || m_course.over();
    const double feet = m_course.feetY();
    const QPointF centre(Course::kRunnerX, feet - (low ? 17.0 : 31.0));
    paintShieldBubble(p, centre, low ? 30.0 : 27.0, low ? 22.0 : 38.0, 1.0 - 0.6 * powerWarning(left, m_time),
                      m_looks[0].frame.outline);
}

void RunnerView::paintRunner(QPainter& p) const
{
    const double outline = m_looks[0].frame.outline;
    const double ground = Course::kGroundY;
    const double feet = m_course.feetY();
    const double x = Course::kRunnerX;

    // Its shadow on the path or the ledge below, smaller and fainter the
    // higher it jumps, and none over an open pit.
    if (!m_course.overOpenGap() && feet <= ground + 1.0) {
        const double floor = m_course.floorBelow();
        const double lift = std::clamp((floor - feet) / 160.0, 0.0, 1.0);
        const double half = 17.0 * (1.0 - 0.5 * lift);
        p.setOpacity(0.8 * (1.0 - 0.7 * lift));
        p.drawImage(QRectF(x - half, floor - 3.0, half * 2.0, 6.0), m_looks[0].shadow);
        p.setOpacity(1.0);
    }

    // Blinks while it cannot be hurt, so the safe spell can be seen.
    if (m_course.hurtLeft() > 0.0 && std::fmod(m_course.hurtLeft(), 0.2) < 0.1)
        p.setOpacity(0.35);

    const QColor skin(0xf2, 0xc4, 0x90);
    const QColor hair(0x3a, 0x24, 0x18);
    const QColor tunic(0xf2, 0x8a, 0x22);
    const QColor trousers(0x3c, 0x4c, 0x70);
    const QColor boot(0x5a, 0x38, 0x1c);
    const QColor scarf(0x1c, 0xc8, 0xb4);
    const QColor pack(0x7a, 0x52, 0x30);

    const bool sliding = m_course.ducking() || m_course.over();
    const bool flying = m_course.airborne() && !sliding;
    const bool running = m_course.phase() == Course::Phase::Running;
    const double phase = m_course.distance() / kStrideUnits;

    // Landing squashes the runner for a moment.
    p.save();
    if (m_landAge < 0.16 && !sliding) {
        const double k = effects::motion(1.0 - m_landAge / 0.16);
        p.translate(x, feet);
        p.scale(1.0 + 0.08 * k, 1.0 - 0.12 * k);
        p.translate(-x, -feet);
    }

    QPointF hip;
    QPointF shoulder;
    QPointF head;
    // Back leg, front leg, back arm, front arm: each a joint and an end.
    QPointF knee[2];
    QPointF foot[2];
    QPointF elbow[2];
    QPointF hand[2];

    if (sliding) {
        hip = { x - 2, feet - 9 };
        shoulder = { x - 10, feet - 22 };
        head = { x - 12, feet - 28 };
        knee[0] = hip + QPointF(3, 7);
        foot[0] = knee[0] + QPointF(-8, 1);
        knee[1] = hip + QPointF(11, 4);
        foot[1] = knee[1] + QPointF(12, 3);
        elbow[0] = shoulder + QPointF(-4, 8);
        hand[0] = elbow[0] + QPointF(-2, 7);
        elbow[1] = shoulder + QPointF(8, -1);
        hand[1] = elbow[1] + QPointF(8, -3);
    } else {
        // Measured down from the top of the standing box: the head fills
        // its top, the shoulders sit under the chin. Running, the body
        // rises off each push and leans into the pace.
        const double top = feet - Course::kStandHeight;
        const double bob = running && !flying ? -2.0 * std::abs(std::sin(phase)) : 0.0;
        const double lean = running ? 2.0 : 0.0;
        hip = { x, feet - 27 + bob };
        shoulder = { x + 3 + lean, top + 12 + bob };
        head = { x + 5 + lean, top + 5 + bob };
        for (int i = 0; i < 2; ++i) {
            const double side = i == 0 ? -1.0 : 1.0;
            double thigh;
            double shin;
            double upper;
            double fore;
            if (flying) {
                thigh = i == 0 ? -0.4 : 1.2;
                shin = i == 0 ? -1.4 : 0.1;
                upper = i == 0 ? -2.2 : 2.5;
                fore = upper + 0.5;
            } else if (running) {
                const double swing = std::sin(phase) * side;
                thigh = 0.75 * swing;
                // The knee folds most as the leg comes through behind.
                shin = thigh - 0.3 - 0.9 * std::max(0.0, -std::cos(phase) * side);
                upper = -0.8 * swing;
                fore = upper + 1.3;
            } else {
                // Standing ready, breathing.
                thigh = 0.12 * side;
                shin = thigh;
                upper = 0.15 * side + 0.04 * std::sin(m_time * 2.0);
                fore = upper + 0.4;
            }
            knee[i] = limbEnd(hip, thigh, 14.0);
            foot[i] = limbEnd(knee[i], shin, 13.0 - bob);
            elbow[i] = limbEnd(shoulder, upper, 11.0);
            hand[i] = limbEnd(elbow[i], fore, 10.0);
        }
    }

    const auto leg = [&](int i) {
        outlinedLine(p, hip, knee[i], 6.5, trousers, outline);
        outlinedLine(p, knee[i], foot[i], 5.5, trousers, outline);
        outlinedLine(p, foot[i], foot[i] + QPointF(4.5, 0.5), 5.5, boot, outline);
        // The cuff of the boot, and its sole.
        outlinedLine(p, foot[i] + QPointF(-0.5, -2.2), foot[i] + QPointF(1.0, -2.6), 3.0, boot.lighter(135), 0.0);
        outlinedLine(p, foot[i] + QPointF(-1.0, 2.6), foot[i] + QPointF(5.5, 3.0), 1.2, kOutline, 0.0);
    };
    const auto arm = [&](int i) {
        outlinedLine(p, shoulder, elbow[i], 4.5, i == 0 ? tunic.darker(120) : tunic, outline);
        outlinedLine(p, elbow[i], hand[i], 4.0, skin, outline);
        p.setPen(QPen(kOutline, outline * 0.8));
        p.setBrush(i == 0 ? skin.darker(112) : skin);
        p.drawEllipse(hand[i], 2.6, 2.6);
    };

    leg(0);
    arm(0);

    // The pack on its back, a rolled blanket strapped on top.
    {
        const QPointF along = shoulder - hip;
        const double angle = std::atan2(along.y(), along.x()) * 180.0 / std::numbers::pi + 90.0;
        p.save();
        p.translate(hip + along * 0.6);
        p.rotate(angle);
        p.setPen(QPen(kOutline, outline));
        p.setBrush(pack);
        p.drawRoundedRect(QRectF(-12.5, -9.0, 8.5, 17.0), 2.5, 2.5);
        p.setBrush(pack.lighter(118));
        p.drawRoundedRect(QRectF(-12.0, -1.0, 7.0, 6.0), 1.5, 1.5);
        p.setBrush(QColor(0xc8, 0xb4, 0x8a));
        p.drawRoundedRect(QRectF(-14.0, -13.5, 11.5, 5.5), 2.7, 2.7);
        p.restore();
    }

    // The scarf streams out behind and ripples.
    {
        QPainterPath tail;
        const QPointF neck = shoulder + QPointF(-1, -2);
        tail.moveTo(neck);
        const double wind = running ? 1.0 : 0.35;
        for (int i = 1; i <= 4; ++i)
            tail.lineTo(neck + QPointF(-6.0 * i * wind - (running ? 0 : 1.5 * i),
                                       std::sin(m_time * 14.0 + i * 1.3) * 2.2 * i * wind + i * (running ? 0.6 : 3.0)));
        p.setBrush(Qt::NoBrush);
        p.setPen(QPen(kOutline, 5.0 + 2.0 * outline, Qt::SolidLine, Qt::RoundCap, Qt::RoundJoin));
        p.drawPath(tail);
        p.setPen(QPen(scarf, 5.0, Qt::SolidLine, Qt::RoundCap, Qt::RoundJoin));
        p.drawPath(tail);
        p.setPen(QPen(scarf.lighter(135), 1.4, Qt::SolidLine, Qt::RoundCap, Qt::RoundJoin));
        p.drawPath(tail.translated(0, -1.2));
    }

    // The tunic, lit from the front where the sun is.
    outlinedLine(p, hip, shoulder, 13.0, tunic, outline);
    outlinedLine(p, hip + QPointF(3.0, -1.0), shoulder + QPointF(3.0, 1.5), 3.5, tunic.lighter(122), 0.0);
    outlinedLine(p, hip + QPointF(-3.5, -1.0), shoulder + QPointF(-3.5, 2.0), 3.0, tunic.darker(125), 0.0);
    // The belt and its buckle, and the strap of the pack.
    const QPointF waist = hip + (shoulder - hip) * 0.15;
    outlinedLine(p, waist + QPointF(-5, 0), waist + QPointF(5, 0), 2.5, boot, 0.0);
    outlinedLine(p, waist + QPointF(1.5, 0), waist + QPointF(3.0, 0), 2.6, kGold.darker(115), 0.0);
    outlinedLine(p, shoulder + QPointF(-3.5, 1), waist + QPointF(2.0, -2.0), 1.8, pack.darker(120), 0.0);
    outlinedLine(p, shoulder + QPointF(-4, 0), shoulder + QPointF(4, 0), 5.0, scarf, 0.0);

    // A tail of hair that bounces with the stride.
    {
        const double bounce = running ? std::sin(phase * 2.0) * 2.5 : std::sin(m_time * 2.0) * 0.8;
        QPainterPath tail;
        tail.moveTo(head + QPointF(-5.5, -3.5));
        tail.quadTo(head + QPointF(-12.0, -4.0 + bounce * 0.5), head + QPointF(-14.0, 2.0 + bounce));
        p.setBrush(Qt::NoBrush);
        p.setPen(QPen(kOutline, 4.0 + 2.0 * outline, Qt::SolidLine, Qt::RoundCap));
        p.drawPath(tail);
        p.setPen(QPen(hair, 4.0, Qt::SolidLine, Qt::RoundCap));
        p.drawPath(tail);
    }
    p.setPen(QPen(kOutline, outline));
    p.setBrush(skin);
    p.drawEllipse(head, 7.5, 7.5);
    // Hair over the back and top of the head, with a band.
    QPainterPath cap;
    cap.moveTo(head + QPointF(4, -5));
    cap.arcTo(QRectF(head.x() - 8, head.y() - 8, 16, 16), 50, 170);
    cap.closeSubpath();
    p.setBrush(hair);
    p.drawPath(cap);
    p.setPen(Qt::NoPen);
    p.setBrush(hair.lighter(150));
    p.drawEllipse(head + QPointF(-1.0, -5.5), 3.0, 1.2);
    // An ear, the eye with a glint, a brow and a mouth.
    p.setPen(QPen(kOutline, outline * 0.6));
    p.setBrush(skin.darker(108));
    p.drawEllipse(head + QPointF(-1.5, 0.5), 1.8, 2.3);
    p.setPen(Qt::NoPen);
    p.setBrush(kOutline);
    p.drawEllipse(head + QPointF(3.5, -0.5), 1.4, 1.6);
    p.setBrush(Qt::white);
    p.drawEllipse(head + QPointF(3.9, -1.0), 0.5, 0.5);
    p.setPen(QPen(hair, 1.1, Qt::SolidLine, Qt::RoundCap));
    p.drawLine(head + QPointF(2.0, -3.2), head + QPointF(5.2, -3.0));
    p.setPen(QPen(skin.darker(150), 0.9, Qt::SolidLine, Qt::RoundCap));
    p.drawLine(head + QPointF(4.0, 3.6), head + QPointF(6.0, 3.2));

    leg(1);
    arm(1);
    p.restore();
    p.setOpacity(1.0);
}

void RunnerView::paintAir(QPainter& p) const
{
    // What drifts in the air is the season's (GHUB-0260): motes in the
    // jungle, leaves in autumn, snow, and dust in the dry season.
    const double scroll = m_course.distance();
    const Biomes::Place place = Biomes::at(scroll / Course::kUnitsPerMetre);
    const RunnerArt::Viewport& frame = m_looks[0].frame;
    const QRectF area(0, frame.top, Course::kWidth, Course::kGroundY - frame.top);
    RunnerArt::paintWeather(p, place.from, 1.0 - place.blend, m_time, scroll * 0.3, area, 1.0, m_looks[0].mote);
    if (place.blend > 0.0)
        RunnerArt::paintWeather(p, place.to, place.blend, m_time, scroll * 0.3, area, 1.0, m_looks[0].mote);
}

void RunnerView::paintWarnings(QPainter& p) const
{
    // Before an obstacle comes into view, a badge at the right edge says
    // what it will need: an arrow up to jump, down to duck.
    const double outline = outlineWidth();
    for (const Course::Obstacle& o : m_course.obstacles()) {
        // A boulder closes faster, so its badge shows from further off.
        const double lead = m_course.speed() * 1.1 * (o.kind == Course::Kind::Boulder ? 1.0 + Course::kRollShare : 1.0);
        const double before = Course::liveX(o) - Course::kWidth;
        if (before < 0.0 || before > lead)
            continue;
        const double near = 1.0 - before / lead;
        const bool duck = o.overhead();
        const QPointF c(Course::kWidth - 24.0, Course::kGroundY - 92.0);
        const double r = 15.0 + 3.0 * near;
        p.setOpacity(0.35 + 0.65 * near);
        p.setPen(QPen(kOutline, outline * 1.4));
        p.setBrush(kGold);
        p.drawEllipse(c, r, r);
        QPainterPath arrow;
        const double d = duck ? 1.0 : -1.0;
        arrow.moveTo(c + QPointF(0, d * r * 0.62));
        arrow.lineTo(c + QPointF(-r * 0.5, d * r * 0.02));
        arrow.lineTo(c + QPointF(-r * 0.2, d * r * 0.02));
        arrow.lineTo(c + QPointF(-r * 0.2, -d * r * 0.58));
        arrow.lineTo(c + QPointF(r * 0.2, -d * r * 0.58));
        arrow.lineTo(c + QPointF(r * 0.2, d * r * 0.02));
        arrow.lineTo(c + QPointF(r * 0.5, d * r * 0.02));
        arrow.closeSubpath();
        p.setPen(Qt::NoPen);
        p.setBrush(kOutline);
        p.drawPath(arrow);
        p.setOpacity(1.0);
        break;   // only the nearest
    }
}

void RunnerView::paintEffects(QPainter& p) const
{
    paintParticles(p, m_particles);
}

void RunnerView::paintStreaks(QPainter& p) const
{
    // From past half the climb to the cruise they fade in. Each is placed
    // by the distance run, so a held shot shows the same streaks every time,
    // and they keep above the obstacles' tops.
    const double pace = (m_course.speed() - Course::kStartSpeed) / (Course::kCruiseSpeed - Course::kStartSpeed);
    const double strength = effects::motion(std::clamp((pace - 0.55) / 0.45, 0.0, 1.0));
    if (strength <= 0.0 || m_course.phase() != Course::Phase::Running)
        return;
    const int count = effects::particles(14);
    // What drifts in the air may leave the painter faded.
    p.save();
    p.setOpacity(1.0);
    for (int i = 0; i < count; ++i) {
        const auto n = std::uint32_t(i);
        const double a = fraction(n * 2654435761U + 17U);
        const double b = fraction(n * 2246822519U + 5U);
        const double c = fraction(n * 3266489917U + 29U);
        const double length = 40.0 + 60.0 * b;
        const double span = Course::kWidth + length + 60.0;
        const double x = Course::kWidth + 30.0 - std::fmod(m_course.distance() * (2.0 + b) + a * span, span);
        const double y = 30.0 + c * 170.0;
        QLinearGradient trail(QPointF(x, y), QPointF(x + length, y));
        trail.setColorAt(0.0, QColor(255, 255, 255, int(120 * strength)));
        trail.setColorAt(1.0, QColor(255, 255, 255, 0));
        p.setPen(QPen(QBrush(trail), 1.4, Qt::SolidLine, Qt::RoundCap));
        p.drawLine(QPointF(x, y), QPointF(x + length, y));
    }
    p.restore();
}

void RunnerView::paintPopups(QPainter& p) const
{
    QFont f = font();
    f.setBold(true);
    f.setPixelSize(Legibility::instance().enabled() ? 18 : 14);
    RunnerChrome::paintPopups(p, m_popups, f);
}

void RunnerView::paintHud(QPainter& p) const
{
    const int best = std::max(m_table.isEmpty() ? 0 : m_table.first(), m_course.score());
    RunnerChrome::paintScoreStrip(p, { .strip = hudStripRect(),
                                       .s = scale(),
                                       .legible = Legibility::instance().enabled(),
                                       .hearts = m_course.hearts(),
                                       .maxHearts = Course::kHearts,
                                       .guardianStep = m_course.over() ? 0 : m_course.perks().guardianStep(),
                                       .score = tr("Score %1").arg(m_course.score()),
                                       .best = (m_course.relaxed() ? tr("Relaxed best %1") : tr("Best %1")).arg(best),
                                       .under = tr("%1 m   %2 coins").arg(m_course.metres()).arg(m_course.coinsTaken()),
                                       .big = courseFont(17),
                                       .small = courseFont(13, false),
                                       .powers = { m_course.perks().left(RunPerks::Power::Shield),
                                                   m_course.perks().left(RunPerks::Power::Magnet),
                                                   m_course.perks().left(RunPerks::Power::Double) },
                                       .time = m_time,
                                       .multiplier = m_course.perks().multiplier(),
                                       .base = m_course.perks().base(),
                                       .chain = m_course.perks().chain() });
    // The set of the season the runner is in (GHUB-0425).
    const Biomes::Look season = Biomes::at(m_course.distance() / Course::kUnitsPerMetre).main();
    paintGemSet(p, hudStripRect(), scale(), gemsIn(m_gems, season));
}

QRectF RunnerView::hudStripRect() const
{
    const QRectF f = courseRect();
    const double s = scale();
    return QRectF(f.left() + 10 * s, f.top() + 6 * s, f.width() - 20 * s, 26 * s);
}

QRectF RunnerView::scorePlaqueRect() const
{
    // The line under the score shows on the start card too, so the plate is
    // always two lines tall.
    const double s = scale();
    const QRectF strip = hudStripRect();
    return QRectF(strip.left(), strip.top() - 2 * s, strip.width(), RunnerChrome::scorePlaqueHeight(strip, s, true));
}

QRectF RunnerView::panelRect(double heightUnits) const
{
    const QRectF f = courseRect();
    const double s = scale();
    const double panelW = std::min(f.width() - 30 * s, 380 * s);
    const double h = std::min(f.height() - 20 * s, heightUnits * s * (Legibility::instance().enabled() ? 1.2 : 1.0));
    // Right of the runner, so the panel never hides it.
    const double centre = std::max(f.center().x(), f.left() + Course::kRunnerX * s + 40 * s + panelW / 2.0);
    return QRectF(centre - panelW / 2.0, f.top() + 160 * s - h / 2.0, panelW, h);
}

double RunnerView::readyUnits() const
{
    // The title, two lines of keys, the goals' heading and three goals, and
    // the line to start; one line more when it names the Relaxed pace.
    return 196.0 + (m_course.relaxed() ? 22.0 : 0.0);
}

QRectF RunnerView::readyPanelRect() const
{
    // Never over the score plate, nor past the foot of the course.
    QRectF r = panelRect(readyUnits());
    const double s = scale();
    const double plateBottom = scorePlaqueRect().bottom() + 4 * s;
    if (r.top() < plateBottom)
        r.moveTop(plateBottom);
    r.setBottom(std::min(r.bottom(), courseRect().bottom() - 4 * s));
    return r;
}

QRectF RunnerView::summaryRect() const
{
    // Below the score plate, as wide as two columns need, in the middle of
    // the room left.
    const QRectF f = courseRect();
    const double s = scale();
    const double w = std::min(f.width() - 30 * s, RunnerChrome::kRunSummaryWidthUnits * s);
    const double top = scorePlaqueRect().bottom() + 4 * s;
    const double room = f.bottom() - 4 * s - top;
    const double h = std::min(room, RunnerChrome::kRunSummaryUnits * s * (Legibility::instance().enabled() ? 1.2 : 1.0));
    return QRectF(f.center().x() - w / 2.0, top + (room - h) / 2.0, w, h);
}

void RunnerView::paintPanel(QPainter& p, const QRectF& r) const
{
    RunnerChrome::paintPanel(p, r, RunnerChrome::runnerPanel());
}

void RunnerView::paintOverlay(QPainter& p) const
{
    const QRectF f = courseRect();
    const double s = scale();
    const bool legible = Legibility::instance().enabled();

    const auto line = [&](const QRectF& r, const QString& text, double size, const QColor& c,
                          bool bold = true) {
        p.setFont(courseFont(size, bold));
        shadowedText(p, r, Qt::AlignCenter | Qt::TextWordWrap, text, c, 220);
    };

    if (m_seasonAge < 3.0 && !m_course.over() && !m_pause->isChecked()) {
        QString hint;
        switch (m_lookShown) {
        case Biomes::Look::Jungle: hint = tr("Duck under swinging vines"); break;
        case Biomes::Look::Autumn: hint = tr("Watch shadows and jump the logs"); break;
        case Biomes::Look::Winter: hint = tr("Ice keeps you ducking longer"); break;
        case Biomes::Look::Dry: hint = tr("Hop over crumbling ground"); break;
        }
        line(QRectF(f.left(), f.top() + 62 * s, f.width(), 36 * s), Biomes::name(m_lookShown), 24, kGold);
        line(QRectF(f.left(), f.top() + 99 * s, f.width(), 28 * s), hint, 18, kInk);
    } else if (m_bannerAge < 1.8 && !m_banner.isEmpty() && !m_course.over() && !m_pause->isChecked()) {
        const double fade = std::clamp(std::min(m_bannerAge * 5.0, (1.8 - m_bannerAge) * 2.5), 0.0, 1.0);
        p.save();
        p.setOpacity(fade);
        line(RunnerChrome::bannerRect(f, 70, s, courseFont(26, true), m_banner), m_banner, 26, kGold);
        p.restore();
    }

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
                             .font = [this](double units, bool bold) { return courseFont(units, bold); } });
        return;
    }

    const bool paused = m_pause->isChecked();
    if (paused || m_course.phase() == Course::Phase::Ready) {
        const QRectF panel = readyPanelRect();
        paintPanel(p, panel);
        // Rows in course units, scaled to the card's own height.
        const double u = panel.height() / readyUnits();
        double y = panel.top() + 6 * u;
        const auto row = [&](double units) {
            const QRectF r(panel.left(), y, panel.width(), units * u);
            y += units * u;
            return r;
        };
        line(row(32), paused ? tr("Paused") : tr("Ruin Runner"), 28, kGold);
        line(row(22), tr("Space or Up jumps.  Down ducks."), 15, kInk, false);
        line(row(22), tr("Three hearts.  P pauses."), 15, kInk, false);
        if (m_course.relaxed())
            line(row(22), tr("Relaxed pace: a lower top speed"), 15, kGold);
        line(row(22), goalsHeading(m_goalsMetBefore), 15, kGold);
        const double inset = panel.width() * 0.16;
        for (const RunGoals::Goal& g : m_goals.goals())
            paintGoalLine(p, row(20).adjusted(inset, 0, -inset / 2.0, 0), g, courseFont(14, false), s);
        line(row(26), paused ? tr("Press P to carry on") : tr("Press Space to start"), 17, kGold);
    }
}

// ---- input ----

void RunnerView::keyPressEvent(QKeyEvent* event)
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
    case Qt::Key_Down:
    case Qt::Key_S:
        m_duckKey = true;
        break;
    default:
        GameView::keyPressEvent(event);
        return;
    }
    m_course.setDuck(m_duckKey || m_duckButton);
    readEvents();
    update();
}

void RunnerView::keyReleaseEvent(QKeyEvent* event)
{
    if (event->isAutoRepeat()) {
        GameView::keyReleaseEvent(event);
        return;
    }
    switch (event->key()) {
    case Qt::Key_Down:
    case Qt::Key_S:
        m_duckKey = false;
        break;
    default:
        GameView::keyReleaseEvent(event);
        return;
    }
    m_course.setDuck(m_duckKey || m_duckButton);
}

void RunnerView::mousePressEvent(QMouseEvent* event)
{
    setFocus();
    if (m_pause->isChecked())
        return;
    if (event->button() == Qt::LeftButton) {
        if (m_course.over()) {
            newGame();
            return;
        }
        m_course.jump();
    } else if (event->button() == Qt::RightButton) {
        m_duckButton = true;
    }
    m_course.setDuck(m_duckKey || m_duckButton);
    readEvents();
    update();
}

void RunnerView::mouseReleaseEvent(QMouseEvent* event)
{
    if (event->button() == Qt::RightButton) {
        m_duckButton = false;
        m_course.setDuck(m_duckKey || m_duckButton);
    }
    GameView::mouseReleaseEvent(event);
}

void RunnerView::focusOutEvent(QFocusEvent* event)
{
    // A key let go of elsewhere never comes back here, so it would stick.
    releaseKeys();
    GameView::focusOutEvent(event);
}

// How to play (GHUB-0016). Written for this collection from what this file
// and runnercourse.cpp do: the points are kCoinPoints and kUnitsPerMetre, the
// hearts kHearts, the keys keyPressEvent() and buildActions().
QString RunnerView::rulesText() const
{
    return tr(
        "<h3>The aim</h3>"
        "<p>Run through the jungle ruins for as long as you can. Jump and duck "
        "past what is in your way, pick up coins, and beat your best score.</p>"

        "<h3>How it plays</h3>"
        "<ul>"
        "<li>The run waits until you press Space.</li>"
        "<li>The runner keeps running on its own. The pace starts gently and rises "
        "the longer the run lasts, up to a top speed.</li>"
        "<li>In autumn, watch for growing shadows and jump the logs that fall there.</li>"
        "<li>On winter ice you keep ducking for a moment after you let go.</li>"
        "<li>In the dry season crumbling floors are much more common.</li>"
        "<li>When the jungle returns, duck under the swinging vines.</li>"
        "<li>Jump over roots, carved stones and pits.</li>"
        "<li>Further in, a grey boulder rolls at you, faster than the ground comes: "
        "jump it sooner than it looks.</li>"
        "<li>Later still comes a crumbling floor of grey slabs over a dark gap. It "
        "gives way if you stand on it for more than a moment, so hop across it.</li>"
        "<li>Duck under the walls that come down from above. "
        "Each has a gold band along its lower edge.</li>"
        "<li>Before something comes into view, a gold badge at the right edge shows "
        "an arrow: up means jump, down means duck.</li>"
        "<li>Obstacles come in short patterns with a beat of their own, such as a "
        "steady three or a quick pair. The run starts with easy ones and works up to "
        "hard ones, and after each hard pattern comes a breather with coins.</li>"
        "<li>Every jump is the same height. A jump pressed just before landing "
        "happens as soon as you land.</li>"
        "<li>Some coins follow the curve of a good jump, as a hint of when to go.</li>"
        "<li>Large bright coins lead up to a high route. Jump onto the first "
        "shelf, then jump the roots and gaps for extra coins. Duck to drop "
        "through to safe ground, or stay low and run underneath.</li>"
        "<li>Now and then a gem sits low just before a root or a stone: a teal jewel, "
        "round, a diamond or a triangle. Only a jump begun late takes it, and it is "
        "yours only if you then clear that obstacle without a knock; run into it and "
        "the gem is lost. Each season has a set of the three shapes to find, shown "
        "under your best score: a filled gem for one found, an outline for one still "
        "to find. Gems are kept between runs and shared by both Ruin Runners.</li>"
        "<li>Now and then a round token with a pink rim lies on the path. Run into it: "
        "a shield (a blue crest) takes the next knock without costing a heart; a magnet "
        "(a horseshoe) pulls coins to you; a cross and a 2 make every coin pay twice. "
        "Each lasts a few seconds, shown under the hearts as a ring that empties and the "
        "seconds left. The token there pulses as it is about to end.</li>"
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
        "<li>Space, Up, W or Enter: jump.</li>"
        "<li>Down or S: duck, for as long as you hold it. In the air it drops you faster.</li>"
        "<li>A left click jumps. Holding the right mouse button ducks.</li>"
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
