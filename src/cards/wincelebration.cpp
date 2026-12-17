#include "cards/wincelebration.h"

#include "cards/cardart.h"
#include "effects.h"
#include "legibility.h"
#include "theme.h"

#include <QCoreApplication>
#include <QEvent>
#include <QFontMetricsF>
#include <QKeyEvent>
#include <QMouseEvent>
#include <QPainter>
#include <QPainterPath>
#include <QTimer>
#include <QWidget>

#include <algorithm>
#include <cmath>

namespace {

// In card widths, so the fall looks the same on a laptop and at 4K.
constexpr double kGravity = 9.0;    // per second squared
constexpr double kBounce = 0.62;    // the share of speed a bounce keeps
constexpr int kMaxBounces = 6;
// No more than a pack in the air, however many cards the game holds.
constexpr int kMostCards = 52;

QString tr(const char* text)
{
    return QCoreApplication::translate("WinCelebration", text);
}

// The panel's layout, measured once for paint() and panelRect() alike.
struct PanelLayout {
    QFont title;
    QFont row;
    QFont foot;
    QRectF plate;
    double pad = 0.0;
    double labelWidth = 0.0;
};

QString footText(bool offersDeal)
{
    return offersDeal ? tr("Enter or a click: a new deal.   Esc: look at the table.")
                      : tr("Esc or a click: back to the table.");
}

PanelLayout layoutPanel(const QWidget* owner, const WinCelebration::Panel& panel)
{
    PanelLayout l;
    const QRectF area(owner->rect());
    const double grow = Legibility::instance().enabled() ? 1.15 : 1.0;
    double titlePx = std::clamp(std::min(area.width(), area.height()) * 0.055, 22.0, 110.0) * grow;
    for (int pass = 0; pass < 2; ++pass) {
        l.title = owner->font();
        l.title.setBold(true);
        l.title.setPixelSize(int(std::lround(titlePx)));
        l.row = l.title;
        l.row.setPixelSize(int(std::lround(titlePx * 0.72)));
        l.foot = l.title;
        l.foot.setBold(false);
        l.foot.setPixelSize(std::max(16, int(std::lround(titlePx * 0.6))));
        const QFontMetricsF tm(l.title);
        const QFontMetricsF rm(l.row);
        const QFontMetricsF fm(l.foot);
        l.pad = rm.height() * 0.8;
        l.labelWidth = 0.0;
        double valueWidth = 0.0;
        for (const auto& r : panel.rows) {
            l.labelWidth = std::max(l.labelWidth, rm.horizontalAdvance(r.first));
            valueWidth = std::max(valueWidth, rm.horizontalAdvance(r.second));
        }
        double inner = std::max({ tm.horizontalAdvance(panel.title), rm.horizontalAdvance(panel.note),
                                  l.labelWidth + rm.height() + valueWidth, fm.horizontalAdvance(footText(panel.offersDeal)) });
        const double w = inner + l.pad * 2.0;
        // Too wide for the window: once, everything a size smaller.
        if (w > area.width() * 0.94 && pass == 0) {
            titlePx *= area.width() * 0.94 / w;
            continue;
        }
        double h = l.pad + tm.height() + (panel.note.isEmpty() ? 0.0 : rm.height() * 1.1) + l.pad * 0.5
            + rm.height() * 1.15 * panel.rows.size() + l.pad * 0.5 + fm.height() + l.pad;
        l.plate = QRectF(0, 0, std::min(w, area.width()), std::min(h, area.height()));
        l.plate.moveCenter(area.center());
        break;
    }
    return l;
}

} // namespace

QString WinCelebration::clockText(int seconds)
{
    const int h = seconds / 3600;
    const int m = (seconds / 60) % 60;
    const int s = seconds % 60;
    if (h > 0)
        return QStringLiteral("%1:%2:%3").arg(h).arg(m, 2, 10, QLatin1Char('0')).arg(s, 2, 10, QLatin1Char('0'));
    return QStringLiteral("%1:%2").arg(m).arg(s, 2, 10, QLatin1Char('0'));
}

QList<QPair<QString, QString>> WinCelebration::statsRows(const SolitaireRecord::Stats& s)
{
    return {
        { tr("Games played"), QString::number(s.played) },
        { tr("Games won"), QString::number(s.won) },
        { tr("Win rate"), tr("%1%").arg(s.winPercent()) },
        { tr("Wins in a row now"), QString::number(s.streak) },
        { tr("Most wins in a row"), QString::number(s.bestStreak) },
        { tr("Best time"), s.bestSeconds >= 0 ? clockText(s.bestSeconds) : tr("none yet") },
    };
}

WinCelebration::Panel WinCelebration::winPanel(const QString& title, const QString& note,
                                              const SolitaireRecord::Win& win, const SolitaireRecord::Stats& stats)
{
    Panel panel;
    panel.title = title;
    panel.note = win.bestTime ? tr("%1   A new best time: %2.").arg(note, clockText(win.seconds)) : note;
    panel.rows = statsRows(stats);
    panel.offersDeal = true;
    return panel;
}

WinCelebration::Panel WinCelebration::statsPanel(const QString& title, const SolitaireRecord::Stats& stats)
{
    Panel panel;
    panel.title = title;
    panel.rows = statsRows(stats);
    return panel;
}

void WinCelebration::dropPiles()
{
    skip();
    if (m_piles.empty())
        return;
    m_piles.clear();
    m_left.clear();
    m_owner->update();
}

WinCelebration::WinCelebration(QWidget* owner)
    : QObject(owner)
    , m_owner(owner)
    , m_timer(new QTimer(this))
{
    m_timer->setInterval(int(kTickMs));
    connect(m_timer, &QTimer::timeout, this, [this] { advance(kTickMs); });
    owner->installEventFilter(this);
}

QSizeF WinCelebration::cardSize() const
{
    return m_piles.empty() ? QSizeF() : m_piles.front().rect.size();
}

void WinCelebration::start(std::vector<Pile> piles, const Panel& panel)
{
    stop();
    m_panel = panel;
    m_piles = std::move(piles);
    m_left.clear();
    int total = 0;
    for (const Pile& p : m_piles) {
        m_left.push_back(int(p.cards.size()));
        total += int(p.cards.size());
    }
    // Round the piles, a top card from each in turn.
    std::vector<int> left = m_left;
    for (bool any = true; any;) {
        any = false;
        for (std::size_t i = 0; i < m_piles.size(); ++i) {
            if (left[i] > 0) {
                --left[i];
                m_launchOrder.push_back(int(i));
                any = true;
            }
        }
    }
    const int shown = effects::particles(std::min(total, kMostCards));
    if (shown <= 0 || m_owner->width() <= 0) {
        m_launchOrder.clear();
        m_piles.clear();
        m_left.clear();
        showPanel(panel);
        return;
    }
    m_shownEvery = double(total) / double(shown);
    m_sinceLaunchMs = kLaunchGapMs; // the first card leaves at once
    m_timer->start();
    m_owner->update();
}

void WinCelebration::showPanel(const Panel& panel)
{
    m_panel = panel;
    m_panelUp = true;
    m_owner->update();
}

void WinCelebration::skip()
{
    if (!falling())
        return;
    m_cards.clear();
    m_nextLaunch = m_launchOrder.size();
    std::fill(m_left.begin(), m_left.end(), 0);
    finishFall();
}

void WinCelebration::stop()
{
    const bool shown = active() || !m_piles.empty();
    m_timer->stop();
    m_cards.clear();
    m_launchOrder.clear();
    m_nextLaunch = 0;
    m_piles.clear();
    m_left.clear();
    m_eatRelease = false;
    m_panelUp = false;
    m_faces.clear();
    if (shown)
        m_owner->update();
}

void WinCelebration::finishFall()
{
    m_timer->stop();
    m_panelUp = true;
    m_faces.clear();
    m_owner->update();
}

void WinCelebration::closePanel()
{
    m_panelUp = false;
    m_piles.clear();
    m_left.clear();
    m_owner->update();
}

void WinCelebration::launch()
{
    const std::size_t index = m_nextLaunch++;
    const int pileIndex = m_launchOrder[index];
    Pile& pile = m_piles[std::size_t(pileIndex)];
    const int at = --m_left[std::size_t(pileIndex)];
    m_owner->update(pile.rect.adjusted(-2, -2, 2, 2).toAlignedRect());
    // Gentle throws one card in so many; the rest leave their pile unseen.
    if (std::floor(double(index) / m_shownEvery) == std::floor(double(index + 1) / m_shownEvery)
        && index + 1 != m_launchOrder.size())
        return;

    const double w = pile.rect.width();
    std::uniform_real_distribution<double> unit(0.0, 1.0);
    Falling f;
    f.card = pile.cards[std::size_t(at)];
    f.card.faceUp = true;
    f.pos = pile.rect.topLeft();
    // Mostly toward the wider side of the table, so a card crosses it.
    const double room = m_owner->width() - pile.rect.center().x();
    const bool right = unit(m_rng) < (room > m_owner->width() / 2.0 ? 0.8 : 0.2);
    f.velocity = QPointF((right ? 1.0 : -1.0) * (2.4 + unit(m_rng) * 1.6) * w, -(0.3 + unit(m_rng) * 1.5) * w);
    f.spin = (unit(m_rng) - 0.5) * 2.0 * effects::motion(80.0);
    m_cards.push_back(f);
}

QRectF WinCelebration::bounds(const Falling& f) const
{
    const QSizeF s = cardSize();
    // A turned card reaches out past its own edges, by at most half its
    // diagonal less half its side.
    const double reach = (std::hypot(s.width(), s.height()) - std::min(s.width(), s.height())) / 2.0 + 2.0;
    return QRectF(f.pos, s).adjusted(-reach, -reach, reach, reach);
}

void WinCelebration::advance(double ms)
{
    if (!falling())
        return;
    QRectF dirty;
    m_sinceLaunchMs += ms;
    while (m_sinceLaunchMs >= kLaunchGapMs && m_nextLaunch < m_launchOrder.size()) {
        m_sinceLaunchMs -= kLaunchGapMs;
        launch();
    }
    const double dt = ms / 1000.0;
    const QSizeF s = cardSize();
    const double floorY = m_owner->height() - s.height();
    for (Falling& f : m_cards) {
        dirty |= bounds(f);
        f.velocity.ry() += kGravity * s.width() * dt;
        f.pos += f.velocity * dt;
        f.angle += f.spin * dt;
        if (f.pos.y() > floorY && f.velocity.y() > 0.0) {
            f.pos.setY(floorY);
            f.velocity.setY(-f.velocity.y() * kBounce);
            f.velocity.rx() *= 0.97;
            f.spin *= 0.7;
            ++f.bounces;
        }
        dirty |= bounds(f);
    }
    const double width = m_owner->width();
    std::erase_if(m_cards, [&](const Falling& f) {
        return f.pos.x() > width || f.pos.x() + s.width() < 0.0 || f.bounces > kMaxBounces;
    });
    if (!dirty.isEmpty())
        m_owner->update(dirty.toAlignedRect());
    if (!falling())
        finishFall();
}

const QPixmap& WinCelebration::faceFor(const Card& c) const
{
    for (const auto& [card, pixmap] : m_faces)
        if (card == c)
            return pixmap;
    // Each face is drawn once, at the screen's own pixel density, and then
    // only copied as it falls.
    const QSizeF s = cardSize();
    const double dpr = m_owner->devicePixelRatioF();
    QPixmap pix((s * dpr).toSize());
    pix.setDevicePixelRatio(dpr);
    pix.fill(Qt::transparent);
    QPainter p(&pix);
    p.setRenderHint(QPainter::Antialiasing, true);
    CardArt::paintFace(p, QRectF(QPointF(0, 0), s), c);
    p.end();
    m_faces.emplace_back(c, pix);
    return m_faces.back().second;
}

void WinCelebration::paint(QPainter& p) const
{
    if (!active() && m_piles.empty())
        return;
    p.save();
    p.setRenderHint(QPainter::Antialiasing, true);
    p.setRenderHint(QPainter::SmoothPixmapTransform, true);
    const QSizeF s = cardSize();
    for (const Falling& f : m_cards) {
        p.save();
        p.translate(f.pos + QPointF(s.width() / 2.0, s.height() / 2.0));
        p.rotate(f.angle);
        p.drawPixmap(QPointF(-s.width() / 2.0, -s.height() / 2.0), faceFor(f.card));
        p.restore();
    }
    p.restore();
    if (m_panelUp)
        paintPanel(p);
}

QRectF WinCelebration::panelRect() const
{
    return m_panelUp ? layoutPanel(m_owner, m_panel).plate : QRectF();
}

void WinCelebration::paintPanel(QPainter& p) const
{
    const PanelLayout l = layoutPanel(m_owner, m_panel);
    p.save();
    p.setRenderHint(QPainter::Antialiasing, true);
    QPainterPath path;
    const double radius = std::min(l.plate.height() * 0.06, 24.0);
    path.addRoundedRect(l.plate, radius, radius);
    p.fillPath(path, Theme::kCaptionPlate);
    p.setBrush(Qt::NoBrush);
    p.setPen(QPen(Theme::kGold, std::max(2.0, l.pad * 0.08)));
    p.drawPath(path);

    const QRectF inner = l.plate.adjusted(l.pad, l.pad * 0.8, -l.pad, -l.pad);
    double y = inner.top();
    const QFontMetricsF tm(l.title);
    const QFontMetricsF rm(l.row);
    const QFontMetricsF fm(l.foot);
    p.setPen(Theme::kCaptionInk);
    p.setFont(l.title);
    p.drawText(QRectF(inner.left(), y, inner.width(), tm.height()), Qt::AlignCenter, m_panel.title);
    y += tm.height();
    p.setFont(l.row);
    if (!m_panel.note.isEmpty()) {
        p.setPen(Qt::white);
        p.drawText(QRectF(inner.left(), y, inner.width(), rm.height()), Qt::AlignCenter, m_panel.note);
        y += rm.height() * 1.1;
    }
    y += l.pad * 0.5;
    // Label and figure in two columns, the figures in white so they stand out.
    double valueWidth = 0.0;
    for (const auto& r : m_panel.rows)
        valueWidth = std::max(valueWidth, rm.horizontalAdvance(r.second));
    const double left = inner.center().x() - (l.labelWidth + rm.height() + valueWidth) / 2.0;
    for (const auto& r : m_panel.rows) {
        p.setPen(Theme::kCaptionInk);
        p.drawText(QRectF(left, y, l.labelWidth, rm.height()), Qt::AlignLeft | Qt::AlignVCenter, r.first);
        p.setPen(Qt::white);
        p.drawText(QRectF(left + l.labelWidth + rm.height(), y, valueWidth, rm.height()),
                   Qt::AlignRight | Qt::AlignVCenter, r.second);
        y += rm.height() * 1.15;
    }
    y += l.pad * 0.5;
    p.setPen(Theme::kCaptionInk);
    p.setFont(l.foot);
    p.drawText(QRectF(inner.left(), y, inner.width(), fm.height()), Qt::AlignCenter, footText(m_panel.offersDeal));
    p.restore();
}

bool WinCelebration::eventFilter(QObject* watched, QEvent* event)
{
    if (watched != m_owner)
        return false;
    switch (event->type()) {
    case QEvent::ShortcutOverride:
        // Esc and Enter belong to the panel while it shows, not to a toolbar
        // shortcut or the hub.
        if (active()) {
            const int key = static_cast<QKeyEvent*>(event)->key();
            if (key == Qt::Key_Escape || key == Qt::Key_Return || key == Qt::Key_Enter || key == Qt::Key_Space
                || key == Qt::Key_N) {
                event->accept();
                return true;
            }
        }
        return false;
    case QEvent::KeyPress: {
        if (falling()) {
            skip();
            return true;
        }
        if (!m_panelUp)
            return false;
        const int key = static_cast<QKeyEvent*>(event)->key();
        if (key == Qt::Key_Escape) {
            closePanel();
            return true;
        }
        if (key == Qt::Key_Return || key == Qt::Key_Enter || key == Qt::Key_Space || key == Qt::Key_N) {
            const bool deal = m_panel.offersDeal;
            closePanel();
            if (deal && onNewDeal)
                onNewDeal();
            return true;
        }
        // Any other key puts the panel away and does its usual work.
        closePanel();
        return false;
    }
    case QEvent::MouseButtonPress:
    case QEvent::MouseButtonDblClick: {
        if (falling()) {
            skip();
            m_eatRelease = true;
            return true;
        }
        if (!m_panelUp)
            return false;
        const QPointF at = static_cast<QMouseEvent*>(event)->position();
        const bool deal = m_panel.offersDeal && panelRect().contains(at);
        closePanel();
        m_eatRelease = true;
        if (deal && onNewDeal)
            onNewDeal();
        return true;
    }
    case QEvent::MouseButtonRelease:
        if (m_eatRelease) {
            m_eatRelease = false;
            return true;
        }
        return false;
    default:
        return false;
    }
}
