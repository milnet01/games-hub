#pragma once

#include <QColor>
#include <QFont>
#include <QPainter>
#include <QRectF>

#include <algorithm>

// Shared materials. Reversi set the house style — felt under a wooden frame,
// with pieces that carry a contact shadow — and these helpers are how the rest
// of the collection speaks the same visual language.
namespace Theme {

// Felt colours per game, so the tables are distinguishable but related.
inline constexpr QColor kFeltGreenTop { 0x23, 0x84, 0x55 };
inline constexpr QColor kFeltGreenBottom { 0x14, 0x5b, 0x39 };
inline constexpr QColor kFeltTealTop { 0x1c, 0x6b, 0x7e };
inline constexpr QColor kFeltTealBottom { 0x0d, 0x40, 0x4e };
inline constexpr QColor kFeltBlueTop { 0x2e, 0x40, 0x6e };
inline constexpr QColor kFeltBlueBottom { 0x18, 0x22, 0x40 };
inline constexpr QColor kFeltClaretTop { 0x6b, 0x24, 0x30 };
inline constexpr QColor kFeltClaretBottom { 0x3a, 0x11, 0x1a };

inline constexpr QColor kWood { 0x3a, 0x27, 0x19 };
inline constexpr QColor kWoodLight { 0x5c, 0x40, 0x28 };
inline constexpr QColor kWoodDark { 0x21, 0x16, 0x0e };

inline constexpr QColor kGold { 0xd8, 0xb0, 0x64 };

// Fills a rectangle with felt: a vertical gradient plus a faint centre glow,
// which reads as cloth catching the light rather than flat paint.
void paintFelt(QPainter& p, const QRectF& r, const QColor& top, const QColor& bottom,
               double radius = 0.0);

// The same felt painted afresh, never from paintFelt's cache of the last one --
// what the cache is checked against.
void paintFeltFresh(QPainter& p, const QRectF& r, const QColor& top, const QColor& bottom,
                    double radius = 0.0);
// Turns paintFelt's cache off and on, so the bench can time a table both ways
// in one run. On unless switched off.
void setFeltCache(bool on);

// Draws a wooden surround OUTSIDE `inner`, `width` units thick, and returns
// the frame rectangle. The grain is faked with a few darker streaks.
QRectF paintWoodFrame(QPainter& p, const QRectF& inner, double width, double radius = 8.0);

// A soft elliptical shadow under a round piece sitting on the table.
void paintContactShadow(QPainter& p, const QPointF& centre, double radius);

// A blurred-looking drop shadow behind a rounded rectangle, drawn as a few
// stacked translucent rounded rects — cheap, and enough to lift a card.
void paintDropShadow(QPainter& p, const QRectF& r, double radius, double depth = 3.0);

// A thin engraved line, used for inlays and panel edges.
void paintInlay(QPainter& p, const QRectF& r, double radius, const QColor& colour);

// How long an arriving turn light takes to come up, and a leaving one to go
// out. GHUB-0063 § 4.3: the two cross, so the turn reads as passing rather
// than jumping.
inline constexpr int kTurnLightFadeMs = 300;

// How often a game that has no clock of its own steps the cross-fade. Canasta
// rides its existing tick instead; the other four own a QTimer at this.
inline constexpr int kTurnLightTickMs = 16;

// The deepest a board game's turn band gets, outside the frame. Deeper than
// any board's own kFrameWidth — Chess draws the thickest at 18 — so the light
// reads as a light rather than as a second frame.
inline constexpr int kTurnBandDepth = 30;

// How deep the band actually is, given the height the view has to play in.
// It scales rather than sitting at kTurnBandDepth always: two fixed bands are
// a seventh of the height at Chess's 360-pixel minimum, which is a lot of
// board to give up for a cue, and barely a mark on a full-screen window. The
// floor is what stops it vanishing on a small one.
inline int turnBandDepth(int room)
{
    return std::clamp(room / 16, 16, kTurnBandDepth);
}

// A soft light filling `area`: one radial gradient in kGold shaped to the
// ellipse inscribed in `area`, with no outline (GHUB-0217). It scales with
// `level` (0 to 1); a level of 0 draws nothing. `legible` raises the
// gradient's peak. Hands the painter back as it found it.
//
// The light is shaped to its area rather than drawn as a circle inside it, so
// an oblong area gives an ellipse and a square one a circle — the owner asked
// for a bigger light and for a shape other than a small round one
// (2026-09-21). One gradient, never a computed blur, on paintDropShadow's
// precedent.
void paintTurnLight(QPainter& p, const QRectF& area, double level, bool legible);

// The keyboard cursor: a thick outline around one cell of a board, in the
// turn light's kGold so the two cues read as one system (GHUB-0168). `legible`
// thickens it, because it marks where the keyboard is and that is the thing
// the switch is for.
//
// A dark hairline is drawn either side of the gold band. Gold on a pale board
// square is nearly the same colour -- Draughts' kLightSquare is 0xd9be96
// against kGold's 0xd8b064 -- so the band alone disappears on half the board.
// Hands the painter back as it found it.
void paintCellCursor(QPainter& p, const QRectF& cell, bool legible);

// The keyboard cursor on a card, or on a run or meld of them: a slim gold
// outline OUTSIDE `card`, past a small gap, so nothing on the card is covered.
// The cell cursor's band sat over the corner index, which is how a card is
// read (GHUB-0218). A dark hairline runs round its outside, for a white card
// beside it. `legible` thickens it. Hands the painter back as it found it.
void paintCardCursor(QPainter& p, const QRectF& card, bool legible);

// Ink and plate for paintCaption(). Measured at 13.15:1 by
// scripts/legibility-check.py, which holds the pair and requires 4.5 of it —
// WCAG's bar for body text rather than the 3.0 a large glyph would need,
// because a caption is a sentence read slowly and not a shape spotted.
inline constexpr QColor kCaptionPlate { 0x11, 0x16, 0x14 };
inline constexpr QColor kCaptionInk { 0xf0, 0xd9, 0x9b };

// One short sentence drawn ON the play surface. The hub has a status bar and
// it is not read during play, so a game that only speaks there says nothing
// to the player it most needs to reach — under the legibility switch a game
// says whose turn it is, what the computer just played and what was led here
// instead. Returns the plate, or a null rect for empty text.
//
// `area` is the surface to centre in; the plate sits against its bottom edge
// unless Qt::AlignTop is passed. Split in two so a test can ask where the
// plate landed without painting one, which is how the size assertions get
// teeth — same reason CanastaView::messageRect() is separate.
QRectF captionRect(const QRectF& area, const QString& text, const QFont& f,
                   Qt::Alignment where = Qt::AlignBottom);
void paintCaption(QPainter& p, const QRectF& area, const QString& text, const QFont& f,
                  Qt::Alignment where = Qt::AlignBottom);

// Where a caption too long for one line should break. Every game composes its
// status sentence out of phrases with a run of two or more spaces between them
// ("Your turn (Black).   You 2 - 2 Computer"), so those runs are the joints the
// sentence already has. Plain word wrap ignores them and breaks wherever the
// width happens to run out, which orphaned "Computer" onto a line of its own
// from the score it belongs to. Returns the text with a newline at each break;
// the caller keeps Qt::TextWordWrap on, so a single phrase wider than `room`
// still wraps rather than running off the plate. Public so a test can ask where
// a sentence breaks without painting one.
QString wrapCaption(const QString& text, const QFont& f, double room);

} // namespace Theme
