# Security

Genre: record

Games is a single-player desktop game collection. It is worth being honest
about how small its attack surface is, because that is what tells you which
reports matter.

**This section is about the desktop app.** `scorepad/` is a separate thing —
a phone score book that talks to a hosted database — and § The score book
below covers it. The two have different answers, and a reader who takes the
claims below as the whole repository's will get the score book wrong.

## What it touches

- **The network, in the downloads only, and only if you agree.** The Linux
  AppImage and the Windows zip can check for a new version (GHUB-0043). A
  copy installed any other way -- built from source, or from a distribution
  or Flatpak package -- contains no network code of ours at all.
  - **What is fetched, from where:** the list of releases, from
    `api.github.com`. On Linux, **Update now** also fetches the new AppImage
    and its signature from `github.com`, which redirects the download to
    `release-assets.githubusercontent.com`. Nothing about you is sent: the
    request names the app and its version, and sends a fixed language
    (English) rather than your system's.
  - **On whose consent:** the first launch asks whether to check once a day,
    and nothing is fetched before you answer. Answer no and only Help →
    Check for updates reaches the network. The answer can be changed in
    Settings → Preferences.
  - **How a download is checked:** the release workflow signs each download
    with an Ed25519 key whose public half is compiled into the app. The app
    replaces itself only with a file whose signature verifies against that
    key for the file name, and so the version, it asked for, and deletes one
    that does not. Until the project's key exists the
    updater makes no request at all.
  - There is no telemetry.
- **No accounts, no passwords, no personal data.** There is nothing to log
  in to.
- **The files it writes** are its own: window sizes, best scores, the house
  rules you set in Canasta, and a saved game per game. They live where
  QSettings puts them for your platform — `~/.config/GamesHub/` on Linux,
  the registry under `HKCU\Software\GamesHub` on Windows. On Linux, an
  AppImage that updates itself also replaces its own file, after writing the
  new one under a temporary name beside it.
- **The inputs it parses that it did not write** are three. The update
  check's list of releases, which is read as JSON, capped at 1 MiB, and
  never trusted to name anything but a version and a GitHub address. A
  downloaded update, which is never run or unpacked before its signature
  verifies. And a saved game, if
  someone hands you a settings file. Every game re-checks a save before
  restoring it rather than trusting it — a card game confirms the whole pack
  came back, Chess replays the move list through its own move generator, and
  a board that could not have been reached is refused. A save that fails
  those checks is discarded and a new game starts.

## The score book

`scorepad/` is a phone score book for a real table, and it does not share the
claims above. It bundles the Firebase library, and sharing a game
opens a subscription to a hosted Realtime Database and writes the players'
initials and every hand's scores for both the current game and all past games
on the phone, along with a per-device id. A room is named by a
four-letter code with no password, so anyone who guesses one can read that
room, and — depending on the deployed database rules — write to it. The rules the app
expects are in `scorepad/README.md`, which also sets out the trade and how to
lock the rules down. The live rules are set in the Firebase console and nothing
checks them against those.

Nothing here reaches the desktop app: the two share numbers, not a process.

## Reporting something

Open a [security advisory](https://github.com/milnet01/games-hub/security/advisories/new),
or a normal issue if you would rather do it in the open. For the desktop app —
no network, no credentials — most findings are fine to discuss publicly. A
finding about the score book's rooms or database rules is not: send that as an
advisory, because a live room code is somebody's game in progress.

Please include what you did, what happened, and which download or commit you
were on (`gameshub --version` prints it).

## Which versions get fixes

The most recent release. This is a hobby project with one maintainer and no
support commitment; older versions are not patched.

## Bundled Qt

The downloads bundle Qt 6, so a Qt vulnerability is inherited here. Those
are reported to The Qt Project under its
[security policy](https://wiki.qt.io/Qt_Project_Security_Policy), not
here — but do open an issue if a release is still shipping a Qt version with
a known advisory, because bumping it is this project's job.

**Last checked: 2026-12-04**, against Qt's
[list of known vulnerabilities](https://wiki.qt.io/List_of_known_vulnerabilities_in_Qt_products),
for the downloads' Qt 6.12.1. No advisory there lists 6.12.1 as affected and
unfixed. One entry's wording is garbled: CVE-2026-116337, memory exhaustion
in Qt Network's HTTP response handling, gives its range as "from Qt 4.5.0 to
Qt 6.8.10 or Qt 6.12.1" but lists 6.12.1 among the fixed versions, so it is
read as fixed there.

The downloads moved from 6.11.3 to 6.12.1 that day (GHUB-0213). 6.11.3 was
covered by CVE-2026-15037, XML injection in QDom, which this app cannot reach
because it does not link Qt XML. It was also covered by CVE-2026-116337, with
no 6.11 fix listed. That one is in Qt Network, which the downloads' updater
uses to talk to GitHub.
