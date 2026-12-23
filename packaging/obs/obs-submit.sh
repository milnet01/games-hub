#!/bin/sh
# obs-submit.sh (GHUB-0044) — populate the OBS checkout with the recipe files,
# run the source services, and commit a new revision. This PUBLISHES: OBS
# builds and serves whatever it commits, so run it only with the owner's
# go-ahead.
#
# Per release, after obs-setup.sh has run once. Paths resolve relative to this
# script. Needs: osc (logged in), obs-service-obs_scm, obs-service-tar,
# obs-service-recompress and obs-service-set_version. Override with OBS_API,
# OBS_PROJECT, OBS_PACKAGE, OBS_WORKDIR and OBS_MSG.
#
# Refuses when a recipe file differs from the release tag _service builds, so
# an edit made since the release never ships under that release's name.
set -eu

API="${OBS_API:-https://api.opensuse.org}"
PROJ="${OBS_PROJECT:-home:milnet:games-hub}"
PKG="${OBS_PACKAGE:-gameshub}"

HERE="$(cd "$(dirname "$0")" && pwd)"     # packaging/obs
ROOT="$(cd "$HERE/../.." && pwd)"         # repo root
WORKDIR="${OBS_WORKDIR:-$ROOT/build-obs}" # the osc checkout (build-* is gitignored)

# 0. One submission, one moment. obs_scm takes the source from the tag in
#    _service, but the recipes below are copied from this working tree.
TAG="$(sed -n 's:.*<param name="revision">\(.*\)</param>.*:\1:p' "$HERE/_service")"
if ! git -C "$ROOT" rev-parse -q --verify "$TAG^{commit}" >/dev/null; then
    echo "obs-submit: _service builds '$TAG', which is not a tag in this repo" >&2
    exit 1
fi
CHANGED="$(git -C "$ROOT" diff --name-only "$TAG" -- packaging/obs)"
UNTRACKED="$(git -C "$ROOT" ls-files --others --exclude-standard -- packaging/obs)"
DRIFT="$(printf '%s\n%s' "$CHANGED" "$UNTRACKED" | sed '/^$/d')"
if [ -n "$DRIFT" ]; then
    echo "obs-submit: these differ from $TAG, the source OBS will build:" >&2
    echo "$DRIFT" >&2
    echo "Release them first, or run from 'git checkout $TAG'." >&2
    exit 1
fi

# 1. Check out or update the package working copy.
mkdir -p "$WORKDIR"
CO="$WORKDIR/$PROJ/$PKG"
if [ -d "$CO/.osc" ]; then
    echo ">>> updating checkout: $CO"
    ( cd "$CO" && osc -A "$API" update )
else
    echo ">>> checking out $PROJ/$PKG"
    ( cd "$WORKDIR" && osc -A "$API" checkout "$PROJ" "$PKG" )
fi

# 2. The recipe files. The deb recipe travels as debian.tar.gz, never as a
#    directory: OBS's debtransform reads only an archive, and gameshub.dsc names
#    it. Packed from the tag, so nothing untracked under debian/ ships.
echo ">>> copying recipe files"
cp "$HERE/_service" "$HERE/gameshub.spec" "$HERE/gameshub.dsc" "$CO/"
git -C "$ROOT" archive --format=tar.gz --prefix=debian/ \
    -o "$CO/debian.tar.gz" "$TAG:packaging/obs/debian"

# 3. Run the services and commit. Old source archives go first: debtransform
#    refuses when it finds more than one.
cd "$CO"
rm -f gameshub-*.tar gameshub-*.tar.* gameshub-*.obscpio
echo ">>> running source services (obs_scm + tar + set_version)"
osc -A "$API" service manualrun
osc -A "$API" add _service gameshub.spec gameshub.dsc gameshub-*.tar.gz debian.tar.gz
osc -A "$API" addremove
osc -A "$API" commit -m "${OBS_MSG:-gameshub ${TAG#v}}"

# 4. Read the package back: OBS builds whatever source it holds, and stays
#    green on an old one. Refuse unless this release's tarball is the only one.
WANT="gameshub-${TAG#v}.tar.gz"
LISTING="$(osc -A "$API" ls "$PROJ" "$PKG")" || {
    echo "obs-submit: could not list $PROJ/$PKG after the commit" >&2
    exit 1
}
HELD="$(printf '%s\n' "$LISTING" | grep -E '^gameshub-.*\.(tar(\..+)?|obscpio)$' || true)"
OTHER="$(printf '%s\n' "$HELD" | grep -vxF -e "$WANT" -e "gameshub-${TAG#v}.obscpio" || true)"
if ! printf '%s\n' "$HELD" | grep -qxF "$WANT" || [ -n "$OTHER" ]; then
    echo "obs-submit: OBS should hold $WANT and no other release's source; it holds:" >&2
    echo "${HELD:-(no source archive)}" >&2
    exit 1
fi

echo "OK — committed. Watch the builds with: packaging/obs/obs-status.sh"
