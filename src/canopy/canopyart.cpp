#include "canopyart.h"
#include "canopyfield.h"

#include "runner/runnerchrome.h"

#include <QPainter>
#include <QPainterPath>

#include <algorithm>
#include <cmath>

namespace CanopyArt {
namespace {
constexpr QColor kInk(9, 7, 33);
using RunnerChrome::fraction;

void bloom(QPainter& p, QPointF at, double radius, QColor tint)
{
    QRadialGradient g(at, radius);
    g.setColorAt(0, tint);
    tint.setAlpha(tint.alpha() / 3);
    g.setColorAt(0.35, tint);
    tint.setAlpha(0);
    g.setColorAt(1, tint);
    p.fillRect(QRectF(at.x() - radius, at.y() - radius, radius * 2, radius * 2), g);
}

QLinearGradient shade(double top, double bottom, QColor light, QColor dark)
{
    QLinearGradient g(0, top, 0, bottom);
    g.setColorAt(0, light);
    g.setColorAt(1, dark);
    return g;
}

void dot(QPainter& p, QPointF at, double radius, QColor colour)
{
    p.setPen(Qt::NoPen);
    p.setBrush(colour);
    p.drawEllipse(at, radius, radius);
}

using Kind = CanopyField::Kind;

void crown(QPainter& p, Kind kind, bool night)
{
    const bool pine = kind == Kind::Pine;
    const bool birch = kind == Kind::Birch;
    const QColor dark = night ? QColor(5, 16, 35) : QColor(14, 48, 39);
    const QColor mid = night ? QColor(11, 32, 54) : pine ? QColor(28, 83, 59)
        : birch ? QColor(109, 142, 47) : QColor(47, 107, 47);
    const QColor light = night ? QColor(34, 62, 87) : birch ? QColor(234, 205, 63)
        : pine ? QColor(99, 146, 71) : QColor(162, 184, 58);
    if (pine) {
        for (int layer = 0; layer < 8; ++layer) {
            const double y = -470 - 80 * layer;
            const double span = 322 - 35 * layer;
            for (int side : { -1, 1 }) {
                QPolygonF bough { { 0, y - 190 }, { side * span, y } };
                for (int j = 0; j < 28; ++j) {
                    const double t = j / 28.0;
                    bough << QPointF(side * span * (1 - t), y - t * 40 + 52 * fraction(j + layer * 28));
                }
                p.setPen(Qt::NoPen);
                p.setBrush(shade(y - 150, y + 20, side > 0 ? light : mid, dark));
                p.drawPolygon(bough);
            }
        }
        return;
    }
    for (unsigned i = 0; i < 36; ++i) {
        const double height = i / 35.0;
        const double width = (birch ? 125 : 190) * (1 - 0.64 * height * height);
        const QPointF at((2 * fraction(241 + i) - 1) * width, -570 - height * 500 + 70 * fraction(i));
        const double radius = 77 + 66 * fraction(120 + i);
        LaneArt::leafCluster(p, at, radius, dark, mid, light, at.x() > -50);
        for (unsigned j = 0; j < 70; ++j) {
            const unsigned seed = i * 70 + j;
            const QPointF offset(1.9 * fraction(seed) - 0.8, 2.0 * fraction(seed + 97) - 1);
            if (QPointF::dotProduct(offset, offset) < 1.15) {
                const double leaf = 4 + fraction(seed + 12) * 10;
                p.setBrush(j % 4 || offset.y() > 0.5 ? mid : light);
                p.drawEllipse(at + offset * radius, leaf, leaf * 0.55);
            }
        }
    }
}

void tree(QPainter& p, Kind kind, bool night)
{
    const bool birch = kind == Kind::Birch;
    const QColor dark = night ? QColor(5, 13, 29) : birch ? QColor(73, 77, 69) : QColor(47, 29, 25);
    const QColor mid = night ? QColor(24, 38, 59) : birch ? QColor(191, 187, 156) : QColor(108, 64, 38);
    const QColor light = night ? QColor(65, 92, 122) : birch ? QColor(255, 246, 201) : QColor(223, 148, 76);
    QLinearGradient bark(-47, 0, 47, 0);
    bark.setColorAt(0, dark);
    bark.setColorAt(0.56, mid);
    bark.setColorAt(0.88, light);
    bark.setColorAt(1, mid);
    p.setPen(Qt::NoPen);
    p.setBrush(QColor(5, 17, 19, 145));
    p.drawEllipse(QPointF(-45, -12), 188, 12);
    for (int side : { -1, 1 }) {
        QPainterPath branch;
        branch.moveTo(0, -307);
        branch.cubicTo(51 * side, -429, 137 * side, -404, 219 * side, -628);
        branch.quadTo(142 * side, -469, 0, -422);
        p.fillPath(branch, mid);
    }
    QPainterPath trunk;
    trunk.moveTo(-110, -10);
    trunk.quadTo(-50, -28, -47, -144);
    trunk.lineTo(-18, -854);
    trunk.lineTo(22, -854);
    trunk.lineTo(43, -145);
    trunk.quadTo(50, -50, 92, -9);
    trunk.quadTo(0, 1, -110, -10);
    p.fillPath(trunk, bark);
    p.save();
    p.setClipPath(trunk);
    for (unsigned i = 0; i < 160; ++i) {
        const double x = -54 + 104 * fraction(i + 4);
        const double y = -605 * fraction(i + 55);
        p.setPen(QPen(i % 4 ? QColor(15, 10, 16, birch ? 182 : 96) : QColor(255, 223, 154, night ? 22 : 70),
                      1 + 6 * fraction(i + 84)));
        p.drawLine(QPointF(x, y), QPointF(x + (birch ? 36 : 6) * fraction(i + 36),
                                          y - (birch ? 5 : 128) * fraction(i + 20)));
    }
    p.restore();
    for (unsigned i = 0; i < 85; ++i) {
        const double x = (fraction(i + 80) - 0.5) * 250;
        p.setPen(QPen(night ? QColor(20, 47, 52) : i % 2 ? QColor(107, 131, 40) : QColor(43, 70, 30), 4));
        p.drawLine(QPointF(x, -6), QPointF(x + 28 * fraction(i + 35) - 14, -10 - fraction(i + 134) * 28));
    }
    crown(p, kind, night);
}

void bike(QPainter& p, bool night)
{
    const QColor orange(255, 73, 12);
    const QPen edge(kInk, 7, Qt::SolidLine, Qt::RoundCap, Qt::RoundJoin);
    p.setPen(Qt::NoPen);
    p.setBrush(QColor(2, 9, 22, 155));
    p.drawEllipse(QPointF(0, -8), 86, 8);
    p.setPen(edge);
    p.setBrush(QColor(47, 50, 59));
    p.drawRoundedRect(QRectF(-16, -82, 32, 78), 11, 11);
    for (int y = -13; y > -60; y -= 10) {
        p.setPen(QPen(QColor(141, 150, 156), 4));
        p.drawLine(-10, y, 0, y + 4);
        p.drawLine(0, y + 4, 10, y);
    }
    for (int side : { -1, 1 }) {
        p.save();
        p.scale(side, 1);
        p.setPen(edge);
        p.setBrush(shade(-99, -28, QColor(65, 73, 94), kInk));
        p.drawPolygon(QPolygonF { { 12, -101 }, { 47, -95 }, { 42, -37 }, { 23, -35 } });
        p.setBrush(QColor(227, 230, 218));
        p.drawRoundedRect(QRectF(19, -72, 18, 45), 7, 7);
        RunnerChrome::outlinedLine(p, { 31, -145 }, { 62, -110 }, 19, orange, 6);
        RunnerChrome::outlinedLine(p, { 47, -110 }, { 79, -117 }, 8, Qt::white, 5);
        dot(p, { 61, -111 }, 11, kInk);
        p.restore();
    }
    p.setPen(edge);
    p.setBrush(shade(-161, -71, QColor(255, 130, 19), QColor(235, 29, 10)));
    p.drawPolygon(QPolygonF { { -27, -74 }, { -44, -145 }, { 0, -165 }, { 44, -145 }, { 27, -74 } });
    p.setPen(QPen(Qt::white, 11));
    p.drawPolyline(QPolygonF { { -33, -130 }, { 0, -111 }, { 33, -130 } });
    p.setPen(edge);
    p.setBrush(shade(-213, -157, QColor(255, 254, 155), kGold));
    p.drawRoundedRect(QRectF(-32, -215, 64, 65), 27, 25);
    p.drawLine(-30, -174, 30, -174);
    p.setBrush(orange);
    p.drawRoundedRect(QRectF(-31, -88, 62, 34), 10, 10);
    p.setPen(QPen(kInk, 14));
    p.drawLine(-19, -69, 19, -69);
    if (night)
        bloom(p, { 0, -69 }, 47, QColor(255, 24, 10));
    p.setPen(QPen(night ? Qt::white : Qt::red, 7));
    p.drawLine(-15, -69, 15, -69);
}
} // namespace

void paintRider(QPainter& p)
{
    p.setPen(Qt::NoPen);
    p.setBrush(QColor(6, 7, 34, 135));
    p.drawEllipse(QPointF(0, -10), 100, 10);
    bloom(p, { 0, -104 }, 148, QColor(255, 204, 41, 162));
    const QPen edge(kInk, 10, Qt::SolidLine, Qt::RoundCap, Qt::RoundJoin);
    p.setPen(edge);
    p.setBrush(shade(-196, -85, kGold, QColor(204, 103, 9)));
    p.drawRoundedRect(QRectF(-45, -165, 90, 91), 25, 25);
    p.setBrush(shade(-212, -146, QColor(255, 249, 149), QColor(255, 164, 8)));
    p.drawEllipse(QPointF(0, -179), 35, 34);
    p.setPen(QPen(kInk, 12));
    p.drawLine(-33, -175, 33, -175);
    p.setPen(QPen(kInk, 7));
    p.drawPolyline(QPolygonF { { -31, -136 }, { 0, -116 }, { 31, -136 } });
    dot(p, { -12, -196 }, 6, Qt::white);
    for (int side : { -1, 1 }) {
        p.save();
        p.scale(side, 1);
        p.setPen(edge);
        p.setBrush(shade(-148, -61, QColor(255, 248, 157), QColor(253, 165, 1)));
        p.drawPolygon(QPolygonF { { 0, -69 }, { 48, -117 }, { 116, -159 }, { 92, -62 }, { 0, -41 } });
        p.drawLine(40, -146, 67, -110);
        p.drawLine(67, -110, 48, -87);
        p.drawLine(68, -94, 94, -125);
        p.setPen(Qt::NoPen);
        p.setBrush(shade(-55, -5, kGold, QColor(255, 169, 8, 0)));
        p.drawPolygon(QPolygonF { { 49, -62 }, { 68, -3 }, { 87, -62 } });
        dot(p, { 68, -69 }, 26, kInk);
        dot(p, { 68, -69 }, 17, kGold);
        bloom(p, { 68, -52 }, 52, QColor(255, 148, 0));
        dot(p, { 68, -69 }, 10, Qt::white);
        p.restore();
    }
    p.setPen(edge);
    p.setBrush(shade(-110, -37, kGold, QColor(255, 158, 14)));
    p.drawRoundedRect(QRectF(-37, -105, 74, 68), 19, 19);
    p.drawLine(-24, -76, 24, -76);
    p.setPen(QPen(Qt::white, 4));
    p.drawLine(-15, -76, 15, -76);
}

namespace {
QColor haze(bool night)
{
    return night ? QColor(44, 68, 107) : QColor(204, 221, 196);
}

Set makeArt(bool night)
{
    // Paint in centimetres from the ground up. Keep the wide crowns at
    // half resolution so the cached haze steps stay small.
    const auto sprite = [night](int w, int h, bool scenery, auto paint) {
        LaneArt::Sprite s;
        s.widthMetres = w / 100.0;
        s.heightMetres = h / 100.0;
        s.hazes = scenery;
        s.haze = haze(night);
        QImage& full = s.sizes[0];
        const int divisor = scenery ? 2 : 1;
        full = QImage(w / divisor, h / divisor, QImage::Format_ARGB32_Premultiplied);
        full.fill(Qt::transparent);
        QPainter p(&full);
        p.setRenderHint(QPainter::Antialiasing);
        p.scale(1.0 / divisor, 1.0 / divisor);
        p.translate(w / 2, h);
        paint(p);
        p.end();
        s.sizes[1] = full.scaledToWidth(full.width() / 2, Qt::SmoothTransformation);
        s.sizes[2] = full.scaledToWidth(full.width() / 5, Qt::SmoothTransformation);
        return s;
    };
    Set result;
    for (size_t i = 0; i < result.trees.size(); ++i) {
        result.trees[i] = sprite(720, 1240, true, [&](QPainter& p) { tree(p, Kind(i), night); });
        if (!night) {
            QImage& base = result.litBases[i];
            base = result.trees[i].sizes[0].copy();
            QPainter p(&base);
            p.setCompositionMode(QPainter::CompositionMode_DestinationIn);
            p.fillRect(base.rect(), shade(base.height() * kBeamTop, base.height() * 0.92, Qt::transparent, Qt::white));
        }
    }
    result.rider = sprite(200, 224, false, [&](QPainter& p) { bike(p, night); });
    return result;
}
} // namespace

const Set& art(bool night)
{
    static const Set day = makeArt(false);
    if (!night)
        return day;
    static const Set moonlit = makeArt(true);
    return moonlit;
}

const Set& lighting(double darkness, Set& twilight)
{
    if (darkness == 0 || darkness == 1)
        return art(darkness == 1);
    // Stagger the trees so their haze caches do not all need rebuilding on one frame.
    constexpr int levels = 32;
    const int kinds = int(twilight.trees.size());
    const int step = qRound(darkness * levels * kinds);
    if (twilight.lightStep == step)
        return twilight;
    const Set& day = art(false);
    const Set& night = art(true);
    const auto blend = [](const LaneArt::Sprite& a, const LaneArt::Sprite& b, double amount) {
        LaneArt::Sprite sprite;
        sprite.widthMetres = a.widthMetres;
        sprite.heightMetres = a.heightMetres;
        sprite.hazes = a.hazes;
        sprite.haze = QColor(qRound(std::lerp(a.haze.red(), b.haze.red(), amount)),
                             qRound(std::lerp(a.haze.green(), b.haze.green(), amount)),
                             qRound(std::lerp(a.haze.blue(), b.haze.blue(), amount)));
        for (size_t i = 0; i < sprite.sizes.size(); ++i) {
            sprite.sizes[i] = a.sizes[i].copy();
            QPainter p(&sprite.sizes[i]);
            // Interpolate the alpha too, so leaves and shadows keep their edges.
            p.setCompositionMode(QPainter::CompositionMode_Source);
            p.setOpacity(amount);
            p.drawImage(0, 0, b.sizes[i]);
        }
        return sprite;
    };
    for (int i = 0; i < kinds; ++i) {
        const int level = (step + i) / kinds;
        if (twilight.lightStep < 0 || level != (twilight.lightStep + i) / kinds)
            twilight.trees[i] = blend(day.trees[i], night.trees[i], double(level) / levels);
    }
    twilight.rider = blend(day.rider, night.rider, double(step) / (levels * kinds));
    twilight.lightStep = step;
    return twilight;
}

QImage sky(QSize size, bool night)
{
    QImage out(size, QImage::Format_RGB32);
    QPainter p(&out);
    p.setRenderHint(QPainter::Antialiasing);
    const double w = size.width(), h = size.height(), horizon = h * kHorizon;
    const QColor mist = haze(night);
    QLinearGradient background(0, 0, 0, h);
    background.setColorAt(0, night ? QColor(3, 9, 34) : QColor(81, 160, 215));
    background.setColorAt(0.31, night ? QColor(29, 57, 106) : QColor(255, 238, 189));
    background.setColorAt(kHorizon, mist);
    background.setColorAt(0.56, night ? QColor(18, 36, 49) : QColor(113, 137, 56));
    background.setColorAt(1, night ? QColor(3, 11, 25) : QColor(42, 66, 31));
    p.fillRect(out.rect(), background);
    if (night) {
        for (unsigned i = 0; i < 200; ++i)
            dot(p, { w * fraction(i), horizon * fraction(1540 + i) }, h * 0.0016, QColor(214, 231, 255, 191));
    }
    const double r = std::min(w, h) * 0.046;
    const QPointF orb(0.575 * w, 0.246 * h);
    bloom(p, orb, (night ? 3.6 : 5.6) * r, night ? QColor(137, 196, 255, 195) : QColor(255, 238, 149));
    dot(p, orb, r, night ? QColor(229, 245, 255) : QColor(255, 255, 221));
    if (night) {
        dot(p, orb + QPointF(-0.36, 0.36) * r, r * 0.24, QColor(175, 204, 235, 140));
        dot(p, orb + QPointF(0.32, -0.28) * r, r * 0.16, QColor(175, 204, 235, 120));
    }
    for (int layer = 0; layer < 3; ++layer) {
        for (unsigned i = 0; i < 170; ++i) {
            const double x = w * fraction(i + layer * 374);
            const double tall = h * (0.08 + 0.095 * fraction(i + 815) - 0.024 * layer);
            const double span = tall * 0.26;
            p.setPen(Qt::NoPen);
            p.setBrush(shade(horizon - tall, horizon, mist.darker(115 + layer * 22), mist));
            p.drawPolygon(QPolygonF { { x - span, horizon }, { x, horizon - tall }, { x + span, horizon } });
        }
    }
    if (night) {
        QImage light(size, QImage::Format_ARGB32_Premultiplied);
        light.fill(Qt::transparent);
        QPainter lamp(&light);
        lamp.translate(w / 2, h * 0.81);
        lamp.scale(w, h);
        const QRectF ground(-0.5, -0.34, 1, 0.54);
        QRadialGradient beam(0, 0, 0.34);
        beam.setColorAt(0, QColor(255, 244, 156, 172));
        beam.setColorAt(0.66, QColor(205, 218, 129, 105));
        beam.setColorAt(1, Qt::transparent);
        lamp.fillRect(ground, beam);
        lamp.setCompositionMode(QPainter::CompositionMode_DestinationIn);
        for (int side : { -1, 1 }) {
            QLinearGradient edge(0.16 * side, 0, 0.26 * side, 0.06);
            edge.setColorAt(0, Qt::white);
            edge.setColorAt(1, Qt::transparent);
            lamp.fillRect(ground, edge);
        }
        lamp.end();
        p.drawImage(0, 0, light);
    } else {
        for (unsigned i = 0; i < 360; ++i) {
            const double t = fraction(i + 452);
            p.setBrush(i % 2 ? QColor(255, 219, 68, 25) : QColor(30, 58, 34, 36));
            p.drawEllipse(QPointF(w * fraction(i), h * (0.51 + t * 0.49)), w * (0.02 + t * 0.06), h * t * 0.021);
        }
    }
    return out;
}

QImage cockpit(QSize size)
{
    QImage out(size, QImage::Format_ARGB32_Premultiplied);
    out.fill(Qt::transparent);
    QPainter p(&out);
    p.setRenderHint(QPainter::Antialiasing);
    p.translate(size.width() * 0.5, size.height());
    p.scale(size.width() / 1000.0, size.height() / 200.0);
    const auto metal = shade(-110, -48, QColor(202, 222, 215), QColor(48, 62, 72));
    for (int side : { -1, 1 }) {
        p.save();
        p.scale(side, 1);
        RunnerChrome::outlinedLine(p, { 73, 12 }, { 261, -93 }, 24, QColor(72, 86, 94), 6);
        RunnerChrome::outlinedLine(p, { 80, 2 }, { 261, -103 }, 5, QColor(196, 204, 191), 0);
        RunnerChrome::outlinedLine(p, { 257, -94 }, { 471, -58 }, 35, QColor(41, 52, 65), 6);
        RunnerChrome::outlinedLine(p, { 255, -102 }, { 424, -141 }, 10, QColor(201, 204, 196), 4);
        p.setPen(QPen(kInk, 6));
        p.setBrush(metal);
        p.drawRoundedRect(QRectF(233, -123, 49, 62), 9, 9);
        dot(p, { 257, -92 }, 11, kInk);
        dot(p, { 257, -92 }, 6, kGold);
        p.translate(365, -89);
        p.rotate(11);
        p.setPen(QPen(kInk, 6));
        p.setBrush(shade(-47, 65, QColor(73, 85, 91), QColor(12, 17, 23)));
        p.drawRoundedRect(QRectF(-68, -41, 136, 160), 38, 38);
        for (int i = 0; i < 4; ++i) {
            p.setBrush(metal);
            p.drawRoundedRect(QRectF(-63 + 32 * i, -43, 32, 42), 10, 10);
        }
        p.setPen(QPen(QColor(232, 112, 31), 12));
        p.drawLine(-63, 58, 66, 33);
        p.restore();
    }
    p.setPen(QPen(kInk, 7));
    p.setBrush(metal);
    p.drawPolygon(QPolygonF { { -145, 6 }, { -122, -82 }, { 122, -82 }, { 145, 6 } });
    p.setBrush(QColor(11, 23, 32));
    p.drawRoundedRect(QRectF(-109, -70, 218, 82), 14, 14);
    return out;
}

} // namespace CanopyArt
