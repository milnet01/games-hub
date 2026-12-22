#include "theme.h"

#include <QFontMetricsF>
#include <QImage>
#include <QLinearGradient>
#include <QPainterPath>
#include <QRadialGradient>
#include <QRegularExpression>

#include <algorithm>
#include <cmath>

namespace Theme {

void paintFeltFresh(QPainter& p, const QRectF& r, const QColor& top, const QColor& bottom,
                    double radius)
{
    QPainterPath path;
    if (radius > 0)
        path.addRoundedRect(r, radius, radius);
    else
        path.addRect(r);

    QLinearGradient g(r.topLeft(), r.bottomLeft());
    g.setColorAt(0.0, top);
    g.setColorAt(1.0, bottom);
    p.fillPath(path, g);

    // A wide, very soft highlight over the middle of the cloth. Without it a
    // large table reads as a flat block of colour.
    p.save();
    p.setClipPath(path);
    QRadialGradient glow(r.center() - QPointF(0, r.height() * 0.12), r.width() * 0.75);
    glow.setColorAt(0.0, QColor(255, 255, 255, 22));
    glow.setColorAt(1.0, QColor(255, 255, 255, 0));
    p.fillRect(r, glow);

    // Vignette at the edges, so the cloth falls away rather than stopping.
    QRadialGradient vignette(r.center(), std::max(r.width(), r.height()) * 0.72);
    vignette.setColorAt(0.55, QColor(0, 0, 0, 0));
    vignette.setColorAt(1.0, QColor(0, 0, 0, 60));
    p.fillRect(r, vignette);
    p.restore();
}

namespace {

// The last felt painted, as pixels. One entry, not one per game: the hub shows
// one game at a time, and at 3840x2160 an entry is about 33 MB.
struct FeltCache {
    QImage image;
    QSizeF size;
    QPointF phase; // where the felt starts within its first device pixel
    QRgb top = 0;
    QRgb bottom = 0;
    double radius = -1.0;
    qreal dpr = 0.0;
    bool antialiased = false;
};

bool g_feltCache = true;

} // namespace

void setFeltCache(bool on)
{
    g_feltCache = on;
}

// Three full-surface gradient passes cost 12 ms a frame at 3840x2160 (GHUB-0345),
// most of the 16.7 ms a 60 Hz frame has, and every game that animates repaints
// its whole window per tick. The felt depends only on its size, colours and
// where it starts within a pixel, so it is painted once onto whole device
// pixels and copied after that. A painter that scales or rotates, a fade or
// another blend mode paints it fresh, as before. GUI thread only, as all
// widget painting is.
void paintFelt(QPainter& p, const QRectF& r, const QColor& top, const QColor& bottom, double radius)
{
    const QTransform& world = p.worldTransform();
    if (!g_feltCache || r.isEmpty() || world.type() > QTransform::TxTranslate || p.opacity() < 1.0
        || p.compositionMode() != QPainter::CompositionMode_SourceOver) {
        paintFeltFresh(p, r, top, bottom, radius);
        return;
    }

    // In device pixels: the felt, and the whole pixels it touches.
    const qreal dpr = p.device() ? p.device()->devicePixelRatio() : 1.0;
    const QPointF shift(world.dx(), world.dy());
    const QPointF from = (r.topLeft() + shift) * dpr;
    const QPointF to = (r.bottomRight() + shift) * dpr;
    const QPoint origin(int(std::floor(from.x())), int(std::floor(from.y())));
    const QSize px(int(std::ceil(to.x())) - origin.x(), int(std::ceil(to.y())) - origin.y());
    const QPointF phase = from - QPointF(origin);

    static FeltCache cache;
    const bool antialiased = p.testRenderHint(QPainter::Antialiasing);
    if (cache.image.isNull() || cache.size != r.size() || cache.phase != phase || cache.top != top.rgba()
        || cache.bottom != bottom.rgba() || cache.radius != radius || cache.dpr != dpr
        || cache.antialiased != antialiased) {
        // A felt on whole pixels with square corners covers every pixel, so
        // the copy needs no alpha and is a plain copy rather than a blend.
        const bool covers = radius <= 0 && phase.isNull() && QSizeF(px) == r.size() * dpr;
        QImage image(px, covers ? QImage::Format_RGB32 : QImage::Format_ARGB32_Premultiplied);
        image.setDevicePixelRatio(dpr);
        image.fill(Qt::transparent);
        QPainter q(&image);
        q.setRenderHint(QPainter::Antialiasing, antialiased);
        q.translate(shift - QPointF(origin) / dpr);
        paintFeltFresh(q, r, top, bottom, radius);
        q.end();
        cache = { std::move(image), r.size(), phase, top.rgba(), bottom.rgba(), radius, dpr, antialiased };
    }
    p.drawImage(QPointF(origin) / dpr - shift, cache.image);
}

QRectF paintWoodFrame(QPainter& p, const QRectF& inner, double width, double radius)
{
    const QRectF frame = inner.adjusted(-width, -width, width, width);

    QPainterPath path;
    path.addRoundedRect(frame, radius, radius);

    QLinearGradient g(frame.topLeft(), frame.bottomLeft());
    g.setColorAt(0.0, kWoodLight);
    g.setColorAt(0.35, kWood);
    g.setColorAt(1.0, kWoodDark);
    p.fillPath(path, g);

    // Grain: a handful of darker streaks running the long way, clipped to the
    // frame and kept faint.
    p.save();
    QPainterPath ring = path;
    QPainterPath hole;
    hole.addRoundedRect(inner, std::max(0.0, radius - width * 0.5), std::max(0.0, radius - width * 0.5));
    ring = ring.subtracted(hole);
    p.setClipPath(ring);
    p.setPen(QPen(QColor(0, 0, 0, 34), std::max(1.0, width * 0.14)));
    for (int i = 0; i < 5; ++i) {
        const double t = (i + 0.5) / 5.0;
        const double y = frame.top() + frame.height() * t;
        p.drawLine(QPointF(frame.left(), y), QPointF(frame.right(), y + width * 0.3));
    }
    p.restore();

    // A bright top edge and a dark bottom one give the frame its thickness.
    p.setBrush(Qt::NoBrush);
    p.setPen(QPen(QColor(255, 255, 255, 40), 1));
    p.drawPath(path);
    p.setPen(QPen(QColor(0, 0, 0, 90), 1));
    p.drawRoundedRect(inner.adjusted(-1, -1, 1, 1), radius * 0.4, radius * 0.4);

    return frame;
}

void paintContactShadow(QPainter& p, const QPointF& centre, double radius)
{
    p.save();
    p.setPen(Qt::NoPen);
    QRadialGradient g(centre + QPointF(radius * 0.10, radius * 0.16), radius * 1.35);
    g.setColorAt(0.0, QColor(0, 0, 0, 90));
    g.setColorAt(0.62, QColor(0, 0, 0, 55));
    g.setColorAt(1.0, QColor(0, 0, 0, 0));
    p.setBrush(g);
    p.drawEllipse(centre + QPointF(radius * 0.10, radius * 0.16), radius * 1.35, radius * 1.35);
    p.restore();
}

void paintDropShadow(QPainter& p, const QRectF& r, double radius, double depth)
{
    p.save();
    p.setPen(Qt::NoPen);
    // Three stacked translucent rects fake a blur far more cheaply than a real
    // one, and at card size the difference is invisible.
    for (int i = 3; i >= 1; --i) {
        const double spread = depth * i * 0.6;
        p.setBrush(QColor(0, 0, 0, 22));
        p.drawRoundedRect(r.adjusted(-spread * 0.4, spread * 0.2, spread * 0.4, spread),
                          radius + spread * 0.3, radius + spread * 0.3);
    }
    p.restore();
}

void paintInlay(QPainter& p, const QRectF& r, double radius, const QColor& colour)
{
    p.setBrush(Qt::NoBrush);
    p.setPen(QPen(colour, 1.2));
    p.drawRoundedRect(r, radius, radius);
}

void paintTurnLight(QPainter& p, const QRectF& area, double level, bool legible)
{
    if (level <= 0.0 || area.width() <= 0.0 || area.height() <= 0.0)
        return;

    const double lit = std::clamp(level, 0.0, 1.0);

    // The gradient, shaped to the ellipse inscribed in `area`. Scaling the
    // painter by the half-extents and drawing a unit circle is what makes an
    // oblong area give an ellipse; a QRadialGradient with one radius would
    // give a circle in the middle of it whatever the shape.
    p.save();
    p.setRenderHint(QPainter::Antialiasing, true);
    p.translate(area.center());
    p.scale(area.width() / 2.0, area.height() / 2.0);

    // The pool is FLAT most of the way out and then falls off, rather than
    // peaking at the centre. On a card game the centre of the area is under
    // the cards, so a centre-peaked gradient hides its brightest part and
    // shows only its faintest -- which reads as a wireframe oval rather than
    // as a light. Photographed before and after to settle it.
    QRadialGradient glow(QPointF(0, 0), 1.0);
    QColor core = kGold;
    core.setAlphaF(float(lit * (legible ? 0.82 : 0.58)));
    QColor mid = kGold;
    mid.setAlphaF(float(lit * (legible ? 0.68 : 0.48)));
    QColor rim = kGold;
    rim.setAlphaF(0.0);
    glow.setColorAt(0.0, core);
    glow.setColorAt(0.62, mid);
    glow.setColorAt(1.0, rim);
    p.setPen(Qt::NoPen);
    p.setBrush(glow);
    p.drawEllipse(QPointF(0, 0), 1.0, 1.0);
    p.restore();
    // No outline round it: the owner asked for the ring to go, the glow
    // being enough on its own (GHUB-0217).
}

void paintCellCursor(QPainter& p, const QRectF& cell, bool legible)
{
    // Thick enough to be a band rather than a line, and thicker again under
    // the switch. The floor keeps it visible on Minesweeper's smallest cells,
    // and there are TWO floors rather than one: Expert's cells are small
    // enough that a single floor swallowed the difference between the two
    // modes, so the switch drew the same cursor it drew with the switch off.
    const double band = legible ? std::max(3.0, cell.width() * 0.12)
                                : std::max(2.0, cell.width() * 0.07);

    p.save();
    // Qt::NoBrush before every shape: drawRect fills with whatever brush was
    // last set as well as stroking, so a brush left by the caller would flood
    // the cell the cursor is supposed to outline.
    p.setBrush(Qt::NoBrush);
    p.setPen(QPen(kGold, band));
    p.drawRect(cell.adjusted(band / 2, band / 2, -band / 2, -band / 2));

    // A dark hairline along each edge of the gold band, drawn over it. Gold on
    // a pale board square is nearly the same colour, and without these the
    // cursor disappears on half of Draughts and half of Chess.
    p.setPen(QPen(QColor(0, 0, 0, 160), 1));
    p.drawRect(cell.adjusted(0.5, 0.5, -0.5, -0.5));
    p.drawRect(cell.adjusted(band + 0.5, band + 0.5, -band - 0.5, -band - 0.5));
    p.restore();
}

void paintCardCursor(QPainter& p, const QRectF& card, bool legible)
{
    // Fixed widths rather than a share of the card: the owner asked for a much
    // smaller border, and a share of a large card grows back into a band.
    const double gap = 2.0;
    const double band = legible ? 4.0 : 2.5;
    // Rounded to match the card's own corner -- CardArt's corner(), from the
    // width, which for a run or a meld is still one card's.
    const double cardRadius = std::max(2.0, card.width() * 0.075);

    p.save();
    p.setRenderHint(QPainter::Antialiasing, true);
    p.setBrush(Qt::NoBrush);
    const double goldOut = gap + band / 2.0;
    p.setPen(QPen(kGold, band));
    p.drawRoundedRect(card.adjusted(-goldOut, -goldOut, goldOut, goldOut),
                      cardRadius + goldOut, cardRadius + goldOut);

    const double edgeOut = gap + band + 0.5;
    p.setPen(QPen(QColor(0, 0, 0, 160), 1));
    p.drawRoundedRect(card.adjusted(-edgeOut, -edgeOut, edgeOut, edgeOut),
                      cardRadius + edgeOut, cardRadius + edgeOut);
    p.restore();
}

namespace {

// The joints a status sentence already has: a run of two or more spaces, or
// the same run either side of Canasta's interpunct. Splitting on the run alone
// would leave that "·" standing as a phrase of its own.
QList<QPair<QString, QString>> phrasesOf(const QString& text)
{
    static const QRegularExpression sep(QStringLiteral("\\s\\s+(?:·\\s\\s+)?")); // untranslated: a regular expression
    QList<QPair<QString, QString>> out; // phrase, and the separator that follows it
    qsizetype pos = 0;
    QRegularExpressionMatchIterator it = sep.globalMatch(text);
    while (it.hasNext()) {
        const QRegularExpressionMatch m = it.next();
        out.append({ text.mid(pos, m.capturedStart() - pos), m.captured() });
        pos = m.capturedEnd();
    }
    out.append({ text.mid(pos), QString() });
    return out;
}

} // namespace

QString wrapCaption(const QString& text, const QFont& f, double room)
{
    const QList<QPair<QString, QString>> phrases = phrasesOf(text);
    if (phrases.size() < 2)
        return text;

    const QFontMetricsF fm(f);
    QString out;
    QString line;
    QString pending; // the separator to re-join with, if the next phrase fits
    for (const auto& [phrase, following] : phrases) {
        const QString candidate = line.isEmpty() ? phrase : line + pending + phrase;
        if (line.isEmpty() || fm.horizontalAdvance(candidate) <= room) {
            line = candidate;
        } else {
            out += (out.isEmpty() ? QString() : QStringLiteral("\n")) + line;
            line = phrase;
        }
        pending = following;
    }
    return out + (out.isEmpty() ? QString() : QStringLiteral("\n")) + line;
}

namespace {

struct Caption {
    QString text; // wrapped at the sentence's own joints
    QRectF plate;
    QRectF words; // where the text is set, clear of the plate's sides
};

// One layout, so the plate that gets measured is the plate that gets drawn.
Caption layoutCaption(const QRectF& area, const QString& text, const QFont& f, Qt::Alignment where)
{
    if (text.isEmpty() || area.width() <= 0.0)
        return {};

    const QFontMetricsF fm(f);
    const double pad = std::max(6.0, fm.horizontalAdvance(QLatin1Char('0')) * 1.1);
    // Slimmer sides only where the longest word needs the room, as in a narrow
    // strip under a wide typeface.
    double longest = 0.0;
    for (const QString& word : text.split(QLatin1Char(' ')))
        longest = std::max(longest, fm.horizontalAdvance(word));
    const double side = std::clamp((area.width() * 0.94 - longest) / 2.0 - 1.0, std::min(pad, 16.0), pad);
    // Wrapped, never elided. A caption exists to be read slowly; a sentence cut
    // short at the point it was about to say what to do is worse than none.
    const double room = std::max(40.0, area.width() * 0.94 - side * 2.0);
    const QString wrapped = wrapCaption(text, f, room);
    const QRectF ink = fm.boundingRect(QRectF(0, 0, room, area.height()),
                                       Qt::TextWordWrap | Qt::AlignCenter, wrapped);
    const double w = std::min(area.width(), ink.width() + side * 2.0);
    const double h = ink.height() + pad * 0.9;
    const double margin = std::min(pad * 0.7, area.height() * 0.04);
    const double y = (where & Qt::AlignTop) ? area.top() + margin : area.bottom() - margin - h;
    return { wrapped, QRectF(area.center().x() - w * 0.5, y, w, h),
             QRectF(area.center().x() - room * 0.5, y, room, h) };
}

} // namespace

QRectF captionRect(const QRectF& area, const QString& text, const QFont& f, Qt::Alignment where)
{
    return layoutCaption(area, text, f, where).plate;
}

void paintCaption(QPainter& p, const QRectF& area, const QString& text, const QFont& f,
                  Qt::Alignment where)
{
    const Caption caption = layoutCaption(area, text, f, where);
    const QRectF plate = caption.plate;
    if (plate.isNull())
        return;

    p.save();
    p.setRenderHint(QPainter::Antialiasing, true);
    QPainterPath path;
    const double radius = std::min(plate.height() * 0.30, 16.0);
    path.addRoundedRect(plate, radius, radius);
    // Opaque, not translucent: the board underneath is patterned, and a
    // sentence read slowly cannot have a chequerboard showing through it.
    p.fillPath(path, kCaptionPlate);
    // drawPath fills with the current brush as well as stroking it, and the
    // plate is already filled.
    p.setBrush(Qt::NoBrush);
    p.setPen(QPen(kGold, 1.4));
    p.drawPath(path);

    p.setFont(f);
    p.setPen(kCaptionInk);
    // In the width it was measured in: set in the whole plate, a narrow one
    // took another word onto each line and ran it edge to edge (GHUB-0463).
    p.drawText(caption.words, Qt::TextWordWrap | Qt::AlignCenter | Qt::TextDontClip, caption.text);
    p.restore();
}

} // namespace Theme
