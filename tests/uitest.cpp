// Drives the real hub and every game widget offscreen: each one must build,
// lay out, paint and respond without crashing. Run with
// QT_QPA_PLATFORM=offscreen (the CMake test sets it) so it needs no display.

#include "donate.h"
#include "donatedialog.h"
#include "effects.h"
#include "glyphcache.h"
#include "legiblefont.h"
#include "preferencesdialog.h"
#include "funding.h"
#include "gameclock.h"
#include "gameview.h"
#include "legibility.h"
#include "scores.h"
#include "sound.h"
#include "theme.h"
#include "canasta/canastaview.h"
#include "dealseed.h"
#include "cards/cardart.h"
#include "cards/cardcodec.h"
#include "cards/cardflight.h"
#include "cards/solitairerecord.h"
#include "cards/wincelebration.h"
#include "chess/chessart.h"
#include "chess/chessboard.h"
#include "chess/chessview.h"
#include "boardside.h"
#include <QPaintEvent>
#include <limits>
#include "draughts/draughtsview.h"
#include "freecell/freecellview.h"
#include "hearts/heartsview.h"
#include "holdline/holdlineview.h"
#include "canopy/canopyview.h"
#include "runner/biomes.h"
#include "runner/laneart.h"
#include "runner/laneview.h"
#include "runner/runnerart.h"
#include "runner/runnerview.h"
#include "twisty/twistyview.h"
#include "hubwindow.h"
#include "klondike/klondikeview.h"
#include "minesweeper/minesweeperview.h"
#include "noughts/noughtsview.h"
#include "mahjong/mahjongart.h"
#include "mahjong/mahjongplayer.h"
#include "mahjong/mahjongriichi.h"
#include "mahjong/mahjongtableview.h"
#include "mahjong/mahjongview.h"
#include "pinball/pinballview.h"
#include "pyramid/pyramidview.h"
#include "reversi/reversiview.h"
#include "seabattle/seabattleview.h"
#include "snake/snakeview.h"
#include "spider/spiderview.h"
#include "sudoku/sudokuview.h"
#include "twenty48/twenty48view.h"

#include <QApplication>
#include <QScrollArea>
#include <QTimer>
#include <QWheelEvent>
#include <QAction>
#include <QActionGroup>
#include <QCheckBox>
#include <QComboBox>
#include <QSlider>
#include <QTextBrowser>
#include <QTextDocumentFragment>
#include <QDataStream>
#include <QDeadlineTimer>
#include <QFile>
#include <QDir>
#include <QDirIterator>
#include <QFileInfo>
#include <QMouseEvent>
#include <QSettings>
#include <QLabel>
#include <QLocale>
#include <QMenu>
#include <QMenuBar>
#include <QMessageBox>
#include <QProgressDialog>
#include <QFontDatabase>
#include <QFontInfo>
#include <QFontMetricsF>
#include <QImage>
#include <QKeyEvent>
#include <QMouseEvent>
#include <QElapsedTimer>
#include <QPainter>
#include <QPainterPath>
#include <QPicture>
#include <QPixmap>
#include <QPushButton>
#include <QStatusBar>
#include <QTest>
#include <QThread>
#include <QThreadPool>
#include <QToolBar>
#include <QDesktopServices>
#include <QTranslator>

#include <algorithm>
#include <bit>
#include <array>
#include <memory>
#include <vector>
#include <functional>
#include <cstdlib>
#include <random>
#include <cstdio>
#include <cstring>
#include <optional>
#include <set>
#include <span>
#include <string>
#include <tuple>
#include <utility>

#ifdef GAMESHUB_UPDATER
#include "update/updatedialog.h"
#include "update/updater.h"

#include <QAction>
#include <QDir>
#include <QTcpServer>
#include <QTcpSocket>
#endif

// Needed with the updater off too (the score-book and settings-folder checks).
#include <QRegularExpression>
#include <QTemporaryDir>

namespace {

int g_failures = 0;

// The hub's game tiles, and nothing else that is a push button -- since
// GHUB-0167 the filter row above the grid is made of push buttons too.
QList<QPushButton*> hubTiles(const QObject* hub)
{
    QList<QPushButton*> tiles;
    if (hub == nullptr)
        return tiles;
    for (QPushButton* b : hub->findChildren<QPushButton*>())
        if (b->objectName().startsWith(QStringLiteral("tile/")))
            tiles << b;
    return tiles;
}

// Hoisted out of the deactivate() block when GHUB-0065 gave a second caller a
// reason to ask the same question: how many of this widget's timers are still
// running.
int activeTimers(QWidget* w)
{
    int running = 0;
    for (QTimer* timer : w->findChildren<QTimer*>())
        if (timer->isActive())
            ++running;
    return running;
}

// The three boards, with their own boardRect() reachable. A test that clicks a
// square has to know where the squares are, and the only safe source for that
// is the view itself: the copies of this arithmetic that used to sit inline
// went stale the moment GHUB-0063 reserved room outside the frame for the turn
// bands, and eleven checks failed on geometry none of them is about. Same
// shape as the HeartsView probe that exposes handCardRect().
class ChessProbe : public ChessView
{
public:
    using ChessView::boardPlace;
    using ChessView::boardRect;
    using ChessView::cursorCell;
    using ChessView::frameRect;
    using ChessView::slideRegion;
    using ChessView::turnLightRegion;
};
class ReversiProbe : public ReversiView
{
public:
    using ReversiView::boardRect;
    using ReversiView::cursorCell;
};
class NoughtsProbe : public NoughtsView
{
public:
    using NoughtsView::boardRect;
    using NoughtsView::cursorCell;
};
class MahjongProbe : public MahjongView
{
public:
    using MahjongView::board;
    using MahjongView::cursorSlot;
    using MahjongView::faceRect;
    using MahjongView::pickedSlot;
};
class MahjongTableProbe : public MahjongTableView
{
public:
    using MahjongTableView::apply;
    using MahjongTableView::buttonLabels;
    using MahjongTableView::buttonRect;
    using MahjongTableView::handTileRect;
    using MahjongTableView::plateRect;
    using MahjongTableView::endOfHandLines;
    using MahjongTableView::game;
    using MahjongTableView::ruleSetInForce;
    using MahjongTableView::pendingNote;
    using MahjongTableView::centreSentence;
    using MahjongTableView::tableSentence;
    using MahjongTableView::doraSentence;
    using MahjongTableView::furitenSentence;
    using MahjongTableView::pickedTile;
    using MahjongTableView::scoreSheetHtml;
    using MahjongTableView::poolHidden;
    using MahjongTableView::poolTileSize;
};
class DraughtsProbe : public DraughtsView
{
public:
    using DraughtsView::boardPlace;
    using DraughtsView::boardRect;
    using DraughtsView::cursorCell;
};
class MinesweeperProbe : public MinesweeperView
{
public:
    using MinesweeperView::cursorCell;
    using MinesweeperView::field;
    using MinesweeperView::fieldRect;

    QRect square(int row, int col) const
    {
        const QRect board = fieldRect();
        const int side = board.width() / field().width();
        return { board.x() + col * side, board.y() + row * side, side, side };
    }
};

void check(bool ok, const char* what)
{
    std::printf("%s  %s\n", ok ? "PASS" : "FAIL", what);
    if (!ok)
        ++g_failures;
}

void pump(int ms)
{
    QDeadlineTimer deadline(ms);
    while (!deadline.hasExpired())
        QCoreApplication::processEvents(QEventLoop::AllEvents, 10);
}

// Everything already queued, and nothing more: for a loop that opens a game only
// to read what it did on opening. A fixed pump(30) there is a sleep of 30 ms per
// game that waits for nothing (GHUB-0342, tests-33); a game that needs real time
// to settle says so with hasPendingAnimation() and is waited on with settle().
void drain()
{
    for (int i = 0; i < 3; ++i) {
        QCoreApplication::sendPostedEvents();
        QCoreApplication::processEvents(QEventLoop::AllEvents, 10);
    }
}

// Painting into a pixmap is the cheapest way to prove a view's paintEvent runs
// end to end without a display attached.
bool paints(QWidget* w)
{
    w->resize(900, 700);
    QPixmap canvas(w->size());
    canvas.fill(Qt::black);
    w->render(&canvas);
    return !canvas.isNull();
}

// Mean milliseconds per frame over `frames` renders. render() is the same
// trick paints() uses to force paintEvent through with no display attached;
// the clock around it is the whole of GHUB-0049. One untimed render first, so
// the figure is not paying for whatever the first paint sets up.
//
// This REPORTS. Nothing built on it may assert a threshold: a frame time is a
// property of the machine, the compositor and the graphics stack, and
// CLAUDE.md's rule from the three red Windows runs is that a test asserts what
// the code does and only reports what the platform supplies.
double msPerFrame(QWidget* w, int frames)
{
    QPixmap canvas(w->size());
    canvas.fill(Qt::black);
    w->render(&canvas);

    QElapsedTimer clock;
    clock.start();
    for (int i = 0; i < frames; ++i)
        w->render(&canvas);
    return double(clock.nsecsElapsed()) / 1.0e6 / frames;
}

// Counts paint events delivered to one widget. render() bypasses the event
// queue entirely, so what this counts is repaints the game asked for ITSELF —
// which is exactly what "a deactivated view does no work" has to mean.
class PaintCounter : public QObject
{
public:
    int count = 0;

protected:
    bool eventFilter(QObject*, QEvent* event) override
    {
        if (event->type() == QEvent::Paint)
            ++count;
        return false;
    }
};

// Let a view finish whatever it started, up to a deadline. Returns whether it
// actually settled, so a caller can say so rather than reporting a figure taken
// mid-animation as if it were a resting one.
bool settle(GameView* view, int budgetMs)
{
    QDeadlineTimer deadline(budgetMs);
    while (!deadline.hasExpired() && view->hasPendingAnimation())
        QCoreApplication::processEvents(QEventLoop::AllEvents, 10);
    return !view->hasPendingAnimation();
}

// How wide this font sets a lower-case letter, as a share of its em. A desktop
// typeface sets about half; windows-2022 under the offscreen platform has no
// font database, and its stand-in fills the whole em box. A layout that wraps
// or shrinks text to fit then has twice the text to fit, so a size check that
// holds in every real typeface is asserted only below kStubLetterWidth and
// reported above it.
constexpr double kStubLetterWidth = 0.75;
double letterWidthPerEm(QFont font)
{
    font.setPixelSize(100);
    const QString letters = QStringLiteral("abcdefghijklmnopqrstuvwxyz");
    return QFontMetricsF(font).horizontalAdvance(letters) / (100.0 * letters.size());
}

// A Pyramid save written before the cursor existed (version 1). The bottom row
// is six, seven, king, three, four, ten, ace and the stock's top card is a
// queen: a pair, a king alone, a pair that does not add up, and the queen from
// the waste against the ace. The keyboard checks and the flight checks both
// play it.
QByteArray handBuiltPyramid()
{
    std::vector<Card> deck = makeDeck(1, 4);
    const auto take = [&deck](int rank, Suit suit) {
        const auto it = std::find_if(deck.begin(), deck.end(), [rank, suit](const Card& c) {
            return c.rank == rank && c.suit == suit;
        });
        Card c = *it;
        deck.erase(it);
        return c;
    };
    const std::vector<Card> bottom = {
        take(6, Suit::Hearts), take(7, Suit::Spades), take(kKing, Suit::Clubs),
        take(3, Suit::Diamonds), take(4, Suit::Clubs), take(10, Suit::Spades),
        take(1, Suit::Hearts),
    };
    const Card queen = take(kQueen, Suit::Diamonds);

    QByteArray blob;
    QDataStream out(&blob, QIODevice::WriteOnly);
    out.setVersion(QDataStream::Qt_6_0);
    out << quint32(1) << qint32(0) << qint32(0) << qint32(PyramidTable::kPyramidCards);
    for (int i = 0; i < PyramidTable::kPyramidCards - 7; ++i) {
        Card c = deck.back();
        deck.pop_back();
        c.faceUp = true;
        cardcodec::writeCard(out, c);
        out << qint8(0);
    }
    for (Card c : bottom) {
        c.faceUp = true;
        cardcodec::writeCard(out, c);
        out << qint8(0);
    }
    deck.push_back(queen); // the stock's top
    cardcodec::writePile(out, deck);
    cardcodec::writePile(out, {});
    return blob;
}

// Pump until `done()` holds, up to a deadline, and say whether it did. What
// settle() is for flights, this is for everything else -- above all a
// computer's reply, which settle() does not cover: a thinking pause is not an
// animation. A fixed pump guesses how long the reply takes, and a loaded
// machine can overrun the guess (GHUB-0204, GHUB-0206).
template <typename Condition>
bool pumpUntil(Condition done, int budgetMs)
{
    QDeadlineTimer deadline(budgetMs);
    while (!done()) {
        if (deadline.hasExpired())
            return false;
        QCoreApplication::processEvents(QEventLoop::AllEvents, 10);
    }
    return true;
}

QLabel* statusLabel(QMainWindow* window)
{
    for (QLabel* l : window->statusBar()->findChildren<QLabel*>())
        return l;
    return nullptr;
}

// Wayland blocks OS-level input injection, but a synthetic Qt event is
// delivered straight to the widget, so clicks can still be tested offscreen.
void clickAt(QWidget* w, QPointF pos, Qt::MouseButton button)
{
    QMouseEvent press(QEvent::MouseButtonPress, pos, w->mapToGlobal(pos), button, button,
                      Qt::NoModifier);
    QCoreApplication::sendEvent(w, &press);
    QMouseEvent release(QEvent::MouseButtonRelease, pos, w->mapToGlobal(pos), button,
                        Qt::NoButton, Qt::NoModifier);
    QCoreApplication::sendEvent(w, &release);
}

void finishDoubleClickAt(QWidget* w, QPointF pos)
{
    QMouseEvent twice(QEvent::MouseButtonDblClick, pos, w->mapToGlobal(pos), Qt::LeftButton,
                      Qt::LeftButton, Qt::NoModifier);
    QCoreApplication::sendEvent(w, &twice);
    QMouseEvent release(QEvent::MouseButtonRelease, pos, w->mapToGlobal(pos), Qt::LeftButton,
                        Qt::NoButton, Qt::NoModifier);
    QCoreApplication::sendEvent(w, &release);
}

// What Qt delivers for a double-click: a whole click, then the double-click
// event in place of the second press, then its release.
void doubleClickAt(QWidget* w, QPointF pos)
{
    clickAt(w, pos, Qt::LeftButton);
    finishDoubleClickAt(w, pos);
}

// 2048 is played on the keyboard rather than with the mouse. A synthetic key
// event reaches the widget the same way a synthetic click does.
void pressKey(QWidget* w, Qt::Key key)
{
    QKeyEvent press(QEvent::KeyPress, key, Qt::NoModifier);
    QCoreApplication::sendEvent(w, &press);
    QKeyEvent release(QEvent::KeyRelease, key, Qt::NoModifier);
    QCoreApplication::sendEvent(w, &release);
}

void escapeCancelsBeforeLeavingTheGame()
{
    HubWindow hub;
    hub.setRemembering(false);
    hub.show();

    hub.openGameNamed(QStringLiteral("Chess"));
    drain();
    auto* chess = hub.findChild<ChessView*>();
    check(chess != nullptr && chess->hasFocus(), "hub Escape: Chess opens with keyboard focus");
    if (chess != nullptr && chess->hasFocus()) {
        const QByteArray before = chess->saveState();
        pressKey(chess, Qt::Key_Space); // lift the e2 pawn
        QTest::keyClick(chess, Qt::Key_Escape);
        check(chess->isVisible(), "hub Escape: stays in Chess with a pawn lifted");
        if (chess->isVisible()) {
            pressKey(chess, Qt::Key_Up);
            pressKey(chess, Qt::Key_Up);
            pressKey(chess, Qt::Key_Space); // e4 can only be played if the pawn is still lifted
            check(chess->saveState() == before, "hub Escape: puts the Chess pawn back down");
            QTest::keyClick(chess, Qt::Key_Escape);
            check(!chess->isVisible(), "hub Escape: returns from Chess to All Games without a lifted pawn");
        }
    }

    hub.openGameNamed(QStringLiteral("Hearts"));
    drain();
    auto* hearts = hub.findChild<HeartsView*>();
    check(hearts != nullptr && hearts->hasFocus(), "hub Escape: Hearts opens with keyboard focus");
    if (hearts != nullptr && hearts->hasFocus()) {
        const QByteArray before = hearts->saveState();
        pressKey(hearts, Qt::Key_Space);
        check(!before.isEmpty() && hearts->saveState() != before, "hub Escape: Hearts has a card picked for the pass");
        QTest::keyClick(hearts, Qt::Key_Escape);
        check(hearts->isVisible(), "hub Escape: stays in Hearts with a pass card picked");
        check(hearts->saveState() == before, "hub Escape: clears the Hearts pass picks");
        if (hearts->isVisible()) {
            QTest::keyClick(hearts, Qt::Key_Escape);
            check(!hearts->isVisible(), "hub Escape: returns from Hearts to All Games without pass picks");
        }
    }
}

// A press, a move past the drag threshold, and a release. clickAt cannot stand
// in for this: without the move between them the card games never lift a run
// off its pile, so nothing happens at all.
void dragBetween(QWidget* w, QPointF from, QPointF to)
{
    QMouseEvent press(QEvent::MouseButtonPress, from, w->mapToGlobal(from), Qt::LeftButton,
                      Qt::LeftButton, Qt::NoModifier);
    QCoreApplication::sendEvent(w, &press);
    for (const QPointF& step : { (from + to) / 2.0, to }) {
        QMouseEvent move(QEvent::MouseMove, step, w->mapToGlobal(step), Qt::NoButton,
                         Qt::LeftButton, Qt::NoModifier);
        QCoreApplication::sendEvent(w, &move);
    }
    QMouseEvent release(QEvent::MouseButtonRelease, to, w->mapToGlobal(to), Qt::LeftButton,
                        Qt::NoButton, Qt::NoModifier);
    QCoreApplication::sendEvent(w, &release);
}

int countPixels(const QImage& image, QRgb colour)
{
    int n = 0;
    for (int y = 0; y < image.height(); ++y)
        for (int x = 0; x < image.width(); ++x)
            if (image.pixel(x, y) == colour)
                ++n;
    return n;
}

// The only thing that can observe the legibility hook firing. The default
// applyLegibility() only repaints, and no game changes appearance yet, so no
// rendered pixel differs between a notified view and an unnotified one.
//
// It lives here rather than on GameView because a counter on the base class
// would be production surface existing only to be asserted on. Free-standing
// rather than installed as a hub page — deliberately: connected purely by the
// GameView base constructor, it goes red under any implementation that instead
// has the hub walk its own pages, which is the bug INV-2 exists to catch.
class LegibilityProbe : public GameView
{
public:
    using GameView::GameView;

    void applyLegibility(bool enabled) override
    {
        ++calls;
        last = enabled;
    }

    int calls = 0;
    bool last = false;
};

QImage renderOf(QWidget* w)
{
    QPixmap canvas(w->size());
    canvas.fill(Qt::black);
    w->render(&canvas);
    return canvas.toImage();
}

template <typename View>
class SolitairePaintProbe : public View
{
public:
    int paints = 0;

protected:
    void paintEvent(QPaintEvent* event) override
    {
        ++paints;
        View::paintEvent(event);
    }
};

template <typename View>
void checkRefusedDoubleClick(SolitairePaintProbe<View>& view, QAction* undo, const char* label)
{
    clickAt(&view, QPointF(2, view.height() / 2.0), Qt::LeftButton);
    drain();
    const QImage atRest = renderOf(&view);
    const QPointF card = view.cursorRect().center();
    clickAt(&view, card, Qt::LeftButton);
    drain();
    check(view.holdingARun() && renderOf(&view) != atRest,
          "solitaire double-click setup: the first click draws the card held");
    const int paintsWhileHeld = view.paints;
    finishDoubleClickAt(&view, card);
    drain();
    // renderOf forces paint, so first check that the event queued one itself.
    check(view.paints > paintsWhileHeld && !view.holdingARun() && view.flightsInTheAir() == 0
              && undo != nullptr && !undo->isEnabled() && renderOf(&view) == atRest,
          label);
}

// ---- frameCost (GHUB-0049) ----
//
// Until this block existed nothing in the project had ever asked how long
// anything takes, so no painting change could be shown to have helped. It
// prints figures for a human to compare across a change and asserts one
// thing only — see msPerFrame's comment for why a threshold here would be
// a red CI leg waiting for a slow runner.
//
// The three subjects are the ones that say the most: Canasta mid-deal with
// cards in the air, the same table at rest, and the fourteen-tile grid.
//
// Run it alone with `gameshub_uitest --bench`, which is what makes a
// before-and-after pair cheap enough to actually take.
void frameCost()
{
    std::printf("\n      frame cost (ms/frame, this machine — a reading, not a bar)\n");

    const int frames = 60;

    CanastaView canasta;
    canasta.resize(1000, 740);
    canasta.show();
    pump(30);

    // A fresh CanastaView deals, so the flights are already in the air and
    // this is the worst frame the game ever draws: every card moving, the
    // whole table repainted for each one.
    const bool dealing = canasta.hasPendingAnimation();
    const double dealMs = msPerFrame(&canasta, frames);
    std::printf("        canasta, mid-deal%s   %6.2f\n",
                dealing ? "        " : " (SETTLED)", dealMs);

    canasta.activate();
    const bool settled = settle(&canasta, 5000);
    canasta.deactivate();
    const double restMs = msPerFrame(&canasta, frames);
    std::printf("        canasta, at rest%s    %6.2f\n",
                settled ? "         " : " (STILL BUSY)", restMs);

    KlondikeView klondike;
    klondike.resize(1000, 740);
    klondike.show();
    pump(30);
    std::printf("        klondike, full tableau        %6.2f\n",
                msPerFrame(&klondike, frames));

    // The most expensive board in the collection: FreeCell is the only game
    // that puts the whole pack on the table FACE UP, so no card back cache
    // reaches it and it is the honest worst case for drawing faces.
    FreeCellView freecell;
    freecell.resize(1000, 740);
    freecell.show();
    pump(30);
    std::printf("        freecell, all 52 face up      %6.2f\n",
                msPerFrame(&freecell, frames));

    // The two runners mid-run, side by side: the view from behind fakes its
    // depth with QPainter, and this is what says whether that costs more
    // than the side-on view it is played beside (GHUB-0241).
    RunnerView sideOn;
    sideOn.resize(1000, 740);
    sideOn.show();
    sideOn.advanceForShot(40);
    pump(30);
    std::printf("        ruin runner, side-on          %6.2f\n",
                msPerFrame(&sideOn, frames));

    LaneView lanes;
    lanes.resize(1000, 740);
    lanes.show();
    lanes.advanceForShot(40);
    pump(30);
    std::printf("        ruin runner, three lanes      %6.2f\n",
                msPerFrame(&lanes, frames));

    // The window the owner plays in, which is well under the 1080p cap.
    sideOn.resize(1388, 1236);
    lanes.resize(1388, 1236);
    pump(30);
    std::printf("        ruin runner, side-on, owner   %6.2f\n",
                msPerFrame(&sideOn, frames));
    std::printf("        ruin runner, lanes, owner     %6.2f\n",
                msPerFrame(&lanes, frames));

    // The same two filling a 4K screen, which is how the owner plays: a
    // frame costs by the pixel, and past 16 ms the picture drops below 60 a
    // second (GHUB-0258).
    sideOn.resize(3840, 2100);
    lanes.resize(3840, 2100);
    pump(30);
    std::printf("        ruin runner, side-on, 4K      %6.2f\n",
                msPerFrame(&sideOn, frames));
    std::printf("        ruin runner, three lanes, 4K  %6.2f\n",
                msPerFrame(&lanes, frames));

    // The most stickers any shape has, each with its gloss and mark: the
    // dearest frame Twisty Cube draws (GHUB-0253).
    TwistyView twisty;
    twisty.setShape(twisty::Shape::Dodecahedron);
    twisty.resize(1000, 740);
    twisty.show();
    twisty.settle();
    pump(30);
    std::printf("        twisty cube, twelve sides     %6.2f\n",
                msPerFrame(&twisty, frames));

    HubWindow hub;
    hub.resize(1000, 740);
    hub.show();
    pump(30);
    std::printf("        hub, fourteen tiles           %6.2f\n",
                msPerFrame(&hub, frames));

}


// The parts of two views the bench and the repaint checks reach past
// protection for: what one tick of each repaints.
struct BenchMahjong : MahjongView {
    using MahjongView::animatedRegion;
    using MahjongView::board;
    using MahjongView::faceRect;
};
struct BenchTwisty : TwistyView {
    using TwistyView::clockRegion;
};

QByteArray mahjongSaveWhere(const std::function<bool(const mahjong::Hand&)>& stop,
                            mahjong::RuleSetId rules);

// Leave both riders free so the wave changes at the escape deadline.
void rideWithoutFiring(CanopyView& view, int frames)
{
    auto& field = view.fieldForTest();
    for (int i = 0; i < frames; ++i) {
        auto input = field.pilot();
        input.fire = false;
        field.advance(1.0 / 60, input);
    }
}

void canopyLightChangesGradually()
{
    pinDealSeed(3);
    CanopyView view;
    unpinDealSeed();
    view.resize(640, 400);
    QPixmap canvas(view.size());
    view.render(&canvas);
    const QImage ready = canvas.toImage();
    pressKey(&view, Qt::Key_Up);
    pressKey(&view, Qt::Key_Down);
    view.render(&canvas);
    check(ready == canvas.toImage(), "canopy: Up and Down leave the start screen alone");

    view.advanceForShot(0);
    rideWithoutFiring(view, 60 * CanopyField::kEscape - 1);
    QImage previous;
    double largest = 0;
    for (int frame = 0; frame <= 8 * 60 + 1; ++frame) {
        if (frame)
            rideWithoutFiring(view, 1);
        view.render(&canvas);
        const QImage image = canvas.toImage().convertToFormat(QImage::Format_RGB32);
        if (!previous.isNull()) {
            double sum = 0;
            for (int y = 0; y < image.height(); ++y) {
                const auto* a = reinterpret_cast<const QRgb*>(previous.constScanLine(y));
                const auto* b = reinterpret_cast<const QRgb*>(image.constScanLine(y));
                for (int x = 0; x < image.width(); ++x)
                    sum += std::abs(qRed(a[x]) - qRed(b[x])) + std::abs(qGreen(a[x]) - qGreen(b[x]))
                        + std::abs(qBlue(a[x]) - qBlue(b[x]));
            }
            largest = std::max(largest, sum / (3 * image.width() * image.height()));
        }
        previous = image;
    }
    std::printf("      canopy: largest mean frame colour change %.2f / 255\n", largest);
    // Moving trunks alone can take the mean near 19. The old sky cut took it past 44.
    check(view.fieldForTest().wave() == 2 && largest < 25,
          "canopy: rendered frames fade smoothly from day to night");
}

// ---- frameCost4K (GHUB-0345) ----
//
// The owner plays at 3840x2160, where a frame costs by the pixel. Every game
// with a ticking animation repaints its whole window per tick, so the figure
// that matters is one full frame at that size, and how much of it is the
// table's own surface (the felt, the wood frame, the turn light) rather than
// what moved. Readings, never bars, as frameCost's are.
void frameCost4K()
{
    std::printf("\n      4K frame cost (ms/frame at 3840x2160, this machine — a reading)\n");

    const int frames = 30;
    const QSize k4(3840, 2160);

    // The surfaces alone, painted as the views paint them.
    {
        QPixmap canvas(k4);
        canvas.fill(Qt::black);
        const QRectF all(QPointF(0, 0), QSizeF(k4));
        const auto time = [&](const std::function<void(QPainter&)>& paint) {
            QElapsedTimer clock;
            clock.start();
            for (int i = 0; i < frames; ++i) {
                QPainter p(&canvas);
                p.setRenderHint(QPainter::Antialiasing, true);
                paint(p);
            }
            return double(clock.nsecsElapsed()) / 1.0e6 / frames;
        };
        // Alternated in rounds, so a machine busy with something else
        // slows both halves alike.
        const auto bothWays = [&](const std::function<double()>& measure) {
            double fresh = 0.0;
            double cached = 0.0;
            for (int round = 0; round < 3; ++round) {
                Theme::setFeltCache(false);
                fresh += measure();
                Theme::setFeltCache(true);
                cached += measure();
            }
            return std::pair { fresh / 3.0, cached / 3.0 };
        };
        auto [fresh, cached] = bothWays([&] { return time([&](QPainter& p) {
            Theme::paintFelt(p, all, Theme::kFeltGreenTop, Theme::kFeltGreenBottom);
        }); });
        std::printf("        felt alone, whole window      %6.2f  cached %6.2f\n", fresh, cached);
        std::tie(fresh, cached) = bothWays([&] { return time([&](QPainter& p) {
            Theme::paintFelt(p, all.adjusted(60.5, 60.5, -60, -60), Theme::kFeltClaretTop,
                             Theme::kFeltClaretBottom, 8.0);
        }); });
        std::printf("        felt alone, rounded           %6.2f  cached %6.2f\n", fresh, cached);
        std::printf("        wood frame alone              %6.2f\n", time([&](QPainter& p) {
            Theme::paintWoodFrame(p, all.adjusted(60, 60, -60, -60), 54.0, 12.0);
        }));
        std::printf("        turn light alone (one seat)   %6.2f\n", time([&](QPainter& p) {
            Theme::paintTurnLight(p, QRectF(400, 1500, 3040, 600), 1.0, false);
        }));
        // Twisty Cube's backdrop: one radial gradient over the whole window.
        // Against the cached felt's copy above it says what caching it would
        // save, which is nothing (GHUB-0345, puzzles-arcade-19).
        std::printf("        one radial gradient, window   %6.2f\n", time([&](QPainter& p) {
            QRadialGradient back(all.center(), std::max(all.width(), all.height()) * 0.72);
            back.setColorAt(0.0, QColor(0x4a, 0x56, 0x74));
            back.setColorAt(1.0, QColor(0x0c, 0x0e, 0x16));
            p.fillRect(all, back);
        }));
    }

    const auto row = [&](const char* name, QWidget& w) {
        w.resize(k4);
        w.show();
        pump(30);
        std::printf("        %-30s%6.2f\n", name, msPerFrame(&w, frames));
    };
    // A table on felt, timed with the felt painted afresh each frame and
    // copied from paintFelt's cache, alternately.
    const auto feltRow = [&](const char* name, QWidget& w) {
        w.resize(k4);
        w.show();
        pump(30);
        double fresh = 0.0;
        double cached = 0.0;
        for (int round = 0; round < 3; ++round) {
            Theme::setFeltCache(false);
            fresh += msPerFrame(&w, frames / 3);
            Theme::setFeltCache(true);
            cached += msPerFrame(&w, frames / 3);
        }
        std::printf("        %-30s%6.2f  felt cached %6.2f\n", name, fresh / 3.0, cached / 3.0);
    };
    std::printf("        (a felt table: felt painted afresh, then copied)\n");

    // Fifty-two faces at a 4K Klondike's card size, as a late game shows most
    // of them: what a frame pays when the face cache cannot hold the pack and
    // empties part-way through (GHUB-0352). Two passes fill it; the reading is
    // the third.
    {
        KlondikeView sizer;
        sizer.resize(k4);
        const double w = sizer.smallestCardWidth();
        QPixmap canvas(k4);
        const QRectF card(10.0, 10.0, w, w * CardArt::kAspect);
        const auto pass = [&] {
            QPainter p(&canvas);
            for (int suit = 0; suit < 4; ++suit)
                for (int rank = 1; rank <= 13; ++rank)
                    CardArt::paintFace(p, card, Card { Suit(suit), rank, true });
        };
        pass();
        pass();
        QElapsedTimer clock;
        clock.start();
        for (int i = 0; i < frames; ++i)
            pass();
        std::printf("        %-30s%6.2f\n", "a pack of faces, klondike size", double(clock.nsecsElapsed()) / 1.0e6 / frames);
    }
    { CanastaView v; feltRow("canasta, mid-deal", v); }
    { KlondikeView v; feltRow("klondike", v); }
    { SpiderView v; feltRow("spider", v); }
    { FreeCellView v; feltRow("freecell", v); }
    { PyramidView v; feltRow("pyramid", v); }
    { HeartsView v; feltRow("hearts", v); }
    { SnakeView v; row("snake", v); }
    { Twenty48View v; row("2048", v); }
    { SeaBattleView v; v.advanceForShot(60); row("sea battle, mid-game", v); }
    {
        ChessProbe v;
        row("chess", v);
        // What one tick of a move sliding home, and of the turn light,
        // repaints, against the whole window above (GHUB-0345, boards-21).
        const QRect r = v.boardRect();
        const double cell = r.width() / 8.0;
        const auto at = [&](int rank, int file) {
            return QPointF(r.x() + (file + 0.5) * cell, r.y() + (rank + 0.5) * cell);
        };
        clickAt(&v, at(6, 4), Qt::LeftButton);   // e2
        clickAt(&v, at(4, 4), Qt::LeftButton);   // e4
        QElapsedTimer wait;
        wait.start();
        while (v.flightsInTheAir() == 0 && wait.elapsed() < 10000)
            pump(5);
        const auto regionRow = [&](const char* name, const QRegion& region) {
            QPixmap canvas(v.size());
            canvas.fill(Qt::black);
            QElapsedTimer clock;
            clock.start();
            for (int i = 0; i < frames; ++i)
                v.render(&canvas, region.boundingRect().topLeft(), region);
            std::printf("        %-30s%6.2f\n", name, double(clock.nsecsElapsed()) / 1.0e6 / frames);
        };
        if (v.flightsInTheAir() > 0)
            regionRow("chess, a move sliding", v.slideRegion());
        else
            std::printf("        chess, a move sliding          (nothing slid)\n");
        regionRow("chess, turn light tick", v.turnLightRegion());
        // One square settling or glinting (GHUB-0449).
        regionRow("chess, a piece settling", QRegion(at(4, 4).x() - cell / 2, at(4, 4).y() - cell / 2, cell, cell));
    }
    // The two largest glints, a whole board each (GHUB-0449).
    { SudokuView v; row("sudoku", v); }
    { MinesweeperView v; row("minesweeper", v); }
    { ReversiView v; feltRow("reversi", v); }
    { DraughtsView v; row("draughts", v); }
    { NoughtsView v; feltRow("noughts and crosses", v); }
    {
        BenchMahjong v;
        feltRow("mahjong solitaire", v);
        for (QAction* a : v.gameActions())
            if (a->text() == QStringLiteral("Hint")) // untranslated: the test's own lookup
                a->trigger();
        const QRegion region = v.animatedRegion();
        QPixmap canvas(v.size());
        canvas.fill(Qt::black);
        QElapsedTimer clock;
        clock.start();
        for (int i = 0; i < frames; ++i)
            v.render(&canvas, QPoint(), region);
        std::printf("        %-30s%6.2f\n", "mahjong solitaire, hint tick",
                    double(clock.nsecsElapsed()) / 1.0e6 / frames);
    }
    { MahjongTableView v; feltRow("mahjong table", v); }
    {
        // Your own turn under Riichi with riichi on offer: the dearest
        // state for the buttons, since offering riichi asks, for each tile
        // held, which tiles would then complete the hand (GHUB-0351).
        const QByteArray riichiTurn = mahjongSaveWhere(
            [](const mahjong::Hand& h) {
                if (h.phase() != mahjong::Phase::Turn || h.toMove() != 0 || h.riichi(0))
                    return false;
                for (const mahjong::Move& m : h.legalMoves(0))
                    if (m.action == mahjong::Action::Riichi)
                        return true;
                return false;
            },
            mahjong::RuleSetId::JapaneseRiichi);
        MahjongTableView v;
        if (!riichiTurn.isEmpty() && v.restoreState(riichiTurn))
            feltRow("mahjong table, riichi offered", v);
        else
            std::printf("        mahjong table, riichi offered  (no such position found)\n");
    }
    { PinballView v; row("pinball", v); }
    {
        HoldLineView v;
        v.resize(k4);
        v.show();
        v.advanceForShot(40);
        row("hold the line, mid-wave", v);
    }
    {
        pinDealSeed(3);
        CanopyView v;
        unpinDealSeed();
        v.resize(1390, 1130);
        v.show();
        v.advanceForShot(0);
        rideWithoutFiring(v, 60 * (CanopyField::kEscape - 1));
        pump(30);
        std::printf("        canopy chase, owner 1390x1130 %6.2f\n", msPerFrame(&v, frames));
        row("canopy chase, 4K", v);
        rideWithoutFiring(v, 60 * 5);
        row("canopy chase, 4K mid-fade", v);
    }
    {
        BenchTwisty v;
        v.setShape(twisty::Shape::Dodecahedron);
        v.resize(k4);
        v.show();
        v.settle();
        row("twisty cube, twelve sides", v);
        const QRegion region = v.clockRegion();
        QPixmap canvas(v.size());
        canvas.fill(Qt::black);
        QElapsedTimer clock;
        clock.start();
        for (int i = 0; i < frames; ++i)
            v.render(&canvas, QPoint(), region);
        std::printf("        %-30s%6.2f\n", "twisty cube, clock tick",
                    double(clock.nsecsElapsed()) / 1.0e6 / frames);
    }
    // What the window's background fill costs under a view that paints every
    // pixel of itself, which both runners now skip, alternately.
    {
        RunnerView v;
        v.resize(k4);
        v.show();
        v.advanceForShot(40);
        v.setAttribute(Qt::WA_OpaquePaintEvent, false);
        row("ruin runner, side-on, filled", v);
        v.setAttribute(Qt::WA_OpaquePaintEvent, true);
        row("ruin runner, side-on, opaque", v);
        v.setAttribute(Qt::WA_OpaquePaintEvent, false);
        row("ruin runner, side-on, filled", v);
        v.setAttribute(Qt::WA_OpaquePaintEvent, true);
        row("ruin runner, side-on, opaque", v);
    }
    {
        LaneView v;
        v.resize(k4);
        v.show();
        v.advanceForShot(40);
        v.setAttribute(Qt::WA_OpaquePaintEvent, false);
        row("ruin runner, lanes, filled", v);
        v.setAttribute(Qt::WA_OpaquePaintEvent, true);
        row("ruin runner, lanes, opaque", v);
        v.setAttribute(Qt::WA_OpaquePaintEvent, false);
        row("ruin runner, lanes, filled", v);
        v.setAttribute(Qt::WA_OpaquePaintEvent, true);
        row("ruin runner, lanes, opaque", v);
    }
}

// The card caches hold a whole pack at the owner's 3840x2160 (GHUB-0352).
// The byte bound was a flat 64 MiB, and at a 4K Klondike's card size a pack
// of faces weighs more than that, so a late game with most of the pack face
// up emptied the face cache part-way through every frame and drew each card
// afresh. Drawing the pack twice at each game's own 4K card size, the second
// pass must empty nothing.
void cardCachesHoldAPackAt4K()
{
    QPixmap canvas(3840, 2160);
    const auto dropsForAPack = [&](double width) {
        const QRectF card(10.0, 10.0, width, width * CardArt::kAspect);
        long long before = 0;
        for (int pass = 0; pass < 2; ++pass) {
            before = CardArt::cacheDrops();
            QPainter p(&canvas);
            for (int suit = 0; suit < 4; ++suit)
                for (int rank = 1; rank <= 13; ++rank)
                    CardArt::paintFace(p, card, Card { Suit(suit), rank, true });
        }
        return CardArt::cacheDrops() - before;
    };
    long long worst = 0;
    for (const bool legible : { false, true }) {
        Legibility::instance().setEnabledForSession(legible);
        FreeCellView freecell;
        KlondikeView klondike;
        PyramidView pyramid;
        for (GameView* v : { static_cast<GameView*>(&freecell), static_cast<GameView*>(&klondike),
                             static_cast<GameView*>(&pyramid) }) {
            v->resize(3840, 2160);
            const double w = v->smallestCardWidth();
            const long long drops = dropsForAPack(w);
            std::printf("        a pack of faces %.0f px wide%s: %lld cache drops on the second pass\n", w,
                        legible ? " (large play)" : "", drops);
            worst = std::max(worst, drops);
        }
    }
    Legibility::instance().setEnabledForSession(false);
    check(worst == 0, "cards: a whole pack of faces at a 4K table's card size stays in the cache");
}

// The felt is painted once and copied after that (GHUB-0345). The copy has to
// be the felt: the same pixels as painting it afresh, square and rounded, and
// a change of colour or size has to reach the screen rather than the last
// felt's pixels. Each case paints twice, so the second comes from the cache.
void feltFromTheCacheIsTheFelt()
{
    struct Case { QRectF r; QColor top, bottom; double radius; };
    const Case cases[] = {
        { QRectF(0, 0, 640, 400), Theme::kFeltGreenTop, Theme::kFeltGreenBottom, 0.0 },
        { QRectF(0, 0, 640, 400), Theme::kFeltTealTop, Theme::kFeltTealBottom, 0.0 },
        { QRectF(37, 41, 500, 300), Theme::kFeltClaretTop, Theme::kFeltClaretBottom, 8.0 },
        { QRectF(0, 0, 600, 380), Theme::kFeltBlueTop, Theme::kFeltBlueBottom, 0.0 },
        // Canasta's table starts part-way into a pixel.
        { QRectF(20.4, 13.7, 610.25, 390.5), Theme::kFeltClaretTop, Theme::kFeltClaretBottom, 8.0 },
        { QRectF(20.4, 13.7, 610.25, 390.5), Theme::kFeltGreenTop, Theme::kFeltGreenBottom, 0.0 },
    };
    int worstSquare = 0;
    int worstRounded = 0;
    for (const Case& c : cases) {
        // Only a square felt on whole pixels has no edge pixel to blend.
        const bool whole = c.radius <= 0 && c.r == c.r.toRect();
        int& worst = whole ? worstSquare : worstRounded;
        const auto paint = [&](bool fresh) {
            QImage canvas(700, 460, QImage::Format_ARGB32_Premultiplied);
            canvas.fill(QColor(90, 70, 50));
            for (int pass = 0; pass < 2; ++pass) {
                QPainter p(&canvas);
                p.setRenderHint(QPainter::Antialiasing, true);
                if (fresh)
                    Theme::paintFeltFresh(p, c.r, c.top, c.bottom, c.radius);
                else
                    Theme::paintFelt(p, c.r, c.top, c.bottom, c.radius);
            }
            return canvas;
        };
        const QImage fresh = paint(true);
        const QImage cached = paint(false);
        for (int y = 0; y < fresh.height(); ++y) {
            const QRgb* a = reinterpret_cast<const QRgb*>(fresh.constScanLine(y));
            const QRgb* b = reinterpret_cast<const QRgb*>(cached.constScanLine(y));
            for (int x = 0; x < fresh.width(); ++x) {
                worst = std::max({ worst, std::abs(qRed(a[x]) - qRed(b[x])),
                                   std::abs(qGreen(a[x]) - qGreen(b[x])),
                                   std::abs(qBlue(a[x]) - qBlue(b[x])) });
            }
        }
    }
    std::printf("        felt cache: worst channel difference from a fresh felt %d on whole pixels, %d "
                "with edges\n", worstSquare, worstRounded);
    // An edge pixel the felt only partly covers -- a rounded corner, or a side
    // part-way into a pixel -- is blended in a different order, onto nothing
    // and then the table rather than onto the table, which moves a shade by a
    // step or two of 255 and nothing more.
    check(worstSquare == 0 && worstRounded <= 2, "the felt copied from the cache is the felt painted afresh");
}

// What one animation tick repaints has to hold everything that tick changes,
// or the old picture stays standing outside it (GHUB-0345). Two renders a tick
// or more apart must differ only inside the region, and must differ there --
// the second half is what says the region was given anything to cover.
void ticksRepaintOnlyWhatMoved()
{
    const auto changed = [](const QImage& a, const QImage& b, const QRegion& region, bool inside) {
        int n = 0;
        for (int y = 0; y < a.height(); ++y)
            for (int x = 0; x < a.width(); ++x)
                if (a.pixel(x, y) != b.pixel(x, y) && region.contains(QPoint(x, y)) == inside)
                    ++n;
        return n;
    };

    for (const bool legible : { false, true }) {
        Legibility::instance().setEnabledForSession(legible);
        const char* mode = legible ? " (large play)" : "";

        BenchMahjong mahjong;
        mahjong.resize(1000, 740);
        mahjong.show();
        pump(30);
        for (QAction* a : mahjong.gameActions())
            if (a->text() == QStringLiteral("Hint")) // untranslated: the test's own lookup
                a->trigger();
        QImage before = renderOf(&mahjong);
        pump(120);
        QImage after = renderOf(&mahjong);
        QRegion region = mahjong.animatedRegion();
        std::printf("        mahjong hint%s: %d changed inside, %d outside\n", mode,
                    changed(before, after, region, true), changed(before, after, region, false));
        check(changed(before, after, region, true) > 0 && changed(before, after, region, false) == 0,
              "mahjong: a hint's tick repaints all it changes and nothing else");

        // Take a free pair; its two tiles lift and fade where they lay.
        const auto pair = mahjong.board().hint();
        if (pair) {
            clickAt(&mahjong, mahjong.faceRect(pair->first).center(), Qt::LeftButton);
            clickAt(&mahjong, mahjong.faceRect(pair->second).center(), Qt::LeftButton);
        }
        before = renderOf(&mahjong);
        pump(60);
        after = renderOf(&mahjong);
        region = mahjong.animatedRegion();
        check(mahjong.hasPendingAnimation() && changed(before, after, region, true) > 0
                  && changed(before, after, region, false) == 0,
              "mahjong: a fading pair's tick repaints all it changes and nothing else");

        BenchTwisty twisty;
        twisty.resize(1000, 740);
        twisty.show();
        pump(30);
        QKeyEvent turn(QEvent::KeyPress, Qt::Key_Right, Qt::ShiftModifier);
        QCoreApplication::sendEvent(&twisty, &turn);
        twisty.settle();
        pump(30);
        before = renderOf(&twisty);
        pump(1100);
        after = renderOf(&twisty);
        region = twisty.clockRegion();
        std::printf("        twisty clock%s: %d changed inside, %d outside\n", mode,
                    changed(before, after, region, true), changed(before, after, region, false));
        // A positive control, as the card-art check has (tests-40): with no
        // font database -- Windows under offscreen, wintest and windows-2022
        // alike -- every digit is drawn as the same box, so "0:00" and "0:01"
        // are the same pixels and nothing inside can change. Measured on
        // wintest: no families, and the clock's text read 0:01 while not one
        // pixel of the window had moved. Nothing outside may change either way.
        const auto digitsDiffer = [&twisty] {
            QFont font = twisty.font();
            font.setBold(true);
            const auto draw = [&font](const QString& text) {
                QImage img(160, 50, QImage::Format_ARGB32_Premultiplied);
                img.fill(Qt::white);
                QPainter p(&img);
                p.setFont(font);
                p.setPen(Qt::black);
                p.drawText(QRectF(0, 0, 160, 50), Qt::AlignCenter, text);
                p.end();
                return img;
            };
            return draw(QStringLiteral("0:00")) != draw(QStringLiteral("0:01"));
        };
        if (digitsDiffer()) {
            check(changed(before, after, region, true) > 0 && changed(before, after, region, false) == 0,
                  "twisty cube: the clock's tick repaints all it changes and nothing else");
        } else {
            std::printf("      twisty clock%s: what the tick changes NOT EXERCISED here -- this "
                        "platform draws every digit alike (no font database?)\n", mode);
            check(changed(before, after, region, false) == 0,
                  "twisty cube: the clock's tick changes nothing outside what it repaints");
        }
    }
    Legibility::instance().setEnabledForSession(false);
}

// The runner views tell Qt they paint every pixel of themselves, so nothing
// is filled under them first (GHUB-0345). A pixel they leave unpainted would
// then show whatever was on screen before -- so both are rendered over two
// different colours at several sizes, and any pixel the colour shows through
// is one they did not paint.
void runnerViewsCoverEveryPixel()
{
    const auto uncovered = [](QWidget& w) {
        QImage over[2];
        const QColor under[2] = { Qt::magenta, Qt::green };
        for (int i = 0; i < 2; ++i) {
            QPixmap canvas(w.size());
            canvas.fill(under[i]);
            w.render(&canvas, QPoint(), QRegion(), QWidget::DrawChildren);
            over[i] = canvas.toImage();
        }
        int n = 0;
        for (int y = 0; y < over[0].height(); ++y)
            for (int x = 0; x < over[0].width(); ++x)
                if (over[0].pixel(x, y) != over[1].pixel(x, y))
                    ++n;
        return n;
    };
    {
        LaneView lanes;
        for (int width : { 800, 900, 1000 }) {
            lanes.resize(width, 600);
            QPixmap canvas(lanes.size());
            lanes.render(&canvas);
        }
        check(!lanes.dressingStartedForTest(), "lanes: a resize burst defers season work until it settles");
    }
    for (const QSize size : { QSize(1000, 740), QSize(1001, 743), QSize(1388, 1236), QSize(2561, 1439) }) {
        RunnerView sideOn;
        sideOn.resize(size);
        sideOn.show();
        sideOn.advanceForShot(40);
        LaneView lanes;
        lanes.resize(size);
        lanes.show();
        lanes.advanceForShot(40);
        pump(30);
        const int a = uncovered(sideOn);
        const int b = uncovered(lanes);
        if (a + b > 0)
            std::printf("        %dx%d: side-on leaves %d pixels unpainted, lanes %d\n", size.width(),
                        size.height(), a, b);
        check(sideOn.testAttribute(Qt::WA_OpaquePaintEvent) && a == 0,
              "ruin runner: side-on paints every pixel, and says so");
        check(lanes.testAttribute(Qt::WA_OpaquePaintEvent) && b == 0,
              "ruin runner: lanes paints every pixel, and says so");
        if (size.width() > 2000) {
            Legibility::instance().setEnabled(true);
            check(uncovered(lanes) == 0, "lanes: Large play repaints capped scene margins without resizing");
            Legibility::instance().setEnabled(false);
        }
    }
}

// What frameCost's own comment says belongs to --bench is the timing; this
// is the one assertion in that block, and it is a property of the code rather
// than of the machine, so it stays in the default run without the sixty-frame
// renders of a dozen subjects round it (GHUB-0342, tests-27).
//
// A view the hub has left asks for no repaints at all. The positive control
// is what makes it mean anything — without it, a counter that never fires
// under the offscreen platform would pass the deactivated half for free.
void deactivatedGameAsksForNoRepaints()
{
    CanastaView watched;
    watched.resize(1000, 740);
    watched.show();
    PaintCounter counter;
    watched.installEventFilter(&counter);

    watched.activate();
    pump(300);
    const int whileActive = counter.count;

    watched.deactivate();
    pump(50);            // let anything already queued drain
    counter.count = 0;
    pump(300);
    const int whileDeactivated = counter.count;

    std::printf("        repaints in 300ms: active %d, deactivated %d\n", whileActive,
                whileDeactivated);
    check(whileActive > 0, "the repaint counter sees an active game working");
    check(whileDeactivated == 0, "a deactivated game asks for no repaints at all");
}

// ---- fuzzSavedGames (GHUB-0052) ----
//
// Progress must reach the disk while the game is being played, not only on the
// way out. Everything that banks a game used to sit on a clean-exit path, so a
// crash, an out-of-memory kill or a pkill lost the one game you were actually
// in -- and two copies of the app settled by whichever exited last rather than
// by whichever moved last (GHUB-0067).
void aGameIsBankedWhileItIsBeingPlayed()
{
    const QString key = QStringLiteral("saved/Sudoku");
    QSettings().remove(key);

    HubWindow hub;
    hub.show();
    hub.openGameNamed(QStringLiteral("Sudoku"));
    pump(60);

    // Nothing closed, nothing left the page: exactly the state a kill would
    // interrupt. Sudoku is the subject because its board is worth keeping the
    // moment it is dealt, so the check does not depend on driving a move.
    check(QSettings().value(key).toByteArray().isEmpty(),
          "a game is not banked the instant it opens");
    // Until the first autosave lands (its interval is 1 s), not a guess at how
    // long that takes on a loaded machine (tests-23).
    pumpUntil([&key] { return !QSettings().value(key).toByteArray().isEmpty(); }, 10000);
    const QByteArray banked = QSettings().value(key).toByteArray();
    std::printf("      banked without an exit: %lld bytes\n", qint64(banked.size()));
    check(!banked.isEmpty(), "a game reaches the disk while it is still being played");

    QTimer* autosave = hub.findChild<QTimer*>(QStringLiteral("autosave"));
    check(autosave != nullptr && autosave->isActive(),
          "the autosave runs while a game is on screen");
    for (QAction* a : hub.findChildren<QAction*>())
        if (a->text().contains(QStringLiteral("All Games")))
            a->trigger();
    pump(40);
    check(autosave != nullptr && !autosave->isActive(),
          "and stops when the tile grid comes back, so it belongs to the open page");

    QSettings().remove(key);
}

// restoreState() is the app's entire untrusted input surface: SECURITY.md names
// it as the one thing parsed that the app did not write. Every bound in those
// parsers was put there by a person thinking about it, and until this block
// existed every one of them was invisible to the suite — nothing fed a
// malformed blob to any parser, so the next game, or an edit to an existing
// one, had nothing to fail against.
//
// The seed is the game's own saveState(); the mutants are the four shapes the
// roadmap named — flipped bits, truncations, inflated counts, appended garbage
// — plus an empty blob and pure noise. Two invariants, both taken from
// GameView's own contract:
//
//   refused  -> "the game keeps the fresh one it already dealt", so the
//               position must be byte-identical to the one held before the
//               attempt. A parser that writes as it reads and then bails is
//               what this catches, and it is the defect worth having.
//   accepted -> whatever it now holds must be a position it can save and load
//               again, and must survive being painted.
//
// A parser that returns false has passed. Accepting a mutant is not a failure:
// a flipped bit inside a card's rank is often still a position the rules could
// have produced.
//
// **Run this under AddressSanitizer and UndefinedBehaviorSanitizer or it proves
// very little** — an out-of-bounds read that lands in owned memory returns a
// wrong answer quietly and scores a pass here, where ASan aborts on the spot.
// Configure with -DGAMESHUB_SANITIZE=ON; `gameshub_uitest --fuzz` runs this
// block alone so that build is cheap to exercise.
QByteArray mutateBlob(const QByteArray& seed, std::mt19937& rng, int kind)
{
    QByteArray b = seed;
    const int size = int(b.size());
    // rng() is consumed directly rather than through a distribution: the
    // library decides how a distribution consumes its bits, so an identical
    // seed picks different mutants on MSVC and a CI failure stops being
    // reproducible here. The same reasoning card.cpp's shuffle is built on.
    switch (kind) {
    case 0:   // one flipped bit
        if (size > 0)
            b[int(rng() % unsigned(size))] ^= char(1u << (rng() % 8));
        return b;
    case 1:   // one byte scribbled over
        if (size > 0)
            b[int(rng() % unsigned(size))] = char(rng() & 0xFF);
        return b;
    case 2:   // truncated anywhere, including to nothing
        return b.left(size > 0 ? int(rng() % unsigned(size + 1)) : 0);
    case 3: { // garbage appended
        const int extra = 1 + int(rng() % 32);
        for (int i = 0; i < extra; ++i)
            b.append(char(rng() & 0xFF));
        return b;
    }
    case 4: { // an inflated count: QDataStream is big-endian, so a length field
              // overwritten with a huge value is what a reserve() would trust
        if (size < 4)
            return b;
        const int at = int(rng() % unsigned(size - 3));
        const bool huge = (rng() & 1u) != 0;
        b[at] = char(huge ? 0x7F : 0xFF);
        for (int i = 1; i < 4; ++i)
            b[at + i] = '\xFF';  // a character literal, not a cast: char is signed on MSVC, so char(0xFF) is C4310
        return b;
    }
    case 5:   // nothing at all
        return {};
    default: { // pure noise of a plausible length
        const int len = int(rng() % 128);
        QByteArray noise;
        for (int i = 0; i < len; ++i)
            noise.append(char(rng() & 0xFF));
        return noise;
    }
    }
}

// Plays at the board without knowing which game it is, so that a game whose
// fresh position is "nothing worth keeping" has something to save. Deliberately
// ignorant of every game's rules: anything smarter would be a second copy of
// them, and would go stale the first time one changed.
void nudgeIntoPlay(GameView* view)
{
    // No pump between events: a game applies a click in its own handler, so
    // sendEvent is enough to change the position, and pumping for every one of
    // the several hundred sent here would cost the suite half a minute.
    const int kCols = 9;
    const int kRows = 7;
    const QSize size = view->size();
    const auto at = [&](int c, int r) {
        return QPointF(size.width() * (c + 0.5) / kCols, size.height() * (r + 0.5) / kRows);
    };
    const auto send = [&](QEvent::Type type, QPointF p, Qt::MouseButton button,
                          Qt::MouseButtons held) {
        QMouseEvent e(type, p, view->mapToGlobal(p), button, held, Qt::NoModifier);
        QApplication::sendEvent(view, &e);
    };
    const auto click = [&](QPointF p) {
        send(QEvent::MouseButtonPress, p, Qt::LeftButton, Qt::LeftButton);
        send(QEvent::MouseButtonRelease, p, Qt::LeftButton, Qt::NoButton);
    };
    const auto drag = [&](QPointF a, QPointF b) {
        send(QEvent::MouseButtonPress, a, Qt::LeftButton, Qt::LeftButton);
        for (int step = 1; step <= 4; ++step)
            send(QEvent::MouseMove, a + (b - a) * (step / 4.0), Qt::NoButton, Qt::LeftButton);
        send(QEvent::MouseButtonRelease, b, Qt::LeftButton, Qt::NoButton);
    };
    const auto started = [&] { return !view->saveState().isEmpty(); };

    // Single clicks: a stock pile, a Minesweeper square, a Reversi cell.
    for (int r = 0; r < kRows; ++r) {
        for (int c = 0; c < kCols; ++c) {
            click(at(c, r));
            if (started())
                return;
        }
    }

    // Keys, before the dearer gestures: Sudoku takes typing, 2048 and Snake
    // take arrows.
    const int keys[] = { Qt::Key_Right, Qt::Key_Up, Qt::Key_Left, Qt::Key_Down, Qt::Key_5 };
    for (int key : keys) {
        QKeyEvent down(QEvent::KeyPress, key, Qt::NoModifier,
                       key == Qt::Key_5 ? QStringLiteral("5") : QString());
        QKeyEvent up(QEvent::KeyRelease, key, Qt::NoModifier);
        QApplication::sendEvent(view, &down);
        QApplication::sendEvent(view, &up);
        if (started())
            return;
    }

    // Select-then-move, which is how Chess, Draughts and the board games take a
    // move: one click picks a piece up and a second puts it down.
    //
    // On a FINER grid than the rest of this driver, and that is the whole
    // point: a pile is a large target, but a board square is one eighth of a
    // board, and the 9x7 grid above steps further than a square is wide. It
    // straddled White's pawn rank on a 640x480 Chess board -- every grid row
    // landing in the empty ranks either side of it -- so no piece could be
    // picked up at all, and a block that only wanted a started game failed for
    // a reason that had nothing to do with what it was testing. The spacing
    // has to be closer than a cell, and 15 rows over a window whose board is
    // at most eight squares tall is comfortably that. Costs clicks, which are
    // sent without pumping and are cheap.
    const int kFineCols = 15;
    const int kFineRows = 15;
    const auto fine = [&](int c, int r) {
        return QPointF(size.width() * (c + 0.5) / kFineCols,
                       size.height() * (r + 0.5) / kFineRows);
    };
    for (int r = 0; r < kFineRows; ++r) {
        for (int c = 0; c < kFineCols; ++c) {
            for (int step = 1; step <= 2; ++step) {
                if (r - step < 0)
                    continue;
                click(fine(c, r));
                click(fine(c, r - step));
                if (started())
                    return;
                click(fine(c, r));
                click(fine(std::min(c + step, kFineCols - 1), r - step));
                if (started())
                    return;
            }
        }
    }

    // Drags, which is how the solitaires move a card or a run.
    for (int r = 0; r < kRows; ++r) {
        for (int c = 0; c < kCols; ++c) {
            for (int target = 0; target < kCols; ++target) {
                if (target == c)
                    continue;
                drag(at(c, r), at(target, r));
                if (started())
                    return;
            }
        }
    }

    // Double-click, which sends a card home in most solitaires.
    for (int r = 0; r < kRows; ++r) {
        for (int c = 0; c < kCols; ++c) {
            const QPointF p = at(c, r);
            click(p);
            QMouseEvent twice(QEvent::MouseButtonDblClick, p, view->mapToGlobal(p),
                              Qt::LeftButton, Qt::LeftButton, Qt::NoModifier);
            QApplication::sendEvent(view, &twice);
            send(QEvent::MouseButtonRelease, p, Qt::LeftButton, Qt::NoButton);
            if (started())
                return;
        }
    }
}

// A position worth saving, from a game just opened. Empty means the game
// offers no save at all.
//
// Freezing the clock first is load bearing: Minesweeper and Sudoku save a
// RUNNING elapsed figure, so two saves a millisecond apart differ. deactivate()
// suspends it and is idempotent.
QByteArray startedSave(GameView* view)
{
    // Most games answer "nothing worth keeping" for a position nobody has moved
    // in, so a freshly opened one has nothing to save. Poke at the board until
    // something is. It is crude on purpose -- no game-specific knowledge to go
    // stale, and any game it cannot start is named by the caller rather than
    // passing quietly.
    if (view->saveState().isEmpty())
        nudgeIntoPlay(view);
    view->deactivate();
    return view->saveState();
}

// Where the committed corpus of old saves lives. One blob per saving game,
// written by the build of the day; see savesFromOlderBuildsStillLoad.
QString corpusDir()
{
    return QStringLiteral(GAMESHUB_SOURCE_DIR "/tests/saves");
}


// Opening a game is not a move, so it must not write the game's save
// (GHUB-0285, GHUB-0288). The hub only knew what it had written itself, so
// straight after a restore it believed nothing was on disk and wrote the live
// position at the first tick or on the way back to the tiles. Two ways that
// lost a game:
//  - a save this build refuses to load was replaced by the fresh deal, or
//    removed outright when the fresh deal was not worth keeping;
//  - a save that DID load was written back within a second, over a newer one
//    a second copy of the app had stored meanwhile.
// GHUB-0289: the "settings cannot be saved" warning was put in the status bar
// only, and a running game rewrites that line at once. It must sit on the play
// surface and survive both the game's status text and opening another game.
void settingsWarningStaysOnThePlaySurface()
{
    QSettings probe;
    probe.setValue(QStringLiteral("probe"), 1);
    probe.sync();
    // Windows keeps settings in the registry, which has no folder to make
    // read-only (code-traps: QSettings has no file on Windows).
    if (!QFileInfo::exists(probe.fileName())) {
        std::printf("SKIP  settings warning: the settings store is not a file here\n");
        probe.remove(QStringLiteral("probe"));
        return;
    }
    const QFileInfo dir(QFileInfo(probe.fileName()).absolutePath());
    const QString dirPath = dir.absoluteFilePath();
    const QFile::Permissions was = QFile::permissions(dirPath);
    check(QFile::setPermissions(dirPath, QFile::ReadOwner | QFile::ExeOwner),
          "settings warning: the test store can be made read-only");
    {
        HubWindow hub;
        hub.show();
        hub.resize(1000, 800);
        hub.openGameNamed(QStringLiteral("Reversi"));
        pump(1400); // past the autosave interval, so a write is tried and fails
        GameView* view = hub.findChild<GameView*>();
        if (view != nullptr)
            emit view->statusChanged(QStringLiteral("a running game's own line"));
        pump(20);
        auto* banner = hub.findChild<QLabel*>(QStringLiteral("settingsTroubleNotice"));
        check(banner != nullptr && banner->isVisible()
                  && banner->text().contains(QStringLiteral("cannot be saved")),
              "settings warning: a store that cannot be written shows a banner on the play surface");
        const auto bannerOnTop = [banner] {
            return banner != nullptr && banner->parentWidget()->childAt(banner->geometry().center()) == banner;
        };
        hub.openGameNamed(QStringLiteral("Chess"));
        check(bannerOnTop(), "settings warning: the banner is on top after opening another game");
        QAction* back = hub.findChild<QAction*>(QStringLiteral("backAction"));
        if (back != nullptr)
            back->trigger();
        check(back != nullptr && !back->isVisible() && bannerOnTop(),
              "settings warning: the banner is on top after returning to All Games");
        if (banner != nullptr) {
            QMouseEvent press(QEvent::MouseButtonPress, QPointF(5, 5), QPointF(5, 5),
                              Qt::LeftButton, Qt::LeftButton, Qt::NoModifier);
            QApplication::sendEvent(banner, &press);
            pump(10);
            check(!banner->isVisible(), "settings warning: clicking it dismisses it");
        }
    }
    QFile::setPermissions(dirPath, was);
    QSettings().remove(QStringLiteral("probe"));
}

void snakeWaitsWhileRulesAreOpen()
{
    HubWindow hub;
    hub.setRemembering(false);
    hub.show();
    auto* tile = hub.findChild<QPushButton*>(QStringLiteral("tile/Snake"));
    if (tile != nullptr)
        tile->click();
    auto* snake = hub.findChild<SnakeView*>();
    auto* rules = hub.findChild<QAction*>(QStringLiteral("rulesAction"));
    check(snake != nullptr && rules != nullptr && rules->isEnabled(),
          "snake rules: opening Snake from its tile enables How to play");
    if (snake == nullptr || rules == nullptr || !rules->isEnabled())
        return;

    drain();
    pressKey(snake, Qt::Key_Right);
    check(activeTimers(snake) > 0, "snake rules: Snake is running before opening How to play");
    const QPoint head = snake->boardForTest().head();
    bool shown = false;
    QTimer::singleShot(4 * snake->stepIntervalMs(), Qt::PreciseTimer, &hub, [&] {
        auto* dialog = qobject_cast<QDialog*>(QApplication::activeModalWidget());
        shown = dialog != nullptr && dialog->objectName() == QStringLiteral("rulesDialog");
        check(shown && snake->boardForTest().head() == head,
              "snake rules: the snake has not moved while How to play is open");
        if (dialog != nullptr)
            dialog->reject();
    });
    rules->trigger();
    check(shown && activeTimers(snake) == 0, "snake rules: closing How to play leaves Snake paused");
    hub.close();
}

// GHUB-0439: Winnable Deals Only is kept between sessions, and while it is
// on the deal on the table is one the solver proved.
template <typename View>
void winnableDealsOnlyIsKept(const QString& name)
{
    const QString key = name + QStringLiteral("/winnable_only");
    QSettings().remove(key);
    // Pinned: unseeded, about one deal in 240 gets no proof within kDealTries
    // searches, which failed CI on a deal the option rightly left unproved.
    // Unpinned on the way out, so later checks keep random deals.
    pinDealSeed(1);
    struct Unpin
    {
        ~Unpin() { unpinDealSeed(); }
    } unpin;
    const auto option = [&name](View& view) -> QAction* {
        for (QAction* a : view.gameActions())
            if (a->objectName() == name + QStringLiteral("-winnable-only"))
                return a;
        return nullptr;
    };
    {
        View view;
        QAction* a = option(view);
        check(a != nullptr && a->isCheckable() && !a->isChecked() && !view.dealProven(),
              qPrintable(name + QStringLiteral(" winnable: off to begin with, and the deal is an ordinary one")));
        if (a != nullptr)
            a->setChecked(true);
        check(view.dealProven() && view.lastStatus().contains(QLatin1String("Winnable deal")),
              qPrintable(name + QStringLiteral(" winnable: turned on, it deals one the solver proved, and says so")));
    }
    {
        View again; // as after a restart
        QAction* a = option(again);
        check(a != nullptr && a->isChecked() && again.dealProven(),
              qPrintable(name + QStringLiteral(" winnable: the choice is kept for the next time the game opens")));
        if (a != nullptr)
            a->setChecked(false);
        check(!again.dealProven() && !QSettings().value(key).toBool(),
              qPrintable(name + QStringLiteral(" winnable: and turned off, that is kept too")));
    }
    QSettings().remove(key);
}

// GHUB-0438: each solitaire's Hint rings the card, then where it goes, says
// why on the table, counts itself beside the score, and leaves every card its
// size: the owner reads a card by its pips, which go below kFaceMinWidth.
template <typename View>
void aHintRingsTheCardThenTheTarget(const QString& name)
{
    pinDealSeed(11);
    View view;
    unpinDealSeed();
    view.resize(1390, 1130);
    view.show();
    view.activate();
    drain();
    QString status;
    QObject::connect(&view, &GameView::statusChanged, [&status](const QString& s) { status = s; });
    QAction* hintAction = nullptr;
    QAction* newDeal = nullptr;
    for (QAction* a : view.gameActions()) {
        if (a->text() == QLatin1String("Hint"))
            hintAction = a;
        if (a->text() == QLatin1String("New Deal"))
            newDeal = a;
    }
    check(hintAction != nullptr && hintAction->toolTip().contains(QLatin1String("(H)")),
          qPrintable(name + QStringLiteral(" hint: a Hint button names its key")));
    const double before = view.smallestCardWidth();

    pressKey(&view, Qt::Key_Right); // the keys in use, so the cursor is drawn
    pressKey(&view, Qt::Key_H);
    HintGlow& hint = view.hintForTest();
    const bool cardFirst = hint.step() == HintGlow::Step::Card;
    // GHUB-0453: one ring, not the hint's and the keyboard cursor's.
    check(!view.keyCursorPainted(), qPrintable(name + QStringLiteral(" hint: the keyboard cursor hides while a ring is lit")));
    // GHUB-0453: the reason reads larger than a corner index, whose rank is
    // about 0.14 of a card's width, at the owner's window.
    const QFont words = HintGlow::sentenceFont(view.font(), QRectF(view.rect()), false);
    const double wordsPx = words.pixelSize() > 0 ? words.pixelSize() : words.pointSizeF() * 4.0 / 3.0;
    std::printf("      %s hint: words %.1f px, card %.1f px wide\n", qPrintable(name), wordsPx, before);
    check(wordsPx >= 0.21 * before,
          qPrintable(name + QStringLiteral(" hint: the reason is set at half again a corner index's height")));
    const QFont large = HintGlow::sentenceFont(view.font(), QRectF(view.rect()), true);
    check(large.pixelSize() > words.pixelSize(), qPrintable(name + QStringLiteral(" hint: large play makes the reason larger")));
    hint.advanceForTest(HintGlow::kCardMs + 1.0);
    const HintGlow::Step second = hint.step();
    QPixmap shot(view.size());
    view.render(&shot);
    hint.advanceForTest(HintGlow::kTargetMs + HintGlow::kBothMs);
    std::printf("      %s hint: \"%s\"\n", qPrintable(name), qPrintable(hint.sentence()));
    check(cardFirst && second != HintGlow::Step::Card && hint.sentence().endsWith(QLatin1Char('.')),
          qPrintable(name + QStringLiteral(" hint: H rings the card first, then where it goes, and says why")));
    check(hint.step() == HintGlow::Step::Off && hint.showing(),
          qPrintable(name + QStringLiteral(" hint: the rings go after a few seconds, and the reason stays")));
    check(status.contains(QLatin1String("Hints 1")) && view.hintsUsed() == 1,
          qPrintable(name + QStringLiteral(" hint: it is counted beside the score")));
    check(view.smallestCardWidth() == before, qPrintable(name + QStringLiteral(" hint: no card changes size for it")));
    // The stock, and Pyramid's waste, lie outside hintArea(). The reason
    // shrinks until it fits there, down to three quarters of its set size.
    const int floorPx = int(words.pixelSize() * 0.75);
    const bool fits = !hint.plate().isEmpty() && view.hintArea().contains(hint.plate());
    std::printf("      %s hint: painted at %d px\n", qPrintable(name), hint.platePixelSize());
    check(hint.platePixelSize() >= floorPx && (fits || hint.platePixelSize() - 2 < floorPx),
          qPrintable(name + QStringLiteral(" hint: the reason shrinks only to fit, and never below its floor")));
    const double letterWidth = letterWidthPerEm(words);
    if (letterWidth < kStubLetterWidth) {
        check(fits, qPrintable(name + QStringLiteral(" hint: the reason sits on free felt")));
        check(hint.platePixelSize() >= 0.2 * before,
              qPrintable(name + QStringLiteral(" hint: the reason as painted is still larger than a corner index")));
    } else {
        std::printf("      %s hint: fit and size not asserted -- this font sets a letter at %.2f of an em\n",
                    qPrintable(name), letterWidth);
    }
    check(view.keyCursorPainted(), qPrintable(name + QStringLiteral(" hint: the cursor is back once the rings go")));
    pressKey(&view, Qt::Key_H);
    pressKey(&view, Qt::Key_Left);
    check(!hint.ringsLit() && hint.showing() && view.keyCursorPainted(),
          qPrintable(name + QStringLiteral(" hint: an arrow key puts the rings out and keeps the reason")));
    if (newDeal != nullptr)
        newDeal->trigger();
    check(!hint.showing() && view.hintsUsed() == 0 && !status.contains(QLatin1String("Hints")),
          qPrintable(name + QStringLiteral(" hint: a new deal clears it and starts the count again")));
    view.deactivate();
}

// GHUB-0455: at 4K a FreeCell deal's columns reach the foot of the window, so
// the felt under them is too shallow for the reason. It goes where there is
// free felt, and covers no card.
void freeCellHintAt4kCoversNoCard()
{
    pinDealSeed(7);
    FreeCellView view;
    unpinDealSeed();
    view.resize(3840, 2160);
    view.show();
    view.activate();
    drain();
    pressKey(&view, Qt::Key_H);
    QPixmap shot(view.size());
    view.render(&shot);
    const HintGlow& hint = view.hintForTest();
    const QRectF plate = hint.plate();
    int covered = 0;
    for (const QRectF& card : view.columnCardRectsForTest())
        covered += plate.intersects(card) ? 1 : 0;
    const QFont words = HintGlow::sentenceFont(view.font(), QRectF(view.rect()), false);
    std::printf("      freecell 4k hint: plate %.0fx%.0f at (%.0f, %.0f), %d px, covers %d cards;"
                " this font sets a letter at %.2f of an em\n",
                plate.width(), plate.height(), plate.left(), plate.top(), hint.platePixelSize(), covered,
                letterWidthPerEm(words));
    check(hint.showing() && !plate.isEmpty() && QRectF(view.rect()).contains(plate),
          "freecell 4k hint: the reason shows, inside the window");
    // A font that fills its em box sets the sentence about twice as wide, too
    // wide for any free felt, so the fit is asserted only in a real typeface.
    if (letterWidthPerEm(words) < kStubLetterWidth) {
        check(covered == 0, "freecell 4k hint: the reason covers no card");
        check(view.hintArea().contains(plate), "freecell 4k hint: the reason sits inside the felt it was given");
    } else {
        std::printf("      freecell 4k hint: fit not asserted -- this font fills its em box\n");
    }
    view.deactivate();
}

// GHUB-0458: Klondike's hint reason at 4K covers no card, as FreeCell's
// does (GHUB-0455). Several deals, since a column's depth decides the felt.
void klondikeHintAt4kCoversNoCard()
{
    for (const int seed : { 3, 7, 11, 19 }) {
        pinDealSeed(seed);
        KlondikeView view;
        unpinDealSeed();
        view.resize(3840, 2160);
        view.show();
        view.activate();
        drain();
        pressKey(&view, Qt::Key_H);
        QPixmap shot(view.size());
        view.render(&shot);
        const HintGlow& hint = view.hintForTest();
        const QRectF plate = hint.plate();
        int covered = 0;
        for (const QRectF& card : view.cardRectsForTest())
            covered += plate.intersects(card) ? 1 : 0;
        const QFont words = HintGlow::sentenceFont(view.font(), QRectF(view.rect()), false);
        std::printf("      klondike 4k hint, seed %d: plate %.0fx%.0f at (%.0f, %.0f), %d px, covers %d cards;"
                    " this font sets a letter at %.2f of an em\n",
                    seed, plate.width(), plate.height(), plate.left(), plate.top(), hint.platePixelSize(), covered,
                    letterWidthPerEm(words));
        check(hint.showing() && !plate.isEmpty() && QRectF(view.rect()).contains(plate),
              "klondike 4k hint: the reason shows, inside the window");
        // A font that fills its em box sets the sentence about twice as wide,
        // so the fit is asserted only in a real typeface.
        if (letterWidthPerEm(words) < kStubLetterWidth) {
            check(covered == 0, "klondike 4k hint: the reason covers no card");
            check(view.hintArea().contains(plate), "klondike 4k hint: the reason sits inside the felt it was given");
        } else {
            std::printf("      klondike 4k hint: fit not asserted -- this font fills its em box\n");
        }
        view.deactivate();
    }

    // Play can grow a column to the foot of the window, and the longest
    // reason Klondike gives then needs two lines.
    std::vector<Card> pack;
    for (const Suit suit : { Suit::Clubs, Suit::Diamonds, Suit::Hearts, Suit::Spades })
        for (int rank = kAce; rank <= kKing; ++rank)
            pack.push_back(Card { suit, rank, false });
    const auto takeCard = [&pack](int rank, Suit suit, bool up) {
        const auto it = std::find(pack.begin(), pack.end(), Card { suit, rank, false });
        Card c = *it;
        pack.erase(it);
        c.faceUp = up;
        return c;
    };
    std::array<std::vector<Card>, 7> columns;
    // The deep column in the middle, under the plate's centred line.
    std::vector<Card>& deep = columns[3];
    for (int rank = kKing; rank >= 2; --rank)
        deep.push_back(takeCard(rank, rank % 2 == 0 ? Suit::Hearts : Suit::Spades, true));
    std::vector<Card> hidden;
    for (int i = 0; i < 6; ++i)
        hidden.push_back(takeCard(8 - i, Suit::Diamonds, false));
    deep.insert(deep.begin(), hidden.begin(), hidden.end());
    for (int c = 0; c < 7; ++c) {
        if (c == 3)
            continue;
        columns[std::size_t(c)].push_back(pack.back());
        columns[std::size_t(c)].back().faceUp = true;
        pack.pop_back();
    }
    QByteArray blob;
    {
        QDataStream out(&blob, QIODevice::WriteOnly);
        out.setVersion(QDataStream::Qt_6_0);
        out << quint32(2) << qint32(1) << qint32(0);
        cardcodec::writePile(out, pack);
        cardcodec::writePile(out, {});
        for (int f = 0; f < 4; ++f)
            cardcodec::writePile(out, {});
        for (const std::vector<Card>& column : columns)
            cardcodec::writePile(out, column);
        out << qint8(0) << qint8(-1);
    }
    KlondikeView view;
    view.resize(3840, 2160);
    view.show();
    view.activate();
    drain();
    check(view.restoreState(blob), "klondike 4k hint: a column of nineteen cards restores");
    const QString longest = hintSentence(HintWhy::FreesBuried, Card { Suit::Hearts, kQueen, true }, HintPlace::OnCard,
                                         Card { Suit::Clubs, kKing, true }, Card { Suit::Diamonds, 3, true });
    HintGlow& hint = view.hintForTest();
    hint.show(view.cardRectsForTest().back(), view.cardRectsForTest().front(), longest);
    QPixmap shot(view.size());
    view.render(&shot);
    const QRectF plate = hint.plate();
    int covered = 0;
    for (const QRectF& card : view.cardRectsForTest())
        covered += plate.intersects(card) ? 1 : 0;
    const QFont words = HintGlow::sentenceFont(view.font(), QRectF(view.rect()), false);
    std::printf("      klondike 4k hint, deep column: plate %.0fx%.0f at (%.0f, %.0f), %d px, covers %d cards\n",
                plate.width(), plate.height(), plate.left(), plate.top(), hint.platePixelSize(), covered);
    check(hint.showing() && !plate.isEmpty() && QRectF(view.rect()).contains(plate),
          "klondike 4k hint: the longest reason shows beside a deep column, inside the window");
    if (letterWidthPerEm(words) < kStubLetterWidth) {
        check(covered == 0, "klondike 4k hint: the longest reason covers no card beside a deep column");
        check(view.hintArea().contains(plate),
              "klondike 4k hint: the longest reason sits inside the felt it was given");
    }
    view.deactivate();
}

// GHUB-0440: a solitaire's statistics count a deal once it is played, keep a
// run of wins and the best time, survive a restart, and go with the scores.
void solitaireRecordKeepsStatistics()
{
    QSettings().remove(QStringLiteral("test_stats"));
    qint64 now = 0;
    const auto clock = [&now] { return now; };
    SolitaireRecord r(QStringLiteral("test_stats"), clock);
    {
        const QString group = QStringLiteral("test_undo_win");
        SolitaireRecord deal(group);
        deal.won();
        SolitaireRecord reload(group);
        reload.restored();
        reload.won();
        check(reload.stats().played == 1 && reload.stats().won == 1 && reload.stats().streak == 1,
              "restoring an undone win counts the deal once");

        const QString counts = QStringLiteral("test_counts");
        const int maximum = std::numeric_limits<int>::max();
        QSettings().setValue(counts + QStringLiteral("/stats_played"), maximum);
        QSettings().setValue(counts + QStringLiteral("/stats_won"), maximum);
        QSettings().setValue(counts + QStringLiteral("/stats_streak"), maximum);
        SolitaireRecord full(counts);
        full.won();
        check(full.stats().played == maximum && full.stats().won == maximum && full.stats().streak == maximum,
              "solitaire counters saturate at the integer limit");
    }
#ifndef Q_OS_WIN
    {
        const QString app = QCoreApplication::applicationName();
        QCoreApplication::setApplicationName(QStringLiteral("BlockedStats"));
        const bool blocked = QDir().mkpath(QSettings().fileName());
        Scores::instance().takeWriteFailed();
        SolitaireRecord refused(QStringLiteral("test_refused"), clock);
        const auto win = refused.won();
        check(blocked && !win.bestTime && Scores::instance().takeWriteFailed(),
              "refused statistics raise the settings warning and suppress best time");
        const int rank = RunnerView::recordScore(42);
        check(blocked && Scores::instance().takeWriteFailed() && rank == -1,
              "runner: a refused score raises the warning and earns no rank");
        QDir().rmdir(QSettings().fileName()); // the stand-in for a refused file
        QCoreApplication::setApplicationName(app);
    }
#endif
    r.newDeal();
    check(r.stats().played == 0, "solitaire stats: a deal nobody moves in is not played");
    r.moved();
    r.moved();
    now += 65'000;
    const SolitaireRecord::Win first = r.won();
    SolitaireRecord::Stats s = r.stats();
    check(s.played == 1 && s.won == 1 && s.streak == 1 && s.bestStreak == 1 && s.winPercent() == 100,
          "solitaire stats: a won deal is played once and won once");
    check(first.bestTime && s.bestSeconds == 65, "solitaire stats: the first win's time is the best time");

    r.newDeal();
    r.moved();
    now += 10'000;
    const SolitaireRecord::Win second = r.won();
    check(r.stats().streak == 2 && r.stats().bestStreak == 2 && second.bestStreak && second.bestTime
              && r.stats().bestSeconds == 10,
          "solitaire stats: two wins in a row, and the faster time kept");
    r.newDeal();
    r.moved();
    r.newDeal();
    s = r.stats();
    check(s.played == 3 && s.won == 2 && s.streak == 0 && s.bestStreak == 2 && s.winPercent() == 67,
          "solitaire stats: a deal given up breaks the run and lowers the rate");

    // Left open when the app closed: the next first move breaks the run.
    r.moved();
    now += 20'000;
    r.won();
    r.newDeal();
    r.moved();
    SolitaireRecord later(QStringLiteral("test_stats"), clock);
    check(later.stats().streak == 1 && later.stats().played == 5,
          "solitaire stats: the figures survive a restart");
    later.moved();
    check(later.stats().streak == 0 && later.stats().played == 6,
          "solitaire stats: a deal left open and never finished breaks the run");

    // A saved game taken up wins, but its time is not known.
    SolitaireRecord resumed(QStringLiteral("test_stats"), clock);
    resumed.restored();
    now += 500;
    const SolitaireRecord::Win untimed = resumed.won();
    check(!untimed.bestTime && untimed.seconds < 0 && resumed.stats().bestSeconds == 10,
          "solitaire stats: a resumed game cannot set a best time");

    Scores::instance().clear();
    s = SolitaireRecord(QStringLiteral("test_stats")).stats();
    check(s.played == 0 && s.won == 0 && s.streak == 0 && s.bestStreak == 0 && s.bestSeconds == -1,
          "solitaire stats: clearing the scores clears the statistics");
    QSettings().remove(QStringLiteral("test_stats"));
}

// GHUB-0440: on a win the cards leave their piles and fall, a key skips to
// the statistics panel, and the panel deals again. Effects Off shows the
// panel at once.
void winCelebrationFallsAndSkips()
{
    QWidget host;
    host.resize(1390, 1130);
    WinCelebration c(&host);
    int deals = 0;
    c.onNewDeal = [&deals] { ++deals; };
    const auto piles = [] {
        std::vector<WinCelebration::Pile> out;
        for (int i = 0; i < 4; ++i) {
            WinCelebration::Pile p;
            p.rect = QRectF(600 + i * 180, 20, 160, 224);
            for (int rank = kAce; rank <= kKing; ++rank)
                p.cards.push_back(Card { Suit(i), rank, true });
            out.push_back(p);
        }
        return out;
    };
    const WinCelebration::Panel panel = WinCelebration::winPanel(QStringLiteral("Won"), QStringLiteral("Score 1"),
                                                                 {}, SolitaireRecord::Stats { 3, 2, 1, 2, 125 });
    const effects::Level was = effects::level();
    effects::setLevel(effects::Level::Full);

    c.start(piles(), panel);
    c.advanceForTest(500.0);
    check(c.falling() && c.cardsFalling() > 0 && c.cardsLaunched() > 1 && !c.panelShowing(),
          "win celebration: the cards leave their piles one by one and fall");
    pressKey(&host, Qt::Key_A);
    check(!c.falling() && c.panelShowing(), "win celebration: a key skips the fall to the panel");
    // Text too wide for the window shrinks the whole panel once, so in a font
    // that fills its em box the panel spans the window but is shorter.
    const QRectF panelAt = c.panelRect();
    check(QRectF(host.rect()).contains(panelAt) && panelAt.width() >= host.width() * 0.4,
          "win celebration: the statistics panel is painted wide, inside the window");
    QFont panelFont = host.font();
    panelFont.setBold(true);
    const double letterWidth = letterWidthPerEm(panelFont);
    if (letterWidth < kStubLetterWidth)
        check(panelAt.height() >= host.height() * 0.4, "win celebration: the statistics panel is painted large");
    else
        std::printf("      win celebration: height not asserted -- this font sets a letter at %.2f of an em, "
                    "panel %.0fx%.0f\n",
                    letterWidth, panelAt.width(), panelAt.height());
    pressKey(&host, Qt::Key_Return);
    check(deals == 1 && !c.active(), "win celebration: Enter on the panel deals again");

    c.start(piles(), panel);
    int ms = 0;
    while (c.falling() && ms < 30'000) {
        c.advanceForTest(WinCelebration::kTickMs);
        ms += int(WinCelebration::kTickMs);
    }
    std::printf("      win celebration: every card down in %d ms\n", ms);
    check(!c.falling() && c.panelShowing() && c.cardsLaunched() == 52,
          "win celebration: left alone, every card falls and the panel follows");
    pressKey(&host, Qt::Key_Escape);
    check(!c.active() && deals == 1, "win celebration: Esc puts the panel away without dealing");

    effects::setLevel(effects::Level::Off);
    c.start(piles(), panel);
    check(!c.falling() && c.panelShowing(), "win celebration: with effects off the panel shows at once");
    c.stop();
    effects::setLevel(was);
}

// GHUB-0440: winning Klondike sends the cards falling from the foundations,
// counts the win, and shows the statistics panel when skipped.
void klondikeWinCascades()
{
    std::vector<Card> nearlyHome[4];
    for (int f = 0; f < 4; ++f)
        for (int rank = kAce; rank <= (f == 3 ? kQueen : kKing); ++rank)
            nearlyHome[f].push_back(Card { Suit(f), rank, true });
    const Card lastKing { Suit(3), kKing, true };
    QByteArray blob;
    QDataStream out(&blob, QIODevice::WriteOnly);
    out.setVersion(QDataStream::Qt_6_0);
    out << quint32(1) << qint32(1) << qint32(0);
    cardcodec::writePile(out, {});
    cardcodec::writePile(out, {});
    for (const auto& pile : nearlyHome)
        cardcodec::writePile(out, pile);
    cardcodec::writePile(out, { lastKing });
    for (int col = 1; col < 7; ++col)
        cardcodec::writePile(out, {});

    const effects::Level was = effects::level();
    effects::setLevel(effects::Level::Full);
    KlondikeView view;
    view.resize(1390, 1130);
    view.show();
    view.activate();
    drain();
    check(view.restoreState(blob), "klondike win: a table one card from home loads");
    const int won = view.recordForTest().stats().won;
    pressKey(&view, Qt::Key_Down);
    const QRectF r = view.cursorRect();
    doubleClickAt(&view, QPointF(r.center().x(), r.top() + 4));
    WinCelebration& c = view.celebrationForTest();
    check(c.falling() && c.cardsToLaunch() == 52 && view.recordForTest().stats().won == won + 1,
          "klondike win: the last king home sends every card falling, and the win is counted");
    c.advanceForTest(700.0);
    check(c.cardsFalling() > 0, "klondike win: cards are in the air");
    pressKey(&view, Qt::Key_Space);
    check(c.panelShowing() && c.panel().offersDeal, "klondike win: a key skips to the panel, which offers a deal");
    pressKey(&view, Qt::Key_Escape);
    view.deactivate();
    effects::setLevel(was);
}

// GHUB-0440: Klondike counts a deal once a card moves, and its Statistics
// button opens the panel on the table.
void klondikeShowsItsStatistics()
{
    KlondikeView view;
    view.resize(1390, 1130);
    view.show();
    view.activate();
    drain();
    const int before = view.recordForTest().stats().played;
    pressKey(&view, Qt::Key_Return); // the cursor starts on the stock: a card turns
    check(view.recordForTest().stats().played == before + 1, "klondike stats: the first move counts the deal as played");
    QAction* stats = nullptr;
    for (QAction* a : view.gameActions())
        if (a->text() == QLatin1String("Statistics"))
            stats = a;
    check(stats != nullptr, "klondike stats: a Statistics button");
    if (stats != nullptr)
        stats->trigger();
    const WinCelebration& c = view.celebrationForTest();
    check(c.panelShowing() && !c.panel().rows.isEmpty() && c.panel().rows.front().first == QLatin1String("Games played"),
          "klondike stats: it shows the panel on the table");
    pressKey(&view, Qt::Key_Escape);
    check(!c.panelShowing(), "klondike stats: Esc puts it away");
    view.deactivate();
}

// GHUB-0401: a best score the settings store refused was still announced as
// kept. recordHigh and recordLow now say false, and the hub shows its banner.
void refusedBestScoreIsNotKept()
{
    QSettings probe;
    probe.setValue(QStringLiteral("probe"), 1);
    probe.sync();
    // No folder to make read-only where settings live in the registry.
    if (!QFileInfo::exists(probe.fileName())) {
        std::printf("SKIP  refused best: the settings store is not a file here\n");
        probe.remove(QStringLiteral("probe"));
        return;
    }
    const QString high = QStringLiteral("test/best_refused_high");
    const QString low = QStringLiteral("test/best_refused_low");
    QSettings().remove(high);
    QSettings().remove(low);
    const QString dirPath = QFileInfo(QFileInfo(probe.fileName()).absolutePath()).absoluteFilePath();
    const QFile::Permissions was = QFile::permissions(dirPath);
    {
        HubWindow hub;
        hub.show();
        hub.openGameNamed(QStringLiteral("Snake")); // offers no save, so the tick writes nothing of its own
        // The refusal is one flag, taken by whichever hub ticks first, so a
        // second hub with a game open took it in about half the runs and this
        // one never showed its banner (GHUB-0450). main() runs this check
        // before its long-lived hub is built.
        int hubs = 0;
        for (QWidget* w : QApplication::topLevelWidgets())
            hubs += qobject_cast<HubWindow*>(w) != nullptr ? 1 : 0;
        check(hubs == 1, "refused best: no other hub is open to take the refusal first");
        pump(1400);                                  // the window size is written while it still can be
        auto* banner = hub.findChild<QLabel*>(QStringLiteral("settingsTroubleNotice"));
        check(banner != nullptr && !banner->isVisible(), "refused best: no banner to begin with");
        check(QFile::setPermissions(dirPath, QFile::ReadOwner | QFile::ExeOwner),
              "refused best: the test store can be made read-only");
        check(!Scores::instance().recordHigh(high, 900), "refused best: recordHigh says a refused write is no best");
        check(!Scores::instance().recordLow(low, 30), "refused best: recordLow says a refused write is no best");
        pump(1400); // past the autosave interval, where the hub looks
        check(banner != nullptr && banner->isVisible(),
              "refused best: the hub shows its settings banner");
        // Review finding 40: a keyboard player can put it away too, with any
        // key but Escape, which still means All Games.
        auto* snake = hub.findChild<SnakeView*>();
        pressKey(snake, Qt::Key_Escape);
        pressKey(snake, Qt::Key_Shift);
        check(banner != nullptr && banner->isVisible(), "trouble banner: Escape and a bare Shift leave it up");
        pressKey(snake, Qt::Key_A);
        check(banner != nullptr && !banner->isVisible(), "trouble banner: any other key puts it away");
        QFile::setPermissions(dirPath, was);
    }
    QFile::setPermissions(dirPath, was);
    check(Scores::instance().recordHigh(high, 950), "refused best: once the store is writable again a best is kept");
    QSettings().remove(high);
    QSettings().remove(low);
    QSettings().remove(QStringLiteral("probe"));
}

// GHUB-0290: four small review findings in the hub.
void smallHubFixes()
{
    {
        MinesweeperView game;
        game.show();
        bool stale = false;
        game.announceLater(0, [&stale] { stale = true; });
        game.gameActions().first()->trigger();
        QCoreApplication::processEvents();
        check(!stale, "new game cancels pending announcement");
    }
    GameView cursor;
    for (int key : { Qt::Key_Control, Qt::Key_Shift, Qt::Key_Alt, Qt::Key_Meta, Qt::Key_AltGr }) {
        QKeyEvent press(QEvent::KeyPress, key, Qt::NoModifier);
        QApplication::sendEvent(&cursor, &press);
    }
    check(!cursor.keyboardCursorShown(), "modifiers leave keyboard cursor hidden");
    check(Sound::volumeFrom(QVariant(QStringLiteral("nan")), 0.5) == 0.5, "nan uses volume fallback");

    QWidget owner;
    BoardSide side(&owner, QStringLiteral("test_side"), [] {});
    const QRectF column(0, 0, 240, 400);
    QWheelEvent up(column.center(), {}, {}, QPoint(0, 120), Qt::NoButton, Qt::NoModifier,
                   Qt::NoScrollPhase, false);
    QPixmap page(240, 400);
    QPainter painter(&page);
    BoardSide::Content moves;
    moves.plies = 100;
    moves.move = [](int ply) { return QString::number(ply); };
    moves.widestMove = QStringLiteral("100");
    side.paint(painter, column, 50, moves, owner.font(), false, false);
    int steps = 0;
    while (steps < moves.plies && side.scroll(up, column, moves.plies))
        ++steps;
    const int evenSteps = steps;
    side.showNewest();
    --moves.plies;
    side.paint(painter, column, 50, moves, owner.font(), false, false);
    steps = 0;
    while (steps < moves.plies && side.scroll(up, column, moves.plies))
        ++steps;
    check(steps > 0 && steps == evenSteps, "even and preceding odd move lists scroll equally");

    class Surface : public QWidget {
    public:
        QRect dirty;
        void paintEvent(QPaintEvent* event) override { dirty = event->rect(); }
    } surface;
    surface.resize(1000, 900);
    surface.show();
    HintGlow glow(&surface);
    glow.show(QRectF(100, 100, 440, 600), {}, QStringLiteral("hint"));
    QCoreApplication::processEvents();
    surface.dirty = {};
    glow.advanceForTest(10);
    QCoreApplication::sendPostedEvents(nullptr, QEvent::UpdateRequest);
    check(surface.dirty.contains(QPoint(81, 400)), "large hint repaints outer edge");

    // Returning to a page should also discard announcements from the previous visit.
    {
        GameView view;
        view.resize(200, 120);
        view.show();
        int arrived = 0;
        view.announceLater(200, [&arrived] { ++arrived; });
        view.hide();
        pump(20);
        view.show();
        pump(400);
        check(arrived == 0,
              "announceLater: leaving and returning inside the delay drops the announcement");
        view.announceLater(10, [&arrived] { ++arrived; });
        pump(150);
        check(arrived == 1, "announceLater: one posted after returning still arrives");
    }

    // hub-07: a stored volume that is not a number keeps the default.
    check(std::abs(Sound::volumeFrom(QVariant(QStringLiteral("abc")), 0.5) - 0.5) < 1e-9,
          "volume: a non-numeric stored value keeps the default instead of silence");
    check(std::abs(Sound::volumeFrom(QVariant(QStringLiteral("0.25")), 0.5) - 0.25) < 1e-9,
          "volume: a stored number is used");
    check(std::abs(Sound::volumeFrom(QVariant(7.0), 0.5) - 1.0) < 1e-9,
          "volume: a stored number above 1 is clamped");
    check(std::abs(Sound::volumeFrom(QVariant(0.0), 0.5)) < 1e-9,
          "volume: a stored 0 is a real zero");

    // hub-18: the hub's own headings grow with growByPoints, so a pixel-sized
    // application font (a theme or a screen reader's choice) still gets bigger
    // text, not a 4pt label.
    {
        const QFont before = QApplication::font();
        QFont px = before;
        px.setPixelSize(16);
        QApplication::setFont(px);
        {
            HubWindow hub;
            hub.show();
            pump(20);
            QLabel* heading = nullptr;
            for (auto* l : hub.findChildren<QLabel*>())
                if (l->text() == QStringLiteral("Pick a game"))
                    heading = l;
            check(heading != nullptr, "pixel font: the hub has its heading");
            if (heading != nullptr) {
                // Assert the size the code ASKS for; only report what the
                // font database delivers, which on a Windows box run
                // offscreen is not the code's doing.
                const QFont hf = heading->font();
                const double asked =
                    hf.pixelSize() > 0 ? hf.pixelSize() : hf.pointSizeF() * 4.0 / 3.0;
                std::printf("        pixel font: heading asks %.1f px, gets %d; body gets %d\n",
                            asked, QFontInfo(hf).pixelSize(), QFontInfo(px).pixelSize());
                check(asked > px.pixelSize(),
                      "pixel font: the hub heading is larger than the body text");
            }
        }
        QApplication::setFont(before);
    }

    // hub-05 (hub writes): starring a game on a store that cannot be written
    // says so, like the saves do.
    {
        QSettings probe;
        probe.setValue(QStringLiteral("probe"), 1);
        probe.sync();
        // No folder to make read-only where settings live in the registry.
        if (!QFileInfo::exists(probe.fileName())) {
            std::printf("SKIP  favourite write: the settings store is not a file here\n");
            probe.remove(QStringLiteral("probe"));
        } else {
            const QString dirPath = QFileInfo(QFileInfo(probe.fileName()).absolutePath()).absoluteFilePath();
            const QFile::Permissions was = QFile::permissions(dirPath);
            check(QFile::setPermissions(dirPath, QFile::ReadOwner | QFile::ExeOwner),
                  "favourite write: the test store can be made read-only");
            {
                {
                    HubWindow preferences;
                    preferences.setRemembering(false);
                    preferences.show();
                    Legibility::instance().setEnabled(!Legibility::instance().enabled());
                    QMetaObject::invokeMethod(preferences.findChild<QTimer*>(QStringLiteral("autosave")), "timeout");
                    check(preferences.findChild<QLabel*>(QStringLiteral("settingsTroubleNotice"))->isVisible(),
                          "preferences: failed write reported");
                    Legibility::instance().setEnabledForSession(!Legibility::instance().enabled());
                }
                HubWindow hub;
                hub.show();
                pump(20);
                auto* banner = hub.findChild<QLabel*>(QStringLiteral("settingsTroubleNotice"));
                check(banner != nullptr && !banner->isVisible(), "favourite write: no banner to begin with");
                QPushButton* tile = nullptr;
                for (auto* b : hub.findChildren<QPushButton*>())
                    if (b->accessibleName() == QStringLiteral("Chess"))
                        tile = b;
                check(tile != nullptr, "favourite write: Chess has a tile");
                if (tile != nullptr) {
                    pressKey(tile, Qt::Key_F);
                    pump(20);
                }
                check(banner != nullptr && banner->isVisible(),
                      "favourite write: a favourite that cannot be stored shows the banner");
            }
            QFile::setPermissions(dirPath, was);
            QSettings().remove(QStringLiteral("probe"));
            QSettings().remove(QStringLiteral("hub/favourites"));
        }
    }
}

void openingAGameDoesNotRewriteItsSave()
{
    // Reversi has no clock, so its saveState() holds still while nobody moves.
    const QString name = QStringLiteral("Reversi");
    const QString key = QStringLiteral("saved/") + name;
    QFile corpus(QDir(corpusDir()).filePath(name + QStringLiteral(".bin")));
    check(corpus.open(QIODevice::ReadOnly), "open-no-write: the Reversi corpus save is readable");
    // Resumed once and let run, so it is the human's turn and in this build's
    // format: the corpus blob is older and may wait on the computer, whose
    // reply is a move and rightly written.
    QByteArray stored;
    {
        QSettings().setValue(key, corpus.readAll());
        HubWindow hub;
        hub.show();
        hub.openGameNamed(name);
        pump(1400);
        GameView* view = hub.findChild<GameView*>();
        if (view != nullptr)
            stored = view->saveState();
    }

    {
        const QByteArray unreadable("not a save any build wrote");
        QSettings().setValue(key, unreadable);
        HubWindow hub;
        hub.show();
        hub.openGameNamed(name);
        pump(1400); // past the autosave interval
        for (QAction* a : hub.findChildren<QAction*>())
            if (a->text().contains(QStringLiteral("All Games")))
                a->trigger();
        pump(40);
        check(QSettings().value(key).toByteArray() == unreadable,
              "open-no-write: a save this build refuses survives opening the game and leaving it");
    }
    {
        QSettings().setValue(key, stored);
        HubWindow hub;
        hub.show();
        hub.openGameNamed(name);
        GameView* view = hub.findChild<GameView*>();
        check(view != nullptr && !view->saveState().isEmpty(),
              "open-no-write: the corpus save resumes into a position worth keeping");
        // A second copy of the app moves and stores its newer position.
        const QByteArray newer("the other copy's newer position");
        QSettings().setValue(key, newer);
        pump(1400); // past the autosave interval
        check(QSettings().value(key).toByteArray() == newer,
              "open-no-write: a resumed game does not overwrite a newer save from another copy");
    }
    QSettings().remove(key);
}

void aRefusedMahjongSaveSaysSo()
{
    // GHUB-0315. A rules change can make a move an older save recorded
    // illegal, and the replay then refuses the whole save. Stand-in: a save
    // whose first discard is a tile the seat never held. The player must be
    // told, not handed a fresh deal in silence, and the save must survive.
    const QString key = QStringLiteral("saved/Mahjong");
    mahjong::Game g(mahjong::RuleSetId::HongKong, mahjong::Length::FullGame);
    g.startHand(101);
    for (int step = 0; step < 40 && g.handInPlay(); ++step) {
        const mahjong::Hand& h = *g.hand();
        const int seat = h.phase() == mahjong::Phase::Turn ? h.toMove() : h.waitingOn().front();
        g.play(mahjong::chooseMove(h, seat));
    }
    std::vector<mahjong::HandRecord> records = g.records();
    bool changed = false;
    for (mahjong::Move& m : records.back().moves) {
        if (m.action == mahjong::Action::Discard) {
            m.tile = mahjong::kFlowerFirst;
            changed = true;
            break;
        }
    }
    const QByteArray blob = MahjongTableView::encodeSave(g.ruleSetId(), g.length(), g.firstDealer(), records);
    QSettings().setValue(key, blob);
    {
        HubWindow hub;
        hub.show();
        hub.openGameNamed(QStringLiteral("Mahjong"));
        pump(60);
        const QLabel* notice = hub.findChild<QLabel*>(QStringLiteral("resumeNotice"));
        check(changed && notice != nullptr && notice->isVisible()
                  && !notice->text().contains(QStringLiteral("Carried on")),
              "refused save: a Mahjong save that no longer replays is refused with a notice (GHUB-0315)");
        for (QAction* a : hub.findChildren<QAction*>())
            if (a->text().contains(QStringLiteral("All Games")))
                a->trigger();
        pump(40);
    }
    check(QSettings().value(key).toByteArray() == blob,
          "refused save: and the refused save is kept, not overwritten (GHUB-0315)");
    QSettings().remove(key);

    // The same save in the first format, which carried no rules revision: a
    // save from before the rules moved on says so.
    QByteArray older = blob;
    older.remove(4, 4);              // the revision, after the version
    older[3] = 1;                    // version 1, big-endian
    MahjongTableProbe view;
    check(!view.restoreState(older) && view.refusedSaveText().contains(QStringLiteral("older rules")),
          "refused save: a first-format save that no longer replays blames older rules (GHUB-0315)");
    const QByteArray good = MahjongTableView::encodeSave(g.ruleSetId(), g.length(), g.firstDealer(), g.records());
    check(view.restoreState(good) && view.refusedSaveText().isEmpty(),
          "refused save: a save that replays restores and says nothing (GHUB-0315)");
    view.deactivate();
}

// A save-format change that refuses the old format is not a crash: the hub
// keeps the fresh deal it already made, the app runs, nothing looks broken, and
// the player's half-finished game is gone without being told.
// docs/standards/versioning.md § 3 calls that a breaking change and requires a
// MAJOR, and until this block existed nothing enforced it (GHUB-0075).
//
// So a corpus of real saves, written by the build of the day and committed,
// is restored here. A format change reddens this and the author has to choose:
// bump the MAJOR, or write a migration. Regenerate deliberately, never to make
// this pass:  QT_QPA_PLATFORM=offscreen ./build/gameshub_uitest --write-saves
// A run in mid-drag has been LIFTED off its pile and lives in the view. If
// anything takes the table away underneath -- leaving for the tile grid, a new
// deal, an undo, the legibility switch -- and the run is not put back, those
// cards are stranded: the table no longer holds them while the view still
// thinks a drag is in progress, so the next press can never lift anything
// again. The board is locked and nothing says so (GHUB-0160).
template <typename V>
void anInterruptedDragPutsTheRunBack(const QString& game)
{
    HubWindow hub;
    hub.openGameNamed(game);
    hub.show();
    pump(40);
    V* view = hub.findChild<V*>();
    if (view == nullptr) {
        check(false, qPrintable(game + QStringLiteral(": the view exists")));
        return;
    }

    // Hunt for a card that will lift, the same way nudgeIntoPlay does: press,
    // then drag far enough to count as a drag. Deliberately ignorant of the
    // layout, so nothing here goes stale when one moves.
    const QSize size = view->size();
    bool lifted = false;
    for (int c = 0; c < 10 && !lifted; ++c) {
        for (int r = 6; r >= 0 && !lifted; --r) {
            const QPointF p(size.width() * (c + 0.5) / 10.0, size.height() * (r + 0.5) / 7.0);
            const QPointF q = p + QPointF(0, 40);
            QMouseEvent press(QEvent::MouseButtonPress, p, view->mapToGlobal(p),
                              Qt::LeftButton, Qt::LeftButton, Qt::NoModifier);
            QApplication::sendEvent(view, &press);
            QMouseEvent move(QEvent::MouseMove, q, view->mapToGlobal(q),
                             Qt::NoButton, Qt::LeftButton, Qt::NoModifier);
            QApplication::sendEvent(view, &move);
            lifted = view->holdingARun();
            if (!lifted) {
                QMouseEvent release(QEvent::MouseButtonRelease, q, view->mapToGlobal(q),
                                    Qt::LeftButton, Qt::NoButton, Qt::NoModifier);
                QApplication::sendEvent(view, &release);
            }
        }
    }
    check(lifted, qPrintable(game + QStringLiteral(": a run can be picked up at all")));
    if (!lifted)
        return;

    if (dynamic_cast<KlondikeView*>(view) || dynamic_cast<SpiderView*>(view)) {
        const QPointF point(1, 1);
        QMouseEvent right(QEvent::MouseButtonRelease, point, view->mapToGlobal(point),
                          Qt::RightButton, Qt::LeftButton, Qt::NoModifier);
        QApplication::sendEvent(view, &right);
        check(view->holdingARun(), qPrintable(game + QStringLiteral(": right release keeps the drag")));
    }
    view->deactivate();
    check(!view->holdingARun(),
          qPrintable(game + QStringLiteral(": leaving the game mid-drag puts the run back")));
}

// A lift banks an undo snapshot before the cards leave their pile (GHUB-0126),
// so a card merely held up looked like a move to saveState: pick one up on a
// fresh deal, quit, and an untouched deal was kept as a game in progress. A
// click picks a card up since GHUB-0069, which is how this was found.
template <typename V>
void aCardHeldUpIsNotAMove(const QString& game, bool downFirst)
{
    V view;
    view.resize(900, 640);
    view.show();
    pump(20);
    if (downFirst)
        pressKey(&view, Qt::Key_Down); // Klondike's cursor opens on the stock
    const QRectF r = view.cursorRect();
    clickAt(&view, QPointF(r.center().x(), r.top() + 4), Qt::LeftButton);
    check(view.holdingARun(), qPrintable(game + QStringLiteral(": a click on a fresh deal picks a card up")));
    check(view.saveState().isEmpty(),
          qPrintable(game + QStringLiteral(": and a card held up is not a move, so the deal has nothing to save")));
}

// Pyramid's stock is the only place the game says a redeal is available, and
// it said it with a symbol. A glyph the platform has no font for draws as
// nothing at all, so the cue disappeared and the surface said the stock was
// simply empty (GHUB-0160). A word cannot vanish that way -- but drawText
// clips to the slot, so it has to be shown to fit at the narrowest slot the
// game ever draws.
// GHUB-0411: when the width is what limits the cards, the widest row (seven
// cards, six steps of 0.56 of a card, then one whole card) must use the
// window's width inside its margins rather than leave a slack band.
void aWidthLimitedPyramidUsesItsWidth()
{
    PyramidView pyramid;
    pyramid.resize(700, 1400); // tall and narrow: width is the limit
    pyramid.show();
    pump(20);
    const double w = pyramid.smallestCardWidth();
    const double widest = (6 * 0.56 + 1.0) * w;
    const double room = pyramid.width() - 32.0;
    std::printf("      pyramid width-limited: card %.1f px, widest row %.1f of %.1f px\n", w, widest, room);
    check(widest <= room + 0.5, "pyramid: the widest row fits inside the margins");
    check(widest >= room * 0.97, "pyramid: and a width-limited row uses nearly all the room");
}

void theRedealCueFitsItsSlot()
{
    HubWindow hub;
    hub.openGameNamed(QStringLiteral("Pyramid"));
    hub.show();
    pump(40);
    GameView* view = hub.findChild<GameView*>();
    if (view == nullptr) {
        check(false, "pyramid: the view exists");
        return;
    }
    view->resize(1, 1); // its own floor, where the slot is narrowest

    const double w = view->smallestCardWidth();
    const QRectF slot(0, 0, w, w * CardArt::kAspect);
    // The string the view itself draws, not a copy of it (GHUB-0341, tests-21).
    const QString label = PyramidView::redealCue();
    const double drawn = CardArt::slotLabelWidth(view->font(), slot, label);
    const double pt = CardArt::slotLabelPointSize(view->font(), slot, label);
    std::printf("      redeal cue: %.1f px of a %.1f px slot at %.1f pt\n", drawn, w, pt);
    check(drawn <= w, "pyramid: the redeal cue fits the slot it is drawn in");
    check(label.size() > 1, "pyramid: and it is a word rather than a symbol a font may not carry");
}

// Minesweeper remembered its difficulty and Sudoku did not, so the choice was
// lost every session (GHUB-0160). A setting that is chosen and then forgotten
// is a defect here, not a nicety.
void sudokuRemembersItsDifficulty()
{
    const QString key = QStringLiteral("sudoku/level");
    QSettings().remove(key);

    const auto pick = [](HubWindow& hub, const QString& level) {
        GameView* view = hub.findChild<GameView*>();
        if (view == nullptr)
            return false;
        for (QAction* a : view->gameActions()) {
            if (a->text() == level) {
                a->trigger();
                return true;
            }
        }
        return false;
    };
    const auto chosen = [](HubWindow& hub) {
        GameView* view = hub.findChild<GameView*>();
        if (view == nullptr)
            return QString();
        for (QAction* a : view->gameActions())
            if (a->isCheckable() && a->isChecked() && a->actionGroup() != nullptr)
                return a->text();
        return QString();
    };

    {
        HubWindow hub;
        hub.openGameNamed(QStringLiteral("Sudoku"));
        hub.show();
        pump(40);
        check(pick(hub, QStringLiteral("Hard")), "sudoku: the level can be chosen");
        pump(40);
    }
    // Read back from a freshly opened store rather than the view's own copy --
    // the same persistence check the score block uses, and the same one on
    // both platforms, since Windows keeps this in the registry and has no file.
    check(QSettings().value(key).toInt() == 2, "sudoku: choosing a level writes it down");

    HubWindow again;
    again.openGameNamed(QStringLiteral("Sudoku"));
    again.show();
    pump(40);
    const QString back = chosen(again);
    std::printf("      sudoku reopened on: %s\n", qPrintable(back));
    check(back == QStringLiteral("Hard"), "sudoku: and it comes back on that level");

    QSettings().remove(key);
}

// FreeCell's height budget sizes the card for the DEAL, whose longest column
// is seven. But building descending runs is the game, and a column grows past
// that -- so an eighth card landed inside the opaque caption plate with large
// play on, and off the bottom edge without it, where hitTest can never reach
// it and the column becomes unplayable. A column past its budget fans tighter
// now (GHUB-0140).
//
// Both halves are asserted. hitTest alone catches only the second: it knows
// nothing about the plate, so a card drawn underneath one is still "reachable"
// by it and the check would pass against half the defect.
void aBuiltFreeCellColumnStaysReachable()
{
    // Twenty in one column, the rest spread: far past the seven the budget was
    // sized for, and the whole pack still comes back, which is what restore
    // asks for.
    constexpr int kLong = 20;
    std::vector<Card> deck = makeDeck(1, 4);
    for (Card& c : deck)
        c.faceUp = true;

    QByteArray blob;
    QDataStream out(&blob, QIODevice::WriteOnly);
    out.setVersion(QDataStream::Qt_6_0);
    out << quint32(1) << qint32(1);
    std::array<std::vector<Card>, FreeCellTable::kColumns> columns;
    for (std::size_t i = 0; i < deck.size(); ++i) {
        if (int(i) < kLong)
            columns[0].push_back(deck[i]);
        else
            columns[1 + (i - kLong) % (FreeCellTable::kColumns - 1)].push_back(deck[i]);
    }
    for (const std::vector<Card>& column : columns)
        cardcodec::writePile(out, column);
    for (int i = 0; i < FreeCellTable::kCells; ++i)
        cardcodec::writePile(out, {});
    for (int f = 0; f < FreeCellTable::kFoundations; ++f)
        cardcodec::writePile(out, {});

    FreeCellView table;
    // Its own smallest window, which is where the budget bites hardest.
    table.resize(620, 440);
    if (!table.restoreState(blob)) {
        check(false, "freecell: a built column of twenty loads");
        return;
    }
    check(true, "freecell: a built column of twenty loads");

    const double bottom = table.deepestColumnBottom();
    const double room = table.roomForColumns();
    std::printf("      freecell column of %d: deepest column %.1f, room %.1f\n",
                kLong, bottom, room);
    check(bottom <= room + 1.0,
          "freecell: a column built past the dealt length still fits above the caption");
}

// Klondike sizes its card for the DEAL too -- six face-down and one turned up.
// Play grows a column past that: turning a face-down card changes its step from
// 0.13 of a card height to 0.28, and a king with its run onto an emptied column
// is routine. So the tail ran under the caption plate or off the bottom edge,
// where hitTest can never reach it (GHUB-0089).
//
// Klondike accumulates two different step sizes rather than one, so it scales
// the whole column's fan rather than capping a single step the way FreeCell
// does. Same outcome: the cards keep their size, and only an overlong column
// tightens.
void aBuiltKlondikeColumnStaysReachable()
{
    // The longest column play can build: the six face-down cards of the last
    // column dealt, under a full run from King to Ace. restore() refuses a
    // face-up run that does not descend in alternating colours, so a longer
    // column is not one the game can reach.
    constexpr int kDown = 6;
    constexpr int kLong = kDown + 13;
    std::vector<Card> deck = makeDeck(1, 4);
    std::vector<Card> run;
    for (int rank = kKing; rank >= kAce; --rank) {
        const Suit suit = (rank % 2 == 0) ? Suit::Hearts : Suit::Spades;
        const auto it = std::find_if(deck.begin(), deck.end(), [&](const Card& c) {
            return c.suit == suit && c.rank == rank;
        });
        Card c = *it;
        deck.erase(it);
        c.faceUp = true;
        run.push_back(c);
    }
    deck.insert(deck.begin() + kDown, run.begin(), run.end());

    QByteArray blob;
    QDataStream out(&blob, QIODevice::WriteOnly);
    out.setVersion(QDataStream::Qt_6_0);
    out << quint32(1) << qint32(1) << qint32(0);
    // Everything not in the long column goes to the stock, which keeps the
    // other six tableau piles out of the measurement entirely.
    std::vector<Card> longColumn(deck.begin(), deck.begin() + kLong);
    for (int i = 0; i < kDown; ++i)
        longColumn[std::size_t(i)].faceUp = false;
    std::vector<Card> stock(deck.begin() + kLong, deck.end());
    // The stock is face down and the waste face up, which restore() checks and
    // every hit test and draw assumes.
    for (Card& c : stock)
        c.faceUp = false;
    cardcodec::writePile(out, stock);
    cardcodec::writePile(out, {});                 // waste
    for (int f = 0; f < 4; ++f)
        cardcodec::writePile(out, {});             // foundations
    cardcodec::writePile(out, longColumn);         // tableau 0
    for (int col = 1; col < 7; ++col)
        cardcodec::writePile(out, {});

    KlondikeView table;
    // Its own smallest window, which is where the budget bites hardest.
    table.resize(560, 504);
    if (!table.restoreState(blob)) {
        check(false, "klondike: the longest column play can build loads");
        return;
    }
    check(true, "klondike: the longest column play can build loads");

    const double bottom = table.deepestColumnBottom();
    const double room = table.roomForColumns();
    std::printf("      klondike column of %d: deepest column %.1f, room %.1f\n",
                kLong, bottom, room);
    check(bottom <= room + 1.0,
          "klondike: a column built past the dealt length still fits above the caption");
}

// Spider's card size is solved from a height budget, and that budget has to be
// what a column REALLY reaches rather than a guess. Its deal leaves five
// face-down cards under one face-up, and each of the five dealt rows adds a
// face-up card: 5 x 0.11 + 5 x 0.26 + 1 = 2.85 card heights. The budget read
// 2.2, so a column that had taken every row ran off the bottom and under the
// caption (GHUB-0160).
void aFullSpiderTableStaysOnTheSurface()
{
    HubWindow hub;
    hub.openGameNamed(QStringLiteral("Spider"));
    hub.show();
    pump(40);
    auto* view = hub.findChild<SpiderView*>();
    if (view == nullptr) {
        check(false, "spider: the view exists");
        return;
    }
    // WIDE and as short as the view allows, which is the shape that makes the
    // height budget bite. At its smallest window Spider is width-bound and the
    // budget decides nothing -- a check taken there passes on any budget at
    // all, which is how the wrong one survived.
    view->resize(1600, 1);
    pump(20);

    int rows = 0;
    while (view->dealARowForTest())
        ++rows;
    pump(20);

    const double bottom = view->deepestColumnBottom();
    const double room = view->roomForColumns();
    std::printf("      spider after %d dealt rows: deepest column %.1f, room %.1f\n",
                rows, bottom, room);
    check(rows >= 5, "spider: every row can be dealt onto a full table");
    // Equal by construction when the budget is right: the column starts at
    // kMargin and is sized to fill exactly what is left, so this is a
    // floating-point tolerance and not slack. A wrong budget misses by a
    // third of the surface, not by a pixel.
    check(bottom <= room + 1.0,
          "spider: a column that has taken every dealt row still fits above the caption");
    aBuiltFreeCellColumnStaysReachable();
    aBuiltKlondikeColumnStaysReachable();
}

void savesFromOlderBuildsStillLoad()
{
    std::printf("\n      saves written by earlier builds (GHUB-0075)\n");

    QDir dir(corpusDir());
    const QStringList files = dir.entryList({ QStringLiteral("*.bin") }, QDir::Files, QDir::Name);
    if (files.isEmpty()) {
        check(false, "the corpus of older saves exists — run --write-saves to create it");
        return;
    }

    HubWindow probe;
    const QStringList games = probe.gameNames();
    QStringList refused;
    QStringList unknown;
    QStringList forgot;
    for (const QString& file : files) {
        const QString name = QFileInfo(file).completeBaseName();
        if (!games.contains(name)) {
            // A renamed or removed game leaves its blob behind, and a corpus
            // nothing reads is worse than none: it looks like coverage.
            unknown << name;
            continue;
        }
        QFile blob(dir.filePath(file));
        if (!blob.open(QIODevice::ReadOnly)) {
            refused << name;
            continue;
        }
        const QByteArray stored = blob.readAll();

        HubWindow one;
        one.openGameNamed(name);
        one.show();
        pump(40);
        GameView* view = one.findChild<GameView*>();
        if (view == nullptr || !view->restoreState(stored)) {
            refused << name;
            continue;
        }

        // And a resumed game is still worth keeping, which is a different
        // question from whether it loaded.
        //
        // restore() clears the undo history, so a game that decides "has
        // anything happened here?" from undo depth answers no on a freshly
        // resumed deal and saves an empty blob -- and the hub reads empty as
        // "delete the stored game". Resuming and pressing Back lost the deal,
        // in six games at once (Klondike, Spider, FreeCell, Pyramid, Reversi
        // and Draughts), and each now carries an m_resumed flag saying the
        // position is worth keeping independently of undo depth.
        //
        // Nothing else catches it. The save loads, the game plays, and the
        // loss happens silently on the way out -- the player is told nothing
        // and finds the deal gone next time.
        if (view->saveState().isEmpty())
            forgot << name;
    }

    std::printf("      %lld stored saves, %lld refused\n",
                qint64(files.size()), qint64(refused.size()));
    if (!refused.isEmpty())
        std::printf("      refused: %s\n", qPrintable(refused.join(QStringLiteral(", "))));
    check(refused.isEmpty(),
          "every save written by an earlier build still loads — or the MAJOR is owed");
    if (!unknown.isEmpty())
        std::printf("      no such game any more: %s\n", qPrintable(unknown.join(QStringLiteral(", "))));
    check(unknown.isEmpty(), "every stored save belongs to a game that still exists");
    if (!forgot.isEmpty())
        std::printf("      saved empty after resuming: %s\n",
                    qPrintable(forgot.join(QStringLiteral(", "))));
    check(forgot.isEmpty(),
          "a resumed game still saves something, rather than deleting itself on the way out");
}

// Marks every string it is asked for (GHUB-0161 INV-3). Only text that went
// through Qt's translation lookup comes back carrying mark(), so a game id or a
// settings key that picks it up was either wrapped by mistake or built from the
// translated label rather than from the id.
class MarkingTranslator : public QTranslator
{
public:
    mutable bool tileContext = false;
    static QString mark() { return QStringLiteral("[tr]"); }

    // Not empty, so installTranslator() takes it as a real translation.
    bool isEmpty() const override { return false; }

    QString translate(const char* context, const char* sourceText,
                      const char* /*disambiguation*/, int /*n*/) const override
    {
        if (qstrcmp(context, "GameTile") == 0)
            tileContext = true;
        return mark() + QString::fromUtf8(sourceText);
    }
};

// Every word a player reads is translated and nothing their data depends on is.
// With English the only language, a key wrapped in tr() or built from a label
// reads exactly as it should -- until a translation loads and moves every saved
// game. So this loads one.
void idsAndKeysSurviveATranslation()
{
    std::printf("\n      ids and keys under a loaded translation (GHUB-0161)\n");

    // The one game opened. Solitaire because it offers a save, and because its
    // id and its blurb differ ("Klondike"), so the two cannot be confused.
    const QString id = QStringLiteral("Solitaire");
    const QString geometryKey = QStringLiteral("window/geometry");
    const QString saveKey = QStringLiteral("saved/") + id;
    // Before as well as after. A marked key written by an earlier run -- a
    // build with the defect, or one that died before the cleanup at the end --
    // stays in the test store and would fail every run after it, including a
    // run of code that is correct.
    const auto forgetMarkedKeys = [] {
        QSettings s;
        for (const QString& key : s.allKeys())
            if (key.contains(MarkingTranslator::mark()))
                s.remove(key);
    };
    forgetMarkedKeys();
    {
        QSettings s;
        s.remove(geometryKey);
        s.remove(saveKey);
    }

    MarkingTranslator marker;
    check(QCoreApplication::installTranslator(&marker),
          "translation: a translator with something in it installs");
    {
        HubWindow hub;

        const QStringList ids = {
            QStringLiteral("Chess"),    QStringLiteral("Reversi"),     QStringLiteral("Draughts"),
            QStringLiteral("Noughts and Crosses"), QStringLiteral("Sea Battle"), QStringLiteral("Minesweeper"), QStringLiteral("Solitaire"), QStringLiteral("Spider"),
            QStringLiteral("FreeCell"), QStringLiteral("Pyramid"),     QStringLiteral("Sudoku"), QStringLiteral("Twisty Cube"),
            QStringLiteral("Mahjong Solitaire"),
            QStringLiteral("Hearts"),   QStringLiteral("Canasta"),     QStringLiteral("Mahjong"),
            QStringLiteral("Snake"),
            QStringLiteral("2048"),     QStringLiteral("Pinball"),     QStringLiteral("Hold the Line"),
            QStringLiteral("Canopy Chase"), QStringLiteral("Ruin Runner"), QStringLiteral("Ruin Runner Lanes"),
        };
        check(hub.gameNames() == ids,
              qPrintable(QStringLiteral("translation: the game ids stay fixed -- got \"%1\"")
                             .arg(hub.gameNames().join(QStringLiteral(", ")))));

        QWidget* grid = hub.findChild<QWidget*>(QStringLiteral("gamesHubTileGrid"));
        const QList<QPushButton*> tiles =
            hubTiles(grid);
        QStringList plain;
        for (QPushButton* tile : tiles)
            if (!tile->accessibleName().startsWith(MarkingTranslator::mark()))
                plain << tile->accessibleName();
        if (!plain.isEmpty())
            std::printf("      untranslated tiles: %s\n", qPrintable(plain.join(QStringLiteral(", "))));
        check(!tiles.isEmpty() && plain.isEmpty(), "translation: every tile shows its translated label");

        check(marker.tileContext, "translation: GameTile context");
        check(hub.openGameNamed(id), "translation: a game still opens by its id");
        hub.show();
        pump(40);
        check(hub.windowTitle().startsWith(MarkingTranslator::mark() + id),
              qPrintable(QStringLiteral("translation: the window title shows the label -- got \"%1\"")
                             .arg(hub.windowTitle())));
        check(hub.windowTitle().endsWith(QStringLiteral("Games " GAMESHUB_VERSION)),
              "translation: and ends with --version's spelling, untranslated");

        GameView* view = hub.findChild<GameView*>();
        check(view != nullptr && !startedSave(view).isEmpty(),
              "translation: the game has something worth saving");
        QAction* back = hub.findChild<QAction*>(QStringLiteral("backAction"));
        check(back != nullptr, "translation: there is a way back to the menu");
        if (back != nullptr)
            back->trigger();
        pump(20);
    }
    QCoreApplication::removeTranslator(&marker);

    const QSettings s;
    check(s.contains(geometryKey), "translation: returning to the menu wrote window/geometry");
    check(s.contains(saveKey), "translation: and the game's position under saved/<id>");
    QStringList marked;
    for (const QString& key : s.allKeys())
        if (key.contains(MarkingTranslator::mark()))
            marked << key;
    if (!marked.isEmpty())
        std::printf("      translated keys: %s\n", qPrintable(marked.join(QStringLiteral(", "))));
    check(marked.isEmpty(), "translation: no settings key carries a translated word");

    // Nothing left behind: a stored Solitaire save would be resumed by the next
    // hub that opens the game.
    {
        QSettings clean;
        clean.remove(geometryKey);
        clean.remove(saveKey);
    }
    forgetMarkedKeys();
}

// Writes the corpus above. Run deliberately, and commit what it produces.
int writeSaveCorpus()
{
    QDir().mkpath(corpusDir());
    HubWindow probe;
    int written = 0;
    QStringList without;
    for (const QString& name : probe.gameNames()) {
        HubWindow one;
        one.openGameNamed(name);
        one.show();
        pump(40);
        GameView* view = one.findChild<GameView*>();
        const QByteArray state = view == nullptr ? QByteArray() : startedSave(view);
        if (state.isEmpty()) {
            without << name; // Pinball and Snake keep nothing
            continue;
        }
        QFile out(QDir(corpusDir()).filePath(name + QStringLiteral(".bin")));
        if (!out.open(QIODevice::WriteOnly)) {
            std::printf("  could not write %s\n", qPrintable(out.fileName()));
            return 1;
        }
        out.write(state);
        std::printf("  %-12s %lld bytes\n", qPrintable(name), qint64(state.size()));
        ++written;
    }
    std::printf("\n  %d saves written to %s\n", written, qPrintable(corpusDir()));
    if (!without.isEmpty())
        std::printf("  no save offered by: %s\n", qPrintable(without.join(QStringLiteral(", "))));
    return 0;
}

// The deal every game is fuzzed from; see fuzzSavedGames.
constexpr unsigned kFuzzDealSeed = 1;

void fuzzSavedGames(int rounds)
{
    std::printf("\n      saved-game parsers under mutation (GHUB-0052)\n");

    std::mt19937 rng(20260828u);
    HubWindow probe;
    QStringList halfLoaded;
    QStringList inconsistent;
    QStringList unplayable;
    QStringList fuzzed;
    int gamesFuzzed = 0;
    int gamesWithoutASave = 0;
    int totalMutants = 0;
    int totalAccepted = 0;

    for (const QString& name : probe.gameNames()) {
        // Every game from one pinned deal. On a random one the blind driver
        // below cannot find a move in about one FreeCell deal and one Mahjong
        // Solitaire board in twenty-five, and the check further down then
        // named a game "could not start" at random. Seed 1 starts all of them.
        pinDealSeed(kFuzzDealSeed);
        HubWindow one;
        one.openGameNamed(name);
        one.show();
        pump(40);
        GameView* view = one.findChild<GameView*>();
        if (view == nullptr)
            continue;

        // The clock stays frozen for the whole block, so the unchanged-on-
        // refusal check below cannot fail for reasons that have nothing to do
        // with parsing. The first run of this block fuzzed three games and
        // skipped eleven, which looked like coverage and was not.
        QByteArray seed = startedSave(view);
        if (seed.isEmpty()) {
            ++gamesWithoutASave;
            unplayable << name;
            continue;
        }
        ++gamesFuzzed;
        fuzzed << name;

        int accepted = 0;
        int renders = 0;
        for (int round = 0; round < rounds; ++round) {
            const QByteArray mutant = mutateBlob(seed, rng, int(rng() % 7));
            view->deactivate();
            const QByteArray before = view->saveState();

            const bool taken = view->restoreState(mutant);
            ++totalMutants;
            view->deactivate();
            const QByteArray after = view->saveState();

            if (!taken) {
                if (after != before && !halfLoaded.contains(name))
                    halfLoaded << name;
            } else {
                ++accepted;
                // An accepted position must be one the game can hand back and
                // take again. An empty answer is legitimate: the mutant landed
                // on a finished game, which is "nothing worth keeping".
                if (!after.isEmpty() && !view->restoreState(after)
                    && !inconsistent.contains(name))
                    inconsistent << name;
                // Painting is where a position that parses but is not really
                // legal tends to go out of range. Bounded, because a render is
                // far dearer than a parse and this block also runs under ASan.
                if (renders < 25) {
                    ++renders;
                    QPixmap canvas(view->size());
                    canvas.fill(Qt::black);
                    view->render(&canvas);
                }
            }

            // Back to a known position for the next mutant.
            view->deactivate();
            if (!view->restoreState(seed) && !inconsistent.contains(name))
                inconsistent << name;
        }
        totalAccepted += accepted;
        std::printf("      %-12s %4d mutants, %4d refused, %4d taken\n", qPrintable(name),
                    rounds, rounds - accepted, accepted);
    }
    unpinDealSeed();

    std::printf("      %d games with a save fuzzed, %d with nothing to save, %d mutants\n",
                gamesFuzzed, gamesWithoutASave, totalMutants);
    if (!unplayable.isEmpty())
        std::printf("      NO SAVE TO FUZZ (nudgeIntoPlay could not start them): %s\n",
                    qPrintable(unplayable.join(QStringLiteral(", "))));

    if (!halfLoaded.isEmpty())
        std::printf("      HALF-LOADED ON REFUSAL: %s\n",
                    qPrintable(halfLoaded.join(QStringLiteral(", "))));
    if (!inconsistent.isEmpty())
        std::printf("      WOULD NOT RELOAD ITS OWN SAVE: %s\n",
                    qPrintable(inconsistent.join(QStringLiteral(", "))));

    check(gamesFuzzed > 0, "at least one game offers a save to fuzz");
    // Which games offer no save is known: the list in tests.md. Any
    // other game that nudgeIntoPlay cannot start is a hole in the fuzz, which one
    // game fuzzed used to hide (GHUB-0342, tests-22).
    {
        QStringList expected { QStringLiteral("Snake"), QStringLiteral("Pinball"),
                               QStringLiteral("Hold the Line"), QStringLiteral("Canopy Chase"), QStringLiteral("Ruin Runner"),
                               QStringLiteral("Ruin Runner Lanes") };
        QStringList got = unplayable;
        expected.sort();
        got.sort();
        check(got == expected, "the games with no save to fuzz are exactly the ones that offer none");
        QStringList noCorpus;
        for (const QString& name : fuzzed)
            if (!QFile::exists(corpusDir() + QLatin1Char('/') + name + QStringLiteral(".bin")))
                noCorpus << name;
        if (!noCorpus.isEmpty())
            std::printf("      NO CORPUS FILE: %s\n", qPrintable(noCorpus.join(QStringLiteral(", "))));
        check(noCorpus.isEmpty(), "every game that saves has a file in the saved-games corpus");
    }
    check(halfLoaded.isEmpty(), "a refused save leaves the game exactly as it was");
    check(inconsistent.isEmpty(), "an accepted save is one the game can store and load again");
    // Reported rather than asserted: how many mutants a parser accepts is a
    // property of what the format happens to encode, not of this code. A bit
    // flipped inside a card's rank is usually still a legal position.
    std::printf("      %d of %d mutants were accepted as playable positions\n", totalAccepted,
                totalMutants);
}

// ---- the turn light (GHUB-0063) ----
//
// The games with turns, built one way so each block below covers all of
// them rather than whichever one happened to be convenient.
struct LitGame {
    QString name;
    std::function<GameView*()> make;
    // Whether YOU are the seat lit the moment the game opens. Canasta deals to
    // whichever seat its engine picks, so it is the one that cannot say.
    bool youOpen;
};

std::vector<LitGame> litGames()
{
    return {
        { QStringLiteral("chess"), [] { return static_cast<GameView*>(new ChessView); }, true },
        { QStringLiteral("draughts"), [] { return static_cast<GameView*>(new DraughtsView); }, true },
        { QStringLiteral("reversi"), [] { return static_cast<GameView*>(new ReversiView); }, true },
        { QStringLiteral("noughts"), [] { return static_cast<GameView*>(new NoughtsView); }, true },
        { QStringLiteral("hearts"), [] { return static_cast<GameView*>(new HeartsView); }, true },
        { QStringLiteral("canasta"), [] { return static_cast<GameView*>(new CanastaView); }, false },
        { QStringLiteral("mahjong"), [] { return static_cast<GameView*>(new MahjongTableView); }, true },
    };
}

// Reversi is the subject wherever one game has to stand for the board games:
// its move is the cheapest to make, its engine answers fastest, and it takes a
// human move by a single click, so nudgeIntoPlay reaches it in one pass.
// Returns the seat that was lit before the move, or -1 if the nudge failed to
// move the game on -- which the caller reports rather than passing over.
int nudgeOneTurn(GameView* view)
{
    const int before = view->turnLight().seat;
    nudgeIntoPlay(view);
    return view->turnLight().seat == before ? -1 : before;
}

// Pump until the cross-fade has actually moved, and say whether it did.
// A fixed pump asserts that a 16 ms tick lands inside the window chosen for
// it, which is a property of the machine rather than of this code -- the rule
// the three red Windows runs taught. The deadline is half a fade, so a light
// caught this way is always still short of full.
bool tickTurnLight(GameView* view)
{
    const TurnLight before = view->turnLight();
    QDeadlineTimer deadline(Theme::kTurnLightFadeMs / 2);
    while (!deadline.hasExpired()) {
        QCoreApplication::processEvents(QEventLoop::AllEvents, 5);
        const TurnLight now = view->turnLight();
        if (now.level != before.level || now.leavingLevel != before.leavingLevel)
            return true;
    }
    return false;
}

// ---- boardsTakeTheKeyboard (GHUB-0168) ----
//
// The four board games are playable without a mouse. Three things have to hold
// and the first is the one everything else rests on: a view whose focus policy
// is Qt::NoFocus never sees a key at all, however well its keyPressEvent is
// written. HubWindow::openGame has been calling setFocus() on every view for
// months, and on ten of them it did nothing.
//
// ---- cursorWaitsForTheKeys (GHUB-0219) ----
//
// The keyboard cursor is drawn only once a key has been pressed, and a click
// hides it again: someone playing with the mouse sees no frame at all. Every
// game with a keyboard cursor but Sudoku, whose cell highlight is also where
// a click puts the next digit.
void cursorWaitsForTheKeys()
{
    ChessView chess;
    ReversiView reversi;
    DraughtsView draughts;
    MinesweeperView mines;
    KlondikeView klondike;
    SpiderView spider;
    FreeCellView freecell;
    PyramidView pyramid;
    HeartsView hearts;
    CanastaView canasta;
    NoughtsView noughts;
    MahjongView mahjong;
    const std::pair<GameView*, const char*> games[] = {
        { &chess, "chess" },         { &reversi, "reversi" }, { &draughts, "draughts" },
        { &mines, "minesweeper" },   { &klondike, "klondike" }, { &spider, "spider" },
        { &freecell, "freecell" },   { &pyramid, "pyramid" }, { &hearts, "hearts" },
        { &canasta, "canasta" },     { &noughts, "noughts" }, { &mahjong, "mahjong" },
    };
    for (const auto& [view, name] : games) {
        const QString game = QString::fromUtf8(name);
        view->resize(1000, 740);
        // Checked (tests-24): a view still animating can show no cursor for
        // that reason alone, and the checks below would pass over it.
        check(settle(view, 10000),
              qPrintable(QStringLiteral("%1: a game just opened comes to rest").arg(game)));
        check(!view->keyboardCursorShown(),
              qPrintable(QStringLiteral("%1: a game just opened shows no cursor").arg(game)));
        const QImage before = renderOf(view);
        // F12 moves nothing in any game, so the cursor is the only change.
        pressKey(view, Qt::Key_F12);
        check(view->keyboardCursorShown() && renderOf(view) != before,
              qPrintable(QStringLiteral("%1: a key press brings the cursor up").arg(game)));
        clickAt(view, QPointF(2.0, 2.0), Qt::LeftButton);
        check(!view->keyboardCursorShown(),
              qPrintable(QStringLiteral("%1: a click puts it away again").arg(game)));
    }
}

// ---- cardCursorLeavesTheCardAlone (GHUB-0218) ----
//
// On a card the cursor is an outline outside its edge: the corner index is
// how a card is read, and the cell cursor's band used to cover it.
void cardCursorLeavesTheCardAlone()
{
    const QRectF card(40, 40, 120, 170);
    const auto paintAlone = [&card](bool legible) {
        QImage canvas(240, 260, QImage::Format_ARGB32);
        canvas.fill(Qt::transparent);
        QPainter p(&canvas);
        Theme::paintCardCursor(p, card, legible);
        p.end();
        return canvas;
    };
    for (const bool legible : { false, true }) {
        const QImage drawn = paintAlone(legible);
        // The card as CardArt paints it, rounded corners and all: the outline
        // follows those corners, so it crosses the bare square corners of the
        // rectangle, where there is no card to cover.
        QPainterPath face;
        const double corner = std::max(2.0, card.width() * 0.075);
        face.addRoundedRect(card, corner, corner);
        int inside = 0;
        for (int y = int(card.top()); y < int(card.bottom()); ++y)
            for (int x = int(card.left()); x < int(card.right()); ++x)
                if (face.contains(QPointF(x + 0.5, y + 0.5)) && qAlpha(drawn.pixel(x, y)) != 0)
                    ++inside;
        check(inside == 0, legible ? "card cursor: in large play nothing lands on the card"
                                   : "card cursor: nothing lands on the card");
        // Just past the gap, level with the middle of the card's left edge.
        int outside = 0;
        for (int x = int(card.left()) - 12; x < int(card.left()); ++x)
            outside = std::max(outside, qAlpha(drawn.pixel(x, int(card.center().y()))));
        check(outside > 200, legible ? "card cursor: in large play it shows beside the card"
                                     : "card cursor: it shows beside the card");
    }
    check(paintAlone(false) != paintAlone(true), "card cursor: large play draws it bolder");
}

// NOT covered here: what the cursor LOOKS like. A gold band of the right width
// is a painting question, and the shot harness is what answers it --
// `--shot --game chess` with and without `--legible`.
void boardsTakeTheKeyboard()
{
    // 1. The focus policy, on every view that now claims keyboard play.
    {
        ChessProbe chess;
        ReversiProbe reversi;
        DraughtsProbe draughts;
        MinesweeperProbe mines;
        SudokuView sudoku;
        KlondikeView klondike;
        SpiderView spider;
        FreeCellView freecell;
        PyramidView pyramid;
        HeartsView hearts;
        CanastaView canasta;
        NoughtsView noughts;
        MahjongView mahjong;
        const std::pair<GameView*, const char*> boards[] = {
            { &chess, "chess" },     { &reversi, "reversi" }, { &draughts, "draughts" },
            { &mines, "minesweeper" }, { &sudoku, "sudoku" }, { &klondike, "klondike" },
            { &spider, "spider" },   { &freecell, "freecell" }, { &pyramid, "pyramid" },
            { &hearts, "hearts" },     { &canasta, "canasta" }, { &noughts, "noughts" },
            { &mahjong, "mahjong" },
        };
        for (const auto& [view, name] : boards)
            check(view->focusPolicy() == Qt::StrongFocus,
                  qPrintable(QStringLiteral("%1: takes keyboard focus, so setFocus() reaches it")
                                 .arg(QString::fromUtf8(name))));
    }

    // 2. Arrows move the cursor by one cell and stop at the edge. Asserted on
    // the cursor itself rather than on the pixels: a painted cursor is a
    // property of the theme, a clamped index is a property of this code.
    {
        ReversiProbe reversi;
        reversi.resize(600, 600);
        reversi.show();
        pump(20);

        const QPoint start = reversi.cursorCell();
        pressKey(&reversi, Qt::Key_Right);
        check(reversi.cursorCell() == start + QPoint(1, 0),
              "reversi: Right moves the cursor one column");
        pressKey(&reversi, Qt::Key_Down);
        check(reversi.cursorCell() == start + QPoint(1, 1),
              "reversi: Down moves it one row");

        // Twelve presses against an eight-wide board: the clamp is what stops
        // the cursor walking off the edge, and a wrap would show up here too.
        for (int i = 0; i < 12; ++i)
            pressKey(&reversi, Qt::Key_Left);
        check(reversi.cursorCell().x() == 0, "reversi: and Left stops at the first column");
        for (int i = 0; i < 12; ++i)
            pressKey(&reversi, Qt::Key_Up);
        check(reversi.cursorCell().y() == 0, "reversi: and Up stops at the first row");
    }

    const auto undoAction = [](GameView& view) -> QAction* {
        for (QAction* a : view.gameActions())
            if (a->text() == QStringLiteral("Undo"))
                return a;
        return nullptr;
    };

    // 3. Space plays. Undo turning from disabled to enabled is the observable:
    // it is set by the one path a human move takes, so nothing else can move it.
    {
        ReversiProbe reversi;
        reversi.resize(600, 600);
        reversi.show();
        pump(20);
        QAction* undo = undoAction(reversi);
        check(undo != nullptr && !undo->isEnabled(), "reversi: nothing to undo before a move");
        // The cursor opens on one of Black's four legal openings, so Space
        // plays without the test steering it there first.
        pressKey(&reversi, Qt::Key_Space);
        check(undo != nullptr && undo->isEnabled(), "reversi: Space plays the cell under the cursor");
    }

    {
        ChessProbe chess;
        chess.resize(600, 680);
        chess.show();
        pump(20);
        QAction* undo = undoAction(chess);
        check(undo != nullptr && !undo->isEnabled(), "chess: nothing to undo before a move");
        // The cursor opens on e2. Space lifts the pawn, two presses of Up put
        // the cursor on e4, and Space puts it down: 1. e4, played on the
        // keyboard alone.
        pressKey(&chess, Qt::Key_Space);
        pressKey(&chess, Qt::Key_Up);
        pressKey(&chess, Qt::Key_Up);
        pressKey(&chess, Qt::Key_Space);
        check(undo != nullptr && undo->isEnabled(),
              "chess: Space lifts a piece and Space puts it down");
    }

    {
        DraughtsProbe draughts;
        draughts.resize(600, 640);
        draughts.show();
        pump(20);
        QAction* undo = undoAction(draughts);
        check(undo != nullptr && !undo->isEnabled(), "draughts: nothing to undo before a move");
        // The cursor opens on a red man at row 5. Red moves up the board, so
        // Up then Right is its one diagonal.
        pressKey(&draughts, Qt::Key_Space);
        pressKey(&draughts, Qt::Key_Up);
        pressKey(&draughts, Qt::Key_Right);
        pressKey(&draughts, Qt::Key_Space);
        check(undo != nullptr && undo->isEnabled(),
              "draughts: Space lifts a piece and Space puts it down");
    }

    // Escape puts a lifted piece back down. Without it the keyboard can pick a
    // piece up and has no way to change its mind that does not move something.
    {
        ChessProbe chess;
        chess.resize(600, 680);
        chess.show();
        pump(20);
        QAction* undo = undoAction(chess);
        pressKey(&chess, Qt::Key_Space);     // lift the e2 pawn
        pressKey(&chess, Qt::Key_Escape);    // put it back
        pressKey(&chess, Qt::Key_Up);
        pressKey(&chess, Qt::Key_Up);
        pressKey(&chess, Qt::Key_Space);     // e4 is now an empty square, not a destination
        check(undo != nullptr && !undo->isEnabled(),
              "chess: Escape puts a lifted piece back down");
    }

    // Minesweeper digs with Space and flags with F. Flagging needs its own key
    // because the mouse flags with the right button, and a field you can dig
    // but not flag is not playable.
    {
        MinesweeperProbe mines;
        mines.resize(700, 640);
        mines.show();
        pump(20);

        QString status;
        QObject::connect(&mines, &GameView::statusChanged,
                         [&status](const QString& s) { status = s; });

        // An arrow first, for a baseline: the status line is emitted by
        // refresh(), and nothing has called it since this connection was made.
        // The cursor is not in the sentence, so moving it cannot change it.
        pressKey(&mines, Qt::Key_Right);
        const QString atRest = status;
        check(!atRest.isEmpty(), "minesweeper: the field says where it stands");

        // The mine count rather than a number written here: the level is
        // whatever the stored preference says, so Beginner's 10 and Expert's 99
        // are both correct and neither can be asserted.
        pressKey(&mines, Qt::Key_F);
        check(status != atRest, "minesweeper: F flags the cell under the cursor");
        pressKey(&mines, Qt::Key_F);
        check(status == atRest, "minesweeper: and F again takes the flag back");

        pressKey(&mines, Qt::Key_Space);
        check(status.contains(QStringLiteral("Digging")),
              "minesweeper: Space digs, which starts the clock");
    }

    // 4. The card games take the same scheme (owner's call, 2026-09-21): the
    // cursor steps between piles and along a column, Space lifts and Space
    // drops. Klondike first. The table is BUILT rather than dealt -- a black
    // king alone in the first column, a red queen alone in the second, the
    // rest of the pack face down in the stock -- so every move below has one
    // known answer. Written as a version-1 save, which is also the check that
    // a save from before the cursor still loads.
    {
        const Card king { Suit::Spades, kKing, true };
        const Card queen { Suit::Hearts, kQueen, true };
        std::vector<Card> stock;
        for (Card c : makeDeck()) {
            if (c == king || c == queen)
                continue;
            c.faceUp = false;
            stock.push_back(c);
        }
        QByteArray blob;
        QDataStream out(&blob, QIODevice::WriteOnly);
        out.setVersion(QDataStream::Qt_6_0);
        out << quint32(1) << qint32(1) << qint32(0);
        cardcodec::writePile(out, stock);
        cardcodec::writePile(out, {});
        for (int f = 0; f < 4; ++f)
            cardcodec::writePile(out, {});
        cardcodec::writePile(out, { king });
        cardcodec::writePile(out, { queen });
        for (int col = 2; col < 7; ++col)
            cardcodec::writePile(out, {});

        SolitairePaintProbe<KlondikeView> klondike;
        klondike.resize(820, 620);
        klondike.show();
        pump(20);
        check(klondike.restoreState(blob), "klondike: a hand-built table loads");

        // Click to move (GHUB-0069), before the keyboard checks below, which
        // start again from the same table. A click lands where the cursor is
        // drawn: just inside the top of its rect is the card under it, and the
        // middle of a held run's rect is the pile it would land on. The left
        // edge of the window is felt in all three games.
        {
            QAction* clickUndo = undoAction(klondike);
            const auto clickCursor = [&klondike](bool top) {
                const QRectF r = klondike.cursorRect();
                clickAt(&klondike, top ? QPointF(r.center().x(), r.top() + 4) : r.center(),
                        Qt::LeftButton);
            };
            const QPointF stockAt = klondike.cursorRect().center(); // the cursor opens there
            clickAt(&klondike, stockAt, Qt::LeftButton);
            const QByteArray oneDraw = klondike.saveState();
            clickAt(&klondike, stockAt, Qt::LeftButton);
            const QByteArray twoDraws = klondike.saveState();
            check(klondike.restoreState(blob), "klondike stock double-click: the table resets");
            doubleClickAt(&klondike, stockAt);
            check(twoDraws != oneDraw && klondike.saveState() == twoDraws,
                  "GHUB-0478 klondike: a stock double-click deals as two stock presses");
            check(klondike.restoreState(blob), "klondike refused double-click: the table resets");
            pressKey(&klondike, Qt::Key_Down);
            checkRefusedDoubleClick(klondike, clickUndo,
                                    "klondike: a refused double-click repaints the king in place");

            pressKey(&klondike, Qt::Key_Down);
            pressKey(&klondike, Qt::Key_Right);
            clickCursor(true);
            check(klondike.holdingARun(), "klondike: a click picks the queen up");
            clickCursor(false);
            check(!klondike.holdingARun() && clickUndo != nullptr && !clickUndo->isEnabled(),
                  "klondike: a click on its own pile puts it back, and is not a move");
            clickCursor(true);
            pressKey(&klondike, Qt::Key_Right);
            clickCursor(false);
            check(klondike.holdingARun(), "klondike: a click on a pile that refuses it keeps it in hand");
            clickAt(&klondike, QPointF(2, klondike.height() / 2.0), Qt::LeftButton);
            check(!klondike.holdingARun() && clickUndo != nullptr && !clickUndo->isEnabled(),
                  "klondike: a click on the felt puts it back");
            pressKey(&klondike, Qt::Key_Left);
            clickCursor(true);
            pressKey(&klondike, Qt::Key_Left);
            clickCursor(false);
            check(!klondike.holdingARun() && clickUndo != nullptr && clickUndo->isEnabled()
                      && klondike.cursorSpot() == QPoint(0, 1),
                  "klondike: a click on a pile that takes it puts it down");
            check(klondike.restoreState(blob) && clickUndo != nullptr && !clickUndo->isEnabled(),
                  "klondike: the table starts again for the stock");
            pressKey(&klondike, Qt::Key_Down);
            pressKey(&klondike, Qt::Key_Right);
            clickCursor(true);
            check(klondike.holdingARun(), "klondike: the queen is in hand again");
            clickAt(&klondike, stockAt, Qt::LeftButton);
            check(!klondike.holdingARun() && clickUndo != nullptr && clickUndo->isEnabled(),
                  "klondike: a click on the stock puts it back and deals");
            // A double-click's first click picks the card up, so the double-
            // click has to put it back before it looks. If it does not, the
            // pile's top is the hidden card under the ace, nothing goes home,
            // and the ace stays in hand.
            {
                const Card ace { Suit::Diamonds, kAce, true };
                const Card under { Suit::Clubs, 2, false };
                std::vector<Card> rest;
                for (Card c : makeDeck()) {
                    if (c == ace || c == under)
                        continue;
                    c.faceUp = false;
                    rest.push_back(c);
                }
                QByteArray home;
                QDataStream o(&home, QIODevice::WriteOnly);
                o.setVersion(QDataStream::Qt_6_0);
                o << quint32(1) << qint32(1) << qint32(0);
                cardcodec::writePile(o, rest);
                cardcodec::writePile(o, {});
                for (int f = 0; f < 4; ++f)
                    cardcodec::writePile(o, {});
                cardcodec::writePile(o, { under, ace });
                for (int col = 1; col < 7; ++col)
                    cardcodec::writePile(o, {});
                check(klondike.restoreState(home), "klondike: a lone ace over a hidden card loads");
                pressKey(&klondike, Qt::Key_Down);
                const QRectF r = klondike.cursorRect();
                doubleClickAt(&klondike, QPointF(r.center().x(), r.top() + 4));
                check(undoAction(klondike)->isEnabled(), "foundation double click enables undo");
                check(!klondike.holdingARun() && klondike.flightsInTheAir() > 0,
                      "klondike: a double-click sends the ace home, and nothing is left in hand");
            }
            check(klondike.restoreState(blob), "klondike: and the table starts again for the keys");
        }

        check(klondike.cursorSpot() == QPoint(0, -1),
              "klondike: a save from before the cursor opens it on the stock");
        QAction* undo = undoAction(klondike);

        pressKey(&klondike, Qt::Key_Down);
        check(klondike.cursorSpot() == QPoint(0, 0), "klondike: Down goes to the column below");
        pressKey(&klondike, Qt::Key_Right);
        check(klondike.cursorSpot() == QPoint(1, 0), "klondike: Right steps to the next column");

        pressKey(&klondike, Qt::Key_Space);
        check(klondike.holdingARun(), "klondike: Space lifts the card under the cursor");
        pressKey(&klondike, Qt::Key_Right);
        pressKey(&klondike, Qt::Key_Space);
        check(klondike.holdingARun(),
              "klondike: a queen dropped on an empty column stays in hand");
        pressKey(&klondike, Qt::Key_Escape);
        check(!klondike.holdingARun(), "klondike: Escape puts a lifted card back");
        check(undo != nullptr && !undo->isEnabled(), "klondike: and putting it back is not a move");

        pressKey(&klondike, Qt::Key_Left);
        pressKey(&klondike, Qt::Key_Space);
        pressKey(&klondike, Qt::Key_Left);
        pressKey(&klondike, Qt::Key_Space);
        check(!klondike.holdingARun() && undo != nullptr && undo->isEnabled(),
              "klondike: Space lifts the queen and Space drops it on the king");
        check(klondike.cursorSpot() == QPoint(0, 1),
              "klondike: and the cursor lands on the card it dropped");

        const QByteArray saved = klondike.saveState();
        KlondikeView resumed;
        check(resumed.restoreState(saved) && resumed.cursorSpot() == QPoint(0, 1),
              "klondike: the cursor is in the save");

        // Up climbs the face-up run, then leaves the column for the top row.
        pressKey(&klondike, Qt::Key_Up);
        check(klondike.cursorSpot() == QPoint(0, 0), "klondike: Up climbs to the king");
        pressKey(&klondike, Qt::Key_Up);
        check(klondike.cursorSpot() == QPoint(0, -1), "klondike: and Up again reaches the stock");
        const QByteArray beforeDeal = klondike.saveState();
        pressKey(&klondike, Qt::Key_Space);
        check(klondike.saveState() != beforeDeal, "klondike: Space on the stock deals");
    }

    // Spider, the same way: a one-suit table with a six alone in the first
    // column, a five-four run in the second and a nine in the third. The run
    // can go on the six and not on the nine.
    {
        std::vector<Card> deck = makeDeck(2, 1);
        const auto take = [&deck](int rank) {
            const auto it = std::find_if(deck.begin(), deck.end(),
                                         [rank](const Card& c) { return c.rank == rank; });
            Card c = *it;
            deck.erase(it);
            c.faceUp = true;
            return c;
        };
        const Card six = take(6);
        const Card five = take(5);
        const Card four = take(4);
        const Card nine = take(9);
        for (Card& c : deck)
            c.faceUp = false;

        QByteArray blob;
        QDataStream out(&blob, QIODevice::WriteOnly);
        out.setVersion(QDataStream::Qt_6_0);
        out << quint32(1) << qint32(1) << qint32(0) << qint32(0);
        cardcodec::writePile(out, { six });
        cardcodec::writePile(out, { five, four });
        cardcodec::writePile(out, { nine });
        for (int col = 3; col < SpiderView::kColumns; ++col)
            cardcodec::writePile(out, {});
        cardcodec::writePile(out, deck);

        SolitairePaintProbe<SpiderView> spider;
        spider.resize(900, 640);
        spider.show();
        pump(20);
        check(spider.restoreState(blob), "spider: a hand-built table loads");

        // Click to move (GHUB-0069), as Klondike's above.
        {
            QAction* clickUndo = undoAction(spider);
            const auto clickCursor = [&spider](bool top) {
                const QRectF r = spider.cursorRect();
                clickAt(&spider, top ? QPointF(r.center().x(), r.top() + 4) : r.center(),
                        Qt::LeftButton);
            };
            pressKey(&spider, Qt::Key_Right);
            pressKey(&spider, Qt::Key_Up);
            clickCursor(true);
            check(spider.holdingARun(), "spider: a click picks the five-four up");
            clickCursor(false);
            check(!spider.holdingARun() && clickUndo != nullptr && !clickUndo->isEnabled(),
                  "spider: a click on its own column puts it back, and is not a move");
            pressKey(&spider, Qt::Key_Up);
            clickCursor(true);
            pressKey(&spider, Qt::Key_Right);
            clickCursor(false);
            check(spider.holdingARun(), "spider: a click on a column that refuses it keeps it in hand");
            clickAt(&spider, QPointF(2, spider.height() / 2.0), Qt::LeftButton);
            check(!spider.holdingARun() && clickUndo != nullptr && !clickUndo->isEnabled(),
                  "spider: a click on the felt puts it back");
            pressKey(&spider, Qt::Key_Left);
            pressKey(&spider, Qt::Key_Up);
            clickCursor(true);
            pressKey(&spider, Qt::Key_Left);
            clickCursor(false);
            check(!spider.holdingARun() && clickUndo != nullptr && clickUndo->isEnabled()
                      && spider.cursorSpot() == QPoint(0, 1),
                  "spider: a click on a column that takes it puts it down");
            // Spider refuses a deal over an empty column, and this table has
            // seven, so the refusal's words are what say a deal was asked for.
            check(spider.restoreState(blob), "spider: the table starts again for the stock");
            for (int i = 0; i < SpiderView::kColumns; ++i)
                pressKey(&spider, Qt::Key_Right);
            const QPointF stock = spider.cursorRect().center();
            for (int i = 1; i < SpiderView::kColumns; ++i)
                pressKey(&spider, Qt::Key_Left);
            pressKey(&spider, Qt::Key_Up);
            clickCursor(true);
            check(spider.holdingARun(), "spider: the five-four is in hand again");
            drain();
            const int heldPaints = spider.paints;
            clickAt(&spider, stock, Qt::LeftButton);
            drain();
            check(spider.paints > heldPaints, "spider repaints a refused row");
            check(!clickUndo->isEnabled(), "refused row clears provisional undo");
            check(!spider.holdingARun()
                      && spider.lastStatus().contains(QStringLiteral("Fill every empty column")),
                  "spider: a click on the stock puts it back and deals");
            check(spider.restoreState(blob), "spider: and the table starts again for the keys");
        }

        check(spider.cursorSpot() == QPoint(0, 0),
              "spider: a save from before the cursor opens it on the first column");
        QAction* undo = undoAction(spider);

        pressKey(&spider, Qt::Key_Right);
        check(spider.cursorSpot() == QPoint(1, 1), "spider: Right lands on the next column's top card");
        pressKey(&spider, Qt::Key_Up);
        check(spider.cursorSpot() == QPoint(1, 0), "spider: Up climbs to the start of the run");
        pressKey(&spider, Qt::Key_Up);
        check(spider.cursorSpot() == QPoint(1, 0),
              "spider: and no further, since nothing above it comes away");

        pressKey(&spider, Qt::Key_Space);
        check(spider.holdingARun(), "spider: Space lifts the run under the cursor");
        pressKey(&spider, Qt::Key_Right);
        pressKey(&spider, Qt::Key_Space);
        check(spider.holdingARun(), "spider: a five dropped on a nine stays in hand");
        pressKey(&spider, Qt::Key_Left);
        pressKey(&spider, Qt::Key_Space);
        check(!spider.holdingARun() && undo != nullptr && !undo->isEnabled(),
              "spider: dropping it back where it came from puts it back");

        pressKey(&spider, Qt::Key_Up);
        pressKey(&spider, Qt::Key_Space);
        pressKey(&spider, Qt::Key_Left);
        pressKey(&spider, Qt::Key_Space);
        check(!spider.holdingARun() && undo != nullptr && undo->isEnabled(),
              "spider: Space lifts the run and Space drops it on the six");
        check(spider.cursorSpot() == QPoint(0, 1),
              "spider: and the cursor lands on the first card it dropped");

        const QByteArray saved = spider.saveState();
        SpiderView resumed;
        check(resumed.restoreState(saved) && resumed.cursorSpot() == QPoint(0, 1),
              "spider: the cursor is in the save");

        for (int i = 0; i < 12; ++i)
            pressKey(&spider, Qt::Key_Right);
        check(spider.cursorSpot() == QPoint(SpiderView::kColumns, -1),
              "spider: Right past the last column reaches the stock, and stops there");
        pressKey(&spider, Qt::Key_Escape);
        check(!spider.holdingARun(), "spider: Escape with nothing in hand does nothing");
    }

    // FreeCell, the same way, with its cells and foundations as the top row.
    // The first column ends in a nine-eight run under a king, the second is a
    // black ten and the third a red one, so the run can go on the second and
    // not on the third. The rest of the pack fills the other columns, since a
    // FreeCell save must hold all 52.
    {
        std::vector<Card> deck = makeDeck(1, 4);
        const auto take = [&deck](int rank, Suit suit) {
            const auto it = std::find_if(deck.begin(), deck.end(), [rank, suit](const Card& c) {
                return c.rank == rank && c.suit == suit;
            });
            Card c = *it;
            deck.erase(it);
            return c;
        };
        std::array<std::vector<Card>, FreeCellView::kColumns> columns;
        columns[0] = { take(kKing, Suit::Spades), take(9, Suit::Hearts), take(8, Suit::Spades) };
        columns[1] = { take(10, Suit::Clubs) };
        columns[2] = { take(10, Suit::Hearts) };
        for (std::size_t i = 0; i < deck.size(); ++i)
            columns[3 + i % 5].push_back(deck[i]);
        for (auto& column : columns)
            for (Card& c : column)
                c.faceUp = true;

        QByteArray blob;
        QDataStream out(&blob, QIODevice::WriteOnly);
        out.setVersion(QDataStream::Qt_6_0);
        out << quint32(1) << qint32(0);
        for (const auto& column : columns)
            cardcodec::writePile(out, column);
        for (int i = 0; i < FreeCellView::kCells + 4; ++i)
            cardcodec::writePile(out, {}); // the cells, then the foundations

        SolitairePaintProbe<FreeCellView> freecell;
        freecell.resize(900, 640);
        freecell.show();
        pump(20);
        check(freecell.restoreState(blob), "freecell: a hand-built table loads");
        checkRefusedDoubleClick(freecell, undoAction(freecell),
                                "GHUB-0479 freecell: a refused double-click repaints the eight in place");
        check(freecell.restoreState(blob), "freecell: the table resets for click-to-move checks");

        // Click to move (GHUB-0069), as Klondike's above.
        {
            QAction* clickUndo = undoAction(freecell);
            const auto clickCursor = [&freecell](bool top) {
                const QRectF r = freecell.cursorRect();
                clickAt(&freecell, top ? QPointF(r.center().x(), r.top() + 4) : r.center(),
                        Qt::LeftButton);
            };
            pressKey(&freecell, Qt::Key_Up);
            check(freecell.cursorSpot() == QPoint(0, 1), "freecell: the cursor starts on the nine");
            clickCursor(true);
            check(freecell.holdingARun(), "freecell: a click picks the nine-eight up");
            clickCursor(false);
            check(!freecell.holdingARun() && clickUndo != nullptr && !clickUndo->isEnabled(),
                  "freecell: a click on its own column puts it back, and is not a move");
            pressKey(&freecell, Qt::Key_Up);
            pressKey(&freecell, Qt::Key_Up);
            pressKey(&freecell, Qt::Key_Down);
            pressKey(&freecell, Qt::Key_Up);
            clickCursor(true);
            pressKey(&freecell, Qt::Key_Right);
            pressKey(&freecell, Qt::Key_Right);
            clickCursor(false);
            check(freecell.holdingARun(), "freecell: a click on a column that refuses it keeps it in hand");
            clickAt(&freecell, QPointF(2, freecell.height() / 2.0), Qt::LeftButton);
            check(!freecell.holdingARun() && clickUndo != nullptr && !clickUndo->isEnabled(),
                  "freecell: a click on the felt puts it back");
            pressKey(&freecell, Qt::Key_Left);
            pressKey(&freecell, Qt::Key_Left);
            pressKey(&freecell, Qt::Key_Up);
            pressKey(&freecell, Qt::Key_Up);
            pressKey(&freecell, Qt::Key_Down);
            pressKey(&freecell, Qt::Key_Up);
            clickCursor(true);
            pressKey(&freecell, Qt::Key_Right);
            clickCursor(false);
            check(!freecell.holdingARun() && clickUndo != nullptr && clickUndo->isEnabled()
                      && freecell.cursorSpot() == QPoint(1, 1),
                  "freecell: a click on a column that takes it puts it down");
            // The double-click put-back, as in Klondike: an ace on a five.
            // Without it the five is the pile's top, it cannot go home, and
            // the ace stays in hand.
            {
                std::vector<Card> pack = makeDeck();
                const Card ace { Suit::Hearts, kAce, true };
                const Card five { Suit::Clubs, 5, true };
                std::array<std::vector<Card>, FreeCellView::kColumns> cols;
                cols[0] = { five, ace };
                int next = 0;
                for (Card c : pack) {
                    if (c == ace || c == five)
                        continue;
                    c.faceUp = true;
                    cols[std::size_t(1 + next++ % (FreeCellView::kColumns - 1))].push_back(c);
                }
                QByteArray home;
                QDataStream o(&home, QIODevice::WriteOnly);
                o.setVersion(QDataStream::Qt_6_0);
                o << quint32(1) << qint32(0);
                for (const auto& column : cols)
                    cardcodec::writePile(o, column);
                for (int i = 0; i < FreeCellView::kCells + 4; ++i)
                    cardcodec::writePile(o, {});
                check(freecell.restoreState(home), "freecell: an ace on a five loads");
                check(freecell.cursorSpot() == QPoint(0, 1), "freecell: with the cursor on the ace");
                const QRectF r = freecell.cursorRect();
                doubleClickAt(&freecell, QPointF(r.center().x(), r.top() + 4));
                check(!freecell.holdingARun() && freecell.flightsInTheAir() > 0,
                      "freecell: a double-click sends the ace home, and nothing is left in hand");
            }
            // A double-click on a BURIED card is a miss, as in Klondike
            // (GHUB-0201). sendToFoundation moves the pile's top card, so
            // acting on the five here would send the ace above it -- a card
            // the player did not point at.
            {
                std::vector<Card> pack = makeDeck();
                const Card ace { Suit::Hearts, kAce, true };
                const Card five { Suit::Clubs, 5, true };
                std::array<std::vector<Card>, FreeCellView::kColumns> cols;
                cols[0] = { five, ace };
                int next = 0;
                for (Card c : pack) {
                    if (c == ace || c == five)
                        continue;
                    c.faceUp = true;
                    cols[std::size_t(1 + next++ % (FreeCellView::kColumns - 1))].push_back(c);
                }
                QByteArray buried;
                QDataStream o(&buried, QIODevice::WriteOnly);
                o.setVersion(QDataStream::Qt_6_0);
                o << quint32(1) << qint32(0);
                for (const auto& column : cols)
                    cardcodec::writePile(o, column);
                for (int i = 0; i < FreeCellView::kCells + 4; ++i)
                    cardcodec::writePile(o, {});
                // The ace sent home above is still in flight, and restoring a
                // table does not ground it, so wait for it to land (GHUB-0205).
                check(freecell.hasPendingAnimation(),
                      "freecell: a card in the air is pending animation");
                check(settle(&freecell, 5000) && freecell.flightsInTheAir() == 0,
                      "freecell: the ace sent home lands");
                check(freecell.restoreState(buried) && freecell.flightsInTheAir() == 0,
                      "freecell: an ace on a five loads again, with nothing in the air");
                check(freecell.cursorSpot() == QPoint(0, 1), "freecell: with the cursor on the ace");
                const QRectF aceRect = freecell.cursorRect();
                doubleClickAt(&freecell, QPointF(aceRect.center().x(), aceRect.top() - 4));
                check(!freecell.holdingARun() && freecell.flightsInTheAir() == 0
                          && clickUndo != nullptr && !clickUndo->isEnabled(),
                      "freecell: a double-click on the buried five moves nothing");
                // The ace is still the top card: pointing at it sends it home.
                doubleClickAt(&freecell, QPointF(aceRect.center().x(), aceRect.top() + 4));
                check(freecell.flightsInTheAir() > 0,
                      "freecell: and a double-click on the ace itself still sends it home");
            }
            check(freecell.restoreState(blob), "freecell: and the table starts again for the keys");
        }

        check(freecell.cursorSpot() == QPoint(0, 2),
              "freecell: a save from before the cursor opens it on the first column's top card");
        QAction* undo = undoAction(freecell);

        pressKey(&freecell, Qt::Key_Up);
        check(freecell.cursorSpot() == QPoint(0, 1), "freecell: Up climbs to the start of the run");
        pressKey(&freecell, Qt::Key_Up);
        check(freecell.cursorSpot() == QPoint(0, -1),
              "freecell: and Up again leaves for the cell above, since the king does not come away");
        pressKey(&freecell, Qt::Key_Down);
        pressKey(&freecell, Qt::Key_Up);
        check(freecell.cursorSpot() == QPoint(0, 1), "freecell: Down returns to the column");

        pressKey(&freecell, Qt::Key_Space);
        check(freecell.holdingARun(), "freecell: Space lifts the run under the cursor");
        pressKey(&freecell, Qt::Key_Right);
        pressKey(&freecell, Qt::Key_Right);
        pressKey(&freecell, Qt::Key_Space);
        check(freecell.holdingARun(), "freecell: a red nine dropped on a red ten stays in hand");
        pressKey(&freecell, Qt::Key_Left);
        pressKey(&freecell, Qt::Key_Left);
        pressKey(&freecell, Qt::Key_Space);
        check(!freecell.holdingARun() && undo != nullptr && !undo->isEnabled(),
              "freecell: dropping it back where it came from puts it back");

        pressKey(&freecell, Qt::Key_Down);
        pressKey(&freecell, Qt::Key_Up);
        pressKey(&freecell, Qt::Key_Space);
        pressKey(&freecell, Qt::Key_Right);
        pressKey(&freecell, Qt::Key_Space);
        check(!freecell.holdingARun() && undo != nullptr && undo->isEnabled(),
              "freecell: Space lifts the run and Space drops it on the black ten");
        check(freecell.cursorSpot() == QPoint(1, 1),
              "freecell: and the cursor lands on the first card it dropped");

        const QByteArray saved = freecell.saveState();
        FreeCellView resumed;
        check(resumed.restoreState(saved) && resumed.cursorSpot() == QPoint(1, 1),
              "freecell: the cursor is in the save");

        // The eight goes up into the cell over its column, and back out.
        pressKey(&freecell, Qt::Key_Down);
        pressKey(&freecell, Qt::Key_Space);
        pressKey(&freecell, Qt::Key_Up);
        check(freecell.cursorSpot() == QPoint(1, -1), "freecell: Up with a card in hand goes to the cell");
        const QByteArray beforeCell = freecell.saveState();
        pressKey(&freecell, Qt::Key_Space);
        check(!freecell.holdingARun() && freecell.saveState() != beforeCell,
              "freecell: Space drops the card into the cell");
        pressKey(&freecell, Qt::Key_Space);
        check(freecell.holdingARun(), "freecell: Space lifts it out of the cell again");
        pressKey(&freecell, Qt::Key_Escape);
        check(!freecell.holdingARun(), "freecell: Escape puts it back in the cell");
        pressKey(&freecell, Qt::Key_Escape);
        check(!freecell.holdingARun(), "freecell: Escape with nothing in hand does nothing");

        // Undo while holding puts the card back first, then undoes a real move.
        pressKey(&freecell, Qt::Key_Space);
        undo->trigger();
        check(!freecell.holdingARun() && freecell.saveState() == beforeCell,
              "freecell: Undo with a card in hand puts it back and undoes the last real move");

        for (int i = 0; i < 10; ++i)
            pressKey(&freecell, Qt::Key_Right);
        check(freecell.cursorSpot() == QPoint(FreeCellView::kColumns - 1, -1),
              "freecell: Right along the top row stops at the last foundation");
    }

    // Pyramid, from a save written before the cursor existed -- the table
    // handBuiltPyramid() describes. Pyramid pairs rather than moves, so Space
    // picks the first card and takes the pair on the second.
    {
        const QByteArray blob = handBuiltPyramid();

        PyramidView pyramid;
        pyramid.resize(900, 640);
        pyramid.show();
        pump(20);
        check(pyramid.restoreState(blob), "pyramid: a hand-built table loads");
        check(pyramid.cursorSpot() == QPoint(0, 6),
              "pyramid: a save from before the cursor opens it on the bottom row's first card");
        QAction* undo = undoAction(pyramid);

        pressKey(&pyramid, Qt::Key_Up);
        check(pyramid.cursorSpot() == QPoint(0, 6),
              "pyramid: Up does not stop on a covered card");
        pressKey(&pyramid, Qt::Key_Left);
        check(pyramid.cursorSpot() == QPoint(0, 6), "pyramid: Left stops at the row's end");

        pressKey(&pyramid, Qt::Key_Space);
        check(pyramid.holdingACard(), "pyramid: Space picks the six");
        pressKey(&pyramid, Qt::Key_Space);
        check(!pyramid.holdingACard(), "pyramid: Space on the same card puts it down");
        pressKey(&pyramid, Qt::Key_Space);
        pressKey(&pyramid, Qt::Key_Right);
        check(pyramid.cursorSpot() == QPoint(1, 6), "pyramid: Right steps along the row");
        pressKey(&pyramid, Qt::Key_Space);
        check(!pyramid.holdingACard() && undo != nullptr && undo->isEnabled(),
              "pyramid: Space on the seven takes the pair");
        check(pyramid.cursorSpot() == QPoint(2, 6),
              "pyramid: and the cursor moves to the nearest card left, the king");

        pressKey(&pyramid, Qt::Key_Space);
        check(!pyramid.holdingACard() && pyramid.cursorSpot() == QPoint(3, 6),
              "pyramid: Space takes the king alone, and the cursor moves on");

        pressKey(&pyramid, Qt::Key_Space);
        pressKey(&pyramid, Qt::Key_Right);
        const QByteArray beforeMiss = pyramid.saveState();
        pressKey(&pyramid, Qt::Key_Space);
        check(pyramid.holdingACard() && pyramid.saveState() == beforeMiss,
              "pyramid: three and four take nothing, and the four is picked instead");
        pressKey(&pyramid, Qt::Key_Escape);
        check(!pyramid.holdingACard(), "pyramid: Escape puts the picked card down");
        pressKey(&pyramid, Qt::Key_Escape);
        check(!pyramid.holdingACard(), "pyramid: Escape with nothing picked does nothing");

        pressKey(&pyramid, Qt::Key_Down);
        check(pyramid.cursorSpot() == QPoint(0, PyramidView::kRows),
              "pyramid: Down from the bottom row reaches the stock, the waste being empty");
        pressKey(&pyramid, Qt::Key_Space);
        pressKey(&pyramid, Qt::Key_Right);
        check(pyramid.cursorSpot() == QPoint(1, PyramidView::kRows),
              "pyramid: Space deals a card, and the waste becomes a stop");
        pressKey(&pyramid, Qt::Key_Space);
        check(pyramid.holdingACard(), "pyramid: Space picks the queen from the waste");
        pressKey(&pyramid, Qt::Key_Up);
        pressKey(&pyramid, Qt::Key_Right);
        pressKey(&pyramid, Qt::Key_Right);
        check(pyramid.cursorSpot() == QPoint(6, 6), "pyramid: the arrows reach the ace");
        pressKey(&pyramid, Qt::Key_Space);
        check(!pyramid.holdingACard() && pyramid.cursorSpot() != QPoint(6, 6),
              "pyramid: Space on the ace takes it with the queen");

        const QPoint spot = pyramid.cursorSpot();
        const QByteArray saved = pyramid.saveState();
        PyramidView resumed;
        check(resumed.restoreState(saved) && resumed.cursorSpot() == spot,
              "pyramid: the cursor is in the save");
    }

    // Hearts. The deal is random, so every check reads the position back out of
    // the view's own save rather than assuming a hand: the engine first, then
    // the cards picked for the pass.
    {
        struct HeartsProbe : HeartsView {
            using HeartsView::handCardRect;
        };
        struct Seen {
            HeartsEngine engine;
            std::vector<Card> picked;
        };
        const auto seen = [](const HeartsView& view) {
            Seen out;
            QDataStream in(view.saveState());
            in.setVersion(QDataStream::Qt_6_0);
            quint32 version = 0;
            in >> version;
            out.engine.load(in);
            cardcodec::readPile(in, out.picked);
            return out;
        };
        using Phase = HeartsEngine::Phase;

        // Say Why holds each computer card for seconds of reading, and a turn
        // can wait on six of them: longer than the wait below. Off, the
        // computers play at their plain pace, which is what these keys need.
        QSettings().setValue(QStringLiteral("hearts/say_why"), false);
        HeartsProbe hearts;
        hearts.resize(1000, 660);
        hearts.show();
        pump(20);
        check(hearts.cursorSpot() == 0, "hearts: the cursor opens on the leftmost card");
        pressKey(&hearts, Qt::Key_Right);
        check(hearts.cursorSpot() == 1, "hearts: Right steps one card along the hand");
        for (int i = 0; i < 20; ++i)
            pressKey(&hearts, Qt::Key_Right);
        check(hearts.cursorSpot() == HeartsEngine::kCardsPerHand - 1,
              "hearts: and stops on the last card");
        for (int i = 0; i < 20; ++i)
            pressKey(&hearts, Qt::Key_Left);
        check(hearts.cursorSpot() == 0, "hearts: and Left stops on the first");

        pressKey(&hearts, Qt::Key_Space);
        check(seen(hearts).picked.size() == 1, "hearts: Space picks a card for the pass");
        pressKey(&hearts, Qt::Key_Space);
        check(seen(hearts).picked.empty(), "hearts: and Space again unpicks it");
        pressKey(&hearts, Qt::Key_Return);
        check(seen(hearts).picked.empty(), "hearts: Enter does not pick a card");
        pressKey(&hearts, Qt::Key_Space);
        pressKey(&hearts, Qt::Key_Right);
        pressKey(&hearts, Qt::Key_Space);
        pressKey(&hearts, Qt::Key_Return);
        check(seen(hearts).engine.phase() == Phase::Passing && seen(hearts).picked.size() == 2,
              "hearts: nor does it send fewer than three");
        pressKey(&hearts, Qt::Key_Right);
        pressKey(&hearts, Qt::Key_Space);
        pressKey(&hearts, Qt::Key_Right);
        const QString before = hearts.captionText();
        pressKey(&hearts, Qt::Key_Space);
        check(seen(hearts).picked.size() == 3 && hearts.captionText() != before
                  && hearts.lastStatus().startsWith(hearts.captionText()),
              "hearts: a fourth pick is refused, and the table says why");
        pressKey(&hearts, Qt::Key_Escape);
        check(seen(hearts).picked.empty(), "hearts: Escape unpicks the pass");

        // A click moves the cursor and goes through the same press.
        clickAt(&hearts, hearts.handCardRect(5).topLeft() + QPointF(4, 4), Qt::LeftButton);
        check(hearts.cursorSpot() == 5 && seen(hearts).picked.size() == 1,
              "hearts: a click moves the cursor to the card and picks it");
        pressKey(&hearts, Qt::Key_Right);
        pressKey(&hearts, Qt::Key_Space);
        pressKey(&hearts, Qt::Key_Right);
        pressKey(&hearts, Qt::Key_Space);
        pressKey(&hearts, Qt::Key_Return);
        check(seen(hearts).engine.phase() == Phase::Playing,
              "hearts: Enter sends the three once three are picked");

        // Play. The computers move on a timer, so wait for the turn to come
        // round before pressing anything -- and stop well short of the end of
        // the hand, whose box would block the test.
        const auto myTurn = [&] {
            QDeadlineTimer deadline(8000);
            while (!deadline.hasExpired()) {
                const Seen now = seen(hearts);
                if (now.engine.phase() == Phase::Playing && now.engine.currentPlayer() == 0
                    && !now.engine.trickComplete())
                    return true;
                pump(20);
            }
            return false;
        };
        const auto moveTo = [&hearts](int index) {
            for (int i = 0; i < HeartsEngine::kCardsPerHand; ++i)
                pressKey(&hearts, Qt::Key_Left);
            for (int i = 0; i < index; ++i)
                pressKey(&hearts, Qt::Key_Right);
        };
        bool refused = false;
        bool bySpace = false;
        bool byEnter = false;
        for (int turn = 0; turn < 8 && !(refused && bySpace && byEnter); ++turn) {
            if (!myTurn())
                break;
            const Seen now = seen(hearts);
            const std::vector<Card>& hand = now.engine.hand(0);
            const std::vector<Card> legal = now.engine.legalPlays(0);
            if (!refused && legal.size() < hand.size()) {
                int dim = 0;
                while (std::find(legal.begin(), legal.end(), hand[std::size_t(dim)]) != legal.end())
                    ++dim;
                moveTo(dim);
                check(hearts.cursorSpot() == dim, "hearts: the cursor reaches a card that is dimmed");
                pressKey(&hearts, Qt::Key_Space);
                check(seen(hearts).engine.hand(0).size() == hand.size()
                          && !hearts.captionText().isEmpty()
                          && hearts.lastStatus().startsWith(hearts.captionText())
                          && !hearts.captionText().startsWith(QStringLiteral("Your")),
                      "hearts: Space on a card that cannot be played says why and plays nothing");
                refused = true;
            }
            const auto at = std::find(hand.begin(), hand.end(), legal.front());
            moveTo(int(at - hand.begin()));
            pressKey(&hearts, bySpace ? Qt::Key_Return : Qt::Key_Space);
            check(seen(hearts).engine.hand(0).size() == hand.size() - 1,
                  bySpace ? "hearts: Enter plays the card under the cursor"
                          : "hearts: Space plays the card under the cursor");
            (bySpace ? byEnter : bySpace) = true;
        }
        check(refused && bySpace && byEnter, "hearts: the play checks all ran");
        hearts.deactivate();

        moveTo(3); // off the leftmost card, so a cursor left out of the save shows
        const int spot = hearts.cursorSpot();
        const QByteArray saved = hearts.saveState();
        HeartsView resumed;
        check(resumed.restoreState(saved) && resumed.cursorSpot() == spot,
              "hearts: the cursor is in the save");
        // A version-1 save is the same blob without the trailing cursor.
        QByteArray old = saved.left(saved.size() - 1);
        old[3] = 1;
        HeartsView fromOld;
        check(fromOld.restoreState(old) && fromOld.cursorSpot() == 0,
              "hearts: a save from before the cursor opens it on the leftmost card");
        QSettings().remove(QStringLiteral("hearts/say_why"));
    }

}

// ---- noughtsPlaysAndKeepsItsPlace (GHUB-0236) ----
//
// Played through the view by clicks, read through what the view offers a
// test: whose light is lit, the save, and the toolbar. The rules themselves,
// and the promise that Hard never loses, are the self-test's.
void noughtsPlaysAndKeepsItsPlace()
{
    QSettings().remove(QStringLiteral("noughts/opponent"));
    const auto action = [](GameView& view, const QString& text) -> QAction* {
        for (QAction* a : view.gameActions())
            if (a->text() == text)
                return a;
        return nullptr;
    };
    const auto clickCell = [](NoughtsProbe& view, int cell) {
        const QRect r = view.boardRect();
        const double size = r.width() / 3.0;
        clickAt(&view, QPointF(r.x() + (cell % 3 + 0.5) * size, r.y() + (cell / 3 + 0.5) * size),
                Qt::LeftButton);
    };

    NoughtsProbe game;
    game.resize(520, 560);
    game.show();
    game.activate();
    pump(20);
    check(game.turnLight().seat == 0, "noughts: you open the first game");
    check(game.saveState().isEmpty(), "noughts: an untouched board saves nothing");
    clickCell(game, 4);
    check(game.turnLight().seat == 1, "noughts: your mark hands the turn to the computer");
    check(pumpUntil([&game] { return game.turnLight().seat == 0; }, 20000),
          "noughts: the computer replies and the turn comes back");
    settle(&game, 5000);
    // A restored game shows its light at full at once, so wait out the fade
    // before comparing the two boards.
    pumpUntil([&game] { return game.turnLight().level >= 1.0 && game.turnLight().leavingSeat < 0; },
              2000);

    const QByteArray saved = game.saveState();
    check(!saved.isEmpty(), "noughts: a game under way is worth saving");
    NoughtsProbe resumed;
    resumed.resize(game.size());
    check(resumed.restoreState(saved), "noughts: and it reads back");
    check(renderOf(&resumed) == renderOf(&game), "noughts: onto the very same board");
    check(!resumed.restoreState(saved.left(saved.size() - 3)), "noughts: a cut-short save is refused");

    QAction* undo = action(game, QStringLiteral("Undo"));
    check(undo != nullptr && undo->isEnabled(), "noughts: Undo is offered after a move");
    if (undo != nullptr)
        undo->trigger();
    check(game.saveState().isEmpty() && game.turnLight().seat == 0,
          "noughts: one Undo takes back your move and the computer's reply together");

    // The opponent is remembered on its own, not only inside a save.
    QAction* two = action(game, QStringLiteral("Two players"));
    check(two != nullptr, "noughts: the toolbar offers Two players");
    if (two == nullptr)
        return;
    two->trigger();
    check(QSettings().value(QStringLiteral("noughts/opponent")).toInt() == 2,
          "noughts: choosing an opponent writes it to the settings");
    {
        NoughtsView next;
        QAction* ticked = action(next, QStringLiteral("Two players"));
        check(ticked != nullptr && ticked->isChecked(),
              "noughts: and a game built afterwards comes up with it chosen");
    }

    // Two people: every click is a move, no computer between them, and a win
    // ends the game until a click starts the next, which the other side opens.
    for (int cell : { 0, 3, 1, 4 })
        clickCell(game, cell);
    check(game.turnLight().seat == 0, "noughts: with two players each click passes the turn");
    clickCell(game, 2);
    check(game.turnLight().seat == -1 && game.saveState().isEmpty(),
          "noughts: three in a row ends the game, and a finished game saves nothing");
    check(game.lastStatus().startsWith(QStringLiteral("Crosses win!")),
          "noughts: and says who won");
    clickCell(game, 8);
    check(game.turnLight().seat == 1, "noughts: a click starts the next game, opened by the noughts");
    check(game.saveState().isEmpty(), "noughts: on an empty board");
    game.deactivate();
    QSettings().remove(QStringLiteral("noughts/opponent"));
}

// ---- mahjongPlaysAndKeepsItsPlace (GHUB-0238) ----
//
// The rules are the self-test's. This is the view: a click picks and takes,
// a held tile says why it will not come, the keys reach the same press, Undo,
// the save, and the stored shading choice.
// GHUB-0442: the heap's shape is chosen on the toolbar, deals a new heap,
// is kept for the next game, and a save brings back the shape it was in.
void mahjongShapesAreChosenAndKept()
{
    QSettings().remove(QStringLiteral("mahjong/shape"));
    const auto shapeAction = [](GameView& view, const char* stored) {
        return view.findChild<QAction*>(QStringLiteral("mahjong/shape/") + QLatin1String(stored));
    };
    MahjongProbe game;
    game.resize(1100, 760);
    QAction* steps = shapeAction(game, "steps");
    QAction* towers = shapeAction(game, "towers");
    int offered = 0;
    for (QAction* a : game.gameActions())
        offered += a->objectName().startsWith(QLatin1String("mahjong/shape/")) ? 1 : 0;
    check(offered == mahjong::kShapes && steps != nullptr && towers != nullptr
              && shapeAction(game, "causeway") != nullptr && shapeAction(game, "crossroads") != nullptr,
          "mahjong shapes: each shape is on the toolbar");
    if (steps == nullptr || towers == nullptr)
        return;
    check(steps->isChecked() && game.board().shape() == mahjong::HeapShape::Steps,
          "mahjong shapes: the first game is laid out in steps");
    towers->trigger();
    check(towers->isChecked() && game.board().shape() == mahjong::HeapShape::FourTowers
              && game.board().remaining() == mahjong::kTiles,
          "mahjong shapes: picking one deals a fresh heap in that shape");
    check(QSettings().value(QStringLiteral("mahjong/shape")).toString() == QLatin1String("towers"),
          "mahjong shapes: the choice is kept");
    {
        MahjongProbe next;
        check(next.board().shape() == mahjong::HeapShape::FourTowers, "mahjong shapes: the next game opens in it");
    }

    const std::optional<mahjong::Pair> pair = game.board().hint();
    if (pair)
        clickAt(&game, game.faceRect(pair->first).center(), Qt::LeftButton);
    if (pair)
        clickAt(&game, game.faceRect(pair->second).center(), Qt::LeftButton);
    settle(&game, 5000);
    const QByteArray saved = game.saveState();
    MahjongProbe resumed;
    resumed.resize(game.size());
    if (QAction* s = shapeAction(resumed, "steps"))
        s->trigger();
    check(!saved.isEmpty() && resumed.restoreState(saved) && resumed.board().shape() == mahjong::HeapShape::FourTowers
              && resumed.board().faces() == game.board().faces(),
          "mahjong shapes: a save comes back in its own shape");
    QAction* resumedTowers = shapeAction(resumed, "towers");
    check(resumedTowers != nullptr && resumedTowers->isChecked(), "mahjong shapes: and the toolbar shows it");
    QSettings().remove(QStringLiteral("mahjong/shape"));
}

void mahjongUndoKeepsItsShapeAndHistory()
{
    QSettings().remove(QStringLiteral("mahjong/shape"));
    pinDealSeed(7);
    MahjongProbe game;
    unpinDealSeed();
    QAction* undo = nullptr;
    QAction* shuffle = nullptr;
    for (QAction* action : game.gameActions()) {
        if (action->text() == QStringLiteral("Undo"))
            undo = action;
        if (action->text() == QStringLiteral("Shuffle"))
            shuffle = action;
    }
    check(undo != nullptr && shuffle != nullptr, "mahjong undo: Undo and Shuffle are offered");
    if (undo == nullptr || shuffle == nullptr)
        return;
    using mahjong::HeapShape;
    const std::pair<const char*, HeapShape> shapes[] = {
        { "steps", HeapShape::Steps }, { "towers", HeapShape::FourTowers },
        { "causeway", HeapShape::Causeway }, { "crossroads", HeapShape::Crossroads },
    };
    for (const auto& [name, shape] : shapes) {
        QAction* shapeAction = game.findChild<QAction*>(QStringLiteral("mahjong/shape/") + QLatin1String(name));
        check(shapeAction != nullptr, (std::string("mahjong undo: shape is offered: ") + name).c_str());
        if (shapeAction == nullptr)
            continue;
        shapeAction->trigger();
        const auto dealt = game.board().faces();
        game.advanceForShot(1);
        const auto afterPair = game.board().faces();
        check(game.board().shape() == shape && game.board().remaining() == mahjong::kTiles - 2 && undo->isEnabled(),
              (std::string("mahjong undo: a pair was taken: ") + name).c_str());
        shuffle->trigger();
        check(game.lastStatus().contains(QStringLiteral("Shuffled.")),
              (std::string("mahjong undo: the heap was shuffled: ") + name).c_str());
        undo->trigger();
        check(game.board().shape() == shape && game.board().faces() == afterPair && undo->isEnabled(),
              (std::string("mahjong undo: restores the heap before Shuffle: ") + name).c_str());
        undo->trigger();
        check(game.board().shape() == shape && game.board().faces() == dealt && !undo->isEnabled(),
              (std::string("mahjong undo: restores the heap before the pair: ") + name).c_str());
    }
    QAction* steps = game.findChild<QAction*>(QStringLiteral("mahjong/shape/steps"));
    if (steps == nullptr)
        return;
    steps->trigger();
    QSettings().remove(QStringLiteral("mahjong/shape"));
    auto& faces = const_cast<std::array<mahjong::Face, mahjong::kTiles>&>(game.board().faces());
    // Leave one unmatched tile in the snapshot. Normal moves keep pairs intact.
    const auto pair = game.board().hint();
    check(pair.has_value(), "mahjong undo: a fresh Steps heap offers a pair");
    if (!pair)
        return;
    int missing = 0;
    while (missing == pair->first || missing == pair->second)
        ++missing;
    const auto face = faces[std::size_t(missing)];
    faces[std::size_t(missing)] = 0;
    game.advanceForShot(1);
    faces[std::size_t(missing)] = face;
    const auto beforeUndo = game.board().faces();
    check(game.board().remaining() == mahjong::kTiles - 2 && undo->isEnabled(),
          "mahjong undo: the damaged snapshot precedes an otherwise normal move");
    undo->trigger();
    check(game.board().faces() == beforeUndo && undo->isEnabled()
              && game.lastStatus().contains(QStringLiteral("could not be undone")),
          "mahjong undo: a refused snapshot stays in history and the player is told");
    pressKey(&game, Qt::Key_Escape);
    undo->trigger();
    check(game.lastStatus().contains(QStringLiteral("could not be undone")),
          "mahjong undo: retrying reports the same refusal");
}

void mahjongPlaysAndKeepsItsPlace()
{
    QSettings().remove(QStringLiteral("mahjong/dimHeld"));
    const auto action = [](GameView& view, const QString& text) -> QAction* {
        for (QAction* a : view.gameActions())
            if (a->text() == text)
                return a;
        return nullptr;
    };
    const auto clickTile = [](MahjongProbe& view, int slot) {
        clickAt(&view, view.faceRect(slot).center(), Qt::LeftButton);
    };

    MahjongProbe game;
    game.resize(1100, 760);
    game.show();
    game.activate();
    pump(20);
    check(game.saveState().isEmpty(), "mahjong: an untouched heap saves nothing");

    const std::optional<mahjong::Pair> pair = game.board().hint();
    check(pair.has_value(), "mahjong: a fresh heap offers a pair");
    if (!pair)
        return;
    clickTile(game, pair->first);
    check(game.pickedSlot() == pair->first, "mahjong: a click picks a free tile");
    clickTile(game, pair->second);
    check(game.board().remaining() == mahjong::kTiles - 2 && game.pickedSlot() < 0,
          "mahjong: a click on its twin takes the pair");

    settle(&game, 5000);
    const QByteArray saved = game.saveState();
    check(!saved.isEmpty(), "mahjong: a heap under way is worth saving");
    MahjongProbe resumed;
    resumed.resize(game.size());
    check(resumed.restoreState(saved), "mahjong: and it reads back");
    check(resumed.board().faces() == game.board().faces(), "mahjong: onto the very same heap");
    check(renderOf(&resumed) == renderOf(&game), "mahjong: drawn the same");
    check(!resumed.restoreState(saved.left(saved.size() - 3)), "mahjong: a cut-short save is refused");
    check(!resumed.restoreState(saved + QByteArray(1, '\0')), "mahjong: a save with a byte left over is refused (GHUB-0314)");

    // A tile with nothing on it but a tile either side: held by its sides
    // alone, and with its face in plain view to be clicked.
    int held = -1;
    for (int s = 0; s < mahjong::kTiles && held < 0; ++s)
        if (game.board().present(s) && game.board().uncovered(s) && !game.board().sideOpen(s))
            held = s;
    check(held >= 0, "mahjong: some tile is held by its sides");
    clickTile(game, held);
    check(game.board().remaining() == mahjong::kTiles - 2 && game.pickedSlot() < 0
              && game.lastStatus().contains(QStringLiteral("held")),
          "mahjong: a held tile is not picked, and the board says why");

    QAction* undo = action(game, QStringLiteral("Undo"));
    check(undo != nullptr && undo->isEnabled(), "mahjong: Undo is offered after a pair");
    if (undo != nullptr)
        undo->trigger();
    check(game.board().remaining() == mahjong::kTiles && game.saveState().isEmpty(),
          "mahjong: Undo puts the pair back");

    // GHUB-0251: a resumed heap has no history, so a stuck one says New Game
    // rather than Undo. Two like tiles, one on the other: nothing is free and
    // no shuffle can clear them.
    {
        int below = -1;
        int above = -1;
        for (int a = 0; a < mahjong::kTiles && below < 0; ++a) {
            for (int b = 0; b < mahjong::kTiles; ++b) {
                if (a == b)
                    continue;
                std::array<mahjong::Face, mahjong::kTiles> two {};
                two[std::size_t(a)] = 1;
                two[std::size_t(b)] = 1;
                mahjong::Board probe;
                if (probe.restore(two, mahjong::HeapShape::Steps) && probe.freePairs().empty() && probe.isFree(b)) {
                    below = a;
                    above = b;
                    break;
                }
            }
        }
        MahjongProbe source;
        const auto opening = source.board().hint();
        if (opening) {
            clickTile(source, opening->first);
            clickTile(source, opening->second);
        }
        QByteArray blob = source.saveState();
        // The version, then the shape (GHUB-0442), then a byte per place.
        const int facesAt = 5;
        bool built = below >= 0 && blob.size() == facesAt + mahjong::kTiles + 2;
        if (built) {
            for (int s = 0; s < mahjong::kTiles; ++s)
                blob[facesAt + s] = char(s == below || s == above ? 1 : 0);
            blob[facesAt + mahjong::kTiles] = 0;
            blob[facesAt + mahjong::kTiles + 1] = char(above);
        }
        MahjongProbe stuck;
        built = built && stuck.restoreState(blob) && stuck.board().remaining() == 2;
        QAction* stuckUndo = action(stuck, QStringLiteral("Undo"));
        const QString said = stuck.lastStatus();
        check(built && stuckUndo != nullptr && !stuckUndo->isEnabled() && !said.contains(QStringLiteral("undo"))
                  && said.contains(QStringLiteral("Ctrl+N")),
              "mahjong: a resumed heap with no free pair offers a new heap, not Undo (GHUB-0251)");
        pressKey(&stuck, Qt::Key_S);
        check(!stuck.lastStatus().contains(QStringLiteral("Undo")) && stuck.lastStatus().contains(QStringLiteral("Ctrl+N")),
              "mahjong: and a shuffle that cannot help says the same (GHUB-0251)");
        stuck.deactivate();
        source.deactivate();
    }

    // The keys: the cursor stands on free tiles, and Space is the click.
    pressKey(&game, Qt::Key_Right);
    const int first = game.cursorSlot();
    check(game.board().isFree(first), "mahjong: the cursor stands on a free tile");
    pressKey(&game, Qt::Key_Space);
    check(game.pickedSlot() == first, "mahjong: Space picks the tile under the cursor");
    pressKey(&game, Qt::Key_Escape);
    check(game.pickedSlot() < 0, "mahjong: Escape puts it down");

    // The shading choice is stored, and a game built afterwards takes it up.
    QAction* shade = action(game, QStringLiteral("Shade held tiles"));
    check(shade != nullptr && shade->isChecked(), "mahjong: held tiles are shaded at first");
    if (shade != nullptr) {
        const QImage shaded = renderOf(&game);
        shade->trigger();
        check(renderOf(&game) != shaded, "mahjong: turning the shading off changes the picture");
        MahjongView next;
        QAction* again = action(next, QStringLiteral("Shade held tiles"));
        check(again != nullptr && !again->isChecked(), "mahjong: and the choice is remembered");
    }
    game.deactivate();
    QSettings().remove(QStringLiteral("mahjong/dimHeld"));
}

// ---- mahjongTableWaitsAndKeepsItsPlace (GHUB-0239) ----
//
// The rules are the self-test's. This is the table: a save that replays, the
// rule set remembered, the words on the table, the turn light, and a claim
// that waits for you.

// A save of a four-computer game, stopped at the first moment `stop` holds.
// Empty if no seed reaches one.
QByteArray mahjongSaveWhere(const std::function<bool(const mahjong::Hand&)>& stop,
                            mahjong::RuleSetId rules = mahjong::RuleSetId::HongKong)
{
    for (std::uint32_t seed = 1; seed < 60; ++seed) {
        mahjong::Game g(rules, mahjong::Length::FullGame);
        for (int hand = 0; hand < 6 && !g.over(); ++hand) {
            g.startHand(seed * 100u + std::uint32_t(hand));
            for (int step = 0; step < 2000; ++step) {
                if (stop(*g.hand()))
                    return MahjongTableView::encodeSave(g.ruleSetId(), g.length(), g.firstDealer(), g.records());
                if (!g.handInPlay())
                    break;
                const mahjong::Hand& h = *g.hand();
                const int seat = h.phase() == mahjong::Phase::Turn ? h.toMove() : h.waitingOn().front();
                g.play(mahjong::chooseMove(h, seat));
            }
        }
    }
    return {};
}

int mahjongMoves(const MahjongTableProbe& view)
{
    int n = 0;
    for (const mahjong::HandRecord& r : view.game().records())
        n += int(r.moves.size());
    return n;
}

void mahjongTableWaitsAndKeepsItsPlace()
{
    using mahjong::Action;
    using mahjong::Phase;
    QSettings().remove(QStringLiteral("mahjong4/ruleSet"));
    QSettings().remove(QStringLiteral("mahjong4/length"));

    // The hub tells the two Mahjong games apart.
    {
        HubWindow hub;
        hub.openGameNamed(QStringLiteral("Mahjong"));
        HubWindow solitaire;
        solitaire.openGameNamed(QStringLiteral("Mahjong Solitaire"));
        check(hub.findChild<MahjongTableView*>() != nullptr && solitaire.findChild<MahjongTableView*>() == nullptr
                  && solitaire.findChild<MahjongView*>() != nullptr,
              "mahjong table: --game Mahjong opens the table, and Mahjong Solitaire still the heap");
    }

    // INV-16 and INV-14: a discard you can pung waits for you, with nobody lit.
    const QByteArray claimable = mahjongSaveWhere([](const mahjong::Hand& h) {
        if (h.phase() != Phase::Claims)
            return false;
        for (const mahjong::Move& m : h.legalMoves(0))
            if (m.action == Action::Pung)
                return true;
        return false;
    });
    check(!claimable.isEmpty(), "mahjong table: some seeded game offers you a pung");
    {
        MahjongTableProbe view;
        view.resize(1200, 820);
        view.show();
        view.activate();
        check(view.restoreState(claimable), "mahjong table: a save waiting on your claim restores (INV-10)");
        const QStringList labels = view.buttonLabels();
        check(labels.contains(QStringLiteral("Pung")) && labels.last() == QStringLiteral("Pass"),
              "mahjong table: and shows a button for the claim, and Pass (INV-16)");
        check(view.turnLight().seat == -1, "mahjong table: nobody is lit while a claim waits (INV-14)");
        const int before = mahjongMoves(view);
        // Twice the computer's reply delay and a margin: a reply timer that was
        // going to fire has fired by then, however the delay is tuned.
        pump(2 * MahjongTableView::kAiPauseMs + 100);
        check(mahjongMoves(view) == before && view.game().hand()->phase() == Phase::Claims,
              "mahjong table: however long the timers run, nothing moves (INV-16)");
        // The sentence names the tile in words (INV-13).
        const mahjong::Face offered = view.game().hand()->offered();
        check(view.tableSentence().contains(mahjong::tileName(offered)),
              "mahjong table: the sentence names the discard in words (INV-13)");
        // Large play adds the caption plate. It carries what happens next,
        // and the centre keeps the discard, so nothing is said twice (GHUB-0246).
        Legibility::instance().setEnabledForSession(true);
        check(view.centreSentence().contains(mahjong::tileName(offered))
                  && !view.captionText().isEmpty()
                  && !view.centreSentence().contains(view.captionText())
                  && !view.captionText().contains(mahjong::tileName(offered)),
              "mahjong table: in large play the centre and the caption say different things");
        Legibility::instance().setEnabledForSession(false);
        check(view.centreSentence() == view.tableSentence(),
              "mahjong table: and with large play off the centre says it all");
        pressKey(&view, Qt::Key(Qt::Key_1 + labels.size() - 1));
        check(pumpUntil([&view, before] {
                  return mahjongMoves(view) > before && view.game().hand()->phase() == Phase::Turn;
              }, 20000),
              "mahjong table: Pass, and play goes on to the next turn (INV-16)");
        view.deactivate();
    }

    // A table where it is a computer's turn moves on by itself.
    const QByteArray theirs = mahjongSaveWhere([](const mahjong::Hand& h) {
        return h.phase() == Phase::Turn && h.toMove() == 2 && h.moves().size() > 8;
    });
    {
        MahjongTableProbe view;
        view.resize(1200, 820);
        view.show();
        view.activate();
        check(view.restoreState(theirs), "mahjong table: a save on a computer's turn restores");
        check(view.turnLight().seat == 2, "mahjong table: the seat to move is lit (INV-14)");
        const int before = mahjongMoves(view);
        check(pumpUntil([&view, before] { return mahjongMoves(view) > before; }, 20000),
              "mahjong table: and it plays without being asked (INV-16)");
        view.deactivate();

        // INV-10: saved mid-hand, restored into a fresh view, the same save.
        const QByteArray saved = view.saveState();
        MahjongTableProbe resumed;
        check(resumed.restoreState(saved) && resumed.saveState() == saved,
              "mahjong table: a save restores to the same table (INV-10)");
        resumed.deactivate();
        std::vector<mahjong::HandRecord> records = view.game().records();
        bool changed = false;
        for (mahjong::Move& m : records.back().moves) {
            if (m.action == Action::Discard) {
                m.tile = mahjong::kFlowerFirst; // never held: a flower is set aside at once
                changed = true;
                break;
            }
        }
        MahjongTableProbe refused;
        const QByteArray before2 = refused.saveState();
        check(changed
                  && !refused.restoreState(MahjongTableView::encodeSave(view.game().ruleSetId(), view.game().length(),
                                                                       view.game().firstDealer(), records))
                  && refused.saveState() == before2,
              "mahjong table: a save holding a discard the seat does not hold is refused (INV-10)");
        refused.deactivate();
    }

    // INV-13 and INV-14: a hand just won.
    const QByteArray won = mahjongSaveWhere(
        [](const mahjong::Hand& h) { return h.phase() == Phase::Over && !h.result().drawn; });
    {
        MahjongTableProbe view;
        check(view.restoreState(won), "mahjong table: a save between hands restores");
        const mahjong::HandResult& r = view.game().results().back();
        const QString lines = view.endOfHandLines().join(QLatin1Char('\n'));
        bool named = !r.score.items.empty();
        for (const mahjong::ScoreItem& item : r.score.items)
            named = named && !MahjongTableView::fanName(item.fan).isEmpty()
                && lines.contains(MahjongTableView::fanName(item.fan));
        check(named, "mahjong table: every scoring line of the win is on the table in words (INV-13)");
        check(view.turnLight().seat == -1 && view.buttonLabels() == QStringList { QStringLiteral("Next hand") },
              "mahjong table: between hands nobody is lit, and Next hand carries on (INV-14)");
        view.deactivate();
    }
    bool everyWord = true;
    for (int f = 0; f < mahjong::kFanCount; ++f)
        everyWord = everyWord && !MahjongTableView::fanName(mahjong::Fan(f)).isEmpty()
            && !MahjongTableView::fanMeaning(mahjong::Fan(f)).isEmpty();
    check(everyWord,
          "mahjong table: every Fan has a name and a plain sentence (INV-13, GHUB-0243 INV-1, GHUB-0244 INV-1)");

    // INV-11: an unknown stored rule set falls back, and the menu lists only
    // the rule sets this build has.
    QSettings().setValue(QStringLiteral("mahjong4/ruleSet"), 99);
    {
        MahjongTableProbe view;
        int ruleEntries = 0;
        QAction* east = nullptr;
        for (QAction* a : view.gameActions()) {
            if (a->objectName().startsWith(QStringLiteral("mahjong4-rules-")))
                ++ruleEntries;
            if (a->objectName() == QStringLiteral("mahjong4-length-east"))
                east = a;
        }
        check(view.ruleSetInForce() == mahjong::RuleSetId::HongKong && ruleEntries == 3,
              "mahjong table: an unknown stored rule set falls back to Hong Kong; the menu lists the three rule "
              "sets this build has (INV-11, GHUB-0243 INV-12, GHUB-0244 INV-18)");
        check(view.game().length() == mahjong::Length::FullGame, "mahjong table: a full game by default");
        if (east != nullptr)
            east->trigger();
        check(view.game().length() == mahjong::Length::FullGame,
              "mahjong table: a length chosen mid-game waits for the next game");
        // Choosing the rule set already in force must not wipe the length's
        // note (GHUB-0249).
        const QString lengthNote = view.pendingNote();
        for (QAction* a : view.gameActions())
            if (a->objectName() == QStringLiteral("mahjong4-rules-1"))
                a->trigger();
        check(!lengthNote.isEmpty() && view.pendingNote() == lengthNote,
              "mahjong table: the length's note survives choosing a rule set (GHUB-0249)");
        view.deactivate();
        MahjongTableProbe next;
        check(next.game().length() == mahjong::Length::EastRound, "mahjong table: and the choice is remembered");
        next.deactivate();
    }

    // GHUB-0243 INV-12: Chinese Official chosen is in force in the next game,
    // its rules text explains its patterns, and its save restores.
    {
        MahjongTableProbe view;
        for (QAction* a : view.gameActions())
            if (a->objectName() == QStringLiteral("mahjong4-rules-2"))
                a->trigger();
        view.deactivate();
        MahjongTableProbe next;
        const QString rules = next.rulesText();
        check(next.ruleSetInForce() == mahjong::RuleSetId::ChineseOfficial
                  && rules.contains(QStringLiteral("Chinese Official rules"))
                  && rules.contains(MahjongTableView::fanMeaning(mahjong::Fan::KnittedStraight).toHtmlEscaped()),
              "mahjong table: Chinese Official is remembered, and its rules text says what each pattern is "
              "(GHUB-0243 INV-12)");
        next.deactivate();
    }
    {
        const QByteArray official = mahjongSaveWhere(
            [](const mahjong::Hand& h) { return h.phase() == mahjong::Phase::Turn && h.moves().size() > 12; },
            mahjong::RuleSetId::ChineseOfficial);
        MahjongTableProbe resumed;
        check(!official.isEmpty() && resumed.restoreState(official) && resumed.saveState() == official
                  && resumed.game().ruleSetId() == mahjong::RuleSetId::ChineseOfficial,
              "mahjong table: a Chinese Official save restores to the same table (GHUB-0243 INV-12)");
        resumed.deactivate();
        const QByteArray officialWon = mahjongSaveWhere(
            [](const mahjong::Hand& h) { return h.phase() == mahjong::Phase::Over && !h.result().drawn; },
            mahjong::RuleSetId::ChineseOfficial);
        MahjongTableProbe view;
        const bool restored = view.restoreState(officialWon);
        const QString lines = restored ? view.endOfHandLines().join(QLatin1Char('\n')) : QString();
        check(restored && lines.contains(QStringLiteral(" points")) && !lines.contains(QStringLiteral(" fan")),
              "mahjong table: a Chinese Official win is counted in points, not fan (GHUB-0243 § 4.8)");
        view.deactivate();
        const QByteArray drawn = mahjongSaveWhere(
            [](const mahjong::Hand& h) { return h.phase() == mahjong::Phase::Over && h.result().drawn; },
            mahjong::RuleSetId::ChineseOfficial);
        MahjongTableProbe draw;
        check(draw.restoreState(drawn)
                  && draw.endOfHandLines().join(QLatin1Char(' ')).contains(QStringLiteral("the deal passes on")),
              "mahjong table: a drawn Chinese Official hand says the deal passes on (GHUB-0243 INV-9)");
        draw.deactivate();
    }
    QSettings().remove(QStringLiteral("mahjong4/ruleSet"));
    QSettings().remove(QStringLiteral("mahjong4/length"));
}

// ---- mahjongTableKeepsItsCorner (GHUB-0248) ----
//
// The claim buttons wrap rather than run off the table or over your plate,
// and large play holds both Mahjong games' tiles to mahjong::kTileMinWidth at
// the smallest window each allows.
void mahjongTableKeepsItsCorner()
{
    using mahjong::Action;
    using mahjong::Phase;
    // A discard you could chow three ways: the most buttons a claim gets.
    const QByteArray manyWays = mahjongSaveWhere([](const mahjong::Hand& h) {
        if (h.phase() != Phase::Claims)
            return false;
        int chows = 0;
        for (const mahjong::Move& m : h.legalMoves(0))
            chows += m.action == Action::Chow ? 1 : 0;
        return chows >= 3;
    });
    check(!manyWays.isEmpty(), "mahjong table: some seeded game offers you three chows at once");
    {
        MahjongTableProbe view;
        view.resize(900, 640);   // the table's smallest window
        view.show();
        view.activate();
        check(view.restoreState(manyWays), "mahjong table: that save restores");
        const QRectF plate = view.plateRect();
        const QRectF hand = view.handTileRect(0);
        bool inside = true;
        const int count = int(view.buttonLabels().size());
        for (int i = 0; i < count; ++i) {
            const QRectF r = view.buttonRect(i);
            inside = inside && r.left() >= plate.right() && r.right() <= view.width() && r.bottom() <= hand.top();
            for (int j = 0; j < i; ++j)
                inside = inside && !r.intersects(view.buttonRect(j));
        }
        check(count >= 3 && inside,
              "mahjong table: at the smallest window every claim button clears your plate, your hand, the "
              "edge and each other");
        // The label is measured in the font it is drawn in (GHUB-0370, mahjong-33).
        bool labelFits = true;
        const QStringList labels = view.buttonLabels();
        for (int i = 0; i < count; ++i) {
            const QRectF r = view.buttonRect(i);
            QFont f = view.font();
            f.setBold(true);
            f.setPixelSize(std::max(13, int(r.height() * 0.44)));
            const QString text = QStringLiteral("%1  %2").arg(i + 1).arg(labels.value(i));
            labelFits = labelFits && QFontMetricsF(f).horizontalAdvance(text) <= r.width() - 0.4 * r.height();
        }
        check(labelFits, "mahjong table: every claim button is wide enough for its label in the drawn font");
        view.deactivate();
    }

    Legibility::instance().setEnabledForSession(true);
    {
        HubWindow hub;
        hub.openGameNamed(QStringLiteral("Mahjong"));
        hub.show();
        pump(20);
        hub.resize(hub.minimumSizeHint());
        pump(20);
        auto* table = hub.findChild<MahjongTableView*>();
        const double w = table != nullptr ? table->smallestTileWidth() : 0.0;
        std::printf("      Mahjong smallest tile %.1f px against a %.0f px floor\n", w, mahjong::kTileMinWidth);
        check(w >= mahjong::kTileMinWidth, "mahjong table: large play keeps every tile at the floor or wider");
    }
    {
        HubWindow hub;
        hub.openGameNamed(QStringLiteral("Mahjong Solitaire"));
        hub.show();
        pump(20);
        hub.resize(hub.minimumSizeHint());
        pump(20);
        auto* heap = hub.findChild<MahjongView*>();
        const double w = heap != nullptr ? heap->smallestTileWidth() : 0.0;
        std::printf("      Mahjong Solitaire tile %.1f px against a %.0f px floor\n", w, mahjong::kTileMinWidth);
        check(w >= mahjong::kTileMinWidth, "mahjong solitaire: large play keeps every tile at the floor or wider");
    }
    Legibility::instance().setEnabledForSession(false);
}

// ---- mahjongTableRiichi (GHUB-0244) ----
//
// The rules are the self-test's. This is the table under Japanese Riichi: the
// menu entry, a save holding a declaration, and riichi, the dora, furiten and
// a win's han and fu said on the table in words.

// Whether the hand's last throw came with a riichi declaration.
bool mahjongJustDeclared(const mahjong::Hand& h)
{
    const std::vector<mahjong::Move>& moves = h.moves();
    for (auto it = moves.rbegin(); it != moves.rend(); ++it)
        if (it->action == mahjong::Action::Discard || it->action == mahjong::Action::Riichi)
            return it->action == mahjong::Action::Riichi;
    return false;
}

// Your hand as the table draws it: sorted, the tile just drawn at the end.
std::vector<mahjong::Face> mahjongShownHand(const mahjong::SeatTiles& s)
{
    std::vector<mahjong::Face> hand = s.concealed;
    const auto at = std::find(hand.begin(), hand.end(), s.drawn);
    if (s.drawn != 0 && at != hand.end()) {
        hand.erase(at);
        hand.push_back(s.drawn);
    }
    return hand;
}

// Paints the view, so every painting path for the state is run.
void mahjongPaint(MahjongTableProbe& view)
{
    QPixmap pixmap(view.size());
    view.render(&pixmap);
}

void mahjongTableRiichi()
{
    using mahjong::Action;
    using mahjong::Phase;
    using mahjong::RuleSetId;
    const QStringList seats { QStringLiteral("You"), QStringLiteral("Right"), QStringLiteral("Across"),
                              QStringLiteral("Left") };
    QSettings().remove(QStringLiteral("mahjong4/ruleSet"));
    QSettings().remove(QStringLiteral("mahjong4/length"));

    // INV-18: the menu holds three rule sets, and Riichi chosen is in force
    // in the next game.
    {
        MahjongTableProbe view;
        int entries = 0;
        QAction* riichi = nullptr;
        for (QAction* a : view.gameActions()) {
            if (a->objectName().startsWith(QStringLiteral("mahjong4-rules-")))
                ++entries;
            if (a->objectName() == QStringLiteral("mahjong4-rules-3"))
                riichi = a;
        }
        check(entries == 3 && riichi != nullptr && riichi->text() == QStringLiteral("Japanese Riichi rules"),
              "mahjong riichi: the menu lists Japanese Riichi as a third rule set (INV-18)");
        if (riichi != nullptr)
            riichi->trigger();
        view.deactivate();
        MahjongTableProbe next;
        const QString rules = next.rulesText();
        check(next.ruleSetInForce() == RuleSetId::JapaneseRiichi
                  && next.game().totals()[0] == mahjong::RiichiRules::kStartingPoints
                  && rules.contains(QStringLiteral("Japanese Riichi rules"))
                  && rules.contains(MahjongTableView::fanMeaning(mahjong::Fan::Pinfu).toHtmlEscaped())
                  && rules.contains(QString::number(mahjong::RiichiRules::kRiichiStake))
                  && !rules.contains(QStringLiteral("<b>flower</b>")),
              "mahjong riichi: chosen, it is remembered, and its rules text is its own (INV-18)");
        next.deactivate();
    }

    // INV-18: a save holding a declaration restores, and saves the same.
    const QByteArray declared = mahjongSaveWhere(
        [](const mahjong::Hand& h) {
            return h.phase() == Phase::Turn && mahjongJustDeclared(h) && h.lastClaimer() < 0;
        },
        RuleSetId::JapaneseRiichi);
    check(!declared.isEmpty(), "mahjong riichi: some seeded game reaches a declaration");
    {
        MahjongTableProbe view;
        view.resize(1200, 820);
        const bool restored = view.restoreState(declared);
        bool holds = false;
        for (const mahjong::HandRecord& r : view.game().records())
            for (const mahjong::Move& m : r.moves)
                holds = holds || m.action == Action::Riichi;
        check(restored && holds && view.saveState() == declared,
              "mahjong riichi: a save holding a declaration restores to the same table (INV-18)");
        MahjongTableProbe resumed;
        check(resumed.restoreState(view.saveState()) && resumed.saveState() == declared,
              "mahjong riichi: and again into a fresh view (INV-18)");
        resumed.deactivate();

        // INV-19: the declaration, the dora and the stick, in words.
        const mahjong::Hand& h = *view.game().hand();
        const int seat = h.lastDiscarder();
        const QString sentence = view.tableSentence();
        check(seat >= 0 && h.riichi(seat) && sentence.contains(seats[seat]) && sentence.contains(QStringLiteral("riichi"))
                  && sentence.contains(mahjong::tileName(h.lastDiscard())),
              "mahjong riichi: the sentence names the seat that declared riichi and its tile (INV-19)");
        const QString dora = view.doraSentence();
        bool named = !h.doraIndicators().empty();
        for (mahjong::Face indicator : h.doraIndicators())
            named = named && dora.contains(mahjong::tileName(mahjong::RiichiRules::doraFrom(indicator)))
                && dora.contains(mahjong::tileName(indicator));
        check(named, "mahjong riichi: the centre's words name each dora and its indicator (INV-19)");
        check(h.sticks() > 0 && dora.contains(QStringLiteral("riichi stick")),
              "mahjong riichi: and the riichi stick staked is on the table in words");
        mahjongPaint(view);
        Legibility::instance().setEnabledForSession(true);
        mahjongPaint(view);
        check(view.smallestTileWidth() >= mahjong::kTileMinWidth,
              "mahjong riichi: large play keeps the dora and the pools at the floor or wider");
        Legibility::instance().setEnabledForSession(false);
        view.deactivate();
    }

    // INV-18: Action::Riichi inside a Hong Kong save is no legal move there.
    {
        const QByteArray hongKong = mahjongSaveWhere(
            [](const mahjong::Hand& h) { return h.phase() == Phase::Turn && h.moves().size() > 8; });
        MahjongTableProbe source;
        const bool restored = source.restoreState(hongKong);
        std::vector<mahjong::HandRecord> records = source.game().records();
        bool changed = false;
        for (mahjong::Move& m : records.back().moves) {
            if (m.action == Action::Discard) {
                m.action = Action::Riichi;
                changed = true;
                break;
            }
        }
        source.deactivate();
        MahjongTableProbe refused;
        const QByteArray before = refused.saveState();
        check(restored && changed
                  && !refused.restoreState(MahjongTableView::encodeSave(RuleSetId::HongKong, source.game().length(),
                                                                       source.game().firstDealer(), records))
                  && refused.saveState() == before,
              "mahjong riichi: a Hong Kong save with a discard turned into a riichi is refused (INV-18)");
        refused.deactivate();
    }

    // INV-19: furiten is said on the table while it holds.
    const QByteArray furiten = mahjongSaveWhere(
        [](const mahjong::Hand& h) {
            return h.phase() == Phase::Turn && h.toMove() == 0 && h.furiten(0) != mahjong::Furiten::None;
        },
        RuleSetId::JapaneseRiichi);
    {
        MahjongTableProbe view;
        view.resize(1200, 820);
        const bool restored = !furiten.isEmpty() && view.restoreState(furiten);
        const QString said = view.furitenSentence();
        check(restored && said.startsWith(QStringLiteral("You cannot win on a thrown tile"))
                  && view.tableSentence().contains(said) && !view.centreSentence().contains(said),
              "mahjong riichi: a furiten seat 0 is told why, on a line of its own (INV-19)");
        mahjongPaint(view);
        view.deactivate();
    }

    // After your riichi only the tile you drew may be thrown, and the table
    // says why.
    const QByteArray locked = mahjongSaveWhere(
        [](const mahjong::Hand& h) {
            return h.phase() == Phase::Turn && h.toMove() == 0 && h.riichi(0) && h.seat(0).drawn != 0;
        },
        RuleSetId::JapaneseRiichi);
    {
        MahjongTableProbe view;
        view.resize(1200, 820);
        view.show();
        const bool restored = !locked.isEmpty() && view.restoreState(locked);
        const mahjong::SeatTiles& you = view.game().hand()->seat(0);
        const std::vector<mahjong::Face> hand = mahjongShownHand(you);
        pressKey(&view, Qt::Key_Left);
        const int picked = view.pickedTile();
        check(restored
                  && view.tableSentence().contains(QStringLiteral("You declared riichi: throw the tile you drew, or win."))
                  && picked >= 0 && picked < int(hand.size()) && hand[std::size_t(picked)] == you.drawn,
              "mahjong riichi: after your riichi only the drawn tile can be picked, and the sentence says why");
        mahjongPaint(view);
        view.deactivate();
    }

    // A tile you may declare riichi with gets its button beside Throw.
    const QByteArray mayDeclare = mahjongSaveWhere(
        [](const mahjong::Hand& h) {
            if (h.phase() != Phase::Turn || h.toMove() != 0)
                return false;
            for (const mahjong::Move& m : h.legalMoves(0))
                if (m.action == Action::Riichi)
                    return true;
            return false;
        },
        RuleSetId::JapaneseRiichi);
    {
        MahjongTableProbe view;
        view.resize(1200, 820);
        view.show();
        view.activate();
        bool offered = false;
        int button = -1;
        if (!mayDeclare.isEmpty() && view.restoreState(mayDeclare)) {
            // Along the hand until the tile picked out goes with a riichi.
            for (int i = 0; i < 15 && button < 0; ++i) {
                const QStringList labels = view.buttonLabels();
                for (int b = 0; b + 1 < labels.size(); ++b)
                    if (labels[b].startsWith(QStringLiteral("Riichi, throwing the "))
                        && labels[b + 1] == QStringLiteral("Throw the ") + labels[b].mid(21))
                        button = b;
                if (button < 0)
                    pressKey(&view, Qt::Key_Left);
            }
            offered = button >= 0;
        }
        check(offered, "mahjong riichi: a tile that may go with a riichi has its button beside Throw");
        if (offered) {
            pressKey(&view, Qt::Key(Qt::Key_1 + button));
            Action yours = Action::Pass;
            const std::vector<mahjong::HandRecord> records = view.game().records();
            for (const mahjong::Move& m : records.back().moves)
                if (m.seat == 0 && m.action != Action::Pass)
                    yours = m.action;
            check(yours == Action::Riichi, "mahjong riichi: and pressing it declares riichi");
        }
        view.deactivate();
    }

    {
        MahjongTableProbe view;
        using mahjong::Face;
        const Face east = mahjong::kWindFirst;
        // Thirteen orphans missing East, with a pair of white dragons.
        const std::vector<Face> waiting { 1, 9, 10, 18, 19, 27, 29, 30, 31, 32, 33, 34, 34 };
        const auto arrange = [&](bool kong) {
            auto& game = const_cast<mahjong::Game&>(view.game());
            game = mahjong::Game(RuleSetId::JapaneseRiichi, mahjong::Length::FullGame, 1);
            game.startHand(1);
            std::array<std::vector<Face>, 4> hands;
            hands[0] = hands[3] = waiting;
            hands[0].push_back(6);
            hands[1] = { east, east, east, 2, 4, 6, 8, 11, 13, 15, 17, 20, 22 };
            hands[2] = { 1, 4, 7, 11, 14, 17, 21, 24, 27, 29, 30, 31, 32 };
            std::vector<Face> wall(16, 5);
            wall.front() = east;
            *const_cast<mahjong::Hand*>(game.hand()) = mahjong::Hand::arranged(
                mahjong::ruleSet(game.ruleSetId()), hands, wall, 0, 1, 1);
            view.apply({ 0, Action::Discard, 6 });
            if (game.hand()->phase() == Phase::Claims)
                view.apply({ 1, Action::Pass });
            view.apply({ 1, kong ? Action::ConcealedKong : Action::Discard, east });
        };
        arrange(false);
        view.apply({ 3, Action::Win, east });
        view.apply({ 0, Action::Win, east });
        check(view.tableSentence().contains(QStringLiteral("Left")) && view.tableSentence().contains(QStringLiteral("You"))
                  && Sound::instance().lastRequested() == Sound::kWin,
              "riichi: a second winner is named and hears the win");
        check(view.scoreSheetHtml().contains(QStringLiteral("Left won, yakuman"))
                  && view.scoreSheetHtml().contains(QStringLiteral("You won, yakuman")),
              "riichi: the sheet gives both winners and values");
        arrange(true);
        check(view.tableSentence().contains(QStringLiteral("concealed kong")) && view.tableSentence().contains(QStringLiteral("You may win")),
              "riichi: a concealed kong offers the win by name");
        view.apply({ 0, Action::Pass });
        check(view.tableSentence().contains(QStringLiteral("concealed kong")) && !view.tableSentence().contains(QStringLiteral("You may win")),
              "riichi: a concealed kong stays named after passing");
    }

    // INV-19: a win's lines name each item, with its han, and the fu.
    const QByteArray won = mahjongSaveWhere(
        [](const mahjong::Hand& h) {
            return h.phase() == Phase::Over && !h.result().drawn && h.result().score.tier == mahjong::Limit::None;
        },
        RuleSetId::JapaneseRiichi);
    {
        MahjongTableProbe view;
        view.resize(1200, 820);
        bool named = !won.isEmpty() && view.restoreState(won);
        if (named) {
            const mahjong::HandResult& r = view.game().results().back();
            const QStringList lines = view.endOfHandLines();
            named = !r.score.items.empty()
                && lines.join(QLatin1Char('\n'))
                       .contains(QStringLiteral("Total: %1 han, %2 fu.").arg(r.score.total).arg(r.score.fu));
            for (const mahjong::ScoreItem& item : r.score.items)
                named = named && lines.contains(MahjongTableView::fanName(item.fan) + QStringLiteral(" — ")
                                                + QStringLiteral("%1 han").arg(item.value));
        }
        check(named, "mahjong riichi: a win lists every item with its han, then the han and fu (INV-19)");
        mahjongPaint(view);
        view.deactivate();
    }

    // A drawn hand says who was ready and whether the dealer deals again.
    const QByteArray drawn = mahjongSaveWhere(
        [](const mahjong::Hand& h) { return h.phase() == Phase::Over && h.result().drawn; },
        RuleSetId::JapaneseRiichi);
    {
        MahjongTableProbe view;
        view.resize(1200, 820);
        bool said = !drawn.isEmpty() && view.restoreState(drawn);
        for (int s = 0; said && s < mahjong::kSeats; ++s) {
            const mahjong::HandResult& r = view.game().results().back();
            said = view.endOfHandLines().contains(
                (r.ready[std::size_t(s)] ? QStringLiteral("%1 — ready, ") : QStringLiteral("%1 — not ready, "))
                    .arg(seats[s])
                + (r.payments[std::size_t(s)] > 0 ? QStringLiteral("+%1") : QStringLiteral("%1"))
                      .arg(r.payments[std::size_t(s)]));
        }
        check(said && view.endOfHandLines().first().startsWith(QStringLiteral("A drawn hand, and ")),
              "mahjong riichi: a drawn hand names each seat ready or not, with its payment");
        mahjongPaint(view);
        view.deactivate();
    }

    // GHUB-0312: the score sheet's last row is the plates' totals, so it
    // starts from the starting points and shows the end-of-game sticks.
    {
        const auto lastRow = [](const QString& html) {
            std::array<int, mahjong::kSeats> row {};
            QRegularExpression cell(QStringLiteral("<td align='right'>(-?\\d+)</td>"));
            QList<int> all;
            for (auto m = cell.globalMatch(html); m.hasNext();)
                all.append(m.next().captured(1).toInt());
            for (int s = 0; s < mahjong::kSeats && all.size() >= mahjong::kSeats; ++s)
                row[std::size_t(s)] = all[all.size() - mahjong::kSeats + s];
            return row;
        };
        MahjongTableProbe oneHand;
        oneHand.resize(1200, 820);
        const bool restored = !won.isEmpty() && oneHand.restoreState(won);
        check(restored && lastRow(oneHand.scoreSheetHtml()) == oneHand.game().totals(),
              "mahjong riichi: the score sheet's running totals start from the starting points (GHUB-0312)");
        oneHand.deactivate();
        QSettings().setValue(QStringLiteral("mahjong4/length"), QStringLiteral("east"));
        MahjongTableProbe whole;
        whole.resize(1200, 820);
        whole.advanceForShot(100000);
        check(whole.game().over() && lastRow(whole.scoreSheetHtml()) == whole.game().totals(),
              "mahjong riichi: the finished game's score sheet ends on the plates' totals, sticks included (GHUB-0312)");
        whole.deactivate();
    }

    // GHUB-0316 (mahjong-36): a pool whose width was judged to fit is never
    // cut short with a "+N" because the riichi tile lies sideways. Held at
    // each size where the tiles are above the smallest the table draws.
    {
        std::vector<QByteArray> blobs;
        for (int k = 12; k <= 22; ++k) {
            const QByteArray blob = mahjongSaveWhere(
                [k](const mahjong::Hand& h) {
                    for (int s = 0; s < mahjong::kSeats; ++s)
                        if (h.riichi(s) && int(h.seat(s).pool.size()) >= k && h.riichiAt(s) + 1 < h.seat(s).pool.size())
                            return true;
                    return false;
                },
                RuleSetId::JapaneseRiichi);
            if (!blob.isEmpty())
                blobs.push_back(blob);
        }
        bool fits = !blobs.empty();
        int cut = 0;
        for (const QSize size : { QSize(3840, 2160), QSize(2560, 1440), QSize(1920, 1080), QSize(1600, 900), QSize(1200, 820) })
            for (const QByteArray& blob : blobs) {
                MahjongTableProbe view;
                view.resize(size);
                if (!view.restoreState(blob)) {
                    fits = false;
                    continue;
                }
                if (view.poolTileSize() > 10.0 + 1e-6)
                    for (int s = 0; s < mahjong::kSeats; ++s)
                        if (view.poolHidden(s) > 0)
                            ++cut;
                view.deactivate();
            }
        std::printf("     (mahjong-36: pools cut short though judged to fit: %d)\n", cut);
        check(fits && cut == 0, "mahjong riichi: a pool judged to fit is not cut short by the sideways tile (GHUB-0316)");
    }

    // GHUB-0313: after a kong the pick lands on the replacement tile, not on
    // whichever tile the old index now names.
    const QByteArray mayKong = mahjongSaveWhere([](const mahjong::Hand& h) {
        if (h.phase() != Phase::Turn || h.toMove() != 0)
            return false;
        for (const mahjong::Move& m : h.legalMoves(0))
            if (m.action == Action::ConcealedKong || m.action == Action::AddedKong)
                return true;
        return false;
    });
    {
        MahjongTableProbe view;
        view.resize(1200, 820);
        view.show();
        view.activate();
        bool landed = false;
        if (!mayKong.isEmpty() && view.restoreState(mayKong)) {
            pressKey(&view, Qt::Key_Left);
            pressKey(&view, Qt::Key_Left);
            const QStringList labels = view.buttonLabels();
            int button = -1;
            for (int b = 0; b < labels.size(); ++b)
                if (button < 0 && labels[b].startsWith(QStringLiteral("Kong of ")))
                    button = b;
            if (button >= 0 && view.pickedTile() >= 0) {
                pressKey(&view, Qt::Key(Qt::Key_1 + button));
                const mahjong::Hand* h = view.game().hand();
                landed = h != nullptr && h->phase() == Phase::Turn && h->toMove() == 0
                    && view.pickedTile() == int(mahjongShownHand(h->seat(0)).size()) - 1;
            }
        }
        check(landed, "mahjong table: after a kong the picked tile is the replacement you drew (GHUB-0313)");
        view.deactivate();
    }

    // GHUB-0314: a game past the restore's ceilings is not saved at all.
    {
        std::vector<mahjong::HandRecord> records(512);
        const bool atTheCeiling = MahjongTableView::fitsInSave(records);
        records.emplace_back();
        const bool pastHands = MahjongTableView::fitsInSave(records);
        records.resize(1);
        records[0].moves.resize(4097);
        check(atTheCeiling && !pastHands && !MahjongTableView::fitsInSave(records),
              "mahjong table: a game past the restore's ceilings is not saved (GHUB-0314)");
    }

    // The end of the game gives each total and its final score.
    QSettings().setValue(QStringLiteral("mahjong4/length"), QStringLiteral("east"));
    {
        MahjongTableProbe view;
        view.resize(1200, 820);
        view.advanceForShot(100000);
        const std::array<int, mahjong::kSeats> finals = view.game().finalScores();
        bool listed = view.game().over();
        for (int s = 0; s < mahjong::kSeats; ++s) {
            const int f = finals[std::size_t(s)];
            listed = listed
                && view.endOfHandLines().contains(QStringLiteral("%1: %2 points, final %3")
                                                      .arg(seats[s])
                                                      .arg(view.game().totals()[std::size_t(s)])
                                                      .arg(f > 0 ? QStringLiteral("+%1").arg(f) : QString::number(f)));
        }
        check(listed, "mahjong riichi: the end of the game lists each total and its final score");
        mahjongPaint(view);
        view.deactivate();
    }
    QSettings().remove(QStringLiteral("mahjong4/ruleSet"));
    QSettings().remove(QStringLiteral("mahjong4/length"));
}

void holdLineRedrawsItsBackdrop()
{
    Legibility& legibility = Legibility::instance();
    const bool wasEnabled = legibility.enabled();
    legibility.setEnabledForSession(false);
    HoldLineView game;
    const QSize size(600, 700);
    game.resize(size);
    game.show();
    drain();
    const QImage ordinary = renderOf(&game);

    legibility.setEnabledForSession(true);
    const QImage switched = renderOf(&game);
    // A resize forces the backdrop to be rebuilt. Compare at the original
    // size on the same field so the stars and the live objects match.
    game.resize(size + QSize(1, 1));
    game.resize(size);
    const QImage rebuilt = renderOf(&game);
    legibility.setEnabledForSession(false);
    check(switched == rebuilt && rebuilt != ordinary && renderOf(&game) == ordinary,
          "GHUB-0480 hold the line: switching Large play redraws the backdrop without a resize");
    legibility.setEnabledForSession(wasEnabled);
}

// ---- holdLinePausesAndKeepsItsTable (GHUB-0237) ----
//
// The rules are the self-test's. This is the view: its clock, its pause, the
// keys reaching it, and the saved table of best scores.
void holdLinePausesAndKeepsItsTable()
{
    QSettings().remove(QStringLiteral("holdline/best_scores"));
    HoldLineView game;
    game.resize(600, 700);
    game.show();
    check(game.focusPolicy() == Qt::StrongFocus, "hold the line: takes the keyboard");
    game.activate();
    check(activeTimers(&game) > 0, "hold the line: its clock runs while it is on screen");
    game.deactivate();
    check(activeTimers(&game) == 0, "hold the line: and stops when the hub leaves it");
    game.activate();

    QAction* pause = nullptr;
    for (QAction* a : game.gameActions())
        if (a->text() == QStringLiteral("Pause"))
            pause = a;
    check(pause != nullptr && pause->shortcut() == QKeySequence(Qt::Key_P),
          "hold the line: P pauses, as it does in Minesweeper");
    if (pause != nullptr) {
        pause->setChecked(true);
        check(activeTimers(&game) == 0, "hold the line: a paused game stops its clock");
        game.deactivate();
        game.activate();
        check(activeTimers(&game) == 0, "hold the line: and stays paused when you come back");
        pressKey(&game, Qt::Key_Space);
        check(game.field().phase() == HoldLineField::Phase::Ready,
              "hold the line: Space does not fire through the pause");
        pause->setChecked(false);
    }

    pressKey(&game, Qt::Key_Space);
    check(game.field().phase() == HoldLineField::Phase::Playing && game.field().shotInFlight(),
          "hold the line: Space starts the game and fires");
    check(Sound::instance().lastRequested() == QLatin1String(Sound::kZap),
          "hold the line: with the firing sound");
    check(game.saveState().isEmpty(), "hold the line: keeps no save, like Snake and Pinball");

    // Played to the end by the --shot pilot, a minute at a time.
    for (int i = 0; i < 30 && !game.field().over(); ++i)
        game.advanceForShot(60);
    check(game.field().over(), "hold the line: a game played on comes to an end");
    check(pause && !pause->isEnabled(), "hold the line: pause is disabled at game over");
    // A --shot run is not a game anyone played (GHUB-0287): the pilot's score
    // is shown on the panel but never stored.
    check(game.field().score() > 0, "hold the line: the pilot scored, so the next check means something");
    check(!QSettings().value(QStringLiteral("holdline/best_scores")).isValid(),
          "hold the line: a --shot run writes no best score");
    check(HoldLineView::highScores().isEmpty(), "hold the line: and the saved table stays empty");
    pressKey(&game, Qt::Key_Space);
    check(pause && pause->isEnabled(), "hold the line: restarting enables pause");
    check(game.field().phase() == HoldLineField::Phase::Ready && game.field().score() == 0,
          "hold the line: Space after the end starts a fresh game");
    // Played for real, with nobody at the keys, the score is stored.
    pressKey(&game, Qt::Key_Space);
    for (int i = 0; i < 400000 && !game.field().over(); ++i) {
        if (i % 20 == 0)
            pressKey(&game, Qt::Key_Space);   // keep firing, so there is a score
        game.tickForTest();
    }
    const QList<int> table = HoldLineView::highScores();
    check(game.field().over() && game.field().score() > 0 && !table.isEmpty()
              && table.first() == game.field().score(),
          "hold the line: a game played for real heads the saved table");
    check(QSettings().value(QStringLiteral("holdline/best_scores")).isValid(),
          "hold the line: and the table is written to the settings");
    // Behind the game-over panel the clock runs only until the last effect
    // has faded, as Pinball's stops at game over (runners-holdline-34).
    check(activeTimers(&game) > 0, "hold the line: the clock runs on while the game-over effects play");
    for (int i = 0; i < 600; ++i)
        game.tickForTest();
    check(activeTimers(&game) == 0, "hold the line: and stops once they have faded");
    game.deactivate();
    game.activate();
    check(activeTimers(&game) == 0, "hold the line: coming back to a finished game leaves it stopped");
    pressKey(&game, Qt::Key_Space);
    check(activeTimers(&game) > 0 && !game.field().over(),
          "hold the line: a new game starts the clock again");
    game.deactivate();
    QSettings().remove(QStringLiteral("holdline/best_scores"));
}

// ---- runnerPausesAndKeepsItsTable (GHUB-0240) ----
//
// The rules are the self-test's. This is the view: its clock, its pause, the
// keys reaching it, and the saved table of best scores.
void runnerPausesAndKeepsItsTable()
{
    QSettings().remove(QStringLiteral("runner/best_scores"));
    RunnerView game;
    game.resize(900, 560);
    game.show();
    check(game.focusPolicy() == Qt::StrongFocus, "ruin runner: takes the keyboard");
    {
        // The help texts quote the code's own numbers (runners-holdline-47).
        const auto quotes = [](const QString& rules) {
            return rules.contains(QStringLiteral("You have %1 hearts").arg(RunnerCourse::kHearts))
                   && rules.contains(QStringLiteral("%1 points for every coin").arg(RunnerCourse::kCoinPoints))
                   && rules.contains(QStringLiteral("Your %1 best scores").arg(RunnerView::kTableSize));
        };
        LaneView lanes;
        check(quotes(game.rulesText()) && quotes(lanes.rulesText()),
              "ruin runner: both help texts quote the hearts, coin points and table size from the code");
    }
    game.activate();
    check(activeTimers(&game) > 0, "ruin runner: its clock runs while it is on screen");
    game.deactivate();
    check(activeTimers(&game) == 0, "ruin runner: and stops when the hub leaves it");
    game.activate();

    QAction* pause = nullptr;
    for (QAction* a : game.gameActions())
        if (a->text() == QStringLiteral("Pause"))
            pause = a;
    check(pause != nullptr && pause->shortcut() == QKeySequence(Qt::Key_P),
          "ruin runner: P pauses, as in every game that pauses");
    if (pause != nullptr) {
        pause->setChecked(true);
        check(activeTimers(&game) == 0, "ruin runner: a paused run stops its clock");
        game.deactivate();
        game.activate();
        check(activeTimers(&game) == 0, "ruin runner: and stays paused when you come back");
        pressKey(&game, Qt::Key_Space);
        check(game.course().phase() == RunnerCourse::Phase::Ready,
              "ruin runner: Space does not start a paused run");
        pause->setChecked(false);
    }

    pressKey(&game, Qt::Key_Space);
    check(game.course().phase() == RunnerCourse::Phase::Running && !game.course().airborne(),
          "ruin runner: Space starts the run");
    pressKey(&game, Qt::Key_Up);
    check(game.course().airborne() && Sound::instance().lastRequested() == QLatin1String(Sound::kJump),
          "ruin runner: Up jumps, with the jump sound");
    check(game.saveState().isEmpty(), "ruin runner: keeps no save, like Snake and Hold the Line");

    // With nobody at the keys the run ends; the course's own pilot never would.
    game.runUnattendedForTest(300.0);
    check(game.course().over(), "ruin runner: a run nobody plays comes to an end");
    const QList<int> table = RunnerView::highScores();
    check(game.course().score() > 0 && !table.isEmpty() && table.first() == game.course().score(),
          "ruin runner: its score heads the saved table");
    // The game-over panel and its table, painted end to end.
    QPixmap shot(game.size());
    game.render(&shot);
    pressKey(&game, Qt::Key_Space);
    check(game.course().phase() == RunnerCourse::Phase::Ready && game.course().score() == 0,
          "ruin runner: Space after the end starts a fresh run");
    game.deactivate();
    QSettings().remove(QStringLiteral("runner/best_scores"));
}

// ---- twistyGuideShowsTheWay (GHUB-0448) ----
//
// The arrow can be seen from any side, a drag along it makes the turn it asks
// for, and following it solves the cube. Other shapes are told it is not for
// them, and the choice is kept.
void twistyGuideShowsTheWay()
{
    QSettings().remove(QStringLiteral("twisty"));
    {
        TwistyView game;
        game.resize(1390, 1000);
        game.show();
        game.settle();
        QAction* guide = nullptr;
        for (QAction* a : game.gameActions())
            if (a->shortcut() == QKeySequence(Qt::Key_H))
                guide = a;
        check(guide != nullptr && guide->isCheckable() && !guide->isChecked() && !game.guideArrow(),
              "twisty guide: off until it is asked for, on the H key");
        if (guide == nullptr)
            return;
        guide->trigger();
        check(game.guideArrow().has_value() && !game.guideText().isEmpty(),
              "twisty guide: the next turn has an arrow and words");
        check(QSettings().value(QStringLiteral("twisty/guide")).toBool(), "twisty guide: the choice is kept");

        // From every side the arrow is big enough to follow and inside the
        // window, and where it lies on the cube, a drag along it is its turn.
        int small = 0;
        int outside = 0;
        int offPuzzle = 0;
        const twisty::Puzzle cube(twisty::Shape::Cube3);
        const QRectF area = game.puzzleArea();
        for (int yaw = -180; yaw < 180; yaw += 15) {
            for (int pitch = -80; pitch <= 80; pitch += 20) {
                const twisty::Camera camera = twisty::Camera::fitting(cube, area, yaw, pitch);
                for (const int layer : { 0, 2, 3, 5, 6, 8 }) {
                    for (const bool clockwise : { false, true }) {
                        const twisty::TurnArrow arrow = twisty::turnArrow(cube, camera, { layer, clockwise });
                        const QRectF box = arrow.outline.boundingRect();
                        small += std::hypot(box.width(), box.height()) < 0.25 * area.height() ? 1 : 0;
                        outside += QRectF(game.rect()).contains(box) ? 0 : 1;
                        offPuzzle += arrow.onPuzzle ? 0 : 1;
                    }
                }
            }
        }
        std::printf("      twisty guide: arrows from every side: %d small, %d outside, %d round the cube\n", small,
                    outside, offPuzzle);
        check(small == 0 && outside == 0, "twisty guide: from every side the arrow can be seen, whichever layer turns");
        check(offPuzzle > 0, "twisty guide: with the layer end on it goes round the cube");

        // A different turn, and one taken back, part-way there.
        int turns = 0;
        int missed = 0;
        bool words = true;
        while (!game.puzzle().solved() && turns < 200) {
            const std::optional<twisty::TurnArrow> arrow = game.guideArrow();
            if (!arrow)
                break;
            words = words && !game.guideText().isEmpty();
            if (turns == 20) {
                game.playTurn({ 1, true });
                game.settle();
                ++turns;
                continue;
            }
            const twisty::Move asked = *game.guide().next();
            missed += !arrow->onPuzzle || !game.turnFrom(game.stickerAt(arrow->from), arrow->towards - arrow->from)
                    || game.puzzle().history().back() != asked
                ? 1
                : 0;
            if (missed > 0)
                break;
            game.settle();
            ++turns;
        }
        std::printf("      twisty guide: solved in %d turns by dragging along the arrows\n", turns);
        check(missed == 0, "twisty guide: dragging along the arrow makes the turn it asks for");
        check(game.puzzle().solved() && words, "twisty guide: and arrow by arrow the cube is solved");
        check(!game.guideArrow(), "twisty guide: a solved cube needs no more arrows");

        game.setShape(twisty::Shape::Cube4);
        game.settle();
        check(!game.guideArrow() && game.guideText().contains(QStringLiteral("only for the 3×3")),
              "twisty guide: on another shape it says it is only for the 3x3");
        if (letterWidthPerEm(game.font()) < kStubLetterWidth) {
            game.setShape(twisty::Shape::Cube3);
            game.settle();
            for (const QSize size : { QSize(760, 680), QSize(1390, 1000), QSize(3840, 2100) }) {
                game.resize(size);
                renderOf(&game);
                check(game.guideRoom().adjusted(-1, -1, 1, 1).contains(game.guidePlate()) && !game.guidePlate().isEmpty(),
                      "twisty guide: the words keep to the room left for them");
            }
        }
    }
    TwistyView again;
    again.setShape(twisty::Shape::Cube3);
    again.settle();
    check(again.guideArrow().has_value(), "twisty guide: it is still on the next time");
    QSettings().remove(QStringLiteral("twisty"));
}

// ---- twistyGuidedSolveSetsNoBestTime (GHUB-0465) ----
//
// A solve the guide helped with is no record. One arrow is enough, however soon
// it is put away, and the save remembers it; the next scramble starts clean.
void twistyGuidedSolveSetsNoBestTime()
{
    const QString key = QStringLiteral("twisty/best_time_3x3");
    const auto forget = [] {
        QSettings().remove(QStringLiteral("twisty"));
        Scores::instance().clear();
    };
    // Undoes the scramble, with one extra turn and its reverse first, so there
    // is always a turn already made when `midway` runs.
    const auto solve = [](TwistyView& game, const std::function<void()>& midway) {
        game.playTurn({ 0, true });
        game.settle();
        midway();
        game.playTurn({ 0, false });
        const std::vector<twisty::Move> scramble = game.puzzle().scrambleMoves();
        for (auto it = scramble.rbegin(); it != scramble.rend(); ++it)
            game.playTurn({ it->layer, !it->clockwise });
        game.settle();
    };
    const auto start = [](TwistyView& game) {
        game.resize(1390, 1000);
        game.show();
        game.activate();
        game.settle();
    };

    forget();
    {
        TwistyView game;
        start(game);
        solve(game, [&game] {
            game.setGuide(true);
            game.setGuide(false);
        });
        check(game.puzzle().solved() && !Scores::instance().has(key), "twisty guided: one arrow, and no best time is kept");
        check(game.guideText().contains(QLatin1String("without the guide")) && !game.guideArrow(),
              "twisty guided: the words on the cube say why");
        renderOf(&game);
        check(!game.guidePlate().isEmpty() && QRectF(game.rect()).contains(game.guidePlate()),
              "twisty guided: and they are painted");
        game.setShape(twisty::Shape::Cube3);
        game.settle();
        check(game.guideText().isEmpty(), "twisty guided: a new scramble clears them");
        solve(game, [] {});
        check(game.puzzle().solved() && Scores::instance().has(key), "twisty guided: and its solve sets a best time again");
        check(game.guideText().isEmpty(), "twisty guided: with nothing to explain");
        game.hide();
    }
    forget();
    for (const bool guided : { true, false }) {
        QByteArray kept;
        std::vector<twisty::Move> scramble;
        {
            TwistyView game;
            start(game);
            if (guided) {
                game.setGuide(true);
                game.setGuide(false);
            }
            game.playTurn({ 0, true });
            game.settle();
            kept = game.saveState();
        }
        TwistyView back;
        start(back);
        check(back.restoreState(kept), "twisty guided: the half-solved cube comes back");
        solve(back, [&back] {
            back.playTurn({ 0, false });
            back.settle();
        });
        check(back.puzzle().solved() && Scores::instance().has(key) == !guided,
              guided ? "twisty guided: closing and reopening does not hide the guide's help"
                     : "twisty guided: an unguided one still sets a best time");
        back.hide();
    }
    forget();
    {
        // A save from before the guide was counted has no mark: unguided. The
        // same save as version 1 wrote it, a byte shorter.
        QByteArray old;
        {
            TwistyView game;
            start(game);
            game.playTurn({ 0, true });
            game.settle();
            old = game.saveState();
        }
        old.chop(1);
        old[3] = 1;
        TwistyView back;
        start(back);
        check(back.restoreState(old), "twisty guided: a save from before the mark still loads");
        solve(back, [&back] {
            back.playTurn({ 0, false });
            back.settle();
        });
        check(back.puzzle().solved() && Scores::instance().has(key), "twisty guided: and counts as unguided");
        back.hide();
    }
    forget();
}

// ---- twistyTurnsByDragAndKey (GHUB-0253) ----
//
// A drag on a sticker turns its layer, Shift and an arrow turns the framed
// sticker's layer, Undo takes a turn back, leaving the game finishes any
// turn in flight and stops every clock, and a solve records a best time.
void twistyTurnsByDragAndKey()
{
    QSettings().remove(QStringLiteral("twisty"));
    TwistyView game;
    game.resize(800, 700);
    game.show();
    pump(20);
    check(game.focusPolicy() == Qt::StrongFocus, "twisty: takes the keyboard");
    game.activate();

    // A sticker facing the eye, found where it is drawn.
    int sticker = -1;
    for (int i = 0; i < int(game.puzzle().stickers().size()) && sticker < 0; ++i)
        if (game.stickerAt(game.stickerCentre(i)) == i)
            sticker = i;
    check(sticker >= 0, "twisty: a sticker can be found where it is drawn");
    if (sticker < 0)
        return;

    const QPointF from = game.stickerCentre(sticker);
    dragBetween(&game, from, from + QPointF(70, 0));
    check(game.puzzle().moveCount() == 1, "twisty: a drag across a sticker turns one layer");
    check(game.animating() && activeTimers(&game) > 0, "twisty: and the turn is shown turning");
    game.deactivate();
    check(!game.animating() && activeTimers(&game) == 0,
          "twisty: leaving the game finishes the turn and stops every clock");
    game.activate();

    QKeyEvent shiftRight(QEvent::KeyPress, Qt::Key_Right, Qt::ShiftModifier);
    QCoreApplication::sendEvent(&game, &shiftRight);
    check(game.puzzle().moveCount() == 2, "twisty: Shift and an arrow turns the framed sticker's layer");
    pressKey(&game, Qt::Key_Left);
    check(game.cursorSticker() >= 0, "twisty: the arrows move the frame");

    QAction* undo = nullptr;
    for (QAction* a : game.gameActions())
        if (a->text() == QStringLiteral("Undo"))
            undo = a;
    check(undo != nullptr && undo->shortcut() == QKeySequence(QKeySequence::Undo), "twisty: Undo is on Ctrl+Z");
    if (undo != nullptr)
        undo->trigger();
    game.settle();
    check(game.puzzle().moveCount() == 1, "twisty: Undo takes back the last turn");

    // Solve it: play the turns made so far and the scramble back in reverse.
    std::vector<twisty::Move> back(game.puzzle().history().rbegin(), game.puzzle().history().rend());
    const auto& scramble = game.puzzle().scrambleMoves();
    back.insert(back.end(), scramble.rbegin(), scramble.rend());
    for (const twisty::Move& m : back)
        game.playTurn({ m.layer, !m.clockwise });
    game.settle();
    check(game.puzzle().solved(), "twisty: played back, the puzzle is solved");
    check(game.saveState().isEmpty(), "twisty: a solved puzzle is not saved");
    check(Scores::instance().has(QStringLiteral("twisty/best_time_3x3")), "twisty: a solve records a best time");
    const int before = game.puzzle().moveCount();
    game.playTurn({ 0, true });
    check(game.puzzle().moveCount() == before, "twisty: a solved puzzle takes no more turns");
    game.deactivate();
    QSettings().remove(QStringLiteral("twisty"));
}

void twistyResumesPausedSave()
{
    QSettings().remove(QStringLiteral("twisty"));
    const auto open = [](TwistyView& game) {
        game.addActions(game.gameActions());
        game.show();
        game.activateWindow();
        game.activate();
        QCoreApplication::processEvents();
    };

    QByteArray saved;
    {
        TwistyView game;
        open(game);
        game.settle();
        game.playTurn({ 0, true });
        game.settle();
        pressKey(&game, Qt::Key_P);
        saved = game.saveState();
    }

    TwistyView reopened;
    const bool restored = reopened.restoreState(saved);
    check(restored, "twisty pause: the saved game loads");
    if (restored) {
        open(reopened);
        const int before = reopened.puzzle().moveCount();
        reopened.playTurn({ 0, true });
        check(reopened.puzzle().moveCount() == before,
              "twisty pause: the reopened game is paused before pressing P");
        pressKey(&reopened, Qt::Key_P);
        reopened.playTurn({ 0, true });
        check(reopened.puzzle().moveCount() == before + 1,
              "twisty pause: the first P after reopening lets the player turn a layer");
    }
    QSettings().remove(QStringLiteral("twisty"));
}

// ---- canastaSavesCarryTheirOwnLayout (GHUB-0283) ----
//
// canasta-view-01. Versions 1 to 11 of the save said nothing about how many
// engine tails and view fields followed; the version stood for both, worked
// out from Engine::kTail, so the next house rule would have misread every one.
// The legacy versions are now fixed meanings, and a new save carries its counts.
void canastaSavesCarryTheirOwnLayout()
{
    QSettings().setValue(QStringLiteral("canasta/showHints"), false);
    CanastaView preferences;
    for (QAction* action : preferences.gameActions()) {
        if (action->text() == QStringLiteral("Hints")) {
            check(!action->isChecked(), "canasta: Hints reads the saved choice");
            action->setChecked(true);
            check(QSettings().value(QStringLiteral("canasta/showHints")).toBool(),
                  "canasta: Hints writes the new choice");
        }
        if (action->text() == QStringLiteral("House rules…")) {
            Legibility::instance().setEnabled(true);
            QTimer::singleShot(0, [&preferences] {
                auto* dialog = qobject_cast<QDialog*>(QApplication::activeModalWidget());
                if (dialog == nullptr)
                    return;
                auto* scroll = dialog->findChild<QScrollArea*>();
                check(dialog->font().pointSizeF() > preferences.font().pointSizeF()
                          && scroll != nullptr && scroll->maximumHeight() > 560,
                      "canasta: Large grows the House form and scroll limit");
                dialog->reject();
            });
            action->trigger();
            Legibility::instance().setEnabled(false);
        }
    }
    canasta::Engine e;
    e.newGame(5u);
    const auto blobOf = [&e](quint32 version, std::optional<std::pair<int, int>> counts,
                             int viewFields) {
        QByteArray blob;
        QDataStream out(&blob, QIODevice::WriteOnly);
        out.setVersion(QDataStream::Qt_6_0);
        out << version;
        if (counts)
            out << qint32(counts->first) << qint32(counts->second);
        // Engine::save writes every tail this build has. The legacy cases
        // below are eight-tail saves, so they hold only while kTail is 8; the
        // committed corpus (tests/saves/Canasta.bin) keeps covering them after.
        e.save(out);
        out << qint32(1) << false << qint32(5000) << true;
        if (viewFields >= 1)
            for (int seat = 0; seat < canasta::kSeats; ++seat)
                out << qint32(0) << qint32(-1);
        if (viewFields >= 2)
            out << qint8(CanastaView::kHandRow) << qint8(0);
        return blob;
    };
    const auto loads = [](const QByteArray& blob) {
        CanastaView view;
        return view.restoreState(blob);
    };
    check(loads(blobOf(9, {}, 0)), "canasta layout: a version 9 save (8 tails, no view fields) loads");
    check(loads(blobOf(10, {}, 1)), "canasta layout: a version 10 save (the budget) loads");
    check(loads(blobOf(11, {}, 2)), "canasta layout: a version 11 save (budget and cursor) loads");
    check(loads(blobOf(12, std::pair { canasta::Engine::kTail, 1 }, 1)),
          "canasta layout: a counted save says how many view fields it holds");
    check(!loads(blobOf(12, std::pair { canasta::Engine::kTail + 1, 2 }, 2)),
          "canasta layout: a save with more engine tails than this build knows is refused");

    // Loading is not enough: a misaligned read can still "load", with the level
    // and target taken from the wrong bytes. Every format ends level, rule
    // set, target, sort, budget, cursor, so the committed version 10 save's
    // last 42 bytes (no cursor) must come back as the 42 before a re-save's
    // two cursor bytes.
    {
        QFile corpus(QDir(corpusDir()).filePath(QStringLiteral("Canasta.bin")));
        const bool opened = corpus.open(QIODevice::ReadOnly);
        const QByteArray stored = corpus.readAll();
        CanastaView view;
        check(opened && stored.size() > 44 && stored.left(4) == QByteArray("\0\0\0\x0a", 4)
                  && view.restoreState(stored)
                  && view.saveState().right(44).left(42) == stored.right(42),
              "canasta layout: the committed version 10 save keeps its level, target and budget");
    }

    // And what this build writes reads back to the same thing.
    CanastaView source;
    source.resize(1200, 700);
    const QByteArray saved = source.saveState();
    CanastaView copy;
    check(!saved.isEmpty() && copy.restoreState(saved) && copy.saveState() == saved,
          "canasta layout: a save written now reads back unchanged");
}

// GHUB-0311 (puzzles-arcade-13). Every tile value up to the largest the
// board allows fits inside its tile with large play off. 131072 was drawn
// wider than its tile at 4K, cut off at both ends.
class Twenty48Probe : public Twenty48View
{
public:
    using Twenty48View::tileFont;
};

void twenty48EveryTileNumberFits()
{
    Legibility::instance().setEnabledForSession(false);
    Twenty48Probe view;
    bool fits = true;
    for (const double cell : { 120.0, 240.0, 480.0 }) {
        for (int v = 2; v <= Twenty48Board::kMaxTile; v *= 2) {
            const QString text = QString::number(v);
            const double wide = QFontMetricsF(view.tileFont(v, cell)).horizontalAdvance(text);
            if (wide > cell) {
                std::printf("      2048: %d is %.1f wide in a %.0f tile\n", v, wide, cell);
                fits = false;
            }
        }
    }
    check(fits, "2048: every tile number fits its tile, up to the largest tile");
}

// GHUB-0283 (puzzles-arcade-04). A stuck 2048 board is a finished game, and
// saveState() writes nothing for one; restoring it left a board that never
// showed its end, since only a push checks for one.
void twenty48RefusesAStuckSave()
{
    const auto blobOf = [](const std::array<int, 16>& cells) {
        QByteArray blob;
        QDataStream out(&blob, QIODevice::WriteOnly);
        out.setVersion(QDataStream::Qt_6_0);
        out << quint32(1) << qint32(0) << false;
        for (int v : cells)
            out << qint32(v);
        return blob;
    };
    std::array<int, 16> stuck {};
    for (int i = 0; i < 16; ++i)
        stuck[std::size_t(i)] = ((i / 4 + i % 4) % 2 == 0) ? 2 : 4;
    Twenty48View view;
    check(!view.restoreState(blobOf(stuck)), "2048 restore: a full board with no move left is refused");
    stuck[5] = 0;
    check(view.restoreState(blobOf(stuck)), "2048 restore: the same board with a space in it loads");
}

// ---- heartsRestoreTrustsTheTableNotTheFlags (GHUB-0283) ----
//
// canasta-core-hearts-03 and -05. A hand-written view save: version 2, the
// engine, the cards lifted for the pass, awaitingCollect, announced, cursor.
namespace {
QByteArray heartsViewBlob(const std::array<std::vector<Card>, 4>& hands,
                          const std::vector<std::pair<int, Card>>& trick, HeartsEngine::Phase phase,
                          int current, int leader, const std::vector<Card>& selected,
                          bool awaitingCollect)
{
    QByteArray blob;
    QDataStream out(&blob, QIODevice::WriteOnly);
    out.setVersion(QDataStream::Qt_6_0);
    out << quint32(2);
    for (const std::vector<Card>& h : hands)
        cardcodec::writePile(out, h);
    for (int p = 0; p < 4; ++p)
        cardcodec::writePile(out, {});   // no stored passes
    for (int i = 0; i < 8; ++i)
        out << qint32(0);                // totals, then this hand's points
    out << qint32(trick.size());
    for (const std::pair<int, Card>& played : trick) {
        out << qint8(played.first);
        cardcodec::writeCard(out, played.second);
    }
    out << qint8(phase) << qint32(0) << qint8(current) << qint8(leader) << qint8(-1) << qint8(0)
        << qint8(0);
    cardcodec::writePile(out, selected);
    out << qint8(awaitingCollect ? 1 : 0) << qint8(0) << qint8(0);
    return blob;
}
} // namespace

// GHUB-0291 (hub-17). Scores reads the stored file before it records, so a
// best written by another copy of the hub is not overwritten by a lower one.
void scoresReadTheFileBeforeRecording()
{
    const QString key = QStringLiteral("scorestest/best_points");
    QSettings().remove(key);
    check(Scores::instance().recordHigh(key, 300), "scores: a first result is a best");
    // Another copy of the hub writes 900. Settings objects in one process
    // share one cache, so the other copy is played by editing the file itself.
    const QString path = QSettings().fileName();
    QFile f(path);
    if (!f.exists()) {
        // Windows keeps settings in the registry: there is no file to edit.
        std::printf("      scores: no settings file here, the other copy is not played\n");
        QSettings().remove(key);
        return;
    }
    check(f.open(QIODevice::ReadOnly), "scores: the settings file opens");
    QByteArray text = f.readAll();
    f.close();
    check(text.contains("best_points=300"), "scores: the file holds the 300");
    text.replace("best_points=300", "best_points=900");
    check(f.open(QIODevice::WriteOnly | QIODevice::Truncate) && f.write(text) == text.size(),
          "scores: the other copy's 900 is written");
    f.close();
    // A later time, so the change is seen however coarse the clock is.
    check(f.open(QIODevice::ReadWrite)
              && f.setFileTime(QDateTime::currentDateTime().addSecs(5),
                               QFileDevice::FileModificationTime),
          "scores: the file's time moves on");
    f.close();
    check(!Scores::instance().recordHigh(key, 600),
          "scores: 600 is not a best over the 900 another copy stored");
    check(QSettings().value(key).toInt() == 900, "scores: and the 900 survives");
    QSettings().remove(key);
}

void heartsRestoreTrustsTheTableNotTheFlags()
{
    std::array<std::vector<Card>, 4> hands;
    const std::vector<Card> pack = makeDeck(1, 4);
    for (std::size_t i = 0; i < pack.size(); ++i)
        hands[i / 13].push_back(pack[i]);

    {
        HeartsView view;
        check(!view.restoreState(heartsViewBlob(hands, {}, HeartsEngine::Phase::Playing, 0, 0,
                                                { hands[0].front() }, false)),
              "hearts: no lifted cards during play");
    }

    // A selection naming one card twice: confirmPass() would hand it on twice.
    {
        const std::vector<Card>& mine = hands[0];
        HeartsView view;
        check(view.restoreState(heartsViewBlob(hands, {}, HeartsEngine::Phase::Passing, 0, 0,
                                               { mine[0], mine[1], mine[2] }, false)),
              "hearts restore: three different cards lifted for the pass load");
        HeartsView twice;
        check(!twice.restoreState(heartsViewBlob(hands, {}, HeartsEngine::Phase::Passing, 0, 0,
                                                 { mine[0], mine[0], mine[1] }, false)),
              "hearts restore: a pass selection naming one card twice is refused");
    }

    // A full trick whose last card was yours, saved without the collect flag:
    // nothing was left to collect it, and the table sat waiting for your turn.
    {
        std::array<std::vector<Card>, 4> held = hands;
        std::vector<std::pair<int, Card>> trick;
        for (const int seat : { 1, 2, 3, 0 }) {
            trick.emplace_back(seat, held[std::size_t(seat)].back());
            held[std::size_t(seat)].pop_back();
        }
        HeartsView view;
        view.resize(1000, 660);
        view.show();
        check(view.restoreState(heartsViewBlob(held, trick, HeartsEngine::Phase::Playing, 0, 1, {},
                                               false)),
              "hearts restore: a full trick saved without the collect flag loads");
        check(!view.captionText().contains(QLatin1String("Your turn")), "hearts: full trick waits for nobody");
        view.activate();
        pump(3000);
        HeartsEngine after;
        {
            QDataStream in(view.saveState());
            in.setVersion(QDataStream::Qt_6_0);
            quint32 version = 0;
            in >> version;
            after.load(in);
        }
        check(after.tricksPlayed() == 1,
              "hearts restore: and the full trick is collected rather than left on the table");
        view.deactivate();
    }
}


// ---- heartsHoldHandComputerLeadsAfterTheDeal (GHUB-0292) ----
//
// canasta-core-hearts-01. A Hold hand starts in the play phase, and step()
// returned while the deal was still in the air without restarting its
// single-shot clock, so a computer holding the two of clubs never led.
namespace {
HeartsEngine heartsEngineOf(const HeartsView& view)
{
    HeartsEngine engine;
    QDataStream in(view.saveState());
    in.setVersion(QDataStream::Qt_6_0);
    quint32 version = 0;
    in >> version;
    engine.load(in);
    return engine;
}
} // namespace

void heartsShowsTheCurrentTurnAndRefusal()
{
    struct Probe : HeartsView {
        using HeartsView::handCardRect;
        using HeartsView::trickCardRect;
        using HeartsView::seatLabelRect;
    };
    QSettings().setValue(QStringLiteral("hearts/level"), QStringLiteral("unknown"));
    QSettings().remove(QStringLiteral("hearts/say_why"));
    Probe view;
    QSettings().remove(QStringLiteral("hearts/level"));
    auto* medium = view.findChild<QAction*>(QStringLiteral("hearts-level-medium"));
    check(medium && medium->isChecked(), "hearts: unknown level ticks Medium");
    auto* easy = view.findChild<QAction*>(QStringLiteral("hearts-level-easy"));
    check(easy && easy->toolTip().contains(QLatin1String("high")) && view.rulesText().contains(QLatin1String("follow suit, they play high")),
          "hearts: Easy explains following high without points");

    std::array<std::vector<Card>, 4> hands;
    const auto pack = makeDeck(1, 4);
    for (std::size_t i = 0; i < pack.size(); ++i)
        hands[i / 13].push_back(pack[i]);
    std::swap(hands[0].back(), hands[3].back());
    view.resize(1900, 564);
    view.show();
    check(view.restoreState(heartsViewBlob(hands, {}, HeartsEngine::Phase::Passing, 3, 0, {}, false)),
          "hearts: passing after East won loads");
    const QRect label = view.seatLabelRect(3).toAlignedRect();
    const QImage passing = renderOf(&view).copy(label);
    check(view.restoreState(heartsViewBlob(hands, {}, HeartsEngine::Phase::Passing, 0, 0, {}, false))
              && renderOf(&view).copy(label) == passing, "hearts: passing ignores last winner for gold name");
    check(view.restoreState(heartsViewBlob(hands, {}, HeartsEngine::Phase::Playing, 3, 3, {}, false)),
          "hearts: East leads the two of clubs");
    auto* timer = view.findChild<QTimer*>();
    QMetaObject::invokeMethod(timer, "timeout");
    const QImage why = renderOf(&view);
    const QRect trick = view.trickCardRect(0).toAlignedRect().adjusted(1, 1, -1, -1);
    const QByteArray played = view.saveState();
    clickAt(&view, view.handCardRect(0).topLeft() + QPointF(5, 5), Qt::LeftButton);
    const QString refusal = view.captionText();
    check(refusal.contains(QLatin1String("follow")) && renderOf(&view) != why,
          "hearts: refusal replaces Say Why on ordinary felt");
    QMetaObject::invokeMethod(timer, "timeout");
    check(view.captionText() == refusal, "hearts: idle turn tick keeps refusal");
    check(view.restoreState(played) && !played.isEmpty(), "hearts: restore without Say Why");
    const QImage plain = renderOf(&view);
    check(why != plain && why.copy(trick) == plain.copy(trick),
          "hearts: Say Why leaves the trick clear on short tables");
}

// GHUB-0441: Hearts' level is chosen on the toolbar and kept, the line
// saying why a computer played comes with Say Why on, and Undo takes back
// your last card.
void heartsLevelsUndoAndWhy()
{
    QSettings().remove(QStringLiteral("hearts/level"));
    QSettings().remove(QStringLiteral("hearts/say_why"));
    HeartsView view;
    view.resize(1390, 1130);
    view.show();
    view.activate();
    drain();
    QAction* hard = nullptr;
    QAction* undo = nullptr;
    QAction* sayWhy = nullptr;
    for (QAction* a : view.gameActions()) {
        if (a->objectName() == QLatin1String("hearts-level-hard"))
            hard = a;
        if (a->objectName() == QLatin1String("hearts-say-why"))
            sayWhy = a;
        if (a->text() == QLatin1String("Undo"))
            undo = a;
    }
    check(view.level() == HeartsEngine::Level::Medium && hard != nullptr && undo != nullptr && sayWhy != nullptr
              && sayWhy->isChecked(),
          "hearts levels: Medium to begin with, Say Why on, and an Undo button");
    if (hard == nullptr || undo == nullptr)
        return;
    hard->trigger();
    check(view.level() == HeartsEngine::Level::Hard
              && QSettings().value(QStringLiteral("hearts/level")).toString() == QLatin1String("hard"),
          "hearts levels: choosing Hard is kept");
    {
        HeartsView again;
        check(again.level() == HeartsEngine::Level::Hard, "hearts levels: the next game opens at Hard");
    }

    for (int i = 0; i < 3; ++i) {
        pressKey(&view, Qt::Key_Space);
        pressKey(&view, Qt::Key_Right);
    }
    pressKey(&view, Qt::Key_Return);
    const auto myTurn = [&view] {
        const HeartsEngine e = heartsEngineOf(view);
        return e.phase() == HeartsEngine::Phase::Playing && e.currentPlayer() == 0 && !e.trickComplete();
    };
    for (int waited = 0; waited < 30'000 && !myTurn(); waited += 100)
        pump(100);
    const HeartsEngine atTurn = heartsEngineOf(view);
    const bool computerPlayed = !atTurn.trick().empty() || atTurn.tricksPlayed() > 0;
    std::printf("      hearts why: \"%s\"\n", qPrintable(view.whyLine()));
    check(myTurn() && (!computerPlayed || view.whyLine().contains(QLatin1String(" played the "))),
          "hearts why: a computer's card comes with a line saying why");
    const std::size_t before = atTurn.hand(0).size();
    // The pass left the cursor on the fourth card, so a deal whose only legal
    // cards sit left of it would never be tried. Start the walk at the first.
    for (std::size_t i = 0; i < before; ++i)
        pressKey(&view, Qt::Key_Left);
    for (int i = 0; i < 14 && heartsEngineOf(view).hand(0).size() == before; ++i) {
        pressKey(&view, Qt::Key_Space);
        pressKey(&view, Qt::Key_Right);
    }
    check(heartsEngineOf(view).hand(0).size() == before - 1 && undo->isEnabled(),
          "hearts undo: after your card, Undo is offered");
    undo->trigger();
    const HeartsEngine back = heartsEngineOf(view);
    check(back.hand(0).size() == before && back.currentPlayer() == 0 && !undo->isEnabled(),
          "hearts undo: your card comes back, and it is your turn again");
    view.deactivate();
    QSettings().remove(QStringLiteral("hearts/level"));
}

void heartsHoldHandComputerLeadsAfterTheDeal()
{
    // Three hands played right out, so the next one is the fourth: Hold.
    HeartsEngine engine;
    for (int hand = 0; hand < 3; ++hand) {
        if (hand > 0)
            engine.nextHand();
        int guard = 0;
        while (engine.phase() != HeartsEngine::Phase::HandOver && guard++ < 400) {
            if (engine.phase() == HeartsEngine::Phase::Passing) {
                for (int p = 0; p < HeartsEngine::kPlayers; ++p)
                    engine.setPass(p, engine.chooseAiPass(p));
                engine.executePass();
                continue;
            }
            if (engine.trickComplete()) {
                engine.collectTrick();
                continue;
            }
            engine.playCard(engine.currentPlayer(), engine.chooseAiCard(engine.currentPlayer()));
        }
    }
    check(engine.phase() == HeartsEngine::Phase::HandOver && engine.handNumber() == 2,
          "hearts hold hand: three hands play out to the third hand-over");
    QByteArray over;
    {
        QDataStream out(&over, QIODevice::WriteOnly);
        out.setVersion(QDataStream::Qt_6_0);
        out << quint32(1);
        engine.save(out);
        cardcodec::writePile(out, {});
        out << qint8(0) << qint8(0);
    }

    // The next deal comes from the view's own seed; walk seeds until a
    // computer seat holds the two of clubs.
    bool found = false;
    for (unsigned seed = 1; seed < 200 && !found; ++seed) {
        pinDealSeed(seed);
        HeartsView view;
        view.resize(1000, 660);
        if (!view.restoreState(over))
            continue;
        QAction* next = nullptr;
        for (QAction* a : view.gameActions())
            if (a->text() == QStringLiteral("Next Hand"))
                next = a;
        if (next == nullptr)
            break;
        next->trigger();
        const HeartsEngine dealt = heartsEngineOf(view);
        if (dealt.passDirection() != HeartsEngine::PassDirection::Hold
            || dealt.phase() != HeartsEngine::Phase::Playing || dealt.currentPlayer() == 0)
            continue;
        found = true;
        check(view.flightsInTheAir() > 0, "hearts hold hand: the deal is in the air");
        // The deal lands and the computer leads on the clock, so a stall of a
        // busy machine can outlast a fixed wait; wait for the lead itself.
        check(pumpUntil([&view] {
                  const HeartsEngine later = heartsEngineOf(view);
                  return !later.trick().empty() || later.tricksPlayed() > 0;
              }, 20000),
              "hearts hold hand: a computer holding the two of clubs leads once the deal lands");
    }
    check(found, "hearts hold hand: some seed gives a computer the two of clubs");
    unpinDealSeed();
}

// ---- spiderDealRowPutsTheHeldRunBack (GHUB-0294) ----
//
// solitaire-02. Deal Row while a run was held dealt under the held cards;
// Undo then lost them and the save refused itself.
void spiderDealRowPutsTheHeldRunBack()
{
    SpiderView spider;
    spider.resize(900, 640);
    spider.show();
    for (int i = 0; i < 300 && spider.hasPendingAnimation(); ++i)
        pump(20);
    pressKey(&spider, Qt::Key_Space);
    check(spider.holdingARun(), "spider deal while held: Space picks a card up");
    QAction* deal = nullptr;
    for (QAction* a : spider.gameActions())
        if (a->text() == QStringLiteral("Deal Row"))
            deal = a;
    check(deal != nullptr, "spider deal while held: the toolbar offers Deal Row");
    if (deal == nullptr)
        return;
    deal->trigger();
    check(!spider.holdingARun(), "spider deal while held: the held card goes back first");
    SpiderView resumed;
    check(resumed.restoreState(spider.saveState()),
          "spider deal while held: and the table after the deal saves and loads");
    for (QAction* a : spider.gameActions())
        if (a->text() == QStringLiteral("Undo"))
            a->trigger();
    // Undoing the row returns the untouched opening deal, which has nothing
    // worth saving -- not a table with the held card missing from it.
    check(!spider.holdingARun() && spider.saveState().isEmpty(),
          "spider deal while held: and undoing the row gives back the opening deal");
}

// ---- canastaNewGameLetsGoOfADrag (GHUB-0368 canasta-view-09) ----
//
// The table was settled by hand in four places and they drifted: New Game
// (Ctrl+N) kept a drag that was in hand, so the next release dropped a card
// from a hand that no longer existed.
void canastaNewGameLetsGoOfADrag()
{
    const auto settle = [](CanastaView& view) {
        for (int i = 0; i < 80 && view.hasPendingAnimation(); ++i)
            pump(50);
    };
    CanastaView canasta;
    canasta.resize(1400, 760);
    // Play on to your own turn: the table ignores a press on anyone else's.
    for (int turn = 0; turn < 600; ++turn) {
        QDataStream in(canasta.saveState());
        in.setVersion(QDataStream::Qt_6_0);
        quint32 version = 0;
        qint32 engineTail = 0;
        qint32 viewFields = 0;
        in >> version >> engineTail >> viewFields;
        canasta::Engine e;
        e.load(in, engineTail);
        if (e.phase() == canasta::Engine::Phase::Draw && e.currentSeat() == 0)
            break;
        canasta.advanceForShot(1);
    }
    settle(canasta);

    // A press on the hand and a move past the drag threshold, with no release.
    // The hand's height is not exposed, so look for a card from the bottom up.
    for (double y = canasta.height() - 20.0; y > canasta.height() - 220.0 && !canasta.dragging();
         y -= 10.0) {
        const QPointF from(canasta.width() / 2.0, y);
        QMouseEvent press(QEvent::MouseButtonPress, from, canasta.mapToGlobal(from),
                          Qt::LeftButton, Qt::LeftButton, Qt::NoModifier);
        QCoreApplication::sendEvent(&canasta, &press);
        const QPointF to = from + QPointF(0, -120);
        QMouseEvent move(QEvent::MouseMove, to, canasta.mapToGlobal(to), Qt::NoButton,
                         Qt::LeftButton, Qt::NoModifier);
        QCoreApplication::sendEvent(&canasta, &move);
        if (!canasta.dragging()) {
            QMouseEvent release(QEvent::MouseButtonRelease, to, canasta.mapToGlobal(to),
                                Qt::LeftButton, Qt::NoButton, Qt::NoModifier);
            QCoreApplication::sendEvent(&canasta, &release);
        }
    }
    check(canasta.dragging() && canasta.pickedCount() == 1,
          "canasta new game: a card is being dragged before the new game");

    QAction* fresh = nullptr;
    for (QAction* a : canasta.gameActions())
        if (a->text().remove(QLatin1Char('&')) == QStringLiteral("New Game"))
            fresh = a;
    check(fresh != nullptr, "canasta new game: the toolbar has a New Game action");
    if (fresh == nullptr)
        return;
    fresh->trigger();
    check(!canasta.dragging() && canasta.pickedCount() == 0,
          "canasta new game: a new game lets go of the drag and the picked cards");
}

void canastaGameOverShowsTheStoredBest()
{
    QSettings settings;
    settings.setValue(QStringLiteral("canasta/target"), 1000);
    settings.setValue(QStringLiteral("canasta/useHouse"), false);
    settings.setValue(QStringLiteral("canasta/level"), int(canasta::Level::Medium));
    settings.setValue(QStringLiteral("canasta/sharpPartner"), false);
    pinDealSeed(7);
    CanastaView view;
    unpinDealSeed();
    view.resize(1400, 760);
    view.deactivate();
    QTimer* timer = view.findChild<QTimer*>();
    check(timer != nullptr, "canasta best: the table has a timer to settle the end of the game");
    if (timer == nullptr)
        return;
    const QString key = Scores::canastaBestScore();
    settings.setValue(key, 12345);
    view.advanceForShot(3000);
    check(view.saveState().isEmpty(), "canasta best: the seeded game reached game over");
    const QImage unsettled = renderOf(&view);
    for (int tick = 0; tick < 120; ++tick)
        QMetaObject::invokeMethod(timer, "timeout", Qt::DirectConnection);
    const QImage before = renderOf(&view);
    check(before != unsettled && Scores::instance().best(key) == 12345,
          "canasta best: the finished game opened the summary with a higher score already stored");
    settings.setValue(key, 98765);
    const QImage after = renderOf(&view);
    check(Scores::instance().best(key) == 98765, "canasta best: the new best winning score is stored");
    // With no font database every digit is the same box, so the two scores
    // paint alike: the picture is compared only in a real typeface.
    const double letterWidth = letterWidthPerEm(view.font());
    if (letterWidth < kStubLetterWidth) {
        check(before != after, "canasta best: the game-over panel changes when the stored best winning score changes");
    } else {
        std::printf("      canasta best: panel change not asserted -- this font sets a letter at %.2f of an em\n",
                    letterWidth);
    }
}

// ---- canastaBestScoreIsKeptOnlyForAWin (GHUB-0484) ----
//
// The best winning score was recorded whoever won, so a lost game's score
// could stand as your best win.
void canastaBestScoreIsKeptOnlyForAWin()
{
    QSettings settings;
    settings.setValue(QStringLiteral("canasta/target"), 1000);
    settings.setValue(QStringLiteral("canasta/useHouse"), false);
    settings.setValue(QStringLiteral("canasta/level"), int(canasta::Level::Medium));
    settings.setValue(QStringLiteral("canasta/sharpPartner"), false);
    const QString key = Scores::canastaBestScore();
    bool sawWin = false;
    bool sawLoss = false;
    for (int seed = 1; seed <= 40 && !(sawWin && sawLoss); ++seed) {
        settings.remove(key);
        pinDealSeed(seed);
        CanastaView view;
        unpinDealSeed();
        view.resize(1400, 760);
        view.deactivate();
        QTimer* timer = view.findChild<QTimer*>();
        if (timer == nullptr) {
            check(false, "canasta best on a win only: the table has a timer to settle the end of the game");
            return;
        }
        view.advanceForShot(3000);
        if (!view.saveState().isEmpty())
            continue;
        const bool banked = Scores::instance().has(key);
        for (int tick = 0; tick < 120; ++tick)
            QMetaObject::invokeMethod(timer, "timeout", Qt::DirectConnection);
        const QString status = view.lastStatus();
        if (status.contains(QStringLiteral("West and East win")) && !sawLoss) {
            sawLoss = true;
            check(!Scores::instance().has(key),
                  qPrintable(QStringLiteral("canasta best on a win only: a lost game (seed %1) stores no best winning score, found %2")
                                 .arg(seed)
                                 .arg(Scores::instance().best(key))));
        } else if (status.contains(QStringLiteral("You and North win")) && !sawWin) {
            sawWin = true;
            check(banked, "canasta: win recorded before the timer settles");
            for (QAction* action : view.gameActions())
                if (action->objectName() == QStringLiteral("canasta-ruleset-house"))
                    action->trigger();
            check(view.lastStatus().contains(QStringLiteral("next game")),
                  "canasta: finished table announces next game rules");
            check(Scores::instance().has(key),
                  qPrintable(QStringLiteral("canasta best on a win only: a won game (seed %1) stores its score").arg(seed)));
        }
    }
    check(sawWin && sawLoss, "canasta best on a win only: the seeds give both a won and a lost game");
    settings.remove(key);
}

// ---- canastaUndoStopsAtTheHandBoundary (GHUB-0304) ----
//
// canasta-view-02. The undo point outlived the hand, so Ctrl+Z after the next
// deal rewound into the finished, scored hand.
void canastaUndoStopsAtTheHandBoundary()
{
    const auto engineOf = [](const CanastaView& view) {
        canasta::Engine engine;
        QDataStream in(view.saveState());
        in.setVersion(QDataStream::Qt_6_0);
        quint32 version = 0;
        qint32 engineTail = 0;
        qint32 viewFields = 0;
        in >> version >> engineTail >> viewFields;
        engine.load(in, engineTail);
        return engine;
    };
    const auto settle = [](CanastaView& view) {
        for (int i = 0; i < 80 && view.hasPendingAnimation(); ++i)
            pump(50);
    };
    CanastaView canasta;
    canasta.resize(1400, 760);
    bool yourDraw = false;
    for (int turn = 0; turn < 600 && !yourDraw; ++turn) {
        canasta.advanceForShot(1);
        const canasta::Engine e = engineOf(canasta);
        yourDraw = e.phase() == canasta::Engine::Phase::Draw && e.currentSeat() == 0;
    }
    settle(canasta);
    // To the stock, and draw from it: your draw is a move Undo can take back.
    for (int i = 0; i < 4 && canasta.cursorSpot().y() != CanastaView::kCentreRow; ++i)
        pressKey(&canasta, Qt::Key_Up);
    for (int i = 0; i < 4 && canasta.cursorSpot().x() != 0; ++i)
        pressKey(&canasta, Qt::Key_Left);
    pressKey(&canasta, Qt::Key_Space);
    QAction* undo = nullptr;
    for (QAction* a : canasta.gameActions())
        if (a->text() == QStringLiteral("Undo"))
            undo = a;
    check(yourDraw && undo != nullptr && undo->isEnabled(), "canasta undo: your draw can be undone");
    if (undo == nullptr)
        return;
    QAction* sort = canasta.findChild<QAction*>(QStringLiteral("canasta-sort"));
    QAction* target = canasta.findChild<QAction*>(QStringLiteral("canasta-target-2000"));
    if (sort && target) {
        // Put the target back afterwards: at 2000 one hand can end the game,
        // and the checks below need a next hand.
        QAction* original = nullptr;
        for (QAction* a : canasta.findChildren<QAction*>())
            if (a->objectName().startsWith(QStringLiteral("canasta-target-")) && a->isChecked())
                original = a;
        const bool wanted = !sort->isChecked();
        sort->trigger();
        target->trigger();
        undo->trigger();
        check(sort->isChecked() == wanted && target->isChecked()
                  && engineOf(canasta).rules().targetScore == 2000
                  && QSettings().value(QStringLiteral("canasta/sortHand")).toBool() == wanted,
              "canasta: Undo keeps current sort and target");
        if (original != nullptr)
            original->trigger();
        pressKey(&canasta, Qt::Key_Space);
    }
    // Every seat, yours too, played by the computer to the end of the hand.
    bool handOver = false;
    for (int turn = 0; turn < 2000 && !handOver; ++turn) {
        canasta.advanceForShot(1);
        handOver = engineOf(canasta).phase() == canasta::Engine::Phase::HandOver;
    }
    check(handOver, "canasta undo: play reaches the end of the hand");
    pressKey(&canasta, Qt::Key_Return); // the next hand
    check(engineOf(canasta).phase() != canasta::Engine::Phase::HandOver && !undo->isEnabled(),
          "canasta undo: once the next hand is dealt, Undo is off (GHUB-0304)");
}

// ---- canastaSaysWhyAMoveIsOutOfTurn (GHUB-0296) ----
//
// canasta-view-03. Melding before the draw and drawing a second time were
// refused with nothing on the table to say why.
void canastaSaysWhyAMoveIsOutOfTurn()
{
    const auto engineOf = [](const CanastaView& view) {
        canasta::Engine engine;
        QDataStream in(view.saveState());
        in.setVersion(QDataStream::Qt_6_0);
        quint32 version = 0;
        qint32 engineTail = 0;
        qint32 viewFields = 0;
        in >> version >> engineTail >> viewFields;
        engine.load(in, engineTail);
        return engine;
    };
    const auto settle = [](CanastaView& view) {
        for (int i = 0; i < 80 && view.hasPendingAnimation(); ++i)
            pump(50);
    };

    CanastaView canasta;
    canasta.resize(1400, 760);
    bool yourDraw = false;
    for (int turn = 0; turn < 600 && !yourDraw; ++turn) {
        canasta.advanceForShot(1);
        const canasta::Engine e = engineOf(canasta);
        if (e.phase() == canasta::Engine::Phase::GameOver)
            break;
        yourDraw = e.phase() == canasta::Engine::Phase::Draw && e.currentSeat() == 0;
    }
    check(yourDraw, "canasta out of turn: play reaches your draw");
    settle(canasta);
    const QByteArray drawPoint = canasta.saveState();
    const QPointF stock(canasta.width() * 0.5 - 60.0, canasta.height() * 0.47);
    clickAt(&canasta, stock, Qt::RightButton);
    check(engineOf(canasta).phase() == canasta::Engine::Phase::Draw,
          "canasta: right click leaves the stock alone");
    canasta.restoreState(drawPoint);

    pressKey(&canasta, Qt::Key_Return);
    check(canasta.lastStatus().contains(QStringLiteral("Draw first")),
          "canasta out of turn: melding before the draw says to draw first");

    for (int i = 0; i < 3; ++i)
        pressKey(&canasta, Qt::Key_Down);
    pressKey(&canasta, Qt::Key_Up);
    pressKey(&canasta, Qt::Key_Up);
    for (int i = 0; i < 5; ++i)
        pressKey(&canasta, Qt::Key_Left);
    const std::size_t before = engineOf(canasta).hand(0).size();
    pressKey(&canasta, Qt::Key_Space);
    check(engineOf(canasta).hand(0).size() == before + 1, "canasta out of turn: Space on the stock draws");
    settle(canasta);
    pressKey(&canasta, Qt::Key_Space);
    check(engineOf(canasta).hand(0).size() == before + 1
              && canasta.lastStatus().contains(QStringLiteral("already drawn")),
          "canasta out of turn: a second draw says you have already drawn");
    canasta.deactivate();
}

// ---- spiderDealFliesFaceDown (GHUB-0297) ----
//
// solitaire-03. Every card in flight was painted face up, so the opening deal
// showed the cards it was dealing face down. Measured as card-face white: the
// settled table shows ten faces (each column's last card); mid-deal only the
// face-up cards may show theirs.
namespace {
int whitePixels(const QImage& image)
{
    int n = 0;
    for (int y = 0; y < image.height(); ++y)
        for (int x = 0; x < image.width(); ++x) {
            const QRgb c = image.pixel(x, y);
            if (qRed(c) > 235 && qGreen(c) > 235 && qBlue(c) > 235)
                ++n;
        }
    return n;
}
} // namespace

void spiderDealFliesFaceDown()
{
    SpiderView spider;
    spider.resize(900, 640);
    spider.show();
    pump(20);
    for (QAction* a : spider.gameActions())
        if (a->text() == QStringLiteral("New Deal"))
            a->trigger();
    pump(400);
    check(spider.hasPendingAnimation(), "spider deal: cards are still in flight");
    const int midDeal = whitePixels(renderOf(&spider));
    for (int i = 0; i < 300 && spider.hasPendingAnimation(); ++i)
        pump(20);
    const int settled = whitePixels(renderOf(&spider));
    std::printf("      spider deal: face white mid-deal %d, settled %d\n", midDeal, settled);
    check(settled > 0 && midDeal * 3 < settled,
          "spider deal: the cards dealt face down fly face down");
}

// ---- heartsRecordsAWinWhileHidden (GHUB-0299) ----
//
// canasta-core-hearts-04. The best score was recorded only inside the
// game-over announcement, which waits for the page to be shown again; a game
// that ended off-screen and was then closed lost its win.
void heartsRecordsAWinWhileHidden()
{
    const auto card = [](Suit s, int rank) { return Card { .suit = s, .rank = rank, .faceUp = true }; };
    QByteArray blob;
    {
        QDataStream out(&blob, QIODevice::WriteOnly);
        out.setVersion(QDataStream::Qt_6_0);
        out << quint32(2);
        cardcodec::writePile(out, { card(Suit::Clubs, 3) });
        for (int p = 1; p < 4; ++p)
            cardcodec::writePile(out, {});
        for (int p = 0; p < 4; ++p)
            cardcodec::writePile(out, {});
        // Totals, then this hand's points: the queen already with seat 1, who
        // goes past a hundred when the hand is scored.
        for (const int t : { 0, 90, 40, 40 })
            out << qint32(t);
        for (const int h : { 0, 13, 0, 0 })
            out << qint32(h);
        out << qint32(3);
        out << qint8(1);
        cardcodec::writeCard(out, card(Suit::Clubs, 4));
        out << qint8(2);
        cardcodec::writeCard(out, card(Suit::Clubs, 5));
        out << qint8(3);
        cardcodec::writeCard(out, card(Suit::Clubs, 6));
        // Hand five, so the totals are ones four hands could reach.
        out << qint8(HeartsEngine::Phase::Playing) << qint32(4) << qint8(0) << qint8(1)
            << qint8(1) << qint8(12) << qint8(0);
        cardcodec::writePile(out, {});
        out << qint8(0) << qint8(0) << qint8(0);
    }
    {
        HeartsView view;
        view.show();
        check(view.restoreState(blob), "hearts: last trick loads before restart");
        pressKey(&view, Qt::Key_Space);
        QMetaObject::invokeMethod(view.findChild<QTimer*>(), "timeout");
        view.gameActions().first()->trigger();
        bool stale = false;
        QTimer closer;
        QObject::connect(&closer, &QTimer::timeout, [&] {
            if (auto* box = view.findChild<QMessageBox*>()) {
                stale = true;
                box->reject();
            }
        });
        closer.start(10);
        pump(400);
        check(!stale, "hearts: restart cancels old result");
    }
    QSettings().remove(Scores::heartsBestScore());
    {
        HeartsView view;   // never shown: the hub is on another page
        view.resize(1000, 660);
        check(view.restoreState(blob), "hearts hidden win: the last trick of the game loads");
        pressKey(&view, Qt::Key_Space);
        // Until the game is over, not a fixed 2.5 s (GHUB-0342, tests-28): the
        // check below is what the wait is for.
        pumpUntil([&view] {
            if (view.saveState().isEmpty())
                return true;
            HeartsEngine probe;
            QDataStream peek(view.saveState());
            peek.setVersion(QDataStream::Qt_6_0);
            quint32 v = 0;
            peek >> v;
            return probe.load(peek) && probe.phase() == HeartsEngine::Phase::GameOver;
        }, 2500);
        HeartsEngine after;
        QDataStream in(view.saveState());
        in.setVersion(QDataStream::Qt_6_0);
        quint32 version = 0;
        in >> version;
        check(view.saveState().isEmpty() || (after.load(in) && after.phase() == HeartsEngine::Phase::GameOver),
              "hearts hidden win: your last card ends the game");
    }
    check(Scores::instance().has(Scores::heartsBestScore())
              && Scores::instance().best(Scores::heartsBestScore()) == 0,
          "hearts hidden win: the win is in the score book though no box was shown");
}

// ---- canastaRestoreChecksTheTarget (GHUB-0300) ----
//
// canasta-view-04. The target score came back from a save unchecked, though
// the stored setting is held to the toolbar's four; a bad one reached the
// rules on the next rule switch.
void canastaRestoreChecksTheTarget()
{
    canasta::Engine e;
    e.newGame(5u);
    const auto blobWith = [&e](int target) {
        QByteArray blob;
        QDataStream out(&blob, QIODevice::WriteOnly);
        out.setVersion(QDataStream::Qt_6_0);
        out << quint32(11);
        e.save(out);
        out << qint32(1) << false << qint32(target) << true;
        for (int seat = 0; seat < canasta::kSeats; ++seat)
            out << qint32(0) << qint32(-1);
        out << qint8(CanastaView::kHandRow) << qint8(0);
        return blob;
    };
    const auto loads = [](const QByteArray& blob) {
        CanastaView view;
        return view.restoreState(blob);
    };
    check(loads(blobWith(2000)), "canasta target: a save playing to 2000 loads");
    check(!loads(blobWith(0)), "canasta target: a save playing to 0 is refused");
    check(!loads(blobWith(4000)), "canasta target: and one playing to a target the toolbar lacks");
}

// ---- solitaireSmallFixes (GHUB-0302) ----
//
// solitaire-06: a resize landed no flight, so cards flew to where the piles
// used to be. solitaire-09: FreeCell's restore left the old deal flying.
// solitaire-30:
// Klondike's exhausted stock over an empty waste still played the deal sound.
namespace {
template <typename View>
void flightsLandOnResize(const char* name)
{
    View view;
    view.resize(900, 640);
    view.show();
    pump(20);
    for (QAction* a : view.gameActions())
        if (a->text().startsWith(QStringLiteral("New"))) {
            a->trigger();
            break;
        }
    const bool flying = view.flightsInTheAir() > 0;
    view.resize(1100, 760);
    pump(20);
    check(flying && view.flightsInTheAir() == 0,
          qPrintable(QStringLiteral("%1: a resize lands the cards in flight").arg(QLatin1String(name))));
}

QByteArray freecellBlob(const std::array<std::vector<Card>, FreeCellView::kColumns>& columns)
{
    QByteArray blob;
    QDataStream out(&blob, QIODevice::WriteOnly);
    out.setVersion(QDataStream::Qt_6_0);
    out << quint32(1) << qint32(0);
    for (const auto& column : columns)
        cardcodec::writePile(out, column);
    for (int i = 0; i < FreeCellView::kCells + 4; ++i)
        cardcodec::writePile(out, {});
    return blob;
}
} // namespace

// Fills a fresh Sudoku in from the keyboard, solving it here first. The view
// is never shown, so the "Solved" box never opens.
void solveSudokuByKeys(SudokuView& view)
{
    std::array<int, SudokuGrid::kCells> cells {};
    for (int i = 0; i < SudokuGrid::kCells; ++i)
        cells[i] = view.isClueAt(i / 9, i % 9) ? view.valueAt(i / 9, i % 9) : 0;
    const auto fits = [&cells](int at, int d) {
        const int r = at / 9, c = at % 9;
        for (int k = 0; k < 9; ++k) {
            if (cells[r * 9 + k] == d || cells[k * 9 + c] == d)
                return false;
            if (cells[(r / 3 * 3 + k / 3) * 9 + c / 3 * 3 + k % 3] == d)
                return false;
        }
        return true;
    };
    std::function<bool(int)> solve = [&](int at) {
        if (at == SudokuGrid::kCells)
            return true;
        if (cells[at] != 0)
            return solve(at + 1);
        for (int d = 1; d <= 9; ++d) {
            if (fits(at, d)) {
                cells[at] = d;
                if (solve(at + 1))
                    return true;
            }
        }
        cells[at] = 0;
        return false;
    };
    solve(0);
    for (int i = 0; i < 8; ++i) {
        pressKey(&view, Qt::Key_Up);
        pressKey(&view, Qt::Key_Left);
    }
    for (int r = 0; r < 9; ++r) {
        for (int c = 0; c < 9; ++c) {
            const int col = r % 2 == 0 ? c : 8 - c;
            if (!view.isClueAt(r, col))
                pressKey(&view, Qt::Key(Qt::Key_0 + cells[r * 9 + col]));
            if (c < 8)
                pressKey(&view, r % 2 == 0 ? Qt::Key_Right : Qt::Key_Left);
        }
        // Snake down the rows, so the next row runs the other way.
        pressKey(&view, Qt::Key_Down);
    }
}

// GHUB-0307. The clock stops on the solving move, so the time shown later
// is the time recorded.
// GHUB-0447: the hint names a technique, shows where, and gives the digit last;
// Undo and Redo reach the toolbar; Auto Marks is kept and follows the grid.
void sudokuHintUndoAndAutoMarks()
{
    QSettings().remove(QStringLiteral("sudoku/autoMarks"));
    const auto action = [](SudokuView& view, const char* text) -> QAction* {
        for (QAction* a : view.gameActions())
            if (a->text() == QLatin1String(text))
                return a;
        return nullptr;
    };
    {
        SudokuView original;
        action(original, "Show Errors")->setChecked(false);
        SudokuView reopened;
        check(!action(reopened, "Show Errors")->isChecked(), "sudoku remembers Show Errors");
        action(reopened, "Show Errors")->setChecked(true);
        check(!original.restoreState(QByteArray(4, 'x')) && original.saveState().isEmpty(),
              "sudoku protects a refused save");
        check(!original.refusedSaveText().isEmpty(), "sudoku explains refusal");
        pressKey(&original, Qt::Key_Delete);
        check(original.saveState().isEmpty(), "sudoku protects a refused save after an empty delete");
        for (int row = 0; row < 9 && original.saveState().isEmpty(); ++row) {
            for (int col = 0; col < 9; ++col) {
                pressKey(&original, Qt::Key_1);
                pressKey(&original, Qt::Key_Right);
            }
            pressKey(&original, Qt::Key_Down);
        }
        check(!original.saveState().isEmpty(), "sudoku saves after a grid edit");
    }
    {
        // A puzzle that needs a trial before a digit can be placed.
        const char* solution = "162857493534129678789643521475312986913586742628794135356478219241935867897261354";
        const char* clues = "100007090030020008009600500005300900010080002600004000300000010041000007007000300";
        QByteArray blob;
        QDataStream out(&blob, QIODevice::WriteOnly);
        out << quint32(1);
        for (const char* digits : { solution, clues, clues })
            for (int i = 0; i < 81; ++i)
                out << qint8(digits[i] - '0');
        for (int i = 0; i < 81; ++i)
            out << quint16(0);
        out << qint8(2) << qint8(0) << qint8(0) << qint8(0) << qint8(1) << qint8(0) << qint8(0) << qint64(0);
        SudokuView trial;
        check(trial.restoreState(blob), "trial puzzle loads");
        pressKey(&trial, Qt::Key_H);
        bool notes = false;
        for (int i = 0; i < 81; ++i)
            notes = notes || trial.marksShownAt(i / 9, i % 9) != 0;
        check(notes, "trial shows its candidate notes");
    }
    SudokuView view;
    view.resize(1390, 1000);
    view.show();
    view.activate();
    action(view, "Hard")->trigger();
    drain();
    const BoardHint& hint = view.hintForTest();
    const QImage plain = renderOf(&view);
    int digits = 0;
    int rounds = 0;
    bool secret = true;
    bool ordered = true;
    // Follow the hints to the end of a Hard puzzle: the digit is never given
    // before the third press, and is right every time.
    while (rounds < 400 && !view.lastStatus().contains(QLatin1String("Solved"))) {
        ++rounds;
        pressKey(&view, Qt::Key_H);
        const QString which = hint.sentence();
        ordered = ordered && hint.step() == BoardHint::Step::Which;
        pressKey(&view, Qt::Key_H);
        const QString where = hint.sentence();
        pressKey(&view, Qt::Key_H);
        const QString why = hint.sentence();
        ordered = ordered && hint.step() == BoardHint::Step::Why && which != where && where != why;
        if (rounds == 1)
            std::printf("      sudoku hint: \"%s\" / \"%s\" / \"%s\"\n", qPrintable(which), qPrintable(where),
                        qPrintable(why));
        const QLatin1String end(" goes here.");
        if (!why.endsWith(end))
            continue; // a step on the way; the next press goes on
        const int digit = why.at(why.size() - end.size() - 1).digitValue();
        secret = secret && !which.contains(QString::number(digit)) && !where.contains(QString::number(digit));
        const QRect at = hint.answer().where;
        clickAt(&view, view.cellRect(at.y(), at.x()).center(), Qt::LeftButton);
        pressKey(&view, Qt::Key(Qt::Key_0 + digit));
        check(hint.step() == BoardHint::Step::Off, "sudoku hint: a digit puts it away");
        ++digits;
    }
    std::printf("      sudoku hint: %d digits in %d steps\n", digits, rounds);
    check(ordered, "sudoku hint: where to look, then what to see, then why");
    check(secret, "sudoku hint: the digit comes last");
    check(view.lastStatus().contains(QLatin1String("Solved")), "sudoku hint: following it solves a Hard puzzle");
    check(view.hintsUsed() == digits, "sudoku hint: each digit counts as one hint, however many steps it took");

    action(view, "New Puzzle")->trigger();
    int free = 0;
    while (view.isClueAt(free / 9, free % 9))
        ++free;
    const int row = free / 9;
    const int col = free % 9;
    clickAt(&view, view.cellRect(row, col).center(), Qt::LeftButton);
    action(view, "Pencil")->setChecked(true);
    pressKey(&view, Qt::Key_1);
    pressKey(&view, Qt::Key_4);
    action(view, "Pencil")->setChecked(false);
    pressKey(&view, Qt::Key_7);
    check(view.valueAt(row, col) == 7 && view.marksShownAt(row, col) == 0, "sudoku undo: a digit covers its marks");
    action(view, "Undo")->trigger();
    check(view.valueAt(row, col) == 0 && view.marksShownAt(row, col) == 0b1001, "sudoku undo: Undo brings the marks back");
    SudokuView resumed;
    check(resumed.restoreState(view.saveState()), "sudoku undo: the puzzle is saved");
    action(resumed, "Redo")->trigger();
    check(resumed.valueAt(row, col) == 7, "sudoku undo: Redo still works after a restart");
    action(view, "Undo")->trigger();
    check(view.marksShownAt(row, col) == 1, "sudoku undo: a mark is one step");
    check(action(view, "Undo")->shortcut() == QKeySequence(QKeySequence::Undo) && action(view, "Redo")->shortcuts().size() == 2,
          "sudoku undo: the usual keys");

    action(view, "Auto Marks")->setChecked(true);
    bool all = true;
    for (int i = 0; i < SudokuGrid::kCells; ++i)
        all = all && (view.valueAt(i / 9, i % 9) != 0) == (view.marksShownAt(i / 9, i % 9) == 0);
    check(all, "sudoku auto marks: every empty square has its marks");
    const std::uint16_t before = view.marksShownAt(row, col);
    const int first = std::countr_zero(before) + 1;
    clickAt(&view, view.cellRect(row, col).center(), Qt::LeftButton);
    action(view, "Pencil")->setChecked(true);
    pressKey(&view, Qt::Key(Qt::Key_0 + first));
    check(view.marksShownAt(row, col) == (before & (before - 1)), "sudoku auto marks: pencil mode strikes one out");
    action(view, "Undo")->trigger();
    check(view.marksShownAt(row, col) == before, "sudoku auto marks: and Undo brings it back");
    action(view, "Pencil")->setChecked(false);
    SudokuView again;
    check(action(again, "Auto Marks")->isChecked(), "sudoku auto marks: the choice is kept");
    action(view, "Auto Marks")->setChecked(false);
    check(view.marksShownAt(row, col) == 1, "sudoku auto marks: turning them off brings your own back");

    // A digit that clashes with nothing and is still wrong.
    pressKey(&view, Qt::Key_H);
    pressKey(&view, Qt::Key_H);
    pressKey(&view, Qt::Key_H);
    for (int i = 0; i < 40 && !hint.sentence().endsWith(QLatin1String("goes here.")); ++i)
        pressKey(&view, Qt::Key_H);
    const QRect at = hint.answer().where;
    for (const QSize size : { QSize(1390, 1000), QSize(3840, 2050), view.minimumSize() }) {
        view.resize(size);
        check(renderOf(&view) != plain && !hint.plate().isEmpty(), "sudoku hint: the words are on the play surface");
        if (letterWidthPerEm(view.font()) < kStubLetterWidth)
            check(!hint.plate().intersects(view.cellRect(at.y(), at.x())), "sudoku hint: and off the square they speak of");
    }
    view.resize(1390, 1000);
    const QString sentence = hint.sentence();
    const int right = sentence.at(sentence.size() - 12).digitValue();
    clickAt(&view, view.cellRect(at.y(), at.x()).center(), Qt::LeftButton);
    pressKey(&view, Qt::Key(Qt::Key_0 + right % 9 + 1));
    pressKey(&view, Qt::Key_H);
    pressKey(&view, Qt::Key_H);
    check(hint.answer().where == at && hint.sentence().contains(QLatin1String("ringed")),
          "sudoku hint: a wrong digit is shown before anything else");
    view.deactivate();
    QSettings().remove(QStringLiteral("sudoku/autoMarks"));
    QSettings().remove(QStringLiteral("sudoku/level"));
}

void sudokuClockStopsWhenSolved()
{
    SudokuView view;
    view.resize(560, 600);
    solveSudokuByKeys(view);
    check(view.lastStatus().contains(QStringLiteral("Solved!")),
          "sudoku: the keyboard solves the puzzle");
    const QString atSolve = view.lastStatus();
    pump(1200);
    view.activate();
    check(view.lastStatus() == atSolve,
          "sudoku: the clock shows the solving time, not a later one");
}

// GHUB-0308 (boards-04): a save holding more than 1024 plies is one
// saveState() writes, so restoreState() takes it back.
void chessRestoresALongGame()
{
    QByteArray blob;
    QDataStream out(&blob, QIODevice::WriteOnly);
    out.setVersion(QDataStream::Qt_6_0);
    // Keep the pieces on the board and save pawn moves for resetting the
    // fifty-move clock. Avoid checks so neither player is forced to capture.
    constexpr qint32 kPlies = 1025;
    out << quint32(2) << qint32(chess::Level::Easy) << kPlies;
    chess::ChessGame game;
    for (int i = 0; i < kPlies; ++i) {
        const auto moves = game.legalMoves();
        const auto play = [&](bool pawn) {
            for (const auto& move : moves) {
                const auto& board = game.board();
                if (!board.at(move.to).empty() || move.enPassant
                    || (board.at(move.from).type == chess::PieceType::Pawn) != pawn)
                    continue;
                game.play(move);
                if (!game.board().inCheck() && !game.isOver())
                    return true;
                game.undo();
            }
            return false;
        };
        const bool resetClock = game.board().halfmoveClock() >= 90;
        if (!play(resetClock) && !play(!resetClock))
            break;
    }
    check(game.history().size() == kPlies, "chess: the long game stays playable throughout");
    for (const auto& m : game.history())
        out << qint8(m.from.row) << qint8(m.from.col) << qint8(m.to.row) << qint8(m.to.col) << qint8(m.promotion);
    out << qint8(6) << qint8(4);

    ChessView view;
    check(view.restoreState(blob), "chess: a saved game longer than 1024 plies reads back");
}

// GHUB-0308 (boards-17): "click anywhere else to put the piece back down"
// includes the margin round the board.
void chessClickOffTheBoardPutsThePieceDown()
{
    ChessProbe view;
    view.resize(1000, 600);
    const QRect r = view.boardRect();
    const double cell = r.width() / 8.0;
    const auto at = [&](int row, int col) {
        return QPointF(r.x() + (col + 0.5) * cell, r.y() + (row + 0.5) * cell);
    };
    check(r.x() > 10, "chess: a wide window leaves a margin beside the board");
    clickAt(&view, at(6, 4), Qt::LeftButton);                         // lift e2
    clickAt(&view, QPointF(r.x() / 2.0, r.center().y()), Qt::LeftButton); // the margin
    clickAt(&view, at(4, 4), Qt::LeftButton);                         // e4
    check(view.saveState().isEmpty(),
          "chess: a click off the board puts a lifted piece back down");
}

// GHUB-0345 (boards-21): a slide tick repaints only the board the moving
// piece crosses, and the turn light only its bands. What the window then
// shows must be what a whole-window repaint would have drawn.
void chessSlideRepaintsOnlyWhatMoves()
{
    // Off, because your own pawn settling while the reply slides repaints its
    // square too, on its own tick (GHUB-0449).
    const effects::Level was = effects::level();
    effects::setLevel(effects::Level::Off);
    ChessProbe view;
    view.resize(1000, 700);
    view.show();
    view.activate();
    const QRect r = view.boardRect();
    const double cell = r.width() / 8.0;
    const auto at = [&](int row, int col) {
        return QPointF(r.x() + (col + 0.5) * cell, r.y() + (row + 0.5) * cell);
    };
    clickAt(&view, at(6, 4), Qt::LeftButton);   // e2
    clickAt(&view, at(4, 4), Qt::LeftButton);   // e4
    QElapsedTimer wait;
    wait.start();
    while (view.flightsInTheAir() == 0 && wait.elapsed() < 10000)
        pump(2);
    check(view.flightsInTheAir() > 0, "chess slide: a move is sliding");
    const QRegion first = view.slideRegion();
    check(!first.isEmpty() && first.boundingRect().width() < view.width() / 2,
          "chess slide: a tick repaints part of the window, not all of it");

    bool same = true;
    int compared = 0;
    for (int step = 0; step < 6 && view.flightsInTheAir() > 0; ++step) {
        const QImage before = view.grab().toImage();
        const QRegion slide = view.slideRegion();
        const QRegion dirty = slide + view.turnLightRegion();
        pump(40);
        // A slide that lands, or a new one launched, repaints the whole
        // window through clearFlights(); only the ticks of one slide compare.
        if (view.flightsInTheAir() == 0 || view.slideRegion() != slide)
            continue;
        ++compared;
        QPixmap patched = QPixmap::fromImage(before);
        // render() draws the region's corner at the offset it is given.
        view.render(&patched, dirty.boundingRect().topLeft(), dirty);
        if (patched.toImage() != view.grab().toImage())
            same = false;
    }
    check(compared >= 3 && same,
          "chess slide: repainting the slide and the turn light alone draws the whole picture");
    view.deactivate();
    effects::setLevel(was);
}

// GHUB-0443: Chess, Draughts and Reversi give a hint in three presses -- which
// piece, where it goes, why -- and drop it when the position changes. `first`
// and `second` are the presses that play an opening move; a Reversi move needs
// one, so its `first` is off the board.
template <typename Probe>
void aBoardHintTakesThreePresses(const QString& name, std::optional<QPoint> first, QPoint second)
{
    Probe view;
    view.resize(1390, 1000);
    view.show();
    view.activate();
    drain();
    const auto say = [&name](const char* what) { return name + QStringLiteral(" hint: ") + QLatin1String(what); };
    const auto action = [&view](const char* text) -> QAction* {
        for (QAction* a : view.gameActions())
            if (a->text() == QLatin1String(text))
                return a;
        return nullptr;
    };
    const auto ask = [&view] {
        pressKey(&view, Qt::Key_H);
        return pumpUntil([&view] { return view.hintForTest().step() != BoardHint::Step::Thinking; }, 20000);
    };
    const auto playAMove = [&] {
        const QRect r = view.boardRect();
        const double cell = r.width() / 8.0;
        for (const std::optional<QPoint> at : { first, std::optional<QPoint>(second) })
            if (at)
                clickAt(&view, QPointF(r.x() + (at->x() + 0.5) * cell, r.y() + (at->y() + 0.5) * cell),
                        Qt::LeftButton);
    };
    check(action("Hint") != nullptr && action("Hint")->toolTip().contains(QLatin1String("(H)")),
          qPrintable(say("a Hint button names its key")));

    const BoardHint& hint = view.hintForTest();
    const QImage plain = renderOf(&view);
    pressKey(&view, Qt::Key_H);
    // The answer comes back through the event loop, so none can be here yet:
    // the key press did not wait for the search.
    check(hint.step() == BoardHint::Step::Thinking && !hint.sentence().isEmpty(),
          qPrintable(say("the search does not hold the window up")));
    pressKey(&view, Qt::Key_H);
    check(view.hintsUsed() == 1, qPrintable(say("a second press while it looks asks nothing new")));
    check(pumpUntil([&hint] { return hint.step() == BoardHint::Step::Which; }, 20000),
          qPrintable(say("the first press rings where to look")));
    const QString which = hint.sentence();
    const QImage one = renderOf(&view);
    pressKey(&view, Qt::Key_H);
    const QString where = hint.sentence();
    const QImage two = renderOf(&view);
    check(hint.step() == BoardHint::Step::Where && !hint.answer().where.isEmpty() && one != plain && two != one,
          qPrintable(say("the second rings where the move goes")));
    pressKey(&view, Qt::Key_H);
    const QString why = hint.sentence();
    std::printf("      %s hint: \"%s\" / \"%s\" / \"%s\"\n", qPrintable(name), qPrintable(which),
                qPrintable(where), qPrintable(why));
    check(hint.step() == BoardHint::Step::Why && why.endsWith(QLatin1Char('.')) && why != where && where != which,
          qPrintable(say("the third says why, in a sentence")));
    pressKey(&view, Qt::Key_H);
    check(hint.sentence() == why && view.hintsUsed() == 1, qPrintable(say("a fourth press keeps the reason up")));
    check(view.lastStatus().contains(QLatin1String("Hints 1")), qPrintable(say("one hint is counted, not three")));

    // On the board's own window, at 4K, and at the smallest: on free felt
    // where there is any, and never over a ringed square.
    for (const QSize size : { QSize(1390, 1000), QSize(3840, 2050), view.minimumSize() }) {
        view.resize(size);
        renderOf(&view);
        const QRectF plate = hint.plate();
        const QRect r = view.boardRect();
        const double cell = r.width() / 8.0;
        const QRect to = hint.answer().where;
        const QRectF target(r.x() + to.x() * cell, r.y() + to.y() * cell, cell, cell);
        const double letter = letterWidthPerEm(view.font());
        std::printf("      %s hint at %dx%d: plate %.0fx%.0f at (%.0f, %.0f)\n", qPrintable(name), size.width(),
                    size.height(), plate.width(), plate.height(), plate.x(), plate.y());
        check(!plate.isEmpty(), qPrintable(say("the reason is on the play surface at every size")));
        if (letter < kStubLetterWidth) {
            check(QRectF(view.rect()).contains(plate) && !plate.intersects(target),
                  qPrintable(say("the plate is inside the window and off the square it speaks of")));
            if (size.width() > size.height())
                check(!plate.intersects(QRectF(r)), qPrintable(say("a wide window keeps the plate off the board")));
        }
    }
    view.resize(1390, 1000);

    pressKey(&view, Qt::Key_Left);
    check(!hint.hidesCursor() && hint.step() == BoardHint::Step::Why,
          qPrintable(say("an arrow key brings the cursor back and keeps the hint")));

    playAMove();
    check(hint.step() == BoardHint::Step::Off, qPrintable(say("a move puts it away")));
    check(pumpUntil([&view] { return view.turnLight().seat == 0 && !view.hasPendingAnimation(); }, 20000),
          qPrintable(say("the computer replies")));
    check(ask() && hint.step() == BoardHint::Step::Which && view.hintsUsed() == 2,
          qPrintable(say("the next position gets a hint of its own")));
    action("Undo")->trigger();
    check(hint.step() == BoardHint::Step::Off, qPrintable(say("Undo puts it away")));

    // Asked and then overtaken: the late answer must not come up.
    pressKey(&view, Qt::Key_H);
    action("New Game")->trigger();
    QThreadPool::globalInstance()->waitForDone(20000);
    drain();
    check(hint.step() == BoardHint::Step::Off && view.hintsUsed() == 0,
          qPrintable(say("a new game drops an answer still on its way, and the count")));
    view.deactivate();
}

// A saved game of Chess that has gone on for `plies`, the computer playing both
// sides, or as near as leaves you to move.
QByteArray chessSaveAfter(int plies)
{
    chess::ChessGame game;
    for (int ply = 0; ply < plies || game.toMove() != chess::Colour::White; ++ply) {
        chess::Move m;
        if (!chess::chooseMove(game.board(), chess::Level::Easy, m, 5u + unsigned(ply)))
            break;
        game.play(m);
    }
    QByteArray blob;
    QDataStream out(&blob, QIODevice::WriteOnly);
    out.setVersion(QDataStream::Qt_6_0);
    out << quint32(2) << qint32(chess::Level::Easy) << qint32(game.history().size());
    for (const chess::Move& m : game.history())
        out << qint8(m.from.row) << qint8(m.from.col) << qint8(m.to.row) << qint8(m.to.col) << qint8(m.promotion);
    out << qint8(6) << qint8(4);
    return blob;
}

// The same for Draughts, in the version 4 save that carries the moves.
QByteArray draughtsSaveAfter(int plies)
{
    DraughtsBoard board;
    Side side = Side::Red;
    std::vector<DraughtsMove> moves;
    for (int ply = 0; ply < plies || side != Side::Red; ++ply) {
        DraughtsMove m;
        if (!chooseDraughtsMove(board, side, DraughtsLevel::Easy, m, 5u + unsigned(ply)))
            break;
        board.apply(m);
        moves.push_back(m);
        side = other(side);
    }
    QByteArray blob;
    QDataStream out(&blob, QIODevice::WriteOnly);
    out.setVersion(QDataStream::Qt_6_0);
    const auto square = [&out](const Square& s) { out << qint8(s.row) << qint8(s.col); };
    out << quint32(4) << qint8(side) << qint8(Side::Red) << qint8(DraughtsLevel::Easy) << qint8(0);
    for (Piece p : board.cells())
        out << qint8(p);
    out << qint8(board.pliesWithoutProgress()) << qint8(Side::Red);
    for (Piece p : DraughtsBoard {}.cells())
        out << qint8(p);
    out << qint32(moves.size());
    for (const DraughtsMove& m : moves) {
        square(m.from);
        out << quint8(m.steps.size());
        for (const Square& s : m.steps)
            square(s);
        out << quint8(m.captured.size());
        for (const Square& s : m.captured)
            square(s);
    }
    out << qint8(5) << qint8(0);
    return blob;
}

int piecesIn(const std::vector<BoardSide::Pile>& piles)
{
    int n = 0;
    for (const BoardSide::Pile& pile : piles)
        n += pile.count;
    return n;
}

// GHUB-0444: the taken pieces and the move list stand beside the board, and the
// marks, the pieces and the list each have a switch that is kept. `lift` is a
// piece that can move in a new game, as (column, row), and `drop` where to.
template <typename Probe>
void theBoardShowsWhatWasTakenAndPlayed(const QString& name, const QByteArray& save, QPoint lift,
                                        QPoint drop)
{
    const auto say = [&name](const char* what) { return name + QStringLiteral(" side: ") + QLatin1String(what); };
    const QStringList keys { name + QStringLiteral("/move_dots"), name + QStringLiteral("/taken_pieces"),
                             name + QStringLiteral("/move_list") };
    const QStringList labels { QStringLiteral("Move Dots"), QStringLiteral("Taken Pieces"),
                               QStringLiteral("Move List") };
    const auto forget = [&keys] {
        for (const QString& key : keys)
            QSettings().remove(key);
    };
    const auto actionOf = [](Probe& view, const QString& label) -> QAction* {
        for (QAction* a : view.gameActions())
            if (a->text() == label)
                return a;
        return nullptr;
    };
    forget();

    Probe view;
    view.resize(1390, 1000);
    check(view.restoreState(save), qPrintable(say("a game half way through reads back")));
    const BoardSide::Content content = view.sideContentForTest();
    const int fallen = piecesIn(content.byYou) + piecesIn(content.byComputer);
    std::printf("      %s side: %d moves, %d pieces taken\n", qPrintable(name), content.plies, fallen);
    check(content.plies >= 40 && content.fromTheStart && fallen > 0 && !content.move(0).isEmpty(),
          qPrintable(say("with its moves and the pieces taken")));
    check(view.saveState() == save, qPrintable(say("and it is saved again as it was")));

    // The wheel looks back through the list, and forward again to the newest.
    {
        const QImage newest = renderOf(&view);
        const QPointF over = view.boardPlace().column.center();
        const auto turn = [&view, over](int notches) {
            QWheelEvent wheel(over, view.mapToGlobal(over), {}, QPoint(0, notches * 120), Qt::NoButton,
                              Qt::NoModifier, Qt::NoScrollPhase, false);
            QCoreApplication::sendEvent(&view, &wheel);
        };
        turn(1);
        // A font that fills its em box shrinks the rows until the whole list
        // fits, and then there is nothing to look back through.
        if (letterWidthPerEm(view.font()) < kStubLetterWidth)
            check(renderOf(&view) != newest, qPrintable(say("the wheel looks back through the moves")));
        else
            std::printf("      %s side: looking back not asserted -- this font fills its em box\n", qPrintable(name));
        turn(-1);
        check(renderOf(&view) == newest, qPrintable(say("and forward again to the newest")));
    }

    // Where the board and the column go, against the board on its own.
    for (const QSize size : { QSize(3840, 2050), QSize(1390, 1000), QSize(880, 610), QSize(700, 640),
                              QSize(560, 900), view.minimumSize() }) {
        view.resize(size);
        renderOf(&view); // paints, whatever the size
        const BoardSide::Place with = view.boardPlace();
        for (const QString& label : { labels[1], labels[2] })
            actionOf(view, label)->setChecked(false);
        const QRect alone = view.boardRect();
        for (const QString& label : { labels[1], labels[2] })
            actionOf(view, label)->setChecked(true);
        const int cell = with.board.width() / 8;
        std::printf("      %s side at %dx%d: a square is %d px, alone %d, column %.0fx%.0f\n", qPrintable(name),
                    size.width(), size.height(), cell, alone.width() / 8, with.column.width(), with.column.height());
        check(cell >= std::min(alone.width() / 8, BoardSide::kSmallestCell)
                  && with.board.width() >= alone.width() * BoardSide::kSmallestShare,
              qPrintable(say("the column never squeezes the board below its floor")));
        if (with.column.isEmpty())
            check(with.board == alone, qPrintable(say("no room for the column leaves the board as it was")));
        else
            check(QRectF(view.rect()).contains(with.column) && !with.column.intersects(QRectF(with.board))
                      && QRectF(view.rect()).contains(QRectF(with.board)),
                  qPrintable(say("the column stands beside the board, inside the window")));
        if (size.width() >= 1390)
            check(!with.column.isEmpty() && with.board.size() == alone.size(),
                  qPrintable(say("a wide window gives up none of the board for it")));
    }

    // The hint still finds room, at the foot of the column.
    view.resize(1390, 1000);
    pressKey(&view, Qt::Key_H);
    check(pumpUntil([&view] { return view.hintForTest().step() == BoardHint::Step::Which; }, 20000),
          qPrintable(say("a hint comes with the column up")));
    pressKey(&view, Qt::Key_H);
    pressKey(&view, Qt::Key_H);
    renderOf(&view);
    if (letterWidthPerEm(view.font()) < kStubLetterWidth)
        check(view.boardPlace().column.contains(view.hintForTest().plate()),
              qPrintable(say("and its words stand in the column")));

    // Each switch changes the picture, and is kept.
    Probe fresh;
    fresh.resize(1390, 1000);
    const auto press = [&fresh](QPoint at) {
        const QRect r = fresh.boardRect();
        const double cell = r.width() / 8.0;
        clickAt(&fresh, QPointF(r.x() + (at.x() + 0.5) * cell, r.y() + (at.y() + 0.5) * cell), Qt::LeftButton);
    };
    // Undo shortens the list with the game.
    QAction* undo = actionOf(fresh, QStringLiteral("Undo"));
    press(lift);
    press(drop);
    check(pumpUntil([&] { return fresh.sideContentForTest().plies == 2 && undo->isEnabled(); }, 20000),
          qPrintable(say("your move and the answer are both listed")));
    undo->trigger();
    check(fresh.sideContentForTest().plies == 0, qPrintable(say("and Undo takes both off the list")));

    press(lift);
    for (int i = 0; i < 3; ++i) {
        QAction* a = actionOf(fresh, labels[i]);
        check(a != nullptr && a->isCheckable() && a->isChecked(), qPrintable(say("each switch starts on")));
        const QImage on = renderOf(&fresh);
        a->setChecked(false);
        check(renderOf(&fresh) != on, qPrintable(say("turning it off changes the picture")));
        check(!QSettings().value(keys[i], true).toBool(), qPrintable(say("and is written down")));
        Probe next;
        check(!actionOf(next, labels[i])->isChecked(), qPrintable(say("and the next game opens with it off")));
        a->setChecked(true);
        check(QSettings().value(keys[i], false).toBool(), qPrintable(say("turning it back on is kept too")));
    }
    forget();
}

// A Draughts save from before the moves were kept: the count of taken pieces is
// right, and the list says it starts at the save.
void anOldDraughtsSaveHasNoMovesToList()
{
    QByteArray blob;
    QDataStream out(&blob, QIODevice::WriteOnly);
    out.setVersion(QDataStream::Qt_6_0);
    out << quint32(3) << qint8(0) << qint8(0) << qint8(0) << qint8(0);
    std::array<qint8, 64> board {};
    board[5 * 8 + 2] = qint8(Piece::RedMan);
    board[6 * 8 + 1] = qint8(Piece::RedKing);
    board[0 * 8 + 1] = qint8(Piece::WhiteMan);
    for (qint8 c : board)
        out << c;
    out << qint8(3) << qint8(5) << qint8(2);
    DraughtsProbe view;
    view.resize(1390, 1000);
    check(view.restoreState(blob), "draughts side: a version 3 save still reads back");
    const BoardSide::Content content = view.sideContentForTest();
    check(piecesIn(content.byYou) == 11 && piecesIn(content.byComputer) == 10,
          "draughts side: it counts the pieces missing from the board");
    check(content.plies == 0 && !content.fromTheStart, "draughts side: and says its moves start at the save");
    const QByteArray again = view.saveState();
    DraughtsProbe twice;
    check(twice.restoreState(again) && !twice.sideContentForTest().fromTheStart,
          "draughts side: saved again, it still says so");
}

// GHUB-0308 (boards-05): a drawn Reversi game plays no jingle, as Chess
// and Draughts play none.
void reversiDrawIsSilent()
{
    check(ReversiView::jingleFor(40, 24) == Sound::kWin, "reversi: a win plays the win jingle");
    check(ReversiView::jingleFor(24, 40) == Sound::kLose, "reversi: a loss plays the losing one");
    check(ReversiView::jingleFor(32, 32) == nullptr, "reversi: and a draw plays none");
}

// GHUB-0308 (boards-02): a think-delay timer posted before an Undo must
// not start a search when it fires. Move, undo and move again inside the
// delay: only the second move's timer may start one.
template <typename Probe>
int searchesAfterUndoAndReplay(Probe& view, const std::function<bool(Probe&)>& move)
{
    view.resize(900, 700);
    if (!move(view))
        return -1;
    for (QAction* a : view.gameActions())
        if (a->text() == QStringLiteral("Undo"))
            a->trigger();
    if (!view.saveState().isEmpty() || !move(view))
        return -1;
    pump(1500);
    return view.searchesStarted();
}

void staleThinkTimersStartNothing()
{
    const auto centre = [](const QRect& r, int row, int col) {
        const double cell = r.width() / 8.0;
        return QPointF(r.x() + (col + 0.5) * cell, r.y() + (row + 0.5) * cell);
    };
    {
        ChessProbe chess;
        const int n = searchesAfterUndoAndReplay<ChessProbe>(chess, [&](ChessProbe& v) {
            clickAt(&v, centre(v.boardRect(), 6, 4), Qt::LeftButton);
            clickAt(&v, centre(v.boardRect(), 4, 4), Qt::LeftButton);
            return !v.saveState().isEmpty();
        });
        std::printf("      chess: %d searches\n", n);
        check(n == 1, "chess: a timer from before an undo starts no search");
    }
    {
        ReversiProbe reversi;
        const int n = searchesAfterUndoAndReplay<ReversiProbe>(reversi, [&](ReversiProbe& v) {
            for (int i = 0; i < 64 && v.saveState().isEmpty(); ++i)
                clickAt(&v, centre(v.boardRect(), i / 8, i % 8), Qt::LeftButton);
            return !v.saveState().isEmpty();
        });
        std::printf("      reversi: %d searches\n", n);
        check(n == 1, "reversi: a timer from before an undo starts no search");
    }
    {
        DraughtsProbe draughts;
        const int n = searchesAfterUndoAndReplay<DraughtsProbe>(draughts, [&](DraughtsProbe& v) {
            for (int c = 0; c < 8 && v.saveState().isEmpty(); ++c) {
                for (int d : { -1, 1 }) {
                    if (c + d < 0 || c + d > 7 || !v.saveState().isEmpty())
                        continue;
                    clickAt(&v, centre(v.boardRect(), 5, c), Qt::LeftButton);
                    clickAt(&v, centre(v.boardRect(), 4, c + d), Qt::LeftButton);
                }
            }
            return !v.saveState().isEmpty();
        });
        std::printf("      draughts: %d searches\n", n);
        check(n == 1, "draughts: a timer from before an undo starts no search");
    }
}

// GHUB-0309 (puzzles-arcade-02): Space let go of on another page never
// reaches the table, so leaving it must drop the plunger as well.
void pinballLeavingDropsThePlunger()
{
    PinballView view;
    QKeyEvent spaceDown(QEvent::KeyPress, Qt::Key_Space, Qt::NoModifier);
    QCoreApplication::sendEvent(&view, &spaceDown);
    view.deactivate();
    view.activate();
    pump(200);
    std::printf("      pinball: plunger charge %.3f after coming back\n", view.table().plunger());
    check(view.table().ballInLane() && view.table().plunger() == 0.0,
          "pinball: coming back to the table leaves the plunger uncharged");
}

// GHUB-0431: a hit throws sparks and shows its points where it happened, a
// moving ball leaves a trail, and between games the lamps play a light show.
// The Effects setting reaches each: Off throws no sparks and draws no trail,
// but the points -- news rather than decoration -- still show.
// GHUB-0435: the snake glides between squares while the rules still step a
// whole square, an apple bursts as it is eaten, and the speed a new game
// sets off at is a choice kept across a restart.
void snakeGlidesBurstsAndKeepsItsSpeed()
{
    {
        QSettings().remove(QStringLiteral("snake/mode"));
        SnakeView view;
        QAction* pause = view.gameActions().at(1);
        check(!pause->isEnabled(), "snake: Pause waits for first move");
        const QString key = SnakeView::bestKeyFor(view.mode());
        QSettings().remove(key);
        SnakeBoard& board = view.boardForTest();
        pressKey(&view, board.food().y() == board.head().y() ? Qt::Key_Up : Qt::Key_Right);
        check(pause->isEnabled(), "snake: Pause works after starting");
        for (int i = 0; i < SnakeBoard::kWidth && !board.over(); ++i)
            view.stepForTest();
        check(board.dead() && board.score() == 0 && !QSettings().contains(key), "snake: zero is no record");
    }
    {
        SnakeView v;
        v.resize(720, 560);
        const QPoint head = v.boardForTest().head();
        v.stepForTest();
        const QPointF half = v.segmentShownAt(0, 0.5);
        std::printf("      snake: head %d,%d stepped to %d,%d, drawn half-way at %.2f,%.2f\n", head.x(), head.y(),
                    v.boardForTest().head().x(), v.boardForTest().head().y(), half.x(), half.y());
        check(v.boardForTest().head() == head + QPoint(1, 0) && half == QPointF(head) + QPointF(0.5, 0.0),
              "snake: half-way through a step the head is drawn half-way between squares");
    }
    {
        const effects::Level was = effects::level();
        effects::setLevel(effects::Level::Full);
        SnakeView v;
        v.resize(720, 560);
        SnakeBoard& board = v.boardForTest();
        for (int i = 0; i < 200 && board.score() == 0 && !board.over(); ++i) {
            board.turn(board.pilot());
            v.stepForTest();
        }
        std::printf("      snake: score %d, %d sparks after the first apple\n", board.score(), v.sparksShown());
        check(board.score() > 0 && v.sparksShown() > 0, "snake: eating an apple throws a burst of sparks");
        effects::setLevel(was);
    }
    {
        const QString key = QStringLiteral("snake/start_speed");
        const QVariant was = QSettings().value(key);
        using Speed = SnakeView::StartSpeed;
        {
            SnakeView v;
            QAction* fast = nullptr;
            for (QAction* a : v.gameActions())
                if (a->objectName() == QLatin1String("snake/speed/fast"))
                    fast = a;
            check(fast != nullptr, "snake: offers a Fast start");
            if (fast)
                fast->trigger();
        }
        SnakeView again;
        std::printf("      snake: a fresh view starts at %d ms (Fast is %d, Medium %d)\n", again.stepIntervalMs(),
                    SnakeView::startIntervalMs(Speed::Fast), SnakeView::startIntervalMs(Speed::Medium));
        check(again.startSpeed() == Speed::Fast && again.stepIntervalMs() == SnakeView::startIntervalMs(Speed::Fast)
                  && SnakeView::startIntervalMs(Speed::Fast) < SnakeView::startIntervalMs(Speed::Medium),
              "snake: the start speed chosen is kept, and the next game sets off at it");
        if (was.isValid())
            QSettings().setValue(key, was);
        else
            QSettings().remove(key);
    }
}

// GHUB-0436: the way to play is kept across a restart, each keeps its own
// best score, and in Wrap the head glides in from the far edge rather than
// sweeping back across the board.
void snakeModesAreKeptAndScoredApart()
{
    using Mode = SnakeBoard::Mode;
    const QString key = QStringLiteral("snake/mode");
    const QVariant was = QSettings().value(key);
    {
        SnakeView v;
        QAction* wrap = nullptr;
        for (QAction* a : v.gameActions())
            if (a->objectName() == QLatin1String("snake/mode/wrap"))
                wrap = a;
        check(wrap != nullptr, "snake: offers Wrap");
        if (wrap)
            wrap->trigger();
    }
    SnakeView again;
    check(again.mode() == Mode::Wrap && again.boardForTest().mode() == Mode::Wrap,
          "snake: the way to play chosen is kept, and the next game is played that way");

    const QStringList keys { SnakeView::bestKeyFor(Mode::Walls), SnakeView::bestKeyFor(Mode::Wrap),
                             SnakeView::bestKeyFor(Mode::Blocks), SnakeView::bestKeyFor(Mode::Bonus) };
    std::printf("      snake best keys: %s\n", qPrintable(keys.join(u' ')));
    check(keys.first() == QStringLiteral("snake/best_score") && QSet<QString>(keys.begin(), keys.end()).size() == 4,
          "snake: each way to play keeps its own best, and Walls keeps the key it always had");

    // Drive right until the head comes through the edge.
    SnakeBoard& board = again.boardForTest();
    for (int i = 0; i < SnakeBoard::kWidth && board.head().x() != 0; ++i)
        again.stepForTest();
    const QPointF half = again.segmentShownAt(0, 0.5);
    std::printf("      snake wrap: head at %d,%d, drawn half-way at %.2f,%.2f\n", board.head().x(), board.head().y(),
                half.x(), half.y());
    check(board.head().x() == 0 && !board.dead() && std::abs(half.x() + 0.5) < 1e-9,
          "snake wrap: through the edge, the head glides in from just past the other side");

    if (was.isValid())
        QSettings().setValue(key, was);
    else
        QSettings().remove(key);
}

// A 2048 save, version 1 for the classic board and 2 for any other size.
QByteArray twenty48Blob(int size, const std::vector<int>& cells, int score)
{
    QByteArray blob;
    QDataStream out(&blob, QIODevice::WriteOnly);
    out.setVersion(QDataStream::Qt_6_0);
    if (size == Twenty48Board::kSize)
        out << quint32(1);
    else
        out << quint32(2) << qint32(size);
    out << qint32(score) << false;
    for (int v : cells)
        out << qint32(v);
    return blob;
}

// GHUB-0437: a push slides its tiles and pops what joined, a new biggest
// tile from 128 up bursts, undo in the middle of a slide puts the board
// straight back, and every value carries a mark of its own besides its
// colour.
void twenty48AnimatesAndMarks()
{
    const effects::Level was = effects::level();
    effects::setLevel(effects::Level::Full);
    {
        std::vector<int> cells(16, 0);
        cells[0] = 64;
        cells[1] = 64;
        cells[4] = 2;
        Twenty48View v;
        v.resize(520, 560);
        check(v.restoreState(twenty48Blob(4, cells, 512)), "2048: a board of two 64s loads");
        pressKey(&v, Qt::Key_Left);
        const bool moving = v.hasPendingAnimation();
        const int sparks = v.sparksShown();
        const QImage during = renderOf(&v);
        const bool settled = settle(&v, 3000);
        const QImage after = renderOf(&v);
        std::printf("      2048: moving %d, %d sparks, settled %d\n", int(moving), sparks, int(settled));
        check(moving && during != after, "2048: a push slides its tiles rather than jumping");
        check(sparks > 0, "2048: a new biggest tile of 128 bursts");
        check(settled, "2048: and the push settles");
    }
    {
        std::vector<int> cells(16, 0);
        cells[0] = 2;
        cells[1] = 2;
        Twenty48View v;
        v.resize(520, 560);
        v.restoreState(twenty48Blob(4, cells, 0));
        const QImage start = renderOf(&v);
        QAction* undo = nullptr;
        for (QAction* a : v.gameActions())
            if (a->shortcut() == QKeySequence(QKeySequence::Undo))
                undo = a;
        pressKey(&v, Qt::Key_Left);
        if (undo)
            undo->trigger();
        check(undo != nullptr && !v.hasPendingAnimation() && renderOf(&v) == start,
              "2048: undo in the middle of a slide puts the board straight back");
    }
    effects::setLevel(was);

    std::set<std::pair<int, int>> marks;
    bool inRange = true;
    for (int k = 1; (1LL << k) <= Twenty48Board::maxTile(Twenty48Board::kMaxSize); ++k) {
        const TileMark m = tileMark(1 << k);
        inRange = inRange && m.pips >= 1 && m.pips <= 6;
        marks.insert({ m.pips, m.tier });
    }
    std::printf("      2048: %d distinct marks\n", int(marks.size()));
    check(inRange && int(marks.size()) == 30, "2048: every tile value has a mark of its own, one to six pips");
}

// GHUB-0437: the board's size is kept across a restart, each size keeps its
// own best, and a game on another size saves and comes back at that size.
// GHUB-0462: Sea Battle places a ship by a drag, turns it by a click, fires by
// a click and by the keys, hears the computer answer, keeps a game half way,
// and keeps the level and the salvo switch for next time.
class SeaBattleProbe : public SeaBattleView
{
public:
    using SeaBattleView::Layout;
    using SeaBattleView::layout;
};

void seaBattlePlacesFiresAndKeeps()
{
    namespace sb = seabattle;
    const QString levelKey = QStringLiteral("seabattle/level");
    const QString salvoKey = QStringLiteral("seabattle/salvo");
    const QVariant levelWas = QSettings().value(levelKey);
    const QVariant salvoWas = QSettings().value(salvoKey);
    QSettings().remove(levelKey);
    QSettings().remove(salvoKey);

    SeaBattleProbe v;
    v.resize(1390, 1130);
    v.show();
    pump(20);
    const SeaBattleProbe::Layout l = v.layout();
    const auto centreOf = [&](int side, int row, int col) {
        return QPointF(l.grid[side].left() + (col + 0.5) * l.cell, l.grid[side].top() + (row + 0.5) * l.cell);
    };
    const auto send = [&](QEvent::Type type, QPointF p, Qt::MouseButton button, Qt::MouseButtons held) {
        QMouseEvent e(type, p, v.mapToGlobal(p), button, held, Qt::NoModifier);
        QApplication::sendEvent(&v, &e);
    };
    check(v.saveState().isEmpty(), "sea battle: a fleet nobody has touched is not worth keeping");

    // Drag the patrol boat to the first free place that is not its own.
    const sb::Fleet fleet = v.gameForTest().waters(0).fleet();
    const sb::Ship boat = fleet[4];
    sb::Ship to = boat;
    for (int r = 0; r < sb::kSize && to == boat; ++r)
        for (int c = 0; c < sb::kSize && to == boat; ++c) {
            const sb::Ship t { r, c, boat.across, boat.length };
            if (!(t == boat) && sb::fits(fleet, 4, t))
                to = t;
        }
    const QPointF from = centreOf(0, boat.row, boat.col);
    const QPointF dest = centreOf(0, to.row, to.col);
    send(QEvent::MouseButtonPress, from, Qt::LeftButton, Qt::LeftButton);
    for (int step = 1; step <= 4; ++step)
        send(QEvent::MouseMove, from + (dest - from) * (step / 4.0), Qt::NoButton, Qt::LeftButton);
    send(QEvent::MouseButtonRelease, dest, Qt::LeftButton, Qt::NoButton);
    check(v.gameForTest().waters(0).fleet()[4] == to, "sea battle: dragging a ship moves it");
    check(!v.saveState().isEmpty(), "sea battle: and a fleet you have moved is worth keeping");

    // A click on it, with no drag, turns it -- or says why it cannot.
    clickAt(&v, dest, Qt::LeftButton);
    const sb::Ship after = v.gameForTest().waters(0).fleet()[4];
    check(after.across != to.across || v.shotSentence().contains(QStringLiteral("no room")),
          "sea battle: a click on a ship turns it, or says there is no room");

    pressKey(&v, Qt::Key_B);
    check(v.gameForTest().phase() == sb::Phase::Battle, "sea battle: B starts the battle");
    clickAt(&v, centreOf(1, 0, 0), Qt::LeftButton);
    check(v.gameForTest().log().size() == 1 && v.gameForTest().log()[0].side == 0
              && v.gameForTest().log()[0].at == sb::Square { 0, 0 },
          "sea battle: a click on the computer's sea fires at that square");
    check(v.shotSentence().contains(QStringLiteral("A1")), "sea battle: and the board says where the shot fell");
    QElapsedTimer wait;
    wait.start();
    while (v.gameForTest().log().size() < 2 && wait.elapsed() < 10000)
        pump(20);
    check(v.gameForTest().log().size() == 2 && v.gameForTest().toMove() == 0,
          "sea battle: the computer answers after its pause, and the turn comes back");
    check(v.shotSentence().startsWith(QStringLiteral("The computer fired at")),
          "sea battle: and its shot is said on the board");
    pressKey(&v, Qt::Key_Right);
    pressKey(&v, Qt::Key_Space);
    check(v.gameForTest().log().size() == 3, "sea battle: Space fires at the square in the frame");

    // Half way: the save comes back shot for shot.
    v.deactivate();
    const QByteArray blob = v.saveState();
    SeaBattleView back;
    check(back.restoreState(blob) && back.gameForTest().save() == v.gameForTest().save(),
          "sea battle: a game left half way comes back as it was");
    QByteArray broken = blob;
    broken.chop(2);
    SeaBattleView refused;
    const QByteArray fresh = refused.gameForTest().save();
    check(!refused.restoreState(broken) && refused.gameForTest().save() == fresh,
          "sea battle: a broken save is refused and the fresh game kept");

    // The level and the salvo switch are kept.
    for (QAction* a : v.gameActions())
        if (a->text() == QStringLiteral("Hard") || a->text() == QStringLiteral("Salvo")) // untranslated: the test's own lookup
            a->trigger();
    SeaBattleView again;
    check(again.level() == sb::Level::Hard && again.gameForTest().salvo(),
          "sea battle: Hard and Salvo are kept, and the next game is played that way");

    QSettings s;
    s.remove(levelKey);
    s.remove(salvoKey);
    if (levelWas.isValid())
        s.setValue(levelKey, levelWas);
    if (salvoWas.isValid())
        s.setValue(salvoKey, salvoWas);
}

void twenty48SizesAreKeptAndScoredApart()
{
    const QString key = QStringLiteral("twenty48/size");
    const QVariant was = QSettings().value(key);
    {
        Twenty48View v;
        QAction* five = nullptr;
        for (QAction* a : v.gameActions())
            if (a->objectName() == QLatin1String("twenty48/size/5"))
                five = a;
        check(five != nullptr, "2048: offers a 5 × 5 board");
        if (five)
            five->trigger();
        check(v.gridSize() == 5, "2048: picking it starts a game on it");
    }
    Twenty48View again;
    again.resize(520, 560);
    check(again.gridSize() == 5, "2048: the size chosen is kept for the next game");

    const QStringList keys { Twenty48View::bestKeyFor(3), Twenty48View::bestKeyFor(4), Twenty48View::bestKeyFor(5),
                             Twenty48View::bestKeyFor(6) };
    std::printf("      2048 best keys: %s\n", qPrintable(keys.join(u' ')));
    check(keys.at(1) == QStringLiteral("twenty48/best_score") && QSet<QString>(keys.begin(), keys.end()).size() == 4,
          "2048: each size keeps its own best, and 4 × 4 keeps the key it always had");

    for (Qt::Key k : { Qt::Key_Left, Qt::Key_Up, Qt::Key_Right, Qt::Key_Down })
        pressKey(&again, k);
    settle(&again, 3000);
    const QByteArray saved = again.saveState();
    const QImage played = renderOf(&again);
    QSettings().setValue(key, 4);
    Twenty48View back;
    back.resize(again.size());
    const bool restored = back.restoreState(saved);
    check(restored && back.gridSize() == 5 && renderOf(&back) == played,
          "2048: a 5 × 5 game saves and comes back at its size");

    if (was.isValid())
        QSettings().setValue(key, was);
    else
        QSettings().remove(key);
}

// GHUB-0451 follow-up: a bumper hit again while its points still rise adds
// to them. Two words stacked there drew the newer one's dark outline over
// the older one's letters, leaving a black smudge above the newer points.
void pinballRepeatHitsShareOnePopup()
{
    PinballView view;
    view.resize(640, 900);
    view.tableForTest().placeBall({ 105, 292 }, { 300, 0 }); // into the left bumper
    view.tickForTest();
    const QStringList first = view.hitPointsTextShown();
    for (int i = 0; i < 8; ++i)
        view.tickForTest();
    view.tableForTest().placeBall({ 105, 292 }, { 300, 0 });
    view.tickForTest();
    const QStringList both = view.hitPointsTextShown();
    std::printf("      pinball: after one hit [%s], after two [%s]\n", qPrintable(first.join(u',')),
                qPrintable(both.join(u',')));
    const int each = first.isEmpty() ? 0 : first.constFirst().mid(1).toInt();
    check(first.size() == 1 && both.size() == 1 && both.constFirst() == QStringLiteral("+%1").arg(2 * each),
          "pinball: a second hit on the same bumper adds to its points rather than stacking another");
}

void pinballEffectsOnTheTable()
{
    const effects::Level was = effects::level();
    for (const effects::Level level : { effects::Level::Full, effects::Level::Off }) {
        effects::setLevel(level);
        PinballView view;
        view.resize(640, 900);
        view.tableForTest().placeBall({ 105, 292 }, { 300, 0 }); // into the left bumper
        view.tickForTest();
        const int sparks = view.sparksShown();
        const int points = view.hitPointsShown();
        view.tableForTest().placeBall({ 200, 200 }, { 0, 600 });
        for (int i = 0; i < 6; ++i)
            view.tickForTest();
        const int trail = view.trailLength();
        std::printf("      pinball effects %s: %d sparks, %d points shown, trail %d\n",
                    level == effects::Level::Full ? "Full" : "Off", sparks, points, trail);
        if (level == effects::Level::Full)
            check(sparks > 0 && points > 0 && trail > 0,
                  "pinball: a hit throws sparks and shows its points, and the ball leaves a trail");
        else
            check(sparks == 0 && points > 0 && trail == 0,
                  "pinball: with effects Off, no sparks or trail, but the points still show");
    }
    effects::setLevel(was);

    PinballView view;
    view.resize(640, 900);
    for (int i = 0; i < 20 && !view.table().gameOver(); ++i) {
        view.tableForTest().placeBall({ 200, 700 }, { 0, 400 });
        for (int frame = 0; frame < 15; ++frame)
            view.tickForTest();
    }
    for (int frame = 0; frame < 200; ++frame) // past every hit's sparks and words
        view.tickForTest();
    QImage before(view.size(), QImage::Format_ARGB32_Premultiplied);
    view.render(&before);
    for (int frame = 0; frame < 12; ++frame)
        view.tickForTest();
    QImage after(view.size(), QImage::Format_ARGB32_Premultiplied);
    view.render(&after);
    check(view.table().gameOver() && activeTimers(&view) > 0 && before != after,
          "pinball: between games the table keeps its lamps going in a light show");
    view.deactivate();
    check(activeTimers(&view) == 0, "pinball: and the show stops when the hub leaves the table");
}

// GHUB-0428: news is called out on the table, large, where the player is
// looking: a finished mission with the one that comes next, and the bonus as
// the ball is lost.
void pinballCalloutsOnTheTable()
{
    PinballView view;
    view.resize(640, 900);
    PinballTable& t = view.tableForTest();
    t.launch();
    for (int frame = 0; frame < 60 * 11; ++frame) { // past the ball saver
        t.placeBall({ 200, 200 }, { 0, 0 });
        view.tickForTest();
    }
    for (const PinballTable::Rollover& r : std::vector<PinballTable::Rollover>(t.rollovers())) {
        t.placeBall(r.at - QPointF(0, 4), { 0, 300 });
        view.tickForTest();
    }
    QStringList said = view.calloutsShown();
    std::printf("      pinball callouts: %s\n", qPrintable(said.join(QStringLiteral(" | "))));
    const auto starting = [&said](const QString& start) {
        return std::any_of(said.begin(), said.end(), [&start](const QString& s) { return s.startsWith(start); });
    };
    check(said.contains(QStringLiteral("MISSION COMPLETE")) && starting(QStringLiteral("NEXT: ")),
          "pinball: a finished mission is called out on the table, with the next one");

    const int counted = t.bonus() * t.multiplier();
    t.placeBall({ 200, 700 }, { 0, 400 });
    for (int frame = 0; frame < 15; ++frame)
        view.tickForTest();
    said = view.calloutsShown();
    std::printf("      pinball callouts: %s\n", qPrintable(said.join(QStringLiteral(" | "))));
    check(counted > 0 && said.contains(QLocale().toString(counted)),
          "pinball: the end-of-ball bonus is called out on the table");
}

// GHUB-0429: the lock and multiball are called out on the table, and every
// ball in play is drawn with its own trail.
void pinballMultiballOnTheTable()
{
    PinballView view;
    view.resize(1390, 1130);
    PinballTable& t = view.tableForTest();
    t.launch();
    for (int frame = 0; frame < 60 * 11; ++frame) { // past the ball saver
        t.placeBall({ 200, 200 }, { 0, 0 });
        view.tickForTest();
    }
    t.placeBall(PinballTable::kSaucer + QPointF(0, -6), { 0, 60 });
    view.tickForTest();
    const QStringList locked = view.calloutsShown();
    t.launch();
    t.placeBall(PinballTable::kSaucer + QPointF(0, -6), { 0, 60 });
    view.tickForTest();
    const QStringList started = view.calloutsShown();
    int most = 0;
    int mostLines = int(started.size());
    for (int frame = 0; frame < 90; ++frame) {
        for (size_t i = 0; i < t.balls().size(); ++i)
            if (!t.balls()[i].inLane && t.balls()[i].at.y() < 400.0)
                t.placeBall(i, { 120.0 + 70.0 * double(i), 330.0 + 20.0 * double(i) }, { 40, 300 });
        view.tickForTest();
        most = std::max(most, int(t.balls().size()));
        mostLines = std::max(mostLines, int(view.calloutsShown().size()));
    }
    std::printf("      pinball multiball: %d balls at once, trail %d; callouts at start: %s\n", most,
                view.trailLength(), qPrintable(started.join(QStringLiteral(" | "))));
    check(locked.contains(QStringLiteral("BALL 1 LOCKED")) && started.contains(QStringLiteral("MULTIBALL!")),
          "pinball: a lock and multiball are called out on the table");
    // GHUB-0451: a burst of news shows as two lines at most, so the words
    // never cover the bumpers while three balls are in play.
    check(mostLines <= 2, "pinball: no more than two callouts show at once, even as multiball starts");
    check(most == 3 && t.multiball() && view.trailLength() > 0,
          "pinball: in multiball three balls roll, each with its trail");
}

// GHUB-0430: the Up arrow nudges. The table shakes as far as the Effects
// setting allows, and nudging too often warns, then tilts -- on the table.
void pinballNudgeOnTheTable()
{
    const effects::Level was = effects::level();
    for (const effects::Level level : { effects::Level::Full, effects::Level::Off }) {
        effects::setLevel(level);
        PinballView view;
        view.resize(640, 900);
        PinballTable& t = view.tableForTest();
        t.launch();
        while (!t.ballInPlayfield())
            view.tickForTest();
        t.placeBall({ 200, 300 }, { 0, 0 });
        const QPointF before = t.velocity();
        QKeyEvent up(QEvent::KeyPress, Qt::Key_Up, Qt::NoModifier);
        QCoreApplication::sendEvent(&view, &up);
        const bool lifted = t.velocity().y() < before.y() - 100.0;
        view.tickForTest();
        const double shake = view.shakeShown();
        std::printf("      pinball nudge, effects %s: shake %.2f px\n", level == effects::Level::Full ? "Full" : "Off",
                    shake);
        if (level == effects::Level::Full) {
            check(lifted && shake > 0.0, "pinball: the Up arrow nudges the ball, and the table shakes");
            QCoreApplication::sendEvent(&view, &up);
            view.tickForTest();
            const bool warned = view.calloutsShown().contains(QStringLiteral("WARNING"));
            QCoreApplication::sendEvent(&view, &up);
            view.tickForTest();
            check(warned && t.tilted(), "pinball: nudging too often warns on the table, then tilts");
        } else {
            check(lifted && shake == 0.0, "pinball: with effects Off the nudge still works, but nothing shakes");
        }
    }
    effects::setLevel(was);
}

// GHUB-0409 (puzzles-arcade-41): the one clock the timed puzzles share, on a
// time source the test moves itself, so nothing here waits on a real second.
void gameClockCounts()
{
    qint64 now = 1000;
    GameClock c([&now] { return now; });
    check(c.elapsedMs() == 0 && !c.started(), "gameclock: a fresh clock reads zero and is not started");
    now += 500;
    check(c.elapsedMs() == 0, "gameclock: an unstarted clock does not count");

    c.start();
    now += 300;
    check(c.elapsedMs() == 300, "gameclock: a started clock counts");

    c.setPaused(true);
    now += 5000;
    check(c.elapsedMs() == 300, "gameclock: pausing banks the time and stops counting");
    c.setPaused(false);
    now += 200;
    check(c.elapsedMs() == 500, "gameclock: resuming from a pause continues from the bank");

    c.suspend();
    now += 5000;
    check(c.elapsedMs() == 500, "gameclock: a suspended clock does not count");
    c.suspend();
    check(c.elapsedMs() == 500, "gameclock: suspending twice banks nothing twice");
    c.resume();
    now += 100;
    check(c.elapsedMs() == 600, "gameclock: resume continues from the bank");

    c.setPaused(true);
    c.resume();
    now += 100;
    check(c.elapsedMs() == 600, "gameclock: resume does not unpause");
    c.setPaused(false);

    c.stop();
    now += 9000;
    check(c.elapsedMs() == 600 && c.stopped(), "gameclock: stop freezes the time");
    c.setPaused(true);
    c.setPaused(false);
    c.suspend();
    c.resume();
    now += 9000;
    check(c.elapsedMs() == 600, "gameclock: pause and resume cannot restart a stopped clock");

    c.reset();
    now += 100;
    check(c.elapsedMs() == 0 && !c.started() && !c.stopped(), "gameclock: reset puts it back to the start");
}

void gameClockRestoreAndCap()
{
    qint64 now = 0;
    GameClock c([&now] { return now; });
    c.restore(4000);
    now += 7000;
    check(c.elapsedMs() == 4000 && c.suspended() && c.started(),
          "gameclock: a restored clock holds its time until resumed");
    c.resume();
    now += 250;
    check(c.elapsedMs() == 4250, "gameclock: a restored clock counts on from the saved time");

    GameClock capped([&now] { return now; });
    capped.setCap(1000);
    capped.start();
    now += 5000;
    check(capped.elapsedMs() == 1000, "gameclock: the cap bounds what it reports");

    GameClock real;
    real.start();
    check(real.elapsedMs() >= 0 && real.elapsedMs() < 5000, "gameclock: the default time source reads a small time");
}

// GHUB-0309 (puzzles-arcade-07): the clock stops when the field is won or
// lost, so the time shown later is the time the game ended on. The view is
// never shown, so the end-of-game box never opens.
void minesweeperClockStopsAtTheEnd()
{
    MinesweeperView view;
    view.resize(700, 640);
    QString status;
    QObject::connect(&view, &GameView::statusChanged,
                     [&status](const QString& s) { status = s; });
    const auto playing = [&status] {
        return status.isEmpty() || status.contains(QStringLiteral("Digging"))
            || status.contains(QStringLiteral("Click anywhere"));
    };
    for (int row = 0; row < 40 && playing(); ++row) {
        for (int i = 0; i < 40; ++i)
            pressKey(&view, Qt::Key_Left);
        for (int col = 0; col < 40 && playing(); ++col) {
            pressKey(&view, Qt::Key_Space);
            pressKey(&view, Qt::Key_Right);
        }
        pressKey(&view, Qt::Key_Down);
    }
    check(!playing(), "minesweeper: digging every square ends the game");
    const QString atEnd = status;
    pump(1200);
    view.deactivate();
    view.activate();
    check(status == atEnd, "minesweeper: the clock shows the time the game ended on");
}

// GHUB-0311 (puzzles-arcade-10): a version 1 save carries no cursor, so the
// restore must not keep a cursor that sits off the restored field. Expert is
// 30 wide; a Beginner field is 9.
void minesweeperV1RestoreKeepsTheCursorOnTheField()
{
    const auto pickLevel = [](MinesweeperView& view, const QString& name) {
        for (QAction* a : view.gameActions())
            if (a->text() == name)
                a->trigger();
    };

    MinesweeperView beginner;
    beginner.resize(700, 640);
    pickLevel(beginner, QStringLiteral("Beginner"));
    pressKey(&beginner, Qt::Key_Space);
    QByteArray blob = beginner.saveState();
    check(!blob.isEmpty(), "minesweeper: a dug Beginner field is worth saving");
    {
        QByteArray longGame = blob;
        QDataStream out(&longGame, QIODevice::ReadWrite);
        out.skipRawData(8);
        out << qint64(360000000);
        MinesweeperView timed;
        check(timed.restoreState(longGame), "mines accepts 100 hours");
        timed.activate();
        pump(10);
        timed.deactivate();
        check(beginner.restoreState(timed.saveState()), "mines keeps 100 hours reloadable");
    }
    {
        QByteArray field = blob;
        QDataStream out(&field, QIODevice::ReadWrite);
        out.skipRawData(21); // version, level, time, pause and square count
        for (int i = 0; i < 81; ++i)
            out << quint8(i >= 71 ? 1 : i == 0 ? 2 : i == 1 ? 4 : 0);
        MinesweeperProbe blank;
        blank.resize(700, 640);
        blank.show();
        blank.activate();
        check(blank.restoreState(field), "mines: a flag beside a blank loads");
        pressKey(&blank, Qt::Key_H);
        pumpUntil([&] { return blank.hintForTest().step() != BoardHint::Step::Thinking; }, 20000);
        check(blank.hintForTest().sentence().contains(QLatin1String("blank")), "mines points to a blank");
        pressKey(&blank, Qt::Key_H);
        pressKey(&blank, Qt::Key_H);
        check(blank.hintForTest().sentence().contains(QLatin1String("no mines")), "mines explains a blank");
    }
    // Rewrite it as version 1: the version is the leading quint32, and a v1
    // blob ends with the squares, before the two qint16 cursor figures.
    blob.chop(4);
    blob[0] = 0;
    blob[1] = 0;
    blob[2] = 0;
    blob[3] = 1;

    MinesweeperProbe expert;
    expert.resize(700, 640);
    pickLevel(expert, QStringLiteral("Expert"));
    for (int i = 0; i < 25; ++i)
        pressKey(&expert, Qt::Key_Right);
    check(expert.cursorCell().x() == 25, "minesweeper: the cursor walks to Expert's column 25");
    pressKey(&expert, Qt::Key_Space);
    QByteArray shortSave = expert.saveState();
    shortSave.chop(1);
    MinesweeperProbe small;
    pickLevel(small, QStringLiteral("Beginner"));
    const QPoint before = small.cursorCell();
    check(!small.restoreState(shortSave) && small.cursorCell() == before, "truncated field keeps cursor");
    check(expert.restoreState(blob), "minesweeper: a version 1 save reads back");
    const QPoint at = expert.cursorCell();
    check(at.x() >= 0 && at.x() < 9 && at.y() >= 0 && at.y() < 9,
          "minesweeper: and the cursor is on the restored Beginner field");
    QSettings().remove(QStringLiteral("minesweeper/level"));
}

// GHUB-0446: the No-Guess choice is kept, a board says what it really is, its
// times stay apart, and the hint takes three presses, rests on numbers that are
// showing and is never dug through.
void minesweeperNoGuessAndHint()
{
    const auto action = [](MinesweeperView& view, const char* text) -> QAction* {
        for (QAction* a : view.gameActions())
            if (a->text() == QLatin1String(text))
                return a;
        return nullptr;
    };
    QSettings().remove(QStringLiteral("minesweeper/noGuess"));
    {
        MinesweeperProbe view;
        check(action(view, "No-Guess Boards") != nullptr && !action(view, "No-Guess Boards")->isChecked(),
              "minesweeper: No-Guess Boards is there, and off to begin with");
        action(view, "No-Guess Boards")->setChecked(true);
        action(view, "Expert")->trigger();
    }
    MinesweeperProbe view;
    view.resize(1390, 1000);
    view.show();
    view.activate();
    drain();
    check(action(view, "No-Guess Boards")->isChecked(), "minesweeper: the No-Guess choice is kept");

    const BoardHint& hint = view.hintForTest();
    const auto ask = [&] {
        pressKey(&view, Qt::Key_H);
        return pumpUntil([&hint] { return hint.step() != BoardHint::Step::Thinking; }, 20000);
    };
    check(ask() && hint.sentence().contains(QLatin1String("first dig")), "minesweeper hint: any first dig will do");
    for (int i = 0; i < 8; ++i) {
        pressKey(&view, Qt::Key_Down);
        pressKey(&view, Qt::Key_Right);
    }
    pressKey(&view, Qt::Key_Space);
    check(view.field().noGuess() && view.lastStatus().contains(QLatin1String("No-guess board")),
          "minesweeper: the first dig lays a no-guess board and the game says so");
    check(hint.step() == BoardHint::Step::Off, "minesweeper hint: a dig puts it away");

    const QImage plain = renderOf(&view);
    check(ask() && hint.step() == BoardHint::Step::Which && !hint.answer().basis.empty(),
          "minesweeper hint: the first press rings the numbers to read");
    bool showing = true;
    for (const QRect& at : hint.answer().basis)
        showing = showing && view.field().at(at.y(), at.x()).revealed;
    check(showing, "minesweeper hint: every ringed number is one on show");
    const QString which = hint.sentence();
    const QImage one = renderOf(&view);
    pressKey(&view, Qt::Key_H);
    const QString where = hint.sentence();
    const QImage two = renderOf(&view);
    pressKey(&view, Qt::Key_H);
    const QString why = hint.sentence();
    std::printf("      minesweeper hint: \"%s\" / \"%s\" / \"%s\"\n", qPrintable(which), qPrintable(where), qPrintable(why));
    check(hint.step() == BoardHint::Step::Why && which != where && where != why && one != plain && two != one,
          "minesweeper hint: then the square, then the reason");
    const QRect at = hint.answer().where;
    check(view.field().at(at.y(), at.x()).mine == hint.answer().avoid, "minesweeper hint: and it is right");

    for (const QSize size : { QSize(1390, 1000), QSize(3840, 2050), view.minimumSize() }) {
        view.resize(size);
        renderOf(&view);
        const QRectF plate = hint.plate();
        const QRect r = view.fieldRect();
        const double cell = double(r.width()) / view.field().width();
        std::printf("      minesweeper hint at %dx%d: plate %.0fx%.0f at (%.0f, %.0f)\n", size.width(), size.height(),
                    plate.width(), plate.height(), plate.x(), plate.y());
        check(!plate.isEmpty(), "minesweeper hint: the words are on the play surface at every size");
        if (letterWidthPerEm(view.font()) < kStubLetterWidth && size.width() > 1000)
            check(!plate.intersects(QRectF(r.x() + at.x() * cell, r.y() + at.y() * cell, cell, cell)),
                  "minesweeper hint: the words are off the square they speak of");
    }
    view.resize(1390, 1000);
    renderOf(&view);
    const std::vector<Minefield::Square> before = view.field().squares();
    clickAt(&view, hint.plate().center(), Qt::LeftButton);
    const auto sameDug = [&before](const std::vector<Minefield::Square>& now) {
        return std::equal(before.begin(), before.end(), now.begin(), [](const auto& a, const auto& b) {
            return a.revealed == b.revealed && a.flagged == b.flagged;
        });
    };
    check(hint.step() == BoardHint::Step::Off && sameDug(view.field().squares()),
          "minesweeper hint: a click on the words puts them away and digs nothing");

    MinesweeperProbe back;
    check(back.restoreState(view.saveState()) && back.field().noGuess(), "minesweeper: a no-guess board is still one after a save");
    action(view, "No-Guess Boards")->setChecked(false);
    check(view.field().noGuess() && hint.sentence().contains(QLatin1String("next new game")),
          "minesweeper: switching it off leaves the board in play, and says so");
    action(view, "New Game")->trigger();
    check(!view.field().noGuessAsked(), "minesweeper: and the next field is an ordinary one");
    check(Scores::minesweeperBestTime(2, true) != Scores::minesweeperBestTime(2),
          "minesweeper: no-guess times are kept apart");

    action(view, "No-Guess Boards")->setChecked(true);
    view.setNoGuessTriesForTest(0);
    action(view, "New Game")->trigger();
    pressKey(&view, Qt::Key_Space);
    check(view.field().minesPlaced() && !view.field().noGuess()
              && hint.sentence().contains(QLatin1String("may need a guess"))
              && !view.lastStatus().contains(QLatin1String("No-guess board")),
          "minesweeper: when no such board is found the game says so on the field");
    view.deactivate();
    QSettings().remove(QStringLiteral("minesweeper/noGuess"));
    QSettings().remove(QStringLiteral("minesweeper/level"));
}

void freecellUndoRestoresTheWin()
{
    QByteArray blob;
    QDataStream out(&blob, QIODevice::WriteOnly);
    out << quint32(1) << qint32(51);
    cardcodec::writePile(out, { Card { Suit::Clubs, kKing, true } });
    for (int i = 1; i < FreeCellView::kColumns + FreeCellView::kCells; ++i)
        cardcodec::writePile(out, {});
    for (Suit suit : { Suit::Clubs, Suit::Diamonds, Suit::Hearts, Suit::Spades }) {
        std::vector<Card> pile;
        for (int rank = kAce; rank <= (suit == Suit::Clubs ? kQueen : kKing); ++rank)
            pile.push_back({ suit, rank, true });
        cardcodec::writePile(out, pile);
    }
    FreeCellView view;
    view.resize(900, 640);
    view.show();
    check(view.restoreState(blob), "freecell: last king loads");
    doubleClickAt(&view, view.cursorRect().center());
    check(view.celebrationForTest().active(), "freecell: last king wins");
    view.celebrationForTest().stop();
    const double width = view.smallestCardWidth();
    const QPointF cell(12 + width / 2, 12 + width / 2);
    const QPointF home = cell + QPointF(4 * 1.12 * width, 0);
    QTest::mousePress(&view, Qt::LeftButton, {}, home.toPoint());
    QMouseEvent move(QEvent::MouseMove, cell, view.mapToGlobal(cell), Qt::NoButton, Qt::LeftButton, {});
    QCoreApplication::sendEvent(&view, &move);
    QMouseEvent right(QEvent::MouseButtonRelease, cell, view.mapToGlobal(cell), Qt::RightButton, Qt::LeftButton, {});
    QCoreApplication::sendEvent(&view, &right);
    check(view.holdingARun(), "freecell: right release keeps left drag");
    QTest::mouseRelease(&view, Qt::LeftButton, {}, cell.toPoint());
    check(view.gameActions().at(1)->isEnabled(), "freecell: king moved to cell");
    view.gameActions().at(1)->trigger();
    check(view.saveState().isEmpty(), "freecell: undo back to all home saves nothing");
}

void pyramidKeepsFinishedPairs()
{
    const QString key = QStringLiteral("pyramid/best_pairs");
    QSettings().remove(key);
    PyramidView view;
    view.resize(860, 640);
    check(view.restoreState(handBuiltPyramid()), "pyramid: pair deal loads");
    pressKey(&view, Qt::Key_H);
    check(view.hintForTest().showing(), "pyramid: hint appears");
    view.deactivate();
    check(!view.hintForTest().showing(), "pyramid: leaving stops hint");
    view.activate();
    // Without fonts, a zero and a one paint the same box. Read the paint commands.
    const auto shows = [&view](const QString& text) {
        QPicture picture;
        view.render(&picture);
        QByteArray label;
        QDataStream stream(&label, QIODevice::WriteOnly);
        stream << text;
        return QByteArray::fromRawData(picture.data(), int(picture.size())).contains(label);
    };
    pressKey(&view, Qt::Key_Space);
    pressKey(&view, Qt::Key_Right);
    pressKey(&view, Qt::Key_Space);
    view.deactivate();
    check(shows(QStringLiteral("Pairs 1")) && !QSettings().contains(key),
          "pyramid: live pairs on board without banking a suspended deal");
    view.gameActions().first()->trigger();
    check(QSettings().value(key).toInt() == 1, "pyramid: new deal banks unwon pairs");
    check(view.restoreState(handBuiltPyramid()) && shows(QStringLiteral("Best 1")),
          "pyramid: best stays on board after redeal");
    QSettings().remove(key);
}

void pyramidEmptyPilesOfferNoRedeal()
{
    PyramidView view;
    view.resize(860, 640);
    const auto position = [](int redeals, bool lastDraw) {
        QByteArray blob;
        QDataStream out(&blob, QIODevice::WriteOnly);
        out << quint32(1) << qint32(25) << qint32(redeals) << qint32(PyramidTable::kPyramidCards);
        // Only 10, jack and queen are exposed after the final draw.
        auto deck = makeDeck(1, 4);
        std::swap(deck[3], deck[11]);
        std::swap(deck[4], deck[10]);
        std::swap(deck[5], deck[9]);
        std::vector<Card> stock;
        if (lastDraw) {
            stock.push_back(deck[5]);
            deck.erase(deck.begin() + 5);
        }
        for (int i = 0; i < PyramidTable::kPyramidCards; ++i) {
            cardcodec::writeCard(out, deck[std::size_t(i)]);
            out << qint8(i >= (lastDraw ? 5 : 6));
        }
        cardcodec::writePile(out, stock);
        cardcodec::writePile(out, {});
        return blob;
    };
    check(view.restoreState(position(0, false)), "pyramid: empty piles load");
    const QImage before = renderOf(&view);
    clickAt(&view, QPointF(360, 570), Qt::LeftButton);
    check(view.lastStatus().contains(QLatin1String("empty")), "pyramid: empty waste explained");
    check(view.restoreState(position(PyramidTable::kMaxRedeals, false)) && renderOf(&view) == before,
          "pyramid: empty waste hides Redeal");
    const QString key = QStringLiteral("pyramid/best_pairs");
    QSettings().remove(key);
    check(view.restoreState(position(PyramidTable::kMaxRedeals, true)), "pyramid: last draw loads");
    clickAt(&view, QPointF(360, 570), Qt::LeftButton);
    check(QSettings().value(key).toInt() == 25, "pyramid: no moves banks pairs immediately");
    QSettings().remove(key);
}

void solitaireSmallFixes()
{
    flightsLandOnResize<SpiderView>("spider");
    flightsLandOnResize<KlondikeView>("klondike");
    flightsLandOnResize<FreeCellView>("freecell");
    flightsLandOnResize<PyramidView>("pyramid");
    flightsLandOnResize<HeartsView>("hearts");
    freecellUndoRestoresTheWin();
    pyramidKeepsFinishedPairs();
    pyramidEmptyPilesOfferNoRedeal();

    // A king with the ace of hearts on it in column 0, where the cursor opens.
    std::vector<Card> deck = makeDeck(1, 4);
    const auto take = [&deck](int rank, Suit suit) {
        const auto it = std::find_if(deck.begin(), deck.end(), [&](const Card& c) {
            return c.rank == rank && c.suit == suit;
        });
        Card c = *it;
        deck.erase(it);
        c.faceUp = true;
        return c;
    };
    std::array<std::vector<Card>, FreeCellView::kColumns> columns;
    columns[0] = { take(kKing, Suit::Spades), take(kAce, Suit::Hearts) };
    for (std::size_t i = 0; i < deck.size(); ++i) {
        deck[i].faceUp = true;
        columns[1 + i % (FreeCellView::kColumns - 1)].push_back(deck[i]);
    }
    {
        FreeCellView freecell;
        freecell.resize(900, 640);
        freecell.show();
        pump(20);
        for (QAction* a : freecell.gameActions())
            if (a->text().startsWith(QStringLiteral("New"))) {
                a->trigger();
                break;
            }
        const bool flying = freecell.flightsInTheAir() > 0;
        check(freecell.restoreState(freecellBlob(columns)) && flying
                  && freecell.flightsInTheAir() == 0,
              "freecell: a restore lands the deal that was in flight");
    }
    {
        // Every card home but the kings, so the stock and the waste are empty.
        QByteArray blob;
        QDataStream out(&blob, QIODevice::WriteOnly);
        out.setVersion(QDataStream::Qt_6_0);
        out << quint32(1) << qint32(1) << qint32(0);
        cardcodec::writePile(out, {});
        cardcodec::writePile(out, {});
        const Suit suits[] = { Suit::Clubs, Suit::Diamonds, Suit::Hearts, Suit::Spades };
        for (const Suit s : suits) {
            std::vector<Card> pile;
            for (int rank = kAce; rank < kKing; ++rank)
                pile.push_back(Card { s, rank, true });
            cardcodec::writePile(out, pile);
        }
        for (const Suit s : suits)
            cardcodec::writePile(out, { Card { s, kKing, true } });
        for (int col = 4; col < 7; ++col)
            cardcodec::writePile(out, {});
        KlondikeView klondike;
        klondike.resize(820, 620);
        klondike.show();
        pump(20);
        check(klondike.restoreState(blob), "klondike empty stock: the table loads");
        Sound::instance().play(QString::fromLatin1(Sound::kCoin));
        pressKey(&klondike, Qt::Key_Space);   // the cursor opens on the stock
        check(Sound::instance().lastRequested() == QLatin1String(Sound::kCoin),
              "klondike empty stock: a click on it with the waste empty makes no deal sound");
    }
}

// ---- undoNeverCountsAWinTwice (GHUB-0286) ----
//
// Undo after a finished game reopens it, and winning it again must not count
// the same win twice (Chess, Draughts). In Twisty Cube, Undo pressed while the
// solving turn is still turning must not lock a scrambled puzzle as solved.
void undoNeverCountsAWinTwice()
{
    // The result box is modal; this closes each one as it opens.
    QTimer closer;
    closer.setInterval(10);
    QObject::connect(&closer, &QTimer::timeout, [] {
        if (auto* box = qobject_cast<QMessageBox*>(QApplication::activeModalWidget()))
            box->reject();
    });
    closer.start();
    // cursorCell() is (column, row).
    const auto goTo = [](auto* view, int row, int col) {
        for (int i = 0; i < 8 && view->cursorCell().y() > row; ++i)
            pressKey(view, Qt::Key_Up);
        for (int i = 0; i < 8 && view->cursorCell().y() < row; ++i)
            pressKey(view, Qt::Key_Down);
        for (int i = 0; i < 8 && view->cursorCell().x() > col; ++i)
            pressKey(view, Qt::Key_Left);
        for (int i = 0; i < 8 && view->cursorCell().x() < col; ++i)
            pressKey(view, Qt::Key_Right);
    };
    const auto undoOf = [](GameView* view) {
        QAction* undo = nullptr;
        for (QAction* a : view->gameActions())
            if (a->shortcut() == QKeySequence(QKeySequence::Undo))
                undo = a;
        return undo;
    };

    Scores::instance().clear();
    {
        // 1. e4 e5 2. Bc4 Nc6 3. Qh5 Nf6: White mates with Qxf7.
        using Ply = std::array<int, 4>;
        const std::vector<Ply> plies { { 6, 4, 4, 4 }, { 1, 4, 3, 4 }, { 7, 5, 4, 2 },
                                       { 0, 1, 2, 2 }, { 7, 3, 3, 7 }, { 0, 6, 2, 5 } };
        QByteArray blob;
        QDataStream out(&blob, QIODevice::WriteOnly);
        out.setVersion(QDataStream::Qt_6_0);
        out << quint32(2) << qint32(0) << qint32(plies.size());
        for (const Ply& p : plies)
            out << qint8(p[0]) << qint8(p[1]) << qint8(p[2]) << qint8(p[3]) << qint8(0);
        out << qint8(3) << qint8(7); // the cursor on the queen

        ChessProbe v;
        v.resize(700, 700);
        v.show();
        pump(20);
        QAction* undo = undoOf(&v);
        const auto mate = [&] {
            goTo(&v, 3, 7);
            pressKey(&v, Qt::Key_Space);
            goTo(&v, 1, 5);
            pressKey(&v, Qt::Key_Space);
            settle(&v, 5000);
            pump(50);
        };
        check(v.restoreState(blob), "chess: a position one move from mate loads");
        mate();
        check(Scores::instance().best(QStringLiteral("chess/wins")) == 1, "chess: the mate counts one win");
        check(undo != nullptr, "chess: the view offers Undo");
        if (undo != nullptr)
            undo->trigger();
        settle(&v, 5000);
        mate();
        check(Scores::instance().best(QStringLiteral("chess/wins")) == 1,
              "chess: undoing the mate and playing it again counts no second win");
    }
    {
        // A red man takes the last white one, which ends the game.
        QByteArray blob;
        QDataStream out(&blob, QIODevice::WriteOnly);
        out.setVersion(QDataStream::Qt_6_0);
        // Version 3, Red to move, you are Red, Easy, no last move.
        out << quint32(3) << qint8(0) << qint8(0) << qint8(0) << qint8(0);
        std::array<qint8, 64> board {};
        board[5 * 8 + 2] = 1;   // RedMan
        board[4 * 8 + 3] = 3;   // WhiteMan
        for (qint8 c : board)
            out << c;
        out << qint8(0) << qint8(5) << qint8(2); // no moves since progress; the cursor on the red man

        DraughtsProbe v;
        v.resize(700, 700);
        v.show();
        pump(20);
        QAction* undo = undoOf(&v);
        const auto take = [&] {
            goTo(&v, 5, 2);
            pressKey(&v, Qt::Key_Space);
            goTo(&v, 3, 4);
            pressKey(&v, Qt::Key_Space);
            settle(&v, 5000);
            pump(50);
        };
        check(v.restoreState(blob), "draughts: a position one capture from winning loads");
        take();
        check(Scores::instance().best(QStringLiteral("draughts/wins")) == 1,
              "draughts: the winning capture counts one win");
        check(undo != nullptr, "draughts: the view offers Undo");
        if (undo != nullptr)
            undo->trigger();
        settle(&v, 5000);
        take();
        check(Scores::instance().best(QStringLiteral("draughts/wins")) == 1,
              "draughts: undoing the win and playing it again counts no second win");
    }
    closer.stop();
    Scores::instance().clear();

    {
        QSettings().remove(QStringLiteral("twisty"));
        // Seed 33's scramble opened with three turns that only carried the
        // cube round, so it counted as solved with two still to undo, and this
        // failed (GHUB-0464).
        pinDealSeed(33);
        TwistyView game;
        unpinDealSeed();
        game.resize(800, 700);
        game.show();
        pump(20);
        game.activate();
        game.settle();
        const auto& scramble = game.puzzle().scrambleMoves();
        const std::vector<twisty::Move> back(scramble.rbegin(), scramble.rend());
        for (std::size_t i = 0; i + 1 < back.size(); ++i)
            game.playTurn({ back[i].layer, !back[i].clockwise });
        game.settle();
        game.playTurn({ back.back().layer, !back.back().clockwise });
        check(game.animating(), "twisty: the solving turn is still turning");
        QAction* undo = undoOf(&game);
        if (undo != nullptr)
            undo->trigger();
        game.settle();
        check(game.puzzle().solved(),
              "twisty: Undo pressed during the solving turn does not unsolve a puzzle it has just locked");
        game.hide();
        QSettings().remove(QStringLiteral("twisty"));
        Scores::instance().clear();
    }
}

// ---- hintPlatesLeaveTheNumbersInView (GHUB-0463) ----
//
// An Expert field fills the window, so the reason stands on the squares. It
// takes the ones not dug yet rather than the numbers the player is reading.
void hintPlatesLeaveTheNumbersInView()
{
    QSettings().setValue(QStringLiteral("minesweeper/level"), 2);
    for (const unsigned seed : { 3U, 5U, 9U }) {
        for (const int downTo : { 2, 8, 13 }) {
            pinDealSeed(seed);
            MinesweeperProbe view;
            view.resize(3840, 2050);
            view.show();
            view.activate();
            drain();
            for (int i = 0; i < downTo; ++i)
                pressKey(&view, Qt::Key_Down);
            for (int i = 0; i < 8; ++i)
                pressKey(&view, Qt::Key_Right);
            pressKey(&view, Qt::Key_Space);
            unpinDealSeed();
            const BoardHint& hint = view.hintForTest();
            pressKey(&view, Qt::Key_H);
            pumpUntil([&hint] { return hint.step() != BoardHint::Step::Thinking; }, 20000);
            pressKey(&view, Qt::Key_H);
            pressKey(&view, Qt::Key_H);
            renderOf(&view);
            const QRectF plate = hint.plate();
            const QRect r = view.fieldRect();
            const double cell = double(r.width()) / view.field().width();
            int numbers = 0;
            int hidden = 0;
            for (int row = 0; row < view.field().height(); ++row)
                for (int col = 0; col < view.field().width(); ++col) {
                    if (!view.field().at(row, col).revealed || view.field().at(row, col).neighbours == 0)
                        continue;
                    ++numbers;
                    hidden += plate.intersects(QRectF(r.x() + col * cell, r.y() + row * cell, cell, cell)) ? 1 : 0;
                }
            std::printf("      minesweeper plate, seed %u, dug at row %d: %d of %d numbers hidden, plate %.0fx%.0f at"
                        " (%.0f, %.0f)\n",
                        seed, downTo, hidden, numbers, plate.width(), plate.height(), plate.x(), plate.y());
            check(!plate.isEmpty() && QRectF(view.rect()).contains(plate), "hint plate: the reason shows, inside the window");
            if (letterWidthPerEm(view.font()) < kStubLetterWidth)
                check(hidden == 0, "hint plate: it covers no number while there is room elsewhere");
        }
    }
    QSettings().remove(QStringLiteral("minesweeper/level"));
}

// The words on a plate keep clear of its sides, a narrow one included: there
// they ran edge to edge beside a Sudoku grid (GHUB-0463).
void captionWordsKeepClearOfTheSides()
{
    QFont words = QApplication::font();
    words.setBold(true);
    words.setPixelSize(44);
    if (letterWidthPerEm(words) >= kStubLetterWidth) {
        std::printf("      caption margin: not asserted -- this font fills its em box\n");
        return;
    }
    const QString text = QStringLiteral("One of those squares must be the 9, so no other square in that row can be."
                                        " The crossed-out notes go. Press Hint again for the next step.");
    double least = 1000.0;
    for (int width = 190; width <= 700; width += 15) {
        const QRectF area(10, 10, width, 1500);
        QImage shot(width + 20, 1520, QImage::Format_RGB32);
        shot.fill(Qt::black);
        QPainter p(&shot);
        const QRectF plate = HintGlow::paintFittedCaption(p, area, text, words);
        p.end();
        // The ink's own columns, read off the picture inside the gold edge.
        int left = shot.width();
        int right = 0;
        for (int y = int(plate.top()) + 20; y < int(plate.bottom()) - 20; ++y)
            for (int x = int(plate.left()) + 3; x < int(plate.right()) - 3; ++x)
                if (qRed(shot.pixel(x, y)) > 150) {
                    left = std::min(left, x);
                    right = std::max(right, x);
                }
        least = std::min({ least, left - plate.left(), plate.right() - right });
    }
    std::printf("      caption margin: %.0f px at the narrowest, words 44 px\n", least);
    check(least >= 14.0, "hint plate: the words keep clear of its sides");
}

// ---- chessLabelsStandOnTheFrame (GHUB-0460) ----
//
// The files and ranks grew with the board while the frame stayed 18 pixels
// thick, so at 4K they hung half off it. Their ink, painted in the frame's
// gold, is measured on a real picture at each size.
void chessLabelsStandOnTheFrame()
{
    const bool was = Legibility::instance().enabled();
    for (const bool legible : { false, true }) {
        Legibility::instance().setEnabled(legible);
        for (const QSize size : { QSize(3840, 2050), QSize(1390, 1000), QSize(560, 600) }) {
            ChessProbe view;
            view.resize(size);
            const QImage shot = renderOf(&view);
            const QRect board = view.boardRect();
            const double cell = board.width() / 8.0;
            const QRectF frame = view.frameRect();
            const auto gold = [&shot](const QRect& in) {
                QRect found;
                const QRect box = in.intersected(shot.rect());
                for (int y = box.top(); y <= box.bottom(); ++y)
                    for (int x = box.left(); x <= box.right(); ++x)
                        if (std::abs(qRed(shot.pixel(x, y)) - Theme::kGold.red()) < 60
                            && std::abs(qGreen(shot.pixel(x, y)) - Theme::kGold.green()) < 60
                            && std::abs(qBlue(shot.pixel(x, y)) - Theme::kGold.blue()) < 60)
                            found = found.united(QRect(x, y, 1, 1));
                return found;
            };
            // Down to the frame's edge, whose own last pixels must be bare: a
            // label that crosses them hangs off. The file is g, whose tail
            // hangs lowest. The turn light outside is gold too.
            const int out = board.left() - int(frame.left());
            const QRect rank = gold(QRect(board.left() - out, board.top() + int(3 * cell), out, int(cell)));
            const QRect fileName = gold(QRect(board.left() + int(6 * cell), board.bottom() + 1, int(cell), out));
            const std::string at = "chess frame " + std::to_string(size.width()) + "x" + std::to_string(size.height())
                + (legible ? " legible: " : ": ");
            std::printf("      %sa square is %.0f px, the frame %.0f, a rank's ink %dx%d, g ends %d px down\n", at.c_str(),
                        cell, board.left() - frame.left(), rank.width(), rank.height(),
                        fileName.bottom() - board.bottom());
            if (letterWidthPerEm(view.font()) >= kStubLetterWidth)
                continue;
            check(!rank.isEmpty() && !fileName.isEmpty(), (at + "the labels are painted").c_str());
            check(rank.left() > board.left() - out && rank.right() < board.left() - 1
                      && fileName.bottom() < board.bottom() + out && fileName.top() > board.bottom() + 1,
                  (at + "the labels stand wholly on the frame").c_str());
            check(rank.height() >= cell * (legible ? 0.22 : 0.16), (at + "and are tall enough to read").c_str());
        }
    }
    Legibility::instance().setEnabled(was);
}

// ---- hintSentencesSayTheOnce (GHUB-0459) ----
//
// A hint about a buried card read "the buried the 3 of diamonds". Every reason
// a solitaire can give, wherever the card goes, with every rank named.
void hintSentencesSayTheOnce()
{
    static const QRegularExpression doubled(QStringLiteral("\\bthe( \\w+)? the\\b"),
                                            QRegularExpression::CaseInsensitiveOption);
    check(doubled.match(QStringLiteral("it frees the buried the 3 of diamonds")).hasMatch()
              && !doubled.match(QStringLiteral("onto the 8 of clubs")).hasMatch(),
          "hint words: the check knows a doubled \"the\"");
    int bad = 0;
    int sentences = 0;
    for (int why = int(HintWhy::None); why <= int(HintWhy::KingAlone); ++why)
        for (const HintPlace place :
             { HintPlace::Home, HintPlace::OnCard, HintPlace::Space, HintPlace::Cell, HintPlace::Nowhere })
            for (int rank = kAce; rank <= kKing; ++rank) {
                const Card card { Suit::Hearts, rank, true };
                const QString said = hintSentence(HintWhy(why), card, place, card, card);
                ++sentences;
                if (!said.isEmpty() && !doubled.match(said).hasMatch() && !said.contains(QLatin1Char('%')))
                    continue;
                if (bad++ == 0)
                    std::printf("      \"%s\"\n", qPrintable(said));
            }
    std::printf("      hint words: %d sentences, %d doubled or empty\n", sentences, bad);
    check(bad == 0, "hint words: no hint says \"the\" twice");
}

// ---- piecesSettleAndGoodMovesGlint (GHUB-0449) ----
//
// A piece settles as it lands and a good move glints, in the board and puzzle
// games. Off plays neither, a new position ends both, and the timer behind
// them stops by itself.
void piecesSettleAndGoodMovesGlint()
{
    const effects::Level was = effects::level();
    effects::setLevel(effects::Level::Full);
    const auto actionNamed = [](GameView& view, const char* text) {
        QAction* found = nullptr;
        for (QAction* a : view.gameActions())
            if (a->text() == QLatin1String(text))
                found = a;
        return found;
    };
    {
        // The path every card game's flights take.
        cardflight::Flight f;
        f.from = QPointF(0, 0);
        f.to = QPointF(300, 0);
        bool past = false;
        double furthest = 0.0;
        for (int i = 0; i <= 100; ++i) {
            f.progress = i / 100.0;
            const double x = cardflight::settlingPositionOf(f, 10.0).x();
            past = past || x > 300.5;
            furthest = std::max(furthest, x);
            if (cardflight::settlingPositionOf(f, 0.0) != cardflight::positionOf(f))
                furthest = 1e9;
        }
        check(past && furthest <= 310.001, "settle: a card runs a little past its place, never further than asked");
        check(std::abs(cardflight::settlingPositionOf(f, 10.0).x() - 300.0) < 1e-6, "settle: and ends exactly on it");
        check(cardflight::settleReach(200.0) > 0.0, "settle: Effects Full gives a card some reach");
        effects::setLevel(effects::Level::Off);
        check(cardflight::settleReach(200.0) == 0.0, "settle: Effects Off gives it none");
        effects::setLevel(effects::Level::Full);
    }
    {
        // 1. e4 d5, and White takes on d5.
        ChessProbe v;
        v.resize(700, 700);
        v.show();
        pump(20);
        const auto square = [&v](int row, int col) {
            const QRect r = v.boardRect();
            const double cell = r.width() / 8.0;
            return QPointF(r.x() + (col + 0.5) * cell, r.y() + (row + 0.5) * cell);
        };
        const auto position = [] {
            QByteArray blob;
            QDataStream out(&blob, QIODevice::WriteOnly);
            out.setVersion(QDataStream::Qt_6_0);
            out << quint32(1) << qint32(0) << qint32(2);
            for (const int n : { 6, 4, 4, 4, 0, 1, 3, 3, 3, 0 })
                out << qint8(n);
            return blob;
        }();
        const auto take = [&] {
            clickAt(&v, square(4, 4), Qt::LeftButton);
            clickAt(&v, square(3, 3), Qt::LeftButton);
        };
        check(v.restoreState(position), "chess settle: the position loads");
        check(!v.settleForTest().playing(), "chess settle: a restored board is still");
        take();
        check(v.settleForTest().landings() == 1 && v.settleForTest().glints() == 1,
              "chess settle: taking a piece settles yours and glints it");
        actionNamed(v, "Undo")->trigger();
        check(!v.settleForTest().playing() && !v.hasPendingAnimation(), "chess settle: Undo stops both at once");
        check(v.restoreState(position), "chess settle: and again");
        take();
        v.deactivate();
        check(!v.settleForTest().playing(), "chess settle: leaving the game stops both");
        effects::setLevel(effects::Level::Off);
        check(v.restoreState(position), "chess settle: and with Effects Off");
        take();
        check(!v.settleForTest().playing(), "chess settle: Effects Off plays neither");
        effects::setLevel(effects::Level::Full);
    }
    {
        ReversiProbe v;
        v.resize(700, 700);
        v.show();
        pump(20);
        const QRect r = v.boardRect();
        const double cell = r.width() / 8.0;
        // Paused, so the computer never answers and only this move plays.
        clickAt(&v, QPointF(r.x() + 3.5 * cell, r.y() + 2.5 * cell), Qt::LeftButton);
        check(v.settleForTest().landings() == 1 && v.settleForTest().glints() == 0,
              "reversi settle: a placed disc settles, and one disc turned is no great move");
        const int landings = v.settleForTest().landings();
        actionNamed(v, "New Game")->trigger();
        check(landings == 1 && !v.settleForTest().playing(), "reversi settle: a new game stops it");
    }
    {
        // A red man takes the last white one but one.
        QByteArray blob;
        QDataStream out(&blob, QIODevice::WriteOnly);
        out.setVersion(QDataStream::Qt_6_0);
        out << quint32(3) << qint8(0) << qint8(0) << qint8(0) << qint8(0);
        std::array<qint8, 64> board {};
        board[5 * 8 + 2] = 1;
        board[4 * 8 + 3] = 3;
        board[0 * 8 + 1] = 3;
        for (qint8 c : board)
            out << c;
        out << qint8(0) << qint8(5) << qint8(2);
        DraughtsProbe v;
        v.resize(700, 700);
        v.show();
        pump(20);
        check(v.restoreState(blob), "draughts settle: the position loads");
        const QRect r = v.boardRect();
        const double cell = r.width() / 8.0;
        clickAt(&v, QPointF(r.x() + 2.5 * cell, r.y() + 5.5 * cell), Qt::LeftButton);
        clickAt(&v, QPointF(r.x() + 4.5 * cell, r.y() + 3.5 * cell), Qt::LeftButton);
        check(v.settleForTest().landings() == 1 && v.settleForTest().glints() == 1,
              "draughts settle: a capture settles your man and glints it");
        v.deactivate();
        check(!v.settleForTest().playing(), "draughts settle: leaving the game stops both");
    }
    {
        SudokuView v;
        v.resize(700, 760);
        v.show();
        pump(20);
        // Something has to be written before a puzzle is worth saving, and the
        // save is where the answer is.
        pressKey(&v, Qt::Key_1);
        for (int i = 0; i < 80 && v.saveState().isEmpty(); ++i) {
            pressKey(&v, i % 9 == 8 ? Qt::Key_Down : Qt::Key_Right);
            pressKey(&v, Qt::Key_1);
        }
        const QByteArray blob = v.saveState();
        QDataStream in(blob);
        in.setVersion(QDataStream::Qt_6_0);
        quint32 version = 0;
        in >> version;
        SudokuGrid grid;
        check(grid.load(in), "sudoku settle: the puzzle reads back out of its save");
        for (int i = 0; i < 9; ++i) {
            pressKey(&v, Qt::Key_Up);
            pressKey(&v, Qt::Key_Left);
        }
        // The first row with a gap: a deal whose top row is all clues left
        // nothing to write, and failed on Linux CI.
        const auto allClues = [&grid](int r) {
            for (int c = 0; c < 9; ++c)
                if (!grid.isClue(r, c))
                    return false;
            return true;
        };
        int row = 0;
        while (row < 8 && allClues(row))
            ++row;
        for (int i = 0; i < row; ++i)
            pressKey(&v, Qt::Key_Down);
        int written = 0;
        int mostEarly = 0;
        int last = 0;
        for (int col = 0; col < 9; ++col) {
            if (!grid.isClue(row, col)) {
                last = 0;
                if (v.settleForTest().glints() > mostEarly)
                    mostEarly = v.settleForTest().glints();
                pressKey(&v, Qt::Key(Qt::Key_0 + grid.solution(row, col)));
                ++written;
                last = v.settleForTest().glints();
            }
            pressKey(&v, Qt::Key_Right);
        }
        std::printf("      sudoku settle: %d written, %d glint(s) before the last, %d after\n", written, mostEarly, last);
        check(written > 0 && last > mostEarly, "sudoku settle: the digit that completes the row glints it");
        const QImage moving = renderOf(&v);
        check(settle(&v, 5000), "sudoku settle: it ends by itself");
        check(renderOf(&v) != moving || v.settleForTest().glints() == 0, "sudoku settle: and leaves nothing behind");
        const int before = activeTimers(&v);
        actionNamed(v, "Pause")->trigger();
        v.deactivate();
        check(before <= 1 && activeTimers(&v) == 0, "sudoku settle: only the clock's own timer was still running");
    }
    {
        pinDealSeed(3);
        MinesweeperProbe v;
        unpinDealSeed();
        v.resize(700, 700);
        const QRect neighbour = v.square(1, 1);
        const QImage covered = renderOf(&v).copy(neighbour);
        clickAt(&v, v.square(0, 0).center(), Qt::LeftButton);
        check(v.hasPendingAnimation() && v.field().at(1, 1).revealed && renderOf(&v).copy(neighbour) == covered,
              "minesweeper ripple: a neighbour is open in the field before the wave reaches its face");
        const auto& squares = v.field().squares();
        const auto mine = std::find_if(squares.begin(), squares.end(), [](const Minefield::Square& s) { return s.mine; });
        const int index = int(mine - squares.begin());
        clickAt(&v, v.square(index / v.field().width(), index % v.field().width()).center(), Qt::RightButton);
        check(mine != squares.end() && mine->flagged, "minesweeper ripple: a second click flags a real mine immediately");
        actionNamed(v, "New Game")->trigger();
        check(!v.hasPendingAnimation() && activeTimers(&v) == 0 && !v.field().minesPlaced() && !v.field().flagCount(),
              "minesweeper ripple: New Game clears both effects, the clock and the field");
    }
    {
        MinesweeperProbe v;
        v.resize(700, 700);
        v.show();
        pump(20);
        pressKey(&v, Qt::Key_F);
        check(v.hasPendingAnimation() && v.field().at(0, 0).flagged && activeTimers(&v) == 1,
              "minesweeper settle: a planted flag pops on one timer");
        pressKey(&v, Qt::Key_F);
        const QImage lifting = renderOf(&v);
        check(v.hasPendingAnimation() && !v.field().at(0, 0).flagged && activeTimers(&v) == 1,
              "minesweeper: a removed flag shrinks after the field has already taken it away");
        check(settle(&v, 5000) && activeTimers(&v) == 0 && renderOf(&v) != lifting,
              "minesweeper: the lifted flag disappears and its timer stops");
        pressKey(&v, Qt::Key_Space);
        const Minefield& field = v.field();
        // Every safe square, walked to with the keys, wins the field.
        for (int row = 0; row < field.height(); ++row)
            for (int col = 0; col < field.width() && field.state() == Minefield::State::Playing; ++col) {
                if (field.at(row, col).mine || field.at(row, col).revealed)
                    continue;
                while (v.cursorCell().x() != col)
                    pressKey(&v, v.cursorCell().x() < col ? Qt::Key_Right : Qt::Key_Left);
                while (v.cursorCell().y() != row)
                    pressKey(&v, v.cursorCell().y() < row ? Qt::Key_Down : Qt::Key_Up);
                pressKey(&v, Qt::Key_Space);
            }
        check(field.state() == Minefield::State::Won && v.celebratingForTest(),
              "minesweeper settle: a cleared field glints");
        actionNamed(v, "New Game")->trigger();
        check(!v.hasPendingAnimation() && activeTimers(&v) == 0, "minesweeper settle: a new field starts still");
    }
    for (const bool win : { true, false }) {
        pinDealSeed(3);
        MinesweeperProbe v;
        unpinDealSeed();
        v.resize(700, 700);
        v.show();
        clickAt(&v, v.square(0, 0).center(), Qt::LeftButton);
        const Minefield& field = v.field();
        for (int row = 0; row < field.height(); ++row)
            for (int col = 0; col < field.width() && field.state() == Minefield::State::Playing; ++col)
                if (!field.at(row, col).revealed && field.at(row, col).mine != win)
                    clickAt(&v, v.square(row, col).center(), Qt::LeftButton);

        QStringList titles;
        QTimer closer;
        QObject::connect(&closer, &QTimer::timeout, [&] {
            if (auto* box = qobject_cast<QMessageBox*>(QApplication::activeModalWidget())) {
                titles.append(box->windowTitle());
                if (win)
                    check(!box->informativeText().isEmpty(), "minesweeper: Cleared includes the time and best result");
                box->reject();
            }
        });
        closer.start(1);
        if (win) {
            check(v.celebratingForTest(), "minesweeper: Pause interrupts a running celebration");
            actionNamed(v, "Pause")->trigger();
            drain();
            check(titles == QStringList { QStringLiteral("Cleared") }, "minesweeper: Pause still shows Cleared once");
        } else {
            check(field.state() == Minefield::State::Lost && v.hasPendingAnimation(),
                  "minesweeper: leaving interrupts a running explosion");
            v.deactivate();
            v.hide();
            drain();
            check(titles.isEmpty(), "minesweeper: Boom stays off the other page");
            v.show();
            v.activate();
            drain();
            check(titles == QStringList { QStringLiteral("Boom") }, "minesweeper: returning shows Boom once");
        }
    }
    {
        MahjongProbe v;
        v.resize(1000, 700);
        v.show();
        pump(20);
        const auto pair = v.board().hint();
        if (pair) {
            clickAt(&v, v.faceRect(pair->first).center(), Qt::LeftButton);
            check(v.settleForTest().landings() == 1, "mahjong settle: a picked tile settles");
            clickAt(&v, v.faceRect(pair->second).center(), Qt::LeftButton);
            check(!v.settleForTest().playing() && v.hasPendingAnimation(),
                  "mahjong settle: a taken pair lifts away and nothing settles where it lay");
        }
        check(settle(&v, 5000) && activeTimers(&v) == 0, "mahjong settle: and every timer stops");
    }
    effects::setLevel(was);
}

// ---- laneRunnerSteersAndSharesTheTable (GHUB-0241) ----
//
// A slow frame must not slow the game (GHUB-0258). Every frame here comes
// late, 50 ms as one did on the owner's 4K screen, and the run must keep the
// time each frame was given rather than one fixed step per frame.
//
// A frame moves the run on by its gap, but never more than FramePacer's
// longest frame (0.1 s), so the check adds up what each gap should give
// (GHUB-0467). Judged against wall time, a busy machine whose loop stalled
// past that cap failed it with no runner change. The 150 ms pass makes that
// case happen on every run.
template <typename View>
void runnerKeepsRealTime(const char* name)
{
    constexpr double kLongestFrame = 0.1;  // FramePacer's cap
    for (const int lateMs : { 50, 150 }) {
        View game;
        game.resize(900, 560);
        game.show();
        game.activate();
        pressKey(&game, Qt::Key_Space);

        QElapsedTimer wall;
        wall.start();
        qint64 last = 0;
        double given = 0.0;
        const double before = game.course().runSeconds();
        for (int i = 0; i < 20; ++i) {
            QThread::msleep(lateMs);
            const qint64 now = wall.nsecsElapsed();
            given += std::min(kLongestFrame, double(now - last) / 1.0e9);
            last = now;
            QCoreApplication::processEvents();
        }
        const double played = game.course().runSeconds() - before;
        const double real = double(wall.nsecsElapsed()) / 1.0e9;
        std::printf("      %s, %d ms late: %.2f s played of %.2f s given, in %.2f s\n",
                    name, lateMs, played, given, real);
        const std::string what = std::string(name) + ", " + std::to_string(lateMs)
            + " ms late: a late frame catches the run up rather than slowing it";
        check(played > 0.75 * given, what.c_str());
        game.deactivate();
    }
}

// GHUB-0422: a knock holds the picture for a few frames and no more, and
// the Effects setting reaches it: with Off there is no hold at all.
//
// The course is pinned, the same one for both levels (GHUB-0457). Unpinned,
// about one Lanes course in fifty leaves the middle lane clear for the whole
// thirty seconds, or a shield takes the only knock, so an unattended runner was
// never knocked and the check failed for a reason that had nothing to do with
// the hold.
template <class View>
void runnerHitStops(const char* name)
{
    const effects::Level was = effects::level();
    for (const effects::Level level : { effects::Level::Full, effects::Level::Off }) {
        effects::setLevel(level);
        pinDealSeed(1);
        View game;
        unpinDealSeed();
        game.resize(900, 560);
        // Nobody at the keys: on until the first knock.
        for (int i = 0; i < 60 * 30 && game.course().hits() == 0; ++i)
            game.runUnattendedForTest(1.0 / 60.0);
        check(game.course().hits() == 1,
              (std::string(name) + ": the unattended run is knocked once").c_str());
        const double at = game.course().runSeconds();
        game.tickForTest(1.0 / 60.0);
        const bool held = game.course().runSeconds() == at;
        for (int i = 0; i < 10; ++i)
            game.tickForTest(1.0 / 60.0);
        const bool movesOn = game.course().runSeconds() > at;
        if (level == effects::Level::Full) {
            check(held, (std::string(name) + ": a knock holds the picture for a moment").c_str());
            check(movesOn, (std::string(name) + ": and the run carries on within a few frames").c_str());
        } else {
            check(!held, (std::string(name) + ": with effects Off, a knock does not hold it").c_str());
        }
    }
    effects::setLevel(was);
}

// The view from behind takes the same keys as the side-on game plus Left and
// Right, signs the next row under its lanes, and writes into the side-on
// game's table rather than one of its own.
// Both runners pass through the seasons in turn, each change a short blend,
// and a season recolours the scenery but never an obstacle (GHUB-0260).
void runnerSeasonsComeInTurn()
{
    using Biomes::Look;
    std::vector<Look> seen { Biomes::at(0.0).main() };
    bool blends = true;
    for (int m = 0; m <= int(Biomes::kMetresEach) * 9; ++m) {
        const Biomes::Place p = Biomes::at(m);
        blends = blends && p.blend >= 0.0 && p.blend <= 1.0 && (p.blend > 0.0 || p.from == p.to);
        if (p.main() != seen.back())
            seen.push_back(p.main());
    }
    check(seen.front() == Look::Jungle, "runner seasons: a run starts in the jungle");
    bool inTurn = seen.size() >= 9;
    for (size_t i = 1; i < seen.size(); ++i)
        inTurn = inTurn && int(seen[i]) == (int(seen[i - 1]) + 1) % Biomes::kLooks;
    check(inTurn, "runner seasons: jungle, autumn, snowfall and the dry season come in turn, and round again");
    check(blends, "runner seasons: a change is a blend from one season to the next");

    QImage leaf(8, 8, QImage::Format_ARGB32_Premultiplied);
    leaf.fill(QColor(0x2c, 0x5a, 0x30));
    QImage jungle = leaf;
    Biomes::colour(jungle, Look::Jungle, Biomes::Part::Scenery, 0.0);
    check(jungle == leaf, "runner seasons: the jungle is left as it was painted");
    QImage autumn = leaf;
    Biomes::colour(autumn, Look::Autumn, Biomes::Part::Scenery, 0.0);
    const QColor turned = autumn.pixelColor(4, 4);
    check(turned.red() > turned.green() && turned.red() > turned.blue(), "runner seasons: autumn turns a leaf");

    QImage shape(8, 16, QImage::Format_ARGB32_Premultiplied);
    shape.fill(Qt::transparent);
    for (int y = 4; y < 16; ++y)
        for (int x = 0; x < 8; ++x)
            shape.setPixelColor(x, y, QColor(0x2c, 0x5a, 0x30));
    Biomes::colour(shape, Look::Winter, Biomes::Part::Scenery, 4.0);
    check(shape.pixelColor(4, 4).lightnessF() > shape.pixelColor(4, 14).lightnessF() + 0.2
              && shape.pixelColor(4, 2).alpha() == 0,
          "runner seasons: snow settles on the top of a shape, and nowhere else");

    RunnerArt::Viewport frame;
    frame.top = -20.0;
    frame.right = 640.0;
    frame.bottom = 380.0;
    const RunnerArt::Layers base = RunnerArt::build(RunnerArt::jungle(), frame);
    bool untouched = true;
    for (int i = 1; i < Biomes::kLooks; ++i) {
        const RunnerArt::Layers season = RunnerArt::dressed(base, Look(i));
        for (size_t k = 0; k < 4; ++k)
            untouched = untouched && season.stones[k].image.cacheKey() == base.stones[k].image.cacheKey()
                        && season.roots[k].image.cacheKey() == base.roots[k].image.cacheKey()
                        && season.walls[k].image.cacheKey() == base.walls[k].image.cacheKey();
        untouched = untouched && season.sky.cacheKey() != base.sky.cacheKey();
    }
    check(untouched, "runner seasons: every season recolours the scenery and leaves the obstacles as they are");
}

// The grass along the path stays clear of the obstacles' colours in every
// season: autumn once turned it root orange and the dry season coin gold
// (GHUB-0322). The seasons grade only the scenery above the path.
void runnerSeasonsLeavePathGrassItsColour()
{
    // The jungle palette's ground-strip greens (runnerart.cpp's moss, grass,
    // grassLight and the flower stalk).
    const QColor greens[] = { QColor(0x5c, 0x9a, 0x3a), QColor(0x4c, 0x8c, 0x30), QColor(0x7c, 0xb8, 0x48),
                              QColor(0x4c, 0x8c, 0x30).darker(120) };
    const QColor obstacles[] = { RunnerChrome::kRoot, RunnerChrome::kGold, RunnerChrome::kStone,
                                 RunnerChrome::kWall };
    const auto apart = [](double a, double b) {
        const double d = std::fmod(std::abs(a - b), 360.0);
        return std::min(d, 360.0 - d);
    };
    double nearest = 360.0;
    for (int look = 1; look < Biomes::kLooks; ++look) {
        for (const QColor& green : greens) {
            // Big enough to take every patch of the grade's spread.
            QImage strip(96, 96, QImage::Format_ARGB32_Premultiplied);
            strip.fill(green);
            Biomes::colour(strip, Biomes::Look(look), Biomes::Part::Ground, 0.0);
            for (int y = 0; y < strip.height(); y += 3)
                for (int x = 0; x < strip.width(); x += 3) {
                    const double hue = strip.pixelColor(x, y).hsvHueF() * 360.0;
                    for (const QColor& obstacle : obstacles)
                        nearest = std::min(nearest, apart(hue, obstacle.hsvHueF() * 360.0));
                }
        }
    }
    std::printf("      runner seasons: path grass at least %.1f degrees of hue from any obstacle\n", nearest);
    check(nearest >= 15.0, "runner seasons: the grass along the path keeps clear of the obstacles' colours");
}

void laneRunnerSteersAndSharesTheTable()
{
    const QString key = QStringLiteral("runner/goals_met");
    const QVariant previous = QSettings().value(key);
    QSettings().setValue(key, std::numeric_limits<int>::max());
    RunnerView::addGoalsMet(1);
    check(RunnerView::goalsMet() == std::numeric_limits<int>::max(), "runner goals saturate at the integer limit");
    if (previous.isValid())
        QSettings().setValue(key, previous);
    else
        QSettings().remove(key);
    QSettings().remove(QStringLiteral("runner/best_scores"));
    RunnerView::recordScore(40);   // a side-on score already in the table

    LaneView game;
    game.resize(900, 560);
    game.show();
    check(game.focusPolicy() == Qt::StrongFocus, "lane runner: takes the keyboard");
    game.activate();
    check(activeTimers(&game) > 0, "lane runner: its clock runs while it is on screen");
    game.deactivate();
    check(activeTimers(&game) == 0, "lane runner: and stops when the hub leaves it");
    game.activate();

    QAction* pause = nullptr;
    for (QAction* a : game.gameActions())
        if (a->text() == QStringLiteral("Pause"))
            pause = a;
    check(pause != nullptr && pause->shortcut() == QKeySequence(Qt::Key_P),
          "lane runner: P pauses, as in every game that pauses");
    if (pause != nullptr) {
        pause->setChecked(true);
        check(activeTimers(&game) == 0, "lane runner: a paused run stops its clock");
        pressKey(&game, Qt::Key_Left);
        check(game.course().phase() == LaneCourse::Phase::Ready, "lane runner: a paused run ignores the keys");
        pause->setChecked(false);
    }

    pressKey(&game, Qt::Key_Space);
    check(game.course().phase() == LaneCourse::Phase::Running, "lane runner: Space starts the run");
    pressKey(&game, Qt::Key_Left);
    check(game.course().targetLane() == 0, "lane runner: Left heads for the left lane");
    pressKey(&game, Qt::Key_D);
    check(game.course().targetLane() == 1, "lane runner: and D back to the middle");
    pressKey(&game, Qt::Key_Up);
    check(game.course().airborne() && Sound::instance().lastRequested() == QLatin1String(Sound::kJump),
          "lane runner: Up jumps, with the jump sound");
    check(game.saveState().isEmpty(), "lane runner: keeps no save, like Ruin Runner");

    // Play on with the pilot until a row is near: then every lane it fills
    // carries the sign for what is in it, and an empty lane none.
    LaneView signed_;
    signed_.resize(900, 560);
    bool sawSign = false;
    bool signsMatch = true;
    for (int second = 1; second <= 30 && !sawSign; ++second) {
        signed_.advanceForShot(1);
        const auto now = signed_.signs();
        if (std::all_of(now.begin(), now.end(), [](LaneView::Sign s) { return s == LaneView::Sign::None; }))
            continue;
        sawSign = true;
        const auto& obstacles = signed_.course().obstacles();
        const auto next = std::find_if(obstacles.begin(), obstacles.end(), [](const LaneCourse::Obstacle& o) {
            return o.far() > -LaneCourse::kRunnerDepth / 2.0;
        });
        for (int lane = 0; lane < LaneCourse::kLanes; ++lane) {
            const auto in = std::find_if(obstacles.begin(), obstacles.end(), [&](const LaneCourse::Obstacle& o) {
                return o.row == next->row && o.lane == lane;
            });
            LaneView::Sign want = LaneView::Sign::None;
            if (in != obstacles.end())
                want = in->kind == LaneCourse::Kind::Block    ? LaneView::Sign::GoRound
                       : in->kind == LaneCourse::Kind::Lintel ? LaneView::Sign::Slide
                                                              : LaneView::Sign::Jump;
            signsMatch = signsMatch && now[size_t(lane)] == want;
        }
    }
    check(sawSign, "lane runner: a row coming up is signed under the lanes");
    check(signsMatch, "lane runner: each sign says what is in its lane, and an empty lane has none");
    pinDealSeed(3);
    LaneView route;
    unpinDealSeed();
    route.advanceForShot(441); // arriving on the first dais in the centre lane
    const auto& ledges = route.course().ledges();
    check(!ledges.empty() && ledges.front().root && route.signs()[size_t(ledges.front().lane)] == LaneView::Sign::Jump,
          "lane runner: marks the jump over the first trunk on a high route");
    QPixmap signedShot(signed_.size());
    signed_.render(&signedShot);

    game.runUnattendedForTest(300.0);
    check(game.course().over(), "lane runner: a run nobody plays comes to an end");
    const QList<int> table = RunnerView::highScores();
    check(table.contains(40) && table.contains(game.course().score()),
          "lane runner: its score goes into Ruin Runner's table, beside the side-on score");
    QPixmap shot(game.size());
    game.render(&shot);
    pressKey(&game, Qt::Key_Space);
    check(game.course().phase() == LaneCourse::Phase::Ready && game.course().score() == 0,
          "lane runner: Space after the end starts a fresh run");
    game.deactivate();
    QSettings().remove(QStringLiteral("runner/best_scores"));
}

// ---- runnersKeepGemSets (GHUB-0425) ----
// A gem's teal is a colour no scenery uses in any season, nor any obstacle,
// coin or pick-up; and a gem found is kept, one set a season, shared by both
// runners.
void runnersKeepGemSets()
{
    const auto apart = [](double a, double b) {
        const double d = std::fmod(std::abs(a - b), 360.0);
        return std::min(d, 360.0 - d);
    };
    const double gemHue = RunnerChrome::kGem.hsvHueF() * 360.0;
    const double eyeHue = RunnerChrome::kGuardianEye.hsvHueF() * 360.0;
    double nearestEye = apart(eyeHue, gemHue);
    double nearestThing = 360.0;
    for (const QColor& c : { RunnerChrome::kRoot, RunnerChrome::kStone, RunnerChrome::kWall, RunnerChrome::kGold,
                             RunnerChrome::kPickupRim, RunnerChrome::kShieldBlue }) {
        nearestThing = std::min(nearestThing, apart(gemHue, c.hsvHueF() * 360.0));
        nearestEye = std::min(nearestEye, apart(eyeHue, c.hsvHueF() * 360.0));
    }
    std::printf("      guardian: %.0f degrees of hue from the nearest obstacle, coin, gem or pick-up\n", nearestEye);
    check(nearestEye >= 30.0, "guardian: its eyes have a colour of their own");
    std::printf("      gems: %.0f degrees of hue from the nearest obstacle, coin or pick-up colour\n", nearestThing);
    check(nearestThing >= 30.0, "gems: their teal is far from every obstacle, coin and pick-up colour");

    // Bright, strong pixels of the scenery near the gem's hue, in every
    // season of both runners' art.
    long long near = 0;
    long long strong = 0;
    const auto count = [&](const QImage& image) {
        if (image.isNull())
            return;
        const QImage argb = image.convertToFormat(QImage::Format_ARGB32);
        for (int y = 0; y < argb.height(); y += 2)
            for (int x = 0; x < argb.width(); x += 2) {
                const QColor c = argb.pixelColor(x, y);
                if (c.alpha() < 128 || c.hsvSaturationF() < 0.35 || c.valueF() < 0.35)
                    continue;
                ++strong;
                near += apart(c.hsvHueF() * 360.0, gemHue) < 15.0 ? 1 : 0;
            }
    };
    RunnerArt::Viewport frame;
    frame.top = -20.0;
    frame.right = 640.0;
    frame.bottom = 380.0;
    const RunnerArt::Layers base = RunnerArt::build(RunnerArt::jungle(), frame);
    for (int i = 0; i < Biomes::kLooks; ++i) {
        const RunnerArt::Layers season = i == 0 ? base : RunnerArt::dressed(base, Biomes::Look(i));
        count(season.sky);
        for (const RunnerArt::Strip& strip : season.back)
            count(strip.image);
        count(season.ground.image);
        count(season.front.image);
        count(season.vines.image);
        const LaneArt::Set& set = LaneArt::art(Biomes::Look(i));
        for (const auto* group : { &set.trees, &set.ruins, &set.plants })
            for (const LaneArt::Sprite& sprite : *group)
                count(sprite.sizes[0]);
    }
    std::printf("      gems: %lld of %lld strong scenery pixels within 15 degrees of the gem's hue\n", near, strong);
    check(strong > 0 && near * 1000 < strong, "gems: no season's scenery wears the gem's colour");

    const QString key = QStringLiteral("runner/gems_found");
    QSettings().remove(key);
    check(RunnerView::keepGem(Biomes::Look::Autumn, 1) && !RunnerView::keepGem(Biomes::Look::Autumn, 1),
          "gems: a gem found is kept, and found again is not new");
    check(RunnerView::keepGem(Biomes::Look::Winter, 1)
              && RunnerView::gemsIn(RunnerView::gemsFound(), Biomes::Look::Autumn) == 2U
              && RunnerView::gemsIn(RunnerView::gemsFound(), Biomes::Look::Winter) == 2U
              && RunnerView::gemsIn(RunnerView::gemsFound(), Biomes::Look::Jungle) == 0U,
          "gems: each season keeps a set of its own");
    // Both runners show the set of the season they are in; painted end to end.
    RunnerView side;
    LaneView lanes;
    for (GameView* view : { static_cast<GameView*>(&side), static_cast<GameView*>(&lanes) }) {
        view->resize(1000, 740);
        view->show();
        view->activate();
        view->advanceForShot(60);
        QPixmap shot(view->size());
        view->render(&shot);
        view->deactivate();
    }
    QSettings().remove(key);
}

// ---- runnersShowTheirGoals (GHUB-0421) ----
// Each run of either runner has three goals, sized by the goals met over all
// runs; one met is kept at once, and the run's end sums them up below the
// score plate.
template <typename View>
void runnerGoalsAreKept(const char* name)
{
    const QString key = QStringLiteral("runner/goals_met");
    {
        QSettings().setValue(key, 0);
        pinDealSeed(1);
        View run;
        unpinDealSeed();
        run.resize(1000, 740);
        run.show();
        run.activate();
        using Kind = RunGoals::Kind;
        run.goalsForTest().setForTest({ RunGoals::Goal { Kind::Metres, 1 }, RunGoals::Goal { Kind::Metres, 2 },
                                       RunGoals::Goal { Kind::Metres, 3 } });
        // Play on past the renewal so the stored count includes any spurious credit.
        run.runUnattendedForTest(1.0);
        // Read the text in the recorded paint commands, even without fonts.
        QPicture picture;
        run.render(&picture, {}, QRegion(run.scorePlaqueRect().toAlignedRect()));
        QByteArray label;
        QDataStream stream(&label, QIODevice::WriteOnly);
        stream << QStringLiteral("Base x2");
        check(QByteArray::fromRawData(picture.data(), int(picture.size())).contains(label)
                  && QSettings().value(key).toInt() == 3 && run.goals().metCount() == 0,
              (std::string(name) + ": the score strip shows Base x2 after three goals").c_str());
        run.deactivate();
    }
    QSettings().setValue(key, 0);
    {
        View waiting;
        QSettings().setValue(key, 2 * RunGoals::kMetPerLevel);
        waiting.activate();
        bool refreshed = true;
        for (const auto& goal : waiting.goals().goals())
            refreshed = refreshed && goal.target == RunGoals::target(goal.kind, 2);
        check(refreshed, (std::string(name) + ": Ready follows the shared goal level").c_str());
        waiting.deactivate();
    }
    pinDealSeed(7);
    View game;
    unpinDealSeed();
    game.resize(1000, 740);
    game.show();
    game.activate();
    bool sized = true;
    std::set<int> kinds;
    for (const RunGoals::Goal& g : game.goals().goals()) {
        kinds.insert(int(g.kind));
        sized = sized && g.target == RunGoals::target(g.kind, 2) && !g.met;
    }
    check(kinds.size() == size_t(RunGoals::kGoals) && sized,
          (std::string(name) + ": a run has three goals, sized by the goals met before").c_str());

    using Kind = RunGoals::Kind;
    game.goalsForTest().setForTest({ RunGoals::Goal { Kind::Metres, 5 }, RunGoals::Goal { Kind::Coins, 100000 },
                                     RunGoals::Goal { Kind::Jumps, 100000 } });
    game.runUnattendedForTest(300.0);
    check(game.course().over() && game.goals().goals()[0].met && !game.goals().goals()[1].met,
          (std::string(name) + ": a goal reached in the run is met, and one not reached is not").c_str());
    check(QSettings().value(key).toInt() == 2 * RunGoals::kMetPerLevel + 1,
          (std::string(name) + ": and the goal met is kept with the others").c_str());
    const QRectF summary = game.summaryRect();
    check(summary.top() >= game.scorePlaqueRect().bottom() && QRectF(game.rect()).contains(summary),
          (std::string(name) + ": the run's summary sits below the score plate, in the window").c_str());
    QPicture picture;
    game.render(&picture, {}, QRegion(summary.toAlignedRect()));
    QByteArray reason;
    QDataStream stream(&reason, QIODevice::WriteOnly);
    stream << QStringLiteral("Caught by the guardian");
    check(QByteArray::fromRawData(picture.data(), int(picture.size())).contains(reason),
          (std::string(name) + ": the summary says Caught by the guardian").c_str());
    QPixmap shot(game.size());
    game.render(&shot);
    for (QAction* action : game.gameActions())
        if (action->shortcut() == QKeySequence(Qt::Key_P))
            action->trigger();
    pressKey(&game, Qt::Key_Space);
    check(!game.course().over(), (std::string(name) + ": Pause cannot block restart on the summary").c_str());
    game.deactivate();
    QSettings().remove(key);
    QSettings().remove(QStringLiteral("runner/best_scores"));
}

void runnerMessagesFit()
{
    QFont font;
    font.setBold(true);
    font.setPixelSize(18);
    QPixmap popup(240, 80);
    popup.fill(Qt::transparent);
    QPainter painter(&popup);
    RunnerChrome::paintPopups(painter, { { { 120, 52 }, QStringLiteral("Close! +10"), 0, Qt::white } }, font);
    painter.end();
    const QImage image = popup.toImage();
    bool left = false;
    bool right = false;
    for (int y = 0; y < image.height(); ++y)
        for (int x = 0; x < 90; ++x) {
            left = left || qAlpha(image.pixel(x, y));
            right = right || qAlpha(image.pixel(239 - x, y));
        }
    if (letterWidthPerEm(font) < kStubLetterWidth)
        check(left && right, "runners: both ends of the near miss extend beyond 60 pixels");

    font.setPixelSize(33);
    const QString text = RunnerChrome::gemFound(QStringLiteral("The winter season"), 1, false);
    const QRectF box = RunnerChrome::bannerRect({ 0, 0, 640, 360 }, 70, 1, font, text);
    check(QFontMetricsF(font).boundingRect(box, Qt::TextWordWrap, text).height() <= box.height(),
          "runners: the wrapped Large play gem banner fits");

    RunnerChrome::ScoreStrip strip;
    strip.strip = { 10, 10, 620, 32 };
    strip.score = QStringLiteral("Score 1234");
    strip.best = QStringLiteral("Relaxed best 1234");
    strip.under = QStringLiteral("100 m");
    strip.base = 1;
    font.setPixelSize(22);
    strip.big = font;
    font.setPixelSize(14);
    strip.small = font;
    QPixmap score(640, 100);
    score.fill(Qt::transparent);
    QPainter board(&score);
    RunnerChrome::paintScoreStrip(board, strip);
    board.end();
    const int edge = int(strip.strip.center().x() - QFontMetricsF(strip.big).horizontalAdvance(strip.score) / 2 - 12);
    check(qAlpha(score.toImage().pixel(edge - 36, 30)) > 0,
          "runners: a wide best moves the multiplier left of the score");
}

void runnersShowTheirGoals()
{
    runnerMessagesFit();
    runnerGoalsAreKept<RunnerView>("runner goals");
    runnerGoalsAreKept<LaneView>("lane runner goals");
}

// ---- runnersKeepARelaxedPace (GHUB-0424) ----
// The Relaxed pace is a button in both runners, kept across a restart and
// shared by the two, and its scores go in a table of their own.
QAction* relaxedPaceAction(GameView& view)
{
    for (QAction* a : view.gameActions())
        if (a->text() == QStringLiteral("Relaxed pace"))
            return a;
    return nullptr;
}

void runnersKeepARelaxedPace()
{
    const QStringList keys { QStringLiteral("runner/best_scores"), QStringLiteral("runner/best_relaxed"),
                             QStringLiteral("runner/relaxed_pace") };
    for (const QString& key : keys)
        QSettings().remove(key);
    {
        RunnerView game;
        game.resize(900, 560);
        game.show();
        game.activate();
        QAction* relaxed = relaxedPaceAction(game);
        check(relaxed != nullptr && relaxed->isCheckable() && !relaxed->isChecked(),
              "relaxed pace: ruin runner has a Relaxed pace button, off at first");
        if (relaxed == nullptr)
            return;
        relaxed->setChecked(true);
        check(game.course().relaxed(), "relaxed pace: pressed before a run, it makes that run relaxed");
        game.runUnattendedForTest(300.0);
        check(game.course().over() && game.course().score() > 0, "relaxed pace: a relaxed run comes to an end");
        check(RunnerView::highScores(true).contains(game.course().score()) && RunnerView::highScores().isEmpty(),
              "relaxed pace: its score goes in a table of its own, never the full-pace one");
        QPixmap shot(game.size());
        game.render(&shot);
        game.deactivate();
    }
    {
        // As after a restart.
        RunnerView again;
        LaneView lanes;
        QAction* side = relaxedPaceAction(again);
        QAction* lane = relaxedPaceAction(lanes);
        check(side != nullptr && side->isChecked() && again.course().relaxed(),
              "relaxed pace: the choice is kept for the next time the game opens");
        check(lane != nullptr && lane->isChecked() && lanes.course().relaxed(),
              "relaxed pace: and Ruin Runner Lanes follows it");
        if (lane != nullptr) {
            lanes.resize(900, 560);
            lanes.show();
            lanes.activate();
            pressKey(&lanes, Qt::Key_Space);
            lane->setChecked(false);
            check(lanes.course().relaxed(), "relaxed pace: turned off mid-run, the run keeps its pace");
            lanes.runUnattendedForTest(300.0);
            check(RunnerView::highScores(true).contains(lanes.course().score()),
                  "relaxed pace: so its score still goes in the relaxed table");
            pressKey(&lanes, Qt::Key_Space);
            check(!lanes.course().relaxed() && !QSettings().value(keys[2]).toBool(),
                  "relaxed pace: and the next run is at the full pace, which is kept");
            lanes.deactivate();
        }
    }
    for (const QString& key : keys)
        QSettings().remove(key);
}

// ---- bestScoreFollowsTheTable (GHUB-0320, runners-holdline-06) ----
void bestScoreFollowsTheTable()
{
    QSettings().remove(QStringLiteral("runner/best_scores"));
    QSettings().remove(QStringLiteral("holdline/best_scores"));
    RunnerView runner;
    LaneView lanes;
    HoldLineView hold;
    QString runnerLine, laneLine, holdLine;
    QObject::connect(&runner, &GameView::statusChanged, [&](const QString& s) { runnerLine = s; });
    QObject::connect(&lanes, &GameView::statusChanged, [&](const QString& s) { laneLine = s; });
    QObject::connect(&hold, &GameView::statusChanged, [&](const QString& s) { holdLine = s; });
    runner.activate();
    lanes.activate();
    hold.activate();
    runner.deactivate();
    lanes.deactivate();
    hold.deactivate();

    // Each Ruin Runner sets a record while the other sits unused, and the
    // other's Best follows the shared table when it is shown again.
    RunnerView::recordScore(7777);
    runner.activate();
    check(runnerLine.contains(QStringLiteral("Best 7777")),
          "runner: Best follows a record the Lanes game set while it was away");
    runner.deactivate();
    RunnerView::recordScore(8888);
    lanes.activate();
    check(laneLine.contains(QStringLiteral("Best 8888")),
          "lane runner: Best follows a record the side-on game set while it was away");
    lanes.deactivate();
    QSettings().setValue(QStringLiteral("holdline/best_scores"), QVariantList { 5555 });
    hold.activate();
    check(holdLine.contains(QStringLiteral("Best 5555")),
          "hold the line: Best follows the stored table when shown again");
    hold.deactivate();
    QSettings().remove(QStringLiteral("runner/best_scores"));
    QSettings().remove(QStringLiteral("holdline/best_scores"));
}

// ---- holdLineBannerStaysOffThePause (GHUB-0320, runners-holdline-08) ----
// GHUB-0433: a hit holds the picture for a moment, longer for a heavier
// attacker, and each species sounds its own; with effects Off nothing holds.
void holdLineHitsLandWithWeight()
{
    const effects::Level was = effects::level();
    const auto felled = [](int row, effects::Level level, double* hold, QString* sound) {
        effects::setLevel(level);
        HoldLineView game;
        game.resize(600, 700);
        HoldLineField& f = game.fieldForTest();
        // Shelters laid below the cannon, out of the shots' way; then every
        // attacker under `row` in the middle column is shot first.
        for (int s = 0; s < HoldLineField::kShelters; ++s)
            f.layThinShelterForTest(s, HoldLineField::kGroundY + 10.0);
        const int middle = HoldLineField::kColumns / 2;
        for (int r = HoldLineField::kRows - 1; r >= row; --r) {
            game.tickForTest();
            f.setCannonXForTest(f.attackers()[std::size_t(r * HoldLineField::kColumns + middle)].centre.x());
            f.clearBombsForTest();
            f.holdBombsForTest(); // a bomb the seed drops into the shot's path ends it short (GHUB-0452)
            f.fire();
            for (int i = 0; i < 120 && f.shotInFlight(); ++i)
                f.advance(1.0 / 120.0);
            if (r == row) {
                game.tickForTest();
                *hold = game.hitStopLeft();
                *sound = Sound::instance().lastRequested();
            } else {
                for (int i = 0; i < 10; ++i)
                    game.tickForTest(); // past the hold
            }
        }
    };
    double podHold = 0.0;
    double wispHold = 0.0;
    double offHold = 1.0;
    QString podSound;
    QString wispSound;
    QString offSound;
    felled(HoldLineField::kRows - 1, effects::Level::Full, &podHold, &podSound);
    felled(0, effects::Level::Full, &wispHold, &wispSound);
    felled(HoldLineField::kRows - 1, effects::Level::Off, &offHold, &offSound);
    effects::setLevel(was);
    std::printf("      hold the line hit-stop: pod %.3f s (%s), wisp %.3f s (%s), Off %.3f s\n", podHold,
                qPrintable(podSound), wispHold, qPrintable(wispSound), offHold);
    check(podHold > wispHold && wispHold > 0.0, "hold the line: a hit holds the picture, longer for an armoured pod");
    check(podSound == QLatin1String(Sound::kHitHeavy) && wispSound == QLatin1String(Sound::kHitLight),
          "hold the line: a pod sounds heavy and a jellyfish light");
    check(offHold == 0.0, "hold the line: with effects Off a hit holds nothing");
}

void holdLineBannerStaysOffThePause()
{
    HoldLineView game;
    game.resize(600, 700);
    game.show();
    game.activate();
    QAction* pause = nullptr;
    for (QAction* a : game.gameActions())
        if (a->text() == QStringLiteral("Pause"))
            pause = a;
    check(pause != nullptr, "hold the line banner: there is a Pause action");
    pressKey(&game, Qt::Key_Space);
    game.showBannerForTest(QStringLiteral("Wave 2"));
    check(game.bannerDrawn(), "hold the line banner: a wave banner is up to test with");
    if (pause != nullptr) {
        pause->setChecked(true);
        check(!game.bannerDrawn(), "hold the line banner: not drawn while the game is paused");
        pause->setChecked(false);
    }
    game.deactivate();
}

// ---- runnersLetGoOfTheirArt (GHUB-0057) ----
// Leaving a runner lets go of its art, the largest thing any game holds, and
// coming back paints the same picture.
template <typename View>
void letsGoOfItsArt(const char* name, const std::function<bool(const View&)>& keyHeld)
{
    View v;
    v.resize(1000, 740);
    v.show();
    v.activate();
    v.advanceForShot(40);
    // Leaving lets go of a held duck or slide too, which changes the pose;
    // photographed with none held, the picture says only what the art does.
    for (int i = 0; i < 20 && keyHeld(v); ++i)
        v.advanceForShot(1);
    const QImage before = v.grab().toImage();
    const std::string who(name);
    check(v.holdsArt(), (who + ": holds its art while on screen").c_str());
    v.deactivate();
    check(!v.holdsArt(), (who + ": lets go of its art on leaving").c_str());
    v.activate();
    check(v.grab().toImage() == before, (who + ": and paints the same picture on coming back").c_str());
    v.deactivate();
}

void runnersLetGoOfTheirArt()
{
    letsGoOfItsArt<RunnerView>("runner", [](const RunnerView& v) { return v.course().ducking(); });
    letsGoOfItsArt<LaneView>("lanes", [](const LaneView& v) { return v.course().sliding(); });
}

// ---- pitScenerySitsStill (GHUB-0320, runners-holdline-18) ----
void pitScenerySitsStill()
{
    // The same pit, seen a few frames apart: it has scrolled by the distance
    // the run came, and its rock and roots must be drawn the same.
    const double x0 = 411.6;
    const double d0 = 5000.0;
    bool steady = true;
    for (double dx = 0.0; dx < 40.0; dx += 2.7)
        steady = steady && RunnerView::pitSceneryKey(x0 - dx, d0 + dx) == RunnerView::pitSceneryKey(x0, d0);
    check(steady, "runner: a pit's rock and roots are drawn the same while it scrolls");
}

// ---- laneHazeLetGoOutOfSight (GHUB-0363) ----
//
// The scenery a season stands in the haze with is copied once per step of
// haze, about 30 MB of pictures a season at 4K, and all four seasons' copies
// were kept for the life of the program. Run Lanes into its fourth season and
// the three behind it must hold none.
void laneHazeLetGoOutOfSight()
{
    LaneView run;
    run.resize(900, 560);
    run.show();
    QPixmap canvas(run.size());
    for (int second = 0; second < 400 && run.course().distance() < 1250.0 && !run.course().over(); ++second) {
        run.advanceForShot(1);
        run.render(&canvas);
    }
    const double at = run.course().distance();
    std::array<bool, Biomes::kLooks> inSight {};
    for (const Biomes::Place& seen : { Biomes::at(at), Biomes::at(at + LaneCourse::kSightDepth) })
        inSight[size_t(seen.from)] = inSight[size_t(seen.to)] = true;
    int behind = 0;
    int here = 0;
    for (int look = 0; look < Biomes::kLooks; ++look) {
        const LaneArt::Set& set = LaneArt::art(Biomes::Look(look));
        for (const std::vector<LaneArt::Sprite>* group : { &set.trees, &set.ruins, &set.plants })
            for (const LaneArt::Sprite& sprite : *group)
                for (const auto& sizes : sprite.hazed)
                    for (const QImage& image : sizes)
                        (inSight[size_t(look)] ? here : behind) += image.isNull() ? 0 : 1;
    }
    std::printf("      lanes: at %.0f m, hazed pictures in sight %d, out of sight %d\n", at, here, behind);
    check(at >= 1250.0 && here > 0 && behind == 0,
          "lanes: the hazed scenery of a season out of sight is let go");
}

// ---- laneStartCardClearsTheScorePlate (GHUB-0317) ----
void laneStartCardClearsTheScorePlate()
{
    for (const bool legible : { false, true }) {
        Legibility::instance().setEnabledForSession(legible);
        LaneView game;
        game.resize(1400, 800);
        game.show();
        pump(20);
        check(game.course().phase() == LaneCourse::Phase::Ready, "lane runner start card: the run is waiting");
        const QRectF plate = game.scorePlaqueRect();
        const QRectF card = game.readyPanelRect();
        check(!plate.intersects(card),
              legible ? "lane runner start card: clears the score plate in large play"
                      : "lane runner start card: clears the score plate");
        game.activate();
        game.deactivate();
    }
    Legibility::instance().setEnabledForSession(false);
}

// ---- runnerStartCardClearsTheScorePlate (GHUB-0416) ----
// Ruin Runner took Lanes' score plaques, which reach lower than its bare
// text did; its start card must still clear them.
void runnerStartCardClearsTheScorePlate()
{
    for (const bool legible : { false, true }) {
        Legibility::instance().setEnabledForSession(legible);
        RunnerView game;
        game.resize(1400, 800);
        game.show();
        pump(20);
        check(game.course().phase() == RunnerCourse::Phase::Ready, "runner start card: the run is waiting");
        check(!game.scorePlaqueRect().intersects(game.readyPanelRect()),
              legible ? "runner start card: clears the score plate in large play"
                      : "runner start card: clears the score plate");
        game.activate();
        game.deactivate();
    }
    Legibility::instance().setEnabledForSession(false);
}

// ---- turnLightFollowsTheTurn (INV-1) ----
//
// NOT covered here: "a game that is over lights nobody". Reaching a finished
// Chess, Hearts or Canasta means playing one out, which costs more than this
// suite spends on any single check. The -1 rule is covered in the form that is
// cheap -- every game with no turns at all answers it -- and the game-over limb
// rests on reading refresh().
void turnLightFollowsTheTurn()
{
    for (const LitGame& game : litGames()) {
        std::unique_ptr<GameView> view(game.make());
        view->resize(900, 700);
        view->show();
        pump(40);

        const TurnLight lit = view->turnLight();
        check(lit.seat >= 0,
              qPrintable(game.name + QStringLiteral(": somebody is lit the moment it deals")));
        if (game.youOpen)
            check(lit.seat == 0,
                  qPrintable(game.name + QStringLiteral(": and it is you, because you open")));
    }

    // The turn moving moves the light. Driven on the four boards that take a
    // human move by click; Hearts and Canasta wait on a pass or a deal that
    // this driver cannot make.
    for (const QString& name : { QStringLiteral("chess"), QStringLiteral("draughts"),
                                 QStringLiteral("reversi"), QStringLiteral("noughts") }) {
        std::unique_ptr<GameView> view;
        for (const LitGame& game : litGames())
            if (game.name == name)
                view.reset(game.make());
        view->resize(900, 700);
        view->show();
        view->activate();
        pump(40);

        const int was = nudgeOneTurn(view.get());
        check(was == 0, qPrintable(name + QStringLiteral(": your move hands the light over")));
        check(view->turnLight().seat == 1,
              qPrintable(name + QStringLiteral(": to the computer")));
        view->deactivate();
    }

    // Nobody's turn is -1, in the form that is cheap to reach: a game with no
    // turns at all never overrides the accessor.
    KlondikeView klondike;
    SudokuView sudoku;
    SnakeView snake;
    HoldLineView holdLine;
    CanopyView canopy;
    RunnerView runner;
    check(klondike.turnLight().seat == -1 && sudoku.turnLight().seat == -1
              && snake.turnLight().seat == -1 && holdLine.turnLight().seat == -1
              && canopy.turnLight().seat == -1 && runner.turnLight().seat == -1,
          "a game with no turns lights nobody");

    // P pauses in every game that pauses (GHUB-0226, owner 2026-11-11), so
    // Sudoku's Pencil moved from P to N.
    {
        QAction* pause = nullptr;
        QAction* pencil = nullptr;
        for (QAction* a : sudoku.gameActions()) {
            if (a->text() == QStringLiteral("Pause"))
                pause = a;
            if (a->text() == QStringLiteral("Pencil"))
                pencil = a;
        }
        check(pause != nullptr && pause->shortcut() == QKeySequence(Qt::Key_P),
              "sudoku: P pauses, as it does in Minesweeper and Hold the Line");
        check(pencil != nullptr && pencil->shortcut() == QKeySequence(Qt::Key_N),
              "sudoku: and N, for Notes, turns pencil mode on or off");
    }
}

// ---- turnLightComesUpAndHolds (INV-2) ----
//
// The positive control is what makes the zero mean anything: without it, a
// counter that never fires under the offscreen platform would pass the
// at-rest half for free.
void turnLightComesUpAndHolds()
{
    ReversiView view;
    view.resize(900, 700);
    view.show();
    view.activate();
    pump(40);

    PaintCounter counter;
    view.installEventFilter(&counter);

    // Your move hands the light to the computer; the computer answers and
    // hands it back, and then the game waits for you.
    nudgeIntoPlay(&view);

    QDeadlineTimer deadline(Theme::kTurnLightFadeMs * 8);
    while (!deadline.hasExpired()) {
        const TurnLight lit = view.turnLight();
        if (lit.seat == 0 && lit.level >= 1.0 && lit.leavingSeat == -1)
            break;
        QCoreApplication::processEvents(QEventLoop::AllEvents, 10);
    }

    const TurnLight settled = view.turnLight();
    check(settled.seat == 0 && settled.level >= 1.0,
          "reversi: the light comes back up on your seat and reaches full");
    check(settled.leavingSeat == -1, "reversi: and the computer's light has gone out");
    check(counter.count > 0, "reversi: the cross-fade asked for repaints while it ran");

    // The light can reach full while the board is still animating -- the
    // computer's discs turning over -- and on a loaded runner those last
    // frames landed inside the window below and were counted against the
    // light (seen on the Windows release leg, 2026-11-04). So wait for every
    // timer on the view to stop first. A light that never stops is still
    // caught: this wait gives up, the count below sees its repaints, and the
    // timer check after it fails too.
    QDeadlineTimer quiet(Theme::kTurnLightFadeMs * 8);
    while (activeTimers(&view) > 0 && !quiet.hasExpired())
        QCoreApplication::processEvents(QEventLoop::AllEvents, 10);
    pump(50); // let anything already queued drain
    counter.count = 0;
    pump(200);
    if (counter.count != 0)
        std::printf("      %d repaints at rest, %d timers still running\n", counter.count,
                    activeTimers(&view));
    check(counter.count == 0, "reversi: and a finished light asks for none at all");
    check(activeTimers(&view) == 0, "reversi: the turn timer stops itself");
    view.deactivate();
}

// ---- turnLightFreezesWhenLeft (INV-3) ----
void turnLightFreezesWhenLeft()
{
    ReversiView view;
    view.resize(900, 700);
    view.show();
    view.activate();
    pump(40);

    nudgeIntoPlay(&view);
    check(tickTurnLight(&view), "reversi: the cross-fade steps at all");

    const TurnLight midway = view.turnLight();
    const bool caught = midway.seat >= 0 && midway.level > 0.0 && midway.level < 1.0;
    check(caught, "reversi: a cross-fade can be caught part-way");

    view.deactivate();
    const QImage first = renderOf(&view);
    bool still = true;
    for (int i = 0; i < 3; ++i) {
        pump(25);
        still = still && renderOf(&view) == first;
    }
    const TurnLight frozen = view.turnLight();
    check(still, "reversi: a view the hub has left does not move its light");
    check(frozen.level == midway.level && frozen.leavingLevel == midway.leavingLevel,
          "reversi: and both levels stay exactly where they were");
}

// ---- turnLightStartsLitWhenNotActive (INV-4) ----
//
// This is what keeps a --shot lit: a picture is taken of a view that was
// never activated, and a light that faded in would be photographed dark.
void turnLightStartsLitWhenNotActive()
{
    for (const LitGame& game : litGames()) {
        std::unique_ptr<GameView> view(game.make());
        view->resize(900, 700);
        pump(20);

        const TurnLight lit = view->turnLight();
        check(lit.seat >= 0 && lit.level >= 1.0,
              qPrintable(game.name + QStringLiteral(": a game nobody activated opens fully lit")));
        check(lit.leavingSeat == -1,
              qPrintable(game.name + QStringLiteral(": with nothing fading out behind it")));
    }
}

// ---- turnLightCrossesOver (INV-7) ----
void turnLightCrossesOver()
{
    ReversiView view;
    view.resize(900, 700);
    view.show();
    view.activate();
    pump(Theme::kTurnLightFadeMs + 80); // settle, so the leaving light starts at full

    const int was = view.turnLight().seat;
    nudgeIntoPlay(&view);
    check(tickTurnLight(&view), "reversi: the cross-fade steps at all");

    const TurnLight crossing = view.turnLight();
    check(crossing.leavingSeat == was,
          "reversi: the seat that was lit is the one going out");
    check(crossing.seat != was && crossing.seat >= 0,
          "reversi: and the new seat is the one coming up");
    check(crossing.level > 0.0 && crossing.level < 1.0 && crossing.leavingLevel > 0.0
              && crossing.leavingLevel < 1.0,
          "reversi: both lights are up at once, mid-cross");

    check(tickTurnLight(&view), "reversi: and it steps again");
    const TurnLight later = view.turnLight();
    check(later.level > crossing.level, "reversi: the arriving light is still rising");
    check(later.leavingLevel < crossing.leavingLevel,
          "reversi: while the leaving one is still falling");
    view.deactivate();
}

// Moves the turn on in Hearts and Canasta, which nudgeIntoPlay cannot: Hearts
// opens on a pass of three cards, and Canasta's first move waits on whichever
// seat the deal picked (GHUB-0407). Leaves the light crossing to the next seat,
// or stays put and lets the caller's check say so.
void handOnTheTurn(const QString& name, GameView* view)
{
    const auto lit = [view] { return view->turnLight().seat; };
    if (name == QStringLiteral("hearts")) {
        // Three cards from the left of the hand, then pass them.
        for (const Qt::Key key : { Qt::Key_Space, Qt::Key_Right, Qt::Key_Space, Qt::Key_Right,
                                   Qt::Key_Space, Qt::Key_Return })
            pressKey(view, key);
        // Play opens on the two of clubs. When it is yours, only that card is
        // accepted, so walk the hand offering each until one goes.
        if (lit() == 0) {
            for (int i = 0; i < 13; ++i)
                pressKey(view, Qt::Key_Left);
            for (int i = 0; i < 13 && lit() == 0; ++i) {
                pressKey(view, Qt::Key_Space);
                pressKey(view, Qt::Key_Right);
            }
        }
        return;
    }
    if (name == QStringLiteral("canasta")) {
        auto* canasta = static_cast<CanastaView*>(view);
        // The computers' turns played straight through the rules, which lands
        // the light, until it is yours to draw.
        settle(view, 10000);
        for (int turn = 0; turn < 600 && lit() != 0; ++turn)
            canasta->advanceForShot(1);
        settle(view, 10000);
        const auto toRow = [canasta](int row) {
            for (int i = 0; i < 4 && canasta->cursorSpot().y() != row; ++i)
                pressKey(canasta, row == CanastaView::kCentreRow ? Qt::Key_Up : Qt::Key_Down);
        };
        // Draw from the stock.
        toRow(CanastaView::kCentreRow);
        pressKey(view, Qt::Key_Left);
        pressKey(view, Qt::Key_Space);
        settle(view, 10000);
        // Throw a card: pick one, then Space on the pile. Each card in turn,
        // in case the house refuses the first.
        for (int index = 0; index < 30 && lit() == 0; ++index) {
            toRow(CanastaView::kHandRow);
            for (int i = 0; i < 30; ++i)
                pressKey(view, Qt::Key_Left);
            for (int i = 0; i < index; ++i)
                pressKey(view, Qt::Key_Right);
            pressKey(view, Qt::Key_Space);
            toRow(CanastaView::kCentreRow);
            pressKey(view, Qt::Key_Right);
            pressKey(view, Qt::Key_Space);
            if (lit() == 0)
                pressKey(view, Qt::Key_Escape);
        }
        return;
    }
    nudgeIntoPlay(view);
}

// ---- turnLightAnswersTheSwitch (INV-5 and INV-6) ----
void turnLightAnswersTheSwitch()
{
    // INV-6 first, on the painter alone. The area is deliberately oblong, so
    // the shape of what gets drawn is visible in the result: an ellipse
    // inscribed in it touches the midpoint of each edge and leaves the corners
    // bare, where an outline of the rectangle itself would ink them.
    const QRectF area(20, 20, 260, 90);
    const auto paintAlone = [&area](bool legible) {
        QImage canvas(300, 130, QImage::Format_ARGB32);
        canvas.fill(Qt::transparent);
        QPainter p(&canvas);
        Theme::paintTurnLight(p, area, 1.0, legible);
        p.end();
        return canvas;
    };

    const QImage plain = paintAlone(false);
    const QImage large = paintAlone(true);
    check(plain != large, "the turn light is drawn differently under the legibility switch");

    const int midX = int(area.center().x());
    const int onEllipse = qAlpha(plain.pixel(midX, int(area.top())));
    const int justInside = qAlpha(plain.pixel(midX, int(area.top()) + 12));
    // The owner asked for the ring to go and the glow to stay (GHUB-0217).
    check(onEllipse < justInside, "the turn light is a glow with no outline round it");
    check(qAlpha(plain.pixel(int(area.left()) + 1, int(area.top()) + 1)) == 0,
          "and the glow is the ellipse inside the area, not the area itself");

    // INV-5: the switch is read at paint time, so it must not disturb the
    // cross-fade it is read during. A level already at 1 would hide that.
    for (const LitGame& game : litGames()) {
        // The fade runs on the clock, so one stall of a busy machine can finish
        // it before the switch is thrown. A fresh game gives another try.
        std::unique_ptr<GameView> view;
        bool stepped = false;
        for (int tries = 0; tries < 5 && !(stepped && view->turnLight().level < 1.0); ++tries) {
            view.reset(game.make());
            view->resize(900, 700);
            view->show();
            view->activate();
            pump(40);
            handOnTheTurn(game.name, view.get());
            stepped = tickTurnLight(view.get());
            view->deactivate();
        }

        const TurnLight before = view->turnLight();
        // Part-way, as the comment above requires: a level already at 1 would
        // pass whether or not the switch disturbs it (GHUB-0342, tests-26).
        check(stepped && before.level < 1.0,
              qPrintable(game.name + QStringLiteral(": the switch is thrown mid-fade")));
        const QImage shot = renderOf(view.get());
        Legibility::instance().setEnabled(true);
        Legibility::instance().setEnabled(false);
        const TurnLight after = view->turnLight();

        check(before.seat == after.seat && before.level == after.level
                  && before.leavingSeat == after.leavingSeat
                  && before.leavingLevel == after.leavingLevel,
              qPrintable(game.name + QStringLiteral(": the switch leaves the cross-fade alone")));
        // Canasta is excluded from the picture half, and only from that half:
        // its applyLegibility CLEARS cards in flight by contract, so a switch
        // toggled mid-deal legitimately changes what it draws. The cross-fade
        // half above is what this block is really about, and Canasta runs it.
        if (game.name != QStringLiteral("canasta"))
            check(renderOf(view.get()) == shot,
                  qPrintable(game.name + QStringLiteral(": and the picture comes back the same")));
    }
}

#ifdef GAMESHUB_UPDATER
// ---------------------------------------------------------------------------
// The self-updater (GHUB-0043), with its network replaced by a counter. Built
// only with GAMESHUB_UPDATER, which CI sets.
// ---------------------------------------------------------------------------

// Every request is counted; a URL with no body served fails, as a dead network
// does. The answer arrives from the event loop, as a real one would. A URL in
// `held` never answers until it is cancelled, and then fails.
class FakeNetwork : public update::Network
{
public:
    int requests = 0;
    QHash<QString, QByteArray> bodies;
    QSet<QString> held;

    std::function<void()> get(const QUrl& url, qint64 cap, QIODevice* sink, Progress progress,
                              Done done) override
    {
        ++requests;
        if (sink && progress) {
            progress(0, 100);
            progress(1, 100);
        }
        if (held.contains(url.toString())) {
            auto pending = std::make_shared<Done>(std::move(done));
            return [pending] {
                if (*pending) {
                    Done d = std::exchange(*pending, nullptr);
                    QTimer::singleShot(0, [d] { d(Reply {}); });
                }
            };
        }
        Reply r;
        const auto it = bodies.constFind(url.toString());
        if (it != bodies.constEnd() && it->size() <= cap) {
            r.ok = true;
            if (sink != nullptr)
                r.ok = sink->write(*it) == it->size();
            else
                r.body = *it;
        }
        QTimer::singleShot(0, [done, r] { done(r); });
        return [] {};
    }
};

void clearUpdateSettings()
{
    QSettings s;
    s.remove(QStringLiteral("update"));
    s.sync();
}

// RFC 8032 § 7.1's second test key and its signature over the single byte
// 0x72: a published throwaway, so the install is driven end to end without
// any real signing key existing.
const QByteArray& testKey()
{
    static const QByteArray k = QByteArray::fromHex(
        "3d4017c3e843895a92b70aa74d1b7ebc9c982ccf2ec4968cc0cd55f12af4660c");
    return k;
}
std::span<const unsigned char> testKeySpan()
{
    return { reinterpret_cast<const unsigned char*>(testKey().constData()), 32 };
}

// INV-1: nothing leaves the machine without consent.
void updaterAsksBeforeItChecks()
{
    QWidget window;
    QTemporaryDir dir;
    const QString image = dir.path() + QStringLiteral("/GamesHub.AppImage");

    clearUpdateSettings();
    {
        FakeNetwork net;
        update::Updater u(update::Install::AppImage, image, testKeySpan(), net, &window);
        bool asked = false;
        int requestsWhenAsked = -1;
        u.askConsent = [&] {
            asked = true;
            requestsWhenAsked = net.requests;
            return false;
        };
        u.start();
        check(net.requests == 0 && !asked,
              "update: starting the updater asks nothing until the window is up");
        pump(50);
        check(asked && requestsWhenAsked == 0,
              "update: with no answer stored, the question comes before any request");
        check(net.requests == 0, "update: answering no makes no request");
        const QSettings s;
        check(s.contains(QStringLiteral("update/auto"))
                  && !s.value(QStringLiteral("update/auto")).toBool(),
              "update: and the answer is kept");

        PreferencesDialog prefs;
        auto* daily = prefs.findChild<QCheckBox*>(QStringLiteral("prefUpdateDaily"));
        check(daily != nullptr && !daily->isChecked(),
              "update: Preferences shows the daily check, as answered");
        if (daily != nullptr)
            daily->setChecked(true);
        check(QSettings().value(QStringLiteral("update/auto")).toBool(),
              "update: and changing it there changes the answer");
        if (daily != nullptr)
            daily->setChecked(false); // back to "no", which the next block reads
    }
    {
        PreferencesDialog prefs;
        check(prefs.findChild<QCheckBox*>(QStringLiteral("prefUpdateDaily")) == nullptr,
              "update: with no updater running, Preferences shows no such switch");
    }
    {
        FakeNetwork net;
        update::Updater u(update::Install::AppImage, image, testKeySpan(), net, &window);
        bool asked = false;
        u.askConsent = [&] {
            asked = true;
            return true;
        };
        QStringList told;
        u.tell = [&](const QString& text, const QUrl&) { told << text; };
        u.start();
        pump(50);
        check(!asked && net.requests == 0,
              "update: with the answer no, a later launch neither asks nor checks");
        u.checkAction()->trigger();
        pumpUntil([&] { return !told.isEmpty(); }, 5000);
        check(net.requests == 1, "update: Help -> Check for updates makes exactly one request");
        check(told.size() == 1 && told.first().contains(QStringLiteral("could not be reached")),
              "update: and says so in one sentence when the server cannot be reached");
    }

    clearUpdateSettings();
    {
        FakeNetwork net;
        update::Updater u(update::Install::AppImage, image, testKeySpan(), net, &window);
        u.askConsent = [] { return true; };
        QStringList told;
        u.tell = [&](const QString& text, const QUrl&) { told << text; };
        u.start();
        pumpUntil([] { return QSettings().contains(QStringLiteral("update/lastCheck")); }, 5000);
        check(net.requests == 1, "update: answering yes makes one request");
        check(told.isEmpty(), "update: and a failed automatic check says nothing");
        check(QSettings().contains(QStringLiteral("update/lastCheck")),
              "update: the attempt is recorded even though it failed");
    }
    {
        // INV-7 in place: the failed attempt above still counts.
        FakeNetwork net;
        update::Updater u(update::Install::AppImage, image, testKeySpan(), net, &window);
        u.start();
        pump(50);
        check(net.requests == 0, "update: so a second launch the same day makes none");
    }
    clearUpdateSettings();
}

// INV-4's install half: only a file that verifies replaces $APPIMAGE.
//
// Linux only, because installing is (§ 4.4): the Windows zip opens the
// download page and never reaches this path. Run on Windows it failed the
// swap -- seen on the wintest box, 2026-11-05 -- which says something about
// replacing a file on Windows and nothing about the app.
void updaterInstallsOnlyWhatVerifies()
{
#ifndef Q_OS_LINUX
    std::printf("SKIP  update: the install half is Linux-only, as installing is\n");
#else
    const QString version = QStringLiteral("9.9.9");
    const QString file = QStringLiteral("GamesHub-%1-x86_64.AppImage").arg(version);
    const QString base = QStringLiteral("https://github.com/milnet01/games-hub/releases/download/v%1/")
                             .arg(version);
    const QString releases
        = QStringLiteral(R"([{"tag_name":"v%1","name":"%1","body":"Notes.","draft":false,)"
                         R"("prerelease":false,"html_url":"https://github.com/milnet01/games-hub/releases/tag/v%1",)"
                         R"("assets":[{"name":"%2","browser_download_url":"%3%2"},)"
                         R"({"name":"%2.sig","browser_download_url":"%3%2.sig"}]}])")
              .arg(version, file, base);
    // The test key's signature over "<file>\n" then `image`, a type-2
    // AppImage header (GHUB-0268); `notImage` is signed the same way.
    const QByteArray image = QByteArray::fromHex("7f454c46020101004149020000000000002061207369676e656420417070496d616765");
    const QByteArray notImage = QByteArray::fromHex("504b03042061207369676e65642057696e646f7773207a6970");
    const QByteArray signature = QByteArray::fromHex("2c2a469250b25e5a8989aac9b023cd7107732df5ee97d70a38947ec7f594209b9c7af85e3b04482f6de8cae6e48246eaa1a4ac8a8143963152609a3ed686ce0b");
    const QByteArray notImageSignature = QByteArray::fromHex("82a549024787740ba4bc4cf44f7d9c685edb7d7169568e3dc46432f413947a2c26c60373e8105308c62c46f6881b339e3879d7eaa843b9ed6e942b9c563abd0e");
    const QByteArray oldImage("the image already installed");

    struct Outcome {
        QByteArray image;
        QStringList entries;
        QString relaunched;
        QStringList told;
        QStringList events;
        bool progressVisible = false;
        bool executable = false;
        bool finished = false;
        QFileDevice::Permissions mode;
    };
    // Serves the releases list, the .sig, and `payload` as the download
    // (or no download at all), then runs the startup check and
    // answers Update now.
    // `setup` runs once the old image is in place, before the check.
    using Setup = std::function<void(const QString& dir, const QString& image)>;
    auto run = [&](const std::optional<QByteArray>& payload, const QByteArray& sig,
                   const Setup& setup = {}, bool restart = true) {
        Outcome out;
        QWidget window;
        QTemporaryDir dir;
        const QString image = dir.path() + QStringLiteral("/GamesHub.AppImage");
        {
            QFile f(image);
            if (f.open(QIODevice::WriteOnly))
                f.write(oldImage);
        }
        if (setup)
            setup(dir.path(), image);
        FakeNetwork net;
        net.bodies.insert(QStringLiteral("https://api.github.com/repos/milnet01/games-hub/releases"),
                          releases.toUtf8());
        net.bodies.insert(base + file + QStringLiteral(".sig"), sig);
        if (payload)
            net.bodies.insert(base + file, *payload);

        update::Updater u(update::Install::AppImage, image, testKeySpan(), net, &window);
        u.present = [](const update::Offer&) { return update::Updater::Choice::Install; };
        u.tell = [&](const QString& text, const QUrl&) {
            out.told << text;
            out.events << QStringLiteral("message");
            auto* progress = window.findChild<QProgressDialog*>();
            out.progressVisible = progress && progress->isVisible();
        };
        u.relaunch = [&](const QString& path) {
            out.relaunched = path;
            out.events << QStringLiteral("restart");
            return restart;
        };
        QObject::connect(&u, &update::Updater::settled, [&] { out.events << QStringLiteral("settled"); });
        clearUpdateSettings();
        u.askConsent = [] { return true; };
        u.start();
        // Until the chain has ended one way or the other -- the relaunch for an
        // install, the player being told for a refusal -- instead of a fixed
        // 200 ms a slow machine can overrun (GHUB-0252, tests-23). The short
        // pump after lets the file swap and the clean-up land.
        out.finished = pumpUntil([&] { return !out.relaunched.isEmpty() || !out.told.isEmpty(); }, 10000);
        pump(50);

        QFile f(image);
        if (f.open(QIODevice::ReadOnly))
            out.image = f.readAll();
        out.executable = (f.permissions() & QFileDevice::ExeOwner) != 0;
        out.mode = f.permissions()
            & (QFileDevice::ReadOwner | QFileDevice::WriteOwner | QFileDevice::ExeOwner
               | QFileDevice::ReadGroup | QFileDevice::WriteGroup | QFileDevice::ExeGroup
               | QFileDevice::ReadOther | QFileDevice::WriteOther | QFileDevice::ExeOther);
        out.entries = QDir(dir.path()).entryList(QDir::Files | QDir::Hidden | QDir::NoDotAndDotDot);
        return out;
    };

    const Outcome good = run(image, signature);
    check(good.events == QStringList { QStringLiteral("restart"), QStringLiteral("settled") },
          "update: startup settles after relaunch");
    const Outcome manual = run(image, signature, {}, false);
    check(manual.events == QStringList { QStringLiteral("restart"), QStringLiteral("message"),
                                         QStringLiteral("settled") },
          "update: startup settles after restart advice");
    check(good.finished, "update: a good download's chain ends, however slow the machine");
    check(good.image == image && good.executable,
          "update: a download that verifies replaces the AppImage, executable");
    check(good.entries == QStringList { QStringLiteral("GamesHub.AppImage") },
          "update: and leaves no temporary file beside it");
    check(good.relaunched.endsWith(QStringLiteral("/GamesHub.AppImage")),
          "update: then hands over to the relaunch");

    QByteArray changed = image;
    changed[changed.size() - 1] = char(changed.back() ^ 0x01);
    const Outcome tampered = run(changed, signature);
    check(tampered.image == oldImage,
          "update: a download that does not verify leaves the AppImage byte for byte");
    check(tampered.entries == QStringList { QStringLiteral("GamesHub.AppImage") },
          "update: and is deleted, with nothing else left behind");
    check(tampered.relaunched.isEmpty()
              && tampered.told.size() == 1
              && tampered.told.first().contains(QStringLiteral("could not be verified")),
          "update: and the player is told that nothing changed");

    const Outcome cut = run(std::nullopt, signature);
    check(!cut.progressVisible, "update: progress hidden before download error");
    check(cut.image == oldImage
              && cut.entries == QStringList { QStringLiteral("GamesHub.AppImage") }
              && cut.relaunched.isEmpty(),
          "update: a download cut short changes nothing and leaves nothing");

    const Outcome wrongKind = run(notImage, notImageSignature);
    check(wrongKind.image == oldImage && wrongKind.relaunched.isEmpty()
              && wrongKind.entries == QStringList { QStringLiteral("GamesHub.AppImage") },
          "update: a validly signed file that is not an AppImage is refused");

    // GHUB-0279 (update-build-04): the new image keeps the old one's mode.
    const auto ownerAndGroup = QFileDevice::ReadOwner | QFileDevice::WriteOwner
        | QFileDevice::ExeOwner | QFileDevice::ReadGroup | QFileDevice::ExeGroup;
    const Outcome kept = run(image, signature, [&](const QString&, const QString& old) {
        QFile::setPermissions(old, ownerAndGroup);
    });
    check(kept.image == image && kept.mode == ownerAndGroup,
          "update: the new AppImage keeps the old one's permissions (0750 stays 0750)");

    // GHUB-0279 (update-build-03): a download a crash left behind is swept
    // once it is an hour old; a younger one may be another copy's, and stays.
    const Outcome swept = run(image, signature, [&](const QString& folder, const QString&) {
        for (const char* name : { "/.GamesHub-update-stale", "/.GamesHub-update-young" }) {
            QFile f(folder + QLatin1String(name));
            if (f.open(QIODevice::WriteOnly))
                f.write("partial");
            f.flush(); // a write after the stamp would move it back to now
            if (QByteArray(name).endsWith("stale"))
                f.setFileTime(QDateTime::currentDateTimeUtc().addSecs(-qint64(2) * 60 * 60),
                              QFileDevice::FileModificationTime);
        }
    });
    check(swept.image == image
              && swept.entries
                  == QStringList { QStringLiteral(".GamesHub-update-young"),
                                   QStringLiteral("GamesHub.AppImage") },
          "update: an hour-old leftover download is removed, a younger one is left");

    clearUpdateSettings();
#endif
}

// GHUB-0279 (update-build-07, -08, -09): every manual check ends in one
// sentence that is true -- a second one while the first runs, one whose
// answer never completes, and one finding a newer release it cannot offer.
void updaterAnswersEveryManualCheck()
{
    QWidget window;
    QTemporaryDir dir;
    const QString image = dir.path() + QStringLiteral("/GamesHub.AppImage");
    const QString list = QStringLiteral("https://api.github.com/repos/milnet01/games-hub/releases");
    clearUpdateSettings();
    {
        FakeNetwork net;
        net.bodies.insert(list, QByteArray(R"([{"tag_name":"v9.9.9","draft":false,)"
                                           R"("prerelease":false,"assets":[)"
                                           R"({"name":"GamesHub-9.9.9-windows-x64.zip",)"
                                           R"("browser_download_url":"https://github.com/a/b.zip"},)"
                                           R"({"name":"GamesHub-9.9.9-windows-x64.zip.sig",)"
                                           R"("browser_download_url":"https://github.com/a/b.zip.sig"}]}])"));
        update::Updater u(update::Install::Zip, {}, testKeySpan(), net, &window);
        u.present = [](const update::Offer&) { return update::Updater::Choice::Install; };
        QString message;
        u.tell = [&](const QString& text, const QUrl&) { message = text; };
        bool done = false;
        QObject::connect(&u, &update::Updater::finished, [&] { done = true; });
        u.checkNow();
        pumpUntil([&] { return done; }, 3000);
        check(message.contains(QStringLiteral("could not be opened")),
              "update: refused download page explains the failure");
    }
    {
        FakeNetwork net;
        net.held.insert(list);
        update::Updater u(update::Install::AppImage, image, testKeySpan(), net, &window);
        u.answerDeadlineMs = 60 * 60 * 1000; // not what this block is about
        QStringList told;
        u.tell = [&](const QString& text, const QUrl&) { told << text; };
        u.checkNow();
        u.checkNow();
        pump(50);
        check(net.requests == 1 && told.size() == 1
                  && told.first().contains(QStringLiteral("already checking")),
              "update: a second Check for updates while one runs says so, and asks once");
    }
    {
        FakeNetwork net;
        net.held.insert(list);
        update::Updater u(update::Install::AppImage, image, testKeySpan(), net, &window);
        u.answerDeadlineMs = 50;
        QStringList told;
        u.tell = [&](const QString& text, const QUrl&) { told << text; };
        u.checkNow();
        pumpUntil([&] { return !told.isEmpty(); }, 3000);
        check(told.size() == 1 && told.first().contains(QStringLiteral("could not be reached")),
              "update: a check with no whole answer by the deadline gives up and says so");
    }
    {
        FakeNetwork net;
        net.bodies.insert(list,
                          QByteArray(R"([{"tag_name":"v9.9.9","name":"9.9.9","body":"","draft":false,)"
                                     R"("prerelease":false,"html_url":"https://github.com/milnet01/games-hub/releases/tag/v9.9.9",)"
                                     R"("assets":[]}])"));
        update::Updater u(update::Install::AppImage, image, testKeySpan(), net, &window);
        QStringList told;
        u.tell = [&](const QString& text, const QUrl&) { told << text; };
        u.checkNow();
        pumpUntil([&] { return !told.isEmpty(); }, 3000);
        check(told.size() == 1 && !told.first().contains(QStringLiteral("newest version"))
                  && told.first().contains(QStringLiteral("9.9.9")),
              "update: a newer release that cannot be offered is not called the newest version");
    }
    clearUpdateSettings();
}

// GHUB-0279 (update-build-12): settled comes once the first-run question and
// any automatic check it led to are over, which is what main() queues the
// donate prompt from, so the two dialogs never stack.
void updaterSettlesAfterTheQuestion()
{
    QWidget window;
    QTemporaryDir dir;
    const QString image = dir.path() + QStringLiteral("/GamesHub.AppImage");
    const QString list = QStringLiteral("https://api.github.com/repos/milnet01/games-hub/releases");
    clearUpdateSettings();
    {
        FakeNetwork net;
        update::Updater u(update::Install::AppImage, image, testKeySpan(), net, &window);
        u.askConsent = [] { return false; };
        int settled = 0;
        QObject::connect(&u, &update::Updater::settled, [&] { ++settled; });
        u.start();
        pumpUntil([&] { return settled > 0; }, 3000);
        check(settled == 1, "update: answering no settles the start, with no check made");
    }
    clearUpdateSettings();
    {
        FakeNetwork net;
        update::Updater u(update::Install::AppImage, image, testKeySpan(), net, &window);
        u.askConsent = [] { return true; };
        QStringList order;
        QObject::connect(&u, &update::Updater::finished, [&] { order << QStringLiteral("finished"); });
        QObject::connect(&u, &update::Updater::settled, [&] { order << QStringLiteral("settled"); });
        u.start();
        pumpUntil([&] { return order.size() >= 2; }, 3000);
        check(order == QStringList { QStringLiteral("finished"), QStringLiteral("settled") },
              "update: answering yes settles only once the check it made has finished");
    }
    clearUpdateSettings();
    {
        FakeNetwork net;
        net.held.insert(list);
        update::Updater u(update::Install::AppImage, image, testKeySpan(), net, &window);
        u.askConsent = [] { return true; };
        u.answerDeadlineMs = 60 * 60 * 1000;
        int settled = 0;
        QObject::connect(&u, &update::Updater::settled, [&] { ++settled; });
        u.start();
        pump(50);
        check(net.requests == 1 && settled == 0,
              "update: and while that check is still running, nothing has settled");
    }
    clearUpdateSettings();
}

// GHUB-0279 (update-build-10): Qt fills Accept-Language from the system
// locale when it is unset, so the request would name the player's language.
void updateRequestNamesNoLanguage()
{
    QTcpServer server;
    if (!server.listen(QHostAddress::LocalHost)) {
        check(false, "update: (setup) a local server to answer the request");
        return;
    }
    QByteArray request;
    QObject::connect(&server, &QTcpServer::newConnection, [&] {
        QTcpSocket* socket = server.nextPendingConnection();
        QObject::connect(socket, &QTcpSocket::readyRead, socket, [&request, socket] {
            request += socket->readAll();
            if (request.contains("\r\n\r\n")) {
                socket->write("HTTP/1.1 200 OK\r\nContent-Length: 2\r\nConnection: close\r\n\r\n[]");
                socket->disconnectFromHost();
            }
        });
    });
    QObject owner;
    const std::unique_ptr<update::Network> net = update::makeNetwork(&owner);
    bool answered = false;
    net->get(QUrl(QStringLiteral("http://127.0.0.1:%1/").arg(server.serverPort())), 1024, nullptr,
             {}, [&](const update::Network::Reply&) { answered = true; });
    for (int i = 0; i < 100 && !answered; ++i)
        pump(20);
    QByteArray language = "(none)";
    for (const QByteArray& line : request.split('\n'))
        if (line.toLower().startsWith("accept-language:"))
            language = line.mid(16).trimmed();
    check(answered, "update: (setup) the local server answered the request");
    std::printf("      Accept-Language sent: %s\n", language.constData());
    check(language == "en", "update: a request names English as its language, never the player's");
}

// The release notes come from the network, so the box showing them reads no
// file and runs no HTML, whatever a release body asks for (GHUB-0271).
void updateNotesLoadNothing()
{
    QTemporaryDir dir;
    const QString secret = dir.path() + QStringLiteral("/secret.txt");
    {
        QFile f(secret);
        if (f.open(QIODevice::WriteOnly))
            f.write("not for the notes");
    }
    const QUrl local = QUrl::fromLocalFile(secret);
    update::Offer offer;
    offer.newest.version = { 9, 9, 9 };
    offer.newest.notes = QStringLiteral("![x](%1)\n\n<b>raw</b>").arg(local.toString());
    offer.missed = { offer.newest };
    const bool wasLarge = Legibility::instance().enabled();
    Legibility::instance().setEnabled(true);
    update::UpdateDialog dialog(offer, update::Install::AppImage);
    Legibility::instance().setEnabled(wasLarge);
    auto* notes = dialog.findChild<QTextBrowser*>(QStringLiteral("updateNotes"));
    check(notes != nullptr, "update: (setup) the notes box exists");
    if (notes == nullptr)
        return;
    dialog.resize(600, 500);
    dialog.grab();
    check(notes->document()->defaultFont().pointSizeF() == dialog.font().pointSizeF(),
          "update: notes use the large dialog font");
    check(notes->document()->resource(QTextDocument::ImageResource, local).isNull(),
          "update: an image link in the notes reads no local file");
    check(notes->toPlainText().contains(QStringLiteral("<b>raw</b>")),
          "update: HTML in the notes is shown as text, not run");
}
#endif // GAMESHUB_UPDATER

} // namespace

// ---- canastaTakesTheKeyboard (GHUB-0168) ----
//
// Canasta by keyboard. The game is played forward by its own computers, every
// seat included, until it is your turn to draw with a meld of yours on the
// table and a natural card in hand that meld can take. From there the keyboard
// does the whole turn. Every check reads the position back out of the view's
// own save.
//
// Run LAST, with the deal pinned: which position the play reaches depends on
// the deal, so an unpinned run tests a different turn every time and a failure
// cannot be reproduced. pinDealSeed() is process-wide, which is why nothing
// may run after it -- selftest.cpp pins its own last for the same reason.
void canastaTakesTheKeyboard()
{
    using CV = CanastaView;
    const auto engineOf = [](const CanastaView& view) {
        canasta::Engine engine;
        QDataStream in(view.saveState());
        in.setVersion(QDataStream::Qt_6_0);
        // The current format: version, engine tail count, view field count.
        quint32 version = 0;
        qint32 engineTail = 0;
        qint32 viewFields = 0;
        in >> version >> engineTail >> viewFields;
        engine.load(in, engineTail);
        return engine;
    };
    // A rank of a meld of yours that a card in hand could join.
    const auto joinable = [](const canasta::Engine& e) {
        for (const Card& c : e.hand(0))
            if (!canasta::isWild(c) && c.rank != 3 && e.team(0).meldOfRank(c.rank) != nullptr)
                return c.rank;
        return -1;
    };
    const auto settle = [](CanastaView& view) {
        for (int i = 0; i < 80 && view.hasPendingAnimation(); ++i)
            pump(50);
    };

    CanastaView canasta;
    canasta.resize(1400, 760);
    int rank = -1;
    for (int turn = 0; turn < 600 && rank < 0; ++turn) {
        canasta.advanceForShot(1);
        const canasta::Engine e = engineOf(canasta);
        if (e.phase() == canasta::Engine::Phase::GameOver)
            break;
        if (e.phase() == canasta::Engine::Phase::Draw && e.currentSeat() == 0)
            rank = joinable(e);
    }
    check(rank > 0, "canasta: play reaches your turn with a meld you can add to");
    const auto handSize = [&] { return int(engineOf(canasta).hand(0).size()); };
    const auto toHandCard = [&](int index) {
        for (int i = 0; i < 3; ++i)
            pressKey(&canasta, Qt::Key_Down);
        for (int i = 0; i < 30; ++i)
            pressKey(&canasta, Qt::Key_Left);
        for (int i = 0; i < index; ++i)
            pressKey(&canasta, Qt::Key_Right);
    };

    toHandCard(0);
    check(canasta.cursorSpot() == QPoint(0, CV::kHandRow), "canasta: the cursor walks the hand");
    for (int i = 0; i < 30; ++i)
        pressKey(&canasta, Qt::Key_Right);
    check(canasta.cursorSpot() == QPoint(handSize() - 1, CV::kHandRow),
          "canasta: and Right stops on the last card");

    // A click moves the cursor onto the card it picks.
    toHandCard(0);
    const QImage idle = renderOf(&canasta);
    const QString idleSaid = canasta.lastStatus();
    clickAt(&canasta, QPointF(canasta.width() / 2.0, canasta.height() - 60.0), Qt::LeftButton);
    check(canasta.cursorSpot().y() == CV::kHandRow && canasta.cursorSpot().x() > 0
              && renderOf(&canasta) != idle,
          "canasta: a click picks a card and moves the cursor to it");
    // Read off the table's own sentence, which before the draw says whether
    // any cards are picked -- not off a second render. A render comparison
    // passed here and on a Windows desktop and failed on windows-2022, which
    // is a property of that runner rather than of this code (CLAUDE.md §
    // Traps: assert what the code does, report what the platform provides).
    // The click must have changed the sentence first, or "back to idle" is a
    // comparison of two idle readings (tests-29).
    check(canasta.lastStatus() != idleSaid, "canasta: a click on a card changes what the table says");
    pressKey(&canasta, Qt::Key_Escape);
    check(canasta.lastStatus() == idleSaid, "canasta: Escape puts the clicked card back down");

    pressKey(&canasta, Qt::Key_Up);
    check(canasta.cursorSpot().y() == CV::kMeldRow, "canasta: Up from the hand reaches your melds");
    pressKey(&canasta, Qt::Key_Up);
    check(canasta.cursorSpot().y() == CV::kCentreRow, "canasta: and Up again the stock and pile");
    pressKey(&canasta, Qt::Key_Left);
    check(canasta.cursorSpot() == QPoint(0, CV::kCentreRow), "canasta: Left reaches the stock");

    // Before the draw, the pile is taken rather than thrown on. Tried on a
    // copy, because whether the take is allowed depends on the deal: either
    // the pile comes into the hand or the table says why not. Throwing on it
    // at this point would do neither -- the discard refuses silently before
    // the draw.
    {
        CanastaView copy;
        copy.resize(canasta.size());
        check(copy.restoreState(canasta.saveState()), "canasta: the turn copies through a save");
        const QString said = copy.lastStatus();
        pressKey(&copy, Qt::Key_Right);
        pressKey(&copy, Qt::Key_Space);
        check(copy.lastStatus() != said,
              "canasta: Space on the pile before the draw tries to take it");
        copy.deactivate();
    }

    const int before = handSize();
    pressKey(&canasta, Qt::Key_Space);
    settle(canasta);
    check(handSize() == before + 1
              && engineOf(canasta).phase() == canasta::Engine::Phase::Play,
          "canasta: Space on the stock draws");

    // Pick the natural, find its meld, and add it.
    {
        const canasta::Engine now = engineOf(canasta);
        const std::vector<Card>& hand = now.hand(0);
        int at = 0;
        while (at < int(hand.size())
               && (hand[std::size_t(at)].rank != rank || canasta::isWild(hand[std::size_t(at)])))
            ++at;
        toHandCard(at);
    }
    pressKey(&canasta, Qt::Key_Space);
    pressKey(&canasta, Qt::Key_Up);
    for (int i = 0; i < 20; ++i)
        pressKey(&canasta, Qt::Key_Left);
    for (int i = 0; i < 20 && canasta.cursorSpot().x() != rank; ++i)
        pressKey(&canasta, Qt::Key_Right);
    check(canasta.cursorSpot() == QPoint(rank, CV::kMeldRow),
          "canasta: the arrows reach the meld the card belongs to");
    const int meldBefore = engineOf(canasta).team(0).meldOfRank(rank)->size();
    pressKey(&canasta, Qt::Key_Space);
    settle(canasta);
    const canasta::Engine after = engineOf(canasta);
    const canasta::Meld* grown = after.team(0).meldOfRank(rank);
    check(grown != nullptr && grown->size() == meldBefore + 1,
          "canasta: Space on a meld adds the picked card to it");


    // Escape puts the pick down, so Space on the pile has nothing to throw.
    // First, while nothing is picked: the meld above took the only picked
    // card, so any card still up here could only be Escape's to clear.
    toHandCard(0);
    pressKey(&canasta, Qt::Key_Space);
    const int holding = handSize();
    pressKey(&canasta, Qt::Key_Escape);
    pressKey(&canasta, Qt::Key_Up);
    pressKey(&canasta, Qt::Key_Up);
    pressKey(&canasta, Qt::Key_Right);
    check(canasta.cursorSpot() == QPoint(1, CV::kCentreRow), "canasta: Right reaches the pile");
    pressKey(&canasta, Qt::Key_Space);
    check(handSize() == holding, "canasta: Escape put the picked card down");

    // Enter lays down; it never throws a card away, even with exactly one
    // picked. What that card does depends on the deal -- a natural matching a
    // meld of yours joins it, anything else is refused -- so the check is on
    // what Enter must never do: put a card on the pile and end your turn.
    toHandCard(0);
    pressKey(&canasta, Qt::Key_Space);
    const std::size_t pileBefore = engineOf(canasta).pile().size();
    pressKey(&canasta, Qt::Key_Return);
    settle(canasta);
    check(engineOf(canasta).pile().size() == pileBefore && engineOf(canasta).currentSeat() == 0,
          "canasta: Enter with one card picked throws nothing away");
    pressKey(&canasta, Qt::Key_Escape); // a refused card is still up

    const QPoint spot = canasta.cursorSpot();
    const QByteArray saved = canasta.saveState();
    CanastaView resumed;
    check(resumed.restoreState(saved) && resumed.cursorSpot() == spot,
          "canasta: the cursor is in the save");
    // Version 10, the build before the cursor: no counts after the version,
    // and no cursor bytes at the end. A current save with eight engine tails
    // (GHUB-0283's counted format) is exactly that once both are taken out.
    QByteArray old = saved.left(saved.size() - 2).mid(12);
    {
        QByteArray head;
        QDataStream(&head, QIODevice::WriteOnly) << quint32(10);
        old.prepend(head);
    }
    CanastaView fromOld;
    check(fromOld.restoreState(old) && fromOld.cursorSpot() == QPoint(0, CV::kHandRow),
          "canasta: a save from before the cursor opens it on your first card");
    QByteArray stray(saved);
    stray[stray.size() - 2] = char(CV::kMeldRow);
    stray[stray.size() - 1] = char(99);
    check(!fromOld.restoreState(stray), "canasta: a cursor on a meld that is not there is refused");

    // Throw a card: pick one, back to the pile, Space.
    toHandCard(0);
    pressKey(&canasta, Qt::Key_Space);
    const int beforeThrow = handSize();
    pressKey(&canasta, Qt::Key_Up);
    pressKey(&canasta, Qt::Key_Up);
    pressKey(&canasta, Qt::Key_Right);
    pressKey(&canasta, Qt::Key_Space);
    check(handSize() == beforeThrow - 1, "canasta: Space on the pile throws the picked card");
    canasta.deactivate();

    // A scored hand waits for a click, and Enter or Space is that click.
    const auto toHandOver = [&engineOf](CanastaView& view) {
        for (int turn = 0; turn < 2000; ++turn) {
            view.advanceForShot(1);
            if (engineOf(view).phase() == canasta::Engine::Phase::HandOver)
                return true;
        }
        return false;
    };
    CanastaView scored;
    scored.resize(1400, 760);
    scored.deactivate();
    for (const Qt::Key key : { Qt::Key_Return, Qt::Key_Space }) {
        const bool over = toHandOver(scored);
        pressKey(&scored, key);
        check(over && engineOf(scored).phase() != canasta::Engine::Phase::HandOver,
              key == Qt::Key_Return ? "canasta: Enter deals the next hand once one is scored"
                                    : "canasta: and so does Space");
    }
}

void reviewChecks()
{
    {
        PinballView pin;
        HoldLineView line;
        line.activate();
        // Deliver one timeout after both clocks have passed the cap. No
        // event loop runs in between, so a longer stall makes no difference.
        QThread::msleep(120);
        QMetaObject::invokeMethod(pin.findChild<QTimer*>(), "timeout");
        QMetaObject::invokeMethod(line.findChild<QTimer*>(), "timeout");
        pin.tickForTest();
        line.tickForTest();
        check(qFuzzyCompare(pin.m_animSeconds, 0.116), "pinball: a stalled frame advances 100 ms plus a 16 ms test tick");
        check(qFuzzyCompare(line.m_time, 0.116), "hold the line: a stalled frame advances 100 ms plus a 16 ms test tick");
    }
    {
        PinballView view;
        auto& table = view.tableForTest();
        QTest::keyPress(&view, Qt::Key_Left);
        QTest::keyPress(&view, Qt::Key_Space);
        QFocusEvent lost(QEvent::FocusOut);
        QApplication::sendEvent(&view, &lost);
        view.tickForTest();
        check(!table.leftFlipper().pressed && table.plunger() == 0, "pinball: losing focus releases flipper and plunger");

        const auto score = [&] {
            table.launch();
            table.placeBall(table.rollovers().front().at - QPointF(0, 4), { 0, 300 });
            view.tickForTest();
            return table.score();
        };
        const QString key = Scores::pinballBestScore();
        const int first = score();
        view.gameActions().first()->trigger();
        check(first > 0 && QSettings().value(key).toInt() == first, "pinball: New Game keeps a running best");
        QSettings().remove(key);
        const int second = score();
        view.deactivate();
        check(second > 0 && QSettings().value(key).toInt() == second, "pinball: leaving keeps a running best");

        view.resize(640, 900);
        table.nudge();
        table.nudge();
        table.nudge();
        QPixmap art(view.size());
        art.fill(Qt::transparent);
        QPainter painter(&art);
        view.paintPlayfieldArt(painter);
        view.paintBallSaver(painter);
        view.paintKickback(painter);
        painter.end();
        const QImage image = art.toImage();
        const QColor drain = image.pixelColor(view.toScreen({ 200, 712 }).toPoint());
        const QColor halo = image.pixelColor(view.toScreen({ 47, 606 }).toPoint());
        check(table.tilted() && drain.red() > drain.green() && halo.alpha() == 0,
              "pinball: tilt shows the red drain and dims the kickback");
    }
    {
        HoldLineView view;
        const QString scoring = view.rulesText().section(QStringLiteral("<h3>Scoring</h3>"), 1, 1);
        check(scoring.contains(QString::number(HoldLineField::kBossHitPoints) + QStringLiteral(" points"))
                  && scoring.contains(QString::number(HoldLineField::kBossPoints) + QStringLiteral(" points")),
              "hold the line: scoring lists both boss awards");

        view.fieldForTest().sendBonusShipForTest(40, 1);
        QPixmap shell(400, 400);
        shell.fill(Qt::transparent);
        QPainter painter(&shell);
        painter.scale(10, 10);
        painter.translate(-20, 20 - HoldLineField::kBonusShipY);
        view.paintBonusShip(painter);
        painter.end();
        // Just inside the top band, between its rounded end and the spiral.
        const QColor band = shell.toImage().pixelColor(171, 153);
        check(band.blue() > band.red(), "hold the line: the spiral leaves the inner violet band visible");

        const bool large = Legibility::instance().enabled();
        Legibility::instance().setEnabledForSession(true);
        view.resize(600, 800);
        const auto ink = [&](auto paint) {
            QPixmap canvas(view.size());
            canvas.fill(Qt::transparent);
            QPainter p(&canvas);
            (view.*paint)(p);
            p.end();
            const QImage image = canvas.toImage();
            QRect bounds;
            for (int y = 0; y < image.height(); ++y)
                for (int x = 0; x < image.width(); ++x)
                    if (qAlpha(image.pixel(x, y)))
                        bounds |= QRect(x, y, 1, 1);
            return bounds;
        };
        view.m_popups.push_back({ { 200, 200 }, QStringLiteral("Slower bombs"), 0, Qt::white });
        check(ink(&HoldLineView::paintEffects).width() > 62, "hold the line: long pickup names extend beyond 60 units");
        view.fieldForTest().startWaveForTest(5);
        view.showBannerForTest(QStringLiteral("Wave 5:\nBrood Mother"));
        view.m_bannerAge = 1.0;
        check(ink(&HoldLineView::paintOverlay).height() > 52 * view.scale(),
              "hold the line: Large play shows both lines of a wrapped banner");
        Legibility::instance().setEnabledForSession(large);
    }
    {
        TwistyView view;
        view.setShape(twisty::Shape::Cube3);
        view.playTurn({ 0, true });
        view.settle();
        const QByteArray saved = view.saveState();
        const auto level = effects::level();
        effects::setLevel(effects::Level::Full);
        view.throwConfetti();
        const bool thrown = !view.m_confetti.empty();
        const int generation = view.m_announcementGeneration;
        view.setShape(twisty::Shape::Cube5);
        check(generation != view.m_announcementGeneration, "twisty: a new shape cancels the solved announcement");
        check(thrown && view.m_confetti.empty(), "twisty: a new scramble clears celebration confetti");
        effects::setLevel(level);
        check(view.restoreState(saved) && view.puzzle().shape() == twisty::Shape::Cube3
                  && QSettings().value(QStringLiteral("twisty/shape")).toInt() == int(twisty::Shape::Cube5),
              "twisty: restoring a cube preserves the last chosen shape");
    }
    {
        ChessView view;
        view.m_actions.last()->trigger();
        check(ChessView().m_level == chess::Level::Hard, "chess remembers Hard");
        QByteArray blob;
        QDataStream out(&blob, QIODevice::WriteOnly);
        out << quint32(1) << qint32(1) << qint32(9);
        for (int i = 0; i < 8; ++i) {
            const int row = i % 2 == 0 ? 7 : 0;
            const int knightRow = row == 7 ? 5 : 2;
            if (i % 4 < 2)
                out << qint8(row) << qint8(6) << qint8(knightRow) << qint8(5) << qint8(0);
            else
                out << qint8(knightRow) << qint8(5) << qint8(row) << qint8(6) << qint8(0);
        }
        out << qint8(6) << qint8(4) << qint8(4) << qint8(4) << qint8(0);
        check(!view.restoreState(blob), "chess refuses play after repetition");
        view.m_human = chess::Colour::Black;
        view.advance();
        const auto generation = view.m_generation;
        view.activate();
        check(view.m_generation != generation, "chess replaces the pending search");
        view.deactivate();
    }
    {
        DraughtsView view;
        view.m_levelGroup->actions().last()->trigger();
        check(DraughtsView().m_level == DraughtsLevel::Hard, "draughts remembers Hard");
        view.m_selected = Square { 5, 0 };
        clickAt(&view, QPointF(1, 1), Qt::LeftButton);
        check(!view.m_selected, "frame click lowers the piece");
        view.m_human = Side::White;
        view.advance();
        const auto generation = view.m_generation;
        view.activate();
        check(view.m_generation != generation, "draughts replaces the pending search");
        view.deactivate();
    }
    {
        ReversiView view;
        view.m_actions.last()->trigger();
        check(!ReversiView().m_showHints, "reversi remembers hidden dots");
        view.m_history.push_back({ view.m_board, view.m_toMove, view.m_lastMove });
        view.m_passNotice = QStringLiteral("pass");
        view.undo();
        check(view.m_passNotice.isEmpty(), "undo drops the pass notice");
        view.showHint();
        view.afterPass(view.m_generation);
        check(!view.m_hint.sentence().isEmpty(), "late pass preserves the hint");
        view.m_toMove = Player::White;
        view.m_levelGroup->actions().last()->trigger();
        check(view.m_thinking, "level change resumes a passed turn");
        check(ReversiView().m_difficulty == Difficulty::Hard, "reversi remembers Hard");
        view.advance();
        const auto generation = view.m_generation;
        view.activate();
        check(view.m_generation != generation, "reversi replaces the pending search");
        view.deactivate();
    }
    {
        SeaBattleView view;
        view.resize(1200, 800);
        view.m_rng.seed(42);
        std::mt19937 rng(42);
        const auto fleet = seabattle::randomFleet(rng);
        view.newGame();
        const auto& actual = view.m_game.waters(0).fleet();
        check(std::equal(actual.begin(), actual.end(), fleet.begin(), [](const auto& a, const auto& b) {
            return a.row == b.row && a.col == b.col && a.across == b.across;
        }), "first fleet belongs to the player");
        doubleClickAt(&view, view.layout().startButton.center());
        check(view.m_game.log().empty(), "starting twice fires no shot");
        const auto mode = view.m_salvoChosen;
        view.m_salvoGroup->actions().at(int(!mode))->trigger();
        view.m_salvoGroup->actions().at(int(mode))->trigger();
        check(view.m_note.isEmpty(), "returning to battle mode clears the note");
        const auto level = effects::level();
        effects::setLevel(effects::Level::Off);
        view.m_ripple = 1.0;
        view.afterShot({ 0, { 0, 0 }, seabattle::Outcome::Hit, 0 });
        check(view.m_ripple == 0.0, "hits flash with effects off");
        effects::setLevel(level);
        const int generation = view.m_announcementGeneration;
        view.newGame();
        check(view.m_announcementGeneration != generation, "new placement cancels the result");
    }
    {
        NoughtsView view;
        view.m_starter = noughts::Mark::Nought;
        view.place(0);
        check(!view.m_undoAction->isEnabled(), "computer opening cannot be undone");
        const QByteArray blob = view.saveState();
        check(view.restoreState(blob) && !view.restoreState(blob + 'x'), "trailing bytes refused");
        view.m_finished = true;
        finishDoubleClickAt(&view, QPointF(5, 5));
        check(view.m_finished, "second press keeps the result");
        view.m_finished = true;
        QKeyEvent held(QEvent::KeyPress, Qt::Key_Space, Qt::NoModifier, QString(), true);
        QApplication::sendEvent(&view, &held);
        check(view.m_finished, "held space keeps the result");
    }
    {
        QSettings().setValue(QStringLiteral("twenty48/size"), QStringLiteral("bad"));
        Twenty48View view;
        check(view.gridSize() == 4, "invalid size uses classic board");
        view.m_board.restore(3, { 2, 2, 8, 8, 16, 32, 4, 8, 16 }, 0, false);
        view.push(Twenty48Board::Direction::Left);
        check(view.m_finished && view.m_setBest, "2048: the last push sets a record and ends the game");
        const int generation = view.m_announcementGeneration;
        view.undo();
        check(!view.m_setBest, "undo below record drops the claim");
        check(view.m_announcementGeneration != generation, "undo cancels stuck box");
        const int before = view.m_announcementGeneration;
        view.newGame();
        check(view.m_announcementGeneration != before, "new game cancels stuck box");
    }
}

int main(int argc, char* argv[])
{
    // Unbuffered, so a crash leaves every line before it in the log. Piped to
    // ctest, stdout is otherwise held in blocks, and a segfault loses the block
    // that names the check it died in.
    std::setvbuf(stdout, nullptr, _IONBF, 0);

    // As the game does, so --bench times what a player sees.
    keepLargeGlyphs();
    QApplication app(argc, argv);

    // A test-only settings identity, so running the suite never touches the
    // player's real best scores.
    //
    // One store per RUN (GHUB-0342, tests-32). A fixed name was shared by two
    // runs at once (build/ and build-asan/) and kept whatever the last run left,
    // so a check could read a key the other run wrote. The organisation carries
    // the process id, which separates the registry keys Windows uses; where the
    // store is a file the folder is a scratch one, removed when main returns.
    QCoreApplication::setOrganizationName(
        QStringLiteral("GamesHubTest-%1").arg(QCoreApplication::applicationPid()));
    QCoreApplication::setApplicationName(QStringLiteral("GamesSelfTest"));
    QTemporaryDir settingsDir;
    if (settingsDir.isValid())
        QSettings::setPath(QSettings::NativeFormat, QSettings::UserScope, settingsDir.path());


    // `--bench` runs the frame-cost figures alone. The rest of this suite takes
    // half a minute, and a painting change wants the numbers taken twice — so
    // without this the measurement costs more than the change it is judging,
    // and stops being taken.
    for (int i = 1; i < argc; ++i) {
        // `--write-saves` regenerates the committed corpus of old saves. It is
        // never run to make the check pass -- that is the failure the corpus
        // exists to report. See savesFromOlderBuildsStillLoad.
        if (std::strcmp(argv[i], "--write-saves") == 0)
            return writeSaveCorpus();
        // `--expect-no-fonts` is how ctest runs the suite as the Windows
        // runner does (GHUB-0461). A fontconfig that hands over a typeface
        // after all would make this a second ordinary run.
        if (std::strcmp(argv[i], "--expect-no-fonts") == 0) {
            const double width = letterWidthPerEm(QApplication::font());
            std::printf("      no fonts asked for: a letter is %.2f em wide\n", width);
            check(width >= kStubLetterWidth, "fonts: a run asked to have none has none");
        }
        // `--expect-dejavu` runs the suite in Linux CI's typeface (GHUB-0466).
        // A fontconfig that fell back to another face would make this a
        // second ordinary run.
        if (std::strcmp(argv[i], "--expect-dejavu") == 0) {
            const QString family = QFontInfo(QApplication::font()).family();
            std::printf("      DejaVu asked for: got %s\n", qPrintable(family));
            check(family == QLatin1String("DejaVu Sans"), "fonts: a run asked for DejaVu Sans has it");
        }
        if (std::strcmp(argv[i], "--bench") == 0) {
            frameCost();
            frameCost4K();
            deactivatedGameAsksForNoRepaints();
            std::printf("\n%s\n", g_failures == 0 ? "Bench complete." : "FAILURES PRESENT.");
            return g_failures == 0 ? 0 : 1;
        }
        // `--fuzz [rounds]` runs the saved-game parsers alone. A sanitizer
        // build is several times slower than this one, and the rest of the
        // suite has nothing to do with parsing — so without this the ASan run
        // costs minutes and stops being taken, which is the state GHUB-0052
        // was filed about.
        if (std::strcmp(argv[i], "--fuzz") == 0) {
            int rounds = 400;
            if (i + 1 < argc) {
                const int asked = std::atoi(argv[i + 1]);
                if (asked > 0)
                    rounds = asked;
            }
            fuzzSavedGames(rounds);
            std::printf("\n%s\n", g_failures == 0 ? "Fuzz complete." : "FAILURES PRESENT.");
            return g_failures == 0 ? 0 : 1;
        }
    }

    // ---- legibilityDefaultsOff (INV-5) ----
    //
    // MUST BE THE FIRST BLOCK IN main(), before any GameView is constructed.
    // Legibility is a singleton whose private constructor reads QSettings once,
    // at first use, and every GameView constructor connects to it — so
    // constructing any game instantiates it. A block that clears the key
    // afterwards is asserting whatever the store happened to hold at process
    // start, which is not the default and is not under this block's control.
    //
    // The clear is not redundant with the suite's own scope: Scores::clear()
    // calls QSettings::clear(), which wipes the WHOLE store rather than just
    // the scores, so what a previous run left here depends on which block ran
    // last. Clearing makes this block say the same thing every time.
    {
        QSettings settings;
        settings.remove(QStringLiteral("display/legibility"));
        settings.sync();
        check(!Legibility::instance().enabled(),
              "legibility: with no stored value the switch is off");
    }

    // ---- effectsDefaultFull (GHUB-0418) ----
    //
    // Here for the same reason as the block above: the level is read from the
    // store once, at first use, and a running game reads it every frame.
    {
        QSettings settings;
        settings.remove(QStringLiteral("display/effects"));
        settings.sync();
        check(effects::level() == effects::Level::Full,
              "effects: with no stored value the games keep their full effects");
    }

    escapeCancelsBeforeLeavingTheGame();

    // ---- legibilityPersists (INV-1) ----
    //
    // A freshly constructed QSettings reads the backing store rather than the
    // singleton's cache, and it is the same check on both platforms —
    // QFile::exists(QSettings().fileName()) is false on Windows however well
    // saving works. Both sides name the literal key, which is what makes this
    // the one block that can see the key being renamed in a later release.
    // Both halves assert contains() as well as the value. Without it the "off"
    // half is satisfied by the key being ABSENT — QVariant().toBool() is false
    // — so a setEnabled() that wrote nothing at all would pass it.
    {
        Legibility::instance().setEnabled(true);
        const QSettings afterOn;
        check(afterOn.contains(QStringLiteral("display/legibility"))
                  && afterOn.value(QStringLiteral("display/legibility")).toBool(),
              "legibility: turning the switch on reaches the settings store");

        Legibility::instance().setEnabled(false);
        const QSettings afterOff;
        check(afterOff.contains(QStringLiteral("display/legibility"))
                  && !afterOff.value(QStringLiteral("display/legibility")).toBool(),
              "legibility: and turning it off again does too");
    }

    // ---- effectsPersistAndOffStillsTheScreen (GHUB-0418) ----
    //
    // Each level is read back through a fresh QSettings, as legibilityPersists
    // does, and then through the helper every game asks.
    {
        const auto stored = [] {
            return QSettings().value(QStringLiteral("display/effects")).toString();
        };

        effects::setLevel(effects::Level::Off);
        check(stored() == QStringLiteral("off"), "effects: Off reaches the settings store");
        check(effects::shake(5.0) == 0.0, "effects: Off does not move the picture at all");
        check(effects::particles(22) == 0, "effects: Off throws no bursts");
        check(effects::flash(1.0) > 0.0 && effects::flash(1.0) < 1.0,
              "effects: Off keeps a fainter flash, so a hit is still seen");
        check(effects::motion(1.0) == 0.0, "effects: Off makes no squash, lean, freeze or streak (GHUB-0422)");

        effects::setLevel(effects::Level::Gentle);
        check(stored() == QStringLiteral("gentle"), "effects: Gentle reaches the settings store");
        check(effects::shake(5.0) > 0.0 && effects::shake(5.0) < 5.0, "effects: Gentle shakes less");
        check(effects::particles(22) > 0 && effects::particles(22) < 22 && effects::particles(1) == 1,
              "effects: Gentle throws fewer, and never rounds a burst away");
        check(effects::flash(1.0) > effects::flash(0.0) && effects::flash(1.0) < 1.0,
              "effects: Gentle flashes more softly");
        check(effects::motion(1.0) > 0.0 && effects::motion(1.0) < 1.0, "effects: Gentle moves the picture less");

        effects::setLevel(effects::Level::Full);
        check(stored() == QStringLiteral("full"), "effects: Full reaches the settings store");
        check(effects::shake(5.0) == 5.0 && effects::particles(22) == 22 && effects::flash(1.0) == 1.0
                  && effects::motion(1.0) == 1.0,
              "effects: Full is each game's own look, unchanged");
    }

    // ---- legibilityReachesBackgroundGames (INV-2) ----
    //
    // Counter deltas, not absolute counts: setEnabled() is a no-op when
    // unchanged, so a bare setEnabled(true) after an earlier block may emit
    // nothing. Drive the switch to a known state first, then move it.
    {
        LegibilityProbe onScreen;
        LegibilityProbe inBackground;
        onScreen.show();

        Legibility::instance().setEnabled(false);
        const int seenOnScreen = onScreen.calls;
        const int seenInBackground = inBackground.calls;

        Legibility::instance().setEnabled(true);
        check(onScreen.calls == seenOnScreen + 1,
              "legibility: the visible game is told exactly once");
        check(inBackground.calls == seenInBackground + 1,
              "legibility: so is a game that is built but not on screen");
        check(onScreen.last && inBackground.last,
              "legibility: and both are told which way it went");

        Legibility::instance().setEnabled(false);
    }

    // ---- twenty48InkIsReadable (INV-7) ----
    //
    // The switch is not consulted: 2048's ink is fixed for everyone, because a
    // tile nobody can read is a defect rather than a preference. The trailing
    // 4096 is tileColour()'s default: arm, which a loop over the enumerated
    // cases alone never reaches.
    {
        bool readable = true;
        for (int value : { 2, 4, 8, 16, 32, 64, 128, 256, 512, 1024, 2048, 4096 }) {
            const double ratio = contrastRatio(inkFor(value), tileColour(value));
            if (ratio < 3.0) {
                std::printf("      2048 tile %d has ink at only %.2f:1\n", value, ratio);
                readable = false;
            }
        }
        check(readable, "2048: every tile's ink clears 3:1 against its own colour");
    }

    // ---- canastaSaveFromBeforeTheFreezeBudget (GHUB-0149) ----
    //
    // The seats' per-hand freeze budget joined the save blob, which moved the
    // version. A save written by the build before it must still load: the
    // version leads the blob, and an older one simply predates a tail this
    // build knows about. Getting that wrong loses every game in progress on
    // the machine, silently, at the moment the player reopens one.
    //
    // The old blob is built from a current one rather than pasted in as bytes:
    // a literal would fix the engine's own tail count too, and that moves for
    // reasons this check is not about.
    {
        CanastaView canasta;
        canasta.resize(1000, 740);
        canasta.show();
        pump(40);
        canasta.deactivate();

        const QByteArray now = canasta.saveState();
        check(!now.isEmpty(), "canasta: a dealt game has a save to start from");

        // Two qint32 per seat is what the budget appended, and the keyboard
        // cursor's two bytes came after it (GHUB-0168). Drop both, and the two
        // counts the current format puts after the version (GHUB-0283), and
        // write version 9: exactly what the build before the budget wrote,
        // while the engine has eight tails.
        const int tail = int(sizeof(qint32)) * 2 * canasta::kSeats + 2;
        QByteArray older = now.left(now.size() - tail);
        check(older.size() > 12, "canasta: and it is longer than the tail this build adds");
        older = older.mid(12);
        {
            QByteArray head;
            QDataStream(&head, QIODevice::WriteOnly) << quint32(9);
            older.prepend(head);
        }

        CanastaView resumed;
        check(resumed.restoreState(older),
              "canasta: a save from the build before the freeze budget still loads");
        check(!resumed.saveState().isEmpty(),
              "canasta: and what it loaded is a game it can save again");
        resumed.deactivate();
    }

    // ---- canastaToolbarSurvivesTranslation (GHUB-0154) ----
    //
    // restoreState used to sync the toolbar by comparing QAction::text()
    // against untranslated literals. Those labels are what the player reads,
    // so the Qt standard asks for tr() around them -- and adding it would have
    // broken every one of those comparisons silently, leaving the toolbar
    // claiming a rule set, a target and a level the resumed game is not
    // playing. It reads objectName() now, which nothing translates.
    //
    // Two halves make this bite. Every label is replaced before the restore,
    // so nothing here can pass on the text. And the settings are set to the
    // OPPOSITE of what the save holds first, so the resumed toolbar comes up
    // wrong and the restore is what has to correct it -- otherwise a toolbar
    // that was already right by default would pass having synced nothing.
    {
        const QString houseKey = QStringLiteral("canasta/useHouse");
        const QString targetKey = QStringLiteral("canasta/target");
        const QString levelKey = QStringLiteral("canasta/level");
        const QVariant hadHouse = QSettings().value(houseKey);
        const QVariant hadTarget = QSettings().value(targetKey);
        const QVariant hadLevel = QSettings().value(levelKey);

        const auto named = [](const QList<QAction*>& actions, const QString& name) -> QAction* {
            for (QAction* a : actions)
                if (a->objectName() == name)
                    return a;
            return nullptr;
        };

        QByteArray saved;
        {
            CanastaView source;
            source.resize(1000, 740);
            source.show();
            pump(40);

            const QList<QAction*> actions = source.gameActions();
            QAction* house = named(actions, QStringLiteral("canasta-ruleset-house"));
            QAction* target = named(actions, QStringLiteral("canasta-target-2000"));
            QAction* level = named(actions, QStringLiteral("canasta-level-3"));
            check(house != nullptr && target != nullptr && level != nullptr,
                  "canasta: every toolbar choice the restore syncs carries an object name");
            if (house != nullptr)
                house->trigger();
            if (target != nullptr)
                target->trigger();
            if (level != nullptr)
                level->trigger();
            pump(10);
            saved = source.saveState();
            source.deactivate();
        }
        check(!saved.isEmpty(), "canasta: and a game set up that way has a save");

        {
            QSettings opposite;
            opposite.setValue(houseKey, false);
            opposite.setValue(targetKey, 3000);
            opposite.setValue(levelKey, int(canasta::Level::Easy));
        }
        {
            CanastaView resumed;
            resumed.resize(1000, 740);
            const QList<QAction*> actions = resumed.gameActions();
            const QAction* classic = named(actions, QStringLiteral("canasta-ruleset-classic"));
            check(classic != nullptr && classic->isChecked(),
                  "canasta: a fresh table comes up on the settings, not on the save");

            // Every label a translator would touch, gone.
            for (QAction* a : actions)
                a->setText(QStringLiteral("translated"));

            check(resumed.restoreState(saved),
                  "canasta: and the save still loads with every label translated away");

            const QAction* house = named(actions, QStringLiteral("canasta-ruleset-house"));
            const QAction* target = named(actions, QStringLiteral("canasta-target-2000"));
            const QAction* level = named(actions, QStringLiteral("canasta-level-3"));
            check(house != nullptr && house->isChecked(),
                  "canasta: the toolbar shows the House rules the resumed game is playing");
            check(classic != nullptr && !classic->isChecked(),
                  "canasta: and no longer shows Classic beside it");
            check(target != nullptr && target->isChecked(),
                  "canasta: and the target it is playing to");
            check(level != nullptr && level->isChecked(),
                  "canasta: and the level it is playing at");
            resumed.deactivate();
        }

        {
            QSettings back;
            const auto put = [&back](const QString& key, const QVariant& had) {
                if (had.isValid())
                    back.setValue(key, had);
                else
                    back.remove(key);
            };
            put(houseKey, hadHouse);
            put(targetKey, hadTarget);
            put(levelKey, hadLevel);
        }
    }

    // ---- canastaLegibleMelds (GHUB-0017 INV-3, in Canasta's own numbers) ----
    //
    // The mechanism's spec withdrew INV-3 and INV-6 to whichever per-game pass
    // landed first (§ 9), to be restated against that game's layout. This is
    // that pass. Canasta draws melds at kMeldScale, and at every window size it
    // could previously reach that put a melded card under
    // CardArt::kFaceMinWidth — the shared art then draws the corner index alone
    // and a meld becomes a column of slivers.
    //
    // The switch-OFF half is what stops this block being vacuously green. It
    // asserts the defect is still there with the switch off, so a build that had
    // quietly stopped consulting the switch fails here instead of passing twice.
    {
        CanastaView canasta;

        Legibility::instance().setEnabled(false);
        canasta.resize(canasta.minimumSize());
        check(canasta.smallestFaceWidth() < CardArt::kFaceMinWidth,
              "canasta: with the switch off a meld at the smallest window is "
              "still faceless — the defect the switch exists to fix");

        Legibility::instance().setEnabled(true);
        // Ask for a window smaller than the raised minimum. Qt clamps back up to
        // it, which is the half that proves the minimum moved rather than that
        // the test happened to leave the widget large.
        canasta.resize(400, 300);
        check(canasta.smallestFaceWidth() >= CardArt::kFaceMinWidth,
              "canasta: with the switch on a meld shows a face even when the "
              "window is driven below the minimum");
        // And the table has room for that card rather than cardWidth()'s floor
        // having lifted it. Without this the block passes on a build where only
        // the floor moved — measured, it did — and a floored card overflows the
        // table instead of reading better.
        check(canasta.cardsFitTable(),
              "canasta: and the raised minimum gives the table room for it, "
              "rather than the floor clamping a card that does not fit");

        // And at every shape the window can actually take, not only at the
        // minimum. tableRect() insets by 2.2% of the SHORTER side, so a window
        // made taller than it is wide starts insetting the WIDTH by a bigger
        // figure -- the table loses width as the window grows. The check above
        // asks at the minimum alone, where the shorter side is the height, and
        // is blind to it. 900x1000 is the shape the README promises fits beside
        // your work, and the card clamped there. GHUB-0153.
        for (const QSize& shape : { QSize(900, 656), QSize(900, 1000), QSize(900, 1400),
                                    QSize(960, 1000), QSize(1200, 1600), QSize(1600, 700) }) {
            canasta.resize(shape);
            check(canasta.cardsFitTable(),
                  qPrintable(QStringLiteral("canasta: the table has room for a legible card "
                                            "at %1x%2, not just at the minimum")
                                 .arg(shape.width())
                                 .arg(shape.height())));
        }
        canasta.resize(400, 300);

        Legibility::instance().setEnabled(false);
    }

    // ---- canastaStackFitsItsBand (GHUB-0096)
    //
    // The house rule takes a finished canasta out of the meld row, squares it up
    // and lays it on the team's red threes, each one turned ninety degrees from
    // the one below. Two ways that goes wrong, and neither shows in a game that
    // has not made four canastas yet.
    //
    // A canasta is drawn off the end of the band, onto the centre row or under
    // the side seats' fans. What has to fit is not the card but its whole
    // footprint -- the ring is drawn outside the card and the badge is drawn
    // wider than it -- which is what canastaStackExtent is for, and asserting
    // the card alone is how the right-hand end came to hang over the edge.
    //
    // Or the slide is too small and the badges land on one another, at which
    // point the stack cannot be read at all. That one was real: measured on
    // screen at 1.34 cards of slide, a four-canasta stack was unreadable, and
    // the badge is what NAMES a canasta at this size, because the shared card
    // art draws the corner index alone below CardArt::kFaceMinWidth.
    //
    // Walked rather than played: canastaStackRect takes the count, so a stack of
    // any depth is checkable without playing one into existence.
    {
        for (const bool legible : { false, true }) {
            Legibility::instance().setEnabled(legible);
            CanastaView canasta;
            canasta.resize(canasta.minimumSize());
            const QString where = legible ? QStringLiteral("large play")
                                          : QStringLiteral("normal play");
            // The room one canasta reserves for its badge. The layout's own
            // figure, so this asserts what the code does rather than what this
            // machine's fonts happen to measure -- `windows-2022` under the
            // offscreen platform has no font environment at all.
            const double clear = canasta.smallestFaceWidth() * 1.70;

            for (int team = 0; team < canasta::kTeams; ++team) {
                const QRectF band = canasta.bandFor(team);
                // Eight is past anything a hand produces, and that is the point
                // of asking: the far end is where a layout stops fitting.
                int readable = 0;
                for (int count = 1; count <= 8; ++count) {
                    bool spaced = true;
                    QRectF previous;
                    for (int i = 0; i < count; ++i) {
                        const QRectF box = canasta.canastaStackRect(team, i, count);
                        check(band.contains(canasta.canastaStackExtent(team, i, count)),
                              qPrintable(QStringLiteral("canasta: canasta %1 of %2 keeps its ring "
                                                        "and badge inside the band (%3)")
                                             .arg(i + 1).arg(count).arg(where)));
                        // Across, then upright, then across. The alternation is
                        // the whole point of the house rule: it lets the stack
                        // be counted without reading a single index.
                        const bool across = i % 2 == 0;
                        check(across == (box.width() > box.height()),
                              qPrintable(QStringLiteral("canasta: canasta %1 lies %2, alternating "
                                                        "with the one below it (%3)")
                                             .arg(i + 1)
                                             .arg(across ? QStringLiteral("across")
                                                         : QStringLiteral("upright"))
                                             .arg(where)));
                        if (i > 0 && previous.right() - box.right() < clear)
                            spaced = false;
                        previous = box;
                    }
                    if (spaced)
                        readable = count;
                }
                // How deep a stack keeps every badge clear. It moves with the
                // window and with the band's share of it, so it is REPORTED --
                // and what is asserted is the floor the layout promises. Past
                // it the slide narrows on purpose: crowded badges are a far
                // cheaper failure than a canasta drawn off the table, and the
                // containment check above is what holds that line.
                std::printf("      canasta stack: %d canastas keep their badges clear, %s, %s\n",
                            readable, team == 0 ? "your side" : "theirs",
                            qPrintable(where));
                check(readable >= 4,
                      qPrintable(QStringLiteral("canasta: at least four canastas stack with every "
                                                "badge readable (%1)").arg(where)));
            }
        }
        Legibility::instance().setEnabled(false);
    }

    // ---- canastaLegibilityReverses (GHUB-0017 INV-6, in Canasta's own numbers)
    //
    // The second withdrawn invariant. The switch raises the minimum size, so Qt
    // clamps the window larger — and HubWindow::rememberPage() writes that
    // enlarged geometry over the stored one on the next page change. Turning the
    // switch off therefore has to put back BOTH the minimum and the size, or
    // large mode is one-way and the player cannot undo it.
    {
        Legibility::instance().setEnabled(false);
        CanastaView canasta;
        canasta.resize(canasta.minimumSize());
        const QSize wasMinimum = canasta.minimumSize();
        const QSize wasSize = canasta.size();

        Legibility::instance().setEnabled(true);
        check(canasta.minimumSize().width() > wasMinimum.width()
                  && canasta.size().width() > wasSize.width(),
              "canasta: turning the switch on raises the minimum and Qt clamps "
              "the window up to it");

        Legibility::instance().setEnabled(false);
        check(canasta.minimumSize() == wasMinimum && canasta.size() == wasSize,
              "canasta: and turning it off puts the minimum and the window size "
              "back where they were");
    }

    // ---- sudokuLegibilityGrowsMarks (GHUB-0017 §9, Sudoku's per-game pass) --
    //
    // Sudoku's complaint is size and not colour: §2.3 measured the pencil ink at
    // 4.88:1, comfortably past WCAG, while the mark font is a fifth of a cell
    // against a real digit's half. So the pass makes the marks bigger, and the
    // only thing that can stop it is the layout — nine marks share one cell.
    //
    // Both halves matter. The size assertion alone would pass on a build that
    // grew the marks until they ran into each other, and marksFitCell() alone
    // would pass on a build that had quietly stopped consulting the switch,
    // since small marks fit best of all. The switch-OFF reading is what makes
    // the growth assertion falsifiable rather than a statement about one
    // number.
    {
        Legibility::instance().setEnabled(false);
        SudokuView sudoku;
        sudoku.resize(sudoku.minimumSize());

        const double small = sudoku.markPointSize();
        check(sudoku.marksFitCell(),
              "sudoku: with the switch off nine pencil marks fit inside a cell");

        Legibility::instance().setEnabled(true);

        // How tall this font actually draws a digit, because that is what caps
        // the mark and it is a property of the platform rather than of this
        // code. Two attempts at an absolute growth number failed on Windows CI
        // — half again, then 1.15 — so the third asks the font first and only
        // claims growth where growth is arithmetically available.
        QFont em = sudoku.font();
        em.setPointSizeF(100.0);
        em.setBold(true);
        const double inkPerEm =
            QFontMetricsF(em).tightBoundingRect(QStringLiteral("0123456789")).height()
            / (100.0 * 4.0 / 3.0);
        std::printf("      sudoku: this font draws digits at %.3f of an em; the mark solved "
                    "to %.2fpt against %.2fpt normal\n",
                    inkPerEm, sudoku.markPointSize(), small);

        // A mark may fill kMarkInkShare (0.85) of a cell third, and a cell
        // third is a third of the cell, so the largest legal ratio is
        // 0.85/3 ÷ (inkPerEm × 4/3) = 0.2125 / inkPerEm. Every desktop UI font
        // measured lands well inside this: 0.685 here, Segoe UI 0.728, Arial
        // 0.731, Tahoma 0.760 on the owner's Windows box. A font at 0.92 or
        // above genuinely has no room to grow, and saying so is the honest
        // answer rather than a failure — but it must be SAID, not skipped in
        // silence, or an environment where the feature does nothing looks
        // exactly like one where it works.
        const double headroom = inkPerEm > 0.0 ? (0.2125 / inkPerEm) / 0.20 : 0.0;
        if (headroom >= 1.15)
            check(sudoku.markPointSize() > small * 1.15,
                  "sudoku: the switch grows a pencil mark by a real amount, at the "
                  "smallest window the game allows");
        else
            std::printf("      sudoku: growth not asserted — this font's digits leave only "
                        "%.2fx of room, so the largest legal mark is barely the normal one\n",
                        headroom);
        check(sudoku.marksFitCell(),
              "sudoku: and the grown mark's ink still clears its third of the "
              "cell, so nine of them do not run into each other");
        // The assertion that actually has teeth now the size is solved rather
        // than tuned: it is as large as it can be, not merely legal. A timid
        // solve passes both checks above and fails this one.
        check(!sudoku.marksFitAt(sudoku.markPointSize() * 1.12),
              "sudoku: and it is as large as it fits — a step bigger would not");

        Legibility::instance().setEnabled(false);
    }

    // ---- sudokuLegibilityReverses (GHUB-0017 INV-6, in Sudoku's numbers) ----
    //
    // INV-6 was withdrawn from the mechanism spec as vacuously true — nothing
    // adapted, so nothing could fail to be restored. Canasta's pass carried it
    // as a size and minimum-size claim. Sudoku changes no geometry at all, so
    // here it is what it was originally written as: two renders that must match
    // exactly, with a third in between that must not.
    //
    // The board has to be carrying pencil marks or all three renders are
    // identical and the block is green without having looked at anything. A
    // sweep of the whole grid is what guarantees that — most cells are clues
    // and refuse the mark, and which ones is decided by a freshly generated
    // puzzle.
    // GHUB-0223, owner's call 2026-11-04: Sudoku plays with the mouse alone.
    // Click a square, then a key of the digit row under the grid.
    {
        Legibility::instance().setEnabled(false);
        for (const QSize size : { QSize(560, 600), QSize(340, 380), QSize(900, 500) }) {
            SudokuView sudoku;
            sudoku.resize(size);
            const QString at = QStringLiteral(" at %1x%2").arg(size.width()).arg(size.height());
            int row = -1;
            int col = -1;
            for (int r = 0; r < 9 && row < 0; ++r)
                for (int c = 0; c < 9 && row < 0; ++c)
                    if (!sudoku.isClueAt(r, c)) {
                        row = r;
                        col = c;
                    }
            const QRectF widget(sudoku.rect());
            bool keysFit = true;
            for (int d = 0; d <= 9; ++d) {
                const QRectF key = sudoku.padKeyRect(d);
                if (key.isEmpty() || !widget.contains(key)
                    || key.top() <= sudoku.cellRect(8, 0).bottom())
                    keysFit = false;
            }
            check(keysFit, ("sudoku: every key of the digit row sits below the grid"
                            + at).toUtf8().constData());
            clickAt(&sudoku, sudoku.cellRect(row, col).center(), Qt::LeftButton);
            clickAt(&sudoku, sudoku.padKeyRect(5).center(), Qt::LeftButton);
            check(sudoku.valueAt(row, col) == 5,
                  ("sudoku: a click on 5 writes 5 in the chosen square" + at).toUtf8().constData());
            clickAt(&sudoku, sudoku.padKeyRect(0).center(), Qt::LeftButton);
            check(sudoku.valueAt(row, col) == 0,
                  ("sudoku: and Erase empties it" + at).toUtf8().constData());
        }
    }
    {
        Legibility::instance().setEnabled(false);
        SudokuView sudoku;
        sudoku.resize(560, 600);

        for (QAction* action : sudoku.gameActions())
            if (action->text() == QStringLiteral("Pencil"))
                action->setChecked(true);
        for (int row = 0; row < 9; ++row) {
            for (int col = 0; col < 9; ++col) {
                pressKey(&sudoku, Qt::Key_5);
                pressKey(&sudoku, Qt::Key_Right);
            }
            for (int col = 0; col < 9; ++col)
                pressKey(&sudoku, Qt::Key_Left);
            pressKey(&sudoku, Qt::Key_Down);
        }

        const QImage before = renderOf(&sudoku);
        Legibility::instance().setEnabled(true);
        check(renderOf(&sudoku) != before,
              "sudoku: the switch actually changes what is painted");

        Legibility::instance().setEnabled(false);
        check(renderOf(&sudoku) == before,
              "sudoku: and turning it off puts the board back pixel for pixel");
    }

    // ---- everyGameAnswersTheSwitch (GHUB-0017, the umbrella's own claim) ----
    //
    // GHUB-0017 says the hub owns one switch "every game reads". For most of
    // this item's life that was false of twelve of the fourteen, and nothing
    // said so: the mechanism's own blocks prove the SIGNAL arrives, which a
    // game is free to receive and ignore. This asks the only question that
    // settles it — does the picture change — of every game the hub can open,
    // so a fifteenth game added without a pass reddens here rather than
    // shipping silently.
    //
    // Each game is deactivated first. Snake's timer, Pinball's ball and
    // Hearts' opponents would otherwise redraw between the two renders, and a
    // difference that came from a moving ball proves nothing about the switch.
    // A game that still moves after deactivate() is left out of the picture
    // comparison — a difference that came from motion proves nothing — AND
    // fails the stop-on-leave assertion below, because GameView::deactivate()
    // promises it stopped.
    //
    // Measured at each game's OWN minimum size, which is where a pass bites
    // hardest — Canasta's whole pass is a raised minimum, and at a comfortable
    // window it changes nothing at all. Run at 960x940 first, this block
    // reported Canasta as ignoring the switch, which was the block being
    // wrong rather than Canasta.
    //
    // Sudoku is the one exclusion and it is named rather than filtered out by
    // a rule. Its pass grows PENCIL MARKS, and a freshly generated board has
    // none — so all three renders are identical and no window size changes
    // that. Its own block above puts a mark in every cell it will take before
    // asserting, which is the only way to ask this question of Sudoku.
    {
        Legibility::instance().setEnabled(false);
        HubWindow probe;
        QStringList silent;
        QStringList notRestored;
        QStringList restless;
        QStringList mute;
        int measured = 0;

        for (const QString& name : probe.gameNames()) {
            HubWindow one;
            one.openGameNamed(name);
            one.show();
            drain();
            one.resize(one.minimumSizeHint());
            drain();

            GameView* view = one.findChild<GameView*>();
            if (view == nullptr) {
                restless << name + QStringLiteral(" (no view)");
                continue;
            }
            // Let the game SETTLE before freezing it, and the distinction is
            // the whole reason this loop exists. deactivate() stops a timer
            // where it stands, which makes a board static without making it
            // finished: Canasta's opening deal freezes with cards still in
            // the air, and CanastaView::applyLegibility deliberately LANDS
            // them (Flight::to is a point captured at launch, so a card must
            // not be left to arrive at a destination that has moved). That
            // landing is correct and cannot be undone, so a board frozen
            // mid-deal fails a reversibility check for a reason that is not a
            // defect.
            //
            // It passed locally every time and failed on BOTH CI legs, which
            // is the signature of a race rather than a bug: this machine
            // finishes the deal before this point and a loaded runner does not.
            //
            // Asked of the game rather than guessed from pixels. A staggered
            // deal has lulls — every remaining card still counting down its
            // delay — so two matching renders do NOT mean settled, and the
            // probe below would clear a board that is merely pausing.
            int settling = 0;
            for (; settling < 80 && view->hasPendingAnimation(); ++settling)
                pump(50);
            // Still dealing after four seconds: comparing an unsettled board would
            // blame the switch for a card in flight, so say so and leave it out
            // (GHUB-0342, tests-31).
            if (view->hasPendingAnimation()) {
                std::printf("SKIP  %s: still animating after %d ms, not compared\n", qPrintable(name),
                            settling * 50);
                continue;
            }
            if (settling > 0)
                std::printf("      %s settled after %d ms of dealing\n",
                            qPrintable(name), settling * 50);

            view->deactivate();
            pump(20);

            // Three renders spread over time, not two. Pinball's ball can sit
            // between two physics ticks and give two identical renders while
            // still moving — which then shows up as a game that "did not go
            // back", blaming the switch for a ball that rolled.
            const QImage before = renderOf(view);
            bool still = true;
            for (int attempt = 0; attempt < 2; ++attempt) {
                pump(25);
                still = still && renderOf(view) == before;
            }
            if (!still) {
                restless << name;
                continue;
            }
            // Sudoku sits out the PICTURE comparison only, and it has to be
            // here rather than at the top of the loop: skipping it outright
            // also excused it from the stop-on-leave assertion above, so a
            // timer added to SudokuView would have been guarded by nothing.
            if (name == QStringLiteral("Sudoku"))
                continue;

            ++measured;
            if (view->captionText().isEmpty())
                mute << name;

            Legibility::instance().setEnabled(true);
            pump(20);
            if (renderOf(view) == before)
                silent << name;

            Legibility::instance().setEnabled(false);
            pump(20);
            if (renderOf(view) != before) {
                notRestored << name;
                // The sizes, because "did not go back" on its own sends you
                // looking at the painting when the cause is the geometry.
                std::printf("        %s: view was %dx%d, is now %dx%d, window %dx%d\n",
                            qPrintable(name), before.width(), before.height(),
                            view->width(), view->height(),
                            one.width(), one.height());
            }
        }
        Legibility::instance().setEnabled(false);

        std::printf("      legibility: %d of %d compared off/on (all %d checked for "
                    "stop-on-leave; Sudoku's picture is asserted in its own block)\n",
                    measured, int(probe.gameNames().size()) - 1,
                    int(probe.gameNames().size()));
        if (!restless.isEmpty())
            std::printf("      not measured (still animating after deactivate): %s\n",
                        qPrintable(restless.join(QStringLiteral(", "))));
        if (!mute.isEmpty())
            std::printf("      nothing to say on the surface: %s\n",
                        qPrintable(mute.join(QStringLiteral(", "))));
        if (!silent.isEmpty())
            std::printf("      IGNORED THE SWITCH: %s\n",
                        qPrintable(silent.join(QStringLiteral(", "))));
        if (!notRestored.isEmpty())
            std::printf("      DID NOT GO BACK: %s\n",
                        qPrintable(notRestored.join(QStringLiteral(", "))));

        // Asserted rather than reported: GameView::deactivate() promises that a
        // game with a clock or an animation stops it when the hub leaves, and
        // this block is the only thing that has ever asked. It caught Pinball,
        // which had no override at all and left the ball rolling — and
        // draining — on a table nobody was looking at.
        check(restless.isEmpty(),
              "every game stops moving when the hub leaves it, as deactivate() promises");
        check(measured > 0, "legibility: at least one game held still long enough to measure");
        check(silent.isEmpty(), "legibility: every measured game changes what it paints");
        check(notRestored.isEmpty(),
              "legibility: and every one of them goes back pixel for pixel");
    }

    // ---- theHubHasNamesToReadOut (GHUB-0070, the floor) ----
    //
    // GHUB-0070 argues against itself about whether the games should announce
    // their state, and settles one half outright: naming the tiles and the
    // toolbar is worth doing whatever is decided about the rest. The tiles were
    // named by GHUB-0132; this locks that and covers the toolbar.
    //
    // Only the three DECORATED hub actions are asserted. The rest of the
    // toolbar is a game's own actions, whose plain text ("New Game", "Sort")
    // is already what a screen reader should say -- and whose spoken name Qt
    // takes from that text, so there is nothing to set and nothing that can
    // rot. These three carry an arrow or an emoji instead.
    {
        HubWindow hub;
        auto* bar = hub.findChild<QToolBar*>();
        check(bar != nullptr, "hub: there is a toolbar to name");

        // By OBJECT NAME rather than by sniffing the label for an arrow or an
        // emoji. The first version of this block did sniff, and passed with a
        // button deliberately left unnamed: QStringLiteral("\xf0\x9f\x94\x8a")
        // builds four UTF-16 units rather than the speaker emoji, so nothing
        // ever matched and the loop asserted over an empty set. Naming the
        // three outright means a missing one fails instead of vanishing.
        QStringList unnamed;
        for (const char* id : { "backAction", "soundAction", "legibilityAction" }) {
            auto* action = hub.findChild<QAction*>(QString::fromLatin1(id));
            QWidget* button = (action != nullptr && bar != nullptr)
                                  ? bar->widgetForAction(action)
                                  : nullptr;
            if (button == nullptr || button->accessibleName().isEmpty()
                || button->accessibleDescription().isEmpty())
                unnamed << QString::fromLatin1(id);
        }
        if (!unnamed.isEmpty())
            std::printf("      NOTHING TO READ OUT: %s\n",
                        qPrintable(unnamed.join(QStringLiteral(", "))));
        check(unnamed.isEmpty(), "hub: every decorated toolbar button has a name to read out");

        // The tiles, so GHUB-0132's work cannot be undone silently. Asked of
        // the buttons the grid actually holds rather than of a count, which
        // would go stale the next time a game is added.
        QStringList mute;
        for (QPushButton* tile : hubTiles(&hub)) {
            if (tile->accessibleName().isEmpty() || tile->accessibleDescription().isEmpty())
                mute << tile->accessibleName();
        }
        check(mute.isEmpty(), "hub: and every game tile says what it is");
    }

    // ---- canastaOffersItsRulesInForce (GHUB-0019) ----
    //
    // The House set exists because the owner's family plays its own variant,
    // so which rules are in force is the one thing a player needs to check at
    // the table. What the panel SAYS is the self-test's
    // canastaRulesInForceNamesEveryRule, on the engine's own rulesInForce();
    // what this asks is whether a player can reach it at all.
    //
    // The dialog itself is not opened here and cannot be: it is modal, and a
    // modal dialog in an offscreen test HANGS rather than fails. So the action
    // is checked for, not triggered.
    {
        CanastaView canasta;
        QAction* inForce = nullptr;
        for (QAction* a : canasta.gameActions()) {
            if (a->text().startsWith(QStringLiteral("Rules in force")))
                inForce = a;
        }
        check(inForce != nullptr, "canasta: the toolbar offers Rules in force");
        check(inForce != nullptr && inForce->isEnabled(),
              "canasta: and it can be reached without setting anything up first");
    }

    // ---- canastaHouseGoingOutConcealedIsOrdinary (GHUB-0233) ----
    //
    // The owner's family gives no bonus for going out concealed: it is an
    // ordinary going out (2026-11-11). A profile that has never saved House
    // rules must start that way, and Classic must keep its bonus.
    {
        const QString group = QStringLiteral("canasta/house");
        QSettings().remove(group);
        const canasta::Rules fresh = loadHouse();
        check(fresh.concealedGoingOutBonus == fresh.goingOutBonus,
              "canasta: a fresh House set scores going out concealed as an ordinary going out");
        check(canasta::Rules::classic().concealedGoingOutBonus
                  > canasta::Rules::classic().goingOutBonus,
              "canasta: and Classic keeps its concealed bonus");
        QSettings().setValue(group + QStringLiteral("/concealed"), 300);
        check(loadHouse().concealedGoingOutBonus == 300,
              "canasta: a stored House value still wins over that default");
        QSettings().remove(group);
    }

    // ---- canastaRestoreDefaultsIsTheHouseSet (GHUB-0384 canasta-view-15) ----
    //
    // Restore Defaults in the House dialog reset to Classic, which is not what
    // a fresh profile's House set is. It now asks houseDefaults(), and that has
    // to be exactly what a fresh profile loads.
    {
        const QString group = QStringLiteral("canasta/house");
        QSettings().remove(group);
        const canasta::Rules fresh = loadHouse();
        const canasta::Rules defaults = houseDefaults();
        check(canasta::rulesInForce(defaults) == canasta::rulesInForce(fresh)
                  && defaults.concealedGoingOutBonus == fresh.concealedGoingOutBonus
                  && defaults.name == fresh.name,
              "canasta: the House defaults are what a fresh profile loads");
        check(!canasta::rulesInForce(defaults).isEmpty(),
              "canasta: and they differ from Classic, so Restore Defaults is not a Classic reset");
    }

    // ---- announcementsStopAtThePageYouLeft (GHUB-0179) ----
    //
    // A game that ends on a clock -- Pinball draining, Snake hitting a wall --
    // posts its game-over box on a short delay. A posted single-shot cannot be
    // cancelled, so deactivate() has nothing to stop: leaving the page inside
    // that delay opened the box over whichever game the hub moved to.
    //
    // Nothing here could catch it. The block above asserts that no game is
    // still MOVING when the hub leaves, and a posted single-shot with no
    // running timer passes that. These two blocks are the net -- the first
    // that the guard works, the second that every game goes through it.
    {
        GameView open;
        open.resize(200, 120);
        open.show();
        int arrived = 0;
        open.announceLater(10, [&arrived] { ++arrived; });
        pump(150);
        check(arrived == 1, "an announcement on the page you are still on arrives");

        GameView left;
        left.resize(200, 120);
        left.show();
        int arrivedAfterLeaving = 0;
        left.announceLater(10, [&arrivedAfterLeaving] { ++arrivedAfterLeaving; });
        // What the hub does on its way out: deactivate the view it is leaving,
        // then move the stack off it.
        left.deactivate();
        left.hide();
        pump(150);
        check(arrivedAfterLeaving == 0,
              "an announcement posted before the hub left is dropped, not shown");
    }

    // ---- everyDelayedDialogIsGuarded (GHUB-0179) ----
    //
    // The block above proves announceLater() guards; this proves the games use
    // it. A new game reaching for QTimer::singleShot to open a QMessageBox
    // brings the defect straight back, and no runtime check here can see that:
    // the box only opens on a path that HANGS an offscreen test rather than
    // failing it, which is why the Snake block below stops short of 200 ms.
    //
    // So this reads the source instead. A singleShot whose next few lines open
    // a QMessageBox is the shape being banned; one that reads isVisible() for
    // itself is guarded in place, which is what Hearts does -- it holds its
    // hand-over box for your return rather than dropping it.
    {
        QStringList unguarded;
        int filesScanned = 0;
        QDirIterator it(QStringLiteral(GAMESHUB_SOURCE_DIR "/src"),
                        QStringList{ QStringLiteral("*.cpp") }, QDir::Files,
                        QDirIterator::Subdirectories);
        while (it.hasNext()) {
            const QString path = it.next();
            QFile source(path);
            if (!source.open(QIODevice::ReadOnly | QIODevice::Text))
                continue;
            ++filesScanned;
            const QStringList lines =
                QString::fromUtf8(source.readAll()).split(QLatin1Char('\n'));
            for (int i = 0; i < lines.size(); ++i) {
                if (!lines.at(i).contains(QLatin1String("QTimer::singleShot(")))
                    continue;
                // Far enough to reach a dialog opened at the top of a lambda,
                // short enough not to run on into the next function.
                const QString posted = lines.mid(i, 15).join(QLatin1Char('\n'));
                if (!posted.contains(QLatin1String("QMessageBox")))
                    continue;
                if (posted.contains(QLatin1String("isVisible()")))
                    continue;
                unguarded << QStringLiteral("%1:%2").arg(QFileInfo(path).fileName()).arg(i + 1);
            }
        }
        // A scan that reads nothing passes every assertion it makes, which is
        // the one way this block could go quietly useless.
        check(filesScanned > 10, "the source scan found the tree to read");
        if (!unguarded.isEmpty())
            std::printf("      UNGUARDED: %s\n", qPrintable(unguarded.join(QStringLiteral(", "))));
        check(unguarded.isEmpty(),
              "a delayed dialog goes through announceLater(), never a bare singleShot");
    }

    // ---- gamesStopTheirClocks (GHUB-0073, generalised) ----
    //
    // deactivate() promises that a game with a clock stopped it. The block
    // above can only catch a game that HAPPENS to be moving when the hub
    // leaves, and every clock here except Pinball's is idle on a freshly
    // opened board — so Snake and Hearts kept theirs running through every
    // green run of it. Leaving Snake mid-game drove the snake into a wall;
    // leaving Hearts finished the hand without you.
    //
    // So this starts the game first, then leaves it. **The coming-back half
    // matters as much as the leaving half**: a deactivate() with no resume
    // freezes the game, which is a worse bug than the one it fixes.
    {
        // Each in its own scope, ending stopped. A view left running here keeps
        // its timer alive through everything below — Pinball's physics ticks
        // and repaints on every pump, which turned a 34-second suite into one
        // that had not finished in two minutes.
        {
            // Pressing Right to start used to be an instant game over: the
            // snake was laid out head-LEFT while heading right, so its first
            // step drove into its own neck. Found by GHUB-0066, and this very
            // block is why it survived -- it already pressed Right, and only
            // ever looked at the clock.
            //
            // The pump is deliberately under 200ms. gameOver() opens a modal
            // QMessageBox 200ms after a death, and a modal dialog in an
            // offscreen test does not fail, it HANGS. One step at 130ms is all
            // this needs, and it stops well short of the dialog.
            {
                SnakeView first;
                first.resize(640, 480);
                QString said;
                QObject::connect(&first, &GameView::statusChanged,
                                 [&said](const QString& text) { said = text; });
                first.activate();
                pressKey(&first, Qt::Key_Right);
                // Wait for the first step to show on the board, not for a
                // guessed 190 ms: a negative check on a step that never ran
                // passes over any defect. The wait ends the moment the board
                // changes, so it stays well short of the 200 ms dialog.
                const QImage started = renderOf(&first);
                check(pumpUntil([&] { return renderOf(&first) != started; }, 190),
                      "snake: the first step runs once Right is pressed");
                check(!said.contains(QStringLiteral("Game over")),
                      "snake: pressing Right to start does not run the snake into itself");
                first.deactivate();
            }

            SnakeView snake;
            snake.resize(640, 480);
            snake.activate();
            pressKey(&snake, Qt::Key_Right);
            check(activeTimers(&snake) > 0, "snake: the clock runs once the game has started");
            snake.deactivate();
            check(activeTimers(&snake) == 0, "snake: and stops when the hub leaves the table");
            snake.activate();
            check(activeTimers(&snake) > 0, "snake: and picks up again when you come back");
            snake.deactivate();

            // GHUB-0230: the Pause button and the game must agree.
            QAction* pause = nullptr;
            QAction* fresh = nullptr;
            for (QAction* a : snake.gameActions()) {
                if (a->shortcut() == QKeySequence(Qt::Key_Space))
                    pause = a;
                else if (a->shortcut() == QKeySequence(QKeySequence::New))
                    fresh = a;
            }
            check(pause != nullptr && fresh != nullptr, "snake: has a Pause and a New Game button");
            if (pause != nullptr && fresh != nullptr) {
                snake.activate();
                pause->setChecked(true);
                snake.deactivate();
                snake.activate();
                check(activeTimers(&snake) == 0,
                      "snake: a paused game stays paused when you come back to it");
                fresh->trigger();
                check(!pause->isChecked(), "snake: New Game lifts the pause");
                pressKey(&snake, Qt::Key_Right);
                check(activeTimers(&snake) > 0, "snake: so the new game runs when you start it");
                pause->setChecked(true);
                pressKey(&snake, Qt::Key_Up);
                pause->setChecked(false);
                check(!snake.hasQueuedTurn(),
                      "snake: a key pressed while paused is not saved up for later");
                snake.deactivate();
            }
        }

        // Pinball is the case that was found first, and the one game whose
        // clock is already running before anything is pressed.
        {
            PinballView pinball;
            pinball.resize(640, 700);
            pinball.activate();
            check(activeTimers(&pinball) > 0,
                  "pinball: the table runs as soon as it is on screen");
            pinball.deactivate();
            check(activeTimers(&pinball) == 0, "pinball: and the ball stops when you leave it");
            pinball.activate();
            check(activeTimers(&pinball) > 0, "pinball: and starts again when you return");
            pinball.deactivate();
        }

        // Every game the hub can open, held to the structural rule rather than
        // to whether anything was visibly moving: nothing may still be ticking
        // once the hub has left. This is the net that would have caught Snake
        // and Hearts on the day they were written.
        HubWindow probe;
        QStringList ticking;
        for (const QString& name : probe.gameNames()) {
            HubWindow one;
            one.openGameNamed(name);
            one.show();
            drain();
            GameView* view = one.findChild<GameView*>();
            if (view == nullptr)
                continue;
            view->deactivate();
            drain();
            if (activeTimers(view) > 0)
                ticking << name;
        }
        if (!ticking.isEmpty())
            std::printf("      STILL TICKING AFTER deactivate(): %s\n",
                        qPrintable(ticking.join(QStringLiteral(", "))));
        check(ticking.isEmpty(), "no game is still running a timer once the hub has left it");
    }

    // ---- cardsKeepTheirFaces (GHUB-0017 INV-3, withdrawn and now writable) --
    //
    // INV-3 — "no game draws a card too small to show its pips" — was withdrawn
    // from the mechanism spec because cardWidth() is private on all six card
    // views and no test could reach it. GameView::smallestCardWidth() is that
    // access, so the invariant can finally be held against every card game at
    // once rather than against Canasta alone.
    //
    // Measured at the SMALLEST window each game allows, because that is where a
    // card is narrowest, and with large play ON, because that is where the
    // caption's strip comes off the height and the cards pay for it. A game
    // that draws no cards answers 0 and is skipped.
    {
        Legibility::instance().setEnabled(true);
        HubWindow probe;
        QStringList tooSmall;
        QStringList unanswered;
        int checked = 0;
        for (const QString& name : probe.gameNames()) {
            HubWindow one;
            one.openGameNamed(name);
            one.show();
            drain();
            GameView* view = one.findChild<GameView*>();
            if (view == nullptr)
                continue;
            one.resize(one.minimumSizeHint());
            drain();
            // -1 is "nobody answered". A game that forgot to override this used
            // to answer the base's 0 and be skipped in silence, which is the
            // whole hole: the six that DO answer already satisfy the floor
            // below, so a fifteenth card game that forgot was caught by
            // nothing and would ship drawing faces too small to read.
            const double smallest = view->smallestCardWidth();
            if (smallest < 0.0) {
                unanswered << name;
                continue;
            }
            if (smallest == 0.0)
                continue;   // said by the game: it draws no cards
            ++checked;
            std::printf("      %-12s smallest card %.1f px against a %.0f px floor\n",
                        qPrintable(name), smallest, CardArt::kFaceMinWidth);
            if (smallest < CardArt::kFaceMinWidth)
                tooSmall << name;
        }
        Legibility::instance().setEnabled(false);
        check(unanswered.isEmpty(),
              "every game says whether it draws cards, so none is skipped in silence");
        if (!unanswered.isEmpty())
            std::printf("      unanswered: %s\n", qPrintable(unanswered.join(QStringLiteral(", "))));
        check(checked >= 6, "six games draw cards and every one of them was measured");
        check(tooSmall.isEmpty(),
              "no card game is driven below the width that still shows a face");
    }

    // ---- captionStaysInside (the caption plate's own arithmetic) ----
    //
    // The plate is what a game gives up board space for, so it has to be
    // honest about how much: wider than the area it was given, or taller than
    // the band captionBand() reserves, and the game has shrunk itself for
    // nothing. A long sentence must wrap rather than grow sideways — the
    // failure a caption cannot have is a line running off the window.
    {
        const QRectF area(0, 0, 600, 400);
        QFont f;
        f.setPointSizeF(16.0);

        check(Theme::captionRect(area, QString(), f).isNull(),
              "caption: empty text asks for no plate at all");

        const QRectF one = Theme::captionRect(area, QStringLiteral("Your move."), f);
        check(area.contains(one), "caption: a short sentence sits inside its area");

        const QString essay = QStringLiteral(
            "West led hearts, so follow suit if you can, and remember the queen "
            "of spades is still out there somewhere among the other three hands.");
        const QRectF many = Theme::captionRect(area, essay, f);
        check(many.width() <= area.width(),
              "caption: a long sentence wraps rather than running off the side");
        check(many.height() > one.height(),
              "caption: and it is taller for having wrapped");
        check(area.contains(many), "caption: the wrapped plate is still inside the area");
        check(qFuzzyCompare(one.center().x(), many.center().x()),
              "caption: both are centred on the same line");
    }

    // ---- captionBreaksAtItsOwnJoints (GHUB-0088) ----
    //
    // Every game composes its status sentence out of phrases with a run of two
    // or more spaces between them. Plain word wrap does not know that, so at a
    // small window it broke wherever the width ran out: Reversi read "Your turn
    // (Black).   You 2 -" / "2 Computer", orphaning the score from whose score
    // it was, and Spider left the three separator spaces dangling on the end of
    // a line so its plate had a margin down one side and none down the other.
    //
    // The property asserted is a property of the FUNCTION, not of this machine's
    // fonts: a phrase is never split across two lines, and no line carries
    // leading or trailing space. `room` is derived at runtime from the widest
    // phrase, so the wrap is forced to happen whatever the font measures.
    {
        // The joints, mirrored independently of theme.cpp so this asserts the
        // contract rather than the implementation's own idea of it.
        auto phrasesOf = [](const QString& s) {
            QStringList out;
            qsizetype i = 0;
            while (i < s.size()) {
                qsizetype j = i;
                while (j < s.size()
                       && !(s[j].isSpace() && j + 1 < s.size() && s[j + 1].isSpace()))
                    ++j;
                out << s.mid(i, j - i).trimmed();
                while (j < s.size() && (s[j].isSpace() || s[j] == QChar(0x00B7)))
                    ++j;
                i = j;
            }
            out.removeAll(QString());
            return out;
        };

        QFont f;
        f.setPointSizeF(14.0);
        f.setBold(true);
        const QFontMetricsF fm(f);

        // The reported case, stated exactly: room for the longer phrase and not
        // for both, so the break is forced and there is only one right place
        // for it.
        const QString first = QStringLiteral("Your turn (Black).");
        const QString second = QStringLiteral("You 2 — 2 Computer");
        const QString reversi = first + QStringLiteral("   ") + second;
        const double room = std::max(fm.horizontalAdvance(first), fm.horizontalAdvance(second)) + 1.0;
        const QStringList lines = Theme::wrapCaption(reversi, f, room).split(QLatin1Char('\n'));
        check(lines.size() == 2, "caption: a sentence too wide for one line becomes two");
        check(lines.value(0) == first && lines.value(1) == second,
              "caption: and it breaks between the phrases, not inside one");

        // A single phrase has no joint to break at, so it comes back whole and
        // Qt::TextWordWrap is left to do what it can with it.
        const QString unbroken = QStringLiteral("Click anywhere to start.");
        check(!Theme::wrapCaption(unbroken, f, 10.0).contains(QLatin1Char('\n')),
              "caption: a phrase with no joint is never broken up");
        check(Theme::wrapCaption(QString(), f, room).isEmpty(),
              "caption: an empty sentence stays empty");

        // Then the real population: what the fourteen games actually say, at
        // the smallest window each of them allows.
        Legibility::instance().setEnabled(true);
        HubWindow probe;
        QStringList split;
        QStringList ragged;
        int wrapped = 0;
        for (const QString& name : probe.gameNames()) {
            HubWindow one;
            one.openGameNamed(name);
            one.show();
            one.resize(one.minimumSizeHint());
            drain();
            GameView* view = one.findChild<GameView*>();
            if (view == nullptr)
                continue;
            const QString text = view->captionText();
            const QStringList phrases = phrasesOf(text);
            if (phrases.size() < 2)
                continue;

            double widest = 0.0;
            for (const QString& phrase : phrases)
                widest = std::max(widest, fm.horizontalAdvance(phrase));
            const QStringList out = Theme::wrapCaption(text, f, widest + 1.0).split(QLatin1Char('\n'));
            if (out.size() > 1)
                ++wrapped;
            std::printf("      %-12s %lld phrases -> %lld lines\n", qPrintable(name),
                        static_cast<long long>(phrases.size()),
                        static_cast<long long>(out.size()));

            for (const QString& line : out) {
                if (line != line.trimmed())
                    ragged << name;
            }
            for (const QString& phrase : phrases) {
                bool intact = false;
                for (const QString& line : out)
                    intact = intact || line.contains(phrase);
                if (!intact)
                    split << (name + QStringLiteral(": \"") + phrase + QStringLiteral("\""));
            }
        }
        Legibility::instance().setEnabled(false);
        check(wrapped >= 6, "caption: the sentences of at least six games were made to wrap");
        if (!split.isEmpty())
            std::printf("      PHRASE SPLIT ACROSS LINES: %s\n", qPrintable(split.join(QStringLiteral("; "))));
        check(split.isEmpty(), "caption: no game has a phrase broken across two lines");
        if (!ragged.isEmpty())
            std::printf("      LINE WITH DANGLING SPACE: %s\n", qPrintable(ragged.join(QStringLiteral(", "))));
        check(ragged.isEmpty(), "caption: and no line carries a separator's spaces into the margin");
    }

    // ---- heartsCaptionClearsTheTable (GHUB-0084, GHUB-0085) ----
    //
    // Hearts reserves no caption band on purpose -- its hand is anchored to the
    // bottom, so a band would come off the cards rather than off empty table --
    // and puts the sentence in the gap between the trick and the hand instead.
    // Two things reach into that gap.
    //
    // cardWidth() is capped at 92, so past a certain width the trick stops
    // moving down the window while the bottom-aligned plate keeps rising to
    // meet it: at 900x600 the plate covered the seat-0 card by 6 pixels and at
    // 1400x620 by 8, and seat 0 is the card YOU played. And a card chosen for
    // the pass lifts out of the hand, which put all three under the plate at
    // every size tested.
    //
    // Asked of the view's own rects rather than of a mirror of its arithmetic:
    // a mirror would keep passing across exactly the change that puts the
    // caption back on the cards.
    {
        struct HeartsProbe : HeartsView {
            using HeartsView::captionArea;
            using HeartsView::handCardRect;
            using HeartsView::trickCardRect;
        };

        Legibility::instance().setEnabled(true);
        // 1900x564 is the widest, shortest shape the hub allows at its floor,
        // and it is where GHUB-0147 was reported: the trick stops moving down
        // once cardWidth() caps, while the hand stays anchored to the bottom, so
        // the gap between them is at its narrowest there.
        const QList<QSize> shapes = { { 620, 480 }, { 880, 660 }, { 900, 600 },
                                      { 1400, 620 }, { 1900, 564 }, { 1390, 1130 }, { 3840, 2160 } };
        QStringList covered;
        for (const QSize& shape : shapes) {
            HeartsProbe hearts;
            hearts.resize(shape);
            hearts.show();
            pump(20);

            const QRectF area = hearts.captionArea();
            const QRectF plate = Theme::captionRect(area, hearts.captionText(),
                                                    hearts.captionFont(area));
            check(!plate.isNull(), "hearts: the switch puts a sentence on the table");

            // Asserted FLATLY, with no "where the gap can hold it" clause. That
            // clause is what let GHUB-0147 stand: the overlap was excused at
            // exactly the shapes where it happened. Hearts yields instead now --
            // captionArea() returns an empty area when the plate will not fit,
            // and captionRect() of an empty area is an empty plate, which
            // overlaps nothing. So a plate that IS drawn must clear every card.
            //
            // The heights are read off the platform and reported; only the rule
            // is asserted. A runner with no font environment measures the same
            // sentence several times taller, which is precisely when the gap
            // stops holding it.
            const bool shown = !plate.isNull();
            double worst = 0.0;
            for (int seat = 0; seat < 4; ++seat) {
                const QRectF card = hearts.trickCardRect(seat);
                if (plate.intersects(card)) {
                    covered << QStringLiteral("%1x%2 seat %3")
                                   .arg(shape.width()).arg(shape.height()).arg(seat);
                }
                worst = std::max(worst, card.bottom());
            }
            std::printf("      hearts %4dx%-4d plate %.1f tall in a %.1f gap%s, top %.1f, lowest trick card %.1f\n",
                        shape.width(), shape.height(), plate.height(), area.height(),
                        shown ? "" : " (yielded: too small to hold it)", plate.top(), worst);

            // Choose cards to pass, which lifts them out of the hand. Clicked
            // on the left sliver of each card rather than its centre: the hand
            // is drawn left to right and every card but the last has its middle
            // covered by its neighbour, so a click there lands on the wrong
            // card -- which quietly made this half of the check vacuous at
            // three of the four shapes when it was first written.
            const double resting = hearts.handCardRect(0).top();
            for (int i = 0; i < 3; ++i) {
                const QRectF card = hearts.handCardRect(i);
                clickAt(&hearts, QPointF(card.left() + card.width() * 0.1, card.center().y()),
                        Qt::LeftButton);
            }
            pump(20);

            const QRectF passArea = hearts.captionArea();
            const QRectF passPlate = Theme::captionRect(passArea, hearts.captionText(),
                                                        hearts.captionFont(passArea));
            int lifted = 0;
            for (int i = 0; i < 3; ++i) {
                const QRectF card = hearts.handCardRect(i);
                if (card.top() >= resting - 1.0)
                    continue; // not chosen, so it is not what this is about
                ++lifted;
                if (passPlate.intersects(card)) {
                    covered << QStringLiteral("%1x%2 lifted pass card %3")
                                   .arg(shape.width()).arg(shape.height()).arg(i);
                }
            }
            check(lifted > 0, "hearts: choosing a card to pass lifts it out of the hand");
        }
        Legibility::instance().setEnabled(false);
        if (!covered.isEmpty())
            std::printf("      CAPTION ON TOP OF A CARD: %s\n",
                        qPrintable(covered.join(QStringLiteral(", "))));
        check(covered.isEmpty(), "hearts: the caption never lands on a card, at any window shape");
    }

    // ---- opponentStacksFitTheTable (GHUB-0092) ----
    //
    // Each opponent's hand is a short fanned stack of backs, and the fan runs
    // right and down from the seat's own rect. East's pile is anchored to the
    // right edge, so fanning right put the front card a pixel off the window
    // and cut its border away -- which paints perfectly happily and is visible
    // to nothing here, because a QPainter is glad to draw outside its widget.
    //
    // Found by looking at the first picture --shot ever took, in a game the
    // GHUB-0081 eyeball check had already been over. This is the check that
    // means the next one does not need an eye.
    {
        struct HeartsProbe : HeartsView {
            using HeartsView::opponentStackRect;
        };

        const QList<QSize> shapes = { { 620, 480 }, { 880, 660 }, { 1400, 620 }, { 1000, 900 }, { 3840, 2160 } };
        QStringList overhanging;
        for (const QSize& shape : shapes) {
            HeartsProbe hearts;
            hearts.resize(shape);
            hearts.show();
            pump(20);

            for (int seat = 1; seat < 4; ++seat) {
                const QRectF stack = hearts.opponentStackRect(seat);
                if (!QRectF(hearts.rect()).contains(stack)) {
                    overhanging << QStringLiteral("%1x%2 seat %3 (%4..%5 of %6)")
                                       .arg(shape.width()).arg(shape.height()).arg(seat)
                                       .arg(stack.left(), 0, 'f', 1)
                                       .arg(stack.right(), 0, 'f', 1)
                                       .arg(hearts.width());
                }
            }
        }
        if (!overhanging.isEmpty())
            std::printf("      STACK OVER THE EDGE: %s\n",
                        qPrintable(overhanging.join(QStringLiteral(", "))));
        check(overhanging.isEmpty(),
              "hearts: every opponent's stack of backs is drawn inside the window");
    }

    // ---- heartsCardsGrowWithTheWindow (GHUB-0456) ----
    //
    // The owner reads a card by its pips and plays at 4K, where the hand stayed
    // 92 pixels wide. Every card grows with the window, and the table still
    // keeps the north stack and its name, the trick and the hand apart.
    {
        struct HeartsProbe : HeartsView {
            using HeartsView::handCardRect;
            using HeartsView::opponentStackRect;
            using HeartsView::seatLabelRect;
            using HeartsView::trickCardRect;
        };

        const QList<QSize> shapes = { { 1390, 1130 }, { 3840, 2160 } };
        for (const QSize& shape : shapes) {
            HeartsProbe hearts;
            hearts.resize(shape);
            hearts.show();
            pump(20);

            const QString size = QStringLiteral("%1x%2").arg(shape.width()).arg(shape.height());
            const int n = HeartsEngine::kCardsPerHand;
            const QRectF first = hearts.handCardRect(0);
            const QRectF last = hearts.handCardRect(n - 1);
            std::printf("      hearts %s: hand card %.0f px wide, trick card %.0f\n", qPrintable(size),
                        first.width(), hearts.trickCardRect(0).width());
            check(first.width() >= shape.height() / 8.0,
                  qPrintable(QStringLiteral("hearts %1: your hand grows with the window").arg(size)));
            check(hearts.smallestCardWidth() >= CardArt::kFaceMinWidth,
                  qPrintable(QStringLiteral("hearts %1: the trick's cards keep their faces").arg(size)));
            check(QRectF(hearts.rect()).contains(first.united(last)),
                  qPrintable(QStringLiteral("hearts %1: the whole hand is inside the window").arg(size)));

            bool apart = true;
            for (int seat = 0; seat < 4; ++seat) {
                const QRectF card = hearts.trickCardRect(seat);
                apart = apart && !card.intersects(first.united(last));
                for (int other = 1; other < 4; ++other)
                    apart = apart && !card.intersects(hearts.opponentStackRect(other));
            }
            // A side seat's name strip spans the window and its words keep to
            // their edge; North's is the one the trick can reach.
            apart = apart && hearts.trickCardRect(2).top() >= hearts.seatLabelRect(2).bottom();
            check(apart, qPrintable(QStringLiteral("hearts %1: the trick clears the hand, every stack and North's name")
                                        .arg(size)));
        }
    }

    // ---- pilesClearTheCaptionPlate (GHUB-0082) ----
    //
    // A pile anchored to the bottom of the WIDGET is drawn and then covered:
    // the caption's plate is opaque and painted last. Both games already take
    // the band off the height they solve card width from, which is what made
    // the miss invisible — the cards shrink, and the pile slides under the
    // plate anyway. The mirrors below are the geometry the pile is SUPPOSED
    // to have; clicking them has to reach the real stock, so a pile that
    // forgets the band leaves this click on empty table.
    {
        struct PyramidProbe : PyramidView {
            using GameView::captionBand;
            using GameView::lastStatus;
        };
        struct SpiderProbe : SpiderView {
            using GameView::captionBand;
            using GameView::lastStatus;
        };

        Legibility::instance().setEnabled(true);

        {
            PyramidProbe pyramid;
            pyramid.resize(600, 544);
            const double band = pyramid.captionBand(QRectF(pyramid.rect()));
            check(band > 0, "piles: the switch reserves a caption band for Pyramid");
            const double card = std::min((600.0 - 40.0) / (7 * 0.62 + 0.4),
                                         (544.0 - 40.0 - band) / (1.4 + 6 * 0.52 + 1.6));
            check(pyramid.lastStatus().contains(QStringLiteral("Stock 24")),
                  "piles: Pyramid deals its stock face down");
            clickAt(&pyramid, QPointF(600 / 2.0 - card * 0.75, 544 - band - card * 0.7 - 16),
                    Qt::LeftButton);
            check(pyramid.lastStatus().contains(QStringLiteral("Stock 23")),
                  "piles: and its stock sits clear of the plate, where the click lands");
        }

        {
            SpiderProbe spider;
            spider.resize(620, 524);
            const double band = spider.captionBand(QRectF(spider.rect()));
            check(band > 0, "piles: the switch reserves a caption band for Spider");
            const double card = std::min((620.0 - 24.0 - 9 * 6.0) / 10.0,
                                         (524.0 - 24.0 - band) / (1.4 * 2.2));
            check(spider.lastStatus().contains(QStringLiteral("Stock 5")),
                  "piles: Spider holds five rows back");
            clickAt(&spider, QPointF(620 - 12 - card * 0.5, 524 - band - 12 - card * 0.7),
                    Qt::LeftButton);
            check(spider.lastStatus().contains(QStringLiteral("Stock 4")),
                  "piles: and its stock sits clear of the plate, where the click lands");
        }

        Legibility::instance().setEnabled(false);
    }

    // ---- dealtColumnsFitTheTable (GHUB-0083, GHUB-0086) ----
    //
    // Both games solve card width against a height budget, and both budgets
    // were flat figures that assumed a shorter column than the deal makes --
    // FreeCell deals seven face-up cards into room for a header and about two
    // cards of fan. The symptom with the switch ON was the caption plate
    // covering the bottom card of five of FreeCell's eight columns; with it
    // OFF, at a wide and short window, the last two cards of every column were
    // below the widget edge.
    //
    // The arithmetic here is the contract stated independently of the view:
    // the header row, the gap under it, the fan of the longest DEALT column
    // and one whole card must land inside the table with the bottom margin and
    // the caption band still to spare. cardWidth() is reachable because both
    // games publish it as smallestCardWidth().
    //
    // Growth past the deal is deliberately NOT covered. A column that collects
    // cards in play still fans past the budget, and sizing for that would take
    // width off every card at every window — GHUB-0089 carries the question.
    {
        struct FreeCellProbe : FreeCellView { using GameView::captionBand; };
        struct KlondikeProbe : KlondikeView { using GameView::captionBand; };

        // In card heights, read off each game's own layout.
        const double freecellDeal = 1.0 + 0.22 + 6 * 0.27 + 1.0;  // 7, all face up
        const double klondikeDeal = 1.0 + 0.14 * 1.6 / 1.4 + 6 * 0.13 + 1.0;  // 6 down, 1 up

        const QList<QSize> shapes = { QSize(620, 440), QSize(1400, 438),
                                      QSize(960, 700), QSize(700, 460) };

        for (bool on : { false, true }) {
            Legibility::instance().setEnabled(on);
            const char* state = on ? "switch on" : "switch off";

            for (const QSize& shape : shapes) {
                {
                    FreeCellProbe view;
                    view.resize(shape);
                    const double h = view.smallestCardWidth() * 1.4;
                    const double bottom = 12.0 + h * freecellDeal;
                    // The view's own height, not the size asked for: both
                    // games hold a minimum and clamp a shorter request up.
                    const double room =
                        view.height() - 12.0 - view.captionBand(QRectF(view.rect()));
                    check(bottom <= room + 0.5,
                          qPrintable(QStringLiteral("freecell: the deal fits %1x%2, %3")
                                         .arg(shape.width())
                                         .arg(shape.height())
                                         .arg(QLatin1String(state))));
                }
                {
                    KlondikeProbe view;
                    view.resize(shape);
                    const double h = view.smallestCardWidth() * 1.4;
                    const double bottom = 14.0 + h * klondikeDeal;
                    const double room =
                        view.height() - 14.0 - view.captionBand(QRectF(view.rect()));
                    check(bottom <= room + 0.5,
                          qPrintable(QStringLiteral("klondike: the deal fits %1x%2, %3")
                                         .arg(shape.width())
                                         .arg(shape.height())
                                         .arg(QLatin1String(state))));
                }
            }
        }

        Legibility::instance().setEnabled(false);
    }

    // ---- Best scores survive a restart ----
    {
        Scores& scores = Scores::instance();
        scores.clear();

        const QString high = Scores::pinballBestScore();
        check(!scores.has(high), "a fresh profile has no recorded best");
        check(scores.recordHigh(high, 1200), "the first score is always a best");
        check(!scores.recordHigh(high, 900), "a lower score does not replace the best");
        check(scores.recordHigh(high, 5000), "a higher score does replace it");
        check(scores.best(high) == 5000, "the stored best is the highest seen");

        // Times and move counts are better when smaller.
        const QString low = Scores::minesweeperBestTime(1);
        check(scores.recordLow(low, 90), "the first time is always a best");
        check(!scores.recordLow(low, 120), "a slower time does not replace it");
        check(scores.recordLow(low, 45), "a faster time does");
        check(scores.best(low) == 45, "the stored best time is the fastest seen");

        // The point of all this is that it outlives the process. A freshly
        // constructed QSettings reads the backing store rather than the
        // Scores object's own cache, so that is the persistence check — and
        // it is the same check on both platforms. Asserting a settings *file*
        // existed used to stand here and failed on Windows, where the store
        // is the registry and there is no file to look for; nothing had gone
        // unsaved.
        check(QSettings().value(high).toInt() == 5000,
              "a best score is read back from a freshly opened settings store");

        scores.clear();
    }

    // ---- Clearing scores clears SCORES, and nothing else ----
    //
    // Every family the app stores lives in one QSettings scope, so a method
    // named for one of them can silently take the rest with it. This one used
    // to: saved games, remembered window sizes, the legibility switch and the
    // Canasta house rules all went with the high scores. Nothing calls it in
    // the app yet, which is the only reason it has not cost anyone a save --
    // GHUB-0068 anticipates the reset button that will reach for the name.
    //
    // The keys below are deliberately ones nothing reads, so the check cannot
    // disturb a later block, while still sitting in the families that matter.
    {
        Scores& scores = Scores::instance();
        const QString aSave = QStringLiteral("saved/NotARealGame");
        const QString aSize = QStringLiteral("window/geometry/NotARealPage");
        const QString aRule = QStringLiteral("canasta/house/notARealRule");

        QSettings store;
        store.setValue(aSave, QByteArray("a deal in progress"));
        store.setValue(aSize, QByteArray("a remembered size"));
        store.setValue(aRule, 4);
        store.sync();

        scores.recordHigh(Scores::pinballBestScore(), 4321);
        scores.recordHigh(QStringLiteral("chess/wins"), 7);
        scores.clear();

        check(!scores.has(Scores::pinballBestScore()), "clearing scores forgets a best");
        // chess and draughts count wins rather than a best_, so a rule written
        // for the one spelling would walk straight past them.
        check(!scores.has(QStringLiteral("chess/wins")), "clearing scores forgets a win tally too");

        QSettings after;
        check(after.value(aSave).toByteArray() == QByteArray("a deal in progress"),
              "clearing scores leaves a saved game standing");
        check(after.value(aSize).toByteArray() == QByteArray("a remembered size"),
              "clearing scores leaves a remembered window size standing");
        check(after.value(aRule).toInt() == 4,
              "clearing scores leaves a house rule standing");

        after.remove(aSave);
        after.remove(aSize);
        after.remove(aRule);
        after.sync();
        scores.clear();
    }

    // ---- A stored best that is not a number reads as no record ----
    //
    // QVariant::toInt() answers 0 for one. In the games where smaller is
    // better -- Minesweeper and Sudoku times, Spider and FreeCell moves, the
    // Hearts total -- a best of 0 is a score nobody can beat, so recordLow
    // refused every future result and the record could never be set again.
    {
        Scores& scores = Scores::instance();
        const QString key = Scores::minesweeperBestTime(0);

        QSettings store;
        store.setValue(key, QStringLiteral("not a time"));
        store.sync();

        check(!scores.has(key), "a best that is not a number reads as no record");
        check(scores.best(key, 999) == 999, "and best() answers the fallback, not zero");
        check(scores.recordLow(key, 42), "so a real time is still recorded over it");
        check(scores.best(key) == 42, "and it becomes the record");
        scores.clear();
    }

    // ---- The legibility button follows the switch it sets ----
    //
    // The button set the switch and nothing listened the other way, so anything
    // moving it without pressing the button left the toolbar reading "Normal",
    // unchecked, beside large play plainly on. --legible does exactly that,
    // before the window exists.
    {
        Legibility::instance().setEnabled(false);
        HubWindow hub;
        hub.resize(900, 700);

        QAction* legibility = nullptr;
        for (QToolBar* bar : hub.findChildren<QToolBar*>())
            for (QAction* a : bar->actions())
                if (a->text().contains(QStringLiteral("Normal"))
                    || a->text().contains(QStringLiteral("Large")))
                    legibility = a;

        check(legibility != nullptr, "the hub has a legibility button");
        if (legibility != nullptr) {
            check(!legibility->isChecked(), "which starts unchecked with the switch off");
            Legibility::instance().setEnabled(true);
            check(legibility->isChecked(), "follows the switch when something else moves it");
            check(legibility->text().contains(QStringLiteral("Large")),
                  "and carries its label across with it");
            Legibility::instance().setEnabled(false);
            check(!legibility->isChecked(), "and follows it back again");
        }
        Legibility::instance().setEnabled(false);
    }

    // ---- The sound button reads the stored mute on launch (hub-01) ----
    //
    // The action was setChecked() before its toggled connection, so a player
    // who had muted got an unchecked button still labelled "Sound".
    {
        Sound::instance().setMuted(true);
        HubWindow hub;
        QAction* sound = hub.findChild<QAction*>(QStringLiteral("soundAction"));
        check(sound != nullptr, "the hub has a sound button");
        if (sound != nullptr) {
            check(!sound->isChecked(), "sound: a stored mute starts the button unchecked");
            check(sound->text().contains(QStringLiteral("Muted")),
                  "sound: and the label says Muted, not Sound");
        }
        Sound::instance().setMuted(false);
        HubWindow loud;
        QAction* on = loud.findChild<QAction*>(QStringLiteral("soundAction"));
        check(on != nullptr && on->isChecked() && !on->text().contains(QStringLiteral("Muted")),
              "sound: an unmuted launch starts checked and reading Sound");
    }

    // ---- Answering a question about the app does not change what was chosen ----
    //
    // --shot photographs a game and exits. It used to leave the player's stored
    // legibility setting and their remembered window size rewritten behind it,
    // which is why CLAUDE.md's shot recipe needed a scratch XDG_CONFIG_HOME.
    // Each absence below is paired with the positive case, so neither can pass
    // by the mechanism simply never running.
    {
        const QString key = QStringLiteral("display/legibility");
        Legibility& legibility = Legibility::instance();
        legibility.setEnabledForSession(false);

        bool heard = false;
        const QMetaObject::Connection listening =
            QObject::connect(&legibility, &Legibility::changed, [&heard](bool) { heard = true; });

        QSettings().remove(key);
        QSettings().sync();
        legibility.setEnabledForSession(true);
        check(legibility.enabled(), "the session setter turns large play on");
        check(heard, "and still tells every built game about it");
        check(!QSettings().contains(key), "but stores nothing");

        legibility.setEnabledForSession(false);
        QSettings().remove(key);
        QSettings().sync();
        legibility.setEnabled(true);
        check(QSettings().contains(key), "while the ordinary setter does store it");
        legibility.setEnabled(false);
        QObject::disconnect(listening);
    }

    {
        // The hub writes the window size when a page is left, and opening a
        // game to photograph it goes through that path -- so even a shot that
        // is about to be refused for a bad --size had already overwritten it.
        const QString sizeKey = QStringLiteral("window/geometry");
        QSettings().remove(sizeKey);
        QSettings().sync();

        {
            HubWindow quiet;
            quiet.setRemembering(false);
            quiet.resize(1000, 700);
            quiet.openGameNamed(QStringLiteral("Hearts"));
            pump(150);
        }
        check(!QSettings().contains(sizeKey),
              "a hub told not to remember writes no window size");

        {
            HubWindow ordinary;
            ordinary.resize(1000, 700);
            ordinary.openGameNamed(QStringLiteral("Hearts"));
            pump(150);
        }
        check(QSettings().contains(sizeKey),
              "while an ordinary hub still remembers where you were");

        QSettings().remove(sizeKey);
        QSettings().sync();
    }

    // ---- A game you have opened does not raise the floor for every other ----
    //
    // A QStackedWidget's minimum is the largest minimum of every page it has
    // BUILT, and each game sets its own. So opening Canasta once put its width
    // under every other game for the rest of the session: the stored size was
    // clamped up on restore, and the next page change wrote the clamped value
    // back. Permanent, and dependent on which games you happened to open.
    //
    // Measured before the fix: Chess asked 360x444 alone and 720x644 once
    // Canasta had been opened. The figures are printed rather than asserted --
    // they are properties of this machine's fonts and metrics -- and what is
    // asserted is the relationship between them, which is not.
    {
        HubWindow hub;
        hub.resize(1000, 700);
        hub.show();
        pump(150);

        hub.openGameNamed(QStringLiteral("Chess"));
        pump(150);
        const QSize alone = hub.minimumSizeHint();

        hub.openGameNamed(QStringLiteral("Canasta"));
        pump(150);
        const QSize wide = hub.minimumSizeHint();
        const QSize normal = hub.size();
        Legibility::instance().setEnabled(true);
        pump(50);

        hub.openGameNamed(QStringLiteral("Chess"));
        pump(150);
        Legibility::instance().setEnabled(false);
        pump(50);
        check(hub.size() == normal, "canasta: switching Large off from Chess restores the hub");
        Legibility::instance().setEnabled(true);
        pump(50);
        check(hub.minimumSizeHint().width() < wide.width(),
              "canasta: hidden Large page leaves the floor to Chess");
        Legibility::instance().setEnabled(false);
        pump(50);
        const QSize after = hub.minimumSizeHint();

        std::printf("      hub floor: chess alone %dx%d, canasta %dx%d, chess again %dx%d\n",
                    alone.width(), alone.height(), wide.width(), wide.height(),
                    after.width(), after.height());

        // Canasta really is the wider page, so the check below is not vacuous:
        // without that, a hub whose floor never moved at all would pass it.
        check(wide.width() > alone.width(),
              "hub: canasta really does ask for more room than chess");
        check(after == alone,
              "hub: and going back to chess gives its own floor back");
    }

    // ---- One window, one size (GHUB-0060) ----
    //
    // Up to 1.2 each page kept its own size and restored it on every switch,
    // so the window resized and jumped every time a game was opened. Now the
    // size is the player's, whichever page they set it on.
    {
        QSettings().remove(QStringLiteral("window/geometry"));
        QSettings().sync();

        HubWindow hub;
        hub.show();
        pump(30);
        QAction* back = hub.findChild<QAction*>(QStringLiteral("backAction"));
        check(back != nullptr, "one size: there is a way back to the tiles");

        hub.resize(1000, 700);
        pump(30);
        hub.openGameNamed(QStringLiteral("Chess"));
        pump(60);
        check(hub.size() == QSize(1000, 700), "one size: opening a game leaves the window alone");

        hub.resize(820, 640);
        pump(30);
        if (back != nullptr)
            back->trigger();
        pump(60);
        check(hub.size() == QSize(820, 640),
              qPrintable(QStringLiteral("one size: the tiles keep the size you gave the game -- "
                                        "got %1x%2")
                             .arg(hub.size().width())
                             .arg(hub.size().height())));

        hub.openGameNamed(QStringLiteral("Reversi"));
        pump(60);
        check(hub.size() == QSize(820, 640), "one size: and so does the next game");
        hub.close();
        pump(10);
        QSettings().remove(QStringLiteral("window/geometry"));
        QSettings().sync();
    }

    // ---- A big game's minimum is not stored as everyone's size ----
    //
    // Qt clamps the window up to the open page's minimum, and Canasta's is the
    // largest. With one shared size, storing that clamp would make every game
    // Canasta-sized for good -- so the size from before the clamp is put back
    // when Canasta goes, and is what gets stored if the window closes on it.
    {
        QSettings().remove(QStringLiteral("window/geometry"));
        QSettings().sync();

        QSize small;
        {
            HubWindow hub;
            hub.show();
            pump(30);
            hub.openGameNamed(QStringLiteral("Canasta"));
            pump(60);
            const QSize floor = hub.minimumSizeHint();
            QAction* back = hub.findChild<QAction*>(QStringLiteral("backAction"));
            if (back != nullptr)
                back->trigger();
            pump(60);

            small = QSize(floor.width() - 80, floor.height() - 80);
            hub.resize(small);
            pump(30);
            check(hub.size() == small, "clamp: the tiles can be made smaller than canasta needs");

            hub.openGameNamed(QStringLiteral("Canasta"));
            pump(60);
            std::printf("      clamp: chose %dx%d, canasta's floor %dx%d, opened at %dx%d\n",
                        small.width(), small.height(), floor.width(), floor.height(),
                        hub.size().width(), hub.size().height());
            check(hub.size().width() >= floor.width() && hub.size().height() >= floor.height(),
                  "clamp: canasta still gets the room it needs");

            if (back != nullptr)
                back->trigger();
            pump(60);
            check(hub.size() == small, "clamp: leaving canasta gives back the size you chose");

            hub.openGameNamed(QStringLiteral("Canasta"));
            pump(60);
            // Choose a size distinct from either floor, so the resize is a real choice.
            const QSize normal = hub.size() + QSize(20, 20);
            Legibility::instance().setEnabled(true);
            pump(40);
            if (back != nullptr)
                back->trigger();
            pump(40);
            check(hub.size() == small, "clamp: large play returns chosen size");
            hub.openGameNamed(QStringLiteral("Canasta"));
            Legibility::instance().setEnabled(false);
            pump(40);
            hub.resize(normal);
            pump(40);
            check(hub.size() == normal, "clamp: player can choose a size between floors");
            Legibility::instance().setEnabled(true);
            pump(40);
            if (back != nullptr)
                back->trigger();
            pump(40);
            check(hub.size() == normal, "clamp: visible toggle returns normal size");
            hub.openGameNamed(QStringLiteral("Chess"));
            hub.resize(540, 460);
            pump(40);
            Legibility::instance().setEnabled(false);
            pump(40);
            check(hub.width() < 720, "clamp: hidden Canasta stays small");
            if (back != nullptr)
                back->trigger();
            hub.resize(small);
            hub.openGameNamed(QStringLiteral("Canasta"));
            hub.move(42, 49);
            hub.close(); // closed while canasta holds the window large
            pump(10);
        }
        HubWindow next;
        next.show();
        pump(30);
        check(next.pos() == QPoint(42, 49), "clamp: position survives");
        const QSize reopened = next.size();
        next.openGameNamed(QStringLiteral("Canasta"));
        next.showMaximized();
        pump(40);
        next.close();
        HubWindow restored;
        restored.show();
        pump(40);
        check(restored.isMaximized() && restored.normalGeometry().size() == small,
              "clamp: maximised with chosen normal size");
        restored.close();
        check(reopened == small,
              qPrintable(QStringLiteral("clamp: closing on canasta stores your size, not its "
                                        "floor -- got %1x%2")
                             .arg(reopened.width())
                             .arg(reopened.height())));
        next.close();
        pump(10);
        QSettings().remove(QStringLiteral("window/geometry"));
        QSettings().sync();
    }

    // ---- An upgrade keeps the tile grid's old size and drops the rest ----
    //
    // Owner's call, 2026-10-29: the size carried across from 1.2 is the tile
    // grid's, the one every launch opened at. The fourteen per-game sizes go.
    {
        QByteArray menuSize;
        QByteArray chessSize;
        {
            // Shown, as the player's window was when 1.2 stored it: an unshown
            // window's geometry restores to a different size. Both sizes fit the
            // offscreen screen, which is 800 wide: restoreGeometry() shrinks a
            // window to fit its screen, and resize() does not.
            HubWindow w;
            w.setRemembering(false);
            w.show();
            w.resize(700, 540);
            pump(30);
            menuSize = w.saveGeometry();
            w.resize(560, 480);
            pump(30);
            chessSize = w.saveGeometry();
        }
        {
            QSettings s;
            s.remove(QStringLiteral("window/geometry"));
            s.setValue(QStringLiteral("window/geometry/menu"), menuSize);
            s.setValue(QStringLiteral("window/geometry/Chess"), chessSize);
            s.sync();
        }
        {
            HubWindow quiet;
            quiet.setRemembering(false);
            quiet.show();
            pump(30);
            check(quiet.size() == QSize(700, 540),
                  qPrintable(QStringLiteral("upgrade: opens at the tile grid's old size -- got %1x%2")
                                 .arg(quiet.size().width())
                                 .arg(quiet.size().height())));
            quiet.openGameNamed(QStringLiteral("Chess"));
            pump(60);
            quiet.close();
            pump(10);
        }
        check(QSettings().contains(QStringLiteral("window/geometry/Chess")),
              "upgrade: a hub told not to remember leaves the old sizes alone");
        {
            HubWindow hub;
            hub.show();
            pump(30);
            hub.close();
            pump(10);
        }
        QSettings after;
        after.beginGroup(QStringLiteral("window/geometry"));
        const QStringList left = after.childKeys();
        after.endGroup();
        if (!left.isEmpty())
            std::printf("      upgrade: old sizes left: %s\n", qPrintable(left.join(QStringLiteral(", "))));
        check(left.isEmpty(), "upgrade: the old per-page sizes are deleted");
        check(after.contains(QStringLiteral("window/geometry")), "upgrade: and one size is stored");
        {
            HubWindow again;
            again.show();
            pump(30);
            check(again.size() == QSize(700, 540), "upgrade: which is the size carried across");
        }
        after.remove(QStringLiteral("window/geometry"));
        after.sync();
    }

    // ---- Card art hands the painter back as it found it ----
    //
    // paintSlot and paintHighlight set pen, brush and font on the CALLER's
    // painter and never put them back, and the two paths through paintFace left
    // it in different states: a cached blit touches nothing, while the live
    // fallback -- taken on any non-translate transform, or a card over 4096
    // device pixels -- draws directly and leaks the last font and ink pen. So a
    // caller that worked today broke as soon as a card was rotated or the window
    // grew. Only CanastaView wrapped its own calls; spiderview calls
    // paintHighlight bare inside a paint loop.
    {
        QPixmap canvas(240, 240);
        canvas.fill(Qt::black);
        QPainter p(&canvas);

        const QPen pen(QColor(0x11, 0x22, 0x33), 3.0);
        const QBrush brush(QColor(0x44, 0x55, 0x66));
        QFont font = p.font();
        font.setPointSizeF(17.5);
        font.setBold(true);

        const auto handsItBack = [&](const char* what, const std::function<void()>& draw) {
            p.resetTransform();
            p.setPen(pen);
            p.setBrush(brush);
            p.setFont(font);
            draw();
            check(p.pen() == pen && p.brush() == brush && p.font() == font, what);
        };

        const Card queen { Suit::Hearts, kQueen, true, 0 };
        const QRectF where(20, 20, 90, 126);

        handsItBack("cardart: paintFace leaves the painter as it found it",
                    [&] { CardArt::paintFace(p, where, queen); });
        handsItBack("cardart: paintBack too", [&] { CardArt::paintBack(p, where, 0); });
        handsItBack("cardart: and paintSlot", [&] { CardArt::paintSlot(p, where, QStringLiteral("K")); });
        handsItBack("cardart: and paintHighlight",
                    [&] { CardArt::paintHighlight(p, where, QColor(0x8f, 0xd0, 0xa8)); });
        handsItBack("chessart: paintPiece as well, which the hub tile shares",
                    [&] { ChessArt::paintPiece(p, where, chess::PieceType::Knight,
                                               chess::Colour::White); });

        // And again ROTATED, which is what forces paintFace down its live
        // fallback rather than the cached blit -- the path that actually leaked.
        // Checked separately because the cached path passes either way, so
        // testing only that would prove nothing about the defect.
        handsItBack("cardart: paintFace on a rotated painter, which is the path that leaked",
                    [&] {
                        p.rotate(30);
                        CardArt::paintFace(p, where, queen);
                    });
    }

    // ---- The sound effects are compiled into the binary ----
    {
        const QStringList effects = { QStringLiteral("ui_click"), QStringLiteral("ui_back"),
            QStringLiteral("disc_place"), QStringLiteral("disc_flip"), QStringLiteral("dig"),
            QStringLiteral("flag"), QStringLiteral("boom"), QStringLiteral("card_deal"),
            QStringLiteral("card_place"), QStringLiteral("shuffle"), QStringLiteral("bumper"),
            QStringLiteral("slingshot"), QStringLiteral("flipper"), QStringLiteral("launch"),
            QStringLiteral("drain"), QStringLiteral("win"), QStringLiteral("lose"),
            QStringLiteral("zap"), QStringLiteral("pop"), QStringLiteral("march"),
            QStringLiteral("jump"), QStringLiteral("coin"), QStringLiteral("thud"),
            QStringLiteral("coin_2"), QStringLiteral("coin_3"), QStringLiteral("coin_4"),
            QStringLiteral("coin_5"), QStringLiteral("hit_light"), QStringLiteral("hit_heavy"),
            QStringLiteral("ship_call"), QStringLiteral("ship_hit") };

        QStringList missing;
        for (const QString& name : effects) {
            QFile wav(QStringLiteral(":/sounds/%1.wav").arg(name));
            // A resource that exists but is empty would play silence, so check
            // the payload too rather than just the path.
            if (!wav.exists() || wav.size() < 1000)
                missing << name;
        }
        if (!missing.isEmpty())
            std::printf("      missing or empty: %s\n", qPrintable(missing.join(", ")));
        check(missing.isEmpty(), "every sound effect is compiled into the binary");

        // Playing while muted must be a no-op, not a crash.
        Sound::instance().setMuted(true);
        Sound::instance().play(QStringLiteral("bumper"));
        Sound::instance().setMuted(false);
        check(true, "playing a sound is safe with no audio device");
    }

    // ---- Every game view stands up on its own ----
    {
        ReversiView reversi;
        check(paints(&reversi), "reversi view paints");
        check(!reversi.gameActions().isEmpty(), "reversi view offers toolbar actions");

        MinesweeperProbe mines;
        check(paints(&mines), "minesweeper view paints");

        // Flag red must stay on the flags. QPainter::drawRect fills with the
        // current brush, so the flag's brush used to leak into every dug
        // square painted after it and turn the whole board red.
        // The squares are painted row by row, so the flags have to sit ABOVE
        // the dug area for a leaked brush to reach it.
        mines.resize(720, 720);
        clickAt(&mines, mines.square(mines.field().height() - 2, 2).center(), Qt::LeftButton);
        for (int i = 0; i < mines.field().width(); ++i)
            clickAt(&mines, mines.square(0, i).center(), Qt::RightButton);
        mines.deactivate();

        const QImage shot = renderOf(&mines);
        const int red = countPixels(shot, qRgb(0xe5, 0x3d, 0x3d));
        const double share = 100.0 * red / (shot.width() * shot.height());
        std::printf("      flag red covers %.2f%% of the board\n", share);
        check(share < 2.0, "minesweeper: flag red does not bleed into dug squares");
        // And the flags are there to be red at all: with the clicks landing on
        // nothing, no red at all passed the bound above (GHUB-0342, tests-36).
        check(red > 0, "minesweeper: and the flags themselves are drawn in red");

        // GHUB-0225: a dig on a flag does nothing, so it must not start the
        // clock either -- before the fix it did, timing a game whose mines
        // were not even laid yet.
        {
            MinesweeperView unstarted;
            unstarted.resize(720, 720);
            clickAt(&unstarted, QPointF(360, 360), Qt::RightButton); // a flag
            clickAt(&unstarted, QPointF(360, 360), Qt::LeftButton);  // dig on the flag
            // The flag settles first (GHUB-0449); a clock would run on.
            settle(&unstarted, 5000);
            std::printf("      timers running after digging a flag: %d\n", activeTimers(&unstarted));
            check(activeTimers(&unstarted) == 0,
                  "minesweeper: digging a flag before the first dig does not start the clock");
            clickAt(&unstarted, QPointF(200, 200), Qt::LeftButton); // a real dig
            pump(20);
            check(activeTimers(&unstarted) > 0, "minesweeper: and a real first dig does");
        }

        // Chess is driven by clicking one square then another, so the check is
        // that a real pawn move lands and the engine answers it — the whole
        // loop, not just that the widget paints.
        ChessProbe chess;
        check(paints(&chess), "chess view paints");
        check(!chess.gameActions().isEmpty(), "chess view offers toolbar actions");

        QString chessStatus;
        QObject::connect(&chess, &GameView::statusChanged,
                         [&chessStatus](const QString& text) { chessStatus = text; });

        chess.resize(640, 640);
        const auto square = [](const ChessProbe* w, int row, int col) {
            const QRect r = w->boardRect();
            const double cell = r.width() / 8.0;
            return QPointF(r.x() + (col + 0.5) * cell, r.y() + (row + 0.5) * cell);
        };

        clickAt(&chess, square(&chess, 6, 4), Qt::LeftButton);   // the pawn on e2
        const QImage selected = renderOf(&chess);
        clickAt(&chess, square(&chess, 4, 4), Qt::LeftButton);   // push it to e4
        // The engine has replied when the turn light is back on you.
        check(pumpUntil([&chess] { return chess.turnLight().seat == 0; }, 20000),
              "chess: the turn comes back to you");
        // The reply slides to its square (GHUB-0065); photograph it landed.
        settle(&chess, 5000);
        const QImage replied = renderOf(&chess);

        check(selected != replied, "chess: playing a move redraws the board");
        check(chessStatus.contains(QStringLiteral("Computer played")),
              "chess: the engine answers the player's move");

        // A game in progress survives being put away. The check is the picture:
        // a restored board that renders identically is the same position, the
        // same last move and the same side to play.
        const QByteArray chessSaved = chess.saveState();
        check(!chessSaved.isEmpty(), "chess: a game in progress is worth saving");

        ChessView chessResumed;
        chessResumed.resize(chess.size());
        const QImage fresh = renderOf(&chessResumed);
        check(chessResumed.restoreState(chessSaved), "chess: and it reads back");
        pump(300);
        check(renderOf(&chessResumed) == replied, "chess: onto the very same board");
        check(fresh != replied, "chess: which is not just a new game by another name");

        // Junk is refused, and refusing it leaves the board alone.
        const QImage before = renderOf(&chessResumed);
        check(!chessResumed.restoreState(QByteArray("not a chess game")),
              "chess: a corrupt save is refused");
        check(renderOf(&chessResumed) == before, "chess: and refusing one changes nothing");

        // GHUB-0283 (boards-08). A level the menu does not offer is a damaged
        // save, refused like Reversi refuses one, not clamped into range.
        QByteArray badLevel = chessSaved;
        badLevel[7] = char(7);   // the level: a big-endian qint32 after the version
        check(!chessResumed.restoreState(badLevel),
              "chess: a save at a level the game does not have is refused");

        // A game nobody has moved in has nothing to come back to, which is what
        // clears a stale save rather than resuming into it.
        ChessView untouched;
        check(untouched.saveState().isEmpty(), "chess: an unplayed game saves nothing");

        // ---- The four solitaires put a deal away and pick it up again ----
        //
        // Each one is the same three questions. An untouched deal saves nothing,
        // so it never resumes onto a table nobody has played. A deal in progress
        // reads back onto the very same table — and the check for that is the
        // picture, because two identical renderings are the same piles with the
        // same cards the same way up. And a corrupt save is refused without
        // disturbing the deal already on screen.
        {
            KlondikeView klondike;
            check(paints(&klondike), "klondike view paints");
            klondike.resize(820, 620);
            check(klondike.saveState().isEmpty(), "klondike: an untouched deal saves nothing");

            // The stock is the top-left corner card; clicking it turns one over.
            clickAt(&klondike, QPointF(31, 40), Qt::LeftButton);
            // The card flies to the waste (GHUB-0065); a picture taken
            // mid-flight is of the journey, not of the table the save holds.
            check(settle(&klondike, 5000), "klondike: the drawn card lands");
            const QImage played = renderOf(&klondike);
            const QByteArray saved = klondike.saveState();
            check(!saved.isEmpty(), "klondike: a deal in progress is worth saving");

            KlondikeView resumed;
            resumed.resize(klondike.size());
            const QImage brandNew = renderOf(&resumed);
            check(resumed.restoreState(saved), "klondike: and it reads back");
            check(renderOf(&resumed) == played, "klondike: onto the very same table");
            check(brandNew != played, "klondike: which is not just a new deal by another name");

            check(!resumed.restoreState(QByteArray("not a game of patience")),
                  "klondike: a corrupt save is refused");
            check(renderOf(&resumed) == played, "klondike: and refusing one changes nothing");
        }

        {
            SpiderView spider;
            check(paints(&spider), "spider view paints");
            spider.resize(900, 640);
            check(spider.saveState().isEmpty(), "spider: an untouched deal saves nothing");

            // The stock is the stack in the bottom-right corner; clicking it
            // deals a row across the ten columns.
            clickAt(&spider, QPointF(spider.width() - 20, spider.height() - 20), Qt::LeftButton);
            // The row flies in from the stock (GHUB-0065); a picture taken
            // mid-flight is of the journey, not of the table the save holds.
            check(settle(&spider, 20000), "spider: the dealt row lands");
            const QImage played = renderOf(&spider);
            const QByteArray saved = spider.saveState();
            check(!saved.isEmpty(), "spider: a deal in progress is worth saving");

            SpiderView resumed;
            resumed.resize(spider.size());
            check(resumed.restoreState(saved), "spider: and it reads back");
            check(renderOf(&resumed) == played, "spider: onto the very same table");
            check(!resumed.restoreState(QByteArray("eight runs of nothing")),
                  "spider: a corrupt save is refused");
            check(renderOf(&resumed) == played, "spider: and refusing one changes nothing");
        }

        {
            FreeCellView freecell;
            check(paints(&freecell), "freecell view paints");
            freecell.resize(900, 640);
            check(freecell.saveState().isEmpty(), "freecell: an untouched deal saves nothing");

            // Mirrors FreeCellView's geometry: four cells along the top, eight
            // columns below fanned by 0.27 of a card. Parking the bottom card of
            // the first column in the first cell is the one move legal in every
            // deal, whatever it dealt.
            const double card = std::min((900.0 - 24.0) / (8 + 7 * 0.12),
                                         (640.0 - 24.0) / (1.4 * 2.5));
            const double tall = card * 1.4;
            const double columnTop = 12 + tall + tall * 0.22;
            // The keyboard cursor is drawn only once a key has been pressed
            // (GHUB-0219), and the walk-back below presses one. F12 is no
            // FreeCell key, so pressing it here and after the undo puts the
            // cursor in both pictures and moves nothing.
            pressKey(&freecell, Qt::Key_F12);
            const QImage beforeTheMove = renderOf(&freecell);
            const QPoint cursorBefore = freecell.cursorSpot();
            dragBetween(&freecell, QPointF(12 + card / 2, columnTop + tall * (6 * 0.27 + 0.15)),
                        QPointF(12 + card / 2, 12 + tall / 2));

            const QImage played = renderOf(&freecell);
            check(played != beforeTheMove, "freecell: the card actually moved into the cell");

            // Undo has to put the card BACK. A drag lifts the cards off their
            // pile before the drop decides anything, so a snapshot taken at
            // drop time is a snapshot with the cards already gone -- and
            // undoing it loses them off the table altogether.
            {
                QAction* undoAction = nullptr;
                for (QAction* a : freecell.gameActions()) {
                    if (a->text().contains(QStringLiteral("Undo")))
                        undoAction = a;
                }
                check(undoAction != nullptr && undoAction->isEnabled(),
                      "freecell: the move offers an undo");
                if (undoAction != nullptr)
                    undoAction->trigger();
                // The keyboard cursor is painted, and Undo restores the TABLE,
                // not where the cursor stood. Where the column's last two cards
                // are a movable run, it comes back one card higher -- so this
                // check failed on some deals until the cursor was
                // walked back down before comparing.
                pressKey(&freecell, Qt::Key_F12);
                for (int i = 0; i < 4 && freecell.cursorSpot() != cursorBefore; ++i)
                    pressKey(&freecell, Qt::Key_Down);
                check(renderOf(&freecell) == beforeTheMove,
                      "freecell: and undoing it puts the table back exactly as it was");

                if (undoAction != nullptr)
                    undoAction->setEnabled(false);
                // Put the move back, so everything below still sees a table
                // with a card in a cell.
                dragBetween(&freecell,
                            QPointF(12 + card / 2, columnTop + tall * (6 * 0.27 + 0.15)),
                            QPointF(12 + card / 2, 12 + tall / 2));
            }

            const QByteArray saved = freecell.saveState();
            check(!saved.isEmpty(), "freecell: a card parked in a cell is worth saving");

            FreeCellView resumed;
            resumed.resize(freecell.size());
            check(resumed.restoreState(saved), "freecell: and it reads back");
            check(renderOf(&resumed) == played, "freecell: onto the very same table");
            check(!resumed.restoreState(QByteArray("no cells here")),
                  "freecell: a corrupt save is refused");
            check(renderOf(&resumed) == played, "freecell: and refusing one changes nothing");
        }

        {
            PyramidView pyramid;
            check(paints(&pyramid), "pyramid view paints");
            pyramid.resize(860, 640);
            check(pyramid.saveState().isEmpty(), "pyramid: an untouched deal saves nothing");

            // Mirrors PyramidView::stockRect: the face-down pile left of centre
            // along the bottom edge.
            const double card = std::min((860.0 - 40.0) / (7 * 0.62 + 0.4),
                                         (640.0 - 40.0) / (1.4 + 6 * 0.52 + 1.6));
            clickAt(&pyramid, QPointF(860 / 2.0 - card * 0.75, 640 - card * 0.7 - 16),
                    Qt::LeftButton);
            // The drawn card slides to the waste; a resumed table has it there.
            check(settle(&pyramid, 5000), "pyramid: the drawn card lands before the picture");

            const QImage played = renderOf(&pyramid);
            const QByteArray saved = pyramid.saveState();
            check(!saved.isEmpty(), "pyramid: a deal in progress is worth saving");

            PyramidView resumed;
            resumed.resize(pyramid.size());
            check(resumed.restoreState(saved), "pyramid: and it reads back");
            check(renderOf(&resumed) == played, "pyramid: onto the very same table");
            check(!resumed.restoreState(QByteArray("thirteen of nothing")),
                  "pyramid: a corrupt save is refused");
            check(renderOf(&resumed) == played, "pyramid: and refusing one changes nothing");
        }

        // ---- And the four quick games put a board away and pick it up ----
        //
        // Same three questions as the solitaires, for the same reason: none of
        // these four keeps a move log either, so what is written is the board
        // itself and the render is the proof that it came back whole.
        {
            MinesweeperView minefield;
            minefield.resize(560, 520);
            check(minefield.saveState().isEmpty(), "minesweeper: an undug field saves nothing");

            // The field is centred in the widget, so the middle is always a
            // square. The first dig is what lays the minefield and starts the clock.
            clickAt(&minefield, QPointF(minefield.width() / 2.0, minefield.height() / 2.0), Qt::LeftButton);
            minefield.deactivate();
            const QImage dug = renderOf(&minefield);
            const QByteArray saved = minefield.saveState();
            check(!saved.isEmpty(), "minesweeper: a field in progress is worth saving");

            MinesweeperView resumed;
            resumed.resize(minefield.size());
            const QImage brandNew = renderOf(&resumed);
            check(resumed.restoreState(saved), "minesweeper: and it reads back");
            check(renderOf(&resumed) == dug, "minesweeper: onto the very same field");
            check(brandNew != dug, "minesweeper: which is not just a new field by another name");

            check(!resumed.restoreState(QByteArray("no minefield here")),
                  "minesweeper: a corrupt save is refused");
            check(renderOf(&resumed) == dug, "minesweeper: and refusing one changes nothing");
        }

        {
            // Mirrors ReversiView::boardRect, which DraughtsView::boardRect
            // matches exactly: a frame 10 wide plus 4 of margin, then an 8x8
            // grid rounded to whole pixels and centred in what is left.
            const auto cellCentre = [](const QWidget* w, int row, int col) {
                const int available = std::min(w->width(), w->height()) - 2 * (10 + 4);
                const int side = std::max(8, (available / 8) * 8);
                const double cell = side / 8.0;
                return QPointF((w->width() - side) / 2 + (col + 0.5) * cell,
                               (w->height() - side) / 2 + (row + 0.5) * cell);
            };

            ReversiView reversiGame;
            reversiGame.resize(520, 520);
            check(reversiGame.saveState().isEmpty(), "reversiGame: an unplayed game saves nothing");

            clickAt(&reversiGame, cellCentre(&reversiGame, 2, 3), Qt::LeftButton); // a legal opening
            check(pumpUntil([&reversiGame] { return reversiGame.turnLight().seat == 0; }, 20000),
                  "reversiGame: the engine replies and the turn comes back to you");
            // The reply's captured discs turn over (GHUB-0065); photograph them
            // turned.
            settle(&reversiGame, 5000);
            const QImage played = renderOf(&reversiGame);
            const QByteArray saved = reversiGame.saveState();
            check(!saved.isEmpty(), "reversiGame: a game in progress is worth saving");

            ReversiView resumed;
            resumed.resize(reversiGame.size());
            const QImage brandNew = renderOf(&resumed);
            check(resumed.restoreState(saved), "reversiGame: and it reads back");
            pump(300);
            check(renderOf(&resumed) == played, "reversiGame: onto the very same board");
            check(brandNew != played, "reversiGame: which is not just a new game by another name");

            check(!resumed.restoreState(QByteArray("four discs and a prayer")),
                  "reversiGame: a corrupt save is refused");
            check(renderOf(&resumed) == played, "reversiGame: and refusing one changes nothing");

            {
                // Reversi's legal-move dots are the whole affordance -- where
                // you may play is not otherwise marked on the board -- and they
                // ignored the legibility switch, while Draughts had already
                // rejected a faint hint as "the wrong thing to be for the player
                // the switch is for".
                //
                // everyGameAnswersTheSwitch cannot catch this, because Reversi
                // answers the switch with a caption and the picture changed
                // either way. Nor can comparing the two switch states directly:
                // the caption band comes off the height the board is laid out
                // in, so the board MOVES and every pixel differs whether or not
                // the dots did. That version of this check passed with the fix
                // reverted.
                //
                // So the dots are isolated by differencing the same board with
                // them turned on and off, at one geometry. Whatever changes is
                // the dots. The counts are printed and the RELATIONSHIP is what
                // is asserted -- the counts themselves depend on the platform's
                // font, which decides the band and so the board's size.
                ReversiView hints;
                hints.resize(520, 520);
                QAction* hintToggle = nullptr;
                for (QAction* a : hints.gameActions())
                    if (a->text().contains(QStringLiteral("Hints")))
                        hintToggle = a;
                check(hintToggle != nullptr, "reversiGame: the board offers a Hints switch");

                const auto dotPixels = [&](bool large) {
                    Legibility::instance().setEnabled(large);
                    hintToggle->setChecked(true);
                    const QImage shown = renderOf(&hints);
                    hintToggle->setChecked(false);
                    const QImage hidden = renderOf(&hints);
                    hintToggle->setChecked(true);
                    int differing = 0;
                    for (int y = 0; y < shown.height(); ++y)
                        for (int x = 0; x < shown.width(); ++x)
                            if (shown.pixel(x, y) != hidden.pixel(x, y))
                                ++differing;
                    return differing;
                };

                if (hintToggle != nullptr) {
                    const int plainDots = dotPixels(false);
                    const int largeDots = dotPixels(true);
                    Legibility::instance().setEnabled(false);
                    std::printf("      reversiGame hint dots: %d pixels normal, %d large\n",
                                plainDots, largeDots);
                    check(plainDots > 0, "reversiGame: the board marks where you may play");
                    check(largeDots > plainDots,
                          "reversiGame: and large play makes those marks bigger, not just the caption");
                }
            }

            DraughtsView draughts;
            draughts.resize(560, 560);
            check(draughts.saveState().isEmpty(), "draughts: an unplayed game saves nothing");

            // Red starts at the bottom and moves up: pick up the man on the
            // third row from the bottom, then step it diagonally forward.
            clickAt(&draughts, cellCentre(&draughts, 5, 2), Qt::LeftButton);
            clickAt(&draughts, cellCentre(&draughts, 4, 3), Qt::LeftButton);
            check(pumpUntil([&draughts] { return draughts.turnLight().seat == 0; }, 20000),
                  "draughts: the engine replies and the turn comes back to you");
            // The reply travels to its square (GHUB-0065); photograph it landed.
            settle(&draughts, 5000);
            const QImage moved = renderOf(&draughts);
            const QByteArray draughtsSave = draughts.saveState();
            check(!draughtsSave.isEmpty(), "draughts: a game in progress is worth saving");

            DraughtsView draughtsResumed;
            draughtsResumed.resize(draughts.size());
            check(draughtsResumed.restoreState(draughtsSave), "draughts: and it reads back");
            pump(300);
            // Identical pictures mean the last-move marks came back too, which
            // is what tells you where the computer just went.
            check(renderOf(&draughtsResumed) == moved, "draughts: onto the very same board");
            check(!draughtsResumed.restoreState(QByteArray("twelve men short")),
                  "draughts: a corrupt save is refused");
            check(renderOf(&draughtsResumed) == moved,
                  "draughts: and refusing one changes nothing");

            {
                // Two capture chains from one square that finish on the SAME
                // square and take DIFFERENT men. The board used to play the
                // first one it found and drew the destination dot twice in the
                // same place, so nothing said a choice existed and the player
                // could not make it. The position is the one
                // draughtsTwoChainsCanEndOnOneSquare proves is legal.
                Legibility::instance().setEnabled(false);
                QByteArray blob;
                QDataStream out(&blob, QIODevice::WriteOnly);
                out.setVersion(QDataStream::Qt_6_0);
                out << quint32(1) << qint8(0) << qint8(0) << qint8(0) << qint8(0);
                std::array<qint8, 64> board {};
                const auto put = [&board](int row, int col, int piece) {
                    board[std::size_t(row * 8 + col)] = qint8(piece);
                };
                put(5, 2, 1);   // RedMan
                put(4, 1, 3);   // WhiteMan
                put(2, 1, 3);
                put(4, 3, 3);
                put(2, 3, 3);
                for (qint8 c : board)
                    out << c;

                DraughtsView choose;
                choose.resize(560, 560);
                QString said;
                QObject::connect(&choose, &GameView::statusChanged,
                                 [&said](const QString& t) { said = t; });
                check(choose.restoreState(blob), "draughts: the two-route position loads");

                // The position a draughts save carries, without the two bytes of
                // keyboard cursor it now ends with. The cursor is where the
                // player is LOOKING (GHUB-0168) and every click moves it, so a
                // whole-blob comparison stopped meaning "the board did not
                // change" the moment the cursor joined the blob.
                const auto positionOf = [](const QByteArray& blob) {
                    return blob.left(blob.size() - 2);
                };

                const QByteArray settled = positionOf(choose.saveState());
                clickAt(&choose, cellCentre(&choose, 5, 2), Qt::LeftButton);
                clickAt(&choose, cellCentre(&choose, 1, 2), Qt::LeftButton);
                check(positionOf(choose.saveState()) == settled,
                      "draughts: clicking a square two chains reach plays neither of them");
                check(said.contains(QStringLiteral("Two ways")),
                      "draughts: it asks which route instead of choosing for you");

                // (3,4) is the first landing square of the RIGHT-hand route.
                // Deliberately not the left one: the board's old arbitrary pick
                // was the left, so choosing that would agree with the bug and
                // the two checks below would pass either way.
                clickAt(&choose, cellCentre(&choose, 3, 4), Qt::LeftButton);
                const QByteArray after = positionOf(choose.saveState());
                check(after != settled, "draughts: naming the route plays it");

                // And it played THAT route: the two men on the right are still
                // standing, which is the whole point of being asked.
                QDataStream back(after);
                back.setVersion(QDataStream::Qt_6_0);
                quint32 version = 0;
                qint8 toMove = 0;
                qint8 human = 0;
                qint8 level = 0;
                qint8 hasLast = 0;
                back >> version >> toMove >> human >> level >> hasLast;
                if (hasLast == 1) {
                    qint8 r = 0;
                    qint8 c = 0;
                    back >> r >> c;
                    quint8 count = 0;
                    back >> count;
                    for (int i = 0; i < int(count) * 2; ++i)
                        back >> r;
                    back >> count;
                    for (int i = 0; i < int(count) * 2; ++i)
                        back >> r;
                }
                std::array<qint8, 64> now {};
                for (qint8& c : now)
                    back >> c;
                check(now[std::size_t(4 * 8 + 1)] == 3 && now[std::size_t(2 * 8 + 1)] == 3,
                      "draughts: and left standing the men the other route would have taken");
                check(now[std::size_t(4 * 8 + 3)] == 0 && now[std::size_t(2 * 8 + 3)] == 0,
                      "draughts: having taken the two the route you named was for");
            }

            {
                // GHUB-0169. Version 2 carries the draw rule's count at the
                // END, after the board, so a version 1 save -- the two-route
                // blob above, and tests/saves/Draughts.bin -- still loads with
                // the count at nought. This is the other half: a version 2
                // count survives the round trip and shows on the board, and a
                // count the game would already have been drawn at is refused.
                const auto blobWith = [](int sinceProgress) {
                    QByteArray blob;
                    QDataStream out(&blob, QIODevice::WriteOnly);
                    out.setVersion(QDataStream::Qt_6_0);
                    out << quint32(2) << qint8(0) << qint8(0) << qint8(0) << qint8(0);
                    std::array<qint8, 64> board {};
                    board[std::size_t(7 * 8 + 0)] = 2;   // RedKing
                    board[std::size_t(5 * 8 + 6)] = 1;   // RedMan
                    board[std::size_t(0 * 8 + 7)] = 4;   // WhiteKing
                    for (qint8 c : board)
                        out << c;
                    out << qint8(sinceProgress);
                    return blob;
                };

                DraughtsView quiet;
                quiet.resize(560, 560);
                QString said;
                QObject::connect(&quiet, &GameView::statusChanged,
                                 [&said](const QString& t) { said = t; });
                check(quiet.restoreState(blobWith(10)) && !said.contains(QStringLiteral("of 40")),
                      "draughts: far from the draw, the board does not count it down");
                check(quiet.restoreState(blobWith(70)), "draughts: a version 2 save loads");
                check(said.contains(QStringLiteral("35 of 40")),
                      "draughts: close to the draw, the board says how close");
                // The count follows the version, the four bytes of the game's
                // state (this one has no last move) and the squares.
                constexpr qsizetype kCountAt = 4 + 4 + 64;
                const QByteArray back = quiet.saveState();
                check(back.size() > kCountAt && qint8(back.at(kCountAt)) == 70,
                      "draughts: and the save writes the count back out");
                check(!quiet.restoreState(blobWith(80)),
                      "draughts: a save whose count has already reached the draw is refused");
                check(!quiet.restoreState(blobWith(-1)), "draughts: and so is a negative count");
            }
        }

        {
            Twenty48View slider;
            slider.resize(520, 560);
            check(slider.saveState().isEmpty(), "2048: an untouched board saves nothing");

            // Two tiles always move in at least one of the four directions, and
            // a direction that moves nothing costs nothing.
            for (Qt::Key key : { Qt::Key_Left, Qt::Key_Up, Qt::Key_Right, Qt::Key_Down })
                pressKey(&slider, key);
            settle(&slider, 3000); // the tiles slide into place (GHUB-0437)
            const QImage played = renderOf(&slider);
            const QByteArray saved = slider.saveState();
            check(!saved.isEmpty(), "2048: a board in progress is worth saving");

            Twenty48View resumed;
            resumed.resize(slider.size());
            const QImage brandNew = renderOf(&resumed);
            check(resumed.restoreState(saved), "2048: and it reads back");
            check(renderOf(&resumed) == played, "2048: onto the very same tiles");
            check(brandNew != played, "2048: which is not just a new board by another name");

            check(!resumed.restoreState(QByteArray("three thousand and forty-eight")),
                  "2048: a corrupt save is refused");
            check(renderOf(&resumed) == played, "2048: and refusing one changes nothing");

            // 2048 keeps no core of its own, so the check that stands in for a
            // pack check lives here: every tile has to be a power of two,
            // because nothing else can come out of a merge. A well-formed blob
            // holding a 3 is the only way to reach that path.
            QByteArray forged;
            QDataStream out(&forged, QIODevice::WriteOnly);
            out.setVersion(QDataStream::Qt_6_0);
            out << quint32(1) << qint32(4) << false;
            for (int i = 0; i < 16; ++i)
                out << qint32(i == 0 ? 3 : 0);
            check(!resumed.restoreState(forged), "2048: a tile that is not a power of two is refused");
            check(renderOf(&resumed) == played, "2048: and refusing that changes nothing either");
        }
        {
            // GHUB-0231, owner's call 2026-11-04: the best is saved as the
            // score passes it, as the status line already shows it, so
            // neither New Game nor Undo can lose it.
            const QString key = QStringLiteral("twenty48/best_score");
            Scores::instance().clear();
            QByteArray pair;
            QDataStream out(&pair, QIODevice::WriteOnly);
            out.setVersion(QDataStream::Qt_6_0);
            out << quint32(1) << qint32(0) << false;
            for (int i = 0; i < 16; ++i)
                out << qint32(i < 2 ? 2 : 0);
            Twenty48View board;
            board.resize(520, 560);
            check(board.restoreState(pair), "2048: a board of two 2s loads");
            pressKey(&board, Qt::Key_Left);
            check(Scores::instance().best(key) == 4,
                  "2048: a score passing the best is saved at once");
            QAction* newGame = nullptr;
            for (QAction* a : board.gameActions())
                if (a->text() == QStringLiteral("New Game"))
                    newGame = a;
            if (newGame != nullptr)
                newGame->trigger();
            check(newGame != nullptr && Scores::instance().best(key) == 4,
                  "2048: and New Game keeps it");
            Scores::instance().clear();
        }

        // ---- And the two that used to lose everything (GHUB-0007, GHUB-0009) ----
        //
        // Hearts and Sudoku were the last two long games with no save at all:
        // closing the app lost a hand of Hearts and a part-solved puzzle
        // outright. Neither keeps a move log, so both write the position and
        // the render is the proof it came back whole.
        {
            HeartsView table;
            table.resize(880, 660);
            const QImage dealt = renderOf(&table);
            const QByteArray saved = table.saveState();
            check(!saved.isEmpty(), "hearts: a hand in progress is worth saving");

            HeartsView resumed;
            resumed.resize(table.size());
            const QImage brandNew = renderOf(&resumed);
            check(resumed.restoreState(saved), "hearts: and it reads back");
            check(renderOf(&resumed) == dealt, "hearts: onto the very same hand");
            // The deal is random, so a fresh table is a different thirteen
            // cards -- which is what makes the line above mean something.
            check(brandNew != dealt, "hearts: which is not just a new deal by another name");

            check(!resumed.restoreState(QByteArray("thirteen tricks of nothing")),
                  "hearts: a corrupt save is refused");
            check(renderOf(&resumed) == dealt, "hearts: and refusing one changes nothing");

            // The count is what stands in for a pack check here: Hearts takes
            // four cards out of play with every trick collected, so it cannot
            // ask for the whole pack back. A well-formed blob claiming nine
            // tricks played while holding fifty-two cards is the only way to
            // reach that path, and without the count it would restore a full
            // hand into the endgame.
            QByteArray forged(saved);
            {
                QDataStream in(saved);
                in.setVersion(QDataStream::Qt_6_0);
                quint32 version = 0;
                in >> version;
                check(version == 2, "hearts: the save carries the version this check forges against");
            }
            // The trick count is one byte, six from the end of the engine's
            // block: phase, hand, current, leader, lastWinner, tricksPlayed,
            // heartsBroken, then the view's own tail. Version 2 added the
            // keyboard cursor at the very end (GHUB-0168).
            const int tail = 1 /*heartsBroken*/ + 4 + 1 + 1 + 1
                /*pile length + collect + announced + cursor*/;
            forged[forged.size() - tail - 1] = char(9);
            check(!resumed.restoreState(forged),
                  "hearts: a save whose cards do not match its trick count is refused");
            check(renderOf(&resumed) == dealt, "hearts: and refusing that changes nothing either");

            // The hand-over has a way out that is not New Game.
            //
            // nextHand() had exactly one caller, the hand-over box's accept
            // button, so pressing Close left the phase at HandOver with no
            // click accepted and nothing to press -- the match was over for
            // good. And saveState() stored that state, so it survived a
            // restart. There is a Next Hand action on the toolbar now, live
            // while the hand is over, sharing one path with the box.
            //
            // The position comes from an engine played out here rather than
            // from the view: thirteen tricks through the view means waiting on
            // its timers, and the view's save format is the engine's, so this
            // arrives at the same place.
            {
                HeartsEngine engine;
                int guard = 0;
                while (engine.phase() != HeartsEngine::Phase::HandOver && guard++ < 400) {
                    if (engine.phase() == HeartsEngine::Phase::Passing) {
                        for (int p = 0; p < HeartsEngine::kPlayers; ++p)
                            engine.setPass(p, engine.chooseAiPass(p));
                        engine.executePass();
                        continue;
                    }
                    if (engine.trickComplete()) {
                        engine.collectTrick();
                        continue;
                    }
                    engine.playCard(engine.currentPlayer(),
                                    engine.chooseAiCard(engine.currentPlayer()));
                }
                check(engine.phase() == HeartsEngine::Phase::HandOver,
                      "hearts: a hand played right out reaches the hand-over");

                QByteArray over;
                QDataStream out(&over, QIODevice::WriteOnly);
                out.setVersion(QDataStream::Qt_6_0);
                out << quint32(1);
                engine.save(out);
                // The view's blob is the engine's plus its own tail -- the
                // cards picked out to pass, and two flags. Writing only the
                // engine's half produces a blob restoreState refuses, which
                // looks exactly like the position being rejected.
                cardcodec::writePile(out, {});
                out << qint8(0) << qint8(0);

                HeartsView hearts;
                hearts.resize(900, 620);
                check(hearts.restoreState(over),
                      "hearts: and that position loads into the hearts");

                QAction* next = nullptr;
                for (QAction* a : hearts.gameActions())
                    if (a->text() == QStringLiteral("Next Hand"))
                        next = a;
                check(next != nullptr, "hearts: the toolbar offers Next Hand");
                if (next != nullptr) {
                    check(next->isEnabled(),
                          "hearts: and it is live while the hand is over, so Close does not "
                          "end the match");
                    next->trigger();
                    HeartsEngine after;
                    QDataStream in(hearts.saveState());
                    in.setVersion(QDataStream::Qt_6_0);
                    quint32 version = 0;
                    in >> version;
                    check(after.load(in) && after.phase() != HeartsEngine::Phase::HandOver,
                          "hearts: and triggering it deals the next hand");
                }

                // And the scores are on the table (GHUB-0220). A save made
                // after the box was closed stores it as announced, so a resume
                // shows no box, and the status bar is not read. What was left
                // was an empty table with every seat at (0) -- the card counts
                // -- and nothing saying what anyone had scored.
                struct ScoreProbe : HeartsView {
                    using HeartsView::scorePanelRect;
                    using HeartsView::scoreSummary;
                };
                QByteArray closed(over);
                closed[closed.size() - 1] = char(1); // announced: the box was seen
                ScoreProbe resumedOver;
                resumedOver.resize(900, 620);
                check(resumedOver.restoreState(closed),
                      "hearts: a hand-over whose box was closed loads");
                const QRectF panel = resumedOver.scorePanelRect();
                check(!panel.isNull() && QRectF(resumedOver.rect()).contains(panel),
                      "hearts: and its scores are on a panel on the table");
                const QImage shown = renderOf(&resumedOver);
                check(!panel.isNull()
                          && shown.pixelColor(QPoint(int(panel.left()) + 4, int(panel.center().y())))
                              == Theme::kCaptionPlate,
                      "hearts: and the panel is painted, not only placed");
                const QStringList seats { QStringLiteral("You"), QStringLiteral("West"),
                                          QStringLiteral("North"), QStringLiteral("East") };
                bool everySeat = true;
                for (int p = 0; p < HeartsEngine::kPlayers; ++p) {
                    const QString line = QStringLiteral("%1: %2 this hand, %3 total")
                                             .arg(seats[p])
                                             .arg(engine.handPoints(p))
                                             .arg(engine.total(p));
                    if (!resumedOver.scoreSummary().contains(line))
                        everySeat = false;
                }
                check(everySeat, "hearts: every seat's hand and total, as the save holds them");

                ScoreProbe dealing;
                dealing.resize(900, 620);
                check(dealing.scorePanelRect().isNull(),
                      "hearts: and a hand being played has no panel over it");
            }
        }

        {
            SudokuView puzzle;
            puzzle.resize(560, 600);
            // Something to come back TO: an answer, a pencil mark and the
            // cursor moved off centre. All three are what the save is for.
            pressKey(&puzzle, Qt::Key_Right);
            pressKey(&puzzle, Qt::Key_Down);
            for (int i = 0; i < SudokuGrid::kCells; ++i)
                pressKey(&puzzle, Qt::Key_5);
            const QImage worked = renderOf(&puzzle);
            const QByteArray saved = puzzle.saveState();
            check(!saved.isEmpty(), "sudoku: a puzzle in progress is worth saving");

            SudokuView resumed;
            resumed.resize(puzzle.size());
            const QImage brandNew = renderOf(&resumed);
            {
                QByteArray longGame = saved;
                QDataStream stream(&longGame, QIODevice::ReadWrite);
                stream.setVersion(QDataStream::Qt_6_0);
                SudokuGrid grid;
                stream.skipRawData(4);
                check(grid.load(stream), "sudoku clock fixture loads");
                stream.skipRawData(7);
                stream << qint64(360000000);
                SudokuView timed;
                check(timed.restoreState(longGame), "sudoku accepts 100 hours");
                timed.activate();
                pump(10);
                timed.deactivate();
                check(resumed.restoreState(timed.saveState()), "sudoku keeps 100 hours reloadable");
            }
            check(resumed.restoreState(saved), "sudoku: and it reads back");
            check(renderOf(&resumed) == worked, "sudoku: onto the very same grid");
            check(brandNew != worked, "sudoku: which is not just a new puzzle by another name");

            check(!resumed.restoreState(QByteArray("nine by nine of nothing")),
                  "sudoku: a corrupt save is refused");
            check(renderOf(&resumed) == worked, "sudoku: and refusing one changes nothing");

            // The toolbar has to agree with the board it is now sitting above,
            // and that is a different question from whether the board loaded.
            //
            // restoreState() sets four pieces of toolbar state and used to
            // re-check only one. The level radio came back on Easy for a Hard
            // puzzle -- cosmetic -- but Pencil and Show Errors displayed the
            // OPPOSITE of what was in force, which is worse than cosmetic: the
            // first press of either did nothing, because the action was already
            // in the state the press was asking for, so pressing Pencil to turn
            // it off left it on.
            //
            // Every value here is chosen to differ from a fresh board's, or the
            // check passes on a toolbar that was never synced at all.
            {
                const auto named = [](GameView& view, const char* name) -> QAction* {
                    for (QAction* a : view.gameActions())
                        if (a->text() == QString::fromUtf8(name))
                            return a;
                    return nullptr;
                };

                SudokuView set;
                set.resize(560, 600);
                QAction* hard = named(set, "Hard");
                QAction* pencil = named(set, "Pencil");
                QAction* errors = named(set, "Show Errors");
                check(hard != nullptr && pencil != nullptr && errors != nullptr,
                      "sudoku: the toolbar offers a level, Pencil and Show Errors");
                if (hard != nullptr && pencil != nullptr && errors != nullptr) {
                    hard->trigger();          // Easy on a fresh board
                    pencil->setChecked(true); // off on a fresh board
                    errors->setChecked(false); // on on a fresh board

                    const QByteArray blob = set.saveState();

                    // The level is REMEMBERED in QSettings, so a fresh view
                    // would come up on Hard anyway and the radio assertion
                    // below would pass against a restore that synced nothing.
                    // Measured: with the sync deleted it passed regardless.
                    // Put the stored level back to Easy, so the only thing that
                    // can move the radio is the restore.
                    QSettings().setValue(QStringLiteral("sudoku/level"),
                                         int(SudokuGrid::Level::Easy));

                    SudokuView back;
                    back.resize(set.size());
                    check(named(back, "Easy") != nullptr && named(back, "Easy")->isChecked(),
                          "sudoku: a fresh board starts on Easy, so the radio has somewhere to move from");
                    check(back.restoreState(blob),
                          "sudoku: a board with the toolbar moved reads back");
                    QAction* backHard = named(back, "Hard");
                    QAction* backPencil = named(back, "Pencil");
                    QAction* backErrors = named(back, "Show Errors");
                    check(backHard != nullptr && backHard->isChecked(),
                          "sudoku: the level radio shows the level that was restored");
                    check(backPencil != nullptr && backPencil->isChecked(),
                          "sudoku: Pencil shows pencil mode as actually in force");
                    check(backErrors != nullptr && !backErrors->isChecked(),
                          "sudoku: and Show Errors does too, so the first press is not swallowed");
                }
            }

            // Sudoku has no pack, so what refuses a board the game could not
            // have reached is the solution itself: it must be a completed grid,
            // and every clue must agree with it. A well-formed blob whose
            // solution repeats a digit in a row is the only way to reach that.
            QByteArray forged;
            QDataStream out(&forged, QIODevice::WriteOnly);
            out.setVersion(QDataStream::Qt_6_0);
            out << quint32(1);
            for (int pass = 0; pass < 3; ++pass) {
                for (int i = 0; i < SudokuGrid::kCells; ++i)
                    out << qint8(pass == 0 ? 1 : 0);   // a solution of all ones
            }
            for (int i = 0; i < SudokuGrid::kCells; ++i)
                out << quint16(0);
            out << qint8(0) << qint8(0) << qint8(0) << qint8(0) << qint8(1) << qint8(0)
                << qint8(0) << qint64(0);
            check(!resumed.restoreState(forged),
                  "sudoku: a save whose solution is not a solution is refused");
            check(renderOf(&resumed) == worked, "sudoku: and refusing that changes nothing either");
        }

        HeartsView hearts;
        check(paints(&hearts), "hearts view paints");

        {
            // One fixed deal, so a failure here can be replayed (GHUB-0212):
            // unseeded, every run played a different hand and no failure could
            // be looked at twice. Released at the end of the block, so the
            // checks after it still see fresh deals.
            // Re-picked by GHUB-0283: restoring a Canasta save no longer builds
            // a throwaway engine, which drew one seed from this sequence, so
            // the old seed's hand now ends before your third turn.
            pinDealSeed(20261205);
            CanastaView canasta;
            canasta.resize(1000, 740);
            check(paints(&canasta), "canasta view paints");

            QString status;
            QObject::connect(&canasta, &GameView::statusChanged,
                             [&status](const QString& s) { status = s; });
            // What the hub does on opening a game, and what makes it report in.
            canasta.activate();

            // The deal is animated, so the table only settles after the cards
            // have finished flying.
            const QImage dealing = renderOf(&canasta);
            // hasPendingAnimation() is what the every-game legibility block
            // settles on before it measures anything. A signal stuck at false
            // would turn that wait into a no-op that still looks like it works,
            // and the block would go back to measuring a board frozen mid-deal
            // — which is what reddened both CI legs. So prove it rises here.
            check(canasta.hasPendingAnimation(),
                  "canasta: the table reports cards in flight while it is dealing");
            // Until the picture has changed, which is all the check below asks
            // of the deal (GHUB-0342, tests-28); a fixed 2.5 s was a guess.
            pumpUntil([&canasta, &dealing] { return renderOf(&canasta) != dealing; }, 2500);
            const QImage dealt = renderOf(&canasta);
            check(dealing != dealt, "canasta: the deal animates rather than appearing at once");
            // A bounded wait for the FALLING edge, not an assertion at a fixed
            // instant. The computers carry on playing once the deal is over and
            // every AI move puts more cards in the air, so "no flights at
            // 2500ms" is a race — it failed one run in six. What has to be true
            // is that the signal comes back down, or the every-game block's
            // settle loop would spin to its budget.
            const auto reportsNoneEventually = [&canasta] {
                for (int i = 0; i < 60; ++i) {
                    if (!canasta.hasPendingAnimation())
                        return true;
                    pump(50);
                }
                return false;
            };
            check(reportsNoneEventually(),
                  "canasta: and reports none once they have landed");

            check(status.contains(QStringLiteral("Classic")),
                  "canasta: the status line names the rule set in force");
            check(status.contains(QStringLiteral("to open")),
                  "canasta: the status line says what it takes to open");

            // Every toolbar control the game promises.
            QStringList actions;
            for (QAction* a : canasta.gameActions())
                if (!a->isSeparator())
                    actions << a->text();
            std::printf("      canasta actions: %s\n", qPrintable(actions.join(QStringLiteral(", "))));
            // Meld is deliberately absent: laying cards down is a button on the
            // table, because the toolbar is the far corner of the window from
            // the hand you are laying down.
            check(!actions.contains(QStringLiteral("Meld")),
                  "canasta: melding is not a toolbar action");
            for (const char* wanted : { "New Game", "Discard", "Sort", "Easy", "Hard",
                                        "Expert", "Classic", "House", "Expert partner", "Hints" }) {
                check(actions.contains(QString::fromUtf8(wanted)),
                      qPrintable(QStringLiteral("canasta: the toolbar offers %1")
                                     .arg(QString::fromUtf8(wanted))));
            }
            const bool hasTarget = std::any_of(actions.begin(), actions.end(), [](const QString& s) {
                return s.startsWith(QStringLiteral("Play to"));
            });
            check(hasTarget, "canasta: the toolbar offers other target scores");
            // The Help page names the same targets as the toolbar, built from one list (GHUB-0413).
            {
                const QString help = canasta.rulesText();
                check(help.contains(QStringLiteral("Play to 1000, 2000, 3000 or 5000:"))
                          && help.contains(QStringLiteral("played to 5000 unless"))
                          && !help.contains(QStringLiteral("%1")) && !help.contains(QStringLiteral("%2")),
                      "canasta: the Help text names the target scores, with no placeholder left");
            }

            // Clicking a card in your hand picks it up, which must change the
            // picture; clicking it again puts it back.
            // The board only takes hand clicks on the human's turn, so wait for
            // it. Without this the check races the three computer seats and
            // fails whenever they are still playing.
            const auto waitForYourTurn = [&status] {
                for (int i = 0; i < 60 && !status.contains(QStringLiteral("Your turn"))
                     && !status.contains(QStringLiteral("Lay down"));
                     ++i)
                    pump(200);
                return status.contains(QStringLiteral("Your turn"))
                    || status.contains(QStringLiteral("Lay down"));
            };
            check(waitForYourTurn(), "canasta: the turn comes round to you");

            // Cards may still be in the air when the turn passes, and the board
            // ignores clicks until they land. Settled means two renders in a
            // row that match.
            const auto waitUntilStill = [&canasta] {
                QImage last = renderOf(&canasta);
                for (int i = 0; i < 30; ++i) {
                    pump(120);
                    const QImage now = renderOf(&canasta);
                    if (now == last)
                        return true;
                    last = now;
                }
                return false;
            };
            check(waitUntilStill(), "canasta: the table settles once the cards land");

            const QPointF card(canasta.width() / 2.0, canasta.height() - 60.0);
            const QImage idle = renderOf(&canasta);
            clickAt(&canasta, card, Qt::LeftButton);
            const QImage picked = renderOf(&canasta);
            check(idle != picked, "canasta: clicking a card in hand lifts it");
            clickAt(&canasta, card, Qt::LeftButton);
            check(renderOf(&canasta) != picked, "canasta: clicking it again puts it back");

            // ---- GHUB-0018: one step back ----
            //
            // Asserted on the SAVE BLOB, not on pixels. The blob IS the
            // position -- engine, rule set, and the seats' per-hand budget --
            // so "the table came back" is byte equality rather than a picture
            // that could match for other reasons. It is also the thing undo is
            // built on, so a round trip that does not come back byte for byte
            // is the defect itself.
            {
                QAction* undoAction = nullptr;
                for (QAction* a : canasta.gameActions()) {
                    if (a->text() == QStringLiteral("Undo"))
                        undoAction = a;
                }
                check(undoAction != nullptr, "canasta: there is an Undo on the toolbar");
                check(undoAction != nullptr && !undoAction->isEnabled(),
                      "canasta: greyed out while there is nothing to take back");

                const QPointF stockPile(canasta.width() * 0.5 - 60.0, canasta.height() * 0.47);
                const QByteArray beforeDraw = canasta.saveState();
                const QRect strip(0, canasta.height() / 2, canasta.width(), canasta.height() / 6);
                const QImage thrown = renderOf(&canasta).copy(strip);
                check(!beforeDraw.isEmpty(), "canasta: the position can be written down");
                clickAt(&canasta, stockPile, Qt::LeftButton);
                settle(&canasta, 20000);
                check(canasta.saveState() != beforeDraw, "canasta: drawing moves the game on");
                check(undoAction != nullptr && undoAction->isEnabled(),
                      "canasta: and Undo lights up once there is a move to take back");

                if (undoAction != nullptr)
                    undoAction->trigger();
                pump(300);
                // Less the keyboard cursor's two trailing bytes (GHUB-0168): the
                // click that drew moved the cursor onto the stock first, and
                // Undo puts back the position the move was made from, cursor
                // there included. The cards are what this check is about.
                check(renderOf(&canasta).copy(strip) == thrown,
                      "canasta: undo restores the throw in the centre strip");
                check(canasta.saveState().chopped(2) == beforeDraw.chopped(2),
                      "canasta: undo puts the table back exactly as it was");
                check(canasta.cursorSpot() == QPoint(0, CanastaView::kCentreRow),
                      "canasta: with the cursor on the stock the draw was made from");
                check(undoAction != nullptr && !undoAction->isEnabled(),
                      "canasta: and one step is all there is -- nothing left to take back");

                // The case the item was filed for, and the one the draw above
                // cannot reach: a mis-clicked DISCARD. Discarding ends your
                // turn, so by the time you see the mistake the other three
                // have played -- and taking your card back has to take their
                // replies back with it. ReversiView::undo has always done
                // this; the blob is what proves Canasta does.
                QAction* discardAction = nullptr;
                for (QAction* a : canasta.gameActions()) {
                    if (a->text() == QStringLiteral("Discard"))
                        discardAction = a;
                }
                clickAt(&canasta, stockPile, Qt::LeftButton);  // draw again
                settle(&canasta, 20000);
                const QPointF handCard(canasta.width() / 2.0, canasta.height() - 60.0);
                clickAt(&canasta, handCard, Qt::LeftButton);   // lift one
                const QByteArray beforeThrow = canasta.saveState();
                if (discardAction != nullptr && discardAction->isEnabled())
                    discardAction->trigger();
                // Until the turn has passed the first computer, so at least one
                // has answered, which is the whole point of the case.
                check(pumpUntil([&canasta] {
                          const int seat = canasta.turnLight().seat;
                          return seat != 0 && seat != 1;
                      }, 20000),
                      "canasta: after your throw at least one computer answers");
                const bool theyReplied = canasta.saveState() != beforeThrow;
                check(theyReplied, "canasta: the throw passes the turn and the table moves on");

                if (undoAction != nullptr && undoAction->isEnabled())
                    undoAction->trigger();
                pump(300);
                check(canasta.saveState() == beforeThrow,
                      "canasta: taking a throw back takes the computers' replies with it");
            }

            // The undo above left the turn after its draw, so a click on the
            // stock here would be a second draw, which the table now refuses
            // out loud (GHUB-0296) -- and the panel check below needs a quiet
            // table. The draw itself is "drawing moves the game on" above.
            const QPointF stock(canasta.width() * 0.5 - 60.0, canasta.height() * 0.47);
            const QPointF pile(canasta.width() * 0.5 + 60.0, canasta.height() * 0.47);

            // ---- GHUB-0040: a refused move says why ON THE TABLE ----
            // The status bar still carries the sentence, but the owner never
            // looks there, so the contract under test is the panel: it is
            // absent while there is nothing to say, it appears above the hand
            // where the click happened, and it survives every click that is
            // not itself a move — reading it slowly is the whole point.
            check(waitUntilStill(), "canasta: the table settles before the refusal check");
            check(canasta.messageRect().isNull(),
                  "canasta: with nothing to say the table shows no message panel");

            const QImage quiet = renderOf(&canasta);
            // Throwing a card away with nothing picked up is refused every
            // time, whatever the deal — no seed hunting, no engine setup.
            clickAt(&canasta, pile, Qt::LeftButton);
            const QRectF said = canasta.messageRect();
            check(!said.isNull(), "canasta: a refused move puts its reason on the table");
            check(said.top() > 0.0 && said.left() > 0.0 && said.right() < canasta.width()
                      && said.bottom() < card.y(),
                  "canasta: and it sits above your hand, inside the table");
            check(renderOf(&canasta) != quiet, "canasta: the table repaints to show it");

            // An idle click used to wipe it: mousePressEvent cleared the
            // message before working out what had been clicked.
            clickAt(&canasta, QPointF(canasta.width() * 0.06, canasta.height() * 0.5),
                    Qt::LeftButton);
            check(canasta.messageRect() == said,
                  "canasta: an idle click leaves the message where it is");

            // Making a move of your own is what takes it away.
            clickAt(&canasta, card, Qt::LeftButton);
            pump(80);
            clickAt(&canasta, pile, Qt::LeftButton);
            pumpUntil([&canasta] { return canasta.messageRect().isNull(); }, 5000);
            check(canasta.messageRect().isNull(),
                  "canasta: a move of your own is what clears it");

            // Play a stretch of the hand for real: draw, pick a card, throw it,
            // and let the three computer seats answer. A rule that stalls a
            // turn shows up here as a table that stops changing. Each turn
            // waits twice, for the turn to come round and for the cards to
            // land, since the board ignores clicks until both hold. The old
            // fixed waits were shorter than a round, so most of their clicks
            // landed on a computer's turn and did nothing (GHUB-0206).
            const auto stockLeft = [&status] {
                const int at = status.lastIndexOf(QStringLiteral("stock "));
                return at < 0 ? -1 : status.mid(at + 6).split(QChar(' ')).first().toInt();
            };
            const int stockAtStart = stockLeft();
            // Two rounds are enough to show the turn comes round and the stock keeps
            // moving; the third cost most of the block's time and proved nothing the
            // second had not (GHUB-0336). A round counts only once the throw was
            // accepted, which shows as the turn leaving seat 0: counting the loop
            // passes let a refused throw read as three good turns.
            int yourTurns = 0;
            QElapsedTimer loopTime;
            loopTime.start();
            for (int turn = 0; turn < 2; ++turn) {
                // Which wait ran out, whose turn it was and after how long:
                // the three sightings so far could not tell a stalled seat
                // from a slow machine, and the next one should.
                QElapsedTimer round;
                round.start();
                const bool cameBack =
                    pumpUntil([&canasta] { return canasta.turnLight().seat == 0; }, 20000);
                if (!cameBack || !settle(&canasta, 20000)) {
                    std::printf("      canasta: turn %d %s after %lld ms, seat %d to play: %s\n",
                                turn + 1,
                                cameBack ? "never settled" : "never came back to you",
                                static_cast<long long>(round.elapsed()),
                                canasta.turnLight().seat, qPrintable(status));
                    break;
                }
                clickAt(&canasta, stock, Qt::LeftButton);
                settle(&canasta, 20000);
                clickAt(&canasta, QPointF(canasta.width() / 2.0, canasta.height() - 60.0),
                        Qt::LeftButton);
                pump(80);
                clickAt(&canasta, pile, Qt::LeftButton);
                if (!pumpUntil([&canasta] { return canasta.turnLight().seat != 0; }, 20000)) {
                    std::printf("      canasta: turn %d: the throw was not taken, seat %d still to play: %s\n",
                                turn + 1, canasta.turnLight().seat, qPrintable(status));
                    break;
                }
                ++yourTurns;
            }
            const int stockAtEnd = stockLeft();
            std::printf("      canasta: stock went %d -> %d over %d of your turns, in %lld ms\n",
                        stockAtStart, stockAtEnd, yourTurns, static_cast<long long>(loopTime.elapsed()));
            check(yourTurns == 2, "canasta: the turn comes back to you, round after round");
            check(stockAtEnd >= 0 && stockAtEnd < stockAtStart,
                  "canasta: play keeps moving through the stock rather than stalling");
            check(paints(&canasta), "canasta: the table still paints mid-hand");
            unpinDealSeed();
        }

        PinballView pinball;
        check(paints(&pinball), "pinball view paints");

        // GHUB-0232. The Launch button sounds like Space and a click do, and
        // letting go of the mouse lowers only the flipper the mouse raised.
        {
            PinballView table;
            table.resize(460, 760);
            QAction* launch = nullptr;
            for (QAction* a : table.gameActions())
                if (a->text() == QStringLiteral("Launch"))
                    launch = a;
            check(launch != nullptr && table.table().ballInLane(),
                  "pinball: a ball waits in the lane for the Launch button");
            if (launch != nullptr) {
                Sound::instance().play(Sound::kClick);
                launch->trigger();
                check(Sound::instance().lastRequested() == QLatin1String(Sound::kLaunch),
                      "pinball: the Launch button plays the launch sound");
            }
            check(!table.table().ballInLane(), "pinball: and the ball is in play");

            QKeyEvent leftDown(QEvent::KeyPress, Qt::Key_Left, Qt::NoModifier);
            QCoreApplication::sendEvent(&table, &leftDown);
            // Press and release SEPARATELY (tests-37): clickAt sends both at
            // once, so "the mouse raises the right flipper" was never observed.
            const QPointF mouseAt(table.width() * 0.75, table.height() * 0.5);
            QMouseEvent mouseDown(QEvent::MouseButtonPress, mouseAt, table.mapToGlobal(mouseAt),
                                  Qt::LeftButton, Qt::LeftButton, Qt::NoModifier);
            QCoreApplication::sendEvent(&table, &mouseDown);
            check(table.table().rightFlipper().pressed, "pinball: the mouse raises the right flipper");
            QMouseEvent mouseUp(QEvent::MouseButtonRelease, mouseAt, table.mapToGlobal(mouseAt),
                                Qt::LeftButton, Qt::NoButton, Qt::NoModifier);
            QCoreApplication::sendEvent(&table, &mouseUp);
            check(table.table().leftFlipper().pressed,
                  "pinball: releasing the mouse leaves a key-held flipper up");
            check(!table.table().rightFlipper().pressed,
                  "pinball: and lowers the flipper the mouse raised");
            QKeyEvent leftUp(QEvent::KeyRelease, Qt::Key_Left, Qt::NoModifier);
            QCoreApplication::sendEvent(&table, &leftUp);
            check(!table.table().leftFlipper().pressed,
                  "pinball: letting go of the key lowers it");

            // GHUB-0306. A key let go of while the game-over box had focus
            // never reaches the table, so New Game must drop every hold.
            {
                PinballView held;
                QKeyEvent zDown(QEvent::KeyPress, Qt::Key_Z, Qt::NoModifier);
                QCoreApplication::sendEvent(&held, &zDown);
                check(held.table().leftFlipper().pressed, "pinball: Z raises the left flipper");
                for (QAction* a : held.gameActions())
                    if (a->text() == QStringLiteral("New Game"))
                        a->trigger();
                check(!held.table().leftFlipper().pressed,
                      "pinball: a new game starts with the flippers down");
                QKeyEvent zAgain(QEvent::KeyPress, Qt::Key_Z, Qt::NoModifier);
                QCoreApplication::sendEvent(&held, &zAgain);
                QKeyEvent zUp(QEvent::KeyRelease, Qt::Key_Z, Qt::NoModifier);
                QCoreApplication::sendEvent(&held, &zUp);
                check(!held.table().leftFlipper().pressed,
                      "pinball: and one press and release after it leaves the flipper down");
            }

            // GHUB-0234, owner's call 2026-11-04: right Shift works the right
            // flipper. Qt gives both Shifts one key code; only the scan code
            // tells them apart, and it differs by platform.
#ifdef Q_OS_WIN
            constexpr quint32 kRightShiftScan = 0x36;
            constexpr quint32 kLeftShiftScan = 0x2A;
#else
            constexpr quint32 kRightShiftScan = 62;
            constexpr quint32 kLeftShiftScan = 50;
#endif
            const auto shift = [&table](QEvent::Type type, quint32 scan) {
                QKeyEvent e(type, Qt::Key_Shift, Qt::NoModifier, scan, 0, 0);
                QCoreApplication::sendEvent(&table, &e);
            };
            shift(QEvent::KeyPress, kRightShiftScan);
            check(table.table().rightFlipper().pressed && !table.table().leftFlipper().pressed,
                  "pinball: right Shift works the right flipper");
            shift(QEvent::KeyRelease, kRightShiftScan);
            check(!table.table().rightFlipper().pressed, "pinball: and letting go lowers it");
            shift(QEvent::KeyPress, kLeftShiftScan);
            check(table.table().leftFlipper().pressed && !table.table().rightFlipper().pressed,
                  "pinball: left Shift works the left flipper");
            shift(QEvent::KeyRelease, kLeftShiftScan);
        }
    }

    // Before the hub below is built: it stays open to the end of main(), and
    // would take the refusal this check waits for (GHUB-0450).
    refusedBestScoreIsNotKept();

    // ---- The hub opens each game and comes back ----
    HubWindow hub;
    hub.resize(900, 700);
    hub.show();
    pump(200);

    QLabel* status = statusLabel(&hub);
    check(status != nullptr, "the hub has a status line");

    const QList<QPushButton*> tiles = hubTiles(&hub);
    // One tile per registered game, whatever the count has grown to.
    const int expected = hub.gameNames().size();
    std::printf("      hub registers %d games\n", expected);
    check(tiles.size() == expected, "the hub shows a tile for every game");

    // A tile paints its own miniature and carries no text, so without an
    // accessible name QAccessibleButton has nothing to report and a screen
    // reader meets fourteen unnamed buttons on the first page of the app.
    // Checked against the registered names rather than a count, so a tile that
    // is named after the wrong game fails too.
    {
        QStringList named;
        for (QPushButton* tile : tiles)
            if (!tile->accessibleName().isEmpty())
                named << tile->accessibleName();
        named.sort();
        QStringList wanted = hub.gameNames();
        wanted.sort();
        check(named == wanted, "every tile carries the accessible name of the game it opens");

        bool described = true;
        for (QPushButton* tile : tiles)
            if (tile->accessibleDescription().isEmpty())
                described = false;
        check(described, "and a description a screen reader can read after it");
    }

    int opened = 0;
    int withView = 0;
    for (QPushButton* tile : tiles) {
        tile->click();
        pump(150);
        // Opening a game must put a GameView on screen and give the toolbar
        // that game's own actions (tests-37: the view was fetched and ignored).
        auto* view = qobject_cast<GameView*>(hub.centralWidget()->findChild<GameView*>(
            QString(), Qt::FindDirectChildrenOnly));
        if (view != nullptr && !view->gameActions().isEmpty())
            ++withView;
        ++opened;
    }
    check(opened == expected, "every tile opens without crashing");
    check(withView == expected, "and every tile puts a game view with its own actions on screen");

    // And "All Games" actually comes back. The tile grid is a grandchild of the
    // QStackedWidget rather than a page of it (it sits inside a QScrollArea), and
    // setCurrentWidget() on a widget the stack does not hold does nothing at all
    // and says nothing — a dead back button that every other check passes around.
    {
        QAction* back = nullptr;
        for (QAction* a : hub.findChildren<QAction*>()) {
            if (a->text().contains(QStringLiteral("All Games")))
                back = a;
        }
        check(back != nullptr, "the hub has an All Games action");
        if (back != nullptr) {
            tiles.first()->click();
            pump(120);
            const bool inGame = hub.centralWidget()->findChild<QWidget*>(
                                    QStringLiteral("gamesHubTileGrid"))
                                    ->isVisibleTo(&hub)
                == false;
            back->trigger();
            pump(120);
            check(inGame
                      && hub.centralWidget()
                             ->findChild<QWidget*>(QStringLiteral("gamesHubTileGrid"))
                             ->isVisibleTo(&hub),
                  "All Games goes back to the tile grid");
        }
    }

    // Pinball runs a physics timer; let it spin so a bad step would surface.
    // Opened BY NAME: the last tile in the list is whatever the grid ends on,
    // and the claim is about the physics timer (tests-37).
    hub.openGameNamed(QStringLiteral("Pinball"));
    pump(400);
    check(hub.findChild<PinballView*>() != nullptr,
          "pinball survives 400ms of live updates");

    // ---- A chosen setting outlives the game it was chosen for ----
    //
    // Both of these already survived inside a SAVED game and only there:
    // Canasta writes m_useHouse into its blob, Minesweeper writes m_level into
    // its own. But saveState() returns an empty blob for a game that is over —
    // that is how a finished game avoids resuming onto its own final scores —
    // and an empty state clears the stored one. So the setting was kept
    // precisely as long as the game was unfinished, and a player who finished a
    // hand under House rules, or won on Expert, came back to Classic and
    // Intermediate.
    //
    // Each block is written the way a player meets it: choose, close, reopen.
    // Asserting the QSettings key alone would pass on a build that writes it
    // and never reads it back, which is half the defect.
    {
        const auto actionNamed = [](GameView& view, const char* name) -> QAction* {
            for (QAction* a : view.gameActions())
                if (a->text() == QString::fromUtf8(name))
                    return a;
            return nullptr;
        };

        // ---- canastaRemembersItsRuleSet ----
        {
            QSettings().remove(QStringLiteral("canasta/useHouse"));
            {
                CanastaView fresh;
                check(actionNamed(fresh, "Classic") != nullptr
                          && actionNamed(fresh, "Classic")->isChecked(),
                      "canasta: with nothing stored a table opens on Classic");
                actionNamed(fresh, "House")->trigger();
            }
            {
                CanastaView reopened;
                check(actionNamed(reopened, "House")->isChecked()
                          && !actionNamed(reopened, "Classic")->isChecked(),
                      "canasta: a table opened later is still on House, and the "
                      "toolbar says so");
            }
            // And back, so the memory is not one-way — the failure a player
            // would hit is being stuck on the set they tried once.
            {
                CanastaView reopened;
                actionNamed(reopened, "Classic")->trigger();
            }
            {
                CanastaView again;
                check(actionNamed(again, "Classic")->isChecked(),
                      "canasta: and choosing Classic again is remembered too");
            }
            QSettings().remove(QStringLiteral("canasta/useHouse"));
        }

        // ---- minesweeperRemembersItsDifficulty ----
        {
            {
                QSettings().remove(QStringLiteral("minesweeper/level"));
                MinesweeperView fresh;
                check(!QSettings().contains(QStringLiteral("minesweeper/level")), "opening mines preserves settings");
                check(!fresh.refusedSaveText().isEmpty(), "mines explains refusal");
                actionNamed(fresh, "Expert")->trigger();
            }
            {
                MinesweeperView reopened;
                check(actionNamed(reopened, "Expert")->isChecked(),
                      "minesweeper: a field opened later is still Expert");
                // The level actually in play, not just the tick: newGame() sizes
                // the field from m_level, so a build that restored the tick and
                // not the field would pass on the assertion above alone.
                check(reopened.saveState().isEmpty(),
                      "minesweeper: and an undug field stores nothing, so the "
                      "difficulty is not riding on a saved game");
                actionNamed(reopened, "Beginner")->trigger();
            }
            {
                MinesweeperView again;
                check(actionNamed(again, "Beginner")->isChecked(),
                      "minesweeper: and a different choice replaces it");
            }
            QSettings().remove(QStringLiteral("minesweeper/level"));
        }
    }

    // ---- sudokuMarksFitAnyFont ----
    //
    // The mark size is solved against the font in hand rather than tuned, and
    // this is the check that says so. A tuned 0.29 passed on this machine, at
    // 0.685 of an em, and failed the Windows CI leg on Segoe UI at 0.728 —
    // measured on the real box, along with Arial 0.731 and Tahoma 0.760. So a
    // green run here proved nothing about the platform it broke on.
    //
    // The families below are whatever this machine has, sampled across the
    // list: locally they span 0.49 to 0.99 of an em, which is far past
    // anything a desktop would choose as a UI font and comfortably brackets
    // every Windows candidate. Symbol fonts with no digits are skipped rather
    // than counted — there is nothing to fit — and the count is REPORTED, not
    // asserted: windows-2022 has an empty font database, and a count there
    // describes the runner rather than the code (code-traps.md).
    {
        Legibility::instance().setEnabled(true);
        SudokuView sudoku;
        sudoku.resize(sudoku.minimumSize());
        const QFont original = sudoku.font();

        // The floor the solve never goes below: the plain-play size, which is
        // what markPointSize() answers with large play off.
        Legibility::instance().setEnabled(false);
        const double floorPt = sudoku.markPointSize();
        Legibility::instance().setEnabled(true);

        const QStringList families = QFontDatabase::families();
        const int stride = std::max(1, int(families.size()) / 12);
        int exercised = 0;
        int misfit = 0;
        int floored = 0;
        int belowFloor = 0;
        int timid = 0;
        for (int i = 0; i < families.size(); i += stride) {
            QFont probe(families.at(i));
            probe.setPointSizeF(100.0);
            probe.setBold(true);
            if (QFontMetricsF(probe).tightBoundingRect(QStringLiteral("0123456789")).height()
                <= 0.0)
                continue;

            sudoku.setFont(QFont(families.at(i)));
            const double points = sudoku.markPointSize();
            const bool fits = sudoku.marksFitCell();
            const bool grows = sudoku.marksFitAt(points * 1.12);
            const bool atFloor = points <= floorPt;
            if (points < floorPt)
                ++belowFloor;
            if (!fits && atFloor)
                ++floored;
            else if (!fits)
                ++misfit;
            if (grows)
                ++timid;
            // Name the family, so a red run says which font rather than how many.
            if (!fits || grows)
                std::printf("      sudoku: %s %s at %.2f pt\n",
                            qPrintable(families.at(i)),
                            fits ? "could grow"
                                 : atFloor ? "does not fit even at the floor"
                                           : "does not fit",
                            points);
            ++exercised;
        }
        sudoku.setFont(original);

        // Reported, never asserted — third time lucky on this exact mistake.
        // windows-2022 under the offscreen platform returns an EMPTY font
        // database and measures its default face at 0.997 of an em, essentially
        // the full em box, which is a headless stub rather than a typeface. So
        // this loop legitimately exercises nothing there, and any minimum
        // demanded of it fails on the environment rather than on the code.
        //
        // Nothing is lost by not asserting it: the block above runs against the
        // real default font on every platform and asserts both fit and
        // maximality, so an empty loop here cannot leave the solve unchecked.
        // What this block adds is BREADTH, and breadth is exactly the thing a
        // machine either has or does not.
        //
        // The same goes for a font whose digits are too tall even at the floor.
        // Noto Sans CJK JP draws them 10 px tall on a 9 px em at 7 pt, so in the
        // smallest cell no size the solve may choose fits its share (GHUB-0207).
        // The solve keeps the floor rather than shrink below plain play, which
        // is the code's promise and is asserted; that some installed font
        // cannot meet the share at the floor is the machine's, and is reported.
        std::printf("      sudoku: mark size solved against %d font families, "
                    "%d too tall to fit even at the floor\n", exercised, floored);
        check(misfit == 0,
              "sudoku: the solved mark fits its cell third in every font tried that "
              "fits at all above the floor, however tall that font draws a digit");
        check(belowFloor == 0,
              "sudoku: and is never smaller than the plain-play size, even in a font "
              "too tall to fit at it");
        check(timid == 0,
              "sudoku: and is the largest that fits in each of them, rather than a size "
              "that merely happens to be safe");

        Legibility::instance().setEnabled(false);
    }


    // ---- The donate entry, and the every-150th-launch prompt ----
    //
    // The links are generated from .github/FUNDING.yml at configure time, so
    // the interesting failures are not "is the URL right" — the build cannot
    // produce a wrong one — but "did the generator quietly drop a link", "does
    // the prompt fire exactly once at 150", and "can it be turned off".
    {
        QSettings settings;
        settings.remove(QStringLiteral("donate"));

        check(funding::kLinkCount > 0, "donate: the build generated at least one funding link");

        bool linksWellFormed = true;
        for (const funding::Link& link : funding::kLinks) {
            if (QString::fromLatin1(link.label).isEmpty()
                || !QString::fromLatin1(link.url).startsWith(QStringLiteral("https://")))
                linksWellFormed = false;
        }
        check(linksWellFormed,
              "donate: every generated link has a name to read and an https address");

        // Independently of the generator: count the funding keys the repository
        // actually declares and demand the same number of entries. A key the
        // CMake loop has no rule for already fails the build, so this is the
        // second guard on the same thing — a link that exists on the sponsor
        // button and not in the app.
        QFile funding(QStringLiteral(GAMESHUB_SOURCE_DIR "/.github/FUNDING.yml"));
        if (funding.open(QIODevice::ReadOnly | QIODevice::Text)) {
            int declared = 0;
            while (!funding.atEnd()) {
                const QString line = QString::fromUtf8(funding.readLine()).trimmed();
                if (!line.isEmpty() && !line.startsWith(QLatin1Char('#')))
                    ++declared;
            }
            std::printf("      donate: FUNDING.yml declares %d links, the build carries %d\n",
                        declared, funding::kLinkCount);
            check(declared == funding::kLinkCount,
                  "donate: the app offers exactly the links the repository declares");
        } else {
            check(false, "donate: .github/FUNDING.yml is readable from the source tree");
        }

        // The off-by-one everyone remembers, in both directions: a prompt every
        // launch, or one that never arrives.
        int prompts = 0;
        for (int launch = 1; launch <= 600; ++launch) {
            if (donate::launchOwesPrompt(launch))
                ++prompts;
        }
        check(prompts == 4, "donate: 600 launches owe exactly four prompts");
        check(!donate::launchOwesPrompt(149) && donate::launchOwesPrompt(150)
                  && !donate::launchOwesPrompt(151),
              "donate: 149 does not ask, 150 asks, 151 does not ask again");
        check(!donate::launchOwesPrompt(0),
              "donate: a launch count of zero owes nothing, so a fresh install is not asked");

        // The counter is written as it is read, so a process that is killed
        // still counted. Reading it back through a second QSettings is the only
        // check that means anything on Windows, where there is no settings file
        // to look at.
        settings.remove(QStringLiteral("donate"));
        settings.sync();
        const int first = donate::recordLaunch();
        const int second = donate::recordLaunch();
        check(first == 1 && second == 2, "donate: the launch counter starts at one and climbs");
        check(QSettings().value(QStringLiteral("donate/launches")).toInt() == 2,
              "donate: the count is on disk as it is taken, not at exit");

        // 149 -> 150 -> 151 through the real stored counter.
        QSettings().setValue(QStringLiteral("donate/launches"), donate::kPromptEvery - 2);
        const bool at149 = donate::recordLaunchAndAsk();
        const bool at150 = donate::recordLaunchAndAsk();
        const bool at151 = donate::recordLaunchAndAsk();
        check(!at149 && at150 && !at151,
              "donate: crossing the 150th launch shows the prompt exactly once");

        // Turned off, it stays off — and the counter keeps climbing underneath,
        // so turning it back on does not fire immediately.
        donate::setAsksEnabled(false);
        QSettings().setValue(QStringLiteral("donate/launches"), donate::kPromptEvery - 1);
        const bool silenced = donate::recordLaunchAndAsk();
        check(!silenced, "donate: \"don't ask again\" silences the 150th launch");
        check(QSettings().value(QStringLiteral("donate/launches")).toInt() == donate::kPromptEvery,
              "donate: and the count still advances while it is silenced");
        donate::setAsksEnabled(true);

        // The dialog itself. It is never allowed to open a browser on its own,
        // so nothing here presses a link button — what is checked is that every
        // link is offered by name.
        {
            DonateDialog prompt(true, nullptr);
            const QList<QPushButton*> buttons = prompt.findChildren<QPushButton*>();
            int named = 0;
            for (const funding::Link& link : funding::kLinks) {
                for (QPushButton* b : buttons) {
                    if (b->text().contains(QString::fromLatin1(link.label)))
                        ++named;
                }
            }
            check(named == funding::kLinkCount,
                  "donate: the dialog offers one named button per funding link");

            auto* keepAsking = prompt.findChild<QCheckBox*>(QStringLiteral("donateKeepAsking"));
            check(keepAsking != nullptr,
                  "donate: the launch prompt offers a way to stop being asked");
            if (keepAsking != nullptr) {
                keepAsking->setChecked(false);
                check(!donate::asksEnabled(),
                      "donate: unticking it is stored at once, so closing the window honours it");
                donate::setAsksEnabled(true);
            }
        }

        // Opened from the Help menu there is nothing to silence — the player
        // asked for it.
        {
            DonateDialog invited(false, nullptr);
            for (auto* button : invited.findChildren<QPushButton*>()) {
                if (button->toolTip().startsWith(QStringLiteral("https://"))) {
                    QDesktopServices::setUrlHandler(QStringLiteral("https"), &invited, "missingHandler");
                    button->click();
                    QDesktopServices::unsetUrlHandler(QStringLiteral("https"));
                    check(button->text().contains(QStringLiteral("copy"), Qt::CaseInsensitive),
                          "donate: failed launch explains copy");
                    break;
                }
            }
            check(invited.findChild<QCheckBox*>(QStringLiteral("donateKeepAsking")) == nullptr,
                  "donate: the Help menu entry offers no \"stop asking\" switch");
        }

        // The legibility switch reaches the dialog like it reaches a game.
        {
            Legibility::instance().setEnabled(false);
            DonateDialog normal(false, nullptr);
            const double small = normal.font().pointSizeF();
            Legibility::instance().setEnabled(true);
            DonateDialog large(false, nullptr);
            const double big = large.font().pointSizeF();
            Legibility::instance().setEnabled(false);
            check(big > small, "donate: large play makes the dialog's text bigger too");
        }

        // The same, on a font whose size is set in PIXELS. QFont carries either
        // a point size or a pixel size and answers -1 for the other, so adding
        // points to a pixel-sized font used to produce a 2.0pt dialog -- and
        // the large-play branch, the one meant to make things bigger, was the
        // worst affected. Compared in whichever unit the font carries, so this
        // asserts what the code does and borrows nothing from the platform's
        // font metrics.
        {
            const QFont wasAppFont = QApplication::font();
            QFont pixels = wasAppFont;
            pixels.setPixelSize(13);
            QApplication::setFont(pixels);

            const auto sizeOf = [](const QFont& f) {
                return f.pointSizeF() > 0.0 ? f.pointSizeF() : double(f.pixelSize());
            };
            const double appSize = sizeOf(pixels);

            Legibility::instance().setEnabled(false);
            DonateDialog plain(false, nullptr);
            Legibility::instance().setEnabled(true);
            DonateDialog grown(false, nullptr);
            Legibility::instance().setEnabled(false);

            check(sizeOf(plain.font()) >= appSize,
                  "donate: a pixel-sized font is never shrunk by the dialog");
            check(sizeOf(grown.font()) > appSize,
                  "donate: and large play still grows it");

            // The heading grows unconditionally, so on a pixel-sized font it
            // was wrong for every reader rather than only in the large branch.
            auto* heading = plain.findChild<QLabel*>(QStringLiteral("donateHeading"));
            check(heading != nullptr, "donate: the dialog has a heading");
            if (heading != nullptr) {
                check(sizeOf(heading->font()) > appSize,
                      "donate: and the heading is larger than the body, not smaller");
            }

            QApplication::setFont(wasAppFont);
        }

        settings.remove(QStringLiteral("donate"));
    }

    // ---- Help menu ----
    {
        HubWindow help;
        auto* donateAction = help.findChild<QAction*>(QStringLiteral("donateAction"));
        check(donateAction != nullptr, "the hub has a Help entry that reaches the donate dialog");
        bool hasHelpMenu = false;
        for (QAction* a : help.menuBar()->actions()) {
            if (a->text().contains(QStringLiteral("Help")))
                hasHelpMenu = true;
        }
        check(hasHelpMenu, "the hub has a Help menu for it to live in");
    }

    // ---- Games menu (GHUB-0061) ----
    //
    // Every game reachable from any page without going back to the tiles. The
    // title is what says which page opened; the hub sets it from the game's label.
    {
        HubWindow menuHub;
        menuHub.show();
        pump(30);
        auto* menu = menuHub.findChild<QMenu*>(QStringLiteral("gamesMenu"));
        check(menu != nullptr, "games menu: the hub has one");
        QAction* back = menuHub.findChild<QAction*>(QStringLiteral("backAction"));
        if (menu != nullptr && back != nullptr) {
            check(!menu->actions().isEmpty() && menu->actions().first() == back,
                  "games menu: it leads with the way back");
            int fromMenu = 0;
            for (const QString& name : menuHub.gameNames()) {
                auto* open = menuHub.findChild<QAction*>(QStringLiteral("openGame/") + name);
                if (open == nullptr || !menu->actions().contains(open))
                    continue;
                open->trigger();
                pump(10);
                if (menuHub.windowTitle().startsWith(name + QStringLiteral(" ")) && back->isVisible())
                    ++fromMenu;
            }
            check(fromMenu == int(menuHub.gameNames().size()),
                  qPrintable(QStringLiteral("games menu: every game opens from it, "
                                            "straight from another game -- %1 of %2")
                                 .arg(fromMenu)
                                 .arg(menuHub.gameNames().size())));
            back->trigger();
            pump(10);
            check(!back->isVisible(), "games menu: and All Games goes back to the tiles");
        }
        menuHub.close();
        pump(10);
    }

    // ---- Games in progress are marked, and a resume is said on the board (GHUB-0062) ----
    //
    // Reversi gets a real save from the corpus; Chess has none. The marks must
    // tell them apart, and opening a fresh game must not mark it: the mark
    // means "in progress", not "has been opened".
    {
        QSettings().remove(QStringLiteral("saved"));
        QFile blob(QDir(corpusDir()).filePath(QStringLiteral("Reversi.bin")));
        check(blob.open(QIODevice::ReadOnly), "in progress: the Reversi save is in the corpus");
        QSettings().setValue(QStringLiteral("saved/Reversi"), blob.readAll());
        QSettings().sync();

        HubWindow markHub;
        markHub.show();
        pump(30);
        const auto tileSays = [&markHub](const QString& game) {
            for (QPushButton* tile : hubTiles(&markHub))
                if (tile->accessibleName() == game)
                    return tile->accessibleDescription();
            return QString();
        };
        const auto menuSays = [&markHub](const QString& game) {
            QAction* a = markHub.findChild<QAction*>(QStringLiteral("openGame/") + game);
            return a != nullptr ? a->text() : QString();
        };
        check(tileSays(QStringLiteral("Reversi")).endsWith(QStringLiteral("In progress")),
              "in progress: a saved game's tile says so");
        check(!tileSays(QStringLiteral("Chess")).contains(QStringLiteral("In progress")),
              "in progress: and a game with nothing saved does not");
        check(menuSays(QStringLiteral("Reversi")).endsWith(QStringLiteral("in progress")),
              "in progress: the Games menu says so too");
        check(menuSays(QStringLiteral("Chess")) == QStringLiteral("Chess"),
              "in progress: and leaves the others as they are");

        auto* notice = markHub.findChild<QLabel*>(QStringLiteral("resumeNotice"));
        auto* timer = markHub.findChild<QTimer*>(QStringLiteral("resumeNoticeTimer"));
        check(notice != nullptr && timer != nullptr, "resumed: the hub has a notice for it");
        if (notice != nullptr && timer != nullptr) {
            markHub.openGameNamed(QStringLiteral("Reversi"));
            pump(20);
            check(notice->isVisible() && !notice->text().isEmpty(),
                  "resumed: opening a saved game says so on the board");
            markHub.resize(380, 480);
            pump(20);
            check(notice->wordWrap() && notice->width() <= notice->parentWidget()->width() - 48,
                  "resume: wraps within board");
            check(timer->isActive() && timer->interval() >= 4000,
                  "resumed: and leaves it up long enough to read slowly");

            markHub.openGameNamed(QStringLiteral("Chess"));
            pump(20);
            check(!notice->isVisible(), "resumed: a fresh game says nothing of the sort");
        }

        QAction* back = markHub.findChild<QAction*>(QStringLiteral("backAction"));
        if (back != nullptr)
            back->trigger();
        pump(20);
        check(!tileSays(QStringLiteral("Chess")).contains(QStringLiteral("In progress")),
              "in progress: opening a game and leaving it untouched does not mark it");
        check(tileSays(QStringLiteral("Reversi")).endsWith(QStringLiteral("In progress")),
              "in progress: the resumed game is still marked after leaving it");
        markHub.close();
        pump(10);
        QSettings().remove(QStringLiteral("saved"));
        QSettings().sync();
    }


    // ---- The grid filters by kind, and keeps favourites (GHUB-0167) ----
    //
    // The kinds come from each game's registration, so they are checked as a
    // partition -- every game under exactly one kind -- rather than as a list
    // that would need editing whenever a game is added.
    {
        const QString key = QStringLiteral("saved/Chess");
        QSettings().remove(key);
        {
            HubWindow idle;
            idle.openGameNamed(QStringLiteral("Chess"));
            QSettings().setValue(key, QByteArrayLiteral("second copy"));
            idle.close();
            check(QSettings().value(key).toByteArray() == QByteArrayLiteral("second copy"),
                  "idle Chess preserves other save");
        }
        QSettings().remove(key);
        QSettings().remove(QStringLiteral("hub"));
        QSettings().sync();

        HubWindow filterHub;
        {
            HubWindow peer;
            const QString stars = QStringLiteral("hub/favourites");
            QSettings().setValue(stars, QStringList { QStringLiteral("Hearts") });
            pressKey(peer.findChild<QPushButton*>(QStringLiteral("tile/Chess")), Qt::Key_F);
            check(QSettings().value(stars).toStringList().contains(QStringLiteral("Hearts")),
                  "tile: preserves other stars");
            QSettings().remove(stars);
        }
        filterHub.show();
        pump(30);
        const auto filterButton = [&filterHub](const char* id) {
            return filterHub.findChild<QPushButton*>(QStringLiteral("filter/") + QLatin1String(id));
        };
        const auto shown = [&filterHub] {
            QStringList names;
            for (QPushButton* tile : hubTiles(&filterHub))
                if (!tile->isHidden())
                    names << tile->accessibleName();
            return names;
        };
        const auto tileFor = [&filterHub](const QString& game) {
            return filterHub.findChild<QPushButton*>(QStringLiteral("tile/") + game);
        };
        const char* const order[] = { "all", "board", "cards", "puzzle", "arcade", "favourites" };
        bool present = true;
        for (const char* id : order)
            present = present && filterButton(id) != nullptr;
        check(present, "filter: the row has All, the four kinds and Favourites");
        if (present) {
            check(filterButton("all")->isChecked(), "filter: All is lit when nothing is filtered");
            check(shown().size() == filterHub.gameNames().size(),
                  "filter: and every game is shown");

            int counted = 0;
            QStringList seen;
            for (const char* id : { "board", "cards", "puzzle", "arcade" }) {
                filterButton(id)->click();
                pump(5);
                const QStringList kind = shown();
                std::printf("      %s: %s\n", id, qPrintable(kind.join(QStringLiteral(", "))));
                check(!kind.isEmpty(), qPrintable(QStringLiteral("filter: %1 shows some games")
                                                      .arg(QLatin1String(id))));
                counted += kind.size();
                seen << kind;
            }
            seen.removeDuplicates();
            check(counted == filterHub.gameNames().size() && seen.size() == counted,
                  "filter: the four kinds hold every game exactly once");
            filterButton("cards")->click();
            pump(5);
            check(shown().contains(QStringLiteral("Canasta")) && !shown().contains(QStringLiteral("Chess")),
                  "filter: Cards keeps Canasta and drops Chess");
            check(filterButton("cards")->isChecked() && !filterButton("all")->isChecked(),
                  "filter: only the chosen filter is lit");

            auto* none = filterHub.findChild<QLabel*>(QStringLiteral("noFavourites"));
            filterButton("favourites")->click();
            pump(5);
            check(shown().isEmpty() && none != nullptr && !none->isHidden(),
                  "favourites: with none starred, the grid says how to add one");

            // F on a tile stars it, even while it is filtered out of sight.
            QPushButton* chess = tileFor(QStringLiteral("Chess"));
            check(chess != nullptr, "favourites: Chess has a tile");
            if (chess != nullptr) {
                QFont enlarged = chess->font();
                enlarged.setPixelSize(28);
                chess->setFont(enlarged);
                check(chess->minimumSizeHint().height() > 190, "tile: larger captions get room");
                pressKey(chess, Qt::Key_F);
                check(chess->toolTip().contains(QStringLiteral("remove")), "tile: explains removal");
                QKeyEvent repeated(QEvent::KeyPress, Qt::Key_F, Qt::NoModifier, QString(), true);
                QApplication::sendEvent(chess, &repeated);
                check(chess->accessibleDescription().contains(QStringLiteral("Favourite")), "tile: ignores repeat");
                pump(5);
                check(shown() == QStringList { QStringLiteral("Chess") },
                      "favourites: F on a tile stars it");
                check(chess->accessibleDescription().contains(QStringLiteral("Favourite")),
                      "favourites: and a screen reader hears that it is starred");
                check(none != nullptr && none->isHidden(),
                      "favourites: and the how-to line goes once there is one");
            }

            // A click on the star stars the game and does not open it.
            filterButton("all")->click();
            pump(5);
            QPushButton* hearts = tileFor(QStringLiteral("Hearts"));
            QAction* back = filterHub.findChild<QAction*>(QStringLiteral("backAction"));
            if (hearts != nullptr && back != nullptr) {
                clickAt(hearts, QPointF(hearts->width() - 26, 25), Qt::LeftButton);
                pump(10);
                check(hearts->accessibleDescription().contains(QStringLiteral("Favourite")),
                      "favourites: a click on the star stars the game");
                check(!back->isVisible(), "favourites: and does not open it");
            } else {
                check(false, "favourites: Hearts has a tile and the hub a back action");
            }
            filterButton("favourites")->click();
            pump(5);
        }
        filterHub.close();
        pump(10);

        // Both choices outlast the window.
        HubWindow again;
        again.show();
        pump(30);
        QPushButton* fav = again.findChild<QPushButton*>(QStringLiteral("filter/favourites"));
        check(fav != nullptr && fav->isChecked(), "filter: the chosen filter is remembered");
        QStringList kept;
        for (QPushButton* tile : hubTiles(&again))
            if (!tile->isHidden())
                kept << tile->accessibleName();
        kept.sort();
        check(kept == (QStringList { QStringLiteral("Chess"), QStringLiteral("Hearts") }),
              qPrintable(QStringLiteral("favourites: the stars are remembered -- got \"%1\"")
                             .arg(kept.join(QStringLiteral(", ")))));
        again.close();
        pump(10);
        QSettings().remove(QStringLiteral("hub"));
        QSettings().sync();
    }

    // ---- One window shows every app-wide setting (GHUB-0068) ----
    //
    // Each box is checked against the store it claims to set, and the whole
    // lot is put back afterwards so later blocks see the settings they expect.
    {
        const bool wasMuted = Sound::instance().muted();
        const double wasVolume = Sound::instance().volume();
        const bool wasLarge = Legibility::instance().enabled();
        const bool wasAsking = donate::asksEnabled();
        const effects::Level wasEffects = effects::level();

        {
            PreferencesDialog prefs;
            auto* sound = prefs.findChild<QCheckBox*>(QStringLiteral("prefSound"));
            auto* volume = prefs.findChild<QSlider*>(QStringLiteral("prefVolume"));
            auto* legible = prefs.findChild<QCheckBox*>(QStringLiteral("prefLegible"));
            auto* asking = prefs.findChild<QCheckBox*>(QStringLiteral("prefDonateAsk"));
            check(sound != nullptr && volume != nullptr && legible != nullptr && asking != nullptr,
                  "preferences: sound, volume, large play and the support reminder are all there");
            if (sound != nullptr && volume != nullptr && legible != nullptr && asking != nullptr) {
                check(sound->isChecked() == !wasMuted && legible->isChecked() == wasLarge
                          && asking->isChecked() == wasAsking,
                      "preferences: each box opens showing what is in force");

                sound->setChecked(true);
                volume->setValue(30);
                check(std::abs(Sound::instance().volume() - 0.3) < 1e-9,
                      "preferences: the slider sets the volume");
                check(std::abs(QSettings().value(QStringLiteral("audio/volume")).toDouble() - 0.3) < 1e-9,
                      "preferences: and the volume is kept for next time");
                // A drag is heard at every step and stored once, when it is let
                // go: each store rewrites the whole settings file (GHUB-0354).
                volume->setSliderDown(true);
                volume->setValue(55);
                check(std::abs(Sound::instance().volume() - 0.55) < 1e-9
                          && std::abs(QSettings().value(QStringLiteral("audio/volume")).toDouble() - 0.3) < 1e-9,
                      "preferences: dragging the volume sets it at once and stores nothing yet");
                volume->setSliderDown(false);
                check(std::abs(QSettings().value(QStringLiteral("audio/volume")).toDouble() - 0.55) < 1e-9,
                      "preferences: letting go of the volume stores where it stopped");
                sound->setChecked(false);
                check(Sound::instance().muted(), "preferences: unticking sound mutes it");
                check(!volume->isEnabled(), "preferences: and greys out the volume");

                legible->setChecked(!wasLarge);
                check(Legibility::instance().enabled() == !wasLarge,
                      "preferences: the large-play box moves the app-wide switch");
                legible->setChecked(wasLarge);

                asking->setChecked(!wasAsking);
                check(donate::asksEnabled() == !wasAsking,
                      "preferences: the support reminder can be turned off and on here");
                asking->setChecked(wasAsking);
            }

            auto* lively = prefs.findChild<QComboBox*>(QStringLiteral("prefEffects"));
            check(lively != nullptr && lively->currentIndex() == int(wasEffects),
                  "preferences: the effects choice is there, showing what is in force");
            if (lively != nullptr) {
                lively->setCurrentIndex(int(effects::Level::Off));
                check(effects::level() == effects::Level::Off,
                      "preferences: choosing Off calms every game's effects");
                lively->setCurrentIndex(int(wasEffects));
            }
        }

        // Through the menu: the toolbar's sound switch follows the dialog.
        Sound::instance().setMuted(false);
        HubWindow prefsHub;
        prefsHub.show();
        pump(20);
        QAction* open = prefsHub.findChild<QAction*>(QStringLiteral("preferencesAction"));
        QAction* soundSwitch = prefsHub.findChild<QAction*>(QStringLiteral("soundAction"));
        check(open != nullptr && soundSwitch != nullptr, "preferences: the hub has a menu entry for it");
        if (open != nullptr && soundSwitch != nullptr) {
            bool shown = false;
            QTimer::singleShot(0, &prefsHub, [&shown] {
                auto* dialog = qobject_cast<PreferencesDialog*>(QApplication::activeModalWidget());
                shown = dialog != nullptr;
                if (dialog == nullptr)
                    return;
                if (auto* box = dialog->findChild<QCheckBox*>(QStringLiteral("prefSound")))
                    box->setChecked(false);
                dialog->reject();
            });
            open->trigger();
            check(shown, "preferences: the menu entry opens the window");
            check(!soundSwitch->isChecked(),
                  "preferences: and the toolbar's sound switch follows what was chosen there");
        }
        prefsHub.close();
        pump(10);

        Sound::instance().setMuted(wasMuted);
        Sound::instance().setVolume(wasVolume);
        Legibility::instance().setEnabled(wasLarge);
        donate::setAsksEnabled(wasAsking);
    }

    // ---- Every game explains itself (GHUB-0016) ----
    //
    // Asked of every registered game rather than a list, so a new game that
    // ships without its rules fails here. Each text must carry the three parts
    // the GameView contract names, found by their headings.
    {
        HubWindow rulesHub;
        rulesHub.show();
        pump(20);
        QAction* rules = rulesHub.findChild<QAction*>(QStringLiteral("rulesAction"));
        check(rules != nullptr, "rules: Help has a How to play entry");
        if (rules != nullptr) {
            check(!rules->isEnabled(), "rules: and it is off on the tile grid, with no game to explain");
            QStringList missing;
            for (const QString& game : rulesHub.gameNames()) {
                rulesHub.openGameNamed(game);
                pump(5);
                QString text;
                for (GameView* v : rulesHub.findChildren<GameView*>())
                    if (v->isVisible())
                        text = v->rulesText();
                const QString plain = QTextDocumentFragment::fromHtml(text).toPlainText();
                if (!rules->isEnabled() || plain.size() < 200
                    || !text.contains(QStringLiteral("<h3>"))) {
                    missing << game;
                }
            }
            if (!missing.isEmpty())
                std::printf("      no usable rules: %s\n", qPrintable(missing.join(QStringLiteral(", "))));
            check(missing.isEmpty(), "rules: every game has its rules, with headings, and the entry is on");

            rulesHub.openGameNamed(QStringLiteral("Reversi"));
            pump(5);
            bool shown = false;
            QTimer::singleShot(0, &rulesHub, [&shown] {
                auto* dialog = qobject_cast<QDialog*>(QApplication::activeModalWidget());
                auto* body = dialog != nullptr ? dialog->findChild<QTextBrowser*>(QStringLiteral("rulesText"))
                                               : nullptr;
                shown = body != nullptr && !body->toPlainText().isEmpty();
                if (dialog != nullptr)
                    dialog->reject();
            });
            rules->trigger();
            check(shown, "rules: the entry opens a window showing the open game's rules");
        }
        rulesHub.close();
        pump(10);
    }

    // ---- The window fits beside your work (GHUB-0042) ----
    //
    // The README's first sentence promises a window "sized to sit beside
    // whatever you are actually working on", and HubWindow::kFitsBesideYourWork
    // is what that means as a number: half a 1920x1080 desktop across, its
    // height less a panel and a title bar.
    //
    // What is checked is the SMALLEST every page can be dragged to, not the
    // size it opens at — a game that cannot be made small breaks the promise
    // exactly when the player is trying to make room. Each game gets its own
    // hub, because a QStackedWidget takes the largest minimum of every page it
    // has built, so measuring them through one window would report the worst
    // game's floor against all fourteen names.
    {
        const QSize bar = HubWindow::kFitsBesideYourWork;
        for (const bool large : { false, true }) {
            Legibility::instance().setEnabled(large);

            // Widest and tallest are tracked SEPARATELY, and that is the whole
            // point: reducing to one "worst" page by area lets a wide, short
            // game hide behind a tall one. At 1100x300 it never wins on area
            // against Canasta's 900x740, so its 1100 would never meet the 960
            // bar at all and the check would stay green on a window that
            // cannot sit beside anything.
            int widest = 0;
            int tallest = 0;
            QString widestPage;
            QString tallestPage;
            HubWindow probe;
            for (const QString& name : probe.gameNames()) {
                HubWindow one;
                one.openGameNamed(name);
                one.show();
                pump(30);
                const QSize floorSize = one.minimumSizeHint();
                if (floorSize.width() > widest) {
                    widest = floorSize.width();
                    widestPage = name;
                }
                if (floorSize.height() > tallest) {
                    tallest = floorSize.height();
                    tallestPage = name;
                }
            }

            std::printf("      window: %s play, widest is %s at %d and tallest is %s at %d, "
                        "against a %dx%d bar\n",
                        large ? "large" : "normal", qPrintable(widestPage), widest,
                        qPrintable(tallestPage), tallest, bar.width(), bar.height());
            check(widest <= bar.width() && tallest <= bar.height(),
                  large ? "every game can still be sized to sit beside your work with large "
                          "play on"
                        : "every game can be sized to sit beside your work");
        }
        Legibility::instance().setEnabled(false);

        // The tile grid is the page that used to decide this for everyone: at
        // 190px a tile, fourteen of them are five rows deep, and an unscrolled
        // grid put a floor of about 1170px on Chess as well as on itself.
        HubWindow grid;
        grid.show();
        pump(30);
        check(grid.minimumSizeHint().height() <= bar.height() / 2,
              "the tile grid scrolls rather than setting a floor for every game");

        // And a first run opens inside the bar without anyone dragging it.
        QSettings().remove(QStringLiteral("window/geometry"));
        QSettings().sync();
        HubWindow fresh;
        fresh.show();
        pump(30);
        std::printf("      window: a first run opens at %dx%d\n", fresh.size().width(),
                    fresh.size().height());
        check(fresh.size().width() <= bar.width() && fresh.size().height() <= bar.height(),
              "a first run opens at a size that already fits beside your work");
    }

    // ---- toolbarSyncSurvivesTranslation (GHUB-0186) ----
    //
    // Chess, Klondike and Spider each put their toolbar back after a restore by
    // comparing QAction::text() against an untranslated literal -- the same
    // shape GHUB-0154 fixed in Canasta, found by the sweep on that fix. Those
    // labels are what the player reads, so the Qt standard asks for tr() around
    // them, and adding it would break every one of these silently: the toolbar
    // would claim a level, a draw count or a suit count the resumed game is not
    // playing, with nothing failing.
    //
    // Two halves make this bite, both copied from Canasta's. Every label is
    // replaced before the restore, so nothing can pass on the text. And each
    // choice differs from the view's own default -- Chess starts on Medium,
    // Klondike on Draw 1, Spider on 1 Suit -- so the fresh view comes up
    // showing the wrong one and the restore is what has to correct it.
    {
        const auto named = [](const QList<QAction*>& as, const QString& n) -> QAction* {
            for (QAction* a : as)
                if (a->objectName() == n)
                    return a;
            return nullptr;
        };

        const auto roundTrip = [&](GameView& src, GameView& dst, const QString& pick,
                                   const QString& who) {
            QAction* choose = named(src.gameActions(), pick);
            check(choose != nullptr,
                  qPrintable(QStringLiteral("%1: %2 is an action with a name").arg(who, pick)));
            if (choose == nullptr)
                return;
            choose->trigger();
            pump(10);
            // startedSave, not saveState: a board nobody has moved in answers
            // "nothing worth keeping", so a freshly dealt game has no save at
            // all. This nudges it into play first, exactly as the corpus does.
            const QByteArray blob = startedSave(&src);
            check(!blob.isEmpty(),
                  qPrintable(QStringLiteral("%1: and a game set that way saves").arg(who)));

            const QAction* before = named(dst.gameActions(), pick);
            check(before != nullptr && !before->isChecked(),
                  qPrintable(QStringLiteral("%1: a fresh table does NOT come up on %2, so the "
                                            "restore has something to correct")
                                 .arg(who, pick)));

            for (QAction* a : dst.gameActions())
                a->setText(QStringLiteral("translated"));
            check(dst.restoreState(blob),
                  qPrintable(QStringLiteral("%1: the save loads with every label translated away")
                                 .arg(who)));
            const QAction* back = named(dst.gameActions(), pick);
            check(back != nullptr && back->isChecked(),
                  qPrintable(QStringLiteral("%1: and the toolbar shows %2, matched on its name")
                                 .arg(who, pick)));
            dst.deactivate();  // src was already stopped by startedSave
        };

        {
            ChessView src;
            ChessView dst;
            roundTrip(src, dst, QStringLiteral("chess-level-2"), QStringLiteral("chess"));
        }
        {
            KlondikeView src;
            KlondikeView dst;
            roundTrip(src, dst, QStringLiteral("klondike-draw-3"), QStringLiteral("klondike"));
            KlondikeView reopened;
            check(named(reopened.gameActions(), QStringLiteral("klondike-draw-3"))->isChecked(),
                  "klondike remembers the chosen variant");
            QSettings().remove(QStringLiteral("klondike/drawCount"));
        }
        {
            SpiderView src;
            SpiderView dst;
            roundTrip(src, dst, QStringLiteral("spider-suits-4"), QStringLiteral("spider"));
            SpiderView reopened;
            check(named(reopened.gameActions(), QStringLiteral("spider-suits-4"))->isChecked(),
                  "spider remembers the chosen variant");
            QSettings().remove(QStringLiteral("spider/suits"));
        }
    }

    // ---- theTitleBarCarriesTheVersion (GHUB-0189) ----
    //
    // The title bar is the one place a player can read which build they have
    // without going looking, and it is what they quote in a bug report. It is
    // spelled exactly as --version prints it, so the two cannot come to
    // disagree about what this build calls itself -- asserted here, since no
    // screenshot can see it: --shot renders the widget offscreen and an
    // offscreen render has no window decorations at all.
    {
        HubWindow shotHub;
        const QString version = QStringLiteral(GAMESHUB_VERSION);
        check(!version.isEmpty(), "shotHub: the build carries a version string at all");
        check(shotHub.windowTitle() == QStringLiteral("Games ") + version,
              qPrintable(QStringLiteral("shotHub: the tile grid's title is \"Games <version>\", "
                                        "the spelling --version prints -- got \"%1\"")
                             .arg(shotHub.windowTitle())));

        shotHub.openGameNamed(QStringLiteral("Pyramid"));
        check(shotHub.windowTitle().startsWith(QStringLiteral("Pyramid ")),
              qPrintable(QStringLiteral("shotHub: an open game names itself first -- got \"%1\"")
                             .arg(shotHub.windowTitle())));
        check(shotHub.windowTitle().endsWith(QStringLiteral("Games ") + version),
              qPrintable(QStringLiteral("shotHub: and still ends with the version -- got \"%1\"")
                             .arg(shotHub.windowTitle())));
    }

    // ---- cardIndexClearsThePips (GHUB-0188) ----
    //
    // A ten's corner index used to land on its own top-left pip. The index
    // column ends at 0.32 of the card's width and the left pip column is
    // CENTRED there, so a two-character rank met the pip whatever the font
    // did -- and every other rank is one character that stops short, which is
    // why only the tens looked wrong. The pip pattern is how a card is read
    // here, so the pips did not move; the numeral gives way.
    //
    // Asserted across a SPREAD of card widths rather than at one, because this
    // is a layout figure and a rendered picture is one size. The card art has
    // two paths -- below CardArt::kFaceMinWidth it draws the index alone, and
    // there is nothing to clear -- so both sides of that threshold are walked.
    {
        double tightest = 1e9;
        int tightestRank = 0;
        double tightestWidth = 0.0;
        double worstOver = -1e9;
        int worstOverRank = 0;
        double worstOverWidth = 0.0;
        bool everNarrow = false;
        const QFont base;

        for (const double w : { 30.0, 45.0, 46.0, 47.0, 62.0, 88.0, 120.0, 200.0 }) {
            const QRectF r(0.0, 0.0, w, w * 1.4);
            for (int rank = 2; rank <= 10; ++rank) {
                for (const int suit : { 0, 1, 2, 3 }) {
                    Card c;
                    c.rank = rank;
                    c.suit = Suit(suit);
                    // ASSERTED, once over the worst case rather than per card:
                    // the numeral stays inside the room the card gives it. Room
                    // is a fraction of the card and the solve is the art's own,
                    // so this answers the same on every platform. Before the
                    // fix the numeral ran past it.
                    const double over = CardArt::indexOverflow(c, r, base);
                    if (over > worstOver) {
                        worstOver = over;
                        worstOverRank = rank;
                        worstOverWidth = w;
                    }
                    const double gap = CardArt::indexPipGap(c, r, base);
                    if (w < CardArt::kFaceMinWidth) {
                        everNarrow = true;
                        continue;  // no pips drawn at all down here
                    }
                    if (gap < tightest) {
                        tightest = gap;
                        tightestRank = rank;
                        tightestWidth = w;
                    }
                }
            }
        }

        check(everNarrow,
              "card art: the sweep reaches below kFaceMinWidth, where no pips are drawn");
        check(worstOver <= 0.001,
              qPrintable(QStringLiteral("card art: every rank's index stays inside the room its "
                                        "card gives it -- worst is the %1 at %2 px, over by %3 px")
                             .arg(worstOverRank)
                             .arg(worstOverWidth)
                             .arg(worstOver, 0, 'f', 3)));
        // ASSERTED since GHUB-0064. It was only reported while a pip was a font
        // glyph, whose width is the platform's answer -- a runner with an empty
        // font database returned something meaningless. A pip is a drawn
        // outline now, and the numeral never runs past the room indexOverflow
        // bounds above, so the clearance is a property of this code alone.
        std::printf("      card index/pip clearance: tightest %.2f px (rank %d at %.0f px card)\n",
                    tightest, tightestRank, tightestWidth);
        check(tightest >= 0.0,
              qPrintable(QStringLiteral("card art: no corner index reaches a pip -- tightest is "
                                        "%1 px, the %2 at a %3 px card")
                             .arg(tightest, 0, 'f', 2)
                             .arg(tightestRank)
                             .arg(tightestWidth)));
    }

    // ---- GHUB-0064: a pip is drawn, not typed ----
    //
    // The pip pattern is how a card is read here, and a font's suit character
    // differs in weight and shape between platforms -- so pips are outlines, and
    // they must not change with the painter's font. Asked through a ROTATED
    // painter, because that is the path that draws a face live: an unrotated
    // face goes through the cache, whose own painter never sees the caller's
    // font, and would pass whatever the pips were made of.
    {
        auto middlePip = [](const QFont& font) {
            const double w = 120.0;
            const double h = w * CardArt::kAspect;
            QImage img(int(w), int(h), QImage::Format_ARGB32_Premultiplied);
            img.fill(Qt::white);
            QPainter p(&img);
            p.setRenderHint(QPainter::Antialiasing, true);
            p.setRenderHint(QPainter::TextAntialiasing, true);
            p.setFont(font);
            p.translate(w / 2.0, h / 2.0);
            p.rotate(180.0);
            p.translate(-w / 2.0, -h / 2.0);
            CardArt::paintFace(p, QRectF(0, 0, w, h), Card { .suit = Suit::Clubs, .rank = 3 });
            p.end();
            // A three's middle pip, at the card's centre and clear of both
            // corner indices, which are text and do follow the font.
            return img.copy(QRect(int(w * 0.38), int(h * 0.38), int(w * 0.24), int(h * 0.24)));
        };
        QFont other;
        other.setFamily(QStringLiteral("Serif"));
        other.setStyleHint(QFont::Serif);
        other.setWeight(QFont::Black);
        other.setItalic(true);
        // A positive control (tests-40): the comparison below proves nothing if
        // the two fonts draw alike, which is what a runner with an empty font
        // database does. A text glyph must differ between them; where it does
        // not, say so rather than passing a check that could not have failed.
        auto glyph = [](const QFont& font) {
            QImage img(120, 80, QImage::Format_ARGB32_Premultiplied);
            img.fill(Qt::white);
            QPainter p(&img);
            p.setRenderHint(QPainter::TextAntialiasing, true);
            p.setFont(font);
            p.drawText(QRectF(0, 0, 120, 80), Qt::AlignCenter, QStringLiteral("R3 A"));
            p.end();
            return img;
        };
        if (glyph(QFont()) != glyph(other)) {
            check(middlePip(QFont()) == middlePip(other),
                  "card art: a pip is the same shape whatever font the painter holds");
        } else {
            std::printf("      card art: pip font-independence NOT EXERCISED here -- the two "
                        "fonts draw text alike (no font database?)\n");
        }
    }

    // ---- cardArtKeyDecidesThePicture (GHUB-0048) ----
    //
    // The card art cache rounds a card's size to whole device pixels to build
    // its key. So two rects a fraction of a pixel apart share one entry, and
    // the entry must hold the SAME picture whichever of them is drawn first.
    //
    // The first cut keyed on the rounded size and drew at the exact one, so the
    // picture depended on which rect got there first -- which meant a frame
    // drawn after the cache had been emptied differed from the same frame drawn
    // before. It surfaced as FreeCell failing to go back pixel for pixel across
    // the legibility switch, and only because enough games had run first to
    // fill the cache. That is luck, not a guard. This asks directly, and it was
    // confirmed to go red against that defect before being kept.
    {
        auto draw = [](const Card& c, double w, double h, bool faceUp) {
            QImage img(int(w) + 40, int(h) + 40, QImage::Format_ARGB32_Premultiplied);
            img.fill(Qt::darkGray);
            QPainter p(&img);
            p.setRenderHint(QPainter::Antialiasing, true);
            p.setRenderHint(QPainter::TextAntialiasing, true);
            p.translate(20.0, 20.0);
            if (faceUp)
                CardArt::paintFace(p, QRectF(0, 0, w, h), c);
            else
                CardArt::paintBack(p, QRectF(0, 0, w, h), c.deck);
            return img;
        };
        // Both caches are bounded and drop everything when full, which is how
        // the test gets a cold one to work with. Every junk card is drawn BOTH
        // ways: an earlier cut alternated, which put 150 faces against a
        // 160-entry bound, so the face cache never actually emptied and that
        // half of the check passed without testing anything -- confirmed by
        // reintroducing the defect and watching only the back half go red.
        //
        // Junk heights follow the real card aspect, which is what keeps them
        // off the subject's key: a junk card 62 wide is 86.8 tall and rounds to
        // 87, where the subject rounds to 86.
        auto empty = [&draw] {
            for (int i = 0; i < 400; ++i) {
                // The deck must NOT be derived from i's parity: the width
                // below already is, so `i % 2` gave every width one deck and
                // only 60 distinct back keys against a 64-entry bound -- the
                // back cache then never emptied and that half of this check
                // passed against the very defect it was written for.
                const Card junk { .suit = static_cast<Suit>(i % 4),
                                  .rank = 1 + (i % 13),
                                  .faceUp = true,
                                  .deck = (i / 60) % 2 };
                const double w = 30.0 + (i % 60);
                draw(junk, w, w * CardArt::kAspect, true);
                draw(junk, w, w * CardArt::kAspect, false);
            }
        };

        // 61.6 and 62.4 both round to 62; the height is held equal so the two
        // land on one key rather than two.
        const Card subject { .suit = Suit::Hearts, .rank = 7 };
        for (int pass = 0; pass < 2; ++pass) {
            const bool faceUp = pass == 0;

            empty();
            const QImage alone = draw(subject, 61.6, 86.4, faceUp);

            empty();
            draw(subject, 62.4, 86.4, faceUp);   // fills the shared entry first
            const QImage after = draw(subject, 61.6, 86.4, faceUp);

            check(alone == after,
                  faceUp ? "a card face is the same picture whichever rect filled its cache entry"
                         : "and so is a card back");
        }

        // The same question at a FRACTIONAL device pixel ratio, which is what a
        // 150% desktop scale gives and what the pass above cannot reach.
        //
        // The pixmap's pixel size is the padded card size put through
        // std::ceil. With exact arithmetic that map never collides -- but the
        // product is a double, and one landing a fraction above a whole number
        // rounds up, so two cards a whole device pixel apart can pad out to the
        // same pixel count and share one entry. Measured at 1.5: cards snapped
        // to 83 and 84 device pixels wide both keyed on 99. Ratios of 1 and 2
        // divide exactly and never show it, which is why every check written
        // before this one passed against the defect.
        //
        // The key is now the SNAPPED CARD size, which is what the picture is
        // drawn from, so no rounding stands between the two.
        {
            auto drawScaled = [](const Card& c, double w, double h, bool faceUp, double dpr) {
                QImage img(int(std::ceil((w + 40.0) * dpr)), int(std::ceil((h + 40.0) * dpr)),
                           QImage::Format_ARGB32_Premultiplied);
                img.setDevicePixelRatio(dpr);
                img.fill(Qt::darkGray);
                QPainter p(&img);
                p.setRenderHint(QPainter::Antialiasing, true);
                p.setRenderHint(QPainter::TextAntialiasing, true);
                p.translate(20.0, 20.0);
                if (faceUp)
                    CardArt::paintFace(p, QRectF(0, 0, w, h), c);
                else
                    CardArt::paintBack(p, QRectF(0, 0, w, h), c.deck);
                return img;
            };

            const Card spadeJack { .suit = Suit::Spades, .rank = 11 };
            const double dpr = 1.5;
            const double narrow = 83.0 / dpr;   // snaps to 83 device pixels
            const double wide = 84.0 / dpr;     // snaps to 84
            const double height = 78.0;         // held equal, so only width differs

            empty();
            const QImage alone = drawScaled(spadeJack, narrow, height, true, dpr);

            empty();
            drawScaled(spadeJack, wide, height, true, dpr);   // fills the shared entry first
            const QImage after = drawScaled(spadeJack, narrow, height, true, dpr);

            check(alone == after,
                  "a card face is the same picture at a fractional device pixel ratio");
        }
    }

    // ---- cardsShowTheirJourney (GHUB-0065) --------------------------------
    //
    // Motion is information: it answers *what just changed and where did it
    // go*, which a redraw of the finished position cannot, because by the time
    // you look the change is over. Three things are checked, and the first is
    // the one no picture could answer — hence GameView's flightsInTheAir().
    {
        // The helper first, on its own, because two of its three rules are the
        // ones Canasta paid real time to learn.
        std::vector<cardflight::Flight> flights;
        cardflight::Flight a;
        a.card = Card { .suit = Suit::Hearts, .rank = 7, .faceUp = true, .deck = 0 };
        a.from = QPointF(0, 0);
        a.to = QPointF(100, 0);
        a.speed = 1.0;
        flights.push_back(a);

        check(cardflight::positionOf(flights.front()) == QPointF(0, 0),
              "a flight starts where the card was");
        check(cardflight::advance(flights, 0.5), "and is still in the air half way");
        const double half = cardflight::positionOf(flights.front()).x();
        check(half > 40.0 && half < 60.0, "eased, so half the time is about half the distance");
        check(!cardflight::advance(flights, 0.6), "it lands and is dropped");
        check(flights.empty(), "leaving nothing behind to draw");

        // A delayed flight must not lose the part of the tick that ran out its
        // wait, or a staggered run gains a frame of lag per card.
        flights.clear();
        cardflight::Flight late = a;
        late.delay = 0.01;
        flights.push_back(late);
        cardflight::advance(flights, 0.51);
        check(cardflight::positionOf(flights.front()).x() > 40.0,
              "a delay spends what is left of the tick on the journey");

        // The trap that cost Canasta: two identical cards arriving together
        // must suppress two destination copies, not one of them twice. Two
        // packs are shuffled together in this project, so this is routine.
        flights.clear();
        flights.push_back(a);
        cardflight::Flight twin = a;
        twin.card.deck = 1;   // deliberately outside operator==
        flights.push_back(twin);
        std::vector<char> consumed;
        consumed.assign(flights.size(), 0);
        check(cardflight::suppressAt(flights, consumed, -1, a.card),
              "a card on its way is suppressed at its destination");
        check(cardflight::suppressAt(flights, consumed, -1, a.card),
              "and an identical second one suppresses the SECOND copy");
        check(!cardflight::suppressAt(flights, consumed, -1, a.card),
              "a third asks for a flight that is not there and is refused");
        consumed.assign(flights.size(), 0);
        check(!cardflight::suppressAt(flights, consumed, 2, a.card),
              "suppression is per destination, not per card");

        // Now the real views. A Klondike or FreeCell deal only sometimes leaves
        // an ace where a double-click can reach it, so this opens fresh games
        // until one takes the move — and says so if none ever does, rather than
        // passing on a game where nothing was ever tried.
        const auto doubleClickEverywhere = [](GameView* view, const auto& airborne) {
            for (int r = 0; r < 8; ++r) {
                for (int c = 0; c < 9; ++c) {
                    const QPointF p(view->width() * (c + 0.5) / 9.0,
                                    view->height() * (r + 0.5) / 8.0);
                    QMouseEvent press(QEvent::MouseButtonPress, p, view->mapToGlobal(p),
                                      Qt::LeftButton, Qt::LeftButton, Qt::NoModifier);
                    QMouseEvent twice(QEvent::MouseButtonDblClick, p, view->mapToGlobal(p),
                                      Qt::LeftButton, Qt::LeftButton, Qt::NoModifier);
                    QMouseEvent release(QEvent::MouseButtonRelease, p, view->mapToGlobal(p),
                                        Qt::LeftButton, Qt::NoButton, Qt::NoModifier);
                    QApplication::sendEvent(view, &press);
                    QApplication::sendEvent(view, &release);
                    QApplication::sendEvent(view, &twice);
                    QApplication::sendEvent(view, &release);
                    if (airborne())
                        return true;
                }
            }
            return false;
        };

        int klondikeTries = 0;
        bool klondikeFlew = false;
        for (; klondikeTries < 40 && !klondikeFlew; ++klondikeTries) {
            KlondikeView v;
            v.resize(820, 620);
            v.show();
            pump(10);
            klondikeFlew = doubleClickEverywhere(&v, [&v] { return v.flightsInTheAir() > 0; });
            if (!klondikeFlew)
                continue;

            // It must land on its own, and the timer must not outlive it.
            check(v.hasPendingAnimation(), "klondike: a card in the air is pending animation");
            check(settle(&v, 5000) && v.flightsInTheAir() == 0,
                  "klondike: a card sent home lands and stops flying");
            check(activeTimers(&v) == 0, "klondike: and the flight timer stops once it has");
        }
        check(klondikeFlew, "klondike: double-clicking an ace sends it home with a visible journey");

        // Klondike's stock turns a card to the waste, and an exhausted stock
        // takes the waste back. Both used to happen between one frame and the
        // next, so a draw read as the waste changing its mind. Draw 1, the
        // default: the deal leaves 24 cards in the stock.
        {
            KlondikeView v;
            v.resize(820, 620);
            v.show();
            pump(10);
            pressKey(&v, Qt::Key_Space); // the cursor opens on the stock
            check(v.flightsInTheAir() == 1,
                  "klondike: a drawn card flies from the stock to the waste");
            pressKey(&v, Qt::Key_Space);
            check(v.flightsInTheAir() == 1, "klondike: drawing again lands the last card first");
            check(settle(&v, 5000) && v.flightsInTheAir() == 0,
                  "klondike: a drawn card lands and stops flying");
            check(activeTimers(&v) == 0, "klondike: and the flight timer stops once it has");

            // A drawn card is hidden at the waste until it lands, so lifting
            // it must land it first: nobody lifts a card they cannot see.
            pressKey(&v, Qt::Key_Space);
            pressKey(&v, Qt::Key_Right); // onto the waste
            pressKey(&v, Qt::Key_Space);
            check(v.holdingARun() && v.flightsInTheAir() == 0,
                  "klondike: lifting the waste's card lands it first");
            pressKey(&v, Qt::Key_Escape);
            pressKey(&v, Qt::Key_Left); // back onto the stock

            // Three drawn, so 21 more empty the stock and the next press
            // turns the waste back under it.
            for (int i = 0; i < 21; ++i)
                pressKey(&v, Qt::Key_Space);
            check(settle(&v, 5000), "klondike: the last drawn card lands");
            pressKey(&v, Qt::Key_Space);
            check(v.flightsInTheAir() == 1, "klondike: the waste goes back to the stock visibly");
            check(settle(&v, 5000) && activeTimers(&v) == 0,
                  "klondike: the returned waste lands and the timer stops");
            // The recycled stock deals again, from the top of what was the waste.
            pressKey(&v, Qt::Key_Space);
            check(v.flightsInTheAir() == 1, "klondike: a recycled stock draws as before");
        }

        // Pyramid takes cards out of the game, so a taken card goes nowhere on
        // the table; what it owes the eye is the journey out. Played on the
        // keyboard checks' hand-built table: the six and seven first.
        {
            PyramidView v;
            v.resize(900, 640);
            v.show();
            pump(20);
            check(v.restoreState(handBuiltPyramid()), "pyramid: the hand-built table loads");
            QAction* undo = nullptr;
            for (QAction* action : v.gameActions())
                if (action->shortcut() == QKeySequence(QKeySequence::Undo))
                    undo = action;

            pressKey(&v, Qt::Key_Space);
            pressKey(&v, Qt::Key_Right);
            pressKey(&v, Qt::Key_Space);
            check(v.flightsInTheAir() == 2, "pyramid: a taken pair flies off the table");
            const int pairInAir = v.flightsInTheAir();
            pressKey(&v, Qt::Key_Space);
            check(v.flightsInTheAir() == pairInAir + 1, "pyramid: a king taken alone flies too");
            check(settle(&v, 5000) && v.flightsInTheAir() == 0 && activeTimers(&v) == 0,
                  "pyramid: the taken cards leave and the timer stops");

            // The three and the ten, which do add up.
            pressKey(&v, Qt::Key_Space);
            pressKey(&v, Qt::Key_Right);
            pressKey(&v, Qt::Key_Right);
            pressKey(&v, Qt::Key_Space);
            check(v.flightsInTheAir() == 2, "pyramid: the next pair flies");
            check(undo != nullptr, "pyramid: the view offers Undo");
            if (undo != nullptr)
                undo->trigger();
            check(v.flightsInTheAir() == 0 && activeTimers(&v) == 0,
                  "pyramid: undo puts the pair back, so it is no longer in the air");

            // Reloading puts the cursor back on the six, so the first pair is
            // two presses away again.
            const auto takeSixAndSeven = [&v] {
                pressKey(&v, Qt::Key_Space);
                pressKey(&v, Qt::Key_Right);
                pressKey(&v, Qt::Key_Space);
            };
            check(v.restoreState(handBuiltPyramid()), "pyramid: the table loads again");
            takeSixAndSeven();
            check(v.flightsInTheAir() == 2, "pyramid: the reloaded pair flies");
            check(v.restoreState(handBuiltPyramid()) && v.flightsInTheAir() == 0,
                  "pyramid: restoring a save clears the air");
            takeSixAndSeven();
            check(v.flightsInTheAir() == 2, "pyramid: and its pair flies again");
            v.deactivate();
            check(v.flightsInTheAir() == 0 && activeTimers(&v) == 0,
                  "pyramid: leaving the game clears the air and stops the timer");

            // A draw used to jump: the card was simply on the waste in the
            // next frame. Down from the six reaches the stock, the waste being
            // empty, and the cursor stays there through every draw.
            check(v.restoreState(handBuiltPyramid()), "pyramid: the table loads for the draws");
            pressKey(&v, Qt::Key_Down);
            pressKey(&v, Qt::Key_Space);
            check(v.flightsInTheAir() == 1, "pyramid: a drawn card slides to the waste");
            check(settle(&v, 5000) && activeTimers(&v) == 0,
                  "pyramid: the drawn card lands and the timer stops");
            // The hand-built stock is the 24 cards the pyramid did not take,
            // so 23 more draws empty it and the next press redeals.
            for (int draw = 1; draw < 24; ++draw) {
                pressKey(&v, Qt::Key_Space);
                settle(&v, 5000);
            }
            pressKey(&v, Qt::Key_Space);
            check(v.flightsInTheAir() == 1, "pyramid: a redeal sends the waste back visibly");
            check(settle(&v, 5000) && activeTimers(&v) == 0,
                  "pyramid: the redealt stock lands and the timer stops");
        }

        // Chess moves a piece rather than a card, but the question is the same:
        // the computer's reply used to appear between one frame and the next.
        // Played from saves, so every position is the human's turn and no
        // reply is in flight when a check counts.
        {
            // (from row, from col, to row, to col); row 0 is rank 8.
            using Ply = std::array<int, 4>;
            const auto chessSave = [](const std::vector<Ply>& plies) {
                QByteArray blob;
                QDataStream out(&blob, QIODevice::WriteOnly);
                out.setVersion(QDataStream::Qt_6_0);
                out << quint32(2) << qint32(0) << qint32(plies.size());
                for (const Ply& p : plies)
                    out << qint8(p[0]) << qint8(p[1]) << qint8(p[2]) << qint8(p[3]) << qint8(0);
                out << qint8(7) << qint8(4); // the cursor on White's king
                return blob;
            };
            // 1. e4 e5 2. Nf3 Nc6 3. Bc4 Bc5: White may castle short.
            const QByteArray readyToCastle = chessSave({ { 6, 4, 4, 4 }, { 1, 4, 3, 4 },
                                                         { 7, 6, 5, 5 }, { 0, 1, 2, 2 },
                                                         { 7, 5, 4, 2 }, { 0, 5, 3, 2 } });
            // 1. e4 d5: the e-pawn can take on d5. The cursor stays on e1.
            const QByteArray readyToTake = chessSave({ { 6, 4, 4, 4 }, { 1, 3, 3, 3 } });
            const auto castle = [](ChessView* view) {
                pressKey(view, Qt::Key_Space);
                pressKey(view, Qt::Key_Right);
                pressKey(view, Qt::Key_Right);
                pressKey(view, Qt::Key_Space);
            };

            ChessView v;
            v.resize(700, 700);
            v.show();
            pump(20);
            QAction* undo = nullptr;
            QAction* newGame = nullptr;
            for (QAction* action : v.gameActions()) {
                if (action->shortcut() == QKeySequence(QKeySequence::Undo))
                    undo = action;
                if (action->shortcut() == QKeySequence(QKeySequence::New))
                    newGame = action;
            }

            check(v.restoreState(readyToCastle), "chess: the castling position loads");
            castle(&v);
            check(v.flightsInTheAir() == 2, "chess: a castle slides the king and the rook");
            check(settle(&v, 5000) && v.flightsInTheAir() == 0,
                  "chess: both pieces land");

            v.restoreState(readyToCastle);
            castle(&v);
            check(v.flightsInTheAir() == 2, "chess: the reloaded castle slides");
            check(v.restoreState(readyToCastle) && v.flightsInTheAir() == 0,
                  "chess: restoring a save clears the air");
            castle(&v);
            check(undo != nullptr, "chess: the view offers Undo");
            if (undo != nullptr)
                undo->trigger();
            check(v.flightsInTheAir() == 0, "chess: undo takes the slide back with the move");

            v.restoreState(readyToCastle);
            castle(&v);
            // A press while the reply is the computer's still lands the slide:
            // the arriving piece is hidden at its square until it does.
            pressKey(&v, Qt::Key_Space);
            check(v.flightsInTheAir() == 0, "chess: a press lands the piece in the air");

            v.restoreState(readyToCastle);
            castle(&v);
            check(newGame != nullptr, "chess: the view offers New Game");
            if (newGame != nullptr)
                newGame->trigger();
            check(v.flightsInTheAir() == 0, "chess: a new game clears the air");

            // e4 takes d5: the pawn slides, and the pawn it took stays on its
            // square until the taker arrives.
            v.restoreState(readyToTake);
            pressKey(&v, Qt::Key_Up);
            pressKey(&v, Qt::Key_Up);
            pressKey(&v, Qt::Key_Up);
            pressKey(&v, Qt::Key_Space);
            pressKey(&v, Qt::Key_Up);
            pressKey(&v, Qt::Key_Left);
            pressKey(&v, Qt::Key_Space);
            check(v.flightsInTheAir() == 1 && v.showsTakenPiece(),
                  "chess: a capture slides, and the taken pawn waits for it");
            check(settle(&v, 5000) && !v.showsTakenPiece(),
                  "chess: the taken pawn goes when the taker lands");

            v.restoreState(readyToCastle);
            castle(&v);
            v.deactivate();
            check(v.flightsInTheAir() == 0 && activeTimers(&v) == 0,
                  "chess: leaving the game clears the air and stops the timer");
        }

        // Reversi's captured discs used to change colour between one frame and
        // the next. The cursor opens on one of Black's opening moves, so the
        // first Space plays it, and it captures exactly one disc.
        {
            ReversiView v;
            v.resize(700, 700);
            v.show();
            pump(20);
            QAction* undo = nullptr;
            QAction* newGame = nullptr;
            for (QAction* action : v.gameActions()) {
                if (action->shortcut() == QKeySequence(QKeySequence::Undo))
                    undo = action;
                if (action->shortcut() == QKeySequence(QKeySequence::New))
                    newGame = action;
            }

            pressKey(&v, Qt::Key_Space);
            check(v.flightsInTheAir() == 1, "reversi: the captured disc turns over");
            check(settle(&v, 5000) && v.flightsInTheAir() == 0, "reversi: and finishes turning");
            const QByteArray saved = v.saveState();

            check(undo != nullptr && newGame != nullptr, "reversi: the view offers Undo and New Game");
            if (undo != nullptr && newGame != nullptr) {
                newGame->trigger();
                pressKey(&v, Qt::Key_Space);
                undo->trigger();
                check(v.flightsInTheAir() == 0, "reversi: undo takes the turning back with the move");

                pressKey(&v, Qt::Key_Space);
                newGame->trigger();
                check(v.flightsInTheAir() == 0, "reversi: a new game clears the air");

                pressKey(&v, Qt::Key_Space);
                check(!saved.isEmpty() && v.restoreState(saved) && v.flightsInTheAir() == 0,
                      "reversi: restoring a save clears the air");

                newGame->trigger();
                pressKey(&v, Qt::Key_Space);
                v.deactivate();
                check(v.flightsInTheAir() == 0 && activeTimers(&v) == 0,
                      "reversi: leaving the game clears the air and stops the timer");
            }
        }

        // Draughts: a double jump used to arrive at its last square with both
        // men already gone. The red man on (5,2) must take (4,3) then (2,3),
        // landing on (1,2); the white man on (0,7) is there so the capture
        // does not end the game, which would open the modal result box.
        {
            QByteArray doubleJump;
            {
                QDataStream out(&doubleJump, QIODevice::WriteOnly);
                out.setVersion(QDataStream::Qt_6_0);
                // Version 3, Red to move, you are Red, Easy, no last move.
                out << quint32(3) << qint8(0) << qint8(0) << qint8(0) << qint8(0);
                std::array<qint8, 64> board {};
                board[5 * 8 + 2] = 1;   // RedMan
                board[4 * 8 + 3] = 3;   // WhiteMan
                board[2 * 8 + 3] = 3;
                board[0 * 8 + 7] = 3;
                for (qint8 c : board)
                    out << c;
                out << qint8(0) << qint8(5) << qint8(2); // no moves since progress; the cursor on the red man
            }
            const auto jump = [](DraughtsView* view) {
                pressKey(view, Qt::Key_Space);
                for (int i = 0; i < 4; ++i)
                    pressKey(view, Qt::Key_Up);
                pressKey(view, Qt::Key_Space);
            };

            DraughtsView v;
            v.resize(700, 700);
            v.show();
            pump(20);
            QAction* undo = nullptr;
            QAction* newGame = nullptr;
            for (QAction* action : v.gameActions()) {
                if (action->shortcut() == QKeySequence(QKeySequence::Undo))
                    undo = action;
                if (action->shortcut() == QKeySequence(QKeySequence::New))
                    newGame = action;
            }

            check(v.restoreState(doubleJump), "draughts: the double-jump position loads");
            jump(&v);
            check(v.flightsInTheAir() == 2 && v.takenPiecesShown() == 2,
                  "draughts: a double jump travels two legs, and both men wait for it");
            check(settle(&v, 5000) && v.takenPiecesShown() == 0,
                  "draughts: both men go once the jumper lands");

            v.restoreState(doubleJump);
            jump(&v);
            check(v.flightsInTheAir() == 2, "draughts: the reloaded jump travels");
            check(v.restoreState(doubleJump) && v.flightsInTheAir() == 0,
                  "draughts: restoring a save clears the air");

            jump(&v);
            check(undo != nullptr, "draughts: the view offers Undo");
            if (undo != nullptr)
                undo->trigger();
            check(v.flightsInTheAir() == 0, "draughts: undo takes the travel back with the move");

            v.restoreState(doubleJump);
            jump(&v);
            // The reply is the computer's, but a press still lands the jumper:
            // it is hidden at its square until it does.
            pressKey(&v, Qt::Key_Space);
            check(v.flightsInTheAir() == 0, "draughts: a press lands the piece in the air");

            v.restoreState(doubleJump);
            jump(&v);
            check(newGame != nullptr, "draughts: the view offers New Game");
            if (newGame != nullptr)
                newGame->trigger();
            check(v.flightsInTheAir() == 0, "draughts: a new game clears the air");

            v.restoreState(doubleJump);
            jump(&v);
            v.deactivate();
            check(v.flightsInTheAir() == 0 && activeTimers(&v) == 0,
                  "draughts: leaving the game clears the air and stops the timer");
        }

        // The opening deals. The owner's call (2026-10-20): New Game deals in
        // motion, a game simply opened does not, and any press lands every
        // card still in the air.
        const auto newGameOf = [](GameView* view) -> QAction* {
            for (QAction* action : view->gameActions())
                if (action->shortcut() == QKeySequence(QKeySequence::New))
                    return action;
            return nullptr;
        };
        {
            KlondikeView v;
            v.resize(900, 640);
            v.show();
            pump(20);
            check(v.flightsInTheAir() == 0, "klondike: a table simply opened is already dealt");
            QAction* newGame = newGameOf(&v);
            check(newGame != nullptr, "klondike: the view offers New Game");
            if (newGame != nullptr) {
                newGame->trigger();
                check(v.flightsInTheAir() == 28, "klondike: New Game deals all 28 cards in motion");
                check(settle(&v, 20000) && v.flightsInTheAir() == 0 && activeTimers(&v) == 0,
                      "klondike: the deal lands and the timer stops");
                newGame->trigger();
                // On empty felt, so the press lands the deal and does nothing else.
                clickAt(&v, QPointF(v.width() - 4.0, v.height() - 4.0), Qt::LeftButton);
                check(v.flightsInTheAir() == 0, "klondike: a press lands the deal at once");
            }
        }
        {
            SpiderView v;
            v.resize(1000, 700);
            v.show();
            pump(20);
            check(v.flightsInTheAir() == 0, "spider: a table simply opened is already dealt");
            QAction* newGame = newGameOf(&v);
            check(newGame != nullptr, "spider: the view offers New Game");
            if (newGame != nullptr) {
                newGame->trigger();
                check(v.flightsInTheAir() == 54, "spider: New Game deals all 54 cards in motion");
                check(settle(&v, 20000) && v.flightsInTheAir() == 0 && activeTimers(&v) == 0,
                      "spider: the deal lands and the timer stops");
                newGame->trigger();
                clickAt(&v, QPointF(v.width() - 4.0, v.height() - 4.0), Qt::LeftButton);
                check(v.flightsInTheAir() == 0, "spider: a press lands the deal at once");
            }
            // GHUB-0229. The suit count is a new deal too, so it goes through
            // the same path as New Game: the old deal settles and the new one
            // flies in.
            auto* twoSuits = v.findChild<QAction*>(QStringLiteral("spider-suits-2"));
            check(twoSuits != nullptr, "spider: the view offers 2 Suits");
            if (twoSuits != nullptr) {
                twoSuits->trigger();
                check(v.flightsInTheAir() == 54,
                      "spider: switching suits deals all 54 cards in motion");
                check(settle(&v, 20000) && v.flightsInTheAir() == 0,
                      "spider: and that deal lands");
            }
        }
        {
            // GHUB-0229. A resumed game switched to a fresh deal is untouched,
            // so it saves nothing -- the switch must clear m_resumed.
            SpiderView played;
            played.resize(900, 640);
            clickAt(&played, QPointF(played.width() - 20, played.height() - 20), Qt::LeftButton);
            settle(&played, 20000);
            const QByteArray saved = played.saveState();
            SpiderView resumed;
            resumed.resize(900, 640);
            check(resumed.restoreState(saved), "spider: a played game reads back");
            auto* oneSuit = resumed.findChild<QAction*>(QStringLiteral("spider-suits-1"));
            if (oneSuit != nullptr) {
                oneSuit->trigger();
                settle(&resumed, 20000);
            }
            check(oneSuit != nullptr && resumed.saveState().isEmpty(),
                  "spider: a fresh deal after switching suits saves nothing");
        }
        {
            FreeCellView v;
            v.resize(900, 640);
            v.show();
            pump(20);
            check(v.flightsInTheAir() == 0, "freecell: a table simply opened is already dealt");
            QAction* newGame = newGameOf(&v);
            check(newGame != nullptr, "freecell: the view offers New Game");
            if (newGame != nullptr) {
                newGame->trigger();
                check(v.flightsInTheAir() == 52, "freecell: New Game deals all 52 cards in motion");
                check(settle(&v, 20000) && v.flightsInTheAir() == 0 && activeTimers(&v) == 0,
                      "freecell: the deal lands and the timer stops");
                newGame->trigger();
                clickAt(&v, QPointF(v.width() - 4.0, v.height() - 4.0), Qt::LeftButton);
                check(v.flightsInTheAir() == 0, "freecell: a press lands the deal at once");
                newGame->trigger();
                pressKey(&v, Qt::Key_Escape);
                pressKey(&v, Qt::Key_Space);
                check(v.flightsInTheAir() == 0, "freecell: so does a key");
            }
        }
        {
            PyramidView v;
            v.resize(900, 640);
            v.show();
            pump(20);
            check(v.flightsInTheAir() == 0, "pyramid: a table simply opened is already dealt");
            QAction* newGame = newGameOf(&v);
            check(newGame != nullptr, "pyramid: the view offers New Game");
            if (newGame != nullptr) {
                newGame->trigger();
                check(v.flightsInTheAir() == 28, "pyramid: New Game deals all 28 cards in motion");
                check(settle(&v, 20000) && v.flightsInTheAir() == 0 && activeTimers(&v) == 0,
                      "pyramid: the deal lands and the timer stops");
                // Down from the bottom row is the stock, and turning a stock
                // card sends that one card flying, so anything more is the deal.
                newGame->trigger();
                pressKey(&v, Qt::Key_Down);
                pressKey(&v, Qt::Key_Space);
                check(v.flightsInTheAir() == 1, "pyramid: a press lands the deal at once");
            }
        }
        {
            HeartsView v;
            v.resize(900, 680);
            v.show();
            pump(20);
            check(v.flightsInTheAir() == 0, "hearts: a table simply opened is already dealt");
            QAction* newGame = newGameOf(&v);
            check(newGame != nullptr, "hearts: the view offers New Game");
            if (newGame != nullptr) {
                newGame->trigger();
                check(v.flightsInTheAir() == 52, "hearts: New Game deals all 52 cards round the table");
                check(settle(&v, 20000) && v.flightsInTheAir() == 0, "hearts: the deal lands");
                newGame->trigger();
                pressKey(&v, Qt::Key_Left);
                check(v.flightsInTheAir() == 0, "hearts: a press lands the deal at once");
                newGame->trigger();
                v.deactivate();
                check(v.flightsInTheAir() == 0, "hearts: leaving the game lands the deal");
            }
        }

        int freecellTries = 0;
        bool freecellFlew = false;
        for (; freecellTries < 40 && !freecellFlew; ++freecellTries) {
            FreeCellView v;
            v.resize(900, 640);
            v.show();
            pump(10);
            freecellFlew = doubleClickEverywhere(&v, [&v] { return v.flightsInTheAir() > 0; });
            if (!freecellFlew)
                continue;

            // deactivate() must clear the air, not merely pause it: a flight
            // carries a destination captured when the card left, and the hub
            // resizes this page the moment it leaves.
            check(v.flightsInTheAir() > 0 && v.hasPendingAnimation(),
                  "freecell: a card is in the air to begin with");
            v.deactivate();
            check(v.flightsInTheAir() == 0 && !v.hasPendingAnimation(),
                  "freecell: and leaving the game clears the air");
            check(activeTimers(&v) == 0, "freecell: with no timer left running behind it");
        }
        check(freecellFlew, "freecell: double-clicking an ace sends it home with a visible journey");

        std::printf("      klondike found a home-able ace in %d deals, freecell in %d\n",
                    klondikeTries, freecellTries);

        // Spider is the starkest case in the bullet — thirteen cards leave a
        // column at once — and the only one no amount of poking at a random
        // deal will reach. So the position is BUILT: a one-suit game with King
        // down to Two in the first column and the Ace sitting alone in the
        // second, which is one drag away from a completed run.
        {
            std::vector<Card> deck = makeDeck(2, 1);
            std::array<std::vector<Card>, 14> byRank {};
            for (Card c : deck) {
                c.faceUp = true;
                if (c.rank >= 1 && c.rank <= 13)
                    byRank[std::size_t(c.rank)].push_back(c);
            }

            std::array<std::vector<Card>, 10> columns {};
            bool everyRankPresent = true;
            for (int rank = kKing; rank >= 2; --rank) {
                if (byRank[std::size_t(rank)].empty()) {
                    everyRankPresent = false;
                    break;
                }
                columns[0].push_back(byRank[std::size_t(rank)].back());
                byRank[std::size_t(rank)].pop_back();
            }
            check(everyRankPresent && !byRank[std::size_t(kAce)].empty(),
                  "spider: a two-pack one-suit deck has every rank to build a run from");
            columns[1].push_back(byRank[std::size_t(kAce)].back());
            byRank[std::size_t(kAce)].pop_back();

            // Everything else has to come back too: Spider's own restore
            // refuses a position that is not two whole packs less the runs
            // already taken off.
            std::vector<Card> rest;
            for (std::vector<Card>& bucket : byRank)
                rest.insert(rest.end(), bucket.begin(), bucket.end());
            // 41 to the columns leaves the stock at 50: whole rows of ten.
            std::vector<Card> stock;
            for (std::size_t i = 0; i < rest.size(); ++i) {
                if (i < 41)
                    columns[2 + (i % 8)].push_back(rest[i]);
                else
                    stock.push_back(rest[i]);
            }

            QByteArray blob;
            QDataStream out(&blob, QIODevice::WriteOnly);
            out.setVersion(QDataStream::Qt_6_0);
            out << quint32(1) << qint32(1) << qint32(0) << qint32(1);
            for (const std::vector<Card>& col : columns)
                cardcodec::writePile(out, col);
            cardcodec::writePile(out, stock);

            bool harvested = false;
            // The Ace's exact rect is the view's own business, so the drag is
            // swept over the second column's strip until one takes. Same
            // reasoning as nudgeIntoPlay: no copy of the layout to go stale.
            for (int attempt = 0; attempt < 12 && !harvested; ++attempt) {
                SpiderView v;
                v.resize(900, 640);
                v.show();
                pump(10);
                if (!v.restoreState(blob)) {
                    check(false, "spider: the built position is one the rules could have reached");
                    break;
                }
                pump(10);

                const QPointF from(v.width() * 1.5 / 10.0, 24.0 + attempt * 12.0);
                const QPointF to(v.width() * 0.5 / 10.0, v.height() * 0.25);
                QMouseEvent press(QEvent::MouseButtonPress, from, v.mapToGlobal(from),
                                  Qt::LeftButton, Qt::LeftButton, Qt::NoModifier);
                QApplication::sendEvent(&v, &press);
                for (int step = 1; step <= 4; ++step) {
                    const QPointF at = from + (to - from) * (step / 4.0);
                    QMouseEvent move(QEvent::MouseMove, at, v.mapToGlobal(at), Qt::NoButton,
                                     Qt::LeftButton, Qt::NoModifier);
                    QApplication::sendEvent(&v, &move);
                }
                QMouseEvent release(QEvent::MouseButtonRelease, to, v.mapToGlobal(to),
                                    Qt::LeftButton, Qt::NoButton, Qt::NoModifier);
                QApplication::sendEvent(&v, &release);

                if (v.flightsInTheAir() == 0)
                    continue;
                harvested = true;
                check(v.flightsInTheAir() == SpiderTable::kRunLength,
                      "spider: a completed run sends every one of its thirteen cards on its way");
                // Staggered, so it reads as a sequence rather than one smear —
                // which means it must still be going after a tick that would
                // have finished a single unstaggered card.
                // Waited for the first card to land, not a guessed 200 ms: one flight
                // takes about 455 ms, so a fixed pump found cards still flying
                // whether they were staggered or not (GHUB-0342, tests-39).
                const bool firstLanded =
                    pumpUntil([&v] { return v.flightsInTheAir() < SpiderTable::kRunLength; }, 20000);
                check(firstLanded && v.flightsInTheAir() > 0,
                      "spider: and they leave in order rather than at once");
                // Flights advance a fixed step per timer tick, so a busy
                // machine delivers fewer ticks and a fixed 3 s missed the
                // landing (GHUB-0204). Wait for the landing, with a ceiling.
                check(v.hasPendingAnimation(), "spider: a run in the air is pending animation");
                check(settle(&v, 20000) && v.flightsInTheAir() == 0,
                      "spider: the whole run arrives and stops flying");
                check(activeTimers(&v) == 0, "spider: with no timer left running behind it");
            }
            check(harvested, "spider: completing a run is visible as thirteen cards leaving");

            // A dealt row used to arrive all at once, and a run it finished
            // vanished with no sign of where. Same position, but the Ace waits
            // at the back of the stock, so it is the card the row deals onto
            // column 0 -- and column 1, which held it, takes a stock card.
            {
                std::array<std::vector<Card>, 10> rowColumns = columns;
                std::vector<Card> rowStock = stock;
                rowStock.push_back(rowColumns[1].back());
                rowColumns[1] = { rowStock.front() };
                rowStock.erase(rowStock.begin());

                QByteArray rowBlob;
                QDataStream rowOut(&rowBlob, QIODevice::WriteOnly);
                rowOut.setVersion(QDataStream::Qt_6_0);
                rowOut << quint32(1) << qint32(1) << qint32(0) << qint32(1);
                for (const std::vector<Card>& col : rowColumns)
                    cardcodec::writePile(rowOut, col);
                cardcodec::writePile(rowOut, rowStock);

                SpiderView v;
                v.resize(900, 640);
                v.show();
                pump(10);
                check(v.restoreState(rowBlob),
                      "spider: the built row position is one the rules could have reached");
                check(v.dealARowForTest(), "spider: the row deals");
                // Nine cards to the columns that keep theirs, the Ace to the
                // foot of its run, and the thirteen of that run on their way out.
                check(v.flightsInTheAir() == 9 + 1 + SpiderTable::kRunLength,
                      "spider: every dealt card flies from the stock, and the run the row "
                      "finished leaves after it");

                const QPointF felt(1.0, 1.0);
                QMouseEvent press(QEvent::MouseButtonPress, felt, v.mapToGlobal(felt),
                                  Qt::LeftButton, Qt::LeftButton, Qt::NoModifier);
                QApplication::sendEvent(&v, &press);
                QMouseEvent release(QEvent::MouseButtonRelease, felt, v.mapToGlobal(felt),
                                    Qt::LeftButton, Qt::NoButton, Qt::NoModifier);
                QApplication::sendEvent(&v, &release);
                check(v.flightsInTheAir() == 1 + SpiderTable::kRunLength,
                      "spider: a press lands the dealt cards, so none can be lifted unseen, "
                      "and the finished run keeps flying");

                check(settle(&v, 20000) && v.flightsInTheAir() == 0,
                      "spider: the dealt row and its finished run all arrive and stop flying");
                check(activeTimers(&v) == 0, "spider: with no timer left running behind the row");
            }
        }
    }

    // ---- theWindowAnswersWhileTheComputerThinks (GHUB-0047) ---------------
    //
    // Every engine used to search inside the signal handler that started it, on
    // the thread that also paints and handles input, so the window was
    // genuinely frozen for the duration. The measure is RELATIVE and
    // deliberately so: how fast a timer ticks is a property of the machine, and
    // this project has three red Windows legs to show for asserting an
    // environment constant. So an idle view is timed first and the thinking one
    // is held against it. On the old build the busy figure was near zero for
    // the length of the search; a slow runner moves both numbers together.
    {
        // The LONGEST GAP between ticks, not how many there were. Counting
        // ticks was the first attempt and it passed on the unfixed build --
        // 50 against an idle 60 -- because a single 100ms freeze inside a
        // 300ms window still leaves most of the ticks in place. What the
        // player feels is the length of one stretch with no response, so that
        // is what is measured.
        const auto worstGapOver = [](int ms) {
            QElapsedTimer clock;
            clock.start();
            qint64 last = 0;
            qint64 worst = 0;
            QTimer heartbeat;
            heartbeat.setInterval(5);
            QObject::connect(&heartbeat, &QTimer::timeout, [&] {
                worst = std::max(worst, clock.elapsed() - last);
                last = clock.elapsed();
            });
            heartbeat.start();
            while (clock.elapsed() < ms)
                QCoreApplication::processEvents(QEventLoop::AllEvents, 5);
            heartbeat.stop();
            // The tail counts too: a freeze still running when the window
            // closes has produced no tick to measure it with.
            return std::max(worst, clock.elapsed() - last);
        };

        // A real middlegame rather than the opening, so the search has work to
        // do. The moves are played through the engine's own game to guarantee
        // they are legal, then written in the format ChessView saves.
        chess::ChessGame game;
        std::vector<chess::Move> line;
        for (int ply = 0; ply < 21 && !game.isOver(); ++ply) {
            const std::vector<chess::Move> legal = game.legalMoves();
            if (legal.empty())
                break;
            // The middle of the list rather than the front: taking the first
            // every time walks into a shuffling draw that gives the engine
            // almost nothing to think about.
            const chess::Move m = legal[legal.size() / 2];
            line.push_back(m);
            game.play(m);
        }

        QByteArray blob;
        QDataStream out(&blob, QIODevice::WriteOnly);
        out.setVersion(QDataStream::Qt_6_0);
        // Level 2 is Hard, which carries the largest node budget and so the
        // longest freeze this game was ever capable of.
        out << quint32(1) << qint32(2) << qint32(line.size());
        for (const chess::Move& m : line) {
            out << qint8(m.from.row) << qint8(m.from.col) << qint8(m.to.row) << qint8(m.to.col)
                << qint8(m.promotion);
        }

        ChessView chess;
        chess.resize(620, 620);
        chess.show();
        pump(30);
        // The best of up to three readings: one stall on a shared runner is the
        // machine, not the window, and it once cost a release trial run (195ms
        // against a fixed 60ms bar, on a commit whose CI leg passed).
        qint64 idle = worstGapOver(1200);
        for (int retry = 0; retry < 2 && idle >= 60; ++retry)
            idle = std::min(idle, worstGapOver(1200));

        // Best of up to three here too (tests-41), as the idle reading is: one
        // stall on a shared runner must not fail a correct build against a
        // bar of idle * 3 + 40. The position is restored before EACH reading,
        // so every one measures a search that has just begun; a build that
        // freezes freezes in all three. Stops at the first reading that is
        // inside the bar, so a quiet machine pays for one.
        bool loaded = chess.restoreState(blob);
        check(loaded, "chess: a middlegame position with the computer to move loads");
        qint64 busy = 0;
        for (int attempt = 0; loaded && attempt < 3; ++attempt) {
            if (attempt > 0)
                loaded = chess.restoreState(blob);
            if (!loaded)
                break;
            const qint64 reading = worstGapOver(1200);
            busy = attempt == 0 ? reading : std::min(busy, reading);
            if (busy <= idle * 3 + 40)
                break;
        }

        std::printf("      longest stretch with no response: idle %lldms, "
                    "while the computer thinks %lldms\n",
                    static_cast<long long>(idle), static_cast<long long>(busy));
        // Relative, with slack, because a heartbeat's own jitter belongs to the
        // machine and this project has three red Windows legs from asserting an
        // environment constant. The unfixed build froze for the whole search --
        // a whole multiple of this bound, not a nudge past it.
        // What the idle reading must guarantee is only that the bound below can
        // still see a freeze, which fills the whole 1200ms window. Asserting a
        // fixed figure here asserted the runner.
        check(idle * 3 + 40 < 1200,
              "chess: an idle window answers promptly enough to measure a freeze against");
        check(busy <= idle * 3 + 40,
              "chess: the window never stops answering for long while the computer thinks");

        // And the answer still arrives — a responsive window that never plays
        // is not the win. WAITED FOR rather than timed: a fixed pump asserts
        // how fast the machine is, and a first attempt at 4000ms duly failed
        // under the sanitizer build, where the same search takes several times
        // longer. The cap is only there so a genuine hang ends the run.
        // Compared by the number of plies, never by the bytes: the blob written
        // above is version 1 and saveState() writes version 2, so the two differ at
        // once and "differs" held before any move was played (GHUB-0337).
        const auto plies = [](const QByteArray& saved) {
            QDataStream in(saved);
            in.setVersion(QDataStream::Qt_6_0);
            quint32 version = 0;
            qint32 level = 0;
            qint32 count = -1;
            in >> version >> level >> count;
            return count;
        };
        QElapsedTimer arriving;
        arriving.start();
        while (plies(chess.saveState()) <= qint32(line.size()) && arriving.elapsed() < 60000)
            pump(50);
        std::printf("      the computer's move arrived after %lldms\n",
                    static_cast<long long>(arriving.elapsed()));
        check(plies(chess.saveState()) == qint32(line.size()) + 1,
              "chess: and the move it was working out is actually played");

        // Abandonment, which the roadmap named as where this kind of change
        // goes wrong. Every route that makes a search in flight answer the
        // wrong question is taken while it is still running, and the last of
        // them destroys the view outright — the one that would be a
        // use-after-free rather than a wrong move. Worth running under
        // -DGAMESHUB_SANITIZE=ON, where a worker still holding view state
        // aborts instead of getting away with it.
        for (int round = 0; round < 6; ++round) {
            ChessView churn;
            churn.resize(620, 620);
            churn.show();
            check(churn.restoreState(blob), "chess: the churn position loads");
            pump(30);   // long enough for the search to have set off

            switch (round % 3) {
            case 0:
                churn.deactivate();     // the hub leaves mid-search
                churn.activate();
                break;
            case 1:
                for (QAction* a : churn.gameActions()) {
                    if (a->isCheckable() && a->text() == QStringLiteral("Easy"))
                        a->trigger();   // a level change mid-search
                }
                break;
            default:
                for (QAction* a : churn.gameActions()) {
                    if (a->text() == QStringLiteral("New Game"))
                        a->trigger();   // a new game mid-search
                }
                break;
            }
            pump(20);
            // ...and then the view goes away with a worker still running.
        }
        check(true, "chess: abandoning a search mid-flight leaves nothing behind");
        // Every abandoned worker has to finish into a dead view while the
        // sanitizer is still watching. The searches run on Qt's global pool.
        check(QThreadPool::globalInstance()->waitForDone(30000),
              "chess: and every abandoned search runs to its end");
    }

    // ---- the engine's stale timer (GHUB-0140) ----
    //
    // advance() hands the turn over with QTimer::singleShot, and nothing in
    // the three engine games can call that shot back once it is in the air.
    // New Game, Undo, a level change and the hub leaving the page all go
    // through abandonSearch(), which bumps a generation and clears m_thinking
    // -- but the timer still fires, and before the fix it went straight into
    // startSearch(). That captures the board AS IT IS NOW together with the
    // CURRENT generation, so engineMoveReady's generation test passed and the
    // engine played a move for the player's own side. The board was then left
    // waiting for a side whose turn had already been taken, which is the
    // deadlock that was reported.
    //
    // Four things are locked, for each of the three games:
    //
    //   INV-1  A move the player makes puts the game on the computer's clock.
    //          That is what schedules the timer, so without it everything
    //          below is asserting about a timer that was never set.
    //   INV-2  Left standing, that move is answered. The answer is TIMED, and
    //          the figure is what sets the wait INV-3 and INV-4 use -- a wait
    //          shorter than a search would let a broken guard through.
    //   INV-3  Undone before the timer fires, the board is still exactly as
    //          Undo left it once that wait has passed: no piece was moved on
    //          the player's behalf.
    //   INV-4  And the game still says it is the player's to move, rather than
    //          sitting on a clock that nobody can run down.
    //
    // The position is private to each view, so the observation is the public
    // surface: the rendered board and the statusChanged line. No wall-clock
    // constant is asserted anywhere here -- the wait is derived from what the
    // engine on THIS machine has just been measured taking, which is the rule
    // the three red Windows legs taught.
    {
        const bool wasLegible = Legibility::instance().enabled();
        // The click points below mirror each view's boardRect with the switch
        // OFF; with it on the board gives up a strip at the bottom and every
        // one of them lands a row out.
        Legibility::instance().setEnabled(false);

        // Each view's OWN boardRect, never a copy of its arithmetic. The copies
        // that used to sit here went stale the moment GHUB-0063 reserved room
        // outside the frame for the turn bands, and the checks below failed on
        // geometry none of them is about.
        const auto centreOf = [](const QRect& r, int row, int col) {
            const double cell = r.width() / 8.0;
            return QPointF(r.x() + (col + 0.5) * cell, r.y() + (row + 0.5) * cell);
        };

        // Two views per game rather than one: the control keeps its move and
        // the subject takes it back, and the two have to be independent for
        // the timing off the first to mean anything about the second.
        const auto lockStaleTimer = [&](const char* game, GameView* control, GameView* subject,
                                        auto playAMove) {
            const auto say = [game](const char* what) {
                return QStringLiteral("%1: %2")
                    .arg(QString::fromUtf8(game), QString::fromUtf8(what))
                    .toUtf8();
            };

            // INV-2. Waited for rather than timed out: a fixed pump asserts how
            // fast the machine is, and the sanitizer build is several times
            // slower than this one. The cap is only there so a hang ends the
            // run instead of the suite.
            playAMove(control);
            const QImage waiting = renderOf(control);
            QElapsedTimer clock;
            clock.start();
            while (renderOf(control) == waiting && clock.elapsed() < 30000)
                pump(25);
            const qint64 replyMs = clock.elapsed();
            const bool answered = renderOf(control) != waiting;
            check(answered, say("the engine answers a move that is left standing").constData());
            // No answer: replyMs is the 30 s cap, and the wait below would be
            // 90 s per game over a failure already reported (tests-42).
            if (!answered)
                return;

            // INV-1.
            QString statusLine;
            QObject::connect(subject, &GameView::statusChanged,
                             [&statusLine](const QString& text) { statusLine = text; });
            playAMove(subject);
            check(statusLine.contains(QStringLiteral("thinking")),
                  say("the player's move puts the game on the computer's clock").constData());

            QAction* undo = nullptr;
            for (QAction* a : subject->gameActions()) {
                if (a->text() == QStringLiteral("Undo"))
                    undo = a;
            }
            check(undo != nullptr && undo->isEnabled(),
                  say("the move offers an undo").constData());
            if (undo == nullptr)
                return;

            // Taken back before the event loop has been pumped at all, so the
            // search is still only SCHEDULED -- which is the one state
            // abandonSearch() cannot reach into.
            undo->trigger();
            const QString settled = statusLine;
            const QImage board = renderOf(subject);

            // Three times the measured reply and never under a second and a
            // half, so a search set off by the stale timer has had ample room
            // to land its move.
            const int wait = int(std::max<qint64>(replyMs * 3 + 500, 1500));
            pump(wait);

            const QImage later = renderOf(subject);
            int changed = 0;
            for (int y = 0; y < board.height(); ++y)
                for (int x = 0; x < board.width(); ++x)
                    if (board.pixel(x, y) != later.pixel(x, y))
                        ++changed;

            // Printed on every run, pass or fail: the log alone then says which
            // game moved, by how much, and what the game thought it was doing.
            std::printf("      %s: engine reply %lldms, waited %dms after the undo; "
                        "%d pixels changed (expected 0)\n",
                        game, static_cast<long long>(replyMs), wait, changed);
            std::printf("      %s: statusLine was \"%s\", is now \"%s\"\n", game,
                        qUtf8Printable(settled), qUtf8Printable(statusLine));

            check(changed == 0,
                  say("the search scheduled before the undo never moves a piece").constData());
            check(statusLine == settled,
                  say("and the game is still the player's to move").constData());
        };

        {
            ChessProbe control;
            ChessProbe subject;
            control.resize(640, 640);
            subject.resize(640, 640);
            lockStaleTimer("chess", &control, &subject, [&](GameView* v) {
                const QRect r = static_cast<ChessProbe*>(v)->boardRect();
                clickAt(v, centreOf(r, 6, 4), Qt::LeftButton);   // the pawn on e2
                clickAt(v, centreOf(r, 4, 4), Qt::LeftButton);   // push it to e4
            });
        }

        {
            ReversiProbe control;
            ReversiProbe subject;
            control.resize(520, 520);
            subject.resize(520, 520);
            lockStaleTimer("reversi", &control, &subject, [&](GameView* v) {
                clickAt(v, centreOf(static_cast<ReversiProbe*>(v)->boardRect(), 2, 3),
                        Qt::LeftButton);   // a legal opening
            });
        }

        {
            DraughtsProbe control;
            DraughtsProbe subject;
            control.resize(560, 560);
            subject.resize(560, 560);
            lockStaleTimer("draughts", &control, &subject, [&](GameView* v) {
                // Red starts at the bottom and moves up.
                const QRect r = static_cast<DraughtsProbe*>(v)->boardRect();
                clickAt(v, centreOf(r, 5, 2), Qt::LeftButton);
                clickAt(v, centreOf(r, 4, 3), Qt::LeftButton);
            });
        }

        Legibility::instance().setEnabled(wasLegible);
    }

    // ---- aDrawnChessGameIsNotALoss (GHUB-0190) ----
    //
    // A draw is neither a win nor a loss, so it plays no jingle -- Draughts'
    // rule since GHUB-0169. Chess played the losing one for stalemate,
    // repetition, the fifty-move rule and bare kings alike. Asked of the choice
    // rather than of a finished game: the result box is modal, and a modal
    // dialog in an offscreen test hangs rather than fails.
    {
        using chess::Colour;
        using chess::Result;
        check(ChessView::jingleFor(Result::WhiteWins, Colour::White) == Sound::kWin,
              "chess: a win plays the winning jingle");
        check(ChessView::jingleFor(Result::BlackWins, Colour::White) == Sound::kLose,
              "chess: a loss plays the losing one");
        check(ChessView::jingleFor(Result::BlackWins, Colour::Black) == Sound::kWin,
              "chess: and which is which follows the side the player has");
        check(ChessView::jingleFor(Result::Draw, Colour::White) == nullptr,
              "chess: a draw plays no jingle at all");
    }

    aGameIsBankedWhileItIsBeingPlayed();
    openingAGameDoesNotRewriteItsSave();
    aRefusedMahjongSaveSaysSo();
    settingsWarningStaysOnThePlaySurface();
    snakeWaitsWhileRulesAreOpen();
    smallHubFixes();

    aHintRingsTheCardThenTheTarget<KlondikeView>(QStringLiteral("klondike"));
    aHintRingsTheCardThenTheTarget<SpiderView>(QStringLiteral("spider"));
    aHintRingsTheCardThenTheTarget<FreeCellView>(QStringLiteral("freecell"));
    aHintRingsTheCardThenTheTarget<PyramidView>(QStringLiteral("pyramid"));
    freeCellHintAt4kCoversNoCard();
    klondikeHintAt4kCoversNoCard();
    solitaireRecordKeepsStatistics();
    winCelebrationFallsAndSkips();
    klondikeShowsItsStatistics();
    klondikeWinCascades();
    heartsShowsTheCurrentTurnAndRefusal();
    heartsLevelsUndoAndWhy();
    winnableDealsOnlyIsKept<KlondikeView>(QStringLiteral("klondike"));
    winnableDealsOnlyIsKept<FreeCellView>(QStringLiteral("freecell"));
    anInterruptedDragPutsTheRunBack<KlondikeView>(QStringLiteral("Solitaire"));
    anInterruptedDragPutsTheRunBack<SpiderView>(QStringLiteral("Spider"));

    aCardHeldUpIsNotAMove<KlondikeView>(QStringLiteral("klondike"), true);
    aCardHeldUpIsNotAMove<SpiderView>(QStringLiteral("spider"), false);
    aCardHeldUpIsNotAMove<FreeCellView>(QStringLiteral("freecell"), false);

    sudokuRemembersItsDifficulty();

    aWidthLimitedPyramidUsesItsWidth();
    theRedealCueFitsItsSlot();

    aFullSpiderTableStaysOnTheSurface();

    idsAndKeysSurviveATranslation();

    boardsTakeTheKeyboard();
    cursorWaitsForTheKeys();
    cardCursorLeavesTheCardAlone();

    noughtsPlaysAndKeepsItsPlace();
    mahjongPlaysAndKeepsItsPlace();
    mahjongShapesAreChosenAndKept();
    mahjongTableWaitsAndKeepsItsPlace();
    mahjongTableKeepsItsCorner();
    mahjongTableRiichi();
    holdLineRedrawsItsBackdrop();
    holdLinePausesAndKeepsItsTable();
    runnerPausesAndKeepsItsTable();
    laneRunnerSteersAndSharesTheTable();
    runnersKeepARelaxedPace();
    runnersShowTheirGoals();
    runnersKeepGemSets();
    laneStartCardClearsTheScorePlate();
    runnerStartCardClearsTheScorePlate();
    laneHazeLetGoOutOfSight();
    bestScoreFollowsTheTable();
    holdLineBannerStaysOffThePause();
    holdLineHitsLandWithWeight();
    canopyLightChangesGradually();
    chessSlideRepaintsOnlyWhatMoves();
    runnersLetGoOfTheirArt();
    pitScenerySitsStill();
    runnerKeepsRealTime<LaneView>("lane runner");
    runnerKeepsRealTime<RunnerView>("runner");
    runnerHitStops<LaneView>("lane runner");
    runnerHitStops<RunnerView>("runner");
    runnerSeasonsComeInTurn();
    runnerSeasonsLeavePathGrassItsColour();
    twistyTurnsByDragAndKey();
    twistyResumesPausedSave();
    twistyGuideShowsTheWay();
    twistyGuidedSolveSetsNoBestTime();
    undoNeverCountsAWinTwice();
    piecesSettleAndGoodMovesGlint();
    hintSentencesSayTheOnce();
    chessLabelsStandOnTheFrame();
    hintPlatesLeaveTheNumbersInView();
    captionWordsKeepClearOfTheSides();

    turnLightFollowsTheTurn();
    turnLightComesUpAndHolds();
    turnLightFreezesWhenLeft();
    turnLightStartsLitWhenNotActive();
    turnLightCrossesOver();
    turnLightAnswersTheSwitch();

    savesFromOlderBuildsStillLoad();

    fuzzSavedGames(150);

    deactivatedGameAsksForNoRepaints();
    feltFromTheCacheIsTheFelt();
    cardCachesHoldAPackAt4K();
    ticksRepaintOnlyWhatMoved();
    runnerViewsCoverEveryPixel();

#ifdef GAMESHUB_UPDATER
    updaterAsksBeforeItChecks();
    updaterInstallsOnlyWhatVerifies();
    updateNotesLoadNothing();
    updaterAnswersEveryManualCheck();
    updaterSettlesAfterTheQuestion();
    updateRequestNamesNoLanguage();
#endif

    pinDealSeed(20260929);
    // GHUB-0283's restore checks. Here rather than beside the other save
    // checks because each builds games, and so draws deal seeds that the
    // deal-sensitive Canasta play check above was tuned without.
    heartsRestoreTrustsTheTableNotTheFlags();
    scoresReadTheFileBeforeRecording();
    twenty48RefusesAStuckSave();
    twenty48EveryTileNumberFits();
    canastaSavesCarryTheirOwnLayout();
    canastaTakesTheKeyboard();
    heartsHoldHandComputerLeadsAfterTheDeal();
    spiderDealRowPutsTheHeldRunBack();
    canastaNewGameLetsGoOfADrag();
    canastaSaysWhyAMoveIsOutOfTurn();
    canastaUndoStopsAtTheHandBoundary();
    spiderDealFliesFaceDown();
    heartsRecordsAWinWhileHidden();
    canastaRestoreChecksTheTarget();
    solitaireSmallFixes();
    sudokuClockStopsWhenSolved();
    sudokuHintUndoAndAutoMarks();
    minesweeperClockStopsAtTheEnd();
    gameClockCounts();
    gameClockRestoreAndCap();
    minesweeperV1RestoreKeepsTheCursorOnTheField();
    minesweeperNoGuessAndHint();
    pinballLeavingDropsThePlunger();
    pinballEffectsOnTheTable();
    pinballRepeatHitsShareOnePopup();
    snakeGlidesBurstsAndKeepsItsSpeed();
    snakeModesAreKeptAndScoredApart();
    twenty48AnimatesAndMarks();
    twenty48SizesAreKeptAndScoredApart();
    seaBattlePlacesFiresAndKeeps();
    pinballCalloutsOnTheTable();
    pinballMultiballOnTheTable();
    pinballNudgeOnTheTable();
    staleThinkTimersStartNothing();
    reversiDrawIsSilent();
    theBoardShowsWhatWasTakenAndPlayed<ChessProbe>(QStringLiteral("chess"), chessSaveAfter(41), QPoint(4, 6),
                                                   QPoint(4, 4));
    theBoardShowsWhatWasTakenAndPlayed<DraughtsProbe>(QStringLiteral("draughts"), draughtsSaveAfter(40), QPoint(2, 5),
                                                      QPoint(3, 4));
    anOldDraughtsSaveHasNoMovesToList();
    aBoardHintTakesThreePresses<ChessProbe>(QStringLiteral("chess"), QPoint(4, 6), QPoint(4, 4));
    aBoardHintTakesThreePresses<DraughtsProbe>(QStringLiteral("draughts"), QPoint(2, 5), QPoint(3, 4));
    aBoardHintTakesThreePresses<ReversiProbe>(QStringLiteral("reversi"), std::nullopt, QPoint(3, 2));
    chessRestoresALongGame();
    chessClickOffTheBoardPutsThePieceDown();
    mahjongUndoKeepsItsShapeAndHistory();
    canastaGameOverShowsTheStoredBest();
    canastaBestScoreIsKeptOnlyForAWin();
    // Last, because it leaves levels and switches stored that earlier checks
    // take as defaults. Clearing them here instead, under Windows, left the
    // score store reading a registry key that was gone.
    reviewChecks();

    // Nothing is left behind where the store is the registry.
    QSettings().clear();
    std::printf("\n%s\n", g_failures == 0 ? "All UI checks passed." : "FAILURES PRESENT.");
    return g_failures == 0 ? 0 : 1;
}
