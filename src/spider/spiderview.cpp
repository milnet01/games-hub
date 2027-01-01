#include "spiderview.h"
#include "spider/spidertable.h"

#include "legibility.h"
#include "scores.h"
#include "sound.h"
#include "cards/cardart.h"
#include "cards/cardcodec.h"
#include "theme.h"

#include <QActionGroup>
#include <QSettings>
#include <QDataStream>
#include <QIODevice>
#include <QKeyEvent>
#include <QPushButton>
#include <QMouseEvent>
#include <QPainter>
#include <QTimer>

#include <algorithm>
#include <cmath>

namespace {
constexpr double kMargin = 12.0;
constexpr double kDragThreshold = 4.0;

// How far the next card sits down its column, in card heights: a face-down
// card shows a sliver, a face-up one enough to read its index.
constexpr double kFaceUpStep = 0.26;
constexpr double kFaceDownStep = 0.11;
// What a column holds after the deal and every dealt row, in card heights:
// five face-down cards under one face-up, and each of the five dealt rows
// adds a face-up card, then the last card's whole height. 2.85 today.
constexpr double kTallestColumn = 5 * kFaceDownStep + 5 * kFaceUpStep + 1.0;
}

SpiderView::SpiderView(QWidget* parent)
    : GameView(parent)
{
    setMinimumSize(SpiderView::minimumSizeHint());
    // Without it setFocus() does nothing and no key ever arrives (GHUB-0168).
    setFocusPolicy(Qt::StrongFocus);
    const int suits = QSettings().value(QStringLiteral("spider/suits"), 1).toInt();
    const int initial = SpiderTable::validSuitCount(suits) ? suits : 1;
    buildActions(initial);
    dealTable(initial);
}

void SpiderView::buildActions(int initialSuits)
{
    auto* newAction = new QAction(tr("New Deal"), this);
    newAction->setShortcut(QKeySequence::New);
    connect(newAction, &QAction::triggered, this, &SpiderView::newGame);
    m_actions.append(newAction);

    m_undoAction = new QAction(tr("Undo"), this);
    m_undoAction->setShortcut(QKeySequence::Undo);
    m_undoAction->setEnabled(false);
    connect(m_undoAction, &QAction::triggered, this, &SpiderView::undo);
    m_actions.append(m_undoAction);

    // H: free in every solitaire, and the key Mahjong Solitaire's Hint uses.
    auto* hint = new QAction(tr("Hint"), this);
    hint->setToolTip(tr("Show a good move and why (H)"));
    connect(hint, &QAction::triggered, this, &SpiderView::showHint);
    m_actions.append(hint);

    // GHUB-0440: the statistics, large on the table.
    auto* stats = new QAction(tr("Statistics"), this);
    stats->setToolTip(tr("Games played and won, wins in a row and the best time"));
    connect(stats, &QAction::triggered, this, &SpiderView::showStatistics);
    m_actions.append(stats);
    m_celebration.onNewDeal = [this] { newGame(); };

    auto* deal = new QAction(tr("Deal Row"), this);
    connect(deal, &QAction::triggered, this, [this] { dealRow(); });
    m_actions.append(deal);

    auto* sep = new QAction(this);
    sep->setSeparator(true);
    m_actions.append(sep);

    auto* group = new QActionGroup(this);
    group->setExclusive(true);
    const struct { const char* name; int suits; } kModes[] = {
        { QT_TRANSLATE_NOOP("SpiderView", "1 Suit"), 1 },
        { QT_TRANSLATE_NOOP("SpiderView", "2 Suits"), 2 },
        { QT_TRANSLATE_NOOP("SpiderView", "4 Suits"), 4 },
    };
    for (const auto& mode : kModes) {
        auto* a = new QAction(tr(mode.name), this);
        // Object names, not labels: restoreState matches on these. A label is
        // what the player reads, so the Qt standard asks for tr() around it --
        // and adding it would break the match silently, leaving the toolbar
        // claiming a setting the resumed game is not playing. GHUB-0186, the
        // same shape GHUB-0154 fixed in Canasta.
        a->setObjectName(QStringLiteral("spider-suits-%1").arg(mode.suits));
        a->setCheckable(true);
        a->setChecked(mode.suits == initialSuits);
        group->addAction(a);
        const int suits = mode.suits;
        connect(a, &QAction::triggered, this, [this, suits] {
            // The deal takes the suit count, so changing it and dealing is one
            // step rather than two -- and the same step New Game takes, so the
            // old deal settles and the new one flies in (GHUB-0229).
            QSettings().setValue(QStringLiteral("spider/suits"), suits);
            dealTable(suits);
            launchDeal();
        });
        m_actions.append(a);
    }
}

// GHUB-0016. The rules as SpiderTable enforces them and the controls as the
// mouse and key handlers below take them.
QString SpiderView::rulesText() const
{
    return tr(
        "<h3>The aim</h3>"
        "<p>Build eight full runs, each from King down to Ace in one suit. A finished "
        "run leaves the table by itself. Clear all eight to win.</p>"

        "<h3>How it plays</h3>"
        "<p>Spider uses two packs of cards. They are dealt into ten columns, called "
        "the tableau. The first four columns get six cards and the rest get five. "
        "Only the last card of each column is face up.</p>"
        "<p>The cards left over are the stock. It sits face down at the bottom "
        "right. It holds five more rows of ten cards.</p>"
        "<p>You choose how many suits are in play with 1 Suit, 2 Suits or 4 Suits. "
        "There are always two full packs of cards. With one suit every card is a "
        "spade. With two suits they are spades and hearts. With four suits all the "
        "suits appear. Fewer suits make an easier game.</p>"
        "<ul>"
        "<li>A card can go on any card one rank higher, whatever its suit. A seven "
        "goes on any eight.</li>"
        "<li>Cards only move together when they are in one suit and run down in "
        "order. A seven, six and five of hearts can move as one. If the six were a "
        "spade, only the five could move.</li>"
        "<li>Any card, or any run that can move, may go into an empty column.</li>"
        "<li>When you uncover a face-down card, it turns face up by itself.</li>"
        "<li>When a column ends in a full run from King to Ace in one suit, that run "
        "is taken off the table.</li>"
        "<li>Dealing from the stock puts one new face-up card on the end of every "
        "column. You can only deal when no column is empty.</li>"
        "</ul>"
        "<p>The game counts your moves. Fewer is better. Your best is kept for each "
        "number of suits.</p>"

        "<h3>Controls</h3>"
        "<p><b>With the mouse:</b></p>"
        "<ul>"
        "<li>Drag a card to move it. Dragging a card takes the cards on top of it "
        "too. You can let go anywhere along the column you want.</li>"
        "<li>Or click a card to pick it up, then click the column it should go to. "
        "If it cannot go there, you keep holding it. Click its own column, or the "
        "empty table, to put it back.</li>"
        "<li>Click the stock to deal a new row.</li>"
        "</ul>"
        "<p><b>With the keyboard:</b></p>"
        "<ul>"
        "<li>When you use the keys, a gold frame shows where you are.</li>"
        "<li>Left and Right arrows move between the columns. One step right of the "
        "last column is the stock.</li>"
        "<li>Up and Down arrows move along the cards at the end of a column that can "
        "move together.</li>"
        "<li>Space or Enter on a card picks it up, with the cards on top of it. Move "
        "to another column and press Space or Enter again to put them down.</li>"
        "<li>Space or Enter on the stock deals a new row.</li>"
        "<li>Escape puts held cards back where they came from.</li>"
        "</ul>"
        "<p><b>On the toolbar:</b></p>"
        "<ul>"
        "<li>New Deal starts a fresh game with the same number of suits. Ctrl+N does "
        "the same.</li>"
        "<li>Hint, or the H key, rings a card and then where it can go, and says why on the "
        "table. Hints are counted beside the score and cost nothing.</li>"
        "<li>Statistics shows, large on the table, the games you have played and won, your "
        "win rate, your wins in a row and your best time. A game counts once you move a "
        "card; starting a new deal before winning ends your run of wins. When you win, the "
        "cards fall across the table; any key or click skips to your statistics.</li>"
        "<li>Undo takes back your last move or deal. Ctrl+Z does the same. You can "
        "undo many moves in a row.</li>"
        "<li>Deal Row deals a new row from the stock, as a click on the stock "
        "does.</li>"
        "<li>1 Suit, 2 Suits and 4 Suits choose how many suits are in play. Choosing "
        "one starts a new deal straight away.</li>"
        "</ul>");
}

void SpiderView::newGame()
{
    dealTable(m_table.suits());
    launchDeal();
}

void SpiderView::dealTable(int suits)
{
    // Before the deal, not after: settling puts a held run back on the table
    // it came from, and after a deal that is a fresh table it never left.
    settleForChange();
    m_resumed = false;
    m_celebration.stop();
    m_record.newDeal();
    m_record.setVariant(QStringLiteral("_%1_suit").arg(suits)); // untranslated: settings key
    m_hintsUsed = 0;
    m_table.deal(suits);
    Sound::instance().play(Sound::kShuffle);
    m_cursorCol = 0;
    m_cursorDepth = 99;
    clampCursor();
    m_drag.clear();
    m_dragging = false;
    m_pressValid = false;
    m_won = false;
    m_undoAction->setEnabled(false);

    update();
    refresh();
}

void SpiderView::activate()
{
    m_record.resume();
    refresh();
}

void SpiderView::undo()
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

// The table, not the moves that made it — see KlondikeView::saveState for why
// the card games save differently from Chess.
QByteArray SpiderView::saveState() const
{
    // A run held up banked an undo snapshot as it was lifted, but nothing has
    // moved until it lands (GHUB-0069).
    const bool touched = m_table.undoDepth() > (holdingARun() ? 1u : 0u);
    if (m_won || (!touched && !m_resumed))
        return {};

    // A run lifted in mid-drag belongs to the column it came from until it is
    // dropped; closing the window while holding it must not lose the cards.
    const auto column = [this](int index) {
        std::vector<Card> cards = m_table.columns()[std::size_t(index)];
        if ((m_dragging || m_keyHolding) && m_dragFrom == index)
            cards.insert(cards.end(), m_drag.begin(), m_drag.end());
        return cards;
    };

    QByteArray blob;
    QDataStream out(&blob, QIODevice::WriteOnly);
    out.setVersion(QDataStream::Qt_6_0);
    // Version 2 appends the keyboard cursor, last; a version-1 save still
    // loads, with the cursor where a fresh deal puts it.
    out << quint32(2) << qint32(m_table.suits()) << qint32(m_table.completed())
        << qint32(m_table.moves());
    for (int col = 0; col < kColumns; ++col)
        cardcodec::writePile(out, column(col));
    cardcodec::writePile(out, m_table.stock());
    out << qint8(m_cursorCol) << qint8(m_cursorDepth);
    return blob;
}

bool SpiderView::restoreState(const QByteArray& blob)
{
    QDataStream in(blob);
    in.setVersion(QDataStream::Qt_6_0);
    quint32 version = 0;
    qint32 suits = 0;
    qint32 completed = 0;
    qint32 moves = 0;
    in >> version >> suits >> completed >> moves;
    if ((version != 1 && version != 2) || in.status() != QDataStream::Ok
        || !SpiderTable::validSuitCount(suits) || completed < 0 || completed > SpiderTable::kRunsToWin
        || moves < 0)
        return false;

    std::array<std::vector<Card>, kColumns> columns;
    std::vector<Card> stock;
    if (!cardcodec::readPiles(in, columns) || !cardcodec::readPile(in, stock))
        return false;
    qint8 cursorCol = 0;
    qint8 cursorDepth = 99;
    if (version >= 2) {
        in >> cursorCol >> cursorDepth;
        if (in.status() != QDataStream::Ok || cursorCol < 0 || cursorCol > kStockStop
            || cursorDepth < -1)
            return false;
    }

    // The table decides whether this is a position the rules could have
    // produced -- Spider takes a finished run off for good, so what must come
    // back is two packs less thirteen for every run completed.
    if (!m_table.restore(columns, stock, int(suits), int(completed), int(moves)))
        return false;

    // A dealt card in the air would hide the restored column's foot until it
    // landed, at an address that now means nothing.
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
    m_undoAction->setEnabled(false);
    const QString wanted = QStringLiteral("spider-suits-%1").arg(m_table.suits()); // untranslated: an object name
    for (QAction* a : m_actions) {
        if (a->isCheckable() && a->objectName() == wanted)
            a->setChecked(true);
    }
    m_resumed = true;
    m_celebration.stop();
    m_record.newDeal();
    m_record.setVariant(QStringLiteral("_%1_suit").arg(m_table.suits())); // untranslated: settings key
    m_record.restored();
    m_hintsUsed = 0;
    update();
    refresh();
    return true;
}

double SpiderView::cardWidth() const
{
    const double byWidth = (width() - 2 * kMargin - (kColumns - 1) * 6.0) / kColumns;
    // The caption's strip comes off the height before the card is sized: the
    // piles are anchored to the top, so a smaller card is what keeps the tail
    // of a long column clear of the sentence under it.
    // kTallestColumn is what a column actually reaches, not a guess: the
    // deal leaves five face-down cards under one face-up, and the five dealt
    // rows add a face-up card each. The budget read 2.2, so a column that had taken every row ran a third of the
    // surface past the bottom, under the caption (GHUB-0160).
    const double byHeight =
        (height() - 2 * kMargin - captionBand(QRectF(rect()))) / (CardArt::kAspect * kTallestColumn);
    return std::max(30.0, std::min(byWidth, byHeight));
}

double SpiderView::fanStep(const std::vector<Card>& column, int index) const
{
    return column[std::size_t(index)].faceUp ? cardHeight() * kFaceUpStep : cardHeight() * kFaceDownStep;
}

QRectF SpiderView::columnOrigin(int column) const
{
    const double w = cardWidth();
    const double step = w + 6.0;
    return { kMargin + step * column, kMargin, w, cardHeight() };
}

// The height budget covers a fully DEALT table, which is what
// aFullSpiderTableStaysOnTheSurface asserts. Moving runs between columns grows
// one past any dealt length, so an overlong column tightens rather than every
// card shrinking -- the same trade Klondike and FreeCell make, and for the same
// reason: this game is read by pip pattern (GHUB-0089).
double SpiderView::fanScale(const std::vector<Card>& column) const
{
    if (column.size() < 2)
        return 1.0;
    double natural = 0.0;
    for (int i = 0; i < int(column.size()) - 1; ++i)
        natural += fanStep(column, i);
    if (natural <= 0.0)
        return 1.0;

    const double room = roomForColumns() - columnOrigin(0).top() - cardHeight();
    if (natural <= room)
        return 1.0;
    // At least a pixel per card, so a column never stacks into one place.
    return std::max(room, double(column.size() - 1)) / natural;
}

QRectF SpiderView::cardRect(int column, int index) const
{
    QRectF r = columnOrigin(column);
    const std::vector<Card>& col = m_table.columns()[std::size_t(column)];
    const double scale = fanScale(col);
    double y = r.top();
    for (int i = 0; i < index && i < int(col.size()); ++i)
        y += fanStep(col, i) * scale;
    r.moveTop(y);
    return r;
}

double SpiderView::deepestColumnBottom() const
{
    double deepest = 0.0;
    for (int col = 0; col < kColumns; ++col) {
        const std::vector<Card>& column = m_table.columns()[std::size_t(col)];
        if (!column.empty())
            deepest = std::max(deepest, cardRect(col, int(column.size()) - 1).bottom());
    }
    return deepest;
}

double SpiderView::roomForColumns() const
{
    return height() - kMargin - captionBand(QRectF(rect()));
}

QRectF SpiderView::hintArea() const
{
    // Left of the stock, whose stack spreads a little past its top card.
    return { 0.0, 0.0, std::max(0.0, stockRect().left() - cardWidth() * 0.1), double(height()) };
}

QRectF SpiderView::stockRect() const
{
    const double w = cardWidth();
    // The caption's plate is opaque and painted last, so anchoring to the
    // bottom of the WIDGET puts the stock under it. cardWidth() already takes
    // the band off the height it sizes against; the anchor has to as well.
    const double bottom = height() - captionBand(QRectF(rect()));
    return { width() - kMargin - w, bottom - kMargin - cardHeight(), w, cardHeight() };
}

void SpiderView::dealRow()
{
    if (m_table.stock().empty())
        return;
    // Before anything is measured: the last row's cards land first, or this
    // row re-fans their columns under them.
    landDealtCards();
    // A run in hand goes back first; the table refuses a row while one is
    // held (GHUB-0294).
    if (m_table.holding()) {
        m_table.putBack();
        m_drag.clear();
        m_dragging = false;
        m_pressValid = false;
        m_keyHolding = false;
    }

    // Where everything is BEFORE the deal. A run the row finishes is taken
    // off inside dealRow(), so afterwards it no longer exists to be measured.
    const std::array<std::vector<Card>, kColumns> before = m_table.columns();
    std::array<std::vector<QRectF>, kColumns> beforeRects;
    for (int col = 0; col < kColumns; ++col) {
        for (int i = 0; i < int(before[std::size_t(col)].size()); ++i)
            beforeRects[std::size_t(col)].push_back(cardRect(col, i));
    }
    // The row comes off the back of the stock, column 0 first.
    const std::vector<Card>& stock = m_table.stock();
    std::vector<Card> dealt(stock.rbegin(),
                            stock.rbegin() + std::min<qsizetype>(kColumns, qsizetype(stock.size())));

    std::vector<int> harvested;
    if (!m_table.dealRow(&harvested)) {
        // The rule that stops a deal burying an empty column beyond recovery.
        m_undoAction->setEnabled(m_table.canUndo());
        clampCursor();
        Q_EMIT statusChanged(tr("Fill every empty column before dealing a new row."));
        update();
        return;
    }
    m_undoAction->setEnabled(m_table.canUndo());
    Sound::instance().play(Sound::kCardDeal);
    launchDealtRow(before, beforeRects, dealt, harvested);

    update();
    refresh();
    checkWin();
}

void SpiderView::checkWin()
{
    if (!m_table.won() || m_won)
        return;
    m_won = true;
    Sound::instance().play(Sound::kWin);
    const bool newBest = Scores::instance().recordLow(Scores::spiderBestMoves(m_table.suits()), m_table.moves());
    refresh();

    // GHUB-0440: the cards fall, and the statistics follow on the table.
    const QString note = newBest ? tr("Moves: %1 — a new best!").arg(m_table.moves())
                                 : tr("Moves: %1.   Best: %2.")
                                       .arg(m_table.moves())
                                       .arg(Scores::instance().best(Scores::spiderBestMoves(m_table.suits())));
    const SolitaireRecord::Win win = m_record.won();
    // The last card home lands at once: the cards leave from where it lands.
    cardflight::landFlights(m_flights, m_flightTimer);
    m_settle.clear();
    m_celebration.start(celebrationPiles(),
                        WinCelebration::winPanel(tr("All eight runs complete!"), note, win, m_record.stats()));
}

void SpiderView::refresh()
{
    m_hint.clear(); // the table changed under it
    // The first move of a deal counts it as played (GHUB-0440).
    if (!m_won && m_table.undoDepth() > (holdingARun() ? 1u : 0u))
        m_record.moved();
    // The one-suit name is its own string: with no translation loaded, a %n
    // form prints its English source as written for every count.
    QString line = tr("%1   Runs %2/8   Stock %3   Moves %4")
                       .arg(m_won                   ? tr("Solved!")
                            : m_table.suits() == 1 ? tr("Spider (1 suit)")
                            : tr("Spider (%n suits)", nullptr, m_table.suits()))
                       .arg(m_table.completed())
                       .arg(m_table.stock().size() / kColumns)
                       .arg(m_table.moves());
    if (m_hintsUsed > 0)
        line = tr("%1   Hints %2").arg(line).arg(m_hintsUsed);
    Q_EMIT statusChanged(line);
}

void SpiderView::paintEvent(QPaintEvent*)
{
    QPainter p(this);
    p.setRenderHint(QPainter::Antialiasing, true);

    Theme::paintFelt(p, rect(), Theme::kFeltTealTop, Theme::kFeltTealBottom);

    // One match per flight, so two identical cards in the air do not both
    // suppress the same destination copy. Reset every repaint.
    m_flightConsumed.assign(m_flights.size(), 0);

    for (int col = 0; col < kColumns; ++col) {
        const std::vector<Card>& column = m_table.columns()[std::size_t(col)];
        if (column.empty()) {
            CardArt::paintSlot(p, columnOrigin(col));
            continue;
        }
        const int movable = movableRunLength(col);
        // A dealt card is on its way here; drawing it too shows it twice. The
        // cards in the air are always the column's foot -- a deal lands each
        // column top first, and a dealt row is one card -- so they are counted
        // from the foot up, stopping at the first that has landed. Counting
        // from the top instead would let a deeper twin of a flying card take
        // its flight, which in a two-pack game is routine.
        int shown = int(column.size());
        while (shown > 0
               && cardflight::suppressAt(m_flights, m_flightConsumed, col,
                                         column[std::size_t(shown - 1)]))
            --shown;
        for (int i = 0; i < shown; ++i) {
            const QRectF r = cardRect(col, i);
            if (column[std::size_t(i)].faceUp) {
                CardArt::paintFace(p, r, column[std::size_t(i)]);
                // Mark where the liftable run starts, so the player can see
                // what will come away in one piece.
                if (i == int(column.size()) - movable && movable > 1)
                    CardArt::paintHighlight(p, r, QColor(0xff, 0xd5, 0x4f, 150));
            } else {
                CardArt::paintBack(p, r);
            }
        }
    }

    // Stock, drawn as a small stack in the corner.
    if (!m_table.stock().empty()) {
        const QRectF s = stockRect();
        const int stacks = int(m_table.stock().size() / kColumns);
        for (int i = 0; i < std::min(stacks, 5); ++i)
            CardArt::paintBack(p, s.translated(-i * 5.0, -i * 2.0));
    }

    // A dealt row on its way in and a completed run on its way out, above the
    // table and below the hand.
    for (const cardflight::Flight& f : m_flights) {
        if (f.delay > f.appearsWithin)
            continue;
        const QPointF at = cardflight::settlingPositionOf(f, cardflight::settleReach(cardHeight()));
        // A card dealt face down flies face down (GHUB-0297).
        const QRectF r(at, QSizeF(cardWidth(), cardHeight()));
        if (f.card.faceUp)
            CardArt::paintFace(p, r, f.card);
        else
            CardArt::paintBack(p, r);
    }

    m_settle.paintGlints(p);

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

    // The keyboard's run and the cursor, over everything but the caption.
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

std::vector<WinCelebration::Pile> SpiderView::celebrationPiles() const
{
    // Spider puts its finished runs away, so the cards rise from the tops of
    // the first eight columns, a run each, king first.
    static constexpr Suit kOrder[] = { Suit::Spades, Suit::Hearts, Suit::Clubs, Suit::Diamonds };
    std::vector<WinCelebration::Pile> piles;
    for (int run = 0; run < SpiderTable::kRunsToWin; ++run) {
        WinCelebration::Pile pile;
        pile.rect = columnOrigin(run % kColumns);
        const Suit suit = kOrder[std::size_t(run % std::max(1, m_table.suits()))];
        for (int rank = kAce; rank <= kKing; ++rank)
            pile.cards.push_back(Card { suit, rank, true });
        piles.push_back(pile);
    }
    return piles;
}

void SpiderView::showStatistics()
{
    if (m_celebration.falling())
        return;
    m_celebration.showPanel(WinCelebration::statsPanel(tr("Spider statistics"), m_record.stats()));
}

void SpiderView::mousePressEvent(QMouseEvent* event)
{
    if (event->button() != Qt::LeftButton)
        return;
    landDealtCards();

    m_pressPos = event->position();
    m_pressValid = false;

    // A run already held, by a click or by the keyboard: this press says where
    // it goes (GHUB-0069). It is the press Space makes with the cursor there,
    // so a refused column keeps the run in hand and its own column puts it
    // back. A press on bare felt puts it back too, and so does one on the
    // stock, which then deals: the stock is never a destination, and a click
    // there means "deal", whatever is in hand.
    if (m_keyHolding) {
        // A card you can see wins over the stock, as below (GHUB-0160); the
        // stock wins over a column's drop zone, which reaches under it.
        int target = -1;
        for (int col = 0; col < kColumns && target < 0; ++col) {
            for (int i = 0; i < int(m_table.columns()[std::size_t(col)].size()); ++i) {
                if (cardRect(col, i).contains(event->position())) {
                    target = col;
                    break;
                }
            }
        }
        const bool onStock = target < 0 && stockRect().contains(event->position());
        if (target < 0 && !onStock)
            target = columnAt(event->position());
        if (target >= 0) {
            m_cursorCol = target;
            m_cursorDepth = 99; // the top of the column; clamped
            pressAtCursor();
            clampCursor();
            update();
            return;
        }
        m_table.putBack();
        m_keyHolding = false;
        m_drag.clear();
        if (!onStock) {
            clampCursor();
            update();
            return;
        }
        // On the stock: the run is back, and the press deals the row.
        m_cursorCol = kStockStop;
        clampCursor();
        dealRow();
        return;
    }

    // Columns first. The stock sits at the bottom right, over the tail of the
    // last column, so testing it first deals a row when the player meant to
    // pick up a card they can see (GHUB-0160). Klondike's hitTest already
    // orders it this way.
    for (int col = 0; col < kColumns; ++col) {
        const std::vector<Card>& column = m_table.columns()[std::size_t(col)];
        const int movable = movableRunLength(col);
        const int firstMovable = int(column.size()) - movable;

        for (int i = int(column.size()) - 1; i >= 0; --i) {
            if (!cardRect(col, i).contains(event->position()))
                continue;
            // The cursor follows the mouse, so the two ways of playing never
            // disagree about where you are.
            m_cursorCol = col;
            m_cursorDepth = i;
            clampCursor();
            update();
            if (!column[std::size_t(i)].faceUp || i < firstMovable)
                return; // grabbed a card that cannot move as a unit
            m_dragFrom = col;
            m_dragIndex = i;
            m_pressValid = true;
            m_dragGrab = event->position() - cardRect(col, i).topLeft();
            return;
        }
    }

    if (stockRect().contains(event->position())) {
        m_cursorCol = kStockStop;
        clampCursor();
        dealRow();
    }
}

void SpiderView::mouseMoveEvent(QMouseEvent* event)
{
    if (!m_pressValid)
        return;

    if (!m_dragging) {
        const QPointF delta = event->position() - m_pressPos;
        if (std::hypot(delta.x(), delta.y()) < kDragThreshold)
            return;
        // The table lifts, and banks the undo snapshot BEFORE the cards leave
        // the column, so the snapshot is of a table that still holds them.
        m_drag = m_table.lift(m_dragFrom, m_dragIndex);
        if (m_drag.empty())
            return;
        m_dragging = true;
    }

    m_dragPos = event->position();
    update();
}

void SpiderView::mouseReleaseEvent(QMouseEvent* event)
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
    const int target = columnAt(event->position());

    const QPointF dragTopLeft(m_dragPos.x() - m_dragGrab.x(), m_dragPos.y() - m_dragGrab.y());
    if (dropHeldOn(target, dragTopLeft) == SpiderTable::Drop::Refused)
        m_table.putBack();
    m_undoAction->setEnabled(m_table.canUndo());

    m_drag.clear();
    m_pressValid = false;
    clampCursor();
    update();
    refresh();
    checkWin();
}

SpiderTable::Drop SpiderView::dropHeldOn(int target, QPointF runTopLeft)
{
    // What the target column holds, and where each card is sitting, BEFORE the
    // drop. A completed run is taken off inside dropOn(), so by the time it
    // reports Completed those thirteen cards no longer exist to be measured.
    std::vector<Card> preColumn;
    std::vector<QRectF> preRects;
    if (target >= 0 && target < kColumns) {
        preColumn = m_table.columns()[std::size_t(target)];
        for (int i = 0; i < int(preColumn.size()); ++i)
            preRects.push_back(cardRect(target, i));
    }
    const std::vector<Card> dragged = m_drag;

    // The view decides WHICH column the drop landed on; the table decides
    // whether the run may go there, turns over what it uncovered and takes off
    // a completed run.
    const SpiderTable::Drop result = target >= 0 && target < kColumns
        ? m_table.dropOn(target) : SpiderTable::Drop::Refused;
    if (result == SpiderTable::Drop::Refused)
        return result;

    Sound::instance().play(Sound::kCardPlace);
    if (result == SpiderTable::Drop::Completed) {
        Sound::instance().play(Sound::kWin);
        // The pile as it stood the instant before the harvest: what was in
        // the column, then the run that was just dropped on top of it. The
        // last kRunLength of that is what left.
        std::vector<Card> pile = preColumn;
        std::vector<QRectF> rects = preRects;
        const double w = cardWidth();
        const double h = cardHeight();
        for (int i = 0; i < int(dragged.size()); ++i) {
            pile.push_back(dragged[std::size_t(i)]);
            rects.emplace_back(runTopLeft.x(), runTopLeft.y() + i * h * kFaceUpStep, w, h);
        }
        if (int(pile.size()) >= SpiderTable::kRunLength) {
            const std::size_t first = pile.size() - SpiderTable::kRunLength;
            launchCompletedRun({ pile.begin() + qsizetype(first), pile.end() },
                               { rects.begin() + qsizetype(first), rects.end() });
        }
    }
    return result;
}

// ---------------------------------------------------------------------------
// Keyboard (GHUB-0168): the boards' scheme, as in KlondikeView. Arrows step
// between the ten columns and the stock and along the run a column can give
// up; Space lifts, Space drops, Escape puts back.
// ---------------------------------------------------------------------------

void SpiderView::clampCursor()
{
    m_cursorCol = std::clamp(m_cursorCol, 0, int(kStockStop));
    if (m_cursorCol == kStockStop) {
        m_cursorDepth = -1;
        return;
    }
    const std::vector<Card>& column = m_table.columns()[std::size_t(m_cursorCol)];
    if (column.empty()) {
        m_cursorDepth = 0;
        return;
    }
    const int last = int(column.size()) - 1;
    // Only the same-suit run at the foot of a column comes away, so that is
    // the whole range the cursor can stand on -- and while a run is held the
    // cursor points at a column, so it sits on the top.
    const int firstMovable = int(column.size()) - std::max(1, movableRunLength(m_cursorCol));
    m_cursorDepth = m_keyHolding ? last : std::clamp(m_cursorDepth, firstMovable, last);
}

int SpiderView::columnAt(QPointF pos) const
{
    for (int col = 0; col < kColumns; ++col) {
        QRectF zone = columnOrigin(col);
        const std::vector<Card>& column = m_table.columns()[std::size_t(col)];
        if (!column.empty())
            zone = zone.united(cardRect(col, int(column.size()) - 1));
        zone.setBottom(zone.bottom() + cardHeight() * 0.5);
        if (zone.contains(pos))
            return col;
    }
    return -1;
}

QRectF SpiderView::cursorRect() const
{
    if (m_keyHolding && !m_drag.empty()) {
        const QRectF first = heldLandingRect();
        return first.united(first.translated(0, (int(m_drag.size()) - 1) * cardHeight() * kFaceUpStep));
    }
    if (m_cursorCol == kStockStop)
        return stockRect();
    const std::vector<Card>& column = m_table.columns()[std::size_t(m_cursorCol)];
    return column.empty()
        ? columnOrigin(m_cursorCol)
        // The card and everything under it: what Space would lift.
        : cardRect(m_cursorCol, m_cursorDepth).united(cardRect(m_cursorCol, int(column.size()) - 1));
}

QRectF SpiderView::heldLandingRect() const
{
    QRectF r = m_cursorCol == kStockStop ? stockRect() : columnOrigin(m_cursorCol);
    if (m_cursorCol < kStockStop) {
        const std::vector<Card>& column = m_table.columns()[std::size_t(m_cursorCol)];
        if (!column.empty())
            r = cardRect(m_cursorCol, int(column.size()) - 1)
                    .translated(0, cardHeight() * kFaceUpStep * fanScale(column));
    }
    // Raised off the column, so it reads as held rather than as played.
    return r.translated(cardWidth() * 0.10, -cardHeight() * 0.06);
}

void SpiderView::pressAtCursor()
{
    landDealtCards();
    if (m_keyHolding) {
        dropAtCursor();
        return;
    }
    if (m_cursorCol == kStockStop) {
        dealRow();
        return;
    }
    const std::vector<Card>& column = m_table.columns()[std::size_t(m_cursorCol)];
    if (column.empty() || !column[std::size_t(m_cursorDepth)].faceUp)
        return;
    // Banks the undo snapshot before the cards leave, as a drag does.
    m_drag = m_table.lift(m_cursorCol, m_cursorDepth);
    if (m_drag.empty())
        return;
    m_dragFrom = m_cursorCol;
    m_dragIndex = m_cursorDepth;
    m_keyHolding = true;
}

void SpiderView::dropAtCursor()
{
    if (m_cursorCol == m_dragFrom) {
        m_table.putBack();
        m_keyHolding = false;
        m_drag.clear();
        return;
    }
    const int dropped = int(m_drag.size());
    const SpiderTable::Drop result = dropHeldOn(m_cursorCol, heldLandingRect().topLeft());
    // Not a legal home: keep holding, so the player can try another column.
    if (result == SpiderTable::Drop::Refused)
        return;

    m_keyHolding = false;
    m_drag.clear();
    // Onto the first card of the run it dropped, so Space can pick it up
    // again. A completed run has left, and the clamp finds what is there now.
    m_cursorDepth = int(m_table.columns()[std::size_t(m_cursorCol)].size()) - dropped;
    m_undoAction->setEnabled(m_table.canUndo());
    refresh();
    checkWin();
}

void SpiderView::keyPressEvent(QKeyEvent* event)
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
        m_cursorDepth = 99; // the top of the new column; clamped
        break;
    case Qt::Key_Right:
        m_cursorCol = std::min(int(kStockStop), m_cursorCol + 1);
        m_cursorDepth = 99;
        break;
    case Qt::Key_Up:
        if (!m_keyHolding && m_cursorCol != kStockStop)
            --m_cursorDepth;
        break;
    case Qt::Key_Down:
        if (!m_keyHolding && m_cursorCol != kStockStop)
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
        m_table.putBack();
        m_keyHolding = false;
        m_drag.clear();
        break;
    default:
        GameView::keyPressEvent(event);
        return;
    }

    clampCursor();
    update();
}

void SpiderView::launchCompletedRun(const std::vector<Card>& run,
                                    const std::vector<QRectF>& fromRects, double after)
{
    if (run.size() != fromRects.size() || run.empty())
        return;

    // The stock corner: the one anchor on this surface that means "put away".
    // Spider draws no completed-runs pile — the count lives in the status bar,
    // which is the one place this project knows the owner does not read. Giving
    // those runs a home of their own is a layout change and a bigger item than
    // this one; the motion at least answers where they went.
    const QPointF home = stockRect().topLeft();
    for (int i = 0; i < int(run.size()); ++i) {
        cardflight::Flight f;
        f.card = run[std::size_t(i)];
        f.from = fromRects[std::size_t(i)].topLeft();
        f.to = home;
        f.delay = after + i * cardflight::kStagger;
        f.speed = 2.2;
        // Nothing on this surface draws a completed run, so there is no
        // destination copy to suppress and no key to suppress it by.
        f.destination = -1;
        m_flights.push_back(f);
    }
    startFlights();
    m_settle.glint(0, m_flights.back().delay + 1.0 / m_flights.back().speed);
}

void SpiderView::launchDealtRow(const std::array<std::vector<Card>, kColumns>& before,
                                const std::array<std::vector<QRectF>, kColumns>& beforeRects,
                                const std::vector<Card>& dealt, const std::vector<int>& harvested)
{
    // Slower and further apart than a completed run: a run is one thing
    // leaving, and a row is ten separate answers to "where did that go?".
    constexpr double kDealSpeed = 2.5;
    constexpr double kDealStagger = 0.08;
    // A finished run sits complete for a beat before it leaves, so the card
    // that finished it is seen to be the one that did.
    constexpr double kRunPause = 0.3;

    const QPointF from = stockRect().topLeft();
    for (int col = 0; col < int(dealt.size()); ++col) {
        const bool finished =
            std::find(harvested.begin(), harvested.end(), col) != harvested.end();
        const std::vector<Card>& column = m_table.columns()[std::size_t(col)];

        cardflight::Flight f;
        f.card = dealt[std::size_t(col)];
        f.card.faceUp = true;
        f.from = from;
        f.delay = col * kDealStagger;
        f.speed = kDealSpeed;
        if (finished) {
            // The column no longer holds this card, so there is nothing to
            // suppress: it lands where it WOULD have sat, one step below what
            // was the foot of the column -- heldLandingRect's arithmetic.
            const std::vector<Card>& was = before[std::size_t(col)];
            const QRectF foot = beforeRects[std::size_t(col)].back();
            const QRectF landed = foot.translated(0, cardHeight() * kFaceUpStep * fanScale(was));
            f.to = landed.topLeft();
            f.destination = -1;
            m_flights.push_back(f);

            // Then the run leaves with it: the twelve it landed on, and itself.
            const std::size_t first = was.size() - (SpiderTable::kRunLength - 1);
            std::vector<Card> run(was.begin() + qsizetype(first), was.end());
            std::vector<QRectF> rects(beforeRects[std::size_t(col)].begin() + qsizetype(first),
                                      beforeRects[std::size_t(col)].end());
            run.push_back(f.card);
            rects.push_back(landed);
            const std::size_t ace = m_flights.size() + run.size() - 1;
            const double landsAt = f.delay + 1.0 / kDealSpeed;
            launchCompletedRun(run, rects, landsAt + kRunPause);
            // The Ace leaves last, so its second leg waits at the foot of the
            // run from the start -- and must not be drawn there while its first
            // leg is still on the way. It appears as the first leg lands.
            if (ace < m_flights.size())
                m_flights[ace].appearsWithin = m_flights[ace].delay - landsAt;
            continue;
        }
        if (column.empty())
            continue;
        f.to = cardRect(col, int(column.size()) - 1).topLeft();
        f.destination = col;
        m_flights.push_back(f);
    }
    startFlights();
}

void SpiderView::launchDeal()
{
    const QPointF from = stockRect().topLeft();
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
            // Face down but for each column's last card, as it will lie.
            f.card = column[row];
            f.from = from;
            f.to = cardRect(col, int(row)).topLeft();
            f.delay = dealt++ * cardflight::kStagger;
            f.destination = col;
            m_flights.push_back(f);
        }
    }
    startFlights();
}

void SpiderView::startFlights()
{
    cardflight::startFlightTimer(m_flightTimer, this, m_flights);
}

void SpiderView::landDealtCards()
{
    const auto dealt = std::remove_if(m_flights.begin(), m_flights.end(),
                                      [](const cardflight::Flight& f) { return f.destination >= 0; });
    if (dealt == m_flights.end())
        return;
    m_flights.erase(dealt, m_flights.end());
    if (m_flights.empty() && m_flightTimer != nullptr)
        m_flightTimer->stop();
    update();
}

void SpiderView::settleForChange()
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

void SpiderView::deactivate()
{
    m_record.suspend();
    m_celebration.skip();
    settleForChange();
}

void SpiderView::applyLegibility(bool enabled)
{
    // The band comes off the height this view solves its card size from, so
    // every rect on the surface moves.
    settleForChange();
    GameView::applyLegibility(enabled);
}

void SpiderView::resizeEvent(QResizeEvent* event)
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

void SpiderView::showHint()
{
    if (m_dragging || m_won)
        return;
    settleForChange();
    const SpiderTable::Hint h = m_table.hint();
    ++m_hintsUsed;
    refresh();

    QRectF card;
    QRectF target;
    HintPlace place = HintPlace::Nowhere;
    if (h.why == HintWhy::DealRow) {
        card = stockRect();
    } else if (h.why != HintWhy::None) {
        // The run is ringed whole, from the card named down to the column's foot.
        const int last = int(m_table.columns()[std::size_t(h.fromColumn)].size()) - 1;
        card = cardRect(h.fromColumn, h.fromIndex).united(cardRect(h.fromColumn, last));
        const std::vector<Card>& to = m_table.columns()[std::size_t(h.toColumn)];
        place = to.empty() ? HintPlace::Space : HintPlace::OnCard;
        target = to.empty() ? columnOrigin(h.toColumn) : cardRect(h.toColumn, int(to.size()) - 1);
    }
    m_hint.show(card, target, hintSentence(h.why, h.card, place, h.onto));
}
