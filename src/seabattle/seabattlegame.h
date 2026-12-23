#pragma once

#include <QByteArray>

#include <array>
#include <cstdint>
#include <optional>
#include <random>
#include <vector>

// Sea Battle's rules (GHUB-0462): two ten-by-ten waters, five ships a side,
// and shots called square by square. No widget and no setting is read here.
namespace seabattle {

inline constexpr int kSize = 10;
inline constexpr int kShips = 5;
// The lengths of the five ships, in the order every fleet lists them.
inline constexpr std::array<int, kShips> kLengths { 5, 4, 3, 3, 2 };

struct Square {
    int row = 0;
    int col = 0;
    bool operator==(const Square&) const = default;
};

bool inBounds(int row, int col);

// One ship: the square at its stern, which way it lies, and how long it is.
struct Ship {
    int row = 0;
    int col = 0;
    bool across = true;
    int length = 2;

    // The ship's `i`th square from its stern.
    Square square(int i) const { return across ? Square { row, col + i } : Square { row + i, col }; }
    bool covers(int r, int c) const;
    bool insideTheGrid() const;
    // The same ship turned a quarter about its stern.
    Ship turned() const;
    bool operator==(const Ship&) const = default;
};

using Fleet = std::array<Ship, kShips>;

// Every ship has its length from kLengths, lies inside the grid, and shares no
// square with another. Ships may touch, as on paper.
bool fleetIsLegal(const Fleet& fleet);
// Whether ship `index` may stand at `moved` with the rest where they are.
bool fits(const Fleet& fleet, int index, const Ship& moved);
// A legal fleet laid at random.
Fleet randomFleet(std::mt19937& rng);
// The ship on a square, or -1.
int shipAt(const Fleet& fleet, int row, int col);

// What one side has found out about the other's waters.
enum class Mark : std::uint8_t { Unknown, Miss, Hit, Sunk };

// Everything a side may know about the waters it fires at: where its shots
// fell, what each found, and which ships it has sunk. The computer chooses
// from this alone, so it cannot read a ship it has not found.
struct Sightings {
    std::array<Mark, kSize * kSize> marks {};
    std::array<bool, kShips> sunk {};

    Mark at(int row, int col) const { return marks[std::size_t(row * kSize + col)]; }
    bool operator==(const Sightings&) const = default;
};

enum class Level { Easy, Hard };

// The computer's next shot at waters it knows only by `seen`. Easy fires at
// random and, once it hits, finishes that ship. Hard counts, for every square
// still unknown, how many ways the ships left afloat could cover it, and fires
// where the count is highest.
Square chooseShot(const Sightings& seen, Level level, std::mt19937& rng);

enum class Outcome { Refused, Miss, Hit, Sunk };

// One side's waters: its fleet and the shots that have fallen on it.
class Waters
{
public:
    explicit Waters(const Fleet& fleet);

    Outcome fire(int row, int col);
    const Fleet& fleet() const { return m_fleet; }
    // What the side firing here has seen; nothing more.
    const Sightings& seen() const { return m_seen; }
    bool shotAt(int row, int col) const { return m_seen.at(row, col) != Mark::Unknown; }
    bool sunk(int ship) const { return m_seen.sunk[std::size_t(ship)]; }
    int afloat() const;
    bool allSunk() const { return afloat() == 0; }

private:
    Fleet m_fleet;
    Sightings m_seen;
    std::array<int, kShips> m_hits {};
};

enum class Phase { Placing, Battle, Over };

// One shot in the log: who fired, where, what it found, and the ship it found.
struct ShotRecord {
    int side = 0;
    Square at;
    Outcome outcome = Outcome::Miss;
    int ship = -1;
};

// A whole game. Side 0 is you and side 1 the computer; you fire first. Each
// side's own fleet is waters(side), and it fires at waters(1 - side).
class Game
{
public:
    // A game in the placing phase, the computer's fleet already laid.
    Game(const Fleet& yours, const Fleet& theirs, bool salvo);

    Phase phase() const { return m_phase; }
    bool salvo() const { return m_salvo; }
    const Waters& waters(int side) const { return m_waters[std::size_t(side)]; }
    const std::vector<ShotRecord>& log() const { return m_log; }
    int toMove() const { return m_toMove; }
    // Shots the side to move has left this turn.
    int shotsLeft() const { return m_shotsLeft; }
    // Shots a turn gives `side`: one, or with salvo one for each of its own
    // ships still afloat.
    int shotsPerTurn(int side) const;
    // -1 until one fleet is sunk.
    int winner() const;

    // While placing: moves your ship `index`, if it fits.
    bool placeShip(int index, const Ship& ship);
    // While placing: lays your whole fleet anew.
    bool setFleet(const Fleet& fleet);
    // Ends placing; you fire first.
    void start();
    // `side` fires at the other's waters. Refused out of turn, outside the
    // grid, at a square already shot, or outside the battle.
    Outcome fire(int side, int row, int col);
    // The computer's choice for `side`, made from that side's sightings alone.
    Square choose(int side, Level level, std::mt19937& rng) const;

    // The fleets, the switch and the shots, replayed by load().
    QByteArray save() const;
    // A game the rules could have reached, or nothing.
    static std::optional<Game> load(const QByteArray& blob);

private:
    std::array<Waters, 2> m_waters;
    bool m_salvo = false;
    Phase m_phase = Phase::Placing;
    int m_toMove = 0;
    int m_shotsLeft = 0;
    std::vector<ShotRecord> m_log;
};

} // namespace seabattle
