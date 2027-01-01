#include "canastaview.h"

#include "dealseed.h"

#include "cards/cardart.h"
#include "legibility.h"
#include "legiblefont.h"
#include "scores.h"
#include "sound.h"
#include "theme.h"

#include <QActionGroup>
#include <QCheckBox>
#include <QCoreApplication>
#include <QDialog>
#include <QDialogButtonBox>
#include <QFormLayout>
#include <QLabel>
#include <QLayout>
#include <QListWidget>
#include <QKeyEvent>
#include <QMouseEvent>
#include <QPainter>
#include <QPainterPath>
#include <QPushButton>
#include <QRadialGradient>
#include <QScrollArea>
#include <QSettings>
#include <QSpinBox>
#include <QTimer>
#include <QVBoxLayout>

#include <algorithm>
#include <cmath>
#include <numbers>
#include <random>

namespace ca = canasta;

namespace {

// The save format (GHUB-0283). The blob says how much it carries: after the
// version (kCountedVersion), the engine's tail count and the view's own field
// count, so either can grow without moving the other and the version never
// needs to change for that. Older versions are read by legacyLayout.
//
// The view's fields after the four every save has (level, rule set, target,
// sort): 1 is the seats' freeze budget (GHUB-0149), 2 the keyboard cursor
// (GHUB-0168). A new one goes on the end and raises this.
constexpr int kViewTail = 2;
constexpr quint32 kCountedVersion = 12;

struct SaveLayout {
    int engineTail = 0;
    int viewFields = 0;
};

// Versions 1 to 11 carry no counts: the version IS the layout, so it is frozen
// here as literals rather than derived from the engine's current tail count.
// Up to 9 it is the engine tail count plus one with no view fields; 10 and 11
// add the freeze budget and the cursor, both over 8 engine tails.
constexpr bool legacyLayout(quint32 version, SaveLayout& layout)
{
    if (version < 1 || version > 11)
        return false;
    if (version <= 9)
        layout = { int(version) - 1, 0 };
    else
        layout = { 8, int(version) - 9 };
    return true;
}
// Legacy saves carry 8 engine tails, so the engine must still read 8.
static_assert(ca::Engine::kTail >= 8);

constexpr double kTick = 1.0 / 60.0;
// How long each computer half-turn takes, in seconds: long enough to follow
// what the other three are doing for a player who cannot read a card at a
// glance, short enough that three computer seats do not become a wait.
constexpr double kAiPause = 0.95;

// The strongest computer level as a number, for clamping a stored one.
constexpr int kHighestLevel = int(ca::Level::Expert);
constexpr double kFlourish = 1.3;
// Melded cards are drawn smaller than the ones in your hand: six melds a side
// plus the red threes leave no room for full-size stacks. At every table size
// this game actually reaches that is under CardArt::kFaceMinWidth, so the
// shared art draws the corner index alone and a meld becomes a column of
// slivers — which is why each one carries a "K ×5" badge naming it. The
// legibility switch buys the face back, by way of kLegibleCardWidth.
constexpr double kMeldScale = 0.74;
// What one canasta in the stack reserves for its name badge, in card widths.
// The slide between canastas and the footprint each one claims are the SAME
// figure, so a stack that fits the band is a stack whose badges are readable.
//
// The plate itself is measured from the font -- max(cw * 1.20, the label plus
// its padding) -- so a long label on a wide face can spill a few pixels over
// its neighbour's card. That is cosmetic and deliberately not asserted
// anywhere: font metrics are a property of the machine, not of this code, and
// `windows-2022` under the offscreen platform has no font environment at all.
constexpr double kStackBadgeRoom = 1.75;

// A meld is the smallest card Canasta draws a FACE on. The opponents' hands are
// drawn at 0.8 but face DOWN, so the threshold never applies to them, and the
// hand and the piles are drawn full size — so this one scale sets the floor.
// Floor, smallest scale and minimum size move together or not at all
// (docs/specs/GHUB-0017-legibility-switch.md § 4.4).
constexpr double kLegibleCardWidth = CardArt::kFaceMinWidth / kMeldScale;

// The smallest window at which cardWidth() reaches kLegibleCardWidth on its
// own, so the floor never has to clamp — a clamped card is one the table has no
// room for. tableRect() insets by 2.2% of the SHORTER side and cardWidth() then
// takes min(0.072 × table width, 0.10 × table height).
//
// The width term is solved against the worst inset rather than the inset at
// this height, and that is what GHUB-0153 corrected. Once a window is taller
// than it is wide the shorter side IS the width, so the inset stops shrinking
// with height and settles at 0.022 × width — leaving 0.072 × 0.956 × width,
// which reaches kLegibleCardWidth at 904. Solved at 656 tall instead it gives
// 893, and the table then LOST width as the window grew taller: measured false
// at 900×1000, which is the shape the README promises fits beside your work.
// The height term has no such coupling and solves to 651. Both rounded up
// here, and deliberately still inside a 1024×768 desktop (spec § 6).
// cardsFitTable() is what checks these numbers are big enough, without a
// second copy of the arithmetic to go stale — and it is asked at a spread of
// window shapes now, not at the minimum alone, which is what hid this.
constexpr QSize kLegibleMinimum { 908, 656 };

const QColor kInk { 0xf4, 0xea, 0xdd };
const QColor kInkDim { 0xc9, 0xb6, 0xa2 };
const QColor kPanel { 0x2a, 0x0d, 0x14, 0xe6 };
// Warm enough to read as "attention" against the claret table without being an
// error red, which on this cloth turns to mud. The centre strip already used
// this exact amber for the moment the first round stops protecting your throw;
// the refusal panel is the same kind of statement, so it is one colour rather
// than two literals that will drift.
const QColor kAlert { 0xf0, 0xc2, 0x7a };

// Cards `after` holds that `before` did not. Used instead of index arithmetic
// because placing a red three removes from the middle and appends at the end.
std::vector<Card> gainedCards(std::vector<Card> before, const std::vector<Card>& after)
{
    std::vector<Card> out;
    for (const Card& c : after) {
        auto it = std::find(before.begin(), before.end(), c);
        if (it == before.end())
            out.push_back(c);
        else
            before.erase(it);
    }
    return out;
}

// Cards that appeared in a team's melds, paired with the meld they joined.
std::vector<std::pair<int, Card>> meldGains(const ca::Team& before, const ca::Team& after)
{
    std::vector<std::pair<int, Card>> out;
    for (const ca::Meld& m : after.melds) {
        const ca::Meld* old = before.meldOfRank(m.rank);
        std::vector<Card> had = old ? old->cards : std::vector<Card> {};
        for (const Card& c : m.cards) {
            auto it = std::find(had.begin(), had.end(), c);
            if (it == had.end())
                out.push_back({ m.rank, c });
            else
                had.erase(it);
        }
    }
    return out;
}

int canastaCount(const ca::Team& t, const ca::Rules& r)
{
    return int(std::count_if(t.melds.begin(), t.melds.end(),
                             [&](const ca::Meld& m) { return m.isCanasta(r); }));
}

// The card a squared-up canasta is turned face up under. Red says there is no
// wild card in it, black says there is -- the universal table marker, and the
// one the code's gold and silver rings were already standing in for.
//
// The owner's family calls a two a small joker and the 50-point one a big
// joker, so a two makes a canasta mixed exactly as a joker does. That is also
// what isNatural() means and what the 300-point bonus is paid on, so the top
// card, the ring and the score all say one thing (GHUB-0097).
//
// A natural card is preferred over a wild of the right colour, so the corner
// index names the canasta's own rank wherever it can. Seven cards of one rank
// always contain a red one, and a mixed canasta almost always contains a black
// one -- but four naturals CAN all be red across two packs, so the fallback is
// real rather than defensive.
Card canastaTopCard(const ca::Meld& m, const ca::Rules& r)
{
    const bool wantRed = m.isNatural(r);
    const Card* wildFallback = nullptr;
    for (const Card& c : m.cards) {
        if (isRed(c) != wantRed)
            continue;
        if (!ca::isWild(c))
            return c;
        if (wildFallback == nullptr)
            wildFallback = &c;
    }
    if (wildFallback != nullptr)
        return *wildFallback;
    return m.cards.empty() ? Card {} : m.cards.back();
}

QString seatName(int seat)
{
    switch (seat) {
    case 0: return QCoreApplication::translate("CanastaView", "You");
    case 1: return QCoreApplication::translate("CanastaView", "West");
    case 2: return QCoreApplication::translate("CanastaView", "North");
    default: return QCoreApplication::translate("CanastaView", "East");
    }
}

// Rules::name is written into the save as it stands, so it is translated here,
// where it is shown, in the context canastaengine.h marks it with.
QString ruleSetName(const ca::Rules& rules)
{
    return QCoreApplication::translate("canasta::Rules", rules.name.toUtf8().constData());
}

// The targets the toolbar offers, and so the only ones a setting or a save
// may hold (GHUB-0300). The Help text (rulesText) names them in prose, so a
// change here is a change there too.
constexpr std::array<int, 4> kTargets { 1000, 2000, 3000, 5000 };
// What a fresh profile plays to, as Rules::classic() does.
constexpr int kDefaultTarget = 5000;

bool isTarget(int t)
{
    return std::find(kTargets.begin(), kTargets.end(), t) != kTargets.end();
}

int loadTarget()
{
    const int t = QSettings().value(QStringLiteral("canasta/target"), kDefaultTarget).toInt();
    // Anything else in the file is somebody's hand edit; fall back rather than
    // deal a game that can never end.
    return isTarget(t) ? t : kDefaultTarget;
}

// --- house rules, saved between sessions -----------------------------------

const char* kHouseGroup = "canasta/house/"; // untranslated: settings key

void storeHouse(const ca::Rules& r)
{
    QSettings s;
    const auto put = [&](const char* key, int v) {
        s.setValue(QString::fromLatin1(kHouseGroup) + QLatin1String(key), v);
    };
    put("handSize", r.handSize); // untranslated: settings key
    put("canastaSize", r.canastaSize); // untranslated: settings key
    put("maxWilds", r.maxWildsPerMeld); // untranslated: settings key
    put("openBelowZero", r.openMinBelowZero); // untranslated: settings key
    put("openUnder1500", r.openMinUnder1500); // untranslated: settings key
    put("openUnder3000", r.openMinUnder3000); // untranslated: settings key
    put("openAbove3000", r.openMinAbove3000); // untranslated: settings key
    put("naturalCanasta", r.naturalCanastaBonus); // untranslated: settings key
    put("mixedCanasta", r.mixedCanastaBonus); // untranslated: settings key
    put("redThree", r.redThreeValue); // untranslated: settings key
    put("allRedThrees", r.allRedThreesValue); // untranslated: settings key
    put("goingOut", r.goingOutBonus); // untranslated: settings key
    put("concealed", r.concealedGoingOutBonus); // untranslated: settings key
    put("requireCanasta", r.requireCanastaToGoOut ? 1 : 0); // untranslated: settings key
    put("blackThreeBlocks", r.blackThreeBlocksPile ? 1 : 0); // untranslated: settings key
    put("wildTake", r.unfrozenPileTakeableWithWild ? 1 : 0); // untranslated: settings key
    put("wildsFewer", r.wildsFewerThanNaturals ? 1 : 0); // untranslated: settings key
    put("frozenUntilOpen", r.pileFrozenUntilOpened ? 1 : 0); // untranslated: settings key
    put("canastaToScore", r.canastaNeededToScore ? 1 : 0); // untranslated: settings key
    // The key keeps the name "closedCanasta" from when this rule was first
    // written the wrong way round: renaming it would silently untick it for
    // anyone who has already set it. loadHouse reads the same key.
    put("closedCanasta", r.canastaMakesRankSafe ? 1 : 0); // untranslated: settings key
    put("noMeldFirstRound", r.noMeldingFirstRound ? 1 : 0); // untranslated: settings key
    put("pileOpens", r.pileMeldCountsToOpen ? 1 : 0); // untranslated: settings key
    put("deadHand", r.deadHandIfNobodyGoesOut ? 1 : 0); // untranslated: settings key
    put("discardOut", r.goingOutNeedsADiscard ? 1 : 0); // untranslated: settings key
    put("drawOnBoth", r.bothReachingTargetIsADraw ? 1 : 0); // untranslated: settings key
    put("teeFreeze", r.freezeCardMakesATee ? 1 : 0); // untranslated: settings key
    put("stackCanastas", r.canastasStackOnRedThrees ? 1 : 0); // untranslated: settings key
}

} // namespace

ca::Rules houseDefaults()
{
    ca::Rules r = ca::Rules::classic();
    r.name = QStringLiteral(QT_TRANSLATE_NOOP("canasta::Rules", "House"));
    // The family gives no bonus for going out concealed: it is an ordinary
    // going out (GHUB-0233). Classic keeps its bonus.
    r.concealedGoingOutBonus = r.goingOutBonus;
    // Each of these is on in the House set where Classic has it off. They are
    // the owner's family rules rather than variations offered, and the default
    // only reaches a profile that has never saved house rules -- a stored 0 is
    // a choice and stays a 0.
    //  - canastaNeededToScore: catching them a minus (GHUB-0098). Its stored
    //    key keeps its old spelling; renaming it would silently untick it.
    //  - noMeldingFirstRound, goingOutNeedsADiscard: how the family plays and
    //    ends a hand.
    //  - bothReachingTargetIsADraw: they win by REACHING the target, so a hand
    //    carrying both sides past it is a draw.
    //  - deadHandIfNobodyGoesOut: scoring a hand nobody could finish rewards
    //    the side that sat on a frozen pile.
    //  - freezeCardMakesATee, canastasStackOnRedThrees: how they lay the table.
    r.canastaNeededToScore = true;
    r.noMeldingFirstRound = true;
    r.goingOutNeedsADiscard = true;
    r.bothReachingTargetIsADraw = true;
    r.deadHandIfNobodyGoesOut = true;
    r.freezeCardMakesATee = true;
    r.canastasStackOnRedThrees = true;
    return r;
}

ca::Rules loadHouse()
{
    ca::Rules r = houseDefaults();
    QSettings s;
    const auto get = [&](const char* key, int fallback) {
        return s.value(QString::fromLatin1(kHouseGroup) + QLatin1String(key), fallback).toInt();
    };
    const auto flag = [&](const char* key, bool fallback) { return get(key, fallback ? 1 : 0) != 0; };
    // Every one of these is clamped by its spin box in editHouseRules(). This is
    // the path a hand-edited or corrupt settings file takes, and it had no clamp
    // at all -- handSize alone reaches an unguarded pop_back in Engine::dealFrom.
    // Same reasoning as loadTarget() above; the bounds are the dialog's own.
    const auto clamped = [&](const char* key, int fallback, int lo, int hi) {
        return std::clamp(get(key, fallback), lo, hi);
    };
    r.handSize = clamped("handSize", r.handSize, 7, 15); // untranslated: settings key
    r.canastaSize = clamped("canastaSize", r.canastaSize, 4, 10); // untranslated: settings key
    r.maxWildsPerMeld = clamped("maxWilds", r.maxWildsPerMeld, 0, 5); // untranslated: settings key
    r.openMinBelowZero = clamped("openBelowZero", r.openMinBelowZero, 0, 300); // untranslated: settings key
    r.openMinUnder1500 = clamped("openUnder1500", r.openMinUnder1500, 0, 300); // untranslated: settings key
    r.openMinUnder3000 = clamped("openUnder3000", r.openMinUnder3000, 0, 300); // untranslated: settings key
    r.openMinAbove3000 = clamped("openAbove3000", r.openMinAbove3000, 0, 300); // untranslated: settings key
    r.naturalCanastaBonus = clamped("naturalCanasta", r.naturalCanastaBonus, 0, 2000); // untranslated: settings key
    r.mixedCanastaBonus = clamped("mixedCanasta", r.mixedCanastaBonus, 0, 2000); // untranslated: settings key
    r.redThreeValue = clamped("redThree", r.redThreeValue, 0, 500); // untranslated: settings key
    r.allRedThreesValue = clamped("allRedThrees", r.allRedThreesValue, 0, 2000); // untranslated: settings key
    r.goingOutBonus = clamped("goingOut", r.goingOutBonus, 0, 1000); // untranslated: settings key
    // Follows the going-out bonus as stored, not the default one (GHUB-0233).
    r.concealedGoingOutBonus = clamped("concealed", r.goingOutBonus, 0, 1000); // untranslated: settings key
    r.requireCanastaToGoOut = flag("requireCanasta", r.requireCanastaToGoOut); // untranslated: settings key
    r.blackThreeBlocksPile = flag("blackThreeBlocks", r.blackThreeBlocksPile); // untranslated: settings key
    r.unfrozenPileTakeableWithWild = flag("wildTake", r.unfrozenPileTakeableWithWild); // untranslated: settings key
    r.wildsFewerThanNaturals = flag("wildsFewer", r.wildsFewerThanNaturals); // untranslated: settings key
    r.pileFrozenUntilOpened = flag("frozenUntilOpen", r.pileFrozenUntilOpened); // untranslated: settings key
    r.canastaNeededToScore = flag("canastaToScore", r.canastaNeededToScore); // untranslated: settings key
    r.canastaMakesRankSafe = flag("closedCanasta", r.canastaMakesRankSafe); // untranslated: settings key
    r.noMeldingFirstRound = flag("noMeldFirstRound", r.noMeldingFirstRound); // untranslated: settings key
    r.goingOutNeedsADiscard = flag("discardOut", r.goingOutNeedsADiscard); // untranslated: settings key
    r.bothReachingTargetIsADraw = flag("drawOnBoth", r.bothReachingTargetIsADraw); // untranslated: settings key
    r.pileMeldCountsToOpen = flag("pileOpens", r.pileMeldCountsToOpen); // untranslated: settings key
    r.deadHandIfNobodyGoesOut = flag("deadHand", r.deadHandIfNobodyGoesOut); // untranslated: settings key
    r.freezeCardMakesATee = flag("teeFreeze", r.freezeCardMakesATee); // untranslated: settings key
    r.canastasStackOnRedThrees = flag("stackCanastas", r.canastasStackOnRedThrees); // untranslated: settings key
    return r;
}

namespace {

// A modal dialog runs its own event loop, so a QTimer left running keeps
// driving the computer seats behind it -- a slow read of the House rules form
// could let the whole hand finish unwatched. deactivate()'s own comment states
// the rule this restores: the computers stop when nobody is watching, and a
// dialog on top of the table is exactly that. It restarts only what it
// stopped, so a dialog opened on an already-stopped table leaves it stopped.
class HoldTheClock
{
public:
    explicit HoldTheClock(QTimer* timer)
        : m_timer(timer), m_wasRunning(timer != nullptr && timer->isActive())
    {
        if (m_wasRunning)
            m_timer->stop();
    }
    ~HoldTheClock()
    {
        if (m_wasRunning)
            m_timer->start();
    }
    HoldTheClock(const HoldTheClock&) = delete;
    HoldTheClock& operator=(const HoldTheClock&) = delete;

private:
    QTimer* m_timer;
    bool m_wasRunning;
};

// What the table is playing by, in plain words (GHUB-0019). Read-only, and
// read from the engine's own Rules rather than rebuilt from the settings --
// the panel exists to be trusted, so it must not be able to disagree with the
// hand on screen.
//
// A dialog rather than a strip on the table: Canasta's melds clear
// CardArt::kFaceMinWidth by a fraction of a pixel, so anything drawn on the
// surface comes off the width a card is solved from. Owner's call, 2026-09-06.
void showRulesInForce(QWidget* parent, const ca::Rules& rules)
{
    QDialog dlg(parent);
    dlg.setWindowTitle(QCoreApplication::translate("CanastaView", "Rules in force"));

    // This panel is nothing but text, so the legibility switch matters here
    // more than anywhere else in the app. Read once at construction, as
    // DonateDialog does: nobody moves the switch while a dialog is up.
    const bool large = growForLargePlay(&dlg);

    auto* column = new QVBoxLayout(&dlg);

    const QStringList changed = ca::rulesInForce(rules);
    // "the standard game" rather than "Classic", because the set in force can
    // itself BE Classic -- and with a target picked off the toolbar, a Classic
    // set still has one line to show. "Classic rules: the changes from
    // Classic" reads as a contradiction; this does not.
    auto* heading = new QLabel(
        QCoreApplication::translate("CanastaView", "<b>%1 rules.</b> %2")
            .arg(ruleSetName(rules),
                 changed.isEmpty()
                     ? QCoreApplication::translate("CanastaView",
                                                   "Nothing differs from the standard game.")
                     : QCoreApplication::translate("CanastaView",
                                                   "These differ from the standard game:")),
        &dlg);
    heading->setWordWrap(true);
    column->addWidget(heading);

    QListWidget* list = nullptr;
    if (!changed.isEmpty()) {
        // One item per rule rather than a paragraph: the owner reads slowly,
        // and a list can be gone down a line at a time.
        list = new QListWidget(&dlg);
        list->addItems(changed);
        list->setWordWrap(true);
        list->setSelectionMode(QAbstractItemView::NoSelection);
        list->setFocusPolicy(Qt::NoFocus);
        list->setMaximumHeight(large ? 560 : 440);
        column->addWidget(list);
    }

    auto* buttons = new QDialogButtonBox(QDialogButtonBox::Close, &dlg);
    QObject::connect(buttons, &QDialogButtonBox::rejected, &dlg, &QDialog::reject);
    column->addWidget(buttons);
    dlg.setMinimumWidth(large ? 660 : 520);
    dlg.adjustSize();

    // Height in a second pass, deliberately. A wrapped row's height depends on
    // the width it ended up with, so asking before the first adjustSize gives
    // the height of an unwrapped row and the list comes up short -- with the
    // legibility switch on, which is where wrapping starts, that hid the last
    // rule behind a scrollbar. AdjustToContents has the same fault.
    if (list != nullptr) {
        int needed = 2 * list->frameWidth();
        for (int row = 0; row < list->count(); ++row)
            needed += list->sizeHintForRow(row);
        list->setMinimumHeight(std::min(needed, list->maximumHeight()));
        dlg.adjustSize();
    }
    dlg.exec();
}

// The house-rules editor. Every field is one number from canasta::Rules, which
// is the whole reason that struct exists.
bool editHouseRules(QWidget* parent, ca::Rules& rules)
{
    QDialog dlg(parent);
    const bool large = growForLargePlay(&dlg);
    dlg.setWindowTitle(QCoreApplication::translate("CanastaView", "House rules"));

    auto* form = new QFormLayout;
    const auto spin = [&](const QString& label, int value, int lo, int hi) {
        auto* box = new QSpinBox(&dlg);
        box->setRange(lo, hi);
        box->setValue(value);
        form->addRow(label, box);
        return box;
    };
    const auto tick = [&](const QString& label, bool on) {
        auto* box = new QCheckBox(&dlg);
        box->setChecked(on);
        form->addRow(label, box);
        return box;
    };

    auto* handSize = spin(QCoreApplication::translate("CanastaView", "Cards dealt to each player"),
                          rules.handSize, 7, 15);
    auto* canastaSize = spin(QCoreApplication::translate("CanastaView", "Cards in a canasta"),
                             rules.canastaSize, 4, 10);
    auto* maxWilds = spin(QCoreApplication::translate("CanastaView", "Most jokers in one meld"),
                          rules.maxWildsPerMeld, 0, 5);

    auto* openLow = spin(QCoreApplication::translate("CanastaView",
                                                     "Opening minimum, score below zero"),
                         rules.openMinBelowZero, 0, 300);
    auto* openMid = spin(QCoreApplication::translate("CanastaView", "Opening minimum, under 1500"),
                         rules.openMinUnder1500, 0, 300);
    auto* openHigh = spin(QCoreApplication::translate("CanastaView",
                                                      "Opening minimum, 1500 to 2999"),
                          rules.openMinUnder3000, 0, 300);
    auto* openTop = spin(QCoreApplication::translate("CanastaView", "Opening minimum, 3000 and up"),
                         rules.openMinAbove3000, 0, 300);

    auto* natural = spin(QCoreApplication::translate("CanastaView", "Natural canasta bonus"),
                         rules.naturalCanastaBonus, 0, 2000);
    auto* mixed = spin(QCoreApplication::translate("CanastaView", "Mixed canasta bonus"),
                       rules.mixedCanastaBonus, 0, 2000);
    auto* redThree = spin(QCoreApplication::translate("CanastaView", "Each red three"),
                          rules.redThreeValue, 0, 500);
    auto* allReds = spin(QCoreApplication::translate("CanastaView", "All four red threes"),
                         rules.allRedThreesValue, 0, 2000);
    auto* goingOut = spin(QCoreApplication::translate("CanastaView", "Going out"),
                          rules.goingOutBonus, 0, 1000);
    auto* concealed = spin(QCoreApplication::translate("CanastaView", "Going out concealed"),
                           rules.concealedGoingOutBonus, 0, 1000);

    auto* needCanasta = tick(QCoreApplication::translate("CanastaView",
                                                         "A canasta is needed to go out"),
                             rules.requireCanastaToGoOut);
    auto* blackBlocks = tick(QCoreApplication::translate("CanastaView",
                                                         "A black three blocks the pack"),
                             rules.blackThreeBlocksPile);
    auto* wildTake = tick(QCoreApplication::translate("CanastaView",
                                                      "An open pack can be taken with a joker"),
                          rules.unfrozenPileTakeableWithWild);
    auto* wildsFewer = tick(QCoreApplication::translate("CanastaView",
                                                        "A meld keeps more real cards than jokers"),
                            rules.wildsFewerThanNaturals);
    auto* frozenUntilOpen = tick(QCoreApplication::translate(
                                     "CanastaView", "The pack is frozen until your side has opened"),
                                 rules.pileFrozenUntilOpened);
    auto* needCanastaToScore = tick(QCoreApplication::translate(
                                        "CanastaView", "A side with no canasta is caught a minus: "
                                                       "its own melds count against it"),
                                    rules.canastaNeededToScore);
    auto* closedCanasta = tick(QCoreApplication::translate(
                                   "CanastaView", "A canasta makes its rank a safe discard"),
                               rules.canastaMakesRankSafe);
    auto* firstRound = tick(QCoreApplication::translate("CanastaView",
                                                        "Nobody lays down in the first round"),
                            rules.noMeldingFirstRound);
    auto* pileOpens = tick(QCoreApplication::translate("CanastaView",
                                                       "The pack can be part of your opening"),
                           rules.pileMeldCountsToOpen);
    auto* deadHand = tick(QCoreApplication::translate("CanastaView",
                                                      "A hand nobody goes out on scores nothing"),
                          rules.deadHandIfNobodyGoesOut);
    auto* discardOut = tick(QCoreApplication::translate(
                                "CanastaView", "You go out by throwing your last card, unless "
                                               "you finish on all four black threes"),
                            rules.goingOutNeedsADiscard);
    auto* drawOnBoth = tick(QCoreApplication::translate(
                                "CanastaView", "Both sides reaching the target is a draw"),
                            rules.bothReachingTargetIsADraw);

    // How the table is laid out rather than what is legal on it. Same dialog,
    // because to the people playing they are house rules like any other.
    auto* teeFreeze = tick(QCoreApplication::translate(
                               "CanastaView", "The card that freezes the pack lies as a T"),
                           rules.freezeCardMakesATee);
    auto* stackCanastas = tick(QCoreApplication::translate(
                                   "CanastaView", "Finished canastas stack on the red threes"),
                               rules.canastasStackOnRedThrees);

    auto* layout = new QVBoxLayout(&dlg);
    auto* blurb = new QLabel(
        // The one place the table's vocabulary is spelled out. "Joker" covers
        // both kinds here and everywhere else the game speaks to you: the
        // 50-point joker is the big one, a two is the small one. Said once,
        // where the rules are set, rather than glossed on every row that
        // mentions them.
        QCoreApplication::translate(
            "CanastaView",
            "These are your own rules. Classic Canasta is always still there\n"
            "on the Rules menu, so nothing here can lose it.\n"
            "A joker means either kind: the big joker, or a two — the small joker."),
        &dlg);
    blurb->setWordWrap(true);
    layout->addWidget(blurb);

    // The form has a row per rule and a QDialog does not scroll, so on a short
    // screen the button box went off the bottom with no way to reach it. The
    // rows scroll inside the dialog instead. The cap mirrors the sibling panel
    // above rather than asking the screen: a headless runner reports a screen
    // this dialog will never open on.
    auto* page = new QWidget(&dlg);
    page->setLayout(form);
    auto* scroll = new QScrollArea(&dlg);
    scroll->setWidget(page);
    scroll->setWidgetResizable(true);
    scroll->setFrameShape(QFrame::NoFrame);
    scroll->setHorizontalScrollBarPolicy(Qt::ScrollBarAlwaysOff);
    scroll->setMaximumHeight(large ? 720 : 560);
    layout->addWidget(scroll, 1);

    auto* buttons = new QDialogButtonBox(QDialogButtonBox::Ok | QDialogButtonBox::Cancel
                                             | QDialogButtonBox::RestoreDefaults,
                                         &dlg);
    layout->addWidget(buttons);
    QObject::connect(buttons, &QDialogButtonBox::accepted, &dlg, &QDialog::accept);
    QObject::connect(buttons, &QDialogButtonBox::rejected, &dlg, &QDialog::reject);
    QObject::connect(buttons->button(QDialogButtonBox::RestoreDefaults), &QPushButton::clicked,
                     [&] {
                         // The House set a fresh profile gets, not Classic.
                         const ca::Rules c = houseDefaults();
                         handSize->setValue(c.handSize);
                         canastaSize->setValue(c.canastaSize);
                         maxWilds->setValue(c.maxWildsPerMeld);
                         openLow->setValue(c.openMinBelowZero);
                         openMid->setValue(c.openMinUnder1500);
                         openHigh->setValue(c.openMinUnder3000);
                         openTop->setValue(c.openMinAbove3000);
                         natural->setValue(c.naturalCanastaBonus);
                         mixed->setValue(c.mixedCanastaBonus);
                         redThree->setValue(c.redThreeValue);
                         allReds->setValue(c.allRedThreesValue);
                         goingOut->setValue(c.goingOutBonus);
                         concealed->setValue(c.concealedGoingOutBonus);
                         needCanasta->setChecked(c.requireCanastaToGoOut);
                         blackBlocks->setChecked(c.blackThreeBlocksPile);
                         wildTake->setChecked(c.unfrozenPileTakeableWithWild);
                         wildsFewer->setChecked(c.wildsFewerThanNaturals);
                         frozenUntilOpen->setChecked(c.pileFrozenUntilOpened);
                         needCanastaToScore->setChecked(c.canastaNeededToScore);
                         closedCanasta->setChecked(c.canastaMakesRankSafe);
                         firstRound->setChecked(c.noMeldingFirstRound);
                         pileOpens->setChecked(c.pileMeldCountsToOpen);
                         deadHand->setChecked(c.deadHandIfNobodyGoesOut);
                         discardOut->setChecked(c.goingOutNeedsADiscard);
                         drawOnBoth->setChecked(c.bothReachingTargetIsADraw);
                         teeFreeze->setChecked(c.freezeCardMakesATee);
                         stackCanastas->setChecked(c.canastasStackOnRedThrees);
                     });

    if (dlg.exec() != QDialog::Accepted)
        return false;

    rules.handSize = handSize->value();
    rules.canastaSize = canastaSize->value();
    rules.maxWildsPerMeld = maxWilds->value();
    rules.openMinBelowZero = openLow->value();
    rules.openMinUnder1500 = openMid->value();
    rules.openMinUnder3000 = openHigh->value();
    rules.openMinAbove3000 = openTop->value();
    rules.naturalCanastaBonus = natural->value();
    rules.mixedCanastaBonus = mixed->value();
    rules.redThreeValue = redThree->value();
    rules.allRedThreesValue = allReds->value();
    rules.goingOutBonus = goingOut->value();
    rules.concealedGoingOutBonus = concealed->value();
    rules.requireCanastaToGoOut = needCanasta->isChecked();
    rules.blackThreeBlocksPile = blackBlocks->isChecked();
    rules.unfrozenPileTakeableWithWild = wildTake->isChecked();
    rules.wildsFewerThanNaturals = wildsFewer->isChecked();
    rules.pileFrozenUntilOpened = frozenUntilOpen->isChecked();
    rules.canastaNeededToScore = needCanastaToScore->isChecked();
    rules.canastaMakesRankSafe = closedCanasta->isChecked();
    rules.noMeldingFirstRound = firstRound->isChecked();
    rules.pileMeldCountsToOpen = pileOpens->isChecked();
    rules.deadHandIfNobodyGoesOut = deadHand->isChecked();
    rules.goingOutNeedsADiscard = discardOut->isChecked();
    rules.bothReachingTargetIsADraw = drawOnBoth->isChecked();
    rules.freezeCardMakesATee = teeFreeze->isChecked();
    rules.canastasStackOnRedThrees = stackCanastas->isChecked();
    storeHouse(rules);
    return true;
}

} // namespace

// ---------------------------------------------------------------------------

CanastaView::CanastaView(QWidget* parent)
    : GameView(parent)
    , m_ai { ca::Ai {}, ca::Ai {}, ca::Ai {}, ca::Ai {} }
    , m_house(loadHouse())
    , m_target(loadTarget())
{
    setMouseTracking(true);
    setFocusPolicy(Qt::StrongFocus);
    setMinimumSize(CanastaView::minimumSizeHint());

    m_timer = new QTimer(this);
    m_timer->setInterval(16);
    connect(m_timer, &QTimer::timeout, this, &CanastaView::tick);

    m_level = ca::Level(std::clamp(
        QSettings().value(QStringLiteral("canasta/level"), int(ca::Level::Medium)).toInt(),
        0, kHighestLevel));
    m_useHouse = QSettings().value(QStringLiteral("canasta/useHouse"), false).toBool();
    m_showHints = QSettings().value(QStringLiteral("canasta/showHints"), true).toBool();
    m_sortHand = QSettings().value(QStringLiteral("canasta/sortHand"), true).toBool();
    m_sharpPartner = QSettings().value(QStringLiteral("canasta/sharpPartner"), false).toBool();
    buildActions();
    newGame();
}

void CanastaView::buildActions()
{
    auto* newAction = new QAction(tr("New Game"), this);
    newAction->setShortcut(QKeySequence::New);
    connect(newAction, &QAction::triggered, this, &CanastaView::newGame);
    m_actions.append(newAction);

    m_undoAction = new QAction(tr("Undo"), this);
    m_undoAction->setShortcut(QKeySequence::Undo);
    m_undoAction->setEnabled(false);
    connect(m_undoAction, &QAction::triggered, this, &CanastaView::undo);
    m_actions.append(m_undoAction);

    // Deliberately NOT in m_actions, so it never reaches the toolbar: laying
    // cards down belongs on the table, where the Lay down button is. refresh()
    // still uses it to decide whether the move is available at all.
    //
    // Neither this nor Discard carries a shortcut any more. Space and Return
    // were theirs, and reachable only once a mouse had picked the cards; the
    // keyboard now owns both keys, in keyPressEvent (GHUB-0168).
    m_meldAction = new QAction(tr("Meld"), this);
    connect(m_meldAction, &QAction::triggered, this, [this] { humanMeld(-1); });
    addAction(m_meldAction);

    m_discardAction = new QAction(tr("Discard"), this);
    connect(m_discardAction, &QAction::triggered, this, &CanastaView::humanDiscard);
    m_actions.append(m_discardAction);

    // Sits with the hand actions rather than with the display toggles at the
    // far end, because that end is the first thing a narrow window hides.
    auto* sort = new QAction(tr("Sort"), this);
    // Object names, here and on every checkable action below, are what
    // restoreState matches on. Its labels are user-visible; an object name is
    // not, so it survives the tr() the Qt standard asks for. GHUB-0154.
    sort->setObjectName(QStringLiteral("canasta-sort"));
    sort->setCheckable(true);
    sort->setChecked(m_sortHand);
    connect(sort, &QAction::toggled, this, [this](bool on) {
        m_sortHand = on;
        QSettings().setValue(QStringLiteral("canasta/sortHand"), on);
        sortHand();
        update();
    });
    m_actions.append(sort);

    auto* sep1 = new QAction(this);
    sep1->setSeparator(true);
    m_actions.append(sep1);

    auto* levels = new QActionGroup(this);
    levels->setExclusive(true);
    const struct { const char* name; ca::Level value; } kLevels[] = {
        { QT_TRANSLATE_NOOP("CanastaView", "Easy"), ca::Level::Easy },
        { QT_TRANSLATE_NOOP("CanastaView", "Medium"), ca::Level::Medium },
        { QT_TRANSLATE_NOOP("CanastaView", "Hard"), ca::Level::Hard },
        { QT_TRANSLATE_NOOP("CanastaView", "Expert"), ca::Level::Expert },
    };
    for (const auto& entry : kLevels) {
        auto* a = new QAction(tr(entry.name), this);
        a->setObjectName(QStringLiteral("canasta-level-%1").arg(int(entry.value)));
        a->setCheckable(true);
        a->setChecked(entry.value == m_level);
        levels->addAction(a);
        const ca::Level value = entry.value;
        connect(a, &QAction::triggered, this, [this, value] {
            m_level = value;
            // Every other toolbar choice here is remembered; this one was not,
            // so finishing a game (which clears the save) reopened on Medium.
            QSettings().setValue(QStringLiteral("canasta/level"), int(value));
            applyLevels();
            refresh();
        });
        m_actions.append(a);
    }

    auto* sep2 = new QAction(this);
    sep2->setSeparator(true);
    m_actions.append(sep2);

    // Which rule set is in force. Classic is never edited, so it is always here
    // to come back to.
    auto* sets = new QActionGroup(this);
    sets->setExclusive(true);
    auto* classic = new QAction(tr("Classic"), this);
    classic->setObjectName(QStringLiteral("canasta-ruleset-classic"));
    classic->setCheckable(true);
    // Both ticks are set from the remembered choice rather than Classic being
    // hardcoded on: the toolbar is the only thing that says which rule set is
    // in force, so a tick that disagrees with m_useHouse is worse than no tick.
    classic->setChecked(!m_useHouse);
    sets->addAction(classic);
    connect(classic, &QAction::triggered, this, [this] {
        m_useHouse = false;
        applyRules();
    });
    m_actions.append(classic);

    auto* house = new QAction(tr("House"), this);
    house->setObjectName(QStringLiteral("canasta-ruleset-house"));
    house->setCheckable(true);
    house->setChecked(m_useHouse);
    sets->addAction(house);
    connect(house, &QAction::triggered, this, [this] {
        m_useHouse = true;
        applyRules();
    });
    m_actions.append(house);

    m_rulesAction = new QAction(tr("House rules…"), this);
    connect(m_rulesAction, &QAction::triggered, this, [this, house] {
        const HoldTheClock hold(m_timer);
        if (!editHouseRules(this, m_house))
            return;
        m_useHouse = true;
        house->setChecked(true);
        applyRules();
    });
    m_actions.append(m_rulesAction);

    // Beside the editor, because "what am I playing by" and "change what I am
    // playing by" are the same question asked two ways. Reads the engine, so
    // it always answers about the hand on screen.
    auto* inForce = new QAction(tr("Rules in force…"), this);
    connect(inForce, &QAction::triggered, this, [this] {
        const HoldTheClock hold(m_timer);
        showRulesInForce(this, m_engine.rules());
    });
    m_actions.append(inForce);

    auto* sep3 = new QAction(this);
    sep3->setSeparator(true);
    m_actions.append(sep3);

    auto* targets = new QActionGroup(this);
    targets->setExclusive(true);
    for (const int score : kTargets) {
        auto* a = new QAction(tr("Play to %1").arg(score), this);
        a->setObjectName(QStringLiteral("canasta-target-%1").arg(score));
        a->setCheckable(true);
        a->setChecked(score == m_target);
        targets->addAction(a);
        connect(a, &QAction::triggered, this, [this, score] {
            m_target = score;
            QSettings().setValue(QStringLiteral("canasta/target"), score);
            applyRules(Changed::Target);
        });
        m_actions.append(a);
    }

    auto* sep4 = new QAction(this);
    sep4->setSeparator(true);
    m_actions.append(sep4);

    auto* partner = new QAction(tr("Expert partner"), this);
    partner->setCheckable(true);
    partner->setChecked(m_sharpPartner);
    connect(partner, &QAction::toggled, this, [this](bool on) {
        m_sharpPartner = on;
        QSettings().setValue(QStringLiteral("canasta/sharpPartner"), on);
        applyLevels();
        refresh();
    });
    m_actions.append(partner);

    auto* hints = new QAction(tr("Hints"), this);
    hints->setCheckable(true);
    hints->setChecked(m_showHints);
    connect(hints, &QAction::toggled, this, [this](bool on) {
        m_showHints = on;
        QSettings().setValue(QStringLiteral("canasta/showHints"), on);
        update();
    });
    m_actions.append(hints);
}

// Who plays how. North is your partner, and a partner who throws away the hand
// is a worse experience than a strong opponent — so the partner's strength can
// be raised on its own, without making the two you are playing AGAINST harder.
void CanastaView::applyLevels()
{
    for (int seat = 0; seat < ca::kSeats; ++seat) {
        const bool partner = seat == 2;
        m_ai[std::size_t(seat)].setLevel(partner && m_sharpPartner ? ca::Level::Expert : m_level);
    }
}

// The rule set as the toolbar currently has it. Changing rules must not throw
// the game away: a rule corrected at 2335 apiece takes effect on the table in
// front of you, and only the three numbers that shaped the deal wait for the
// next hand -- or, when the change would leave this seat no legal move, the
// whole change waits for the next turn (owner's choice, 2027-01-01).
void CanastaView::applyRules(Changed what)
{
    // Every route that changes the rule set comes through here, so this is the
    // one place the choice has to be remembered. A saved game carries its own
    // m_useHouse, but a finished game stores nothing at all — so without this
    // the table silently goes back to Classic the next time it is opened.
    QSettings().setValue(QStringLiteral("canasta/useHouse"), m_useHouse);

    ca::Rules r = m_useHouse ? m_house : ca::Rules::classic();
    r.targetScore = m_target;
    if (m_engine.phase() == ca::Engine::Phase::GameOver) {
        m_engine.setRules(r);
        announce(tr("Your choice takes effect in the next game."));
        return;
    }
    const bool applied = m_engine.applyRules(r);

    // Lowering the canasta size turns melds already on the table into canastas.
    // Re-baseline before refresh() so that arrives as a fact rather than as the
    // flourish and sound for a canasta the player did not just complete.
    m_canastasShown = canastaCount(m_engine.team(0), m_engine.rules());

    announce(!applied ? tr("These rules take effect next turn so you can finish this one.")
             : what == Changed::Target
                 ? tr("Playing to %1 now — this hand carries on.").arg(m_target)
                 : m_useHouse ? tr("House rules now — this hand carries on.")
                              : tr("Classic rules now — this hand carries on."));

    // Not update() alone: the new rules decide which melds are canastas, and
    // the paint order reads m_canastaOrder, which only trackCanastas() moves.
    // refresh() takes that step first.
    refresh();
    update();
}

// Banked only once the engine has ACCEPTED the move. A refused one leaves the
// table where it was, so overwriting the undo point there would throw away the
// move the player actually wants back.
void CanastaView::rememberForUndo(const QByteArray& point)
{
    m_undo = point;
    if (m_undoAction != nullptr)
        m_undoAction->setEnabled(!m_undo.isEmpty());
}

void CanastaView::forgetUndo()
{
    m_undo.clear();
    if (m_undoAction != nullptr)
        m_undoAction->setEnabled(false);
}

// One step back, and it rewinds the computers' replies with it. That is the
// point rather than a side effect: the move worth taking back is a mis-clicked
// DISCARD, and discarding ends your turn, so by the time you see the mistake
// the other three have already played. ReversiView::undo does the same, in as
// many words -- "one undo rewinds both their move and the computer's reply".
//
// Canasta keeps no move log, so there is nothing to invert; what it has is a
// save that serialises the whole engine. restoreTable() is therefore the undo,
// and reusing it rather than writing a second rewind path means the AI seats'
// per-hand freeze budget comes back too, and that the restore is
// all-or-nothing with a pre-flight (GHUB-0052) already proved by the
// saved-game fuzz. Undo keeps the choices now on the toolbar.
//
// The computers do not need stopping. The tick only plays a seat when it is
// that seat's turn, and every undo point is a position where it is the
// player's, so the restored table simply waits.
void CanastaView::undo()
{
    if (m_undo.isEmpty())
        return;

    // Taken by value and cleared FIRST. restoreState() is a heavy call that
    // touches most of this class, and undoing one step must not leave a second
    // step available whatever it does.
    const QByteArray point = m_undo;
    forgetUndo();
    if (!restoreTable(point, true)) {
        announce(tr("That move cannot be taken back."));
        return;
    }
    // Nothing announced on success, deliberately. The message panel is where a
    // REFUSED move says why -- every move that works clears it -- so a
    // confirmation there would change what the panel means. The card coming
    // back to the hand is the feedback, and it is the largest change on the
    // table.
}

void CanastaView::newGame()
{
    ca::Rules r = m_useHouse ? m_house : ca::Rules::classic();
    r.targetScore = m_target;
    m_engine.setRules(r);
    m_engine.newGame();

    // Fresh seeds each game, so the same three opponents do not replay the same
    // decisions every time you press New Game -- unless --seed pinned the
    // sequence, in which case the four seats still differ from one another and
    // two runs still match (GHUB-0093).
    applyLevels();
    for (ca::Ai& ai : m_ai)
        ai.seed(dealSeed());

    // A fresh deal has nothing behind it.
    forgetUndo();

    settleTable();
    m_pause = 0.0;
    m_canastasShown = 0;
    m_awaitingContinue = false;

    // Before the deal flies, so each card is aimed at the slot it will keep.
    sortHand();
    Sound::instance().play(Sound::kShuffle);
    flyTheDeal();
    m_timer->start();
    refresh();
}

void CanastaView::settleTable()
{
    m_flights.clear();
    m_selected.clear();
    m_hover = -1;
    m_hoverMeld = -1;
    m_pressIndex = -1;
    m_dragging = false;
    m_celebrate = 0.0;
    m_message.clear();
}

bool CanastaView::advanceForShot(int turns)
{
    // Straight through the engine rather than aiHalfTurn(), which is the
    // presentation path: it flies cards, makes noise and sets a pause. None of
    // that survives to a still picture, and a flight left in the air would be
    // drawn part-way to its destination.
    //
    // Seat 0 is played by its own computer here. Without that the board stops
    // dead on your turn and waits, which reads as the flag not working.
    for (int i = 0; i < turns; ++i) {
        if (m_engine.phase() == ca::Engine::Phase::GameOver)
            break;
        if (m_engine.phase() == ca::Engine::Phase::HandOver) {
            m_engine.nextHand();
            continue;
        }
        ca::Ai& ai = m_ai[std::size_t(m_engine.currentSeat())];
        if (m_engine.phase() == ca::Engine::Phase::Draw)
            ai.draw(m_engine);
        // Re-read: draw() may have ended the hand by emptying the stock.
        if (m_engine.phase() == ca::Engine::Phase::Play)
            ai.playAndDiscard(m_engine);
    }

    // Settled, not merely stopped. The same tidy-up a restored game does, and
    // for the same reason: what is on screen has to be the position the engine
    // is actually in.
    settleTable();
    m_pause = kAiPause;
    m_canastaOrder = {};
    trackCanastas();
    m_canastasShown = canastaCount(m_engine.team(0), m_engine.rules());
    m_awaitingContinue = m_engine.phase() == ca::Engine::Phase::HandOver;
    sortHand();
    refresh();
    // That refresh() saw the seat the turns moved to, and would otherwise
    // start a cross-fade the shot catches half-way. A run that ends between
    // hands or at game over stays unlit, because litSeat() answered -1.
    m_turn.land();
    return true;
}

QByteArray CanastaView::saveState() const
{
    // A finished game is not worth coming back to; New Game is the answer to
    // that, and keeping it would resume onto the final scores every time.
    if (m_engine.phase() == ca::Engine::Phase::GameOver)
        return {};

    QByteArray blob;
    QDataStream out(&blob, QIODevice::WriteOnly);
    out.setVersion(QDataStream::Qt_6_0);
    // The counts come from the constants rather than restating them:
    // enumerating the tails here is what went stale, twice.
    out << kCountedVersion << qint32(ca::Engine::kTail) << qint32(kViewTail);
    m_engine.save(out);
    out << qint32(m_level) << m_useHouse << qint32(m_target) << m_sortHand;
    // The seats' per-hand freeze budget. Not engine state -- it is this AI's
    // policy, and the rules core has no business holding it -- but it died with
    // the seats on close, so a resumed hand came back with the ceiling
    // refilled (GHUB-0149).
    for (const ca::Ai& ai : m_ai)
        out << qint32(ai.freezesThisHand()) << qint32(ai.lastStock());
    out << qint8(m_cursorRow) << qint8(m_cursorIndex);
    return blob;
}

bool CanastaView::readSave(const QByteArray& blob, SavedGame& into) const
{
    // The one reader of the format saveState() writes (GHUB-0283): it fills
    // `into` and touches nothing of this view, so restoreState() can apply it
    // all or not at all (GHUB-0052) without a second, mirrored reader.
    QDataStream in(blob);
    in.setVersion(QDataStream::Qt_6_0);
    quint32 version = 0;
    in >> version;
    SaveLayout layout;
    if (version == kCountedVersion) {
        qint32 engineTail = 0;
        qint32 viewFields = 0;
        in >> engineTail >> viewFields;
        // A count past what this build knows is a save from a newer one, whose
        // extra fields this build cannot step over.
        if (in.status() != QDataStream::Ok || engineTail < 0 || engineTail > ca::Engine::kTail
            || viewFields < 0 || viewFields > kViewTail)
            return false;
        layout = { int(engineTail), int(viewFields) };
    } else if (!legacyLayout(version, layout)) {
        return false;
    }
    // A game saved by an older build still comes back; it simply predates the
    // rules its tail does not carry, and their defaults stand.
    if (!into.engine.load(in, layout.engineTail))
        return false;

    in >> into.level >> into.useHouse >> into.target >> into.sortHand;
    // A target the toolbar does not offer is a damaged save, as loadTarget()
    // treats the stored setting (GHUB-0300).
    if (in.status() != QDataStream::Ok || !isTarget(into.target))
        return false;
    // An older save predates the budget and its seats start fresh, which is
    // the behaviour it was written under.
    if (layout.viewFields >= 1) {
        into.hasBudget = true;
        for (std::pair<qint32, qint32>& seat : into.budget)
            in >> seat.first >> seat.second;
        if (in.status() != QDataStream::Ok)
            return false;
    }
    // An older save predates the cursor, which opens on your first card. A
    // saved one has to point at something the position has: a card in the
    // hand, one of your melds, the stock or the pile.
    if (layout.viewFields >= 2) {
        qint8 row = 0;
        qint8 index = 0;
        in >> row >> index;
        const int cards = int(into.engine.hand(0).size());
        const bool fits = row == kHandRow ? index >= 0 && index < std::max(1, cards)
            : row == kMeldRow             ? into.engine.team(0).meldOfRank(index) != nullptr
            : row == kCentreRow           ? index == 0 || index == 1
                                          : false;
        if (in.status() != QDataStream::Ok || !fits)
            return false;
        into.cursorRow = row;
        into.cursorIndex = index;
    }
    return true;
}

bool CanastaView::restoreState(const QByteArray& blob)
{
    return restoreTable(blob, false);
}

bool CanastaView::restoreTable(const QByteArray& blob, bool undoing)
{
    // Read whole before anything is written, so nothing below can fail once
    // the first byte of this game has changed (GHUB-0052). The copy of the
    // engine keeps this one's shuffle sequence, which Engine::load preserves.
    SavedGame saved { m_engine };
    if (!readSave(blob, saved))
        return false;

    if (undoing) {
        saved.engine.applyRules(m_engine.pendingRules());
    } else {
        m_useHouse = saved.useHouse;
        m_sortHand = saved.sortHand;
        m_level = ca::Level(std::clamp<int>(saved.level, 0, kHighestLevel));
        m_target = saved.target;
    }
    m_engine = saved.engine;
    if (saved.hasBudget) {
        for (std::size_t i = 0; i < m_ai.size(); ++i)
            m_ai[i].resumeHand(saved.budget[i].first, saved.budget[i].second);
    }
    m_cursorRow = saved.cursorRow;
    m_cursorIndex = saved.cursorIndex;
    // Not a hand-rolled loop: applyLevels() is the only place m_sharpPartner is
    // honoured, so setting the levels directly here dropped the Expert-partner
    // rule on every resumed game while the toolbar still showed it ticked.
    applyLevels();

    // A restored game has no move behind it either -- and undo() has already
    // cleared the point it is restoring, so this cannot eat its own step.
    forgetUndo();

    // Nothing was in the air when the game was put away, and nothing is now.
    settleTable();
    if (undoing)
        sortHand();
    m_pause = kAiPause;
    m_canastasShown = canastaCount(m_engine.team(0), m_engine.rules());
    // Rebuilt from the melds, so a resumed game stacks them in the engine's
    // order rather than the order they were really completed in. The real
    // order was never saved and is not worth a stream field: a restored game
    // shows the position as it settles, which is where the cards were anyway.
    m_canastaOrder = {};
    trackCanastas();
    // A hand that had just been scored is waiting on a click, exactly as it was.
    m_awaitingContinue = m_engine.phase() == ca::Engine::Phase::HandOver;

    // Undo leaves the current checks in place. Toggling Sort here would
    // also write the old choice to settings.
    // The toolbar was built before any of this was known. Matched on object
    // name rather than on the label: the labels are what the player reads, so
    // the Qt standard wants tr() around them, and adding it would have broken
    // every line of this silently -- leaving the toolbar claiming a rule set,
    // a target and a level the resumed game is not playing. GHUB-0154.
    const QString wantedSet = m_useHouse ? QStringLiteral("canasta-ruleset-house")    // untranslated: an object name
                                         : QStringLiteral("canasta-ruleset-classic"); // untranslated: an object name
    const QString wantedTarget = QStringLiteral("canasta-target-%1").arg(m_target); // untranslated: an object name
    const QString wantedLevel = QStringLiteral("canasta-level-%1").arg(int(m_level)); // untranslated: an object name
    for (QAction* a : m_actions) {
        if (undoing || !a->isCheckable())
            continue;
        const QString name = a->objectName();
        if (name == QStringLiteral("canasta-sort")) // untranslated: an object name
            a->setChecked(m_sortHand);
        else if (name == wantedSet || name == wantedTarget || name == wantedLevel)
            a->setChecked(true);
    }

    refresh();
    update();
    return true;
}

void CanastaView::activate()
{
    m_turnFades = true;
    m_timer->start();
    refresh();
}

void CanastaView::deactivate()
{
    // The computers stop playing when nobody is watching. The cross-fade
    // freezes with them: both levels stay where they stood.
    m_timer->stop();
    m_turnFades = false;
}

// ---------------------------------------------------------------------------
// Timing
// ---------------------------------------------------------------------------

bool CanastaView::animating() const
{
    // Deliberately flights only. The cross-fade is not animation this game
    // waits on -- reporting it here would delay every computer turn by a fade.
    return !m_flights.empty();
}

int CanastaView::litSeat() const
{
    // Any phase but Draw and Play is nobody's turn (GHUB-0063 § 4.2).
    const ca::Engine::Phase ph = m_engine.phase();
    if (ph != ca::Engine::Phase::Draw && ph != ca::Engine::Phase::Play)
        return -1;
    return m_engine.currentSeat();
}

QRectF CanastaView::turnArea(int seat) const
{
    if (seat < 0)
        return {};
    const QPointF a = seatAnchor(seat);
    const double half = cardHeight() * 2.2;
    return QRectF(a.x() - half, a.y() - half, half * 2, half * 2).intersected(tableRect());
}

void CanastaView::tick()
{
    bool redraw = false;

    if (!m_flights.empty()) {
        for (Flight& f : m_flights) {
            if (f.delay > 0.0) {
                f.delay -= kTick;
                continue;
            }
            f.progress = std::min(1.0, f.progress + f.speed * kTick);
        }
        m_flights.erase(std::remove_if(m_flights.begin(), m_flights.end(),
                                       [](const Flight& f) {
                                           return f.delay <= 0.0 && f.progress >= 1.0;
                                       }),
                        m_flights.end());
        redraw = true;
    }

    if (m_celebrate > 0.0) {
        m_celebrate = std::max(0.0, m_celebrate - kTick);
        redraw = true;
    }

    // The cross-fade rides this clock rather than owning one. kTick is in
    // seconds, so the step is that in milliseconds.
    if (m_turn.step(int(kTick * 1000.0)) || m_turn.moving())
        redraw = true;

    if (!animating() && !m_awaitingContinue) {
        if (m_pause > 0.0) {
            m_pause -= kTick;
        } else {
            const ca::Engine::Phase ph = m_engine.phase();
            if (ph == ca::Engine::Phase::HandOver || ph == ca::Engine::Phase::GameOver) {
                handEnded();
                m_awaitingContinue = true;
                redraw = true;
                refresh();
            } else if (m_engine.currentSeat() != 0) {
                aiHalfTurn();
                redraw = true;
            }
        }
    }

    if (redraw)
        update();
}

// What happens once, as a hand or the game ends and the animations have landed:
// the sound for a finished game, and the words for a minus.
void CanastaView::handEnded()
{
    if (m_engine.phase() == ca::Engine::Phase::GameOver) {
        // Only a win gets the winning sound. A draw is not a win, and there is
        // no third effect to reach for, so it plays the losing one.
        Sound::instance().play(m_engine.winner() == 0 ? Sound::kWin : Sound::kLose);
    }
    // Say what just happened in the words the owner's family uses. Only when
    // somebody actually went out: a hand the stock killed catches nobody, and a
    // dead one scores nothing at all.
    const int out = m_engine.wentOutSeat();
    for (int t = 0; out >= 0 && t < ca::kTeams; ++t) {
        if (t == ca::teamOf(out) || !ca::caughtAMinus(m_engine.team(t), m_engine.rules()))
            continue;
        announce(t == 0 ? tr("Caught a minus — you had no canasta, so your "
                             "own melds counted against you.")
                        : tr("Caught them a minus — West and East had no "
                             "canasta, so their melds counted against "
                             "them."));
    }
}

// ---------------------------------------------------------------------------
// Geometry
// ---------------------------------------------------------------------------

// Kept here rather than beside activate()/deactivate(): its whole job is to
// move the minimum size, and the arithmetic that decides that number is the
// block of constants at the top of this file.
QSize CanastaView::minimumSizeHint() const
{
    return Legibility::instance().enabled() ? kLegibleMinimum : QSize(720, 560);
}

void CanastaView::applyLegibility(bool enabled)
{
    // Every card in the air is heading for a destination worked out from the
    // geometry as it was when that card left — Flight::to is a point, not a
    // lookup — and the line below moves the geometry. So land them all first:
    // the engine was already updated when each flight was launched, and
    // suppressed() is what hides the card at the far end until it arrives, so
    // clearing the list simply puts every card where it was going.
    m_flights.clear();

    const QSize was = window()->size();
    setMinimumSize(minimumSizeHint());

    // The minimum is this widget's own and moves whether or not anyone is
    // looking. The WINDOW is shared with every other game, so touching it from
    // a background page resizes whatever is actually on screen and records a
    // size that never belonged to Canasta; the hub puts the player's size back
    // (review findings 32, 33, 100 and 101). GHUB-0017 INV-2 requires every
    // constructed game to be NOTIFIED, not that every one of them may resize.
    // window() == this is a free-standing view that owns its own window, which
    // is the shape the reversibility check uses and the one case where an
    // unshown view may still resize.
    if (window() != this && !isVisible())
        return GameView::applyLegibility(enabled);

    if (enabled) {
        // Qt clamps the window up to the new minimum, and HubWindow writes that
        // enlarged geometry over the stored one on the next page change. Without
        // the size from before the clamp the switch would be one-way: turning it
        // off again would leave the window permanently large.
        m_normalWindowSize = was;
    } else if (m_normalWindowSize.isValid()) {
        // The layout has to be told before the window is resized. setMinimumSize
        // above lowers THIS widget's floor, but the hub's own minimum is
        // computed from its central widget through a QStackedWidget, and that
        // chain is recalculated lazily — so a resize() issued in the same
        // breath is clamped straight back up by the stale figure. On a bare
        // CanastaView window() is the view itself and the problem does not
        // exist, which is why the block that checks this passed while the
        // switch was one-way inside the hub, the only place a player ever
        // sees it.
        updateGeometry();
        for (QWidget* w = this; w != nullptr; w = w->parentWidget()) {
            if (QLayout* l = w->layout())
                l->activate();
            if (w->isWindow())
                break;
        }
        window()->resize(m_normalWindowSize);
        m_normalWindowSize = QSize();
    }

    GameView::applyLegibility(enabled);
}

QRectF CanastaView::tableRect() const
{
    const double inset = std::max(8.0, std::min(width(), height()) * 0.022);
    return QRectF(rect()).adjusted(inset, inset, -inset, -inset);
}

// The width the table would give a card if no floor lifted it. Split out so
// cardsFitTable() can ask whether the floor had to, without restating the
// arithmetic — a second copy of it is a copy that drifts.
double CanastaView::naturalCardWidth() const
{
    const QRectF r = tableRect();
    return std::min(r.width() * 0.072, r.height() * 0.10);
}

// The legibility floor is deliberately redundant while kLegibleMinimum is
// right: at that window the table already gives a card more than
// kLegibleCardWidth, so the clamp never lifts anything and removing it changes
// no pixel — measured, by removing it and watching the UI test stay green. It
// stays because § 4.4 pairs it with the minimum, and because cardsFitTable() is
// what asserts it stays redundant: the day that check goes red is the day the
// floor starts doing work, and a floored card is one the table has no room for.
double CanastaView::cardWidth() const
{
    const double smallest = Legibility::instance().enabled() ? kLegibleCardWidth : 34.0;
    return std::clamp(naturalCardWidth(), smallest, 88.0);
}

bool CanastaView::cardsFitTable() const
{
    return naturalCardWidth() >= cardWidth();
}

double CanastaView::smallestFaceWidth() const
{
    return cardWidth() * kMeldScale;
}

double CanastaView::cardHeight() const
{
    return cardWidth() * CardArt::kAspect;
}

QPointF CanastaView::stockCentre() const
{
    const QRectF r = tableRect();
    return { r.center().x() - cardWidth() * 0.80, r.top() + r.height() * 0.47 };
}

QPointF CanastaView::pileCentre() const
{
    const QRectF r = tableRect();
    return { r.center().x() + cardWidth() * 0.80, r.top() + r.height() * 0.47 };
}

// The band each side lays its melds in: yours below the middle, theirs above.
// The two bands, the centre row and the two hands have to stack without
// touching, which is what all the fractions in here are keeping apart.
QRectF CanastaView::bandFor(int team) const
{
    const QRectF r = tableRect();
    const double h = r.height() * 0.200;
    const double y = team == 0 ? r.top() + r.height() * 0.585 : r.top() + r.height() * 0.200;
    // Kept clear of the side seats' fans, which reach a card's HEIGHT in from
    // each edge — a full-width band puts the red threes underneath them.
    const double inset = std::max(r.width() * 0.05, cardHeight() * 1.15);
    return QRectF(r.left() + inset, y, r.width() - inset * 2.0, h);
}

QPointF CanastaView::handCentre(int index, int count, bool lifted) const
{
    const QRectF r = tableRect();
    const double cw = cardWidth();
    const double spread = std::min(r.width() * 0.72, count * cw * 0.66 + cw * 0.34);
    const double step = count > 1 ? (spread - cw) / (count - 1) : 0.0;
    const double x = r.center().x() - (spread - cw) * 0.5 + step * index;

    // Middle cards ride a little higher, the way a fanned hand does.
    const double t = count > 1 ? (2.0 * index / (count - 1)) - 1.0 : 0.0;
    const double rise = cardHeight() * 0.07 * (1.0 - t * t);
    const double y = r.bottom() - cardHeight() * 0.62 - rise - (lifted ? cardHeight() * 0.16 : 0.0);
    return { x, y };
}

double CanastaView::handAngle(int index, int count) const
{
    if (count <= 1)
        return 0.0;
    const double t = (2.0 * index / (count - 1)) - 1.0;
    return t * 5.0;
}

QRectF CanastaView::layDownButton() const
{
    if (m_engine.currentSeat() != 0 || m_engine.phase() != ca::Engine::Phase::Play
        || m_selected.empty() || !m_engine.meldingAllowed())
        return {};

    const QRectF r = tableRect();
    const double w = std::clamp(r.width() * 0.17, 110.0, 210.0);
    const double h = std::clamp(r.height() * 0.048, 30.0, 52.0);
    // In the gap between your melds and your hand: where you are already
    // looking once you have picked cards up.
    const double handTop = handCentre(0, 1, true).y() - cardHeight() * 0.5;
    const double y = std::min((bandFor(0).bottom() + handTop) * 0.5, handTop - h * 0.7);
    return QRectF(r.center().x() - w * 0.5, y - h * 0.5, w, h);
}

QPointF CanastaView::seatAnchor(int seat) const
{
    const QRectF r = tableRect();
    // The side seats are turned sideways, so it is the card's HEIGHT that
    // reaches towards the table edge — at less than half of it they hang off.
    const double sideInset = cardHeight() * 0.58;
    switch (seat) {
    case 0: return { r.center().x(), r.bottom() - cardHeight() * 0.5 };
    case 1: return { r.left() + sideInset, r.top() + r.height() * 0.44 };
    case 2: return { r.center().x(), r.top() + r.height() * 0.135 };
    default: return { r.right() - sideInset, r.top() + r.height() * 0.44 };
    }
}

QPointF CanastaView::opponentCentre(int seat, int index, int count) const
{
    const QRectF r = tableRect();
    const double cw = cardWidth() * 0.8;
    const QPointF anchor = seatAnchor(seat);

    if (seat == 2) {
        const double spread = std::min(r.width() * 0.42, count * cw * 0.34 + cw * 0.66);
        const double step = count > 1 ? (spread - cw) / (count - 1) : 0.0;
        return { r.center().x() - (spread - cw) * 0.5 + step * index, anchor.y() };
    }
    // Short enough that the seat's name plate still has room beside it.
    const double spread = std::min(r.height() * 0.34, count * cw * 0.34 + cw * 0.66);
    const double step = count > 1 ? (spread - cw) / (count - 1) : 0.0;
    return { anchor.x(), anchor.y() - (spread - cw) * 0.5 + step * index };
}

double CanastaView::opponentAngle(int seat, int index, int count) const
{
    const double lean = count > 1 ? ((2.0 * index / (count - 1)) - 1.0) * 4.0 : 0.0;
    if (seat == 2)
        return 180.0 + lean;
    return seat == 1 ? 90.0 + lean : 270.0 + lean;
}

QPointF CanastaView::freezeCardCentre(const QPointF& seat) const
{
    // Squarely across the middle is how the classic table does it, and it
    // draws as a cross. The owner's family lays the card with one end against
    // the pile instead, so it reads as a T: same card, same angle, shifted
    // along its own length until its near edge lines up with the pile's.
    // Outward, away from the stock, so the T never reaches back over it.
    if (!m_engine.rules().freezeCardMakesATee)
        return seat;
    return { seat.x() + (cardHeight() - cardWidth()) * 0.5, seat.y() };
}

std::vector<int> CanastaView::meldOrder(int team) const
{
    // A finished canasta leaves the row for the stack on the red threes, so
    // the melds still being built spread out into the room it left.
    const bool stacked = m_engine.rules().canastasStackOnRedThrees;
    std::vector<int> ranks;
    for (const ca::Meld& m : m_engine.team(team).melds) {
        if (stacked && m.isCanasta(m_engine.rules()))
            continue;
        ranks.push_back(m.rank);
    }
    // Aces sort last so the row reads low to high, with black threes first.
    std::sort(ranks.begin(), ranks.end(), [](int a, int b) {
        const int ka = a == kAce ? 14 : a;
        const int kb = b == kAce ? 14 : b;
        return ka < kb;
    });
    return ranks;
}

std::vector<int> CanastaView::canastaOrder(int team) const
{
    if (!m_engine.rules().canastasStackOnRedThrees)
        return {};
    // Filtered rather than trusted: m_canastaOrder is the order they were
    // completed in, and a hand can end between one paint and the next.
    std::vector<int> out;
    for (int rank : m_canastaOrder[std::size_t(team)]) {
        const ca::Meld* m = m_engine.team(team).meldOfRank(rank);
        if (m != nullptr && m->isCanasta(m_engine.rules()))
            out.push_back(rank);
    }
    return out;
}

double CanastaView::stackRingPad() const
{
    // The gap between a stacked canasta and the ring drawn round it. Shared by
    // the painter and canastaStackExtent, because a ring the extent does not
    // know about is a ring that hangs over the edge of the table.
    return cardWidth() * kMeldScale * 0.12;
}

QRectF CanastaView::canastaStackExtent(int team, int index, int count) const
{
    const QRectF box = canastaStackRect(team, index, count);
    const double pad = stackRingPad();
    // The badge is centred on the card and is usually WIDER than it, so a
    // footprint of the card alone understates the stack -- which is exactly how
    // the right-hand end came to hang over the edge of the band.
    const double room = cardWidth() * kMeldScale * kStackBadgeRoom;
    const double overhang = std::max(0.0, (room - box.width()) * 0.5);
    return box.adjusted(-pad - overhang, -pad, pad + overhang,
                        pad + 3.0 + cardWidth() * kMeldScale * 0.52);
}

QRectF CanastaView::canastaStackRect(int team, int index, int count) const
{
    const QRectF band = bandFor(team);
    const double cw = cardWidth() * kMeldScale;
    const double ch = cardHeight() * kMeldScale;
    // Across, then upright, then across. The alternation is the whole point of
    // the house rule: it lets the stack be counted without reading one index.
    const bool across = index % 2 == 0;
    const double w = across ? ch : cw;
    const double h = across ? cw : ch;

    // Slid along rather than squared exactly on top, so a strip of every
    // canasta under the top one stays out WITH ITS OWN BADGE -- which is what
    // decides the step, since the badge is what actually names a canasta at
    // this size. Clamped so a side that makes six of them still fits the band
    // rather than running off it; badges may then crowd, which is a far
    // cheaper failure than a canasta drawn outside the table.
    const double budget = band.width() * 0.52;
    // kStackBadgeRoom is what one canasta reserves for its badge, and the slide
    // is that same figure -- measured, not guessed: at 1.34 cards the badges of
    // a four-canasta stack ran into each other and the stack could not be read
    // at all, which is the one thing this layout was chosen over a squared pile
    // to avoid. It narrows only when a stack is too deep for the band, where
    // crowded badges beat a canasta drawn off the table.
    const double step = count < 2
        ? 0.0
        : std::min(cw * kStackBadgeRoom, std::max(cw * 0.5, (budget - ch) / double(count - 1)));

    // Index 0 lies over the red threes at the right end -- the T the owner's
    // family makes with them -- and the stack grows left into the room its own
    // canastas freed by leaving the meld row.
    // Far enough in that the RING and the BADGE clear the band too, not just
    // the card: both are drawn wider than the card they belong to, and at
    // 0.15 they hung over the edge of the table.
    const double rightEdge = band.right() - cw * 0.45 - step * double(index);
    // Aligned by their TOPS, not their centres, so the alternation shows as a
    // stepped lower edge and each badge sits clear of its neighbour's. Down by
    // the ring's own width, because the ring is drawn OUTSIDE the card and at
    // band.top() exactly it was hanging over the edge of the band.
    const double top = band.top() + stackRingPad();
    return { rightEdge - w, top, w, h };
}

double CanastaView::meldRowWidth(int team) const
{
    const QRectF band = bandFor(team);
    const double threes = cardWidth() * kMeldScale * 1.5;
    if (!m_engine.rules().canastasStackOnRedThrees)
        return band.width() * 0.84;
    const int n = int(canastaOrder(team).size());
    // The red threes keep their corner whether anything is stacked on them or
    // not, so an empty stack still costs the row that much.
    const double taken = n == 0 ? threes
                                : band.right() - canastaStackRect(team, n - 1, n).left();
    // A floor, because the row still has to hold the melds in play: past this
    // the two are allowed to touch rather than the melds being squeezed away.
    return std::max(band.width() * 0.34, band.width() - taken - cardWidth() * kMeldScale * 0.5);
}

QPointF CanastaView::meldCardTarget(int team, int rank, int index) const
{
    // One answer for "where does this card belong", so a card laid on a
    // canasta flies to the stack and a card laid on a meld flies to the row.
    // Without it a card completing a canasta simply appeared, because the
    // flight loop looked the rank up in a row it had just left.
    const std::vector<int> stack = canastaOrder(team);
    const auto found = std::find(stack.begin(), stack.end(), rank);
    if (found != stack.end())
        return canastaStackRect(team, int(found - stack.begin()), int(stack.size())).center();

    const std::vector<int> ranks = meldOrder(team);
    const auto slot = std::find(ranks.begin(), ranks.end(), rank);
    if (slot == ranks.end())
        return bandFor(team).center();
    return meldCardCentre(team, int(slot - ranks.begin()), index);
}

void CanastaView::trackCanastas()
{
    for (int t = 0; t < ca::kTeams; ++t) {
        std::vector<int>& seen = m_canastaOrder[std::size_t(t)];
        const ca::Team& team = m_engine.team(t);
        // Anything that is no longer a canasta -- a new hand, a restored game
        // -- drops out, and the rest keep the order they were completed in.
        seen.erase(std::remove_if(seen.begin(), seen.end(),
                                  [&](int rank) {
                                      const ca::Meld* m = team.meldOfRank(rank);
                                      return m == nullptr || !m->isCanasta(m_engine.rules());
                                  }),
                   seen.end());
        for (const ca::Meld& m : team.melds) {
            if (!m.isCanasta(m_engine.rules()))
                continue;
            if (std::find(seen.begin(), seen.end(), m.rank) == seen.end())
                seen.push_back(m.rank);
        }
    }
}

QPointF CanastaView::meldCardCentre(int team, int slot, int index) const
{
    const QRectF band = bandFor(team);
    // Room is always kept for at least six melds plus the red threes, so a new
    // meld appearing never shoves the others sideways. Not named `slots`: Qt
    // defines that as a keyword macro, and it silently expands to nothing.
    //
    // Under the stacking house rule the row DOES re-space once, at the moment a
    // meld becomes a canasta and leaves it -- the row loses a slot and the
    // stack takes a little more of the band. That is the real table's move
    // rather than a slip: you lift the finished canasta out and close the gap.
    // It happens once per canasta and never mid-turn.
    const int slotCount = std::max(6, int(meldOrder(team).size()));
    const double usable = meldRowWidth(team);
    const double pitch = usable / slotCount;
    const double x = band.left() + pitch * (slot + 0.5);
    const double y = band.top() + cardHeight() * kMeldScale * 0.5 + meldStep(team) * index;
    return { x, y };
}

double CanastaView::meldBadgeHeight() const
{
    return cardWidth() * kMeldScale * 0.52;
}

double CanastaView::meldStep(int team) const
{
    const double h = cardHeight() * kMeldScale;
    const double full = h * 0.17;
    int longest = 1;
    for (int rank : meldOrder(team)) {
        if (const ca::Meld* m = m_engine.team(team).meldOfRank(rank))
            longest = std::max(longest, int(m->size()));
    }
    if (longest < 2)
        return full;
    // The column starts half a card below the band's top and the badge hangs
    // half a card plus a hair below the last card's centre, so a fixed 0.17
    // step carried the badge out of the band at five cards -- and a canasta is
    // seven. Below the band is your own hand and the lay-down button for team
    // 0, and the stock and discard row for team 1, both painted afterwards. The
    // badge is the only thing that NAMES a meld at this size.
    const double room = bandFor(team).height() - h - meldBadgeHeight() - 3.0;
    return std::max(1.0, std::min(full, room / (longest - 1)));
}

// ---------------------------------------------------------------------------
// Hit testing
// ---------------------------------------------------------------------------

bool CanastaView::hits(const QPointF& pos, const QPointF& centre, double w, double h, double angle)
{
    QTransform t;
    t.translate(centre.x(), centre.y());
    t.rotate(angle);
    const QPointF local = t.inverted().map(pos);
    return QRectF(-w * 0.5, -h * 0.5, w, h).contains(local);
}

int CanastaView::handIndexAt(const QPointF& pos) const
{
    const int n = int(m_engine.hand(0).size());
    // Two passes, each right to left because the rightmost card is drawn on
    // top. The first asks where a card IS drawn: the painter raises a card on
    // hover as well as on selection, and this test knew only about selection,
    // so the top of a raised card was dead and a strip of felt under it was
    // live -- on a hand read slowly, by aim, that is the whole of the problem.
    //
    // The second asks where the card RESTS, and only where the first found
    // nothing. Matching the drawn position alone would flicker: the pointer
    // that raised a card is then below it, which drops it, which raises it
    // again. Falling back to the resting slot is stable and leaves nothing you
    // can see unclickable. GHUB-0153.
    for (int pass = 0; pass < 2; ++pass) {
        for (int i = n - 1; i >= 0; --i) {
            const bool lifted = pass == 0 && (isSelected(i) || i == m_hover);
            if (hits(pos, handCentre(i, n, lifted), cardWidth(), cardHeight(), handAngle(i, n)))
                return i;
        }
    }
    return -1;
}

int CanastaView::meldRankAt(const QPointF& pos) const
{
    // The stack first and topmost-down, because it is drawn last and a canasta
    // that has left the row can still be added to.
    const std::vector<int> stack = canastaOrder(0);
    for (int i = int(stack.size()) - 1; i >= 0; --i) {
        if (canastaStackRect(0, i, int(stack.size())).contains(pos))
            return stack[std::size_t(i)];
    }

    const std::vector<int> ranks = meldOrder(0);
    for (std::size_t s = 0; s < ranks.size(); ++s) {
        const ca::Meld* m = m_engine.team(0).meldOfRank(ranks[s]);
        if (m == nullptr)
            continue;
        for (int i = m->size() - 1; i >= 0; --i) {
            if (hits(pos, meldCardCentre(0, int(s), i), cardWidth() * kMeldScale,
                     cardHeight() * kMeldScale, 0.0))
                return ranks[s];
        }
    }
    return -1;
}

bool CanastaView::isSelected(int index) const
{
    return std::find(m_selected.begin(), m_selected.end(), index) != m_selected.end();
}

std::vector<Card> CanastaView::selectedCards() const
{
    const std::vector<Card>& h = m_engine.hand(0);
    std::vector<Card> out;
    for (const int i : m_selected)
        if (i >= 0 && i < int(h.size()))
            out.push_back(h[std::size_t(i)]);
    return out;
}

void CanastaView::clearSelection()
{
    m_selected.clear();
}

void CanastaView::sortHand()
{
    if (!m_sortHand)
        return;

    // The selection is a list of positions, so it has to be carried across by
    // card. One position per selected card, matched once each, so a pair of
    // identical cards stays a pair rather than collapsing onto one slot.
    const std::vector<Card> picked = selectedCards();
    m_engine.sortHand(0);

    m_selected.clear();
    const std::vector<Card>& h = m_engine.hand(0);
    for (const Card& c : picked) {
        for (int i = 0; i < int(h.size()); ++i) {
            if (h[std::size_t(i)] == c && !isSelected(i)) {
                m_selected.push_back(i);
                break;
            }
        }
    }
    std::sort(m_selected.begin(), m_selected.end());
}

// ---------------------------------------------------------------------------
// Animation
// ---------------------------------------------------------------------------

void CanastaView::addFlight(Flight f)
{
    m_flights.push_back(f);
}

void CanastaView::flyHandArrivals(int seat, std::vector<Card> gained, const QPointF& from,
                                  bool faceUp, double& delay, double stagger)
{
    const std::vector<Card>& h = m_engine.hand(seat);
    const int n = int(h.size());
    for (int i = 0; i < n && !gained.empty(); ++i) {
        auto it = std::find(gained.begin(), gained.end(), h[std::size_t(i)]);
        if (it == gained.end())
            continue;
        gained.erase(it);

        Flight f;
        f.card = h[std::size_t(i)];
        f.from = from;
        f.to = seat == 0 ? handCentre(i, n, false) : opponentCentre(seat, i, n);
        f.toAngle = seat == 0 ? handAngle(i, n) : opponentAngle(seat, i, n);
        f.faceUp = faceUp;
        f.flips = faceUp;
        f.delay = delay;
        f.speed = 4.6;
        f.dest = Dest::Hand;
        f.destSeat = seat;
        addFlight(f);
        delay += stagger;
    }
}

void CanastaView::flyToPile(const Card& c, const QPointF& from)
{
    // A card that freezes the pack is laid across it and drawn turned, so a
    // flight that ended flat at the pile's centre put the card down and then
    // let it jump sideways and rotate. Both callers throw through the engine
    // first, so the pile already knows: the freeze card is the one just
    // thrown when its index is the last. GHUB-0153.
    const std::vector<Card>& pile = m_engine.pile();
    const bool freezes = !pile.empty() && m_engine.freezeCardIndex() == int(pile.size()) - 1;

    Flight f;
    f.card = c;
    f.from = from;
    f.to = freezes ? freezeCardCentre(pileCentre()) : pileCentre();
    f.fromAngle = 0.0;
    f.toAngle = freezes ? 90.0 : 0.0;
    f.faceUp = true;
    f.speed = 5.0;
    f.dest = Dest::Pile;
    addFlight(f);
}

void CanastaView::flyMeldArrivals(int team, std::vector<std::pair<int, Card>> gains,
                                  const QPointF& from, double& delay)
{
    // canastaOrder() reads m_canastaOrder, and refresh() is what updates it --
    // but every caller here builds its flights BEFORE calling refresh(). So a
    // meld that has just become a canasta was missing from meldOrder() (which
    // skips stacked ones) AND from the stale canastaOrder(), and got no flight
    // at all. Bring the order up to date first.
    trackCanastas();

    // Every meld the team owns, canastas included. meldOrder() alone leaves
    // the stacked ones out, and the card that COMPLETED a canasta is exactly
    // the one whose flight matters most -- without this it simply appeared.
    std::vector<int> ranks = meldOrder(team);
    for (int rank : canastaOrder(team))
        ranks.push_back(rank);
    for (std::size_t s = 0; s < ranks.size(); ++s) {
        const ca::Meld* m = m_engine.team(team).meldOfRank(ranks[s]);
        if (m == nullptr)
            continue;
        for (int i = 0; i < m->size(); ++i) {
            const Card& c = m->cards[std::size_t(i)];
            auto it = std::find_if(gains.begin(), gains.end(), [&](const auto& g) {
                return g.first == ranks[s] && g.second == c;
            });
            if (it == gains.end())
                continue;
            gains.erase(it);

            Flight f;
            f.card = c;
            f.from = from;
            f.to = meldCardTarget(team, ranks[s], i);
            f.faceUp = true;
            f.speed = 4.8;
            f.delay = delay;
            f.dest = Dest::Meld;
            f.destTeam = team;
            f.destRank = ranks[s];
            addFlight(f);
            delay += 0.05;
        }
    }
}

void CanastaView::flyTheDeal()
{
    // Cards cascade out from the stock, one seat after another, which is what a
    // deal looks like. Face down for everyone but you.
    const QPointF from = stockCentre();
    double delay = 0.0;
    const int n = int(m_engine.hand(0).size());
    for (int i = 0; i < n; ++i) {
        for (int s = 0; s < ca::kSeats; ++s) {
            const std::vector<Card>& h = m_engine.hand(s);
            if (i >= int(h.size()))
                continue;
            Flight f;
            f.card = h[std::size_t(i)];
            f.from = from;
            f.to = s == 0 ? handCentre(i, int(h.size()), false)
                          : opponentCentre(s, i, int(h.size()));
            f.toAngle = s == 0 ? handAngle(i, int(h.size())) : opponentAngle(s, i, int(h.size()));
            f.faceUp = s == 0;
            f.flips = s == 0;
            f.delay = delay;
            f.speed = 7.0;
            f.dest = Dest::Hand;
            f.destSeat = s;
            addFlight(f);
            delay += 0.028;
        }
    }
    m_pause = 0.25;
}

bool CanastaView::suppressed(Dest dest, int seatOrTeam, int rank, const Card& c) const
{
    for (std::size_t i = 0; i < m_flights.size(); ++i) {
        if (i < m_consumed.size() && m_consumed[i])
            continue;
        const Flight& f = m_flights[i];
        if (f.dest != dest || !(f.card == c))
            continue;
        if (dest == Dest::Hand && f.destSeat != seatOrTeam)
            continue;
        if (dest == Dest::Meld && (f.destTeam != seatOrTeam || f.destRank != rank))
            continue;
        if (i < m_consumed.size())
            m_consumed[i] = 1;
        return true;
    }
    return false;
}

// ---------------------------------------------------------------------------
// Moves
// ---------------------------------------------------------------------------

void CanastaView::humanDraw()
{
    // Nothing moves the game on while cards are still flying. mousePressEvent
    // refuses a press then, but the keyboard (keyPressEvent) and the toolbar's
    // Discard reach the human moves directly, past that guard -- and a move
    // accepted mid-flight draws one card in two places, because a flight
    // carries a destination captured when it left (GHUB-0153). Each of the four
    // human moves starts with the same check.
    if (animating())
        return;
    if (m_engine.currentSeat() != 0)
        return;
    // Said on the table rather than refused in silence (GHUB-0296).
    if (m_engine.phase() == ca::Engine::Phase::Play) {
        announce(tr("You have already drawn this turn."));
        return;
    }
    if (m_engine.phase() != ca::Engine::Phase::Draw)
        return;

    const std::vector<Card> before = m_engine.hand(0);
    const QByteArray undoPoint = saveState();
    if (!m_engine.drawFromStock()) {
        announce(m_engine.lastError());
        return;
    }
    rememberForUndo(undoPoint);
    m_message.clear();
    Sound::instance().play(Sound::kCardDeal);
    sortHand();
    double delay = 0.0;
    flyHandArrivals(0, gainedCards(before, m_engine.hand(0)), stockCentre(), true, delay, 0.06);
    refresh();
}

void CanastaView::humanTakePile()
{
    // Not while cards are flying: see humanDraw.
    if (animating())
        return;
    if (m_engine.currentSeat() != 0)
        return;
    // Said on the table rather than refused in silence (GHUB-0296).
    if (m_engine.phase() == ca::Engine::Phase::Play) {
        announce(tr("You have already drawn this turn."));
        return;
    }
    if (m_engine.phase() != ca::Engine::Phase::Draw)
        return;

    const std::vector<Card> lay = selectedCards();
    const std::vector<Card> handBefore = m_engine.hand(0);
    const ca::Team teamBefore = m_engine.team(0);
    // Every other refusal on this path says why, and this one did not: a click
    // on an empty pile simply did nothing, which reads as the board being stuck
    // rather than as a rule. The owner reads the table, not the status bar.
    if (m_engine.pile().empty()) {
        announce(tr("The pack is empty — there is nothing to pick up."));
        return;
    }

    const QByteArray undoPoint = saveState();
    if (!m_engine.takePile(lay)) {
        announce(m_engine.lastError());
        return;
    }
    rememberForUndo(undoPoint);
    m_message.clear();
    Sound::instance().play(Sound::kCardPlace);
    clearSelection();
    sortHand();

    // Everything converges on the pile and then leaves it, which is exactly
    // what the move is.
    double delay = 0.0;
    flyMeldArrivals(0, meldGains(teamBefore, m_engine.team(0)), pileCentre(), delay);
    flyHandArrivals(0, gainedCards(handBefore, m_engine.hand(0)), pileCentre(), true, delay);
    refresh();
}

void CanastaView::humanMeld(int targetRank)
{
    // Not while cards are flying: see humanDraw.
    if (animating())
        return;
    if (m_engine.currentSeat() != 0)
        return;
    // Said on the table rather than refused in silence (GHUB-0296).
    if (m_engine.phase() == ca::Engine::Phase::Draw) {
        announce(tr("Draw first — melding comes after the draw."));
        return;
    }
    if (m_engine.phase() != ca::Engine::Phase::Play)
        return;
    const std::vector<Card> cards = selectedCards();
    if (cards.empty()) {
        announce(tr("Pick the cards you want to lay down first."));
        return;
    }

    // Where the cards lift from: the middle of the fan, rather than tracking
    // each one back to its own slot, which reads as a scatter at this speed.
    const int n = int(m_engine.hand(0).size());
    const QPointF from = handCentre(n / 2, n, true);

    const ca::Team before = m_engine.team(0);
    const QByteArray undoPoint = saveState();
    if (!m_engine.meldCards(cards, targetRank)) {
        announce(m_engine.lastError());
        return;
    }
    rememberForUndo(undoPoint);
    m_message.clear();
    Sound::instance().play(Sound::kCardPlace);
    clearSelection();

    double delay = 0.0;
    flyMeldArrivals(0, meldGains(before, m_engine.team(0)), from, delay);
    refresh();
}

void CanastaView::humanDiscard()
{
    // Not while cards are flying: see humanDraw.
    if (animating())
        return;
    if (m_engine.currentSeat() != 0)
        return;
    // Said on the table rather than refused in silence (GHUB-0296).
    if (m_engine.phase() == ca::Engine::Phase::Draw) {
        announce(tr("Draw first — you throw a card away at the end of your turn."));
        return;
    }
    if (m_engine.phase() != ca::Engine::Phase::Play)
        return;
    if (m_selected.size() != 1) {
        announce(tr("Pick exactly one card to throw away."));
        return;
    }

    const int index = m_selected.front();
    const std::vector<Card>& h = m_engine.hand(0);
    if (index < 0 || index >= int(h.size()))
        return;
    const Card c = h[std::size_t(index)];
    const QPointF from = handCentre(index, int(h.size()), true);

    const QByteArray undoPoint = saveState();
    if (!m_engine.discard(c)) {
        announce(m_engine.lastError());
        return;
    }
    rememberForUndo(undoPoint);
    m_message.clear();
    Sound::instance().play(Sound::kCardPlace);
    clearSelection();
    flyToPile(c, from);
    m_pause = kAiPause;
    refresh();
}

void CanastaView::aiHalfTurn()
{
    const int seat = m_engine.currentSeat();
    const ca::Engine::Phase phase = m_engine.phase();
    const int team = ca::teamOf(seat);
    const ca::Team teamBefore = m_engine.team(team);
    const std::vector<Card> handBefore = m_engine.hand(seat);
    const std::size_t pileBefore = m_engine.pile().size();

    if (phase == ca::Engine::Phase::Draw) {
        const bool took = m_ai[std::size_t(seat)].draw(m_engine);
        const QPointF source = took ? pileCentre() : stockCentre();
        Sound::instance().play(took ? Sound::kCardPlace : Sound::kCardDeal);

        double delay = 0.0;
        flyMeldArrivals(team, meldGains(teamBefore, m_engine.team(team)), source, delay);
        flyHandArrivals(seat, gainedCards(handBefore, m_engine.hand(seat)), source, seat == 0,
                        delay, 0.03);
        m_pause = took ? kAiPause * 1.4 : kAiPause * 0.5;
    } else {
        m_ai[std::size_t(seat)].playAndDiscard(m_engine);

        double delay = 0.0;
        flyMeldArrivals(team, meldGains(teamBefore, m_engine.team(team)), seatAnchor(seat), delay);
        if (m_engine.pile().size() > pileBefore) {
            Sound::instance().play(Sound::kCardPlace);
            flyToPile(m_engine.pile().back(), seatAnchor(seat));
        }
        m_pause = kAiPause;
    }

    // refresh() marks a canasta on your side.
    refresh();
}

void CanastaView::announce(const QString& text)
{
    m_message = text;
    Sound::instance().play(Sound::kBack);
    refresh();
    update();
}

void CanastaView::refresh()
{
    const bool finished = m_engine.phase() == ca::Engine::Phase::GameOver;
    if (finished && !m_resultRecorded && m_engine.winner() == 0)
        Scores::instance().recordHigh(Scores::canastaBestScore(), m_engine.team(0).score);
    m_resultRecorded = finished;
    m_turn.setSeat(litSeat(), m_turnFades);

    // Before anything reads the layout: a canasta completed since the last
    // refresh decides where every card in the stack is drawn.
    trackCanastas();
    clampCursor();

    const ca::Team& us = m_engine.team(0);
    const ca::Team& them = m_engine.team(1);

    // A canasta on your side is worth marking, whoever's move made it: the human's
    // own meld or a computer partner's.
    const int now = canastaCount(us, m_engine.rules());
    if (now > m_canastasShown) {
        m_canastasShown = now;
        m_celebrate = kFlourish;
        Sound::instance().play(Sound::kBumper);
    }

    m_meldAction->setEnabled(m_engine.phase() == ca::Engine::Phase::Play
                             && m_engine.currentSeat() == 0 && !m_selected.empty()
                             && m_engine.meldingAllowed());
    m_discardAction->setEnabled(m_engine.phase() == ca::Engine::Phase::Play
                                && m_engine.currentSeat() == 0 && m_selected.size() == 1);

    QString what;
    switch (m_engine.phase()) {
    case ca::Engine::Phase::GameOver:
        switch (m_engine.winner()) {
        case 0:
            what = tr("You and North win the game.");
            break;
        case ca::Engine::kDraw:
            what = tr("Both sides reached %1 — the game is a draw.")
                       .arg(m_engine.rules().targetScore);
            break;
        default:
            what = tr("West and East win the game.");
            break;
        }
        break;
    case ca::Engine::Phase::HandOver:
        what = tr("Hand over — click, or press Space, to deal the next one.");
        break;
    case ca::Engine::Phase::Draw:
        if (m_engine.currentSeat() != 0)
            what = tr("%1 is drawing.").arg(seatName(m_engine.currentSeat()));
        else if (m_selected.empty())
            what = tr("Your turn: take from the stock, or take the pack with the cards you pick.");
        else
            // Cards picked up but Meld greyed out is the one place the board
            // looks broken rather than sequenced, so say why.
            what = tr("Your turn: click the pack to take it with those cards, or draw "
                      "first — melding comes after the draw.");
        break;
    case ca::Engine::Phase::Play:
        if (m_engine.currentSeat() != 0)
            what = tr("%1 is playing.").arg(seatName(m_engine.currentSeat()));
        else if (!m_engine.meldingAllowed())
            what = tr("First round: nobody lays anything down yet — just throw a "
                      "card away.");
        else
            what = tr("Lay down what you want, then throw one card away.");
        break;
    }
    if (!m_message.isEmpty())
        what = m_message;

    const int need = m_engine.openRequirement(0);
    const QString opening = us.opened ? tr("open")
                                      : tr("need %1 to open").arg(need);

    Q_EMIT statusChanged(tr("%1  ·  You %2  Them %3  (to %4)  ·  %5, %6  ·  stock %7%8")
                             .arg(what)
                             .arg(us.score)
                             .arg(them.score)
                             .arg(m_engine.rules().targetScore)
                             .arg(ruleSetName(m_engine.rules()))
                             .arg(opening)
                             .arg(m_engine.stockCount())
                             .arg(m_engine.pileFrozen() ? tr("  ·  pack FROZEN")
                                                        : QString()));
}

// ---------------------------------------------------------------------------
// Input
// ---------------------------------------------------------------------------

void CanastaView::mousePressEvent(QMouseEvent* event)
{
    if (event->button() != Qt::LeftButton) {
        event->ignore();
        return;
    }
    const QPointF pos = event->position();

    if (m_awaitingContinue) {
        continueAfterHand();
        update();
        return;
    }

    if (animating() || m_engine.currentSeat() != 0) {
        update();
        return;
    }

    if (layDownButton().contains(pos)) {
        humanMeld(-1);
        update();
        return;
    }

    // A card in your hand. Whether this picks it up or starts a drag is not
    // known yet — that is settled when the button comes back up.
    const int index = handIndexAt(pos);
    if (index >= 0) {
        // The cursor follows the mouse, so the two ways of playing never
        // disagree about where you are.
        m_cursorRow = kHandRow;
        m_cursorIndex = index;
        m_pressIndex = index;
        m_pressPos = pos;
        m_dragPos = pos;
        m_dragging = false;
        update();
        return;
    }

    // One of your melds: add the picked cards to it. This is how a wild card
    // gets onto a meld, since a wild has no rank of its own.
    // From here on a click goes through the same function the keyboard's
    // Space does, with the cursor moved onto what was clicked first.
    const int rank = meldRankAt(pos);
    if (rank >= 0 && !m_selected.empty()) {
        m_cursorRow = kMeldRow;
        m_cursorIndex = rank;
        pressAtCursor();
        update();
        return;
    }

    for (int i = 0; i < 2; ++i) {
        if (centreStopRect(i).contains(pos)) {
            m_cursorRow = kCentreRow;
            m_cursorIndex = i;
            pressAtCursor();
            update();
            return;
        }
    }

    update();
}

void CanastaView::mouseMoveEvent(QMouseEvent* event)
{
    const QPointF pos = event->position();

    // Past a few pixels a press stops being a click and becomes a drag. A card
    // that was not already picked up is dragged on its own, which is what
    // grabbing one card off a fan means.
    if (m_pressIndex >= 0 && !m_dragging
        && (pos - m_pressPos).manhattanLength() > cardWidth() * 0.14) {
        if (!isSelected(m_pressIndex)) {
            m_selected.clear();
            m_selected.push_back(m_pressIndex);
        }
        m_dragging = true;
        Sound::instance().play(Sound::kClick);
        refresh();
    }
    if (m_dragging) {
        m_dragPos = pos;
        m_hoverMeld = meldRankAt(pos);
        update();
        return;
    }

    const int wasCard = m_hover;
    const int wasMeld = m_hoverMeld;
    const bool wasButton = m_overButton;
    m_hover = m_engine.currentSeat() == 0 ? handIndexAt(pos) : -1;
    m_hoverMeld = m_selected.empty() ? -1 : meldRankAt(pos);
    m_overButton = layDownButton().contains(pos);
    if (m_hover != wasCard || m_hoverMeld != wasMeld || m_overButton != wasButton)
        update();
}

void CanastaView::mouseReleaseEvent(QMouseEvent* event)
{
    if (event->button() != Qt::LeftButton) {
        event->ignore();
        return;
    }
    const QPointF pos = event->position();
    const int pressed = m_pressIndex;
    const bool dragged = m_dragging;
    m_pressIndex = -1;
    m_dragging = false;

    if (pressed < 0) {
        update();
        return;
    }

    // A press that never moved is the old click: pick the card up, or put it
    // back down.
    if (!dragged) {
        toggleHandCard(pressed);
        update();
        return;
    }

    // Dropped on one of your melds: the cards join that meld, which is how a
    // wild card is told where it belongs.
    const int rank = meldRankAt(pos);
    if (rank >= 0) {
        humanMeld(rank);
        update();
        return;
    }
    // Dropped on the discard pile: taking it is the draw, throwing onto it
    // ends the turn.
    if (hits(pos, pileCentre(), cardWidth(), cardHeight(), 0.0)) {
        if (m_engine.phase() == ca::Engine::Phase::Draw)
            humanTakePile();
        else
            humanDiscard();
        update();
        return;
    }
    // Anywhere else on your own half of the table: lay them down.
    if (pos.y() < handCentre(0, 1, true).y() - cardHeight() * 0.5) {
        humanMeld(-1);
        update();
        return;
    }

    // Dropped back on the fan: nothing happens, and the cards stay picked up.
    update();
}

// ---------------------------------------------------------------------------
// Keyboard (GHUB-0168): the boards' scheme, with the owner's two calls for
// Canasta (2026-09-29). The cursor walks your hand, and Up reaches your melds
// and then the stock and the pile. Space does what a click does wherever the
// cursor is; Enter lays the picked cards down as a new meld. Throwing a card
// away stays on Space on the pile, so Enter can never throw one by mistake.
// ---------------------------------------------------------------------------

void CanastaView::toggleHandCard(int index)
{
    if (index < 0 || index >= int(m_engine.hand(0).size()))
        return;
    const auto it = std::find(m_selected.begin(), m_selected.end(), index);
    if (it == m_selected.end())
        m_selected.push_back(index);
    else
        m_selected.erase(it);
    Sound::instance().play(Sound::kClick);
    refresh();
}

std::vector<std::pair<int, QRectF>> CanastaView::meldStops() const
{
    std::vector<std::pair<int, QRectF>> stops;
    const std::vector<int> stack = canastaOrder(0);
    for (int i = 0; i < int(stack.size()); ++i)
        stops.emplace_back(stack[std::size_t(i)], canastaStackRect(0, i, int(stack.size())));

    const double w = cardWidth() * kMeldScale;
    const double h = cardHeight() * kMeldScale;
    const std::vector<int> ranks = meldOrder(0);
    for (std::size_t slot = 0; slot < ranks.size(); ++slot) {
        const ca::Meld* m = m_engine.team(0).meldOfRank(ranks[slot]);
        if (m == nullptr || m->size() == 0)
            continue;
        const QPointF first = meldCardCentre(0, int(slot), 0);
        const QPointF last = meldCardCentre(0, int(slot), m->size() - 1);
        stops.emplace_back(ranks[slot], QRectF(first.x() - w * 0.5, first.y() - h * 0.5, w,
                                               last.y() - first.y() + h));
    }
    std::sort(stops.begin(), stops.end(), [](const auto& a, const auto& b) {
        return a.second.center().x() < b.second.center().x();
    });
    return stops;
}

QRectF CanastaView::centreStopRect(int index) const
{
    const QPointF c = index == 0 ? stockCentre() : pileCentre();
    return { c.x() - cardWidth() * 0.5, c.y() - cardHeight() * 0.5, cardWidth(), cardHeight() };
}

void CanastaView::clampCursor()
{
    const int cards = int(m_engine.hand(0).size());
    if (m_cursorRow == kMeldRow) {
        const std::vector<std::pair<int, QRectF>> stops = meldStops();
        const bool there = std::any_of(stops.begin(), stops.end(), [this](const auto& stop) {
            return stop.first == m_cursorIndex;
        });
        if (there)
            return;
        // The meld went with the hand that held it.
        m_cursorRow = kHandRow;
        m_cursorIndex = 0;
    }
    if (m_cursorRow == kCentreRow) {
        m_cursorIndex = std::clamp(m_cursorIndex, 0, 1);
        return;
    }
    m_cursorRow = kHandRow;
    m_cursorIndex = std::clamp(m_cursorIndex, 0, std::max(0, cards - 1));
}

// An arrow along a row moves one stop; up or down moves to the stop in the
// next row that lies nearest across, so the cursor follows the picture. Your
// melds are skipped while there are none.
void CanastaView::stepCursor(int dx, int dy)
{
    const int cards = int(m_engine.hand(0).size());
    const std::vector<std::pair<int, QRectF>> melds = meldStops();

    if (dx != 0) {
        if (m_cursorRow == kHandRow) {
            m_cursorIndex = std::clamp(m_cursorIndex + dx, 0, std::max(0, cards - 1));
        } else if (m_cursorRow == kCentreRow) {
            m_cursorIndex = std::clamp(m_cursorIndex + dx, 0, 1);
        } else {
            int at = 0;
            for (int i = 0; i < int(melds.size()); ++i)
                if (melds[std::size_t(i)].first == m_cursorIndex)
                    at = i;
            at = std::clamp(at + dx, 0, int(melds.size()) - 1);
            m_cursorIndex = melds[std::size_t(at)].first;
        }
        return;
    }

    double x = 0.0;
    if (m_cursorRow == kHandRow)
        x = handCentre(m_cursorIndex, std::max(1, cards), false).x();
    else if (m_cursorRow == kCentreRow)
        x = centreStopRect(m_cursorIndex).center().x();
    else
        for (const auto& [rank, r] : melds)
            if (rank == m_cursorIndex)
                x = r.center().x();

    // Rows run hand, melds, centre going up the table.
    int row = m_cursorRow - dy;
    if (row == kMeldRow && melds.empty())
        row -= dy;
    if (row < kHandRow || row > kCentreRow || (row == kHandRow && cards == 0))
        return;

    const auto nearer = [x](double a, double b) { return std::abs(a - x) < std::abs(b - x); };
    int best = 0;
    if (row == kHandRow) {
        for (int i = 1; i < cards; ++i)
            if (nearer(handCentre(i, cards, false).x(), handCentre(best, cards, false).x()))
                best = i;
    } else if (row == kCentreRow) {
        best = nearer(centreStopRect(1).center().x(), centreStopRect(0).center().x()) ? 1 : 0;
    } else {
        std::size_t pick = 0;
        for (std::size_t i = 1; i < melds.size(); ++i)
            if (nearer(melds[i].second.center().x(), melds[pick].second.center().x()))
                pick = i;
        best = melds[pick].first;
    }
    m_cursorRow = row;
    m_cursorIndex = best;
}

void CanastaView::pressAtCursor()
{
    if (m_awaitingContinue) {
        continueAfterHand();
        return;
    }
    if (animating() || m_engine.currentSeat() != 0)
        return;

    if (m_cursorRow == kHandRow) {
        toggleHandCard(m_cursorIndex);
    } else if (m_cursorRow == kMeldRow) {
        humanMeld(m_cursorIndex);
    } else if (m_cursorIndex == 0) {
        humanDraw();
    } else if (m_engine.phase() == ca::Engine::Phase::Draw) {
        // The pile is where cards come from before you have drawn, and where
        // they go afterwards.
        humanTakePile();
    } else {
        humanDiscard();
    }
}

void CanastaView::continueAfterHand()
{
    if (m_engine.phase() == ca::Engine::Phase::GameOver) {
        newGame();
        return;
    }
    m_awaitingContinue = false;
    settleTable();
    m_engine.nextHand();
    // Undo stops at the hand boundary (GHUB-0304): rewinding from the new
    // deal would un-score the hand just finished.
    forgetUndo();
    m_canastasShown = 0;
    sortHand();
    Sound::instance().play(Sound::kShuffle);
    flyTheDeal();
    refresh();
}

void CanastaView::keyPressEvent(QKeyEvent* event)
{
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
        pressAtCursor();
        break;
    case Qt::Key_Return:
    case Qt::Key_Enter:
        if (m_awaitingContinue)
            continueAfterHand();
        else
            humanMeld(-1);
        break;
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

void CanastaView::paintCursor(QPainter& p)
{
    // Not over the summary a scored hand shows, not while a drag has the
    // cards in the air, and not until the keys are in use (GHUB-0219).
    if (m_awaitingContinue || m_dragging || !keyboardCursorShown())
        return;
    const bool legible = Legibility::instance().enabled();

    if (m_cursorRow == kCentreRow) {
        Theme::paintCardCursor(p, centreStopRect(m_cursorIndex), legible);
        return;
    }
    if (m_cursorRow == kMeldRow) {
        for (const auto& [rank, r] : meldStops())
            if (rank == m_cursorIndex)
                Theme::paintCardCursor(p, r, legible);
        return;
    }
    const int n = int(m_engine.hand(0).size());
    if (m_cursorIndex < 0 || m_cursorIndex >= n)
        return;
    // Drawn the way the card is: raised when picked or hovered, and turned
    // with the fan.
    p.save();
    p.translate(handCentre(m_cursorIndex, n, isSelected(m_cursorIndex) || m_cursorIndex == m_hover));
    p.rotate(handAngle(m_cursorIndex, n));
    Theme::paintCardCursor(p, QRectF(-cardWidth() * 0.5, -cardHeight() * 0.5, cardWidth(), cardHeight()),
                           legible);
    p.restore();
}

void CanastaView::leaveEvent(QEvent* event)
{
    Q_UNUSED(event);
    // m_overButton belongs here too. Left out, the Lay Down button kept its
    // hover edge after the pointer had left the window altogether, so the board
    // showed something under the cursor when the cursor had gone.
    if (m_hover != -1 || m_hoverMeld != -1 || m_overButton) {
        m_hover = -1;
        m_hoverMeld = -1;
        m_overButton = false;
        update();
    }
}

// ---------------------------------------------------------------------------
// Painting
// ---------------------------------------------------------------------------

void CanastaView::paintCard(QPainter& p, const Card& c, const QPointF& centre, double angle,
                            bool faceUp, double scale) const
{
    const double w = cardWidth() * scale;
    const double h = cardHeight() * scale;
    p.save();
    p.translate(centre);
    if (angle != 0.0)
        p.rotate(angle);
    const QRectF r(-w * 0.5, -h * 0.5, w, h);
    if (faceUp)
        CardArt::paintFace(p, r, c);
    else
        CardArt::paintBack(p, r, c.deck);
    p.restore();
}

void CanastaView::paintEvent(QPaintEvent* event)
{
    Q_UNUSED(event);
    m_consumed.assign(m_flights.size(), 0);

    QPainter p(this);
    p.setRenderHint(QPainter::Antialiasing, true);
    p.setRenderHint(QPainter::TextAntialiasing, true);

    paintTable(p);
    paintMelds(p);
    // After the melds, so the stack lies OVER the red threes it is laid on --
    // which is what makes the first canasta read as a T with them.
    for (int team = 0; team < ca::kTeams; ++team)
        paintCanastaStack(p, team);
    paintOpponents(p);
    paintCentre(p);
    paintCentreStrip(p);
    paintHand(p);
    paintLayDown(p);
    paintCursor(p);
    paintMessagePanel(p);
    paintFlights(p);
    paintDrag(p);
    paintScores(p);
    paintSummary(p);
}

void CanastaView::paintTable(QPainter& p)
{
    const QRectF table = tableRect();
    Theme::paintWoodFrame(p, table, std::max(6.0, table.width() * 0.014), 12.0);
    Theme::paintFelt(p, table, Theme::kFeltClaretTop, Theme::kFeltClaretBottom, 8.0);

    // A gold hairline round each side's meld band, so the two halves of the
    // table read as two partnerships rather than one crowd of cards.
    for (int team = 0; team < ca::kTeams; ++team) {
        QColor edge = Theme::kGold;
        edge.setAlpha(team == 0 ? 70 : 40);
        Theme::paintInlay(p, bandFor(team).adjusted(-4, -4, 4, 4), 8.0, edge);
    }

    // Whose turn it is. This replaces a static glow that appeared at full
    // strength at once and carried no outline; the light now crosses over as
    // the turn passes, and is bigger. The leaving light is painted first so
    // the arriving one sits on top where they meet.
    const TurnLight lit = m_turn.value();
    const bool legible = Legibility::instance().enabled();
    if (lit.leavingSeat >= 0)
        Theme::paintTurnLight(p, turnArea(lit.leavingSeat), lit.leavingLevel, legible);
    if (lit.seat >= 0)
        Theme::paintTurnLight(p, turnArea(lit.seat), lit.level, legible);
}

// The ring round a finished canasta, in the meld row and on the stack alike:
// gold for a natural one, silver for mixed -- the traditional red/black pile
// marker, in the table's own metals.
static void paintCanastaRing(QPainter& p, const QRectF& ring, bool natural)
{
    p.setBrush(Qt::NoBrush);
    p.setPen(QPen(natural ? Theme::kGold : QColor(0xd0, 0xd6, 0xdd), 2.2));
    p.drawRoundedRect(ring, 6, 6);
}

void CanastaView::paintMeldBadge(QPainter& p, const ca::Meld& m, const QPointF& topCentre,
                                bool canasta)
{
    // Shared by the meld row and the canasta stack, because the badge is what
    // NAMES a meld at this size -- the card art draws the corner index and
    // nothing else below CardArt::kFaceMinWidth, so a stack of sevens and a
    // stack of eights are the same picture. Two copies of it would be two
    // answers to "what is this pile".
    const double scale = kMeldScale;
    const double bh = meldBadgeHeight();
    // A meld of threes is always black threes, clubs and spades mixed, so one
    // spade names the rank rather than saying the suit of every card in it.
    const QString name = m.rank == 3 ? QStringLiteral("3♠") : rankLabel(m.rank);
    // The wild count rides on the badge because a squared or stacked meld
    // shows only slivers, and "is there a joker in there?" is the question it
    // has to answer at a glance.
    const int wilds = m.wilds();
    const QString label = wilds > 0
        ? QStringLiteral("%1 ×%2 ★%3").arg(name).arg(m.size()).arg(wilds)
        : QStringLiteral("%1 ×%2").arg(name).arg(m.size());

    QFont bf = p.font();
    bf.setPixelSize(std::max(9, int(bh * 0.72)));
    bf.setBold(true);
    const double bw = std::max(cardWidth() * scale * 1.20,
                               QFontMetricsF(bf).horizontalAdvance(label) + bh * 0.9);

    const QRectF badge(topCentre.x() - bw * 0.5, topCentre.y(), bw, bh);
    QPainterPath plate;
    plate.addRoundedRect(badge, bh * 0.4, bh * 0.4);
    p.fillPath(plate, kPanel);

    p.setFont(bf);
    p.setPen(canasta ? Theme::kGold : kInkDim);
    p.drawText(badge, Qt::AlignCenter, label);
}

void CanastaView::paintMelds(QPainter& p)
{
    const double scale = kMeldScale;

    for (int team = 0; team < ca::kTeams; ++team) {
        const ca::Team& t = m_engine.team(team);
        const std::vector<int> ranks = meldOrder(team);

        for (std::size_t s = 0; s < ranks.size(); ++s) {
            const ca::Meld* m = t.meldOfRank(ranks[s]);
            if (m == nullptr)
                continue;

            const bool canasta = m->isCanasta(m_engine.rules());
            // A canasta gets a ring, round the whole column of cards.
            if (canasta) {
                const QPointF top = meldCardCentre(team, int(s), 0);
                const QPointF bottom = meldCardCentre(team, int(s), m->size() - 1);
                QRectF ring(top.x() - cardWidth() * scale * 0.62, top.y() - cardHeight() * scale * 0.62,
                            cardWidth() * scale * 1.24,
                            (bottom.y() - top.y()) + cardHeight() * scale * 1.24);
                paintCanastaRing(p, ring, m->isNatural(m_engine.rules()));
            }

            const bool lit = team == 0 && m_hoverMeld == ranks[s];
            for (int i = 0; i < m->size(); ++i) {
                const Card& c = m->cards[std::size_t(i)];
                if (suppressed(Dest::Meld, team, ranks[s], c))
                    continue;
                paintCard(p, c, meldCardCentre(team, int(s), i), 0.0, true, scale);
            }

            // At this size the shared card art draws the corner index only, so
            // a stack of sevens and a stack of eights look alike from across
            // the table. The badge is what actually names the meld.
            const QPointF last = meldCardCentre(team, int(s), m->size() - 1);
            paintMeldBadge(p, *m, QPointF(last.x(), last.y() + cardHeight() * scale * 0.5 + 3.0),
                           canasta);
            if (lit) {
                const QPointF centre = meldCardCentre(team, int(s), 0);
                const double w = cardWidth() * scale;
                const double h = cardHeight() * scale;
                CardArt::paintHighlight(p, QRectF(centre.x() - w * 0.5, centre.y() - h * 0.5, w, h),
                                        Theme::kGold);
            }
        }

        // Red threes, off to the right where they cannot be mistaken for melds.
        const QRectF band = bandFor(team);
        for (std::size_t i = 0; i < t.redThrees.size(); ++i) {
            const QPointF centre(band.right() - cardWidth() * scale * 0.7,
                                 band.top() + cardHeight() * scale * 0.5
                                     + cardHeight() * scale * 0.26 * double(i));
            paintCard(p, t.redThrees[i], centre, 0.0, true, scale);
        }
    }
}

void CanastaView::paintCanastaStack(QPainter& p, int team)
{
    const std::vector<int> stack = canastaOrder(team);
    if (stack.empty())
        return;

    const ca::Team& t = m_engine.team(team);
    const int count = int(stack.size());
    // Oldest first, so each new canasta covers the one it was laid on -- which
    // is the order they went down in, and the order the eye expects.
    for (int i = 0; i < count; ++i) {
        const int rank = stack[std::size_t(i)];
        const ca::Meld* m = t.meldOfRank(rank);
        if (m == nullptr)
            continue;

        const QRectF box = canastaStackRect(team, i, count);
        const Card top = canastaTopCard(*m, m_engine.rules());
        // The CARD may be in the air -- a card is never drawn in two places --
        // but the canasta it belongs to has not moved. Skipping the ring and
        // the badge along with it made a whole finished canasta blink out of
        // the stack while one card flew to it, and the stack is how the owner
        // reads what has been finished. The meld row beside this suppresses
        // per card and keeps its ring; this now matches it. GHUB-0153.
        if (!suppressed(Dest::Meld, team, rank, top)) {
            // Squared up: one card shows, and its colour says natural or mixed.
            paintCard(p, top, box.center(), (i % 2 == 0) ? 90.0 : 0.0, true, kMeldScale);
        }

        // The ring the meld row gives a canasta, kept: at this size the top
        // card's colour is a small signal, and the owner reads slowly.
        const double pad = stackRingPad();
        paintCanastaRing(p, box.adjusted(-pad, -pad, pad, pad), m->isNatural(m_engine.rules()));

        paintMeldBadge(p, *m, QPointF(box.center().x(), box.bottom() + pad + 3.0), true);

        if (team == 0 && m_hoverMeld == rank)
            CardArt::paintHighlight(p, box, Theme::kGold);
    }
}

void CanastaView::paintOpponents(QPainter& p)
{
    QFont f = p.font();
    f.setPixelSize(std::max(10, int(cardWidth() * 0.24)));
    f.setBold(true);

    for (int seat = 1; seat < ca::kSeats; ++seat) {
        const std::vector<Card>& h = m_engine.hand(seat);
        const int n = int(h.size());
        for (int i = 0; i < n; ++i) {
            if (suppressed(Dest::Hand, seat, 0, h[std::size_t(i)]))
                continue;
            paintCard(p, h[std::size_t(i)], opponentCentre(seat, i, n),
                      opponentAngle(seat, i, n), false, 0.8);
        }

        // A small plate, placed clear of the cards: below the top seat, and
        // inboard of the two side seats, where the fan cannot reach it.
        const QPointF a = seatAnchor(seat);
        const double bw = cardWidth() * 1.7;
        const double bh = cardWidth() * 0.46;
        QPointF at;
        if (seat == 2)
            // Beside the fan, not under it: under it is the opponents' meld
            // band, and the plate landed on top of their melds.
            at = { a.x() + tableRect().width() * 0.23 + bw * 0.5, a.y() };
        else if (seat == 1)
            at = { a.x() + cardHeight() * 0.60 + bw * 0.5, a.y() };
        else
            at = { a.x() - cardHeight() * 0.60 - bw * 0.5, a.y() };

        const QRectF box(at.x() - bw * 0.5, at.y() - bh * 0.5, bw, bh);
        QPainterPath plate;
        plate.addRoundedRect(box, bh * 0.35, bh * 0.35);
        p.fillPath(plate, kPanel);
        const bool active = m_engine.currentSeat() == seat;
        p.setBrush(Qt::NoBrush);
        QColor edge = Theme::kGold;
        edge.setAlpha(active ? 170 : 60);
        p.setPen(QPen(edge, 1.1));
        p.drawPath(plate);

        p.setFont(f);
        p.setPen(active ? Theme::kGold : kInkDim);
        p.drawText(box, Qt::AlignCenter, QStringLiteral("%1  %2").arg(seatName(seat)).arg(n));
    }
}

void CanastaView::paintCentre(QPainter& p)
{
    const QPointF stock = stockCentre();
    const QPointF pile = pileCentre();
    const double cw = cardWidth();
    const double ch = cardHeight();

    // Stock: a squared-up block with a few edges showing, and the two packs
    // mixed the way they are on a real table.
    const int depth = std::min(6, std::max(0, m_engine.stockCount()));
    if (depth == 0) {
        CardArt::paintSlot(p, QRectF(stock.x() - cw * 0.5, stock.y() - ch * 0.5, cw, ch));
    } else {
        for (int i = depth - 1; i >= 0; --i) {
            Card back;
            // The stock's own order is hidden from the view on purpose, so the
            // backs alternate rather than claiming to know which pack is where.
            back.deck = i % 2;
            paintCard(p, back, QPointF(stock.x() - i * 0.9, stock.y() - i * 0.9), 0.0, false);
        }
    }
    // The stock count, whether the pile is frozen and what was just thrown are
    // all one strip below the row — see paintCentreStrip.

    // Discard pile: squared up, so only the top card shows. A frozen pile keeps
    // the wild card that froze it turned sideways underneath, as at a table.
    const std::vector<Card>& cards = m_engine.pile();
    if (cards.empty()) {
        CardArt::paintSlot(p, QRectF(pile.x() - cw * 0.5, pile.y() - ch * 0.5, cw, ch));
    } else {
        // Deepest first, so a card thrown later covers the one it landed on.
        // The card that froze the pile is turned sideways AT ITS OWN DEPTH and
        // drawn once: found by a reverse search and painted just under the top
        // card, it appeared twice over whenever the freezing throw was the most
        // recent one, and climbed back over every discard after that
        // (GHUB-0094).
        const int last = int(cards.size()) - 1;
        const int frozen = m_engine.freezeCardIndex();
        const int deepest = std::min(5, last);
        // The pack stays frozen until somebody takes it, so the T has to
        // outlast the handful of discards the pile draws. One buried deeper
        // than that is laid at the deepest position still drawn, before the
        // loop, so the pile's own cards cover its middle and only its arm
        // shows -- the mark stays on the table for as long as the freeze does
        // (GHUB-0172).
        if (frozen >= 0 && frozen < last - deepest) {
            const QPointF at(pile.x() + deepest * 1.1, pile.y() + deepest * 1.1);
            paintCard(p, cards[std::size_t(frozen)], freezeCardCentre(at), 90.0, true);
        }
        for (int layer = deepest; layer >= 0; --layer) {
            const int index = last - layer;
            const Card& c = cards[std::size_t(index)];
            // Only the top card can be in the air, and while it is, the pile
            // shows what is under it rather than a card in two places.
            if (layer == 0 && suppressed(Dest::Pile, 0, 0, c))
                continue;
            const QPointF at(pile.x() + layer * 1.1, pile.y() + layer * 1.1);
            if (index == frozen) {
                paintCard(p, c, freezeCardCentre(at), 90.0, true);
            } else if (layer == 0) {
                paintCard(p, c, at, 0.0, true);
            } else {
                const QRectF r(at.x() - cw * 0.5, at.y() - ch * 0.5, cw, ch);
                QPainterPath path;
                path.addRoundedRect(r, cw * 0.075, cw * 0.075);
                p.fillPath(path, QColor(0xe8, 0xe3, 0xd8));
                p.setBrush(Qt::NoBrush);
                p.setPen(QPen(QColor(0, 0, 0, 50), 1));
                p.drawPath(path);
            }
        }
    }

    // Gold ring when the pile is yours for the taking.
    if (m_showHints && m_engine.currentSeat() == 0
        && m_engine.phase() == ca::Engine::Phase::Draw && m_engine.canTakePileAtAll()) {
        CardArt::paintHighlight(p, QRectF(pile.x() - cw * 0.54, pile.y() - ch * 0.54, cw * 1.08,
                                          ch * 1.08),
                                Theme::kGold);
    }

}

QFont CanastaView::messageFont() const
{
    QFont f = font();
    // A shade larger than the centre strip: this is the one sentence on the
    // table that has to be read rather than glanced at.
    f.setPixelSize(std::max(14, int(cardWidth() * 0.30)));
    f.setBold(true);
    return f;
}

QRectF CanastaView::messageRect() const
{
    if (m_message.isEmpty())
        return {};

    const QRectF r = tableRect();
    const QFontMetricsF fm(messageFont());
    const double pad = fm.horizontalAdvance(QLatin1Char('0')) * 1.4;
    // Wrapped, never elided. The half of a refusal that says what to do
    // instead is at the END of the sentence — "you need two matching cards
    // from your hand" — so a cut-short explanation is worse than none.
    const QRectF text = fm.boundingRect(QRectF(0, 0, r.width() * 0.86 - pad * 2.0, r.height()),
                                        Qt::TextWordWrap | Qt::AlignCenter, m_message);
    const double w = text.width() + pad * 2.0;
    const double h = text.height() + pad;

    // Directly above your hand, which is where you were already looking when
    // the click did nothing — and above the Lay down button when that is
    // showing, since the message is usually the reason the button refused.
    const QRectF button = layDownButton();
    const double handTop = handCentre(0, 1, true).y() - cardHeight() * 0.5;
    const double bottom = (button.isNull() ? handTop : button.top()) - cardHeight() * 0.09;
    return QRectF(r.center().x() - w * 0.5, bottom - h, w, h);
}

void CanastaView::paintMessagePanel(QPainter& p)
{
    const QRectF plate = messageRect();
    if (plate.isNull())
        return;

    QPainterPath path;
    const double radius = std::min(plate.height() * 0.3, 18.0);
    path.addRoundedRect(plate, radius, radius);
    p.fillPath(path, kPanel);
    // drawPath fills with the current brush as well as stroking it, and the
    // plate is already filled.
    p.setBrush(Qt::NoBrush);
    p.setPen(QPen(kAlert, 1.6));
    p.drawPath(path);

    p.setFont(messageFont());
    p.setPen(kAlert);
    p.drawText(plate, Qt::TextWordWrap | Qt::AlignCenter, m_message);
}

// One strip under the centre row carrying everything about it in words: how
// much stock is left, whether the pile is frozen, and what was just thrown and
// by whom. The last of those is the point — three computer seats play faster
// than a card can be picked out, so the name of it stays on screen until the
// next card replaces it.
void CanastaView::paintCentreStrip(QPainter& p)
{
    const double cw = cardWidth();
    const int thrownBy = m_engine.pileThrownBy(int(m_engine.pile().size()) - 1);

    struct Part {
        QString text;
        QColor colour;
    };
    std::vector<Part> parts;
    parts.push_back({ tr("stock %1").arg(m_engine.stockCount()), kInkDim });
    if (m_engine.pileFrozen())
        parts.push_back({ tr("FROZEN"), QColor(0x9a, 0xd8, 0xf0) });
    // While the first round holds, nothing laid down and nothing taken — so the
    // throw is safe, which is worth saying rather than leaving to be counted
    // off the turn order. The wording splits on whether the seat that plays
    // next is still inside the round: on the last seat of the round the pile
    // comes alive again on the very next turn, and that is exactly the moment
    // the rule stops protecting you.
    if (!m_engine.meldingAllowed())
        parts.push_back({ m_engine.discardCannotBeTaken()
                              ? tr("FIRST ROUND — your throw is safe")
                              : tr("FIRST ROUND ENDS — the next seat can take"),
                          m_engine.discardCannotBeTaken() ? QColor(0x9f, 0xd8, 0xa8)
                                                          : kAlert });
    if (thrownBy >= 0) {
        const Card& thrown = m_engine.pile().back();
        parts.push_back({ tr("%1 threw").arg(seatName(thrownBy)), kInkDim });
        // Suit colours as they are on the card, but lifted off the dark plate:
        // black ink on claret cannot be read at all.
        parts.push_back({ isJoker(thrown)
                              ? tr("Joker")
                              : QStringLiteral("%1 %2").arg(rankLabel(thrown.rank),
                                                            suitSymbol(thrown.suit)),
                          isRed(thrown) ? QColor(0xff, 0x92, 0x92)
                                              : QColor(0xf4, 0xea, 0xdd) });
    }

    QFont f = p.font();
    f.setPixelSize(std::max(12, int(cw * 0.28)));
    f.setBold(true);
    const QFontMetricsF fm(f);
    const double gap = fm.horizontalAdvance(QLatin1Char('0')) * 1.6;
    const double pad = gap;

    double text = 0.0;
    for (const Part& part : parts)
        text += fm.horizontalAdvance(part.text);
    text += gap * double(parts.size() - 1);

    const double h = fm.height() * 1.35;
    // Between the centre row and your meld band, in a lane kept clear for it.
    // It used to sit ON the band, which hid the top cards of the first meld —
    // exactly the cards that say whether the meld holds a wild.
    const double top = std::min(pileCentre().y() + cardHeight() * 0.54,
                                bandFor(0).top() - h - cardHeight() * 0.06);
    const QRectF plate(tableRect().center().x() - (text + pad * 2.0) * 0.5, top,
                       text + pad * 2.0, h);

    QPainterPath path;
    path.addRoundedRect(plate, h * 0.32, h * 0.32);
    p.fillPath(path, kPanel);
    p.setBrush(Qt::NoBrush);
    QColor edge = Theme::kGold;
    edge.setAlpha(thrownBy >= 0 ? 130 : 60);
    p.setPen(QPen(edge, 1.2));
    p.drawPath(path);

    p.setFont(f);
    double x = plate.left() + pad;
    for (const Part& part : parts) {
        const double w = fm.horizontalAdvance(part.text);
        p.setPen(part.colour);
        p.drawText(QRectF(x, plate.top(), w, h), Qt::AlignCenter, part.text);
        x += w + gap;
    }
}

void CanastaView::paintHand(QPainter& p)
{
    const std::vector<Card>& h = m_engine.hand(0);
    const int n = int(h.size());
    std::vector<int> meldable;
    if (m_showHints)
        meldable = m_engine.meldableRanks(0);

    for (int i = 0; i < n; ++i) {
        const Card& c = h[std::size_t(i)];
        if (suppressed(Dest::Hand, 0, 0, c))
            continue;

        const bool picked = isSelected(i);
        // A card being dragged is drawn under the cursor instead, never in
        // both places at once.
        if (m_dragging && picked)
            continue;
        const QPointF centre = handCentre(i, n, picked || i == m_hover);
        const double angle = handAngle(i, n);
        paintCard(p, c, centre, angle, true);

        const bool useful = std::find(meldable.begin(), meldable.end(), c.rank) != meldable.end();
        if (!picked && !useful)
            continue;

        p.save();
        p.translate(centre);
        p.rotate(angle);
        const QRectF r(-cardWidth() * 0.5, -cardHeight() * 0.5, cardWidth(), cardHeight());
        CardArt::paintHighlight(p, r, picked ? Theme::kGold : QColor(0x8f, 0xd0, 0xa8));
        p.restore();
    }
}

// The button that lays your picked cards down. It lives on the felt rather
// than in the toolbar because that is where your hand and your eyes are.
void CanastaView::paintLayDown(QPainter& p)
{
    const QRectF r = layDownButton();
    if (r.isEmpty() || m_dragging)
        return;

    // Built from the table's own materials — the dark plate and gold edge the
    // score panels and seat labels use — rather than from a window widget.
    const bool legal = m_engine.canMeldCards(selectedCards(), -1);

    QPainterPath path;
    path.addRoundedRect(r, r.height() * 0.30, r.height() * 0.30);
    Theme::paintDropShadow(p, r, r.height() * 0.30, 5);
    p.fillPath(path, kPanel);
    p.setBrush(Qt::NoBrush);
    QColor edge = legal ? Theme::kGold : QColor(0x8a, 0x6e, 0x48);
    if (m_overButton)
        edge = edge.lighter(125);
    p.setPen(QPen(edge, m_overButton ? 3.0 : 2.0));
    p.drawPath(path);

    QFont f = p.font();
    f.setPixelSize(std::max(15, int(r.height() * 0.46)));
    f.setBold(true);
    p.setFont(f);
    p.setPen(legal ? Theme::kGold : kInkDim);
    p.drawText(r, Qt::AlignCenter,
               m_selected.size() == 1 ? tr("Lay it down")
                                      : tr("Lay down %1").arg(m_selected.size()));
}

// The cards under the cursor while they are being dragged, fanned the way they
// sit in your hand.
void CanastaView::paintDrag(QPainter& p)
{
    if (!m_dragging)
        return;

    const std::vector<Card> cards = selectedCards();
    const int n = int(cards.size());
    const double step = cardWidth() * 0.42;
    const double left = m_dragPos.x() - step * (n - 1) * 0.5;
    for (int i = 0; i < n; ++i)
        paintCard(p, cards[std::size_t(i)], QPointF(left + step * i, m_dragPos.y()), 0.0, true);
}

void CanastaView::paintFlights(QPainter& p)
{
    for (const Flight& f : m_flights) {
        if (f.delay > 0.0)
            continue;
        // Ease in and out, so a card leaves and lands softly.
        const double t = f.progress * f.progress * (3.0 - 2.0 * f.progress);
        const QPointF at = f.from + (f.to - f.from) * t;
        const double angle = f.fromAngle + (f.toAngle - f.fromAngle) * t;
        // A lift off the table on the way, which reads as depth.
        const double hop = std::sin(t * std::numbers::pi) * cardHeight() * 0.10;
        const bool faceUp = f.flips ? t > 0.45 : f.faceUp;
        paintCard(p, f.card, QPointF(at.x(), at.y() - hop), angle, faceUp);
    }
}

void CanastaView::paintScores(QPainter& p)
{
    const QRectF table = tableRect();
    // Wider than it needs to be for the score alone: the plate now carries the
    // team's opening requirement on the title row, and at the old 150 the two
    // strings met in the middle at the smallest window. The pair still leaves
    // the centre of the table clear — 2 x 178 against a 688-wide table at the
    // minimum size.
    const double w = std::max(178.0, table.width() * 0.235);
    // The height is what the type is sized from, and it used to come off the
    // table's height while the width came off the table's width. On a window
    // taller than it is wide that gave a narrow plate carrying very large
    // type, and the team's name and its opening requirement -- which share a
    // row -- met in the middle. Capped against the plate's own width now, the
    // dimension those strings actually have to fit across. The cap does not
    // bite at either shape this file already documents. GHUB-0153.
    const double h = std::clamp(table.height() * 0.095, 52.0, w * 0.31);

    struct Plate {
        QString title;
        int score;
        int hand;
        bool ours;
        QString opening;
    };
    // What each side still has to put down to open. It is set per team when the
    // hand is dealt and rises with that team's score, so the two are routinely
    // different numbers — which is why showing only your own said less than it
    // looked like it did. Spelled out on the plate that names the team rather
    // than abbreviated: reading it should not need the rule book.
    const auto opening = [this](int t) {
        return m_engine.team(t).opened ? tr("opened")
                                       : tr("needs %1").arg(m_engine.openRequirement(t));
    };
    const Plate plates[2] = {
        { tr("You & North"), m_engine.team(0).score, m_engine.team(0).handScore, true,
          opening(0) },
        { tr("West & East"), m_engine.team(1).score, m_engine.team(1).handScore, false,
          opening(1) },
    };

    // Sized off the plate's HEIGHT in pixels, not its width in points: point
    // sizes scaled from the width overflowed the plate and clipped the title.
    QFont title = p.font();
    // Said rather than inherited. p.font() carries whatever the last painter
    // set, and several of them set bold -- so this row was bold or not
    // depending on paint order, which is not a decision anybody made.
    title.setBold(false);
    title.setPixelSize(std::max(10, int(h * 0.26)));
    QFont big = p.font();
    big.setPixelSize(std::max(16, int(h * 0.44)));
    big.setBold(true);

    for (int i = 0; i < 2; ++i) {
        const QRectF r(i == 0 ? table.left() + 10 : table.right() - w - 10, table.top() + 8, w, h);
        QPainterPath path;
        path.addRoundedRect(r, 8, 8);
        p.fillPath(path, kPanel);
        QColor edge = Theme::kGold;
        edge.setAlpha(plates[i].ours ? 150 : 80);
        p.setBrush(Qt::NoBrush);
        p.setPen(QPen(edge, 1.2));
        p.drawPath(path);

        p.setFont(title);
        p.setPen(kInkDim);
        p.drawText(r.adjusted(10, 5, -10, 0), Qt::AlignLeft | Qt::AlignTop, plates[i].title);
        // Opposite the team's name, so the number is read as belonging to that
        // side. Lit gold while the side still owes it and dimmed once it is
        // paid, because "opened" is a settled fact and the number is the one
        // that is still being played against.
        p.setPen(m_engine.team(i).opened ? kInkDim : Theme::kGold);
        p.drawText(r.adjusted(10, 5, -10, 0), Qt::AlignRight | Qt::AlignTop, plates[i].opening);
        p.setFont(big);
        p.setPen(kInk);
        p.drawText(r.adjusted(10, 0, -10, -4), Qt::AlignLeft | Qt::AlignBottom,
                   QString::number(plates[i].score));

        if (m_engine.handNumber() > 1 || m_engine.phase() == ca::Engine::Phase::HandOver) {
            p.setFont(title);
            p.setPen(plates[i].hand >= 0 ? QColor(0x9f, 0xd8, 0xa8) : QColor(0xe2, 0x9b, 0x9b));
            p.drawText(r.adjusted(0, 0, -10, -4), Qt::AlignRight | Qt::AlignBottom,
                       tr("%1%2 last hand")
                           .arg(plates[i].hand >= 0 ? QStringLiteral("+") : QString())
                           .arg(plates[i].hand));
        }
    }

    // Canasta flourish.
    if (m_celebrate > 0.0) {
        const double k = m_celebrate / kFlourish;
        const QRectF band(table.left(), table.center().y() - table.height() * 0.10, table.width(),
                          table.height() * 0.12);
        QFont f = p.font();
        // Pixels, from the band this is drawn into. It was the one string on
        // this table sized in POINTS, and from the table's WIDTH -- so what
        // decided whether the word fitted its band was the screen's
        // point-to-pixel ratio, which is not this code's to know and is not
        // what the band is measured in. drawText() clips to its rect, so the
        // failure was the word losing its top and bottom. TextDontClip is the
        // same belt the pencil marks wear, for the residue between ink and
        // line box. GHUB-0153.
        f.setPixelSize(std::max(20, int(band.height() * 0.72)));
        f.setBold(true);
        p.setFont(f);
        QColor c = Theme::kGold;
        c.setAlpha(int(235 * std::min(1.0, k * 1.6)));
        p.setPen(c);
        p.drawText(band, Qt::AlignCenter | Qt::TextDontClip, tr("CANASTA!"));
    }
}

void CanastaView::paintSummary(QPainter& p)
{
    if (!m_awaitingContinue)
        return;

    const QRectF table = tableRect();
    const bool over = m_engine.phase() == ca::Engine::Phase::GameOver;
    const ca::Team& us = m_engine.team(0);
    const ca::Team& them = m_engine.team(1);

    // Sized off the table, not off the panel, because the panel is then sized
    // off the text. A fixed panel clipped the second team's line.
    QFont heading = p.font();
    heading.setPixelSize(std::max(20, int(table.height() * 0.046)));
    heading.setBold(true);
    QFont body = p.font();
    // Said, not inherited -- the heading above is the bold one, and this took
    // whatever the last painter happened to leave on p. GHUB-0153.
    body.setBold(false);
    body.setPixelSize(std::max(14, int(table.height() * 0.029)));

    QString title;
    if (over)
        title = m_engine.winner() == ca::Engine::kDraw ? tr("A draw")
            : m_engine.winner() == 0                    ? tr("You win!")
                                                        : tr("They win");
    else
        title = tr("Hand %1").arg(m_engine.handNumber());

    // Two whole sentences rather than ", concealed" spliced into one.
    const QString out = m_engine.wentOutSeat() >= 0
        ? (m_engine.wasConcealed() ? tr("%1 went out, concealed.") : tr("%1 went out."))
              .arg(seatName(m_engine.wentOutSeat()))
        : m_engine.rules().deadHandIfNobodyGoesOut
            // Two zeroes with nothing said reads as the game having lost the
            // score rather than having voided the hand on purpose.
            ? tr("The stock ran out — nobody went out, so the hand is dead.")
            : tr("The stock ran out.");
    QString prompt = over ? tr("Click for a new game.") : tr("Click to deal the next hand.");
    const QString bestKey = Scores::canastaBestScore();
    if (over && Scores::instance().has(bestKey))
        prompt = tr("Best winning score: %1.\n\n%2")
                     .arg(Scores::instance().best(bestKey))
                     .arg(prompt);
    const QString lines = tr("%1\n\nYou & North   %2%3     →  %4\n"
                             "West & East   %5%6     →  %7\n\n%8")
                              .arg(out)
                              .arg(us.handScore >= 0 ? QStringLiteral("+") : QString())
                              .arg(us.handScore)
                              .arg(us.score)
                              .arg(them.handScore >= 0 ? QStringLiteral("+") : QString())
                              .arg(them.handScore)
                              .arg(them.score)
                              .arg(prompt);

    // Measure first, then draw a panel that fits. The text is what decides the
    // size; the table only caps it.
    const QFontMetricsF hm(heading);
    const QFontMetricsF bm(body);
    const double pad = std::max(16.0, table.width() * 0.025);
    const QRectF measured = bm.boundingRect(QRectF(0, 0, table.width() * 0.86, table.height()),
                                            Qt::AlignHCenter | Qt::AlignTop, lines);
    const double w = std::clamp(std::max(measured.width(), hm.horizontalAdvance(title)) + pad * 2.0,
                                table.width() * 0.42, table.width() * 0.92);
    const double h = hm.height() + measured.height() + pad * 2.4;
    const QRectF panel(table.center().x() - w * 0.5, table.center().y() - h * 0.5, w, h);

    QPainterPath path;
    path.addRoundedRect(panel, 14, 14);
    Theme::paintDropShadow(p, panel, 14, 6);
    p.fillPath(path, kPanel);
    p.setBrush(Qt::NoBrush);
    p.setPen(QPen(Theme::kGold, 1.6));
    p.drawPath(path);

    p.setFont(heading);
    p.setPen(kInk);
    p.drawText(QRectF(panel.left(), panel.top() + pad * 0.7, panel.width(), hm.height()),
               Qt::AlignHCenter | Qt::AlignTop, title);

    p.setFont(body);
    p.setPen(kInkDim);
    p.drawText(QRectF(panel.left() + pad, panel.top() + pad * 0.7 + hm.height() + pad * 0.5,
                      panel.width() - pad * 2.0, measured.height() + pad),
               Qt::AlignHCenter | Qt::AlignTop, lines);
}

// How to play (GHUB-0016). Written for this collection, from the rules as the
// engine plays them: the numbers are Rules::classic() and openRequirementFor(),
// the pile is validateTake() and discard(), going out is keepsADiscard(), the
// scoring is handScoreFor() and scoreHand(), and the House list is the defaults
// loadHouse() gives a profile that has never edited them. The controls are
// mousePressEvent(), mouseReleaseEvent(), keyPressEvent() and buildActions().
//
// The House section describes the House set as it comes. The player can edit
// it, which is why the text sends them to Rules in force for the set on the
// table rather than promising that this list is it.
QString CanastaView::rulesText() const
{
    // The target scores come from kTargets, so a new one reaches this page
    // with the toolbar (GHUB-0413): "1000, 2000, 3000 or 5000".
    QStringList targets;
    for (std::size_t i = 0; i + 1 < kTargets.size(); ++i)
        targets << QString::number(kTargets[i]);
    const QString targetList = tr("%1 or %2").arg(targets.join(tr(", ")),
                                                  QString::number(kTargets.back()));
    return tr(
        "<h3>The aim</h3>"
        "<p>Canasta is played by two teams of two. You and your computer partner, "
        "North, play against two computer opponents, West and East. "
        "Your team scores by laying down sets of cards. "
        "The first team to reach the target score wins.</p>"

        "<h3>Words used here</h3>"
        "<ul>"
        "<li><b>Meld</b>: a set of three or more cards of the same rank, "
        "laid face up on the table. It belongs to your team, "
        "so you and your partner both add to it.</li>"
        "<li><b>Wild cards</b>: the jokers and the twos. "
        "A wild card can stand in for a card of any rank in a meld. "
        "The game's messages call any wild card a joker.</li>"
        "<li><b>Natural card</b>: any card that is not wild.</li>"
        "<li><b>Canasta</b>: a meld of seven or more cards.</li>"
        "<li><b>The stock</b>: the face-down cards you draw from.</li>"
        "<li><b>The pile</b>: the face-up discard pile beside the stock. "
        "The game's messages call it the pack.</li>"
        "<li><b>Opening</b>: your team's first lay-down in a hand.</li>"
        "<li><b>Frozen</b>: a pile that is harder to take. This is explained below.</li>"
        "<li><b>Going out</b>: getting rid of your last card, which ends the hand.</li>"
        "</ul>"

        "<h3>How it plays: Classic rules</h3>"
        "<p>Classic is the standard set. The House set is described after it.</p>"

        "<p><b>The cards.</b> Two full packs are shuffled together with four jokers. "
        "Each player is dealt 11 cards. One card is turned face up to start the pile. "
        "The deal moves round one seat each hand.</p>"

        "<p><b>Your turn.</b> First, draw one card from the stock, or take the whole pile. "
        "Then lay down any melds you want. "
        "Last, throw one card onto the pile. That ends your turn.</p>"

        "<p><b>Melds.</b></p>"
        "<ul>"
        "<li>A meld needs at least three cards of one rank.</li>"
        "<li>It must hold at least two natural cards.</li>"
        "<li>It may hold no more than three wild cards.</li>"
        "<li>A meld of wild cards alone is not allowed.</li>"
        "<li>Once a meld is down, either partner may add to it, "
        "with natural cards of its rank or with wild cards.</li>"
        "</ul>"

        "<p><b>Opening.</b> Your team's first lay-down in each hand must be worth "
        "enough points, all in one go. How much depends on your team's score "
        "when the hand was dealt:</p>"
        "<ul>"
        "<li>Below zero: 15 points.</li>"
        "<li>From zero to just under 1500: 50 points.</li>"
        "<li>From 1500 to just under 3000: 90 points.</li>"
        "<li>3000 or more: 120 points.</li>"
        "</ul>"

        "<p><b>What the cards are worth.</b></p>"
        "<ul>"
        "<li>A joker: 50.</li>"
        "<li>A two, or an ace: 20.</li>"
        "<li>Eight up to king: 10.</li>"
        "<li>Four up to seven: 5.</li>"
        "<li>A black three: 5.</li>"
        "</ul>"

        "<p><b>Red threes.</b> A red three is never held. "
        "When you are dealt one or draw one, it goes straight onto the table "
        "in front of your team, and you get another card in its place. "
        "Each red three is worth 100. All four to one team are worth 800. "
        "But if your team has laid nothing down when the hand ends, "
        "its red threes count against it.</p>"

        "<p><b>Black threes.</b> A black three on top of the pile stops anyone taking it, "
        "so it is a safe card to throw. "
        "Lay down three or four black threes together, with no wild card, "
        "only when that lay-down empties your hand.</p>"

        "<p><b>Canastas.</b> A canasta with no wild card in it is a natural canasta, "
        "and earns a bonus of 500. "
        "A canasta with any wild card in it is a mixed canasta, and earns 300. "
        "A canasta stays open, and you can keep adding cards to it.</p>"

        "<p><b>Taking the pile.</b> You may take the pile instead of drawing. "
        "You must use its top card in a meld at once, "
        "and the rest of the pile goes into your hand.</p>"
        "<ul>"
        "<li>You can never take the pile when its top card is a wild card "
        "or a black three.</li>"
        "<li>Normally you can take it with two natural cards from your hand "
        "that match the top card. "
        "One matching card and one wild card will also do. "
        "So will a meld your team already has of that rank.</li>"
        "<li>When the pile is frozen, only two matching natural cards from your hand "
        "will take it.</li>"
        "<li>The pile freezes when someone throws a wild card onto it. "
        "It also starts frozen when the first card turned up is a wild card "
        "or a red three.</li>"
        "<li>Until your team has opened, the pile counts as frozen for your team.</li>"
        "<li>Taking the pile unfreezes it.</li>"
        "<li>If you open by taking the pile, the top card and the cards you meld with it "
        "count towards your opening points.</li>"
        "</ul>"

        "<p><b>Going out.</b> You go out by getting rid of your last card, "
        "either by laying it down or by throwing it away.</p>"
        "<ul>"
        "<li>Your team needs at least one canasta before you may go out.</li>"
        "<li>Until then, you must keep at least two cards after laying down, "
        "so that you still have one to throw.</li>"
        "<li>Going out earns your team 100.</li>"
        "<li>If you go out in a single turn, having laid nothing down earlier in the hand, "
        "that is going out concealed. It earns 200 instead of 100.</li>"
        "</ul>"

        "<p><b>When the stock runs out.</b> Play carries on only while the player "
        "whose turn it is can take the pile. "
        "When they cannot, the hand ends there.</p>"

        "<p><b>Scoring a hand.</b> Each team adds up the cards in its melds, "
        "its canasta bonuses, its red threes, and any bonus for going out. "
        "Then it takes away the value of every card left in both partners' hands.</p>"

        "<p><b>Winning.</b> The game is played to %2 unless you choose another target. "
        "When a hand ends with either team at the target or above, "
        "the team with the higher score wins. "
        "If the two scores are exactly equal, another hand is played.</p>"

        "<h3>What House rules change</h3>"
        "<p>House is the family's own way of playing. "
        "As it comes, it differs from Classic in these ways:</p>"
        "<ul>"
        "<li>Nobody may lay anything down, or take the pile, in the first round. "
        "Every player first has one turn of just drawing and throwing.</li>"
        "<li>The hand must end with a thrown card. "
        "You may not go out by laying down your last cards, "
        "unless you finish by laying down all four black threes together.</li>"
        "<li>A team with no canasta when the hand ends catches a minus: "
        "its melds and its red threes count against it instead of for it.</li>"
        "<li>Going out concealed earns no extra. It is worth the same as any going out.</li>"
        "<li>If the stock runs out and nobody has gone out, the hand is void. "
        "Neither team scores anything for it.</li>"
        "<li>If both teams reach the target in the same hand, the game is a draw, "
        "whatever the two scores are.</li>"
        "<li>The card that freezes the pile is laid crosswise, making a T shape.</li>"
        "<li>A finished canasta is squared up and stacked on the team's red threes.</li>"
        "</ul>"
        "<p>You can change the House set with the House rules button. "
        "The Rules in force button lists every way the rules on the table "
        "differ from Classic.</p>"

        "<h3>Controls: mouse</h3>"
        "<ul>"
        "<li>Click a card in your hand to pick it up. Click it again to put it back.</li>"
        "<li>To draw, click the stock.</li>"
        "<li>To take the pile, pick up the cards you will use with its top card, "
        "then click the pile.</li>"
        "<li>To lay down a new meld, pick up its cards, "
        "then click the Lay down button that appears above your hand.</li>"
        "<li>To add to a meld already on the table, pick up the cards, "
        "then click that meld. This is how you choose where a wild card goes.</li>"
        "<li>To throw a card away, pick up one card and click the pile, "
        "or press the Discard button.</li>"
        "<li>You can also drag cards: onto a meld to add them, onto the pile to take it "
        "or to throw, or anywhere above your hand to lay them down.</li>"
        "<li>When a hand is over, click anywhere to deal the next one.</li>"
        "</ul>"

        "<h3>Controls: keyboard</h3>"
        "<ul>"
        "<li>Left and Right arrows move along your hand.</li>"
        "<li>Up arrow moves to your melds, and up again to the stock and the pile. "
        "Down arrow moves back.</li>"
        "<li>Space does what a click would do where you are: "
        "pick up a card, add to a meld, draw, take the pile, or throw.</li>"
        "<li>Enter lays the picked-up cards down as a new meld. "
        "After a hand, it deals the next one.</li>"
        "<li>Escape puts all picked-up cards back.</li>"
        "<li>Ctrl+N starts a new game. Ctrl+Z is Undo.</li>"
        "</ul>"

        "<h3>Toolbar buttons</h3>"
        "<ul>"
        "<li>New Game: start a fresh game.</li>"
        "<li>Undo: take back your last move. "
        "If it was a throw, the computers' turns since then are taken back too. "
        "Only one move can be taken back, and none once the next hand is dealt.</li>"
        "<li>Discard: throw away the one card you have picked up.</li>"
        "<li>Sort: keep your hand in order, wild cards first, then aces down.</li>"
        "<li>Easy, Medium, Hard and Expert: how well the computers play.</li>"
        "<li>Classic and House: choose the rule set. "
        "A change takes effect in the hand you are playing, unless it would leave you "
        "no legal move: then it waits for your next turn.</li>"
        "<li>House rules: change the House set.</li>"
        "<li>Rules in force: see how the rules on the table differ from Classic.</li>"
        "<li>Play to %1: choose the target score.</li>"
        "<li>Expert partner: your partner plays at Expert, "
        "whatever level the opponents are set to.</li>"
        "<li>Hints: a gold ring round the pile when you can take it, "
        "and a mark on the cards you could lay down.</li>"
        "</ul>").arg(targetList, QString::number(kDefaultTarget));
}
