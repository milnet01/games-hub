#include "freecellview.h"
#include "freecell/freecellsolver.h"
#include "freecell/freecelltable.h"

#include "legibility.h"
#include "cards/cardart.h"
#include "cards/cardcodec.h"
#include "scores.h"
#include "sound.h"
#include "theme.h"

#include <QDataStream>
#include <QIODevice>
#include <QKeyEvent>
#include <QMouseEvent>
#include <QPainter>
#include <QSettings>
#include <QPushButton>
#include <QTimer>

#include <algorithm>
#include <cmath>

namespace {
// A function for the reason scores.h's own key helpers are: nothing is built
// at static-initialisation time.
QString winnableKey() { return QStringLiteral("freecell/winnable_only"); } // untranslated: settings key
constexpr double kMargin = 12.0;
constexpr double kDragThreshold = 4.0;
}

FreeCellView::FreeCellView(QWidget* parent)
    : GameView(parent)
{
    setMinimumSize(FreeCellView::minimumSizeHint());
    // Without it setFocus() does nothing and no key ever arrives (GHUB-0168).
    setFocusPolicy(Qt::StrongFocus);
    buildActions();
    dealTable();
}

void FreeCellView::buildActions()
{
    auto* newAction = new QAction(tr("New Deal"), this);
    newAction->setShortcut(QKeySequence::New);
    connect(newAction, &QAction::triggered, this, &FreeCellView::newGame);
    m_actions.append(newAction);

    m_undoAction = new QAction(tr("Undo"), this);
    m_undoAction->setShortcut(QKeySequence::Undo);
    m_undoAction->setEnabled(false);
    connect(m_undoAction, &QAction::triggered, this, &FreeCellView::undo);
    m_actions.append(m_undoAction);

    // H: free in every solitaire, and the key Mahjong Solitaire's Hint uses.
    auto* hint = new QAction(tr("Hint"), this);
    hint->setToolTip(tr("Show a good move and why (H)"));
    connect(hint, &QAction::triggered, this, &FreeCellView::showHint);
    m_actions.append(hint);

    // GHUB-0440: the statistics, large on the table.
    auto* stats = new QAction(tr("Statistics"), this);
    stats->setToolTip(tr("Games played and won, wins in a row and the best time"));
    connect(stats, &QAction::triggered, this, &FreeCellView::showStatistics);
    m_actions.append(stats);
    m_celebration.onNewDeal = [this] { newGame(); };

    // GHUB-0439: kept between sessions, and like the other deal choices it
    // starts a new deal, so the table on show is always the kind chosen.
    m_winnableOnly = QSettings().value(winnableKey(), false).toBool();
    auto* winnable = new QAction(tr("Winnable Deals Only"), this);
    winnable->setObjectName(QStringLiteral("freecell-winnable-only"));
    winnable->setToolTip(tr("Deal only games the computer has found a way to win"));
    winnable->setCheckable(true);
    winnable->setChecked(m_winnableOnly);
    connect(winnable, &QAction::toggled, this, [this](bool on) {
        m_winnableOnly = on;
        QSettings().setValue(winnableKey(), on);
        newGame();
    });
    m_actions.append(winnable);
}

// GHUB-0016. The rules as FreeCellTable enforces them and the controls as the
// mouse and key handlers below take them.
QString FreeCellView::rulesText() const
{
    return tr(
        "<h3>The aim</h3>"
        "<p>Move all the cards onto the four foundations. A foundation is a pile at "
        "the top right that is built up in one suit, from the Ace to the King.</p>"

        "<h3>How it plays</h3>"
        "<p>The whole pack is dealt face up into eight columns, called the tableau. "
        "Nothing is hidden, so you can plan every move. There is no stock.</p>"
        "<p>At the top left are four free cells. Each free cell can hold one card "
        "while you make room.</p>"
        "<ul>"
        "<li>In a column, a card goes on a card one rank higher and of the other "
        "colour. A red six goes on a black seven.</li>"
        "<li>Any card can go into an empty free cell or an empty column.</li>"
        "<li>A foundation starts with an Ace. After that it takes the next card of "
        "the same suit.</li>"
        "<li>The top card of a foundation can be taken back down if you need "
        "it.</li>"
        "</ul>"
        "<p><b>Moving several cards at once.</b> You can move a run of cards from the "
        "end of a column when they go down in order and change colour each time. "
        "The game moves them for you through the free space on the table. How many "
        "you can move depends on that space:</p>"
        "<ul>"
        "<li>Start with one card, plus one for each empty free cell.</li>"
        "<li>Double that for each empty column.</li>"
        "<li>When the run is going into an empty column, that column does not "
        "count.</li>"
        "</ul>"
        "<p>For example, with two empty free cells and one empty column you can move "
        "six cards onto another column. If a run is too long, the game tells you how "
        "many cards would fit.</p>"
        "<p>You win when all fifty-two cards are on the foundations. The game counts "
        "your moves. Fewer is better, and your best is kept.</p>"

        "<h3>Controls</h3>"
        "<p><b>With the mouse:</b></p>"
        "<ul>"
        "<li>Drag a card to move it. Dragging a card in a column takes the cards on "
        "top of it too. You can let go anywhere along the column you want.</li>"
        "<li>Or click a card to pick it up, then click where it should go. If it "
        "cannot go there, you keep holding it. Click its own pile, or the empty "
        "table, to put it back.</li>"
        "<li>Double-click the last card of a column, or a card in a free cell, to "
        "send it to a foundation.</li>"
        "</ul>"
        "<p><b>With the keyboard:</b></p>"
        "<ul>"
        "<li>When you use the keys, a gold frame shows where you are.</li>"
        "<li>Left and Right arrows move between piles. The top row is the four free "
        "cells and then the four foundations. The lower row is the eight "
        "columns.</li>"
        "<li>Down arrow moves from the top row into the column below. Up and Down "
        "arrows move along the cards at the end of a column that can move together. "
        "Up arrow from the highest of them goes to the top row.</li>"
        "<li>Space or Enter on a card picks it up, with the cards on top of it. Move "
        "to another pile and press Space or Enter again to put them down.</li>"
        "<li>Escape puts held cards back where they came from.</li>"
        "</ul>"
        "<p><b>On the toolbar:</b></p>"
        "<ul>"
        "<li>New Deal starts a fresh game. Ctrl+N does the same.</li>"
        "<li>Winnable Deals Only deals only games the computer has found a way to win. "
        "The choice is kept, and the status line says Winnable deal when it holds.</li>"
        "<li>Hint, or the H key, rings a card and then where it can go, and says why on the "
        "table. Hints are counted beside the score and cost nothing.</li>"
        "<li>Statistics shows, large on the table, the games you have played and won, your "
        "win rate, your wins in a row and your best time. A game counts once you move a "
        "card; starting a new deal before winning ends your run of wins. When you win, the "
        "cards fall across the table; any key or click skips to your statistics.</li>"
        "<li>Undo takes back your last move. Ctrl+Z does the same. You can undo many "
        "moves in a row.</li>"
        "</ul>");
}

void FreeCellView::newGame()
{
    dealTable();
    launchDeal();
}

void FreeCellView::dealTable()
{
    // Before the deal, not after: settling puts a held run back on the table
    // it came from, and after a deal that is a fresh table it never left.
    settleForChange();
    m_resumed = false;
    m_celebration.stop();
    m_record.newDeal();
    m_hintsUsed = 0;
    // Proved winnable, or an ordinary deal when that is not asked for or no
    // proof came within the search's bound.
    m_dealProven = false;
    if (m_winnableOnly)
        m_dealProven = freecellsolver::dealWinnable(m_table);
    else
        m_table.deal();
    Sound::instance().play(Sound::kShuffle);
    m_cursorCol = 0;
    m_cursorDepth = 99;
    clampCursor();
    m_won = false;
    m_undoAction->setEnabled(false);

    update();
    refresh();
}

void FreeCellView::activate()
{
    m_record.resume();
    refresh();
}

void FreeCellView::undo()
{
    if (!m_table.canUndo())
        return;
    m_celebration.stop();
    // A held run goes back first, which also drops the snapshot its lift
    // banked -- otherwise Undo would undo the lift and leave the run in hand.
    settleForChange();
    if (!m_table.canUndo()) {
        m_undoAction->setEnabled(false);
        update();
        return;
    }
    m_table.undo();
    clampCursor();
    m_won = m_table.won();
    m_undoAction->setEnabled(m_table.canUndo());
    update();
    refresh();
}

// ---------------------------------------------------------------------------
// Saving
// ---------------------------------------------------------------------------

// The table, not the moves that made it — see KlondikeView::saveState for why
// the card games save differently from Chess.
QByteArray FreeCellView::saveState() const
{
    // A run held up banked an undo snapshot as it was lifted, but nothing has
    // moved until it lands (GHUB-0069).
    const bool touched = m_table.undoDepth() > (holdingARun() ? 1u : 0u);
    if (m_won || (!touched && !m_resumed))
        return {};

    // A run lifted in mid-drag belongs to the pile it came from until it is
    // dropped; closing the window while holding it must not lose the cards.
    const auto pile = [this](PileKind kind, int index) {
        std::vector<Card> cards = pileFor(kind, index);
        if ((m_dragging || m_keyHolding) && m_dragFrom.kind == kind && m_dragFrom.pile == index)
            cards.insert(cards.end(), m_drag.begin(), m_drag.end());
        return cards;
    };

    QByteArray blob;
    QDataStream out(&blob, QIODevice::WriteOnly);
    out.setVersion(QDataStream::Qt_6_0);
    // Version 2 appends the keyboard cursor, last; a version-1 save still
    // loads, with the cursor where a fresh deal puts it.
    out << quint32(2) << qint32(m_table.moves());
    for (int col = 0; col < kColumns; ++col)
        cardcodec::writePile(out, pile(PileKind::Column, col));
    for (int i = 0; i < kCells; ++i)
        cardcodec::writePile(out, pile(PileKind::Cell, i));
    for (int f = 0; f < kFoundations; ++f)
        cardcodec::writePile(out, pile(PileKind::Foundation, f));
    out << qint8(m_cursorCol) << qint8(m_cursorDepth);
    return blob;
}

bool FreeCellView::restoreState(const QByteArray& blob)
{
    QDataStream in(blob);
    in.setVersion(QDataStream::Qt_6_0);
    quint32 version = 0;
    qint32 moves = 0;
    in >> version >> moves;
    if ((version != 1 && version != 2) || in.status() != QDataStream::Ok || moves < 0)
        return false;

    // Read into a table of its own, so a blob that turns out to be nonsense
    // leaves the deal already on screen alone.
    std::array<std::vector<Card>, kColumns> columns;
    std::array<std::vector<Card>, kCells> cells;
    std::array<std::vector<Card>, kFoundations> foundations;
    if (!cardcodec::readPiles(in, columns) || !cardcodec::readPiles(in, cells)
        || !cardcodec::readPiles(in, foundations))
        return false;
    qint8 cursorCol = 0;
    qint8 cursorDepth = 99;
    if (version >= 2) {
        in >> cursorCol >> cursorDepth;
        if (in.status() != QDataStream::Ok || cursorCol < 0 || cursorCol >= kColumns
            || cursorDepth < -1)
            return false;
    }

    // The table decides whether this is a position the rules could have
    // produced -- a cell holding one card at most, and the whole pack back,
    // because FreeCell never takes a card out of play.
    if (!m_table.restore(columns, cells, foundations, int(moves)))
        return false;

    // A dealt card in the air would land on an address that now means
    // nothing, as Spider, Klondike and Pyramid already clear (GHUB-0302).
    cardflight::landFlights(m_flights, m_flightTimer);
    m_settle.clear();

    m_drag.clear();
    m_dragging = false;
    m_pressValid = false;
    m_keyHolding = false;
    m_cursorCol = cursorCol;
    m_cursorDepth = cursorDepth;
    clampCursor();
    m_won = false;
    m_resumed = true;
    m_celebration.stop();
    m_record.newDeal();
    m_record.restored();
    m_hintsUsed = 0;
    m_dealProven = false; // a saved deal carries no proof
    m_undoAction->setEnabled(false);
    update();
    refresh();
    return true;
}

// ---------------------------------------------------------------------------
// Geometry
// ---------------------------------------------------------------------------

double FreeCellView::cardWidth() const
{
    constexpr double kRowCost = kColumns + (kColumns - 1) * 0.12;
    const double byWidth = (width() - 2 * kMargin) / kRowCost;
    // The caption's strip comes off the height before the card is sized: the
    // piles are anchored to the top, so a smaller card is what keeps the tail
    // of a long column clear of the sentence under it.
    //
    // What the height must hold, in card heights: the cell/foundation row, the
    // gap under it, then the longest column the deal makes — six fan steps and
    // one whole card. The figure used to be a flat 2.5, which is a header plus
    // about two cards of fan, and the game deals seven.
    constexpr double kHeightCost =
        1.0 + kHeaderGap + (kLongestDealtColumn - 1) * kFanStep + 1.0;
    const double byHeight =
        (height() - 2 * kMargin - captionBand(QRectF(rect()))) / (CardArt::kAspect * kHeightCost);
    return std::max(32.0, std::min(byWidth, byHeight));
}

QRectF FreeCellView::pileOrigin(PileKind kind, int pile) const
{
    const double w = cardWidth();
    const double h = cardHeight();
    const double step = w * 1.12;

    switch (kind) {
    case PileKind::Cell:
        return { kMargin + step * pile, kMargin, w, h };
    case PileKind::Foundation:
        return { kMargin + step * (kCells + pile), kMargin, w, h };
    case PileKind::Column:
        return { kMargin + step * pile, kMargin + h + h * kHeaderGap, w, h };
    }
    return {};
}

double FreeCellView::deepestColumnBottom() const
{
    double deepest = 0.0;
    for (int col = 0; col < kColumns; ++col) {
        const std::vector<Card>& column = m_table.columns()[std::size_t(col)];
        if (!column.empty())
            deepest = std::max(deepest, cardRect(col, int(column.size()) - 1).bottom());
    }
    return deepest;
}

double FreeCellView::roomForColumns() const
{
    return height() - kMargin - captionBand(QRectF(rect()));
}

double FreeCellView::fanStep(int column) const
{
    const double full = fanStep();
    const int n = int(m_table.columns()[std::size_t(column)].size());
    if (n < 2)
        return full;
    const double top = pileOrigin(PileKind::Column, column).top();
    const double room =
        height() - kMargin - captionBand(QRectF(rect())) - top - cardHeight();
    return std::max(1.0, std::min(full, room / (n - 1)));
}

QRectF FreeCellView::cardRect(int column, int index) const
{
    QRectF r = pileOrigin(PileKind::Column, column);
    r.moveTop(r.top() + index * fanStep(column));
    return r;
}

FreeCellView::Spot FreeCellView::hitTest(QPointF pos) const
{
    for (int col = 0; col < kColumns; ++col) {
        const std::vector<Card>& column = m_table.columns()[std::size_t(col)];
        for (int i = int(column.size()) - 1; i >= 0; --i)
            if (cardRect(col, i).contains(pos))
                return { PileKind::Column, col, i, true };
        if (column.empty() && pileOrigin(PileKind::Column, col).contains(pos))
            return { PileKind::Column, col, -1, true };
    }
    for (int i = 0; i < kCells; ++i)
        if (pileOrigin(PileKind::Cell, i).contains(pos))
            return { PileKind::Cell, i, int(m_table.cells()[std::size_t(i)].size()) - 1, true };
    for (int i = 0; i < kFoundations; ++i)
        if (pileOrigin(PileKind::Foundation, i).contains(pos))
            return { PileKind::Foundation, i, int(m_table.foundations()[std::size_t(i)].size()) - 1, true };
    return {};
}

// ---------------------------------------------------------------------------
// Rules
// ---------------------------------------------------------------------------

void FreeCellView::checkWin()
{
    if (!m_table.won() || m_won)
        return;

    m_won = true;
    Sound::instance().play(Sound::kWin);
    const bool newBest = Scores::instance().recordLow(
        QStringLiteral("freecell/best_moves"), m_table.moves()); // untranslated: settings key
    refresh();

    // GHUB-0440: the cards fall, and the statistics follow on the table.
    const QString note = newBest ? tr("Moves: %1 — a new best!").arg(m_table.moves())
                                 : tr("Moves: %1.   Best: %2.")
                                       .arg(m_table.moves())
                                       .arg(Scores::instance().best(
                                           QStringLiteral("freecell/best_moves"))); // untranslated: settings key
    const SolitaireRecord::Win win = m_record.won();
    // The last card home lands at once: the cards leave from where it lands.
    cardflight::landFlights(m_flights, m_flightTimer);
    m_settle.clear();
    m_celebration.start(celebrationPiles(),
                        WinCelebration::winPanel(tr("Every card home!"), note, win, m_record.stats()));
}

void FreeCellView::refresh(const QString& message)
{
    m_hint.clear(); // the table changed under it
    // The first move of a deal counts it as played (GHUB-0440).
    if (!m_won && m_table.undoDepth() > (holdingARun() ? 1u : 0u))
        m_record.moved();
    int done = 0;
    for (const auto& f : m_table.foundations())
        done += int(f.size());
    int freeCells = 0;
    for (const auto& c : m_table.cells())
        if (c.empty())
            ++freeCells;

    QString line = message.isEmpty()
        ? tr("%1   Home %2/52   Free cells %3   Moves %4")
              .arg(m_won ? tr("Solved!") : tr("FreeCell"))
              .arg(done)
              .arg(freeCells)
              .arg(m_table.moves())
        : message;
    if (m_hintsUsed > 0)
        line = tr("%1   Hints %2").arg(line).arg(m_hintsUsed);
    if (m_dealProven && message.isEmpty())
        line = tr("%1   Winnable deal").arg(line);
    if (Scores::instance().has(QStringLiteral("freecell/best_moves"))) // untranslated: settings key
        line = tr("%1   Best %2")
                   .arg(line)
                   .arg(Scores::instance().best(
                       QStringLiteral("freecell/best_moves"))); // untranslated: settings key
    Q_EMIT statusChanged(line);
}

// ---------------------------------------------------------------------------
// Painting
// ---------------------------------------------------------------------------

void FreeCellView::paintEvent(QPaintEvent*)
{
    QPainter p(this);
    p.setRenderHint(QPainter::Antialiasing, true);
    Theme::paintFelt(p, rect(), Theme::kFeltGreenTop, Theme::kFeltGreenBottom);

    for (int i = 0; i < kCells; ++i) {
        const QRectF r = pileOrigin(PileKind::Cell, i);
        if (m_table.cells()[std::size_t(i)].empty())
            CardArt::paintSlot(p, r);
        else
            CardArt::paintFace(p, r, m_table.cells()[std::size_t(i)].back());
    }

    // One match per flight, so two identical cards in the air do not both
    // suppress the same destination copy. Reset every repaint.
    m_flightConsumed.assign(m_flights.size(), 0);

    for (int i = 0; i < kFoundations; ++i) {
        const QRectF r = pileOrigin(PileKind::Foundation, i);
        const std::vector<Card>& pile = m_table.foundations()[std::size_t(i)];
        // A foundation shows its top card only, so one still on its way here is
        // drawn a rank down until it lands — otherwise it is on screen twice.
        std::size_t shown = pile.size();
        if (shown > 0 && cardflight::suppressAt(m_flights, m_flightConsumed, i, pile.back()))
            --shown;
        shown = m_celebration.shownOn(i, shown); // GHUB-0440: its cards falling away
        if (shown == 0)
            CardArt::paintSlot(p, r, rankLabel(kAce));
        else
            CardArt::paintFace(p, r, pile[shown - 1]);
    }

    for (int col = 0; col < kColumns; ++col) {
        const std::vector<Card>& column = m_table.columns()[std::size_t(col)];
        if (column.empty()) {
            CardArt::paintSlot(p, pileOrigin(PileKind::Column, col));
            continue;
        }
        const int run = m_table.orderedRunLength(col);
        // A dealt card still in the air is not on the column yet. The cards
        // in the air are always the column's foot, since a deal lands each
        // column top first, so they are counted from the foot up.
        int shown = int(column.size());
        while (shown > 0
               && cardflight::suppressAt(m_flights, m_flightConsumed, kColumnKey + col,
                                         column[std::size_t(shown - 1)]))
            --shown;
        for (int i = 0; i < shown; ++i) {
            const QRectF r = cardRect(col, i);
            CardArt::paintFace(p, r, column[std::size_t(i)]);
            // Show where the liftable run begins, and whether it will fit.
            if (run > 1 && i == int(column.size()) - run) {
                const bool fits = run <= m_table.maxMoveSize(false);
                CardArt::paintHighlight(p, r,
                                        fits ? QColor(0xff, 0xd5, 0x4f, 170)
                                             : QColor(0xe8, 0x51, 0x4f, 130));
            }
        }
    }

    // Cards on their way home, above the table and below the hand.
    for (const cardflight::Flight& f : m_flights) {
        const QPointF at = cardflight::settlingPositionOf(f, cardflight::settleReach(cardHeight()));
        CardArt::paintFace(p, QRectF(at, QSizeF(cardWidth(), cardHeight())), f.card);
    }
    m_settle.paintGlints(p);

    if (m_dragging && !m_drag.empty()) {
        const double w = cardWidth();
        const double h = cardHeight();
        for (int i = 0; i < int(m_drag.size()); ++i) {
            const QRectF r(m_dragPos.x() - m_dragGrab.x(),
                           m_dragPos.y() - m_dragGrab.y() + i * fanStep(), w, h);
            p.save();
            p.setOpacity(0.96);
            CardArt::paintFace(p, r, m_drag[std::size_t(i)]);
            p.restore();
        }
    }

    // The keyboard's run and the cursor, over everything but the caption.
    if (!m_dragging) {
        if (m_keyHolding && !m_drag.empty()) {
            const QRectF first = heldLandingRect();
            for (int i = 0; i < int(m_drag.size()); ++i)
                CardArt::paintFace(p, first.translated(0, i * fanStep()), m_drag[std::size_t(i)]);
        }
        // Only once the keys are in use (GHUB-0219).
        if (keyCursorPainted())
            Theme::paintCardCursor(p, cursorRect(), Legibility::instance().enabled());
    }

    // GHUB-0438: the hint's rings, and its reason where the caption goes.
    m_hint.paintRings(p, Legibility::instance().enabled());
    if (m_hint.showing())
        m_hint.paintSentence(p, hintArea(), HintGlow::sentenceFont(font(), QRectF(rect()), Legibility::instance().enabled()));
    else
        paintStatusCaption(p, QRectF(rect()));
    // GHUB-0440: the falling cards and the statistics, over everything.
    m_celebration.paint(p);
}

std::vector<WinCelebration::Pile> FreeCellView::celebrationPiles() const
{
    std::vector<WinCelebration::Pile> piles;
    for (int i = 0; i < int(m_table.foundations().size()); ++i)
        piles.push_back({ pileOrigin(PileKind::Foundation, i), m_table.foundations()[std::size_t(i)] });
    return piles;
}

void FreeCellView::showStatistics()
{
    if (m_celebration.falling())
        return;
    m_celebration.showPanel(WinCelebration::statsPanel(tr("FreeCell statistics"), m_record.stats()));
}

// ---------------------------------------------------------------------------
// Interaction
// ---------------------------------------------------------------------------

void FreeCellView::mousePressEvent(QMouseEvent* event)
{
    if (event->button() != Qt::LeftButton)
        return;
    landDealtCards();

    m_pressPos = event->position();
    m_pressValid = false;
    const Spot s = hitTest(event->position());

    // A run already held, by a click or by the keyboard: this press says where
    // it goes (GHUB-0069). It is the press Space makes with the cursor there,
    // so a refused pile keeps the run in hand and its own pile puts it back.
    // A press on bare felt puts it back too.
    if (m_keyHolding) {
        if (s.valid) {
            moveCursorTo(s);
            pressAtCursor();
        } else {
            m_table.putBack(m_dragFrom.kind, m_dragFrom.pile, m_drag);
            m_keyHolding = false;
            m_drag.clear();
            m_undoAction->setEnabled(m_table.canUndo());
        }
        clampCursor();
        update();
        return;
    }

    if (!s.valid)
        return;
    moveCursorTo(s);
    update();
    if (s.index < 0)
        return;

    if (s.kind == PileKind::Column) {
        if (s.index < m_table.firstMovableIndex(s.pile)) {
            refresh(tr("Only a run in alternating colours moves together."));
            return;
        }
    } else if (s.index != int(pileFor(s.kind, s.pile).size()) - 1) {
        return;
    }

    m_dragFrom = s;
    m_pressValid = true;
    m_dragGrab = event->position()
        - (s.kind == PileKind::Column ? cardRect(s.pile, s.index) : pileOrigin(s.kind, s.pile))
              .topLeft();
}

void FreeCellView::mouseMoveEvent(QMouseEvent* event)
{
    if (!m_pressValid)
        return;

    if (!m_dragging) {
        const QPointF delta = event->position() - m_pressPos;
        if (std::hypot(delta.x(), delta.y()) < kDragThreshold)
            return;
        // The table lifts, and banks the undo snapshot BEFORE the cards leave
        // their pile: a snapshot taken at drop time is of a table the cards
        // have already left, and undoing the move would lose them.
        m_drag = m_table.lift(m_dragFrom.kind, m_dragFrom.pile, m_dragFrom.index);
        if (m_drag.empty())
            return;
        m_dragging = true;
    }

    m_dragPos = event->position();
    update();
}

void FreeCellView::mouseReleaseEvent(QMouseEvent* event)
{
    if (event->button() != Qt::LeftButton)
        return;
    if (!m_dragging) {
        // A press that never became a drag is a click, and a click on a card
        // picks it up (GHUB-0069): the press put the cursor on it, so this is
        // Space. The next click says where it goes.
        const bool click = m_pressValid;
        m_pressValid = false;
        if (click) {
            pressAtCursor();
            clampCursor();
            update();
        }
        return;
    }

    m_dragging = false;
    const QPointF drop = event->position();

    // The view decides WHICH pile the drop landed on; the table decides
    // whether the cards may go there.
    Spot target;
    for (int i = 0; i < kCells && !target.valid; ++i) {
        if (pileOrigin(PileKind::Cell, i).contains(drop))
            target = { PileKind::Cell, i, -1, true };
    }
    for (int f = 0; f < kFoundations && !target.valid; ++f) {
        if (pileOrigin(PileKind::Foundation, f).contains(drop))
            target = { PileKind::Foundation, f, -1, true };
    }
    for (int col = 0; col < kColumns && !target.valid; ++col) {
        QRectF zone = pileOrigin(PileKind::Column, col);
        const std::vector<Card>& column = m_table.columns()[std::size_t(col)];
        if (!column.empty())
            zone = zone.united(cardRect(col, int(column.size()) - 1));
        zone.setBottom(zone.bottom() + cardHeight() * 0.5);
        if (zone.contains(drop))
            target = { PileKind::Column, col, -1, true };
    }

    QString refusal;
    if (dropHeldOn(target, &refusal)) {
        m_undoAction->setEnabled(m_table.canUndo());
    } else {
        // Nothing happened, so the table takes the cards back and drops the
        // snapshot it banked when they were lifted.
        m_table.putBack(m_dragFrom.kind, m_dragFrom.pile, m_drag);
        m_undoAction->setEnabled(m_table.canUndo());
    }

    m_drag.clear();
    m_pressValid = false;
    clampCursor();
    update();
    refresh(refusal);
    checkWin();
}

bool FreeCellView::dropHeldOn(const Spot& target, QString* refusal)
{
    if (!target.valid || m_drag.empty())
        return false;

    bool placed = false;
    switch (target.kind) {
    case PileKind::Cell:
        placed = m_table.dropOnCell(m_drag, target.pile);
        break;
    case PileKind::Foundation:
        placed = m_table.dropOnFoundation(m_drag, target.pile);
        if (placed)
            m_settle.glint(target.pile);
        break;
    case PileKind::Column: {
        int limit = 0;
        placed = m_table.dropOnColumn(m_drag, target.pile, &limit);
        if (!placed && limit > 0 && refusal != nullptr) {
            // The singular is its own sentence: with no translation loaded, a
            // %n form prints its English source as written for every count.
            *refusal = limit == 1
                ? tr("Only 1 card can move at once — free a cell or a column.")
                : tr("Only %n cards can move at once — free a cell or a column.", nullptr, limit);
        }
        break;
    }
    }
    if (placed)
        Sound::instance().play(Sound::kCardPlace);
    return placed;
}

void FreeCellView::mouseDoubleClickEvent(QMouseEvent* event)
{
    if (event->button() != Qt::LeftButton)
        return;
    landDealtCards();
    // The first click of the pair picked the card up (GHUB-0069). Put it back
    // before looking, or the pile's top is the card beneath it and the send
    // below plays a card nobody pointed at.
    if (m_keyHolding) {
        m_table.putBack(m_dragFrom.kind, m_dragFrom.pile, m_drag);
        m_keyHolding = false;
        m_drag.clear();
        m_undoAction->setEnabled(m_table.canUndo());
        clampCursor();
        update();
    }
    const Spot s = hitTest(event->position());
    if (!s.valid || s.index < 0 || s.kind == PileKind::Foundation)
        return;
    // Where the card stands and what the foundations hold, BEFORE the move: a
    // successful send does not report where the card went, and afterwards
    // there is nothing left at the old address to measure.
    const std::vector<Card>& source = pileFor(s.kind, s.pile);
    if (source.empty())
        return;
    // sendToFoundation moves the pile's TOP card, so acting on a click that
    // landed anywhere else plays a card the player did not point at
    // (GHUB-0201, as Klondike since GHUB-0160). A buried card is a miss.
    if (s.index != int(source.size()) - 1)
        return;
    const Card moving = source.back();
    const QRectF fromRect = s.kind == PileKind::Column
        ? cardRect(s.pile, int(source.size()) - 1)
        : pileOrigin(s.kind, s.pile);
    std::array<std::size_t, kFoundations> before {};
    for (int f = 0; f < kFoundations; ++f)
        before[std::size_t(f)] = m_table.foundations()[std::size_t(f)].size();

    if (m_table.sendToFoundation(s.kind, s.pile)) {
        Sound::instance().play(Sound::kCardPlace);
        launchToFoundation(moving, fromRect, grownFoundation(before));
        m_undoAction->setEnabled(m_table.canUndo());
        update();
        refresh();
        checkWin();
    }
}

int FreeCellView::grownFoundation(const std::array<std::size_t, kFoundations>& before) const
{
    for (int f = 0; f < kFoundations; ++f) {
        if (m_table.foundations()[std::size_t(f)].size() > before[std::size_t(f)])
            return f;
    }
    return -1;
}

void FreeCellView::launchToFoundation(const Card& card, QRectF fromRect, int foundation)
{
    if (foundation < 0)
        return;

    cardflight::Flight f;
    f.card = card;
    f.from = fromRect.topLeft();
    f.to = pileOrigin(PileKind::Foundation, foundation).topLeft();
    f.destination = foundation;
    m_flights.push_back(f);
    startFlights();
    m_settle.glint(foundation, 1.0 / f.speed);
}

void FreeCellView::launchDeal()
{
    const QPointF from((width() - cardWidth()) / 2.0, pileOrigin(PileKind::Cell, 0).top());
    const auto& columns = m_table.columns();
    std::size_t deepest = 0;
    for (const std::vector<Card>& column : columns)
        deepest = std::max(deepest, column.size());
    int dealt = 0;
    for (std::size_t row = 0; row < deepest; ++row) {
        for (int col = 0; col < kColumns; ++col) {
            const std::vector<Card>& column = columns[std::size_t(col)];
            if (row >= column.size())
                continue;
            cardflight::Flight f;
            f.card = column[row];
            f.from = from;
            f.to = cardRect(col, int(row)).topLeft();
            f.delay = dealt++ * cardflight::kStagger;
            f.destination = kColumnKey + col;
            m_flights.push_back(f);
        }
    }
    startFlights();
}

void FreeCellView::startFlights()
{
    cardflight::startFlightTimer(m_flightTimer, this, m_flights);
}

void FreeCellView::landDealtCards()
{
    const auto dealt = std::remove_if(m_flights.begin(), m_flights.end(), [](const cardflight::Flight& f) {
        return f.destination >= kColumnKey;
    });
    if (dealt == m_flights.end())
        return;
    m_flights.erase(dealt, m_flights.end());
    if (m_flights.empty() && m_flightTimer != nullptr)
        m_flightTimer->stop();
    update();
}

void FreeCellView::settleForChange()
{
    // Two halves. A card in the air carries a destination captured when it
    // left, and the layout may be about to move under it. And a run held by
    // the drag or the keyboard has been LIFTED off its pile, so it goes back
    // there; putBack() also drops the snapshot the lift banked, since nothing
    // actually happened.
    cardflight::landFlights(m_flights, m_flightTimer);
    m_settle.clear();
    if ((m_dragging || m_keyHolding) && !m_drag.empty())
        m_table.putBack(m_dragFrom.kind, m_dragFrom.pile, m_drag);
    m_drag.clear();
    m_dragging = false;
    m_keyHolding = false;
    m_pressValid = false;
    m_hint.clear();
}

void FreeCellView::deactivate()
{
    m_record.suspend();
    m_celebration.skip();
    // The hub may resize this page while it is away.
    settleForChange();
}

void FreeCellView::applyLegibility(bool enabled)
{
    // Land them where the model already believes they are, then let the base
    // re-lay-out. Keeping them would put a card down at its old destination.
    settleForChange();
    GameView::applyLegibility(enabled);
}

// ---------------------------------------------------------------------------
// Keyboard (GHUB-0168): the boards' scheme, as in KlondikeView. Arrows move
// between the eight columns and up a column's liftable run to the top row;
// Space lifts, Space drops, Escape puts back.
// ---------------------------------------------------------------------------

FreeCellView::Spot FreeCellView::cursorPile() const
{
    if (m_cursorDepth < 0) {
        if (m_cursorCol < kCells)
            return { PileKind::Cell, m_cursorCol,
                     int(m_table.cells()[std::size_t(m_cursorCol)].size()) - 1, true };
        const int f = m_cursorCol - kCells;
        return { PileKind::Foundation, f,
                 int(m_table.foundations()[std::size_t(f)].size()) - 1, true };
    }
    const std::vector<Card>& column = m_table.columns()[std::size_t(m_cursorCol)];
    return { PileKind::Column, m_cursorCol, column.empty() ? -1 : m_cursorDepth, true };
}

void FreeCellView::clampCursor()
{
    m_cursorCol = std::clamp(m_cursorCol, 0, kColumns - 1);
    if (m_cursorDepth < 0) {
        m_cursorDepth = -1;
        return;
    }
    const std::vector<Card>& column = m_table.columns()[std::size_t(m_cursorCol)];
    if (column.empty()) {
        m_cursorDepth = 0;
        return;
    }
    const int last = int(column.size()) - 1;
    // Only the alternating run at the foot of a column comes away, so that is
    // the whole range the cursor can stand on -- and while a run is held the
    // cursor points at a pile, so it sits on the top.
    m_cursorDepth = m_keyHolding
        ? last
        : std::clamp(m_cursorDepth, m_table.firstMovableIndex(m_cursorCol), last);
}

void FreeCellView::moveCursorTo(const Spot& s)
{
    if (s.kind == PileKind::Column) {
        m_cursorCol = s.pile;
        m_cursorDepth = std::max(0, s.index);
    } else {
        m_cursorCol = s.kind == PileKind::Cell ? s.pile : kCells + s.pile;
        m_cursorDepth = -1;
    }
    clampCursor();
}

QRectF FreeCellView::cursorRect() const
{
    if (m_keyHolding && !m_drag.empty()) {
        const QRectF first = heldLandingRect();
        return first.united(first.translated(0, (int(m_drag.size()) - 1) * fanStep()));
    }
    const Spot s = cursorPile();
    return s.kind != PileKind::Column || s.index < 0
        ? pileOrigin(s.kind, s.pile)
        // The card and everything under it: what Space would lift.
        : cardRect(s.pile, s.index).united(cardRect(s.pile, int(pileFor(s.kind, s.pile).size()) - 1));
}

QRectF FreeCellView::heldLandingRect() const
{
    const Spot s = cursorPile();
    QRectF r = pileOrigin(s.kind, s.pile);
    if (s.kind == PileKind::Column && s.index >= 0) {
        const int last = int(pileFor(s.kind, s.pile).size()) - 1;
        r = cardRect(s.pile, last).translated(0, fanStep(s.pile));
    }
    // Raised off the pile, so it reads as held rather than as played.
    return r.translated(cardWidth() * 0.10, -cardHeight() * 0.06);
}

void FreeCellView::pressAtCursor()
{
    landDealtCards();
    if (m_keyHolding) {
        dropAtCursor();
        return;
    }
    const Spot s = cursorPile();
    if (s.index < 0)
        return;
    // Banks the undo snapshot before the cards leave, as a drag does.
    m_drag = m_table.lift(s.kind, s.pile, s.index);
    if (m_drag.empty())
        return;
    m_dragFrom = s;
    m_keyHolding = true;
    update();
}

void FreeCellView::dropAtCursor()
{
    const Spot s = cursorPile();
    if (s.kind == m_dragFrom.kind && s.pile == m_dragFrom.pile) {
        m_table.putBack(m_dragFrom.kind, m_dragFrom.pile, m_drag);
        m_keyHolding = false;
        m_drag.clear();
        m_undoAction->setEnabled(m_table.canUndo());
        return;
    }

    const int dropped = int(m_drag.size());
    QString refusal;
    // Not a legal home: keep holding, so the player can try another pile.
    if (!dropHeldOn(s, &refusal)) {
        if (!refusal.isEmpty())
            refresh(refusal);
        return;
    }

    m_keyHolding = false;
    m_drag.clear();
    // Onto the first card of the run it dropped, so Space can pick it up again.
    if (s.kind == PileKind::Column)
        m_cursorDepth = int(pileFor(s.kind, s.pile).size()) - dropped;
    m_undoAction->setEnabled(m_table.canUndo());
    refresh();
    checkWin();
}

void FreeCellView::keyPressEvent(QKeyEvent* event)
{
    if (m_dragging) {
        GameView::keyPressEvent(event);
        return;
    }
    if (event->key() != Qt::Key_H)
        m_hint.endRings();

    switch (event->key()) {
    case Qt::Key_Left:
        m_cursorCol = std::max(0, m_cursorCol - 1);
        if (m_cursorDepth >= 0)
            m_cursorDepth = 99; // the top of the new column; clamped
        break;
    case Qt::Key_Right:
        m_cursorCol = std::min(kColumns - 1, m_cursorCol + 1);
        if (m_cursorDepth >= 0)
            m_cursorDepth = 99;
        break;
    case Qt::Key_Up: {
        if (m_cursorDepth < 0)
            break;
        const bool canClimb = !m_keyHolding
            && !m_table.columns()[std::size_t(m_cursorCol)].empty()
            && m_cursorDepth > m_table.firstMovableIndex(m_cursorCol);
        if (canClimb)
            --m_cursorDepth;
        else
            m_cursorDepth = -1;
        break;
    }
    case Qt::Key_Down:
        if (m_cursorDepth < 0)
            m_cursorDepth = 99; // the top card of the column below; clamped
        else if (!m_keyHolding)
            ++m_cursorDepth;
        break;
    case Qt::Key_Space:
    case Qt::Key_Return:
    case Qt::Key_Enter:
        pressAtCursor();
        break;
    case Qt::Key_H:
        showHint();
        return;
    case Qt::Key_Escape:
        if (!canCancelWithEscape()) {
            GameView::keyPressEvent(event);
            return;
        }
        m_table.putBack(m_dragFrom.kind, m_dragFrom.pile, m_drag);
        m_keyHolding = false;
        m_drag.clear();
        m_undoAction->setEnabled(m_table.canUndo());
        break;
    default:
        GameView::keyPressEvent(event);
        return;
    }

    clampCursor();
    update();
}

void FreeCellView::resizeEvent(QResizeEvent* event)
{
    // Only once on screen: the size a hidden page is given before it is shown
    // is not a layout anybody watched the cards leave.
    if (isVisible() && !m_flights.empty()) {
        cardflight::landFlights(m_flights, m_flightTimer);
        update();
    }
    m_hint.clear(); // the rings were placed for the old layout
    m_celebration.dropPiles();
    GameView::resizeEvent(event);
}

// ---------------------------------------------------------------------------
// Hint (GHUB-0438)
// ---------------------------------------------------------------------------

std::vector<QRectF> FreeCellView::columnCardRectsForTest() const
{
    std::vector<QRectF> rects;
    for (int c = 0; c < kColumns; ++c)
        for (int i = 0; i < int(m_table.columns()[std::size_t(c)].size()); ++i)
            rects.push_back(cardRect(c, i));
    return rects;
}

QRectF FreeCellView::hintArea() const
{
    // Painted on every tick of the rings, and each choice lays the sentence
    // out a few dozen times, so the answer is kept until something it reads
    // changes.
    HintAreaKey key { m_hint.sentence(), size(), Legibility::instance().enabled(), {} };
    for (int c = 0; c < kColumns; ++c)
        key.counts[std::size_t(c)] = int(m_table.columns()[std::size_t(c)].size());
    if (key != m_hintAreaKey) {
        m_hintAreaKey = key;
        m_hintArea = roomiestHintArea();
    }
    return m_hintArea;
}

QRectF FreeCellView::roomiestHintArea() const
{
    // At 4K the card is sized by the height, so a dealt column reaches the
    // foot of the window and the felt under every column together is too
    // shallow for the sentence. The felt under any run of neighbouring
    // columns, and the strip right of the last, are offered too.
    std::array<double, kColumns> foot {};
    for (int c = 0; c < kColumns; ++c) {
        const int n = int(m_table.columns()[std::size_t(c)].size());
        foot[std::size_t(c)] = n > 0 ? cardRect(c, n - 1).bottom() : pileOrigin(PileKind::Column, c).bottom();
    }
    const double gap = cardWidth() * 0.12;
    const auto leftOf = [&](int c) { return c == 0 ? 0.0 : pileOrigin(PileKind::Column, c).left() - gap / 2; };
    const auto rightOf = [&](int c) {
        return c == kColumns - 1 ? double(width()) : pileOrigin(PileKind::Column, c).right() + gap / 2;
    };
    const auto under = [&](int first, int last) {
        const double top = *std::max_element(foot.begin() + first, foot.begin() + last + 1);
        return QRectF(leftOf(first), top, rightOf(last) - leftOf(first), std::max(0.0, height() - top));
    };
    // Under every column first: where it went before there was a choice, and
    // where it shrinks and overlaps when it fits nowhere.
    std::vector<QRectF> areas { under(0, kColumns - 1) };
    for (int first = 0; first < kColumns; ++first)
        for (int last = first; last < kColumns; ++last)
            if (first != 0 || last != kColumns - 1)
                areas.push_back(under(first, last));
    const double strip = pileOrigin(PileKind::Column, kColumns - 1).right() + gap / 2;
    areas.emplace_back(strip, 0.0, std::max(0.0, width() - strip), double(height()));
    return HintGlow::roomiestArea(areas, m_hint.sentence(),
                                  HintGlow::sentenceFont(font(), QRectF(rect()), Legibility::instance().enabled()));
}

void FreeCellView::showHint()
{
    if (m_dragging || m_won)
        return;
    settleForChange();
    const FreeCellTable::Hint h = m_table.hint();
    ++m_hintsUsed;
    refresh();

    QRectF card;
    QRectF target;
    HintPlace place = HintPlace::Nowhere;
    if (h.why != HintWhy::None) {
        if (h.fromKind == PileKind::Column) {
            // The run is ringed whole, from the card named down to the column's foot.
            const int last = int(m_table.columns()[std::size_t(h.fromPile)].size()) - 1;
            card = cardRect(h.fromPile, h.fromIndex).united(cardRect(h.fromPile, last));
        } else {
            card = pileOrigin(h.fromKind, h.fromPile);
        }
        if (h.toKind == PileKind::Column) {
            const std::vector<Card>& to = m_table.columns()[std::size_t(h.toPile)];
            place = to.empty() ? HintPlace::Space : HintPlace::OnCard;
            target = to.empty() ? pileOrigin(PileKind::Column, h.toPile) : cardRect(h.toPile, int(to.size()) - 1);
        } else {
            place = h.toKind == PileKind::Foundation ? HintPlace::Home : HintPlace::Cell;
            target = pileOrigin(h.toKind, h.toPile);
        }
    }
    m_hint.show(card, target, hintSentence(h.why, h.card, place, h.onto, h.freed));
}
