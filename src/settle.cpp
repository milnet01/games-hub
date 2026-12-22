#include "settle.h"

#include "effects.h"

#include <QLinearGradient>
#include <QTimer>
#include <QWidget>

#include <algorithm>
#include <cmath>
#include <numbers>
#include <utility>

namespace {

constexpr int kTickMs = 16;
// The squash at its deepest, as a share of the piece. It swells back by less
// than a third of this, so a piece never reaches its neighbour.
constexpr double kSquash = 0.10;
// The glint at its brightest, and half its width as a share of the place.
constexpr double kGlintStrength = 0.60;
constexpr double kGlintReach = 0.24;
// Gold, so it shows on a white card and a black disc alike.
constexpr QColor kGlint { 0xff, 0xd8, 0x5a };

} // namespace

Settle::Settle(QWidget* owner, Place place, double roundness)
    : m_owner(owner)
    , m_place(std::move(place))
    , m_roundness(roundness)
{
}

void Settle::land(int key, double after)
{
    drop(key);
    add({ key, false, after, kLandSeconds, 0.0 });
}

void Settle::glint(int key, double after, double seconds)
{
    add({ key, true, after, seconds, 0.0 });
}

void Settle::add(const Beat& beat)
{
    if (effects::motion(1.0) <= 0.0)
        return;
    m_beats.push_back(beat);
    if (m_timer == nullptr) {
        m_timer = new QTimer(m_owner);
        m_timer->setInterval(kTickMs);
        QObject::connect(m_timer, &QTimer::timeout, m_owner, [this] { tick(); });
    }
    m_timer->start();
}

void Settle::tick()
{
    constexpr double kTick = kTickMs / 1000.0;
    for (Beat& b : m_beats) {
        if (b.wait > 0.0) {
            b.wait -= kTick;
            continue;
        }
        b.done += kTick / b.seconds;
        repaint(b.key); // the last tick's too, which paints it away
    }
    m_beats.erase(std::remove_if(m_beats.begin(), m_beats.end(), [](const Beat& b) { return b.done >= 1.0; }),
                  m_beats.end());
    if (m_beats.empty())
        m_timer->stop();
}

void Settle::repaint(int key) const
{
    // Room for a soft edge and a shadow, which reach past the place itself.
    const QRectF r = m_place(key);
    const double room = std::min(r.width(), r.height()) * 0.12 + 2.0;
    m_owner->update(r.adjusted(-room, -room, room, room).toAlignedRect());
}

void Settle::hurry()
{
    for (Beat& b : m_beats)
        b.wait = 0.0;
}

void Settle::drop(int key)
{
    const auto gone = std::remove_if(m_beats.begin(), m_beats.end(), [key](const Beat& b) { return b.key == key; });
    if (gone == m_beats.end())
        return;
    m_beats.erase(gone, m_beats.end());
    repaint(key);
}

void Settle::clear()
{
    if (m_beats.empty())
        return;
    for (const Beat& b : m_beats)
        repaint(b.key);
    m_beats.clear();
    m_timer->stop();
}

int Settle::landings() const
{
    return int(std::count_if(m_beats.begin(), m_beats.end(), [](const Beat& b) { return !b.glint; }));
}

int Settle::glints() const
{
    return int(m_beats.size()) - landings();
}

double Settle::scaleAt(int key) const
{
    for (const Beat& b : m_beats) {
        if (b.key != key || b.glint || b.wait > 0.0)
            continue;
        // Down first and then a little up, dying away.
        const double t = std::clamp(b.done, 0.0, 1.0);
        return 1.0 - effects::motion(kSquash) * std::sin(2.0 * std::numbers::pi * t) * (1.0 - t);
    }
    return 1.0;
}

QRectF Settle::settled(const QRectF& box, int key) const
{
    const double scale = scaleAt(key);
    const QSizeF size = box.size() * scale;
    return { box.center() - QPointF(size.width() / 2.0, size.height() / 2.0), size };
}

void Settle::paintGlints(QPainter& p) const
{
    for (const Beat& b : m_beats)
        if (b.glint && b.wait <= 0.0)
            paintGlint(p, m_place(b.key), b.done, m_roundness);
}

void Settle::drawTextSettled(QPainter& p, const QRectF& box, const QRectF& settled, int flags, const QString& text)
{
    if (settled == box) {
        p.drawText(box, flags, text);
        return;
    }
    p.save();
    p.translate(box.center());
    p.scale(settled.width() / box.width(), settled.height() / box.height());
    p.translate(-box.center());
    p.drawText(box, flags, text);
    p.restore();
}

void Settle::paintGlint(QPainter& p, const QRectF& r, double t, double roundness)
{
    const double strength = effects::motion(kGlintStrength);
    if (strength <= 0.0 || r.isEmpty() || t <= 0.0 || t >= 1.0)
        return;
    // A slanted band that starts and ends clear of the place.
    const QPointF across(r.width(), r.height() * 0.4);
    const double at = -kGlintReach + (1.4 + 2.0 * kGlintReach) * t;
    QLinearGradient band(r.topLeft() + across * (at - kGlintReach), r.topLeft() + across * (at + kGlintReach));
    QColor clear = kGlint;
    clear.setAlpha(0);
    QColor bright = kGlint;
    bright.setAlphaF(float(strength));
    band.setColorAt(0.0, clear);
    band.setColorAt(0.5, bright);
    band.setColorAt(1.0, clear);

    p.save();
    p.setRenderHint(QPainter::Antialiasing, true);
    p.setPen(Qt::NoPen);
    p.setBrush(band);
    const double radius = roundness * std::min(r.width(), r.height()) / 2.0;
    p.drawRoundedRect(r, radius, radius);
    p.restore();
}
