#include "klondikeview.h"
#include "klondike/klondikesolver.h"
#include "klondike/klondiketable.h"

#include "legibility.h"

#include <array>
#include "scores.h"
#include "sound.h"
#include "cards/cardart.h"
#include "cards/cardcodec.h"
#include "theme.h"

#include <QActionGroup>
#include <QDataStream>
#include <QIODevice>
#include <QKeyEvent>
#include <QPushButton>
#include <QMouseEvent>
#include <QPainter>
#include <QSettings>
#include <QTimer>

#include <algorithm>
#include <cmath>

namespace {
// A function for the reason scores.h's own key helpers are: nothing is built
// at static-initialisation time.
QString winnableKey() { return QStringLiteral("klondike/winnable_only"); } // untranslated: settings key
constexpr double kMargin = 14.0;

// The table's own counts, so a loop here and the pile it walks cannot disagree.
constexpr int kFoundations = KlondikeTable::kFoundations;
constexpr int kColumns = KlondikeTable::kColumns;

// A drag only starts once the pointer has actually moved, so a click that
// happens to wobble still counts as a click.
constexpr double kDragThreshold = 4.0;

// Seconds between the three cards of a draw-3 turn leaving the stock: longer
// than cardflight::kStagger, so the three read as three.
constexpr double kDrawStagger = 0.08;
}

KlondikeView::KlondikeView(QWidget* parent)
    : GameView(parent)
{
    setMinimumSize(KlondikeView::minimumSizeHint());
    setMouseTracking(true);
    // Without it setFocus() does nothing and no key ever arrives (GHUB-0168).
    setFocusPolicy(Qt::StrongFocus);
    m_table.setDrawCount(QSettings().value(QStringLiteral("klondike/drawCount"), 1).toInt());
    buildActions();
    dealTable();
}

void KlondikeView::buildActions()
{
    auto* newAction = new QAction(tr("New Deal"), this);
    newAction->setShortcut(QKeySequence::New);
    connect(newAction, &QAction::triggered, this, &KlondikeView::newGame);
    m_actions.append(newAction);

    m_undoAction = new QAction(tr("Undo"), this);
    m_undoAction->setShortcut(QKeySequence::Undo);
    m_undoAction->setEnabled(false);
    connect(m_undoAction, &QAction::triggered, this, &KlondikeView::undo);
    m_actions.append(m_undoAction);

    // H: free in every solitaire, and the key Mahjong Solitaire's Hint uses.
    auto* hint = new QAction(tr("Hint"), this);
    hint->setToolTip(tr("Show a good move and why (H)"));
    connect(hint, &QAction::triggered, this, &KlondikeView::showHint);
    m_actions.append(hint);

    // GHUB-0440: the statistics, large on the table.
    auto* stats = new QAction(tr("Statistics"), this);
    stats->setToolTip(tr("Games played and won, wins in a row and the best time"));
    connect(stats, &QAction::triggered, this, &KlondikeView::showStatistics);
    m_actions.append(stats);
    m_celebration.onNewDeal = [this] { newGame(); };

    auto* sep = new QAction(this);
    sep->setSeparator(true);
    m_actions.append(sep);

    auto* group = new QActionGroup(this);
    group->setExclusive(true);
    for (int n : { 1, 3 }) {
        auto* a = new QAction(tr("Draw %1").arg(n), this);
        // Object names, not labels: restoreState matches on these. A label is
        // what the player reads, so the Qt standard asks for tr() around it --
        // and adding it would break the match silently, leaving the toolbar
        // claiming a setting the resumed game is not playing. GHUB-0186, the
        // same shape GHUB-0154 fixed in Canasta.
        a->setObjectName(QStringLiteral("klondike-draw-%1").arg(n));
        a->setCheckable(true);
        a->setChecked(n == m_table.drawCount());
        group->addAction(a);
        connect(a, &QAction::triggered, this, [this, n] {
            m_table.setDrawCount(n);
            QSettings().setValue(QStringLiteral("klondike/drawCount"), n);
            newGame();
        });
        m_actions.append(a);
    }

    // GHUB-0439: kept between sessions, and like the other deal choices it
    // starts a new deal, so the table on show is always the kind chosen.
    m_winnableOnly = QSettings().value(winnableKey(), false).toBool();
    auto* winnable = new QAction(tr("Winnable Deals Only"), this);
    winnable->setObjectName(QStringLiteral("klondike-winnable-only"));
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

// GHUB-0016. The rules as KlondikeTable enforces them and the controls as the
// mouse and key handlers below take them.
QString KlondikeView::rulesText() const
{
    return tr(
        "<h3>The aim</h3>"
        "<p>Move all the cards onto the four foundations. A foundation is a pile at "
        "the top right that is built up in one suit, from the Ace to the King.</p>"

        "<h3>How it plays</h3>"
        "<p>The cards are dealt into seven columns, called the tableau. The first "
        "column has one card and each column after it has one more. Only the last "
        "card of each column is turned face up.</p>"
        "<p>The rest of the pack is the stock. It sits face down at the top left. "
        "Next to it is the waste, where cards from the stock are turned face up.</p>"
        "<ul>"
        "<li>In a column, a card goes on a card one rank higher and of the other "
        "colour. A red six goes on a black seven.</li>"
        "<li>You can move a single face-up card, or a face-up card together with "
        "every card on top of it.</li>"
        "<li>An empty column takes only a King, or a run that starts with a King.</li>"
        "<li>When you uncover a face-down card in a column, it turns face up by "
        "itself.</li>"
        "<li>A foundation starts with an Ace. After that it takes the next card of "
        "the same suit. Cards go to a foundation one at a time.</li>"
        "<li>The top card of the waste can go to a column or a foundation.</li>"
        "<li>The top card of a foundation can be taken back down to a column if you "
        "need it there.</li>"
        "</ul>"
        "<p>Each turn of the stock moves one card, or three, to the waste. You choose "
        "which with Draw 1 or Draw 3. When you play from a Draw 3 turn, only the top "
        "card of the waste can be used.</p>"
        "<p>When the stock is empty, the next turn puts the whole waste back as the "
        "stock, in the same order. You can go through the stock as many times as "
        "you like.</p>"
        "<p>You win when all fifty-two cards are on the foundations.</p>"
        "<p>The score goes up by ten for each card put on a foundation, by five for "
        "each card moved from the waste into a column, and by five for each card "
        "turned face up. Moving cards from one column to another scores nothing. "
        "Taking a card back down off a foundation costs fifteen, so it never pays "
        "to move a card down and up again. The score never drops below zero. "
        "Your best score is kept.</p>"

        "<h3>Controls</h3>"
        "<p><b>With the mouse:</b></p>"
        "<ul>"
        "<li>Click the stock to turn cards onto the waste. Click it when it is empty "
        "to turn the waste back over.</li>"
        "<li>Drag a card to move it. Dragging a card in a column takes the cards on "
        "top of it too. You can let go anywhere along the column you want.</li>"
        "<li>Or click a card to pick it up, then click where it should go. If it "
        "cannot go there, you keep holding it. Click its own pile, or the empty "
        "table, to put it back.</li>"
        "<li>Double-click the top card of a pile to send it to a foundation.</li>"
        "</ul>"
        "<p><b>With the keyboard:</b></p>"
        "<ul>"
        "<li>When you use the keys, a gold frame shows where you are. It starts on "
        "the stock.</li>"
        "<li>Left and Right arrows move between piles. The top row is the stock, the "
        "waste and the four foundations. The lower row is the seven columns.</li>"
        "<li>Down arrow moves from the top row into the column below. Up and Down "
        "arrows move along the face-up cards of a column. Up arrow from the highest "
        "of them goes to the top row.</li>"
        "<li>Space or Enter on the stock turns cards. On a card, it picks that card "
        "up, with any cards on top of it. Move to another pile and press Space or "
        "Enter again to put the cards down.</li>"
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
        "<li>Draw 1 and Draw 3 choose how many cards each turn of the stock shows. "
        "Changing it starts a new deal.</li>"
        "</ul>");
}

void KlondikeView::newGame()
{
    dealTable();
    launchDeal();
}

void KlondikeView::dealTable()
{
    // Before the deal, not after: settling puts a held run back on the table
    // it came from, and after a deal that is a fresh table it never left.
    settleForChange();
    m_resumed = false;
    m_celebration.stop();
    m_record.newDeal();
    // Proved winnable, or an ordinary deal when that is not asked for or no
    // proof came within the search's bound.
    m_dealProven = false;
    if (m_winnableOnly)
        m_dealProven = klondikesolver::dealWinnable(m_table);
    else
        m_table.deal();
    Sound::instance().play(Sound::kShuffle);
    m_cursorCol = 0;
    m_cursorDepth = -1;
    m_drag.clear();
    m_dragging = false;
    m_won = false;
    m_hintsUsed = 0;
    m_undoAction->setEnabled(false);

    update();
    refresh();
}

void KlondikeView::activate()
{
    m_record.resume();
    refresh();
}

void KlondikeView::undo()
{
    if (!m_table.canUndo())
        return;
    m_celebration.stop();
    settleForChange();
    m_table.undo();
    clampCursor();
    m_won = false;
    m_undoAction->setEnabled(m_table.canUndo());
    update();
    refresh();
}

// ---------------------------------------------------------------------------
// Saving
// ---------------------------------------------------------------------------

// The table, not the moves that made it.
//
// Chess saves its move list because replaying it rebuilds the undo stack and the
// repetition keys as a side effect. A solitaire keeps no move log, so the piles
// themselves are what gets written, and cardcodec's pack check stands in for
// Chess's legal-move check on the way back in. The undo history is deliberately
// not saved: a resumed deal starts a fresh one.
QByteArray KlondikeView::saveState() const
{
    // Nothing worth coming back to: a deal already solved, or one nobody has
    // touched. An empty state also clears whatever was stored before.
    // A run held up banked an undo snapshot as it was lifted, but nothing has
    // moved until it lands (GHUB-0069).
    const bool touched = m_table.undoDepth() > (holdingARun() ? 1u : 0u);
    if (m_won || (!touched && !m_resumed))
        return {};

    // A run lifted in mid-drag has been erased from its pile and is held until
    // it is dropped. Closing the window at that moment must not lose those
    // cards, so they go back onto the pile they came from.
    const auto pile = [this](PileKind kind, int index) {
        std::vector<Card> cards = pileFor(kind, index);
        if ((m_dragging || m_keyHolding) && m_dragFrom.kind == kind && m_dragFrom.pile == index)
            cards.insert(cards.end(), m_drag.begin(), m_drag.end());
        return cards;
    };

    QByteArray blob;
    QDataStream out(&blob, QIODevice::WriteOnly);
    out.setVersion(QDataStream::Qt_6_0);
    // Version 2 appends the keyboard cursor, last, so the render of a resumed
    // deal matches the one that was saved; a version-1 save still loads, with
    // the cursor where a fresh deal puts it.
    out << quint32(2) << qint32(m_table.drawCount()) << qint32(m_table.score());
    cardcodec::writePile(out, pile(PileKind::Stock, 0));
    cardcodec::writePile(out, pile(PileKind::Waste, 0));
    for (int f = 0; f < kFoundations; ++f)
        cardcodec::writePile(out, pile(PileKind::Foundation, f));
    for (int col = 0; col < kColumns; ++col)
        cardcodec::writePile(out, pile(PileKind::Tableau, col));
    out << qint8(m_cursorCol) << qint8(m_cursorDepth);
    return blob;
}

bool KlondikeView::restoreState(const QByteArray& blob)
{
    QDataStream in(blob);
    in.setVersion(QDataStream::Qt_6_0);
    quint32 version = 0;
    qint32 draw = 0;
    qint32 score = 0;
    in >> version >> draw >> score;
    if ((version != 1 && version != 2) || in.status() != QDataStream::Ok || (draw != 1 && draw != 3) || score < 0)
        return false;

    // Read into a table of its own, so a blob that turns out to be nonsense
    // leaves the deal already on screen alone.
    std::vector<Card> stock;
    std::vector<Card> waste;
    std::array<std::vector<Card>, kFoundations> foundations;
    std::array<std::vector<Card>, kColumns> tableau;
    if (!cardcodec::readPile(in, stock) || !cardcodec::readPile(in, waste)
        || !cardcodec::readPiles(in, foundations) || !cardcodec::readPiles(in, tableau))
        return false;
    qint8 cursorCol = 0;
    qint8 cursorDepth = -1;
    if (version >= 2) {
        in >> cursorCol >> cursorDepth;
        if (in.status() != QDataStream::Ok || cursorCol < 0 || cursorCol >= kColumns || cursorDepth < -1)
            return false;
    }

    // The table decides whether this is a position the rules could have
    // produced -- the whole pack back, because Klondike never takes a card out
    // of play.
    if (!m_table.restore(stock, waste, foundations, tableau, int(draw), int(score)))
        return false;

    // A card in the air would hide the restored pile's top until it landed,
    // at an address that now means nothing.
    cardflight::landFlights(m_flights, m_flightTimer);
    m_settle.clear();

    m_drag.clear();
    m_dragging = false;
    m_pressValid = false;
    m_keyHolding = false;
    m_won = false;
    m_resumed = true;
    m_celebration.stop();
    m_record.newDeal();
    m_record.restored();
    m_hintsUsed = 0;
    m_dealProven = false; // a saved deal carries no proof
    m_cursorCol = cursorCol;
    m_cursorDepth = cursorDepth;
    clampCursor();
    m_undoAction->setEnabled(false);
    const QString wanted = QStringLiteral("klondike-draw-%1").arg(m_table.drawCount()); // untranslated: an object name
    for (QAction* a : m_actions) {
        if (a->isCheckable() && a->objectName() == wanted)
            a->setChecked(true);
    }
    update();
    refresh();
    return true;
}

// ---------------------------------------------------------------------------
// Geometry
// ---------------------------------------------------------------------------

double KlondikeView::cardWidth() const
{
    // Seven columns plus the six gaps between them must fit the width. The gap
    // is itself a fraction of the card width, so the whole row costs
    // 7w + 6*(0.14w) = 7.84w — solving for that is what keeps the last column
    // and the fourth foundation on screen.
    constexpr double kRowCost = 7.0 + 6.0 * 0.14;
    const double byWidth = (width() - 2 * kMargin) / kRowCost;
    // The caption's strip comes off the height before the card is sized: the
    // piles are anchored to the top, so a smaller card is what keeps the tail
    // of a long column clear of the sentence under it.
    //
    // What the height must hold, in card heights: the stock/waste/foundation
    // row, the gap under it, then the longest column the deal makes — six
    // face-down steps and one whole card. The figure used to be a flat 2.6,
    // which a fresh deal cleared by about six pixels at the smallest window
    // and not at all once the window went wide and short.
    constexpr double kHeightCost = 1.0 + kGapRatio * kHeaderGap / CardArt::kAspect
        + (kLongestDealtColumn - 1) * kFaceDownStep + 1.0;
    const double byHeight =
        (height() - 2 * kMargin - captionBand(QRectF(rect()))) / (CardArt::kAspect * kHeightCost);
    return std::max(34.0, std::min(byWidth, byHeight));
}

QRectF KlondikeView::pileOrigin(PileKind kind, int pile) const
{
    const double w = cardWidth();
    const double h = cardHeight();
    const double step = w + gap();

    switch (kind) {
    case PileKind::Stock:
        return { kMargin, kMargin, w, h };
    case PileKind::Waste:
        return { kMargin + step, kMargin, w, h };
    case PileKind::Foundation:
        return { kMargin + step * (3 + pile), kMargin, w, h };
    case PileKind::Tableau:
        return { kMargin + step * pile, kMargin + h + gap() * kHeaderGap, w, h };
    }
    return {};
}

// Face-down cards in a column are packed tighter than face-up ones, which is
// what lets a long column still fit on screen.
double KlondikeView::fanStep(const std::vector<Card>& pile, int index) const
{
    return pile[std::size_t(index)].faceUp ? cardHeight() * kFaceUpStep
                                          : cardHeight() * kFaceDownStep;
}

double KlondikeView::deepestColumnBottom() const
{
    double deepest = 0.0;
    for (int col = 0; col < kColumns; ++col) {
        const std::vector<Card>& column = m_table.tableau()[std::size_t(col)];
        if (!column.empty())
            deepest = std::max(deepest,
                               cardRect(PileKind::Tableau, col, int(column.size()) - 1).bottom());
    }
    return deepest;
}

double KlondikeView::roomForColumns() const
{
    return height() - kMargin - captionBand(QRectF(rect()));
}

QRectF KlondikeView::cardRect(PileKind kind, int pile, int index) const
{
    QRectF r = pileOrigin(kind, pile);
    if (kind != PileKind::Tableau)
        return r;

    const std::vector<Card>& column = pileFor(kind, pile);
    const double scale = fanScale(column);
    double y = r.top();
    for (int i = 0; i < index && i < int(column.size()); ++i)
        y += fanStep(column, i) * scale;
    r.moveTop(y);
    return r;
}

// cardWidth() sizes the card for the DEAL -- six face-down steps and one whole
// card. Play grows a column past that: turning a face-down card more than
// doubles its step, and a king with its run onto an emptied column is routine.
// Sizing for the worst case instead would take width off every card at every
// window whether or not any column ever grew, and this game is read by pip
// pattern, so that trade is the wrong way round (GHUB-0089).
//
// So the cards keep their size and an overlong column tightens. FreeCell caps
// one step because its fan is uniform; Klondike's is not -- a face-down step
// and a face-up step differ by more than double -- so scaling the whole column
// is what keeps their RATIO, which is the thing that says at a glance how much
// of a column is still to turn.
double KlondikeView::fanScale(const std::vector<Card>& column) const
{
    if (column.size() < 2)
        return 1.0;
    double natural = 0.0;
    for (int i = 0; i < int(column.size()) - 1; ++i)
        natural += fanStep(column, i);
    if (natural <= 0.0)
        return 1.0;

    const double room =
        roomForColumns() - pileOrigin(PileKind::Tableau, 0).top() - cardHeight();
    if (natural <= room)
        return 1.0;
    // Never to nothing: a column stacked into one place is unreadable in a
    // different way, so at least a pixel per card survives. That floor can
    // still overflow at an absurd window shape, which is the same trade
    // FreeCell's own floor makes.
    return std::max(room, double(column.size() - 1)) / natural;
}

KlondikeView::Spot KlondikeView::hitTest(QPointF pos) const
{
    // Tableau first and from the bottom of each column up, so the card drawn
    // on top is the one that gets picked.
    for (int col = 0; col < kColumns; ++col) {
        const std::vector<Card>& column = m_table.tableau()[std::size_t(col)];
        for (int i = int(column.size()) - 1; i >= 0; --i) {
            if (cardRect(PileKind::Tableau, col, i).contains(pos))
                return { PileKind::Tableau, col, i, true };
        }
        if (column.empty() && pileOrigin(PileKind::Tableau, col).contains(pos))
            return { PileKind::Tableau, col, -1, true };
    }

    for (int f = 0; f < kFoundations; ++f) {
        if (pileOrigin(PileKind::Foundation, f).contains(pos))
            return { PileKind::Foundation, f, int(m_table.foundations()[std::size_t(f)].size()) - 1, true };
    }

    if (pileOrigin(PileKind::Waste, 0).contains(pos))
        return { PileKind::Waste, 0, int(m_table.waste().size()) - 1, true };

    if (pileOrigin(PileKind::Stock, 0).contains(pos))
        return { PileKind::Stock, 0, int(m_table.stock().size()) - 1, true };

    return {};
}

// ---------------------------------------------------------------------------
// Rules
// ---------------------------------------------------------------------------

void KlondikeView::dealFromStock()
{
    // The last draw's cards land first, so the waste's top is never a card
    // still on its way there.
    landHiddenCards();
    // Nothing to turn and nothing to recycle: no move, so no deal sound
    // (GHUB-0302).
    if (m_table.stock().empty() && m_table.waste().empty())
        return;
    const bool recycling = m_table.stock().empty();
    const std::size_t wasteBefore = m_table.waste().size();
    m_table.dealFromStock();
    m_undoAction->setEnabled(m_table.canUndo());
    Sound::instance().play(Sound::kCardDeal);
    launchFromStock(recycling, wasteBefore);
    update();
    refresh();
}

void KlondikeView::checkWin()
{
    if (!m_table.won() || m_won)
        return;

    m_won = true;
    Sound::instance().play(Sound::kWin);
    const bool newBest = Scores::instance().recordHigh(Scores::klondikeBestScore(), m_table.score());
    refresh();
    // GHUB-0440: the cards fall, and the statistics follow on the table.
    const QString note = newBest ? tr("Score: %1 — a new best!").arg(m_table.score())
                                 : tr("Score: %1.   Best: %2.")
                                       .arg(m_table.score())
                                       .arg(Scores::instance().best(Scores::klondikeBestScore()));
    const SolitaireRecord::Win win = m_record.won();
    // The last card home lands at once: the cards leave from where it lands.
    cardflight::landFlights(m_flights, m_flightTimer);
    m_settle.clear();
    m_celebration.start(celebrationPiles(),
                        WinCelebration::winPanel(tr("You cleared the table!"), note, win, m_record.stats()));
}

void KlondikeView::refresh()
{
    m_hint.clear(); // the table changed under it
    // The first move of a deal counts it as played (GHUB-0440).
    if (!m_won && m_table.undoDepth() > (holdingARun() ? 1u : 0u))
        m_record.moved();
    int done = 0;
    for (const auto& f : m_table.foundations())
        done += int(f.size());

    QString line = tr("%1   Foundations %2/52   Stock %3   Score %4")
                       .arg(m_won ? tr("Solved!") : tr("Klondike"))
                       .arg(done)
                       .arg(m_table.stock().size())
                       .arg(m_table.score());
    if (m_hintsUsed > 0)
        line = tr("%1   Hints %2").arg(line).arg(m_hintsUsed);
    if (m_dealProven)
        line = tr("%1   Winnable deal").arg(line);
    if (Scores::instance().has(Scores::klondikeBestScore()))
        line = tr("%1   Best %2").arg(line).arg(Scores::instance().best(Scores::klondikeBestScore()));
    Q_EMIT statusChanged(line);
}

// ---------------------------------------------------------------------------
// Painting
// ---------------------------------------------------------------------------

void KlondikeView::paintEvent(QPaintEvent*)
{
    QPainter p(this);
    p.setRenderHint(QPainter::Antialiasing, true);

    Theme::paintFelt(p, rect(), Theme::kFeltGreenTop, Theme::kFeltGreenBottom);

    // One match per flight, so two identical cards in the air do not both
    // suppress the same destination copy. Reset every repaint.
    m_flightConsumed.assign(m_flights.size(), 0);

    // Stock: a back if there are cards, otherwise a recycle marker. A waste
    // on its way back still shows the marker until it arrives.
    const std::vector<Card>& stock = m_table.stock();
    if (stock.empty() || cardflight::suppressAt(m_flights, m_flightConsumed, kStockKey, stock.back()))
        CardArt::paintSlot(p, pileOrigin(PileKind::Stock, 0), QStringLiteral("↻"));
    else
        CardArt::paintBack(p, pileOrigin(PileKind::Stock, 0));

    // The waste shows its top card only, so a drawn card still in the air
    // leaves the one beneath it showing, as a foundation does below.
    const std::vector<Card>& waste = m_table.waste();
    std::size_t wasteShown = waste.size();
    while (wasteShown > 0
           && cardflight::suppressAt(m_flights, m_flightConsumed, kWasteKey, waste[wasteShown - 1]))
        --wasteShown;
    if (wasteShown == 0)
        CardArt::paintSlot(p, pileOrigin(PileKind::Waste, 0));
    else
        CardArt::paintFace(p, pileOrigin(PileKind::Waste, 0), waste[wasteShown - 1]);

    for (int f = 0; f < kFoundations; ++f) {
        const QRectF r = pileOrigin(PileKind::Foundation, f);
        const std::vector<Card>& pile = m_table.foundations()[std::size_t(f)];
        // A foundation shows its top card only, so a card still on its way here
        // is drawn one rank down until it arrives -- otherwise it is on screen
        // twice and the journey is a lie.
        std::size_t shown = pile.size();
        if (shown > 0 && cardflight::suppressAt(m_flights, m_flightConsumed, f, pile.back()))
            --shown;
        shown = m_celebration.shownOn(f, shown); // GHUB-0440: its cards falling away
        if (shown == 0)
            CardArt::paintSlot(p, r, rankLabel(kAce));
        else
            CardArt::paintFace(p, r, pile[shown - 1]);
    }

    for (int col = 0; col < kColumns; ++col) {
        const std::vector<Card>& column = m_table.tableau()[std::size_t(col)];
        if (column.empty()) {
            CardArt::paintSlot(p, pileOrigin(PileKind::Tableau, col), rankLabel(kKing));
            continue;
        }
        for (int i = 0; i < int(column.size()); ++i) {
            // A dealt card still in the air is not on the column yet.
            if (cardflight::suppressAt(m_flights, m_flightConsumed, kTableauKey + col,
                                       column[std::size_t(i)]))
                continue;
            const QRectF r = cardRect(PileKind::Tableau, col, i);
            if (column[std::size_t(i)].faceUp)
                CardArt::paintFace(p, r, column[std::size_t(i)]);
            else
                CardArt::paintBack(p, r);
        }
    }

    // Cards on their way, above the table and below the hand. Only a waste
    // going back to the stock travels face down.
    for (const cardflight::Flight& f : m_flights) {
        const QRectF r(cardflight::settlingPositionOf(f, cardflight::settleReach(cardHeight())), QSizeF(cardWidth(), cardHeight()));
        if (f.card.faceUp)
            CardArt::paintFace(p, r, f.card);
        else
            CardArt::paintBack(p, r);
    }

    m_settle.paintGlints(p);

    // The dragged stack rides above everything else.
    if (m_dragging && !m_drag.empty()) {
        const double w = cardWidth();
        const double h = cardHeight();
        for (int i = 0; i < int(m_drag.size()); ++i) {
            const QRectF r(m_dragPos.x() - m_dragGrab.x(),
                           m_dragPos.y() - m_dragGrab.y() + i * h * kFaceUpStep, w, h);
            p.save();
            p.setOpacity(0.96);
            CardArt::paintFace(p, r, m_drag[std::size_t(i)]);
            p.restore();
        }
    }

    // The keyboard's run and the cursor, over everything but the caption: the
    // cursor says where the next Space lands, so nothing may sit on top of it.
    if (!m_dragging) {
        if (m_keyHolding && !m_drag.empty()) {
            const QRectF first = heldLandingRect();
            for (int i = 0; i < int(m_drag.size()); ++i)
                CardArt::paintFace(p, first.translated(0, i * cardHeight() * kFaceUpStep),
                                   m_drag[std::size_t(i)]);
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

std::vector<WinCelebration::Pile> KlondikeView::celebrationPiles() const
{
    std::vector<WinCelebration::Pile> piles;
    for (int i = 0; i < int(m_table.foundations().size()); ++i)
        piles.push_back({ pileOrigin(PileKind::Foundation, i), m_table.foundations()[std::size_t(i)] });
    return piles;
}

void KlondikeView::showStatistics()
{
    if (m_celebration.falling())
        return;
    m_celebration.showPanel(WinCelebration::statsPanel(tr("Solitaire statistics"), m_record.stats()));
}

// ---------------------------------------------------------------------------
// Interaction
// ---------------------------------------------------------------------------

void KlondikeView::mousePressEvent(QMouseEvent* event)
{
    if (event->button() != Qt::LeftButton)
        return;
    landHiddenCards();

    m_pressPos = event->position();
    m_pressValid = false;
    const Spot s = hitTest(event->position());

    // A run already held, by a click or by the keyboard: this press says where
    // it goes (GHUB-0069). It is the press Space makes with the cursor there,
    // so a refused pile keeps the run in hand and its own pile puts it back.
    // A press on bare felt puts it back too, and so does one on the stock,
    // which then deals: the stock is never a destination, and a click there
    // means "deal", whatever is in hand.
    if (m_keyHolding) {
        if (s.valid && s.kind != PileKind::Stock) {
            moveCursorTo(s);
            pressAtCursor();
            clampCursor();
            update();
            return;
        }
        dropKeyHold();
        if (!s.valid) {
            clampCursor();
            update();
            return;
        }
    }

    if (!s.valid)
        return;
    moveCursorTo(s);
    update();

    if (s.kind == PileKind::Stock) {
        dealFromStock();
        return;
    }

    if (s.index < 0)
        return;

    const std::vector<Card>& pile = pileFor(s.kind, s.pile);
    const Card& card = pile[std::size_t(s.index)];
    if (!card.faceUp)
        return;

    // Only the top card can leave the waste or a foundation; a tableau column
    // gives up its whole face-up run from the grabbed card down.
    if (s.kind != PileKind::Tableau && s.index != int(pile.size()) - 1)
        return;

    m_dragFrom = s;
    m_pressValid = true;
    m_dragGrab = event->position() - cardRect(s.kind, s.pile, s.index).topLeft();
}

void KlondikeView::mouseMoveEvent(QMouseEvent* event)
{
    if (!m_pressValid)
        return;

    if (!m_dragging) {
        const QPointF delta = event->position() - m_pressPos;
        if (std::hypot(delta.x(), delta.y()) < kDragThreshold)
            return;

        // The table lifts, and banks the undo snapshot BEFORE the cards leave
        // their pile. Snapshotting at drop time -- which is what this used to
        // do -- takes a picture of a table the cards have already left, so
        // undoing a finished move loses them (GHUB-0126, measured in FreeCell).
        m_drag = m_table.lift(m_dragFrom.kind, m_dragFrom.pile, m_dragFrom.index);
        if (m_drag.empty())
            return;
        m_dragging = true;
    }

    m_dragPos = event->position();
    update();
}

void KlondikeView::mouseReleaseEvent(QMouseEvent* event)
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
    bool placed = false;

    // A single card may go to a foundation; any run may go to a tableau.
    // The view decides WHICH pile the drop landed on; the table decides
    // whether the cards may go there, and turns over whatever they uncovered.
    if (m_drag.size() == 1) {
        for (int f = 0; f < kFoundations && !placed; ++f) {
            if (pileOrigin(PileKind::Foundation, f).contains(drop))
                placed = m_table.dropOnFoundation(f);
            if (placed)
                m_settle.glint(f);
        }
    }

    for (int col = 0; col < kColumns && !placed; ++col) {
        // Accept a drop anywhere in the column's vertical run, not just on the
        // top card, which is far more forgiving to aim at.
        QRectF zone = pileOrigin(PileKind::Tableau, col);
        const std::vector<Card>& column = m_table.tableau()[std::size_t(col)];
        if (!column.empty())
            zone = zone.united(cardRect(PileKind::Tableau, col, int(column.size()) - 1));
        zone.setBottom(zone.bottom() + cardHeight() * 0.5);

        if (zone.contains(drop))
            placed = m_table.dropOnTableau(col);
    }

    if (placed) {
        Sound::instance().play(Sound::kCardPlace);
    } else {
        // Nothing happened, so the table takes the cards back and drops the
        // snapshot it banked when they were lifted.
        m_table.putBack();
    }
    m_undoAction->setEnabled(m_table.canUndo());

    m_drag.clear();
    m_pressValid = false;
    clampCursor();
    update();
    refresh();
    checkWin();
}

void KlondikeView::mouseDoubleClickEvent(QMouseEvent* event)
{
    if (event->button() != Qt::LeftButton)
        return;
    if (pileOrigin(PileKind::Stock, 0).contains(event->position())) {
        mousePressEvent(event);
        return;
    }
    landHiddenCards();

    // The first click of the pair picked the card up (GHUB-0069). Put it back
    // before looking, or the pile's top is the card beneath it and the send
    // below plays a card nobody pointed at.
    if (m_keyHolding) {
        dropKeyHold();
        clampCursor();
        update();
    }

    const Spot s = hitTest(event->position());
    if (!s.valid || s.index < 0)
        return;

    // Where the card is standing, and which foundations hold what, BEFORE the
    // move: a successful send does not report where the card went, and once it
    // has gone there is nothing left at the old address to measure.
    const std::vector<Card>& source = pileFor(s.kind, s.pile);
    if (source.empty())
        return;
    // sendToFoundation moves the pile's TOP card, so acting on a click that
    // landed anywhere else plays a card the player did not point at
    // (GHUB-0160). A buried card is not a move; it is a miss.
    if (s.index != int(source.size()) - 1)
        return;
    const Card moving = source.back();
    const QRectF fromRect = cardRect(s.kind, s.pile, int(source.size()) - 1);
    std::array<std::size_t, kFoundations> before {};
    for (int f = 0; f < kFoundations; ++f)
        before[std::size_t(f)] = m_table.foundations()[std::size_t(f)].size();

    if (m_table.sendToFoundation(s.kind, s.pile)) {
        launchToFoundation(moving, fromRect, grownFoundation(before));
        m_undoAction->setEnabled(m_table.canUndo());
        Sound::instance().play(Sound::kCardPlace);
        update();
        refresh();
        checkWin();
    }
}

int KlondikeView::grownFoundation(const std::array<std::size_t, kFoundations>& before) const
{
    for (int f = 0; f < kFoundations; ++f) {
        if (m_table.foundations()[std::size_t(f)].size() > before[std::size_t(f)])
            return f;
    }
    return -1;
}

void KlondikeView::launchToFoundation(const Card& card, QRectF fromRect, int foundation)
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

void KlondikeView::launchFromStock(bool recycled, std::size_t wasteBefore)
{
    const QPointF stockAt = pileOrigin(PileKind::Stock, 0).topLeft();
    const QPointF wasteAt = pileOrigin(PileKind::Waste, 0).topLeft();
    if (recycled) {
        // The whole waste went back as one face-down pile, so one back makes
        // the trip, carrying the card now on top of the stock: that is the
        // match that keeps the stock showing its marker until it lands.
        if (m_table.stock().empty())
            return;
        cardflight::Flight f;
        f.card = m_table.stock().back();
        f.from = wasteAt;
        f.to = stockAt;
        f.destination = kStockKey;
        m_flights.push_back(f);
    } else {
        // Draw 3 turns three cards, and they leave in the order they landed
        // on the waste, so the one left on top is the last to arrive.
        const std::vector<Card>& waste = m_table.waste();
        for (std::size_t i = wasteBefore; i < waste.size(); ++i) {
            cardflight::Flight f;
            f.card = waste[i];
            f.from = stockAt;
            f.to = wasteAt;
            f.delay = double(i - wasteBefore) * kDrawStagger;
            f.destination = kWasteKey;
            m_flights.push_back(f);
        }
    }
    startFlights();
}

void KlondikeView::launchDeal()
{
    const QPointF stockAt = pileOrigin(PileKind::Stock, 0).topLeft();
    const auto& tableau = m_table.tableau();
    int dealt = 0;
    for (std::size_t row = 0; row < tableau.size(); ++row) {
        for (std::size_t col = row; col < tableau.size(); ++col) {
            if (row >= tableau[col].size())
                continue;
            cardflight::Flight f;
            // Face down but for each column's last card, as it will lie.
            f.card = tableau[col][row];
            f.from = stockAt;
            f.to = cardRect(PileKind::Tableau, int(col), int(row)).topLeft();
            f.delay = dealt++ * cardflight::kStagger;
            f.destination = kTableauKey + int(col);
            m_flights.push_back(f);
        }
    }
    startFlights();
}

void KlondikeView::landHiddenCards()
{
    const auto landed = std::remove_if(m_flights.begin(), m_flights.end(), [](const cardflight::Flight& f) {
        return f.destination >= kWasteKey;
    });
    if (landed == m_flights.end())
        return;
    m_flights.erase(landed, m_flights.end());
    if (m_flights.empty() && m_flightTimer != nullptr)
        m_flightTimer->stop();
    update();
}

void KlondikeView::startFlights()
{
    cardflight::startFlightTimer(m_flightTimer, this, m_flights);
}

// ---------------------------------------------------------------------------
// Keyboard (GHUB-0168): the same scheme as the boards. Arrows move between
// piles and up and down a column's face-up cards, Space lifts and Space drops,
// Escape puts a lifted run back.
// ---------------------------------------------------------------------------

KlondikeView::Spot KlondikeView::cursorPile() const
{
    if (m_cursorDepth < 0) {
        if (m_cursorCol == 0)
            return { PileKind::Stock, 0, int(m_table.stock().size()) - 1, true };
        if (m_cursorCol <= 2)
            return { PileKind::Waste, 0, int(m_table.waste().size()) - 1, true };
        const int f = m_cursorCol - 3;
        return { PileKind::Foundation, f, int(m_table.foundations()[std::size_t(f)].size()) - 1, true };
    }
    const std::vector<Card>& column = m_table.tableau()[std::size_t(m_cursorCol)];
    return { PileKind::Tableau, m_cursorCol, column.empty() ? -1 : m_cursorDepth, true };
}

void KlondikeView::clampCursor()
{
    m_cursorCol = std::clamp(m_cursorCol, 0, kColumns - 1);
    if (m_cursorDepth < 0) {
        // The top row has no pile above the third column.
        if (m_cursorCol == 2)
            m_cursorCol = 1;
        m_cursorDepth = -1;
        return;
    }
    const std::vector<Card>& column = m_table.tableau()[std::size_t(m_cursorCol)];
    if (column.empty()) {
        m_cursorDepth = 0;
        return;
    }
    const int last = int(column.size()) - 1;
    int firstUp = last;
    while (firstUp > 0 && column[std::size_t(firstUp - 1)].faceUp)
        --firstUp;
    // While a run is held the cursor points at a PILE, so it sits on the top.
    m_cursorDepth = m_keyHolding ? last : std::clamp(m_cursorDepth, firstUp, last);
}

void KlondikeView::moveCursorTo(const Spot& s)
{
    if (s.kind == PileKind::Tableau) {
        m_cursorCol = s.pile;
        m_cursorDepth = std::max(0, s.index);
    } else {
        m_cursorCol = s.kind == PileKind::Stock ? 0 : s.kind == PileKind::Waste ? 1 : 3 + s.pile;
        m_cursorDepth = -1;
    }
    clampCursor();
}

QRectF KlondikeView::cursorRect() const
{
    if (m_keyHolding && !m_drag.empty()) {
        const QRectF first = heldLandingRect();
        return first.united(
            first.translated(0, (int(m_drag.size()) - 1) * cardHeight() * kFaceUpStep));
    }
    const Spot s = cursorPile();
    if (s.kind != PileKind::Tableau || s.index < 0)
        return pileOrigin(s.kind, s.pile);
    // The card and everything under it: what Space would lift.
    const int last = int(pileFor(s.kind, s.pile).size()) - 1;
    return cardRect(s.kind, s.pile, s.index).united(cardRect(s.kind, s.pile, last));
}

QRectF KlondikeView::heldLandingRect() const
{
    const Spot s = cursorPile();
    QRectF r = pileOrigin(s.kind, s.pile);
    if (s.kind == PileKind::Tableau && s.index >= 0) {
        const std::vector<Card>& column = pileFor(s.kind, s.pile);
        r = cardRect(s.kind, s.pile, int(column.size()) - 1)
                .translated(0, cardHeight() * kFaceUpStep * fanScale(column));
    }
    // Raised off the pile, so it reads as held rather than as played.
    return r.translated(cardWidth() * 0.10, -cardHeight() * 0.06);
}

void KlondikeView::pressAtCursor()
{
    landHiddenCards();
    if (m_keyHolding) {
        dropAtCursor();
        return;
    }
    const Spot s = cursorPile();
    if (s.kind == PileKind::Stock) {
        dealFromStock();
        return;
    }
    if (s.index < 0)
        return;
    const std::vector<Card>& pile = pileFor(s.kind, s.pile);
    if (!pile[std::size_t(s.index)].faceUp)
        return;
    // Banks the undo snapshot before the cards leave, as a drag does.
    m_drag = m_table.lift(s.kind, s.pile, s.index);
    if (m_drag.empty())
        return;
    m_dragFrom = s;
    m_keyHolding = true;
}

void KlondikeView::dropAtCursor()
{
    const Spot s = cursorPile();
    if (s.kind == m_dragFrom.kind && s.pile == m_dragFrom.pile) {
        dropKeyHold();
        return;
    }

    bool placed = false;
    if (s.kind == PileKind::Foundation && m_drag.size() == 1)
        placed = m_table.dropOnFoundation(s.pile);
    else if (s.kind == PileKind::Tableau)
        placed = m_table.dropOnTableau(s.pile);
    // Not a legal home: keep holding, so the player can try another pile.
    if (!placed)
        return;

    Sound::instance().play(Sound::kCardPlace);
    if (s.kind == PileKind::Foundation)
        m_settle.glint(s.pile);
    // Onto the first card of the run it dropped, so Space can pick it up again.
    if (s.kind == PileKind::Tableau)
        m_cursorDepth = int(pileFor(s.kind, s.pile).size() - m_drag.size());
    m_keyHolding = false;
    m_drag.clear();
    m_undoAction->setEnabled(m_table.canUndo());
    refresh();
    checkWin();
}

void KlondikeView::keyPressEvent(QKeyEvent* event)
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
        break;
    case Qt::Key_Right:
        m_cursorCol = std::min(kColumns - 1, m_cursorCol + 1);
        if (m_cursorDepth < 0 && m_cursorCol == 2)
            m_cursorCol = 3;
        break;
    case Qt::Key_Up: {
        if (m_cursorDepth < 0)
            break;
        const std::vector<Card>& column = m_table.tableau()[std::size_t(m_cursorCol)];
        const bool canClimb = !m_keyHolding && m_cursorDepth > 0 && !column.empty()
            && column[std::size_t(m_cursorDepth - 1)].faceUp;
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
        dropKeyHold();
        break;
    default:
        GameView::keyPressEvent(event);
        return;
    }

    clampCursor();
    update();
}

void KlondikeView::dropKeyHold()
{
    m_table.putBack();
    m_keyHolding = false;
    m_drag.clear();
    m_undoAction->setEnabled(m_table.canUndo());
}

void KlondikeView::settleForChange()
{
    // Two halves, and both bite. A card in the air carries a destination
    // captured when it left, so it would land at an address that no longer
    // means anything. And a run in mid-drag has been LIFTED off its pile:
    // leaving it in m_drag strands those cards, because the table no longer
    // holds them while m_dragging stays true -- which stops the next press
    // lifting anything ever again (GHUB-0160). putBack() is the table's own
    // answer to the second, and it drops the snapshot the lift banked, since
    // nothing actually happened.
    cardflight::landFlights(m_flights, m_flightTimer);
    m_settle.clear();
    if (m_table.holding())
        m_table.putBack();
    m_drag.clear();
    m_dragging = false;
    m_keyHolding = false;
    m_pressValid = false;
    m_hint.clear();
}

void KlondikeView::deactivate()
{
    m_record.suspend();
    m_celebration.skip();
    settleForChange();
}

void KlondikeView::applyLegibility(bool enabled)
{
    // The band comes off the height this view solves its card size from, so
    // every rect on the surface moves.
    settleForChange();
    GameView::applyLegibility(enabled);
}

void KlondikeView::resizeEvent(QResizeEvent* event)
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

std::vector<QRectF> KlondikeView::cardRectsForTest() const
{
    std::vector<QRectF> rects { pileOrigin(PileKind::Stock, 0), pileOrigin(PileKind::Waste, 0) };
    for (int f = 0; f < 4; ++f)
        rects.push_back(pileOrigin(PileKind::Foundation, f));
    for (int c = 0; c < kColumns; ++c)
        for (int i = 0; i < int(m_table.tableau()[std::size_t(c)].size()); ++i)
            rects.push_back(cardRect(PileKind::Tableau, c, i));
    return rects;
}

QRectF KlondikeView::hintArea() const
{
    // Painted on every tick of the rings, and each choice lays the sentence
    // out a few dozen times, so the answer is kept until something it reads
    // changes.
    HintAreaKey key { m_hint.sentence(), size(), Legibility::instance().enabled(), {} };
    for (int c = 0; c < kColumns; ++c)
        key.counts[std::size_t(c)] = int(m_table.tableau()[std::size_t(c)].size());
    if (key != m_hintAreaKey) {
        m_hintAreaKey = key;
        m_hintArea = roomiestHintArea();
    }
    return m_hintArea;
}

QRectF KlondikeView::roomiestHintArea() const
{
    // Play can grow a column to the foot of the window, and the felt under
    // every column together is then too shallow for a long sentence. The felt
    // under any run of neighbouring columns, and the strip right of the last,
    // are offered too, as FreeCell does (GHUB-0455).
    std::array<double, kColumns> foot {};
    for (int c = 0; c < kColumns; ++c) {
        const int n = int(m_table.tableau()[std::size_t(c)].size());
        foot[std::size_t(c)] = n > 0 ? cardRect(PileKind::Tableau, c, n - 1).bottom()
                                     : pileOrigin(PileKind::Tableau, c).bottom();
    }
    const auto leftOf = [&](int c) { return c == 0 ? 0.0 : pileOrigin(PileKind::Tableau, c).left() - gap() / 2; };
    const auto rightOf = [&](int c) {
        return c == kColumns - 1 ? double(width()) : pileOrigin(PileKind::Tableau, c).right() + gap() / 2;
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
    const double strip = pileOrigin(PileKind::Tableau, kColumns - 1).right() + gap() / 2;
    areas.emplace_back(strip, 0.0, std::max(0.0, width() - strip), double(height()));
    return HintGlow::roomiestArea(areas, m_hint.sentence(),
                                  HintGlow::sentenceFont(font(), QRectF(rect()), Legibility::instance().enabled()));
}

void KlondikeView::showHint()
{
    if (m_dragging || m_won)
        return;
    settleForChange();
    const KlondikeTable::Hint h = m_table.hint();
    ++m_hintsUsed;
    refresh();

    // A run is ringed whole, from the card named down to the column's foot.
    const auto runRect = [this](int column, int from) {
        const int last = int(m_table.tableau()[std::size_t(column)].size()) - 1;
        return cardRect(PileKind::Tableau, column, from).united(cardRect(PileKind::Tableau, column, last));
    };
    QRectF card;
    QRectF target;
    HintPlace place = HintPlace::Nowhere;
    if (h.why != HintWhy::None) {
        card = h.fromKind == PileKind::Tableau ? runRect(h.fromPile, h.fromIndex) : pileOrigin(h.fromKind, 0);
        if (h.toKind == PileKind::Tableau) {
            const std::vector<Card>& to = m_table.tableau()[std::size_t(h.toPile)];
            place = to.empty() ? HintPlace::Space : HintPlace::OnCard;
            target = to.empty() ? pileOrigin(PileKind::Tableau, h.toPile)
                                : cardRect(PileKind::Tableau, h.toPile, int(to.size()) - 1);
        } else {
            place = h.toKind == PileKind::Foundation ? HintPlace::Home : HintPlace::Nowhere;
            target = pileOrigin(h.toKind, std::max(0, h.toPile));
        }
    }
    m_hint.show(card, target, hintSentence(h.why, h.card, place, h.onto, h.freed));
}
