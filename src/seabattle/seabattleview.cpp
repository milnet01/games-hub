#include "seabattleview.h"

#include "effects.h"
#include "legibility.h"
#include "sound.h"
#include "theme.h"

#include <QActionGroup>
#include <QDataStream>
#include <QFontMetricsF>
#include <QKeyEvent>
#include <QLinearGradient>
#include <QLineF>
#include <QMouseEvent>
#include <QPainter>
#include <QPainterPath>
#include <QRadialGradient>
#include <QSettings>
#include <QTimer>

#include <algorithm>
#include <cmath>

using seabattle::Game;
using seabattle::kShips;
using seabattle::kSize;
using seabattle::Mark;
using seabattle::Outcome;
using seabattle::Phase;
using seabattle::Ship;
using seabattle::ShotRecord;
using seabattle::Square;

namespace {

// The sea, its lines, and the two marks a shot leaves. A miss is a pale ring
// and a hit a red cross, so the two differ in shape as well as colour.
constexpr QColor kSeaTop { 0x22, 0x66, 0x96 };
constexpr QColor kSeaBottom { 0x10, 0x3a, 0x5e };
constexpr QColor kSeaLine { 0xa8, 0xd4, 0xf0, 110 };
constexpr QColor kMissInk { 0xec, 0xf7, 0xff };
constexpr QColor kHitInk { 0xff, 0x55, 0x33 };
constexpr QColor kHitEdge { 0x3a, 0x0a, 0x00 };
constexpr QColor kHitWater { 0xb8, 0x2a, 0x10, 120 };
constexpr QColor kSunkInk { 0xb8, 0xa8, 0x96 };

// Room round the waters, in squares.
constexpr double kMargin = 0.4;
constexpr double kLabels = 0.9; // the letters above and the numbers beside
constexpr double kTitle = 1.0;
constexpr double kBetween = 1.0;
constexpr double kColumnGap = 0.6;

constexpr int kRippleTickMs = 16;
constexpr int kRippleMs = 700;

// The settings this game keeps. Untranslated: they are keys.
const char* const kLevelKey = "seabattle/level";   // untranslated: settings key
const char* const kSalvoKey = "seabattle/salvo";   // untranslated: settings key

constexpr quint32 kViewVersion = 1;

QFont boldPx(const QFont& base, double px)
{
    QFont f = base;
    f.setBold(true);
    f.setPixelSize(std::max(1, int(std::lround(px))));
    return f;
}

// The largest size up to `most` at which `text` fits `width`.
double fitPx(const QFont& base, const QString& text, double width, double most)
{
    const QFontMetricsF at100(boldPx(base, 100.0));
    const double wide = at100.horizontalAdvance(text);
    return wide <= 0.0 ? most : std::min(most, 100.0 * width / wide);
}

QRectF squareRect(const QRectF& grid, double cell, int row, int col)
{
    return QRectF(grid.left() + col * cell, grid.top() + row * cell, cell, cell);
}

} // namespace

SeaBattleView::SeaBattleView(QWidget* parent)
    : GameView(parent)
{
    setMinimumSize(SeaBattleView::minimumSizeHint());
    setFocusPolicy(Qt::StrongFocus);
    setMouseTracking(false);
    const QSettings s;
    m_level = s.value(QLatin1String(kLevelKey)).toString() == QLatin1String("hard") // untranslated: settings value
        ? seabattle::Level::Hard
        : seabattle::Level::Easy;
    m_salvoChosen = s.value(QLatin1String(kSalvoKey), false).toBool();
    m_rippleTimer = new QTimer(this);
    m_rippleTimer->setInterval(kRippleTickMs);
    connect(m_rippleTimer, &QTimer::timeout, this, &SeaBattleView::stepRipple);
    buildActions();
    newGame();
}

void SeaBattleView::buildActions()
{
    auto* newAction = new QAction(tr("New Game"), this);
    newAction->setShortcut(QKeySequence::New);
    connect(newAction, &QAction::triggered, this, &SeaBattleView::newGame);
    m_actions.append(newAction);

    m_startAction = new QAction(tr("Start Battle"), this);
    m_startAction->setToolTip(tr("Your ships are where you want them: start firing (B)"));
    connect(m_startAction, &QAction::triggered, this, &SeaBattleView::startBattle);
    m_actions.append(m_startAction);

    m_placeAction = new QAction(tr("Place for Me"), this);
    m_placeAction->setToolTip(tr("Lay your ships at random (P)"));
    connect(m_placeAction, &QAction::triggered, this, &SeaBattleView::placeForMe);
    m_actions.append(m_placeAction);

    auto* separator = new QAction(this);
    separator->setSeparator(true);
    m_actions.append(separator);

    m_levelGroup = new QActionGroup(this);
    m_levelGroup->setExclusive(true);
    const struct {
        const char* name;
        const char* tip;
        seabattle::Level value;
        const char* stored;
    } kLevels[] = {
        { QT_TRANSLATE_NOOP("SeaBattleView", "Easy"),
          QT_TRANSLATE_NOOP("SeaBattleView", "The computer fires at random, and finishes a ship once it hits"),
          seabattle::Level::Easy, "easy" }, // untranslated: settings value
        { QT_TRANSLATE_NOOP("SeaBattleView", "Hard"),
          QT_TRANSLATE_NOOP("SeaBattleView", "The computer fires where the ships left afloat are most likely to be"),
          seabattle::Level::Hard, "hard" }, // untranslated: settings value
    };
    for (const auto& entry : kLevels) {
        auto* a = new QAction(tr(entry.name), this);
        a->setToolTip(tr(entry.tip));
        a->setCheckable(true);
        a->setChecked(entry.value == m_level);
        m_levelGroup->addAction(a);
        const seabattle::Level value = entry.value;
        const QString stored = QLatin1String(entry.stored);
        connect(a, &QAction::triggered, this, [this, value, stored] {
            m_level = value;
            QSettings().setValue(QLatin1String(kLevelKey), stored);
            refresh();
        });
        m_actions.append(a);
    }

    auto* separator2 = new QAction(this);
    separator2->setSeparator(true);
    m_actions.append(separator2);

    m_salvoGroup = new QActionGroup(this);
    m_salvoGroup->setExclusive(true);
    const struct {
        const char* name;
        const char* tip;
        bool salvo;
    } kWays[] = {
        { QT_TRANSLATE_NOOP("SeaBattleView", "One Shot"),
          QT_TRANSLATE_NOOP("SeaBattleView", "Each side fires one shot a turn"), false },
        { QT_TRANSLATE_NOOP("SeaBattleView", "Salvo"),
          QT_TRANSLATE_NOOP("SeaBattleView", "Each side fires one shot a turn for every ship it has afloat"), true },
    };
    for (const auto& entry : kWays) {
        auto* a = new QAction(tr(entry.name), this);
        a->setToolTip(tr(entry.tip));
        a->setCheckable(true);
        a->setChecked(entry.salvo == m_salvoChosen);
        m_salvoGroup->addAction(a);
        const bool salvo = entry.salvo;
        connect(a, &QAction::triggered, this, [this, salvo] {
            m_salvoChosen = salvo;
            QSettings().setValue(QLatin1String(kSalvoKey), salvo);
            if (m_game.phase() == Phase::Placing) {
                m_game = Game(m_game.waters(0).fleet(), m_game.waters(1).fleet(), salvo);
                m_note.clear();
            } else if (salvo == m_game.salvo()) {
                m_note.clear();
            } else {
                m_note = salvo ? tr("Salvo starts with the next game.") : tr("One shot a turn starts with the next game.");
            }
            refresh();
        });
        m_actions.append(a);
    }
}

QString SeaBattleView::rulesText() const
{
    return tr(
        "<h3>The aim</h3>"
        "<p>Sink all five of the computer's ships before it sinks all five of yours.</p>"

        "<h3>How it plays</h3>"
        "<p>Each side has a sea of 10 by 10 squares. Columns are lettered A to J and rows numbered 1 to 10, "
        "so every square has a name, such as C7.</p>"
        "<p>Each side hides five ships in its own sea: a Carrier five squares long, a Cruiser of four, a "
        "Frigate and a Submarine of three each, and a Patrol Boat of two. A ship lies across or down, never "
        "on a slant. Ships may touch but may not share a square.</p>"
        "<p>You place your ships first. Then you take turns calling a square in the other side's sea:</p>"
        "<ul>"
        "<li>A <b>miss</b> leaves a pale ring.</li>"
        "<li>A <b>hit</b> leaves a red cross.</li>"
        "<li>When every square of a ship is hit, it is <b>sunk</b>, and the ship is shown.</li>"
        "</ul>"
        "<p>The last shot on each sea is marked with gold corners, and the sentence under the seas says "
        "what it was. The list beside the seas shows which ships each side has lost.</p>"
        "<p>With <b>One Shot</b>, each turn is one shot. With <b>Salvo</b>, each side fires one shot a turn "
        "for every one of its own ships still afloat, so losing ships means fewer shots.</p>"
        "<p>The computer never looks at your hidden ships. It knows only where its own shots fell. On "
        "<b>Easy</b> it fires at random until it hits, then finishes that ship. On <b>Hard</b> it works out "
        "where the ships it has not sunk could still lie, and fires where most of them could be.</p>"

        "<h3>Controls</h3>"
        "<p><b>Placing your ships, with the mouse:</b></p>"
        "<ul>"
        "<li>Drag a ship to move it. A ship that will not fit shows red, and goes back if you let go.</li>"
        "<li>Click a ship to turn it. While dragging, a right click turns it.</li>"
        "<li><b>Start Battle</b> and <b>Place for Me</b> are on the computer's sea, and on the toolbar.</li>"
        "</ul>"
        "<p><b>Placing your ships, with the keyboard:</b></p>"
        "<ul>"
        "<li>The arrow keys move a frame. Space or Enter picks up the ship in the frame; the arrows then move "
        "it, and Space or Enter puts it down. Escape puts it back.</li>"
        "<li>R turns a ship. P places the fleet for you. B starts the battle.</li>"
        "</ul>"
        "<p><b>In battle:</b> click a square in the computer's sea to fire at it, or move the frame there "
        "with the arrow keys and press Space or Enter.</p>"
        "<p><b>On the toolbar:</b> <b>New Game</b> (Ctrl+N) lays two new fleets. <b>Easy</b> and <b>Hard</b> "
        "set the computer's aim, at any time. <b>One Shot</b> and <b>Salvo</b> take effect from the next "
        "game, or at once while you are still placing. Your choices are kept for next time, and a game "
        "left half way is there when you come back.</p>");
}

QString SeaBattleView::shipName(int index) const
{
    switch (index) {
    case 0: return tr("Carrier");
    case 1: return tr("Cruiser");
    case 2: return tr("Frigate");
    case 3: return tr("Submarine");
    default: return tr("Patrol Boat");
    }
}

QString SeaBattleView::squareName(Square s) const
{
    // A square's name is a letter and a number, as on paper; neither is a word.
    return QString(QChar(u'A' + s.col)) + QString::number(s.row + 1);
}

void SeaBattleView::newGame()
{
    cancelAnnouncements();
    ++m_generation;
    m_thinking = false;
    m_game = Game { seabattle::randomFleet(m_rng), seabattle::randomFleet(m_rng), m_salvoChosen };
    m_held = -1;
    m_mouseHeld = false;
    m_dragging = false;
    m_touched = false;
    m_finished = false;
    m_note.clear();
    m_cursor = { 0, 0 };
    m_ripple = 1.0;
    m_rippleTimer->stop();
    refresh();
}

void SeaBattleView::startBattle()
{
    if (m_game.phase() != Phase::Placing)
        return;
    putBack();
    m_game.start();
    m_note.clear();
    m_cursor = { kSize / 2, kSize / 2 };
    Sound::instance().play(QString::fromLatin1(Sound::kShipCall));
    refresh();
    advance();
}

void SeaBattleView::placeForMe()
{
    if (m_game.phase() != Phase::Placing)
        return;
    putBack();
    m_game.setFleet(seabattle::randomFleet(m_rng));
    m_touched = true;
    m_note.clear();
    refresh();
}

void SeaBattleView::putBack()
{
    m_held = -1;
    m_mouseHeld = false;
    m_dragging = false;
}

bool SeaBattleView::turnShip(int index, int about)
{
    const Ship s = m_game.waters(0).fleet()[std::size_t(index)];
    // About its stern first, then about the square it is held by.
    const Square held = s.square(about);
    Ship pivot = s.turned();
    pivot.row = pivot.across ? held.row : held.row - about;
    pivot.col = pivot.across ? held.col - about : held.col;
    for (const Ship& t : { s.turned(), pivot }) {
        if (m_game.placeShip(index, t)) {
            m_touched = true;
            m_note.clear();
            Sound::instance().play(QString::fromLatin1(Sound::kCardPlace));
            return true;
        }
    }
    m_note = tr("There is no room to turn the %1 there.").arg(shipName(index));
    return false;
}

void SeaBattleView::fireAt(Square at)
{
    if (m_game.phase() != Phase::Battle || m_game.toMove() != 0 || m_thinking || m_paused)
        return;
    if (m_game.fire(0, at.row, at.col) == Outcome::Refused) {
        m_note = tr("You have fired at %1 already. Pick another square.").arg(squareName(at));
        refresh();
        return;
    }
    afterShot(m_game.log().back());
    advance();
}

void SeaBattleView::afterShot(const ShotRecord& shot)
{
    m_note.clear();
    const char* sound = shot.outcome == Outcome::Miss ? Sound::kDiscPlace
        : shot.outcome == Outcome::Hit                 ? Sound::kShipHit
                                                       : Sound::kBoom;
    Sound::instance().play(QString::fromLatin1(sound));
    if (shot.outcome != Outcome::Miss || effects::motion(1.0) > 0.0) {
        m_ripple = 0.0;
        m_rippleTimer->start();
    }
    refresh();
}

void SeaBattleView::advance()
{
    if (m_paused || m_finished)
        return;
    if (m_game.phase() == Phase::Over) {
        finish(true);
        return;
    }
    if (m_game.phase() != Phase::Battle || m_game.toMove() != 1 || m_thinking)
        return;
    m_thinking = true;
    const quint64 generation = m_generation;
    QTimer::singleShot(kComputerPauseMs, this, [this, generation] {
        if (generation == m_generation && m_thinking)
            computerShot();
    });
    refresh();
}

void SeaBattleView::computerShot()
{
    m_thinking = false;
    if (m_paused || m_finished || m_game.phase() != Phase::Battle || m_game.toMove() != 1)
        return;
    const Square s = m_game.choose(1, m_level, m_rng);
    if (m_game.fire(1, s.row, s.col) == Outcome::Refused)
        return;
    afterShot(m_game.log().back());
    advance();
}

void SeaBattleView::finish(bool loud)
{
    m_finished = true;
    refresh();
    if (!loud)
        return;
    const bool won = m_game.winner() == 0;
    Sound::instance().play(QString::fromLatin1(won ? Sound::kWin : Sound::kLose));
    int shots = 0;
    int hits = 0;
    for (const ShotRecord& s : m_game.log()) {
        if (s.side != 0)
            continue;
        ++shots;
        if (s.outcome != Outcome::Miss)
            ++hits;
    }
    announceEndLater(kComputerPauseMs, tr("Game over"),
                     won ? tr("You sank the computer's whole fleet. You win!")
                         : tr("The computer sank your whole fleet."),
                     [shots, hits] { return tr("You fired %n shot(s), and %1 of them hit.", nullptr, shots).arg(hits); },
                     tr("Play Again"), [this] { newGame(); });
}

void SeaBattleView::stepRipple()
{
    m_ripple = std::min(1.0, m_ripple + double(kRippleTickMs) / kRippleMs);
    if (m_ripple >= 1.0)
        m_rippleTimer->stop();
    update();
}

void SeaBattleView::activate()
{
    m_paused = false;
    advance();
    refresh();
}

void SeaBattleView::deactivate()
{
    m_paused = true;
    ++m_generation;
    m_thinking = false;
    m_rippleTimer->stop();
    m_ripple = 1.0;
    putBack();
}

QString SeaBattleView::shotSentence() const
{
    if (!m_note.isEmpty())
        return m_note;
    if (m_game.phase() == Phase::Placing)
        return tr("Place your five ships in your sea, on the left.");
    if (m_game.log().empty())
        return tr("The battle begins. You fire first.");
    const ShotRecord& s = m_game.log().back();
    const QString at = squareName(s.at);
    if (s.side == 0) {
        switch (s.outcome) {
        case Outcome::Miss: return tr("You fired at %1: a miss.").arg(at);
        case Outcome::Hit: return tr("You fired at %1: a hit!").arg(at);
        case Outcome::Sunk: return tr("You fired at %1 and sank the computer's %2!").arg(at, shipName(s.ship));
        case Outcome::Refused: break;
        }
    } else {
        switch (s.outcome) {
        case Outcome::Miss: return tr("The computer fired at %1: a miss.").arg(at);
        case Outcome::Hit: return tr("The computer fired at %1: a hit on your %2.").arg(at, shipName(s.ship));
        case Outcome::Sunk: return tr("The computer fired at %1 and sank your %2.").arg(at, shipName(s.ship));
        case Outcome::Refused: break;
        }
    }
    return {};
}

QString SeaBattleView::promptSentence() const
{
    switch (m_game.phase()) {
    case Phase::Placing:
        if (m_held >= 0 && !m_mouseHeld)
            return tr("Move the %1 with the arrow keys. R turns it, Space puts it down.").arg(shipName(m_held));
        return tr("Drag a ship to move it, or click it to turn it. Then press Start Battle.");
    case Phase::Battle:
        if (m_game.toMove() == 1)
            return tr("The computer is taking aim…");
        if (m_game.salvo())
            return tr("Your turn: %n shot(s) left. Pick a square in the computer's sea.", nullptr,
                      m_game.shotsLeft());
        return tr("Your turn: pick a square in the computer's sea.");
    case Phase::Over:
        return m_game.winner() == 0 ? tr("You win! New Game plays again.")
                                    : tr("The computer wins. New Game plays again.");
    }
    return {};
}

void SeaBattleView::refresh()
{
    const bool placing = m_game.phase() == Phase::Placing;
    m_startAction->setEnabled(placing);
    m_placeAction->setEnabled(placing);
    update();
    Q_EMIT statusChanged(shotSentence() + QStringLiteral("   ") + promptSentence());
}

SeaBattleView::Layout SeaBattleView::layout() const
{
    const bool legible = Legibility::instance().enabled();
    const double column = legible ? 7.2 : 6.2;
    const double message = legible ? 2.6 : 2.2;
    const double across = 2 * kMargin + 2 * (kLabels + kSize) + kBetween + kColumnGap + column;
    const double down = 2 * kMargin + kTitle + kLabels + kSize + 0.35 + message;
    Layout l;
    l.cell = std::max(4.0, std::floor(std::min(width() / across, height() / down)));
    const double c = l.cell;
    const double x0 = (width() - across * c) / 2.0 + kMargin * c;
    const double y0 = (height() - down * c) / 2.0 + kMargin * c;
    for (int side = 0; side < 2; ++side) {
        const double left = x0 + side * (kLabels + kSize + kBetween) * c;
        l.title[side] = QRectF(left, y0, (kLabels + kSize) * c, kTitle * c);
        l.grid[side] = QRectF(left + kLabels * c, y0 + (kTitle + kLabels) * c, kSize * c, kSize * c);
    }
    l.column = QRectF(l.grid[1].right() + kColumnGap * c, y0, column * c, (kTitle + kLabels + kSize) * c);
    l.message = QRectF(l.title[0].left(), l.grid[0].bottom() + 0.35 * c, l.column.right() - l.title[0].left(),
                       message * c);
    const QPointF centre = l.grid[1].center();
    l.startButton = QRectF(centre.x() - 3.2 * c, centre.y() - 1.5 * c, 6.4 * c, 1.3 * c);
    l.placeButton = l.startButton.translated(0, 1.8 * c);
    return l;
}

std::optional<Square> SeaBattleView::squareAt(int side, QPointF pos) const
{
    const Layout l = layout();
    const QRectF& g = l.grid[side];
    if (!g.contains(pos))
        return std::nullopt;
    const int col = std::clamp(int((pos.x() - g.left()) / l.cell), 0, kSize - 1);
    const int row = std::clamp(int((pos.y() - g.top()) / l.cell), 0, kSize - 1);
    return Square { row, col };
}

void SeaBattleView::mousePressEvent(QMouseEvent* event)
{
    const QPointF pos = event->position();
    if (m_game.phase() == Phase::Placing) {
        if (event->button() == Qt::RightButton && m_mouseHeld) {
            const Square grip = m_heldNow.square(m_grip);
            m_heldNow = m_heldNow.turned();
            m_heldNow.row = m_heldNow.across ? grip.row : grip.row - m_grip;
            m_heldNow.col = m_heldNow.across ? grip.col - m_grip : grip.col;
            m_dragging = true;
            update();
            return;
        }
        if (event->button() != Qt::LeftButton)
            return;
        const Layout l = layout();
        if (l.startButton.contains(pos)) {
            startBattle();
            return;
        }
        if (l.placeButton.contains(pos)) {
            placeForMe();
            return;
        }
        putBack();
        const std::optional<Square> at = squareAt(0, pos);
        if (!at)
            return;
        m_cursor = *at;
        const int ship = seabattle::shipAt(m_game.waters(0).fleet(), at->row, at->col);
        if (ship < 0) {
            update();
            return;
        }
        const Ship& s = m_game.waters(0).fleet()[std::size_t(ship)];
        m_held = ship;
        m_heldFrom = s;
        m_heldNow = s;
        m_grip = s.across ? at->col - s.col : at->row - s.row;
        m_pressAt = pos;
        m_mouseHeld = true;
        m_dragging = false;
        update();
        return;
    }
    if (event->button() != Qt::LeftButton)
        return;
    if (event->type() == QEvent::MouseButtonDblClick && m_game.log().empty() && layout().startButton.contains(pos))
        return;
    if (const std::optional<Square> at = squareAt(1, pos)) {
        m_cursor = *at;
        fireAt(*at);
    }
}

void SeaBattleView::mouseMoveEvent(QMouseEvent* event)
{
    if (!m_mouseHeld)
        return;
    const Layout l = layout();
    const QPointF pos = event->position();
    if (!m_dragging && QLineF(pos, m_pressAt).length() < l.cell * 0.25)
        return;
    m_dragging = true;
    const int col = int(std::floor((pos.x() - l.grid[0].left()) / l.cell));
    const int row = int(std::floor((pos.y() - l.grid[0].top()) / l.cell));
    m_heldNow.row = m_heldNow.across ? row : row - m_grip;
    m_heldNow.col = m_heldNow.across ? col - m_grip : col;
    update();
}

void SeaBattleView::mouseReleaseEvent(QMouseEvent* event)
{
    if (!m_mouseHeld || event->button() != Qt::LeftButton)
        return;
    const int index = m_held;
    const bool dragged = m_dragging;
    const Ship to = m_heldNow;
    putBack();
    if (!dragged) {
        turnShip(index, m_grip);
    } else if (to == m_heldFrom) {
        // Put down where it was.
    } else if (m_game.placeShip(index, to)) {
        m_touched = true;
        m_note.clear();
        Sound::instance().play(QString::fromLatin1(Sound::kCardPlace));
    } else {
        m_note = tr("There is no room for the %1 there.").arg(shipName(index));
    }
    refresh();
}

void SeaBattleView::keyPressEvent(QKeyEvent* event)
{
    const int key = event->key();
    int dr = 0;
    int dc = 0;
    switch (key) {
    case Qt::Key_Left: dc = -1; break;
    case Qt::Key_Right: dc = 1; break;
    case Qt::Key_Up: dr = -1; break;
    case Qt::Key_Down: dr = 1; break;
    default: break;
    }
    const bool placing = m_game.phase() == Phase::Placing;
    if (dr != 0 || dc != 0) {
        if (placing && m_held >= 0 && !m_mouseHeld) {
            Ship moved = m_heldNow;
            moved.row += dr;
            moved.col += dc;
            if (moved.insideTheGrid())
                m_heldNow = moved;
            m_cursor = m_heldNow.square(m_grip);
        } else {
            m_cursor.row = std::clamp(m_cursor.row + dr, 0, kSize - 1);
            m_cursor.col = std::clamp(m_cursor.col + dc, 0, kSize - 1);
        }
        refresh();
        return;
    }
    if (!placing) {
        if (key == Qt::Key_Space || key == Qt::Key_Return || key == Qt::Key_Enter) {
            fireAt(m_cursor);
            return;
        }
        GameView::keyPressEvent(event);
        return;
    }
    const bool keyHeld = m_held >= 0 && !m_mouseHeld;
    switch (key) {
    case Qt::Key_Space:
    case Qt::Key_Return:
    case Qt::Key_Enter:
        if (keyHeld) {
            if (m_heldNow == m_heldFrom || m_game.placeShip(m_held, m_heldNow)) {
                if (!(m_heldNow == m_heldFrom)) {
                    m_touched = true;
                    Sound::instance().play(QString::fromLatin1(Sound::kCardPlace));
                }
                m_note.clear();
                putBack();
            } else {
                m_note = tr("There is no room for the %1 there.").arg(shipName(m_held));
            }
        } else {
            const int ship = seabattle::shipAt(m_game.waters(0).fleet(), m_cursor.row, m_cursor.col);
            if (ship >= 0) {
                const Ship& s = m_game.waters(0).fleet()[std::size_t(ship)];
                m_held = ship;
                m_heldFrom = s;
                m_heldNow = s;
                m_grip = s.across ? m_cursor.col - s.col : m_cursor.row - s.row;
                m_note.clear();
            }
        }
        refresh();
        return;
    case Qt::Key_R:
        if (keyHeld) {
            const Square grip = m_heldNow.square(m_grip);
            Ship t = m_heldNow.turned();
            t.row = t.across ? grip.row : grip.row - m_grip;
            t.col = t.across ? grip.col - m_grip : grip.col;
            // Kept inside the sea, slid back from an edge.
            t.row = std::clamp(t.row, 0, kSize - (t.across ? 1 : t.length));
            t.col = std::clamp(t.col, 0, kSize - (t.across ? t.length : 1));
            m_heldNow = t;
            m_grip = std::clamp(t.across ? grip.col - t.col : grip.row - t.row, 0, t.length - 1);
            m_cursor = m_heldNow.square(m_grip);
        } else {
            const int ship = seabattle::shipAt(m_game.waters(0).fleet(), m_cursor.row, m_cursor.col);
            if (ship >= 0) {
                const Ship& s = m_game.waters(0).fleet()[std::size_t(ship)];
                turnShip(ship, s.across ? m_cursor.col - s.col : m_cursor.row - s.row);
            }
        }
        refresh();
        return;
    case Qt::Key_Escape:
        putBack();
        refresh();
        return;
    case Qt::Key_P:
        placeForMe();
        return;
    case Qt::Key_B:
        startBattle();
        return;
    default:
        GameView::keyPressEvent(event);
    }
}

// ---- painting ----

void SeaBattleView::paintShip(QPainter& p, const QRectF& grid, double cell, const Ship& ship, bool sunk,
                              QColor tint) const
{
    const double length = ship.length * cell;
    p.save();
    p.translate(grid.left() + ship.col * cell, grid.top() + ship.row * cell);
    if (!ship.across) {
        // Drawn lying across, then turned to lie down the sea, bow at the foot.
        p.translate(cell, 0);
        p.rotate(90);
    }
    const double inset = cell * 0.14;
    const double top = inset;
    const double bottom = cell - inset;
    const double mid = cell / 2.0;
    const double stern = inset;
    const double bow = length - inset * 0.6;
    QPainterPath hull;
    hull.moveTo(stern + cell * 0.12, top);
    hull.lineTo(bow - cell * 0.55, top);
    hull.quadTo(bow - cell * 0.12, top, bow, mid);
    hull.quadTo(bow - cell * 0.12, bottom, bow - cell * 0.55, bottom);
    hull.lineTo(stern + cell * 0.12, bottom);
    hull.quadTo(stern, bottom, stern, bottom - cell * 0.12);
    hull.lineTo(stern, top + cell * 0.12);
    hull.quadTo(stern, top, stern + cell * 0.12, top);

    QLinearGradient steel(0, top, 0, bottom);
    steel.setColorAt(0, sunk ? QColor(0x5a, 0x48, 0x42) : QColor(0xb4, 0xbe, 0xc8));
    steel.setColorAt(1, sunk ? QColor(0x2c, 0x21, 0x1e) : QColor(0x5a, 0x66, 0x72));
    p.setPen(QPen(QColor(0x12, 0x18, 0x1e), std::max(1.0, cell * 0.04)));
    p.setBrush(steel);
    p.drawPath(hull);

    // A deck line and the upper works: one block, two on the longer ships.
    p.setPen(QPen(sunk ? QColor(0x7a, 0x66, 0x5e) : QColor(0x86, 0x92, 0x9e), std::max(1.0, cell * 0.03)));
    p.drawLine(QPointF(stern + cell * 0.2, mid), QPointF(bow - cell * 0.45, mid));
    p.setPen(QPen(QColor(0x12, 0x18, 0x1e), std::max(1.0, cell * 0.03)));
    p.setBrush(sunk ? QColor(0x6b, 0x58, 0x50) : QColor(0xd8, 0xde, 0xe4));
    const double blockH = cell * 0.30;
    const double blockW = cell * std::min(1.1, 0.35 * ship.length);
    p.drawRoundedRect(QRectF(length * 0.42 - blockW / 2, mid - blockH / 2, blockW, blockH), cell * 0.06, cell * 0.06);
    if (ship.length >= 4)
        p.drawEllipse(QPointF(length * 0.42 + blockW / 2 + cell * 0.45, mid), cell * 0.12, cell * 0.12);
    if (tint.isValid()) {
        p.setPen(Qt::NoPen);
        p.setBrush(tint);
        p.drawPath(hull);
    }
    p.restore();
}

void SeaBattleView::paintWaters(QPainter& p, const Layout& l, int side) const
{
    const bool legible = Legibility::instance().enabled();
    const double c = l.cell;
    const QRectF& g = l.grid[side];
    const bool battle = m_game.phase() == Phase::Battle;
    // The sea the next shot lands in is framed in gold, and its title lit.
    const bool target = battle && m_game.toMove() == 1 - side;

    // The title.
    QString title = side == 0 ? tr("Your sea") : tr("The computer's sea");
    const QFont titleFont = boldPx(font(), fitPx(font(), title, l.title[side].width(), c * 0.62));
    p.setFont(titleFont);
    p.setPen(target ? Theme::kGold : Theme::kCaptionInk);
    p.drawText(l.title[side], Qt::AlignCenter, title);

    // Letters along the top and numbers down the side.
    const QFont coords = boldPx(font(), c * (legible ? 0.5 : 0.42));
    p.setFont(coords);
    p.setPen(Theme::kCaptionInk);
    for (int i = 0; i < kSize; ++i) {
        p.drawText(QRectF(g.left() + i * c, g.top() - kLabels * c, c, kLabels * c), Qt::AlignCenter,
                   QString(QChar(u'A' + i)));
        p.drawText(QRectF(g.left() - kLabels * c, g.top() + i * c, kLabels * c * 0.9, c),
                   Qt::AlignRight | Qt::AlignVCenter, QString::number(i + 1));
    }

    // The sea.
    p.setRenderHint(QPainter::Antialiasing, true);
    QLinearGradient sea(g.topLeft(), g.bottomLeft());
    sea.setColorAt(0, kSeaTop);
    sea.setColorAt(1, kSeaBottom);
    p.setPen(Qt::NoPen);
    p.setBrush(sea);
    p.drawRoundedRect(g, c * 0.08, c * 0.08);
    p.setPen(QPen(kSeaLine, std::max(1.0, c * 0.025)));
    for (int i = 1; i < kSize; ++i) {
        p.drawLine(QPointF(g.left() + i * c, g.top()), QPointF(g.left() + i * c, g.bottom()));
        p.drawLine(QPointF(g.left(), g.top() + i * c), QPointF(g.right(), g.top() + i * c));
    }
    p.setBrush(Qt::NoBrush);
    p.setPen(QPen(target ? Theme::kGold : QColor(0x0a, 0x1e, 0x30), std::max(2.0, c * (target ? 0.08 : 0.04))));
    p.drawRoundedRect(g, c * 0.08, c * 0.08);

    // The ships: all of yours; of the computer's, the sunk ones, and the rest
    // once the game is over.
    const seabattle::Waters& w = m_game.waters(side);
    for (int i = 0; i < kShips; ++i) {
        const bool sunk = w.sunk(i);
        if (side == 0 && i == m_held && m_dragging)
            continue;
        if (side == 0 && i == m_held && !m_mouseHeld)
            continue;
        if (side == 1 && !sunk && m_game.phase() != Phase::Over)
            continue;
        paintShip(p, g, c, w.fleet()[std::size_t(i)], sunk);
    }

    // The marks.
    const seabattle::Sightings& seen = w.seen();
    for (int r = 0; r < kSize; ++r) {
        for (int col = 0; col < kSize; ++col) {
            const Mark m = seen.at(r, col);
            if (m == Mark::Unknown)
                continue;
            const QRectF sq = squareRect(g, c, r, col);
            if (m == Mark::Miss) {
                p.setBrush(Qt::NoBrush);
                p.setPen(QPen(kMissInk, c * 0.075));
                p.drawEllipse(sq.center(), c * 0.22, c * 0.22);
                p.setPen(Qt::NoPen);
                p.setBrush(kMissInk);
                p.drawEllipse(sq.center(), c * 0.06, c * 0.06);
                continue;
            }
            if (m == Mark::Hit) {
                p.setPen(Qt::NoPen);
                p.setBrush(kHitWater);
                p.drawRect(sq.adjusted(1, 1, -1, -1));
            }
            const QRectF x = sq.adjusted(c * 0.24, c * 0.24, -c * 0.24, -c * 0.24);
            // A dark edge under the red, so the cross reads on a pale hull too.
            for (const QPen& pen : { QPen(kHitEdge, c * 0.2, Qt::SolidLine, Qt::RoundCap),
                                     QPen(kHitInk, c * 0.12, Qt::SolidLine, Qt::RoundCap) }) {
                p.setPen(pen);
                p.drawLine(x.topLeft(), x.bottomRight());
                p.drawLine(x.topRight(), x.bottomLeft());
            }
        }
    }

    // The ship being moved, red where it will not fit.
    if (side == 0 && m_held >= 0 && (m_dragging || !m_mouseHeld)) {
        const bool fits = seabattle::fits(w.fleet(), m_held, m_heldNow);
        paintShip(p, g, c, m_heldNow, false, fits ? QColor(0x60, 0xe0, 0x90, 70) : QColor(0xff, 0x30, 0x20, 140));
    }

    // The last shot on this sea: gold corners, and a ripple when it is new.
    const std::vector<ShotRecord>& log = m_game.log();
    for (auto it = log.rbegin(); it != log.rend(); ++it) {
        if (it->side != 1 - side)
            continue;
        const QRectF sq = squareRect(g, c, it->at.row, it->at.col).adjusted(-c * 0.04, -c * 0.04, c * 0.04, c * 0.04);
        const double arm = c * 0.3;
        p.setBrush(Qt::NoBrush);
        for (int pass = 0; pass < 2; ++pass) {
            p.setPen(QPen(pass == 0 ? QColor(0x10, 0x10, 0x10) : Theme::kGold, c * (pass == 0 ? 0.13 : 0.08),
                          Qt::SolidLine, Qt::SquareCap));
            const QPointF corners[4] = { sq.topLeft(), sq.topRight(), sq.bottomRight(), sq.bottomLeft() };
            for (int k = 0; k < 4; ++k) {
                const QPointF at = corners[k];
                const double sx = (k == 0 || k == 3) ? 1.0 : -1.0;
                const double sy = (k < 2) ? 1.0 : -1.0;
                p.drawLine(at, at + QPointF(sx * arm, 0));
                p.drawLine(at, at + QPointF(0, sy * arm));
            }
        }
        if (&*it == &log.back() && m_ripple < 1.0) {
            const double t = m_ripple;
            const QPointF centre = sq.center();
            if (it->outcome == Outcome::Miss) {
                for (int ring = 0; ring < 2; ++ring) {
                    const double k = std::clamp(t * 1.3 - ring * 0.3, 0.0, 1.0);
                    if (k <= 0.0 || k >= 1.0)
                        continue;
                    QColor ink = kMissInk;
                    ink.setAlphaF(float(0.8 * (1.0 - k)));
                    p.setPen(QPen(ink, c * 0.05));
                    p.drawEllipse(centre, c * (0.3 + 0.9 * k), c * (0.3 + 0.9 * k));
                }
            } else {
                const double radius = c * (0.4 + effects::motion(0.8 * t));
                QRadialGradient glow(centre, radius);
                QColor hot = kHitInk;
                hot.setAlphaF(float(effects::flash(0.85 * (1.0 - t))));
                glow.setColorAt(0, hot);
                hot.setAlpha(0);
                glow.setColorAt(1, hot);
                p.setPen(Qt::NoPen);
                p.setBrush(glow);
                p.drawEllipse(centre, radius, radius);
            }
        }
        break;
    }
}

void SeaBattleView::paintButton(QPainter& p, const QRectF& r, const QString& text, double cell) const
{
    p.setPen(QPen(Theme::kGold, std::max(2.0, cell * 0.05)));
    p.setBrush(Theme::kCaptionPlate);
    p.drawRoundedRect(r, r.height() * 0.25, r.height() * 0.25);
    p.setFont(boldPx(font(), fitPx(font(), text, r.width() * 0.85, r.height() * 0.48)));
    p.setPen(Theme::kCaptionInk);
    p.drawText(r, Qt::AlignCenter, text);
}

void SeaBattleView::paintColumn(QPainter& p, const Layout& l) const
{
    const QRectF& col = l.column;
    const double c = l.cell;
    const double pad = c * 0.25;
    p.setPen(QPen(Theme::kGold, std::max(1.5, c * 0.03)));
    p.setBrush(Theme::kCaptionPlate);
    p.drawRoundedRect(col, pad, pad);

    // Two headings, ten ships and three lines below them, counted as the
    // loops below step through them, with a little room under the last.
    const double rows = 2 * (1.25 + kShips + 0.35) + 3 + 0.3;
    const double row = (col.height() - 2 * pad) / rows;
    const double room = col.width() - 2 * pad;
    QStringList all { tr("Your fleet"), tr("The computer's fleet") };
    for (int i = 0; i < kShips; ++i)
        all << tr("%1 — sunk").arg(shipName(i));
    double px = row * 0.62;
    const double nameRoom = room - row * 0.45 * 5 - pad;
    for (const QString& s : all)
        px = std::min(px, fitPx(font(), s, s.contains(u'—') ? nameRoom : room, px));
    const QFont text = boldPx(font(), px);
    p.setFont(text);

    double y = col.top() + pad;
    for (int side = 0; side < 2; ++side) {
        p.setPen(Theme::kGold);
        p.drawText(QRectF(col.left() + pad, y, room, row * 1.2), Qt::AlignLeft | Qt::AlignVCenter, all[side]);
        y += row * 1.25;
        const seabattle::Waters& w = m_game.waters(side);
        for (int i = 0; i < kShips; ++i) {
            const bool sunk = w.sunk(i);
            const double sq = row * 0.45;
            const double top = y + (row - sq) / 2;
            for (int k = 0; k < seabattle::kLengths[std::size_t(i)]; ++k) {
                const QRectF box(col.left() + pad + k * sq, top, sq * 0.9, sq * 0.9);
                p.setPen(Qt::NoPen);
                p.setBrush(sunk ? QColor(0x4a, 0x3a, 0x34) : QColor(0x9a, 0xa6, 0xb2));
                p.drawRoundedRect(box, sq * 0.15, sq * 0.15);
            }
            if (sunk) {
                const QRectF strip(col.left() + pad, top, sq * seabattle::kLengths[std::size_t(i)], sq * 0.9);
                p.setPen(QPen(kHitInk, std::max(1.5, sq * 0.18), Qt::SolidLine, Qt::RoundCap));
                p.drawLine(strip.topLeft(), strip.bottomRight());
                p.drawLine(strip.bottomLeft(), strip.topRight());
            }
            p.setPen(sunk ? kSunkInk : Theme::kCaptionInk);
            p.drawText(QRectF(col.left() + pad + sq * 5 + pad, y, nameRoom, row), Qt::AlignLeft | Qt::AlignVCenter,
                       sunk ? tr("%1 — sunk").arg(shipName(i)) : shipName(i));
            y += row;
        }
        y += row * 0.35;
    }

    // How many shots each side has fired, and the way this game is played.
    int fired[2] = { 0, 0 };
    int hit[2] = { 0, 0 };
    for (const ShotRecord& s : m_game.log()) {
        ++fired[s.side];
        if (s.outcome != Outcome::Miss)
            ++hit[s.side];
    }
    const QStringList foot {
        tr("You: %1 shots, %2 hits").arg(fired[0]).arg(hit[0]),
        tr("Computer: %1 shots, %2 hits").arg(fired[1]).arg(hit[1]),
        tr("%1 · %2").arg(m_game.salvo() ? tr("Salvo") : tr("One shot a turn"),
                          m_level == seabattle::Level::Hard ? tr("Hard") : tr("Easy")),
    };
    double footPx = px;
    for (const QString& s : foot)
        footPx = std::min(footPx, fitPx(font(), s, room, footPx));
    p.setFont(boldPx(font(), footPx));
    p.setPen(Theme::kCaptionInk);
    for (const QString& s : foot) {
        p.drawText(QRectF(col.left() + pad, y, room, row), Qt::AlignLeft | Qt::AlignVCenter, s);
        y += row;
    }
}

void SeaBattleView::paintMessage(QPainter& p, const Layout& l) const
{
    const QRectF& m = l.message;
    const double c = l.cell;
    p.setPen(QPen(Theme::kGold, std::max(1.5, c * 0.03)));
    p.setBrush(Theme::kCaptionPlate);
    p.drawRoundedRect(m, c * 0.25, c * 0.25);
    const QString first = shotSentence();
    const QString second = promptSentence();
    const double room = m.width() - c;
    const double px = std::min(fitPx(font(), first, room, m.height() * 0.33), fitPx(font(), second, room, m.height() * 0.30));
    const QRectF top(m.left(), m.top() + m.height() * 0.08, m.width(), m.height() * 0.46);
    const QRectF bottom(m.left(), top.bottom(), m.width(), m.height() * 0.42);
    p.setFont(boldPx(font(), px * 1.08));
    p.setPen(Theme::kCaptionInk);
    p.drawText(top, Qt::AlignCenter, first);
    p.setFont(boldPx(font(), px));
    p.setPen(Theme::kGold);
    p.drawText(bottom, Qt::AlignCenter, second);
}

void SeaBattleView::paintEvent(QPaintEvent*)
{
    QPainter p(this);
    Theme::paintFelt(p, QRectF(rect()), Theme::kFeltBlueTop, Theme::kFeltBlueBottom);
    p.setRenderHint(QPainter::Antialiasing, true);
    p.setRenderHint(QPainter::TextAntialiasing, true);
    const Layout l = layout();
    paintWaters(p, l, 0);
    paintWaters(p, l, 1);
    if (m_game.phase() == Phase::Placing) {
        // The computer's fleet is hidden; the two buttons stand on its sea.
        paintButton(p, l.startButton, tr("Start Battle"), l.cell);
        paintButton(p, l.placeButton, tr("Place for Me"), l.cell);
    }
    paintColumn(p, l);
    paintMessage(p, l);
    if (keyboardCursorShown() && !(m_held >= 0 && !m_mouseHeld && m_game.phase() == Phase::Placing)) {
        const int side = m_game.phase() == Phase::Placing ? 0 : 1;
        Theme::paintCellCursor(p, squareRect(l.grid[side], l.cell, m_cursor.row, m_cursor.col),
                               Legibility::instance().enabled());
    }
}

// ---- saving ----

QByteArray SeaBattleView::saveState() const
{
    if (m_finished || m_game.phase() == Phase::Over || (m_game.phase() == Phase::Placing && !m_touched))
        return {};
    QByteArray blob;
    QDataStream out(&blob, QIODevice::WriteOnly);
    out.setVersion(QDataStream::Qt_6_0);
    out << kViewVersion << qint8(m_cursor.row) << qint8(m_cursor.col) << m_game.save();
    return blob;
}

bool SeaBattleView::restoreState(const QByteArray& blob)
{
    QDataStream in(blob);
    in.setVersion(QDataStream::Qt_6_0);
    quint32 version = 0;
    qint8 row = 0;
    qint8 col = 0;
    QByteArray game;
    in >> version >> row >> col >> game;
    if (in.status() != QDataStream::Ok || version != kViewVersion || !seabattle::inBounds(row, col) || !in.atEnd())
        return false;
    std::optional<Game> loaded = Game::load(game);
    if (!loaded || loaded->phase() == Phase::Over)
        return false;
    ++m_generation;
    m_thinking = false;
    putBack();
    m_game = *loaded;
    m_cursor = { row, col };
    m_touched = true;
    m_finished = false;
    m_note.clear();
    m_ripple = 1.0;
    m_rippleTimer->stop();
    refresh();
    advance();
    return true;
}

bool SeaBattleView::advanceForShot(int turns)
{
    ++m_generation;
    m_thinking = false;
    putBack();
    if (m_game.phase() == Phase::Placing && turns > 0)
        m_game.start();
    for (int i = 0; i < turns && m_game.phase() == Phase::Battle; ++i) {
        const int side = m_game.toMove();
        const Square s = m_game.choose(side, side == 0 ? seabattle::Level::Easy : m_level, m_rng);
        m_game.fire(side, s.row, s.col);
    }
    m_ripple = 1.0;
    m_rippleTimer->stop();
    m_note.clear();
    if (m_game.phase() == Phase::Over)
        m_finished = true;
    refresh();
    return true;
}
