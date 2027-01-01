#include "canopyview.h"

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
constexpr QSize kSceneSize(1280, 720);

QString tableKey() { return QStringLiteral("canopy/best_scores"); } // untranslated: settings key

void paintFinder(QPainter& p, const Field& field, QPointF centre, double scale)
{
    const auto bearing = [&](const Field::Rider& rider) {
        return std::atan2(rider.x - field.x(), rider.z) * 180 / std::numbers::pi;
    };
    p.save();
    p.translate(centre);
    p.scale(scale, scale);
    const QColor ink(5, 15, 25);
    p.setPen(QPen(ink, 4));
    p.setBrush(QColor(189, 207, 211));
    p.drawEllipse(QPointF(), 40, 40);
    p.setPen(Qt::NoPen);
    p.setBrush(ink);
    p.drawEllipse(QPointF(), 36, 36);
    for (int i = 0; i < 24; ++i) {
        const bool major = i % 6 == 0;
        p.setPen(QPen(major ? Qt::white : QColor(118, 159, 173), major ? 3 : 1.5));
        p.drawLine(0, -34, 0, major ? -26 : -30);
        p.rotate(15);
    }
    const auto& target = field.nearest();
    for (const auto& rider : field.riders()) {
        if (&rider == &target)
            continue;
        p.save();
        p.rotate(bearing(rider));
        p.setPen(QPen(ink, 2));
        p.setBrush(kMint);
        p.drawPolygon(QPolygonF { { 0, -50 }, { 7, -42 }, { 0, -34 }, { -7, -42 } });
        p.restore();
    }
    p.rotate(bearing(target));
    p.setPen(QPen(ink, 2, Qt::SolidLine, Qt::RoundCap, Qt::RoundJoin));
    p.setBrush(kGold);
    p.drawPolygon(QPolygonF { { 0, -34 }, { 14, -7 }, { 5, -11 }, { 4, 21 },
                              { -4, 21 }, { -5, -11 }, { -14, -7 } });
    p.setBrush(Qt::white);
    p.drawEllipse(QPointF(), 5, 5);
    p.restore();
}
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
    return tr("<h3>Forest patrol</h3>Chase two fugitives on orange bikes. Shoot a fugitive to catch them. "
              "Each fugitive caught earns %1 points and another %2 at the end of the wave. "
              "After %3 seconds any fugitives still free escape."
              "<h3>Direction finder</h3>The yellow arrow points to the nearest fugitive. "
              "The number below shows how far away they are in metres. The green diamond marks the other fugitive. "
              "Follow the arrow when they race out of sight. They slow down again."
              "<h3>Day and night</h3>Waves alternate between day and night. At night you see less far ahead. "
              "The light changes gradually. The forest gets thicker up to wave %4. "
              "Hitting a trunk costs one of three lives. A shield protects you for a moment after a crash."
              "<h3>Keys</h3>Press Left, Right or Space to start. Your bike rides at a steady speed. "
              "Steer with Left and Right. Release a little early as the bike drifts. "
              "Hold Space to fire straight ahead after each reload. Trees stop your shots. "
              "Aim a little ahead of a moving fugitive. P or Escape pauses and resumes the chase. "
              "Press Space after the last crash to play again.")
        .arg(Field::kPoints).arg(Field::kBonus).arg(Field::kEscape).arg(Field::kDensestWave);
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
    m_scene = m_day = m_night = m_cockpit = {};
    m_twilight = {};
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
    if (m_pause->isChecked() || (key != Qt::Key_Space && key != Qt::Key_Left && key != Qt::Key_Right)) {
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
    const double scale = sizeAt(ahead);
    return { m_scene.width() * 0.5 + scale * (across - m_field.x()),
             m_scene.height() * kHorizon + scale * (kHeight - up) };
}

void CanopyView::paintScene()
{
    const double w = m_scene.width(), h = m_scene.height();
    const double darkness = m_field.darkness();
    if (darkness < 1 && m_day.isNull())
        m_day = sky(m_scene.size(), false);
    if (darkness > 0 && m_night.isNull())
        m_night = sky(m_scene.size(), true);
    const auto& sprites = lighting(darkness, m_twilight);
    const double sight = m_field.sight();
    const double distance = m_field.distance();
    const double unit = h / 600;
    struct Item {
        double z;
        const LaneArt::Sprite* sprite;
        QRectF bounds;
        double mist;
        double beam;
        const QImage* litBase;
    };
    std::vector<Item> world;
    world.reserve(m_field.trees().size() + 4);
    const auto place = [&](double x, double z, const LaneArt::Sprite& sprite, double scale,
                           double beam, const QImage* litBase) {
        if (z >= sight || z <= 0)
            return;
        const double metre = sizeAt(z) * scale;
        const double width = sprite.widthMetres * metre, height = sprite.heightMetres * metre;
        const QPointF feet = project(x, 0, z);
        const QRectF bounds(feet.x() - width / 2, feet.y() - height, width, height);
        if (bounds.intersects(m_scene.rect()))
            world.push_back({ z, &sprite, bounds, std::max(0.0, (z - 13) / (sight - 13)), beam, litBase });
    };
    for (const auto& tree : m_field.trees()) {
        const double angle = std::abs(tree.x - m_field.x()) / (tree.z + kBack);
        const double beam = darkness * std::clamp((0.58 - angle) * 3, 0.0, 1.0)
                                     * std::clamp((22 - tree.z) / 12, 0.0, 1.0);
        const size_t kind = size_t(tree.kind);
        place(tree.x, tree.z, sprites.trees[kind], tree.radius / kTrunkRadius, beam, &art(false).litBases[kind]);
    }
    for (const auto& rider : m_field.riders())
        place(rider.x, rider.z, sprites.rider, 1, 0, nullptr);
    for (const auto& bolt : m_field.bolts())
        if (bolt.z < sight)
            world.push_back({ bolt.z, nullptr, { project(bolt.x, 1.13, bolt.z),
                                                project(bolt.x, 1.13, std::max(0.0, bolt.z - 6)) }, 0, 0, nullptr });
    std::sort(world.begin(), world.end(), [](const Item& a, const Item& b) { return a.z > b.z; });

    std::array<std::vector<QLineF>, 3> litter;
    const double blur = effects::motion(0.8);
    for (int i = int(distance); i < distance + 23; ++i) {
        for (unsigned j = 0; j < 95; ++j) {
            const unsigned seed = unsigned(i) * 95 + j;
            const double z = i + 1 - distance - fraction(seed);
            const double x = 48 * fraction(seed + 315) - 24;
            const QPointF at = project(x, 0, z);
            if (at.x() < -10 || at.x() > w + 10 || at.y() > h + 80)
                continue;
            const double length = 0.05 + blur * fraction(seed + 429) * 0.52;
            litter[j % 3].emplace_back(at, project(x + 0.075 * (fraction(seed + 850) - 0.5), 0, z + length));
        }
    }
    const double shake = effects::shake(5 * m_flash * unit);
    Bands::paint(m_scene, [&](QPainter& p) {
        if (darkness < 1)
            p.drawImage(0, 0, m_day);
        if (darkness > 0) {
            p.setOpacity(darkness);
            p.drawImage(0, 0, m_night);
            p.setOpacity(1);
        }
        p.translate(shake * std::sin(distance * 6), shake * std::cos(distance * 5));
        p.setPen(QPen(QColor(18, 36, 25, 116), 3 * unit));
        p.drawLines(litter[0].data(), int(litter[0].size()));
        p.setPen(QPen(QColor(239, 182, 74, qRound(std::lerp(145, 75, darkness))), 2.5 * unit));
        p.drawLines(litter[1].data(), int(litter[1].size()));
        p.setPen(QPen(QColor(211, 232, 114, qRound(std::lerp(120, 60, darkness))), 1.6 * unit));
        p.drawLines(litter[2].data(), int(litter[2].size()));
        const QRectF band = p.transform().inverted().mapRect(QRectF(p.window()));
        for (const Item& item : world) {
            if (item.sprite) {
                if (!band.intersects(item.bounds))
                    continue;
                p.setRenderHint(QPainter::SmoothPixmapTransform, !item.sprite->hazes);
                p.setOpacity(std::clamp(std::min(item.z, (sight - item.z) / 6), 0.0, 1.0));
                LaneArt::draw(p, *item.sprite, item.bounds, item.mist, item.bounds.height());
                if (item.beam > 0) {
                    p.setOpacity(item.beam * p.opacity());
                    const auto base = [](QRectF r) {
                        r.setTop(r.top() + r.height() * kBeamTop);
                        return r;
                    };
                    p.drawImage(base(item.bounds), *item.litBase, base(item.litBase->rect()));
                }
                p.setOpacity(1);
            } else {
                const QLineF trail(item.bounds.topLeft(), item.bounds.bottomRight());
                RunnerChrome::outlinedLine(p, trail.p1(), trail.p2(), 10 * unit, QColor(255, 83, 14), unit);
                p.setPen(QPen(Qt::white, 4 * unit, Qt::SolidLine, Qt::RoundCap));
                p.drawLine(trail);
            }
        }
    });

    QPainter p(&m_scene);
    p.setRenderHint(QPainter::Antialiasing);
    for (const Burst& b : m_bursts) {
        const QPointF at = project(b.at.x, 1.1, b.at.z);
        const double life = 1 - b.age / 0.42;
        p.setPen(Qt::NoPen);
        p.setBrush(QColor(255, 240, 151, int(effects::flash(life) * 174)));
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
    const QPointF aim = project(m_field.x(), 1.14, m_field.nearest().z);
    for (int pass : { 0, 1 }) {
        p.setPen(QPen(pass ? Qt::white : Qt::black, (pass ? 2 : 5) * unit));
        for (int i = 0; i < 4; ++i) {
            p.setBrush(Qt::NoBrush);
            p.drawArc(QRectF(aim.x() - 14 * unit, aim.y() - 14 * unit, 28 * unit, 28 * unit),
                      (i * 90 + 15) * 16, 60 * 16);
        }
    }
    p.drawImage(QPointF(0, h - m_cockpit.height()), m_cockpit);
}

void CanopyView::paintEvent(QPaintEvent*)
{
    QPainter p(this);
    QRectF area(rect());
    area.setBottom(area.bottom() - std::ceil(captionBand(area)));
    // The finder and all text are drawn at the window's own resolution.
    const double scale = std::min({ devicePixelRatioF(), kSceneSize.width() / area.width(),
                                    kSceneSize.height() / area.height() });
    const QSize pixels = (area.size() * scale).toSize();
    if (pixels != m_scene.size()) {
        m_scene = QImage(pixels, QImage::Format_RGB32);
        m_day = m_night = {};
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
    strip.big = face(21);
    strip.small = face(14);
    RunnerChrome::paintScoreStrip(p, strip);

    const auto line = [&](const QRectF& r, const QString& text, double size, const QColor& colour) {
        p.setFont(face(size));
        RunnerChrome::shadowedText(p, r, Qt::AlignCenter, text, colour);
    };
    const auto& target = m_field.nearest();
    const bool announce = m_started && target.age < 3;
    const QString wave = (m_field.isNight() ? tr("Wave %1 - Night") : tr("Wave %1 - Day")).arg(m_field.wave());
    const auto plaque = [&](double top, const QString& text, double size, QColor ink) {
        const QFontMetricsF metrics(face(size));
        const double width = metrics.horizontalAdvance(text) + 24 * s;
        const QRectF plate((w - width) / 2, top, width, metrics.height() + 6 * s);
        p.setPen(Qt::NoPen);
        p.setBrush(QColor(6, 19, 28, 224));
        p.drawRoundedRect(plate, 6 * s, 6 * s);
        line(plate, text, size, ink);
    };
    plaque(44 * s, wave, announce ? 25 : 18, announce ? kGold : Qt::white);
    if (m_started && !m_pause->isChecked() && !m_field.over()) {
        const double metres = std::hypot(target.x - m_field.x(), target.z);
        const QRectF panel(w / 2 - 176 * s, h - 37 * s, 352 * s, 43 * s);
        p.setPen(QPen(QColor(153, 178, 189), 2 * s));
        p.setBrush(QColor(5, 15, 25));
        p.drawRoundedRect(panel, 10 * s, 10 * s);
        const QRectF reading(w / 2 - 60 * s, h - 36 * s, 120 * s, 36 * s);
        line(reading.translated(-112 * s, 0), tr("Caught %1/%2").arg(m_field.caught()).arg(Field::kRiders), 16, Qt::white);
        line(reading, tr("%1 m").arg(qRound(metres)), 24, kGold);
        line(reading.translated(112 * s, 0), tr("%1 km/h").arg(qRound(3.6 * Field::kSpeed)), 17, Qt::white);
        paintFinder(p, m_field, { w / 2, h - 76 * s }, s);
        if (m_field.safety() > 0 || (m_bonusTime > 0 && m_bonus > 0)) {
            const QString hint = m_field.safety() > 0 ? tr("Shield") : tr("Wave bonus  +%1").arg(m_bonus);
            plaque(88 * s, hint, 17, kMint);
        }
        return;
    }
    const bool over = m_field.over();
    const double row = (large ? 32 : 28) * s;
    const double height = (over ? 4 + m_table.size() : m_pause->isChecked() ? 3 : 5) * row;
    const double width = std::min(w - 24 * s, 484 * s);
    const double top = over ? h * 0.56 - height / 2 : std::min(0.62 * h, h - 6 * s - height);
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
        message(tr("Catch the fugitives. Dodge the trees."), 17, Qt::white);
        message(tr("Left / Right steer"), 16, Qt::white);
        message(tr("Press Space to start and fire"), 17, kGold);
    }
}
