#pragma once

#include "cards/card.h"
#include "cards/hint.h"

#include <QFont>
#include <QRectF>
#include <QString>

#include <vector>

class QPainter;
class QTimer;
class QWidget;

// What the player is told the hint is for: a sentence in plain words, such as
// "Move the 9 of hearts onto the 10 of spades: it frees the buried ace of
// spades." `place` says where the card goes, and `onto` is the card it lands
// on when place is OnCard. `freed` is the buried card FreesBuried, DigsToward
// and ToCell name; `other` is the second card of a Pyramid pair.
enum class HintPlace { Home, OnCard, Space, Cell, Nowhere };
QString hintSentence(HintWhy why, const Card& card, HintPlace place, const Card& onto = {},
                     const Card& freed = {});
// "the 7 of hearts", "the ace of spades".
QString cardInWords(const Card& card);

// The Hint every solitaire shares (GHUB-0438): a ring round the card to move,
// then round where it goes, then round both, and the reason on a plate on the
// play surface. The rings go after a few seconds; the sentence stays until
// the game clears it on its next change. Neither touches a card's size, so a
// hinted card keeps its pips (CardArt::kFaceMinWidth).
class HintGlow
{
public:
    explicit HintGlow(QWidget* owner);

    // `target` may be empty, for a move with nowhere to point (deal a row).
    void show(const QRectF& card, const QRectF& target, const QString& sentence);
    void clear();

    bool showing() const { return !m_sentence.isEmpty(); }
    // While a ring is lit the keyboard cursor is not drawn, so the player sees
    // one ring and not two (GHUB-0453).
    bool ringsLit() const { return step() != Step::Off; }
    // Puts the rings out at once and keeps the sentence: a key that moves the
    // keyboard cursor brings the cursor back.
    void endRings();
    const QString& sentence() const { return m_sentence; }

    enum class Step { Off, Card, Target, Both };
    Step step() const;
    // Moves the rings on by `ms`, as the timer does, for a test.
    void advanceForTest(double ms) { advance(ms); }

    void paintRings(QPainter& p, bool legible) const;
    // One ring just outside `r`, at `strength` from 0 to 1 and `weight` times
    // the usual thickness. The board games'
    // hint draws its rings with it too (boardhint.h).
    static void paintRing(QPainter& p, const QRectF& r, double strength, bool legible, double weight = 1.0);
    // The sentence on a plate at the foot of `area`, the felt the game keeps
    // free of piles. When the plate at `f`'s size would not fit inside the
    // area, the font steps down, never below three quarters of it.
    void paintSentence(QPainter& p, const QRectF& area, const QFont& f) const;
    // A caption plate at the foot of `area`, its pixel-sized font `f` stepped
    // down as paintSentence() does until it fits. Returns the plate; the
    // size used goes to `usedPixelSize` when given.
    static QRectF paintFittedCaption(QPainter& p, const QRectF& area, const QString& text, const QFont& f,
                                     int* usedPixelSize = nullptr);
    // The plate paintFittedCaption() would draw, or a null one when `text` fits
    // `area` at no size it may use.
    static QRectF fittedCaption(const QRectF& area, const QString& text, const QFont& f, int* usedPixelSize);
    // Of `areas`, the one where `text` fits at the largest size, and at one
    // size the one where it takes the fewest lines. A game whose piles can
    // reach the foot of the window offers several patches of free felt. When
    // the text fits none, the first, where it then shrinks and overlaps.
    static QRectF roomiestArea(const std::vector<QRectF>& areas, const QString& text, const QFont& f);
    // Whether paintFittedCaption() can set `text` wholly inside `area`.
    static bool captionFits(const QRectF& area, const QString& text, const QFont& f);
    // Where the last paintSentence() put its plate, and the pixel size it
    // set the words at, for a test.
    QRectF plate() const { return m_plate; }
    int platePixelSize() const { return m_platePixelSize; }
    // The sentence's font: `base` made bold and sized from the surface, the way
    // the runners size their words, and a quarter larger under large play.
    // Sized in pixels, so a test can compare it with a card's width.
    static QFont sentenceFont(const QFont& base, const QRectF& surface, bool legible);

    // How far a caption's font may step down to fit its area.
    static constexpr double kSmallestShare = 0.75;
    static constexpr double kCardMs = 1000.0;
    static constexpr double kTargetMs = 1000.0;
    static constexpr double kBothMs = 2500.0;

private:
    // The font paintFittedCaption() sets `text` in within `area`, and its plate.
    struct Fit {
        QFont font;
        QRectF plate;
    };
    static Fit fitCaption(const QRectF& area, const QString& text, const QFont& f);

    void advance(double ms);
    QRectF ringArea() const;

    QWidget* m_owner;
    QTimer* m_timer;
    QRectF m_card;
    QRectF m_target;
    QString m_sentence;
    double m_elapsedMs = 0.0;
    mutable QRectF m_plate;
    mutable int m_platePixelSize = 0;
};
