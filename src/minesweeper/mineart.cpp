#include "minesweeperview.h"

#include "cards/wincelebration.h"
#include "effects.h"

#include <QPainter>
#include <QPainterPath>

#include <algorithm>
#include <cmath>
#include <numbers>
#include <random>

namespace {

constexpr QColor kSeam(5, 16, 32);
// The lightest stop of an opened square: the worst case for the digits.
constexpr QColor kWellLight(23, 49, 75);
constexpr QColor kIce(115, 243, 255);
constexpr QColor kGold(255, 215, 101);
constexpr QColor kDigits[] = {
    QColor(0, 0, 0, 0), QColor(106, 182, 255), QColor(109, 241, 140), QColor(255, 120, 119),
    QColor(193, 153, 255), QColor(255, 178, 68), QColor(75, 232, 239),
    QColor(255, 130, 184), QColor(235, 240, 255)
};

QPointF direction(double angle)
{
    return { std::cos(angle), std::sin(angle) };
}

void paintBackdrop(QPainter& p, const QRectF& area, const QRectF& board)
{
    const double reach = std::max(area.width(), area.height());
    QRadialGradient light(area.center() - QPointF(area.width() * 0.16, area.height() * 0.28), reach * 0.85);
    light.setColorAt(0, QColor(20, 105, 132));
    light.setColorAt(0.52, QColor(17, 47, 77));
    light.setColorAt(1, QColor(6, 11, 30));
    p.fillRect(area, light);

    const double step = reach / 16;
    p.setPen(QPen(QColor(132, 225, 255, 23), 1.2));
    for (int i = 1; i <= 12; ++i) {
        p.setBrush(Qt::NoBrush);
        p.drawEllipse(board.center(), i * step, i * step);
    }
    for (int i = 0; i < 72; ++i) {
        const QPointF ray = direction(i * std::numbers::pi / 36);
        p.setBrush(Qt::NoBrush);
        p.drawLine(board.center() + ray * step * 6, board.center() + ray * step * (i % 3 ? 6.1 : 6.22));
    }
    p.setPen(Qt::NoPen);
    for (int i = 16; i > 6; i -= 2) {
        p.setBrush(QColor(1, 6, 20, 33));
        p.drawRoundedRect(board.adjusted(-i, 4 - i, i, 4 + i), i, i);
    }
    p.setPen(QPen(QColor(85, 184, 214), 1.5));
    p.setBrush(kSeam);
    p.drawRoundedRect(board.adjusted(-6, -6, 6, 6), 10, 10);
}

// The face artwork uses a hundred units per square, including the gutter.
void paintCover(QPainter& p, bool lit)
{
    p.setPen(Qt::NoPen);
    for (int i = 0; i < 3; ++i) {
        p.setBrush(QColor(0, 0, 0, 55));
        p.drawRoundedRect(QRectF(2 + i, 9 + i, 96 - 2 * i, 91 - 2 * i), 16, 16);
    }
    QLinearGradient foot(0, 0, 88, 100);
    foot.setColorAt(0, QColor(146, 235, 255));
    foot.setColorAt(0.6, QColor(29, 110, 155));
    foot.setColorAt(1, QColor(15, 55, 101));
    p.setBrush(foot);
    p.drawRoundedRect(QRectF(4, 3, 92, 93), 15, 15);

    QLinearGradient face(35, 1, 60, 93);
    face.setColorAt(0, lit ? Qt::white : QColor(162, 232, 251));
    face.setColorAt(0.38, lit ? QColor(93, 226, 254) : QColor(74, 173, 218));
    face.setColorAt(0.88, lit ? QColor(40, 172, 221) : QColor(44, 116, 179));
    face.setColorAt(1, lit ? kIce : QColor(72, 154, 208));
    p.setPen(QPen(lit ? Qt::white : QColor(147, 227, 255), lit ? 5 : 1.8));
    p.setBrush(face);
    p.drawRoundedRect(QRectF(6, 4, 88, 83), 13, 13);

    QPainterPath gloss;
    gloss.moveTo(10, 45);
    gloss.lineTo(10, 18);
    gloss.quadTo(10, 8, 20, 8);
    gloss.lineTo(80, 8);
    gloss.quadTo(90, 8, 90, 18);
    gloss.lineTo(90, 27);
    gloss.quadTo(53, 27, 10, 50);
    gloss.closeSubpath();
    QLinearGradient sheen(15, 7, 42, 49);
    sheen.setColorAt(0, QColor(255, 255, 255, 180));
    sheen.setColorAt(1, QColor(255, 255, 255, 28));
    p.setPen(Qt::NoPen);
    p.setBrush(sheen);
    p.drawPath(gloss);
    if (lit) {
        QRadialGradient aura(50, 50, 61);
        aura.setColorAt(0, QColor(255, 255, 255, 130));
        aura.setColorAt(1, QColor(83, 255, 255, 0));
        p.fillRect(QRectF(0, 0, 100, 100), aura);
    }
}

void paintOpen(QPainter& p, QFont font, int digit, bool large)
{
    QLinearGradient well(0, 0, 12, 98);
    well.setColorAt(0, QColor(4, 13, 29));
    well.setColorAt(0.18, QColor(13, 31, 54));
    well.setColorAt(1, kWellLight);
    p.setPen(QPen(QColor(43, 77, 104), 2));
    p.setBrush(well);
    p.drawRoundedRect(QRectF(2, 2, 96, 96), 8, 8);
    if (!digit)
        return;

    font.setBold(true);
    font.setPixelSize(100);
    const QString text = QString::number(digit);
    const QRectF ink = QFontMetricsF(font).tightBoundingRect(text);
    if (ink.isEmpty())
        return;
    const double fit = std::min((large ? 78 : 65) / ink.height(), 80 / ink.width());
    p.translate(50, 50);
    p.scale(fit, fit);
    p.setFont(font);
    p.setPen(kDigits[digit].darker(320));
    for (int i = 0; i < 8; ++i)
        p.drawText(direction(i * std::numbers::pi / 4) * 3 - ink.center(), text);
    p.setPen(kDigits[digit]);
    p.drawText(-ink.center(), text);
}

void paintMine(QPainter& p, QColor edge, QColor body, QColor shadow = QColor(155, 5, 34))
{
    p.setPen(QPen(edge, 7, Qt::SolidLine, Qt::RoundCap));
    for (int i = 0; i < 4; ++i) {
        const QPointF spike = direction(i * std::numbers::pi / 4) * 36;
        p.setBrush(Qt::NoBrush);
        p.drawLine(QPointF(50, 50) - spike, QPointF(50, 50) + spike);
    }
    QRadialGradient shell(40, 37, 42);
    shell.setColorAt(0, Qt::white);
    shell.setColorAt(0.26, body);
    shell.setColorAt(1, shadow);
    p.setPen(QPen(edge, 3));
    p.setBrush(shell);
    p.drawEllipse(QPointF(50, 50), 25, 25);
}

void paintFlag(QPainter& p, const QRectF& cell, double scale)
{
    p.save();
    p.translate(cell.center());
    p.scale(cell.width() * scale / 100, cell.height() * scale / 100);
    p.setPen(QPen(kSeam, 10, Qt::SolidLine, Qt::RoundCap));
    p.setBrush(Qt::NoBrush);
    p.drawLine(-18, -34, -18, 29);
    p.setPen(QPen(Qt::white, 4));
    p.setBrush(Qt::NoBrush);
    p.drawLine(-18, -34, -18, 29);
    p.setPen(Qt::NoPen);
    p.setBrush(kSeam);
    p.drawRoundedRect(QRectF(-37, 24, 41, 12), 5, 5);
    QPainterPath cloth;
    cloth.moveTo(-18, -31);
    cloth.cubicTo(4, -44, 11, -19, 38, -29);
    cloth.lineTo(32, 6);
    cloth.cubicTo(12, 17, 2, -7, -18, 6);
    cloth.closeSubpath();
    p.setPen(QPen(kSeam, 4, Qt::SolidLine, Qt::RoundCap, Qt::RoundJoin));
    p.setBrush(QColor(0xe5, 0x3d, 0x3d));
    p.drawPath(cloth);
    p.setPen(QPen(Qt::white, 2));
    p.setBrush(kGold);
    p.drawEllipse(QPointF(-18, -35), 5, 5);
    p.restore();
}

} // namespace

void MinesweeperView::prepareArt(const QRect& board, int side, bool legible)
{
    const qreal ratio = devicePixelRatioF();
    if (m_background.size() == size() * ratio && m_background.devicePixelRatio() == ratio
        && board == m_cachedBoard && m_cachedFont == font() && m_cachedLegible == legible)
        return;
    m_cachedBoard = board;
    m_cachedFont = font();
    m_cachedLegible = legible;
    m_background = QPixmap(size() * ratio);
    m_background.setDevicePixelRatio(ratio);
    QPainter back(&m_background);
    back.setRenderHint(QPainter::Antialiasing);
    paintBackdrop(back, rect(), board);

    const int pixels = qRound(side * ratio);
    const auto face = [pixels](QPixmap& image, auto paint) {
        image = QPixmap(pixels, pixels);
        image.fill(kSeam);
        QPainter p(&image);
        p.setRenderHint(QPainter::Antialiasing);
        p.scale(pixels / 100.0, pixels / 100.0);
        paint(p);
    };
    face(m_covered, [](QPainter& p) { paintCover(p, false); });
    face(m_lit, [](QPainter& p) { paintCover(p, true); });
    for (int i = 0; i <= 8; ++i)
        face(m_open[i], [&](QPainter& p) { paintOpen(p, font(), i, legible); });
    face(m_mine, [&](QPainter& p) {
        paintOpen(p, font(), 0, false);
        paintMine(p, QColor(255, 155, 133), QColor(255, 85, 66));
    });
    face(m_detonated, [](QPainter& p) {
        p.setPen(QPen(kGold, 5));
        p.setBrush(QColor(131, 29, 40));
        p.drawRoundedRect(QRectF(4, 4, 92, 92), 12, 12);
        paintMine(p, kGold, kGold);
    });
}

namespace {

void fittedText(QPainter& p, const QRectF& box, const QString& text, QColor colour, double height)
{
    QFont font = p.font();
    font.setBold(true);
    font.setPixelSize(100);
    const QFontMetricsF metrics(font);
    const double scale = std::min(height / metrics.height(), box.width() / metrics.horizontalAdvance(text));
    font.setPixelSize(std::max(1, int(100 * scale)));
    p.setFont(font);
    p.setPen(colour);
    p.drawText(box, Qt::AlignCenter | Qt::TextDontClip, text);
}

void paintBurst(QPainter& p, const QPointF& centre, double side, double t, bool hit)
{
    const double reach = side * (hit ? 1.55 : 0.88);
    const double radius = reach * std::sqrt(t);
    p.save();
    p.translate(centre);
    if (hit && t < 0.55) {
        QRadialGradient flash(0, 0, reach);
        flash.setColorAt(0, QColor(255, 255, 223));
        flash.setColorAt(0.42, kGold);
        flash.setColorAt(1, QColor(255, 109, 20, 0));
        p.setOpacity(effects::flash(1.0 - t / 0.55));
        p.setPen(Qt::NoPen);
        p.setBrush(flash);
        p.drawEllipse(QPointF(), reach, reach);
    }
    p.setOpacity(effects::motion(1.0 - t));
    p.setPen(QPen(kGold, side * 0.055));
    p.setBrush(Qt::NoBrush);
    p.drawEllipse(QPointF(), radius, radius);
    const int rays = effects::particles(hit ? 16 : 7);
    for (int i = 0; i < rays; ++i) {
        const QPointF ray = direction(2 * std::numbers::pi * i / rays + 0.25);
        p.setPen(QPen(i % 2 ? Qt::white : QColor(255, 154, 58), side * 0.065, Qt::SolidLine, Qt::RoundCap));
        p.setBrush(Qt::NoBrush);
        p.drawLine(ray * radius * 0.85, ray * radius * (i % 2 ? 1.3 : 1.55));
    }
    p.restore();
}

} // namespace

void MinesweeperView::paintReadout(QPainter& p, const QRect& board) const
{
    p.save();
    const double h = readoutHeight() * 0.87;
    const double w = std::min(width() - 20.0, std::clamp(double(board.width()), h * 10, h * 14));
    const QRectF panel((width() - w) / 2, board.top() - readoutHeight() - 5, w, h);
    p.setPen(QPen(QColor(80, 156, 184), 1.5));
    p.setBrush(QColor(7, 23, 44));
    p.drawRoundedRect(panel, h * 0.26, h * 0.26);
    p.setBrush(Qt::NoBrush);
    p.drawLine(panel.center() - QPointF(0, h * 0.3), panel.center() + QPointF(0, h * 0.3));

    const auto counter = [&](bool clock, const QString& label, const QString& value) {
        const QColor accent = clock ? kIce : kGold;
        const double x = panel.x() + (clock ? w / 2 : 0);
        const double icon = std::min(h, w / 12);
        const QPointF centre(x + icon * 0.68, panel.center().y());
        if (clock) {
            p.setPen(QPen(accent, icon * 0.06, Qt::SolidLine, Qt::RoundCap));
            p.setBrush(Qt::NoBrush);
            p.drawEllipse(centre, icon * 0.29, icon * 0.29);
            p.setBrush(Qt::NoBrush);
            p.drawPolyline(QPolygonF { centre - QPointF(0, icon * 0.16), centre,
                                       centre + QPointF(0.12, 0.06) * icon });
        } else {
            p.save();
            const double scale = icon * 0.32 / 36;
            p.translate(centre);
            p.scale(scale, scale);
            p.translate(-50, -50);
            paintMine(p, QColor(225, 242, 255), QColor(60, 81, 107), kSeam);
            p.restore();
        }
        const double left = x + icon * 1.17;
        const double space = w / 2 - icon * 1.43;
        const double split = space * (clock ? 0.38 : 0.59);
        fittedText(p, QRectF(left, panel.y(), split, h), label, Qt::white, h * 0.55);
        fittedText(p, QRectF(left + split + 3, panel.y(), space - split - 3, h), value, accent, h * 0.83);
    };
    counter(false, tr("Mines left"), QString::number(m_field->minesRemaining()));
    counter(true, tr("Time"), WinCelebration::clockText(int(elapsedMs() / 1000)));
    p.restore();
}

void MinesweeperView::paintField(QPainter& p, const QRect& board, int side, const QRect& dirty) const
{
    const bool lost = m_field->state() == Minefield::State::Lost;
    const int columns = m_field->width();
    const auto box = [&](int key) {
        return QRect(board.x() + key % columns * side, board.y() + key / columns * side, side, side);
    };
    p.save();
    if (lost && m_finish.duration) {
        const double shake = std::min(1.0, m_finish.progress(m_now) * 3);
        const double amount = effects::shake(4 * (1 - shake));
        p.translate(qRound(amount * std::sin(18 * shake)), qRound(amount * std::sin(25 * shake)));
    }
    const auto& squares = m_field->squares();
    for (int key = 0; key < int(squares.size()); ++key) {
        const QRect cell = box(key);
        if (!cell.intersects(dirty))
            continue;
        const auto& square = squares[key];
        const double t = m_motion[key].progress(m_now);
        if (!square.revealed || t < 0) {
            p.drawPixmap(cell, key == m_hover && !lost ? m_lit : m_covered);
            if (square.flagged || (!square.revealed && t < 1)) {
                double scale = 1;
                if (t >= 0 && t < 1)
                    scale = square.flagged ? 1 - effects::motion(0.8 * std::pow(1 - t, 2) * std::cos(8 * t))
                                           : 1 - t * t;
                paintFlag(p, cell, scale);
            }
        } else if (square.mine) {
            p.drawPixmap(cell, key == m_hit ? m_detonated : m_mine);
        } else {
            p.drawPixmap(cell, m_open[square.neighbours]);
            if (t < 1) {
                const int press = qRound(effects::motion(side * 0.13) * t);
                p.setOpacity(1 - t);
                p.drawPixmap(cell.adjusted(press, press, -press, -press), m_covered);
                p.setOpacity(1);
            }
        }
    }
    if (lost) {
        p.setClipRect(board);
        for (int key = 0; key < int(squares.size()); ++key) {
            const auto& square = squares[key];
            const double t = m_motion[key].progress(m_now);
            if (square.mine && t >= 0 && t < 1)
                paintBurst(p, QRectF(box(key)).center(), side, t, key == m_hit);
            if (square.flagged && !square.mine) {
                const QRectF cell = box(key);
                for (const bool outline : { true, false }) {
                    const double inset = side * 0.18;
                    const QRectF mark = cell.adjusted(inset, inset, -inset, -inset);
                    p.setPen(QPen(outline ? kSeam : Qt::white, side * (outline ? 0.21 : 0.1),
                                  Qt::SolidLine, Qt::RoundCap));
                    p.setBrush(Qt::NoBrush);
                    p.drawLine(mark.topLeft(), mark.bottomRight());
                    p.setBrush(Qt::NoBrush);
                    p.drawLine(mark.topRight(), mark.bottomLeft());
                }
            }
        }
    }
    if (m_field->state() == Minefield::State::Won)
        paintWin(p, board);
    p.restore();
}

void MinesweeperView::paintWin(QPainter& p, const QRectF& board) const
{
    p.setClipRect(board);
    const double t = m_finish.progress(m_now);
    if (t < 1) {
        const double span = board.width() * 0.19;
        const double x = board.left() - span + (board.width() + 2 * span) * t;
        const QPointF half(span * 0.42, span * 0.25 * span / board.height());
        const QPointF centre(x, board.center().y());
        QLinearGradient beam(centre - half, centre + half);
        beam.setColorAt(0, QColor(255, 227, 100, 0));
        beam.setColorAt(0.5, QColor(255, 244, 159, 126));
        beam.setColorAt(1, QColor(255, 227, 100, 0));
        p.setOpacity(effects::motion(1.0));
        p.fillRect(QRectF(x - span, board.top(), 2 * span, board.height()), beam);

        std::mt19937 engine(m_sparkSeed);
        constexpr QColor colours[] = { kIce, kGold, QColor(255, 115, 165), QColor(140, 255, 170), QColor(255, 255, 255) };
        const double length = board.height() * 0.024;
        p.setOpacity(std::min(1.0, 4 * (1 - t)));
        for (int i = 0; i < effects::particles(130); ++i) {
            const double angle = (engine() % 1000) * 2 * std::numbers::pi / 1000;
            const double speed = 0.36 + (engine() % 1000) * 0.00067;
            const QPointF ray = direction(angle);
            const QPointF pos = board.center() + QPointF(ray.x() * board.width() * speed * t,
                board.height() * ((ray.y() * speed - 0.4) * t + 0.82 * t * t));
            p.setPen(QPen(colours[i % std::size(colours)], length * 0.42, Qt::SolidLine, Qt::RoundCap));
            p.setBrush(Qt::NoBrush);
            p.drawLine(pos, pos + ray * length);
        }
        p.setOpacity(1);
    }

    const double w = std::min(board.width() * 0.80, board.height() * 1.08);
    const double h = w * 0.32;
    const QRectF panel(board.center() - QPointF(w / 2, h / 2), QSizeF(w, h));
    p.setPen(QPen(kGold, std::max(2.0, h * 0.025)));
    p.setBrush(QColor(5, 28, 48, 246));
    p.drawRoundedRect(panel, h * 0.16, h * 0.16);
    fittedText(p, panel.adjusted(10, 0, -10, -h * 0.52), tr("Field cleared!"), kGold, h * 0.37);
    const int seconds = int(elapsedMs() / 1000);
    const QString time = seconds == 1 ? tr("1 second") : tr("%n seconds", nullptr, seconds);
    fittedText(p, panel.adjusted(10, h * 0.4, -10, 0), time, Qt::white, h * 0.53);
}
