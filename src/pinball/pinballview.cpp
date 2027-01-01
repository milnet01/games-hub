#include "pinballview.h"

#include "dealseed.h"
#include "effects.h"
#include "legibility.h"
#include "runner/framepacer.h"
#include "scores.h"
#include "sound.h"
#include "theme.h"

#include <QFocusEvent>
#include <QKeyEvent>
#include <QLocale>
#include <QMouseEvent>
#include <QPainter>
#include <QLinearGradient>
#include <QPainterPath>
#include <QPixmap>
#include <QPixmapCache>
#include <QPushButton>
#include <QRadialGradient>

#include <algorithm>
#include <cmath>
#include <numbers>

namespace {
// Qt gives both Shift keys one key code, so only the hardware scan code tells
// right Shift from left, and the code differs by platform (GHUB-0234, owner's
// call 2026-11-04). A Shift whose side cannot be read works the left flipper,
// as every Shift did before.
bool isRightShift(const QKeyEvent* event)
{
#ifdef Q_OS_WIN
    return event->nativeScanCode() == 0x36;
#else
    return event->nativeScanCode() == 62; // X11 and Wayland keycode: evdev 54 + 8
#endif
}
constexpr QColor kPlayfield { 0x1b, 0x21, 0x3d };
constexpr QColor kWallInk { 0x7d, 0x8a, 0xa8 };
constexpr QColor kSaverGlow { 0x4d, 0xe0, 0xc0 };
constexpr QColor kKickbackGlow { 0xff, 0x7a, 0x59 };
constexpr QColor kLaneLit { 0x4f, 0xc3, 0xf7 };
constexpr QColor kTargetFace { 0xff, 0x9f, 0x43 };
constexpr QColor kTiltRed { 0xff, 0x55, 0x4f };
// The table's shake on a nudge, in table units at full strength, and how
// fast it settles.
constexpr double kNudgeShake = 7.0;
constexpr double kShakeSettle = 5.0;
// How long a callout stays on the table, fading over the last part; the
// bonus stays longer, being sums to read.
constexpr double kCalloutSeconds = 2.8;
constexpr double kBonusCalloutSeconds = 4.5;
// Callouts' own heights on the table, and the room each takes when one is
// stacked below another.
constexpr double kCalloutHeight = 30.0;
constexpr double kCalloutSpacing = 36.0;
// Callouts share one band, two lines deep, between the lowest bumper and the
// mission lamps, so news never covers a bumper and the eye knows where to
// look. A third line pushes the oldest off: more cannot be read in time.
constexpr double kCalloutBandY = 432.0;
constexpr int kMaxCallouts = 2;
// How quickly a callout glides up into the line its predecessor left.
constexpr double kCalloutGlide = 10.0;
// Where the mission panel sits: between the slingshots, below the bumpers.
constexpr double kMissionLampsY = 500.0;
constexpr double kMissionNameY = 524.0;
constexpr double kMissionProgressY = 546.0;
constexpr double kBonusLineY = 568.0;
// The plunger meter runs up the empty launch lane above the parked ball.
constexpr double kMeterTop = 488.0;
constexpr double kMeterBottom = 640.0;
// The ball's trail at full Effects, in frames.
constexpr int kTrailFrames = 10;
// How long a hit's points stay, fading over the last part.
constexpr double kHitPointsSeconds = 1.8;

// A lamp's face: brightest at its centre and falling to its own colour at the
// rim, as a bulb under a plastic insert looks (Adams 2005).
QRadialGradient lampFace(QPointF centre, double radius, const QColor& colour, double level)
{
    const float hue = colour.hueF();
    const float saturation = colour.saturationF();
    const QColor core = QColor::fromHsvF(hue, float(saturation * (1.0 - level * 0.8)),
                                         float(std::min(1.0, 0.46 + level * 0.9)));
    const QColor rim = QColor::fromHsvF(hue, float(saturation * (1.0 - level * 0.25)),
                                        float(std::min(1.0, 0.30 + level * 0.75)));
    QRadialGradient face(centre, radius);
    face.setColorAt(0.0, core);
    face.setColorAt(0.6, rim);
    face.setColorAt(1.0, rim.darker(120));
    return face;
}

// In the light show, a chase along `count` lamps: true for the one lit now.
bool showStep(double seconds, int index, int count)
{
    return int(seconds * 5.0) % count == index;
}
}

PinballView::PinballView(QWidget* parent)
    : GameView(parent)
    , m_fxRandom(dealSeed())
{
    setMinimumSize(PinballView::minimumSizeHint());
    setFocusPolicy(Qt::StrongFocus);

    m_pacer = new FramePacer(this, [this](double dt) { tick(dt); });

    buildActions();
    buildLamps();
    newGame();
}

void PinballView::buildActions()
{
    auto* newAction = new QAction(tr("New Game"), this);
    newAction->setShortcut(QKeySequence::New);
    connect(newAction, &QAction::triggered, this, &PinballView::newGame);
    m_actions.append(newAction);

    auto* launch = new QAction(tr("Launch"), this);
    connect(launch, &QAction::triggered, this, [this] {
        launchBall();
        setFocus();
    });
    m_actions.append(launch);
}

void PinballView::newGame()
{
    cancelAnnouncements();
    recordBest();
    m_newBest = false;
    m_table.newGame();
    m_callouts.clear();
    m_sparks.clear();
    m_hitPoints.clear();
    m_trails.clear();
    m_ballTurns.clear();
    m_lastScore = 0;
    m_celebrate = 0.0;
    m_announced = false;
    // A key let go of while the game-over box had focus never reached the
    // table, so its hold would keep a flipper up into the new game.
    releaseHolds();
    m_pacer->start();
    setFocus();
    update();
    refresh();
}

void PinballView::activate()
{
    setFocus();
    m_pacer->start();
    refresh();
}

void PinballView::deactivate()
{
    m_pacer->stop();
    recordBest();
    // A key let go of while another game had focus never reaches this view,
    // so its hold would keep the flipper up, or the plunger charging, for good.
    releaseHolds();
}

void PinballView::focusOutEvent(QFocusEvent* event)
{
    releaseHolds();
    GameView::focusOutEvent(event);
}

void PinballView::releaseHolds()
{
    m_plungerHeld = false;
    m_leftHolds = 0;
    m_rightHolds = 0;
    m_table.setFlipper(true, false);
    m_table.setFlipper(false, false);
}

void PinballView::launchBall()
{
    if (m_table.ballInLane())
        Sound::instance().play(Sound::kLaunch);
    m_table.launch();
}

void PinballView::hold(bool left, unsigned source, bool down)
{
    unsigned& holds = left ? m_leftHolds : m_rightHolds;
    holds = down ? (holds | source) : (holds & ~source);
    m_table.setFlipper(left, holds != 0);
}

void PinballView::tick(double frame)
{
    if (m_plungerHeld)
        m_table.chargePlunger(frame);

    m_table.advance(frame);

    if (m_table.takeBumperHits() > 0)
        Sound::instance().play(Sound::kBumper);
    if (m_table.takeSlingHits() > 0)
        Sound::instance().play(Sound::kSlingshot);
    handleEvents();
    for (Callout& c : m_callouts)
        c.age += frame;
    std::erase_if(m_callouts, [](const Callout& c) { return c.age >= c.life; });
    for (size_t i = 0; i < m_callouts.size(); ++i) {
        const double line = kCalloutBandY + kCalloutSpacing * double(i);
        m_callouts[i].at.ry() += (line - m_callouts[i].at.y()) * std::min(1.0, frame * kCalloutGlide);
    }

    m_animSeconds += frame;
    if (m_table.score() != m_lastScore) {
        m_lastScore = m_table.score();
        m_celebrate = 1.0;
    }
    m_celebrate = std::max(0.0, m_celebrate - frame * 2.2);
    m_shake = std::max(0.0, m_shake - frame * kShakeSettle);

    if (m_table.takeBallLost()) {
        Sound::instance().play(Sound::kDrain);
        refresh();
    }

    advanceEffects(frame);

    // The clock keeps running after the last ball, for the light show the
    // table plays while it waits for the next game; deactivate() stops it.
    if (m_table.gameOver())
        announceGameOver();

    refresh();
    update();
}

void PinballView::handleEvents()
{
    using Kind = PinballTable::Event::Kind;
    for (const PinballTable::Event& e : m_table.takeEvents()) {
        // Sparks and the points, where the hit happened. The spinner's run of
        // small scores would bury everything else, so it shows none.
        QColor hit;
        int sparks = 0;
        switch (e.kind) {
        case Kind::Bumper:
            hit = QColor(0xff, 0xe0, 0x8a);
            sparks = 12;
            break;
        case Kind::Sling:
        case Kind::DropTarget:
            hit = kTargetFace;
            sparks = 9;
            break;
        case Kind::Rollover:
            hit = kLaneLit;
            sparks = 6;
            break;
        case Kind::Kickback:
            hit = kKickbackGlow;
            sparks = 16;
            break;
        case Kind::SkillShot:
        case Kind::LanesComplete:
        case Kind::DropBank:
            hit = Theme::kGold;
            sparks = 20;
            break;
        case Kind::MissionComplete:
        case Kind::FinaleStart:
        case Kind::MultiballStart:
        case Kind::Jackpot:
            hit = Theme::kGold;
            sparks = 30;
            break;
        case Kind::Lock:
            hit = kLaneLit;
            sparks = 16;
            break;
        case Kind::BallSaved:
        case Kind::Spinner:
        case Kind::FinaleEnd:
        case Kind::Bonus:
        case Kind::MultiballEnd:
        case Kind::Nudge:
        case Kind::TiltWarning:
        case Kind::Tilt:
            break;
        }
        if (sparks > 0)
            burst(e.at, hit, sparks);
        if (sparks > 0 && e.points > 0 && e.kind != Kind::SkillShot && e.kind != Kind::LanesComplete
            && e.kind != Kind::Jackpot && e.kind != Kind::Lock)
            showHitPoints(e.points, e.at, hit.lighter(115));

        switch (e.kind) {
        case Kind::Rollover:
            Sound::instance().play(Sound::kPop);
            break;
        case Kind::SkillShot:
            Sound::instance().play(Sound::kWin);
            callout(tr("SKILL SHOT %1").arg(QLocale().toString(e.points)), Theme::kGold, kCalloutSeconds);
            break;
        case Kind::BallSaved:
            Sound::instance().play(Sound::kCoin);
            callout(tr("BALL SAVED"), kSaverGlow, kCalloutSeconds);
            break;
        case Kind::LanesComplete:
            Sound::instance().play(Sound::kWin);
            callout(tr("BONUS %1×").arg(m_table.multiplier()), Theme::kGold, kCalloutSeconds);
            break;
        case Kind::DropTarget:
            Sound::instance().play(Sound::kThud);
            break;
        case Kind::DropBank:
            Sound::instance().play(Sound::kWin);
            callout(tr("KICKBACK LIT"), kKickbackGlow, kCalloutSeconds);
            break;
        case Kind::Spinner:
            if (m_animSeconds - m_lastSpinClick > 0.06) {
                Sound::instance().play(Sound::kDiscFlip);
                m_lastSpinClick = m_animSeconds;
            }
            break;
        case Kind::Kickback:
            Sound::instance().play(Sound::kLaunch);
            callout(tr("KICKBACK"), kKickbackGlow, kCalloutSeconds);
            break;
        case Kind::MissionComplete:
            Sound::instance().play(Sound::kWin);
            // The points rise from the hit like any other; the finale that
            // the last mission opens says the rest in its own two lines.
            if (!m_table.finaleRunning()) {
                callout(tr("MISSION COMPLETE"), Theme::kGold, kCalloutSeconds);
                callout(tr("NEXT: %1").arg(missionName(m_table.mission())), kLaneLit, kCalloutSeconds);
            }
            break;
        case Kind::FinaleStart:
            callout(tr("FINALE!"), Theme::kGold, kCalloutSeconds);
            callout(tr("EVERY HIT +%1").arg(QLocale().toString(PinballTable::kFinaleHitPoints)), Theme::kGold,
                    kCalloutSeconds);
            break;
        case Kind::FinaleEnd:
            Sound::instance().play(Sound::kCoin);
            callout(tr("FINALE OVER"), kLaneLit, kCalloutSeconds);
            callout(tr("ROUND %1").arg(m_table.round()), kLaneLit, kCalloutSeconds);
            break;
        case Kind::Lock:
            Sound::instance().play(Sound::kThud);
            // The lock that starts multiball is called out as MULTIBALL!.
            if (e.locked < PinballTable::kLocksForMultiball)
                callout(tr("BALL %1 LOCKED").arg(e.locked), kLaneLit, kCalloutSeconds);
            break;
        case Kind::MultiballStart:
            Sound::instance().play(Sound::kWin);
            callout(tr("MULTIBALL!"), Theme::kGold, kCalloutSeconds);
            callout(tr("SHOOT THE LOCK FOR THE JACKPOT"), Theme::kGold, kCalloutSeconds);
            break;
        case Kind::Jackpot:
            Sound::instance().play(Sound::kWin);
            callout(tr("JACKPOT %1").arg(QLocale().toString(e.points)), Theme::kGold, kCalloutSeconds);
            break;
        case Kind::MultiballEnd:
            break;
        case Kind::Nudge:
            Sound::instance().play(Sound::kThud);
            m_shake = 1.0;
            break;
        case Kind::TiltWarning:
            Sound::instance().play(Sound::kZap);
            callout(tr("WARNING"), kTiltRed, kCalloutSeconds);
            break;
        case Kind::Tilt:
            Sound::instance().play(Sound::kLose);
            m_shake = 1.0;
            break;
        case Kind::Bonus:
            Sound::instance().play(Sound::kCoin);
            callout(e.times > 1 ? tr("BONUS %1 × %2").arg(QLocale().toString(e.points / e.times)).arg(e.times)
                                : tr("BONUS"),
                    Theme::kGold, kBonusCalloutSeconds);
            callout(QLocale().toString(e.points), Theme::kGold, kBonusCalloutSeconds);
            break;
        case Kind::Bumper:
        case Kind::Sling:
            break; // sounded from the hit counts above
        }
    }
}

void PinballView::recordBest()
{
    if (m_table.score() > 0 && Scores::instance().recordHigh(Scores::pinballBestScore(), m_table.score()))
        m_newBest = true;
}

void PinballView::announceGameOver()
{
    if (m_announced)
        return;
    m_announced = true;

    Sound::instance().play(Sound::kLose);
    recordBest();

    announceEndLater(
        150, tr("Game over"), tr("Out of balls."),
        [this, newBest = m_newBest] {
            return newBest ? tr("Score: %1 — a new best!").arg(m_table.score())
                           : tr("Score: %1   Best: %2")
                                 .arg(m_table.score())
                                 .arg(Scores::instance().best(Scores::pinballBestScore()));
        },
        tr("Play Again"), [this] { newGame(); });
}

void PinballView::refresh()
{
    QString hint;
    if (m_table.gameOver())
        hint = tr("Game over — New Game to play again");
    else if (m_table.ballInLane())
        hint = tr("Hold Space to charge, release to launch");
    else
        hint = tr("Z / M, Shift or ← → for the flippers");

    Q_EMIT statusChanged(tr("Score %1   Balls %2   Best %3   %4")
                             .arg(m_table.score())
                             .arg(std::max(0, m_table.ballsLeft()))
                             .arg(std::max(Scores::instance().best(Scores::pinballBestScore()),
                                           m_table.score()))
                             .arg(hint));
}

double PinballView::glassHeight() const
{
    const bool large = Legibility::instance().enabled();
    return std::max(large ? 30.0 : 20.0, height() * (large ? 0.075 : 0.05));
}

double PinballView::scale() const
{
    // The +24 leaves room for the wooden rails drawn outside the playfield, and
    // the backglass takes its strip off the height before anything is scaled.
    return std::min(width() / (PinballTable::kWidth + 24.0),
                    (height() - glassHeight()) / (PinballTable::kHeight + 24.0));
}

QPointF PinballView::toScreen(QPointF p) const
{
    const double s = scale();
    const double g = glassHeight();
    return { (width() - PinballTable::kWidth * s) / 2 + p.x() * s,
             g + (height() - g - PinballTable::kHeight * s) / 2 + p.y() * s };
}

// A flipper is a tapered bat, not a plain bar: wide at the pivot, narrow at
// the tip, which is what makes it read as a real flipper.
void PinballView::paintFlipper(QPainter& p, const PinballTable::Flipper& f) const
{
    const double s = scale();
    const QPointF pivot = toScreen(f.pivot);
    const QPointF tip = toScreen(m_table.flipperTip(f));

    QPointF axis = tip - pivot;
    const double len = std::hypot(axis.x(), axis.y());
    if (len < 1e-6)
        return;
    axis /= len;
    const QPointF normal(-axis.y(), axis.x());

    const double wide = 8.0 * s;
    const double narrow = 4.2 * s;

    QPainterPath bat;
    bat.moveTo(pivot + normal * wide);
    bat.lineTo(tip + normal * narrow);
    bat.lineTo(tip - normal * narrow);
    bat.lineTo(pivot - normal * wide);
    bat.closeSubpath();

    QLinearGradient g(pivot + normal * wide, pivot - normal * wide);
    g.setColorAt(0.0, QColor(0xf4, 0xf8, 0xff));
    g.setColorAt(0.5, QColor(0xc2, 0xcd, 0xdd));
    g.setColorAt(1.0, QColor(0x82, 0x8f, 0xa2));

    p.setBrush(g);
    p.setPen(QPen(QColor(0x33, 0x3b, 0x4a), std::max(1.0, s)));
    p.drawPath(bat);
    // Rounded ends, drawn over the taper so the bat has no sharp corners.
    p.drawEllipse(tip, narrow, narrow);
    p.drawEllipse(pivot, wide, wide);

    p.setPen(Qt::NoPen);
    p.setBrush(QColor(0x4a, 0x54, 0x66));
    p.drawEllipse(pivot, 4.0 * s, 4.0 * s);
    p.setBrush(QColor(0x9d, 0xaa, 0xbd));
    p.drawEllipse(pivot, 2.0 * s, 2.0 * s);
}

// Painted decoration under the ball: arcs, lane guides and a shooter stripe.
// None of it is collidable — it exists so the table is not bare board.
void PinballView::paintPlayfieldArt(QPainter& p) const
{
    const double s = scale();

    p.setBrush(Qt::NoBrush);
    for (int i = 0; i < 3; ++i) {
        const double radius = (74 + i * 24) * s;
        const QPointF centre = toScreen({ 200, 300 });
        p.setPen(QPen(QColor(0x4f, 0xc3, 0xf7, 30 - i * 7), std::max(1.0, 2.0 * s)));
        p.drawArc(QRectF(centre.x() - radius, centre.y() - radius, radius * 2, radius * 2),
                  200 * 16, 140 * 16);
    }

    // Shooter-lane stripe.
    p.setPen(Qt::NoPen);
    p.setBrush(QColor(0xff, 0xff, 0xff, 12));
    p.drawRect(QRectF(toScreen({ 356, 210 }), QSizeF(30 * s, 480 * s)));

    // The drain: a soft glow rather than a drawn object, so it reads as a
    // warning underfoot instead of scenery on the table.
    // A radial falloff, so the warning has no edges of its own to look like
    // an object painted on the board.
    // The ball saver paints its own glow here while it runs.
    if (m_table.ballSaveLeft() > 0.0 && !m_table.gameOver() && !m_table.tilted())
        return;
    const QPointF mouth = toScreen({ 200, 712 });
    QRadialGradient fade(mouth, 96 * s);
    fade.setColorAt(0.0, QColor(0xe8, 0x51, 0x4f, 96));
    fade.setColorAt(0.6, QColor(0xe8, 0x51, 0x4f, 40));
    fade.setColorAt(1.0, QColor(0xe8, 0x51, 0x4f, 0));
    p.setPen(Qt::NoPen);
    p.setBrush(fade);
    p.drawEllipse(mouth, 96 * s, 62 * s);
}

void PinballView::buildLamps()
{
    m_lamps.clear();

    // An arch of lamps following the dome, chasing left to right.
    for (int i = 0; i < 9; ++i) {
        const double a = std::numbers::pi + (i + 0.5) * (std::numbers::pi / 9.0);
        const double radius = PinballTable::kDomeRadius - 26.0;
        m_lamps.push_back({ QPointF(PinballTable::kDomeCentreX + std::cos(a) * radius,
                                    PinballTable::kDomeCentreY + std::sin(a) * radius),
                            QColor(0x4f, 0xc3, 0xf7), i, 6.5 });
    }

    // A triangle of lamps in among the bumpers.
    m_lamps.push_back({ { 200, 250 }, QColor(0xff, 0xd5, 0x4f), 0, 7.0 });
    m_lamps.push_back({ { 158, 345 }, QColor(0xff, 0xd5, 0x4f), 1, 7.0 });
    m_lamps.push_back({ { 242, 345 }, QColor(0xff, 0xd5, 0x4f), 2, 7.0 });

    // Inlane runs down to the flippers.
    for (int i = 0; i < 4; ++i) {
        const double t = i / 3.0;
        m_lamps.push_back({ QPointF(44 + t * 44, 470 + t * 120),
                            QColor(0x66, 0xe0, 0x8a), i, 5.5 });
        m_lamps.push_back({ QPointF(356 - t * 44, 470 + t * 120),
                            QColor(0x66, 0xe0, 0x8a), i, 5.5 });
    }

    // A pair either side of the shooter lane mouth.
    m_lamps.push_back({ { 300, 180 }, QColor(0xff, 0x9f, 0x43), 4, 6.0 });
    m_lamps.push_back({ { 100, 180 }, QColor(0xff, 0x9f, 0x43), 4, 6.0 });
}

void PinballView::paintLamps(QPainter& p) const
{
    const double s = scale();

    for (const Lamp& lamp : m_lamps) {
        // Idle chase, plus a full-brightness flash whenever the score moves.
        QColor colour = lamp.colour;
        const double chase = 0.5 + 0.5 * std::sin(m_animSeconds * 3.4 - lamp.group * 0.7);
        double level = std::clamp(0.22 + chase * 0.38 + effects::flash(m_celebrate) * 0.75, 0.0, 1.0);
        if (m_table.gameOver()) {
            // The light show between games: rings of light running out from
            // the middle of the table, the colours turning slowly.
            const double out = std::hypot(lamp.at.x() - PinballTable::kDomeCentreX, lamp.at.y() - 360.0);
            const double wave = 0.5 + 0.5 * std::sin(m_animSeconds * 4.0 - out * 0.04);
            level = 0.12 + effects::flash(0.88) * wave * wave;
            colour = QColor::fromHsvF(std::fmod(colour.hueF() + m_animSeconds * 0.07 + out * 0.0015, 1.0),
                                      colour.saturationF(), colour.valueF());
        }

        const QPointF c = toScreen(lamp.at);
        const double r = lamp.radius * s;

        // Bloom around a bright lamp: the halo is what sells it as a light
        // rather than a coloured dot.
        if (level > 0.35) {
            QRadialGradient halo(c, r * 3.4);
            QColor glow = colour;
            glow.setAlphaF(float(std::min(0.55, (level - 0.35) * 0.9)));
            halo.setColorAt(0.0, glow);
            glow.setAlpha(0);
            halo.setColorAt(1.0, glow);
            p.setPen(Qt::NoPen);
            p.setBrush(halo);
            p.drawEllipse(c, r * 3.4, r * 3.4);
        }

        p.setPen(QPen(QColor(0, 0, 0, 110), std::max(0.8, s)));
        p.setBrush(lampFace(c, r, colour, level));
        p.drawEllipse(c, r, r);
        p.setPen(Qt::NoPen);
        p.setBrush(QColor(255, 255, 255, int(60 + level * 130)));
        p.drawEllipse(c - QPointF(r * 0.28, r * 0.32), r * 0.34, r * 0.28);
    }
}

// The top lanes: a soft insert down each, an arrow lamp pointing at its
// rollover, and the rollover button itself. The insert has no edge, so it
// cannot read as a wall the ball would have to clear.
void PinballView::paintTopLanes(QPainter& p) const
{
    const double s = scale();
    const int skill = m_table.skillLane();
    const double pulse = 0.5 + 0.5 * std::sin(m_animSeconds * 6.0);
    const std::vector<PinballTable::Rollover>& lanes = m_table.rollovers();

    for (int i = 0; i < int(lanes.size()); ++i) {
        const PinballTable::Rollover& r = lanes[size_t(i)];

        const QRectF stripe(toScreen(r.at + QPointF(-17, -50)), QSizeF(34 * s, 72 * s));
        QLinearGradient insert(stripe.topLeft(), stripe.bottomLeft());
        insert.setColorAt(0.0, QColor(255, 255, 255, 0));
        insert.setColorAt(0.55, QColor(255, 255, 255, 20));
        insert.setColorAt(1.0, QColor(255, 255, 255, 0));
        p.setPen(Qt::NoPen);
        p.setBrush(insert);
        p.drawRoundedRect(stripe, 14 * s, 14 * s);

        QColor colour = kLaneLit;
        double level = r.lit ? 0.85 + 0.15 * pulse : 0.18 + 0.82 * r.flash;
        if (m_table.gameOver())
            level = showStep(m_animSeconds, i, int(lanes.size())) ? 1.0 : 0.18;
        if (i == skill) {
            colour = Theme::kGold;
            level = std::max(level, 0.55 + 0.45 * pulse);
        }

        const QPointF tip = toScreen(r.at + QPointF(0, -15));
        const double w = 11.0 * s;
        const double h = 17.0 * s;
        if (level > 0.4) {
            QRadialGradient halo(tip - QPointF(0, h * 0.5), h * 2.2);
            QColor glow = colour;
            glow.setAlphaF(float(std::min(0.6, (level - 0.4) * 1.1)));
            halo.setColorAt(0.0, glow);
            glow.setAlpha(0);
            halo.setColorAt(1.0, glow);
            p.setBrush(halo);
            p.drawEllipse(tip - QPointF(0, h * 0.5), h * 2.2, h * 2.2);
        }
        QPainterPath arrow;
        arrow.moveTo(tip);
        arrow.lineTo(tip + QPointF(-w, -h));
        arrow.lineTo(tip + QPointF(w, -h));
        arrow.closeSubpath();
        p.setPen(QPen(QColor(0, 0, 0, 120), std::max(0.8, s)));
        p.setBrush(lampFace(tip - QPointF(0, h * 0.62), h * 0.8, colour, level));
        p.drawPath(arrow);

        // The rollover button: a flat silver oval set in the board.
        const QPointF button = toScreen(r.at);
        QRadialGradient metal(button - QPointF(2 * s, 2 * s), 9 * s);
        metal.setColorAt(0.0, r.flash > 0.5 ? QColor(0xff, 0xf6, 0xd0) : QColor(0xe6, 0xec, 0xf4));
        metal.setColorAt(1.0, QColor(0x6a, 0x74, 0x86));
        p.setBrush(metal);
        p.setPen(QPen(QColor(0, 0, 0, 120), std::max(0.8, s)));
        p.drawEllipse(button, 7.5 * s, 5.0 * s);
    }

    if (skill >= 0)
        paintTableText(p, tr("SKILL SHOT"), { PinballTable::kDomeCentreX, 88 }, 20, Theme::kGold,
                       0.65 + 0.35 * pulse);
}

// The plunger's charge, filling up the empty launch lane. A mark for each top
// lane shows how far to pull for it; the lane on offer has the gold mark.
void PinballView::paintPlungerMeter(QPainter& p) const
{
    if (!m_table.ballInLane())
        return;
    const double s = scale();
    const QRectF meter(toScreen({ 359, kMeterTop }), toScreen({ 379, kMeterBottom }));
    p.setBrush(QColor(0x16, 0x1b, 0x30));
    p.setPen(QPen(QColor(255, 255, 255, 70), std::max(1.0, s * 0.6)));
    p.drawRoundedRect(meter, 4 * s, 4 * s);

    const double fill = (meter.height() - 2) * m_table.plunger();
    if (fill > 0) {
        QLinearGradient charge(meter.bottomLeft(), meter.topLeft());
        charge.setColorAt(0.0, QColor(0x4f, 0xc3, 0xf7));
        charge.setColorAt(1.0, QColor(0xff, 0x9f, 0x43));
        p.setPen(Qt::NoPen);
        p.setBrush(charge);
        p.drawRoundedRect(QRectF(meter.left() + 1, meter.bottom() - 1 - fill, meter.width() - 2, fill),
                          3 * s, 3 * s);
    }

    for (int lane = 0; lane < PinballTable::kTopLanes; ++lane) {
        const double y = meter.bottom() - 1 - (meter.height() - 2) * PinballTable::skillCharge(lane);
        const bool onOffer = lane == m_table.skillLane();
        const QColor ink = onOffer ? Theme::kGold : QColor(0xc8, 0xd2, 0xe2);
        p.setPen(QPen(ink, std::max(1.5, (onOffer ? 2.6 : 1.4) * s), Qt::SolidLine, Qt::RoundCap));
        p.drawLine(QPointF(meter.left() - 3 * s, y), QPointF(meter.right() + 3 * s, y));
        if (onOffer) {
            // A pointer from the lane wall, so the gold mark cannot be missed.
            QPainterPath pointer;
            const QPointF at(meter.left() - 3 * s, y);
            pointer.moveTo(at);
            pointer.lineTo(at + QPointF(-6 * s, -5 * s));
            pointer.lineTo(at + QPointF(-6 * s, 5 * s));
            pointer.closeSubpath();
            p.setPen(Qt::NoPen);
            p.setBrush(Theme::kGold);
            p.drawPath(pointer);
        }
    }
}

// While the saver runs, a calm green glow sits over the drain with a bar that
// shrinks as the time runs down; in its last seconds it blinks.
void PinballView::paintBallSaver(QPainter& p) const
{
    const double left = m_table.ballSaveLeft();
    if (left <= 0.0 || m_table.gameOver() || m_table.tilted())
        return;
    const double s = scale();
    const double share = left / PinballTable::kBallSaveSeconds;
    const double blink = left < 3.0 ? 0.55 + 0.45 * std::sin(m_animSeconds * 12.0) : 1.0;

    const QPointF mouth = toScreen({ PinballTable::kDomeCentreX, 712 });
    QRadialGradient glow(mouth, 90 * s);
    QColor g = kSaverGlow;
    g.setAlphaF(float(0.5 * blink));
    glow.setColorAt(0.0, g);
    g.setAlphaF(float(0.18 * blink));
    glow.setColorAt(0.6, g);
    g.setAlpha(0);
    glow.setColorAt(1.0, g);
    p.setPen(Qt::NoPen);
    p.setBrush(glow);
    p.drawEllipse(mouth, 90 * s, 58 * s);

    const double half = 38.0 * share;
    QColor bar = kSaverGlow;
    bar.setAlphaF(float(0.9 * blink));
    p.setBrush(bar);
    p.drawRoundedRect(QRectF(toScreen({ PinballTable::kDomeCentreX - half, 705 }),
                             toScreen({ PinballTable::kDomeCentreX + half, 711 })),
                      3 * s, 3 * s);
    paintTableText(p, tr("BALL SAVE"), { PinballTable::kDomeCentreX, 694 }, 12, kSaverGlow, blink);
}

void PinballView::paintInsert(QPainter& p, QPointF at, double radius, const QColor& colour, double level) const
{
    const double s = scale();
    const QPointF c = toScreen(at);
    const double r = radius * s;
    if (level > 0.4) {
        QRadialGradient halo(c, r * 2.6);
        QColor glow = colour;
        glow.setAlphaF(float(std::min(0.6, (level - 0.4) * 1.1)));
        halo.setColorAt(0.0, glow);
        glow.setAlpha(0);
        halo.setColorAt(1.0, glow);
        p.setPen(Qt::NoPen);
        p.setBrush(halo);
        p.drawEllipse(c, r * 2.6, r * 2.6);
    }
    p.setPen(QPen(QColor(0, 0, 0, 120), std::max(0.8, s)));
    p.setBrush(lampFace(c, r, colour, level));
    p.drawEllipse(c, r, r);
}

// A lamp for each step of the multiplier, 2× to 5×, lit up to the current one.
void PinballView::paintMultiplier(QPainter& p) const
{
    const int now = m_table.multiplier();
    for (int m = 2; m <= PinballTable::kMaxMultiplier; ++m) {
        const QPointF at(PinballTable::kDomeCentreX + (m - 3.5) * 36.0, 196.0);
        const bool lit = m_table.gameOver() ? showStep(m_animSeconds, m - 2, PinballTable::kMaxMultiplier - 1)
                                            : m <= now;
        paintInsert(p, at, 13.0, Theme::kGold, lit ? 1.0 : 0.12);
        paintTableText(p, tr("%1×").arg(m), at, 12, lit ? QColor(0x2a, 0x1c, 0x00) : QColor(0x9a, 0x8a, 0x60),
                       1.0);
    }
}

// Standing targets are bright plates; a dropped one leaves a dark slot. While
// the bank resets, a light runs along it and each target rises as it passes.
void PinballView::paintDropBank(QPainter& p) const
{
    const double s = scale();
    for (const PinballTable::DropTarget& t : m_table.dropTargets()) {
        const QPointF a = toScreen(t.a);
        const QPointF b = toScreen(t.b);
        if (t.down) {
            p.setPen(QPen(QColor(0, 0, 0, 150), 5.0 * s, Qt::SolidLine, Qt::FlatCap));
            p.drawLine(a, b);
            continue;
        }
        p.setPen(QPen(QColor(0, 0, 0, 100), 10.0 * s, Qt::SolidLine, Qt::FlatCap));
        p.drawLine(a + QPointF(1.5 * s, 2 * s), b + QPointF(1.5 * s, 2 * s));
        const QColor face = t.flash > 0.0 ? QColor(0xff, 0xf1, 0xa8) : kTargetFace;
        p.setPen(QPen(face, 8.0 * s, Qt::SolidLine, Qt::FlatCap));
        p.drawLine(a, b);
        p.setPen(QPen(QColor(255, 255, 255, 110), 2.0 * s, Qt::SolidLine, Qt::FlatCap));
        p.drawLine(a - QPointF(2.5 * s, 0), b - QPointF(2.5 * s, 0));
    }

    // A lamp beside each target: lit while it stands.
    for (const PinballTable::DropTarget& t : m_table.dropTargets())
        paintInsert(p, (t.a + t.b) / 2.0 - QPointF(22, 0), 5.5, kTargetFace, t.down ? 0.12 : 0.75);

    const double sweep = m_table.bankSweep();
    if (sweep >= 0.0 && sweep < 1.0 && !m_table.dropTargets().empty()) {
        const QPointF top = m_table.dropTargets().front().a;
        const QPointF bottom = m_table.dropTargets().back().b;
        const QPointF at = toScreen(top + (bottom - top) * sweep);
        QRadialGradient light(at, 26 * s);
        light.setColorAt(0.0, QColor(255, 250, 220, 230));
        light.setColorAt(0.4, QColor(0xff, 0xc8, 0x6a, 120));
        light.setColorAt(1.0, QColor(0xff, 0xc8, 0x6a, 0));
        p.setPen(Qt::NoPen);
        p.setBrush(light);
        p.drawEllipse(at, 26 * s, 26 * s);
    }
}

// The spinner: a wire between two posts and a flag on it, seen edge-on as it
// turns, so it flickers between its bright face and its dark back.
void PinballView::paintSpinner(QPainter& p) const
{
    const double s = scale();
    const PinballTable::Spinner& sp = m_table.spinner();
    const QPointF a = toScreen(sp.a);
    const QPointF b = toScreen(sp.b);
    p.setPen(QPen(QColor(0xc8, 0xd2, 0xe2), std::max(1.0, 1.4 * s)));
    p.drawLine(a, b);
    p.setPen(Qt::NoPen);
    p.setBrush(QColor(0x9d, 0xaa, 0xbd));
    p.drawEllipse(a, 3.5 * s, 3.5 * s);
    p.drawEllipse(b, 3.5 * s, 3.5 * s);

    const double face = std::cos(sp.angle);
    const double half = std::max(1.0, std::abs(face) * 9.0) * s;
    const QRectF flag(QPointF(a.x() + 6 * s, a.y() - half), QPointF(b.x() - 6 * s, a.y() + half));
    QLinearGradient shade(flag.topLeft(), flag.bottomLeft());
    const QColor front = face >= 0 ? QColor(0xe8, 0xee, 0xf6) : QColor(0x7a, 0x86, 0x9c);
    shade.setColorAt(0.0, front);
    shade.setColorAt(1.0, front.darker(130));
    p.setBrush(shade);
    p.setPen(QPen(QColor(0, 0, 0, 120), std::max(0.8, s)));
    p.drawRoundedRect(flag, 2 * s, 2 * s);
}

// An arrow lamp pointing up the left outlane: lit, the kickback is ready.
void PinballView::paintKickback(QPainter& p) const
{
    const double s = scale();
    const bool lit = m_table.kickbackLit() && !m_table.tilted();
    const double pulse = 0.5 + 0.5 * std::sin(m_animSeconds * 5.0);
    const double level = lit ? 0.7 + 0.3 * pulse : 0.12;
    const QPointF tip = toScreen({ 32, 598 });
    const double w = 9.0 * s;
    const double h = 16.0 * s;
    if (level > 0.4) {
        QRadialGradient halo(tip + QPointF(0, h * 0.5), h * 2.0);
        QColor glow = kKickbackGlow;
        glow.setAlphaF(float(std::min(0.6, (level - 0.4) * 1.1)));
        halo.setColorAt(0.0, glow);
        glow.setAlpha(0);
        halo.setColorAt(1.0, glow);
        p.setPen(Qt::NoPen);
        p.setBrush(halo);
        p.drawEllipse(tip + QPointF(0, h * 0.5), h * 2.0, h * 2.0);
    }
    QPainterPath arrow;
    arrow.moveTo(tip);
    arrow.lineTo(tip + QPointF(-w, h));
    arrow.lineTo(tip + QPointF(w, h));
    arrow.closeSubpath();
    p.setPen(QPen(QColor(0, 0, 0, 120), std::max(0.8, s)));
    p.setBrush(QColor::fromHsvF(kKickbackGlow.hueF(), float(kKickbackGlow.saturationF() * (1.0 - level * 0.3)),
                                float(std::min(1.0, 0.26 + level * 0.8))));
    p.drawPath(arrow);
}

void PinballView::burst(QPointF at, const QColor& colour, int count)
{
    std::uniform_real_distribution<double> turn(0.0, 2.0 * std::numbers::pi);
    std::uniform_real_distribution<double> speed(90.0, 260.0);
    std::uniform_real_distribution<double> life(0.35, 0.7);
    for (int i = 0, thrown = effects::particles(count); i < thrown; ++i) {
        const double a = turn(m_fxRandom);
        const double v = speed(m_fxRandom);
        m_sparks.push_back({ at, QPointF(std::cos(a) * v, std::sin(a) * v), colour, 0.0, life(m_fxRandom) });
    }
}

void PinballView::advanceEffects(double seconds)
{
    for (Spark& s : m_sparks) {
        s.age += seconds;
        s.at += s.velocity * seconds;
        s.velocity *= std::max(0.0, 1.0 - seconds * 3.0);
    }
    std::erase_if(m_sparks, [](const Spark& s) { return s.age >= s.life; });
    for (HitPoints& h : m_hitPoints)
        h.age += seconds;
    std::erase_if(m_hitPoints, [](const HitPoints& h) { return h.age >= kHitPointsSeconds; });

    // A trail follows each ball in play, as long as the setting allows. When
    // a ball comes or goes the trails start afresh, as the balls' order moves.
    const std::vector<PinballTable::Ball>& balls = m_table.balls();
    if (m_trails.size() != balls.size()) {
        m_trails.assign(balls.size(), {});
        m_ballTurns.assign(balls.size(), 0.0);
    }
    const int length = int(std::lround(kTrailFrames * effects::motion(1.0)));
    for (size_t i = 0; i < balls.size(); ++i) {
        std::deque<QPointF>& trail = m_trails[i];
        if (balls[i].inLane || m_table.gameOver() || length == 0)
            trail.clear();
        else
            trail.push_front(balls[i].at);
        while (int(trail.size()) > length)
            trail.pop_back();

        // A rolling ball turns by its distance over its radius; the glint
        // shows it, turning the way the ball is heading across the table.
        const QPointF v = balls[i].velocity;
        const double roll = std::hypot(v.x(), v.y()) / m_table.ballRadius();
        m_ballTurns[i] = std::fmod(m_ballTurns[i] + (v.x() >= 0.0 ? roll : -roll) * seconds * 0.25,
                                   2.0 * std::numbers::pi);
    }
}

int PinballView::trailLength() const
{
    size_t longest = 0;
    for (const std::deque<QPointF>& trail : m_trails)
        longest = std::max(longest, trail.size());
    return int(longest);
}

void PinballView::paintBalls(QPainter& p) const
{
    const std::vector<PinballTable::Ball>& balls = m_table.balls();
    for (size_t i = 0; i < balls.size(); ++i)
        paintBall(p, balls[i].at, i < m_trails.size() ? m_trails[i] : std::deque<QPointF>(),
                  i < m_ballTurns.size() ? m_ballTurns[i] : 0.0);
}

void PinballView::paintBall(QPainter& p, QPointF at, const std::deque<QPointF>& trail, double turn) const
{
    const double s = scale();
    const double br = m_table.ballRadius() * s;

    // The trail: fading, shrinking ghosts of where the ball has just been.
    for (size_t i = 1; i < trail.size(); ++i) {
        const double fade = 1.0 - double(i) / double(trail.size() + 1);
        p.setPen(Qt::NoPen);
        p.setBrush(QColor(0xb8, 0xd8, 0xff, int(90 * fade)));
        p.drawEllipse(toScreen(trail[i]), br * (0.45 + 0.5 * fade), br * (0.45 + 0.5 * fade));
    }

    const QPointF ball = toScreen(at);
    Theme::paintContactShadow(p, ball, br);
    QRadialGradient shine(ball - QPointF(br * 0.38, br * 0.42), br * 1.9);
    shine.setColorAt(0.0, QColor(0xff, 0xff, 0xff));
    shine.setColorAt(0.45, QColor(0xc6, 0xce, 0xd8));
    shine.setColorAt(1.0, QColor(0x58, 0x62, 0x70));
    p.setPen(Qt::NoPen);
    p.setBrush(shine);
    p.drawEllipse(ball, br, br);

    // The spin: a soft glint and a faint seam that go round as the ball rolls.
    if (effects::motion(1.0) > 0.0) {
        const QPointF round(std::cos(turn), std::sin(turn));
        p.setBrush(QColor(255, 255, 255, 120));
        p.drawEllipse(ball + round * (br * 0.5), br * 0.16, br * 0.16);
        p.setBrush(QColor(0x40, 0x48, 0x58, 70));
        p.drawEllipse(ball - round * (br * 0.5), br * 0.2, br * 0.2);
    }
    p.setBrush(QColor(255, 255, 255, 190));
    p.drawEllipse(ball - QPointF(br * 0.34, br * 0.40), br * 0.26, br * 0.20);
}

void PinballView::paintHits(QPainter& p) const
{
    const double s = scale();
    for (const Spark& sp : m_sparks) {
        const double fade = 1.0 - sp.age / sp.life;
        QColor c = sp.colour;
        c.setAlphaF(float(fade));
        const QPointF at = toScreen(sp.at);
        const QPointF tail = toScreen(sp.at - sp.velocity * 0.03);
        p.setPen(QPen(c, std::max(1.5, 2.4 * s), Qt::SolidLine, Qt::RoundCap));
        p.drawLine(tail, at);
    }
    for (const HitPoints& h : m_hitPoints) {
        const double fadeOut = std::clamp((kHitPointsSeconds - h.age) / 0.9, 0.0, 1.0);
        const double rise = effects::motion(22.0) * h.age / kHitPointsSeconds;
        paintTableText(p, h.text, h.at - QPointF(0, 16 + rise), 18, h.colour, fadeOut);
    }
}

// A hit beside points still rising adds to them and starts them again, so
// the same bumper struck twice shows one sum. Two words stacked there drew
// the newer one's dark outline over the older one's letters.
void PinballView::showHitPoints(int points, QPointF at, const QColor& colour)
{
    constexpr double kOverlapWide = 48.0; // table units: about a word's width
    constexpr double kOverlapHigh = 26.0; // its height and its rise
    for (HitPoints& h : m_hitPoints) {
        if (std::abs(h.at.x() - at.x()) < kOverlapWide && std::abs(h.at.y() - at.y()) < kOverlapHigh) {
            h.points += points;
            h.text = tr("+%1").arg(h.points);
            h.at = at;
            h.colour = colour;
            h.age = 0.0;
            return;
        }
    }
    m_hitPoints.push_back({ tr("+%1").arg(points), points, at, colour });
}

QStringList PinballView::hitPointsTextShown() const
{
    QStringList shown;
    for (const HitPoints& h : m_hitPoints)
        shown << h.text;
    return shown;
}

void PinballView::paintCallouts(QPainter& p) const
{
    for (const Callout& c : m_callouts) {
        const double fadeIn = std::min(1.0, c.age / 0.2);
        const double fadeOut = std::clamp((c.life - c.age) / 1.0, 0.0, 1.0);
        const double rise = effects::motion(14.0) * c.age / c.life;
        paintTableText(p, c.text, c.at - QPointF(0, rise), kCalloutHeight, c.colour, std::min(fadeIn, fadeOut));
    }
}

void PinballView::callout(const QString& text, const QColor& colour, double life)
{
    if (m_callouts.size() >= size_t(kMaxCallouts))
        m_callouts.erase(m_callouts.begin());
    const double line = kCalloutBandY + kCalloutSpacing * double(m_callouts.size());
    m_callouts.push_back({ text, { PinballTable::kDomeCentreX, line }, colour, 0.0, life });
}

double PinballView::shakeShown() const
{
    return effects::shake(kNudgeShake * m_shake * m_shake * scale());
}

QStringList PinballView::calloutsShown() const
{
    QStringList shown;
    for (const Callout& c : m_callouts)
        shown << c.text;
    return shown;
}

QString PinballView::missionName(int mission) const
{
    switch (PinballTable::Mission(mission)) {
    case PinballTable::Mission::Lanes:
        return tr("LIGHT ALL 3 LANES");
    case PinballTable::Mission::Bank:
        return tr("KNOCK DOWN THE 3 TARGETS");
    case PinballTable::Mission::Spinner:
        return tr("SPIN THE SPINNER %1 TIMES").arg(PinballTable::kSpinnerMissionHalves);
    case PinballTable::Mission::Bumpers:
        return tr("HIT ALL 3 BUMPERS");
    }
    return QString();
}

// The mission panel: a lamp for each mission, gold once done and the one on
// offer pulsing; the mission in words and how far it has got; and the bonus
// so far. In the finale, its clock instead.
void PinballView::paintMission(QPainter& p) const
{
    if (m_table.gameOver())
        return;
    const double pulse = 0.5 + 0.5 * std::sin(m_animSeconds * 5.0);
    const bool finale = m_table.finaleRunning();
    for (int m = 0; m < PinballTable::kMissions; ++m) {
        const QPointF at(PinballTable::kDomeCentreX + (m - 1.5) * 30.0, kMissionLampsY);
        double level = 0.12;
        QColor colour = kLaneLit;
        if (finale) {
            level = showStep(m_animSeconds, m, PinballTable::kMissions) ? 1.0 : 0.45;
            colour = Theme::kGold;
        } else if (m < m_table.mission()) {
            level = 0.9;
            colour = Theme::kGold;
        } else if (m == m_table.mission()) {
            level = 0.45 + 0.5 * pulse;
        }
        paintInsert(p, at, 8.0, colour, level);
    }

    const QColor words(0xe6, 0xed, 0xf6);
    if (finale) {
        paintTableText(p, tr("FINALE: EVERY HIT +%1").arg(QLocale().toString(PinballTable::kFinaleHitPoints)),
                       { PinballTable::kDomeCentreX, kMissionNameY }, 15, Theme::kGold, 0.75 + 0.25 * pulse);
        paintTableText(p, tr("%1 SECONDS").arg(int(std::ceil(m_table.finaleLeft()))),
                       { PinballTable::kDomeCentreX, kMissionProgressY }, 14, Theme::kGold, 0.9);
    } else {
        paintTableText(p, missionName(m_table.mission()), { PinballTable::kDomeCentreX, kMissionNameY }, 15,
                       words, 0.9);
        paintTableText(p, tr("%1 OF %2").arg(m_table.missionProgress()).arg(m_table.missionGoal()),
                       { PinballTable::kDomeCentreX, kMissionProgressY }, 14, kLaneLit, 0.9);
    }
    if (m_table.bonus() > 0 && !m_table.ballInLane()) {
        const QString bonus = m_table.multiplier() > 1
                                  ? tr("BONUS %1 × %2").arg(QLocale().toString(m_table.bonus())).arg(m_table.multiplier())
                                  : tr("BONUS %1").arg(QLocale().toString(m_table.bonus()));
        paintTableText(p, bonus, { PinballTable::kDomeCentreX, kBonusLineY }, 12, Theme::kGold, 0.8);
    }
}

// The saucer: a hole with a steel rim. Above it, what a ball dropped in it
// does now -- LOCK, how many are locked, or JACKPOT in multiball. A locked
// ball sits in it, sunk a little.
void PinballView::paintSaucer(QPainter& p) const
{
    const double s = scale();
    const QPointF c = toScreen(PinballTable::kSaucer);
    const double r = 15.0 * s;
    const double pulse = 0.5 + 0.5 * std::sin(m_animSeconds * 5.0);
    const bool jackpot = m_table.multiball();
    const QColor lamp = jackpot ? Theme::kGold : kLaneLit;

    // The glow, hole and rim are drawn once into a cached picture; the glow
    // pulses by the opacity it is laid down at. Painted afresh, the two
    // gradients cost about a millisecond a frame at 4K.
    const double ratio = devicePixelRatioF();
    const double reach = r * 2.4;
    const QString key = QStringLiteral("pinball-saucer|%1|%2|%3") // untranslated: a cache key
                            .arg(int(r * 100))
                            .arg(lamp.rgba())
                            .arg(ratio);
    QPixmap saucer;
    if (!QPixmapCache::find(key, &saucer)) {
        saucer = QPixmap(QSizeF(reach * 2 * ratio, reach * 2 * ratio).toSize());
        saucer.setDevicePixelRatio(ratio);
        saucer.fill(Qt::transparent);
        QPainter g(&saucer);
        g.setRenderHint(QPainter::Antialiasing, true);
        const QPointF mid(reach, reach);
        QRadialGradient glow(mid, reach);
        QColor halo = lamp;
        halo.setAlphaF(0.4f);
        glow.setColorAt(0.0, halo);
        halo.setAlpha(0);
        glow.setColorAt(1.0, halo);
        g.setPen(Qt::NoPen);
        g.setBrush(glow);
        g.drawEllipse(mid, reach, reach);
        g.end();
        QPixmapCache::insert(key, saucer);
    }
    p.save();
    p.setOpacity(p.opacity() * (0.45 + 0.55 * pulse));
    p.drawPixmap(c - QPointF(reach, reach), saucer);
    p.restore();

    QRadialGradient hole(c + QPointF(0, r * 0.25), r);
    hole.setColorAt(0.0, QColor(0x02, 0x03, 0x08));
    hole.setColorAt(0.8, QColor(0x0c, 0x10, 0x1e));
    hole.setColorAt(1.0, QColor(0x2a, 0x32, 0x4c));
    p.setBrush(hole);
    p.setPen(QPen(QColor(0xc8, 0xd2, 0xe2), std::max(1.2, 2.4 * s)));
    p.drawEllipse(c, r, r);

    if (m_table.locked() > 0 || m_table.inSaucer() > 0) {
        const double br = m_table.ballRadius() * s * 0.9;
        QRadialGradient shine(c - QPointF(br * 0.38, br * 0.42), br * 1.9);
        shine.setColorAt(0.0, QColor(0xe8, 0xec, 0xf2));
        shine.setColorAt(0.45, QColor(0xa6, 0xae, 0xb8));
        shine.setColorAt(1.0, QColor(0x40, 0x48, 0x54));
        p.setPen(Qt::NoPen);
        p.setBrush(shine);
        p.drawEllipse(c + QPointF(0, 1.5 * s), br, br);
    }

    QString label = tr("LOCK");
    if (jackpot)
        label = tr("JACKPOT");
    else if (m_table.locked() > 0)
        label = tr("%1 LOCKED").arg(m_table.locked());
    paintTableText(p, label, PinballTable::kSaucer - QPointF(0, 28), 12, lamp, 0.7 + 0.3 * pulse);
}

void PinballView::paintGuide(QPainter& p) const
{
    const int best = std::max(Scores::instance().best(Scores::pinballBestScore()), m_table.score());
    const QColor words(0xe6, 0xed, 0xf6);
    if (m_table.gameOver()) {
        paintTableText(p, tr("GAME OVER"), { PinballTable::kDomeCentreX, 480 }, 34, Theme::kGold, 1.0);
        paintTableText(p, tr("BEST %1").arg(QLocale().toString(best)), { PinballTable::kDomeCentreX, 522 }, 18,
                       words, 1.0);
        paintTableText(p, tr("NEW GAME TO PLAY AGAIN"), { PinballTable::kDomeCentreX, 552 }, 13, kLaneLit, 0.9);
        return;
    }
    // A tilt stays on the table until the ball is gone.
    if (m_table.tilted()) {
        paintTableText(p, tr("TILT"), { PinballTable::kDomeCentreX, 420 }, 44, kTiltRed, 1.0);
        paintTableText(p, tr("NO FLIPPERS UNTIL THE NEXT BALL"), { PinballTable::kDomeCentreX, 456 }, 13, kTiltRed,
                       1.0);
    }
    if (m_table.ballInLane()) {
        paintTableText(p, tr("HOLD SPACE, LET GO TO LAUNCH"), { PinballTable::kDomeCentreX, 592 }, 12, kLaneLit,
                       0.9);
        if (best > 0)
            paintTableText(p, tr("BEST %1").arg(QLocale().toString(best)), { PinballTable::kDomeCentreX, 612 }, 12,
                           words, 0.8);
    }
}

void PinballView::paintTableText(QPainter& p, const QString& text, QPointF centre, double height,
                                 const QColor& colour, double opacity) const
{
    const double s = scale();
    const double grown = Legibility::instance().enabled() ? 1.2 : 1.0;
    QFont f = font();
    f.setBold(true);
    int pixels = std::max(10, int(height * grown * s));
    f.setPixelSize(pixels);
    // Never wider than the play field: a long translation shrinks to fit.
    const double room = 340.0 * s;
    const double wide = QFontMetricsF(f).horizontalAdvance(text);
    if (wide > room) {
        pixels = std::max(8, int(pixels * room / wide));
        f.setPixelSize(pixels);
    }
    const QPointF c = toScreen(centre);

    // The outline is the text drawn dark around itself: glyphs come from the
    // font cache, where a stroked outline path cost a few milliseconds a
    // frame at 4K. The nine passes are drawn once into a picture kept in
    // Qt's pixmap cache, since the same words stay on the table frame after
    // frame (the mission panel, a callout).
    const double ratio = devicePixelRatioF();
    const QString key = QStringLiteral("pinball-text|%1|%2|%3|%4|%5") // untranslated: a cache key
                            .arg(text)
                            .arg(pixels)
                            .arg(colour.rgba())
                            .arg(ratio)
                            .arg(f.family());
    QPixmap words;
    if (!QPixmapCache::find(key, &words)) {
        const double o = std::max(1.5, pixels * 0.07);
        const QFontMetricsF metrics(f);
        const QSizeF size(metrics.horizontalAdvance(text) + 2 * o + 4, metrics.height() + 2 * o + 4);
        words = QPixmap((size * ratio).toSize());
        words.setDevicePixelRatio(ratio);
        words.fill(Qt::transparent);
        QPainter g(&words);
        g.setRenderHint(QPainter::Antialiasing, true);
        g.setRenderHint(QPainter::TextAntialiasing, true);
        g.setFont(f);
        const QRectF box(QPointF(0, 0), size);
        g.setPen(QColor(0x08, 0x0a, 0x12, 230));
        for (const QPointF d : { QPointF(-o, 0), QPointF(o, 0), QPointF(0, -o), QPointF(0, o),
                                 QPointF(-o, -o), QPointF(o, o), QPointF(-o, o), QPointF(o, -o) })
            g.drawText(box.translated(d), Qt::AlignCenter, text);
        g.setPen(colour);
        g.drawText(box, Qt::AlignCenter, text);
        g.end();
        QPixmapCache::insert(key, words);
    }
    const QSizeF shown = words.deviceIndependentSize();
    p.save();
    p.setOpacity(p.opacity() * std::clamp(opacity, 0.0, 1.0));
    p.drawPixmap(QPointF(c.x() - shown.width() / 2.0, c.y() - shown.height() / 2.0), words);
    p.restore();
}

void PinballView::paintEvent(QPaintEvent*)
{
    QPainter p(this);
    p.setRenderHint(QPainter::Antialiasing, true);
    p.fillRect(rect(), QColor(0x0a, 0x0c, 0x14));

    // A nudge shakes the whole cabinet, as far as the Effects setting allows.
    if (const double shake = shakeShown(); shake > 0.0)
        p.translate(std::sin(m_animSeconds * 71.0) * shake, std::cos(m_animSeconds * 53.0) * shake);

    const double s = scale();
    const QRectF table(toScreen({ 0, 0 }),
                       QSizeF(PinballTable::kWidth * s, PinballTable::kHeight * s));

    // Wooden cabinet rails around the playfield.
    Theme::paintWoodFrame(p, table, std::max(4.0, 9.0 * s), 12 * s);

    QLinearGradient bg(table.topLeft(), table.bottomLeft());
    bg.setColorAt(0.0, QColor(0x32, 0x3e, 0x6c));
    bg.setColorAt(0.55, QColor(0x22, 0x2a, 0x4c));
    bg.setColorAt(1.0, kPlayfield);
    QPainterPath tablePath;
    tablePath.addRoundedRect(table, 8 * s, 8 * s);
    p.fillPath(tablePath, bg);

    p.save();
    p.setClipPath(tablePath);

    paintPlayfieldArt(p);
    paintBallSaver(p);
    paintLamps(p);
    paintTopLanes(p);
    paintMultiplier(p);
    paintKickback(p);

    for (const PinballTable::Wall& w : m_table.walls()) {
        // The one-way gate is never drawn: as a visible line it reads as a wall
        // sealing off the launch lane.
        if (w.oneWayUp)
            continue;

        const QPointF a = toScreen(w.a);
        const QPointF b = toScreen(w.b);
        const double thickness = std::max(1.5, w.radius * 2 * s * 0.9);

        // A dark underside, the rail, then a highlight along the top edge —
        // three strokes give the metal relief a single one cannot.
        p.setPen(QPen(QColor(0, 0, 0, 95), thickness * 1.3, Qt::SolidLine, Qt::RoundCap));
        p.drawLine(a + QPointF(0, thickness * 0.35), b + QPointF(0, thickness * 0.35));

        const QColor ink = w.kick > 0 ? QColor(0xff, 0x9f, 0x43) : kWallInk;
        p.setPen(QPen(w.flash > 0 ? QColor(0xff, 0xf1, 0xa8) : ink, thickness,
                      Qt::SolidLine, Qt::RoundCap));
        p.drawLine(a, b);

        p.setPen(QPen(QColor(255, 255, 255, 70), std::max(0.8, thickness * 0.28),
                      Qt::SolidLine, Qt::RoundCap));
        p.drawLine(a - QPointF(0, thickness * 0.22), b - QPointF(0, thickness * 0.22));
    }

    for (const PinballTable::Bumper& b : m_table.bumpers()) {
        const QPointF c = toScreen(b.centre);
        const double r = b.radius * s;
        const bool lit = b.flash > 0;

        // Skirt, cap, specular dot — a mushroom bumper in three passes.
        p.setPen(Qt::NoPen);
        p.setBrush(QColor(0, 0, 0, 85));
        p.drawEllipse(c + QPointF(0, r * 0.16), r * 1.18, r * 1.18);

        p.setBrush(lit ? QColor(0xff, 0xe9, 0x9a) : QColor(0x2b, 0x33, 0x52));
        p.drawEllipse(c, r * 1.15, r * 1.15);
        p.setBrush(Qt::NoBrush);
        p.setPen(QPen(lit ? QColor(0xff, 0xf6, 0xd0) : QColor(0x6c, 0x7c, 0xa8),
                      std::max(1.0, 2.0 * s)));
        p.drawEllipse(c, r * 1.15, r * 1.15);

        QRadialGradient g(c - QPointF(r * 0.32, r * 0.36), r * 1.6);
        const QColor base = lit ? QColor(0xff, 0xf1, 0xa8) : QColor(0xe8, 0x51, 0x4f);
        g.setColorAt(0.0, base.lighter(155));
        g.setColorAt(1.0, base.darker(145));
        p.setBrush(g);
        p.setPen(QPen(QColor(0, 0, 0, 70), std::max(1.0, s)));
        p.drawEllipse(c, r, r);

        p.setPen(Qt::NoPen);
        p.setBrush(QColor(255, 255, 255, lit ? 160 : 75));
        p.drawEllipse(c - QPointF(r * 0.26, r * 0.30), r * 0.30, r * 0.24);
    }

    paintMission(p);
    paintGuide(p);
    paintSaucer(p);
    paintDropBank(p);
    paintSpinner(p);
    paintFlipper(p, m_table.leftFlipper());
    paintFlipper(p, m_table.rightFlipper());

    paintPlungerMeter(p);

    // Under the balls, so words never hide one.
    paintCallouts(p);
    paintBalls(p);
    paintHits(p);

    p.restore();

    // Backglass strip across the top of the cabinet.
    // Pinball is the one game that already spoke on its own surface, so its
    // pass is to grow what it says rather than to add a caption: the backglass
    // and both labels on it come up together, which is the only way the strip
    // does not simply clip a bigger number.
    const bool large = Legibility::instance().enabled();
    // Above the playfield, in the strip scale() reserved for it.
    const double g = glassHeight();
    const QRectF glass(table.left(), std::max(0.0, table.top() - g), table.width(), g);
    p.setPen(Qt::NoPen);
    QLinearGradient strip(glass.topLeft(), glass.bottomLeft());
    strip.setColorAt(0.0, QColor(0x0e, 0x12, 0x22, 235));
    strip.setColorAt(1.0, QColor(0x0e, 0x12, 0x22, 110));
    p.setBrush(strip);
    p.drawRect(glass);

    QFont f = font();
    f.setBold(true);
    f.setPointSizeF(std::max(large ? 13.0 : 9.0, (large ? 19.0 : 13.0) * s));
    p.setFont(f);
    p.setPen(Theme::kGold);
    p.drawText(glass.adjusted(12, 0, -12, 0), Qt::AlignLeft | Qt::AlignVCenter,
               tr("SCORE %1").arg(m_table.score()));
    p.setPen(QColor(0xe6, 0xed, 0xf6));
    p.drawText(glass.adjusted(12, 0, -12, 0), Qt::AlignRight | Qt::AlignVCenter,
               tr("BALLS %1").arg(std::max(0, m_table.ballsLeft())));
    m_pacer->painted();
}

void PinballView::keyPressEvent(QKeyEvent* event)
{
    if (event->isAutoRepeat())
        return;

    switch (event->key()) {
    case Qt::Key_Left:
        hold(true, kHoldArrow, true);
        Sound::instance().play(Sound::kFlipper);
        break;
    case Qt::Key_Z:
        hold(true, kHoldLetter, true);
        Sound::instance().play(Sound::kFlipper);
        break;
    case Qt::Key_Shift:
        hold(!isRightShift(event), kHoldShift, true);
        Sound::instance().play(Sound::kFlipper);
        break;
    case Qt::Key_Right:
        hold(false, kHoldArrow, true);
        Sound::instance().play(Sound::kFlipper);
        break;
    case Qt::Key_M:
        hold(false, kHoldLetter, true);
        Sound::instance().play(Sound::kFlipper);
        break;
    case Qt::Key_Space:
        m_plungerHeld = true;
        break;
    case Qt::Key_Up:
        m_table.nudge();
        break;
    default:
        GameView::keyPressEvent(event);
    }
}

void PinballView::keyReleaseEvent(QKeyEvent* event)
{
    if (event->isAutoRepeat())
        return;

    switch (event->key()) {
    case Qt::Key_Left:
        hold(true, kHoldArrow, false);
        break;
    case Qt::Key_Z:
        hold(true, kHoldLetter, false);
        break;
    case Qt::Key_Shift:
        hold(!isRightShift(event), kHoldShift, false);
        break;
    case Qt::Key_Right:
        hold(false, kHoldArrow, false);
        break;
    case Qt::Key_M:
        hold(false, kHoldLetter, false);
        break;
    case Qt::Key_Space:
        m_plungerHeld = false;
        launchBall();
        break;
    default:
        GameView::keyReleaseEvent(event);
    }
}

void PinballView::mousePressEvent(QMouseEvent* event)
{
    setFocus();
    // Clicking a half of the table works the matching flipper, so the game is
    // playable without touching the keyboard.
    if (event->button() != Qt::LeftButton)
        return;

    if (m_table.ballInLane()) {
        launchBall();
    } else {
        hold(event->position().x() < width() / 2.0, kHoldMouse, true);
        Sound::instance().play(Sound::kFlipper);
    }
}

void PinballView::mouseReleaseEvent(QMouseEvent* event)
{
    if (event->button() != Qt::LeftButton)
        return;
    hold(true, kHoldMouse, false);
    hold(false, kHoldMouse, false);
}

// How to play (GHUB-0016). Written for this collection, from what this file and
// pinballtable.cpp actually do: the scores are the bumper and slingshot values
// in PinballTable::buildTable(), the three balls are newGame(), the re-parked
// short launch is stepPhysics(), and the controls are keyPressEvent(),
// keyReleaseEvent(), mousePressEvent() and buildActions().
QString PinballView::rulesText() const
{
    return tr(
        "<h3>The aim</h3>"
        "<p>Keep the ball on the table with the two flippers at the bottom, "
        "and score as many points as you can. You have three balls.</p>"

        "<h3>How it plays</h3>"
        "<ul>"
        "<li>Each ball starts in the launch lane, the narrow channel on the right.</li>"
        "<li>The plunger fires it up the lane and round the curved top onto the table. "
        "The longer you pull the plunger back, the harder it fires.</li>"
        "<li>Even the weakest launch reaches the table. "
        "If a ball ever rolls back down the lane, it is put back to launch again. "
        "It is not lost.</li>"
        "<li>While the ball waits, one of the three lanes at the top is lit gold "
        "for a skill shot, and the gold lane moves along every second or so. "
        "The plunger meter in the launch lane has a mark for each lane, and the lit "
        "lane's mark is gold. Pull the plunger to that mark and let go: the ball drops "
        "into that lane and scores 5,000 points.</li>"
        "<li>Each top lane scores 100 points when the ball rolls over it, and its arrow "
        "lights blue. Light all three to raise the bonus multiplier: the round lamps under the "
        "lanes, 2× to 5×. The end-of-ball bonus is multiplied by it, and the "
        "next ball starts again at 1×.</li>"
        "<li>Missions: one at a time, written on the table below the bumpers with how far "
        "it has got, and a lamp for each above the words. In order: light all three lanes, "
        "knock down the three drop targets, spin the spinner 30 times, and hit all three "
        "bumpers. Each scores 5,000 points. They carry on from ball to ball.</li>"
        "<li>With all four done, the finale begins: for 30 seconds of play every lane, bumper, "
        "slingshot and drop target scores 1,000 more. When it ends, or the ball is lost, the "
        "missions start again, and each round they are worth more.</li>"
        "<li>Bonus: each lane adds 100 to the bonus, each drop target 100, each bumper hit 50 "
        "and each mission 2,000. When the ball is lost, the bonus times the multiplier is "
        "added to your score, and shown in large figures on the table.</li>"
        "<li>Pressing a flipper moves the lit arrows one lane along, left or right, "
        "so you can move the gap to where the ball is going.</li>"
        "<li>The three orange drop targets on the right fall when hit, for 250 points each. "
        "Knock all three down for 2,500 points and to light the kickback. "
        "A moment later a light runs along them and they stand up again.</li>"
        "<li>The spinner is the flag across the left side, near the top. "
        "The ball passes through it and sets it spinning, for 20 points every half turn.</li>"
        "<li>The narrow lane down the far left edge is the outlane. A ball that goes down it "
        "is lost, unless the red arrow at its foot is lit: then the kickback fires the ball "
        "back up into play, and the arrow goes out. It is lit when a game starts.</li>"
        "<li>Ball save: when a new ball reaches the table, a green glow with a shrinking "
        "bar shows over the drain for ten seconds. A ball lost while it shows comes "
        "back to the launch lane. It saves one ball each time.</li>"
        "<li>The lock is the round hole on the upper right, with LOCK above it. A slow ball "
        "that drops in is locked, for 2,500 points, and a new ball waits in the launch lane. "
        "Lock a second ball and multiball begins: both locked balls come out and a third is "
        "launched, so three balls are in play. While it lasts, the hole scores a 10,000 "
        "jackpot and throws the ball back out. The ball is over only when the last ball on "
        "the table is lost.</li>"
        "<li>Nudge: the Up arrow shoves the table, lifting the ball and pushing it towards "
        "the middle, which can save a ball heading for the drain. A second nudge within half "
        "a second pushes nothing. Nudge too often and WARNING shows on the table; once more "
        "and the table tilts: the flippers stop working and the bonus is lost until that ball "
        "is gone. The game carries on with the next ball. One nudge every three seconds or so "
        "is always safe.</li>"
        "<li>The three round bumpers in the middle score 100 points each time "
        "the ball hits them, and throw it away again.</li>"
        "<li>The two slanted kickers just above the flippers, called slingshots, "
        "score 50 points each time they kick the ball.</li>"
        "<li>Hold a flipper up to catch a ball rolling down towards it. "
        "The ball settles at the flipper's base, and you can flip it from there.</li>"
        "<li>A ball that falls past the flippers into the gap at the bottom is lost. "
        "The next ball then waits in the lane.</li>"
        "<li>The game ends when the last ball is lost. Your best score is kept.</li>"
        "<li>If you leave Pinball for another game, the table stops. "
        "It carries on when you come back.</li>"
        "</ul>"

        "<h3>Controls</h3>"
        "<ul>"
        "<li>Space: hold to pull the plunger back, and let go to launch.</li>"
        "<li>Left flipper: Left arrow, Z, or left Shift.</li>"
        "<li>Right flipper: Right arrow, M, or right Shift.</li>"
        "<li>A flipper stays up for as long as you hold its key.</li>"
        "<li>Mouse: while the ball waits in the lane, a left click launches it gently. "
        "During play, hold the left button on the left half of the window "
        "for the left flipper, or on the right half for the right flipper.</li>"
        "<li>Launch button: launches the waiting ball gently.</li>"
        "<li>New Game button, or Ctrl+N: start again with three balls.</li>"
        "<li>Up arrow: nudge the table, to shove the ball up and towards the middle.</li>"
        "<li>There is no pause in this game.</li>"
        "</ul>");
}
