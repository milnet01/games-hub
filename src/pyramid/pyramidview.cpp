#include "pyramidview.h"
#include "pyramid/pyramidtable.h"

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
#include <QPushButton>
#include <QTimer>

#include <algorithm>
#include <cmath>

namespace {
// The margin and the fan step are shared by the layout and by the height budget
// that sizes the card. They were two independent literals until the budget's
// 0.52 drifted from the painter's 0.46-of-a-card-height, and the stock and waste
// were drawn over the bottom row at every window size.
constexpr double kMargin = 16.0;
constexpr double kFanStep = 0.46;
// The ring round a card the keyboard or a hint points at.
const QColor kHighlight(0xff, 0xd5, 0x4f);
// How far the next card in a row sits from the last, in card widths. The
// painter and the arrow stops share it.
constexpr double kAcrossStep = 0.56;
// A function for the reason scores.h's own key helpers are: nothing is built
// at static-initialisation time, and QStringLiteral's data is static, so the
// copy this returns costs nothing.
QString bestKey() { return QStringLiteral("pyramid/best_pairs"); } // untranslated: settings key
}

PyramidView::PyramidView(QWidget* parent)
    : GameView(parent)
{
    setMinimumSize(PyramidView::minimumSizeHint());
    // Without it setFocus() does nothing and no key ever arrives (GHUB-0168).
    setFocusPolicy(Qt::StrongFocus);
    buildActions();
    dealTable();
}

void PyramidView::buildActions()
{
    auto* newAction = new QAction(tr("New Deal"), this);
    newAction->setShortcut(QKeySequence::New);
    connect(newAction, &QAction::triggered, this, &PyramidView::newGame);
    m_actions.append(newAction);

    m_undoAction = new QAction(tr("Undo"), this);
    m_undoAction->setShortcut(QKeySequence::Undo);
    m_undoAction->setEnabled(false);
    connect(m_undoAction, &QAction::triggered, this, &PyramidView::undo);
    m_actions.append(m_undoAction);

    // H: free in every solitaire, and the key Mahjong Solitaire's Hint uses.
    auto* hint = new QAction(tr("Hint"), this);
    hint->setToolTip(tr("Show a good move and why (H)"));
    connect(hint, &QAction::triggered, this, &PyramidView::showHint);
    m_actions.append(hint);

    // GHUB-0440: the statistics, large on the table.
    auto* stats = new QAction(tr("Statistics"), this);
    stats->setToolTip(tr("Games played and won, wins in a row and the best time"));
    connect(stats, &QAction::triggered, this, &PyramidView::showStatistics);
    m_actions.append(stats);
    m_celebration.onNewDeal = [this] { newGame(); };
}

// GHUB-0016. The rules as PyramidTable enforces them and the controls as the
// mouse and key handlers below take them.
QString PyramidView::rulesText() const
{
    return tr(
        "<h3>The aim</h3>"
        "<p>Clear away every card in the pyramid. You do it by taking cards in "
        "pairs that add up to thirteen.</p>"

        "<h3>How it plays</h3>"
        "<p>Twenty-eight cards are dealt face up in a pyramid of seven rows. Each "
        "card rests on the two cards below it. The rest of the pack is the stock, "
        "face down below the pyramid. Beside it is the waste, where cards from the "
        "stock are turned face up.</p>"
        "<p>Each card has a value. An Ace is one. Two to ten are the number on the "
        "card. A Jack is eleven, a Queen twelve and a King thirteen. So these "
        "pairs add up to thirteen:</p>"
        "<ul>"
        "<li>Ace and Queen</li>"
        "<li>Two and Jack</li>"
        "<li>Three and Ten</li>"
        "<li>Four and Nine</li>"
        "<li>Five and Eight</li>"
        "<li>Six and Seven</li>"
        "</ul>"
        "<p>A King is thirteen on its own, so it is taken by itself.</p>"
        "<ul>"
        "<li>You can only take a pyramid card when nothing rests on it. That means "
        "both cards below it have gone.</li>"
        "<li>The top card of the waste can pair with a pyramid card.</li>"
        "<li>Turning the stock moves one card at a time onto the waste.</li>"
        "<li>When the stock is empty, you can turn the waste back over to make a new "
        "stock. You may do this twice. After that, the stock cannot be used "
        "again.</li>"
        "</ul>"
        "<p>You win when the pyramid is gone. Cards left in the stock or waste do not "
        "matter. If you run out of moves, start a new deal.</p>"
        "<p>The game counts the pairs you take. A King taken alone counts as one. "
        "Your best includes games you win, games with no moves left and games you end "
        "by choosing New Deal.</p>"

        "<h3>Controls</h3>"
        "<p><b>With the mouse:</b></p>"
        "<ul>"
        "<li>Click a card to pick it. It lights up. Then click the card that makes "
        "thirteen with it, and both are taken.</li>"
        "<li>If the two do not add up, the game tells you, and the second card "
        "becomes the picked one.</li>"
        "<li>Click a picked card again, or the empty table, to let it go.</li>"
        "<li>Click a King to take it straight away.</li>"
        "<li>Click the stock to turn a card onto the waste. When it is empty and "
        "shows Redeal, click it to turn the waste back over.</li>"
        "</ul>"
        "<p><b>With the keyboard:</b></p>"
        "<ul>"
        "<li>When you use the keys, a gold frame shows where you are. It only stops "
        "on cards that can be taken, the stock and the waste.</li>"
        "<li>The arrow keys move the frame to the nearest such place in that "
        "direction.</li>"
        "<li>Space or Enter does what a click does there.</li>"
        "<li>Escape lets go of the picked card.</li>"
        "</ul>"
        "<p><b>On the toolbar:</b></p>"
        "<ul>"
        "<li>New Deal starts a fresh game. Ctrl+N does the same.</li>"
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

void PyramidView::newGame()
{
    if (!m_won && (m_table.canUndo() || m_resumed))
        Scores::instance().recordHigh(bestKey(), m_table.pairs());
    dealTable();
    launchDeal();
}

void PyramidView::dealTable()
{
    m_resumed = false;
    m_celebration.stop();
    m_record.newDeal();
    m_hintsUsed = 0;
    clearFlights();
    m_table.deal();
    Sound::instance().play(Sound::kShuffle);
    clearSelection();
    resetCursor();
    m_won = false;
    m_announced = false;
    m_undoAction->setEnabled(false);

    update();
    refresh();
}

void PyramidView::activate()
{
    m_record.resume();
    refresh();
}

void PyramidView::deactivate()
{
    m_record.suspend();
    m_celebration.skip();
    m_hint.clear();
    clearFlights();
}

void PyramidView::applyLegibility(bool enabled)
{
    clearFlights();
    m_hint.clear();
    GameView::applyLegibility(enabled);
}

void PyramidView::undo()
{
    if (!m_table.canUndo())
        return;
    m_celebration.stop();
    m_table.undo();
    // The cards a take sent flying are back on the table.
    clearFlights();
    m_won = false;
    m_announced = false;
    clearSelection();
    clampCursor();
    m_undoAction->setEnabled(m_table.canUndo());
    update();
    refresh();
}

// ---------------------------------------------------------------------------
// Saving
// ---------------------------------------------------------------------------

// The table, not the moves that made it — see KlondikeView::saveState for why
// the card games save differently from Chess. Pyramid has no drag to fold back
// in, and a card in the air has already left the table for good. Version 2
// appends the keyboard cursor, last; a version-1 save still loads, with the
// cursor where a fresh deal puts it.
QByteArray PyramidView::saveState() const
{
    if (m_won || (!m_table.canUndo() && !m_resumed))
        return {};

    QByteArray blob;
    QDataStream out(&blob, QIODevice::WriteOnly);
    out.setVersion(QDataStream::Qt_6_0);
    out << quint32(2) << qint32(m_table.pairs()) << qint32(m_table.redeals())
        << qint32(m_table.pyramid().size());
    // A taken pyramid card keeps its slot and is simply marked gone, because the
    // slot above it still needs to know both its supports have been cleared.
    for (const Slot& s : m_table.pyramid()) {
        cardcodec::writeCard(out, s.card);
        out << qint8(s.removed ? 1 : 0);
    }
    cardcodec::writePile(out, m_table.stock());
    cardcodec::writePile(out, m_table.waste());
    out << qint8(m_cursorRow) << qint8(m_cursorIndex);
    return blob;
}

bool PyramidView::restoreState(const QByteArray& blob)
{
    constexpr int kPyramidCards = PyramidTable::kPyramidCards;

    QDataStream in(blob);
    in.setVersion(QDataStream::Qt_6_0);
    quint32 version = 0;
    qint32 pairs = 0;
    qint32 redeals = 0;
    // Not `slots`: that is a Qt keyword macro and expands to nothing, leaving an
    // error that points at the `=` (CLAUDE.md § Traps worth knowing).
    qint32 slotCount = 0;
    in >> version >> pairs >> redeals >> slotCount;
    if ((version != 1 && version != 2) || in.status() != QDataStream::Ok || pairs < 0 || pairs > PyramidTable::kPackSize || redeals < 0
        || redeals > PyramidTable::kMaxRedeals || slotCount != kPyramidCards)
        return false;

    std::vector<Slot> pyramid;
    pyramid.reserve(kPyramidCards);
    for (int i = 0; i < kPyramidCards; ++i) {
        Card c;
        if (!cardcodec::readCard(in, c))
            return false;
        qint8 removed = 0;
        in >> removed;
        if (in.status() != QDataStream::Ok)
            return false;
        pyramid.push_back({ c, removed != 0 });
    }

    std::vector<Card> stock;
    std::vector<Card> waste;
    if (!cardcodec::readPile(in, stock) || !cardcodec::readPile(in, waste))
        return false;

    qint8 cursorRow = kRows - 1;
    qint8 cursorIndex = 0;
    if (version >= 2) {
        in >> cursorRow >> cursorIndex;
        const int widest = cursorRow == kPileRow ? 1 : cursorRow;
        if (in.status() != QDataStream::Ok || cursorRow < 0 || cursorRow > kPileRow
            || cursorIndex < 0 || cursorIndex > widest)
            return false;
    }

    // The table decides whether this is a position the rules could have
    // produced -- the pack check lives with the rules, not with the reader.
    if (!m_table.restore(pyramid, stock, waste, int(pairs), int(redeals)))
        return false;

    clearFlights();
    m_won = false;
    m_announced = false;
    m_resumed = true;
    m_celebration.stop();
    m_record.newDeal();
    m_record.restored();
    m_hintsUsed = 0;
    clearSelection();
    m_cursorRow = cursorRow;
    m_cursorIndex = cursorIndex;
    clampCursor();
    m_undoAction->setEnabled(false);
    update();
    refresh();
    return true;
}

// ---------------------------------------------------------------------------
// Geometry
// ---------------------------------------------------------------------------

double PyramidView::cardWidth() const
{
    // The widest row is seven cards: six steps of kAcrossStep, then one whole
    // card, inside a margin each side.
    const double byWidth = (width() - 2 * kMargin) / ((kRows - 1) * kAcrossStep + 1.0);
    // What the height must hold, in card heights: six fan steps down the
    // pyramid, the bottom row's whole card, and the stock/waste row that
    // pileTop() anchors to the bottom. kFanStep is pyramidRect()'s own step, so
    // the budget and the painter cannot drift apart again. The caption's strip
    // comes off first, because pileTop() sits above it.
    constexpr double kHeightCost = (kRows - 1) * kFanStep + 1.0 + 1.0;
    const double byHeight =
        (height() - 2 * kMargin - captionBand(QRectF(rect()))) / (CardArt::kAspect * kHeightCost);
    return std::max(30.0, std::min(byWidth, byHeight));
}

QRectF PyramidView::pyramidRect(int row, int index) const
{
    const double w = cardWidth();
    const double h = cardHeight();
    const double stepX = w * kAcrossStep;
    const double stepY = h * kFanStep;
    const double rowWidth = stepX * row + w;
    const double left = (width() - rowWidth) / 2 + index * stepX;
    return { left, kMargin + row * stepY, w, h };
}

QRectF PyramidView::hintArea() const
{
    // Below the pyramid's foot and left of the stock: the one stretch of felt
    // no card ever reaches.
    const double top = pyramidRect(kRows - 1, 0).bottom() + kMargin * 0.5;
    return { 0.0, top, std::max(0.0, stockRect().left() - cardWidth() * 0.15), std::max(0.0, height() - top) };
}

QRectF PyramidView::stockRect() const
{
    const double w = cardWidth();
    return { width() / 2.0 - w * 1.25, pileTop(), w, cardHeight() };
}

QRectF PyramidView::wasteRect() const
{
    const double w = cardWidth();
    return { width() / 2.0 + w * 0.25, pileTop(), w, cardHeight() };
}

// The caption's plate is opaque and painted last, so a pile anchored to the
// bottom of the WIDGET is drawn and then covered. cardWidth() already takes
// the band off the height it sizes against; the anchor has to take it off too.
double PyramidView::pileTop() const
{
    return height() - captionBand(QRectF(rect())) - cardHeight() - kMargin;
}

QRectF PyramidView::rectOf(Source source, int index) const
{
    if (source == Source::Waste)
        return wasteRect();
    if (source == Source::Stock)
        return stockRect();
    const int row = PyramidTable::rowOf(index);
    return pyramidRect(row, index - slotIndex(row, 0));
}

std::optional<int> PyramidView::pyramidAt(QPointF pos) const
{
    // Bottom row first: lower cards are drawn over the ones above them.
    for (int row = kRows - 1; row >= 0; --row) {
        for (int i = 0; i <= row; ++i) {
            const int slot = slotIndex(row, i);
            if (m_table.pyramid()[std::size_t(slot)].removed)
                continue;
            if (pyramidRect(row, i).contains(pos))
                return isExposed(row, i) ? std::optional<int>(slot) : std::nullopt;
        }
    }
    return std::nullopt;
}

// ---------------------------------------------------------------------------
// Play
// ---------------------------------------------------------------------------

void PyramidView::clearSelection()
{
    m_hasSelection = false;
    m_selectedIndex = -1;
}

void PyramidView::select(Source source, int index)
{
    m_hasSelection = true;
    m_selectedSource = source;
    m_selectedIndex = index;
}

void PyramidView::tryPair(Source source, int index, const Card& card)
{
    // A King is 13 on its own.
    if (card.rank == kKing) {
        const QRectF from = rectOf(source, index);
        if (!m_table.takeKing(source, index))
            return;
        launchTaken({ from }, { card });
        m_undoAction->setEnabled(m_table.canUndo());
        clearSelection();
        Sound::instance().play(Sound::kCardPlace);
        update();
        refresh();
        checkEnd();
        return;
    }

    if (!m_hasSelection) {
        select(source, index);
        update();
        refresh();
        return;
    }

    // Clicking the same card again just deselects it.
    if (m_selectedSource == source && m_selectedIndex == index) {
        clearSelection();
        update();
        refresh();
        return;
    }

    const Card first = m_table.cardAt(m_selectedSource, m_selectedIndex);
    const QRectF firstFrom = rectOf(m_selectedSource, m_selectedIndex);
    const QRectF secondFrom = rectOf(source, index);

    if (!m_table.takePair(source, index, m_selectedSource, m_selectedIndex)) {
        refresh(tr("%1 and %2 make %3, not 13.")
                    .arg(rankLabel(first.rank))
                    .arg(rankLabel(card.rank))
                    .arg(first.rank + card.rank));
        select(source, index);
        update();
        return;
    }

    // The card picked first leaves first.
    launchTaken({ firstFrom, secondFrom }, { first, card });
    m_undoAction->setEnabled(m_table.canUndo());
    clearSelection();
    Sound::instance().play(Sound::kCardPlace);
    update();
    refresh();
    checkEnd();
}

void PyramidView::dealFromStock()
{
    const bool redealing = m_table.stock().empty();
    if (!m_table.drawFromStock()) {
        refresh(m_table.waste().empty() ? tr("The stock and waste are empty.") : tr("No redeals left."));
        return;
    }
    launchDraw(redealing);
    m_undoAction->setEnabled(m_table.canUndo());
    clearSelection();
    Sound::instance().play(Sound::kCardDeal);
    update();
    refresh();
    checkEnd();
}

void PyramidView::launchTaken(const std::vector<QRectF>& from, const std::vector<Card>& cards)
{
    // Off past the right edge, level with the stock and waste: away from
    // everything still in play, so the eye follows the pair out of the game
    // rather than onto another pile.
    const QPointF away(width() + cardWidth() * 0.5, pileTop());
    for (std::size_t i = 0; i < cards.size(); ++i) {
        cardflight::Flight f;
        f.card = cards[i];
        f.from = from[i].topLeft();
        f.to = away;
        f.delay = double(i) * cardflight::kStagger;
        f.speed = 2.2;
        m_flights.push_back(f);
    }
    startFlights();
}

void PyramidView::launchDeal()
{
    const QPointF from = stockRect().topLeft();
    for (int row = 0; row < kRows; ++row) {
        for (int i = 0; i <= row; ++i) {
            const int slot = slotIndex(row, i);
            cardflight::Flight f;
            f.card = m_table.pyramid()[std::size_t(slot)].card;
            f.from = from;
            f.to = pyramidRect(row, i).topLeft();
            f.delay = slot * cardflight::kStagger;
            f.destination = slot;
            m_flights.push_back(f);
        }
    }
    startFlights();
}

void PyramidView::launchDraw(bool redealt)
{
    cardflight::Flight f;
    if (redealt) {
        f.card = m_table.stock().back();
        f.from = wasteRect().topLeft();
        f.to = stockRect().topLeft();
        f.destination = kStockKey;
    } else {
        f.card = m_table.waste().back();
        f.from = stockRect().topLeft();
        f.to = wasteRect().topLeft();
        f.destination = kWasteKey;
    }
    m_flights.push_back(f);
    startFlights();
}

void PyramidView::startFlights()
{
    cardflight::startFlightTimer(m_flightTimer, this, m_flights);
}

void PyramidView::landDealtCards()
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

void PyramidView::clearFlights()
{
    cardflight::landFlights(m_flights, m_flightTimer);
}

void PyramidView::checkEnd()
{
    if (m_won)
        return;
    if (!m_table.cleared()) {
        if (m_table.stock().empty() && m_table.hint().why == HintWhy::None)
            Scores::instance().recordHigh(bestKey(), m_table.pairs());
        return;
    }

    m_won = true;
    Sound::instance().play(Sound::kWin);
    const bool newBest = Scores::instance().recordHigh(bestKey(), m_table.pairs());
    refresh();

    if (m_announced)
        return;
    m_announced = true;
    // GHUB-0440: the cards fall, and the statistics follow on the table.
    const QString note = newBest ? tr("Pairs taken: %1 — a new best.").arg(m_table.pairs())
                                 : tr("Pairs taken: %1.   Best: %2.")
                                       .arg(m_table.pairs()).arg(Scores::instance().best(bestKey()));
    const SolitaireRecord::Win win = m_record.won();
    // The last card home lands at once: the cards leave from where it lands.
    clearFlights();
    m_celebration.start(celebrationPiles(),
                        WinCelebration::winPanel(tr("The pyramid is gone!"), note, win, m_record.stats()));
}

void PyramidView::refresh(const QString& message)
{
    m_hint.clear(); // the table changed under it
    // The first move of a deal counts it as played (GHUB-0440).
    if (!m_won && m_table.canUndo())
        m_record.moved();
    int left = 0;
    for (const Slot& s : m_table.pyramid())
        if (!s.removed)
            ++left;

    QString line = message.isEmpty()
        ? tr("%1   Pyramid %2 left   Stock %3   Redeals %4")
              .arg(m_won ? tr("Cleared!") : tr("Match pairs adding to 13"))
              .arg(left)
              .arg(m_table.stock().size())
              .arg(PyramidTable::kMaxRedeals - m_table.redeals())
        : message;
    if (m_hintsUsed > 0)
        line = tr("%1   Hints %2").arg(line).arg(m_hintsUsed);
    Q_EMIT statusChanged(line);
}

// ---------------------------------------------------------------------------
// Painting
// ---------------------------------------------------------------------------

void PyramidView::paintEvent(QPaintEvent*)
{
    QPainter p(this);
    p.setRenderHint(QPainter::Antialiasing, true);
    Theme::paintFelt(p, rect(), Theme::kFeltTealTop, Theme::kFeltTealBottom);
    // One match per flight; see cardflight::suppressAt.
    m_flightConsumed.assign(m_flights.size(), 0);

    // Top row first, so lower cards overlap the ones they cover.
    for (int row = 0; row < kRows; ++row) {
        for (int i = 0; i <= row; ++i) {
            const int slot = slotIndex(row, i);
            // A dealt card still in the air is not on its slot yet.
            if (m_table.pyramid()[std::size_t(slot)].removed
                || cardflight::suppressAt(m_flights, m_flightConsumed, slot,
                                          m_table.pyramid()[std::size_t(slot)].card))
                continue;

            const QRectF r = pyramidRect(row, i);
            CardArt::paintFace(p, r, m_table.pyramid()[std::size_t(slot)].card);

            // Covered cards are dimmed: it is the quickest way to show what
            // can actually be taken.
            if (!isExposed(row, i)) {
                p.setPen(Qt::NoPen);
                p.setBrush(QColor(0, 0, 0, 105));
                p.drawRoundedRect(r, CardArt::cornerRadius(r), CardArt::cornerRadius(r));
            }
            if (m_hasSelection && m_selectedSource == Source::Pyramid && m_selectedIndex == slot)
                CardArt::paintHighlight(p, r, kHighlight);
        }
    }

    // A redealt stock still in the air leaves the slot showing until it lands.
    const std::vector<Card>& stock = m_table.stock();
    if (stock.empty() || cardflight::suppressAt(m_flights, m_flightConsumed, kStockKey, stock.back()))
        CardArt::paintSlot(p, stockRect(),
                           m_table.redealsLeft() && !m_table.waste().empty() ? redealCue() : QString());
    else
        CardArt::paintBack(p, stockRect());

    // A drawn card still in the air leaves the one beneath it showing.
    const std::vector<Card>& waste = m_table.waste();
    std::size_t wasteShown = waste.size();
    while (wasteShown > 0
           && cardflight::suppressAt(m_flights, m_flightConsumed, kWasteKey, waste[wasteShown - 1]))
        --wasteShown;
    if (wasteShown == 0) {
        CardArt::paintSlot(p, wasteRect());
    } else {
        CardArt::paintFace(p, wasteRect(), waste[wasteShown - 1]);
        if (m_hasSelection && m_selectedSource == Source::Waste)
            CardArt::paintHighlight(p, wasteRect(), kHighlight);
    }

    const double left = wasteRect().right() + kMargin;
    const QRectF scores(left, pileTop(), width() - left - kMargin, cardHeight());
    p.setFont(HintGlow::sentenceFont(font(), QRectF(rect()), Legibility::instance().enabled()));
    p.setPen(Qt::white);
    p.drawText(scores, Qt::AlignCenter, tr("Pairs %1\nBest %2")
                                          .arg(m_table.pairs()).arg(Scores::instance().best(bestKey())));

    // Cards in the air, above the table: taken ones on their way out, drawn
    // ones face up, and a redealt stock face down.
    for (const cardflight::Flight& f : m_flights) {
        const QRectF r(cardflight::settlingPositionOf(f, cardflight::settleReach(cardHeight())), QSizeF(cardWidth(), cardHeight()));
        if (f.card.faceUp)
            CardArt::paintFace(p, r, f.card);
        else
            CardArt::paintBack(p, r);
    }

    // Only once the keys are in use (GHUB-0219).
    if (keyCursorPainted())
        Theme::paintCardCursor(p, stopRect(m_cursorRow, m_cursorIndex),
                               Legibility::instance().enabled());

    // GHUB-0438: the hint's rings, and its reason where the caption goes.
    m_hint.paintRings(p, Legibility::instance().enabled());
    if (m_hint.showing())
        m_hint.paintSentence(p, hintArea(), HintGlow::sentenceFont(font(), QRectF(rect()), Legibility::instance().enabled()));
    else
        paintStatusCaption(p, QRectF(rect()));
    // GHUB-0440: the falling cards and the statistics, over everything.
    m_celebration.paint(p);
}

std::vector<WinCelebration::Pile> PyramidView::celebrationPiles() const
{
    // The pyramid is gone, so the pack rises from where its peak stood.
    WinCelebration::Pile pile;
    pile.rect = pyramidRect(0, 0);
    pile.cards = makeDeck();
    return { pile };
}

void PyramidView::showStatistics()
{
    if (m_celebration.falling())
        return;
    m_celebration.showPanel(WinCelebration::statsPanel(tr("Pyramid statistics"), m_record.stats()));
}

void PyramidView::mousePressEvent(QMouseEvent* event)
{
    if (event->button() != Qt::LeftButton || m_won)
        return;

    // The cursor follows the mouse, so the two ways of playing never disagree
    // about where you are. The press then goes through the same function the
    // keyboard's Space does.
    if (stockRect().contains(event->position())) {
        m_cursorRow = kPileRow;
        m_cursorIndex = 0;
        pressAtCursor();
        return;
    }

    if (!m_table.waste().empty() && wasteRect().contains(event->position())) {
        m_cursorRow = kPileRow;
        m_cursorIndex = 1;
        pressAtCursor();
        return;
    }

    if (const std::optional<int> slot = pyramidAt(event->position())) {
        const int row = PyramidTable::rowOf(*slot);
        if (row >= 0) {
            m_cursorRow = row;
            m_cursorIndex = *slot - slotIndex(row, 0);
        }
        pressAtCursor();
        return;
    }

    clearSelection();
    update();
    refresh();
}

// ---------------------------------------------------------------------------
// Keyboard (GHUB-0168): the boards' scheme. Pyramid pairs cards rather than
// moving them, so there is nothing to lift: Space does what a click does --
// picks the first card of a pair, takes the pair on the second, takes a King
// alone, deals from the stock. Escape drops the picked card. The cursor stands
// only on a card that can be taken, plus the stock.
// ---------------------------------------------------------------------------

bool PyramidView::isStop(int row, int index) const
{
    if (row == kPileRow)
        return index == 0 || (index == 1 && !m_table.waste().empty());
    if (row < 0 || row >= kRows || index < 0 || index > row)
        return false;
    return isExposed(row, index);
}

// Where a stop sits, in card widths from the middle of the table and measured
// the way the painter lays it out -- so the arrows follow the picture without
// depending on the window's size.
QPointF PyramidView::stopPos(int row, int index) const
{
    constexpr double kRowStep = kFanStep * CardArt::kAspect;
    if (row == kPileRow)
        // 1.9 is a stand-in for the distance down to the pile, which the
        // painter anchors to the bottom of the widget, not to a fixed number
        // of cards below the last row; the arrows only need it to be below.
        return { index == 0 ? -0.75 : 0.75, (kRows - 1) * kRowStep + 1.9 };
    return { (index - row / 2.0) * kAcrossStep, row * kRowStep };
}

QRectF PyramidView::stopRect(int row, int index) const
{
    if (row == kPileRow)
        return index == 0 ? stockRect() : wasteRect();
    return pyramidRect(row, index);
}

// An arrow goes to the nearest stop that way: the nearest row first, then the
// nearest along it. So Left and Right keep to the row while it has a stop.
void PyramidView::stepCursor(int dx, int dy)
{
    const QPointF from = stopPos(m_cursorRow, m_cursorIndex);
    int bestRow = -1;
    int bestIndex = -1;
    double bestAcross = 0.0;
    double bestAlong = 0.0;
    for (int row = 0; row <= kPileRow; ++row) {
        const int widest = row == kPileRow ? 1 : row;
        for (int i = 0; i <= widest; ++i) {
            if (!isStop(row, i) || (row == m_cursorRow && i == m_cursorIndex))
                continue;
            const QPointF d = stopPos(row, i) - from;
            const double ahead = dx != 0 ? d.x() * dx : d.y() * dy;
            if (ahead <= 1e-6)
                continue;
            const double across = std::abs(d.y());
            const double along = std::abs(d.x());
            const bool better = bestRow < 0 || across < bestAcross - 1e-6
                || (across < bestAcross + 1e-6 && along < bestAlong);
            if (better) {
                bestRow = row;
                bestIndex = i;
                bestAcross = across;
                bestAlong = along;
            }
        }
    }
    if (bestRow >= 0) {
        m_cursorRow = bestRow;
        m_cursorIndex = bestIndex;
    }
}

// A take or an undo can leave the cursor on a card that is gone or covered.
// It moves to the nearest stop, and the stock is always one.
void PyramidView::clampCursor()
{
    if (isStop(m_cursorRow, m_cursorIndex))
        return;
    const QPointF from = stopPos(std::clamp(m_cursorRow, 0, int(kPileRow)),
                                 std::max(0, m_cursorIndex));
    double best = -1.0;
    for (int row = kPileRow; row >= 0; --row) {
        const int widest = row == kPileRow ? 1 : row;
        for (int i = 0; i <= widest; ++i) {
            if (!isStop(row, i))
                continue;
            const QPointF d = stopPos(row, i) - from;
            const double dist = d.x() * d.x() + d.y() * d.y();
            if (best < 0 || dist < best) {
                best = dist;
                m_cursorRow = row;
                m_cursorIndex = i;
            }
        }
    }
}

void PyramidView::resetCursor()
{
    m_cursorRow = kRows - 1;
    m_cursorIndex = 0;
    clampCursor();
}

void PyramidView::pressAtCursor()
{
    landDealtCards();
    if (m_won)
        return;
    if (m_cursorRow == kPileRow) {
        if (m_cursorIndex == 0)
            dealFromStock();
        else if (!m_table.waste().empty())
            tryPair(Source::Waste, int(m_table.waste().size()) - 1, m_table.waste().back());
    } else {
        const int slot = slotIndex(m_cursorRow, m_cursorIndex);
        tryPair(Source::Pyramid, slot, m_table.pyramid()[std::size_t(slot)].card);
    }
    clampCursor();
    update();
}

void PyramidView::keyPressEvent(QKeyEvent* event)
{
    if (event->key() != Qt::Key_H)
        m_hint.endRings();
    switch (event->key()) {
    case Qt::Key_Left:
        stepCursor(-1, 0);
        break;
    case Qt::Key_Right:
        stepCursor(1, 0);
        break;
    case Qt::Key_Up:
        stepCursor(0, -1);
        break;
    case Qt::Key_Down:
        stepCursor(0, 1);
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
        clearSelection();
        refresh();
        break;
    default:
        GameView::keyPressEvent(event);
        return;
    }
    update();
}

void PyramidView::resizeEvent(QResizeEvent* event)
{
    // Only once on screen: the size a hidden page is given before it is shown
    // is not a layout anybody watched the cards leave.
    if (isVisible() && !m_flights.empty()) {
        clearFlights();
        update();
    }
    m_hint.clear(); // the rings were placed for the old layout
    m_celebration.dropPiles();
    GameView::resizeEvent(event);
}

// ---------------------------------------------------------------------------
// Hint (GHUB-0438)
// ---------------------------------------------------------------------------

void PyramidView::showHint()
{
    if (m_won)
        return;
    clearFlights();
    clearSelection();
    const PyramidTable::Hint h = m_table.hint();
    ++m_hintsUsed;
    refresh();

    // A pair is the card, then its partner; a turn of the stock is the stock,
    // then the waste it turns onto.
    QRectF card;
    QRectF target;
    switch (h.why) {
    case HintWhy::KingAlone: card = rectOf(h.first, h.firstIndex); break;
    case HintWhy::PairsTo13:
        card = rectOf(h.first, h.firstIndex);
        target = rectOf(h.second, h.secondIndex);
        break;
    case HintWhy::DrawStock:
        card = stockRect();
        target = wasteRect();
        break;
    case HintWhy::RecycleWaste:
        card = wasteRect();
        target = stockRect();
        break;
    default: break;
    }
    m_hint.show(card, target, hintSentence(h.why, h.card, HintPlace::Nowhere, h.other));
}
