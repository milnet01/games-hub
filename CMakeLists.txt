cmake_minimum_required(VERSION 3.20)
project(gameshub VERSION 1.4.0 LANGUAGES CXX)

set(CMAKE_CXX_STANDARD 20)
set(CMAKE_CXX_STANDARD_REQUIRED ON)
set(CMAKE_CXX_EXTENSIONS OFF)
set(CMAKE_EXPORT_COMPILE_COMMANDS ON)
# AUTORCC compiles sounds.qrc into whichever target lists it as a source.
set(CMAKE_AUTORCC ON)

# Build accelerators, used when the machine has them and silently skipped when
# it does not -- so a CI runner, a Windows box and a fresh clone all configure
# exactly as before. Neither changes a byte of output: ccache replays a
# compilation it has already done, and mold emits the same program GNU ld does.
#
# ccache now earns its keep on rebuilds: a clean build, a branch switch or a
# second checkout replays every compilation it has already done.
#
# Turn either off with -DGAMESHUB_FAST_BUILD=OFF, which is the switch to reach
# for when a build behaves oddly and you want the plainest possible toolchain.
option(GAMESHUB_FAST_BUILD "Use ccache and mold when they are installed" ON)
if(GAMESHUB_FAST_BUILD)
    find_program(GAMESHUB_CCACHE ccache)
    if(GAMESHUB_CCACHE AND NOT CMAKE_CXX_COMPILER_LAUNCHER)
        set(CMAKE_CXX_COMPILER_LAUNCHER "${GAMESHUB_CCACHE}")
        message(STATUS "gameshub: compiling through ccache (${GAMESHUB_CCACHE})")
    endif()

    # -fuse-ld= rather than CMAKE_LINKER_TYPE, which arrived in CMake 3.29 and
    # this project asks for 3.20. GCC and Clang only: MSVC has no such flag and
    # would fail obscurely rather than ignoring it.
    if(NOT MSVC)
        find_program(GAMESHUB_MOLD mold)
        if(GAMESHUB_MOLD)
            add_link_options(-fuse-ld=mold)
            message(STATUS "gameshub: linking with mold (${GAMESHUB_MOLD})")
        endif()
    endif()
endif()

# GHUB-0052. The saved-game fuzzer proves very little without these: an
# out-of-bounds read that happens to land in owned memory returns a wrong
# answer quietly and the harness scores it a pass, where ASan aborts on the
# spot. Off by default because it makes the binary several times slower and is
# not what a player runs; a separate build directory is the intended use.
#
#   cmake -S . -B build-asan -G Ninja -DCMAKE_BUILD_TYPE=Debug \
#         -DGAMESHUB_SANITIZE=ON
#   cmake --build build-asan
#   QT_QPA_PLATFORM=offscreen ./build-asan/gameshub_uitest --fuzz 2000
#
# MSVC has no UBSan and its ASan does not accept these flags, so this is a
# GCC/Clang option and says so rather than failing obscurely on Windows.
option(GAMESHUB_SANITIZE "Build with AddressSanitizer and UndefinedBehaviorSanitizer" OFF)
if(GAMESHUB_SANITIZE)
    if(MSVC)
        message(FATAL_ERROR "GAMESHUB_SANITIZE is a GCC/Clang option; MSVC ships no UBSan.")
    endif()
    add_compile_options(-fsanitize=address,undefined -fno-omit-frame-pointer -g)
    add_link_options(-fsanitize=address,undefined)
endif()

# The compiler is the cheapest bug detector there is, and this build asked it
# for nothing at all until GHUB-0053. Warnings are on for every build; -Werror
# is opt-in and CI is what sets it, so a local build stays workable while the
# gate stays honest. Turning it on found three real things and no noise:
# a dead chess helper and two Wall aggregates that left a member unwritten.
option(GAMESHUB_WERROR "Treat compiler warnings as errors (CI sets this)" OFF)
if(MSVC)
    add_compile_options(/W4)
    if(GAMESHUB_WERROR)
        add_compile_options(/WX)
    endif()
else()
    add_compile_options(-Wall -Wextra)
    if(GAMESHUB_WERROR)
        add_compile_options(-Werror)
    endif()
endif()

# Hardening, and it is the second half of GHUB-0053 rather than the valuable
# one. None of this fixes a bug: it decides whether a bug that does exist
# becomes a crash rather than something worse, in a binary handed to people who
# cannot inspect it. A distribution package inherits most of it from the
# distro's own build flags; the AppImage and the portable zip get what is asked
# for here and nothing else.
#
# Skipped under GAMESHUB_SANITIZE: ASan instruments the same allocation and
# stack paths, so the two report each other's work rather than the program's.
if(NOT GAMESHUB_SANITIZE)
    if(MSVC)
        # /DYNAMICBASE is the Windows equivalent of PIE, so the PIE machinery
        # below is deliberately not on this branch: it would be a check nobody
        # here can run against a linker nobody here has.
        add_compile_options(/GS /guard:cf)
        add_link_options(/guard:cf /DYNAMICBASE /NXCOMPAT)
    else()
        # CMP0083: this property alone compiles -fPIE and links no -pie, so the
        # binary comes out ET_EXEC while every other hardening check still
        # passes. check_pie_supported() is what makes the link flag appear, and
        # `readelf -h` saying DYN is the only thing that proves it.
        include(CheckPIESupported)
        check_pie_supported(LANGUAGES CXX)
        set(CMAKE_POSITION_INDEPENDENT_CODE ON)
        # _FORTIFY_SOURCE needs an optimising build to see anything and warns
        # when it is redefined, so it is set only where the first holds and the
        # -U clears whatever the toolchain arrived with.
        add_compile_options(-fstack-protector-strong)
        # Named configurations, not "not Debug": with no build type at all
        # there is no -O, and FORTIFY's warning is then an error under
        # GAMESHUB_WERROR.
        add_compile_options($<$<CONFIG:Release,RelWithDebInfo,MinSizeRel>:-U_FORTIFY_SOURCE>)
        add_compile_options($<$<CONFIG:Release,RelWithDebInfo,MinSizeRel>:-D_FORTIFY_SOURCE=3>)
        add_link_options(-Wl,-z,relro -Wl,-z,now -Wl,-z,noexecstack)
    endif()
endif()

# GHUB-0043. The self-updater exists only in the two downloads release.yml
# builds, and CI turns it on so its tests run. Every other build -- a
# `cmake --install`, a distribution package, a Flatpak -- is replaced by its
# own package manager, so it carries no update code at all: an updater that
# overwrites a file it does not own is worse than none. CI's Linux leg checks a
# default build for update symbols, and the install rules below refuse an
# updater build unless release packaging opts in (GHUB-0483).
option(GAMESHUB_UPDATER "Build the self-updater (release downloads and CI)" OFF)
option(GAMESHUB_PACKAGE_UPDATER "Allow installing an updater build for release packaging" OFF)

# GHUB-0044. The OBS recipes in packaging/obs/ turn this on, and nothing else
# should: it installs the desktop entry, icon and AppStream file under the
# app ID, with Exec found on PATH, and names the running window after that ID.
# Off, the install is the one the owner's panel launcher points at --
# gameshub.desktop with an absolute Exec path. A package is updated by its
# package manager, so it refuses the self-updater (GHUB-0043 INV-2).
option(GAMESHUB_DISTRO_PACKAGE "Install as a distribution package, under the app ID" OFF)
set(GAMESHUB_APP_ID za.co.antsprojectshub.GamesHub)
if(GAMESHUB_DISTRO_PACKAGE)
    if(GAMESHUB_UPDATER)
        message(FATAL_ERROR "GAMESHUB_DISTRO_PACKAGE and GAMESHUB_UPDATER cannot both be ON: "
                            "a distribution package carries no update code")
    endif()
    set(GAMESHUB_DESKTOP_ID ${GAMESHUB_APP_ID})
else()
    set(GAMESHUB_DESKTOP_ID gameshub)
endif()

if(GAMESHUB_UPDATER)
    # 6.6 for QProcess::setUnixProcessParameters, which puts the relaunch
    # waiter in its own session.
    find_package(Qt6 6.6 REQUIRED COMPONENTS Widgets Multimedia Concurrent Network)
else()
    find_package(Qt6 6.5 REQUIRED COMPONENTS Widgets Multimedia Concurrent)
endif()
qt_standard_project_setup()
# qt_standard_project_setup gives installed binaries a relative RUNPATH
# ($ORIGIN:$ORIGIN/../lib64). A distribution package links the system's Qt
# from the standard paths, and rpmlint refuses a RUNPATH outright.
if(GAMESHUB_DISTRO_PACKAGE)
    set(CMAKE_SKIP_INSTALL_RPATH ON)
endif()


# The donate links live in .github/FUNDING.yml and nowhere else. That file is
# already GitHub's sponsor button, so it is the copy that is guaranteed to be
# maintained; a list of URLs in a .cpp would be a second copy that drifts the
# day one of them changes, with nothing to catch it. So the header is generated
# from the YAML at configure time, and a key this loop has no rule for is a
# hard error rather than a silently dropped link — which is the whole point,
# since a dropped link looks exactly like a working build.
set(FUNDING_FILE "${CMAKE_CURRENT_SOURCE_DIR}/.github/FUNDING.yml")
set_property(DIRECTORY APPEND PROPERTY CMAKE_CONFIGURE_DEPENDS "${FUNDING_FILE}")
file(STRINGS "${FUNDING_FILE}" funding_lines)
set(funding_entries "")
include(cmake/funding.cmake)
foreach(funding_line IN LISTS funding_lines)
    string(STRIP "${funding_line}" funding_line)
    if(funding_line STREQUAL "" OR funding_line MATCHES "^#")
        continue()
    endif()
    gameshub_funding_entry("${funding_line}" funding_entry)
    if(funding_entry STREQUAL "")
        message(FATAL_ERROR
                "CMakeLists.txt cannot turn this line of .github/FUNDING.yml into a "
                "donate entry, so the app would quietly offer fewer links than the "
                "repository declares: \"${funding_line}\". Add a rule for it in "
                "cmake/funding.cmake.")
    endif()
    list(APPEND funding_entries "${funding_entry}")
endforeach()
if(funding_entries STREQUAL "")
    message(FATAL_ERROR ".github/FUNDING.yml declares no funding links this build can use.")
endif()
string(JOIN "\n" GAMESHUB_FUNDING_ENTRIES ${funding_entries})
configure_file(src/funding.h.in "${CMAKE_CURRENT_BINARY_DIR}/generated/funding.h" @ONLY)


# Every game's rules live in a Qt-free core plus a QWidget view. The core files
# are listed separately so the headless self-test can link them without Qt
# Widgets.
set(GAME_CORE_SOURCES
    # Where a deal, a board or a computer seat gets its randomness, so --seed
    # can pin the lot from one place (GHUB-0093). QtCore-only and it reads no
    # stored state, which is what keeps it on this side of the split.
    src/dealseed.cpp
    src/reversi/board.cpp
    src/reversi/ai.cpp
    src/reversi/reversihint.cpp
    src/minesweeper/minefield.cpp
    src/minesweeper/minesolver.cpp
    src/draughts/draughtsboard.cpp
    src/draughts/draughtshint.cpp
    src/draughts/draughtsrecord.cpp
    src/chess/chessboard.cpp
    src/chess/chessai.cpp
    src/chess/chesshint.cpp
    src/sudoku/sudokugrid.cpp
    src/sudoku/sudokusolver.cpp
    src/twisty/twistyguide.cpp
    src/cards/card.cpp
    src/cards/cardcodec.cpp
    src/hearts/heartsengine.cpp
    src/canasta/canastaengine.cpp
    src/canasta/canastaai.cpp
    src/pinball/pinballtable.cpp
    src/snake/snakeboard.cpp
    src/twenty48/twenty48board.cpp
    src/seabattle/seabattlegame.cpp
    src/noughts/noughtsboard.cpp
    src/mahjong/mahjongtiles.cpp
    src/mahjong/mahjongboard.cpp
    src/mahjong/mahjongrules.cpp
    src/mahjong/mahjongofficial.cpp
    src/mahjong/mahjongriichi.cpp
    src/mahjong/mahjongtable.cpp
    src/mahjong/mahjongplayer.cpp
    src/holdline/holdlinefield.cpp
    src/canopy/canopyfield.cpp
    src/runner/runnercourse.cpp
    src/runner/lanecourse.cpp
    src/runner/runperks.cpp
    src/runner/rungoals.cpp
    src/runner/rhythm.cpp
    src/runner/pacing.cpp
    src/twisty/twistypuzzle.cpp
    src/pyramid/pyramidtable.cpp
    src/freecell/freecelltable.cpp
    src/freecell/freecellsolver.cpp
    src/klondike/klondiketable.cpp
    src/klondike/klondikesolver.cpp
    src/spider/spidertable.cpp
)

set(GAME_VIEW_SOURCES
    src/gameclock.cpp
    src/gameview.cpp
    src/boardhint.cpp
    src/boardside.cpp
    src/settle.cpp
    src/hubwindow.cpp
    src/hubtiles.cpp
    src/reversi/reversiview.cpp
    src/minesweeper/minesweeperview.cpp
    src/minesweeper/mineart.cpp
    src/theme.cpp
    src/sound.cpp
    # QtCore-only today, but a rules core has no business reading a display
    # preference — so it links into the view half, not the self-test's.
    src/legibility.cpp
    src/effects.cpp
    src/donate.cpp
    src/donatedialog.cpp
    src/preferencesdialog.cpp
    src/scores.cpp
    src/cards/cardart.cpp
    src/cards/cardflight.cpp
    src/cards/hintglow.cpp
    src/cards/solitairerecord.cpp
    src/cards/wincelebration.cpp
    src/chess/chessart.cpp
    src/chess/chessview.cpp
    src/klondike/klondikeview.cpp
    src/freecell/freecellview.cpp
    src/pyramid/pyramidview.cpp
    src/draughts/draughtsview.cpp
    src/sudoku/sudokuview.cpp
    src/snake/snakeview.cpp
    src/twenty48/twenty48view.cpp
    src/seabattle/seabattleview.cpp
    src/noughts/noughtsview.cpp
    src/mahjong/mahjongart.cpp
    src/mahjong/mahjongview.cpp
    src/mahjong/mahjongtableview.cpp
    src/mahjong/mahjongtablewords.cpp
    src/holdline/holdlineview.cpp
    src/canopy/canopyview.cpp
    src/canopy/canopyart.cpp
    src/runner/runnerview.cpp
    src/runner/runnerart.cpp
    src/runner/runnerchrome.cpp
    src/runner/bands.cpp
    src/runner/biomes.cpp
    src/runner/framepacer.cpp
    src/runner/laneart.cpp
    src/runner/laneview.cpp
    src/twisty/twistyart.cpp
    src/twisty/twistyview.cpp
    src/spider/spiderview.cpp
    src/hearts/heartsview.cpp
    src/canasta/canastaview.cpp
    src/pinball/pinballview.cpp
)

# Compiled once, linked everywhere: each source is built into an object library
# and linked into every target that needs it, rather than listed in each target.
#
# This is deliberately not a faster way of compiling anything. It is the same
# compiler doing the same work fewer times, so nothing about the output moves.
#
# It cannot go stale, and that is the reason for choosing it over the other
# levers: the two lists above are unchanged and remain the list of record, and
# nothing here restates them. A file added to GAME_CORE_SOURCES is compiled
# once and reaches every target that links this, with no second list to update
# and nothing to forget.
#
# The split also stops being a convention here and starts being enforced.
# gameshub_core links Qt6::Core alone, so a rules core that includes a widget
# no longer compiles -- previously only gameshub_selftest's link line said so,
# and it said it about a copy of the file rather than about the file.
add_library(gameshub_core OBJECT ${GAME_CORE_SOURCES})
target_include_directories(gameshub_core PUBLIC src)
target_link_libraries(gameshub_core PUBLIC Qt6::Core)

add_library(gameshub_views OBJECT ${GAME_VIEW_SOURCES})
target_include_directories(gameshub_views PUBLIC src "${CMAKE_CURRENT_BINARY_DIR}/generated")
# hubwindow.cpp puts the version in the title bar. PRIVATE, so it reaches these
# sources and does not arrive a second time at the executables, which define it
# for their own entry points.
target_compile_definitions(gameshub_views PRIVATE GAMESHUB_VERSION="${PROJECT_VERSION}")
target_link_libraries(gameshub_views PUBLIC Qt6::Widgets Qt6::Multimedia Qt6::Concurrent)

# The updater's decisions: versions, the releases list, the once-a-day rule,
# which installs may update, and the signature check. QtCore only and reads no
# stored state, like a rules core -- but NOT in GAME_CORE_SOURCES, because
# gameshub_core is linked into every gameshub and this must not be. Always
# built, so the self-test proves these rules on every build; reaching the app
# takes the switch.
add_library(gameshub_update_logic OBJECT
    src/update/updatelogic.cpp
    src/update/ed25519.cpp
)
target_include_directories(gameshub_update_logic PUBLIC src)
target_link_libraries(gameshub_update_logic PUBLIC Qt6::Core)

# The half that talks to the network and the screen, built only with the
# switch. GAMESHUB_UPDATER reaches the views too, which is where Preferences
# adds its switch; without the definition it names nothing in update::. The
# executables link both libraries below, by name: an object library's code
# reaches only a target that links it directly, never one that links a
# library linking it.
if(GAMESHUB_UPDATER)
    add_library(gameshub_updater OBJECT
        src/update/updater.cpp
        src/update/updatedialog.cpp
    )
    target_include_directories(gameshub_updater PUBLIC src "${CMAKE_CURRENT_BINARY_DIR}/generated")
    target_compile_definitions(gameshub_updater PRIVATE GAMESHUB_VERSION="${PROJECT_VERSION}")
    target_link_libraries(gameshub_updater PUBLIC gameshub_update_logic
                          Qt6::Widgets Qt6::Network)
    target_compile_definitions(gameshub_views PUBLIC GAMESHUB_UPDATER)
endif()

# sounds.qrc stays on the two executables that need it rather than moving into
# gameshub_views. It is one file of the hundred-odd, so it buys almost nothing,
# and a Qt resource reaching a binary through another object is exactly the
# silent-empty-resource shape the uitest exists to catch.
qt_add_executable(gameshub
    src/main.cpp
    sounds.qrc
)
target_include_directories(gameshub PRIVATE src "${CMAKE_CURRENT_BINARY_DIR}/generated")
target_compile_definitions(gameshub PRIVATE GAMESHUB_VERSION="${PROJECT_VERSION}"
                                            GAMESHUB_DESKTOP_ID="${GAMESHUB_DESKTOP_ID}")
target_link_libraries(gameshub PRIVATE gameshub_core gameshub_views
                                       Qt6::Widgets Qt6::Multimedia Qt6::Concurrent)

# Console harness for every game's rules. No UI dependency, so it needs no
# display and runs in milliseconds. It links the cores and NOT the views, which
# is what keeps it free of Qt Widgets.
add_executable(gameshub_selftest
    tests/selftest.cpp
)
target_include_directories(gameshub_selftest PRIVATE src)
target_link_libraries(gameshub_selftest PRIVATE gameshub_core gameshub_update_logic Qt6::Core)

# Drives real game widgets offscreen to check they build, paint and respond.
find_package(Qt6 6.5 REQUIRED COMPONENTS Test)
qt_add_executable(gameshub_uitest
    tests/uitest.cpp
    sounds.qrc
)
target_include_directories(gameshub_uitest PRIVATE src "${CMAKE_CURRENT_BINARY_DIR}/generated")
# The UI test reads .github/FUNDING.yml back and counts it against the links the
# build generated, so it needs to know where the source tree is. TO_CMAKE_PATH
# keeps the separators forward-slashed, which a C string literal survives on
# Windows and a native path does not.
file(TO_CMAKE_PATH "${CMAKE_CURRENT_SOURCE_DIR}" GAMESHUB_SOURCE_DIR_FWD)
target_compile_definitions(gameshub_uitest PRIVATE GAMESHUB_VERSION="${PROJECT_VERSION}"
                                                   GAMESHUB_SOURCE_DIR="${GAMESHUB_SOURCE_DIR_FWD}")
target_link_libraries(gameshub_uitest PRIVATE gameshub_core gameshub_views
                                             Qt6::Widgets Qt6::Multimedia Qt6::Concurrent Qt6::Test)
# main() holds every block of the suite, and MSVC gives each block's objects a
# stack slot of their own, so its frame alone takes nearly all of Windows' 1 MB
# default stack and the next game opened overflows it. 8 MB is Linux's default.
if(MSVC)
    target_link_options(gameshub_uitest PRIVATE /STACK:8388608)
endif()

if(GAMESHUB_UPDATER)
    target_link_libraries(gameshub PRIVATE gameshub_updater gameshub_update_logic)
    target_link_libraries(gameshub_uitest PRIVATE gameshub_updater gameshub_update_logic)
endif()

enable_testing()
add_test(NAME selftest COMMAND gameshub_selftest)
add_test(NAME uitest COMMAND gameshub_uitest)

# Locks gameshub_funding_entry()'s custom: parsing (GHUB-0191) against the
# configure step itself, by including the same rules file CMakeLists.txt
# includes above rather than a copy of them. Needs neither Qt nor a display,
# so it runs unconditionally. Contract: tests/funding-test.md.
add_test(NAME funding
         COMMAND ${CMAKE_COMMAND} -P ${CMAKE_CURRENT_SOURCE_DIR}/tests/funding-test.cmake)
set_tests_properties(uitest PROPERTIES ENVIRONMENT "QT_QPA_PLATFORM=offscreen")
# Some checks wait on the clock, so the UI suite runs with nothing beside it:
# two suites at once missed those waits on a busy machine.
set_tests_properties(uitest PROPERTIES RUN_SERIAL TRUE)

# The same suite with no fonts, as the Windows runner has none and only it could
# say so (GHUB-0461). Linux only: fontconfig is what this takes the fonts away
# with. The binary fails when it still finds letters, so an empty file that
# stopped working cannot pass as a second ordinary run.
if(UNIX AND NOT APPLE)
    add_test(NAME uitest_nofonts COMMAND gameshub_uitest --expect-no-fonts)
    set_tests_properties(uitest_nofonts PROPERTIES ENVIRONMENT
        "QT_QPA_PLATFORM=offscreen;FONTCONFIG_FILE=${CMAKE_CURRENT_SOURCE_DIR}/tests/nofonts.conf;XDG_CONFIG_HOME=${CMAKE_CURRENT_BINARY_DIR}/nofonts-config")
    set_tests_properties(uitest_nofonts PROPERTIES RUN_SERIAL TRUE)
endif()

# The same suite in DejaVu Sans, the typeface Linux CI sets text in (GHUB-0466).
# It is wider and taller than this machine's, so a layout check could pass here
# and fail there. Off on GitHub, whose Linux runner already sets DejaVu.
# The binary fails unless DejaVu Sans is what it got.
if(UNIX AND NOT APPLE AND NOT DEFINED ENV{GITHUB_ACTIONS})
    find_file(GAMESHUB_DEJAVU_SANS DejaVuSans.ttf
              PATHS /usr/share/fonts PATH_SUFFIXES truetype truetype/dejavu dejavu TTF
              NO_DEFAULT_PATH)
    find_file(GAMESHUB_DEJAVU_SANS_BOLD DejaVuSans-Bold.ttf
              PATHS /usr/share/fonts PATH_SUFFIXES truetype truetype/dejavu dejavu TTF
              NO_DEFAULT_PATH)
    if(GAMESHUB_DEJAVU_SANS AND GAMESHUB_DEJAVU_SANS_BOLD)
        set(DEJAVU_DIR "${CMAKE_CURRENT_BINARY_DIR}/dejavu-fonts")
        set(DEJAVU_CACHE "${CMAKE_CURRENT_BINARY_DIR}/dejavu-cache")
        file(COPY ${GAMESHUB_DEJAVU_SANS} ${GAMESHUB_DEJAVU_SANS_BOLD}
             DESTINATION ${DEJAVU_DIR})
        configure_file(tests/dejavu.conf.in ${CMAKE_CURRENT_BINARY_DIR}/dejavu.conf @ONLY)
        add_test(NAME uitest_dejavu COMMAND gameshub_uitest --expect-dejavu)
        set_tests_properties(uitest_dejavu PROPERTIES ENVIRONMENT
            "QT_QPA_PLATFORM=offscreen;FONTCONFIG_FILE=${CMAKE_CURRENT_BINARY_DIR}/dejavu.conf;XDG_CONFIG_HOME=${CMAKE_CURRENT_BINARY_DIR}/dejavu-config")
        set_tests_properties(uitest_dejavu PROPERTIES RUN_SERIAL TRUE)
    else()
        # A missing typeface fails rather than shrinking the suite unseen.
        message(STATUS "DejaVu Sans not found: uitest_dejavu_needs_fonts fails until it is installed")
        add_test(NAME uitest_dejavu_needs_fonts COMMAND ${CMAKE_COMMAND} -E false)
    endif()
endif()

# --shot is how a layout question gets answered by looking rather than by
# arithmetic, so it has to keep working. Run against the real binary because
# that is the whole point of it: no display, no compositor, no injection tool.
# A malformed size must be refused rather than quietly photographed at some
# other size, so the second run asserts a NON-zero status.
add_test(NAME shot COMMAND gameshub --shot ${CMAKE_CURRENT_BINARY_DIR}/shot-test.png
                                    --game hearts --size 900x600 --legible)
add_test(NAME shot_refuses_a_bad_size
         COMMAND gameshub --shot ${CMAKE_CURRENT_BINARY_DIR}/shot-never.png
                          --game hearts --size not-a-size)
# --turns is what reaches a layout that only exists once a hand has been played,
# and --seed is what makes two shots of one card game comparable (GHUB-0093,
# GHUB-0166). The pair is run together because that is how they are used. A turn
# count aimed at a game that cannot play itself must be REFUSED rather than
# quietly photographed at the deal, which is the same failure --size guards
# against: the picture still gets written and still looks like an answer.
add_test(NAME shot_plays_forward
         COMMAND gameshub --shot ${CMAKE_CURRENT_BINARY_DIR}/shot-played.png
                          --game canasta --size 1200x700 --seed 3 --turns 30)
add_test(NAME shot_refuses_turns_it_cannot_play
         COMMAND gameshub --shot ${CMAKE_CURRENT_BINARY_DIR}/shot-never.png
                          --game sudoku --turns 5)
# XDG_CONFIG_HOME points at a scratch directory, so a photograph never reads or
# writes the player's own settings (GHUB-0338). Linux only: QSettings uses the
# registry on Windows, where this variable means nothing.
set_tests_properties(shot shot_refuses_a_bad_size shot_plays_forward
                     shot_refuses_turns_it_cannot_play
                     PROPERTIES ENVIRONMENT
                     "QT_QPA_PLATFORM=offscreen;XDG_CONFIG_HOME=${CMAKE_CURRENT_BINARY_DIR}/shot-config")
# A refusal is proved by its own words, not by any non-zero exit: an unknown
# game id also exits non-zero, and a bare WILL_FAIL would pass it (tests-46).
# ctest ignores the exit status once PASS_REGULAR_EXPRESSION is set, and the
# message is printed only on the refusing path.
set_tests_properties(shot_refuses_a_bad_size PROPERTIES
                     PASS_REGULAR_EXPRESSION "--size wants WxH")
set_tests_properties(shot_refuses_turns_it_cannot_play PROPERTIES
                     PASS_REGULAR_EXPRESSION "does not support --turns")
# The photograph must also be the size and turn count asked for (tests-47).
set_tests_properties(shot PROPERTIES
                     PASS_REGULAR_EXPRESSION "shot-test\\.png 900x600")
set_tests_properties(shot_plays_forward PROPERTIES
                     PASS_REGULAR_EXPRESSION "shot-played\\.png 1200x700 \\(30 turns played\\)")

# The pre-push hook decides between the linters and the full pipeline, and a
# wrong decision is silent — the push succeeds either way. Unix only: the hook
# is bash, and nothing on Windows installs it.
#
# An absent checker registers a FAILING test rather than no test at all. A
# configure without bash or python used to drop the test silently, and ctest
# then reported 100% passed over a smaller suite -- which is exactly the
# silently skipped step that scripts/local-ci.sh refuses. A red test says
# which tool is missing; a green run over a shorter suite says nothing at all.
# Deliberately no figures here: the count moves every time a case is added, and
# a stale one sends somebody hunting for a case that was never registered on
# their platform. `ctest -N` is how you count them.
if(UNIX)
    find_program(BASH_PROGRAM bash)
    if(BASH_PROGRAM)
        add_test(NAME prepush
                 COMMAND ${BASH_PROGRAM} ${CMAKE_CURRENT_SOURCE_DIR}/tests/pre-push-test.sh)
        # 77 is what the script exits with when it ran only part of its cases
        # (no machine-wide hook, no gitleaks): ctest then says Not Run, not
        # Passed (tests-45). Distinct from 0, so a partial run cannot read green.
        set_tests_properties(prepush PROPERTIES SKIP_RETURN_CODE 77)
    else()
        add_test(NAME prepush_needs_bash COMMAND ${CMAKE_COMMAND} -E false)
    endif()
endif()

# The score book in scorepad/ is a phone replacement for the paper book kept at
# a real table, so it does NOT reimplement the scoring — the players work each
# hand out themselves. It does have to SHOW the opening minimum each side
# needs, and those are the game's own numbers, which puts them in two places.
# That is the drift this project refuses elsewhere (the donate URLs are
# generated from FUNDING.yml for the same reason), so a script reads both and
# fails when they disagree. Not guarded on UNIX: the check is pure Python and
# the numbers can drift on either platform.
find_package(Python3 COMPONENTS Interpreter QUIET)
if(Python3_Interpreter_FOUND)
    add_test(NAME scorepad
             COMMAND ${Python3_EXECUTABLE}
                     ${CMAKE_CURRENT_SOURCE_DIR}/scripts/scorepad-check.py)

    # GHUB-0017 names --thresholds as INV-4's test, and nothing ran it: it
    # passed only when somebody thought to run it by hand. It asserts that
    # CardArt::kFaceMinWidth is the only statement of the face-width threshold,
    # which is the sort of thing a second copy breaks quietly.
    add_test(NAME legibility
             COMMAND ${Python3_EXECUTABLE}
                     ${CMAKE_CURRENT_SOURCE_DIR}/scripts/legibility-check.py --thresholds)

    # The same script with no flag measures every ink-on-background pair it
    # lists against its threshold. Source comments name it as their colours'
    # guard, so it runs here rather than only by hand (GHUB-0278).
    add_test(NAME legibility_contrast
             COMMAND ${Python3_EXECUTABLE}
                     ${CMAKE_CURRENT_SOURCE_DIR}/scripts/legibility-check.py)

    # GHUB-0161: every word a player reads goes through Qt's translation lookup,
    # and a new bare label fails the build rather than shipping untranslatable.
    add_test(NAME translatable
             COMMAND ${Python3_EXECUTABLE}
                     ${CMAKE_CURRENT_SOURCE_DIR}/scripts/translatable-check.py)

    # update-build-49: install-qt.py raised KeyError when GITHUB_ENV was set
    # and GITHUB_PATH was not. It runs against a stand-in Qt, so no download.
    add_test(NAME install_qt
             COMMAND ${Python3_EXECUTABLE}
                     ${CMAKE_CURRENT_SOURCE_DIR}/tests/install-qt-test.py)

    # GHUB-0044: the OBS recipes, desktop entry and AppStream file agree on
    # the app ID, the release, and the updater staying off.
    add_test(NAME tooling
             COMMAND ${Python3_EXECUTABLE}
                     ${CMAKE_CURRENT_SOURCE_DIR}/tests/tooling-test.py)
    add_test(NAME packaging
             COMMAND ${Python3_EXECUTABLE}
                     ${CMAKE_CURRENT_SOURCE_DIR}/scripts/packaging-check.py)
elseif(UNIX)
    # Only on Linux. These are pure Python and platform-independent, so they
    # have to run SOMEWHERE rather than everywhere, and Linux is where the
    # pipeline runs them. A Linux configure with no python has lost a check and
    # should say so; a Windows one has not, and reddening the Windows leg over a
    # check the Linux leg already ran would be an alarm with nothing behind it.
    add_test(NAME scorepad_needs_python COMMAND ${CMAKE_COMMAND} -E false)
    add_test(NAME legibility_needs_python COMMAND ${CMAKE_COMMAND} -E false)
    add_test(NAME legibility_contrast_needs_python COMMAND ${CMAKE_COMMAND} -E false)
    add_test(NAME translatable_needs_python COMMAND ${CMAKE_COMMAND} -E false)
    add_test(NAME install_qt_needs_python COMMAND ${CMAKE_COMMAND} -E false)
    add_test(NAME packaging_needs_python COMMAND ${CMAKE_COMMAND} -E false)
else()
    # Windows with no interpreter CMake will use. Said out loud, because the
    # alternative is a silent one: the owner's Windows box has only the Store
    # stub python.exe, so it registers strictly fewer cases than the GitHub
    # runner -- and a green run there was read as full coverage while the runner
    # was failing on one of the checks this branch drops.
    message(STATUS
            "gameshub: no Python3 interpreter -- the scorepad, legibility and "
            "translatable checks are NOT registered; ctest here runs fewer "
            "tests than CI")
endif()

# GHUB-0267: the score book's sanitise() must turn ANY value a shared room
# holds into a book, because anybody who guesses a room code can write one.
# The test runs the page's own functions under node, so it holds no copy.
# Both GitHub runners carry node; a missing one follows the rule above.
find_program(NODE_PROGRAM node)
if(NODE_PROGRAM)
    add_test(NAME scorepad_sanitise
             COMMAND ${NODE_PROGRAM}
                     ${CMAKE_CURRENT_SOURCE_DIR}/tests/scorepad-sanitise-test.mjs)
    # GHUB-0266: the database rules in scorepad/README.md accept what the app
    # writes and refuse junk. A model of the database, not the database.
    add_test(NAME scorepad_rules
             COMMAND ${NODE_PROGRAM}
                     ${CMAKE_CURRENT_SOURCE_DIR}/tests/scorepad-rules-test.mjs)
    # GHUB-0324 on: the page's own sharing and record code, against stand-ins
    # for the phone and the database.
    add_test(NAME scorepad_book
             COMMAND ${NODE_PROGRAM}
                     ${CMAKE_CURRENT_SOURCE_DIR}/tests/scorepad-book-test.mjs)
elseif(UNIX)
    add_test(NAME scorepad_sanitise_needs_node COMMAND ${CMAKE_COMMAND} -E false)
else()
    message(STATUS
            "gameshub: no node -- the scorepad sanitise check is NOT registered; "
            "ctest here runs fewer tests than CI")
endif()

# ---------------------------------------------------------------------------
# Desktop integration. `cmake --install build-default` puts the hub in the
# application menu; the .desktop file needs the absolute Exec path because
# ~/.local/bin is not always on the desktop session's PATH.
# ---------------------------------------------------------------------------
include(GNUInstallDirs)

configure_file(packaging/gameshub.desktop.in
               ${CMAKE_CURRENT_BINARY_DIR}/gameshub.desktop @ONLY)

if(GAMESHUB_UPDATER AND NOT GAMESHUB_PACKAGE_UPDATER)
    install(CODE [[
        message(FATAL_ERROR "This build includes the self-updater; install from a tree configured without GAMESHUB_UPDATER, such as build-default")
    ]])
endif()

install(TARGETS gameshub RUNTIME DESTINATION ${CMAKE_INSTALL_BINDIR})
if(GAMESHUB_DISTRO_PACKAGE)
    install(FILES packaging/obs/${GAMESHUB_APP_ID}.desktop
            DESTINATION ${CMAKE_INSTALL_DATAROOTDIR}/applications)
    install(FILES packaging/obs/${GAMESHUB_APP_ID}.metainfo.xml
            DESTINATION ${CMAKE_INSTALL_DATAROOTDIR}/metainfo)
    install(FILES packaging/gameshub.svg
            DESTINATION ${CMAKE_INSTALL_DATAROOTDIR}/icons/hicolor/scalable/apps
            RENAME ${GAMESHUB_APP_ID}.svg)
else()
    install(FILES ${CMAKE_CURRENT_BINARY_DIR}/gameshub.desktop
            DESTINATION ${CMAKE_INSTALL_DATAROOTDIR}/applications)
    install(FILES packaging/gameshub.svg
            DESTINATION ${CMAKE_INSTALL_DATAROOTDIR}/icons/hicolor/scalable/apps)
endif()

# Licence texts travel with the binary. A source checkout has LICENSE at its
# root, but a downloaded AppImage or zip carries no repository to read it
# from, and bundling Qt makes the LGPL's copy-of-the-licence condition apply.
# The licenses/ subdirectory is asserted by the release workflow (GHUB-0025
# INV-8) — installing these flat here would fail that check.
install(FILES LICENSE DESTINATION ${CMAKE_INSTALL_DOCDIR})
if(GAMESHUB_UPDATER)
    install(FILES packaging/THIRD-PARTY.md DESTINATION ${CMAKE_INSTALL_DOCDIR})
    install(FILES packaging/licenses/LGPL-3.0.txt packaging/licenses/GPL-3.0.txt
            DESTINATION ${CMAKE_INSTALL_DOCDIR}/licenses)
endif()
