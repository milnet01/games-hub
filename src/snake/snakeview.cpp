#include "snakeview.h"

#include "effects.h"
#include "scores.h"
#include "sound.h"
#include "theme.h"

#include <QActionGroup>
#include <QKeyEvent>
#include <QPainter>
#include <QPainterPath>
#include <QPushButton>
#include <QSettings>
#include <QTimer>

#include <algorithm>
#include <cmath>
#include <numbers>

namespace {
// A function for the reason scores.h's own key helpers are: nothing is built
// at static-initialisation time, and QStringLiteral's data is static, so the
// copy this returns costs nothing.
QString speedKey() { return QStringLiteral("snake/start_speed"); } // untranslated: settings key
QString modeKey() { return QStringLiteral("snake/mode"); } // untranslated: settings key
constexpr QColor kBoardDark { 0x14, 0x30, 0x22 };
constexpr QColor kBoardLight { 0x18, 0x38, 0x28 };
constexpr QColor kApple { 0xe8, 0x51, 0x4f };
constexpr QColor kGold { 0xf4, 0xc4, 0x4e };
constexpr QColor kStone { 0x8a, 0x82, 0x74 };
constexpr QColor kOpenEdge { 0x7f, 0xd6, 0xe0 };

// The fastest the snake ever goes, however it started.
constexpr int kTopSpeedMs = 60;
// How long a meal's ring and points stay, in seconds.
constexpr double kMealSeconds = 0.9;
// The frame clock: smooth at 60 a second.
constexpr int kFrameMs = 16;

// Stored as words, so a reordered enum cannot change what a player chose.
struct SpeedName {
    SnakeView::StartSpeed speed;
    const char* stored;
    const char* label;
};
constexpr SpeedName kSpeeds[] = {
    { SnakeView::StartSpeed::Slow, "slow", QT_TRANSLATE_NOOP("SnakeView", "Slow") }, // untranslated: stored value
    { SnakeView::StartSpeed::Medium, "medium", QT_TRANSLATE_NOOP("SnakeView", "Medium") }, // untranslated: stored value
    { SnakeView::StartSpeed::Fast, "fast", QT_TRANSLATE_NOOP("SnakeView", "Fast") }, // untranslated: stored value
};

// The ways to play, stored by name as the speeds are.
struct ModeName {
    SnakeBoard::Mode mode;
    const char* stored;
    const char* label;
    const char* tip;
};
constexpr ModeName kModes[] = {
    { SnakeBoard::Mode::Walls, "walls", QT_TRANSLATE_NOOP("SnakeView", "Walls"), // untranslated: stored value
      QT_TRANSLATE_NOOP("SnakeView", "The classic game: a wall all round") },
    { SnakeBoard::Mode::Wrap, "wrap", QT_TRANSLATE_NOOP("SnakeView", "Wrap"), // untranslated: stored value
      QT_TRANSLATE_NOOP("SnakeView", "No walls: leave one edge and come back in at the other") },
    { SnakeBoard::Mode::Blocks, "blocks", QT_TRANSLATE_NOOP("SnakeView", "Blocks"), // untranslated: stored value
      QT_TRANSLATE_NOOP("SnakeView", "Stone blocks to steer round") },
    { SnakeBoard::Mode::Bonus, "bonus", QT_TRANSLATE_NOOP("SnakeView", "Bonus"), // untranslated: stored value
      QT_TRANSLATE_NOOP("SnakeView", "A gold star now and then, gone if not eaten soon") },
};
}

QString SnakeView::bestKeyFor(SnakeBoard::Mode mode)
{
    // Walls is the game Snake always was, so it keeps the key its best score
    // has always been under.
    for (const ModeName& m : kModes)
        if (m.mode == mode && mode != SnakeBoard::Mode::Walls)
            return QStringLiteral("snake/best_score_") + QLatin1String(m.stored); // untranslated: settings key
    return QStringLiteral("snake/best_score"); // untranslated: settings key
}

int SnakeView::startIntervalMs(StartSpeed speed)
{
    switch (speed) {
    case StartSpeed::Slow:
        return 190;
    case StartSpeed::Fast:
        return 95;
    case StartSpeed::Medium:
        break;
    }
    return 130;
}

SnakeView::SnakeView(QWidget* parent)
    : GameView(parent)
{
    setMinimumSize(SnakeView::minimumSizeHint());
    setFocusPolicy(Qt::StrongFocus);

    const QString stored = QSettings().value(speedKey()).toString();
    for (const SpeedName& s : kSpeeds)
        if (stored == QLatin1String(s.stored))
            m_startSpeed = s.speed;
    const QString storedMode = QSettings().value(modeKey()).toString();
    for (const ModeName& m : kModes)
        if (storedMode == QLatin1String(m.stored))
            m_board.setMode(m.mode);

    m_timer = new QTimer(this);
    connect(m_timer, &QTimer::timeout, this, &SnakeView::step);
    m_frameTimer = new QTimer(this);
    m_frameTimer->setInterval(kFrameMs);
    connect(m_frameTimer, &QTimer::timeout, this, &SnakeView::tickFrame);

    buildActions();
    newGame();
}

void SnakeView::buildActions()
{
    auto* newAction = new QAction(tr("New Game"), this);
    newAction->setShortcut(QKeySequence::New);
    connect(newAction, &QAction::triggered, this, &SnakeView::newGame);
    m_actions.append(newAction);

    auto* pause = new QAction(tr("Pause"), this);
    m_pause = pause;
    pause->setCheckable(true);
    pause->setShortcut(QKeySequence(Qt::Key_Space));
    connect(pause, &QAction::toggled, this, [this](bool on) {
        m_running = !on && m_started && !m_board.over();
        if (m_running)
            startClocks();
        else
            stopClocks();
        refresh();
        // The timer has just stopped, so nothing else will repaint: without
        // this the board caption still reads "Go" for the whole pause.
        update();
    });
    m_actions.append(pause);

    auto* separator = new QAction(this);
    separator->setSeparator(true);
    m_actions.append(separator);

    // How fast a new game sets off. Picking one starts a new game at that
    // speed, as Minesweeper's sizes do.
    m_speedGroup = new QActionGroup(this);
    m_speedGroup->setExclusive(true);
    for (const SpeedName& s : kSpeeds) {
        auto* a = new QAction(tr(s.label), this);
        a->setObjectName(QStringLiteral("snake/speed/") + QLatin1String(s.stored)); // untranslated: object name
        a->setToolTip(tr("How fast a new game sets off"));
        a->setCheckable(true);
        a->setChecked(s.speed == m_startSpeed);
        m_speedGroup->addAction(a);
        const StartSpeed speed = s.speed;
        connect(a, &QAction::triggered, this, [this, speed] { setStartSpeed(speed); });
        m_actions.append(a);
    }

    auto* modeSeparator = new QAction(this);
    modeSeparator->setSeparator(true);
    m_actions.append(modeSeparator);

    // The way to play. Picking one starts a new game in it.
    m_modeGroup = new QActionGroup(this);
    m_modeGroup->setExclusive(true);
    for (const ModeName& m : kModes) {
        auto* a = new QAction(tr(m.label), this);
        a->setObjectName(QStringLiteral("snake/mode/") + QLatin1String(m.stored)); // untranslated: object name
        a->setToolTip(tr(m.tip));
        a->setCheckable(true);
        a->setChecked(m.mode == m_board.mode());
        m_modeGroup->addAction(a);
        const SnakeBoard::Mode mode = m.mode;
        connect(a, &QAction::triggered, this, [this, mode] { setMode(mode); });
        m_actions.append(a);
    }
}

void SnakeView::setMode(SnakeBoard::Mode mode)
{
    m_board.setMode(mode);
    for (const ModeName& m : kModes)
        if (m.mode == mode)
            QSettings().setValue(modeKey(), QLatin1String(m.stored));
    newGame();
}

void SnakeView::setStartSpeed(StartSpeed speed)
{
    m_startSpeed = speed;
    for (const SpeedName& s : kSpeeds)
        if (s.speed == speed)
            QSettings().setValue(speedKey(), QLatin1String(s.stored));
    newGame();
}

void SnakeView::newGame()
{
    cancelAnnouncements();
    m_board.newGame();
    m_speedMs = startIntervalMs(m_startSpeed);
    m_started = false;
    m_running = false;
    stopClocks();
    m_from.assign(m_board.snake().begin(), m_board.snake().end());
    m_sparks.clear();
    m_meals.clear();
    // A new game starts unpaused. Left ticked, the button read Paused over a
    // running snake and the next Space only unticked it (GHUB-0230).
    m_pause->setChecked(false);
    setFocus();
    update();
    refresh();
}

void SnakeView::startClocks()
{
    m_timer->start(m_speedMs);
    m_sinceFrame.start();
    m_frameTimer->start();
}

void SnakeView::stopClocks()
{
    m_timer->stop();
    m_frameTimer->stop();
}

void SnakeView::activate()
{
    setFocus();
    // A game you paused stays paused when you come back to it (GHUB-0230).
    if (m_started && !m_board.over() && !m_pause->isChecked()) {
        m_running = true;
        startClocks();
    }
    refresh();
}

void SnakeView::deactivate()
{
    m_running = false;
    stopClocks();
}

void SnakeView::pauseForDialog()
{
    if (m_running)
        m_pause->setChecked(true);
}

void SnakeView::step()
{
    const std::deque<QPoint> before = m_board.snake();
    const QPoint food = m_board.food();
    const QPoint star = m_board.bonus();
    const SnakeBoard::Step result = m_board.step();
    switch (result) {
    case SnakeBoard::Step::Died:
    case SnakeBoard::Step::Won:
        gameOver();
        return;
    case SnakeBoard::Step::Ate:
    case SnakeBoard::Step::AteBonus:
        Sound::instance().play(Sound::kDig);
        if (result == SnakeBoard::Step::AteBonus)
            mealBurst(star, SnakeBoard::kBonusScore, true);
        else
            mealBurst(food, SnakeBoard::kFoodScore, false);
        // Speed up gently, with a floor so it stays playable. How fast the
        // snake moves is the view's business; the core only says it ate.
        m_speedMs = std::max(kTopSpeedMs, m_speedMs - 3);
        m_timer->setInterval(m_speedMs);
        break;
    case SnakeBoard::Step::Moved:
        break;
    }

    // Each segment glides from where it stood to where the rules put it.
    // A segment the meal added grows out of the old tail.
    const std::deque<QPoint>& now = m_board.snake();
    m_from.resize(now.size());
    for (std::size_t i = 0; i < now.size(); ++i)
        m_from[i] = QPointF(i < before.size() ? before[i] : before.back());
    m_sinceStep.start();

    update();
    refresh();
}

QPointF SnakeView::segmentShownAt(int index, double progress) const
{
    const std::deque<QPoint>& body = m_board.snake();
    const QPointF to(body[std::size_t(index)]);
    QPointF from = std::size_t(index) < m_from.size() ? m_from[std::size_t(index)] : to;
    // Through an edge in Wrap: glide in from just past the opposite edge, as
    // if the grid ran on.
    if (from.x() - to.x() > 1.5)
        from.rx() -= kGridWidth;
    else if (to.x() - from.x() > 1.5)
        from.rx() += kGridWidth;
    if (from.y() - to.y() > 1.5)
        from.ry() -= kGridHeight;
    else if (to.y() - from.y() > 1.5)
        from.ry() += kGridHeight;
    return from + (to - from) * std::clamp(progress, 0.0, 1.0);
}

double SnakeView::glideProgress() const
{
    if (!m_running || m_board.over() || !m_sinceStep.isValid())
        return 1.0;
    return std::clamp(double(m_sinceStep.elapsed()) / double(m_speedMs), 0.0, 1.0);
}

void SnakeView::mealBurst(QPoint cell, int points, bool star)
{
    const QPointF centre = QPointF(cell) + QPointF(0.5, 0.5);
    m_meals.push_back({ centre, points, 0.0 });

    std::uniform_real_distribution<double> angle(0.0, 2.0 * std::numbers::pi);
    std::uniform_real_distribution<double> speed(2.5, 6.5);
    std::uniform_real_distribution<double> life(0.4, 0.75);
    const QColor colours[] = { star ? kGold.lighter(130) : kApple, kGold, QColor(0x8c, 0xd9, 0x6a) };
    const int count = effects::particles(star ? 30 : 18);
    for (int i = 0; i < count; ++i) {
        const double a = angle(m_sparkRng);
        const double v = speed(m_sparkRng);
        m_sparks.push_back({ centre, QPointF(std::cos(a) * v, std::sin(a) * v), colours[i % 3], 0.0,
                             life(m_sparkRng) });
    }
}

void SnakeView::tickFrame()
{
    const double seconds = std::clamp(double(m_sinceFrame.restart()) / 1000.0, 0.0, 0.1);
    for (Spark& s : m_sparks) {
        s.age += seconds;
        s.at += s.velocity * seconds;
        s.velocity *= std::max(0.0, 1.0 - seconds * 4.0);
    }
    std::erase_if(m_sparks, [](const Spark& s) { return s.age >= s.life; });
    for (Meal& m : m_meals)
        m.age += seconds;
    std::erase_if(m_meals, [](const Meal& m) { return m.age >= kMealSeconds; });
    update();
}

bool SnakeView::advanceForShot(int turns)
{
    // Driven through the rules alone, so no sound plays, no burst is thrown
    // and no clock runs: the picture is of the board after `turns` steps.
    stopClocks();
    m_running = false;
    if (turns > 0)
        m_started = true;
    for (int i = 0; i < turns && !m_board.over(); ++i) {
        m_board.turn(m_board.pilot());
        m_board.step();
    }
    m_from.assign(m_board.snake().begin(), m_board.snake().end());
    m_sparks.clear();
    m_meals.clear();
    update();
    refresh();
    return true;
}

void SnakeView::gameOver()
{
    m_running = false;
    stopClocks();
    m_sparks.clear();
    m_meals.clear();
    m_from.assign(m_board.snake().begin(), m_board.snake().end());
    const bool won = m_board.won();
    Sound::instance().play(won ? Sound::kWin : Sound::kLose);
    const bool newBest = m_board.score() > 0 && Scores::instance().recordHigh(bestKey(), m_board.score());
    update();
    refresh();

    announceEndLater(
        200, won ? tr("You win") : tr("Game over"),
        won ? tr("The snake fills the whole board.") : tr("The snake stopped."),
        [this, newBest] {
            return newBest ? tr("Score: %1 — a new best!").arg(m_board.score())
                           : tr("Score: %1.   Best: %2.")
                                 .arg(m_board.score())
                                 .arg(Scores::instance().best(bestKey()));
        },
        tr("Play Again"), [this] { newGame(); });
}

void SnakeView::refresh()
{
    m_pause->setEnabled(m_started && !m_board.over());
    QString state;
    if (m_board.won())
        state = tr("You win");
    else if (m_board.dead())
        state = tr("Game over");
    else if (!m_started)
        state = tr("Press an arrow key to start");
    else if (!m_running)
        state = tr("Paused");
    else
        state = tr("Go");

    Q_EMIT statusChanged(tr("%1   Score %2   Length %3   Best %4")
                             .arg(state)
                             .arg(m_board.score())
                             .arg(m_board.snake().size())
                             .arg(std::max(Scores::instance().best(bestKey()), m_board.score())));
}

double SnakeView::cellSize() const
{
    // The caption's strip comes off the height before the cells are sized.
    return std::max(6.0, std::floor(std::min(
                             (width() - 24.0) / kGridWidth,
                             (height() - 24.0 - captionBand(QRectF(rect()))) / kGridHeight)));
}

QRect SnakeView::boardRect() const
{
    const int w = int(cellSize()) * kGridWidth;
    const int h = int(cellSize()) * kGridHeight;
    const int band = int(captionBand(QRectF(rect())));
    return { (width() - w) / 2, (height() - band - h) / 2, w, h };
}

void SnakeView::paintBackground(QPainter& p, const QRect& board, double cell)
{
    // The frame and the chequer never move, so they are drawn once per size
    // and copied each frame: the glide repaints sixty times a second.
    const double ratio = devicePixelRatioF();
    const QSize pixels = (QSizeF(size()) * ratio).toSize();
    if (m_background.size() != pixels || m_backgroundBoard != board) {
        m_backgroundBoard = board;
        m_background = QPixmap(pixels);
        m_background.setDevicePixelRatio(ratio);
        m_background.fill(palette().window().color());
        QPainter g(&m_background);
        g.setRenderHint(QPainter::Antialiasing, true);
        Theme::paintWoodFrame(g, board, 8, 6);
        // A faint chequer, which makes the snake's movement easy to read.
        for (int x = 0; x < kGridWidth; ++x)
            for (int y = 0; y < kGridHeight; ++y)
                g.fillRect(QRectF(board.x() + x * cell, board.y() + y * cell, cell, cell),
                           ((x + y) % 2) ? kBoardLight : kBoardDark);
    }
    p.drawPixmap(0, 0, m_background);
}

void SnakeView::paintFood(QPainter& p, const QRect& board, double cell) const
{
    const QPoint food = m_board.food();
    const QPointF centre(board.x() + (food.x() + 0.5) * cell, board.y() + (food.y() + 0.55) * cell);
    const double radius = cell * 0.32;
    Theme::paintContactShadow(p, centre + QPointF(0, cell * 0.04), radius);

    // A round apple, lit from the upper left, with a stem and a leaf.
    QRadialGradient skin(centre - QPointF(radius * 0.35, radius * 0.4), radius * 1.3);
    skin.setColorAt(0.0, kApple.lighter(135));
    skin.setColorAt(0.6, kApple);
    skin.setColorAt(1.0, kApple.darker(140));
    p.setPen(QPen(QColor(0x5a, 0x12, 0x12), std::max(1.0, cell * 0.03)));
    p.setBrush(skin);
    p.drawEllipse(centre, radius, radius * 0.95);

    const QPointF top = centre - QPointF(0, radius * 0.9);
    p.setPen(QPen(QColor(0x5b, 0x3a, 0x1e), std::max(1.5, cell * 0.06), Qt::SolidLine, Qt::RoundCap));
    p.drawLine(top, top + QPointF(cell * 0.04, -cell * 0.14));
    QPainterPath leaf;
    const QPointF base = top + QPointF(cell * 0.03, -cell * 0.08);
    leaf.moveTo(base);
    leaf.quadTo(base + QPointF(cell * 0.12, -cell * 0.14), base + QPointF(cell * 0.24, -cell * 0.04));
    leaf.quadTo(base + QPointF(cell * 0.12, cell * 0.04), base);
    p.setPen(Qt::NoPen);
    p.setBrush(QColor(0x6c, 0xc0, 0x4a));
    p.drawPath(leaf);

    p.setBrush(QColor(255, 255, 255, 120));
    p.drawEllipse(centre - QPointF(radius * 0.38, radius * 0.38), radius * 0.22, radius * 0.15);
}

void SnakeView::paintBlocks(QPainter& p, const QRect& board, double cell) const
{
    // Raised stone, lit from above, each with a cross cut into it: a block is
    // told by its shape and its mark as well as its colour.
    for (const QPoint b : m_board.blocks()) {
        const QRectF box(board.x() + b.x() * cell + cell * 0.04, board.y() + b.y() * cell + cell * 0.04,
                         cell * 0.92, cell * 0.92);
        QLinearGradient face(box.topLeft(), box.bottomLeft());
        face.setColorAt(0.0, kStone.lighter(125));
        face.setColorAt(1.0, kStone.darker(130));
        p.setPen(QPen(QColor(0x2a, 0x26, 0x20), std::max(1.0, cell * 0.04)));
        p.setBrush(face);
        p.drawRoundedRect(box, cell * 0.12, cell * 0.12);
        const QRectF cut = box.adjusted(cell * 0.26, cell * 0.26, -cell * 0.26, -cell * 0.26);
        p.setPen(QPen(QColor(0x3a, 0x34, 0x2c, 200), std::max(1.0, cell * 0.07), Qt::SolidLine, Qt::RoundCap));
        p.drawLine(cut.topLeft(), cut.bottomRight());
        p.drawLine(cut.topRight(), cut.bottomLeft());
    }
}

void SnakeView::paintStar(QPainter& p, const QRect& board, double cell) const
{
    if (!m_board.hasBonus())
        return;
    const QPoint at = m_board.bonus();
    const QPointF centre(board.x() + (at.x() + 0.5) * cell, board.y() + (at.y() + 0.5) * cell);
    const double outer = cell * 0.40;
    QPainterPath star;
    for (int i = 0; i < 10; ++i) {
        const double angle = -std::numbers::pi / 2 + i * std::numbers::pi / 5;
        const double r = (i % 2 == 0) ? outer : outer * 0.45;
        const QPointF point = centre + QPointF(std::cos(angle) * r, std::sin(angle) * r);
        if (i == 0)
            star.moveTo(point);
        else
            star.lineTo(point);
    }
    star.closeSubpath();
    Theme::paintContactShadow(p, centre + QPointF(0, cell * 0.05), outer * 0.8);
    QRadialGradient shine(centre - QPointF(outer * 0.3, outer * 0.3), outer * 1.4);
    shine.setColorAt(0.0, kGold.lighter(140));
    shine.setColorAt(1.0, kGold.darker(115));
    p.setPen(QPen(QColor(0x5a, 0x40, 0x08), std::max(1.0, cell * 0.04)));
    p.setBrush(shine);
    p.drawPath(star);

    // Its time, as a ring that shrinks as the steps run out, and turns red
    // for the last few.
    const double left = double(m_board.bonusStepsLeft()) / double(SnakeBoard::kBonusSteps);
    const bool hurry = m_board.bonusStepsLeft() <= 10;
    p.setBrush(Qt::NoBrush);
    p.setPen(QPen(QColor(0, 0, 0, 90), std::max(1.5, cell * 0.08)));
    const QRectF ring(centre - QPointF(cell * 0.48, cell * 0.48), QSizeF(cell * 0.96, cell * 0.96));
    p.drawEllipse(ring);
    p.setPen(QPen(hurry ? QColor(0xff, 0x6a, 0x5a) : QColor(0xff, 0xf4, 0xd0), std::max(1.5, cell * 0.08),
                  Qt::SolidLine, Qt::RoundCap));
    p.drawArc(ring, 90 * 16, int(360 * 16 * left));
}

void SnakeView::paintOpenEdges(QPainter& p, const QRect& board, double cell) const
{
    // Wrap has no walls: a dashed bright edge says the way through is open.
    if (m_board.mode() != SnakeBoard::Mode::Wrap)
        return;
    const double w = std::max(2.0, cell * 0.08);
    QPen pen(kOpenEdge, w, Qt::CustomDashLine, Qt::FlatCap);
    pen.setDashPattern({ 3.0, 2.0 });
    p.setPen(pen);
    p.setBrush(Qt::NoBrush);
    p.drawRect(QRectF(board).adjusted(w / 2, w / 2, -w / 2, -w / 2));
}

void SnakeView::paintSnake(QPainter& p, const QRect& board, double cell) const
{
    const std::deque<QPoint>& body = m_board.snake();
    const int n = int(body.size());
    const double progress = glideProgress();
    std::vector<QPointF> at(static_cast<std::size_t>(n));
    for (int i = 0; i < n; ++i)
        at[std::size_t(i)] = QPointF(board.topLeft()) + (segmentShownAt(i, progress) + QPointF(0.5, 0.5)) * cell;

    const bool dead = m_board.dead();
    const auto tint = [&](double t) {
        return dead ? QColor::fromHsvF(0.0f, 0.35f, float(0.72 - t * 0.30))
                    : QColor::fromHsvF(0.33f, 0.58f, float(0.86 - t * 0.36));
    };
    const double width = cell * 0.78;
    // Two segments a square apart are one body; further apart, the snake
    // has gone through the edge and the two halves are drawn apart.
    const auto joined = [&](int i) {
        return QLineF(at[std::size_t(i)], at[std::size_t(i - 1)]).length() < cell * 1.5;
    };

    // The body is one stroke from the head to the last joint, so no joint
    // shows a seam, shaded from head to tail. The last segment narrows to a
    // tip on its own.
    QPainterPath spine;
    spine.moveTo(at.front());
    for (int i = 1; i < n - 1; ++i) {
        if (joined(i))
            spine.lineTo(at[std::size_t(i)]);
        else
            spine.moveTo(at[std::size_t(i)]);
    }
    QPainterPath tip;
    if (n >= 2 && joined(n - 1)) {
        const QPointF a = at[std::size_t(n - 2)];
        const QPointF b = at[std::size_t(n - 1)];
        const QLineF line(a, b);
        if (line.length() > 0.01) {
            const QPointF along = (b - a) / line.length();
            const QPointF across(-along.y(), along.x());
            const double narrow = width * 0.42;
            tip.moveTo(a + across * width / 2);
            tip.lineTo(b + across * narrow / 2);
            tip.lineTo(b - across * narrow / 2);
            tip.lineTo(a - across * width / 2);
            tip.closeSubpath();
            // The rounded end, as its own shape: added to the same path, its
            // opposite winding cut a hole in the tip.
            QPainterPath end;
            end.addEllipse(b, narrow / 2, narrow / 2);
            tip = tip.united(end);
        }
    }
    QLinearGradient shade(at.front(), at.back());
    shade.setColorAt(0.0, tint(0.0));
    shade.setColorAt(1.0, tint(1.0));
    const auto stroke = [&](const QBrush& brush, double w) {
        p.setPen(QPen(brush, w, Qt::SolidLine, Qt::RoundCap, Qt::RoundJoin));
        p.setBrush(Qt::NoBrush);
    };

    // A soft shadow under the whole body, then the body over it.
    const QPointF drop(cell * 0.05, cell * 0.08);
    stroke(QColor(0, 0, 0, 70), width);
    p.drawPath(spine.translated(drop));
    p.setPen(Qt::NoPen);
    p.setBrush(QColor(0, 0, 0, 70));
    p.drawPath(tip.translated(drop));
    stroke(shade, width);
    p.drawPath(spine);
    p.setPen(Qt::NoPen);
    p.setBrush(shade);
    p.drawPath(tip);

    // A darker scale on every other segment: the pattern travels with the
    // body, so even a straight run reads as moving.
    for (int i = 2; i < n - 1; i += 2) {
        p.setBrush(tint(double(i) / double(n - 1)).darker(118));
        p.drawEllipse(at[std::size_t(i)], width * 0.17, width * 0.17);
    }
    // A sheen along the back.
    stroke(QColor(255, 255, 255, 40), width * 0.24);
    p.drawPath(spine.translated(-cell * 0.09, -cell * 0.11));

    // The head, a little wider than the body, with eyes looking the way it
    // is travelling.
    const QPointF head = at.front();
    const double radius = cell * 0.46;
    Theme::paintContactShadow(p, head + drop, radius);
    QRadialGradient face(head - QPointF(radius * 0.3, radius * 0.35), radius * 1.4);
    face.setColorAt(0.0, tint(0.0).lighter(135));
    face.setColorAt(1.0, tint(0.0));
    p.setPen(QPen(QColor(0, 0, 0, 70), std::max(1.0, cell * 0.03)));
    p.setBrush(face);
    p.drawEllipse(head, radius, radius);

    const QPoint facing = m_board.direction();
    const QPointF along(facing.x() * cell * 0.16, facing.y() * cell * 0.16);
    const QPointF side(-facing.y() * cell * 0.15, facing.x() * cell * 0.15);
    p.setPen(Qt::NoPen);
    p.setBrush(Qt::white);
    p.drawEllipse(head + along + side, cell * 0.10, cell * 0.10);
    p.drawEllipse(head + along - side, cell * 0.10, cell * 0.10);
    p.setBrush(QColor(0x20, 0x20, 0x20));
    p.drawEllipse(head + along * 1.35 + side, cell * 0.05, cell * 0.05);
    p.drawEllipse(head + along * 1.35 - side, cell * 0.05, cell * 0.05);
}

void SnakeView::paintMealEffects(QPainter& p, const QRect& board, double cell) const
{
    const auto toScreen = [&](QPointF cells) { return QPointF(board.topLeft()) + cells * cell; };
    for (const Spark& s : m_sparks) {
        QColor c = s.colour;
        c.setAlphaF(float(std::clamp(1.0 - s.age / s.life, 0.0, 1.0)));
        p.setPen(QPen(c, std::max(1.5, cell * 0.08), Qt::SolidLine, Qt::RoundCap));
        p.drawLine(toScreen(s.at - s.velocity * 0.035), toScreen(s.at));
    }
    for (const Meal& m : m_meals) {
        const double t = m.age / kMealSeconds;
        const QPointF at = toScreen(m.at);
        // A ring opening out from the apple: decoration, so the Effects
        // setting can still it.
        const double ring = effects::motion(1.0);
        if (ring > 0.0) {
            QColor c = kGold;
            c.setAlphaF(float(std::clamp(1.0 - t * 1.6, 0.0, 1.0)));
            p.setPen(QPen(c, std::max(1.5, cell * 0.08)));
            p.setBrush(Qt::NoBrush);
            const double r = cell * (0.35 + 0.9 * std::min(1.0, t * 1.6) * ring);
            p.drawEllipse(at, r, r);
        }
        // The points, which are news rather than decoration, rise from it
        // whatever the setting, outlined so they read over the snake.
        QFont f = font();
        f.setBold(true);
        f.setPixelSize(std::max(10, int(cell * 0.62)));
        p.setFont(f);
        const QString text = tr("+%1").arg(m.points);
        const QPointF rise(0, -cell * (0.6 + effects::motion(0.8) * t));
        const QRectF box(at + rise - QPointF(cell * 1.5, cell * 0.5), QSizeF(cell * 3.0, cell));
        const float fade = float(std::clamp((1.0 - t) / 0.4, 0.0, 1.0));
        const double o = std::max(1.0, cell * 0.04);
        p.setPen(QColor(0x08, 0x10, 0x0a, int(220 * fade)));
        for (const QPointF d : { QPointF(-o, 0), QPointF(o, 0), QPointF(0, -o), QPointF(0, o) })
            p.drawText(box.translated(d), Qt::AlignCenter, text);
        QColor ink = kGold.lighter(115);
        ink.setAlphaF(fade);
        p.setPen(ink);
        p.drawText(box, Qt::AlignCenter, text);
    }
}

void SnakeView::paintEvent(QPaintEvent*)
{
    QPainter p(this);
    p.setRenderHint(QPainter::Antialiasing, true);

    const QRect r = boardRect();
    const double cell = cellSize();
    paintBackground(p, r, cell);

    p.save();
    p.setClipRect(r);
    paintBlocks(p, r, cell);
    paintFood(p, r, cell);
    paintStar(p, r, cell);
    paintSnake(p, r, cell);
    paintMealEffects(p, r, cell);
    paintOpenEdges(p, r, cell);
    p.restore();

    // The score and "game over" are written on the board itself.
    paintStatusCaption(p, QRectF(rect()));
}

void SnakeView::keyPressEvent(QKeyEvent* event)
{
    QPoint wanted;
    switch (event->key()) {
    case Qt::Key_Left:  case Qt::Key_A: wanted = { -1, 0 }; break;
    case Qt::Key_Right: case Qt::Key_D: wanted = { 1, 0 }; break;
    case Qt::Key_Up:    case Qt::Key_W: wanted = { 0, -1 }; break;
    case Qt::Key_Down:  case Qt::Key_S: wanted = { 0, 1 }; break;
    default:
        GameView::keyPressEvent(event);
        return;
    }

    // Paused, a turn is ignored rather than saved up: two of them waiting
    // could steer the snake into a wall the moment play resumes (GHUB-0230).
    if (m_pause->isChecked())
        return;

    // The core decides whether the turn is legal; a reversal into your own
    // neck is refused there rather than here.
    if (!m_board.turn(wanted))
        return;

    if (!m_started && !m_board.over()) {
        m_started = true;
        m_running = true;
        startClocks();
        refresh();
    }
}

// How to play (GHUB-0016). Written for this collection, from what this file and
// snakeboard.cpp actually do: the scoring is SnakeBoard::kFoodScore, the speed-up
// is step(), and the keys are keyPressEvent() and buildActions().
QString SnakeView::rulesText() const
{
    return tr(
        "<h3>The aim</h3>"
        "<p>Steer the snake to the red apples. Each one makes it longer. "
        "Keep going for as long as you can without crashing.</p>"

        "<h3>How it plays</h3>"
        "<ul>"
        "<li>The snake lives on a grid. In most ways to play there is a wall all round it.</li>"
        "<li>It waits at the start. It sets off when you press a direction key.</li>"
        "<li>Once moving, it never stops. You only choose which way it turns.</li>"
        "<li>It cannot turn straight back on itself. That key is ignored.</li>"
        "<li>Each apple is worth 10 points. The snake grows by one square, "
        "and a new apple appears in an empty square.</li>"
        "<li>Each apple also makes the snake a little faster, "
        "up to a top speed.</li>"
        "<li>Slow, Medium and Fast choose how fast a new game sets off. "
        "Picking one starts a new game. Your choice is kept for next time.</li>"
        "<li>The game ends when the head hits the wall, a block or the snake's own body. "
        "The square the tail is just leaving is safe to move into.</li>"
        "<li>A snake that fills the whole board wins the game.</li>"
        "<li>Your best score is kept. The end of each game shows your score "
        "and your best.</li>"
        "<li>If you leave Snake for another game, it pauses. "
        "It carries on when you come back, unless you had paused it "
        "yourself; then it waits for you to press Space.</li>"
        "<li>While the game is paused, the arrow keys do nothing.</li>"
        "</ul>"

        "<h3>Ways to play</h3>"
        "<ul>"
        "<li><b>Walls</b>: the classic game, with a wall all round.</li>"
        "<li><b>Wrap</b>: no walls. Leave one edge and you come back in at the opposite edge. "
        "A dashed bright edge shows the way through.</li>"
        "<li><b>Blocks</b>: grey stone blocks, each marked with a cross, are laid on the board. "
        "Hitting one ends the game. They never stand in the snake's way at the start, "
        "and every open square can be reached.</li>"
        "<li><b>Bonus</b>: after every four apples a gold star appears. It is worth 50 points "
        "and makes the snake one square longer. The ring round it shrinks as its time runs out, "
        "and turns red near the end. After 40 steps it is gone.</li>"
        "<li>Each way to play keeps its own best score. Picking one starts a new game, "
        "and your choice is kept for next time.</li>"
        "</ul>"

        "<h3>Controls</h3>"
        "<ul>"
        "<li>Arrow keys, or W, A, S and D: turn the snake up, left, down and right.</li>"
        "<li>You can press two turns quickly, one after the other, to take a tight corner. "
        "The snake takes them in order.</li>"
        "<li>Space, or the Pause button: pause, and press again to carry on.</li>"
        "<li>New Game button, or Ctrl+N: start again.</li>"
        "<li>Slow, Medium or Fast button: start a new game at that speed.</li>"
        "<li>Walls, Wrap, Blocks or Bonus button: start a new game that way.</li>"
        "<li>The mouse is not used in this game.</li>"
        "</ul>");
}
