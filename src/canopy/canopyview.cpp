#include "canopyview.h"

#include "canopyart.h"
#include "effects.h"
#include "legibility.h"
#include "runner/bands.h"
#include "runner/framepacer.h"
#include "runner/runnerchrome.h"

#include <QKeyEvent>
#include <QPainter>

#include <algorithm>
#include <cmath>
#include <numbers>

namespace {
using namespace CanopyArt;
using Field = CanopyField;
using RunnerChrome::fraction;
constexpr double kBack = 2.2;
constexpr double kHeight = 2.15;
constexpr double kBank = 4.6;
constexpr double kSceneWidth = 1280;
constexpr double kSceneHeight = 720;

QString tableKey() { return QStringLiteral("canopy/best_scores"); } // untranslated: settings key
}

CanopyView::CanopyView(QWidget* parent)
    : GameView(parent)
    , m_pacer(new FramePacer(this, [this](double dt) { tick(dt); }))
    , m_pause(new QAction(tr("Pause"), this))
    , m_table(RunnerChrome::highScores(tableKey()))
{
    setFocusPolicy(Qt::StrongFocus);
    setMinimumSize(minimumSizeHint());
    setAttribute(Qt::WA_OpaquePaintEvent);
    auto* start = new QAction(tr("New Game"), this);
    start->setShortcut(QKeySequence::New);
    connect(start, &QAction::triggered, this, [this] {
        m_field = Field();
        m_started = m_heldForShot = false;
        m_keys.clear();
        m_fire = false;
        m_flash = m_bonusTime = 0;
        m_bursts.clear();
        m_table = RunnerChrome::highScores(tableKey());
        m_pause->setChecked(false);
        refresh();
        setFocus();
    });
    m_pause->setShortcut(QKeySequence(Qt::Key_P));
    m_pause->setAutoRepeat(false);
    m_pause->setCheckable(true);
    connect(m_pause, &QAction::toggled, this, [this] {
        m_keys.clear();
        m_fire = false;
        refresh();
        setFocus();
    });
    m_actions = { start, m_pause };
}

QString CanopyView::rulesText() const
{
    return tr("<h3>The chase</h3>Hunt the gold riders on your hover-bike. Each escapes after ten seconds. "
              "A laser hit earns %1 points. When all %2 riders are gone, collect another %3 per hit. "
              "The next wave brings faster flight and closer plants until wave %4."
              "<h3>Find the gap</h3>Avoid the red plants marked with stripes. The bright opening on the dash "
              "shows the safe side and the triangle shows your bike. A crash costs one of three lives. "
              "While the shield is up you can fly through plants."
              "<h3>Keys</h3>Press an arrow or Space to start. Steer with Left and Right. "
              "Up speeds up, Down slows down. Hold Space to fire along the bend. "
              "Lead a moving rider a little. P or Escape pauses and resumes the chase. "
              "Press Space after the last crash to play again.")
        .arg(Field::kPoints).arg(Field::kRiders).arg(Field::kBonus).arg(Field::kFastestWave);
}

void CanopyView::activate()
{
    m_active = true;
    if (!m_field.over())
        m_table = RunnerChrome::highScores(tableKey());
    refresh();
    setFocus();
}

void CanopyView::deactivate()
{
    m_active = false;
    m_pacer->stop();
    m_keys.clear();
    m_fire = false;
    m_scene = m_sky = m_cockpit = {};
}

bool CanopyView::advanceForShot(int turns)
{
    m_started = m_heldForShot = true;
    m_pacer->stop();
    for (int frame = 0; frame < turns * 60 && !m_field.over(); ++frame) {
        m_field.advance(1.0 / 60, m_field.pilot());
        m_field.takeHits();
    }
    m_bursts.clear();
    m_flash = m_bonusTime = 0;
    refresh();
    return true;
}

int CanopyView::best() const
{
    return std::max(m_table.value(0), m_field.score());
}

void CanopyView::refresh()
{
    m_pause->setEnabled(!m_field.over());
    const bool run = m_active && m_started && !m_pause->isChecked() && !m_heldForShot && !m_field.over();
    if (run != m_pacer->running()) {
        if (run)
            m_pacer->start();
        else
            m_pacer->stop();
    }
    const QString state = m_field.over() ? tr("Game over") : m_pause->isChecked() ? tr("Paused")
        : m_started ? tr("Wave %1").arg(m_field.wave()) : tr("Press Space to begin");
    const QString status = tr("%1   Score %2   Lives %3   Best %4")
                               .arg(state).arg(m_field.score()).arg(m_field.lives()).arg(best());
    if (status != m_status) {
        m_status = status;
        Q_EMIT statusChanged(status);
    }
    update();
}

void CanopyView::keyPressEvent(QKeyEvent* event)
{
    if (event->isAutoRepeat())
        return;
    const int key = event->key();
    if (key == Qt::Key_P || (key == Qt::Key_Escape && canCancelWithEscape())) {
        m_pause->trigger();
        return;
    }
    if (m_pause->isChecked() || (key != Qt::Key_Space && key != Qt::Key_Left && key != Qt::Key_Right
                                && key != Qt::Key_Up && key != Qt::Key_Down)) {
        GameView::keyPressEvent(event);
        return;
    }
    if (m_field.over()) {
        if (key == Qt::Key_Space)
            m_actions.first()->trigger();
        return;
    }
    m_keys.insert(key);
    if (key == Qt::Key_Space)
        m_fire = true;
    m_started = true;
    refresh();
}

void CanopyView::keyReleaseEvent(QKeyEvent* event)
{
    if (!event->isAutoRepeat())
        m_keys.remove(event->key());
}

void CanopyView::focusOutEvent(QFocusEvent* event)
{
    m_keys.clear();
    m_fire = false;
    GameView::focusOutEvent(event);
}

void CanopyView::tick(double seconds)
{
    const int lives = m_field.lives(), wave = m_field.wave(), points = m_field.score();
    const Field::Input input { m_keys.contains(Qt::Key_Right) - m_keys.contains(Qt::Key_Left),
                               m_keys.contains(Qt::Key_Up) - m_keys.contains(Qt::Key_Down),
                               m_fire || m_keys.contains(Qt::Key_Space) };
    m_field.advance(seconds, input);
    m_fire = false;
    m_flash = std::max(0.0, m_flash - seconds * 3);
    m_bonusTime = std::max(0.0, m_bonusTime - seconds);
    for (Burst& b : m_bursts)
        b.age += seconds;
    std::erase_if(m_bursts, [](const Burst& b) { return b.age > 0.42; });
    const auto hits = m_field.takeHits();
    for (const auto& at : hits)
        m_bursts.push_back({ at, 0 });
    if (wave != m_field.wave()) {
        m_bonusTime = 1.5;
        m_bonus = m_field.score() - points - int(hits.size()) * Field::kPoints;
    }
    if (lives != m_field.lives())
        m_flash = m_field.over() ? 0 : 1;
    if (m_field.over())
        m_rank = RunnerChrome::recordScore(tableKey(), m_field.score(), true, &m_table);
    refresh();
}

double CanopyView::sizeAt(double ahead) const
{
    return 0.85 * std::min(double(m_scene.width()), 1.48 * m_scene.height()) / (ahead + kBack);
}

QPointF CanopyView::project(double across, double up, double ahead) const
{
    // Look along the tangent. Bends start gently at the nose of the bike.
    const double phase = m_field.distance() / 35;
    const double bend = 9 * (std::sin(phase + ahead / 35) - std::sin(phase) - ahead / 35 * std::cos(phase));
    const double scale = sizeAt(ahead);
    return { m_scene.width() * 0.5 + scale * (across - m_field.x() + bend),
             m_scene.height() * kHorizon + scale * (kHeight - up) };
}

void CanopyView::paintScene()
{
    const double w = m_scene.width(), h = m_scene.height();
    const auto& art = CanopyArt::art();
    struct Item {
        double z;
        const LaneArt::Sprite* sprite;
        QRectF bounds;
        double mist;
    };
    std::vector<Item> world;
    const auto place = [&](double x, double z, const LaneArt::Sprite& sprite, double scale = 1.0) {
        if (z > Field::kSight)
            return;
        const double unit = sizeAt(z) * scale;
        const double width = sprite.widthMetres * unit, height = sprite.heightMetres * unit;
        const QPointF feet = project(x, 0, z);
        const QRectF bounds(feet.x() - width / 2, feet.y() - height, width, height);
        if (bounds.intersects(m_scene.rect()))
            world.push_back({ z, &sprite, bounds, std::max(0.0, (z - 7) / (Field::kSight - 7)) });
    };
    const double distance = m_field.distance();
    for (int i = int(distance / 3); i < int((distance + Field::kSight) / 3); ++i) {
        const double z = 3 * i + 3 - distance;
        for (int side : { -1, 1 }) {
            const unsigned seed = unsigned(i * 2 + side);
            if (i % 2 == 0)
                place(side * (7.5 + 2 * fraction(seed)), z, art.tree, 0.75 + fraction(seed + 250) * 0.61);
            place(side * (5.2 + fraction(seed + 340)), z, fraction(seed + 67) < 0.4 ? art.lantern : art.fern,
                  0.68 + fraction(seed + 904) * 0.7);
        }
    }
    for (const auto& row : m_field.rows()) {
        size_t plant = 0;
        for (int lane = -1; lane <= 1; ++lane)
            if (lane != row.gap)
                place(row.plantX(lane), row.z, art.plants[size_t(row.plants[plant++])]);
    }
    for (const auto& rider : m_field.riders())
        place(rider.x, rider.z, art.rider);
    for (const auto& bolt : m_field.bolts())
        world.push_back({ bolt.z, nullptr, { project(bolt.x, 1.13, bolt.z),
                                            project(bolt.x, 1.13, std::max(0.0, bolt.z - 7)) }, 0 });
    std::sort(world.begin(), world.end(), [](const Item& a, const Item& b) { return a.z > b.z; });

    QPolygonF water;
    std::vector<QLineF> reflections, lights, ripples;
    for (int side : { -1, 1 }) {
        for (int i = 0; i <= 36; ++i) {
            const double z = side < 0 ? 2 * i : Field::kSight - 2 * i;
            water << project(side * kBank, 0, z);
        }
        for (int i = int(distance); i < distance + Field::kSight; ++i) {
            const double z = i + 1 - distance;
            const double x = side * kBank;
            if (i % 4 < 2)
                lights.emplace_back(project(x, 0, z), project(x, 0, z + 1));
            for (int j = 0; j < 6; ++j) {
                const unsigned seed = unsigned(i * 12 + j + side * 3);
                const double across = x * fraction(seed);
                const double ahead = z - fraction(seed + 670);
                reflections.emplace_back(project(across, 0, ahead),
                                         project(across * 0.92, 0, ahead + 0.02));
                if (i < distance + 24)
                    ripples.emplace_back(project(across, 0, ahead), project(across, 0, ahead + 0.7));
            }
        }
    }
    QLinearGradient river(0, h * kHorizon, 0, h);
    river.setColorAt(0, kHaze);
    river.setColorAt(0.24, QColor(49, 74, 148));
    river.setColorAt(0.7, QColor(24, 32, 91));
    river.setColorAt(1, QColor(15, 14, 43));
    const double unit = h / 600;
    const double shake = effects::shake(5 * m_flash * unit);
    Bands::paint(m_scene, [&](QPainter& p) {
        p.drawImage(0, 0, m_sky);
        p.translate(shake * std::sin(distance * 6), shake * std::cos(distance * 5));
        p.setPen(QPen(QColor(33, 144, 176), 3 * unit));
        p.setBrush(river);
        p.drawPolygon(water);
        p.setPen(QPen(QColor(88, 165, 255, 39), 2 * unit));
        p.drawLines(ripples.data(), int(ripples.size()));
        p.setPen(QPen(QColor(138, 180, 255, 68), unit));
        p.drawLines(reflections.data(), int(reflections.size()));
        p.setPen(QPen(kMint, 3 * unit));
        p.drawLines(lights.data(), int(lights.size()));
        const QRectF band = p.transform().inverted().mapRect(QRectF(p.window()));
        for (const Item& item : world) {
            if (item.sprite) {
                if (band.intersects(item.bounds)) {
                    p.setRenderHint(QPainter::SmoothPixmapTransform, !item.sprite->hazes);
                    LaneArt::draw(p, *item.sprite, item.bounds, item.mist, item.bounds.height());
                }
            } else {
                const QLineF trail(item.bounds.topLeft(), item.bounds.bottomRight());
                for (int width : { 13, 6, 2 }) {
                    p.setPen(QPen(QColor(255, width == 2 ? 255 : 38, 238, width == 13 ? 77 : 255),
                                  unit * width, Qt::SolidLine, Qt::RoundCap));
                    p.drawLine(trail);
                }
            }
        }
    });

    QPainter p(&m_scene);
    p.setRenderHint(QPainter::Antialiasing);
    const double streak = effects::motion(std::max(0.0, (m_field.speed() - 22) / 8));
    if (streak > 0) {
        p.setPen(QPen(QColor(149, 238, 255, int(99 * streak)), 1.6 * unit));
        for (int i = 0; i < 44; ++i) {
            const double t = 0.62 + std::fmod(fraction(i) + distance / 17, 1.0) * 0.46;
            const QPointF ray((i % 2 ? 0.5 : -0.5) * w, (fraction(i + 410) - 0.43) * h);
            const QPointF at(w * 0.5, h * kHorizon);
            p.drawLine(at + ray * t, at + ray * (t + 0.13 * streak));
        }
    }
    for (const Burst& b : m_bursts) {
        const QPointF at = project(b.at.x, 1.1, b.at.z);
        const double life = 1 - b.age / 0.42;
        p.setBrush(QColor(255, 240, 151, int(effects::flash(life) * 174)));
        p.setPen(Qt::NoPen);
        p.drawEllipse(at, 34 * unit * life, 34 * unit * life);
        for (int i = 0; i < effects::particles(24); ++i) {
            const double a = 2 * std::numbers::pi * fraction(43 + i);
            const QPointF v = QPointF(std::cos(a), std::sin(a)) * unit * b.age * (130 + 185 * fraction(i));
            p.setPen(QPen(kGold, 6 * unit * life, Qt::SolidLine, Qt::RoundCap));
            p.drawLine(at + v * 0.76, at + v);
        }
    }
    if (m_flash > 0)
        p.fillRect(m_scene.rect(), QColor(255, 40, 71, int(119 * effects::flash(m_flash))));
    const QPointF sight = project(m_field.x(), 1.14, m_field.riders().front().z);
    p.setBrush(Qt::NoBrush);
    for (int pass : { 0, 1 }) {
        p.setPen(QPen(pass ? Qt::white : Qt::black, (pass ? 2 : 5) * unit));
        for (int i = 0; i < 4; ++i)
            p.drawArc(QRectF(sight.x() - 14 * unit, sight.y() - 14 * unit, 28 * unit, 28 * unit),
                      (i * 90 + 15) * 16, 60 * 16);
    }
    p.drawImage(QPointF(0, h - m_cockpit.height()), m_cockpit);
}

void CanopyView::paintEvent(QPaintEvent*)
{
    QPainter p(this);
    QRectF area(rect());
    area.setBottom(area.bottom() - std::ceil(captionBand(area)));
    const double scale = std::min({ devicePixelRatioF(), kSceneWidth / area.width(), kSceneHeight / area.height() });
    const QSize pixels = (area.size() * scale).toSize();
    if (pixels != m_scene.size()) {
        m_scene = QImage(pixels, QImage::Format_RGB32);
        m_sky = sky(pixels);
        m_cockpit = cockpit({ pixels.width(), int(std::min(pixels.width() * 0.2, pixels.height() * 0.29)) });
    }
    paintScene();
    if (area.bottom() < height())
        p.fillRect(QRectF(0, area.bottom(), width(), height() - area.bottom()), Qt::black);
    p.setCompositionMode(QPainter::CompositionMode_Source);
    p.drawImage(area, m_scene);
    p.setCompositionMode(QPainter::CompositionMode_SourceOver);
    p.setRenderHint(QPainter::Antialiasing);
    paintHud(p, area);
    paintStatusCaption(p, rect());
    m_pacer->painted();
}

void CanopyView::paintHud(QPainter& p, const QRectF& area) const
{
    const double w = area.width(), h = area.height();
    const double s = std::min(w / 640, h / 400);
    const bool large = Legibility::instance().enabled();
    const auto face = [&](double size, bool bold = true) {
        QFont f = font();
        f.setBold(bold);
        f.setPixelSize(std::max(10, qRound(size * s * (large ? 1.15 : 1))));
        return f;
    };
    RunnerChrome::ScoreStrip strip;
    strip.strip = { 16 * s, 10 * s, w - 32 * s, 29 * s };
    strip.s = s;
    strip.legible = large;
    strip.hearts = m_field.lives();
    strip.maxHearts = Field::kLives;
    strip.score = tr("Score %1").arg(m_field.score());
    strip.best = tr("Best %1").arg(best());
    strip.under = tr("Wave %1").arg(m_field.wave());
    strip.big = face(19);
    strip.small = face(14);
    RunnerChrome::paintScoreStrip(p, strip);

    const double dash = std::min(w * 0.2, h * 0.29);
    const double dx = std::min(w * 0.092, dash * 0.45);
    for (int lane = -1; lane <= 1; ++lane) {
        const double x = w * 0.5 + lane * dx;
        const bool open = m_field.rows().front().gap == lane;
        p.setPen(QPen(open ? kMint : kDanger, 3.5 * s));
        p.setBrush(open ? QColor(3, 96, 95) : kDanger);
        p.drawRoundedRect(QRectF(x - dx * 0.39, h - dash * 0.30, dx * 0.78, dash * 0.11), s, s);
    }
    const double x = w * 0.5 + dx * m_field.x() / Field::kEdge;
    p.setPen(Qt::NoPen);
    p.setBrush(Qt::white);
    p.drawPolygon(QPolygonF { { x, h - dash * 0.16 }, { x - 9 * s, h - 2 * s }, { x + 9 * s, h - 2 * s } });

    const auto line = [&](const QRectF& r, const QString& text, double size, const QColor& colour) {
        p.setFont(face(size));
        RunnerChrome::shadowedText(p, r, Qt::AlignCenter, text, colour);
    };
    if (m_started && !m_pause->isChecked() && !m_field.over()) {
        const QRectF speed(w * 0.5 - 62 * s, h - dash * 0.46 - 24 * s, 124 * s, 25 * s);
        p.setBrush(QColor(8, 10, 33, 225));
        p.drawRoundedRect(speed, 6 * s, 6 * s);
        line(speed, tr("%1 km/h").arg(qRound(3.6 * m_field.speed())), 16, kMint);
        if (m_field.safety() > 0 || m_bonusTime > 0) {
            const QString hint = m_field.safety() > 0 ? tr("Shield") : tr("Wave bonus  +%1").arg(m_bonus);
            line({ 0, 73 * s, w, 28 * s }, hint, 17, kMint);
        }
        return;
    }
    const bool over = m_field.over();
    const double row = (large ? 32 : 28) * s;
    const double height = (over ? 4 + m_table.size() : m_pause->isChecked() ? 3 : 5) * row;
    const double width = std::min(w - 24 * s, 484 * s);
    const double top = over ? h * 0.56 - height / 2 : std::min(0.57 * h, h - dash * 0.5 - height);
    const QRectF panel((w - width) / 2, top, width, height);
    RunnerChrome::paintPanel(p, panel, { QColor(17, 31, 68, 246), QColor(8, 10, 33, 248), kMint, 2 * s, true, true });
    double y = panel.top() + row * 0.5;
    const auto message = [&](const QString& text, double size, QColor colour) {
        line({ panel.left(), y, width, row }, text, size, colour);
        y += row;
    };
    if (over) {
        message(tr("Game over"), 22, kGold);
        message(tr("Score %1").arg(m_field.score()), 18, Qt::white);
        y = RunnerChrome::paintScoreRows(p, panel, y, row, s, m_table, m_rank, Qt::white, kGold,
                                         face(16, false), face(16));
        message(tr("Space to play again"), 16, kMint);
    } else if (m_pause->isChecked()) {
        message(tr("Paused"), 22, kGold);
        message(tr("Press P to carry on"), 16, Qt::white);
    } else {
        message(tr("Canopy Chase"), 24, kMint);
        message(tr("Shoot gold riders. Dodge red plants."), 17, Qt::white);
        message(tr("Left / Right steer   •   Up / Down speed"), 16, Qt::white);
        message(tr("Press Space to start and fire"), 17, kGold);
    }
}
