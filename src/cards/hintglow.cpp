#include "cards/hintglow.h"

#include "theme.h"

#include <QCoreApplication>
#include <QPainter>
#include <QTimer>
#include <QWidget>

#include <algorithm>
#include <cmath>

namespace {
// The ring's own colour, a pale blue: neither the gold of the keyboard cursor
// nor anything on a felt, so the two never read as one.
constexpr QColor kHintRing { 0x9c, 0xe6, 0xff };
constexpr double kTickMs = 40.0;

}

namespace {

// "7 of hearts", for a sentence that puts its own words before the card.
QString cardName(const Card& card)
{
    QString rank;
    switch (card.rank) {
    case kAce: rank = QCoreApplication::translate("Hint", "ace"); break;
    case kJack: rank = QCoreApplication::translate("Hint", "jack"); break;
    case kQueen: rank = QCoreApplication::translate("Hint", "queen"); break;
    case kKing: rank = QCoreApplication::translate("Hint", "king"); break;
    default: rank = QString::number(card.rank); break;
    }
    return QCoreApplication::translate("Hint", "%1 of %2").arg(rank, suitName(card.suit));
}

} // namespace

QString cardInWords(const Card& card)
{
    return QCoreApplication::translate("Hint", "the %1").arg(cardName(card));
}

QString hintSentence(HintWhy why, const Card& card, HintPlace place, const Card& onto, const Card& freed)
{
    const QString what = cardInWords(card);
    QString where;
    switch (place) {
    case HintPlace::Home: where = QCoreApplication::translate("Hint", "up on its home pile"); break;
    case HintPlace::OnCard: where = QCoreApplication::translate("Hint", "onto %1").arg(cardInWords(onto)); break;
    case HintPlace::Space: where = QCoreApplication::translate("Hint", "into the empty column"); break;
    case HintPlace::Cell: where = QCoreApplication::translate("Hint", "into a free cell"); break;
    case HintPlace::Nowhere: break;
    }
    // "Move the 7 of hearts onto the 8 of clubs: it turns over ..."
    const auto move = [&](const QString& why) { return QCoreApplication::translate("Hint", "Move %1 %2: %3.").arg(what, where, why); };
    switch (why) {
    case HintWhy::None: return QCoreApplication::translate("Hint", "No move here helps. Undo, or start a new deal.");
    case HintWhy::ToFoundation: return QCoreApplication::translate("Hint", "Put %1 up on its home pile.").arg(what);
    case HintWhy::TurnsOver: return move(QCoreApplication::translate("Hint", "it turns over the hidden card under it"));
    case HintWhy::FreesBuried:
        return move(QCoreApplication::translate("Hint", "it frees the buried %1, which can then go home").arg(cardName(freed)));
    case HintWhy::DigsToward: return move(QCoreApplication::translate("Hint", "it digs down toward the buried %1").arg(cardName(freed)));
    case HintWhy::EmptiesColumn: return move(QCoreApplication::translate("Hint", "it empties a column"));
    case HintWhy::Builds: return move(QCoreApplication::translate("Hint", "it joins a longer run"));
    case HintWhy::BuildsSuit: return move(QCoreApplication::translate("Hint", "it builds a run all in one suit"));
    case HintWhy::FinishesRun: return move(QCoreApplication::translate("Hint", "it finishes a run from king to ace"));
    case HintWhy::FromWaste: return QCoreApplication::translate("Hint", "Play %1 from the waste %2.").arg(what, where);
    case HintWhy::FromCell: return QCoreApplication::translate("Hint", "Bring %1 out of its free cell %2.").arg(what, where);
    case HintWhy::ToCell:
        return QCoreApplication::translate("Hint", "Park %1 in a free cell: it gets you nearer the buried %2.").arg(what, cardName(freed));
    case HintWhy::FillsSpace:
        return move(QCoreApplication::translate("Hint", "a new row is dealt only when every column has a card"));
    case HintWhy::DrawStock: return QCoreApplication::translate("Hint", "Turn the stock: nothing on the table can move yet.");
    case HintWhy::RecycleWaste: return QCoreApplication::translate("Hint", "Turn the waste back over to make a new stock.");
    case HintWhy::DealRow: return QCoreApplication::translate("Hint", "Deal a new row: no move on the table helps.");
    case HintWhy::PairsTo13: return QCoreApplication::translate("Hint", "Take %1 and %2: together they make 13.").arg(what, cardInWords(onto));
    case HintWhy::KingAlone: return QCoreApplication::translate("Hint", "Take %1: a king makes 13 on its own.").arg(what);
    }
    return {};
}

HintGlow::HintGlow(QWidget* owner)
    : m_owner(owner)
    , m_timer(new QTimer(owner))
{
    m_timer->setInterval(int(kTickMs));
    QObject::connect(m_timer, &QTimer::timeout, owner, [this] { advance(kTickMs); });
}

void HintGlow::show(const QRectF& card, const QRectF& target, const QString& sentence)
{
    m_card = card;
    m_target = target;
    m_sentence = sentence;
    m_elapsedMs = 0.0;
    if (!m_card.isEmpty())
        m_timer->start();
    m_owner->update();
}

void HintGlow::clear()
{
    if (!showing())
        return;
    m_timer->stop();
    m_sentence.clear();
    m_card = {};
    m_target = {};
    m_owner->update();
}

void HintGlow::endRings()
{
    if (!ringsLit())
        return;
    m_elapsedMs = kCardMs + kTargetMs + kBothMs;
    m_timer->stop();
    m_owner->update();
}

HintGlow::Step HintGlow::step() const
{
    if (!showing() || m_card.isEmpty())
        return Step::Off;
    if (m_elapsedMs < kCardMs)
        return Step::Card;
    if (m_elapsedMs < kCardMs + kTargetMs)
        return m_target.isEmpty() ? Step::Card : Step::Target;
    if (m_elapsedMs < kCardMs + kTargetMs + kBothMs)
        return m_target.isEmpty() ? Step::Card : Step::Both;
    return Step::Off;
}

void HintGlow::advance(double ms)
{
    const bool wasLit = ringsLit();
    m_elapsedMs += ms;
    if (step() == Step::Off)
        m_timer->stop();
    // The keyboard cursor is hidden while a ring is lit, and may sit anywhere.
    if (wasLit && !ringsLit()) {
        m_owner->update();
        return;
    }
    // Only the rings change from tick to tick; a whole-surface repaint at 4K
    // costs a card game tens of milliseconds a frame.
    m_owner->update(ringArea().toAlignedRect());
}

static double ringBand(const QRectF& r, bool legible, double weight)
{
    return std::max(legible ? 5.0 : 4.0, std::min(r.width(), r.height()) * 0.035 * weight);
}

static double ringReach(double band)
{
    return 3.0 + band + 0.5; // centre of the dark outline
}

QRectF HintGlow::ringArea() const
{
    // Allow for the outer half of the outline and antialiasing.
    const double pad = std::ceil(ringReach(std::max(ringBand(m_card, true, 1.0),
                                                    ringBand(m_target, true, 1.0))) + 1.0);
    QRectF area = m_card.adjusted(-pad, -pad, pad, pad);
    if (!m_target.isEmpty())
        area |= m_target.adjusted(-pad, -pad, pad, pad);
    return area;
}

void HintGlow::paintRing(QPainter& p, const QRectF& r, double strength, bool legible, double weight)
{
    if (r.isEmpty())
        return;
    p.save();
    p.setRenderHint(QPainter::Antialiasing, true);
    // A share of the card, so it reads at 4K as it does on a laptop,
    // never thinner than the keyboard cursor's band.
    const double band = ringBand(r, legible, weight);
    const double out = 3.0 + band / 2.0;
    const double radius = std::max(2.0, std::min(r.width(), r.height()) * 0.075) + out;
    QColor c = kHintRing;
    c.setAlphaF(float(strength));
    p.setBrush(Qt::NoBrush);
    p.setPen(QPen(c, band));
    p.drawRoundedRect(r.adjusted(-out, -out, out, out), radius, radius);
    // A dark edge outside it, so the ring holds on a pale card or felt.
    const double edge = ringReach(band);
    p.setPen(QPen(QColor(0, 0, 0, 170), 1.5));
    p.drawRoundedRect(r.adjusted(-edge, -edge, edge, edge), radius + edge - out, radius + edge - out);
    p.restore();
}

void HintGlow::paintRings(QPainter& p, bool legible) const
{
    const Step s = step();
    if (s == Step::Off)
        return;
    // A slow pulse while one ring is lit, steady once both are.
    const double pulse = s == Step::Both ? 1.0 : 0.7 + 0.3 * std::cos(m_elapsedMs / 160.0);
    if (s == Step::Card || s == Step::Both)
        paintRing(p, m_card, pulse, legible);
    if (s == Step::Target || s == Step::Both)
        paintRing(p, m_target, pulse, legible);
}

QFont HintGlow::sentenceFont(const QFont& base, const QRectF& surface, bool legible)
{
    QFont f = base;
    f.setBold(true);
    // The caption's own font stops at 20 points, which at the owner's window
    // is no larger than a card's corner index. A share of the surface, held
    // between a floor a small window can still fit and a ceiling at 4K that
    // keeps the sentence to two lines.
    const double px = std::clamp(std::min(surface.width() * 0.03, surface.height() * 0.042), 16.0, 72.0);
    f.setPixelSize(int(std::lround(px * (legible ? 1.25 : 1.0))));
    return f;
}

void HintGlow::paintSentence(QPainter& p, const QRectF& area, const QFont& f) const
{
    m_plate = {};
    m_platePixelSize = 0;
    if (showing())
        m_plate = paintFittedCaption(p, area, m_sentence, f, &m_platePixelSize);
}

namespace {

// Inside the area with some of its width to spare: a plate as wide as the area
// is one cut off there, with a long word running to its edge.
bool roomFor(const QRectF& area, const QRectF& plate)
{
    return !plate.isNull() && area.contains(plate) && plate.width() < area.width();
}

} // namespace

HintGlow::Fit HintGlow::fitCaption(const QRectF& area, const QString& text, const QFont& f)
{
    Fit fit { f, Theme::captionRect(area, text, f) };
    if (f.pixelSize() > 0) {
        const int floor = int(f.pixelSize() * kSmallestShare);
        while (!roomFor(area, fit.plate) && fit.font.pixelSize() - 2 >= floor) {
            fit.font.setPixelSize(fit.font.pixelSize() - 2);
            fit.plate = Theme::captionRect(area, text, fit.font);
        }
    }
    return fit;
}

bool HintGlow::captionFits(const QRectF& area, const QString& text, const QFont& f)
{
    const Fit fit = fitCaption(area, text, f);
    return roomFor(area, fit.plate);
}

QRectF HintGlow::fittedCaption(const QRectF& area, const QString& text, const QFont& f, int* usedPixelSize)
{
    const Fit fit = fitCaption(area, text, f);
    *usedPixelSize = fit.font.pixelSize();
    return roomFor(area, fit.plate) ? fit.plate : QRectF();
}

QRectF HintGlow::paintFittedCaption(QPainter& p, const QRectF& area, const QString& text, const QFont& f,
                                    int* usedPixelSize)
{
    const Fit fit = fitCaption(area, text, f);
    if (usedPixelSize != nullptr)
        *usedPixelSize = fit.font.pixelSize();
    Theme::paintCaption(p, area, text, fit.font, Qt::AlignBottom);
    return fit.plate;
}

QRectF HintGlow::roomiestArea(const std::vector<QRectF>& areas, const QString& text, const QFont& f)
{
    if (areas.empty())
        return {};
    QRectF best = areas.front();
    int bestPx = -1;
    double bestHeight = 0.0;
    for (const QRectF& area : areas) {
        if (area.isEmpty())
            continue;
        const Fit fit = fitCaption(area, text, f);
        if (!roomFor(area, fit.plate))
            continue;
        // Larger words first; at one size, fewer lines.
        const int px = fit.font.pixelSize();
        if (px > bestPx || (px == bestPx && fit.plate.height() < bestHeight)) {
            best = area;
            bestPx = px;
            bestHeight = fit.plate.height();
        }
    }
    return best;
}
