#include "sudokuview.h"

#include "legibility.h"
#include "scores.h"
#include "sound.h"
#include "theme.h"

#include <QActionGroup>
#include <QFontMetricsF>
#include <QKeyEvent>
#include <QMessageBox>
#include <QMouseEvent>
#include <QDataStream>
#include <QPainter>
#include <QPushButton>
#include <QSettings>
#include <QTimer>

#include <algorithm>
#include <cmath>

namespace {
constexpr QColor kPaper { 0xf6, 0xf3, 0xe8 };
constexpr QColor kPaperAlt { 0xe9, 0xe4, 0xd4 };
constexpr QColor kClueInk { 0x22, 0x26, 0x2b };
constexpr QColor kOwnInk { 0x1f, 0x6f, 0xb2 };
constexpr QColor kErrorInk { 0xc2, 0x39, 0x39 };
// Pencil marks. Named rather than written inline at the call site so
// scripts/legibility-check.py can read the value it measures out of the source.
constexpr QColor kPencilInk { 0x6d, 0x6a, 0x5e };
constexpr QColor kGridLine { 0x9a, 0x93, 0x82 };
constexpr QColor kGridHeavy { 0x3c, 0x38, 0x30 };
constexpr int kFrameWidth = 9;

// The digit row under the grid, so the puzzle plays with the mouse alone
// (GHUB-0223, owner's call 2026-11-04). Sizes are in cells. A key is as tall as
// a square and its digit is drawn at the grid's own kDigitRatio, so the row reads like
// the board it writes to; Erase is wider because it carries a word.
constexpr double kPadGap = 0.3;     // frame to keys
constexpr double kPadHeight = 1.0;  // a key's height
constexpr double kEraseUnits = 1.6; // Erase's width, in digit-key widths
constexpr double kKeySpacing = 0.08; // between keys, in digit-key widths
// A digit is drawn at this fraction of the cell.
constexpr double kDigitRatio = 0.52;
// Paper between the wood frame and the grid.
constexpr int kFrameMargin = 6;

// Nine pencil marks sit in a fixed 3x3 pattern inside one cell — 5 is always
// the middle — so each gets a third of the cell and the pattern is how you
// know which digit without reading it. Both ratios are of the cell, matching
// kDigitRatio, the one a real digit uses.
//
// kMarkRatio is about as large as the font's LINE box can be and still fit a
// cell third, which is why it stopped there. The legible size goes deliberately
// past it: a digit's ink is far shorter than the line box it is measured in, so
// the marks have room the line box says they do not. Qt::TextDontClip at the
// drawText below is what hands that room over — without it the glyph is clipped
// to its third and the larger font draws a worse mark, not a bigger one.
//
// **There is no legible RATIO, and that is the point.** A constant cannot be
// right on two platforms, because the ceiling depends on how tall the font
// draws a digit AND on how its rasteriser rounds that at the sizes a mark is
// actually drawn at — 7 to 11 points, where hinting moves the ink by a whole
// pixel at a time. A tuned 0.29 passed here and failed the Windows CI leg.
//
// Do not reason about this from typographic ratios alone. Measured at em 100
// the faces are close (this font 0.742 bold; on the owner's Windows box Segoe
// UI 0.728, Arial 0.731, Tahoma 0.760 unbold via GDI+), and the SAME font here
// measures about 0.685 at mark sizes — the gap is quantisation, not the
// typeface. That is precisely why the solve below measures at the size it will
// draw rather than scaling a ratio: the number that matters is the rounded one.
//
// So markFont() measures the font in hand and takes the largest size whose ink
// really fits, floored at kMarkRatio. The floor wins over the fit: a font whose
// digits are too tall even there (Noto Sans CJK JP, GHUB-0207) gets the floor,
// never a mark smaller than plain play draws.
constexpr double kMarkRatio = 0.20;
// How much of its third of the cell a mark's ink may fill. The remainder is the
// paper that keeps nine marks reading as a 3x3 pattern rather than a block.
constexpr double kMarkInkShare = 0.85;

// The drawn height of the digits, which is shorter than the line box they are
// measured in and is the only number the fit actually depends on.
double markInkHeight(const QFont& f)
{
    return QFontMetricsF(f).tightBoundingRect(QStringLiteral("0123456789")).height();
}

// Longer than anyone plays one puzzle, and short enough that dividing it by a
// thousand still fits in an int -- which is what the clock is narrowed to
// before it is shown or offered to Scores.
constexpr qint64 kMaxPlayedMs = qint64(100) * 60 * 60 * 1000;

QString levelKey(SudokuGrid::Level level)
{
    switch (level) {
    case SudokuGrid::Level::Easy:   return QStringLiteral("sudoku/best_time_easy");   // untranslated: settings key
    case SudokuGrid::Level::Medium: return QStringLiteral("sudoku/best_time_medium"); // untranslated: settings key
    case SudokuGrid::Level::Hard:   return QStringLiteral("sudoku/best_time_hard");   // untranslated: settings key
    }
    return {};
}
}

SudokuView::SudokuView(QWidget* parent)
    : GameView(parent)
{
    setMinimumSize(SudokuView::minimumSizeHint());
    setFocusPolicy(Qt::StrongFocus);

    m_tick = new QTimer(this);
    m_tick->setInterval(500);
    connect(m_tick, &QTimer::timeout, this, [this] { refresh(); });

    // Before buildActions(), so the level group comes up ticked on the level
    // actually being played.
    m_level = SudokuGrid::Level(std::clamp(
        QSettings().value(QStringLiteral("sudoku/level"), int(m_level)).toInt(),
        int(SudokuGrid::Level::Easy), int(SudokuGrid::Level::Hard)));

    buildActions();
    newGame(m_level, false);
}

void SudokuView::buildActions()
{
    auto* newAction = new QAction(tr("New Puzzle"), this);
    newAction->setShortcut(QKeySequence::New);
    connect(newAction, &QAction::triggered, this, [this] { newGame(m_level); });
    m_actions.append(newAction);

    auto* restart = new QAction(tr("Restart"), this);
    connect(restart, &QAction::triggered, this, [this] {
        m_grid.restart();
        resetSession();
        update();
        refresh();
    });
    m_actions.append(restart);

    m_pauseAction = new QAction(tr("Pause"), this);
    m_pauseAction->setCheckable(true);
    // P pauses in every game that pauses (GHUB-0226), so Pencil is N, for Notes.
    m_pauseAction->setShortcut(QKeySequence(Qt::Key_P));
    connect(m_pauseAction, &QAction::toggled, this, [this](bool on) {
        if (on == m_paused)
            return;
        if (on)
            m_elapsedMs = elapsedMs(); // bank it, then stop reading the clock
        else
            m_clock.restart();
        m_paused = on;
        update();
        refresh();
    });
    m_actions.append(m_pauseAction);

    m_pencilAction = new QAction(tr("Pencil"), this);
    m_pencilAction->setCheckable(true);
    m_pencilAction->setShortcut(QKeySequence(Qt::Key_N));
    connect(m_pencilAction, &QAction::toggled, this, [this](bool on) {
        m_pencil = on;
        refresh();
    });
    m_actions.append(m_pencilAction);

    m_errorsAction = new QAction(tr("Show Errors"), this);
    m_errorsAction->setCheckable(true);
    m_errorsAction->setChecked(true);
    connect(m_errorsAction, &QAction::toggled, this, [this](bool on) {
        m_highlightErrors = on;
        update();
    });
    m_actions.append(m_errorsAction);

    auto* sep = new QAction(this);
    sep->setSeparator(true);
    m_actions.append(sep);

    m_levelGroup = new QActionGroup(this);
    QActionGroup* group = m_levelGroup;
    group->setExclusive(true);
    const struct { const char* name; SudokuGrid::Level level; } kLevels[] = {
        { QT_TRANSLATE_NOOP("SudokuView", "Easy"), SudokuGrid::Level::Easy },
        { QT_TRANSLATE_NOOP("SudokuView", "Medium"), SudokuGrid::Level::Medium },
        { QT_TRANSLATE_NOOP("SudokuView", "Hard"), SudokuGrid::Level::Hard },
    };
    for (const auto& entry : kLevels) {
        auto* a = new QAction(tr(entry.name), this);
        a->setCheckable(true);
        a->setChecked(entry.level == m_level);
        group->addAction(a);
        const SudokuGrid::Level level = entry.level;
        connect(a, &QAction::triggered, this, [this, level] { newGame(level); });
        m_actions.append(a);
    }
}

// GHUB-0016. The rules as SudokuGrid enforces them and the controls as
// mousePressEvent, keyPressEvent, enter and buildActions take them.
QString SudokuView::rulesText() const
{
    return tr(
        "<h3>The aim</h3>"
        "<p>Fill every empty square with a digit from 1 to 9. Each row, each "
        "column and each box must end up holding every digit exactly once.</p>"

        "<h3>How it plays</h3>"
        "<p>The grid is 9 by 9 squares. It is split into nine boxes, each 3 by 3 "
        "squares. Every other box is shaded so the boxes are easy to tell "
        "apart.</p>"
        "<p>Some digits are filled in at the start. They are printed in bold, and "
        "they cannot be changed. Every puzzle has exactly one answer, so it can be "
        "worked out step by step, with no guessing.</p>"
        "<p>There are three levels: Easy, Medium and Hard. Easy starts with the "
        "most digits filled in, Hard with the fewest.</p>"
        "<ul>"
        "<li>The square you have selected is framed. Its row, its column and its "
        "box are lit up.</li>"
        "<li>Every square holding the same digit as the selected square is lit up "
        "too.</li>"
        "<li>While Show Errors is on, a digit you wrote that repeats another digit "
        "in its row, column or box is drawn in a different ink. This only spots "
        "repeats. It does not tell you whether a digit matches the answer.</li>"
        "<li><b>Pencil marks</b> are small notes of the digits that might fit a "
        "square. A square can hold up to nine of them. Writing a real digit in the "
        "square clears its notes, and a square holding a digit takes no notes.</li>"
        "</ul>"
        "<p>The puzzle is solved when every square holds the right digit. The "
        "clock runs from the start of the puzzle. Your best time is kept for each "
        "level.</p>"

        "<h3>Controls</h3>"
        "<p><b>With the mouse:</b></p>"
        "<ul>"
        "<li>Click a square to select it.</li>"
        "<li>Then click a digit in the row of keys under the grid to write it there. "
        "In pencil mode the keys turn grey, and a click adds that note, or takes it "
        "away if it is already there.</li>"
        "<li>Erase empties the selected square. In pencil mode it clears its "
        "notes.</li>"
        "</ul>"
        "<p><b>With the keyboard:</b></p>"
        "<ul>"
        "<li>The arrow keys move the selection.</li>"
        "<li>The keys 1 to 9 write that digit in the selected square. In pencil "
        "mode they add that note, or take it away if it is already there.</li>"
        "<li>Backspace, Delete or 0 empties the selected square. In pencil mode "
        "they clear its notes.</li>"
        "</ul>"
        "<p><b>On the toolbar:</b></p>"
        "<ul>"
        "<li><b>New Puzzle</b> (Ctrl+N) makes a fresh puzzle at the same "
        "level.</li>"
        "<li><b>Restart</b> clears everything you wrote, notes too, and sets the "
        "clock back to zero. The puzzle stays the same.</li>"
        "<li><b>Pause</b> (P) stops the clock and covers the grid. Press it again to "
        "carry on.</li>"
        "<li><b>Pencil</b> (N, for Notes) turns pencil mode on or off.</li>"
        "<li><b>Show Errors</b> turns the repeat warning on or off.</li>"
        "<li><b>Easy</b>, <b>Medium</b> and <b>Hard</b> choose the level. Choosing "
        "one makes a new puzzle straight away.</li>"
        "</ul>");
}

qint64 SudokuView::elapsedMs() const
{
    // Solved: the time was banked on the solving move and stays put.
    if (m_solved || m_paused || m_suspended)
        return m_elapsedMs;
    return m_elapsedMs + m_clock.elapsed();
}

// What a new or restarted puzzle starts from: unsolved, unpaused, the clock at
// zero and ticking. Restarting a SOLVED puzzle needs the tick started again,
// as it had been stopped (GHUB-0160).
void SudokuView::resetSession()
{
    m_solved = false;
    m_announced = false;
    m_paused = false;
    m_suspended = false;
    m_elapsedMs = 0;
    if (m_pauseAction != nullptr)
        m_pauseAction->setChecked(false);
    m_clock.restart();
    m_tick->start();
}

void SudokuView::newGame(SudokuGrid::Level level, bool remember)
{
    m_level = level;
    // Minesweeper remembered its difficulty and this did not, so the choice
    // was lost every session (GHUB-0160). Same key shape as that game's.
    if (remember)
        QSettings().setValue(QStringLiteral("sudoku/level"), int(level));
    m_grid.generate(level);
    resetSession();
    m_row = 4;
    m_col = 4;
    setFocus();
    update();
    refresh();
}

void SudokuView::activate()
{
    // Pick the clock up where it was left, not where it would have got to on
    // its own while another game was on screen.
    if (m_suspended) {
        m_suspended = false;
        m_clock.restart();
        if (!m_solved)
            m_tick->start();
    }
    setFocus();
    refresh();
}

void SudokuView::deactivate()
{
    if (m_suspended)
        return;
    m_elapsedMs = elapsedMs();
    m_suspended = true;
    m_tick->stop();
}

double SudokuView::cellSize() const
{
    // The digit row comes out of the height, below the frame, with a little
    // paper left under it.
    const int frame = kFrameWidth + kFrameMargin;
    const double byWidth = (width() - 2 * frame) / double(SudokuGrid::kSize);
    const double byHeight =
        (height() - 2 * frame - 6) / (SudokuGrid::kSize + kPadGap + kPadHeight);
    return std::max(12.0, std::floor(std::min(byWidth, byHeight)));
}

QRect SudokuView::boardRect() const
{
    const double cell = cellSize();
    const int side = int(cell) * SudokuGrid::kSize;
    // The grid and the digit row are centred together, as one block.
    const int block = side + int(std::ceil(cell * (kPadGap + kPadHeight)));
    return { (width() - side) / 2, (height() - block) / 2, side, side };
}

QRectF SudokuView::cellRect(int row, int col) const
{
    const QRect r = boardRect();
    const double cell = cellSize();
    return { r.x() + col * cell, r.y() + row * cell, cell, cell };
}

QRectF SudokuView::padKeyRect(int digit) const
{
    if (digit < 0 || digit > 9)
        return {};
    const QRect r = boardRect();
    const double cell = cellSize();
    const double unit = r.width() / (9 + kEraseUnits + 9 * kKeySpacing);
    // 1 to 9 left to right, then Erase -- which the keyboard calls 0.
    const int slot = digit == 0 ? 9 : digit - 1;
    const double top = r.y() + r.height() + kFrameWidth + kFrameMargin + cell * kPadGap;
    return { r.x() + slot * unit * (1 + kKeySpacing), top,
             digit == 0 ? unit * kEraseUnits : unit, cell * kPadHeight };
}

void SudokuView::paintPad(QPainter& p) const
{
    const double cell = cellSize();
    QFont digitFont = font();
    digitFont.setPointSizeF(cell * kDigitRatio);
    // Pencil mode writes notes, so the keys take the notes' ink to say so.
    const QColor ink = m_pencil ? kPencilInk : kOwnInk;

    for (int d = 0; d <= 9; ++d) {
        const QRectF key = padKeyRect(d).adjusted(0.5, 0.5, -0.5, -0.5);
        p.setPen(QPen(kGridHeavy, 1.5));
        p.setBrush(kPaper);
        p.drawRoundedRect(key, cell * 0.12, cell * 0.12);
        p.setBrush(Qt::NoBrush);
        p.setPen(ink);
        if (d != 0) {
            p.setFont(digitFont);
            p.drawText(key, Qt::AlignCenter, QString::number(d));
            continue;
        }
        // The word is fitted to its key rather than given a fixed size, so a
        // wide font or a long translation still fits.
        const QString erase = tr("Erase");
        QFont f = font();
        f.setBold(true);
        double size = cell * 0.30;
        f.setPointSizeF(size);
        while (size > 6.0 && QFontMetricsF(f).horizontalAdvance(erase) > key.width() * 0.9) {
            size -= 0.5;
            f.setPointSizeF(size);
        }
        p.setFont(f);
        p.drawText(key, Qt::AlignCenter, erase);
    }
}

// The one place the mark font is decided, so paintEvent and the two accessors
// below cannot disagree about what is being drawn. Bold as well as bigger:
// at this size stroke weight buys more than the extra points do.
QFont SudokuView::markFont() const
{
    const bool large = Legibility::instance().enabled();
    const double cell = cellSize();
    QFont f = font();
    f.setBold(large);
    if (!large) {
        f.setPointSizeF(cell * kMarkRatio);
        return f;
    }

    // One measurement fixes how much ink this font spends per point, which is
    // the whole of the analytic answer. The steps after it pay only for the
    // rounding that analysis cannot see — and rounding is exactly what broke a
    // tuned constant, so the loop asks the metric at the size it will really be
    // drawn at rather than trusting the arithmetic.
    const double room = cell / 3.0 * kMarkInkShare;
    const double floor = cell * kMarkRatio;
    QFont probe = f;
    probe.setPointSizeF(100.0);
    const double inkPerPoint = markInkHeight(probe) / 100.0;

    double points = inkPerPoint > 0.0 ? room / inkPerPoint : floor;
    for (int step = 0; step < 12 && points > floor; ++step) {
        f.setPointSizeF(points);
        if (markInkHeight(f) <= room)
            return f;
        points *= 0.96;
    }
    f.setPointSizeF(floor);
    return f;
}

double SudokuView::markPointSize() const
{
    return markFont().pointSizeF();
}

// Whether a mark at this size would clear the cell third it is centred in, with
// paper left over so two marks in adjacent rows read apart rather than merely
// failing to overlap. Takes a size the view did NOT choose so a test can ask
// about one — which is how "as large as it fits" gets checked rather than the
// far weaker "it fits", the only thing markFont() could fail to satisfy now
// that it solves for the answer.
bool SudokuView::marksFitAt(double pointSize) const
{
    QFont f = markFont();
    f.setPointSizeF(pointSize);
    return markInkHeight(f) <= cellSize() / 3.0 * kMarkInkShare;
}

bool SudokuView::marksFitCell() const
{
    return marksFitAt(markPointSize());
}

void SudokuView::enter(int digit)
{
    if (m_solved || m_grid.isClue(m_row, m_col))
        return;

    if (m_pencil) {
        // A square holding a digit has no notes to change, so pencil mode
        // there does nothing -- and makes no noise saying it did (GHUB-0224).
        if (m_grid.value(m_row, m_col) != 0)
            return;
        // Delete in pencil mode clears this cell's marks. It used to fall
        // through to set(row, col, 0), which writes a zero already there and
        // deliberately does NOT clear marks -- a visible no-op that still made
        // a noise, so the board said something had happened (GHUB-0160).
        if (digit == 0)
            m_grid.clearMarks(m_row, m_col);
        else
            m_grid.toggleMark(m_row, m_col, digit);
        Sound::instance().play(digit == 0 ? Sound::kBack : Sound::kDig);
    } else {
        m_grid.set(m_row, m_col, digit);
        Sound::instance().play(digit == 0 ? Sound::kBack : Sound::kDiscPlace);
    }

    update();
    refresh();
    checkSolved();
}

void SudokuView::checkSolved()
{
    if (!m_grid.solved() || m_solved)
        return;

    m_elapsedMs = elapsedMs(); // bank it before the clock stops being read
    m_solved = true;
    m_tick->stop();
    const int seconds = int(m_elapsedMs / 1000);
    Sound::instance().play(Sound::kWin);
    const bool newBest = Scores::instance().recordLow(levelKey(m_level), seconds);
    refresh();

    if (m_announced)
        return;
    m_announced = true;
    announceLater(200, [this, seconds, newBest] {
        QMessageBox box(this);
        box.setWindowTitle(tr("Solved"));
        box.setText(tr("Puzzle complete!"));
        box.setInformativeText(
            newBest ? tr("Time: %n seconds — a new best!", nullptr, seconds)
                    : tr("Time: %n seconds.   Best: %1.", nullptr, seconds)
                          .arg(Scores::instance().best(levelKey(m_level), seconds)));
        QAbstractButton* again = box.addButton(tr("New Puzzle"), QMessageBox::AcceptRole);
        box.addButton(tr("Close"), QMessageBox::RejectRole);
        box.exec();
        if (box.clickedButton() == again)
            newGame(m_level);
    });
}

void SudokuView::refresh(const QString& message)
{
    const int seconds = int(elapsedMs() / 1000);
    QString line = message.isEmpty()
        ? tr("%1   Empty %2   Time %3s%4")
              .arg(m_solved ? tr("Solved!") : tr("Sudoku"))
              .arg(m_grid.emptyCount())
              .arg(seconds)
              .arg(m_pencil ? tr("   Pencil mode") : QString())
        : message;
    if (Scores::instance().has(levelKey(m_level)))
        line = tr("%1   Best %2s").arg(line).arg(Scores::instance().best(levelKey(m_level)));
    Q_EMIT statusChanged(line);
}

// ---------------------------------------------------------------------------
// Painting
// ---------------------------------------------------------------------------

void SudokuView::paintEvent(QPaintEvent*)
{
    QPainter p(this);
    p.setRenderHint(QPainter::Antialiasing, true);
    p.fillRect(rect(), palette().window());

    const QRect r = boardRect();
    const double cell = cellSize();
    Theme::paintWoodFrame(p, r, kFrameWidth, 6);
    p.fillRect(r, kPaper);

    // Paused covers the grid: a stopped clock over a puzzle you can still read
    // is not a pause, it is free thinking time.
    if (m_paused) {
        p.fillRect(r, kPaperAlt.darker(112));
        QFont f = font();
        f.setBold(true);
        f.setPointSizeF(std::max(11.0, r.width() * 0.045));
        p.setFont(f);
        p.setPen(kClueInk);
        p.drawText(r, Qt::AlignCenter, tr("Paused\nPress Pause again to carry on"));
        return;
    }

    // Shade alternate 3x3 boxes so the structure reads without heavy lines.
    for (int br = 0; br < 3; ++br)
        for (int bc = 0; bc < 3; ++bc)
            if ((br + bc) % 2 == 0)
                p.fillRect(QRectF(r.x() + bc * 3 * cell, r.y() + br * 3 * cell, cell * 3, cell * 3),
                           kPaperAlt);

    const int selected = m_grid.value(m_row, m_col);

    for (int row = 0; row < SudokuGrid::kSize; ++row) {
        for (int col = 0; col < SudokuGrid::kSize; ++col) {
            const QRectF box(r.x() + col * cell, r.y() + row * cell, cell, cell);

            // Highlight the row, column and box of the cursor, plus every cell
            // holding the same digit — the two hints that make scanning quick.
            const bool sameLine = row == m_row || col == m_col
                || ((row / 3 == m_row / 3) && (col / 3 == m_col / 3));
            if (sameLine)
                p.fillRect(box, QColor(0x1f, 0x6f, 0xb2, 22));
            if (selected != 0 && m_grid.value(row, col) == selected)
                p.fillRect(box, QColor(0xff, 0xd5, 0x4f, 55));
        }
    }

    const QRectF cursor(r.x() + m_col * cell, r.y() + m_row * cell, cell, cell);
    p.fillRect(cursor, QColor(0x1f, 0x6f, 0xb2, 45));

    p.setPen(QPen(kGridLine, 1));
    for (int i = 1; i < SudokuGrid::kSize; ++i) {
        if (i % 3 == 0)
            continue;
        p.drawLine(QPointF(r.x() + i * cell, r.y()), QPointF(r.x() + i * cell, r.bottom()));
        p.drawLine(QPointF(r.x(), r.y() + i * cell), QPointF(r.right(), r.y() + i * cell));
    }
    p.setPen(QPen(kGridHeavy, std::max(2.0, cell * 0.06)));
    for (int i = 0; i <= SudokuGrid::kSize; i += 3) {
        p.drawLine(QPointF(r.x() + i * cell, r.y()), QPointF(r.x() + i * cell, r.bottom()));
        p.drawLine(QPointF(r.x(), r.y() + i * cell), QPointF(r.right(), r.y() + i * cell));
    }

    QFont digitFont = font();
    digitFont.setPointSizeF(cell * kDigitRatio);
    const QFont pencilFont = markFont();

    for (int row = 0; row < SudokuGrid::kSize; ++row) {
        for (int col = 0; col < SudokuGrid::kSize; ++col) {
            const QRectF box(r.x() + col * cell, r.y() + row * cell, cell, cell);
            const int v = m_grid.value(row, col);

            if (v != 0) {
                const bool clue = m_grid.isClue(row, col);
                const bool bad = m_highlightErrors && !clue && m_grid.conflicts(row, col);
                digitFont.setBold(clue);
                p.setFont(digitFont);
                p.setPen(bad ? kErrorInk : (clue ? kClueInk : kOwnInk));
                p.drawText(box, Qt::AlignCenter, QString::number(v));
                continue;
            }

            const std::uint16_t marks = m_grid.marks(row, col);
            if (marks == 0)
                continue;
            p.setFont(pencilFont);
            p.setPen(kPencilInk);
            for (int d = 1; d <= 9; ++d) {
                if (!(marks & (1u << unsigned(d - 1))))
                    continue;
                const int mr = (d - 1) / 3;
                const int mc = (d - 1) % 3;
                // TextDontClip: the mark is centred on its third but allowed to
                // paint outside it, because the font's line box is taller than
                // the digit's ink. Without this the legible size is clipped to
                // the third and loses the top of every mark.
                p.drawText(QRectF(box.x() + mc * cell / 3, box.y() + mr * cell / 3, cell / 3, cell / 3),
                           Qt::AlignCenter | Qt::TextDontClip, QString::number(d));
            }
        }
    }

    paintPad(p);
}

// ---------------------------------------------------------------------------
// Input
// ---------------------------------------------------------------------------

void SudokuView::mousePressEvent(QMouseEvent* event)
{
    if (m_paused)
        return;
    for (int d = 0; d <= 9; ++d) {
        if (padKeyRect(d).contains(event->position())) {
            setFocus();
            enter(d);
            return;
        }
    }
    const QRect r = boardRect();
    if (!r.contains(event->position().toPoint()))
        return;
    const double cell = cellSize();
    m_col = std::clamp(int((event->position().x() - r.x()) / cell), 0, SudokuGrid::kSize - 1);
    m_row = std::clamp(int((event->position().y() - r.y()) / cell), 0, SudokuGrid::kSize - 1);
    setFocus();
    update();
    refresh();
}

void SudokuView::keyPressEvent(QKeyEvent* event)
{
    if (m_paused) {
        QWidget::keyPressEvent(event);
        return;
    }
    switch (event->key()) {
    case Qt::Key_Left:  m_col = std::max(0, m_col - 1); break;
    case Qt::Key_Right: m_col = std::min(SudokuGrid::kSize - 1, m_col + 1); break;
    case Qt::Key_Up:    m_row = std::max(0, m_row - 1); break;
    case Qt::Key_Down:  m_row = std::min(SudokuGrid::kSize - 1, m_row + 1); break;
    case Qt::Key_Backspace:
    case Qt::Key_Delete:
    case Qt::Key_0:
        enter(0);
        return;
    default:
        if (event->key() >= Qt::Key_1 && event->key() <= Qt::Key_9) {
            enter(event->key() - Qt::Key_0);
            return;
        }
        GameView::keyPressEvent(event);
        return;
    }
    update();
    refresh();
}

// ---------------------------------------------------------------------------
// Saving
// ---------------------------------------------------------------------------

QByteArray SudokuView::saveState() const
{
    // A solved puzzle is not worth coming back to; New Game is the answer to
    // that. An empty state also clears whatever was stored before.
    if (m_solved)
        return {};

    QByteArray blob;
    QDataStream out(&blob, QIODevice::WriteOnly);
    out.setVersion(QDataStream::Qt_6_0);
    out << quint32(1);
    m_grid.save(out);
    out << qint8(m_level) << qint8(m_row) << qint8(m_col) << qint8(m_pencil ? 1 : 0)
        << qint8(m_highlightErrors ? 1 : 0) << qint8(m_announced ? 1 : 0)
        << qint8(m_paused ? 1 : 0);
    // elapsedMs() rather than m_elapsedMs: the banked figure is missing
    // whatever the clock has run since it was banked, so saving it would give
    // the player back time they had already spent.
    out << qint64(elapsedMs());
    return blob;
}

bool SudokuView::restoreState(const QByteArray& blob)
{
    QDataStream in(blob);
    in.setVersion(QDataStream::Qt_6_0);
    quint32 version = 0;
    in >> version;
    if (version != 1 || in.status() != QDataStream::Ok)
        return false;

    SudokuGrid grid;
    if (!grid.load(in))
        return false;

    qint8 level = 0;
    qint8 row = 0;
    qint8 col = 0;
    qint8 pencil = 0;
    qint8 highlight = 0;
    qint8 announced = 0;
    qint8 paused = 0;
    qint64 elapsed = 0;
    in >> level >> row >> col >> pencil >> highlight >> announced >> paused >> elapsed;
    if (in.status() != QDataStream::Ok)
        return false;

    if (level < qint8(SudokuGrid::Level::Easy) || level > qint8(SudokuGrid::Level::Hard))
        return false;
    if (row < 0 || row >= SudokuGrid::kSize || col < 0 || col >= SudokuGrid::kSize)
        return false;
    for (qint8 flag : { pencil, highlight, announced, paused }) {
        if (flag != 0 && flag != 1)
            return false;
    }
    // A negative time is not a time, and the upper bound has to be tight enough
    // to matter: a century of milliseconds still divides to more seconds than an
    // int holds, and elapsedMs() is narrowed to int before it is shown or
    // recorded. A hundred hours is past any real puzzle and leaves that
    // arithmetic with room to spare.
    if (elapsed < 0 || elapsed > kMaxPlayedMs)
        return false;
    // A solved grid would have been saved as "nothing worth keeping", so a blob
    // holding one did not come from saveState().
    if (grid.solved())
        return false;

    m_grid = grid;
    m_level = SudokuGrid::Level(level);
    m_row = row;
    m_col = col;
    m_pencil = pencil == 1;
    m_highlightErrors = highlight == 1;
    m_announced = announced == 1;
    m_paused = paused == 1;
    m_solved = false;
    m_elapsedMs = elapsed;

    // Suspended, with the clock banked: the hub calls activate() straight
    // after this and that is what picks it up. Starting it here as well would
    // charge the player for the moment in between.
    m_suspended = true;
    m_tick->stop();
    // The toolbar has to agree with the board it is now sitting above -- all
    // four pieces of state restoreState() sets, not just the clock.
    if (m_pauseAction != nullptr)
        m_pauseAction->setChecked(m_paused);
    if (m_pencilAction != nullptr)
        m_pencilAction->setChecked(m_pencil);
    if (m_errorsAction != nullptr)
        m_errorsAction->setChecked(m_highlightErrors);
    if (m_levelGroup != nullptr)
        m_levelGroup->actions().at(int(m_level))->setChecked(true);
    update();
    refresh();
    return true;
}
