#include "twistyview.h"

#include "effects.h"
#include "legibility.h"
#include "scores.h"
#include "sound.h"
#include "theme.h"

#include <QAbstractButton>
#include <QActionGroup>
#include <QDataStream>
#include <QFontMetricsF>
#include <QKeyEvent>
#include <QMessageBox>
#include <QMouseEvent>
#include <QPainter>
#include <QPainterPath>
#include <QPushButton>
#include <QRadialGradient>
#include <QSettings>
#include <QTimer>

#include <algorithm>
#include <cmath>
#include <numbers>

namespace {

// Longer than anyone spends on one puzzle, and small enough that a thousandth
// of it fits an int, which is what the clock is narrowed to for Scores.
constexpr qint64 kMaxPlayedMs = qint64(100) * 60 * 60 * 1000;
// How far the mouse moves before a press becomes a drag.
constexpr double kDragStart = 8.0;
// Degrees the view turns per pixel dragged, and per Ctrl and arrow key.
constexpr double kOrbitPerPixel = 0.45;
constexpr double kOrbitStep = 15.0;
// A turn the player makes takes this long, so it can be followed by eye. A
// queue of turns goes quicker so the puzzle never falls far behind the hand.
constexpr double kTurnMs = 280.0;
constexpr double kQueuedTurnMs = 150.0;
// A new scramble is shown turning, in this long whatever its length.
constexpr double kRevealMs = 1800.0;
constexpr double kCelebrateMs = 2200.0;
constexpr double kGravity = 900.0; // confetti, pixels a second a second

// Where the view starts, per shape: three faces of a cube, and an edge of the
// pyramid towards you so two of its faces show rather than one square on.
double defaultYaw(twisty::Shape shape)
{
    return shape == twisty::Shape::Pyramid ? 25.0 : -35.0;
}
constexpr double kDefaultPitch = 28.0;

const char* shapeId(twisty::Shape shape)
{
    switch (shape) {
    case twisty::Shape::Cube2: return "2x2";               // untranslated: settings key
    case twisty::Shape::Cube3: return "3x3";               // untranslated: settings key
    case twisty::Shape::Cube4: return "4x4";               // untranslated: settings key
    case twisty::Shape::Cube5: return "5x5";               // untranslated: settings key
    case twisty::Shape::Pyramid: return "pyramid";         // untranslated: settings key
    case twisty::Shape::Dodecahedron: return "dodecahedron"; // untranslated: settings key
    }
    return "3x3"; // untranslated: settings key
}

double ease(double t)
{
    t = std::clamp(t, 0.0, 1.0);
    return t * t * (3.0 - 2.0 * t);
}

// A turn goes a few degrees past and settles back, so it lands with a snap
// the way a real layer clicks into place.
double snap(double t)
{
    t = std::clamp(t, 0.0, 1.0) - 1.0;
    constexpr double kOvershoot = 1.2;
    return 1.0 + (kOvershoot + 1.0) * t * t * t + kOvershoot * t * t;
}

} // namespace

TwistyView::TwistyView(QWidget* parent)
    : GameView(parent)
{
    setMinimumSize(TwistyView::minimumSizeHint());
    setFocusPolicy(Qt::StrongFocus);
    m_clock.setCap(kMaxPlayedMs);

    m_frame = new QTimer(this);
    m_frame->setInterval(16);
    connect(m_frame, &QTimer::timeout, this, &TwistyView::onFrame);
    m_tick = new QTimer(this);
    m_tick->setInterval(500);
    // Only the clock moves on this tick. A whole-window repaint for it cost a
    // full puzzle frame twice a second at 3840x2160 (GHUB-0345).
    connect(m_tick, &QTimer::timeout, this, [this] {
        const QRegion before = clockRegion();
        refresh();
        update(before | clockRegion());
    });

    const int stored = std::clamp(
        QSettings().value(QStringLiteral("twisty/shape"), int(twisty::Shape::Cube3)).toInt(), 0,
        twisty::kShapeCount - 1);
    m_puzzle = twisty::Puzzle(twisty::Shape(stored));
    m_yaw = defaultYaw(m_puzzle.shape());
    m_pitch = kDefaultPitch;
    buildActions();
    newScramble(false);
}

void TwistyView::buildActions()
{
    auto* scramble = new QAction(tr("New Scramble"), this);
    scramble->setShortcut(QKeySequence::New);
    connect(scramble, &QAction::triggered, this, [this] { newScramble(true); });
    m_actions.append(scramble);

    auto* undoAction = new QAction(tr("Undo"), this);
    undoAction->setShortcut(QKeySequence::Undo);
    connect(undoAction, &QAction::triggered, this, &TwistyView::undo);
    m_actions.append(undoAction);

    m_guideAction = new QAction(tr("Guide"), this);
    m_guideAction->setCheckable(true);
    m_guideAction->setShortcut(QKeySequence(Qt::Key_H));
    m_guideOn = QSettings().value(QStringLiteral("twisty/guide"), false).toBool();
    m_guideAction->setChecked(m_guideOn);
    connect(m_guideAction, &QAction::triggered, this, &TwistyView::setGuide);
    m_actions.append(m_guideAction);

    m_pauseAction = new QAction(tr("Pause"), this);
    m_pauseAction->setCheckable(true);
    // P is the pause key in every game that pauses on a letter; Snake uses Space
    // (GHUB-0226).
    m_pauseAction->setShortcut(QKeySequence(Qt::Key_P));
    connect(m_pauseAction, &QAction::toggled, this, [this](bool on) {
        if (on == m_clock.paused())
            return;
        m_clock.setPaused(on);
        showGuideWords();
        update();
        refresh();
    });
    m_actions.append(m_pauseAction);

    auto* straighten = new QAction(tr("Straighten View"), this);
    straighten->setShortcut(QKeySequence(Qt::Key_Home));
    connect(straighten, &QAction::triggered, this, [this] {
        m_yaw = defaultYaw(m_puzzle.shape());
        m_pitch = kDefaultPitch;
        viewTurned();
    });
    m_actions.append(straighten);

    auto* sep = new QAction(this);
    sep->setSeparator(true);
    m_actions.append(sep);

    m_shapeGroup = new QActionGroup(this);
    m_shapeGroup->setExclusive(true);
    for (int s = 0; s < twisty::kShapeCount; ++s) {
        const auto shape = twisty::Shape(s);
        auto* a = new QAction(shapeName(shape), this);
        a->setCheckable(true);
        a->setChecked(shape == m_puzzle.shape());
        a->setData(s);
        m_shapeGroup->addAction(a);
        connect(a, &QAction::triggered, this, [this, shape] { setShape(shape); });
        m_actions.append(a);
    }
}

QString TwistyView::shapeName(twisty::Shape shape) const
{
    switch (shape) {
    case twisty::Shape::Cube2: return tr("2×2");
    case twisty::Shape::Cube3: return tr("3×3");
    case twisty::Shape::Cube4: return tr("4×4");
    case twisty::Shape::Cube5: return tr("5×5");
    case twisty::Shape::Pyramid: return tr("Pyramid");
    case twisty::Shape::Dodecahedron: return tr("12 Sides");
    }
    return {};
}

QString TwistyView::bestKey() const
{
    return QStringLiteral("twisty/best_time_") + QLatin1String(shapeId(m_puzzle.shape())); // untranslated: settings key
}

// GHUB-0016. The rules as twisty::Puzzle plays them and the controls as the
// mouse and key handlers below take them.
QString TwistyView::rulesText() const
{
    return tr(
        "<h3>The aim</h3>"
        "<p>Turn the puzzle's layers until every face is one colour again.</p>"

        "<h3>How it plays</h3>"
        "<p>Every puzzle starts mixed up by real turns, so every one can be "
        "solved. Each colour also carries its own mark, such as a circle, a star "
        "or a heart, so a face can be told by its mark as well as its colour.</p>"
        "<p>There are six shapes. Choose one on the toolbar:</p>"
        "<ul>"
        "<li><b>2×2, 3×3, 4×4 and 5×5</b>: cubes, with six faces. Any slice of the cube "
        "turns, a quarter turn at a time.</li>"
        "<li><b>Pyramid</b>: four faces. Each corner turns a third of a turn, "
        "either the small tip alone or the tip with the layer under it.</li>"
        "<li><b>12 Sides</b>: twelve faces. Each face turns a fifth of a "
        "turn, taking the edges of its neighbours with it.</li>"
        "</ul>"
        "<p>The clock starts on your first turn, so you can look the puzzle over "
        "first. It stops while the game is paused or another game is on "
        "screen. Your best time is kept for each shape, "
        "but not for a cube the guide helped with.</p>"

        "<h3>The guide</h3>"
        "<p>Press <b>Guide</b> on the toolbar, or the H key, and an arrow on the "
        "cube shows the next turn. Drag along the arrow to make it. The words say "
        "what the turns are for, and the piece they are about is ringed when it is "
        "in sight. The cube is built one layer at a time, until it is "
        "solved.</p>"
        "<p>If you make a different turn, the guide goes on from where the cube "
        "is then, or first shows how to take that turn back. Press Guide again "
        "to put it away. It is for the 3×3 cube only.</p>"

        "<h3>Controls</h3>"
        "<p><b>With the mouse:</b></p>"
        "<ul>"
        "<li>Drag a sticker the way you want its layer to go. The layer turns "
        "one step.</li>"
        "<li>Drag anywhere off the puzzle, or on a face's centre on the twelve-"
        "sided shape, to turn the whole puzzle round and see the other side.</li>"
        "</ul>"
        "<p><b>With the keyboard:</b></p>"
        "<ul>"
        "<li>The arrow keys move the gold frame from sticker to sticker.</li>"
        "<li>Shift and an arrow key turns the framed sticker's layer that way, as "
        "a drag would.</li>"
        "<li>Ctrl and an arrow key turns the whole puzzle round.</li>"
        "</ul>"
        "<p><b>On the toolbar:</b></p>"
        "<ul>"
        "<li><b>New Scramble</b> (Ctrl+N) mixes the puzzle up afresh.</li>"
        "<li><b>Undo</b> (Ctrl+Z) takes back your last turn. Undone turns still "
        "come off the move count.</li>"
        "<li><b>Guide</b> (H) shows how to solve the 3×3 cube, one turn at a "
        "time.</li>"
        "<li><b>Pause</b> (P) stops the clock and hides the puzzle.</li>"
        "<li><b>Straighten View</b> (Home) turns the puzzle back to where it "
        "started.</li>"
        "<li>The six shapes. Choosing one starts a new scramble of it.</li>"
        "</ul>");
}

// ---------------------------------------------------------------------------
// The game
// ---------------------------------------------------------------------------

void TwistyView::setShape(twisty::Shape shape)
{
    QSettings().setValue(QStringLiteral("twisty/shape"), int(shape));
    m_puzzle = twisty::Puzzle(shape);
    for (QAction* a : m_shapeGroup->actions())
        a->setChecked(a->data().toInt() == int(shape));
    m_cursor = -1;
    m_yaw = defaultYaw(shape);
    m_pitch = kDefaultPitch;
    newScramble(isVisible());
}

void TwistyView::newScramble(bool animate)
{
    cancelAnnouncements();
    m_anim.reset();
    m_queue.clear();
    m_reveal.reset();
    m_celebrate = -1.0;
    m_puzzle.scramble(m_rng);
    if (animate) {
        m_reveal = twisty::Puzzle(m_puzzle.shape());
        m_revealNext = 0;
        m_frameClock.start();
        m_frame->start();
    }
    m_clock.reset();
    m_solved = false;
    m_guided = false;
    if (m_pauseAction != nullptr)
        m_pauseAction->setChecked(false);
    m_tick->stop();
    if (m_cursor >= int(m_puzzle.stickers().size()))
        m_cursor = -1;
    restartGuide();
    update();
    refresh();
}

void TwistyView::setGuide(bool on)
{
    m_guideOn = on;
    m_guideAction->setChecked(on);
    QSettings().setValue(QStringLiteral("twisty/guide"), on);
    restartGuide();
    keepCursorInSight();
    update();
}

void TwistyView::restartGuide()
{
    if (m_guideOn && twisty::Guide::covers(m_puzzle.shape()))
        m_guide.start(m_puzzle);
    showGuideWords();
}

void TwistyView::viewTurned()
{
    keepCursorInSight();
    showGuideWords();
    update();
}

void TwistyView::showGuideWords()
{
    // A paused puzzle is hidden, and its arrow with it.
    if (m_guideOn && !m_solved && !m_reveal && !m_clock.paused() && twisty::Guide::covers(m_puzzle.shape())
        && m_guide.next())
        m_guided = true;
    const QString words = guideWords();
    if (words.isEmpty())
        m_guideWords.clear();
    else
        m_guideWords.tell(words);
}

namespace {

// The colours a cube's faces are, as the guide says them.
QString colourName(int face)
{
    switch (face) {
    case 0: return TwistyView::tr("white");
    case 1: return TwistyView::tr("yellow");
    case 2: return TwistyView::tr("green");
    case 3: return TwistyView::tr("blue");
    case 4: return TwistyView::tr("red");
    default: return TwistyView::tr("orange");
    }
}

// What a set of turns is for. twistyguide.cpp works the sets out so that each of
// these is so once its last turn is made.
QString purposeOf(const twisty::Guide& guide)
{
    using Goal = twisty::Guide::Goal;
    const twisty::Guide::Set& set = guide.set();
    const QString last = colourName(guide.lastColour());
    const auto piece = [&set](size_t i) { return colourName(set.piece[i]); };
    switch (set.goal) {
    case Goal::FirstCross:
        return TwistyView::tr("This puts the %1 and %2 edge in place, for the %1 cross.").arg(piece(0), piece(1));
    case Goal::FirstCorner:
        return TwistyView::tr("This puts the %1, %2 and %3 corner in place.").arg(piece(0), piece(1), piece(2));
    case Goal::MiddleEdge:
        return TwistyView::tr("This puts the %1 and %2 edge in place, in the middle layer.").arg(piece(0), piece(1));
    case Goal::LastCross:
        return set.facing == 4 ? TwistyView::tr("This makes the %1 cross on the last side.").arg(last)
                               : TwistyView::tr("This starts the %1 cross on the last side.").arg(last);
    case Goal::LastFace:
        return set.setsAfter == 0 ? TwistyView::tr("This makes the whole last side %1.").arg(last)
                                  : TwistyView::tr("This is a step towards making the whole last side %1.").arg(last);
    case Goal::LastCorners:
        return set.setsAfter == 0 ? TwistyView::tr("This puts the last corners in their places.")
                                  : TwistyView::tr("This is a step towards putting the last corners in their places.");
    case Goal::LastEdges:
        return set.setsAfter == 0 ? TwistyView::tr("This puts the last edges in place and solves the cube!")
                                  : TwistyView::tr("This is a step towards the last edges, and then it is solved.");
    case Goal::Solved: break;
    }
    return {};
}

} // namespace

QString TwistyView::guideWords() const
{
    if (m_solved && m_guided)
        return tr("Solved with the guide's help, so this time is not kept. "
                  "A solve without the guide sets a best time.");
    if (!m_guideOn || m_solved || m_reveal)
        return {};
    if (!twisty::Guide::covers(m_puzzle.shape()))
        return tr("The guide is only for the 3×3 cube. Choose 3×3 on the toolbar to use it.");
    const std::optional<twisty::Move> next = m_guide.next();
    if (!next)
        return {};
    if (m_guide.goingBack())
        return tr("That was a different turn. The arrow takes it back, and then the guide carries on.");
    const int left = int(m_guide.set().moves.size()) - m_guide.done();
    const twisty::Layer& layer = m_puzzle.layers()[size_t(next->layer)];
    // The outer layers are the first and last along each axis.
    const twisty::Vec3 outward = m_puzzle.axes()[size_t(layer.axis)] * (next->layer % 3 == 0 ? -1.0 : 1.0);
    QString turn;
    if (twisty::turnArrow(m_puzzle, camera(), *next).onPuzzle)
        turn = tr("Part %1 of 7. Turn the layer under the arrow the way it points.");
    else if (outward.dot(camera().eye()) > 0.0)
        turn = tr("Part %1 of 7. The side facing you turns the way the arrow points. "
                  "To reach it, first turn the whole cube round a little.");
    else
        turn = tr("Part %1 of 7. The side at the back turns the way the arrow points. "
                  "To reach it, first turn the whole cube round a little.");
    turn = turn.arg(int(m_guide.set().goal) + 1);
    const QString count = left == 1 ? tr("This turn does it.") : tr("%1 turns to go.").arg(left);
    return turn + QLatin1Char('\n') + purposeOf(m_guide) + QLatin1Char('\n') + count;
}

std::optional<twisty::TurnArrow> TwistyView::guideArrow() const
{
    if (!m_guideOn || m_solved || m_anim || m_reveal || !twisty::Guide::covers(m_puzzle.shape()))
        return std::nullopt;
    const std::optional<twisty::Move> next = m_guide.next();
    if (!next)
        return std::nullopt;
    return twisty::turnArrow(m_puzzle, camera(), *next);
}

void TwistyView::queueTurn(twisty::Move move)
{
    if (m_solved || m_clock.paused() || m_reveal)
        return;
    m_queue.push_back(move);
    if (!m_anim)
        startNext();
}

void TwistyView::startNext()
{
    if (m_queue.empty())
        return;
    const twisty::Move move = m_queue.front();
    m_queue.pop_front();
    m_puzzle.turn(move);
    if (m_guideOn && twisty::Guide::covers(m_puzzle.shape()))
        m_guide.follow(m_puzzle, move);
    showGuideWords();
    if (!m_clock.started()) {
        m_clock.start();
        m_tick->start();
    }
    m_anim = Anim { move, 0.0, m_queue.empty() ? kTurnMs : kQueuedTurnMs };
    Sound::instance().play(Sound::kClick);
    m_frameClock.start();
    m_frame->start();
    refresh();
}

void TwistyView::onFrame()
{
    const double dt = double(m_frameClock.restart());
    if (m_reveal) {
        const auto& moves = m_puzzle.scrambleMoves();
        const double per = std::clamp(kRevealMs / double(moves.size()), 30.0, 110.0);
        if (!m_anim) {
            if (m_revealNext >= moves.size()) {
                m_reveal.reset();
                showGuideWords();
            } else {
                const twisty::Move move = moves[m_revealNext++];
                m_reveal->turn(move);
                m_anim = Anim { move, 0.0, per };
            }
        }
    }
    if (m_anim) {
        m_anim->t += dt / m_anim->durationMs;
        if (m_anim->t >= 1.0)
            finishAnim();
    }
    if (m_celebrate >= 0.0) {
        m_celebrate += dt / kCelebrateMs;
        const double seconds = dt / 1000.0;
        for (Bit& b : m_confetti) {
            b.velocity += QPointF(0, kGravity * seconds);
            b.at += b.velocity * seconds;
            b.angle += b.spin * seconds;
        }
        if (m_celebrate >= 1.0) {
            m_celebrate = -1.0;
            m_confetti.clear();
        }
    }
    if (!m_anim && !m_reveal && m_celebrate < 0.0)
        m_frame->stop();
    update();
}

void TwistyView::finishAnim()
{
    m_anim.reset();
    if (m_reveal)
        return;
    if (m_puzzle.solved() && m_puzzle.moveCount() > 0 && !m_solved) {
        m_queue.clear();
        onSolved();
        return;
    }
    startNext();
}

void TwistyView::settle()
{
    while (m_reveal || m_anim || !m_queue.empty()) {
        if (m_reveal && !m_anim) {
            const auto& moves = m_puzzle.scrambleMoves();
            if (m_revealNext >= moves.size()) {
                m_reveal.reset();
                showGuideWords();
                continue;
            }
            m_reveal->turn(moves[m_revealNext++]);
            m_anim = Anim {};
        }
        if (m_anim)
            finishAnim();
        else
            startNext();
    }
    m_celebrate = -1.0;
    m_confetti.clear();
    m_frame->stop();
    update();
}

void TwistyView::onSolved()
{
    m_solved = true;
    showGuideWords();
    m_clock.stop();
    m_tick->stop();
    const int seconds = int(elapsedMs() / 1000);
    const int moves = m_puzzle.moveCount();
    const bool guided = m_guided;
    const bool newBest = !guided && Scores::instance().recordLow(bestKey(), seconds);
    Sound::instance().play(Sound::kWin);
    m_celebrate = 0.0;
    throwConfetti();
    m_frameClock.start();
    m_frame->start();
    refresh();
    announceLater(int(kCelebrateMs) + 200, [this, seconds, moves, newBest, guided] {
        QMessageBox box(this);
        box.setWindowTitle(tr("Solved"));
        box.setText(tr("Every face is one colour!"));
        const QString time = timeText(qint64(seconds) * 1000);
        if (guided)
            box.setInformativeText(tr("%1 in %n turns, with the guide's help, so this time is not kept. "
                                      "A solve without the guide sets a best time.", nullptr, moves).arg(time));
        else
            box.setInformativeText(newBest
            ? tr("%1 in %n turns, a new best time.", nullptr, moves).arg(time)
            : tr("%1 in %n turns. Best time: %2.", nullptr, moves)
                  .arg(time, timeText(qint64(Scores::instance().best(bestKey(), seconds)) * 1000)));
        QAbstractButton* again = box.addButton(tr("New Scramble"), QMessageBox::AcceptRole);
        box.addButton(tr("Close"), QMessageBox::RejectRole);
        box.exec();
        if (box.clickedButton() == again)
            newScramble(true);
    });
}

void TwistyView::throwConfetti()
{
    // Its own small generator, seeded from the solve, so a celebration never
    // moves the scrambles that --seed pins.
    std::minstd_rand fx(unsigned(m_puzzle.moveCount()) + 1u);
    const auto unit = [&] { return double(fx() - fx.min()) / double(fx.max() - fx.min()); };
    const QPointF from = puzzleArea().center();
    m_confetti.clear();
    for (int i = 0, thrown = effects::particles(120); i < thrown; ++i) {
        const double angle = (-90.0 + (unit() - 0.5) * 120.0) * std::numbers::pi / 180.0;
        const double speed = 380.0 + 420.0 * unit();
        m_confetti.push_back({ from, QPointF(std::cos(angle), std::sin(angle)) * speed, 360.0 * unit(),
                               (unit() - 0.5) * 900.0, int(unit() * m_puzzle.faceCount()) % m_puzzle.faceCount() });
    }
}

void TwistyView::undo()
{
    if (m_solved || m_clock.paused() || m_reveal)
        return;
    settle();
    // Settling can land the solving turn, and a solved puzzle stays solved:
    // taking that turn back would leave it scrambled but locked (GHUB-0286).
    if (m_solved)
        return;
    twisty::Move undone;
    if (!m_puzzle.undo(&undone))
        return;
    // Shown turning back the way it came.
    m_anim = Anim { { undone.layer, !undone.clockwise }, 0.0, kTurnMs };
    if (m_guideOn && twisty::Guide::covers(m_puzzle.shape()))
        m_guide.follow(m_puzzle, m_anim->move);
    showGuideWords();
    Sound::instance().play(Sound::kClick);
    m_frameClock.start();
    m_frame->start();
    refresh();
}

void TwistyView::activate()
{
    if (m_clock.suspended()) {
        m_clock.resume();
        if (m_clock.started() && !m_solved)
            m_tick->start();
    }
    setFocus();
    refresh();
}

void TwistyView::deactivate()
{
    settle();
    m_clock.suspend();
    m_tick->stop();
}

bool TwistyView::advanceForShot(int turns)
{
    settle();
    for (int i = 0; i < turns; ++i)
        m_puzzle.turn({ int(m_rng() % unsigned(m_puzzle.layers().size())), (m_rng() & 1u) != 0 });
    restartGuide();
    update();
    refresh();
    return true;
}

QString TwistyView::timeText(qint64 ms) const
{
    const qint64 seconds = ms / 1000;
    return QStringLiteral("%1:%2").arg(seconds / 60).arg(seconds % 60, 2, 10, QLatin1Char('0'));
}

void TwistyView::refresh()
{
    QString line;
    if (m_solved)
        line = tr("Solved in %1 and %n turns.", nullptr, m_puzzle.moveCount()).arg(timeText(elapsedMs()));
    else if (m_clock.paused())
        line = tr("Paused. Press P to carry on.");
    else if (!m_clock.started())
        line = tr("Drag a sticker to turn its layer. The clock starts on your first turn.");
    else
        line = tr("%1   Turns %2   Time %3")
                   .arg(shapeName(m_puzzle.shape()))
                   .arg(m_puzzle.moveCount())
                   .arg(timeText(elapsedMs()));
    if (Scores::instance().has(bestKey()))
        line = tr("%1   Best %2").arg(line, timeText(qint64(Scores::instance().best(bestKey())) * 1000));
    Q_EMIT statusChanged(line);
}

// ---------------------------------------------------------------------------
// Where things are
// ---------------------------------------------------------------------------

QRectF TwistyView::playArea() const
{
    const bool legible = Legibility::instance().enabled();
    const double hud = legible ? 64.0 : 48.0;
    QRectF area = QRectF(rect()).adjusted(12, hud, -12, -12);
    area.setBottom(area.bottom() - captionBand(QRectF(rect())));
    return area;
}

QRectF TwistyView::guideRoom() const
{
    // Beside the cube where the window is wide enough to leave a good column
    // there, or else in a band kept for it underneath.
    const QRectF area = playArea();
    const double beside = (area.width() - area.height()) / 2.0;
    if (beside >= area.width() * 0.2)
        return { area.left(), area.top(), beside, area.height() };
    const double band = area.height() * 0.24;
    return { area.left(), area.bottom() - band, area.width(), band };
}

QRectF TwistyView::puzzleArea() const
{
    QRectF area = playArea();
    // Kept for as long as the guide is on, so the cube does not jump about as
    // the words come and go, and for the words a guided solve ends on.
    if ((m_guideOn || (m_solved && m_guided)) && guideRoom().width() >= area.width())
        area.setBottom(guideRoom().top());
    return area;
}

twisty::Camera TwistyView::camera() const
{
    double yaw = m_yaw;
    if (m_celebrate >= 0.0)
        yaw += 360.0 * ease(m_celebrate / 0.75);
    return twisty::Camera::fitting(shown(), puzzleArea(), yaw, m_pitch);
}

twisty::Spin TwistyView::spin() const
{
    if (!m_anim)
        return {};
    const double step = shown().stepAngle(m_anim->move.layer);
    const double signedStep = m_anim->move.clockwise ? -step : step;
    // The puzzle already holds the turned position, so the layer is drawn
    // turned back by what is left of the turn.
    return { m_anim->move.layer, signedStep * (snap(m_anim->t) - 1.0) };
}

void TwistyView::outlines(std::vector<QPolygonF>& outline, std::vector<bool>& facing) const
{
    const twisty::Camera cam = camera();
    const twisty::Vec3 eye = cam.eye();
    const auto& stickers = shown().stickers();
    outline.assign(stickers.size(), {});
    facing.assign(stickers.size(), false);
    for (size_t i = 0; i < stickers.size(); ++i) {
        const twisty::Sticker& s = stickers[i];
        facing[i] = s.normal.dot(eye - s.centre) > 0.0;
        for (const twisty::Vec3& c : s.corners)
            outline[i] << cam.project(c);
    }
}

int TwistyView::stickerAt(const QPointF& point) const
{
    std::vector<QPolygonF> outline;
    std::vector<bool> facing;
    outlines(outline, facing);
    for (size_t i = 0; i < outline.size(); ++i)
        if (facing[i] && outline[i].containsPoint(point, Qt::OddEvenFill))
            return int(i);
    return -1;
}

QPointF TwistyView::stickerCentre(int sticker) const
{
    return camera().project(shown().stickers()[size_t(sticker)].centre);
}

int TwistyView::centreSticker() const
{
    std::vector<QPolygonF> outline;
    std::vector<bool> facing;
    outlines(outline, facing);
    const QPointF middle = puzzleArea().center();
    int best = -1;
    double bestDistance = 0.0;
    for (size_t i = 0; i < outline.size(); ++i) {
        if (!facing[i])
            continue;
        const QPointF d = outline[i].boundingRect().center() - middle;
        const double distance = std::hypot(d.x(), d.y());
        if (best < 0 || distance < bestDistance) {
            best = int(i);
            bestDistance = distance;
        }
    }
    return best;
}

void TwistyView::keepCursorInSight()
{
    if (m_cursor < 0)
        return;
    const twisty::Sticker& s = shown().stickers()[size_t(m_cursor)];
    if (s.normal.dot(camera().eye() - s.centre) <= 0.0)
        m_cursor = centreSticker();
}

void TwistyView::moveCursor(const QPointF& direction)
{
    if (m_cursor < 0) {
        m_cursor = centreSticker();
        update();
        return;
    }
    std::vector<QPolygonF> outline;
    std::vector<bool> facing;
    outlines(outline, facing);
    const QPointF from = stickerCentre(m_cursor);
    const auto& stickers = shown().stickers();
    int best = -1;
    double bestScore = 0.0;
    for (size_t i = 0; i < stickers.size(); ++i) {
        if (!facing[i] || int(i) == m_cursor)
            continue;
        const QPointF w = stickerCentre(int(i)) - from;
        const double along = w.x() * direction.x() + w.y() * direction.y();
        const double across = std::abs(w.x() * direction.y() - w.y() * direction.x());
        // Ahead, and within about fifty degrees of straight ahead.
        if (along <= 1.0 || across > along * 1.2)
            continue;
        const double score = along + 2.0 * across;
        if (best < 0 || score < bestScore) {
            best = int(i);
            bestScore = score;
        }
    }
    if (best >= 0)
        m_cursor = best;
    update();
}

bool TwistyView::turnFrom(int sticker, const QPointF& direction)
{
    const twisty::Puzzle& puzzle = shown();
    if (sticker < 0 || sticker >= int(puzzle.stickers().size()) || m_solved || m_clock.paused() || m_reveal)
        return false;
    const double length = std::hypot(direction.x(), direction.y());
    if (length < 1e-6)
        return false;
    const twisty::Camera cam = camera();
    const twisty::Sticker& s = puzzle.stickers()[size_t(sticker)];
    const QPointF from = cam.project(s.centre);

    // Of the layers this sticker turns with, the one that moves it most
    // nearly the way the drag went. A layer whose axis runs through the
    // sticker's own face only spins it on the spot, so it is left out. Where
    // two layers move it alike -- the pyramid's tip and the tip with the layer
    // under it -- the smaller one wins, so a tip turns alone.
    int best = -1;
    double bestCos = 0.0;
    int bestSize = 0;
    for (int l = 0; l < int(puzzle.layers().size()); ++l) {
        if (!puzzle.inLayer(l, sticker))
            continue;
        const twisty::Vec3& axis = puzzle.axes()[size_t(puzzle.layers()[size_t(l)].axis)];
        if (std::abs(axis.dot(s.normal)) > 0.95)
            continue;
        // A small negative angle is a clockwise step (rotate() is anticlockwise
        // for a positive one), so a positive cosine below means the drag went
        // the same way as a clockwise turn of this layer.
        // Only the part of it along the sticker's own face counts: a corner
        // sticker also swings out of the face, and seen at an angle that made
        // a drag straight along an edge pick the layer across it.
        const twisty::Vec3 swing = twisty::rotate(s.centre, axis, -0.05) - s.centre;
        const QPointF moved = cam.project(s.centre + swing - s.normal * swing.dot(s.normal)) - from;
        const double speed = std::hypot(moved.x(), moved.y());
        if (speed < 1e-3)
            continue;
        const double cosine = (moved.x() * direction.x() + moved.y() * direction.y()) / (speed * length);
        int size = 0;
        for (int i = 0; i < int(puzzle.stickers().size()); ++i)
            size += puzzle.inLayer(l, i) ? 1 : 0;
        const bool better = best < 0 || std::abs(cosine) > std::abs(bestCos) + 1e-6
            || (std::abs(cosine) > std::abs(bestCos) - 1e-6 && size < bestSize);
        if (better) {
            best = l;
            bestCos = cosine;
            bestSize = size;
        }
    }
    if (best < 0 || std::abs(bestCos) < 0.3)
        return false;
    queueTurn({ best, bestCos > 0.0 });
    return true;
}

// ---------------------------------------------------------------------------
// Input
// ---------------------------------------------------------------------------

void TwistyView::mousePressEvent(QMouseEvent* event)
{
    if (event->button() != Qt::LeftButton && event->button() != Qt::RightButton)
        return;
    m_pressPos = event->position();
    m_lastPos = m_pressPos;
    m_pressSticker = event->button() == Qt::LeftButton ? stickerAt(m_pressPos) : -1;
    m_drag = Drag::Pending;
}

void TwistyView::mouseMoveEvent(QMouseEvent* event)
{
    const QPointF at = event->position();
    if (m_drag == Drag::Pending) {
        const QPointF d = at - m_pressPos;
        if (std::hypot(d.x(), d.y()) < kDragStart)
            return;
        if (m_pressSticker >= 0 && turnFrom(m_pressSticker, d)) {
            m_cursor = m_pressSticker;
            m_drag = Drag::Turned;
            return;
        }
        m_drag = Drag::Orbit;
    }
    if (m_drag == Drag::Orbit) {
        const QPointF d = at - m_lastPos;
        m_yaw += d.x() * kOrbitPerPixel;
        m_pitch = std::clamp(m_pitch + d.y() * kOrbitPerPixel, -89.0, 89.0);
        m_lastPos = at;
        viewTurned();
    }
}

void TwistyView::mouseReleaseEvent(QMouseEvent*)
{
    // A click on a sticker puts the keyboard's frame there.
    if (m_drag == Drag::Pending && m_pressSticker >= 0) {
        m_cursor = m_pressSticker;
        update();
    }
    m_drag = Drag::None;
    m_pressSticker = -1;
}

void TwistyView::keyPressEvent(QKeyEvent* event)
{
    QPointF direction;
    switch (event->key()) {
    case Qt::Key_Left: direction = { -1, 0 }; break;
    case Qt::Key_Right: direction = { 1, 0 }; break;
    case Qt::Key_Up: direction = { 0, -1 }; break;
    case Qt::Key_Down: direction = { 0, 1 }; break;
    default:
        GameView::keyPressEvent(event);
        return;
    }
    if (event->modifiers() & Qt::ControlModifier) {
        m_yaw += direction.x() * kOrbitStep;
        m_pitch = std::clamp(m_pitch + direction.y() * kOrbitStep, -89.0, 89.0);
        viewTurned();
        return;
    }
    if (event->modifiers() & Qt::ShiftModifier) {
        if (m_cursor < 0)
            m_cursor = centreSticker();
        turnFrom(m_cursor, direction);
        update();
        return;
    }
    moveCursor(direction);
}

// ---------------------------------------------------------------------------
// Painting
// ---------------------------------------------------------------------------

namespace {

QFont hudFont(QFont font)
{
    font.setBold(true);
    font.setPointSizeF(Legibility::instance().enabled() ? 18.0 : 13.0);
    return font;
}

} // namespace

QRectF TwistyView::hudPlate() const
{
    const QFontMetricsF fm(hudFont(font()));
    return { 10, 8, width() - 20.0, fm.height() + 12.0 };
}

QRegion TwistyView::clockRegion() const
{
    // A pixel of antialiasing round each plate.
    QRegion region(hudPlate().toAlignedRect().adjusted(-2, -2, 2, 2));
    if (Legibility::instance().enabled()) {
        const QRectF area(rect());
        const QRectF caption = Theme::captionRect(area, captionText(), captionFont(area), Qt::AlignBottom);
        if (!caption.isNull())
            region += caption.toAlignedRect().adjusted(-2, -2, 2, 2);
    }
    return region;
}

void TwistyView::paintHud(QPainter& p) const
{
    p.setFont(hudFont(font()));
    const QRectF plate = hudPlate();
    p.setPen(Qt::NoPen);
    p.setBrush(QColor(0, 0, 0, 110));
    p.drawRoundedRect(plate, 8, 8);

    p.setPen(QColor(0xf2, 0xee, 0xe4));
    p.drawText(plate.adjusted(14, 0, -14, 0), Qt::AlignLeft | Qt::AlignVCenter,
               shapeName(m_puzzle.shape()));
    QString right = tr("Turns %1   Time %2").arg(m_puzzle.moveCount()).arg(timeText(elapsedMs()));
    if (Scores::instance().has(bestKey()))
        right = tr("%1   Best %2").arg(right, timeText(qint64(Scores::instance().best(bestKey())) * 1000));
    p.drawText(plate.adjusted(14, 0, -14, 0), Qt::AlignRight | Qt::AlignVCenter, right);
}

void TwistyView::paintEvent(QPaintEvent*)
{
    QPainter p(this);
    p.setRenderHint(QPainter::Antialiasing);
    const QRectF r(rect());
    // A pool of light behind the puzzle, falling away to dark corners.
    QRadialGradient back(puzzleArea().center() - QPointF(0, r.height() * 0.08),
                         std::max(r.width(), r.height()) * 0.72);
    back.setColorAt(0.0, QColor(0x4a, 0x56, 0x74));
    back.setColorAt(0.45, QColor(0x26, 0x2d, 0x40));
    back.setColorAt(1.0, QColor(0x0c, 0x0e, 0x16));
    p.fillRect(r, back);

    const bool legible = Legibility::instance().enabled();
    if (m_clock.paused()) {
        QFont font = this->font();
        font.setPointSizeF(legible ? 22.0 : 16.0);
        font.setBold(true);
        p.setFont(font);
        p.setPen(QColor(0xf2, 0xee, 0xe4));
        p.drawText(r, Qt::AlignCenter, tr("Paused\nPress P to carry on"));
    } else {
        const twisty::Camera cam = camera();
        twisty::paintShadow(p, shown(), cam);
        twisty::paintPuzzle(p, shown(), cam, spin(), keyboardCursorShown() ? m_cursor : -1, legible);
        if (const std::optional<twisty::TurnArrow> arrow = guideArrow()) {
            if (!m_guide.goingBack() && !m_guide.set().piece.empty())
                twisty::paintPieceRing(p, m_puzzle, cam,
                                       twisty::Guide::stickersOf(m_puzzle, m_guide.set().piece));
            twisty::paintTurnArrow(p, *arrow);
        }
        m_guideWords.paintSentence(p, { guideRoom() }, guideRoom(), QSize(1, 1), QRectF(rect()), legible);
    }
    for (const Bit& b : m_confetti) {
        const twisty::Paint& paint = twisty::paintFor(m_puzzle.shape(), b.face);
        p.save();
        p.translate(b.at);
        p.rotate(b.angle);
        // Turning in the air: its width swings as it tumbles.
        const double w = 11.0 * std::abs(std::cos(b.angle * std::numbers::pi / 90.0)) + 2.0;
        p.setPen(Qt::NoPen);
        p.setBrush(paint.fill);
        p.drawRect(QRectF(-w / 2, -4.0, w, 8.0));
        p.restore();
    }
    paintHud(p);

    if (m_solved && m_celebrate < 0.0) {
        QFont font = this->font();
        font.setPointSizeF(legible ? 24.0 : 18.0);
        font.setBold(true);
        p.setFont(font);
        const QString text = tr("Solved!");
        const QFontMetricsF fm(font);
        const QRectF plate(QPointF(0, 0), QSizeF(fm.horizontalAdvance(text) + 40, fm.height() + 16));
        const QRectF at = plate.translated(r.center().x() - plate.width() / 2, puzzleArea().top() + 6);
        p.setPen(Qt::NoPen);
        p.setBrush(QColor(0, 0, 0, 150));
        p.drawRoundedRect(at, 10, 10);
        p.setPen(Theme::kGold);
        p.drawText(at, Qt::AlignCenter, text);
    }
    paintStatusCaption(p, r);
}

// ---------------------------------------------------------------------------
// Saving
// ---------------------------------------------------------------------------

QByteArray TwistyView::saveState() const
{
    // A solved puzzle, or one not yet touched, is not worth coming back to:
    // a fresh scramble is as good.
    if (m_solved || m_puzzle.moveCount() == 0)
        return {};
    QByteArray blob;
    QDataStream out(&blob, QIODevice::WriteOnly);
    out.setVersion(QDataStream::Qt_6_0);
    out << quint32(2) << m_puzzle.encode() << qint64(elapsedMs()) << qint8(m_clock.paused() ? 1 : 0)
        << m_yaw << m_pitch << qint32(m_cursor) << qint8(m_guided ? 1 : 0);
    return blob;
}

bool TwistyView::restoreState(const QByteArray& blob)
{
    QDataStream in(blob);
    in.setVersion(QDataStream::Qt_6_0);
    quint32 version = 0;
    QByteArray puzzleBlob;
    qint64 elapsed = 0;
    qint8 paused = 0;
    double yaw = 0.0;
    double pitch = 0.0;
    qint32 cursor = -1;
    in >> version;
    if (in.status() != QDataStream::Ok || (version != 1 && version != 2))
        return false;
    in >> puzzleBlob >> elapsed >> paused >> yaw >> pitch >> cursor;
    // Version 1 did not say whether the guide had helped (GHUB-0465).
    qint8 guided = 0;
    if (version == 2)
        in >> guided;
    if (in.status() != QDataStream::Ok || !in.atEnd())
        return false;

    twisty::Puzzle puzzle;
    if (!puzzle.decode(puzzleBlob))
        return false;
    // saveState() writes neither a solved puzzle nor an untouched one.
    if (puzzle.solved() || puzzle.moveCount() == 0)
        return false;
    if (elapsed < 0 || elapsed > kMaxPlayedMs || (paused != 0 && paused != 1)
        || (guided != 0 && guided != 1))
        return false;
    if (!std::isfinite(yaw) || !std::isfinite(pitch) || std::abs(yaw) > 1e6 || std::abs(pitch) > 89.0)
        return false;
    if (cursor < -1 || cursor >= qint32(puzzle.stickers().size()))
        return false;

    settle();
    m_puzzle = std::move(puzzle);
    m_reveal.reset();
    m_solved = false;
    m_yaw = std::fmod(yaw, 360.0);
    m_pitch = pitch;
    m_cursor = cursor;
    for (QAction* a : m_shapeGroup->actions())
        a->setChecked(a->data().toInt() == int(m_puzzle.shape()));
    QSettings().setValue(QStringLiteral("twisty/shape"), int(m_puzzle.shape()));
    // The hub restores while this page is still hidden, so the clock waits
    // for activate() like any other return to the game.
    m_clock.restore(elapsed);
    m_clock.setPaused(paused == 1);
    m_pauseAction->setChecked(m_clock.paused());
    m_guided = guided == 1;
    restartGuide();
    update();
    refresh();
    return true;
}
