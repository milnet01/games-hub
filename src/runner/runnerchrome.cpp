#include "runner/runnerchrome.h"

#include <QCoreApplication>
#include <QFont>
#include <QPainter>
#include <QPainterPath>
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
            table.insert(at, score);
            while (table.size() > kTableSize)
                table.removeLast();
            if (store) {
                QVariantList stored;
                for (int v : table)
                    stored.append(v);
                QSettings().setValue(key, stored);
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
        p.drawText(box.translated(1, 1), Qt::AlignCenter, u.text);
        p.setPen(c);
        p.drawText(box, Qt::AlignCenter, u.text);
    }
}

void paintPanel(QPainter& p, const QRectF& r, bool rim)
{
    QLinearGradient fill(r.topLeft(), r.bottomLeft());
    fill.setColorAt(0.0, QColor(0x2a, 0x1e, 0x12, 238));
    fill.setColorAt(1.0, QColor(0x14, 0x0e, 0x08, 238));
    p.setPen(QPen(kPanelEdge, 2.5));
    p.setBrush(fill);
    p.drawRoundedRect(r, 14, 14);
    if (rim) {
        p.setPen(QPen(QColor(kPanelEdge.red(), kPanelEdge.green(), kPanelEdge.blue(), 90), 1.0));
        p.setBrush(Qt::NoBrush);
        p.drawRoundedRect(r.adjusted(5, 5, -5, -5), 10, 10);
    }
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

} // namespace RunnerChrome
