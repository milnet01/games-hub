#include "runner/runnerchrome.h"

#include "effects.h"
#include "scores.h"
#include "sound.h"

#include <QCoreApplication>
#include <QFont>
#include <QFontMetricsF>
#include <QLinearGradient>
#include <QPainter>
#include <QPainterPath>
#include <QRadialGradient>
#include <QRectF>
#include <QSettings>
#include <QVariantList>

#include <algorithm>
#include <cmath>
#include <numbers>

namespace RunnerChrome {

void outlinedLine(QPainter& p, QPointF a, QPointF b, double width, const QColor& colour, double outline)
{
    p.setPen(QPen(kOutline, width + 2.0 * outline, Qt::SolidLine, Qt::RoundCap, Qt::RoundJoin));
    p.drawLine(a, b);
    p.setPen(QPen(colour, width, Qt::SolidLine, Qt::RoundCap, Qt::RoundJoin));
    p.drawLine(a, b);
}

QPainterPath heartPath(QPointF centre, double size)
{
    QPainterPath h;
    const double s = size / 2.0;
    h.moveTo(centre + QPointF(0, s * 0.9));
    h.cubicTo(centre + QPointF(-s * 1.4, -s * 0.1), centre + QPointF(-s * 0.7, -s * 1.3),
              centre + QPointF(0, -s * 0.45));
    h.cubicTo(centre + QPointF(s * 0.7, -s * 1.3), centre + QPointF(s * 1.4, -s * 0.1),
              centre + QPointF(0, s * 0.9));
    return h;
}

void paintHeart(QPainter& p, QPointF centre, double size)
{
    p.save();
    const QPainterPath heart = heartPath(centre, size);
    QRadialGradient gloss(centre - QPointF(size * 0.17, size * 0.2), size * 0.6);
    gloss.setColorAt(0, QColor(0xff, 0xa0, 0x90));
    gloss.setColorAt(0.5, QColor(0xff, 0x18, 0x38));
    gloss.setColorAt(1, QColor(0xb0, 0x08, 0x28));
    p.setBrush(gloss);
    p.setPen(QPen(kOutline, size * 0.23, Qt::SolidLine, Qt::RoundCap, Qt::RoundJoin));
    p.drawPath(heart);
    p.setPen(QPen(Qt::white, size * 0.1, Qt::SolidLine, Qt::RoundCap, Qt::RoundJoin));
    p.drawPath(heart);
    p.restore();
}

QList<int> highScores(const QString& key)
{
    QList<int> table;
    const QVariantList stored = QSettings().value(key).toList();
    for (const QVariant& v : stored)
        if (v.toInt() > 0)
            table.append(v.toInt());
    std::sort(table.begin(), table.end(), std::greater<>());
    while (table.size() > kTableSize)
        table.removeLast();
    return table;
}

int recordScore(const QString& key, int score, bool store, QList<int>* result)
{
    QList<int> table = highScores(key);
    int at = -1;
    if (score > 0) {
        at = 0;
        while (at < table.size() && table[at] >= score)
            ++at;
        if (at >= kTableSize) {
            at = -1;
        } else {
            const QList<int> previous = table;
            table.insert(at, score);
            while (table.size() > kTableSize)
                table.removeLast();
            if (store) {
                QVariantList stored;
                for (int v : table)
                    stored.append(v);
                if (!Scores::instance().store(key, stored)) {
                    table = previous;
                    at = -1;
                }
            }
        }
    }
    if (result != nullptr)
        *result = table;
    return at;
}

void burstDust(std::vector<Particle>& out, std::mt19937& rng, QPointF at, const QColor& colour, int count,
               double speed, double lift, double sizeBase, double sizeSpread)
{
    for (int i = 0; i < count; ++i) {
        // Upward half-circle, so dust kicks up rather than into the ground.
        const double angle = std::numbers::pi * (1.0 + randomFraction(rng));
        const double v = speed * (0.3 + 0.7 * randomFraction(rng));
        const double life = 0.3 + 0.4 * randomFraction(rng);
        const double size = sizeBase + randomFraction(rng) * sizeSpread;
        out.push_back({ at, QPointF(std::cos(angle) * v, std::sin(angle) * v - lift), life, life, size,
                        colour.lighter(90 + int(randomFraction(rng) * 40)) });
    }
}

void paintParticles(QPainter& p, const std::vector<Particle>& particles)
{
    p.setPen(Qt::NoPen);
    for (const Particle& q : particles) {
        QColor c = q.colour;
        const double share = q.life / q.maxLife;
        c.setAlphaF(float(std::clamp(share, 0.0, 1.0)));
        p.setBrush(c);
        p.drawEllipse(q.at, q.size * (0.5 + 0.5 * share), q.size * (0.5 + 0.5 * share));
    }
}

void paintPopups(QPainter& p, const std::vector<Popup>& popups, QFont base)
{
    p.setFont(base);
    for (const Popup& u : popups) {
        QColor c = u.colour.lighter(120);
        c.setAlphaF(float(std::clamp(1.1 - u.age, 0.0, 1.0)));
        const QRectF box(u.at.x() - 30, u.at.y() - 22, 60, 20);
        p.setPen(QColor(0, 0, 0, int(c.alpha() * 0.8)));
        p.drawText(box.translated(1, 1), Qt::AlignCenter | Qt::TextDontClip, u.text);
        p.setPen(c);
        p.drawText(box, Qt::AlignCenter | Qt::TextDontClip, u.text);
    }
}

void shadowedText(QPainter& p, const QRectF& r, int flags, const QString& text, const QColor& colour,
                  int shadowAlpha)
{
    p.setPen(QColor(0, 0, 0, shadowAlpha));
    p.drawText(r.translated(1.5, 1.5), flags, text);
    p.setPen(colour);
    p.drawText(r, flags, text);
}

QRectF bannerRect(const QRectF& canvas, double top, double scale, const QFont& font, const QString& text)
{
    QRectF box(canvas.left(), canvas.top() + top * scale, canvas.width(), 40 * scale);
    const double height = QFontMetricsF(font).boundingRect(box, Qt::TextWordWrap, text).height();
    box.setHeight(std::max(box.height(), std::ceil(height)));
    return box;
}

PanelStyle runnerPanel()
{
    return { .top = QColor(0x2a, 0x1e, 0x12, 238),
             .bottom = QColor(0x14, 0x0e, 0x08, 238),
             .edge = kPanelEdge,
             .edgeWidth = 2.5,
             .rim = true,
             .glow = false };
}

void paintPanel(QPainter& p, const QRectF& r, const PanelStyle& style)
{
    QLinearGradient fill(r.topLeft(), r.bottomLeft());
    fill.setColorAt(0.0, style.top);
    fill.setColorAt(1.0, style.bottom);
    if (style.glow) {
        const QColor glow(style.edge.red(), style.edge.green(), style.edge.blue(), 30);
        for (int i = 3; i >= 1; --i) {
            p.setPen(QPen(glow, i * 4.0));
            p.setBrush(Qt::NoBrush);
            p.drawRoundedRect(r, 14, 14);
        }
    }
    p.setPen(QPen(style.edge, style.edgeWidth));
    p.setBrush(fill);
    p.drawRoundedRect(r, 14, 14);
    if (style.rim) {
        p.setPen(QPen(QColor(style.edge.red(), style.edge.green(), style.edge.blue(), 90), 1.0));
        p.setBrush(Qt::NoBrush);
        p.drawRoundedRect(r.adjusted(5, 5, -5, -5), 10, 10);
    }
}

double scorePlaqueHeight(const QRectF& strip, double s, bool withUnder)
{
    return strip.height() * (withUnder ? 1.9 : 1.0) + 4 * s;
}

namespace {
// Under the hearts, a badge for each power on: its token in a ring that
// empties as it runs down, and the whole seconds left beside it. In the last
// RunPerks::kWarnSeconds the token swells and the ring brightens, gently.
void paintPowers(QPainter& p, const ScoreStrip& h)
{
    const double s = h.s;
    const double r = 15.0 * s * (h.legible ? 1.2 : 1.0);
    const double y = h.strip.bottom() + 10.0 * s + r * 1.3 + (h.guardianStep ? h.strip.height() : 0.0);
    double x = h.strip.left() + r * 1.3;
    p.setFont(h.big);
    const QFontMetricsF fm(p.font());
    for (int i = 0; i < RunPerks::kPowers; ++i) {
        const double left = h.powers[std::size_t(i)];
        if (left <= 0.0)
            continue;
        const QString seconds = QString::number(int(std::ceil(left)));
        const double textW = fm.horizontalAdvance(QStringLiteral("00"));
        const QRectF plate(x - r * 1.55, y - r * 1.55, r * 3.1 + textW + 10.0 * s, r * 3.1);
        p.setPen(QPen(QColor(kPanelEdge.red(), kPanelEdge.green(), kPanelEdge.blue(), 110), 1.5));
        p.setBrush(QColor(0x14, 0x0e, 0x08, 170));
        p.drawRoundedRect(plate, 8 * s, 8 * s);

        const double warn = powerWarning(left, h.time);
        const double share = left / RunPerks::kSeconds[std::size_t(i)];
        const QRectF ring(x - r * 1.28, y - r * 1.28, r * 2.56, r * 2.56);
        p.setBrush(Qt::NoBrush);
        p.setPen(QPen(QColor(0, 0, 0, 160), r * 0.26));
        p.drawEllipse(ring);
        QColor arc = kPickupRim;
        arc = QColor::fromRgbF(arc.redF() + (1.0 - arc.redF()) * warn, arc.greenF() + (1.0 - arc.greenF()) * warn,
                               arc.blueF() + (1.0 - arc.blueF()) * warn);
        p.setPen(QPen(arc, r * 0.2, Qt::SolidLine, Qt::FlatCap));
        p.drawArc(ring, 90 * 16, -int(std::lround(share * 360.0 * 16.0)));
        paintPickup(p, QPointF(x, y), r * (1.0 + 0.12 * warn), RunPerks::Power(i), std::max(1.5, 1.6 * s));
        shadowedText(p, QRectF(x + r * 1.5, y - r, textW + 8.0 * s, r * 2.0), Qt::AlignLeft | Qt::AlignVCenter,
                     seconds, warn > 0.0 ? QColor(0xff, 0xff, 0xff) : kInk);
        x += plate.width() + 8.0 * s;
    }
}
// Right of the score plaque, the multiplier and its base. Under them the
// coins in the current row, as a bar of
// RunPerks::kChainCoins steps that fills towards the next rise.
void paintMultiplier(QPainter& p, const ScoreStrip& h, double scoreW, double bestLeft)
{
    const double s = h.s;
    const QFont& f = h.big;
    p.setFont(f);
    const QString text = QChar(0x00D7) + QString::number(h.multiplier);
    const QString base = QCoreApplication::translate("RunnerChrome", "Base x%1").arg(h.base);
    const double w = std::max({ QFontMetricsF(f).horizontalAdvance(text) + 16 * s,
                                QFontMetricsF(h.small).horizontalAdvance(base) + 12 * s, 72.0 * s });
    const double offset = scoreW / 2.0 + 8.0 * s;
    double x = h.strip.center().x() + offset;
    if (x + w >= bestLeft)
        x = h.strip.center().x() - offset - w;
    const QRectF plate(x, h.strip.top() - 2.0 * s, w, scorePlaqueHeight(h.strip, s, true));
    p.setPen(QPen(kPickupRim, 2.0 * std::max(1.0, s * 0.6)));
    p.setBrush(QColor(0x14, 0x0e, 0x08, 190));
    p.drawRoundedRect(plate, 8 * s, 8 * s);
    const QRectF figures(plate.left(), plate.top(), plate.width(), 22.0 * s);
    shadowedText(p, figures, Qt::AlignCenter, text, QColor(0xff, 0xe0, 0xf6));
    p.setFont(h.small);
    shadowedText(p, figures.translated(0, 19.0 * s), Qt::AlignCenter, base, kGold);
    if (h.multiplier - h.base >= RunPerks::kMaxMultiplier - 1)
        return;
    const double gap = 1.5 * s;
    const double left = plate.left() + 8.0 * s;
    const double step = (plate.width() - 16.0 * s) / RunPerks::kChainCoins;
    const QRectF bar(left, plate.bottom() - 10.0 * s, step * RunPerks::kChainCoins, 6.0 * s);
    const int filled = h.chain % RunPerks::kChainCoins;
    p.setPen(Qt::NoPen);
    for (int i = 0; i < RunPerks::kChainCoins; ++i) {
        p.setBrush(i < filled ? kGold : QColor(255, 255, 255, 50));
        p.drawRect(QRectF(bar.left() + i * step, bar.top(), step - gap, bar.height()));
    }
}
} // namespace

void paintScoreStrip(QPainter& p, const ScoreStrip& h)
{
    const QRectF& strip = h.strip;
    const double s = h.s;
    const auto plaque = [&](const QRectF& r) {
        p.setPen(QPen(QColor(kPanelEdge.red(), kPanelEdge.green(), kPanelEdge.blue(), 110), 1.5));
        p.setBrush(QColor(0x14, 0x0e, 0x08, 170));
        p.drawRoundedRect(r, 8 * s, 8 * s);
    };

    // Hearts: a glossy red one for each left, a dark one for each lost.
    const double size = 20 * s * (h.legible ? 1.2 : 1.0);
    plaque(QRectF(strip.left() - 4 * s, strip.top() - 2 * s, size * (1.6 + 1.3 * (h.maxHearts - 1)),
                  strip.height() + 4 * s));
    for (int i = 0; i < h.maxHearts; ++i) {
        const QPointF c(strip.left() + size * 0.65 + i * size * 1.3, strip.center().y());
        QRadialGradient gloss(c + QPointF(-size * 0.15, -size * 0.2), size * 0.7);
        gloss.setColorAt(0.0, QColor(0xff, 0x9a, 0x90));
        gloss.setColorAt(1.0, QColor(0xd8, 0x20, 0x30));
        p.setPen(QPen(kOutline, std::max(1.5, 2.0 * s)));
        if (i < h.hearts)
            p.setBrush(gloss);
        else
            p.setBrush(QColor(0, 0, 0, 90));
        p.drawPath(heartPath(c, size));
    }

    if (h.guardianStep) {
        const QString warning = h.guardianStep == 1 ? QCoreApplication::translate("RunnerChrome", "Guardian near")
                                                    : QCoreApplication::translate("RunnerChrome", "Guardian close!");
        QFont font = h.small;
        font.setBold(true);
        p.setFont(font);
        const QRectF plate(strip.left() - 4 * s, strip.bottom() + 4 * s,
                           QFontMetricsF(font).horizontalAdvance(warning) + 16 * s, strip.height() - 2 * s);
        plaque(plate);
        shadowedText(p, plate, Qt::AlignCenter, warning, h.guardianStep == 1 ? kInk : kGuardianEye);
    }

    p.setFont(h.big);
    const QFontMetricsF fm(p.font());
    const double scoreW = fm.horizontalAdvance(h.score) + 24 * s;
    const double bestW = fm.horizontalAdvance(h.best) + 20 * s;
    const bool withUnder = !h.under.isEmpty();
    plaque(QRectF(strip.center().x() - scoreW / 2.0, strip.top() - 2 * s, scoreW,
                  scorePlaqueHeight(strip, s, withUnder)));
    const double bestLeft = strip.right() - bestW + 4 * s;
    plaque(QRectF(bestLeft, strip.top() - 2 * s, bestW, strip.height() + 4 * s));
    shadowedText(p, strip, Qt::AlignHCenter | Qt::AlignVCenter, h.score, kInk);
    shadowedText(p, strip, Qt::AlignRight | Qt::AlignVCenter, h.best, kGold);
    paintPowers(p, h);
    if (withUnder && h.base > 0)
        paintMultiplier(p, h, scoreW, bestLeft);
    if (!withUnder)
        return;
    p.setFont(h.small);
    shadowedText(p, strip.translated(0, strip.height() * 0.9), Qt::AlignHCenter | Qt::AlignVCenter, h.under,
                 kInk);
}

void paintPickup(QPainter& p, QPointF c, double r, RunPerks::Power power, double outline)
{
    p.save();
    p.setPen(QPen(kOutline, outline));
    p.setBrush(kPickupRim);
    p.drawEllipse(c, r, r);
    QRadialGradient face(c + QPointF(-r * 0.25, -r * 0.3), r * 0.9);
    face.setColorAt(0.0, QColor(0xff, 0xff, 0xff));
    face.setColorAt(1.0, QColor(0xee, 0xe0, 0xff));
    p.setPen(QPen(kOutline, outline * 0.7));
    p.setBrush(face);
    p.drawEllipse(c, r * 0.74, r * 0.74);

    // The emblem, inside a square `e` from the middle to each side.
    const double e = r * 0.5;
    const QPen dark(kOutline, outline, Qt::SolidLine, Qt::RoundCap, Qt::RoundJoin);
    // A stroke with a dark edge: the edge first, wider, then the colour.
    const auto stroke = [&](const QPainterPath& path, const QColor& colour, double width, Qt::PenCapStyle cap) {
        p.setBrush(Qt::NoBrush);
        p.setPen(QPen(kOutline, width + 2.0 * outline, Qt::SolidLine, cap, Qt::RoundJoin));
        p.drawPath(path);
        p.setPen(QPen(colour, width, Qt::SolidLine, cap, Qt::RoundJoin));
        p.drawPath(path);
    };
    switch (power) {
    case RunPerks::Power::Shield: {
        // A crest: a flat top, curving in to a point below.
        QPainterPath crest;
        crest.moveTo(c + QPointF(-e * 0.85, -e * 0.8));
        crest.quadTo(c + QPointF(0, -e * 1.0), c + QPointF(e * 0.85, -e * 0.8));
        crest.lineTo(c + QPointF(e * 0.85, -e * 0.1));
        crest.quadTo(c + QPointF(e * 0.75, e * 0.65), c + QPointF(0, e * 1.05));
        crest.quadTo(c + QPointF(-e * 0.75, e * 0.65), c + QPointF(-e * 0.85, -e * 0.1));
        crest.closeSubpath();
        p.setPen(dark);
        p.setBrush(kShieldBlue);
        p.drawPath(crest);
        p.setPen(QPen(QColor(0xd4, 0xe2, 0xff), e * 0.24, Qt::SolidLine, Qt::RoundCap));
        p.drawLine(c + QPointF(0, -e * 0.6), c + QPointF(0, e * 0.6));
        break;
    }
    case RunPerks::Power::Magnet: {
        // A horseshoe, open at the top, red with pale tips.
        QPainterPath shoe;
        shoe.moveTo(c + QPointF(-e * 0.6, -e * 0.75));
        shoe.lineTo(c + QPointF(-e * 0.6, e * 0.05));
        shoe.arcTo(QRectF(c.x() - e * 0.6, c.y() - e * 0.55, e * 1.2, e * 1.2), 180.0, 180.0);
        shoe.lineTo(c + QPointF(e * 0.6, -e * 0.75));
        const double w = e * 0.44;
        stroke(shoe, QColor(0xe0, 0x22, 0x36), w, Qt::FlatCap);
        p.setPen(QPen(QColor(0xf2, 0xf2, 0xf6), w, Qt::SolidLine, Qt::FlatCap));
        p.drawLine(c + QPointF(-e * 0.6, -e * 0.75 + outline * 0.5), c + QPointF(-e * 0.6, -e * 0.32));
        p.drawLine(c + QPointF(e * 0.6, -e * 0.75 + outline * 0.5), c + QPointF(e * 0.6, -e * 0.32));
        break;
    }
    case RunPerks::Power::Double: {
        // A small cross and a large 2: twice. Drawn as strokes, not text.
        const QColor ink(0x5a, 0x22, 0xc8);
        QPainterPath cross;
        const QPointF x = c + QPointF(-e * 0.62, e * 0.3);
        const double d = e * 0.26;
        cross.moveTo(x + QPointF(-d, -d));
        cross.lineTo(x + QPointF(d, d));
        cross.moveTo(x + QPointF(d, -d));
        cross.lineTo(x + QPointF(-d, d));
        stroke(cross, ink, e * 0.2, Qt::RoundCap);
        QPainterPath two;
        const QPointF o = c + QPointF(e * 0.3, 0);
        const double w = e * 0.45;
        const double h = e * 0.8;
        two.moveTo(o + QPointF(-w, -h * 0.45));
        two.cubicTo(o + QPointF(-w, -h * 1.1), o + QPointF(w, -h * 1.1), o + QPointF(w, -h * 0.4));
        two.cubicTo(o + QPointF(w, -h * 0.05), o + QPointF(-w * 0.2, h * 0.35), o + QPointF(-w, h));
        two.lineTo(o + QPointF(w * 1.05, h));
        stroke(two, ink, e * 0.3, Qt::RoundCap);
        break;
    }
    }
    p.restore();
}

void paintShieldBubble(QPainter& p, QPointF c, double rx, double ry, double strength, double outline)
{
    p.save();
    p.setOpacity(p.opacity() * std::clamp(strength, 0.0, 1.0));
    QRadialGradient fill(c, 1.0);
    fill.setCoordinateMode(QGradient::ObjectMode);
    fill.setCenter(0.5, 0.5);
    fill.setFocalPoint(0.5, 0.5);
    fill.setRadius(0.5);
    fill.setColorAt(0.0, QColor(kShieldBlue.red(), kShieldBlue.green(), kShieldBlue.blue(), 0));
    fill.setColorAt(0.7, QColor(0x9c, 0xbc, 0xff, 40));
    fill.setColorAt(1.0, QColor(0x9c, 0xbc, 0xff, 120));
    p.setPen(QPen(QColor(kOutline.red(), kOutline.green(), kOutline.blue(), 150), outline * 2.4));
    p.setBrush(Qt::NoBrush);
    p.drawEllipse(c, rx, ry);
    p.setPen(QPen(QColor(0xc4, 0xd8, 0xff, 230), outline * 1.2));
    p.setBrush(fill);
    p.drawEllipse(c, rx, ry);
    // A glint on the upper left, so it reads as a bubble.
    p.setPen(QPen(QColor(255, 255, 255, 200), outline * 1.2, Qt::SolidLine, Qt::RoundCap));
    p.setBrush(Qt::NoBrush);
    p.drawArc(QRectF(c.x() - rx * 0.78, c.y() - ry * 0.78, rx * 1.56, ry * 1.56), 105 * 16, 50 * 16);
    p.restore();
}

double powerWarning(double left, double time)
{
    if (left <= 0.0 || left >= RunPerks::kWarnSeconds)
        return 0.0;
    return effects::flash(0.5 - 0.5 * std::cos(time * 2.0 * std::numbers::pi * 2.0));
}

QString coinSound(int multiplier)
{
    if (multiplier <= 1)
        return QString::fromLatin1(Sound::kCoin);
    return QStringLiteral("coin_%1").arg(std::min(multiplier, RunPerks::kMaxMultiplier)); // untranslated: a sound name
}

QString powerStarted(RunPerks::Power power)
{
    switch (power) {
    case RunPerks::Power::Shield:
        return QCoreApplication::translate("RunnerChrome", "Shield! The next knock costs no heart.");
    case RunPerks::Power::Magnet:
        return QCoreApplication::translate("RunnerChrome", "Magnet! Coins come to you.");
    case RunPerks::Power::Double:
        break;
    }
    return QCoreApplication::translate("RunnerChrome", "Double coins!");
}

QString powerEnded(RunPerks::Power power)
{
    switch (power) {
    case RunPerks::Power::Shield:
        return QCoreApplication::translate("RunnerChrome", "The shield is gone.");
    case RunPerks::Power::Magnet:
        return QCoreApplication::translate("RunnerChrome", "The magnet is gone.");
    case RunPerks::Power::Double:
        break;
    }
    return QCoreApplication::translate("RunnerChrome", "Double coins is over.");
}

double paintScoreRows(QPainter& p, const QRectF& panel, double y, double rowH, double s,
                      const QList<int>& table, int rank, const QColor& ink, const QColor& gold,
                      const QFont& plain, const QFont& bold)
{
    for (int i = 0; i < table.size(); ++i) {
        const bool mine = i == rank;
        const QRectF row(panel.left() + 40 * s, y, panel.width() - 80 * s, rowH);
        if (mine) {
            p.setPen(Qt::NoPen);
            p.setBrush(QColor(gold.red(), gold.green(), gold.blue(), 60));
            p.drawRoundedRect(row.adjusted(-8 * s, 1, 8 * s, -1), 6, 6);
        }
        p.setFont(mine ? bold : plain);
        p.setPen(mine ? gold : ink);
        p.drawText(row, Qt::AlignLeft | Qt::AlignVCenter, QCoreApplication::translate("RunnerChrome", "%1.").arg(i + 1));
        p.drawText(row, Qt::AlignRight | Qt::AlignVCenter, QString::number(table[i]));
        y += rowH;
    }
    return y;
}

namespace {
QPainterPath gemPath(QPointF c, double r, int shape)
{
    QPainterPath path;
    switch (shape) {
    case 1:
        path.moveTo(c + QPointF(0, -r * 1.2));
        path.lineTo(c + QPointF(r * 0.85, 0));
        path.lineTo(c + QPointF(0, r * 1.2));
        path.lineTo(c + QPointF(-r * 0.85, 0));
        path.closeSubpath();
        break;
    case 2:
        path.moveTo(c + QPointF(0, -r * 1.15));
        path.lineTo(c + QPointF(r * 1.1, r * 0.8));
        path.lineTo(c + QPointF(-r * 1.1, r * 0.8));
        path.closeSubpath();
        break;
    default:
        path.addEllipse(c, r, r);
        break;
    }
    return path;
}
}

void paintGem(QPainter& p, QPointF c, double r, int shape, double outline, double glint)
{
    p.save();
    const QPainterPath body = gemPath(c, r, shape);
    QLinearGradient cut(c + QPointF(-r, -r), c + QPointF(r, r));
    cut.setColorAt(0.0, kGem.lighter(150));
    cut.setColorAt(0.5, kGem);
    cut.setColorAt(1.0, kGem.darker(190));
    p.setPen(QPen(kOutline, outline, Qt::SolidLine, Qt::RoundCap, Qt::RoundJoin));
    p.setBrush(cut);
    p.drawPath(body);
    // The table: a smaller, paler copy towards the light.
    p.setPen(Qt::NoPen);
    p.setBrush(QColor(0xd8, 0xff, 0xf8, 150));
    p.drawPath(gemPath(c + QPointF(-r * 0.12, -r * 0.15), r * 0.45, shape));
    // A glint: a small four-pointed star.
    if (glint > 0.0) {
        const QPointF g = c + QPointF(-r * 0.4, -r * 0.45);
        const double a = r * (0.35 + 0.45 * glint);
        QPainterPath star;
        star.moveTo(g + QPointF(0, -a));
        star.lineTo(g + QPointF(a * 0.18, -a * 0.18));
        star.lineTo(g + QPointF(a, 0));
        star.lineTo(g + QPointF(a * 0.18, a * 0.18));
        star.lineTo(g + QPointF(0, a));
        star.lineTo(g + QPointF(-a * 0.18, a * 0.18));
        star.lineTo(g + QPointF(-a, 0));
        star.lineTo(g + QPointF(-a * 0.18, -a * 0.18));
        star.closeSubpath();
        p.setBrush(QColor(255, 255, 255, int(255 * std::clamp(glint, 0.0, 1.0))));
        p.drawPath(star);
    }
    p.restore();
}

void paintGemSlot(QPainter& p, QPointF c, double r, int shape, double outline)
{
    p.save();
    p.setPen(QPen(kInk, outline, Qt::SolidLine, Qt::RoundCap, Qt::RoundJoin));
    p.setBrush(QColor(0, 0, 0, 110));
    p.drawPath(gemPath(c, r, shape));
    p.restore();
}

void paintGemSet(QPainter& p, const QRectF& strip, double s, unsigned found)
{
    const double r = 7.5 * s;
    const double pitch = 2.9 * r;
    const QRectF plate(strip.right() - kGemShapes * pitch - 6 * s, strip.bottom() + 6 * s, kGemShapes * pitch + 10 * s,
                       2.9 * r);
    p.save();
    p.setPen(QPen(QColor(kPanelEdge.red(), kPanelEdge.green(), kPanelEdge.blue(), 110), std::max(1.0, s)));
    p.setBrush(QColor(0x14, 0x0c, 0x06, 170));
    p.drawRoundedRect(plate, 8 * s, 8 * s);
    p.restore();
    for (int i = 0; i < kGemShapes; ++i) {
        const QPointF c(plate.left() + 5 * s + pitch * (i + 0.5), plate.center().y());
        if ((found & (1U << unsigned(i))) != 0U)
            paintGem(p, c, r, i, std::max(1.0, 1.4 * s), 0.6);
        else
            paintGemSlot(p, c, r, i, std::max(1.0, 1.4 * s));
    }
}

QString gemFound(const QString& season, int have, bool fresh)
{
    if (!fresh)
        return QCoreApplication::translate("RunnerChrome", "Gem found. %1 has this one already.").arg(season);
    if (have >= kGemShapes)
        return QCoreApplication::translate("RunnerChrome", "New gem! %1: the set is complete!").arg(season);
    return QCoreApplication::translate("RunnerChrome", "New gem! %1: %2 of %3").arg(season).arg(have).arg(kGemShapes);
}

QString goalText(const RunGoals::Goal& goal)
{
    const int n = goal.target;
    switch (goal.kind) {
    case RunGoals::Kind::Coins:
        return QCoreApplication::translate("RunnerChrome", "Collect %1 coins").arg(n);
    case RunGoals::Kind::Metres:
        return QCoreApplication::translate("RunnerChrome", "Run %1 metres").arg(n);
    case RunGoals::Kind::NearMisses:
        return QCoreApplication::translate("RunnerChrome", "Make %1 near misses").arg(n);
    case RunGoals::Kind::Pickups:
        return n == 1 ? QCoreApplication::translate("RunnerChrome", "Take a pick-up")
                      : QCoreApplication::translate("RunnerChrome", "Take %1 pick-ups").arg(n);
    case RunGoals::Kind::Multiplier:
        return QCoreApplication::translate("RunnerChrome", "Reach a %1 times multiplier").arg(n);
    case RunGoals::Kind::Jumps:
        break;
    }
    return QCoreApplication::translate("RunnerChrome", "Jump %1 times").arg(n);
}

QString goalProgress(const RunGoals::Goal& goal)
{
    if (goal.met)
        return QCoreApplication::translate("RunnerChrome", "Met!");
    return QCoreApplication::translate("RunnerChrome", "%1 of %2").arg(goal.progress).arg(goal.target);
}

void paintGoalMark(QPainter& p, QPointF c, double r, bool met, double outline)
{
    p.save();
    if (met) {
        p.setPen(QPen(kOutline, outline));
        p.setBrush(kGold);
        p.drawEllipse(c, r, r);
        // A tick, dark on the gold.
        QPainterPath tick;
        tick.moveTo(c + QPointF(-r * 0.5, r * 0.02));
        tick.lineTo(c + QPointF(-r * 0.12, r * 0.42));
        tick.lineTo(c + QPointF(r * 0.55, -r * 0.4));
        p.setPen(QPen(kOutline, std::max(1.5, r * 0.28), Qt::SolidLine, Qt::RoundCap, Qt::RoundJoin));
        p.setBrush(Qt::NoBrush);
        p.drawPath(tick);
    } else {
        // An empty ring: the goal still to do.
        p.setBrush(Qt::NoBrush);
        p.setPen(QPen(kOutline, r * 0.34 + outline));
        p.drawEllipse(c, r * 0.8, r * 0.8);
        p.setPen(QPen(kInk, r * 0.34));
        p.drawEllipse(c, r * 0.8, r * 0.8);
    }
    p.restore();
}

void paintGoalLine(QPainter& p, const QRectF& row, const RunGoals::Goal& goal, const QFont& font, double s)
{
    const double r = std::min(row.height() * 0.34, 9.0 * s);
    paintGoalMark(p, QPointF(row.left() + r + 2 * s, row.center().y()), r, goal.met, std::max(1.0, 1.4 * s));
    p.setFont(font);
    const QRectF words = row.adjusted(2.0 * r + 10 * s, 0, 0, 0);
    shadowedText(p, words, Qt::AlignLeft | Qt::AlignVCenter, goalText(goal), goal.met ? kGold : kInk, 220);
}

QString scoreVersusBest(int score, int rank, int bestBefore)
{
    if (rank == 0)
        return QCoreApplication::translate("RunnerChrome", "Score %1 — a new best!").arg(score);
    if (bestBefore > score)
        return QCoreApplication::translate("RunnerChrome", "Score %1 — %2 short of your best")
            .arg(score)
            .arg(bestBefore - score);
    return QCoreApplication::translate("RunnerChrome", "Score %1").arg(score);
}

QString goalsHeading(int metBefore)
{
    if (metBefore <= 0)
        return QCoreApplication::translate("RunnerChrome", "Goals this run");
    return QCoreApplication::translate("RunnerChrome", "Goals this run   (%1 met so far)").arg(metBefore);
}

void paintRunSummary(QPainter& p, const RunSummary& m)
{
    const QRectF& panel = m.panel;
    const double s = m.s;
    paintPanel(p, panel, runnerPanel());
    const auto line = [&](const QRectF& r, const QString& text, double size, const QColor& c, bool bold,
                          int flags = Qt::AlignCenter) {
        p.setFont(m.font(size, bold));
        shadowedText(p, r, flags | Qt::TextWordWrap, text, c, 220);
    };
    // Rows as tall as the panel allows: about ten and a half of them.
    const double rowH = std::min((m.legible ? 26.0 : 22.0) * s, (panel.height() - 16 * s) / 10.6);
    double y = panel.top() + 8 * s;
    line(QRectF(panel.left(), y, panel.width(), rowH * 1.3),
         m.caught ? QCoreApplication::translate("RunnerChrome", "Caught by the guardian")
                  : QCoreApplication::translate("RunnerChrome", "Out of hearts. The run is over."),
         18, QColor(0xff, 0x9a, 0x70), true);
    y += rowH * 1.35;
    line(QRectF(panel.left(), y, panel.width(), rowH * 1.1), scoreVersusBest(m.score, m.rank, m.bestBefore), 17,
         m.rank == 0 ? kGold : kInk, true);
    y += rowH * 1.3;

    // Two columns: the best scores on the left, this run's goals on the right.
    const double gap = 16 * s;
    const double colW = (panel.width() - 3 * gap) / 2.0;
    const QRectF left(panel.left() + gap, y, colW, rowH * 6.4);
    const QRectF right(left.right() + gap, y, colW, rowH * 6.4);
    p.save();
    p.setPen(QPen(QColor(kPanelEdge.red(), kPanelEdge.green(), kPanelEdge.blue(), 90), std::max(1.0, s)));
    p.drawLine(QPointF(left.right() + gap / 2.0, y + rowH * 0.2), QPointF(left.right() + gap / 2.0, left.bottom()));
    p.restore();

    line(QRectF(left.left(), y, colW, rowH),
         m.relaxed ? QCoreApplication::translate("RunnerChrome", "Best at the relaxed pace")
                   : QCoreApplication::translate("RunnerChrome", "Best scores"),
         15, kGold, true);
    paintScoreRows(p, left.adjusted(-20 * s, 0, 20 * s, 0), y + rowH * 1.1, rowH, s, m.table, m.rank, kInk, kGold,
                   m.font(16, false), m.font(16, true));

    line(QRectF(right.left(), y, colW, rowH), QCoreApplication::translate("RunnerChrome", "This run's goals"), 15,
         kGold, true);
    double gy = y + rowH * 1.1;
    for (const RunGoals::Goal& g : m.goals) {
        paintGoalLine(p, QRectF(right.left(), gy, colW, rowH), g, m.font(14, g.met), s);
        gy += rowH * 0.95;
        line(QRectF(right.left() + 28 * s, gy, colW - 28 * s, rowH * 0.8), goalProgress(g), 13,
             g.met ? kGold : kInk, g.met, Qt::AlignLeft | Qt::AlignVCenter);
        gy += rowH * 0.85;
    }

    y = left.bottom() + rowH * 0.3;
    line(QRectF(panel.left(), y, panel.width(), rowH),
         QCoreApplication::translate("RunnerChrome", "Space or a click runs again"), 14, kGold, false);
}

} // namespace RunnerChrome
