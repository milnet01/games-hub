#include "donate.h"
#include "donatedialog.h"
#include "dealseed.h"
#include "glyphcache.h"
#include "gameview.h"
#include "hubwindow.h"
#include "legibility.h"

#include <QApplication>
#include <QCommandLineParser>
#include <QIcon>
#include <QPixmap>
#include <QTimer>

#include <cstdio>
#include <memory>
#include <string_view>

#ifdef GAMESHUB_UPDATER
#include "update/updatekey.h"
#include "update/updater.h"
#endif

namespace {

// "1400x620" to a size, and anything else to an invalid one. Deliberately
// strict: a size that was meant and misread is worse than one refused, because
// the picture still gets written and still looks plausible.
QSize parseSize(const QString& text)
{
    const qsizetype cross = text.indexOf(QLatin1Char('x'), 0, Qt::CaseInsensitive);
    if (cross <= 0)
        return {};
    bool wideOk = false;
    bool tallOk = false;
    const int wide = text.left(cross).toInt(&wideOk);
    const int tall = text.mid(cross + 1).toInt(&tallOk);
    // Bounded as well as positive. --size 999999x999999 parsed cleanly and then
    // asked for a pixmap of about four terabytes; what comes back is an
    // allocation failure rather than the refusal the strictness above promises.
    // 8192 is past any screen this would be photographed for.
    constexpr int kMaxSide = 8192;
    if (!wideOk || !tallOk || wide <= 0 || tall <= 0 || wide > kMaxSide || tall > kMaxSide)
        return {};
    return { wide, tall };
}

// Renders one game to a file and returns a process exit status. Offscreen is
// the caller's business (QT_QPA_PLATFORM=offscreen), which is what lets this
// run over SSH, on a machine with no compositor, or on a CI runner.
// Errors go to stderr directly rather than through qWarning, for the reason
// --version goes through argv: this is a command-line tool answering a command
// line, and Qt's logging can be turned off by an environment variable nobody
// here set deliberately. A failure that exits 2 in silence is worse than none.
int takeShot(HubWindow& window, const QString& path, const QString& size, bool legible,
             bool gameNamed, bool gameFound, int turns)
{
    // A shot of the wrong thing is the failure mode this whole flag exists to
    // avoid: the picture still gets written, and still looks like an answer.
    // Playing on falls back to the tile grid on purpose; photographing does not.
    if (gameNamed && !gameFound) {
        (void)std::fprintf(stderr, "No such game, so there is nothing to photograph.\n");
        return 2;
    }

    // Restored before returning: a screenshot is a question about the app, and
    // answering it should not change what the player chose.
    const bool wasLegible = Legibility::instance().enabled();
    if (legible)
        Legibility::instance().setEnabledForSession(true);

    const QSize wanted = size.isEmpty() ? window.sizeHint() : parseSize(size);
    if (!wanted.isValid()) {
        (void)std::fprintf(stderr, "--size wants WxH up to 8192 a side, for example 1400x620."
                             " Got \"%s\".\n",
                     qPrintable(size));
        Legibility::instance().setEnabledForSession(wasLegible);
        return 2;
    }

    // Before the window is shown, so the layout is built once, around the
    // position that will actually be photographed.
    if (turns > 0) {
        GameView* view = window.findChild<GameView*>();
        if (view == nullptr || !view->advanceForShot(turns)) {
            // Named by the mechanism, not by the game: every game here has
            // turns, and what decides this is whether it overrides
            // GameView::advanceForShot. "Cannot play itself" reads as a claim
            // about Hearts or Chess and sends the reader hunting for a bug.
            (void)std::fprintf(stderr,
                         "That game does not support --turns: it has no "
                         "advanceForShot override.\n");
            Legibility::instance().setEnabledForSession(wasLegible);
            return 2;
        }
    }

    window.resize(wanted);
    window.show();
    // Twice, and not for luck: the first pass builds and activates the layouts
    // a game was constructed into, and the geometry a view paints from is only
    // right once that has happened.
    for (int i = 0; i < 2; ++i)
        QApplication::processEvents();

    const QPixmap shot = window.grab();
    const bool saved = shot.save(path);
    Legibility::instance().setEnabledForSession(wasLegible);

    if (!saved) {
        (void)std::fprintf(stderr, "Could not write \"%s\".\n", qPrintable(path));
        return 1;
    }
    std::printf("%s %dx%d%s%s\n", qPrintable(path), shot.width(), shot.height(),
                legible ? " (large play)" : "",
                turns > 0 ? qPrintable(QStringLiteral(" (%1 turns played)").arg(turns))
                          : "");
    return 0;
}

} // namespace

int main(int argc, char* argv[])
{
    // --version is answered here, before Qt starts, and the reason is Windows.
    // qt_add_executable sets WIN32_EXECUTABLE, so the release build is a
    // GUI-subsystem binary; QCommandLineParser would put the version in a
    // message box there rather than on stdout, and a packaging check that
    // asks the artifact its version would hang waiting for a dialog. Going
    // through argv also means --version needs no display and no platform
    // plugin on any system, which is what makes it usable as a smoke test.
    for (int i = 1; i < argc; ++i) {
        const std::string_view arg(argv[i]);
        if (arg == "--version"    // untranslated: a command-line flag
            || arg == "-v") {     // untranslated: a command-line flag
            std::printf("Games %s\n", GAMESHUB_VERSION);
            return 0;
        }
    }

    keepLargeGlyphs();
    QApplication app(argc, argv);
    // QSettings derives its file from these, so best scores land in a stable
    // place across launches.
    app.setOrganizationName(QStringLiteral("GamesHub"));
    app.setApplicationName(QStringLiteral("Games"));
    app.setApplicationDisplayName(QStringLiteral("Games"));
    app.setApplicationVersion(QStringLiteral(GAMESHUB_VERSION));

    // Ties the running window to the .desktop file, so a panel launcher shows
    // this window's icon instead of a generic placeholder. On Wayland this is
    // what sets the app id. CMake sets the name: "gameshub", or the app ID in
    // a distribution package, whose desktop entry and icon carry that name.
    QGuiApplication::setDesktopFileName(QStringLiteral(GAMESHUB_DESKTOP_ID));
    app.setWindowIcon(QIcon::fromTheme(QStringLiteral(GAMESHUB_DESKTOP_ID)));

    // The hub sizes itself: each page's size and position are remembered, and
    // a first run with nothing remembered gets a sensible default.
    HubWindow window;

    // `--game hearts` opens straight into one game, so a launcher or shortcut
    // can point at a single title rather than the menu.
    //
    // None of the text below is translated (GHUB-0161 § 4.2): the flags are a
    // breaking surface, and --help is printed to a terminal.
    QCommandLineParser parser;
    parser.setApplicationDescription(
        QStringLiteral("A small collection of desktop games.")); // untranslated: --help text
    parser.addHelpOption();
    parser.addVersionOption();
    const QCommandLineOption gameOption(
        { QStringLiteral("g"),              // untranslated: a command-line flag
          QStringLiteral("game") },         // untranslated: a command-line flag
        QStringLiteral("Open a game directly: %1.") // untranslated: --help text
            .arg(window.gameNames().join(QStringLiteral(", "))),
        QStringLiteral("name"));            // untranslated: --help text
    parser.addOption(gameOption);

    // Nothing else here can see a game. Twelve legibility passes shipped and
    // were checked by the owner's eye, because a layout question otherwise has
    // to be answered as arithmetic about rectangles — which is how a caption
    // came to be printed on top of the card you had just played (GHUB-0084).
    const QCommandLineOption shotOption(
        QStringLiteral("shot"),             // untranslated: a command-line flag
        QStringLiteral("Write a picture of the game to <file> and exit, without playing it."), // untranslated: --help text
        QStringLiteral("file"));            // untranslated: --help text
    const QCommandLineOption sizeOption(
        QStringLiteral("size"),             // untranslated: a command-line flag
        QStringLiteral("Window size for --shot, as WxH. Defaults to the size the app would open at."), // untranslated: --help text
        QStringLiteral("WxH"));             // untranslated: --help text
    const QCommandLineOption legibleOption(
        QStringLiteral("legible"),          // untranslated: a command-line flag
        QStringLiteral("Turn large play on for --shot only, leaving the stored setting alone.")); // untranslated: --help text
    const QCommandLineOption turnsOption(
        QStringLiteral("turns"),            // untranslated: a command-line flag
        QStringLiteral("Let the computers play this many turns before --shot takes the picture."), // untranslated: --help text
        QStringLiteral("n"));               // untranslated: --help text
    const QCommandLineOption seedOption(
        QStringLiteral("seed"),             // untranslated: a command-line flag
        QStringLiteral("Pin the shuffle so two runs deal the same cards."), // untranslated: --help text
        QStringLiteral("n"));               // untranslated: --help text
    parser.addOption(shotOption);
    parser.addOption(sizeOption);
    parser.addOption(legibleOption);
    parser.addOption(turnsOption);
    parser.addOption(seedOption);

    // parse() rather than process(), and the reason is the one --version is
    // answered from argv above: qt_add_executable sets WIN32_EXECUTABLE, so
    // process() reports a bad option and prints --help through a MESSAGE BOX on
    // Windows. `gameshub.exe --gaem spider` opened a modal dialog and waited
    // where it should have printed a line and exited 1 -- and on a runner
    // nobody dismisses it. Writing to stdout on a GUI-subsystem binary reaches
    // nobody when there is no console attached, but it never blocks.
    if (!parser.parse(QCoreApplication::arguments())) {
        (void)std::fprintf(stderr, "%s\n", qPrintable(parser.errorText()));
        (void)std::fprintf(stderr, "Try --help.\n");
        return 1;
    }
    if (parser.isSet(QStringLiteral("help"))) { // untranslated: a command-line flag
        std::printf("%s", qPrintable(parser.helpText()));
        return 0;
    }
    // No --version branch: the argv scan at the top of main() answers it before
    // Qt exists and returns, so one here could never be reached. The option is
    // still registered so that it appears in the help text above.

    // Before any game is constructed: the seeds are member initialisers, so a
    // game already built has taken its own and this would come too late.
    if (parser.isSet(seedOption)) {
        bool ok = false;
        const uint seed = parser.value(seedOption).toUInt(&ok);
        if (!ok) {
            (void)std::fprintf(stderr, "--seed wants a whole number. Got \"%s\".\n",
                         qPrintable(parser.value(seedOption)));
            return 1;
        }
        pinDealSeed(seed);
    }

    // Bounded as well as positive, for the reason --size is: a turn count in the
    // millions is a hang rather than a picture, and it would look like one.
    int turns = 0;
    if (parser.isSet(turnsOption)) {
        bool ok = false;
        turns = parser.value(turnsOption).toInt(&ok);
        if (!ok || turns < 1 || turns > 10000) {
            (void)std::fprintf(stderr, "--turns wants a whole number from 1 to 10000. Got \"%s\".\n",
                         qPrintable(parser.value(turnsOption)));
            return 1;
        }
    }

    const bool photographing = parser.isSet(shotOption);
    if (turns > 0 && !photographing) {
        (void)std::fprintf(stderr, "--turns only means anything with --shot.\n");
        return 1;
    }
    // Before the game is opened, because opening one goes through
    // rememberPage(): a shot -- even one that is about to be REFUSED for naming
    // a game that does not exist -- used to write window/geometry over what the
    // player had left. This is what CLAUDE.md's shot recipe needed a scratch
    // XDG_CONFIG_HOME for.
    if (photographing)
        window.setRemembering(false);

    const bool named = parser.isSet(gameOption);
    const bool found = named && window.openGameNamed(parser.value(gameOption));
    if (named && !found) {
        qWarning("No game called \"%s\". Known games: %s",
                 qPrintable(parser.value(gameOption)),
                 qPrintable(window.gameNames().join(QStringLiteral(", "))));
    }

    // Before the launch is counted, for the reason --help and --version are:
    // taking a picture is not playing, and it should not walk anybody towards
    // a prompt they did not earn.
    if (photographing) {
        return takeShot(window, parser.value(shotOption), parser.value(sizeOption),
                        parser.isSet(legibleOption), named, found, turns);
    }

    // Counted here rather than before the parser, so `--help` and `--version`
    // are not launches: neither one plays anything, and both would otherwise
    // walk the counter towards a prompt nobody earned.
    const bool owesDonatePrompt = donate::recordLaunchAndAsk();

    window.show();

#ifdef GAMESHUB_UPDATER
    // GHUB-0043. Started here and nowhere else: after the command line, never
    // under --shot (which has returned above), and only for an install that
    // may update -- the AppImage, or the Windows zip -- with a key compiled in.
    // Everything else gets no updater, so it makes no request and shows no
    // menu entry or setting.
#if defined(Q_OS_LINUX)
    constexpr auto platform = update::Platform::Linux;
#elif defined(Q_OS_WIN)
    constexpr auto platform = update::Platform::Windows;
#else
    constexpr auto platform = update::Platform::Other;
#endif
    const QString appImage = qEnvironmentVariable("APPIMAGE"); // untranslated: an environment variable
    const update::Install install
        = update::detectInstall(platform, appImage, qEnvironmentVariable("APPDIR"), // untranslated: an environment variable
                                QCoreApplication::applicationFilePath(),
                                update::kUpdatePublicKey);
    std::unique_ptr<update::Network> network;
    std::unique_ptr<update::Updater> updater;
    if (install != update::Install::Inert) {
        network = update::makeNetwork(&app);
        updater = std::make_unique<update::Updater>(install, appImage, update::kUpdatePublicKey,
                                                    *network, &window);
        window.addHelpAction(updater->checkAction());
        updater->start();
    }
#endif

    // Never over a game in progress. `--game` goes straight into play, and a
    // prompt landing on someone's turn is a different thing from one at the
    // tile grid. Deferred to the event loop so the window is up and painted
    // first — a dialog over a blank frame reads as a startup error.
    // `found`, not `named`: a name nothing matches leaves the hub on the tile
    // grid, which is the case this defers to rather than the one it avoids.
    // With an updater, it waits until the first-run question and any check
    // it led to are over, so the two never stack (GHUB-0279).
    if (owesDonatePrompt && !found) {
        const auto ask = [&window] {
            DonateDialog dialog(true, &window);
            dialog.exec();
        };
#ifdef GAMESHUB_UPDATER
        if (updater)
            QObject::connect(updater.get(), &update::Updater::settled, &window, ask,
                             Qt::QueuedConnection);
        else
#endif
            QTimer::singleShot(0, &window, ask);
    }

    return app.exec();
}
