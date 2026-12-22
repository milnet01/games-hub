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

QRectF cellsRect(const QRect& cells, const QRectF& board, QSize grid)
{
    const double w = board.width() / grid.width();
    const double h = board.height() / grid.height();
    return { board.x() + cells.x() * w, board.y() + cells.y() * h, cells.width() * w, cells.height() * h };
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

void BoardHint::begin(Answer answer)
{
    clear();
    m_answer = std::move(answer);
    show(Step::Which);
}

void BoardHint::tell(const QString& text)
{
    clear();
    m_answer.whichText = m_answer.whereText = m_answer.whyText = text;
    show(Step::Why);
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

void BoardHint::paintRings(QPainter& p, const QRectF& board, QSize grid, bool legible) const
{
    if (m_step == Step::Off || m_step == Step::Thinking)
        return;
    // Drawn just inside the square, so a ring covers no neighbour, and twice
    // as heavy as a card's: a board square has pieces and colours round it.
    const double in = board.width() / grid.width() * 0.09;
    const auto ring = [&](const QRect& at, double weight = 2.0) {
        if (!at.isEmpty())
            HintGlow::paintRing(p, cellsRect(at, board, grid).adjusted(in, in, -in, -in), 1.0, legible, weight);
    };
    // A ring round a whole row or box is no heavier than one round a square.
    for (const QRect& at : m_answer.basis)
        ring(at, 1.4 / std::max(1, std::min(at.width(), at.height())));
    if (m_step == Step::Why)
        for (const QRect& at : m_answer.behind)
            ring(at, 0.5);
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

void BoardHint::paintSentence(QPainter& p, const std::vector<QRectF>& free, const QRectF& board, QSize grid,
                              const QRectF& surface, bool legible, const std::vector<int>& worth) const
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

    m_plate = HintGlow::paintFittedCaption(p, leastHiding(text, words, board, grid, worth), text, words);
}

QRectF BoardHint::leastHiding(const QString& text, const QFont& words, const QRectF& board, QSize grid,
                              const std::vector<int>& worth) const
{
    const int columns = grid.width();
    const int rows = grid.height();
    std::vector<int> cost(std::size_t(columns) * std::size_t(rows), 0);
    if (worth.size() == cost.size())
        cost = worth;
    const auto add = [&](const QRect& cells, int more) {
        const QRect on = cells.intersected(QRect(0, 0, columns, rows));
        for (int row = on.top(); row <= on.bottom(); ++row)
            for (int col = on.left(); col <= on.right(); ++col)
                cost[std::size_t(row) * std::size_t(columns) + std::size_t(col)] += more;
    };
    // What the sentence rests on, and above all the two squares it is about.
    for (const std::vector<QRect>* cells : { &m_answer.basis, &m_answer.behind, &m_answer.warned })
        for (const QRect& at : *cells)
            add(at, 100);
    if (m_answer.which.size() == QSize(1, 1))
        add(m_answer.which, 10000);
    add(m_answer.where, 10000);

    const double cellWidth = board.width() / columns;
    const double cellHeight = board.height() / rows;
    QRectF best = board;
    int bestPx = 0;
    int leastCost = 0;
    // The whole width first, then narrower and deeper, but never at the price
    // of smaller words.
    for (const int part : { 6, 4, 3, 2 }) {
        const int across = std::max(1, (columns * part + 5) / 6);
        const QRectF base(board.x(), board.y(), across * cellWidth, board.height());
        int px = 0;
        const QRectF plate = HintGlow::fittedCaption(base, text, words, &px);
        if (plate.isNull() || px < bestPx || base.width() < px * kNarrowestInHeights)
            continue;
        // From the foot up, so of two places as good the lower one wins.
        for (int up = 0; plate.top() - up * cellHeight >= board.top(); ++up) {
            const int top = std::max(0, int((plate.top() - board.top()) / cellHeight - up));
            const int bottom = std::min(rows - 1, int((plate.bottom() - board.top()) / cellHeight - up));
            for (int shift = 0; shift + across <= columns; ++shift) {
                const int left = int((plate.left() - board.left()) / cellWidth) + shift;
                const int right = std::min(columns - 1, int((plate.right() - board.left()) / cellWidth) + shift);
                int hidden = 0;
                for (int row = top; row <= bottom; ++row)
                    for (int col = left; col <= right; ++col)
                        hidden += cost[std::size_t(row) * std::size_t(columns) + std::size_t(col)];
                if (bestPx == 0 || hidden < leastCost) {
                    best = base.translated(shift * cellWidth, -up * cellHeight);
                    bestPx = px;
                    leastCost = hidden;
                }
            }
        }
    }
    return best;
}
