#include "hubwindow.h"

#include "donatedialog.h"
#include "gameview.h"
#include "legibility.h"
#include "legiblefont.h"
#include "hubtiles.h"
#include "preferencesdialog.h"
#include "scores.h"
#include "preferencewrite.h"
#include "sound.h"
#include "cards/card.h"
#include "chess/chessart.h"
#include "chess/chessview.h"
#include "draughts/draughtsview.h"
#include "freecell/freecellview.h"
#include "canasta/canastaview.h"
#include "hearts/heartsview.h"
#include "holdline/holdlineview.h"
#include "canopy/canopyview.h"
#include "klondike/klondikeview.h"
#include "minesweeper/minesweeperview.h"
#include "noughts/noughtsview.h"
#include "runner/laneview.h"
#include "runner/runnerview.h"
#include "twisty/twistyart.h"
#include "twisty/twistyview.h"
#include "mahjong/mahjongart.h"
#include "mahjong/mahjongtableview.h"
#include "mahjong/mahjongview.h"
#include "pinball/pinballview.h"
#include "pyramid/pyramidview.h"
#include "reversi/reversiview.h"
#include "spider/spiderview.h"
#include "snake/snakeview.h"
#include "sudoku/sudokuview.h"
#include "seabattle/seabattleview.h"
#include "twenty48/twenty48view.h"

#include <QApplication>
#include <QButtonGroup>
#include <QDialog>
#include <QDialogButtonBox>
#include <QTextBrowser>
#include <QCursor>
#include <QHBoxLayout>
#include <QKeyEvent>
#include <QMouseEvent>
#include <QEvent>
#include <QFontMetricsF>
#include <QGridLayout>
#include <QLabel>
#include <QMenu>
#include <QMenuBar>
#include <QPainter>
#include <QPainterPath>
#include <QPushButton>
#include <QScrollArea>
#include <QSettings>
#include <QTimer>
#include <QSizePolicy>
#include <QStackedWidget>
#include <QStatusBar>
#include <QStyleOption>
#include <QToolBar>
#include <QVBoxLayout>

#include <cmath>
#include <numbers>

namespace {

constexpr QColor kTileBase { 0x2f, 0x35, 0x3b };
constexpr QColor kTileHover { 0x3c, 0x45, 0x4d };

// A tile button that paints its own miniature of the game it opens.
class GameTile : public QPushButton
{
    Q_DECLARE_TR_FUNCTIONS(GameTile)
public:
    GameTile(const QString& name, const QString& blurb,
             std::function<void(QPainter&, const QRectF&)> art, QWidget* parent)
        : QPushButton(parent)
        , m_name(name)
        , m_blurb(blurb)
        , m_art(std::move(art))
    {
        setMinimumSize(190, 190);
        setCursor(Qt::PointingHandCursor);
        setFlat(true);
        setMouseTracking(true); // so the star can light under the pointer

        // The tile paints its own miniature and never calls setText, so
        // QAccessibleButton had nothing at all to report: a screen reader met
        // a row of unnamed buttons on the page every player lands on first.
        // The name is what is read out; the description is the same sentence
        // the tile prints under it.
        setAccessibleName(name);
        setAccessibleDescription(blurb);
        describe();
    }

    // A word across the top of the miniature -- "In progress" -- or none when
    // empty. Held rather than looked up, so a hover repaint reads no settings.
    void setBadge(const QString& badge)
    {
        if (badge == m_badge)
            return;
        m_badge = badge;
        describe();
        update();
    }

    // The star in the corner (GHUB-0167). `word` is what a screen reader hears
    // for a starred game, and empty when the game is not starred.
    void setFavourite(bool on, const QString& word)
    {
        if (on == m_favourite && word == m_favouriteWord)
            return;
        m_favourite = on;
        m_favouriteWord = word;
        describe();
        update();
    }

    // Run when the star is clicked, or F is pressed on the tile. The rest of
    // the tile still opens the game.
    void onStar(std::function<void()> f) { m_onStar = std::move(f); }

    QFont titleFont() const
    {
        QFont title = font();
        title.setBold(true);
        growByPoints(title, 1.0);
        return title;
    }

    int blurbHeight(int width) const
    {
        return fontMetrics().boundingRect(0, 0, width - 24, 0, Qt::TextWordWrap, m_blurb).height();
    }

    QSize minimumSizeHint() const override
    {
        const QFontMetrics title(titleFont());
        const int width = qMax(190, title.horizontalAdvance(m_name) + 8);
        // Keep 100 pixels of art plus the same insets and gap used in paintEvent.
        return QSize(width, qMax(190, 100 + 44 + title.height() + blurbHeight(width)));
    }

protected:
    void paintEvent(QPaintEvent*) override
    {
        QPainter p(this);
        p.setRenderHint(QPainter::Antialiasing, true);

        const QRectF r = rect().adjusted(4, 4, -4, -4);
        QPainterPath card;
        card.addRoundedRect(r, 12, 12);
        p.fillPath(card, underMouse() ? kTileHover : kTileBase);
        if (hasFocus() || underMouse()) {
            p.setPen(QPen(QColor(0x5a, 0xa8, 0x7a), 2));
            p.drawPath(card);
        }

        // Square art area on top, captions underneath.
        const QFont title = titleFont();
        const int nameHeight = QFontMetrics(title).height();
        const int linesHeight = blurbHeight(width());
        // Leave the top inset, caption gap and bottom inset around the art and text.
        const double artSide = std::min(r.width() - 32, r.height() - 36 - nameHeight - linesHeight);
        const QRectF art((r.center().x() - artSide / 2), r.top() + 14, artSide, artSide);
        p.save();
        m_art(p, art);
        p.restore();

        p.setFont(title);
        p.setPen(QColor(0xf0, 0xf2, 0xf4));
        const QRectF nameRect(r.left(), art.bottom() + 8, r.width(), nameHeight);
        p.drawText(nameRect, Qt::AlignHCenter | Qt::AlignVCenter, m_name);

        p.setFont(font());
        p.setPen(QColor(0xbe, 0xc8, 0xd2));
        const QRectF blurbRect(r.left() + 8, nameRect.bottom(), r.width() - 16, linesHeight);
        p.drawText(blurbRect, Qt::AlignHCenter | Qt::AlignTop | Qt::TextWordWrap, m_blurb);

        paintStar(p, starRect());

        // Dark on gold, bold, at the title's size: it has to be found at a
        // glance across the grid, not read off the corner of a miniature.
        if (!m_badge.isEmpty()) {
            p.setFont(title);
            const QFontMetricsF fm(title);
            const double w = fm.horizontalAdvance(m_badge) + 20;
            const double h = fm.height() + 6;
            const QRectF pill(art.center().x() - w / 2, art.top() + 6, w, h);
            QPainterPath shape;
            shape.addRoundedRect(pill, h / 2, h / 2);
            p.fillPath(shape, QColor(0xf2, 0xc1, 0x4e));
            p.setPen(QColor(0x1e, 0x22, 0x26));
            p.drawText(pill, Qt::AlignCenter, m_badge);
        }
    }

    void enterEvent(QEnterEvent*) override { update(); }
    void leaveEvent(QEvent*) override { update(); }

    // A press on the star is the star's, not the tile's: it must not open the
    // game. Taken on press and acted on at release, as a button would be.
    void mousePressEvent(QMouseEvent* event) override
    {
        if (event->button() == Qt::LeftButton && starRect().contains(event->position())) {
            m_starPressed = true;
            event->accept();
            return;
        }
        QPushButton::mousePressEvent(event);
    }

    void mouseReleaseEvent(QMouseEvent* event) override
    {
        if (m_starPressed && event->button() == Qt::LeftButton) {
            m_starPressed = false;
            event->accept();
            if (starRect().contains(event->position()) && m_onStar)
                m_onStar();
            return;
        }
        QPushButton::mouseReleaseEvent(event);
    }

    void mouseMoveEvent(QMouseEvent* event) override
    {
        update(); // the star brightens under the pointer
        QPushButton::mouseMoveEvent(event);
    }

    void keyPressEvent(QKeyEvent* event) override
    {
        if (event->key() == Qt::Key_F && event->modifiers() == Qt::NoModifier && m_onStar) {
            if (!event->isAutoRepeat())
                m_onStar();
            event->accept();
            return;
        }
        QPushButton::keyPressEvent(event);
    }

private:
    // Top right of the tile, clear of the miniature at the smallest tile size.
    // Large enough to hit without aiming: the owner reads slowly, and a small
    // target is a miss that opens a game instead.
    QRectF starRect() const
    {
        const QRectF r = rect().adjusted(4, 4, -4, -4);
        return QRectF(r.right() - 36, r.top() + 6, 30, 30);
    }

    void paintStar(QPainter& p, const QRectF& box) const
    {
        QPolygonF star;
        const QPointF c = box.center();
        const double outer = box.width() / 2 - 1;
        const double inner = outer * 0.45;
        for (int i = 0; i < 10; ++i) {
            const double a = -std::numbers::pi / 2 + i * std::numbers::pi / 5;
            const double rad = (i % 2 == 0) ? outer : inner;
            star << QPointF(c.x() + rad * std::cos(a), c.y() + rad * std::sin(a));
        }
        const bool hot = underMouse()
            && box.contains(mapFromGlobal(QCursor::pos()).toPointF());
        p.save();
        if (m_favourite) {
            p.setPen(QPen(QColor(0x1e, 0x22, 0x26), 1.5));
            p.setBrush(QColor(0xf2, 0xc1, 0x4e));
        } else {
            // An outline when not starred, so the place to click is always
            // there to be found, and brighter under the pointer.
            p.setPen(QPen(hot ? QColor(0xf2, 0xc1, 0x4e) : QColor(0x9e, 0xa8, 0xb2), 2));
            p.setBrush(Qt::NoBrush);
        }
        p.drawPolygon(star);
        p.restore();
    }

    // What a screen reader hears after the name. "In progress" stays last.
    void describe()
    {
        // One sentence per combination, so a translation can order and punctuate
        // each as its language does.
        QString text = m_blurb;
        const bool star = !m_favouriteWord.isEmpty();
        const bool badge = !m_badge.isEmpty();
        if (star && badge)
            text = tr("%1. %2. %3").arg(m_blurb, m_favouriteWord, m_badge);
        else if (star)
            text = tr("%1. %2").arg(m_blurb, m_favouriteWord);
        else if (badge)
            text = tr("%1. %2").arg(m_blurb, m_badge);
        setAccessibleDescription(text);
        setToolTip(m_favourite
                       ? tr("%1. Click the star, or press F, to remove it from your favourites.").arg(m_blurb)
                       : tr("%1. Click the star, or press F, to add it to your favourites.").arg(m_blurb));
    }

    QString m_name;
    QString m_blurb;
    QString m_badge;
    QString m_favouriteWord;
    bool m_favourite = false;
    bool m_starPressed = false;
    std::function<void()> m_onStar;
    std::function<void(QPainter&, const QRectF&)> m_art;
};

} // namespace

// The title bar carries the version, because it is the one place a player can
// read which build they have without going looking for it -- and it is what
// they quote in a bug report. Spelled exactly as --version prints it, "Games
// <version>", so the window and the command line never disagree about what
// this build calls itself (GHUB-0189).
namespace {
QString hubTitle(const QString& page = QString())
{
    const QString app = QStringLiteral("Games " GAMESHUB_VERSION); // untranslated: --version's spelling
    return page.isEmpty() ? app : page + QStringLiteral(" — ") + app;
}
} // namespace

HubWindow::HubWindow(QWidget* parent)
    : QMainWindow(parent)
{
    setWindowTitle(hubTitle());
    buildEntries();
    buildChrome();
    connect(m_soundAction, &QAction::triggered, this, &HubWindow::pollPreferenceWrites);
    connect(m_legibilityAction, &QAction::triggered, this, &HubWindow::pollPreferenceWrites);

    // Progress used to reach the disk only on the way out, so a crash, an
    // out-of-memory kill or a pkill lost the game you were actually in -- and
    // two copies of the app settled by whichever exited last rather than by
    // whichever moved last. Serialising is cheap enough to do on a short tick:
    // the dearest game to save is Canasta, at 0.008 ms and under a kilobyte,
    // and an unchanged value costs a comparison and no write at all.
    m_autosave = new QTimer(this);
    m_autosave->setObjectName(QStringLiteral("autosave")); // found by name in the tests
    m_autosave->setInterval(1000);
    connect(m_autosave, &QTimer::timeout, this, &HubWindow::autosaveTick);

    showMenu();
    pollPreferenceWrites();
}

void HubWindow::buildEntries()
{
    using namespace hubtiles;
    // Each game's id comes first and is never translated: it is a settings key
    // and --game's argument (GHUB-0161 § 4.3). The label beside it is what the
    // tile and the window title show.
    m_entries = {
        { QStringLiteral("Chess"), // untranslated: the game's id
          tr("Chess"), tr("The full game"), chessTile,
          [] { return new ChessView; }, Category::Board },
        { QStringLiteral("Reversi"), // untranslated: the game's id
          tr("Reversi"), tr("Flip the board"), reversiTile,
          [] { return new ReversiView; }, Category::Board },
        { QStringLiteral("Draughts"), // untranslated: the game's id
          tr("Draughts"), tr("Checkers, with kings"), draughtsTile,
          [] { return new DraughtsView; }, Category::Board },
        { QStringLiteral("Noughts and Crosses"), // untranslated: the game's id
          tr("Noughts and Crosses"), tr("Three in a row"), noughtsTile,
          [] { return new NoughtsView; }, Category::Board },
        { QStringLiteral("Sea Battle"), // untranslated: the game's id
          tr("Sea Battle"), tr("Find and sink the fleet"), seaBattleTile,
          [] { return new SeaBattleView; }, Category::Board },
        { QStringLiteral("Minesweeper"), // untranslated: the game's id
          tr("Minesweeper"), tr("Clear the field"), minesweeperTile,
          [] { return new MinesweeperView; }, Category::Puzzle },
        { QStringLiteral("Solitaire"), // untranslated: the game's id
          tr("Solitaire"), tr("Klondike"), klondikeTile,
          [] { return new KlondikeView; }, Category::Cards },
        { QStringLiteral("Spider"), // untranslated: the game's id
          tr("Spider"), tr("Solitaire, harder"), spiderTile,
          [] { return new SpiderView; }, Category::Cards },
        { QStringLiteral("FreeCell"), // untranslated: the game's id
          tr("FreeCell"), tr("Solitaire, solvable"), freecellTile,
          [] { return new FreeCellView; }, Category::Cards },
        { QStringLiteral("Pyramid"), // untranslated: the game's id
          tr("Pyramid"), tr("Pairs make 13"), pyramidTile,
          [] { return new PyramidView; }, Category::Cards },
        { QStringLiteral("Sudoku"), // untranslated: the game's id
          tr("Sudoku"), tr("Fill the grid"), sudokuTile,
          [] { return new SudokuView; }, Category::Puzzle },
        { QStringLiteral("Twisty Cube"), // untranslated: the game's id
          tr("Twisty Cube"), tr("Turn every face to one colour"), twisty::paintTile,
          [] { return new TwistyView; }, Category::Puzzle },
        { QStringLiteral("Mahjong Solitaire"), // untranslated: the game's id
          tr("Mahjong Solitaire"), tr("Match the free pairs"), mahjongTile,
          [] { return new MahjongView; }, Category::Puzzle },
        { QStringLiteral("Hearts"), // untranslated: the game's id
          tr("Hearts"), tr("Avoid the tricks"), heartsTile,
          [] { return new HeartsView; }, Category::Cards },
        { QStringLiteral("Canasta"), // untranslated: the game's id
          tr("Canasta"), tr("Melds and partners"), canastaTile,
          [] { return new CanastaView; }, Category::Cards },
        { QStringLiteral("Mahjong"), // untranslated: the game's id
          tr("Mahjong"), tr("Four players, Hong Kong rules"), mahjongTableTile,
          [] { return new MahjongTableView; }, Category::Cards },
        { QStringLiteral("Snake"), // untranslated: the game's id
          tr("Snake"), tr("Eat and grow"), snakeTile,
          [] { return new SnakeView; }, Category::Arcade },
        { QStringLiteral("2048"), // untranslated: the game's id
          tr("2048"), tr("Slide and merge"), twenty48Tile,
          [] { return new Twenty48View; }, Category::Puzzle },
        { QStringLiteral("Pinball"), // untranslated: the game's id
          tr("Pinball"), tr("Keep it alive"), pinballTile,
          [] { return new PinballView; }, Category::Arcade },
        { QStringLiteral("Hold the Line"), // untranslated: the game's id
          tr("Hold the Line"), tr("Stop the wave"), holdLineTile,
          [] { return new HoldLineView; }, Category::Arcade },
        { QStringLiteral("Canopy Chase"), // untranslated: the game's id
          tr("Canopy Chase"), tr("Hunt the riders"), canopyTile,
          [] { return new CanopyView; }, Category::Arcade },
        { QStringLiteral("Ruin Runner"), // untranslated: the game's id
          tr("Ruin Runner"), tr("Jump and duck"), runnerTile,
          [] { return new RunnerView; }, Category::Arcade },
        { QStringLiteral("Ruin Runner Lanes"), // untranslated: the game's id
          tr("Ruin Runner Lanes"), tr("Switch, jump and slide"), laneTile,
          [] { return new LaneView; }, Category::Arcade },
    };
}

namespace {

// A game's label as a menu entry. A lone & in a menu is a mnemonic marker, and
// a translated label may hold one.
QString menuText(QString label)
{
    return label.replace(QLatin1Char('&'), QStringLiteral("&&"));
}

// The filter row's choices as stored under hub/filter. Settings values, so
// never translated: a translation must not reset the player's filter.
const QString& filterAll()
{
    static const QString value = QStringLiteral("all"); // untranslated: settings value
    return value;
}

const QString& filterFavourites()
{
    static const QString value = QStringLiteral("favourites"); // untranslated: settings value
    return value;
}

const QString& filterKey()
{
    static const QString key = QStringLiteral("hub/filter"); // untranslated: settings key
    return key;
}

const QString& favouritesKey()
{
    static const QString key = QStringLiteral("hub/favourites"); // untranslated: settings key
    return key;
}

} // namespace

void HubWindow::buildChrome()
{
    m_stack = new QStackedWidget(this);
    setCentralWidget(m_stack);

    buildTileGrid();
    buildToolBar();
    buildMenus();
    buildNotices();
}

void HubWindow::buildTileGrid()
{
    m_menuPage = new QWidget(this);
    m_menuPage->setObjectName(QStringLiteral("gamesHubTileGrid"));
    auto* outer = new QVBoxLayout(m_menuPage);
    outer->setContentsMargins(20, 18, 20, 20);

    auto* heading = new QLabel(tr("Pick a game"), m_menuPage);
    QFont hf = heading->font();
    growByPoints(hf, 5.0);
    hf.setBold(true);
    heading->setFont(hf);
    outer->addWidget(heading);
    outer->addSpacing(10);

    // The filter row (GHUB-0167): toggle buttons rather than a combo box, so
    // every choice is on screen at once, and "All" is a button of its own,
    // first and lit when nothing is filtered (owner's call, 2026-10-29).
    m_favourites = QSettings().value(favouritesKey()).toStringList();
    m_filter = QSettings().value(filterKey(), filterAll()).toString();
    auto* filters = new QHBoxLayout;
    filters->setSpacing(8);
    m_filterGroup = new QButtonGroup(this);
    m_filterGroup->setExclusive(true);
    const QList<std::pair<QString, QString>> choices = {
        { filterAll(), tr("All") },
        { categoryId(Category::Board), tr("Board") },
        { categoryId(Category::Cards), tr("Cards") },
        { categoryId(Category::Puzzle), tr("Puzzle") },
        { categoryId(Category::Arcade), tr("Arcade") },
        { filterFavourites(), tr("★ Favourites") },
    };
    bool known = false;
    for (const auto& choice : choices)
        known = known || choice.first == m_filter;
    if (!known)
        m_filter = filterAll(); // a value from a later build, or a hand edit
    for (const auto& [id, text] : choices) {
        auto* button = new QPushButton(text, m_menuPage);
        button->setObjectName(QStringLiteral("filter/") + id);
        button->setCheckable(true);
        button->setChecked(id == m_filter);
        button->setCursor(Qt::PointingHandCursor);
        // Lit means gold, not a slightly darker grey: which filter is on has to
        // be seen from across the grid.
        button->setStyleSheet(QStringLiteral(
            "QPushButton { background: #2f353b; color: #f0f2f4; border: 2px solid #4a535c;" // untranslated: style sheet
            " border-radius: 8px; padding: 6px 14px; font-weight: bold; }" // untranslated: style sheet
            " QPushButton:hover { border-color: #5aa87a; }" // untranslated: style sheet
            " QPushButton:checked { background: #f2c14e; color: #1e2226; border-color: #f2c14e; }")); // untranslated: style sheet
        QFont bf = button->font();
        growByPoints(bf, 1.0);
        button->setFont(bf);
        m_filterGroup->addButton(button);
        filters->addWidget(button);
        connect(button, &QPushButton::clicked, this, [this, chosen = id] {
            if (chosen == m_filter)
                return;
            Sound::instance().play(Sound::kClick);
            m_filter = chosen;
            if (m_remembering) {
                QSettings s;
                s.setValue(filterKey(), m_filter);
                checkSettingsWritable(s);
            }
            applyFilter();
        });
    }
    filters->addStretch(1);
    outer->addLayout(filters);
    outer->addSpacing(10);

    m_noFavourites = new QLabel(
        tr("No favourites yet. Click the star on a game's tile, or press F on it, to add one."),
        m_menuPage);
    m_noFavourites->setObjectName(QStringLiteral("noFavourites"));
    m_noFavourites->setWordWrap(true);
    QFont nf = m_noFavourites->font();
    growByPoints(nf, 3.0);
    m_noFavourites->setFont(nf);
    m_noFavourites->setStyleSheet(QStringLiteral("QLabel { color: #f2c14e; padding: 12px 0; }")); // untranslated: style sheet
    m_noFavourites->hide();
    outer->addWidget(m_noFavourites);

    m_grid = new QGridLayout;
    m_grid->setSpacing(14);
    for (int i = 0; i < m_entries.size(); ++i) {
        const Entry& e = m_entries[i];
        auto* tile = new GameTile(e.label, e.blurb, e.paintTile, m_menuPage);
        connect(tile, &QPushButton::clicked, this, [this, i] {
            Sound::instance().play(Sound::kClick);
            openGame(i);
        });
        // Found by name in the tests, which must tell a tile from a filter button.
        tile->setObjectName(QStringLiteral("tile/") + e.name);
        tile->onStar([this, i] { toggleFavourite(i); });
        m_tiles << tile;
    }
    outer->addLayout(m_grid);
    outer->addStretch(1);
    applyFilter();

    // The grid goes in a scroller, and that is what makes the window's promise
    // keepable. The 190px tiles are many rows deep, so an un-scrolled grid
    // sets a floor of about 1170px on EVERY page — a QStackedWidget takes the
    // largest minimum of all its pages, so the tile grid was deciding how short
    // Chess could be made. That floor is taller than a 1080p screen, which is
    // the opposite of "sized to sit beside whatever you are actually working
    // on" (HubWindow::kFitsBesideYourWork). Scrolled, the grid asks for nothing
    // and each game's own minimum is its own.
    auto* menuScroller = new QScrollArea(this);
    menuScroller->setWidget(m_menuPage);
    menuScroller->setWidgetResizable(true);
    menuScroller->setFrameShape(QFrame::NoFrame);
    m_menuHost = menuScroller;
    m_stack->addWidget(menuScroller);
}

void HubWindow::buildToolBar()
{
    m_toolBar = addToolBar(tr("Game"));
    m_toolBar->setMovable(false);
    m_toolBar->setToolButtonStyle(Qt::ToolButtonTextOnly);

    m_backAction = new QAction(tr("← All Games"), this);
    m_backAction->setObjectName(QStringLiteral("backAction"));
    m_backAction->setShortcut(QKeySequence(Qt::Key_Escape));

    connect(m_backAction, &QAction::triggered, this, [this] {
        Sound::instance().play(Sound::kBack);
        showMenu();
    });
    m_toolBar->addAction(m_backAction);

    // One sound switch for the whole collection, so it stays put when a game
    // swaps its own actions in.
    m_soundAction = new QAction(tr("🔊 Sound"), this);
    m_soundAction->setObjectName(QStringLiteral("soundAction"));
    m_soundAction->setCheckable(true);
    m_soundAction->setChecked(true); // matches the construction text; no signal yet
    m_soundAction->setToolTip(tr("Turn game sounds on or off"));

    connect(m_soundAction, &QAction::toggled, this, [this](bool on) {
        Sound::instance().setMuted(!on);
        m_soundAction->setText(on ? tr("🔊 Sound") : tr("🔇 Muted"));
        if (on)
            Sound::instance().play(Sound::kClick);
    });
    // Starts checked (above) and is restored AFTER connecting, so a stored mute
    // emits toggled(false) and the label follows it. That writes the same value
    // back (harmless) and does not click: kClick plays only when on, and an
    // unmuted launch's setChecked(true) is a no-op.
    m_soundAction->setChecked(!Sound::instance().muted());
    m_toolBar->addAction(m_soundAction);

    // The legibility switch, app-wide like the sound one and so visible on the
    // tile grid as well as inside a game.
    //
    // The label names the CURRENT state, never the action — "🔍 Large" while
    // large play is on — matching the sound switch beside it. Both connect
    // BEFORE restoring a stored value, so setChecked() emits toggled and syncs
    // the label; set the state first and a player who had the switch on
    // launches with a checked button reading "🔍 Normal".
    m_legibilityAction = new QAction(tr("🔍 Normal"), this);
    m_legibilityAction->setObjectName(QStringLiteral("legibilityAction"));
    m_legibilityAction->setCheckable(true);
    m_legibilityAction->setToolTip(tr("Larger, higher-contrast play"));

    connect(m_legibilityAction, &QAction::toggled, this, [this](bool on) {
        Legibility::instance().setEnabled(on);
        m_legibilityAction->setText(on ? tr("🔍 Large") : tr("🔍 Normal"));
    });
    m_legibilityAction->setChecked(Legibility::instance().enabled());
    // And the other way round. The switch moves without this button being
    // touched -- --legible sets it before the window exists -- and nothing was
    // listening, so the toolbar read "Normal", unchecked, beside large play
    // plainly on. setEnabled() is a no-op when unchanged, so this cannot loop,
    // and setChecked() emits toggled only on a real change, which is what
    // carries the label across too.
    connect(&Legibility::instance(), &Legibility::changed,
            m_legibilityAction, &QAction::setChecked);
    m_toolBar->addAction(m_legibilityAction);

    // Everything a game contributes is appended AFTER the two switches above,
    // which is what keeps them reachable. A QToolBar too narrow for its
    // contents moves its LAST actions into the overflow chevron, so whatever
    // sits at the far end is what disappears first -- and the legibility
    // switch is the one control that must never be the thing that goes
    // (GHUB-0184). Both switches were previously added after an expanding
    // spacer, which right-aligned them and thereby made them first out:
    // Canasta carries eighteen actions and hid the switch at 1400px.
    //
    // The spacer went with the reordering. Its job was to push the switches
    // right, and once they lead the bar it only supplied a widget wide enough
    // to be evicted itself -- a chevron opening onto nothing.

    // Naming the three decorated actions for a screen reader (GHUB-0070).
    //
    // It has to be done on the WIDGET, not the action: QAction carries no
    // accessible-name API at all, and a tool button's spoken name otherwise
    // falls back to the action's TEXT -- which here is an arrow or an emoji
    // plus the switch's current STATE. A listener already gets the state from
    // the checked state, so spoken those said the state twice and the purpose
    // never. The button exists only once the action has been added, which is
    // why this sits here rather than beside each action.
    const auto nameButton = [this](QAction* action, const QString& name,
                                   const QString& description) {
        if (QWidget* button = m_toolBar->widgetForAction(action)) {
            button->setAccessibleName(name);
            button->setAccessibleDescription(description);
        }
    };
    nameButton(m_backAction, tr("All games"),
               tr("Leave this game and go back to the list of games"));
    nameButton(m_soundAction, tr("Sound"), tr("Turn game sounds on or off"));
    nameButton(m_legibilityAction, tr("Large play"),
               tr("Larger cards and higher-contrast play"));
}

void HubWindow::buildMenus()
{
    // A route between games that does not go through the tile grid (GHUB-0061).
    // Built from m_entries, so a new game joins the menu when it joins the grid.
    // "All Games" is the toolbar's own back action rather than a copy, so it
    // hides on the grid with the button and keeps the one Escape shortcut.
    auto* gamesMenu = menuBar()->addMenu(tr("&Games"));
    gamesMenu->setObjectName(QStringLiteral("gamesMenu"));
    gamesMenu->addAction(m_backAction);
    gamesMenu->addSeparator();
    for (int i = 0; i < m_entries.size(); ++i) {
        const Entry& e = m_entries[i];
        auto* open = gamesMenu->addAction(menuText(e.label));
        open->setObjectName(QStringLiteral("openGame/") + e.name);
        m_menuEntries << open;
        connect(open, &QAction::triggered, this, [this, i] {
            Sound::instance().play(Sound::kClick);
            openGame(i);
        });
    }
    // Inside a game the grid is not shown, so the menu refreshes its own marks.
    connect(gamesMenu, &QMenu::aboutToShow, this, &HubWindow::markGamesInProgress);

    // One place that shows every app-wide setting (GHUB-0068). The toolbar
    // switches stay as the one-click route; this is where all of them can be
    // seen at once, and where a setting with no toolbar home can live.
    auto* settingsMenu = menuBar()->addMenu(tr("&Settings"));
    auto* preferencesAction = new QAction(tr("Preferences…"), this);
    preferencesAction->setObjectName(QStringLiteral("preferencesAction"));
    preferencesAction->setShortcut(QKeySequence::Preferences);
    preferencesAction->setStatusTip(tr("Sound, volume, large play and reminders, for every game"));
    connect(preferencesAction, &QAction::triggered, this, [this] {
        PreferencesDialog dialog(this);
        runGameDialog(dialog);
        pollPreferenceWrites();
        // The dialog sets Sound directly. The toolbar switch follows here; its
        // own toggled handler then writes the matching label. Large play needs
        // no such line -- its switch listens to Legibility::changed.
        m_soundAction->setChecked(!Sound::instance().muted());
    });
    settingsMenu->addAction(preferencesAction);

    // A Help menu rather than one more tile: the grid keeps all of its slots
    // for games, and "about this program" is where a stranger already looks.
    // The ellipsis is the standard promise that pressing it opens something
    // rather than doing something.
    auto* helpMenu = menuBar()->addMenu(tr("&Help"));
    m_rulesAction = new QAction(tr("How to play…"), this);
    m_rulesAction->setObjectName(QStringLiteral("rulesAction"));
    m_rulesAction->setShortcut(QKeySequence::HelpContents);
    m_rulesAction->setStatusTip(tr("The aim, the rules and the controls of the game on screen"));
    m_rulesAction->setEnabled(false); // nothing to explain on the tile grid
    connect(m_rulesAction, &QAction::triggered, this, &HubWindow::showRules);
    helpMenu->addAction(m_rulesAction);
    m_helpMenu = helpMenu;
    m_helpSeparator = helpMenu->addSeparator();
    auto* donateAction = new QAction(tr("Support this project…"), this);
    donateAction->setObjectName(QStringLiteral("donateAction"));
    donateAction->setStatusTip(tr("Ways to support the collection"));
    connect(donateAction, &QAction::triggered, this, [this] {
        DonateDialog dialog(false, this);
        runGameDialog(dialog);
    });
    helpMenu->addAction(donateAction);
}

void HubWindow::buildNotices()
{
    m_status = new QLabel(this);
    statusBar()->addWidget(m_status, 1);

    // Over the board rather than in the status bar, which is not read during
    // play. It passes clicks through, so a player who starts at once is not
    // blocked by it, and it stays long enough to be read slowly.
    m_resumeNotice = new QLabel(m_stack);
    m_resumeNotice->setObjectName(QStringLiteral("resumeNotice"));
    m_resumeNotice->setAttribute(Qt::WA_TransparentForMouseEvents);
    m_resumeNotice->setAlignment(Qt::AlignCenter);
    m_resumeNotice->setStyleSheet(QStringLiteral(
        "QLabel { background: rgba(20, 24, 28, 225); color: #f2c14e;" // untranslated: style sheet
        " border: 2px solid #f2c14e; border-radius: 10px; padding: 10px 22px; }")); // untranslated: style sheet
    m_resumeNotice->hide();
    m_resumeNoticeTimer = new QTimer(this);
    m_resumeNoticeTimer->setObjectName(QStringLiteral("resumeNoticeTimer"));
    m_resumeNoticeTimer->setSingleShot(true);
    m_resumeNoticeTimer->setInterval(6000);
    connect(m_resumeNoticeTimer, &QTimer::timeout, m_resumeNotice, &QWidget::hide);
    // The settings warning, along the bottom. It stays until clicked: the
    // status line it was first put in is overwritten by a running game, and a
    // problem that costs the player their saves must not pass unread.
    m_troubleNotice = new QLabel(m_stack);
    m_troubleNotice->setObjectName(QStringLiteral("settingsTroubleNotice"));
    m_troubleNotice->setWordWrap(true);
    m_troubleNotice->setAlignment(Qt::AlignCenter);
    m_troubleNotice->setCursor(Qt::PointingHandCursor);
    m_troubleNotice->setStyleSheet(QStringLiteral(
        "QLabel { background: rgba(60, 20, 20, 235); color: #ffd9d0;" // untranslated: style sheet
        " border: 2px solid #ff8a70; border-radius: 10px; padding: 10px 22px; }")); // untranslated: style sheet
    m_troubleNotice->installEventFilter(this);
    m_troubleNotice->hide();
    m_stack->installEventFilter(this);
    connect(&Legibility::instance(), &Legibility::changed, this, [this] {
        // Views update their own minima later in this same signal delivery.
        // A screenshot sets its requested size after the switch, before show().
        const QSize before = isVisible() ? (clampedByPage() ? m_chosenSize : size()) : QSize();
        QTimer::singleShot(0, this, [this, before] {
            onlyTheOpenPageSetsTheFloor();
            if (before.isValid())
                keepChosenSize(before);
            if (!m_troubleNotice->isHidden())
                layOutTroubleNotice();
            if (!m_resumeNotice->isHidden())
                layOutResumeNotice();
        });
    });
}

// ---------------------------------------------------------------------------
// Remembering where you were
// ---------------------------------------------------------------------------

namespace {

// One window, one key (GHUB-0060). Up to 1.2 every page kept its own size under
// window/geometry/<page>, and restoring it on every switch made the window
// resize and jump across the screen each time a game was opened. Those
// children of this key are what forgetOldSizes() deletes.
const QString& geometryKey()
{
    static const QString key = QStringLiteral("window/geometry"); // untranslated: settings key
    return key;
}

// The tile grid's old size, which is the one the owner chose to carry across:
// it is the window every launch opened at.
const QString& oldMenuGeometryKey()
{
    static const QString key = QStringLiteral("window/geometry/menu"); // untranslated: settings key
    return key;
}

// Deletes the per-page sizes one by one. QSettings::remove(geometryKey()) would
// take them all in one call -- and the new value with them, since a key and
// its children go together.
void forgetOldSizes(QSettings& s)
{
    s.beginGroup(geometryKey());
    const QStringList old = s.childKeys();
    for (const QString& key : old)
        s.remove(key);
    s.endGroup();
}

// The save key is built from the game's id, Entry::name, and never from the
// label the tile shows. A label is translated, so a key built from one would
// move every player's saved game the day a translation loaded (GHUB-0161
// § 4.3). Changing an id still ORPHANS the save, silently and with no
// migration -- the player just finds a game that has forgotten them -- so
// renaming one is a decision, not a tidy-up. Best scores are unaffected: their
// keys are fixed strings each game chooses.
QString saveKey(const QString& game)
{
    return QStringLiteral("saved/") + game; // untranslated: settings key
}

} // namespace

bool HubWindow::inProgress(const Entry& e) const
{
    // The open game answers for itself: the tick banks it but never clears,
    // so a hand finished a moment ago is still on disk until the game is left.
    if (isOpen(e))
        return !e.view->saveState().isEmpty();
    return QSettings().contains(saveKey(e.name));
}

void HubWindow::markGamesInProgress()
{
    for (int i = 0; i < m_entries.size(); ++i) {
        const Entry& e = m_entries[i];
        const bool on = inProgress(e);
        // Every tile is a GameTile; m_tiles holds the base type only because
        // GameTile is private to this file.
        static_cast<GameTile*>(m_tiles[i])->setBadge(on ? tr("In progress") : QString());
        const QString text = menuText(e.label);
        m_menuEntries[i]->setText(on ? tr("%1 — in progress").arg(text) : text);
    }
}

QString HubWindow::categoryId(Category c)
{
    switch (c) {
    case Category::Board: return QStringLiteral("board"); // untranslated: settings value
    case Category::Cards: return QStringLiteral("cards"); // untranslated: settings value
    case Category::Puzzle: return QStringLiteral("puzzle"); // untranslated: settings value
    case Category::Arcade: return QStringLiteral("arcade"); // untranslated: settings value
    }
    return QString();
}

bool HubWindow::passesFilter(const Entry& e) const
{
    if (m_filter == filterFavourites())
        return m_favourites.contains(e.name);
    return m_filter == filterAll() || m_filter == categoryId(e.category);
}

void HubWindow::applyFilter()
{
    // Every tile leaves the layout and the kept ones go back in their usual
    // order, so a filtered grid has no holes where the others were.
    for (QPushButton* tile : std::as_const(m_tiles))
        m_grid->removeWidget(tile);
    int shown = 0;
    for (int i = 0; i < m_entries.size(); ++i) {
        const Entry& e = m_entries[i];
        auto* tile = static_cast<GameTile*>(m_tiles[i]);
        const bool starred = m_favourites.contains(e.name);
        tile->setFavourite(starred, starred ? tr("Favourite") : QString());
        const bool keep = passesFilter(e);
        tile->setVisible(keep);
        if (keep) {
            m_grid->addWidget(tile, shown / 3, shown % 3);
            ++shown;
        }
    }
    m_noFavourites->setVisible(shown == 0 && m_filter == filterFavourites());
}

void HubWindow::toggleFavourite(int index)
{
    const QString& name = m_entries[index].name;
    if (m_remembering)
        m_favourites = QSettings().value(favouritesKey()).toStringList();
    if (m_favourites.contains(name))
        m_favourites.removeAll(name);
    else
        m_favourites << name;
    Sound::instance().play(Sound::kClick);
    if (m_remembering) {
        QSettings s;
        s.setValue(favouritesKey(), m_favourites);
        checkSettingsWritable(s);
    }
    applyFilter();
}

void HubWindow::showResumeNotice(const QString& text)
{
    m_resumeNotice->setText(text);
    layOutResumeNotice();
    m_resumeNotice->show();
    m_resumeNotice->raise();
    m_resumeNoticeTimer->start();
}

void HubWindow::layOutResumeNotice()
{
    // Sized here rather than once, so it follows the large-play switch.
    QFont f = font();
    f.setBold(true);
    growByPoints(f, Legibility::instance().enabled() ? 9.0 : 5.0);
    m_resumeNotice->setFont(f);
    m_resumeNotice->setWordWrap(false);
    const int width = qMin(m_resumeNotice->sizeHint().width(), qMax(1, m_stack->width() - 48));
    m_resumeNotice->setWordWrap(true);
    m_resumeNotice->resize(width, m_resumeNotice->heightForWidth(width));
    m_resumeNotice->move((m_stack->width() - width) / 2, 24);
}

void HubWindow::layOutTroubleNotice()
{
    QFont f = font();
    f.setBold(true);
    growByPoints(f, Legibility::instance().enabled() ? 6.0 : 3.0);
    m_troubleNotice->setFont(f);
    const int width = qMax(200, qMin(900, m_stack->width() - 48));
    m_troubleNotice->setFixedWidth(width);
    m_troubleNotice->setFixedHeight(m_troubleNotice->heightForWidth(width));
    m_troubleNotice->move((m_stack->width() - width) / 2,
                          m_stack->height() - m_troubleNotice->height() - 24);
    m_troubleNotice->raise();
}

bool HubWindow::eventFilter(QObject* watched, QEvent* event)
{
    if (watched == m_troubleNotice && event->type() == QEvent::MouseButtonPress) {
        m_troubleNotice->hide();
        qApp->removeEventFilter(this);
        return true;
    }
    // Any key but Escape, which still means All Games, puts the banner away and
    // does nothing else. A bare modifier is the start of a shortcut, not a key.
    if (event->type() == QEvent::KeyPress && !m_troubleNotice->isHidden()) {
        auto* widget = qobject_cast<QWidget*>(watched);
        const int key = static_cast<QKeyEvent*>(event)->key();
        const bool modifier = key == Qt::Key_Shift || key == Qt::Key_Control || key == Qt::Key_Alt
            || key == Qt::Key_Meta || key == Qt::Key_AltGr;
        if (widget != nullptr && widget->window() == this && key != Qt::Key_Escape && !modifier) {
            m_troubleNotice->hide();
            qApp->removeEventFilter(this);
            return true;
        }
    }
    if (watched == m_stack && event->type() == QEvent::Resize) {
        if (!m_troubleNotice->isHidden())
            layOutTroubleNotice();
        if (!m_resumeNotice->isHidden())
            layOutResumeNotice();
    }
    return QMainWindow::eventFilter(watched, event);
}

GameView* HubWindow::currentView() const
{
    for (const Entry& e : m_entries)
        if (isOpen(e))
            return e.view;
    return nullptr;
}

void HubWindow::rememberPage()
{
    // Nothing to remember until a page has actually been on screen: the first
    // call comes from the constructor, before the window has a size worth
    // keeping, and it would overwrite the one being restored.
    if (!m_geometryReady || !m_remembering)
        return;

    // saveGeometry() carries the position, the size and whether the window was
    // maximised, which is why it is used rather than pos() and size().
    QSettings s;
    bool wrote = false;
    if (!m_oldSizesForgotten) {
        forgetOldSizes(s);
        m_oldSizesForgotten = true;
        wrote = true;
    }
    wrote = writeWindowGeometry(s) || wrote;
    if (wrote)
        checkSettingsWritable(s);

    for (const Entry& e : m_entries)
        if (isOpen(e))
            storeSave(e);
}

void HubWindow::checkSettingsWritable(QSettings& s)
{
    // setValue() returns void and the flush happens when the QSettings goes out
    // of scope, so a full disk or a read-only ~/.config loses every saved game
    // and every remembered size without a word -- against the README's promise
    // that closing mid-game brings it back. status() is the only place the
    // failure is reported, and nothing was reading it.
    s.sync();
    if (s.status() == QSettings::NoError)
        return;

    // A failed write never landed, so forget what this process believes is on
    // disk. Otherwise writeIfChanged skips that value for ever after, and a
    // store that becomes writable again is never caught up.
    m_written.clear();
    reportSettingsTrouble();
}

void HubWindow::reportSettingsTrouble()
{
    if (m_settingsTroubleReported)
        return;

    // Said once, on the play surface where it is read, and left up until the
    // player clicks it away: the status bar is rewritten by a running game at
    // once (GHUB-0289). By the close path the window is going away and there
    // is nowhere left to say it.
    m_settingsTroubleReported = true;
    const QString warning =
        tr("Settings cannot be saved — games, best scores and window sizes will not be remembered.");
    m_status->setText(warning);
    m_troubleNotice->setText(tr("%1\nClick here, or press any key but Escape, to hide this message.").arg(warning));
    m_troubleNotice->show();
    layOutTroubleNotice();
    // Keys go to the open game, not the banner, so watch them app-wide
    // while it is up (review finding 40).
    qApp->installEventFilter(this);
}

bool HubWindow::writeIfChanged(QSettings& s, const QString& key, const QByteArray& value)
{
    const auto seen = m_written.constFind(key);
    if (seen != m_written.constEnd() && *seen == value)
        return false;
    // An empty value means the game has nothing worth coming back to -- a
    // finished hand, or a game that does not offer saving at all. Clearing
    // rather than keeping stops a stale position outliving the game it came
    // from.
    if (value.isEmpty())
        s.remove(key);
    else
        s.setValue(key, value);
    m_written.insert(key, value);
    return true;
}

void HubWindow::pollPreferenceWrites()
{
    // The tile grid has no autosave tick, so poll after a player action there too.
    if (PreferenceWrite::takeFailed())
        reportSettingsTrouble();
}

void HubWindow::autosaveTick()
{
    pollPreferenceWrites();
    // A best score the store refused (GHUB-0401): Scores cannot show anything
    // itself, so the hub says it here, on the play surface.
    if (Scores::instance().takeWriteFailed())
        reportSettingsTrouble();
    if (!m_geometryReady || !m_remembering)
        return;

    QSettings s;
    bool wrote = writeWindowGeometry(s);
    for (const Entry& e : m_entries) {
        if (!isOpen(e))
            continue;
        // Never CLEAR from the tick, only write. By the time an exit path runs
        // the game is settled, but mid-play it can be momentarily empty -- a
        // deal still arriving, a hand just finished and not yet re-dealt --
        // and clearing there would throw away a position still being played.
        const QByteArray state = e.view->saveState();
        if (!state.isEmpty())
            wrote = writeIfChanged(s, saveKey(e.name), state) || wrote;
    }
    if (wrote)
        checkSettingsWritable(s);
}

void HubWindow::onlyTheOpenPageSetsTheFloor()
{
    // A QStackedWidget's minimum is the largest minimum of every page it has
    // BUILT, and every game sets its own with setMinimumSize(minimumSizeHint()).
    // So once Canasta existed no other game's window could be made as small
    // again -- Qt clamped the restored size up, and the next rememberPage wrote
    // the clamped value over the stored one. Permanent, and dependent on which
    // games happened to be opened that session. Measured before the fix: Chess
    // asked 360x444 on its own and 720x644 once Canasta had been opened.
    //
    // The floor is handed back from the page's own minimumSizeHint(), which is
    // the exact expression every view uses on itself, rather than remembered
    // here -- so a game whose hint moves (Canasta's does, with the legibility
    // switch) gets its current answer rather than a stale copy.
    // Both halves are needed and neither is enough alone. Qt works a page's
    // contribution out from its size policy AND its explicit minimum: a policy
    // of Ignored drops the minimumSizeHint from the sum, but an explicit
    // minimum is then written straight back over the top of that, so zeroing
    // one while leaving the other moves nothing at all. Measured that way
    // first, and the figures did not budge.
    QWidget* const shown = m_stack->currentWidget();
    for (int i = 0; i < m_stack->count(); ++i) {
        QWidget* page = m_stack->widget(i);
        // Remembered rather than assumed: the tile grid is a QScrollArea and
        // does not carry a plain widget's default policy, so putting one back
        // would quietly change how the menu page stretches.
        if (!m_pagePolicy.contains(page))
            m_pagePolicy.insert(page, page->sizePolicy());

        if (page == shown) {
            page->setSizePolicy(m_pagePolicy.value(page));
            page->setMinimumSize(page->minimumSizeHint());
        } else {
            page->setSizePolicy(QSizePolicy::Ignored, QSizePolicy::Ignored);
            page->setMinimumSize(0, 0);
        }
    }

    // Lowering the floors is not enough on its own. The window's own minimum is
    // computed from the central widget THROUGH the stack, and that chain is
    // recalculated lazily -- so the resize keepChosenSize is about to do would
    // be clamped straight back up by the stale figure. Same walk
    // CanastaView::applyLegibility makes, for the same reason.
    m_stack->updateGeometry();
    for (QWidget* w = m_stack; w != nullptr; w = w->parentWidget()) {
        if (QLayout* l = w->layout())
            l->activate();
        if (w->isWindow())
            break;
    }
}

namespace {
const QString positionKey = QStringLiteral("window/clampedPosition"); // untranslated: settings key
const QString maximisedKey = QStringLiteral("window/clampedMaximised"); // untranslated: settings key
}

bool HubWindow::writeWindowGeometry(QSettings& s)
{
    // A size the open page forced is not one to keep: stored, it would become
    // every game's size from then on. Only where the window sits is kept then.
    if (clampedByPage()) {
        const QPoint place = isMaximized() ? normalGeometry().topLeft() : pos();
        if (s.value(positionKey) == place && s.value(maximisedKey) == isMaximized())
            return false;
        s.setValue(positionKey, place);
        s.setValue(maximisedKey, isMaximized());
        return true;
    }

    const bool wrote = writeIfChanged(s, geometryKey(), saveGeometry());
    if (!s.contains(maximisedKey))
        return wrote;
    s.remove(positionKey);
    s.remove(maximisedKey);
    return true;
}

void HubWindow::restoreGeometryOnce()
{
    if (m_geometryReady)
        return;
    m_geometryReady = true;

    // restoreGeometry() answers false on a blob it cannot read -- one written
    // by another Qt, or a truncated one. Dropping that answer let a corrupt key
    // count as "restored", so the fallback below was skipped and the window
    // opened with no sizing at all. A player upgrading from 1.2 has no
    // window/geometry yet, and gets the tile grid's old size instead.
    const QSettings s;
    QVariant saved = s.value(geometryKey());
    if (!saved.isValid())
        saved = s.value(oldMenuGeometryKey());
    const bool restored = saved.isValid() && restoreGeometry(saved.toByteArray());
    if (!restored)
        resize(880, 680); // first run, or nothing readable remembered
    if (s.contains(maximisedKey)) {
        setWindowState(windowState() & ~Qt::WindowMaximized);
        move(s.value(positionKey).toPoint());
        if (s.value(maximisedKey).toBool())
            setWindowState(windowState() | Qt::WindowMaximized);
    }
}

bool HubWindow::clampedByPage() const
{
    const QSize normal = isMaximized() || isFullScreen() ? normalGeometry().size() : size();
    return m_chosenSize.isValid() && normal == m_clampedTo;
}

void HubWindow::keepChosenSize(const QSize& before)
{
    if (!m_geometryReady || isMaximized() || isFullScreen())
        return;

    // Canasta's minimum is far larger than Chess's, and Qt clamps the window up
    // to whatever the open page asks for. With one size for the whole app that
    // clamp would become the size of every game once it was stored -- the trap
    // CanastaView::applyLegibility already solves for its own switch, solved
    // the same way: hold the size from before the clamp, and put it back as
    // soon as the page that forced it has gone. A window the player has resized
    // since is no longer the clamped one, and what they chose stands.
    const QSize chosen = clampedByPage() ? m_chosenSize : before;
    if (size() != chosen)
        resize(chosen); // clamped up again if this page needs more
    if (size() != chosen) {
        m_chosenSize = chosen;
        m_clampedTo = size();
    } else {
        m_chosenSize = QSize();
    }
}

void HubWindow::storeSave(const Entry& e)
{
    if (e.view == nullptr || !m_remembering)
        return;
    QSettings s;
    if (writeIfChanged(s, saveKey(e.name), e.view->saveState()))
        checkSettingsWritable(s);
}

void HubWindow::closeEvent(QCloseEvent* event)
{
    m_autosave->stop();
    rememberPage();
    // Every other page change deactivates the view it is leaving and this one
    // did not, so a game with a clock went on running between here and
    // destruction. For Pinball that is a ball that can still drain -- and
    // record a score -- after the player has closed the window. Same order as
    // showMenu() and openGame(): remember first, then stop it.
    if (GameView* leaving = currentView())
        leaving->deactivate();

    // Every game that has been opened this session, not just the one on screen.
    for (const Entry& e : m_entries)
        storeSave(e);
    QMainWindow::closeEvent(event);
}

void HubWindow::showMenu()
{
    const QSize before = size();
    rememberPage();
    if (GameView* leaving = currentView())
        leaving->deactivate();
    setGameActions(nullptr);
    m_backAction->setVisible(false);
    m_autosave->stop(); // nothing to bank on the tile grid
    m_stack->setCurrentWidget(m_menuHost);
    m_page.clear();
    m_resumeNotice->hide();
    markGamesInProgress();
    onlyTheOpenPageSetsTheFloor();
    setWindowTitle(hubTitle());
    m_status->setText(tr("%n games. Pick one.", nullptr, int(m_entries.size())));
    keepChosenSize(before);
    restoreGeometryOnce();
    m_troubleNotice->raise();
}

void HubWindow::openGame(int index)
{
    Entry& e = m_entries[index];
    // Taken before anything moves: building a new page can raise the floor.
    const QSize before = size();
    rememberPage();
    if (GameView* leaving = currentView(); leaving != nullptr && leaving != e.view)
        leaving->deactivate();

    bool resumed = false;
    QString refused;
    if (!e.view) {
        e.view = e.create();
        // Only the page on screen writes to the status bar. Connecting every
        // game to it let a background game's clock overwrite the line
        // belonging to the game being played.
        GameView* view = e.view;
        // Against the stack rather than currentView(), which walks every entry
        // comparing page names. Pinball emits this once a frame, and the page a
        // view sits on IS the view, so the pointer comparison answers exactly
        // the same question without the scan.
        connect(view, &GameView::statusChanged, this, [this, view](const QString& text) {
            if (view == m_stack->currentWidget())
                m_status->setText(text);
        });
        e.pageIndex = m_stack->addWidget(e.view);

        // Pick the game up where it was left, if it kept anything. Done here
        // rather than in the game's constructor so a game that cannot read an
        // older save simply keeps the fresh one it just dealt.
        const QByteArray state = QSettings().value(saveKey(e.name)).toByteArray();
        if (!state.isEmpty()) {
            resumed = e.view->restoreState(state);
            if (!resumed)
                refused = e.view->refusedSaveText();
        }
        // Opening is not a move, so it writes nothing (GHUB-0285, GHUB-0288):
        // recorded as already written, the position is skipped by
        // writeIfChanged until the player changes it. Otherwise the first tick
        // writes over a newer save from a second copy -- a fresh deal's too,
        // or a save this build refused. The view's own bytes, as a game that
        // re-serialises differently would otherwise be written anyway.
        m_written.insert(saveKey(e.name), e.view->saveState());
    }

    setGameActions(e.view);
    m_backAction->setVisible(true);
    m_stack->setCurrentIndex(e.pageIndex);
    m_page = e.name;
    onlyTheOpenPageSetsTheFloor();
    setWindowTitle(hubTitle(e.label));
    keepChosenSize(before);
    e.view->activate();
    e.view->setFocus();
    m_autosave->start();
    m_resumeNotice->hide();
    if (resumed) {
        m_status->setText(tr("Carried on from where you left off."));
        showResumeNotice(tr("Carried on from where you left off."));
    } else if (!refused.isEmpty()) {
        m_status->setText(refused);
        showResumeNotice(refused);
    }
    m_troubleNotice->raise();
}

void HubWindow::addHelpAction(QAction* action)
{
    m_helpMenu->insertAction(m_helpSeparator, action);
}

QStringList HubWindow::gameNames() const
{
    QStringList names;
    for (const Entry& e : m_entries)
        names << e.name;
    return names;
}

bool HubWindow::openGameNamed(const QString& name)
{
    for (int i = 0; i < m_entries.size(); ++i) {
        if (m_entries[i].name.compare(name, Qt::CaseInsensitive) == 0) {
            openGame(i);
            return true;
        }
    }
    return false;
}

void HubWindow::runGameDialog(QDialog& dialog)
{
    GameView* view = nullptr;
    for (const Entry& entry : std::as_const(m_entries)) {
        if (entry.category == Category::Arcade && isOpen(entry)) {
            view = entry.view;
            break;
        }
    }
    if (auto* snake = qobject_cast<SnakeView*>(view))
        snake->pauseForDialog();
    if (view != nullptr)
        view->deactivate();
    dialog.exec();
    if (view != nullptr && view == currentView())
        view->activate();
}

void HubWindow::showRules()
{
    GameView* view = currentView();
    if (view == nullptr)
        return;
    const QString rules = view->rulesText();
    if (rules.isEmpty())
        return;

    QString label = m_page;
    for (const Entry& e : std::as_const(m_entries))
        if (e.name == m_page)
            label = e.label;

    QDialog dialog(this);
    dialog.setObjectName(QStringLiteral("rulesDialog"));
    dialog.setWindowTitle(tr("How to play %1").arg(label));
    // Large play makes the words larger here too: this is reading, and the
    // owner reads slowly.
    growForLargePlay(&dialog);
    auto* layout = new QVBoxLayout(&dialog);
    auto* text = new QTextBrowser(&dialog);
    text->setObjectName(QStringLiteral("rulesText"));
    text->setOpenExternalLinks(false);
    text->setHtml(rules);
    layout->addWidget(text);
    auto* buttons = new QDialogButtonBox(QDialogButtonBox::Close, &dialog);
    connect(buttons, &QDialogButtonBox::rejected, &dialog, &QDialog::reject);
    layout->addWidget(buttons);
    dialog.resize(Legibility::instance().enabled() ? QSize(680, 720) : QSize(560, 620));
    runGameDialog(dialog);
}

void HubWindow::setGameActions(GameView* view)
{
    for (QAction* a : m_gameActions)
        m_toolBar->removeAction(a);
    m_gameActions.clear();
    m_rulesAction->setEnabled(view != nullptr && !view->rulesText().isEmpty());

    if (!view)
        return;

    m_gameActions = view->gameActions();
    for (QAction* a : m_gameActions)
        m_toolBar->addAction(a);
}
