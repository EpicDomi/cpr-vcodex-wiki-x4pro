## Git Workflow

- The default branch is `main`. Pull requests and comparisons target it.
- Work on the branch the session names. Commit and push when the owner asked for
  the work or a hook requires it, and merge only when the owner does so
  themselves (with "Create a merge commit").
- One topic per commit, with a subject like `fix: keep the place in text files`
  (types: `feat`, `fix`, `perf`, `refactor`, `docs`, `test`, `chore`, `style`).
  CI checks that the pull request title has such a type.
- End commit messages with the attribution lines the session gives. When a
  change is adapted from someone else's work, credit them too with
  `Co-Authored-By`.
- Look at `git status` and `.gitignore` before staging: no build output,
  generated files or personal configuration.
- Never rewrite published history.
- The owner does the hardware tests. Say in the pull request what was tested, on
  what, and what was not.
