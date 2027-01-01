#include "sudokuview.h"

#include "legibility.h"
#include "scores.h"
#include "sound.h"
#include "theme.h"

#include <QActionGroup>
#include <QFontMetricsF>
#include <QKeyEvent>
#include <QMouseEvent>
#include <QDataStream>
#include <QPainter>
#include <QPushButton>
#include <QSettings>
#include <QSignalBlocker>
#include <QTimer>

#include <algorithm>
#include <bit>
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
// A hint's own inks: the notes its pattern rests on, and the ones it crosses out.
constexpr QColor kHintInk { 0x0b, 0x5d, 0x4a };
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

    m_highlightErrors = QSettings().value(QStringLiteral("sudoku/showErrors"), true).toBool();
    m_autoMarks = QSettings().value(QStringLiteral("sudoku/autoMarks"), false).toBool();

    m_clock.setCap(kMaxPlayedMs);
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
        m_settle.clear();
        clearHint();
        resetSession();
        update();
        refresh();
    });
    m_actions.append(restart);

    auto* undo = new QAction(tr("Undo"), this);
    undo->setShortcut(QKeySequence::Undo);
    connect(undo, &QAction::triggered, this, [this] {
        if (!m_clock.paused() && !m_solved)
            step(m_grid.undo());
    });
    m_actions.append(undo);

    auto* redo = new QAction(tr("Redo"), this);
    // Both of the usual keys, whichever one the desktop would pick.
    redo->setShortcuts({ QKeySequence(Qt::CTRL | Qt::SHIFT | Qt::Key_Z), QKeySequence(Qt::CTRL | Qt::Key_Y) });
    connect(redo, &QAction::triggered, this, [this] {
        if (!m_clock.paused() && !m_solved)
            step(m_grid.redo());
    });
    m_actions.append(redo);

    // H, as in the other games.
    auto* hint = new QAction(tr("Hint"), this);
    hint->setToolTip(tr("Show the next step: where to look, then what to see, then the digit (H)"));
    connect(hint, &QAction::triggered, this, &SudokuView::showHint);
    m_actions.append(hint);

    m_pauseAction = new QAction(tr("Pause"), this);
    m_pauseAction->setCheckable(true);
    // P pauses in every game that pauses (GHUB-0226), so Pencil is N, for Notes.
    m_pauseAction->setShortcut(QKeySequence(Qt::Key_P));
    connect(m_pauseAction, &QAction::toggled, this, [this](bool on) {
        if (on == m_clock.paused())
            return;
        m_clock.setPaused(on);
        clearHint();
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

    auto* autoMarks = new QAction(tr("Auto Marks"), this);
    autoMarks->setCheckable(true);
    autoMarks->setChecked(m_autoMarks);
    autoMarks->setToolTip(tr("Keep the pencil marks up to date for you, with every digit that still fits each square"));
    connect(autoMarks, &QAction::toggled, this, [this](bool on) {
        m_autoMarks = on;
        QSettings().setValue(QStringLiteral("sudoku/autoMarks"), on);
        clearHint();
        update();
    });
    m_actions.append(autoMarks);

    m_errorsAction = new QAction(tr("Show Errors"), this);
    m_errorsAction->setCheckable(true);
    m_errorsAction->setChecked(m_highlightErrors);
    connect(m_errorsAction, &QAction::toggled, this, [this](bool on) {
        m_highlightErrors = on;
        QSettings().setValue(QStringLiteral("sudoku/showErrors"), on);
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
        "most digits filled in, Hard with the fewest. The game solves each new "
        "puzzle the way a person would. Easy needs only squares or digits with "
        "one place left, Medium nothing harder than a pair, and Hard always "
        "something past the simplest steps, but never a guess.</p>"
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
        "<li>With <b>Auto Marks</b> on, the game writes the notes and keeps them up "
        "to date: every digit that its row, column and box still allow. In pencil "
        "mode you can then strike out a note you have ruled out, or bring it back. "
        "Your own notes are kept, and come back when you turn it off.</li>"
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
        "clock back to zero. The puzzle stays the same. This cannot be "
        "undone.</li>"
        "<li><b>Undo</b> (Ctrl+Z) takes back your last change, pencil marks "
        "included, as far back as you like. <b>Redo</b> (Ctrl+Y or Ctrl+Shift+Z) "
        "makes it again.</li>"
        "<li><b>Hint</b> (H) helps a little at a time. The first press names the "
        "trick to use and puts a ring round where to look, the second shows what "
        "to see there, and the third gives the digit and the reason. Some digits "
        "take several steps: keep pressing for the next one. If a digit you wrote "
        "is wrong, the hint shows you that first. Hints are counted and cost "
        "nothing.</li>"
        "<li><b>Pause</b> (P) stops the clock and covers the grid. Press it again to "
        "carry on.</li>"
        "<li><b>Pencil</b> (N, for Notes) turns pencil mode on or off.</li>"
        "<li><b>Auto Marks</b> turns the automatic notes on or off. The choice is "
        "kept.</li>"
        "<li><b>Show Errors</b> turns the repeat warning on or off.</li>"
        "<li><b>Easy</b>, <b>Medium</b> and <b>Hard</b> choose the level. Choosing "
        "one makes a new puzzle straight away.</li>"
        "</ul>");
}

// What a new or restarted puzzle starts from: unsolved, unpaused, the clock at
// zero and ticking. Restarting a SOLVED puzzle needs the tick started again,
// as it had been stopped (GHUB-0160).
void SudokuView::resetSession()
{
    cancelAnnouncements();
    m_solved = false;
    m_announced = false;
    m_hintsUsed = 0;
    if (m_pauseAction != nullptr)
        m_pauseAction->setChecked(false);
    m_clock.reset();
    m_clock.start();
    m_tick->start();
}

void SudokuView::newGame(SudokuGrid::Level level, bool remember)
{
    m_level = level;
    // Minesweeper remembered its difficulty and this did not, so the choice
    // was lost every session (GHUB-0160). Same key shape as that game's.
    if (remember)
        QSettings().setValue(QStringLiteral("sudoku/level"), int(level));
    clearHint();
    m_settle.clear();
    m_saveStatus = remember ? SaveStatus::Playing : SaveStatus::Fresh;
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
    // The hub offers a save before first activation. A failed load later
    // must leave the puzzle already in play saveable.
    if (m_saveStatus == SaveStatus::Fresh)
        m_saveStatus = SaveStatus::Playing;
    // Pick the clock up where it was left, not where it would have got to on
    // its own while another game was on screen.
    if (m_clock.suspended()) {
        m_clock.resume();
        if (!m_solved)
            m_tick->start();
    }
    setFocus();
    refresh();
}

void SudokuView::deactivate()
{
    clearHint();
    m_settle.clear();
    m_clock.suspend();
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
        if (m_autoMarks) {
            if (digit == 0)
                m_grid.clearStruck(m_row, m_col);
            else if (!m_grid.toggleStruck(m_row, m_col, digit))
                return;
        } else if (digit == 0) {
            m_grid.clearMarks(m_row, m_col);
        } else {
            m_grid.toggleMark(m_row, m_col, digit);
        }
        Sound::instance().play(digit == 0 ? Sound::kBack : Sound::kDig);
    } else {
        const bool fresh = digit != 0 && m_grid.value(m_row, m_col) != digit;
        m_grid.set(m_row, m_col, digit);
        m_settle.drop(SudokuGrid::index(m_row, m_col));
        if (fresh)
            glintCompleted();
        Sound::instance().play(digit == 0 ? Sound::kBack : Sound::kDiscPlace);
    }

    if (m_grid.canUndo())
        m_saveStatus = SaveStatus::Playing;
    clearHint();
    update();
    refresh();
    checkSolved();
}

QRectF SudokuView::settlePlace(int key) const
{
    const QRectF r(boardRect());
    const double cell = cellSize();
    if (key < kRowKey)
        return cellRect(key / SudokuGrid::kSize, key % SudokuGrid::kSize);
    if (key < kColKey)
        return { r.x(), r.y() + (key - kRowKey) * cell, 9 * cell, cell };
    if (key < kBoxKey)
        return { r.x() + (key - kColKey) * cell, r.y(), cell, 9 * cell };
    if (key < kGridKey)
        return { r.x() + (key - kBoxKey) % 3 * 3 * cell, r.y() + (key - kBoxKey) / 3 * 3 * cell, 3 * cell, 3 * cell };
    return r;
}

// The digit just written settles, and each row, column and box it completed
// glints. Completed means full with no digit twice, never "right": a glint
// that knew the answer would give a wrong digit away with Show Errors off.
void SudokuView::glintCompleted()
{
    m_settle.land(SudokuGrid::index(m_row, m_col));
    if (m_grid.solved()) {
        m_settle.glint(kGridKey, 0.0, 2.0 * Settle::kGlintSeconds);
        return;
    }
    const int box = m_row / 3 * 3 + m_col / 3;
    const auto complete = [this](const auto& squareAt) {
        for (int i = 0; i < SudokuGrid::kSize; ++i) {
            const int square = squareAt(i);
            const int row = square / SudokuGrid::kSize;
            const int col = square % SudokuGrid::kSize;
            if (m_grid.value(row, col) == 0)
                return false;
            for (int j = 0; j < i; ++j) {
                const int other = squareAt(j);
                if (m_grid.value(other / SudokuGrid::kSize, other % SudokuGrid::kSize) == m_grid.value(row, col))
                    return false;
            }
        }
        return true;
    };
    if (complete([this](int i) { return SudokuGrid::index(m_row, i); }))
        m_settle.glint(kRowKey + m_row);
    if (complete([this](int i) { return SudokuGrid::index(i, m_col); }))
        m_settle.glint(kColKey + m_col);
    if (complete([box](int i) { return SudokuGrid::index(box / 3 * 3 + i / 3, box % 3 * 3 + i % 3); }))
        m_settle.glint(kBoxKey + box);
}

// After an undo or a redo, which hand over the square they changed.
void SudokuView::step(int square)
{
    if (square < 0)
        return;
    m_saveStatus = SaveStatus::Playing;
    m_row = square / SudokuGrid::kSize;
    m_col = square % SudokuGrid::kSize;
    Sound::instance().play(Sound::kBack);
    m_settle.clear();
    clearHint();
    update();
    refresh();
    checkSolved();
}

void SudokuView::clearHint()
{
    m_hint.clear();
    m_hintParts.clear();
    m_hintAt = 0;
}

const SudokuView::HintPart* SudokuView::hintPart() const
{
    return m_hint.step() == BoardHint::Step::Off || m_hintParts.empty() ? nullptr : &m_hintParts[m_hintAt];
}

std::uint16_t SudokuView::marksShownAt(int row, int col) const
{
    if (m_grid.value(row, col) != 0)
        return 0;
    // A hint that rules notes out has to show every note it reasons from.
    if (const HintPart* part = hintPart(); part != nullptr
        && (m_hintParts.size() > 1 || part->step.technique == sudoku::Technique::Trial))
        return part->notes[std::size_t(SudokuGrid::index(row, col))];
    return m_autoMarks ? m_grid.autoMarks()[std::size_t(SudokuGrid::index(row, col))] : m_grid.marks(row, col);
}

namespace {

QString unitWord(int unit)
{
    return unit < 9 ? SudokuView::tr("row") : unit < 18 ? SudokuView::tr("column") : SudokuView::tr("box");
}

QString digitsWord(std::uint16_t digits)
{
    QStringList list;
    for (int d = 1; d <= 9; ++d)
        if (digits >> unsigned(d - 1) & 1u)
            list << QString::number(d);
    if (list.size() < 2)
        return list.join(QString());
    const QString last = list.takeLast();
    return SudokuView::tr("%1 and %2").arg(list.join(QStringLiteral(", ")), last);
}

QRect unitRect(int unit)
{
    if (unit < 9)
        return { 0, unit, 9, 1 };
    if (unit < 18)
        return { unit - 9, 0, 1, 9 };
    return { (unit - 18) % 3 * 3, (unit - 18) / 3 * 3, 3, 3 };
}

QRect squareRect(int square) { return { square % 9, square / 9, 1, 1 }; }

// One step in words. Each sentence says only what the step's technique means,
// and holds() checks every technique against the grid.
BoardHint::Answer answerFor(const sudoku::Step& step, const sudoku::Notes& notes, const sudoku::Digits& written)
{
    using sudoku::Technique;
    BoardHint::Answer a;
    const QString digits = digitsWord(step.digits);
    const QString digit = QString::number(step.digit);
    const QString unit = step.units.empty() ? QString() : unitWord(step.units[0]);
    if (step.places())
        a.where = squareRect(step.square);

    // Where to look: whole rows, columns or boxes, or the squares of a pattern.
    const bool wing = step.technique == Technique::XWing || step.technique == Technique::Swordfish;
    const bool squaresFirst = step.technique == Technique::NakedPair || step.technique == Technique::NakedTriple
        || step.technique == Technique::YWing || step.technique == Technique::NakedSingle;
    if (squaresFirst) {
        for (const int square : step.squares)
            a.basis.push_back(squareRect(square));
    } else {
        const std::size_t lines = wing ? step.units.size() / 2 : std::min<std::size_t>(1, step.units.size());
        for (std::size_t i = 0; i < lines; ++i)
            a.basis.push_back(unitRect(step.units[i]));
    }

    switch (step.technique) {
    case Technique::LastSquare:
        a.whichText = SudokuView::tr("Last square. The ringed %1 has only one gap left.").arg(unit);
        a.whereText = SudokuView::tr("It is this square. Which digit does the %1 not have yet?").arg(unit);
        a.whyText = SudokuView::tr("The %1 has every digit but %2, so %2 goes here.").arg(unit, digit);
        break;
    case Technique::HiddenSingle:
        a.whichText = SudokuView::tr("Hidden single. In the ringed %1, one digit has only one place to go.").arg(unit);
        a.whereText = SudokuView::tr("Its only place is this square.");
        a.whyText = SudokuView::tr("Every other empty square in this %1 is closed to %2, so %2 goes here.").arg(unit, digit);
        break;
    case Technique::NakedSingle:
        a.whichText = SudokuView::tr("Naked single. The ringed square can take only one digit.");
        a.whereText = std::popcount(sudoku::notesFor(written)[std::size_t(step.square)]) == 1
            ? SudokuView::tr("Look along its row and its column, and round its box. Eight digits are there already.")
            : SudokuView::tr("Every other digit is there already, or its note has been crossed out.");
        a.whyText = SudokuView::tr("Only %1 is left, so %1 goes here.").arg(digit);
        break;
    case Technique::LockedDigit:
        a.whichText = SudokuView::tr("Locked digit. Look for %1 in the ringed %2.").arg(digits, unit);
        a.whereText = SudokuView::tr("Every place it can go there is in the same %1.").arg(unitWord(step.units[1]));
        a.whyText = SudokuView::tr("One of those squares must be the %1, so no other square in that %2 can be. The "
                                   "crossed-out notes go.").arg(digits, unitWord(step.units[1]));
        break;
    case Technique::NakedPair:
        a.whichText = SudokuView::tr("Naked pair. Look at the two ringed squares.");
        a.whereText = SudokuView::tr("Between them they can only hold %1.").arg(digits);
        a.whyText = SudokuView::tr("Those two squares use up %1, so no other square in their %2 can take them. The "
                                   "crossed-out notes go.").arg(digits, unit);
        break;
    case Technique::NakedTriple:
        a.whichText = SudokuView::tr("Naked triple. Look at the three ringed squares.");
        a.whereText = SudokuView::tr("Between them they can only hold %1.").arg(digits);
        a.whyText = SudokuView::tr("Those three squares use up %1, so no other square in their %2 can take them. The "
                                   "crossed-out notes go.").arg(digits, unit);
        break;
    case Technique::HiddenPair:
        a.whichText = SudokuView::tr("Hidden pair. Look for %1 in the ringed %2.").arg(digits, unit);
        a.whereText = SudokuView::tr("They have only two squares to go in there.");
        a.whyText = SudokuView::tr("Those two squares must hold %1, so nothing else can go in them. The crossed-out "
                                   "notes go.").arg(digits);
        break;
    case Technique::HiddenTriple:
        a.whichText = SudokuView::tr("Hidden triple. Look for %1 in the ringed %2.").arg(digits, unit);
        a.whereText = SudokuView::tr("They have only three squares to go in there.");
        a.whyText = SudokuView::tr("Those three squares must hold %1, so nothing else can go in them. The crossed-out "
                                   "notes go.").arg(digits);
        break;
    case Technique::XWing:
        a.whichText = step.units[0] < 9 ? SudokuView::tr("X-wing. Look for %1 in the two ringed rows.").arg(digits)
                                        : SudokuView::tr("X-wing. Look for %1 in the two ringed columns.").arg(digits);
        a.whereText = step.units[0] < 9 ? SudokuView::tr("In both rows it can only go in the same two columns.")
                                        : SudokuView::tr("In both columns it can only go in the same two rows.");
        a.whyText = step.units[0] < 9
            ? SudokuView::tr("Those two rows fill the %1 of both columns, so the columns have no other %1. The "
                             "crossed-out notes go.").arg(digits)
            : SudokuView::tr("Those two columns fill the %1 of both rows, so the rows have no other %1. The "
                             "crossed-out notes go.").arg(digits);
        break;
    case Technique::Swordfish:
        a.whichText = step.units[0] < 9 ? SudokuView::tr("Swordfish. Look for %1 in the three ringed rows.").arg(digits)
                                        : SudokuView::tr("Swordfish. Look for %1 in the three ringed columns.").arg(digits);
        a.whereText = step.units[0] < 9 ? SudokuView::tr("In all three rows it can only go in the same three columns.")
                                        : SudokuView::tr("In all three columns it can only go in the same three rows.");
        a.whyText = step.units[0] < 9
            ? SudokuView::tr("Those three rows fill the %1 of all three columns, so the columns have no other %1. The "
                             "crossed-out notes go.").arg(digits)
            : SudokuView::tr("Those three columns fill the %1 of all three rows, so the rows have no other %1. The "
                             "crossed-out notes go.").arg(digits);
        break;
    case Technique::YWing:
        a.where = squareRect(step.squares[0]);
        a.whichText = SudokuView::tr("Y-wing. Look at the three ringed squares.");
        a.whereText = SudokuView::tr("The one with the heavy ring is one of %1. Either way, one of the other two must be %2.")
                          .arg(digitsWord(notes[std::size_t(step.squares[0])]), digits);
        a.whyText = SudokuView::tr("So a square that shares a line or a box with both of those cannot be %1. The "
                                   "crossed-out notes go.").arg(digits);
        break;
    case Technique::Trial:
        a.whichText = SudokuView::tr("None of the usual tricks settles a digit here. One square is worth trying.");
        a.whereText = SudokuView::tr("Try each of its notes in this square, and see which one lets you finish.");
        a.whyText = SudokuView::tr("Only %1 lets the puzzle be finished, so %1 goes here.").arg(digit);
        break;
    }
    const QString more = SudokuView::tr("%1 Press Hint again.");
    a.whichText = more.arg(a.whichText);
    a.whereText = more.arg(a.whereText);
    if (!step.places())
        a.whyText = SudokuView::tr("%1 Press Hint again for the next step.").arg(a.whyText);
    return a;
}

} // namespace

std::vector<SudokuView::HintPart> SudokuView::hintParts() const
{
    // What the player has struck out counts as ruled out, unless it is wrong.
    const bool trusted = m_autoMarks && m_grid.struckAreRight();
    sudoku::Digits digits = m_grid.digits();
    sudoku::Notes notes = trusted ? m_grid.autoMarks() : sudoku::notesFor(digits);
    std::vector<sudoku::Step> steps = sudoku::stepsToNextDigit(digits, notes);
    if (steps.empty()) {
        // The square with the fewest notes. The puzzle has one answer, so every
        // other digit there leads to a grid that cannot be finished.
        int square = -1;
        for (int i = 0; i < SudokuGrid::kCells; ++i)
            if (digits[std::size_t(i)] == 0
                && (square < 0
                    || std::popcount(notes[std::size_t(i)]) < std::popcount(notes[std::size_t(square)])))
                square = i;
        sudoku::Step step;
        step.technique = sudoku::Technique::Trial;
        step.square = square;
        step.digit = m_grid.solution(square / SudokuGrid::kSize, square % SudokuGrid::kSize);
        step.digits = notes[std::size_t(square)];
        steps.push_back(step);
    }
    std::vector<HintPart> parts;
    for (const sudoku::Step& step : steps) {
        parts.push_back({ step, notes, answerFor(step, notes, digits) });
        sudoku::apply(step, digits, notes);
    }
    return parts;
}

void SudokuView::showHint()
{
    if (m_solved || m_clock.paused())
        return;
    if (m_hint.step() == BoardHint::Step::Why && m_hintAt + 1 < m_hintParts.size()) {
        ++m_hintAt;
        m_hint.begin(m_hintParts[m_hintAt].answer);
        return;
    }
    if (m_hint.step() != BoardHint::Step::Off) {
        m_hint.press({});
        return;
    }
    ++m_hintsUsed;
    if (const int wrong = m_grid.wrongSquare(); wrong >= 0) {
        // Every step after a wrong digit would be wrong as well.
        const QString digit = QString::number(m_grid.digits()[std::size_t(wrong)]);
        BoardHint::Answer a;
        a.where = squareRect(wrong);
        a.whichText = tr("One of the digits you wrote is not right. Press Hint again to see which.");
        a.whereText = tr("It is the ringed %1. Press Hint again to see why.").arg(digit);
        a.whyText = tr("With %1 in this square the puzzle cannot be finished. Take it out and carry on.").arg(digit);
        m_hint.begin(a);
    } else {
        m_hintParts = hintParts();
        m_hintAt = 0;
        m_hint.begin(m_hintParts.front().answer);
    }
    refresh();
}

void SudokuView::checkSolved()
{
    if (!m_grid.solved() || m_solved)
        return;

    m_clock.stop(); // the time on the solving move stays put
    m_solved = true;
    m_tick->stop();
    const int seconds = int(elapsedMs() / 1000);
    Sound::instance().play(Sound::kWin);
    const bool newBest = Scores::instance().recordLow(levelKey(m_level), seconds);
    refresh();

    if (m_announced)
        return;
    m_announced = true;
    announceEndLater(
        200, tr("Solved"), tr("Puzzle complete!"),
        [this, seconds, newBest] {
            return newBest ? tr("Time: %n seconds — a new best!", nullptr, seconds)
                           : tr("Time: %n seconds.   Best: %1.", nullptr, seconds)
                                 .arg(Scores::instance().best(levelKey(m_level), seconds));
        },
        tr("New Puzzle"), [this] { newGame(m_level); });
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
    if (m_hintsUsed > 0)
        line = tr("%1   Hints %2").arg(line).arg(m_hintsUsed);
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
    if (m_clock.paused()) {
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

    // Under the digits, so none fades while a glint passes.
    m_settle.paintGlints(p);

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
                Settle::drawTextSettled(p, box, m_settle.settled(box, SudokuGrid::index(row, col)), Qt::AlignCenter,
                                        QString::number(v));
                continue;
            }

            const std::uint16_t marks = marksShownAt(row, col);
            if (marks == 0)
                continue;
            p.setFont(pencilFont);
            paintMarks(p, box, SudokuGrid::index(row, col), marks);
        }
    }

    const bool legible = Legibility::instance().enabled();
    const QSize grid(SudokuGrid::kSize, SudokuGrid::kSize);
    paintHintDigit(p, digitFont);
    m_hint.paintRings(p, QRectF(r), grid, legible);
    paintPad(p);
    const QRectF surface(rect());
    const double frame = kFrameWidth + kFrameMargin;
    // A digit is read; an empty square may still hold notes.
    std::vector<int> worth;
    if (!m_hint.sentence().isEmpty())
        for (int i = 0; i < SudokuGrid::kSize * SudokuGrid::kSize; ++i)
            worth.push_back(m_grid.value(i / SudokuGrid::kSize, i % SudokuGrid::kSize) != 0           ? 3
                                : marksShownAt(i / SudokuGrid::kSize, i % SudokuGrid::kSize) != 0 ? 1
                                                                                                  : 0);
    m_hint.paintSentence(p, BoardHint::besideBoard(QRectF(r).adjusted(-frame, -frame, frame, frame), surface),
                         QRectF(r), grid, surface, legible, worth);
}

// The digit a hint gives, in its square but not yet written there.
void SudokuView::paintHintDigit(QPainter& p, const QFont& digitFont) const
{
    const HintPart* part = hintPart();
    if (part == nullptr || !part->step.places() || m_hint.step() != BoardHint::Step::Why)
        return;
    const QRectF box = cellRect(part->step.square / SudokuGrid::kSize, part->step.square % SudokuGrid::kSize);
    p.fillRect(box.adjusted(2, 2, -2, -2), QColor(0xd3, 0xee, 0xe2));
    QFont f = digitFont;
    f.setBold(true);
    p.setFont(f);
    p.setPen(kHintInk);
    p.drawText(box, Qt::AlignCenter, QString::number(part->step.digit));
}

void SudokuView::paintMarks(QPainter& p, const QRectF& box, int square, std::uint16_t marks) const
{
    const double third = box.width() / 3;
    // From a hint's second step on: the notes its pattern is made of are
    // tinted, and the ones it rules out are crossed out.
    std::uint16_t pattern = 0;
    std::uint16_t gone = 0;
    const HintPart* part = hintPart();
    if (part != nullptr && !part->step.places() && m_hint.step() != BoardHint::Step::Which) {
        const std::vector<int>& squares = part->step.squares;
        if (std::find(squares.begin(), squares.end(), square) != squares.end())
            pattern = part->step.technique == sudoku::Technique::YWing ? marks : part->step.digits;
        for (const auto& [at, out] : part->step.removed)
            if (at == square)
                gone = out;
    }
    for (int d = 1; d <= 9; ++d) {
        const auto bit = std::uint16_t(1u << unsigned(d - 1));
        if (!(marks & bit))
            continue;
        const int mr = (d - 1) / 3;
        const int mc = (d - 1) % 3;
        const QRectF at(box.x() + mc * third, box.y() + mr * third, third, third);
        const bool lit = (pattern & bit) != 0;
        if (lit)
            p.fillRect(at.adjusted(1, 1, -1, -1), QColor(0xb9, 0xe6, 0xd4));
        p.setPen((gone & bit) != 0 ? kErrorInk : lit ? kHintInk : kPencilInk);
        // TextDontClip: the mark is centred on its third but allowed to
        // paint outside it, because the font's line box is taller than
        // the digit's ink. Without this the legible size is clipped to
        // the third and loses the top of every mark.
        p.drawText(at, Qt::AlignCenter | Qt::TextDontClip, QString::number(d));
        if ((gone & bit) != 0) {
            p.setPen(QPen(kErrorInk, std::max(1.5, box.width() * 0.03), Qt::SolidLine, Qt::RoundCap));
            const double in = third * 0.18;
            // One stroke, so the digit under it can still be read.
            p.drawLine(at.topRight() + QPointF(-in, in), at.bottomLeft() + QPointF(in, -in));
        }
    }
}

// ---------------------------------------------------------------------------
// Input
// ---------------------------------------------------------------------------

void SudokuView::mousePressEvent(QMouseEvent* event)
{
    if (m_clock.paused())
        return;
    // In a narrow window the hint's words lie over some squares: a click on
    // them only puts them away.
    if (m_hint.step() != BoardHint::Step::Off && m_hint.plate().contains(event->position())) {
        clearHint();
        return;
    }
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
    if (m_clock.paused()) {
        QWidget::keyPressEvent(event);
        return;
    }
    switch (event->key()) {
    case Qt::Key_Left:  m_col = std::max(0, m_col - 1); break;
    case Qt::Key_Right: m_col = std::min(SudokuGrid::kSize - 1, m_col + 1); break;
    case Qt::Key_Up:    m_row = std::max(0, m_row - 1); break;
    case Qt::Key_Down:  m_row = std::min(SudokuGrid::kSize - 1, m_row + 1); break;
    case Qt::Key_H:
        showHint();
        return;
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
    if (m_solved || m_saveStatus == SaveStatus::Refused)
        return {};

    QByteArray blob;
    QDataStream out(&blob, QIODevice::WriteOnly);
    out.setVersion(QDataStream::Qt_6_0);
    out << quint32(2);
    m_grid.save(out);
    out << qint8(m_level) << qint8(m_row) << qint8(m_col) << qint8(m_pencil ? 1 : 0)
        << qint8(m_highlightErrors ? 1 : 0) << qint8(m_announced ? 1 : 0)
        << qint8(m_clock.paused() ? 1 : 0);
    // elapsedMs(), the whole time: the banked part alone is missing whatever
    // the clock has run since it was banked, so saving it would give the
    // player back time they had already spent.
    out << qint64(elapsedMs());
    // Version 2 (GHUB-0447): struck-out marks, and what Undo and Redo can reach.
    m_grid.saveHistory(out);
    return blob;
}

bool SudokuView::restoreState(const QByteArray& blob)
{
    if (m_saveStatus == SaveStatus::Fresh)
        m_saveStatus = SaveStatus::Refused;
    QDataStream in(blob);
    in.setVersion(QDataStream::Qt_6_0);
    quint32 version = 0;
    in >> version;
    if (version < 1 || version > 2 || in.status() != QDataStream::Ok)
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
    // Damage to the history costs the history alone.
    if (version >= 2)
        grid.loadHistory(in);

    clearHint();
    m_settle.clear();
    m_hintsUsed = 0;
    m_saveStatus = SaveStatus::Playing;
    m_grid = grid;
    m_level = SudokuGrid::Level(level);
    m_row = row;
    m_col = col;
    m_pencil = pencil == 1;
    m_highlightErrors = highlight == 1;
    m_announced = announced == 1;
    m_solved = false;

    // Suspended, with the clock banked: the hub calls activate() straight
    // after this and that is what picks it up. Starting it here as well would
    // charge the player for the moment in between.
    m_clock.restore(elapsed);
    m_clock.setPaused(paused == 1);
    m_tick->stop();
    // The toolbar has to agree with the board it is now sitting above -- all
    // four pieces of state restoreState() sets, not just the clock.
    if (m_pauseAction != nullptr)
        m_pauseAction->setChecked(m_clock.paused());
    if (m_pencilAction != nullptr)
        m_pencilAction->setChecked(m_pencil);
    if (m_errorsAction != nullptr) {
        const QSignalBlocker blocker(m_errorsAction);
        m_errorsAction->setChecked(m_highlightErrors);
    }
    if (m_levelGroup != nullptr)
        m_levelGroup->actions().at(int(m_level))->setChecked(true);
    update();
    refresh();
    return true;
}
