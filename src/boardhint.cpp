#include "boardhint.h"

#include "cards/hintglow.h"

#include <QCoreApplication>
#include <QPainter>
#include <QWidget>
#include <QtConcurrent>

#include <algorithm>
#include <utility>

namespace {

// Narrower than this many letters' heights and a sentence is a word a line.
constexpr double kNarrowestInHeights = 5.5;

QRectF cellsRect(const QRect& cells, const QRectF& board, int count)
{
    const double cell = board.width() / count;
    return { board.x() + cells.x() * cell, board.y() + cells.y() * cell, cells.width() * cell,
             cells.height() * cell };
}

} // namespace

BoardHint::BoardHint(QWidget* owner)
    : m_owner(owner)
{
}

bool BoardHint::press(std::function<Answer()> work)
{
    switch (m_step) {
    case Step::Thinking: return false;
    case Step::Which:    show(Step::Where); return false;
    case Step::Where:    show(Step::Why); return false;
    case Step::Why:      show(Step::Why); return false;
    case Step::Off:      break;
    }

    if (m_search == nullptr) {
        // The owner's child, and connected through it, so neither outlives the
        // widget this repaints.
        m_search = new QFutureWatcher<Answer>(m_owner);
    }
    m_search->disconnect(m_owner);
    QObject::connect(m_search, &QFutureWatcherBase::finished, m_owner, [this, generation = m_generation] {
        if (generation != m_generation || m_search->isCanceled() || m_search->future().resultCount() == 0)
            return;
        m_answer = m_search->result();
        if (m_answer.whichText.isEmpty())
            clear();
        else
            show(Step::Which);
    });
    show(Step::Thinking);
    m_search->setFuture(QtConcurrent::run(std::move(work)));
    return true;
}

void BoardHint::show(Step step)
{
    m_step = step;
    m_hidesCursor = step != Step::Thinking;
    m_owner->update();
}

void BoardHint::clear()
{
    ++m_generation;
    if (m_step == Step::Off)
        return;
    m_step = Step::Off;
    m_answer = {};
    m_hidesCursor = false;
    m_plate = {};
    m_owner->update();
}

QString BoardHint::sentence() const
{
    switch (m_step) {
    case Step::Off:      break;
    case Step::Thinking: return QCoreApplication::translate("BoardHint", "Looking for a good move…");
    case Step::Which:    return m_answer.whichText;
    case Step::Where:    return m_answer.whereText;
    case Step::Why:      return m_answer.whyText;
    }
    return {};
}

void BoardHint::paintRings(QPainter& p, const QRectF& board, int cells, bool legible) const
{
    if (m_step == Step::Off || m_step == Step::Thinking)
        return;
    // Drawn just inside the square, so a ring covers no neighbour, and twice
    // as heavy as a card's: a board square has pieces and colours round it.
    const double in = board.width() / cells * 0.09;
    const auto ring = [&](const QRect& at) {
        if (!at.isEmpty())
            HintGlow::paintRing(p, cellsRect(at, board, cells).adjusted(in, in, -in, -in), 1.0, legible, 2.0);
    };
    // Reversi has no piece to pick up: its first ring is round a part of the
    // board, and gives way to the square itself.
    if (m_step == Step::Which || m_answer.which.size() == QSize(1, 1))
        ring(m_answer.which);
    if (m_step != Step::Which)
        ring(m_answer.where);
}

std::vector<QRectF> BoardHint::besideBoard(const QRectF& frame, const QRectF& surface)
{
    // Clear of the frame's own numbers, which run a little past its edge.
    const double gap = std::max(8.0, frame.width() * 0.012);
    return { QRectF(QPointF(surface.left() + gap, surface.top()), QPointF(frame.left() - gap, surface.bottom())),
             QRectF(QPointF(frame.right() + gap, surface.top()), QPointF(surface.right() - gap, surface.bottom())) };
}

void BoardHint::paintSentence(QPainter& p, const std::vector<QRectF>& free, const QRectF& board, int cells,
                              const QRectF& surface, bool legible) const
{
    const QString text = sentence();
    if (text.isEmpty()) {
        m_plate = {};
        return;
    }
    const QFont words = HintGlow::sentenceFont(m_owner->font(), surface, legible);
    std::vector<QRectF> wide;
    for (const QRectF& area : free)
        if (area.width() >= words.pixelSize() * HintGlow::kSmallestShare * kNarrowestInHeights
            && HintGlow::captionFits(area, text, words))
            wide.push_back(area);
    if (!wide.empty()) {
        m_plate = HintGlow::paintFittedCaption(p, HintGlow::roomiestArea(wide, text, words), text, words);
        return;
    }

    // Three strips of the board, foot first. The two rings stand on two
    // squares, so at least one strip holds neither.
    const int third = cells / 3 + 1;
    const QRect strips[3] = { { 0, cells - third, cells, third },
                              { 0, 0, cells, third },
                              { 0, third, cells, cells - 2 * third } };
    const auto hides = [&](const QRect& strip) {
        const bool oneSquare = m_answer.which.size() == QSize(1, 1);
        return (oneSquare && strip.intersects(m_answer.which)) || strip.intersects(m_answer.where);
    };
    const auto* clear = std::find_if_not(std::begin(strips), std::end(strips), hides);
    const QRect strip = clear == std::end(strips) ? strips[0] : *clear;
    m_plate = HintGlow::paintFittedCaption(p, cellsRect(strip, board, cells), text, words);
}
