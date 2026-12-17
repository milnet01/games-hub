# Agent Notes — Games Hub

Genre: standard
Purpose: so a shared helper agent works the way this project needs; wrong, two helpers overwrite each other's build or a commit fails the push gate.
Status: active

Each global agent in `~/.claude/agents/` reads only its own section here.
`CLAUDE.md` binds them as well.

## fixer

- **Defaults:** Workspace worktree, Commit yes, Build yes.
- **Build in your own directory**, named for your worktree, never `build/`
  or `build-default/`. Configure with the command in `CLAUDE.md` §
  Commands, changing only the `-B` directory.
- **Before each commit**, run `python3 scripts/translatable-check.py` and
  `python3 scripts/legibility-check.py --thresholds`. Both must pass.
- **The commit body names every GHUB id on a line of its own**, never as a
  range.
- **Report which roadmap items to flip.** The main session flips them with
  `roadmap_log`, because `ROADMAP.md` is rendered from a store.

## doc-fixer

- **A file named in backticks must exist.** `scripts/doc-refs-check.py`
  fails the push otherwise. Name a file not yet written as a glob or in
  plain words, and run that script before each commit.
