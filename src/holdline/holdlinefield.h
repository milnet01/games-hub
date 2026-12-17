#pragma once

#include "dealseed.h"

#include <QPointF>
#include <QRectF>

#include <array>
#include <limits>
#include <random>
#include <vector>

// Hold the Line: a wave of attackers marches sideways and down, and a cannon
// along the bottom shoots it before it lands. Shelters between the two wear
// away under fire from either side.
//
// The rules only, in fixed field units (kWidth x kHeight, y down), so the
// window's size never changes the game. No widget, no timer, no sound and no
// drawing: the view owns the clock and the look, and reads what happened from
// takeEvents(). That split is what lets gameshub_selftest play it headless.
class HoldLineField
{
public:
    static constexpr double kWidth = 480.0;
    static constexpr double kHeight = 540.0;

    static constexpr int kRows = 5;
    static constexpr int kColumns = 9;
    static constexpr int kLives = 3;

    // The cannon rides along this line, between these limits.
    static constexpr double kCannonY = 500.0;
    static constexpr double kCannonHalfWidth = 22.0;
    static constexpr double kCannonHalfHeight = 12.0;
    // The ground line the view draws; a missed bomb bursts here.
    static constexpr double kGroundY = 514.0;
    static constexpr double kCannonMinX = 30.0;
    static constexpr double kCannonMaxX = kWidth - 30.0;
    static constexpr double kCannonSpeed = 230.0;   // units a second

    static constexpr double kShotSpeed = 520.0;
    static constexpr double kShotHalfLength = 8.0;
    // A shot hits a little wide of what it touches, by this much each side,
    // which favours the player.
    static constexpr double kReachAttacker = 1.5;
    static constexpr double kReachBomb = 2.0;
    // The shot ends here, and the view hangs its rails from just under it.
    static constexpr double kShotCeiling = 40.0;

    // An attacker's box, and the grid the wave keeps.
    static constexpr double kAttackerHalfWidth = 15.0;
    static constexpr double kAttackerHalfHeight = 11.0;
    static constexpr double kColumnPitch = 40.0;
    static constexpr double kRowPitch = 34.0;
    static constexpr double kMarchStep = 8.0;
    static constexpr double kDropStep = 14.0;
    static constexpr double kEdge = 12.0;
    // The wave's top row starts here, and each later wave a little lower.
    static constexpr double kFirstRowY = 92.0;
    static constexpr double kWaveLowering = 12.0;
    static constexpr int kMaxLowerings = 4;

    // Shelters: blocks in a grid, each worn down a step at a time.
    static constexpr int kShelters = 4;
    static constexpr int kShelterColumns = 16;
    static constexpr int kShelterRows = 10;
    static constexpr double kBlock = 4.0;
    static constexpr double kShelterTop = 410.0;
    static constexpr int kBlockStrength = 3;

    static constexpr int kMaxBombs = 3;
    static constexpr double kBombHalfWidth = 5.0;
    static constexpr double kBombHalfLength = 8.0;

    // Pauses, in seconds, during which nothing marches or fires.
    static constexpr double kRespawnPause = 1.8;
    static constexpr double kWavePause = 2.2;

    // Points for an attacker by its row, top row first.
    static constexpr std::array<int, kRows> kRowPoints { 30, 20, 20, 10, 10 };
    static constexpr int kWaveBonusPer = 50;

    // A chain (GHUB-0433): an attacker felled within kChainSeconds of the
    // last one adds a link, and each kill scores its row's points times the
    // links, up to kMaxChain. A lost cannon or a cleared wave ends it.
    static constexpr double kChainSeconds = 1.6;
    static constexpr int kMaxChain = 5;

    // The bonus ship (GHUB-0433): after every kBonusShipEvery seconds of play
    // it crosses above the wave, from alternate sides, dropping nothing.
    // Shooting it scores bonusShipPoints().
    static constexpr double kBonusShipY = 62.0;
    static constexpr double kBonusShipHalfWidth = 18.0;
    static constexpr double kBonusShipHalfHeight = 9.0;
    static constexpr double kBonusShipSpeed = 70.0;
    static constexpr double kBonusShipEvery = 18.0;

    // Formations (GHUB-0434): each wave of four has its own shape, and every
    // fifth wave is a big attacker over an escort of pods.
    static constexpr int kBossEvery = 5;
    enum class Formation { Block, Arrowhead, Lattice, TwinFlocks, Escort };
    static Formation formationOf(int wave);
    // Whether the wave starts with an attacker at this row and column.
    static bool inFormation(int wave, int row, int column);

    // The big attacker (GHUB-0434). It sweeps sideways above its escort and
    // never descends. Only its weak side takes a hit -- the other is armour
    // that turns a shot aside -- and the weak side swaps after
    // kBossHitsPerSide hits, so it is a small puzzle rather than a sponge.
    static constexpr double kBossHalfWidth = 44.0;
    static constexpr double kBossHalfHeight = 24.0;
    static constexpr double kBossSpeed = 36.0;
    static constexpr int kBossHitsPerSide = 3;
    static constexpr int kBossHitPoints = 25;
    static constexpr int kBossPoints = 500;

    // Pick-ups (GHUB-0434): every kDropEvery-th attacker felled, and every
    // big attacker, drops one, in turn a shield, a wider shot and slower
    // bombs. Caught by the cannon, each lasts kPowerSeconds of play; the
    // shield ends sooner if it stops a bomb.
    enum class Power { Shield, WideShot, SlowBombs };
    static constexpr int kPowers = 3;
    static constexpr int kDropEvery = 12;
    static constexpr double kPickupFallSpeed = 70.0;
    static constexpr double kPickupHalfSize = 10.0;
    static constexpr double kPowerSeconds = 15.0;
    // The wider shot hits this much further to each side.
    static constexpr double kWideReach = 9.0;
    // Slower bombs fall at this share of their speed.
    static constexpr double kSlowBombs = 0.55;

    // Where play stands. Ready waits for the first shot or move, so nothing
    // happens before the player is looking.
    enum class Phase { Ready, Playing, Respawning, WaveCleared, Over };
    // Why the game ended.
    enum class Ending { None, OutOfLives, Landed };

    enum class EventKind { Fired, AttackerHit, CannonHit, ShelterHit, BombBurst, Marched,
                           WaveCleared, WaveStarted, GameOver, BonusShipArrived, BonusShipHit,
                           BonusShipLeft, BossHit, BossDeflected, BossDown, PickupDropped,
                           PickupCaught, PickupLost, ShieldSpent, PowerEnded };
    struct Event {
        EventKind kind = EventKind::Fired;
        QPointF at;
        int row = -1;     // the attacker's row, for AttackerHit
        int points = 0;   // what it scored, for AttackerHit, BonusShipHit and WaveCleared
        int chain = 0;    // the chain's links with this kill, for AttackerHit
        Power power = Power::Shield; // for the Pickup and PowerEnded events
    };

    struct Attacker {
        QPointF centre;
        int row = 0;
        bool alive = true;
    };
    struct Bomb {
        QPointF centre;
        double speed = 0.0;
    };
    struct Boss {
        bool live = false;
        QPointF centre;
        int health = 0;
        int maxHealth = 0;
        int weakSide = -1;     // -1 its left half takes hits, +1 its right
        int hitsOnSide = 0;    // hits on the weak side since it last swapped
        int direction = 1;
    };
    struct Pickup {
        QPointF centre;
        Power power = Power::Shield;
    };
    struct BonusShip {
        bool live = false;
        double x = 0.0;      // its centre; it flies along kBonusShipY
        int direction = 1;   // +1 left to right, -1 right to left
    };
    struct Shelter {
        QPointF topLeft;
        // [row][column], 0 = gone, kBlockStrength = untouched.
        std::array<std::array<int, kShelterColumns>, kShelterRows> blocks {};
    };

    HoldLineField() { newGame(); }

    void newGame();

    // -1, 0 or 1: which way the cannon is being driven. Starts a Ready game.
    void setMove(int direction);
    // Fires if no shot of yours is in the air. Returns whether it fired.
    // Starts a Ready game.
    bool fire();

    // Moves the game on by `seconds`, in small fixed steps so a slow frame
    // plays the same as two quick ones.
    void advance(double seconds);

    // What happened since the last call, oldest first.
    std::vector<Event> takeEvents();

    Phase phase() const { return m_phase; }
    Ending ending() const { return m_ending; }
    bool over() const { return m_phase == Phase::Over; }
    int score() const { return m_score; }
    int lives() const { return m_lives; }
    int wave() const { return m_wave; }
    // Counts every sideways or downward step, so a drawing can alternate poses.
    int marchCount() const { return m_marchCount; }
    // Seconds left in a respawn or wave pause; 0 otherwise.
    double pauseLeft() const { return m_pauseLeft; }
    double cannonX() const { return m_cannonX; }
    bool cannonShown() const { return m_phase != Phase::Respawning && m_phase != Phase::Over; }
    bool shotInFlight() const { return m_shotLive; }
    QPointF shot() const { return m_shot; }
    const std::vector<Attacker>& attackers() const { return m_attackers; }
    int attackersLeft() const;
    const std::vector<Bomb>& bombs() const { return m_bombs; }
    const std::array<Shelter, kShelters>& shelters() const { return m_shelters; }
    // Seconds between march steps right now: it shortens as the wave thins.
    double marchInterval() const;
    // The chain's links now, 0 when there is none, and the seconds left to
    // add the next.
    int chain() const { return m_chain; }
    double chainLeft() const { return m_chainLeft; }
    const BonusShip& bonusShip() const { return m_bonusShip; }
    const Boss& boss() const { return m_boss; }
    const std::vector<Pickup>& pickups() const { return m_pickups; }
    // Seconds of play left on a caught power; 0 when it is off.
    double powerLeft(Power power) const { return m_powerLeft[std::size_t(power)]; }
    // What the bonus ship is worth in the wave now.
    int bonusShipPoints() const;

    // Test seams (GHUB-0320, GHUB-0323): put a chosen thing in the way.
    // One shelter reduced to a single row of blocks, one block thick, whose
    // top edge is at `topY`.
    void layThinShelterForTest(int shelter, double topY)
    {
        Shelter& s = m_shelters[std::size_t(shelter)];
        s.topLeft.setY(topY);
        for (auto& row : s.blocks)
            row.fill(0);
        s.blocks[0].fill(kBlockStrength);
    }
    void setCannonXForTest(double x) { m_cannonX = x; }
    void layBombForTest(QPointF centre, double speed) { m_bombs.push_back({ centre, speed }); }
    void sendBonusShipForTest(double x, int direction) { m_bonusShip = { true, x, direction }; }
    void clearBombsForTest() { m_bombs.clear(); }
    // No bomb drops again until the next wave starts. Which attacker drops
    // one, and on which side of the big attacker, comes from the seed, so a
    // shot flown with bombs still falling met one only in some runs.
    void holdBombsForTest() { m_bombClock = -std::numeric_limits<double>::infinity(); }
    // Starts wave `wave`, in play, with this game's shelters and score.
    void startWaveForTest(int wave)
    {
        m_wave = wave;
        startWave();
        m_phase = Phase::Playing;
    }
    void layPickupForTest(QPointF centre, Power power) { m_pickups.push_back({ centre, power }); }
    void clearAttackersForTest()
    {
        for (Attacker& a : m_attackers)
            a.alive = false;
    }
    // Holds the big attacker still at `x`.
    void placeBossForTest(double x)
    {
        m_boss.centre.setX(x);
        m_boss.direction = 0;
    }

    static QRectF attackerBox(const Attacker& a);
    static QRectF blockRect(const Shelter& s, int row, int column);
    QRectF cannonBox() const;
    static QRectF bonusShipBox(const BonusShip& ship);
    static QRectF bossBox(const Boss& boss);
    static QRectF pickupBox(const Pickup& pickup);

private:
    void startWave();
    void step(double dt);
    void march();
    void moveShot(double dt);
    void moveBombs(double dt);
    // Sends the bonus ship on its clock, and flies it across.
    void moveBonusShip(double dt);
    // An attacker felled now: the chain grows, or starts again.
    void addChainLink();
    // A shot's tip at `tip` against the big attacker. Returns whether it met it.
    bool shootBoss(const QPointF& tip, double reach);
    // Clears the wave if nothing of it is left.
    void clearWaveIfDone();
    void dropPickup(QPointF at);
    void movePickups(double dt);
    void runPowers(double dt);
    void moveBoss(double dt);
    double shotReach() const;
    void dropBomb();
    // Wears the block under `p` and its neighbours. Returns whether one was hit.
    bool wearShelterAt(const QPointF& p, int hardHit);
    void attackersCrushShelters();
    void loseLife();
    void end(Ending why);
    void record(EventKind kind, QPointF at, int row = -1, int points = 0, int chain = 0,
                Power power = Power::Shield);

    std::mt19937 m_rng { dealSeed() };

    Phase m_phase = Phase::Ready;
    Ending m_ending = Ending::None;
    int m_score = 0;
    int m_lives = kLives;
    int m_wave = 1;
    int m_marchCount = 0;
    // Time given to advance() that is not yet a whole step.
    double m_stepCarry = 0.0;

    double m_cannonX = kWidth / 2.0;
    int m_move = 0;

    bool m_shotLive = false;
    QPointF m_shot;

    // Never erased: a dead attacker keeps its slot (alive = false), so the
    // index is row * kColumns + column for the whole game.
    std::vector<Attacker> m_attackers;
    int m_marchDirection = 1;
    double m_marchClock = 0.0;
    double m_bombClock = 0.0;
    std::vector<Bomb> m_bombs;
    std::array<Shelter, kShelters> m_shelters {};

    double m_pauseLeft = 0.0;
    int m_chain = 0;
    double m_chainLeft = 0.0;
    // How many attackers the wave started with, for its march's quickening.
    int m_waveStrength = kRows * kColumns;
    Boss m_boss;
    std::vector<Pickup> m_pickups;
    std::array<double, kPowers> m_powerLeft {};
    int m_felled = 0;     // attackers felled this game, for the drops
    int m_nextPower = 0;  // which power the next drop carries
    BonusShip m_bonusShip;
    // Seconds of play since the bonus ship last flew; kept across waves.
    double m_bonusShipClock = 0.0;
    int m_bonusShipSide = 1;
    std::vector<Event> m_events;
};
