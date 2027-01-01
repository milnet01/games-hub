#include "gameview.h"

#include "legibility.h"
#include "theme.h"

#include <QEvent>
#include <QFontMetricsF>
#include <QKeyEvent>
#include <QMessageBox>
#include <QPushButton>
#include <QTimer>

#include <algorithm>

// GameView is almost pure interface, but a Q_OBJECT class still needs a
// translation unit of its own: AUTOMOC only generates the metaobject for a
// header that has a matching source file in the build.

GameView::GameView(QWidget* parent)
    : QWidget(parent)
{
    // Connected here rather than by the hub, so a game that was opened earlier
    // and left in the background is laid out for the current setting when the
    // player returns to it. Connecting only the visible view is the bug the
    // uitest block `legibilityReachesBackgroundGames` exists to catch.
    connect(&Legibility::instance(), &Legibility::changed, this, &GameView::applyLegibility);

    // Every game already writes one sentence per move for the status bar, so
    // captionText() takes it from here rather than making every game keep a
    // second copy of a string they have already composed.
    connect(this, &GameView::statusChanged, this,
            [this](const QString& text) { m_lastStatus = text; });
}

void GameView::announceLater(int delayMs, std::function<void()> fn)
{
    QTimer::singleShot(delayMs, this, [this, generation = m_announcementGeneration, fn = std::move(fn)] {
        // Read on arrival, not at post time: see the header for why a posted
        // single-shot cannot be cancelled and what the hub guarantees here.
        // Visible is not enough: a player who left and came back inside the
        // delay is on a page the announcement was not written for.
        if (!isVisible() || generation != m_announcementGeneration)
            return;
        fn();
    });
}

void GameView::announceEndLater(int delayMs, const QString& title, const QString& text,
                                std::function<QString()> detail, const QString& againLabel,
                                std::function<void()> again)
{
    announceLater(delayMs, [this, title, text, detail = std::move(detail), againLabel,
                            again = std::move(again)] {
        QMessageBox box(this);
        box.setWindowTitle(title);
        box.setText(text);
        if (detail)
            box.setInformativeText(detail());
        QAbstractButton* playAgain = box.addButton(againLabel, QMessageBox::AcceptRole);
        box.addButton(tr("Close"), QMessageBox::RejectRole);
        box.exec();
        if (box.clickedButton() == playAgain)
            again();
    });
}

void GameView::hideEvent(QHideEvent* event)
{
    cancelAnnouncements();
    QWidget::hideEvent(event);
}

QFont GameView::captionFont(const QRectF& area) const
{
    QFont f = font();
    f.setBold(true);
    // Tied to the width of the surface it is drawn on: the whole complaint
    // this answers is text that does not grow when the window does. Clamped at
    // both ends so a tiny board still gets a readable sentence and a maximised
    // one does not get a headline.
    f.setPointSizeF(std::clamp(area.width() * 0.034, 11.0, 20.0));
    return f;
}

void GameView::paintStatusCaption(QPainter& p, const QRectF& area, Qt::Alignment where) const
{
    if (!Legibility::instance().enabled())
        return;
    const QString text = captionText();
    if (text.isEmpty())
        return;
    Theme::paintCaption(p, area, text, captionFont(area), where);
}

double GameView::captionBand(const QRectF& area) const
{
    if (!Legibility::instance().enabled())
        return 0.0;
    const QFontMetricsF fm(captionFont(area));
    // Capped at a fraction of the surface, and the cap is not tidiness: the
    // band is subtracted from the height a card game solves its card width
    // from, and fm.height() is a property of the PLATFORM's font rather than
    // of this code. windows-2022 under the offscreen platform has no font
    // environment at all and measures digits at the full em box, so an
    // uncapped band would be far wider there than here and could drive a card
    // below CardArt::kFaceMinWidth on a runner and nowhere else — which is
    // the shape of defect this project has already paid three red Windows
    // legs for. A capped band can be narrower than the sentence needs, and
    // then the caption simply overlaps a little; a faceless card cannot be
    // recovered from at all.
    return std::min(fm.height() * 3.1, area.height() * 0.22);
}

bool GameView::event(QEvent* event)
{
    const QEvent::Type type = event->type();
    if (type == QEvent::ShortcutOverride && static_cast<QKeyEvent*>(event)->key() == Qt::Key_Escape
        && canCancelWithEscape()) {
        event->accept();
        return true;
    }

    // Before the game's own handler, so a key that moves the cursor is drawn
    // with the cursor already up. Shortcuts arrive as ShortcutOverride, not
    // KeyPress, so Ctrl+Z on the toolbar does not count as using the keys.
    if (type == QEvent::KeyPress && !m_keysInUse) {
        const int key = static_cast<QKeyEvent*>(event)->key();
        if (key == Qt::Key_Control || key == Qt::Key_Shift || key == Qt::Key_Alt
            || key == Qt::Key_Meta || key == Qt::Key_AltGr)
            return QWidget::event(event);
        m_keysInUse = true;
        update();
    } else if (type == QEvent::MouseButtonPress && m_keysInUse) {
        m_keysInUse = false;
        update();
    }
    return QWidget::event(event);
}
