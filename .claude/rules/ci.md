---
paths:
  - ".githooks/**"
  - "scripts/local-ci.sh"
  - "scripts/wintest-ci.sh"
  - "tests/pre-push-test.sh"
  - "scripts/setup-hooks.sh"
  - ".ants/gate.conf"
  - ".github/**"
---

## The local pipeline and the pre-push hook

Moved from `CLAUDE.md` § Run the pipeline locally before pushing.

**`scripts/local-ci.sh` reads its steps out of `.github/workflows/ci.yml`
rather than restating them.** That is the whole point: a hand-written mirror
of a pipeline drifts, and then passes locally for a build that fails on
GitHub. It executes the workflow's own `run:` blocks in the workflow's own
order, and **stops on any step it has no rule for** — a new action added to
`ci.yml` fails the local run until `STEP_RULES` in the script accounts for
it, because a silently skipped step is exactly the drift being prevented.

**It reads `docs.yml` beside `ci.yml`** (GHUB-0208). That workflow's one job
is the documentation check, kept out of `ci.yml` because `ci.yml`'s
`paths-ignore` skips a docs-only push entirely. `--lint`, the hook's docs mode,
runs the `lint` and `docs` jobs. A new job in either file stops the run until
`KNOWN` in the script's parser lists it.

**The hook reads one line per ref and must accumulate across all of them.**
`git push --follow-tags` sends the tag *last*, and a new ref has no remote sha
— so a hook that let the last ref decide diffed a bare sha against the working
tree, found a clean tree, and called a release push a documentation change. It
ran lint-only on every release and every new branch, silently, because a push
succeeds either way. `tests/pre-push-test.sh` is the guard: it drives real
pushes at a throwaway remote and asserts which arm each one takes. Keep the
docs-only arm in it — that path is a feature, and the obvious "fix" of always
running the full pipeline deletes it.

**Since GHUB-0202 that rule lives in the machine-wide hook, not here.**
`.githooks/pre-push` is the skeleton's shim: it hands every push to
`~/.claude/githooks/pre-push`, which gates the pushed commits rather than the
working tree. This project's answers for it are in `.ants/gate.conf`, and the
test proves the two together. On a machine without the shared hook the test
runs one case: that the shim says nothing was checked.

**`local-ci.sh` tells the hook which legs it skipped**, by writing them to
the file named in `ANTS_GATE_SKIPPED`. A plain run always skips the Windows
leg, so the hook never records a tree as fully passed and never skips the
gate on that record (`~/.claude/standards/local-gate.md` § 7.1).

**Two traps this script hit while being written**, both of which produce a
green run that checked nothing. `$(...)` strips NUL bytes, so the
NUL-separated step list came back empty and the run "passed" having executed
zero steps — hence the `STEPS_READ` guard. And a newline-separated record
splits a multi-line `run:` block mid-body, so a step executes only its first
line, silently.

## What a plain run covers, and the hook's two arms

Moved from `CLAUDE.md` § Run the pipeline locally before pushing.

Four things a plain run does not cover, and it says so every time rather than
implying coverage. **The Windows leg does not run here** — nothing on Linux
drives MSVC, so that half is verified by CI and nowhere else. The `uses:` steps
are stood in for by this machine's own Qt and Ninja rather than executed. And
the **sanitizer** and **clang-tidy** legs are off unless asked for:
`--with-sanitizers` and `--with-tidy`. The `pre-push` hook passes neither, so
the push gate does not touch them either — `.claude/rules/release.md` has the whole
list of what CI runs.

The `pre-push` hook runs it automatically, over the commits being pushed
rather than the working tree. `.githooks/pre-push` hands every push to the
machine-wide hook, `~/.claude/githooks/pre-push`, and this project's settings
for it are committed in `.ants/gate.conf`. A push touching only `.md` files,
`docs/`, `.gitignore` or the licence texts runs the workflow linters and
`scripts/doc-refs-check.py`, which checks that every link and backticked path
in the docs still resolves, and stops; anything
touching code, CMake or a workflow runs the full pipeline. With a clean tree
at the pushed commit it runs in place, on the warm `build/`; otherwise it
checks the pushed commit out fresh and builds from cold. `SKIP_LOCAL_CI=1
git push` bypasses it when you mean to.

**Every push is first scanned for secrets, and `SKIP_LOCAL_CI=1` does not skip
that.** The machine-wide hook runs gitleaks over the pushed commits; a finding
refuses the push. Where that hook is absent nothing is scanned or gated, and
the push goes ahead saying so.
