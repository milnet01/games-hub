#pragma once

#include "cards/card.h"
#include "cards/solitairerecord.h"

#include <QList>
#include <QObject>
#include <QPair>
#include <QPixmap>
#include <QPointF>
#include <QRectF>
#include <QString>

#include <algorithm>
#include <functional>
#include <random>
#include <vector>

class QPainter;
class QTimer;
class QWidget;

// A solitaire's win (GHUB-0440): the finished cards leave their piles one by
// one and fall across the table, bouncing off its foot, and then a panel
// shows the game's statistics, large, on the table. The same panel opens from
// the Statistics button at any time.
//
// Any key or click while the cards fall skips to the panel. With the panel
// up, Enter, Space, N or a click on it deals again when it offers a deal,
// and Esc or a click beside it puts it away. Effects (src/effects.h) sets how
// many cards fall and how far they spin; Off shows the panel at once.
//
// It watches the owner's keys and clicks itself, through an event filter, so
// a game needs no input code for it: it paints with paint() last in its
// paintEvent and calls start() on a win.
class WinCelebration : public QObject
{
    Q_OBJECT

public:
    // Where cards leave from: bottom card first, so the top leaves first. A
    // game that draws the pile asks shownOn() how many of its cards are still
    // there, so a foundation empties as its cards leave; a game with no such
    // pile lets the cards simply rise from `rect`.
    struct Pile {
        QRectF rect;
        std::vector<Card> cards;
    };
    // How many of pile `index`'s `size` cards to draw: all of them unless
    // they are leaving.
    std::size_t shownOn(int index, std::size_t size) const
    {
        if (index < 0 || std::size_t(index) >= m_left.size())
            return size;
        return std::min(size, std::size_t(m_left[std::size_t(index)]));
    }

    struct Panel {
        QString title;
        QString note; // the result in words; may be empty
        QList<QPair<QString, QString>> rows;
        bool offersDeal = false;
    };

    // The statistics as rows: played, won, win rate, the runs of wins, and
    // the best time.
    static QList<QPair<QString, QString>> statsRows(const SolitaireRecord::Stats& s);
    // "4:05", or "1:02:09" past the hour.
    static QString clockText(int seconds);
    // The panel a win shows: `note` is the game's result in words, and a new
    // best time is added to it.
    static Panel winPanel(const QString& title, const QString& note, const SolitaireRecord::Win& win,
                          const SolitaireRecord::Stats& stats);
    // The panel the Statistics button shows.
    static Panel statsPanel(const QString& title, const SolitaireRecord::Stats& stats);

    explicit WinCelebration(QWidget* owner);

    // Starts the cards falling, and shows `panel` once they are down.
    void start(std::vector<Pile> piles, const Panel& panel);
    // The panel alone, at once, as the Statistics button shows it.
    void showPanel(const Panel& panel);
    // The falling cards are skipped and the panel shows.
    void skip();
    // Nothing shown: for a new deal, an undo or a restore.
    void stop();
    // The cards are down and the piles forgotten, the panel kept: for a
    // resize, which moves the piles.
    void dropPiles();

    bool falling() const { return !m_cards.empty() || m_nextLaunch < m_launchOrder.size(); }
    bool panelShowing() const { return m_panelUp; }
    bool active() const { return falling() || m_panelUp; }
    const Panel& panel() const { return m_panel; }

    // Called when the player asks the panel for a new deal.
    std::function<void()> onNewDeal;

    void paint(QPainter& p) const;

    // For a test: the cards in the air, how many have left, the panel's
    // plate, and the fall moved on by `ms`.
    int cardsFalling() const { return int(m_cards.size()); }
    int cardsLaunched() const { return int(m_nextLaunch); }
    int cardsToLaunch() const { return int(m_launchOrder.size()); }
    QRectF panelRect() const;
    void advanceForTest(double ms) { advance(ms); }

    static constexpr double kLaunchGapMs = 60.0;
    static constexpr double kTickMs = 16.0;

protected:
    bool eventFilter(QObject* watched, QEvent* event) override;

private:
    struct Falling {
        Card card;
        QPointF pos; // top-left, unrotated
        QPointF velocity; // pixels per second
        double angle = 0.0;
        double spin = 0.0; // degrees per second
        int bounces = 0;
    };

    void advance(double ms);
    void launch();
    void finishFall();
    void closePanel();
    void paintPanel(QPainter& p) const;
    QRectF bounds(const Falling& f) const;
    const QPixmap& faceFor(const Card& c) const;
    QSizeF cardSize() const;

    QWidget* m_owner;
    QTimer* m_timer;
    std::vector<Pile> m_piles;
    std::vector<int> m_left; // cards still on each pile
    std::vector<int> m_launchOrder; // pile index per launch
    std::size_t m_nextLaunch = 0;
    double m_shownEvery = 1.0; // one launch in so many is thrown; the rest just leave
    double m_sinceLaunchMs = 0.0;
    std::vector<Falling> m_cards;
    std::mt19937 m_rng { 20261217u };
    Panel m_panel;
    bool m_panelUp = false;
    bool m_eatRelease = false; // the release of a click the celebration took
    mutable std::vector<std::pair<Card, QPixmap>> m_faces;
};
