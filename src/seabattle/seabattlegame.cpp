#include "seabattlegame.h"

#include <QDataStream>
#include <QIODevice>

#include <algorithm>

namespace seabattle {

namespace {

// Draws below `n` from the generator itself: std::uniform_int_distribution is
// not the same on every compiler, and a seed must mean one game everywhere.
int below(std::mt19937& rng, int n)
{
    return n <= 1 ? 0 : int(rng() % unsigned(n));
}

bool overlaps(const Ship& a, const Ship& b)
{
    for (int i = 0; i < a.length; ++i) {
        const Square s = a.square(i);
        if (b.covers(s.row, s.col))
            return true;
    }
    return false;
}

constexpr int index(int row, int col) { return row * kSize + col; }

const Square kSteps[4] = { { -1, 0 }, { 1, 0 }, { 0, -1 }, { 0, 1 } };

// Easy's targets: the open ends of a line of two or more hits, or, where no
// line has formed, the open squares beside any hit.
std::vector<Square> finishingShots(const Sightings& seen)
{
    std::vector<Square> ends;
    std::vector<Square> beside;
    for (int r = 0; r < kSize; ++r) {
        for (int c = 0; c < kSize; ++c) {
            if (seen.at(r, c) != Mark::Hit)
                continue;
            for (const Square& step : kSteps) {
                const int nr = r + step.row;
                const int nc = c + step.col;
                if (!inBounds(nr, nc))
                    continue;
                if (seen.at(nr, nc) == Mark::Unknown) {
                    beside.push_back({ nr, nc });
                    // A hit on the far side makes this square the end of a line.
                    const int br = r - step.row;
                    const int bc = c - step.col;
                    if (inBounds(br, bc) && seen.at(br, bc) == Mark::Hit)
                        ends.push_back({ nr, nc });
                }
            }
        }
    }
    return ends.empty() ? beside : ends;
}

// Hard's count: for each unknown square, the ways a ship still afloat could
// lie across it. While a hit is unexplained only the ways through a hit count,
// and more hits weigh more.
std::array<int, kSize * kSize> density(const Sightings& seen, bool chasing)
{
    std::array<int, kSize * kSize> count {};
    for (int ship = 0; ship < kShips; ++ship) {
        if (seen.sunk[std::size_t(ship)])
            continue;
        const int length = kLengths[std::size_t(ship)];
        for (int across = 0; across < 2; ++across) {
            for (int r = 0; r < kSize; ++r) {
                for (int c = 0; c < kSize; ++c) {
                    const Ship s { r, c, across == 1, length };
                    if (!s.insideTheGrid())
                        continue;
                    int hits = 0;
                    bool open = true;
                    for (int i = 0; i < length && open; ++i) {
                        const Square q = s.square(i);
                        const Mark m = seen.at(q.row, q.col);
                        if (m == Mark::Miss || m == Mark::Sunk)
                            open = false;
                        else if (m == Mark::Hit)
                            ++hits;
                    }
                    if (!open || (chasing && hits == 0))
                        continue;
                    const int weight = chasing ? 1 << (3 * hits) : 1;
                    for (int i = 0; i < length; ++i) {
                        const Square q = s.square(i);
                        if (seen.at(q.row, q.col) == Mark::Unknown)
                            count[std::size_t(index(q.row, q.col))] += weight;
                    }
                }
            }
        }
    }
    return count;
}

Square pick(const std::vector<Square>& from, std::mt19937& rng)
{
    return from[std::size_t(below(rng, int(from.size())))];
}

} // namespace

bool inBounds(int row, int col)
{
    return row >= 0 && row < kSize && col >= 0 && col < kSize;
}

bool Ship::covers(int r, int c) const
{
    return across ? (r == row && c >= col && c < col + length) : (c == col && r >= row && r < row + length);
}

bool Ship::insideTheGrid() const
{
    const Square bow = square(length - 1);
    return inBounds(row, col) && inBounds(bow.row, bow.col);
}

Ship Ship::turned() const
{
    Ship t = *this;
    t.across = !across;
    return t;
}

bool fits(const Fleet& fleet, int index, const Ship& moved)
{
    if (index < 0 || index >= kShips || moved.length != kLengths[std::size_t(index)] || !moved.insideTheGrid())
        return false;
    for (int other = 0; other < kShips; ++other)
        if (other != index && overlaps(moved, fleet[std::size_t(other)]))
            return false;
    return true;
}

bool fleetIsLegal(const Fleet& fleet)
{
    for (int i = 0; i < kShips; ++i)
        if (!fits(fleet, i, fleet[std::size_t(i)]))
            return false;
    return true;
}

Fleet randomFleet(std::mt19937& rng)
{
    Fleet fleet;
    // Parked off the grid until laid, so an unlaid ship blocks nothing.
    for (int i = 0; i < kShips; ++i)
        fleet[std::size_t(i)] = Ship { -100, -100, true, kLengths[std::size_t(i)] };
    for (int i = 0; i < kShips; ++i) {
        const int length = kLengths[std::size_t(i)];
        for (;;) {
            const bool across = below(rng, 2) == 0;
            const int rows = across ? kSize : kSize - length + 1;
            const int cols = across ? kSize - length + 1 : kSize;
            const Ship s { below(rng, rows), below(rng, cols), across, length };
            if (fits(fleet, i, s)) {
                fleet[std::size_t(i)] = s;
                break;
            }
        }
    }
    return fleet;
}

int shipAt(const Fleet& fleet, int row, int col)
{
    for (int i = 0; i < kShips; ++i)
        if (fleet[std::size_t(i)].covers(row, col))
            return i;
    return -1;
}

Square chooseShot(const Sightings& seen, Level level, std::mt19937& rng)
{
    std::vector<Square> unknown;
    bool chasing = false;
    for (int r = 0; r < kSize; ++r) {
        for (int c = 0; c < kSize; ++c) {
            if (seen.at(r, c) == Mark::Unknown)
                unknown.push_back({ r, c });
            else if (seen.at(r, c) == Mark::Hit)
                chasing = true;
        }
    }
    if (unknown.empty())
        return {};

    if (level == Level::Easy) {
        if (chasing) {
            const std::vector<Square> targets = finishingShots(seen);
            if (!targets.empty())
                return pick(targets, rng);
        }
        return pick(unknown, rng);
    }

    std::array<int, kSize * kSize> count = density(seen, chasing);
    if (chasing && std::all_of(count.begin(), count.end(), [](int n) { return n == 0; }))
        count = density(seen, false);
    int best = 0;
    for (const Square& s : unknown)
        best = std::max(best, count[std::size_t(index(s.row, s.col))]);
    std::vector<Square> top;
    for (const Square& s : unknown)
        if (count[std::size_t(index(s.row, s.col))] == best)
            top.push_back(s);
    return pick(top, rng);
}

Waters::Waters(const Fleet& fleet)
    : m_fleet(fleet)
{
}

Outcome Waters::fire(int row, int col)
{
    if (!inBounds(row, col) || shotAt(row, col))
        return Outcome::Refused;
    const int ship = shipAt(m_fleet, row, col);
    if (ship < 0) {
        m_seen.marks[std::size_t(index(row, col))] = Mark::Miss;
        return Outcome::Miss;
    }
    m_seen.marks[std::size_t(index(row, col))] = Mark::Hit;
    const Ship& s = m_fleet[std::size_t(ship)];
    if (++m_hits[std::size_t(ship)] < s.length)
        return Outcome::Hit;
    // Sunk: the whole ship is known now, as the side that sank it is told.
    m_seen.sunk[std::size_t(ship)] = true;
    for (int i = 0; i < s.length; ++i) {
        const Square q = s.square(i);
        m_seen.marks[std::size_t(index(q.row, q.col))] = Mark::Sunk;
    }
    return Outcome::Sunk;
}

int Waters::afloat() const
{
    return int(std::count(m_seen.sunk.begin(), m_seen.sunk.end(), false));
}

Game::Game(const Fleet& yours, const Fleet& theirs, bool salvo)
    : m_waters { Waters(yours), Waters(theirs) }
    , m_salvo(salvo)
{
}

int Game::shotsPerTurn(int side) const
{
    return m_salvo ? waters(side).afloat() : 1;
}

int Game::winner() const
{
    if (m_waters[1].allSunk())
        return 0;
    if (m_waters[0].allSunk())
        return 1;
    return -1;
}

bool Game::placeShip(int index, const Ship& ship)
{
    if (m_phase != Phase::Placing || !fits(m_waters[0].fleet(), index, ship))
        return false;
    Fleet fleet = m_waters[0].fleet();
    fleet[std::size_t(index)] = ship;
    m_waters[0] = Waters(fleet);
    return true;
}

bool Game::setFleet(const Fleet& fleet)
{
    if (m_phase != Phase::Placing || !fleetIsLegal(fleet))
        return false;
    m_waters[0] = Waters(fleet);
    return true;
}

void Game::start()
{
    if (m_phase != Phase::Placing)
        return;
    m_phase = Phase::Battle;
    m_toMove = 0;
    m_shotsLeft = shotsPerTurn(0);
}

Outcome Game::fire(int side, int row, int col)
{
    if (m_phase != Phase::Battle || side != m_toMove)
        return Outcome::Refused;
    Waters& target = m_waters[std::size_t(1 - side)];
    const Outcome outcome = target.fire(row, col);
    if (outcome == Outcome::Refused)
        return outcome;
    m_log.push_back({ side, { row, col }, outcome, shipAt(target.fleet(), row, col) });
    if (target.allSunk()) {
        m_phase = Phase::Over;
        m_shotsLeft = 0;
        return outcome;
    }
    if (--m_shotsLeft <= 0) {
        m_toMove = 1 - side;
        m_shotsLeft = shotsPerTurn(m_toMove);
    }
    return outcome;
}

Square Game::choose(int side, Level level, std::mt19937& rng) const
{
    return chooseShot(waters(1 - side).seen(), level, rng);
}

namespace {
constexpr quint32 kSaveVersion = 1;
} // namespace

QByteArray Game::save() const
{
    QByteArray blob;
    QDataStream out(&blob, QIODevice::WriteOnly);
    out.setVersion(QDataStream::Qt_6_0);
    out << kSaveVersion << qint8(m_salvo ? 1 : 0) << qint8(m_phase == Phase::Placing ? 0 : 1);
    for (const Waters& w : m_waters)
        for (const Ship& s : w.fleet())
            out << qint8(s.row) << qint8(s.col) << qint8(s.across ? 1 : 0);
    out << quint32(m_log.size());
    for (const ShotRecord& shot : m_log)
        out << qint8(shot.side) << qint8(shot.at.row) << qint8(shot.at.col);
    return blob;
}

std::optional<Game> Game::load(const QByteArray& blob)
{
    QDataStream in(blob);
    in.setVersion(QDataStream::Qt_6_0);
    quint32 version = 0;
    qint8 salvo = 0;
    qint8 started = 0;
    in >> version >> salvo >> started;
    if (in.status() != QDataStream::Ok || version != kSaveVersion || (salvo != 0 && salvo != 1)
        || (started != 0 && started != 1))
        return std::nullopt;
    std::array<Fleet, 2> fleets;
    for (Fleet& fleet : fleets) {
        for (int i = 0; i < kShips; ++i) {
            qint8 row = 0;
            qint8 col = 0;
            qint8 across = 0;
            in >> row >> col >> across;
            if (across != 0 && across != 1)
                return std::nullopt;
            fleet[std::size_t(i)] = Ship { row, col, across == 1, kLengths[std::size_t(i)] };
        }
    }
    quint32 shots = 0;
    in >> shots;
    if (in.status() != QDataStream::Ok || !fleetIsLegal(fleets[0]) || !fleetIsLegal(fleets[1])
        || shots > quint32(2 * kSize * kSize) || (started == 0 && shots != 0))
        return std::nullopt;

    // Every shot is played again through fire(), so a save out of turn, at a
    // square already shot, or past the end of the game is refused.
    Game game(fleets[0], fleets[1], salvo == 1);
    if (started == 1)
        game.start();
    for (quint32 i = 0; i < shots; ++i) {
        qint8 side = 0;
        qint8 row = 0;
        qint8 col = 0;
        in >> side >> row >> col;
        if (in.status() != QDataStream::Ok || game.fire(side, row, col) == Outcome::Refused)
            return std::nullopt;
    }
    if (!in.atEnd())
        return std::nullopt;
    return game;
}

} // namespace seabattle
