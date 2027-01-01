#include "boardside.h"

#include "theme.h"

#include <QAction>
#include <QCoreApplication>
#include <QFontMetricsF>
#include <QPainter>
#include <QSettings>
#include <QWheelEvent>
#include <QWidget>

#include <algorithm>
#include <cmath>
#include <utility>

namespace {

// The column's narrowest, in board squares and in pixels.
constexpr double kColumnCells = 3.0;
constexpr int kNarrowestColumn = 170;
// Chess has five kinds of piece to take, so a tray is five slots wide.
constexpr int kTraySlots = 5;
constexpr double kRowHeight = 1.5; // of the row's letter height

QString words(const char* text) { return QCoreApplication::translate("BoardSide", text); }

QFont sized(const QFont& base, double px)
{
    QFont f = base;
    f.setBold(true);
    f.setPixelSize(std::max(1, int(std::lround(px))));
    return f;
}

int moveRows(int plies, bool secondFirst)
{
    return (plies + int(secondFirst) + 1) / 2;
}

} // namespace

BoardSide::BoardSide(QWidget* owner, const QString& group, std::function<void()> changed)
    : m_owner(owner)
    , m_group(group)
    , m_changed(std::move(changed))
{
    addSwitch(words(QT_TRANSLATE_NOOP("BoardSide", "Move Dots")),
              words(QT_TRANSLATE_NOOP("BoardSide", "Mark the squares a lifted piece can go to")),
              QStringLiteral("/move_dots"), m_dots); // untranslated: settings key
    addSwitch(words(QT_TRANSLATE_NOOP("BoardSide", "Taken Pieces")),
              words(QT_TRANSLATE_NOOP("BoardSide", "Show the pieces each side has taken, beside the board")),
              QStringLiteral("/taken_pieces"), m_taken); // untranslated: settings key
    addSwitch(words(QT_TRANSLATE_NOOP("BoardSide", "Move List")),
              words(QT_TRANSLATE_NOOP("BoardSide", "Show the moves so far, beside the board")),
              QStringLiteral("/move_list"), m_moves); // untranslated: settings key
}

void BoardSide::addSwitch(const QString& label, const QString& tip, const QString& key, bool& value)
{
    const QString stored = m_group + key;
    value = QSettings().value(stored, true).toBool();
    auto* action = new QAction(label, m_owner);
    action->setToolTip(tip);
    action->setCheckable(true);
    action->setChecked(value);
    QObject::connect(action, &QAction::toggled, m_owner, [this, stored, &value](bool on) {
        value = on;
        QSettings().setValue(stored, on);
        m_changed();
    });
    m_actions.append(action);
}

BoardSide::Place BoardSide::place(const QRect& natural, int cells, int outer, const QSize& window) const
{
    if (!wanted())
        return { natural, {} };
    const int full = natural.width() / cells;
    const int least = std::min(full, std::max(kSmallestCell, int(std::ceil(full * kSmallestShare))));
    for (int cell = full; cell >= least; --cell) {
        const int side = cell * cells;
        const int need = std::max(kNarrowestColumn, int(cell * kColumnCells));
        // The column wants `need`, a gap to the window's edge, and the board's
        // own room on both sides.
        const int spare = window.width() - side - 2 * outer - outer - need;
        if (spare < 0)
            continue;
        // Centred as it always was while the column fits beside it there;
        // otherwise moved over by just enough.
        const int x = std::min((window.width() - side) / 2, outer + spare);
        const QRect board(x, natural.y() + (natural.height() - side) / 2, side, side);
        const double left = x + side + outer;
        return { board, QRectF(left, board.y() - outer * 0.5, window.width() - outer - left, side + outer) };
    }
    return { natural, {} };
}

double BoardSide::paintTray(QPainter& p, const QRectF& column, double top, double cell, const QString& title,
                            const std::vector<Pile>& piles, const QColor& tray, const QFont& heading) const
{
    const double pad = heading.pixelSize() * 0.5;
    const double line = heading.pixelSize() * 1.45;
    const double slot = std::min((column.width() - 2 * pad) / kTraySlots, cell * 0.85);
    const double counts = slot * 0.42;

    p.setFont(heading);
    p.setPen(Theme::kCaptionInk);
    p.drawText(QRectF(column.left() + pad, top, column.width() - 2 * pad, line), Qt::AlignLeft | Qt::AlignVCenter,
               title);
    const QRectF bed(column.left() + pad * 0.5, top + line, column.width() - pad, slot + counts);
    p.setPen(Qt::NoPen);
    p.setBrush(tray);
    p.drawRoundedRect(bed, pad * 0.5, pad * 0.5);

    double x = bed.left() + pad * 0.5;
    for (const Pile& pile : piles) {
        pile.paint(p, QRectF(x, bed.top(), slot, slot));
        if (pile.count > 1) {
            p.setFont(sized(heading, counts * 0.9));
            p.setPen(Qt::white);
            p.drawText(QRectF(x, bed.top() + slot, slot, counts), Qt::AlignCenter | Qt::TextDontClip,
                       QCoreApplication::translate("BoardSide", "× %1").arg(pile.count));
        }
        x += slot;
    }
    return bed.bottom() + pad * 0.5;
}

void BoardSide::paintMoves(QPainter& p, const QRectF& area, double cell, const Content& content,
                           const QFont& heading) const
{
    const double pad = heading.pixelSize() * 0.5;
    const double line = heading.pixelSize() * 1.45;
    p.setFont(heading);
    p.setPen(Theme::kCaptionInk);
    p.drawText(QRectF(area.left() + pad, area.top(), area.width() - 2 * pad, line),
               Qt::AlignLeft | Qt::AlignVCenter,
               content.fromTheStart ? words(QT_TRANSLATE_NOOP("BoardSide", "Moves"))
                                    : words(QT_TRANSLATE_NOOP("BoardSide", "Moves since the save")));

    const int rows = moveRows(content.plies, content.secondFirst);
    m_rowsShown = 0;
    if (rows == 0)
        return;

    // The largest letters that set a number and two moves side by side.
    const QFontMetricsF at100(sized(heading, 100));
    const double number = at100.horizontalAdvance(QStringLiteral("888")) + 40.0;
    const double move = at100.horizontalAdvance(content.widestMove) + 40.0;
    const double room = area.width() - 2 * pad;
    const double px = std::clamp(100.0 * room / (number + 2 * move), 9.0, std::max(9.0, cell * 0.30));
    const QFont text = sized(heading, px);
    const double height = px * kRowHeight;
    const double top = area.top() + line;
    m_rowsShown = std::max(1, int((area.bottom() - pad * 0.5 - top) / height));
    const int last = rows - std::clamp(m_rowsBack, 0, std::max(0, rows - m_rowsShown));
    const int first = std::max(0, last - m_rowsShown);

    p.setFont(text);
    const double numberWidth = number * px / 100.0;
    const double moveWidth = (room - numberWidth) / 2.0;
    for (int row = first; row < last; ++row) {
        const double y = top + (row - first) * height;
        p.setPen(Theme::kGold);
        p.drawText(QRectF(area.left() + pad, y, numberWidth - px * 0.4, height), Qt::AlignRight | Qt::AlignVCenter,
                   QString::number(row + 1));
        for (int half = 0; half < 2; ++half) {
            const int ply = row * 2 + half - (content.secondFirst ? 1 : 0);
            const QRectF box(area.left() + pad + numberWidth + half * moveWidth, y, moveWidth, height);
            if (ply >= content.plies)
                continue;
            // The newest move is lit, as it is on the board.
            const bool newest = ply == content.plies - 1;
            if (newest) {
                p.setPen(Qt::NoPen);
                p.setBrush(Theme::kGold);
                p.drawRoundedRect(box.adjusted(0, height * 0.06, 0, -height * 0.06), px * 0.25, px * 0.25);
            }
            p.setPen(newest ? Theme::kCaptionPlate : Theme::kCaptionInk);
            p.drawText(box.adjusted(px * 0.2, 0, 0, 0), Qt::AlignLeft | Qt::AlignVCenter | Qt::TextDontClip,
                       ply < 0 ? QStringLiteral("…") : content.move(ply));
        }
    }
}

QRectF BoardSide::paint(QPainter& p, const QRectF& column, double cell, const Content& content, const QFont& base,
                        bool legible, bool forHint) const
{
    if (column.isEmpty())
        return {};
    QRectF panel = column;
    QRectF free;
    const QFont heading = sized(base, std::clamp(std::min(column.width() * 0.075, cell * 0.24), 12.0, 60.0)
                                    * (legible ? 1.15 : 1.0));
    const double pad = heading.pixelSize() * 0.5;

    // How tall the trays are, so the panel is only as tall as what is in it.
    const double line = heading.pixelSize() * 1.45;
    const double slot = std::min((column.width() - 2 * pad) / kTraySlots, cell * 0.85);
    const double trays = m_taken ? 2 * (line + slot * 1.42 + pad * 0.5) + pad * 0.5 : 0.0;
    if (!m_moves)
        panel.setHeight(std::min(column.height(), trays));
    if (forHint) {
        const double foot = std::max(0.0, column.height() - trays) * (m_moves ? 0.55 : 1.0);
        free = QRectF(column.left(), column.bottom() - foot, column.width(), foot);
        if (m_moves)
            panel.setBottom(free.top() - pad * 0.5);
    }

    p.save();
    p.setRenderHint(QPainter::Antialiasing, true);
    p.setPen(QPen(Theme::kGold, 1.4));
    p.setBrush(Theme::kCaptionPlate);
    p.drawRoundedRect(panel, pad, pad);
    double y = panel.top();
    if (m_taken) {
        y = paintTray(p, panel, y, cell, words(QT_TRANSLATE_NOOP("BoardSide", "You took")), content.byYou,
                      content.tray, heading);
        y = paintTray(p, panel, y, cell, words(QT_TRANSLATE_NOOP("BoardSide", "Computer took")), content.byComputer,
                      content.tray, heading);
    }
    if (m_moves)
        paintMoves(p, QRectF(QPointF(panel.left(), y), panel.bottomRight()), cell, content, heading);
    p.restore();
    return free;
}

bool BoardSide::scroll(const QWheelEvent& event, const QRectF& column, int plies, bool secondFirst)
{
    if (!m_moves || !column.contains(event.position()) || event.angleDelta().y() == 0)
        return false;
    const int most = std::max(0, moveRows(plies, secondFirst) - m_rowsShown);
    const int back = std::clamp(m_rowsBack + (event.angleDelta().y() > 0 ? 1 : -1), 0, most);
    if (back == m_rowsBack)
        return false;
    m_rowsBack = back;
    m_owner->update();
    return true;
}
