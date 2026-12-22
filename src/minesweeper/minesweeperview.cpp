#include "minesweeperview.h"

#include "legibility.h"
#include "minesolver.h"
#include "scores.h"
#include "sound.h"
#include "theme.h"
#include <QActionGroup>
#include <QDataStream>
#include <QPushButton>
#include <QKeyEvent>
#include <QMouseEvent>
#include <QSettings>
#include <QLinearGradient>
#include <QPainter>
#include <QPainterPath>
#include <QTimer>

#include <algorithm>
#include <cmath>
#include <numbers>

namespace {

// Classic Minesweeper number colours — players read the board by colour as
// much as by digit, so these are worth matching.
const QColor kNumberColours[9] = {
    QColor(0, 0, 0, 0),
    QColor(0x5c, 0x9d, 0xff), QColor(0x5c, 0xc9, 0x60), QColor(0xf2, 0x6b, 0x6b),
    QColor(0x9b, 0x79, 0xdb), QColor(0xff, 0xa7, 0x2b), QColor(0x35, 0xd0, 0xe0),
    QColor(0xff, 0x6f, 0xa5), QColor(0xd0, 0xd6, 0xdc),
};

// Blob version 2 adds the keyboard cursor (GHUB-0168). A version 1 save still
// restores and leaves the cursor where a fresh field puts it -- the corpus in
// tests/saves/ is version 1, and this is what keeps it readable. Version 3 adds
// whether the board is a no-guess one (GHUB-0446); an older save is not.
constexpr quint32 kBlobVersion = 3;

constexpr QColor kCovered { 0x6b, 0x74, 0x7d };
constexpr QColor kCoveredEdge { 0x92, 0x9d, 0xa7 };
constexpr QColor kDug { 0x33, 0x38, 0x3d };
constexpr QColor kBezel { 0x22, 0x26, 0x2a };

const MinesweeperView::Level kLevels[] = {
    { QT_TRANSLATE_NOOP("MinesweeperView", "Beginner"), 9, 9, 10 },
    { QT_TRANSLATE_NOOP("MinesweeperView", "Intermediate"), 16, 16, 40 },
    { QT_TRANSLATE_NOOP("MinesweeperView", "Expert"), 30, 16, 99 },
};

} // namespace

MinesweeperView::MinesweeperView(QWidget* parent)
    : GameView(parent)
{
    setMinimumSize(MinesweeperView::minimumSizeHint());
    setMouseTracking(false);
    // GHUB-0168. Without this the field takes no keys at all: HubWindow::openGame
    // already calls setFocus() on every view, and setFocus() does nothing under
    // the default Qt::NoFocus policy.
    setFocusPolicy(Qt::StrongFocus);

    m_tick = new QTimer(this);
    m_tick->setInterval(500);
    connect(m_tick, &QTimer::timeout, this, &MinesweeperView::refresh);

    // Read before buildActions(), which ticks the level actions against
    // m_level. A saved game carries its own level, but saveState() returns
    // nothing for a field that has been won, lost or never dug into — so
    // without this the difficulty falls back to the default the moment a game
    // finishes, and the player re-picks Expert every session.
    //
    // Clamped rather than trusted: the store is a file the game does not own,
    // and an out-of-range index reads kLevels past its end.
    m_level = std::clamp(QSettings().value(QStringLiteral("minesweeper/level"), m_level).toInt(),
                         0, int(std::size(kLevels)) - 1);

    m_noGuess = QSettings().value(QStringLiteral("minesweeper/noGuess"), false).toBool();

    buildActions();
    newGame(m_level);
}

void MinesweeperView::buildActions()
{
    auto* newAction = new QAction(tr("New Game"), this);
    newAction->setShortcut(QKeySequence::New);
    connect(newAction, &QAction::triggered, this, [this] { newGame(m_level); });
    m_actions.append(newAction);

    m_pauseAction = new QAction(tr("Pause"), this);
    m_pauseAction->setCheckable(true);
    m_pauseAction->setShortcut(Qt::Key_P);
    connect(m_pauseAction, &QAction::toggled, this, [this](bool on) {
        if (on == m_clock.paused())
            return;
        m_clock.setPaused(on);
        m_hint.clear();
        if (on)
            m_tick->stop();
        else if (m_clock.started())
            m_tick->start();
        update();
        refresh();
    });
    m_actions.append(m_pauseAction);

    // H, as in the other games.
    auto* hint = new QAction(tr("Hint"), this);
    hint->setToolTip(tr("Show a square that is certain: which numbers to read, then the square, then why (H)"));
    connect(hint, &QAction::triggered, this, &MinesweeperView::showHint);
    m_actions.append(hint);

    m_noGuessAction = new QAction(tr("No-Guess Boards"), this);
    m_noGuessAction->setCheckable(true);
    m_noGuessAction->setChecked(m_noGuess);
    m_noGuessAction->setToolTip(tr("Every new field can be cleared by thinking alone, with no guess"));
    connect(m_noGuessAction, &QAction::toggled, this, &MinesweeperView::setNoGuess);
    m_actions.append(m_noGuessAction);

    auto* separator = new QAction(this);
    separator->setSeparator(true);
    m_actions.append(separator);

    m_levelGroup = new QActionGroup(this);
    m_levelGroup->setExclusive(true);
    for (int i = 0; i < int(std::size(kLevels)); ++i) {
        auto* a = new QAction(tr(kLevels[i].name), this);
        a->setCheckable(true);
        a->setChecked(i == m_level);
        m_levelGroup->addAction(a);
        connect(a, &QAction::triggered, this, [this, i] { newGame(i); });
        m_actions.append(a);
    }
}

// GHUB-0016. The rules as Minefield enforces them and the controls as
// mousePressEvent, keyPressEvent and buildActions take them.
QString MinesweeperView::rulesText() const
{
    return tr(
        "<h3>The aim</h3>"
        "<p>Uncover every square that has no mine under it, without ever "
        "uncovering a mine.</p>"

        "<h3>How it plays</h3>"
        "<p>The field is a grid of covered squares. Some of them hide mines. There "
        "are three sizes:</p>"
        "<ul>"
        "<li><b>Beginner</b>: 9 by 9 squares, with 10 mines.</li>"
        "<li><b>Intermediate</b>: 16 by 16 squares, with 40 mines.</li>"
        "<li><b>Expert</b>: 30 squares wide and 16 high, with 99 mines.</li>"
        "</ul>"
        "<p>Uncovering a square is called digging. Your first dig is always safe. "
        "The mines are only laid after it, and never on that square or the eight "
        "around it, so the first dig opens a clear patch.</p>"
        "<p>A dug square shows a number. The number says how many of the eight "
        "squares touching it hide a mine. A square with no number has no mines "
        "around it, so the game digs all its neighbours for you, and keeps "
        "spreading.</p>"
        "<p>Put a flag on a square you think hides a mine. A flagged square cannot "
        "be dug until you take the flag off. The mines-left figure is the number "
        "of mines minus the number of flags. It trusts your flags, so a wrong flag "
        "makes it wrong too.</p>"
        "<p>There is a shortcut. Dig on a number that already has that many flags "
        "around it, and every other square around it is dug at once. If one of "
        "those flags is wrong, this can uncover a mine.</p>"
        "<p>You win when every safe square is dug. Dig a mine and you lose. All "
        "the mines are then shown.</p>"
        "<p>The clock starts with your first dig. Your best time is kept for each "
        "size. The size you last chose is remembered next time.</p>"
        "<p>On most fields you sometimes have to guess. Turn on <b>No-Guess "
        "Boards</b> and every new field can be cleared by thinking alone, "
        "from your first dig to the last square. The number of mines stays the "
        "same. Best times on those fields are kept apart from the others.</p>"

        "<h3>Controls</h3>"
        "<p><b>With the mouse:</b></p>"
        "<ul>"
        "<li>Left-click a covered square to dig it.</li>"
        "<li>Right-click a covered square to put a flag on it, or take the flag "
        "off.</li>"
        "<li>Left-click or middle-click a dug number to use the shortcut.</li>"
        "</ul>"
        "<p><b>With the keyboard:</b></p>"
        "<ul>"
        "<li>The arrow keys move a frame from square to square. The frame shows "
        "once you press a key, and hides again when you click.</li>"
        "<li>Space or Enter digs the square inside the frame. On a dug number it "
        "uses the shortcut.</li>"
        "<li>F puts a flag on the square inside the frame, or takes it off.</li>"
        "</ul>"
        "<p><b>On the toolbar:</b></p>"
        "<ul>"
        "<li><b>New Game</b> (Ctrl+N) starts a fresh field of the same size.</li>"
        "<li><b>Pause</b> (P) stops the clock and covers the field. Press it again "
        "to carry on.</li>"
        "<li><b>Hint</b> (H) helps a little at a time. The first press puts a ring "
        "round the numbers to read, the second shows a square they settle, with a "
        "tick if it is safe or a cross if it is a mine, and the third says why. It "
        "reads only the numbers you can see. Hints are counted and cost "
        "nothing.</li>"
        "<li><b>No-Guess Boards</b> is on or off for every new field, and the "
        "choice is kept.</li>"
        "<li><b>Beginner</b>, <b>Intermediate</b> and <b>Expert</b> choose the "
        "size. Choosing one starts a new field straight away.</li>"
        "</ul>");
}

void MinesweeperView::newGame(int levelIndex)
{
    m_level = std::clamp(levelIndex, 0, int(std::size(kLevels)) - 1);
    // Every explicit choice of difficulty routes through here, so this is where
    // it is remembered. restoreState() sets m_level directly and deliberately
    // does not write: resuming a saved game should not re-point the preference.
    QSettings().setValue(QStringLiteral("minesweeper/level"), m_level);
    const Level& l = kLevels[m_level];
    m_settle.clear();
    m_field = std::make_unique<Minefield>(l.width, l.height, l.mines);
    m_field->askNoGuess(m_noGuess, m_noGuessTries);
    m_hint.clear();
    m_hintsUsed = 0;
    // The levels are different sizes, so a cursor left where Expert had it
    // would sit off the edge of Beginner's board.
    m_cursorRow = std::clamp(m_cursorRow, 0, l.height - 1);
    m_cursorCol = std::clamp(m_cursorCol, 0, l.width - 1);
    m_clock.reset();
    m_announced = false;
    if (m_pauseAction != nullptr)
        m_pauseAction->setChecked(false);
    m_tick->stop();
    update();
    refresh();
}

void MinesweeperView::activate()
{
    // Pick the clock up where it was left rather than where it would have got
    // to on its own while another game was on screen.
    if (m_clock.suspended()) {
        m_clock.resume();
        if (m_clock.started() && !m_clock.paused())
            m_tick->start();
    }
    refresh();
}

void MinesweeperView::deactivate()
{
    m_hint.clear();
    m_settle.clear();
    m_clock.suspend();
    m_tick->stop();
}

double MinesweeperView::cellSize() const
{
    if (!m_field)
        return 0;
    // One square size for the whole grid, so cells stay square at any window
    // shape; the grid is then centred in whatever space is left.
    // The caption's strip comes off the height before the cells are sized, so
    // the sentence sits under the field rather than over the bottom row.
    const double byWidth = (width() - 24.0) / m_field->width();
    const double byHeight = (height() - 24.0 - captionBand(QRectF(rect()))) / m_field->height();
    return std::max(8.0, std::floor(std::min(byWidth, byHeight)));
}

QRect MinesweeperView::fieldRect() const
{
    if (!m_field)
        return {};
    const double cell = cellSize();
    const int w = int(cell * m_field->width());
    const int h = int(cell * m_field->height());
    const int band = int(captionBand(QRectF(rect())));
    return { (width() - w) / 2, (height() - band - h) / 2, w, h };
}

bool MinesweeperView::cellAt(QPointF pos, int& row, int& col) const
{
    if (!m_field)
        return false;
    const QRect r = fieldRect();
    if (!r.contains(pos.toPoint()))
        return false;
    const double cell = cellSize();
    col = int((pos.x() - r.x()) / cell);
    row = int((pos.y() - r.y()) / cell);
    return m_field->inBounds(row, col);
}

void MinesweeperView::refresh()
{
    if (!m_field)
        return;

    // Every move that can end the field refreshes straight after it, so this
    // banks the time the game ended on, whichever input ended it.
    if (!m_clock.stopped() && m_field->state() != Minefield::State::Playing)
        m_clock.stop();

    const int seconds = int(elapsedMs() / 1000);
    QString state;
    switch (m_field->state()) {
    case Minefield::State::Playing:
        state = m_clock.paused() ? tr("Paused — the clock is stopped.")
            : m_clock.started() ? tr("Digging…")
                         : tr("Click anywhere to start.");
        break;
    case Minefield::State::Won:
        state = tr("Field cleared!");
        break;
    case Minefield::State::Lost:
        state = tr("Boom.");
        break;
    }

    QString line = tr("%1   Mines left %2   Time %3s")
                       .arg(state)
                       .arg(m_field->minesRemaining())
                       .arg(seconds);
    if (Scores::instance().has(bestTimeKey()))
        line = tr("%1   Best %2s").arg(line).arg(Scores::instance().best(bestTimeKey()));
    if (m_field->minesPlaced() ? m_field->noGuess() : m_field->noGuessAsked())
        line = tr("%1   No-guess board").arg(line);
    if (m_hintsUsed > 0)
        line = tr("%1   Hints %2").arg(line).arg(m_hintsUsed);
    Q_EMIT statusChanged(line);

    if (m_field->state() != Minefield::State::Playing) {
        m_tick->stop();
        if (!m_announced) {
            m_announced = true;
            if (m_field->state() == Minefield::State::Won)
                m_settle.glint(kWholeField, 0.0, 2.0 * Settle::kGlintSeconds);
            announceEnd(seconds);
        }
    }
}

// The end of the game, once: its sound, the best time, and the dialog.
void MinesweeperView::announceEnd(int seconds)
{
    const bool won = m_field->state() == Minefield::State::Won;
    Sound::instance().play(won ? Sound::kWin : Sound::kBoom);
    const bool newBest =
        won && Scores::instance().recordLow(bestTimeKey(), seconds);
    // Queued so the final board paints before the dialog covers it.
    announceEndLater(
        won ? 250 : 600, won ? tr("Cleared") : tr("Boom"),
        won ? tr("You cleared the field!") : tr("You hit a mine."),
        [this, won, seconds, newBest]() -> QString {
            if (!won)
                return {};
            const int record = Scores::instance().best(bestTimeKey(), seconds);
            return newBest ? tr("Time: %n seconds — a new best!", nullptr, seconds)
                           : tr("Time: %n seconds.   Best: %1.", nullptr, seconds).arg(record);
        },
        tr("Play Again"), [this] { newGame(m_level); });
}

void MinesweeperView::paintEvent(QPaintEvent*)
{
    QPainter p(this);
    p.setRenderHint(QPainter::Antialiasing, true);
    p.fillRect(rect(), palette().window());

    if (!m_field)
        return;

    const QRect r = fieldRect();
    const double cell = cellSize();

    p.fillRect(r.adjusted(-6, -6, 6, 6), kBezel);

    // Paused covers the field. A stopped clock over a board you can still study
    // is not a pause, it is free thinking time.
    if (m_clock.paused()) {
        p.fillRect(r, kCovered.darker(150));
        QFont f = font();
        f.setBold(true);
        f.setPointSizeF(std::max(11.0, r.width() * 0.045));
        p.setFont(f);
        p.setPen(QColor(0xd0, 0xd6, 0xdc));
        p.drawText(r, Qt::AlignCenter, tr("Paused\nPress Pause again to carry on"));
        return;
    }

    QFont numberFont = font();
    numberFont.setBold(true);
    // The neighbour count is the only thing on this board that has to be read
    // rather than seen, and at 0.46 of a cell it is the smallest ink in the
    // collection after Sudoku's pencil marks.
    numberFont.setPointSizeF(
        std::max(7.0, cell * (Legibility::instance().enabled() ? 0.58 : 0.46)));

    for (int row = 0; row < m_field->height(); ++row) {
        for (int col = 0; col < m_field->width(); ++col) {
            const Minefield::Square& s = m_field->at(row, col);
            const QRectF c(r.x() + col * cell, r.y() + row * cell, cell, cell);
            const QRectF inner = c.adjusted(1, 1, -1, -1);
            const QRectF settled = m_settle.settled(c, row * m_field->width() + col);

            if (!s.revealed) {
                QLinearGradient tile(inner.topLeft(), inner.bottomRight());
                tile.setColorAt(0.0, kCovered.lighter(116));
                tile.setColorAt(1.0, kCovered.darker(112));
                p.fillRect(inner, tile);

                // A real bevel: bright along the top-left, dark along the
                // bottom-right, which is what makes the tile look raised.
                const double bevel = std::max(1.0, cell * 0.09);
                p.setPen(Qt::NoPen);
                p.setBrush(kCoveredEdge);
                p.drawPolygon(QPolygonF { inner.topLeft(), inner.topRight(),
                                          inner.topRight() - QPointF(bevel, -bevel),
                                          inner.topLeft() + QPointF(bevel, bevel),
                                          inner.bottomLeft() - QPointF(-bevel, bevel),
                                          inner.bottomLeft() });
                p.setBrush(QColor(0x39, 0x3f, 0x46));
                p.drawPolygon(QPolygonF { inner.bottomRight(), inner.bottomLeft(),
                                          inner.bottomLeft() + QPointF(bevel, -bevel),
                                          inner.bottomRight() - QPointF(bevel, bevel),
                                          inner.topRight() + QPointF(-bevel, bevel),
                                          inner.topRight() });

                if (s.flagged) {
                    const double size = settled.width();
                    const QPointF base(settled.center().x() - size * 0.02, settled.bottom() - size * 0.22);
                    p.setPen(QPen(QColor(0xd0, 0xd6, 0xdc), std::max(1.5, size * 0.07)));
                    p.drawLine(base, QPointF(base.x(), settled.top() + size * 0.20));
                    p.setPen(Qt::NoPen);
                    p.setBrush(QColor(0xe5, 0x3d, 0x3d));
                    const QPointF tip(base.x(), settled.top() + size * 0.20);
                    const QPolygonF flag { tip, tip + QPointF(size * 0.30, size * 0.13),
                                           tip + QPointF(0, size * 0.26) };
                    p.drawPolygon(flag);
                }
                continue;
            }

            QLinearGradient hole(inner.topLeft(), inner.bottomRight());
            hole.setColorAt(0.0, kDug.darker(118));
            hole.setColorAt(0.5, kDug);
            hole.setColorAt(1.0, kDug.lighter(108));
            p.fillRect(inner, hole);
            p.setPen(QPen(QColor(0x45, 0x4b, 0x52), 1));
            // drawRect fills with the current brush as well as outlining, and
            // the flag above leaves that brush red — without this every dug
            // square painted after the first flag came out red.
            p.setBrush(Qt::NoBrush);
            p.drawRect(inner);

            if (s.mine) {
                const QPointF centre = c.center();
                const double rad = cell * 0.20;
                const bool detonated = m_field->state() == Minefield::State::Lost;
                p.setPen(QPen(detonated ? QColor(0xff, 0x8a, 0x80) : QColor(0xcf, 0xd6, 0xe0),
                              std::max(1.0, cell * 0.06)));
                for (int i = 0; i < 4; ++i) {
                    const double a = i * std::numbers::pi / 4;
                    p.drawLine(centre - QPointF(std::cos(a), std::sin(a)) * rad * 1.7,
                               centre + QPointF(std::cos(a), std::sin(a)) * rad * 1.7);
                }
                p.setPen(Qt::NoPen);
                p.setBrush(detonated ? QColor(0xe5, 0x3d, 0x3d) : QColor(0xcf, 0xd6, 0xe0));
                p.drawEllipse(centre, rad, rad);
                continue;
            }

            if (s.neighbours > 0) {
                p.setFont(numberFont);
                p.setPen(kNumberColours[std::clamp(s.neighbours, 0, 8)]);
                // TextDontClip: drawText clips to the rect, and a digit whose
                // LINE box is taller than the cell loses its top otherwise —
                // which draws a worse number, not a bigger one.
                Settle::drawTextSettled(p, c, settled, Qt::AlignCenter | Qt::TextDontClip,
                                        QString::number(s.neighbours));
            }
        }
    }

    m_settle.paintGlints(p);

    const QSize grid(m_field->width(), m_field->height());
    const bool legible = Legibility::instance().enabled();
    m_hint.paintRings(p, QRectF(r), grid, legible);
    paintHintMarks(p, QRectF(r), cell);

    // The keyboard cursor, over the squares: it says where the next Space digs,
    // so nothing may sit on top of it. Nothing is drawn while the field is
    // covered -- the paused branch above has already returned.
    // Only once the keys are in use (GHUB-0219).
    if (keyboardCursorShown() && !m_hint.hidesCursor())
        Theme::paintCellCursor(p, QRectF(r.x() + m_cursorCol * cell, r.y() + m_cursorRow * cell,
                                         cell, cell),
                               legible);

    paintStatusCaption(p, QRectF(rect()));

    const QRectF surface(0, 0, width(), height() - captionBand(QRectF(rect())));
    // A number and a flag are read; an opened blank says a little.
    std::vector<int> worth;
    if (!m_hint.sentence().isEmpty())
        for (const Minefield::Square& s : m_field->squares())
            worth.push_back(s.flagged || (s.revealed && s.neighbours > 0) ? 3 : s.revealed ? 1 : 0);
    m_hint.paintSentence(p, BoardHint::besideBoard(QRectF(r).adjusted(-6, -6, 6, 6), surface), QRectF(r), grid,
                         surface, legible, worth);
}

QString MinesweeperView::bestTimeKey() const
{
    return Scores::minesweeperBestTime(m_level,
                                       m_field->minesPlaced() ? m_field->noGuess() : m_field->noGuessAsked());
}

void MinesweeperView::setNoGuess(bool on)
{
    m_noGuess = on;
    QSettings().setValue(QStringLiteral("minesweeper/noGuess"), on);
    if (m_field->minesPlaced())
        // The mines are down: this field stays what it is.
        m_hint.tell(on ? tr("Your next new game will be a no-guess board. This one stays as it is.")
                       : tr("Your next new game will be an ordinary board. This one stays as it is."));
    else
        m_field->askNoGuess(on, m_noGuessTries);
    refresh();
}

namespace {

// A hint in words. Each sentence says only what the solver proved.
BoardHint::Answer hintAnswer(const minesolver::Sight& sight, const std::vector<bool>& flagged)
{
    using minesolver::Why;
    const minesolver::Hint hint = minesolver::hintFor(sight, flagged);
    BoardHint::Answer a;
    const auto saysOnly = [&a](const QString& text) { a.whichText = a.whereText = a.whyText = text; };
    if (hint.nothingDug) {
        saysOnly(MinesweeperView::tr("Dig any square you like. The first dig is always safe."));
        return a;
    }
    if (hint.cell < 0) {
        saysOnly(hint.mustGuess
                     ? MinesweeperView::tr("Nothing is certain here. The numbers you can see do not settle any square, "
                                           "so you have to guess.")
                     : MinesweeperView::tr("I could not find a square that is certain here."));
        return a;
    }

    const auto at = [&sight](int cell) { return QRect(cell % sight.width, cell / sight.width, 1, 1); };
    const minesolver::Certain& step = hint.step;
    a.where = at(hint.cell);
    a.avoid = step.mine;
    for (const int cell : step.numbers)
        a.basis.push_back(at(cell));
    for (const int cell : hint.behind)
        a.behind.push_back(at(cell));
    for (const int cell : step.mines)
        a.warned.push_back(at(cell));

    const auto number = [&](std::size_t i) { return QString::number(sight.shown[std::size_t(step.numbers[i])]); };
    const bool one = step.numbers.size() == 1;
    const bool twins = step.numbers.size() == 2 && number(0) == number(1);
    switch (step.why) {
    case Why::AllMinesFound:
        a.whichText = MinesweeperView::tr("Count the mines that are left. Press Hint again to see what that settles.");
        break;
    case Why::EveryLayoutCounting:
        a.whichText = MinesweeperView::tr(
            "Count the mines that are left, and read the ringed numbers. Press Hint again to see what they settle.");
        break;
    default:
        if (one)
            a.whichText = MinesweeperView::tr("Look at the ringed %1. Press Hint again to see what it settles.").arg(number(0));
        else if (twins)
            a.whichText = MinesweeperView::tr("Compare the two ringed %1s. Press Hint again to see what they settle.").arg(number(0));
        else if (step.numbers.size() == 2)
            a.whichText = MinesweeperView::tr("Compare the ringed %1 and %2. Press Hint again to see what they settle.")
                              .arg(number(0), number(1));
        else
            a.whichText = MinesweeperView::tr("Read the ringed numbers together. Press Hint again to see what they settle.");
        break;
    }
    if (step.mine)
        a.whereText = MinesweeperView::tr("The square with the cross is a mine. Press Hint again to see why.");
    else if (flagged[std::size_t(hint.cell)])
        a.whereText = MinesweeperView::tr("The square with the tick is safe, so its flag is wrong. Press Hint again to see why.");
    else
        a.whereText = MinesweeperView::tr("The square with the tick is safe. Press Hint again to see why.");

    switch (step.why) {
    case Why::None:
        break;
    case Why::NumberFull:
        a.whyText = number(0) == QLatin1String("1")
            ? MinesweeperView::tr("The 1 has its mine already, at the cross, so every other square it touches is safe.")
            : MinesweeperView::tr("The %1 has all its %1 mines already, at the crosses, so every other square it touches is safe.").arg(number(0));
        break;
    case Why::NumberNeedsAll:
        a.whyText = number(0) == QLatin1String("1")
            ? MinesweeperView::tr("The 1 touches only one square that can be a mine, so that one is.")
            : MinesweeperView::tr("The %1 touches only %1 squares that can be mines, so all of them are.").arg(number(0));
        break;
    case Why::SharedSafe:
        a.whyText = twins
            ? MinesweeperView::tr("One ringed %1 shares every mine it still needs with the other. So the squares it does "
                                  "not share are safe.").arg(number(0))
            : MinesweeperView::tr("The %1 shares every mine it still needs with the %2. So the squares it does not share "
                                  "are safe.").arg(number(0), number(1));
        break;
    case Why::SharedMine:
        a.whyText = twins
            ? MinesweeperView::tr("One ringed %1 needs more mines than it can share with the other. So every square it "
                                  "does not share is a mine.").arg(number(0))
            : MinesweeperView::tr("The %1 needs more mines than it can share with the %2. So every square it does not "
                                  "share is a mine.").arg(number(0), number(1));
        break;
    case Why::AllMinesFound:
        a.whyText = MinesweeperView::tr("The numbers settle where every mine is, so all the other squares are safe.");
        break;
    case Why::EveryLayout:
        a.whyText = step.mine
            ? MinesweeperView::tr("However you lay mines round the ringed numbers, this square always holds one.")
            : MinesweeperView::tr("However you lay mines round the ringed numbers, this square never holds one.");
        break;
    case Why::EveryLayoutCounting:
        a.whyText = step.mine
            ? MinesweeperView::tr("Counting every mine on the board as well, no layout that fits leaves this square empty.")
            : MinesweeperView::tr("Counting every mine on the board as well, no layout that fits puts a mine on this square.");
        break;
    }
    if (!a.behind.empty())
        a.whyText = MinesweeperView::tr("%1 The finer rings are the numbers that settle the crosses.").arg(a.whyText);
    return a;
}

void paintMark(QPainter& p, const QPointF& c, double cell, bool cross)
{
    QPainterPath mark;
    if (cross) {
        mark.moveTo(c + QPointF(-0.2, -0.2) * cell);
        mark.lineTo(c + QPointF(0.2, 0.2) * cell);
        mark.moveTo(c + QPointF(0.2, -0.2) * cell);
        mark.lineTo(c + QPointF(-0.2, 0.2) * cell);
    } else {
        mark.moveTo(c + QPointF(-0.22, 0.02) * cell);
        mark.lineTo(c + QPointF(-0.06, 0.19) * cell);
        mark.lineTo(c + QPointF(0.23, -0.19) * cell);
    }
    p.save();
    p.setBrush(Qt::NoBrush);
    p.setPen(QPen(QColor(0x10, 0x14, 0x18), std::max(4.0, cell * 0.2), Qt::SolidLine, Qt::RoundCap, Qt::RoundJoin));
    p.drawPath(mark);
    p.setPen(QPen(cross ? QColor(0xff, 0x9b, 0x90) : QColor(0xa8, 0xf5, 0xb0), std::max(2.0, cell * 0.11),
                  Qt::SolidLine, Qt::RoundCap, Qt::RoundJoin));
    p.drawPath(mark);
    p.restore();
}

} // namespace

void MinesweeperView::showHint()
{
    if (!m_field || m_clock.paused() || m_field->state() != Minefield::State::Playing)
        return;
    std::vector<bool> flagged;
    flagged.reserve(m_field->squares().size());
    for (const Minefield::Square& s : m_field->squares())
        flagged.push_back(s.flagged);
    // The worker is given what the player can see, and no more.
    if (m_hint.press([sight = minesolver::Sight::of(*m_field), flagged] { return hintAnswer(sight, flagged); })) {
        ++m_hintsUsed;
        refresh();
    }
}

// The square a hint is about: a tick on a safe one, a cross on a mine, so the
// answer is a shape and not only a colour. Beside the reason, a cross on every
// mine it counts as well.
void MinesweeperView::paintHintMarks(QPainter& p, const QRectF& r, double cell) const
{
    if (m_hint.step() != BoardHint::Step::Where && m_hint.step() != BoardHint::Step::Why)
        return;
    const auto mark = [&](const QRect& at, bool cross) {
        paintMark(p, QPointF(r.x() + (at.x() + 0.5) * cell, r.y() + (at.y() + 0.5) * cell), cell, cross);
    };
    const BoardHint::Answer& answer = m_hint.answer();
    if (m_hint.step() == BoardHint::Step::Why)
        for (const QRect& at : answer.warned)
            mark(at, true);
    if (!answer.where.isEmpty())
        mark(answer.where, answer.avoid);
}

void MinesweeperView::mousePressEvent(QMouseEvent* event)
{
    if (!m_field || m_clock.paused() || m_field->state() != Minefield::State::Playing)
        return;

    // On a field that fills the window the hint's words lie over some squares.
    // A click on them puts the words away; it never digs a square unseen.
    if (m_hint.step() != BoardHint::Step::Off && m_hint.plate().contains(event->position())) {
        m_hint.clear();
        return;
    }

    int row = 0;
    int col = 0;
    if (!cellAt(event->position(), row, col))
        return;

    // The cursor follows the mouse, so the two ways of playing never disagree
    // about where you are on the field.
    m_cursorRow = row;
    m_cursorCol = col;

    // A click sounds only when it changed the board (GHUB-0209), so silence
    // says the click did nothing.
    if (event->button() == Qt::RightButton) {
        toggleFlagAt(row, col);
    } else if (event->button() == Qt::MiddleButton) {
        if (m_field->chord(row, col)) {
            m_hint.clear();
            if (m_field->state() != Minefield::State::Lost)
                Sound::instance().play(Sound::kDig);
        }
    } else if (event->button() == Qt::LeftButton) {
        digAt(row, col);
    } else {
        return;
    }

    update();
    refresh();
}

void MinesweeperView::toggleFlagAt(int row, int col)
{
    if (!m_field->toggleFlag(row, col))
        return;
    m_hint.clear();
    Sound::instance().play(Sound::kFlag);
    // A flag settles into the ground; one taken up has nothing left to settle.
    const int key = row * m_field->width() + col;
    if (m_field->at(row, col).flagged)
        m_settle.land(key);
    else
        m_settle.drop(key);
}

void MinesweeperView::digAt(int row, int col)
{
    // A dig on an already-open number chords, which is what most players
    // expect from a modern Minesweeper.
    const bool first = !m_field->minesPlaced();
    const bool chording = m_field->at(row, col).revealed;
    const bool changed = chording ? m_field->chord(row, col) : m_field->reveal(row, col);
    if (changed)
        m_hint.clear();
    if (changed && first && m_field->noGuessAsked() && !m_field->noGuess())
        m_hint.tell(tr("No board without a guess turned up this time. This one may need a guess."));
    // The clock starts with the first dig that opens something. A dig on a
    // flag does nothing, and used to start timing a field whose mines were
    // not yet laid (GHUB-0225).
    if (changed && !m_clock.started()) {
        m_clock.start();
        m_tick->start();
    }
    if (changed && m_field->state() != Minefield::State::Lost) {
        Sound::instance().play(Sound::kDig);
        // Only the number dug for: a wave over every square opened would put
        // the whole field in motion while it is being read.
        if (!chording)
            m_settle.land(row * m_field->width() + col);
    }
}

void MinesweeperView::keyPressEvent(QKeyEvent* event)
{
    if (!m_field || m_clock.paused() || m_field->state() != Minefield::State::Playing) {
        GameView::keyPressEvent(event);
        return;
    }

    switch (event->key()) {
    case Qt::Key_Left:  m_cursorCol = std::max(0, m_cursorCol - 1); break;
    case Qt::Key_Right: m_cursorCol = std::min(m_field->width() - 1, m_cursorCol + 1); break;
    case Qt::Key_Up:    m_cursorRow = std::max(0, m_cursorRow - 1); break;
    case Qt::Key_Down:  m_cursorRow = std::min(m_field->height() - 1, m_cursorRow + 1); break;
    case Qt::Key_Space:
    case Qt::Key_Return:
    case Qt::Key_Enter:
        digAt(m_cursorRow, m_cursorCol);
        break;
    case Qt::Key_F:
        toggleFlagAt(m_cursorRow, m_cursorCol);
        break;
    case Qt::Key_H:
        showHint();
        return;
    default:
        GameView::keyPressEvent(event);
        return;
    }

    m_hint.cursorMoved();
    update();
    refresh();
}

void MinesweeperView::mouseReleaseEvent(QMouseEvent*)
{
    // Deliberately empty: a click acts on press, so a release has nothing to do.
}

// ---------------------------------------------------------------------------
// Saving
// ---------------------------------------------------------------------------

// The field, not the clicks that dug it.
//
// There is no move log to replay, so what gets written is the board itself, and
// Minefield::restore() stands in for a rules check on the way back in: the mine
// count has to match the level, and the numbers are recomputed rather than read,
// so a tampered save cannot show a 3 next to one mine.
QByteArray MinesweeperView::saveState() const
{
    // Nothing worth coming back to: a field already won or lost, or one nobody
    // has dug into. An empty state also clears whatever was stored before.
    if (!m_clock.started() || !m_field || m_field->state() != Minefield::State::Playing)
        return {};

    QByteArray blob;
    QDataStream out(&blob, QIODevice::WriteOnly);
    out.setVersion(QDataStream::Qt_6_0);
    // The banked time, not the running clock: elapsedMs() is what the player has
    // actually spent, and it is what the best-time table will be judged against.
    out << kBlobVersion << qint32(m_level) << qint64(elapsedMs()) << m_clock.paused();

    const std::vector<Minefield::Square>& squares = m_field->squares();
    out << quint32(squares.size());
    for (const Minefield::Square& s : squares)
        out << quint8((s.mine ? 1u : 0u) | (s.revealed ? 2u : 0u) | (s.flagged ? 4u : 0u));
    out << qint16(m_cursorRow) << qint16(m_cursorCol) << m_field->noGuess();
    return blob;
}

bool MinesweeperView::restoreState(const QByteArray& blob)
{
    QDataStream in(blob);
    in.setVersion(QDataStream::Qt_6_0);
    quint32 version = 0;
    qint32 level = 0;
    qint64 elapsed = 0;
    bool paused = false;
    quint32 count = 0;
    in >> version >> level >> elapsed >> paused >> count;
    if (version < 1 || version > kBlobVersion || in.status() != QDataStream::Ok)
        return false;
    // Bounded above as well as below. elapsedMs() is narrowed to int before it
    // is shown and before it is offered to Scores::recordLow, so an unbounded
    // figure could come back NEGATIVE from that conversion -- and a negative
    // best time is one nothing can ever beat. A hundred hours is past any real
    // game and leaves the arithmetic room to spare.
    constexpr qint64 kMaxPlayedMs = qint64(100) * 60 * 60 * 1000;
    if (level < 0 || level >= int(std::size(kLevels)) || elapsed < 0
        || elapsed > kMaxPlayedMs)
        return false;

    const Level& l = kLevels[level];
    if (count != quint32(l.width * l.height))
        return false;

    std::vector<Minefield::Square> squares(count);
    for (Minefield::Square& s : squares) {
        quint8 bits = 0;
        in >> bits;
        s.mine = (bits & 1u) != 0;
        s.revealed = (bits & 2u) != 0;
        s.flagged = (bits & 4u) != 0;
    }
    if (in.status() != QDataStream::Ok)
        return false;

    // Built to one side, so a blob that turns out to be nonsense leaves the
    // field already on screen alone.
    auto field = std::make_unique<Minefield>(l.width, l.height, l.mines);
    if (!field->restore(squares) || field->state() != Minefield::State::Playing)
        return false;

    // The cursor, where the save carries one. Read after the squares so a
    // version 1 blob -- which has nothing here -- is still a clean read. Two
    // bytes each, not one: Expert's field is 30 wide and 16 deep today, and a
    // qint8 would put a wider level silently out of range.
    if (version >= 2) {
        qint16 cursorRow = 0;
        qint16 cursorCol = 0;
        in >> cursorRow >> cursorCol;
        if (in.status() != QDataStream::Ok || !field->inBounds(cursorRow, cursorCol))
            return false;
        m_cursorRow = cursorRow;
        m_cursorCol = cursorCol;
    } else {
        // A version 1 save carries no cursor, so keep the one on screen but on
        // this field: one left at Expert's column 25 is off a Beginner board.
        m_cursorRow = std::clamp(m_cursorRow, 0, l.height - 1);
        m_cursorCol = std::clamp(m_cursorCol, 0, l.width - 1);
    }
    if (version >= 3) {
        bool noGuess = false;
        in >> noGuess;
        if (in.status() != QDataStream::Ok || !field->restore(std::move(squares), noGuess))
            return false;
    }

    m_settle.clear();
    m_field = std::move(field);
    m_hint.clear();
    m_hintsUsed = 0;
    m_level = level;
    // The clock picks up in activate(), exactly the way it does when the player
    // comes back from another game.
    m_clock.restore(elapsed);
    m_clock.setPaused(paused);
    m_announced = false;
    m_tick->stop();

    // The toolbar has to agree with the board it is now sitting above.
    if (m_pauseAction != nullptr)
        m_pauseAction->setChecked(m_clock.paused());
    if (m_levelGroup != nullptr)
        m_levelGroup->actions().at(m_level)->setChecked(true);

    update();
    refresh();
    return true;
}
