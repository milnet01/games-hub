#include "canopyart.h"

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

void leaf(QPainter& p, QPointF base, double angle, double length, QColor tip)
{
    p.save();
    p.translate(base);
    p.rotate(angle);
    p.scale(length / 100, length / 100);
    QPainterPath blade;
    blade.cubicTo(-19, -32, -14, -74, 16, -100);
    blade.cubicTo(6, -70, 33, -52, 0, 0);
    p.fillPath(blade, shade(-100, 0, tip, QColor(5, 18, 48)));
    QPainterPath rib;
    rib.quadTo(-5, -65, 16, -100);
    p.setPen(QPen(tip.lighter(125), 1.6));
    p.setBrush(Qt::NoBrush);
    p.drawPath(rib);
    for (int i = 1; i <= 4; ++i)
        dot(p, { 7.0, -19.0 - i * 11 }, 2.6 - i * 0.32, tip);
    p.restore();
}

void fern(QPainter& p)
{
    for (int i = -4; i <= 4; ++i)
        leaf(p, {}, i * 18 - 10, 132 + 36 * std::sin(i * 4.2), i % 2 ? QColor(14, 172, 156) : QColor(59, 113, 217));
    for (int i = -2; i <= 2; ++i)
        leaf(p, {}, i * 31 - 10, 81 - i * 7, kMint);
    bloom(p, { 0, -68 }, 89, QColor(16, 248, 207, 101));
}

void lantern(QPainter& p)
{
    for (int i = -1; i <= 1; ++i) {
        const QPointF at(i * 71, -225 + std::abs(i) * 82 - i * 27);
        QPainterPath stem;
        stem.cubicTo(i * 42, -48, i * 26, at.y() - 26, at.x(), at.y());
        p.setBrush(Qt::NoBrush);
        p.setPen(QPen(QColor(32, 102, 132), 8));
        p.drawPath(stem);
        bloom(p, at, 79, QColor(93, 220, 255, 208));
        p.setPen(QPen(QColor(171, 255, 255), 3));
        p.setBrush(shade(at.y() - 27, at.y() + 11, QColor(118, 85, 245), kMint));
        p.drawEllipse(at, 32, 14);
        for (int j = -2; j <= 2; ++j) {
            const QPointF end = at + QPointF(j * 11, 45 - std::abs(j) * 11);
            p.drawLine(at + QPointF(j * 11, 10), end);
            dot(p, end, 4, kMint);
            p.setPen(QPen(kMint, 1.4));
        }
        dot(p, at, 7, Qt::white);
    }
    for (int i = -2; i <= 2; ++i)
        leaf(p, {}, i * 30, 90 - 24 * std::cos(i * 4), QColor(128, 78, 219));
}

void tree(QPainter& p)
{
    for (int side : { -1, 1 }) {
        p.save();
        p.scale(side, 1);
        QPainterPath limb;
        limb.moveTo(-80, -20);
        limb.cubicTo(68, -280, -232, -560, 345, -905);
        limb.cubicTo(133, -623, 49, -334, 72, -160);
        limb.quadTo(81, -73, 241, 0);
        p.fillPath(limb, shade(-870, -90, QColor(27, 86, 114), QColor(6, 9, 41)));
        for (int i = 0; i < 7; ++i) {
            QPainterPath vein;
            vein.moveTo(i * 29, -16);
            vein.cubicTo(-200 + 44 * i, -344, 60 - i * 12, -515, 289 - i * 43, -795);
            p.setPen(QPen(QColor(20, 142, 159, 118), 3 + i));
            p.setBrush(Qt::NoBrush);
            p.drawPath(vein);
            const double x = 144 + i * 34;
            const double y = -447 + 93 * std::sin(i * 3.7 + side);
            p.setPen(QPen(QColor(19, 71, 96), 5));
            p.drawLine(QPointF(x, -820), QPointF(x, y));
            for (int j = 0; j < 3; ++j)
                dot(p, { x, y - j * 26 }, 8 - j * 2, kMint);
            bloom(p, { x, y }, 62, QColor(44, 255, 217, 152));
        }
        for (int i = 0; i < 10; ++i)
            leaf(p, { 87, -703 }, i * 17 - 28, 250 + 62 * std::sin(i * 9),
                 i % 2 ? QColor(18, 129, 131) : QColor(29, 61, 116));
        for (int i = 0; i < 5; ++i)
            leaf(p, { 41, -36 }, i * 24 - 20, 166 + i * 33, QColor(11, 146, 128));
        p.restore();
    }
}

void plant(QPainter& p, int kind)
{
    const bool pod = kind == 2;
    const double centre = pod ? -166 : -148;
    bloom(p, { 0, centre }, 170, QColor(255, 25, 78, 167));
    p.setPen(QPen(kInk, 14, Qt::SolidLine, Qt::RoundCap, Qt::RoundJoin));
    p.setBrush(shade(-275, -20, kDanger, QColor(102, 11, 62)));
    if (pod) {
        p.drawRoundedRect(QRectF(-16, -810, 32, 613), 14, 14);
        for (int i = 1; i < 7; ++i)
            p.drawEllipse(QPointF(0, -248 - i * 57), 22, 13);
    } else {
        p.drawRoundedRect(QRectF(-48, -181, 96, 178), 15, 15);
    }
    for (int side : { -1, 1 }) {
        p.save();
        p.scale(side, 1);
        QPainterPath thorn;
        if (kind == 1) {
            thorn.moveTo(-12, -2);
            thorn.lineTo(106, -2);
            thorn.quadTo(48, -133, 111, -269);
            thorn.lineTo(58, -231);
            thorn.lineTo(38, -365);
            thorn.lineTo(-10, -270);
        } else {
            thorn.moveTo(0, pod ? -287 : -117);
            thorn.quadTo(63, -286, 108, pod ? -246 : -316);
            thorn.quadTo(108, -152, 45, -75);
            thorn.lineTo(0, pod ? -34 : -160);
        }
        p.setPen(QPen(kInk, 13, Qt::SolidLine, Qt::RoundCap, Qt::RoundJoin));
        p.setBrush(shade(-287, -70, QColor(255, 119, 131), QColor(181, 10, 54)));
        p.drawPath(thorn);
        p.restore();
    }
    p.setBrush(shade(centre - 88, centre + 88, kDanger, QColor(170, 12, 62)));
    p.drawEllipse(QPointF(0, centre), 94, 88);
    p.setPen(QPen(QColor(255, 139, 133), 5));
    p.drawArc(QRectF(-79, centre - 74, 158, 148), 56 * 16, 82 * 16);
    for (int i = 0; i < 2; ++i) {
        const double y = centre + i * 43 - 24;
        const QPolygonF chevron { { -50, y + 21 }, { 0, y - 8 }, { 50, y + 21 } };
        p.setPen(QPen(kInk, 30, Qt::SolidLine, Qt::RoundCap, Qt::RoundJoin));
        p.drawPolyline(chevron);
        p.setPen(QPen(QColor(255, 244, 221), 13, Qt::SolidLine, Qt::RoundCap, Qt::RoundJoin));
        p.drawPolyline(chevron);
    }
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
    p.setBrush(shade(-110, -37, kGold, QColor(255, 158, 14)));
    p.setPen(edge);
    p.drawRoundedRect(QRectF(-37, -105, 74, 68), 19, 19);
    p.drawLine(-24, -76, 24, -76);
    p.setPen(QPen(Qt::white, 4));
    p.drawLine(-15, -76, 15, -76);
}

const Set& art()
{
    // Artwork is in centimetres, anchored at the middle of the bottom edge.
    const auto sprite = [](int w, int h, bool scenery, auto paint) {
        LaneArt::Sprite s;
        s.widthMetres = w / 100.0;
        s.heightMetres = h / 100.0;
        s.hazes = scenery;
        s.haze = kHaze;
        QImage& full = s.sizes[0];
        full = QImage(w, h, QImage::Format_ARGB32_Premultiplied);
        full.fill(Qt::transparent);
        QPainter p(&full);
        p.setRenderHint(QPainter::Antialiasing);
        p.translate(w / 2, h);
        paint(p);
        p.end();
        s.sizes[1] = full.scaledToWidth(w / 3, Qt::SmoothTransformation);
        s.sizes[2] = full.scaledToWidth(w / 9, Qt::SmoothTransformation);
        return s;
    };
    static const Set set {
        sprite(980, 1120, true, tree), sprite(364, 196, true, fern),
        sprite(304, 312, true, lantern), sprite(304, 256, false, paintRider),
        { sprite(350, 342, false, [](QPainter& p) { plant(p, 0); }),
          sprite(350, 390, false, [](QPainter& p) { plant(p, 1); }),
          sprite(350, 800, false, [](QPainter& p) { plant(p, 2); }) }
    };
    return set;
}

QImage sky(QSize size)
{
    QImage out(size, QImage::Format_RGB32);
    QPainter p(&out);
    p.setRenderHint(QPainter::Antialiasing);
    const double w = size.width(), h = size.height(), horizon = h * kHorizon;
    QLinearGradient dusk(0, 0, 0, h);
    dusk.setColorAt(0, QColor(11, 9, 49));
    dusk.setColorAt(0.19, QColor(62, 47, 144));
    dusk.setColorAt(0.34, QColor(171, 125, 241));
    dusk.setColorAt(kHorizon, kHaze);
    dusk.setColorAt(0.56, QColor(11, 30, 58));
    dusk.setColorAt(1, QColor(6, 11, 30));
    p.fillRect(out.rect(), dusk);
    for (int i = 0; i < 520; ++i) {
        const QPointF at(w * fraction(i), horizon * fraction(2118 + i));
        const double r = h * (0.00045 + 0.00155 * fraction(i + 589));
        dot(p, at, r, QColor(208, 244, 255, 175));
        if (i % 27 == 0)
            bloom(p, at, r * 9, QColor(134, 217, 255, 165));
    }
    const double r = std::min(w, h) * 0.086;
    p.save();
    p.translate(w * 0.48, h * 0.252);
    p.rotate(-18);
    bloom(p, {}, 2.4 * r, QColor(90, 241, 255, 195));
    p.setBrush(Qt::NoBrush);
    p.setPen(QPen(QColor(167, 245, 255, 148), r * 0.09));
    p.drawEllipse(QPointF(), r * 1.85, r * 0.24);
    p.setPen(QPen(kMint, r * 0.018));
    p.setBrush(shade(-r, r, QColor(214, 255, 254), QColor(87, 139, 230)));
    p.drawEllipse(QPointF(), r, r);
    p.setBrush(Qt::NoBrush);
    p.setPen(QPen(QColor(226, 255, 255, 192), r * 0.075));
    p.drawArc(QRectF(-1.85 * r, -0.24 * r, r * 3.7, r * 0.48), 180 * 16, 180 * 16);
    p.restore();
    for (int layer = 0; layer < 3; ++layer) {
        for (int i = 0; i < 62; ++i) {
            const double x = w * fraction(i + 78 * layer);
            const double peak = horizon - h * (0.03 + 0.13 * fraction(i + 325 + 73 * layer)
                                                 * (1.0 - layer * 0.3));
            const double radius = w * (0.006 + 0.019 * fraction(i + 723));
            QPainterPath spire;
            spire.moveTo(x - radius * 2, horizon);
            spire.lineTo(x - radius, peak);
            spire.quadTo(x, peak - radius, x + radius, peak);
            spire.lineTo(x + radius * 2, horizon);
            p.fillPath(spire, shade(peak, horizon, QColor(74 - layer * 24, 63, 151), kHaze));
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
    for (int side : { -1, 1 }) {
        p.save();
        p.scale(side, 1);
        p.setPen(QPen(kInk, 8, Qt::SolidLine, Qt::RoundCap, Qt::RoundJoin));
        p.setBrush(shade(-183, 0, QColor(111, 169, 208), kInk));
        p.drawPolygon(QPolygonF { { 36, 5 }, { 216, -103 }, { 304, -113 }, { 347, -177 },
                                  { 411, -184 }, { 478, -27 }, { 544, 5 } });
        p.setBrush(shade(-177, -18, QColor(212, 255, 247), QColor(14, 78, 114)));
        p.drawPolygon(QPolygonF { { 210, 0 }, { 338, -168 }, { 372, -177 }, { 309, -33 }, { 225, 4 } });
        p.setBrush(QColor(12, 22, 48));
        p.drawPolygon(QPolygonF { { 303, 5 }, { 402, -173 }, { 477, 2 } });
        p.setPen(QPen(kMint, 6));
        p.drawLine(325, -6, 409, -143);
        p.drawLine(143, -34, 226, -80);
        for (int i = 0; i < 5; ++i) {
            p.setPen(QPen(QColor(97, 165, 204), 6));
            p.drawLine(374 + i * 8, -24 - i * 14, 449 - i * 6, -24 - i * 14);
        }
        bloom(p, { 397, -146 }, 49, QColor(33, 255, 228, 194));
        p.restore();
    }
    p.setBrush(shade(-104, -4, QColor(45, 99, 136), QColor(6, 12, 36)));
    p.setPen(QPen(kInk, 8));
    p.drawPolygon(QPolygonF { { -222, 8 }, { -150, -94 }, { 150, -94 }, { 222, 8 } });
    p.setBrush(kInk);
    p.setPen(QPen(kMint, 2));
    p.drawPolygon(QPolygonF { { -196, 6 }, { -142, -80 }, { 142, -80 }, { 196, 6 } });
    return out;
}

} // namespace CanopyArt
