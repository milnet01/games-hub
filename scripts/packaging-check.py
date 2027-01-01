#!/usr/bin/env python3
"""Check the distribution packaging in packaging/obs/ agrees with itself.

    python3 scripts/packaging-check.py

The OBS recipes (GHUB-0044) state the same facts in several files that no
build reads together: the app ID names the desktop entry, the icon and the
AppStream file; the release tag in _service, debian/changelog and the
AppStream releases follow CMakeLists.txt and CHANGELOG.md; and both recipes
must build with GAMESHUB_DISTRO_PACKAGE on and GAMESHUB_UPDATER off, since an
installed package carries no update code (docs/specs/GHUB-0043-self-update.md,
INV-2). A mismatch would otherwise surface only on build.opensuse.org, or in a
software centre.

Exit status is 0 only when every fact agrees and every file was found.
"""

from __future__ import annotations

import re
import sys
import xml.etree.ElementTree as ET
from pathlib import Path

ROOT = Path(__file__).resolve().parent.parent
OBS = ROOT / "packaging" / "obs"
REPO_URL = "https://github.com/milnet01/games-hub.git"

problems: list[str] = []


def read(path: Path) -> str:
    if not path.is_file():
        problems.append(f"missing file: {path.relative_to(ROOT)}")
        return ""
    return path.read_text(encoding="utf-8")


def one(pattern: str, text: str, what: str) -> str:
    match = re.search(pattern, text, re.MULTILINE)
    if not match:
        problems.append(f"not found: {what}")
        return ""
    return match.group(1)


cmake = read(ROOT / "CMakeLists.txt")
app_id = one(r"^set\(GAMESHUB_APP_ID\s+([\w.]+)\)", cmake, "set(GAMESHUB_APP_ID ...) in CMakeLists.txt")
version = one(r"^project\(gameshub VERSION ([0-9.]+)", cmake, "the project version in CMakeLists.txt")
if "option(GAMESHUB_DISTRO_PACKAGE" not in cmake:
    problems.append("CMakeLists.txt declares no GAMESHUB_DISTRO_PACKAGE option")

main = read(ROOT / "src" / "main.cpp")
if main and "setDesktopFileName(QStringLiteral(GAMESHUB_DESKTOP_ID))" not in main:
    problems.append("src/main.cpp does not set the desktop file name from GAMESHUB_DESKTOP_ID, "
                    "so a packaged window would not match its desktop entry on Wayland")

desktop = read(OBS / f"{app_id}.desktop")
if desktop:
    entries = dict(re.findall(r"^(\w+)=(.*)$", desktop, re.MULTILINE))
    template = read(ROOT / "packaging" / "gameshub.desktop.in")
    keywords = one(r"^Keywords=(.+)$", template, "source desktop Keywords")
    if entries.get("Keywords") != keywords:
        problems.append("desktop Keywords differ between source and distribution")
    if entries.get("Icon") != app_id:
        problems.append(f"desktop entry: Icon is {entries.get('Icon')!r}, not {app_id!r}")
    if entries.get("Exec", "").split(" ")[0] != "gameshub":
        problems.append(f"desktop entry: Exec is {entries.get('Exec')!r}; a package runs gameshub from PATH")

metainfo_text = read(OBS / f"{app_id}.metainfo.xml")
releases: list[tuple[str, str]] = []
if metainfo_text:
    # Our own tracked file, so the standard parser is enough: nothing untrusted reaches it.
    try:
        component = ET.fromstring(metainfo_text)
    except ET.ParseError as error:
        problems.append(f"metainfo: not well-formed XML: {error}")
        component = ET.Element("component")
    if component.findtext("id") != app_id:
        problems.append(f"metainfo: <id> is {component.findtext('id')!r}, not {app_id!r}")
    if component.findtext("launchable") != f"{app_id}.desktop":
        problems.append(f"metainfo: <launchable> is {component.findtext('launchable')!r}, "
                        f"not {app_id}.desktop")
    if component.findtext("provides/binary") != "gameshub":
        problems.append("metainfo: <provides> does not name the gameshub binary")
    releases = [(r.get("version", ""), r.get("date", "")) for r in component.iter("release")]

changelog = read(ROOT / "CHANGELOG.md")
shipped = re.findall(r"^## \[(\d+\.\d+\.\d+)\] - (\d{4}-\d\d-\d\d)", changelog, re.MULTILINE)
if not shipped or shipped[0][0] != version:
    problems.append(f"CHANGELOG.md: newest dated section must be {version}")
if metainfo_text and releases != shipped:
    problems.append("metainfo: <releases> differs from CHANGELOG.md's dated sections, newest first: "
                    f"metainfo {releases[:3]}..., CHANGELOG {shipped[:3]}...")

spec = read(OBS / "gameshub.spec")
rules = read(OBS / "debian" / "rules")
for name, recipe in (("gameshub.spec", spec), ("debian/rules", rules)):
    if not recipe:
        continue
    recipe = re.sub(r"#.*", "", recipe)
    if "-DGAMESHUB_DISTRO_PACKAGE=ON" not in recipe:
        problems.append(f"{name} does not configure with -DGAMESHUB_DISTRO_PACKAGE=ON")
    settings = re.findall(r"-D\s*GAMESHUB_UPDATER(?::\w+)?=([^\s\\]*)", recipe)
    if not settings or any(value.upper() != "OFF" for value in settings):
        problems.append(f"{name} must configure with -DGAMESHUB_UPDATER=OFF and never turn it on")
if spec:
    if one(r"^Version:\s*(\S+)", spec, "Version in gameshub.spec") != "0":
        problems.append("gameshub.spec: Version must stay the placeholder 0; _service's set_version writes it")
    files = re.search(r"^%files[ \t]*\n(.*?)(?=^%(?:files|changelog|package|description|prep|"
                      r"build|install|check|pre|post)\b|\Z)", spec, re.M | re.S)
    listed = files.group(1).splitlines() if files else []
    for path in (f"applications/{app_id}.desktop", f"metainfo/{app_id}.metainfo.xml",
                 f"icons/hicolor/scalable/apps/{app_id}.svg"):
        if f"%{{_datadir}}/{path}" not in listed:
            problems.append(f"gameshub.spec: %files does not list %{{_datadir}}/{path}")

service = read(OBS / "_service")
if service:
    if one(r'<param name="revision">(.*?)</param>', service, "revision in _service") != f"v{version}":
        problems.append(f"_service builds a tag other than v{version}, the version CMakeLists.txt names")
    if one(r'<param name="url">(.*?)</param>', service, "url in _service") != REPO_URL:
        problems.append(f"_service fetches from somewhere other than {REPO_URL}")

deb_version = one(r"^gameshub \(([^)-]+)", read(OBS / "debian" / "changelog"), "debian/changelog's newest entry")
if deb_version and deb_version != version:
    problems.append(f"debian/changelog's newest entry is {deb_version}, not {version}")


def build_depends(text: str) -> list[str]:
    field = one(r"^Build-Depends:((?:.*\n?)(?:^ .*\n?)*)", text, "Build-Depends")
    return [dep.strip() for dep in field.split(",") if dep.strip()]


control_deps = build_depends(read(OBS / "debian" / "control"))
dsc_deps = build_depends(read(OBS / "gameshub.dsc"))
if control_deps != dsc_deps:
    problems.append(f"gameshub.dsc's Build-Depends {dsc_deps} differ from debian/control's {control_deps}")

if problems:
    for problem in problems:
        print(f"FAIL: {problem}")
    sys.exit(1)
print(f"packaging consistent: {app_id}, version {version}, {len(releases)} releases")
