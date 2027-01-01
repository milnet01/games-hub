#!/usr/bin/env bash
# Run the GitHub CI pipeline locally, before pushing.
#
# The steps are READ OUT OF .github/workflows/ci.yml rather than copied here,
# because a hand-written mirror of a pipeline drifts and then returns green
# for a build that will fail. This script executes the workflow's own `run:`
# blocks, in the workflow's own order.
#
# It fails loudly on anything it does not recognise. A new step added to
# ci.yml that this script has no rule for stops the run rather than being
# skipped silently — a skipped step is the drift the whole approach exists to
# prevent.
#
# What it CANNOT do: the Windows leg. Nothing on Linux runs MSVC, and a
# checker pointed at the wrong toolchain is worse than none. The summary says
# so every run. That half is verified by CI, and — since GHUB-0091 — optionally
# by scripts/wintest-ci.sh, which builds and tests it on a real Windows box
# over SSH. The two are not interchangeable: that box has fonts installed and
# the runner does not, so read wintest-ci.sh's header before trusting one for
# the other.
#
# It reads two workflows: ci.yml, and docs.yml, whose one job checks the
# documents (GHUB-0208). docs.yml is separate because ci.yml's paths-ignore
# skips a docs-only push entirely, and that is the push its check is for.
#
# Usage:  scripts/local-ci.sh            # lint + docs + build + test, Linux leg
#         scripts/local-ci.sh --lint     # workflow linters + docs checks (docs pushes)
#         scripts/local-ci.sh --with-sanitizers   # add the ASan/UBSan fuzz leg
#         scripts/local-ci.sh --with-tidy         # add the clang-tidy leg
#         scripts/local-ci.sh --verbose           # print every step's output
#
# A step's output is printed only when the step fails, and then only its last
# lines; the whole of it is kept in .git/local-ci-logs/. A green run is read
# by an agent on every push, and the build and test logs were most of what it
# read, to learn nothing a ✓ does not say.

# shellcheck disable=SC2016  # the ${{ }} literal below is deliberately unexpanded
set -uo pipefail

cd "$(dirname "$0")/.." || exit 1
WORKFLOWS=(.github/workflows/ci.yml .github/workflows/docs.yml)
WORKFLOW="${WORKFLOWS[*]}"   # for messages
FAILED=0
SKIPPED=()
# The sanitizer leg is real work rather than a lint, so it is opt-in here and
# always runs on CI. See the job guard in the step loop below.
WITH_SANITIZERS=0
SANITIZERS_NOTED=0
# Same shape as the sanitizer leg: real work rather than a lint, so opt-in here
# and always on CI. It also runs a DIFFERENT clang-tidy from the pinned one CI
# uses -- whatever this machine has -- which is deliberate and noted in the
# workflow: check families only grow, so the local run is the stricter of the
# two.
WITH_TIDY=0
TIDY_NOTED=0
LAST_JOB=
LINT_ONLY=0
VERBOSE=0
for arg in "$@"; do
    case "$arg" in
        --lint)             LINT_ONLY=1 ;;
        --verbose)          VERBOSE=1 ;;
        --with-sanitizers)  WITH_SANITIZERS=1 ;;
        --with-tidy)        WITH_TIDY=1 ;;
        *) echo "unknown option '$arg'"; exit 1 ;;
    esac
done

bold() { printf '\033[1m%s\033[0m\n' "$1"; }
ok()   { printf '  \033[32m✓\033[0m %s\n' "$1"; }
bad()  { printf '  \033[31m✗\033[0m %s\n' "$1"; FAILED=1; }
note() { printf '  \033[33m-\033[0m %s\n' "$1"; }

for wf in "${WORKFLOWS[@]}"; do
    [ -f "$wf" ] || { echo "no $wf — nothing to run"; exit 1; }
done

# --------------------------------------------------------------------------
# 1. The Linux legs' steps, taken from the workflow
# --------------------------------------------------------------------------
# The workflow linters are the first of them: ci.yml's `lint` job (GHUB-0051).
# They used to be a hand-written loop here, which was a second copy of the
# check; now the job is the only copy, and --lint runs that job alone.
# Steps this script handles without executing them verbatim. Anything not
# named here stops the run, except actions/checkout, which is exempt: the
# working tree is already here.
#   provision     — sets up a fresh GitHub runner; this machine is already set
#                   up, so the local equivalent is to check the tool is present
#   action        — a `uses:` step; the real action cannot run outside Actions
#   windows-only  — documentation only: a Windows step is recognised by its
#                   kind (WINDOWS) and skipped before any rule is looked up
STEP_RULES=$(cat <<'RULES'
Install the workflow linters|provision|actionlint --version && yamllint --version && zizmor --version
Cache Qt|action|qmake6 --version
Install Qt|provision|qmake6 --version
Install Linux build and runtime dependencies|provision|ninja --version
Install clang-tidy|provision|clang-tidy --version
Set up MSVC environment|windows-only|
Install ccache|provision|ccache --version
Cache ccache|action|ccache --version
RULES
)

bold "Steps from $WORKFLOW (Linux legs)"

# Via a temp file, not $(...): command substitution strips NUL bytes, so the
# whole step list came back empty and the run reported success having
# executed nothing. STEPS_READ below is the guard that makes that impossible
# to mistake for a pass a second time.
STEPS_FILE=$(mktemp)
trap 'rm -f "$STEPS_FILE"' EXIT
STEPS_READ=0

python3 - "${WORKFLOWS[@]}" > "$STEPS_FILE" <<'PY'
import os, sys, re, shlex, yaml
# The jobs each workflow may hold, in the order they run here. An unknown job
# stops the run exactly as an unknown step does -- see the loop below.
KNOWN = {
    'ci.yml': ('lint', 'build', 'sanitizers', 'tidy'),
    'docs.yml': ('docs',),
}

# The build job is a matrix and this script runs its LINUX row, so a
# `${{ matrix.<key> }}` in a body is resolvable rather than unknown. Resolve it
# from the workflow's own matrix -- keeping the values here instead would be a
# second copy of the matrix, which is the drift this whole script exists to
# prevent. A key the row does not define is left alone, so the guard further
# down still refuses it: this widens what can be run, never what can be missed.
def resolve(body, job_name):
    row = {}
    if job_name == 'build':
        matrix = wf['jobs']['build'].get('strategy', {}).get('matrix', {})
        for entry in matrix.get('include', []):
            if entry.get('name') == 'Linux':
                row = entry
                break
    body = re.sub(r'\$\{\{\s*matrix\.([A-Za-z_][A-Za-z0-9_]*)\s*\}\}',
                  lambda m: str(row[m.group(1)]) if m.group(1) in row else m.group(0),
                  body)
    # Here every job runs once, so a job split across runners by its strategy
    # index (GHUB-0203's tidy job) runs as instance 0 of 1 -- the whole job.
    body = re.sub(r'\$\{\{\s*strategy\.job-index\s*\}\}', '0', body)
    return re.sub(r'\$\{\{\s*strategy\.job-total\s*\}\}', '1', body)
# Every job, not just `build`. This read the build job alone until GHUB-0052
# added a second one, and a job this script cannot see is the same silent
# drift a step it cannot see would be -- worse, because it is a whole leg.
# An unknown job stops the run exactly as an unknown step does.
JOBS = []
for path in sys.argv[1:]:
    wf = yaml.safe_load(open(path))
    known = KNOWN.get(os.path.basename(path), ())
    for name in wf['jobs']:
        if name not in known:
            sys.stdout.write('\x1e'.join(['UNKNOWNJOB', name, '']) + '\0')
    JOBS += [(wf, name) for name in known if name in wf['jobs']]
# GitHub applies the workflow's `env:` and then the job's to every step. A
# step that reads one of them would otherwise see it unset here and set on
# the runner -- so export both ahead of each body, job over workflow, as
# GitHub orders them. The exports pass through resolve() with the body, so a
# value holding a ${{ }} expression resolve() cannot answer is refused by the
# expression guard below.
def exports(job):
    merged = dict(wf.get('env') or {})
    merged.update(job.get('env') or {})
    return ''.join(f'export {k}={shlex.quote(str(v))}\n' for k, v in merged.items())
# resolve() and exports() read the module-level `wf`, which this loop rebinds
# to the job's own workflow before each job.
for wf, job_name in JOBS:
    job = wf['jobs'][job_name]
    # `defaults:` changes the shell or directory of every run step, and this
    # script applies neither -- refuse it rather than run the steps wrongly.
    if wf.get('defaults') or job.get('defaults'):
        sys.stdout.write('\x1e'.join(['HASDEFAULTS', job_name, '', job_name]) + '\0')
        continue
    for step in job['steps']:
        cond = step.get('if', '')
        if "runner.os == 'Windows'" in cond:
            kind = 'WINDOWS'
        elif 'uses' in step:
            kind = 'USES'
        else:
            kind = 'RUN'
        name = step.get('name') or step.get('uses', '').split('@')[0]
        body = step.get('run', '') if kind == 'RUN' else step.get('uses', '')
        if kind == 'RUN':
            body = resolve(exports(job) + body, job_name)
            # Every body runs under bash here. A step naming another shell,
            # or another directory, would run differently from CI -- refuse.
            if step.get('shell', 'bash') != 'bash' or 'working-directory' in step:
                kind = 'HASSHELL'
        # This script runs a `run:` body and applies nothing around it, so a
        # step carrying an `env:` block would execute here WITHOUT it and
        # differ from CI quietly. Refuse rather than mirror it wrongly; put
        # the setting inline in the run body instead.
        if step.get('env'):
            kind = 'HASENV'
        # NUL between records, \x1e between fields: a `run:` block is
        # multi-line, so a newline-separated record would be split mid-body
        # and the step would run only its first line -- silently, and green.
        sys.stdout.write('\x1e'.join([kind, name, body, job_name]) + '\0')
PY
PARSE_RC=$?
[ $PARSE_RC -eq 0 ] || { echo "could not parse $WORKFLOW (is python3-yaml installed?)"; exit 1; }

# One task per step read, so `quiet-machine queue` shows how far a run is.
# Outside a quiet-machine run, or where it is absent, this does nothing.
tasks() { command -v quiet-machine >/dev/null 2>&1 && quiet-machine tasks "$1" >/dev/null 2>&1; return 0; }
STEPS_EXPECTED=$(tr -cd '\0' < "$STEPS_FILE" | wc -c)
tasks "$STEPS_EXPECTED"

while IFS= read -r -d '' REC; do
    [ "$STEPS_READ" -gt 0 ] && tasks +1    # the step before this one is done
    STEPS_READ=$((STEPS_READ + 1))
    KIND=${REC%%$'\x1e'*}
    REST=${REC#*$'\x1e'}
    NAME=${REST%%$'\x1e'*}
    REST=${REST#*$'\x1e'}
    BODY=${REST%$'\x1e'*}
    JOB=${REST##*$'\x1e'}
    [ -z "$KIND" ] && continue

    if [ "$KIND" = "HASENV" ]; then
        bad "step '$NAME' carries an env: block, which this script does not apply — inline it in the run body"
        continue
    fi
    if [ "$KIND" = "HASSHELL" ]; then
        bad "step '$NAME' sets shell: or working-directory:, which this script does not apply — use bash in the repo root, or teach $0"
        continue
    fi
    if [ "$KIND" = "HASDEFAULTS" ]; then
        bad "job '$NAME' (or the workflow) carries defaults:, which this script does not apply — teach $0 or drop it"
        continue
    fi
    if [ "$KIND" = "UNKNOWNJOB" ]; then
        bad "UNKNOWN JOB '$NAME' in $WORKFLOW — teach $0 about it or it runs nowhere but CI"
        continue
    fi
    # --lint, for a documentation-only push, runs the workflow linters and the
    # documentation check, and nothing that builds.
    if [ "$LINT_ONLY" -eq 1 ] && [ "$JOB" != "lint" ] && [ "$JOB" != "docs" ]; then
        continue
    fi

    # The sanitizer leg CAN run here, unlike the Windows one — it is simply
    # dear: its own build tree, and a binary several times slower. Off by
    # default so the pre-push hook stays quick, named in the summary every
    # run so that default never reads as coverage.
    if [ "$JOB" = "sanitizers" ] && [ "$WITH_SANITIZERS" -eq 0 ]; then
        [ "$SANITIZERS_NOTED" -eq 0 ] && {
            note "sanitizers job — not run (pass --with-sanitizers)"
            SKIPPED+=("the ASan/UBSan saved-game fuzz")
            SANITIZERS_NOTED=1
        }
        continue
    fi
    if [ "$JOB" = "tidy" ] && [ "$WITH_TIDY" -eq 0 ]; then
        [ "$TIDY_NOTED" -eq 0 ] && {
            note "clang-tidy job — not run (pass --with-tidy)"
            SKIPPED+=("the clang-tidy analysis")
            TIDY_NOTED=1
        }
        continue
    fi
    if [ "$JOB" != "$LAST_JOB" ]; then
        echo
        bold "Steps from the '$JOB' job"
        LAST_JOB=$JOB
    fi
    RULE=$(printf '%s\n' "$STEP_RULES" | awk -F'|' -v n="$NAME" '$1==n {print $2"|"$3}')
    RULE_KIND=${RULE%%|*}
    RULE_CHECK=${RULE#*|}

    case "$KIND" in
      WINDOWS)
        note "$NAME — Windows leg, cannot run here"
        SKIPPED+=("$NAME (Windows)")
        continue ;;
      USES)
        if [ "$RULE_KIND" != "action" ]; then
            if [ "$NAME" = "actions/checkout" ]; then
                note "$NAME — already in the working tree"
                continue
            fi
            bad "UNKNOWN ACTION '$NAME' in $WORKFLOW — add a rule to STEP_RULES in $0"
            continue
        fi
        if eval "$RULE_CHECK" >/dev/null 2>&1; then
            ok "$NAME — using this machine's own install instead ($RULE_CHECK)"
        else
            bad "$NAME — the local stand-in '$RULE_CHECK' does not work here"
        fi
        continue ;;
    esac

    # A RUN step.
    #
    # Fail CLOSED on a body that provisions. STEP_RULES is keyed on a step's
    # free-text NAME, so renaming a step in ci.yml drops its rule silently and
    # promotes it from guarded to EXECUTED -- and the step this matters for
    # installs packages, so a rename would run `sudo apt-get` from inside a
    # pre-push hook. The body is what decides here, and a rename cannot change
    # a body.
    # pipx, pip, curl and wget are in the list for the lint job's installer,
    # which provisions without a system package manager. The Qt installer is
    # matched as a CALL -- its name followed by an argument -- because the
    # lint job's pin check names the file in a grep without running it.
    if [ "$RULE_KIND" != "provision" ] \
       && grep -qE '(^|[^[:alnum:]_])(sudo|apt-get|apt|dnf|zypper|pacman|pipx|pip|curl|wget)([^[:alnum:]_]|$)|install-qt\.py[[:space:]]' <<< "$BODY"; then
        bad "step '$NAME' installs packages and carries no 'provision' rule — the step was probably renamed in $WORKFLOW; update STEP_RULES in $0"
        continue
    fi
    if [ "$RULE_KIND" = "provision" ]; then
        if eval "$RULE_CHECK" >/dev/null 2>&1; then
            ok "$NAME — already provisioned here ($RULE_CHECK)"
        else
            bad "$NAME — '$RULE_CHECK' is missing on this machine"
        fi
        continue
    fi
    if [ -n "$RULE_KIND" ]; then
        bad "step '$NAME' has rule '$RULE_KIND', which does not apply to a run step"
        continue
    fi
    if grep -q '\${{' <<< "$BODY"; then
        bad "step '$NAME' uses a \${{ }} expression this script cannot evaluate"
        continue
    fi

    # GitHub's invocation for a bash step, so no profile or rc file on this
    # machine changes what the step does. GitHub's default `bash -e {0}` has no
    # pipefail; it is added here on purpose, because stricter is the safe
    # direction: a step that only passes without it was hiding a failure.
    if [ "$VERBOSE" -eq 1 ]; then
        echo "  → $NAME"
        if bash --noprofile --norc -eo pipefail -c "$BODY" </dev/null 2>&1 | sed 's/^/      /'; then
            ok "$NAME"
        else
            bad "$NAME"
        fi
        continue
    fi
    # The common git dir, not build/: a fresh-checkout gate runs in a
    # worktree that is deleted afterwards, and the log must outlive it.
    LOG_DIR="$(git rev-parse --git-common-dir)/local-ci-logs"
    mkdir -p "$LOG_DIR"
    LOG="$LOG_DIR/$(printf '%s' "$NAME" | tr -c '[:alnum:]-' '_').log"
    if bash --noprofile --norc -eo pipefail -c "$BODY" </dev/null > "$LOG" 2>&1; then
        ok "$NAME"
    else
        bad "$NAME — last lines below, whole log: $LOG"
        tail -n 60 "$LOG" | sed 's/^/      /'
    fi
done < "$STEPS_FILE"
[ "$STEPS_READ" -gt 0 ] && tasks +1

# --------------------------------------------------------------------------
# 2. Say what was not covered — silence would read as coverage
# --------------------------------------------------------------------------
# A step list that came back empty must never read as a pass.
if [ "$STEPS_READ" -ne "$STEPS_EXPECTED" ]; then
    bad "read $STEPS_READ of $STEPS_EXPECTED steps from $WORKFLOW"
elif [ "$STEPS_READ" -eq 0 ]; then
    bad "no steps were read from $WORKFLOW — the parse produced nothing"
fi

if [ "$LINT_ONLY" -eq 1 ]; then
    echo
    bold "Documentation run (workflow linters and docs check) — build and tests not run."
    [ "$FAILED" -eq 0 ] || bold "Local CI FAILED — do not push."
    exit $FAILED
fi

echo
if [ ${#SKIPPED[@]} -gt 0 ]; then
    bold "Not checked locally"
    for s in "${SKIPPED[@]}"; do echo "  - $s"; done
    echo "  Nothing on Linux drives MSVC. Either push and let CI run it, or"
    echo "  run scripts/wintest-ci.sh to build and test it on the wintest box."
    echo "  That box is NOT the runner: it has real fonts, CI runs headless"
    echo "  with an empty font database, so font-derived checks can differ."
    # Tell the pre-push hook too. A run that skipped a leg is not a full run,
    # and the hook records a tree it may skip next time only after a full one
    # (local-gate.md 7.1). The variable is set only when the hook runs us.
    if [ -n "${ANTS_GATE_SKIPPED:-}" ]; then
        printf '%s\n' "${SKIPPED[@]}" >> "$ANTS_GATE_SKIPPED"
    fi
fi

echo
if [ $FAILED -eq 0 ]; then
    bold "Local CI passed — but only for what ran. See 'Not checked locally' above."
else
    bold "Local CI FAILED — do not push."
fi
exit $FAILED
