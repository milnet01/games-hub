#include "twenty48view.h"

#include "legibility.h"
#include "scores.h"
#include "sound.h"
#include "theme.h"

#include "effects.h"

#include <QActionGroup>
#include <QDataStream>
#include <QKeyEvent>
#include <QSettings>
#include <QTimer>
#include <QFontMetricsF>
#include <QPainter>
#include <QPainterPath>
#include <QPushButton>

#include <algorithm>
#include <cmath>
#include <numbers>

namespace {
// A function for the reason scores.h's own key helpers are: nothing is built
// at static-initialisation time, and QStringLiteral's data is static, so the
// copy this returns costs nothing.
QString sizeKey() { return QStringLiteral("twenty48/size"); } // untranslated: settings key

// Above this relative luminance a tile is "light" and takes the dark ink. It
// sits well below the darkest light tile (64, at L = 0.279) and well above the
// dark one (the default: arm, at 0.042), so no tile is near the boundary.
constexpr double kLightTileLuminance = 0.20;

constexpr QColor kDarkInk { 0x26, 0x23, 0x1d };
constexpr QColor kLightInk { 0xf9, 0xf6, 0xf2 };
constexpr QColor kGold { 0xf4, 0xc4, 0x4e };

// A push: the tiles slide, then joined tiles pop and the new one grows in.
constexpr double kSlideSeconds = 0.11;
constexpr double kPopSeconds = 0.15;
// A milestone's ring and the words over the board, in seconds.
constexpr double kRingSeconds = 0.7;
constexpr double kBannerSeconds = 2.4;
// Bursts start at this tile and grow with each doubling past it.
constexpr int kFirstMilestone = 128;
constexpr int kFrameMs = 16;

// Fast at first and easing into place, so a slide reads as a push.
double easeOut(double t)
{
    const double u = 1.0 - std::clamp(t, 0.0, 1.0);
    return 1.0 - u * u * u;
}

int powerOf(int value)
{
    int k = 0;
    for (unsigned v = unsigned(value); v > 1; v >>= 1)
        ++k;
    return k;
}
}

TileMark tileMark(int value)
{
    if (value < 2)
        return {};
    const int k = powerOf(value);
    return { (k - 1) % 6 + 1, (k - 1) / 6 };
}

// Warm paper tones that climb towards a hot colour as the numbers grow.
QColor tileColour(int value)
{
    switch (value) {
    case 2:    return QColor(0xee, 0xe4, 0xda);
    case 4:    return QColor(0xed, 0xe0, 0xc8);
    case 8:    return QColor(0xf2, 0xb1, 0x79);
    case 16:   return QColor(0xf5, 0x95, 0x63);
    case 32:   return QColor(0xf6, 0x7c, 0x5f);
    case 64:   return QColor(0xf6, 0x5e, 0x3b);
    case 128:  return QColor(0xed, 0xcf, 0x72);
    case 256:  return QColor(0xed, 0xcc, 0x61);
    case 512:  return QColor(0xed, 0xc8, 0x50);
    case 1024: return QColor(0xed, 0xc5, 0x3f);
    case 2048: return QColor(0xed, 0xc2, 0x2e);
    case 4096: return QColor(0x6c, 0x4f, 0xb0);
    case 8192: return QColor(0x3f, 0x6f, 0xb5);
    case 16384: return QColor(0x23, 0x70, 0x5e);
    default:   return QColor(0x3c, 0x3a, 0x32);
    }
}

double relativeLuminance(const QColor& c)
{
    auto channel = [](double v) {
        return v <= 0.03928 ? v / 12.92 : std::pow((v + 0.055) / 1.055, 2.4);
    };
    return 0.2126 * channel(c.redF()) + 0.7152 * channel(c.greenF())
         + 0.0722 * channel(c.blueF());
}

double contrastRatio(const QColor& a, const QColor& b)
{
    const double la = relativeLuminance(a);
    const double lb = relativeLuminance(b);
    return (std::max(la, lb) + 0.05) / (std::min(la, lb) + 0.05);
}

QColor inkFor(int value)
{
    // Which ink reads on a tile is a property of the TILE's brightness, not of
    // its number. Keying on the value meant every tile from 8 up got near-white
    // ink over a mid-tone colour, at half the contrast a reader needs — and no
    // cut-off on the value can fix that, because the tiles are not ordered by
    // brightness: 64 is the darkest at L = 0.279 while 128 jumps back to 0.639.
    return relativeLuminance(tileColour(value)) > kLightTileLuminance ? kDarkInk : kLightInk;
}


QString Twenty48View::bestKeyFor(int size)
{
    // Four by four is the game 2048 always was, so it keeps its key.
    if (size == Twenty48Board::kSize)
        return QStringLiteral("twenty48/best_score"); // untranslated: settings key
    return QStringLiteral("twenty48/best_score_%1").arg(size); // untranslated: settings key
}

Twenty48View::Twenty48View(QWidget* parent)
    : GameView(parent)
{
    setMinimumSize(Twenty48View::minimumSizeHint());
    setFocusPolicy(Qt::StrongFocus);
    m_frameTimer = new QTimer(this);
    m_frameTimer->setInterval(kFrameMs);
    connect(m_frameTimer, &QTimer::timeout, this, &Twenty48View::tickFrame);
    bool ok = false;
    const int size = QSettings().value(sizeKey()).toInt(&ok);
    const bool valid = ok && size >= Twenty48Board::kMinSize && size <= Twenty48Board::kMaxSize;
    m_board.newGame(valid ? size : Twenty48Board::kSize);
    buildActions();
    newGame();
}

void Twenty48View::buildActions()
{
    auto* newAction = new QAction(tr("New Game"), this);
    newAction->setShortcut(QKeySequence::New);
    connect(newAction, &QAction::triggered, this, &Twenty48View::newGame);
    m_actions.append(newAction);

    m_undoAction = new QAction(tr("Undo"), this);
    m_undoAction->setShortcut(QKeySequence::Undo);
    m_undoAction->setEnabled(false);
    connect(m_undoAction, &QAction::triggered, this, &Twenty48View::undo);
    m_actions.append(m_undoAction);

    auto* separator = new QAction(this);
    separator->setSeparator(true);
    m_actions.append(separator);

    // How many squares a side. Picking one starts a new game at that size,
    // as Minesweeper's sizes do.
    m_sizeGroup = new QActionGroup(this);
    m_sizeGroup->setExclusive(true);
    for (int size = Twenty48Board::kMinSize; size <= Twenty48Board::kMaxSize; ++size) {
        auto* a = new QAction(tr("%1 × %1").arg(size), this);
        a->setObjectName(QStringLiteral("twenty48/size/%1").arg(size)); // untranslated: object name
        a->setToolTip(tr("Play on a board %1 squares a side").arg(size));
        a->setCheckable(true);
        a->setChecked(size == m_board.size());
        m_sizeGroup->addAction(a);
        connect(a, &QAction::triggered, this, [this, size] { setGridSize(size); });
        m_actions.append(a);
    }
}

void Twenty48View::setGridSize(int size)
{
    QSettings().setValue(sizeKey(), size);
    m_board.newGame(size);
    newGame();
}

void Twenty48View::newGame()
{
    cancelAnnouncements();
    m_board.newGame();
    stopAnimation();
    m_finished = false;
    m_resumed = false;
    m_setBest = false;
    m_undoAction->setEnabled(false);
    setFocus();
    update();
    refresh();
}

void Twenty48View::activate()
{
    setFocus();
    refresh();
}

void Twenty48View::deactivate()
{
    stopAnimation();
}

void Twenty48View::undo()
{
    if (!m_board.canUndo())
        return;
    // A push still sliding is settled first: what undo restores is the
    // board before it, and nothing of the push may go on moving.
    stopAnimation();
    cancelAnnouncements();
    m_board.undo();
    if (m_board.score() < Scores::instance().best(bestKey()))
        m_setBest = false;
    m_finished = false;
    m_undoAction->setEnabled(false);
    update();
    refresh();
}

// One push: slide, and only if something actually moved does a new tile
// appear. Spawning on a dead key would hand the player a tile for nothing,
// which is why slide() reports whether it moved anything.
void Twenty48View::push(Direction direction)
{
    const int highestBefore = *std::max_element(m_board.cells().begin(), m_board.cells().end());
    if (!m_board.slide(direction)) {
        // refresh() emits the sentence; the on-board caption is only redrawn by
        // a repaint, and nothing else schedules one on this path. Without the
        // update the play surface -- the one surface read during play -- keeps
        // showing the previous sentence while the status bar changes.
        refresh(tr("Nothing moves that way."));
        update();
        return;
    }

    m_board.spawn();
    // Saved the moment the score passes it, which is what the status line
    // already shows as Best -- so New Game and Undo never lose it (GHUB-0231).
    if (m_board.score() > 0 && Scores::instance().recordHigh(bestKey(), m_board.score()))
        m_setBest = true;
    m_undoAction->setEnabled(m_board.canUndo());
    Sound::instance().play(Sound::kCardPlace);
    startAnimation(highestBefore);
    update();
    refresh();
    checkEnd();
}

void Twenty48View::startAnimation(int highestBefore)
{
    stopAnimation();
    m_moves = m_board.lastMoves();
    m_spawned = m_board.lastSpawn();
    m_animating = true;
    m_since.start();

    // A milestone is a tile from 128 up that is bigger than any on the board
    // before this push. It bursts from its square, more for each doubling,
    // and from 2048 on it is named over the board as well.
    const int n = m_board.size();
    std::vector<bool> burst(std::size_t(n * n), false);
    std::uniform_real_distribution<double> angle(0.0, 2.0 * std::numbers::pi);
    std::uniform_real_distribution<double> speed(1.5, 4.5);
    std::uniform_real_distribution<double> life(0.5, 0.9);
    for (const Twenty48Board::TileMove& m : m_moves) {
        const int made = m.value * 2;
        if (!m.merged || made < kFirstMilestone || made <= highestBefore || burst[std::size_t(m.to)])
            continue;
        burst[std::size_t(m.to)] = true;
        const QPointF centre(m.to % n + 0.5, m.to / n + 0.5);
        const int doublings = powerOf(made) - powerOf(kFirstMilestone);
        m_rings.push_back({ centre, 1.0 + 0.3 * doublings, 0.0 });
        const int count = effects::particles(std::min(80, 14 + 6 * doublings));
        const QColor colours[] = { kGold, tileColour(made).lighter(120), QColor(0xff, 0xf6, 0xe0) };
        for (int i = 0; i < count; ++i) {
            const double a = angle(m_sparkRng);
            const double v = speed(m_sparkRng) * (1.0 + 0.15 * doublings);
            m_sparks.push_back({ centre, QPointF(std::cos(a) * v, std::sin(a) * v), colours[i % 3], 0.0,
                                 life(m_sparkRng) });
        }
        if (made >= Twenty48Board::kTarget) {
            m_banner = tr("%1!").arg(made);
            m_bannerAge = 0.0;
        }
    }
    m_sinceFrame.start();
    m_frameTimer->start();
}

void Twenty48View::stopAnimation()
{
    m_animating = false;
    m_moves.clear();
    m_spawned = -1;
    m_sparks.clear();
    m_rings.clear();
    m_banner.clear();
    m_frameTimer->stop();
}

bool Twenty48View::advanceForShot(int turns)
{
    // Driven through the rules alone: no sound, no slide, no burst.
    for (int i = 0; i < turns && m_board.canMove(); ++i) {
        for (const Direction d : { Direction::Down, Direction::Left, Direction::Right, Direction::Up }) {
            if (m_board.slide(d)) {
                m_board.spawn();
                break;
            }
        }
    }
    stopAnimation();
    m_resumed = true;
    m_undoAction->setEnabled(false);
    update();
    refresh();
    return true;
}

bool Twenty48View::hasPendingAnimation() const
{
    // The words over the board are left out: they are news that stays a
    // while, not a move still being drawn.
    return m_animating || !m_sparks.empty() || !m_rings.empty();
}

void Twenty48View::tickFrame()
{
    const double seconds = std::clamp(double(m_sinceFrame.restart()) / 1000.0, 0.0, 0.1);
    for (Spark& s : m_sparks) {
        s.age += seconds;
        s.at += s.velocity * seconds;
        s.velocity *= std::max(0.0, 1.0 - seconds * 3.0);
    }
    std::erase_if(m_sparks, [](const Spark& s) { return s.age >= s.life; });
    for (Ring& r : m_rings)
        r.age += seconds;
    std::erase_if(m_rings, [](const Ring& r) { return r.age >= kRingSeconds; });
    if (!m_banner.isEmpty()) {
        m_bannerAge += seconds;
        if (m_bannerAge >= kBannerSeconds)
            m_banner.clear();
    }
    if (m_animating && double(m_since.elapsed()) / 1000.0 >= kSlideSeconds + kPopSeconds) {
        m_animating = false;
        m_moves.clear();
        m_spawned = -1;
    }
    if (!m_animating && m_sparks.empty() && m_rings.empty() && m_banner.isEmpty())
        m_frameTimer->stop();
    update();
}

void Twenty48View::checkEnd()
{
    if (m_board.canMove() || m_finished)
        return;

    m_finished = true;
    Sound::instance().play(Sound::kLose);
    const bool newBest = m_setBest;
    refresh();

    announceEndLater(
        200, tr("No moves left"), tr("The board is stuck."),
        [this, newBest] {
            return newBest ? tr("Score: %1 — a new best!").arg(m_board.score())
                           : tr("Score: %1.   Best: %2.")
                                 .arg(m_board.score())
                                 .arg(Scores::instance().best(bestKey()));
        },
        tr("Play Again"), [this] { newGame(); });
}

void Twenty48View::refresh(const QString& message)
{
    int highest = 0;
    for (int v : m_board.cells())
        highest = std::max(highest, v);

    QString line = message.isEmpty()
        ? tr("%1   Score %2   Highest %3   Best %4")
              .arg(m_finished ? tr("Stuck")
                              : m_board.reachedTarget()
                          ? tr("Target reached — keep going!")
                          : tr("Slide with the arrow keys"))
              .arg(m_board.score())
              .arg(highest)
              .arg(std::max(Scores::instance().best(bestKey()), m_board.score()))
        : message;
    Q_EMIT statusChanged(line);
}

void Twenty48View::paintEvent(QPaintEvent*)
{
    QPainter p(this);
    p.setRenderHint(QPainter::Antialiasing, true);
    p.fillRect(rect(), palette().window());

    // The caption's strip comes off the height first, so the sentence sits
    // under the board rather than over the bottom row of tiles.
    const double band = captionBand(QRectF(rect()));
    const double side = std::min(double(width()), height() - band) - 32.0;
    const QRectF board((width() - side) / 2, (height() - band - side) / 2, side, side);
    const int n = m_board.size();

    QPainterPath boardPath;
    boardPath.addRoundedRect(board, side * 0.02, side * 0.02);
    p.fillPath(boardPath.translated(0, side * 0.006), QColor(0, 0, 0, 40));
    p.fillPath(boardPath, QColor(0xbb, 0xad, 0xa0));

    // The gaps narrow a little on the bigger boards, so the tiles keep room.
    const double gap = side * (n <= 4 ? 0.025 : 0.018);
    const double cell = (side - gap * (n + 1)) / n;
    const double pitch = cell + gap;
    const auto boxAt = [&](int square) {
        return QRectF(board.left() + gap + (square % n) * pitch, board.top() + gap + (square / n) * pitch, cell,
                      cell);
    };
    // A point in board squares, where (0.5, 0.5) is the first square's centre.
    const auto toScreen = [&](QPointF squares) {
        return QPointF(board.left() + gap + cell / 2 + (squares.x() - 0.5) * pitch,
                       board.top() + gap + cell / 2 + (squares.y() - 0.5) * pitch);
    };

    for (int square = 0; square < n * n; ++square) {
        QPainterPath path;
        path.addRoundedRect(boxAt(square), cell * 0.06, cell * 0.06);
        p.fillPath(path, QColor(0xcd, 0xc1, 0xb4));
    }

    const double t = m_animating ? double(m_since.elapsed()) / 1000.0 : kSlideSeconds + kPopSeconds;
    if (m_animating && t < kSlideSeconds) {
        // Every tile on its way from its old square to its new one, the new
        // tile not yet in.
        const double k = easeOut(t / kSlideSeconds);
        for (const Twenty48Board::TileMove& m : m_moves) {
            const QRectF from = boxAt(m.from);
            const QRectF to = boxAt(m.to);
            paintTile(p, from.translated((to.topLeft() - from.topLeft()) * k), m.value, 1.0);
        }
    } else {
        // Joined tiles swell and settle; the new tile grows in.
        const double u = m_animating ? std::clamp((t - kSlideSeconds) / kPopSeconds, 0.0, 1.0) : 1.0;
        std::vector<bool> joined(std::size_t(n * n), false);
        if (m_animating)
            for (const Twenty48Board::TileMove& m : m_moves)
                joined[std::size_t(m.to)] = joined[std::size_t(m.to)] || m.merged;
        const double swell = effects::motion(0.16) * std::sin(std::numbers::pi * u);
        for (int square = 0; square < n * n; ++square) {
            const int v = m_board.cells()[std::size_t(square)];
            if (v == 0)
                continue;
            double scale = 1.0;
            if (m_animating && square == m_spawned)
                scale = 0.3 + 0.7 * easeOut(u);
            else if (joined[std::size_t(square)])
                scale = 1.0 + swell;
            paintTile(p, boxAt(square), v, scale);
        }
    }

    // A milestone's ring and sparks.
    p.setBrush(Qt::NoBrush);
    for (const Ring& r : m_rings) {
        const double k = r.age / kRingSeconds;
        QColor c = kGold;
        c.setAlphaF(float(std::clamp(1.0 - k, 0.0, 1.0)));
        p.setPen(QPen(c, std::max(2.0, cell * 0.05)));
        const double radius = cell * (0.45 + 0.6 * r.size * easeOut(k) * effects::motion(1.0));
        p.drawEllipse(toScreen(r.at), radius, radius);
    }
    for (const Spark& s : m_sparks) {
        QColor c = s.colour;
        c.setAlphaF(float(std::clamp(1.0 - s.age / s.life, 0.0, 1.0)));
        p.setPen(QPen(c, std::max(2.0, cell * 0.035), Qt::SolidLine, Qt::RoundCap));
        p.drawLine(toScreen(s.at - s.velocity * 0.03), toScreen(s.at));
    }

    // From 2048 on, the tile is named over the board, and the game goes on.
    if (!m_banner.isEmpty()) {
        const double fade = std::clamp(std::min(m_bannerAge / 0.2, (kBannerSeconds - m_bannerAge) / 0.6), 0.0, 1.0);
        const QString lines[] = { m_banner, tr("Keep going") };
        const double sizes[] = { side * 0.16, side * 0.06 };
        const double tops[] = { board.top() + side * 0.30, board.top() + side * 0.50 };
        for (int i = 0; i < 2; ++i) {
            QFont f = font();
            f.setBold(true);
            f.setPixelSize(std::max(12, int(sizes[i])));
            p.setFont(f);
            const QRectF box(board.left(), tops[i], side, sizes[i] * 1.4);
            const double o = std::max(1.5, sizes[i] * 0.06);
            p.setPen(QColor(0x26, 0x23, 0x1d, int(220 * fade)));
            for (const QPointF d : { QPointF(-o, 0), QPointF(o, 0), QPointF(0, -o), QPointF(0, o),
                                     QPointF(-o, -o), QPointF(o, o), QPointF(-o, o), QPointF(o, -o) })
                p.drawText(box.translated(d), Qt::AlignCenter, lines[i]);
            QColor ink = i == 0 ? kGold.lighter(110) : kLightInk;
            ink.setAlphaF(float(fade));
            p.setPen(ink);
            p.drawText(box, Qt::AlignCenter, lines[i]);
        }
    }

    paintStatusCaption(p, QRectF(rect()));
}

void Twenty48View::paintTile(QPainter& p, const QRectF& box, int value, double scale) const
{
    p.save();
    p.translate(box.center());
    p.scale(scale, scale);
    const QRectF r(-box.width() / 2, -box.height() / 2, box.width(), box.height());
    QPainterPath path;
    path.addRoundedRect(r, r.width() * 0.06, r.width() * 0.06);
    p.fillPath(path.translated(0, r.height() * 0.03), QColor(0, 0, 0, 45));
    QLinearGradient face(r.topLeft(), r.bottomLeft());
    face.setColorAt(0.0, tileColour(value).lighter(106));
    face.setColorAt(1.0, tileColour(value).darker(103));
    p.fillPath(path, face);

    // The number sits below the die's strip, so the two never touch.
    p.setFont(cachedTileFont(value, box.width()));
    p.setPen(inkFor(value));
    p.drawText(r.adjusted(0, r.height() * 0.12, 0, 0), Qt::AlignCenter, QString::number(value));
    paintMark(p, r, value);
    p.restore();
}

void Twenty48View::paintMark(QPainter& p, const QRectF& tile, int value) const
{
    struct Face {
        QColor face;
        QColor pip;
    };
    static const Face kFaces[] = {
        { QColor(0xfa, 0xf6, 0xee), QColor(0x2a, 0x26, 0x20) },
        { QColor(0x2a, 0x26, 0x20), kGold },
        { kGold, QColor(0x2a, 0x26, 0x20) },
        { QColor(0xc0, 0x39, 0x2b), QColor(0xff, 0xff, 0xff) },
        { QColor(0x2f, 0x5d, 0x8a), QColor(0xff, 0xff, 0xff) },
    };
    const TileMark mark = tileMark(value);
    if (mark.pips == 0)
        return;
    const Face& f = kFaces[std::clamp(mark.tier, 0, int(std::size(kFaces)) - 1)];
    const double side = tile.width() * 0.2;
    const QRectF die(tile.left() + tile.width() * 0.06, tile.top() + tile.width() * 0.06, side, side);
    p.setPen(QPen(QColor(0, 0, 0, 120), std::max(1.0, side * 0.06)));
    p.setBrush(f.face);
    p.drawRoundedRect(die, side * 0.2, side * 0.2);

    // Where the pips go on a die, in quarters of its face.
    static const std::vector<QPointF> kPips[] = {
        { { 2, 2 } },
        { { 1, 1 }, { 3, 3 } },
        { { 1, 1 }, { 2, 2 }, { 3, 3 } },
        { { 1, 1 }, { 3, 1 }, { 1, 3 }, { 3, 3 } },
        { { 1, 1 }, { 3, 1 }, { 2, 2 }, { 1, 3 }, { 3, 3 } },
        { { 1, 1 }, { 1, 2 }, { 1, 3 }, { 3, 1 }, { 3, 2 }, { 3, 3 } },
    };
    p.setPen(Qt::NoPen);
    p.setBrush(f.pip);
    for (const QPointF& at : kPips[mark.pips - 1])
        p.drawEllipse(die.topLeft() + at * side / 4, side * 0.1, side * 0.1);
}

QFont Twenty48View::cachedTileFont(int value, double cell) const
{
    const bool legible = Legibility::instance().enabled();
    if (cell != m_fontsCell || legible != m_fontsLegible) {
        m_fonts.clear();
        m_fontsCell = cell;
        m_fontsLegible = legible;
    }
    const auto found = m_fonts.constFind(value);
    if (found != m_fonts.constEnd())
        return *found;
    const QFont f = tileFont(value, cell);
    m_fonts.insert(value, f);
    return f;
}

QFont Twenty48View::tileFont(int value, double cell) const
{
    const QString text = QString::number(value);
    QFont f = font();
    f.setBold(true);
    // Long numbers get a smaller face so 1024 still fits its tile.
    const double base = cell * (text.size() <= 2 ? 0.40 : text.size() == 3 ? 0.32 : 0.26);
    if (!Legibility::instance().enabled()) {
        f.setPointSizeF(base);
        // Five and six digits at that ratio run past the tile's edge, so a
        // number wider than most of its tile is shrunk until it fits.
        const double wide = QFontMetricsF(f).horizontalAdvance(text);
        const double fit = cell * 0.86;
        if (wide > fit)
            f.setPointSizeF(base * fit / wide);
        return f;
    }

    // How much of the tile the ink may take. Both are the whole answer to
    // "how big can this go": beyond them the number touches its own tile edge.
    const double room = cell * 0.82;
    const double tall = cell * 0.62;

    QFont probe = f;
    probe.setPointSizeF(100.0);
    const QFontMetricsF pm(probe);
    const double perPointWide = pm.horizontalAdvance(text) / 100.0;
    const double perPointTall = pm.tightBoundingRect(text).height() / 100.0;
    if (perPointWide <= 0.0 || perPointTall <= 0.0) {
        f.setPointSizeF(base);
        return f;
    }

    // The analytic answer, then a few steps down for the rounding analysis
    // cannot see — the metric is asked again at the size it will really be
    // drawn at, which is what a tuned ratio gets wrong on another platform.
    double points = std::min(room / perPointWide, tall / perPointTall);
    for (int step = 0; step < 8 && points > base; ++step) {
        f.setPointSizeF(points);
        const QFontMetricsF fm(f);
        if (fm.horizontalAdvance(text) <= room && fm.tightBoundingRect(text).height() <= tall)
            return f;
        points *= 0.96;
    }
    f.setPointSizeF(base);
    return f;
}

void Twenty48View::keyPressEvent(QKeyEvent* event)
{
    if (m_finished) {
        GameView::keyPressEvent(event);
        return;
    }

    Direction direction;
    switch (event->key()) {
    case Qt::Key_Left:  case Qt::Key_A: direction = Direction::Left; break;
    case Qt::Key_Right: case Qt::Key_D: direction = Direction::Right; break;
    case Qt::Key_Up:    case Qt::Key_W: direction = Direction::Up; break;
    case Qt::Key_Down:  case Qt::Key_S: direction = Direction::Down; break;
    default:
        GameView::keyPressEvent(event);
        return;
    }

    push(direction);
}

// ---------------------------------------------------------------------------
// Saving
// ---------------------------------------------------------------------------

// The tiles and the score, which is the whole game — 2048 keeps no move log.
// What stands in for a rules check on the way back in is that every tile has to
// be a power of two: nothing else can come out of a merge. The single undo step
// is not saved, the same way every other game here starts a resumed game with a
// fresh history. Four by four is written as it always was (version 1); another
// size writes version 2, which carries the size first (GHUB-0437).
QByteArray Twenty48View::saveState() const
{
    // Nothing worth coming back to: a board already stuck, or the opening two
    // tiles nobody has pushed yet. An empty state also clears the stored one.
    if (m_finished || (m_board.score() == 0 && !m_board.canUndo() && !m_resumed))
        return {};

    QByteArray blob;
    QDataStream out(&blob, QIODevice::WriteOnly);
    out.setVersion(QDataStream::Qt_6_0);
    if (m_board.size() == Twenty48Board::kSize)
        out << quint32(1);
    else
        out << quint32(2) << qint32(m_board.size());
    out << qint32(m_board.score()) << m_board.reachedTarget();
    for (int value : m_board.cells())
        out << qint32(value);
    return blob;
}

bool Twenty48View::restoreState(const QByteArray& blob)
{
    QDataStream in(blob);
    in.setVersion(QDataStream::Qt_6_0);
    quint32 version = 0;
    in >> version;
    qint32 size = Twenty48Board::kSize;
    if (version == 2)
        in >> size;
    else if (version != 1)
        return false;
    if (in.status() != QDataStream::Ok || size < Twenty48Board::kMinSize || size > Twenty48Board::kMaxSize)
        return false;
    qint32 score = 0;
    bool reachedTarget = false;
    in >> score >> reachedTarget;
    if (in.status() != QDataStream::Ok || score < 0)
        return false;

    // Read into a list of its own and hand it to the core, which is what
    // decides whether it is a board this game could have produced -- every tile
    // a power of two, because nothing else comes out of a merge. A blob that
    // turns out to be nonsense leaves the game already on screen alone.
    std::vector<int> cells(std::size_t(size * size), 0);
    for (int& cell : cells) {
        qint32 value = 0;
        in >> value;
        cell = value;
    }
    if (in.status() != QDataStream::Ok)
        return false;
    // Anything left after the last cell is not this format. Accepting it
    // means a blob that happens to start correctly is taken as a save, and
    // whatever follows is silently ignored (GHUB-0160).
    if (!in.atEnd())
        return false;
    // A stuck board is a finished game: saveState() writes nothing for one,
    // and restoring it left a board that never ended, since only a push checks.
    // Tried on a board of its own, so a refusal leaves this game alone.
    Twenty48Board probe;
    if (!probe.restore(size, cells, score, reachedTarget) || !probe.canMove())
        return false;
    if (!m_board.restore(size, cells, score, reachedTarget))
        return false;

    stopAnimation();
    const QString sizeName = QStringLiteral("twenty48/size/%1").arg(size); // untranslated: object name
    for (QAction* a : m_sizeGroup->actions())
        a->setChecked(a->objectName() == sizeName);
    m_finished = false;
    m_resumed = true;
    m_undoAction->setEnabled(false);
    update();
    refresh();
    return true;
}

// How to play (GHUB-0016). Written for this collection, from what this file and
// twenty48board.cpp actually do: merging and scoring are Twenty48Board::slide(),
// the new tile is spawn(), the end is canMove(), and the keys are
// keyPressEvent() and buildActions().
QString Twenty48View::rulesText() const
{
    return tr(
        "<h3>The aim</h3>"
        "<p>Slide numbered tiles together to build bigger numbers. "
        "Try to make a tile that reads 2048, then keep going for a higher score.</p>"

        "<h3>How it plays</h3>"
        "<ul>"
        "<li>The board is a square of four by four spaces. It starts with two tiles.</li>"
        "<li>The 3 × 3, 4 × 4, 5 × 5 and 6 × 6 buttons choose the size of the board. "
        "Picking one starts a new game. Each size keeps its own best score, "
        "and your choice is kept for next time.</li>"
        "<li>Each move pushes every tile as far as it will go in one direction. "
        "You see the tiles slide there, and joined tiles swell as they meet.</li>"
        "<li>Each tile shows its number and its own colour. A small die in its corner "
        "counts how many times 2 has doubled to make it: one pip for 2, two for 4, "
        "up to six for 64. From 128 the count starts again on a dark die, "
        "from 8192 on a gold one.</li>"
        "<li>Two tiles with the same number that meet join into one tile "
        "showing their sum. Two 8s make a 16.</li>"
        "<li>A tile joins only once in a move. Three equal tiles in a row "
        "make one bigger tile and leave one as it was.</li>"
        "<li>After each move, a new tile appears in an empty space. "
        "It is usually a 2, and now and then a 4.</li>"
        "<li>If nothing can move that way, nothing happens and no new tile appears.</li>"
        "<li>Every join adds the new tile's number to your score.</li>"
        "<li>A new biggest tile from 128 up bursts with sparks, bigger for bigger tiles. "
        "From 2048 its number is shown across the board.</li>"
        "<li>Making 2048 does not end the game. You can carry on playing, "
        "to 4096 and beyond. On the 3 × 3 board the biggest tile there is room for is 1024.</li>"
        "<li>The game ends when every space is full and no two touching tiles match.</li>"
        "<li>Your best score is saved the moment you pass it, so Undo and New Game "
        "never lose it. An unfinished game is kept too, "
        "and comes back when you return.</li>"
        "</ul>"

        "<h3>Controls</h3>"
        "<ul>"
        "<li>Arrow keys, or W, A, S and D: push the tiles up, left, down or right.</li>"
        "<li>Undo button, or Ctrl+Z: take back your last move. "
        "Only one move can be taken back.</li>"
        "<li>New Game button, or Ctrl+N: start again.</li>"
        "<li>3 × 3, 4 × 4, 5 × 5 or 6 × 6 button: start a new game on that size of board.</li>"
        "<li>The mouse is not used in this game.</li>"
        "</ul>");
}
