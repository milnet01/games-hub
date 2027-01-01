# OBS packaging — maintainer runbook (GHUB-0044)

Native packages for openSUSE, Fedora, Debian and Ubuntu, built on the
[openSUSE Build Service](https://build.opensuse.org) (OBS). The package is
built against the distribution's own Qt 6 with the updater disabled. The
source archive also contains the scorepad's Firebase libraries, TweetNaCl
verification code and licence texts.

**Uploading needs the owner.** `obs-setup.sh` and `obs-submit.sh` write to
build.opensuse.org, and a committed revision is built and published to
everyone using the repository. Run neither without the owner's go-ahead.

## Files

| File | What it does |
|------|--------------|
| `_service` | Fetches the source at the release tag from GitHub, packs it as `gameshub-<version>.tar.gz`, and writes that version into the spec and the `.dsc` |
| `gameshub.spec` | RPM recipe for openSUSE and Fedora |
| `debian/` | deb recipe for Debian and Ubuntu. Sent to OBS as `debian.tar.gz`, never as a directory |
| `gameshub.dsc` | Debian source-control file. Without it OBS builds no `.deb` at all |
| `za.co.antsprojectshub.GamesHub.desktop` | The menu entry a package installs |
| `za.co.antsprojectshub.GamesHub.metainfo.xml` | The AppStream listing software centres show: description, screenshots, releases |
| `obs-setup.sh` | Creates the OBS sub-project `home:milnet:games-hub`, its build targets, the project config that settles OBS's "have choice for" refusals, and the `gameshub` package. Once; re-run to change the targets |
| `obs-submit.sh` | Copies the recipes into an OBS checkout, runs the services and commits a revision. Once per release |
| `obs-status.sh` | Polls the build results until every target finishes, then prints each failure's log tail or OBS's reason. Exits non-zero on a failure or a timeout |

All three scripts default to `home:milnet:games-hub/gameshub` on
`api.opensuse.org`; each script's header names the environment variables
that override that.

## How a package build differs from `cmake --install`

Both recipes configure with `-DGAMESHUB_DISTRO_PACKAGE=ON
-DGAMESHUB_UPDATER=OFF`. The first installs the desktop entry, icon and
AppStream file under the app ID, with `Exec=gameshub` found on `PATH`, and
names the running window after the app ID so a Wayland panel matches it to
its entry. A default build is unchanged: `gameshub.desktop` with an absolute
`Exec` path. The updater stays off because a package manager updates a
package; CMake refuses the two options together.

Each recipe's check step runs `gameshub_selftest`, the rules of every game,
which needs no display. The UI suites and the Python checks need fonts and
interpreters a build root does not have, so they are not run there.

`scripts/packaging-check.py`, a ctest case, holds these files to each other:
the app ID across file names and contents, the tag in `_service` and the
`debian/changelog` version against `CMakeLists.txt`, the AppStream
`<releases>` against `CHANGELOG.md`, both recipes' options, and the
`.dsc`'s Build-Depends against `debian/control`'s.

## Targets

Each target was first built and installed in a container of that
distribution, from a tarball of the working tree, on 2026-12-23: built,
installed into a fresh container, then `gameshub --version` and an offscreen
start. OBS first built all four for 1.4.0, on 2026-12-24.

rpmlint's remaining findings need no filter file. `invalid-url` on Source0 is
the tarball the services make; `files-duplicate` is `LICENSE` both as the
licence and in the documentation folder; and the debuginfo and debugsource
findings are about the debug packages `rpmbuild` splits off.

| Target | OBS path | Local container build |
|--------|----------|-----------------------|
| openSUSE Tumbleweed | `openSUSE:Factory / snapshot` | Built, installed, starts; rpmlint passes |
| Fedora 45 | `Fedora:45 / standard` | Built, installed, starts |
| Debian 13 (trixie) | `Debian:13 / standard` | Built, installed, starts |
| Ubuntu 26.04 | `Ubuntu:26.04 / universe` | Built, installed, starts |

**Ubuntu 24.04 is left out**: it ships Qt 6.4, and `CMakeLists.txt` needs
6.5. Check each OBS path exists before the first `obs-setup.sh` run, with
`osc ls` on the project named.

## Releasing

`_service` builds the tag in its `revision` line, so the first submit can
only follow a release whose tag contains this directory: the tags up to
v1.3.0 predate it, and `obs-submit.sh` refuses any tag whose recipes differ
from the working tree.

Per release, before tagging, `.claude/bump.json` moves the `_service`
revision. Two edits are by hand, and `packaging-check.py` fails the build
until both are made: a `<release>` line in the metainfo for the new
`CHANGELOG.md` section, and a new top entry in `debian/changelog`. After
the tag is pushed:

```sh
packaging/obs/obs-setup.sh     # once: the sub-project, its targets, the package
packaging/obs/obs-submit.sh    # each release: populate, run services, commit
packaging/obs/obs-status.sh    # read the results; says why a target failed
```

Prerequisites: `osc`, logged in once, and the services
(`zypper in osc obs-service-tar_scm obs-service-recompress
obs-service-set_version`).

## Reproducing a target locally

Build in the target's own base image, never on this desktop, whose libraries
hide what a build root lacks. For a deb, unpack the source tarball, copy
`packaging/obs/debian` to `debian/` at its top, run `apt-get build-dep -y .`
and then `dpkg-buildpackage -b -us -uc`. For Fedora, `dnf builddep` on the
spec with its `Version` filled in, then `rpmbuild -ba`. Then install the
result into a fresh container of the same distribution and run
`gameshub --version` and `QT_QPA_PLATFORM=offscreen timeout 8 gameshub --game
spider`, which passes when `timeout` stops it with 124.
