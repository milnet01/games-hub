#!/bin/sh
# obs-setup.sh (GHUB-0044) — create or update the OBS sub-project and package.
#
# Writes the home:milnet:games-hub project meta with its build targets, then
# creates the gameshub package. Idempotent: re-running re-applies the meta, so
# it is also how a target is added or removed (edit the list below, re-run).
# It PUBLISHES nothing by itself, but it writes to build.opensuse.org: run it
# only with the owner's go-ahead.
#
# Needs: osc, logged in once. Override the defaults with OBS_API, OBS_PROJECT,
# OBS_PACKAGE and OBS_USER.
set -eu

API="${OBS_API:-https://api.opensuse.org}"
PROJ="${OBS_PROJECT:-home:milnet:games-hub}"
PKG="${OBS_PACKAGE:-gameshub}"
USER="${OBS_USER:-milnet}"

tmp="$(mktemp -d)"; trap 'rm -rf "$tmp"' EXIT

# Each target here was built locally in its own container first; README.md
# lists the results, and the targets left out with their reasons. Ubuntu
# 24.04 is one: its Qt 6.4 is older than the 6.5 CMakeLists.txt needs.
cat > "$tmp/prj.xml" <<EOF
<project name="$PROJ">
  <title>Games Hub</title>
  <description>Board, card, puzzle and arcade games in one window. Built from source against each distribution's own Qt 6.</description>
  <person userid="$USER" role="maintainer"/>
  <repository name="openSUSE_Tumbleweed">
    <path project="openSUSE:Factory" repository="snapshot"/>
    <arch>x86_64</arch>
  </repository>
  <repository name="Fedora_45">
    <path project="Fedora:45" repository="standard"/>
    <arch>x86_64</arch>
  </repository>
  <repository name="Debian_13">
    <path project="Debian:13" repository="standard"/>
    <arch>x86_64</arch>
  </repository>
  <repository name="xUbuntu_26.04">
    <path project="Ubuntu:26.04" repository="universe"/>
    <arch>x86_64</arch>
  </repository>
</project>
EOF
echo ">>> applying project meta: $PROJ"
osc -A "$API" meta prj "$PROJ" -F "$tmp/prj.xml"

cat > "$tmp/pkg.xml" <<EOF
<package name="$PKG" project="$PROJ">
  <title>Games Hub</title>
  <description>Board, card, puzzle and arcade games in one window.</description>
</package>
EOF
# Where a build root could take either of two packages, OBS refuses to choose
# ("have choice for ..."); Prefer picks one. The plain packages, not the
# -extra codec builds or the standalone systemd pieces.
cat > "$tmp/prjconf" <<'EOF'
%if "%_repository" == "Fedora_45"
Prefer: systemd
%endif
%if "%_repository" == "Debian_13"
Prefer: libavcodec61 libavformat61
%endif
%if "%_repository" == "xUbuntu_26.04"
Prefer: libavcodec62 libavformat62
%endif
EOF
echo ">>> applying project config: $PROJ"
osc -A "$API" meta prjconf "$PROJ" -F "$tmp/prjconf"

echo ">>> applying package meta: $PROJ/$PKG"
osc -A "$API" meta pkg "$PROJ" "$PKG" -F "$tmp/pkg.xml"

echo "OK — $PROJ/$PKG ready. Next: packaging/obs/obs-submit.sh"
