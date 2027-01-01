#include "heartsview.h"

#include "legibility.h"
#include "legiblefont.h"
#include "scores.h"
#include "sound.h"
#include "cards/cardart.h"
#include "cards/cardcodec.h"
#include "cards/hintglow.h"
#include "theme.h"

#include <QCoreApplication>
#include <QActionGroup>
#include <QDataStream>
#include <QFontInfo>
#include <QMessageBox>
#include <QPushButton>
#include <QKeyEvent>
#include <QMouseEvent>
#include <QPainter>
#include <QSettings>
#include <QTimer>

#include <algorithm>
#include <cmath>

namespace {

// Seats are drawn clockwise from the player: 0 bottom, 1 left, 2 top, 3 right.
// Translated where they are shown, in the HeartsView context.
const char* kSeatNames[HeartsEngine::kPlayers] = {
    QT_TRANSLATE_NOOP("HeartsView", "You"),
    QT_TRANSLATE_NOOP("HeartsView", "West"),
    QT_TRANSLATE_NOOP("HeartsView", "North"),
    QT_TRANSLATE_NOOP("HeartsView", "East"),
};

constexpr int kAiDelayMs = 600;
constexpr int kTrickPauseMs = 900;
// While the computers say why, each waits this long after its card: one
// short sentence, read slowly (GHUB-0441).
constexpr int kWhyReadMs = 2600;

// untranslated: settings keys and values
const QString kLevelKey = QStringLiteral("hearts/level"); // untranslated: settings key
const QString kSayWhyKey = QStringLiteral("hearts/say_why"); // untranslated: settings key

struct LevelChoice {
    HeartsEngine::Level level;
    const char* key;
    const char* label;
    const char* tip;
};
const LevelChoice kLevels[] = {
    { HeartsEngine::Level::Easy, "easy", QT_TRANSLATE_NOOP("HeartsView", "Easy"), // untranslated: settings value
      QT_TRANSLATE_NOOP("HeartsView", "When following suit, they play high with no points on the trick and low otherwise") },
    { HeartsEngine::Level::Medium, "medium", QT_TRANSLATE_NOOP("HeartsView", "Medium"), // untranslated: settings value
      QT_TRANSLATE_NOOP("HeartsView", "Careful players: they duck under every trick they can") },
    { HeartsEngine::Level::Hard, "hard", QT_TRANSLATE_NOOP("HeartsView", "Hard"), // untranslated: settings value
      QT_TRANSLATE_NOOP("HeartsView", "Crafty players: they count the cards, hunt the queen of spades and run out of short suits") },
};

// How far a card chosen for the pass rises out of the hand, as a fraction of a
// card's height. Named because two places have to agree on it: the hand draws
// the lift, and the caption has to keep clear of where it lifted to.
constexpr double kPassLift = 0.18;

// An opponent's hand is drawn as a short fanned stack of backs. Named for the
// same reason: the painter lays the fan out and opponentStackRect() has to
// report the room it takes.
constexpr double kFanStepX = 3.0;
constexpr double kFanStepY = 2.0;
constexpr int kFanCards = 6;

// Where the i-th back of a seat's stack sits, relative to the seat's own rect.
//
// East fans towards the centre of the table rather than towards the wall. Its
// pile is anchored to the right edge, so fanning right ran the front card a
// pixel off the window and cut its border away (GHUB-0092) -- a card with a
// missing edge reads as a rendering fault rather than as a design. West already
// fans inwards from the left edge, so mirroring East also makes the two sides
// match, with each seat's front card facing the table.
QPointF fanOffset(int seat, int i)
{
    const double direction = (seat == 3) ? -1.0 : 1.0;
    return { direction * i * kFanStepX, i * kFanStepY };
}

QString directionName(HeartsEngine::PassDirection d)
{
    switch (d) {
    case HeartsEngine::PassDirection::Left:
        return QCoreApplication::translate("HeartsView", "left");
    case HeartsEngine::PassDirection::Right:
        return QCoreApplication::translate("HeartsView", "right");
    case HeartsEngine::PassDirection::Across:
        return QCoreApplication::translate("HeartsView", "across");
    case HeartsEngine::PassDirection::Hold:
        return QCoreApplication::translate("HeartsView", "nobody");
    }
    return {};
}
}

HeartsView::HeartsView(QWidget* parent)
    : GameView(parent)
{
    setMinimumSize(HeartsView::minimumSizeHint());
    setFocusPolicy(Qt::StrongFocus);

    m_timer = new QTimer(this);
    m_timer->setSingleShot(true);
    connect(m_timer, &QTimer::timeout, this, &HeartsView::step);
    m_turnTimer = new QTimer(this);
    m_turnTimer->setInterval(Theme::kTurnLightTickMs);
    connect(m_turnTimer, &QTimer::timeout, this, &HeartsView::stepTurnLight);

    buildActions();
    dealTable();
}

void HeartsView::buildActions()
{
    auto* newAction = new QAction(tr("New Game"), this);
    newAction->setShortcut(QKeySequence::New);
    connect(newAction, &QAction::triggered, this, &HeartsView::newGame);
    m_actions.append(newAction);

    m_passAction = new QAction(tr("Pass 3 Cards"), this);
    m_passAction->setEnabled(false);
    connect(m_passAction, &QAction::triggered, this, &HeartsView::confirmPass);
    m_actions.append(m_passAction);

    // Next Hand is on the toolbar as well as on the hand-over box, so closing
    // the box does not end the match: the phase stays HandOver until a hand is
    // asked for, and New Game is not the only way on.
    m_nextHandAction = new QAction(tr("Next Hand"), this);
    m_nextHandAction->setEnabled(false);
    connect(m_nextHandAction, &QAction::triggered, this, &HeartsView::startNextHand);
    m_actions.append(m_nextHandAction);

    // GHUB-0441: your last card back, until you play the next one.
    m_undoAction = new QAction(tr("Undo"), this);
    m_undoAction->setShortcut(QKeySequence::Undo);
    m_undoAction->setToolTip(tr("Take back the last card you played (Ctrl+Z)"));
    m_undoAction->setEnabled(false);
    connect(m_undoAction, &QAction::triggered, this, &HeartsView::undoLastCard);
    m_actions.append(m_undoAction);

    auto* sep = new QAction(this);
    sep->setSeparator(true);
    m_actions.append(sep);

    // Three levels, each with a style of its own; the choice is kept.
    auto* group = new QActionGroup(this);
    const QString stored = QSettings().value(kLevelKey).toString();
    for (const LevelChoice& choice : kLevels)
        if (stored == QLatin1String(choice.key))
            m_level = choice.level;
    for (const LevelChoice& choice : kLevels) {
        auto* a = new QAction(tr(choice.label), this);
        a->setObjectName(QStringLiteral("hearts-level-%1").arg(QLatin1String(choice.key))); // untranslated: an object name
        a->setToolTip(tr(choice.tip));
        a->setCheckable(true);
        group->addAction(a);
        a->setChecked(choice.level == m_level);
        const HeartsEngine::Level level = choice.level;
        const QString key = QLatin1String(choice.key);
        connect(a, &QAction::toggled, this, [this, level, key](bool on) {
            if (!on)
                return;
            QSettings().setValue(kLevelKey, key);
            setLevel(level);
        });
        m_actions.append(a);
    }
    m_engine.setLevel(m_level);

    m_sayWhy = QSettings().value(kSayWhyKey, true).toBool();
    m_sayWhyAction = new QAction(tr("Say Why"), this);
    m_sayWhyAction->setObjectName(QStringLiteral("hearts-say-why")); // untranslated: an object name
    m_sayWhyAction->setToolTip(tr("Say on the table why each computer player chose its card, and wait while you read it"));
    m_sayWhyAction->setCheckable(true);
    m_sayWhyAction->setChecked(m_sayWhy);
    connect(m_sayWhyAction, &QAction::toggled, this, [this](bool on) {
        m_sayWhy = on;
        QSettings().setValue(kSayWhyKey, on);
        if (!on)
            m_why.clear();
        update();
    });
    m_actions.append(m_sayWhyAction);
}

void HeartsView::setLevel(HeartsEngine::Level level)
{
    m_level = level;
    m_engine.setLevel(level);
    if (m_beforeMyCard)
        m_beforeMyCard->setLevel(level);
}

int HeartsView::pauseAfterComputer(bool trickDone) const
{
    const int base = trickDone ? kTrickPauseMs : kAiDelayMs;
    return m_sayWhy && !m_why.isEmpty() ? std::max(base, kWhyReadMs) : base;
}

void HeartsView::undoLastCard()
{
    if (!m_beforeMyCard || m_engine.phase() != HeartsEngine::Phase::Playing
        || m_beforeMyCard->handNumber() != m_engine.handNumber())
        return;
    m_timer->stop();
    landDeal();
    m_engine = *m_beforeMyCard;
    m_engine.setLevel(m_level);
    m_beforeMyCard.reset();
    m_awaitingCollect = false;
    m_why.clear();
    update();
    refresh(tr("Your card is back in your hand. Play again."));
}

QString HeartsView::whySentence(int seat, const HeartsEngine::AiPlay& play, Suit led) const
{
    using Why = HeartsEngine::Why;
    const QString beaten = cardInWords(play.winning);
    QString why;
    switch (play.why) {
    case Why::OnlyCard: why = tr("it was the only card it could play"); break;
    case Why::LeadLow: why = tr("a low lead rarely wins the trick"); break;
    case Why::LeadToVoid: why = tr("it leads its shortest suit, to run out of it"); break;
    case Why::LeadSpadeForQueen: why = tr("a spade below the queen, to draw the queen of spades out"); break;
    case Why::Duck: why = tr("it stays under %1, so the trick goes to someone else").arg(beaten); break;
    case Why::TakeSafeTrick: why = tr("there are no points in the trick, so it wins it with its highest card"); break;
    case Why::KeepQueen: why = tr("it can win without taking the queen of spades and her thirteen points"); break;
    case Why::CannotDuck: why = tr("every card it had would beat %1, so it spent its lowest").arg(beaten); break;
    case Why::PlaysLowest: why = tr("there are points in the trick, so it plays its lowest card"); break;
    case Why::GetRidOfHigh: why = tr("there are no points in the trick yet, so it gets rid of a high card"); break;
    case Why::QueenUnderSpade: why = tr("%1 is winning, so the queen of spades goes under it").arg(beaten); break;
    case Why::ShedQueen: why = tr("it has no %1, so it gives away the queen of spades").arg(suitName(led)); break;
    case Why::ShedHighSpade: why = tr("it has no %1, so it gets rid of a spade above the queen").arg(suitName(led)); break;
    case Why::ShedHeart: why = tr("it has no %1, so it gets rid of a heart").arg(suitName(led)); break;
    case Why::ShedShortSuit: why = tr("it has no %1, so it plays high from a short suit to run out of it").arg(suitName(led)); break;
    case Why::ShedHigh: why = tr("it has no %1, so it gets rid of its highest card").arg(suitName(led)); break;
    }
    return tr("%1 played %2: %3.").arg(tr(kSeatNames[seat]), cardInWords(play.card), why);
}

// GHUB-0016. The rules as HeartsEngine enforces them, what its computer
// players do, and the controls as the mouse and key handlers below take them.
QString HeartsView::rulesText() const
{
    return tr(
        "<h3>The aim</h3>"
        "<p>Take as few points as you can. Points come from hearts and from the "
        "Queen of spades. When the game ends, the player with the lowest score "
        "wins.</p>"

        "<h3>How it plays</h3>"
        "<p>There are four players. You sit at the bottom. The computer plays West "
        "on your left, North across from you, and East on your right. Each player "
        "gets thirteen cards.</p>"
        "<p><b>Passing.</b> Before each hand, everyone passes three cards to another "
        "player. The direction changes every hand. First you pass left, to West. "
        "Then right, to East. Then across, to North. On the fourth hand nobody "
        "passes. Then it starts again.</p>"
        "<p><b>Tricks.</b> A trick is one round where each player puts down one "
        "card. The first card is the lead. Everyone else must play a card of the "
        "same suit if they have one. If they have none, they may play any card. "
        "The highest card of the suit that was led wins the trick. Aces are high. "
        "The winner takes the four cards and leads the next trick.</p>"
        "<ul>"
        "<li>Whoever holds the two of clubs leads it to start each hand.</li>"
        "<li>On that first trick nobody may play a heart or the Queen of spades, "
        "unless they hold nothing else.</li>"
        "<li>You may not lead a heart until hearts are broken. Hearts are broken "
        "once a heart, or the Queen of spades, has been played. If you hold only "
        "hearts, you may lead one anyway.</li>"
        "</ul>"
        "<p><b>Scoring.</b> At the end of a hand, each heart you took is one point. "
        "The Queen of spades is thirteen points. There are twenty-six points in "
        "every hand.</p>"
        "<p>If one player takes all twenty-six, that is called shooting the moon. "
        "That player scores nothing for the hand, and every other player scores "
        "twenty-six.</p>"
        "<p><b>The end.</b> The game ends after a hand in which anyone reaches one "
        "hundred points or more. The lowest total wins. Players can tie. Your best "
        "winning score is kept, and lower is better.</p>"
        "<p><b>The computer players.</b> Choose how they play on the toolbar. The "
        "choice is kept.</p>"
        "<ul>"
        "<li><b>Easy</b> players are hasty. When they follow suit, they play high "
        "if the trick has no points yet and play their lowest card otherwise. "
        "They lead low and discard their highest card when they cannot follow.</li>"
        "<li><b>Medium</b> players are careful. They pass the Queen of spades, the "
        "King and Ace of spades and high hearts. They play the highest card that "
        "still loses the trick, and take a trick only when it holds no points. "
        "When they cannot follow, they throw away the Queen of spades first, then "
        "high spades, then hearts.</li>"
        "<li><b>Hard</b> players are crafty. They also count the cards already "
        "played, lead low spades to draw out the Queen, drop the Queen under a "
        "higher spade, and run out of a short suit early so they can throw cards "
        "onto it later.</li>"
        "</ul>"
        "<p>With Say Why on, each computer card comes with a line on the table "
        "saying why it was played, and the computer waits while you read it.</p>"

        "<h3>Controls</h3>"
        "<p><b>With the mouse:</b></p>"
        "<ul>"
        "<li>When passing, click a card to choose it. It rises out of your hand. "
        "Click it again to change your mind. When three are chosen, press Pass 3 "
        "Cards.</li>"
        "<li>When playing, click a card to play it. On your turn, cards you may not "
        "play are dimmed. If you click one, the table says why it cannot go.</li>"
        "</ul>"
        "<p><b>With the keyboard:</b></p>"
        "<ul>"
        "<li>When you use the keys, a gold frame shows which card in your hand you "
        "are on. Left and Right arrows move it.</li>"
        "<li>When passing, Space chooses or unchooses the card. Enter passes the "
        "three cards. Escape clears all your choices.</li>"
        "<li>When playing, Space or Enter plays the card.</li>"
        "</ul>"
        "<p><b>On the toolbar:</b></p>"
        "<ul>"
        "<li>New Game starts a whole new game, with every score back at zero. Ctrl+N "
        "does the same.</li>"
        "<li>Pass 3 Cards sends your three chosen cards. It only works once three "
        "are chosen.</li>"
        "<li>Next Hand deals the next hand once a hand is over. The box that shows "
        "the scores has a Next Hand button too.</li>"
        "<li>Undo takes back the last card you played, and the computers' cards "
        "after it, until you play your next card. Ctrl+Z does the same. A finished "
        "hand cannot be taken back.</li>"
        "<li>Easy, Medium and Hard choose how the computers play. Say Why turns "
        "the line about each computer card on and off.</li>"
        "</ul>");
}

void HeartsView::newGame()
{
    dealTable();
    launchDeal();
}

void HeartsView::dealTable()
{
    landDeal();
    m_engine.newGame();
    Sound::instance().play(Sound::kShuffle);
    m_beforeMyCard.reset();
    m_why.clear();
    m_selected.clear();
    m_awaitingCollect = false;
    m_announced = false;
    m_newBest = false;
    update();
    refresh();
    // A hold hand starts in the play phase and may not be the player's lead.
    if (m_engine.phase() == HeartsEngine::Phase::Playing)
        m_timer->start(kAiDelayMs);
}

void HeartsView::activate()
{
    m_turnFades = true;
    if (m_turn.moving())
        m_turnTimer->start();
    // Pick the hand back up. deactivate() stops the clock wherever it stood,
    // so without this the computers stay frozen mid-trick and the game is
    // stuck — a worse bug than the one stopping them fixes.
    if (m_awaitingCollect
        || (m_engine.phase() == HeartsEngine::Phase::Playing && m_engine.currentPlayer() != 0))
        m_timer->start(kAiDelayMs);
    // An announcement that came due while the hub was elsewhere.
    if (m_announcePending) {
        m_announcePending = false;
        announceHand();
    }
    refresh();
}

void HeartsView::deactivate()
{
    // The deal is a QTimer too (GHUB-0046); it lands rather than freezes.
    landDeal();
    m_timer->stop();
    // The cross-fade freezes rather than finishing, as the AI's clock does.
    m_turnFades = false;
    m_turnTimer->stop();
}

void HeartsView::startNextHand()
{
    if (m_engine.phase() != HeartsEngine::Phase::HandOver)
        return;
    landDeal();
    m_engine.nextHand();
    m_beforeMyCard.reset();
    m_why.clear();
    launchDeal();
    m_announced = false;
    m_selected.clear();
    update();
    refresh();
    if (m_engine.phase() == HeartsEngine::Phase::Playing)
        m_timer->start(kAiDelayMs);
}


void HeartsView::confirmPass()
{
    if (m_engine.phase() != HeartsEngine::Phase::Passing || m_selected.size() != 3)
        return;

    m_engine.setPass(0, m_selected);
    for (int p = 1; p < HeartsEngine::kPlayers; ++p)
        m_engine.setPass(p, m_engine.chooseAiPass(p));

    m_engine.executePass();
    m_selected.clear();
    m_passAction->setEnabled(false);
    update();
    refresh();

    if (m_engine.currentPlayer() != 0)
        m_timer->start(kAiDelayMs);
}

void HeartsView::step()
{
    // The computers wait for the deal to land, as players wait for the
    // dealer. The clock is single-shot, so ask again on the next tick --
    // returning without it left a Hold hand's computer lead never played
    // (GHUB-0292).
    if (!m_flights.empty()) {
        m_timer->start(kAiDelayMs);
        return;
    }
    if (m_awaitingCollect) {
        finishTrick();
        return;
    }

    if (m_engine.phase() != HeartsEngine::Phase::Playing)
        return;

    if (m_engine.trickComplete()) {
        m_awaitingCollect = true;
        m_timer->start(kTrickPauseMs);
        return;
    }

    const int seat = m_engine.currentPlayer();
    if (seat == 0)
        return; // the player's move

    // The sound says a card went down, so it must not play unless one did.
    // A refused computer play would otherwise be silent-but-audible: the noise
    // plays, the turn does not advance, and the timer restarts on a trick that
    // never changed (GHUB-0160). Falling back to a legal card keeps the hand
    // finishable rather than freezing the table on a bug in chooseAiCard.
    const HeartsEngine::AiPlay choice = m_engine.chooseAiPlay(seat);
    const Suit led = m_engine.trick().empty() ? choice.card.suit : m_engine.trick().front().second.suit;
    bool played = m_engine.playCard(seat, choice.card);
    m_why = played && m_sayWhy ? whySentence(seat, choice, led) : QString();
    if (!played) {
        const std::vector<Card> legal = m_engine.legalPlays(seat);
        played = !legal.empty() && m_engine.playCard(seat, legal.front());
    }
    if (played)
        Sound::instance().play(Sound::kCardPlace);
    update();
    refresh();

    // Leave a completed trick on the table briefly before sweeping it up.
    m_timer->start(pauseAfterComputer(m_engine.trickComplete()));
    if (m_engine.trickComplete())
        m_awaitingCollect = true;
}

void HeartsView::finishTrick()
{
    m_awaitingCollect = false;
    m_engine.collectTrick();
    Sound::instance().play(Sound::kCardDeal);
    update();
    refresh();

    if (m_engine.phase() == HeartsEngine::Phase::GameOver) {
        // Recorded here, not in the announcement: that waits for the page to
        // be shown again, and a game that ended off-screen and was then closed
        // lost its win -- the save is already gone at GameOver (GHUB-0299).
        // A win is recorded by the total you finished on, lower is better,
        // and a shared low is not a win (GHUB-0160). recordLow() says "new
        // best" only once, so the box reads the answer kept here.
        m_newBest = !m_engine.winnerIsShared() && m_engine.winner() == 0
            && Scores::instance().recordLow(Scores::heartsBestScore(), m_engine.total(0));
    }
    if (m_engine.phase() == HeartsEngine::Phase::HandOver
        || m_engine.phase() == HeartsEngine::Phase::GameOver) {
        announceHand();
        return;
    }

    if (m_engine.currentPlayer() != 0)
        m_timer->start(kAiDelayMs);
}

void HeartsView::announceHand()
{
    if (m_announced)
        return;
    m_announced = true;

    QTimer::singleShot(300, this, [this] {
        if (m_engine.phase() != HeartsEngine::Phase::HandOver && m_engine.phase() != HeartsEngine::Phase::GameOver)
            return;
        // deactivate() stops m_timer, and cannot stop this. Leaving Hearts
        // inside the 300 ms would otherwise open a modal box over whatever game
        // the hub moved to, and its Next Hand would then run a whole hand on a
        // page nobody is looking at -- the defect the deactivate() override
        // exists to prevent, reached by a second route. Hold it until we are
        // back instead.
        if (!isVisible()) {
            m_announced = false;
            m_announcePending = true;
            return;
        }
        m_announcePending = false;
        const bool over = m_engine.phase() == HeartsEngine::Phase::GameOver;
        // The win was recorded as the last trick was collected (finishTrick).
        const bool shared = m_engine.winnerIsShared();
        const bool newBest = over && m_newBest;

        QString detail = scoreSummary();

        QMessageBox box(this);
        box.setWindowTitle(over ? tr("Game over") : tr("Hand over"));
        if (over) {
            const int w = m_engine.winner();
            if (shared) {
                QStringList tied;
                for (int p = 0; p < HeartsEngine::kPlayers; ++p)
                    if (m_engine.total(p) == m_engine.total(w))
                        tied << tr(kSeatNames[p]);
                box.setText(tr("A tie — %1 finish level on %2.")
                                .arg(tied.join(tr(" and ")))
                                .arg(m_engine.total(w)));
            } else {
                box.setText(w == 0 ? tr("You win!")
                                   : tr("%1 wins.").arg(tr(kSeatNames[w])));
            }
        } else {
            box.setText(tr("Hand complete."));
        }
        if (newBest)
            detail = tr("%1\n\nA new best — your lowest winning score yet!").arg(detail);
        else if (over && Scores::instance().has(Scores::heartsBestScore()))
            detail = tr("%1\n\nBest winning score: %2.")
                         .arg(detail)
                         .arg(Scores::instance().best(Scores::heartsBestScore()));
        box.setInformativeText(detail.trimmed());

        QAbstractButton* go = box.addButton(over ? tr("New Game")
                                                 : tr("Next Hand"),
                                            QMessageBox::AcceptRole);
        box.addButton(tr("Close"), QMessageBox::RejectRole);
        box.exec();

        if (box.clickedButton() != go)
            return;

        if (over)
            newGame();
        else
            startNextHand();
    });
}

QString HeartsView::scoreSummary() const
{
    // One whole line per seat, joined rather than appended to, so no
    // translated sentence is built from pieces.
    QStringList lines;
    for (int p = 0; p < HeartsEngine::kPlayers; ++p) {
        lines << tr("%1: %2 this hand, %3 total")
                     .arg(tr(kSeatNames[p]))
                     .arg(m_engine.handPoints(p))
                     .arg(m_engine.total(p));
    }
    return lines.join(QLatin1Char('\n'));
}

QString HeartsView::scorePanelText() const
{
    // Headed by the caption, which is not painted on its own while the panel
    // is up: two plates in the middle of an empty table compete for the eye.
    QStringList lines;
    switch (m_engine.phase()) {
    case HeartsEngine::Phase::HandOver:
        lines << captionText() << scoreSummary();
        lines << tr("Press Next Hand to deal.");
        break;
    case HeartsEngine::Phase::GameOver:
        lines << captionText() << scoreSummary();
        break;
    case HeartsEngine::Phase::Passing:
    case HeartsEngine::Phase::Playing:
        break;
    }
    return lines.join(QLatin1Char('\n'));
}

QRectF HeartsView::scorePanelArea() const
{
    // The whole table, moved so the plate centres where the trick is played:
    // between hands that is the one empty place. On a short window that
    // centre puts the plate over North's name, so it never starts above the
    // bottom of that label.
    const QRectF table(rect());
    const QRectF plate = Theme::captionRect(table, scorePanelText(), captionFont(table), Qt::AlignTop);
    const double middle = trickCardRect(0).united(trickCardRect(2)).center().y();
    const double belowNorth = seatLabelRect(2).bottom() + 6;
    const double top = std::max(middle - plate.height() / 2, belowNorth);
    return table.translated(0, top - plate.top());
}

QRectF HeartsView::scorePanelRect() const
{
    const QString text = scorePanelText();
    if (text.isEmpty())
        return {};
    return Theme::captionRect(scorePanelArea(), text, captionFont(QRectF(rect())), Qt::AlignTop);
}

QString HeartsView::captionText() const
{
    // Why the last press did nothing. It goes on the table as well as in the
    // status line, because the status line is not read during play.
    if (!m_reason.isEmpty())
        return m_reason;
    switch (m_engine.phase()) {
    case HeartsEngine::Phase::Passing:
        return tr("Choose 3 cards to pass %1 — %2 chosen.")
            .arg(directionName(m_engine.passDirection()))
            .arg(m_selected.size());
    case HeartsEngine::Phase::HandOver:
        return tr("Hand over.");
    case HeartsEngine::Phase::GameOver:
        return tr("Game over.");
    case HeartsEngine::Phase::Playing:
        break;
    }

    const std::vector<std::pair<int, Card>>& trick = m_engine.trick();
    if (m_engine.trickComplete())
        return tr("Trick complete.");
    const QString turn = m_engine.currentPlayer() == 0
        ? tr("Your turn.")
        : tr("%1 is thinking…").arg(tr(kSeatNames[m_engine.currentPlayer()]));
    if (trick.empty())
        return m_engine.currentPlayer() == 0 ? tr("Your lead.") : turn;

    // Spelled out rather than a ♥ glyph: the suit led is the one fact that
    // decides what you may play, and a symbol at sentence size is what the
    // legibility switch exists to stop the player squinting at.
    return tr("%1 led %2.  %3")
        .arg(tr(kSeatNames[trick.front().first]))
        .arg(suitName(trick.front().second.suit))
        .arg(turn);
}

int HeartsView::litSeat() const
{
    switch (m_engine.phase()) {
    case HeartsEngine::Phase::Passing:
        // Everyone passes at once, but the game is waiting on YOUR three
        // cards: confirmPass() chooses the computers' at the moment you
        // confirm yours. So you are the seat being waited on (GHUB-0063
        // § 4.2, the owner's call 2026-09-21).
        return 0;
    case HeartsEngine::Phase::Playing:
        // A complete trick is nobody's turn -- the cards are on the table
        // waiting to be gathered. trickComplete() has to be read as well as
        // the flag: step() calls refresh() after the card that completes a
        // trick and only THEN sets m_awaitingCollect, so the flag alone is
        // never set when refresh() looks.
        if (m_awaitingCollect || m_engine.trickComplete())
            return -1;
        return m_engine.currentPlayer();
    case HeartsEngine::Phase::HandOver:
    case HeartsEngine::Phase::GameOver:
        break;
    }
    return -1;
}

QRectF HeartsView::turnArea(int seat) const
{
    QRectF area;
    if (seat == 0) {
        for (int i = 0; i < int(m_engine.hand(0).size()); ++i)
            area = area.isNull() ? handCardRect(i) : area.united(handCardRect(i));
    } else if (seat > 0 && seat < HeartsEngine::kPlayers) {
        area = opponentStackRect(seat);
    }
    if (area.isNull() || area.width() <= 0.0)
        return {};
    const double grow = cardWidth() * 0.5;
    return area.adjusted(-grow, -grow, grow, grow).intersected(QRectF(rect()));
}

void HeartsView::stepTurnLight()
{
    if (!m_turn.step(Theme::kTurnLightTickMs))
        m_turnTimer->stop();
    update();
}

void HeartsView::refresh(const QString& reason)
{
    m_reason = reason;
    // A card played or a hand dealt can leave the cursor past the last card.
    m_cursor = std::clamp(m_cursor, 0, std::max(0, int(m_engine.hand(0).size()) - 1));
    m_turn.setSeat(litSeat(), m_turnFades);
    if (m_turnFades && m_turn.moving() && !m_turnTimer->isActive())
        m_turnTimer->start();
    update();

    // The same sentence as the caption on the table, so the two cannot drift;
    // captionText() already puts a refusal's reason first.
    const QString state = captionText();

    m_passAction->setEnabled(m_engine.phase() == HeartsEngine::Phase::Passing
                             && m_selected.size() == 3);
    if (m_nextHandAction != nullptr)
        m_nextHandAction->setEnabled(m_engine.phase() == HeartsEngine::Phase::HandOver);
    if (m_undoAction != nullptr)
        m_undoAction->setEnabled(m_beforeMyCard && m_engine.phase() == HeartsEngine::Phase::Playing
                                 && m_beforeMyCard->handNumber() == m_engine.handNumber());

    Q_EMIT statusChanged(tr("%1   You %2  West %3  North %4  East %5   %6")
                             .arg(state)
                             .arg(m_engine.total(0))
                             .arg(m_engine.total(1))
                             .arg(m_engine.total(2))
                             .arg(m_engine.total(3))
                             .arg(m_engine.heartsBroken() ? tr("hearts broken")
                                                          : tr("hearts intact")));
}

// ---------------------------------------------------------------------------
// Geometry
// ---------------------------------------------------------------------------

double HeartsView::cardWidth() const
{
    // The player's 13 cards overlap; the width is set so a full hand fits with
    // room for the opponents down the sides.
    const double byWidth = (width() - 200.0) / 8.0;
    const double byHeight = height() / 5.4;
    const double small = std::clamp(std::min(byWidth, byHeight), 40.0, 92.0);
    // Past that the cards grow with the window, since the owner reads them by
    // their pips (GHUB-0456). A sixth of the height or so is the most that
    // keeps North's stack and name, the trick, the caption and the hand apart.
    return std::max(small, std::min(byWidth, height() / 6.2));
}

QRectF HeartsView::handCardRect(int index) const
{
    const std::vector<Card>& hand = m_engine.hand(0);
    const double w = cardWidth();
    const double h = cardHeight();
    const int n = int(hand.size());
    if (n == 0)
        return {};

    // A wide card overlaps its neighbour so the whole hand keeps 30 px of felt
    // at each side.
    const double overlap = n > 1 ? std::min(w, (width() - 60.0 - w) / (n - 1)) : w;
    const double total = overlap * (n - 1) + w;
    const double x = (width() - total) / 2 + index * overlap;

    // Selected cards lift, which is how the player sees their pass forming.
    const bool lifted = std::find(m_selected.begin(), m_selected.end(), hand[std::size_t(index)])
        != m_selected.end();
    return { x, height() - h - 16 - (lifted ? h * kPassLift : 0.0), w, h };
}

QRectF HeartsView::trickCardRect(int seat) const
{
    const double w = cardWidth() * kTrickCardScale;
    const double h = w * 1.4;
    const QPointF c(width() / 2.0, height() / 2.0 - cardHeight() * 0.25);
    const double dx = w * 0.85;
    const double dy = h * 0.55;

    switch (seat) {
    case 0: return { c.x() - w / 2, c.y() + dy * 0.4, w, h };
    case 1: return { c.x() - dx - w / 2, c.y() - h / 2, w, h };
    case 2: return { c.x() - w / 2, c.y() - dy - h * 0.6, w, h };
    default: return { c.x() + dx - w / 2, c.y() - h / 2, w, h };
    }
}

QRectF HeartsView::opponentStackRect(int seat) const
{
    // The room a full stack takes, not the room the current one takes: a pile
    // that crept towards the edge as its owner played cards away would be worse
    // than one that simply sits where it sits.
    const QRectF base = opponentRect(seat);
    return base.united(base.translated(fanOffset(seat, kFanCards - 1)));
}

QRectF HeartsView::captionArea() const
{
    return areaForCaption(captionText(), nullptr);
}

QRectF HeartsView::areaForCaption(const QString& text, const QFont* sentence) const
{
    const auto fits = [&](const QRectF& area) {
        const QRectF plate = Theme::captionRect(area, text, sentence ? *sentence : captionFont(area));
        return area.contains(plate);
    };
    // The hand is anchored to the bottom, so the caption goes in the gap above
    // it rather than in a reserved band — a band here would come off the cards.
    // Two things live in that gap and the caption must yield to both.
    //
    // Cards chosen for the pass rise out of the hand, and the plate is bottom
    // aligned, so without this term the three cards you just chose slide under
    // it and lose the top of their gold outline (GHUB-0085).
    const double lift = m_selected.empty() ? 0.0 : cardHeight() * kPassLift;
    const double bottom = height() - cardHeight() - 16 - lift;

    // And the trick sits above. cardWidth() is capped, so past a certain width
    // the trick stops moving down the window while the plate keeps rising to
    // meet it: at 900x600 and 1400x620 the plate covered the seat-0 card, which
    // is the one YOU played, while the other three stayed visible (GHUB-0084).
    // Seat 0 is the lowest of the four, so its bottom edge is the whole trick's.
    // Reserved whether or not a card is there, so the plate does not hop up the
    // window each time a trick is swept.
    const double top = std::min(trickCardRect(0).bottom(), bottom);
    const QRectF gap(0.0, top, double(width()), bottom - top);

    // A plate that does not FIT the gap is not drawn at all, and this is where
    // that is decided. Theme::layoutCaption bails on a zero WIDTH and never on
    // a height: it bottom-anchors the plate inside whatever area it is handed
    // and grows it UPWARD, so a gap too small does not shrink the plate -- it
    // puts it over the seat-0 card, which is the one YOU just played. At
    // 1900x564, the widest shape the hub allows at its floor, the gap is about
    // 28px against a plate of about 44 (GHUB-0147, and GHUB-0084 before it).
    //
    // An empty AREA rather than a decision taken in paintEvent, because this is
    // what the check reads too: captionRect() of an empty area is an empty
    // plate, which overlaps nothing, so the rule can be asserted flatly instead
    // of being excused whenever the gap happens to be small.
    //
    // Seat 0's rect is derived ONCE, here. The attempt before this one raised
    // the trick by a shortfall it worked out separately; the two derivations
    // disagreed about the same geometry and it reddened the Windows leg twice.
    if (fits(gap))
        return gap;

    // The gap cannot hold it. Rather than drop the sentence -- the switch
    // exists to put one on the table, and dropping it is the one thing worse
    // than a plate in the wrong place -- move it into the felt BESIDE the
    // trick. At the wide, short shapes where the gap runs out that is the
    // emptiest part of the board, because the trick and the hand are both
    // centred while the window is not.
    //
    // Built from the same trickCardRect() calls the gap above uses, so there is
    // still one source for where the trick is, and bounded on the left by
    // seat 1, whose cards sit against that edge.
    double leftmost = double(width());
    double trickTop = double(height());
    double trickBottom = 0.0;
    for (int seat = 0; seat < 4; ++seat) {
        const QRectF r = trickCardRect(seat);
        leftmost = std::min(leftmost, r.left());
        trickTop = std::min(trickTop, r.top());
        trickBottom = std::max(trickBottom, r.bottom());
    }
    const double left = opponentRect(1).right() + 10.0;
    const QRectF beside(left, trickTop, leftmost - left - 10.0, trickBottom - trickTop);
    if (beside.width() > 140.0 && beside.height() > 0.0 && fits(beside))
        return beside;

    // Neither place will hold it, so nothing is drawn -- an empty area is what
    // Theme::layoutCaption already bails on. Better a missing sentence than one
    // over the card you just played.
    return {};
}

QRectF HeartsView::opponentRect(int seat) const
{
    const double w = cardWidth() * 0.7;
    const double h = w * 1.4;
    switch (seat) {
    case 1: return { 14, height() / 2.0 - h / 2, w, h };
    case 2: return { width() / 2.0 - w / 2, 14, w, h };
    default: return { width() - 14 - w, height() / 2.0 - h / 2, w, h };
    }
}

QFont HeartsView::seatLabelFont() const
{
    // The name and card count grow with the cards, or at 4K they read like
    // the status bar beside a stack a third of a card's height tall.
    QFont f = font();
    f.setBold(true);
    const int grown = int(std::lround(cardWidth() * 0.12));
    if (grown > QFontInfo(f).pixelSize())
        f.setPixelSize(grown);
    return f;
}

QRectF HeartsView::seatLabelRect(int seat) const
{
    const double h = std::max(20.0, QFontInfo(seatLabelFont()).pixelSize() * 1.5);
    return { 8, opponentRect(seat).bottom() + 20, width() - 16.0, h };
}

// ---------------------------------------------------------------------------
// Painting
// ---------------------------------------------------------------------------

void HeartsView::paintEvent(QPaintEvent*)
{
    QPainter p(this);
    p.setRenderHint(QPainter::Antialiasing, true);
    // One match per flight; see cardflight::suppressAt.
    m_flightConsumed.assign(m_flights.size(), 0);

    Theme::paintFelt(p, rect(), Theme::kFeltBlueTop, Theme::kFeltBlueBottom);

    // Whose turn it is, on the felt and under every card. The leaving light is
    // painted first so the arriving one sits on top where they meet.
    const TurnLight lit = m_turn.value();
    const bool legible = Legibility::instance().enabled();
    if (lit.leavingSeat >= 0)
        Theme::paintTurnLight(p, turnArea(lit.leavingSeat), lit.leavingLevel, legible);
    if (lit.seat >= 0)
        Theme::paintTurnLight(p, turnArea(lit.seat), lit.level, legible);

    // Opponents: a fanned stack of backs plus a name and card count.
    for (int seat = 1; seat < HeartsEngine::kPlayers; ++seat) {
        const QRectF r = opponentRect(seat);
        const int n = int(m_engine.hand(seat).size());
        // The fan grows as the deal reaches it; the count beside it is the
        // hand's own.
        const int dealtHere = n - int(std::count_if(m_flights.begin(), m_flights.end(),
                                                    [seat](const cardflight::Flight& f) {
                                                        return f.destination == seat;
                                                    }));
        for (int i = 0; i < std::min(dealtHere, kFanCards); ++i)
            CardArt::paintBack(p, r.translated(fanOffset(seat, i)));

        p.setFont(seatLabelFont());
        p.setPen(litSeat() == seat ? QColor(0xff, 0xd5, 0x4f) : QColor(0xd6, 0xdd, 0xe6));

        // Anchor each label to the edge its seat sits against, or the left and
        // right names run off the window.
        const QString text = QStringLiteral("%1 (%2)")
                                 .arg(tr(kSeatNames[seat]))
                                 .arg(n);
        const QRectF label = seatLabelRect(seat);
        // Qt::Alignment rather than int: these are flag enums, so storing them
        // in an int makes the `|` below a signed bitwise operation.
        const Qt::Alignment align = (seat == 1) ? Qt::AlignLeft
            : (seat == 3)                       ? Qt::AlignRight
                                                : Qt::AlignHCenter;
        // drawText takes int flags, and QFlags converts to unsigned, so the
        // narrowing is spelled out rather than left implicit.
        p.drawText(label, int(align | Qt::AlignVCenter), text);
    }

    // The trick in the middle.
    for (const auto& [seat, card] : m_engine.trick())
        CardArt::paintFace(p, trickCardRect(seat), card);

    if (m_engine.trick().empty() && m_engine.phase() == HeartsEngine::Phase::Playing) {
        p.setPen(QColor(255, 255, 255, 60));
        QFont f = font();
        growByPoints(f, 2.0);
        p.setFont(f);
        p.drawText(QRectF(0, height() / 2.0 - 40, width(), 40), Qt::AlignCenter,
                   m_engine.currentPlayer() == 0 ? tr("Your lead")
                                                 : tr("Waiting…"));
    }

    // Between hands, the scores where the trick was (GHUB-0220).
    const QString scores = scorePanelText();
    if (!scores.isEmpty())
        Theme::paintCaption(p, scorePanelArea(), scores, captionFont(QRectF(rect())), Qt::AlignTop);

    // The player's hand, left to right.
    const std::vector<Card>& hand = m_engine.hand(0);
    const std::vector<Card> legal = m_engine.legalPlays(0);
    const bool playing = m_engine.phase() == HeartsEngine::Phase::Playing
        && m_engine.currentPlayer() == 0 && !m_engine.trickComplete();

    for (int i = 0; i < int(hand.size()); ++i) {
        // A dealt card still in the air is not in the hand yet.
        if (cardflight::suppressAt(m_flights, m_flightConsumed, 0, hand[std::size_t(i)]))
            continue;
        const QRectF r = handCardRect(i);
        CardArt::paintFace(p, r, hand[std::size_t(i)]);

        // Dim what cannot legally be played, rather than silently ignoring the
        // click later.
        const bool allowed = !playing
            || std::find(legal.begin(), legal.end(), hand[std::size_t(i)]) != legal.end();
        if (!allowed) {
            p.save();
            p.setBrush(QColor(0, 0, 0, 110));
            p.setPen(Qt::NoPen);
            p.drawRoundedRect(r, r.width() * 0.08, r.width() * 0.08);
            p.restore();
        }
        if (std::find(m_selected.begin(), m_selected.end(), hand[std::size_t(i)]) != m_selected.end())
            CardArt::paintHighlight(p, r, QColor(0xff, 0xd5, 0x4f));
    }
    // Cards on their way round the table, over everything they cross.
    for (const cardflight::Flight& f : m_flights) {
        const QSizeF size = f.destination == 0 ? handCardRect(0).size() : opponentRect(f.destination).size();
        const QRectF r(cardflight::settlingPositionOf(f, cardflight::settleReach(size.height())), size);
        if (f.card.faceUp)
            CardArt::paintFace(p, r, f.card);
        else
            CardArt::paintBack(p, r);
    }

    // Only once the keys are in use (GHUB-0219).
    if (!hand.empty() && keyboardCursorShown())
        Theme::paintCardCursor(p, handCardRect(m_cursor), legible);

    // GHUB-0441: why the last computer played its card, large, with the
    // usual sentence under it when large play is on.
    if (scores.isEmpty() && (!m_reason.isEmpty() || (m_sayWhy && !m_why.isEmpty()))) {
        QString text = m_reason.isEmpty() ? m_why : m_reason;
        if (legible && m_reason.isEmpty())
            text += QLatin1Char('\n') + captionText();
        const QFont sentence = HintGlow::sentenceFont(font(), QRectF(rect()), legible);
        Theme::paintCaption(p, areaForCaption(text, &sentence), text, sentence);
    } else if (scores.isEmpty()) {
        paintStatusCaption(p, captionArea());
    }
}

void HeartsView::launchDeal()
{
    const QSizeF card = handCardRect(0).size();
    const QPointF from(width() / 2.0 - card.width() / 2.0, height() / 2.0 - card.height() / 2.0);
    std::size_t most = 0;
    for (int seat = 0; seat < HeartsEngine::kPlayers; ++seat)
        most = std::max(most, m_engine.hand(seat).size());
    int dealt = 0;
    for (std::size_t k = 0; k < most; ++k) {
        for (int seat = 0; seat < HeartsEngine::kPlayers; ++seat) {
            const std::vector<Card>& hand = m_engine.hand(seat);
            if (k >= hand.size())
                continue;
            cardflight::Flight f;
            f.card = hand[k];
            f.card.faceUp = (seat == 0);
            f.from = from;
            // Your hand is sorted, so your cards arrive left to right.
            f.to = seat == 0 ? handCardRect(int(k)).topLeft()
                             : opponentRect(seat)
                                   .translated(fanOffset(seat, std::min(int(k), kFanCards - 1)))
                                   .topLeft();
            f.delay = dealt++ * cardflight::kStagger;
            f.destination = seat;
            m_flights.push_back(f);
        }
    }

    cardflight::startFlightTimer(m_flightTimer, this, m_flights);
}

void HeartsView::landDeal()
{
    cardflight::landFlights(m_flights, m_flightTimer);
    update();
}

void HeartsView::resizeEvent(QResizeEvent* event)
{
    if (isVisible() && !m_flights.empty())
        landDeal();
    GameView::resizeEvent(event);
}

void HeartsView::applyLegibility(bool enabled)
{
    landDeal();
    GameView::applyLegibility(enabled);
}

void HeartsView::mousePressEvent(QMouseEvent* event)
{
    if (event->button() != Qt::LeftButton)
        return;
    landDeal();

    // Topmost card first: the hand is drawn left to right, so later cards
    // overlap earlier ones. The cursor follows the mouse, so the two ways of
    // playing never disagree about where you are, and the press then goes
    // through the same function the keyboard's Space does.
    for (int i = int(m_engine.hand(0).size()) - 1; i >= 0; --i) {
        if (handCardRect(i).contains(event->position())) {
            m_cursor = i;
            pressAtCursor();
            return;
        }
    }
}

// ---------------------------------------------------------------------------
// Keyboard (GHUB-0168): the boards' scheme, with the owner's two calls for
// Hearts (2026-09-28). The cursor walks every card in the hand, dimmed ones
// included. While passing, Space picks or unpicks and Enter sends the three;
// Enter never picks. During play Space and Enter both play the card.
// ---------------------------------------------------------------------------

// Why `card` cannot go down now, in the words the rules would use. Only asked
// about a card the engine has just refused.
QString HeartsView::refusalFor(const Card& card) const
{
    // The engine decides why; this only puts it into words.
    switch (m_engine.refusalFor(0, card)) {
    case HeartsEngine::Refusal::NotYourTurn:
        return tr("Wait for your turn.");
    case HeartsEngine::Refusal::TwoOfClubsLeads:
        return tr("The two of clubs leads the first trick.");
    case HeartsEngine::Refusal::HeartsNotBroken:
        return tr("Hearts are not broken yet, so you cannot lead one.");
    case HeartsEngine::Refusal::MustFollow:
        return tr("You must follow %1.").arg(suitName(m_engine.trick().front().second.suit));
    case HeartsEngine::Refusal::None: // not asked of a legal card; fall to the last reason
    case HeartsEngine::Refusal::NoPointsFirstTrick:
        break;
    }
    return tr("No points on the first trick.");
}

void HeartsView::pressAtCursor()
{
    const std::vector<Card>& hand = m_engine.hand(0);
    if (m_cursor < 0 || m_cursor >= int(hand.size()))
        return;
    const Card card = hand[std::size_t(m_cursor)];

    if (m_engine.phase() == HeartsEngine::Phase::Passing) {
        auto it = std::find(m_selected.begin(), m_selected.end(), card);
        if (it != m_selected.end()) {
            m_selected.erase(it);
        } else if (m_selected.size() < 3) {
            m_selected.push_back(card);
        } else {
            refresh(tr("Three cards are picked. Unpick one to choose another."));
            return;
        }
        update();
        refresh();
        return;
    }

    if (m_engine.phase() != HeartsEngine::Phase::Playing)
        return;
    const HeartsEngine before = m_engine;
    if (!m_engine.playCard(0, card)) {
        refresh(refusalFor(card));
        return;
    }
    m_beforeMyCard = before;
    Sound::instance().play(Sound::kCardPlace);
    update();
    refresh();
    if (m_engine.trickComplete()) {
        m_awaitingCollect = true;
        m_timer->start(kTrickPauseMs);
    } else {
        m_timer->start(kAiDelayMs);
    }
}

void HeartsView::keyPressEvent(QKeyEvent* event)
{
    landDeal();
    const bool passing = m_engine.phase() == HeartsEngine::Phase::Passing;
    switch (event->key()) {
    case Qt::Key_Left:
        if (m_cursor > 0)
            --m_cursor;
        refresh();
        break;
    case Qt::Key_Right:
        ++m_cursor; // refresh() stops it at the last card
        refresh();
        break;
    case Qt::Key_Space:
        pressAtCursor();
        break;
    case Qt::Key_Return:
    case Qt::Key_Enter:
        if (passing)
            confirmPass();
        else
            pressAtCursor();
        break;
    case Qt::Key_Escape:
        if (!canCancelWithEscape()) {
            GameView::keyPressEvent(event);
            return;
        }
        m_selected.clear();
        refresh();
        break;
    default:
        GameView::keyPressEvent(event);
        return;
    }
    update();
}

// ---------------------------------------------------------------------------
// Saving
// ---------------------------------------------------------------------------

QByteArray HeartsView::saveState() const
{
    // A finished game is not worth coming back to; New Game is the answer to
    // that, and keeping it would resume onto the final scores every time.
    // An empty state also clears whatever was stored before.
    if (m_engine.phase() == HeartsEngine::Phase::GameOver)
        return {};

    QByteArray blob;
    QDataStream out(&blob, QIODevice::WriteOnly);
    out.setVersion(QDataStream::Qt_6_0);
    // Version 2 appends the keyboard cursor, last; a version-1 save still
    // loads, with the cursor on the leftmost card.
    out << quint32(2);
    m_engine.save(out);
    cardcodec::writePile(out, m_selected);
    out << qint8(m_awaitingCollect ? 1 : 0) << qint8(m_announced ? 1 : 0);
    out << qint8(m_cursor);
    return blob;
}

bool HeartsView::restoreState(const QByteArray& blob)
{
    QDataStream in(blob);
    in.setVersion(QDataStream::Qt_6_0);
    quint32 version = 0;
    in >> version;
    if ((version != 1 && version != 2) || in.status() != QDataStream::Ok)
        return false;

    HeartsEngine engine;
    if (!engine.load(in))
        return false;

    std::vector<Card> selected;
    qint8 awaitingCollect = 0;
    qint8 announced = 0;
    if (!cardcodec::readPile(in, selected))
        return false;
    in >> awaitingCollect >> announced;
    if (in.status() != QDataStream::Ok)
        return false;
    if (awaitingCollect != 0 && awaitingCollect != 1)
        return false;
    if (announced != 0 && announced != 1)
        return false;
    qint8 cursor = 0;
    if (version >= 2) {
        in >> cursor;
        const int last = std::max(0, int(engine.hand(0).size()) - 1);
        if (in.status() != QDataStream::Ok || cursor < 0 || cursor > last)
            return false;
    }

    // A lift is at most three cards and only ever cards you are holding --
    // the same rule confirmPass() plays by, checked here because the blob has
    // not been through it.
    if (selected.size() > 3 || (!selected.empty() && engine.phase() != HeartsEngine::Phase::Passing))
        return false;
    for (std::size_t i = 0; i < selected.size(); ++i) {
        const std::vector<Card>& held = engine.hand(0);
        if (std::find(held.begin(), held.end(), selected[i]) == held.end())
            return false;
        // Each card once: confirmPass() would otherwise hand one on twice.
        if (std::find(selected.begin(), selected.begin() + std::ptrdiff_t(i), selected[i])
            != selected.begin() + std::ptrdiff_t(i))
            return false;
    }
    // A trick can only be waiting to be collected if there is a full one there.
    if (awaitingCollect == 1 && !engine.trickComplete())
        return false;

    landDeal();
    m_engine = engine;
    m_engine.setLevel(m_level);
    m_beforeMyCard.reset();
    m_why.clear();
    m_selected = selected;
    // From the table, not the stored byte: a full trick is always waiting to
    // be collected, and a save can carry one with the flag still clear, after
    // which nothing would ever collect it. The byte stays in the format.
    m_awaitingCollect = m_engine.trickComplete();
    m_announced = announced == 1;
    m_cursor = cursor;
    // The clock is deliberately NOT started here. The hub calls activate()
    // straight after this, and that already works out whether the computers
    // owe a move -- starting it in both places runs the timer twice.
    update();
    refresh();
    return true;
}
