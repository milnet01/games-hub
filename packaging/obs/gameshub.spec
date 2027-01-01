# gameshub.spec: RPM recipe for openSUSE and Fedora (GHUB-0044).
#
# Built from source against the distribution's own Qt 6; nothing is bundled.
# GAMESHUB_DISTRO_PACKAGE installs the reverse-DNS desktop entry, icon and
# AppStream file. GAMESHUB_UPDATER stays OFF: the package manager updates a
# package, never the app itself (docs/specs/GHUB-0043-self-update.md, INV-2).
# The version comes from the release tag through _service's set_version, so
# the 0 below is a placeholder.

Name:           gameshub
Version:        0
Release:        0
Summary:        Board, card, puzzle and arcade games in one window
License:        MIT
URL:            https://antsprojectshub.co.za/p/games-hub.html
Source0:        %{name}-%{version}.tar.gz
BuildRequires:  cmake >= 3.20
BuildRequires:  gcc-c++
BuildRequires:  make
BuildRequires:  cmake(Qt6Widgets) >= 6.5
BuildRequires:  cmake(Qt6Multimedia) >= 6.5
BuildRequires:  cmake(Qt6Concurrent) >= 6.5
# The UI test suite (built, not run here) links QtTest.
BuildRequires:  cmake(Qt6Test) >= 6.5
# For the checks in the check section, and to own the icon directories.
BuildRequires:  desktop-file-utils
BuildRequires:  hicolor-icon-theme
%if 0%{?suse_version}
BuildRequires:  appstream-glib
%else
BuildRequires:  libappstream-glib
%endif
# Fedora asks for the owner of the icon directories; openSUSE's rpmlint
# refuses that same unversioned Requires as a branding dependency.
%if 0%{?fedora}
Requires:       hicolor-icon-theme
%endif

# openSUSE's cmake macro builds in build/, Fedora's in its own directory.
%if 0%{?fedora}
%global gh_builddir %{__cmake_builddir}
%else
%global gh_builddir build
%endif

%description
Games Hub is a collection of classic games in one small window: Chess,
Reversi, Draughts, Noughts and Crosses, Sea Battle, Minesweeper, Solitaire,
Spider, FreeCell, Pyramid, Sudoku, Twisty Cube, Mahjong Solitaire, Hearts,
Canasta, Mahjong, Snake, 2048, Pinball, Hold the Line, Canopy Chase, Ruin Runner
and Ruin Runner Lanes. Cards and pieces are drawn large, and the board and card games
play against the computer at several strengths. It never reaches the network.

%prep
%setup -q

%build
%cmake -DGAMESHUB_DISTRO_PACKAGE=ON -DGAMESHUB_UPDATER=OFF -DGAMESHUB_FAST_BUILD=OFF
%cmake_build

%install
%cmake_install

%check
# Every game's rules, with no display needed.
%{gh_builddir}/gameshub_selftest
desktop-file-validate %{buildroot}%{_datadir}/applications/za.co.antsprojectshub.GamesHub.desktop
appstream-util validate-relax --nonet %{buildroot}%{_datadir}/metainfo/za.co.antsprojectshub.GamesHub.metainfo.xml

# No scriptlets: openSUSE and Fedora refresh the icon cache and the desktop
# database through file triggers.

%files
%license LICENSE
%{_bindir}/gameshub
%{_datadir}/applications/za.co.antsprojectshub.GamesHub.desktop
%{_datadir}/metainfo/za.co.antsprojectshub.GamesHub.metainfo.xml
%{_datadir}/icons/hicolor/scalable/apps/za.co.antsprojectshub.GamesHub.svg
%{_docdir}/%{name}/

%changelog
* Wed Dec 23 2026 Anthony Schemel <aant.schemel@gmail.com>
- First OBS recipe (GHUB-0044). Each release's changes are in CHANGELOG.md.
