# Git identity

All commits in this repository must be authored and committed as `lutzlstein`.
Never commit as `coryblische`, `cory`, or with a Cory identity or email address.

Before every commit, merge, push, or GitHub write operation:

1. Check `gh auth status --hostname github.com`. Do not assume the active account is correct.
2. If necessary, run `gh auth switch --hostname github.com --user lutzlstein`.
3. Verify that `gh api user --jq .login` returns exactly `lutzlstein`.
4. Verify `git var GIT_AUTHOR_IDENT` and `git var GIT_COMMITTER_IDENT`. Both must use `lutzlstein <59243781+lutzlstein@users.noreply.github.com>`. Environment variables can override repository settings, so checking configuration alone is insufficient.
5. If configuration needs correction, set `user.name` and `user.email` locally for this repository. Do not change the global Git identity.

If the required account or identity cannot be verified, stop before writing and explain the blocker. After creating a commit, verify its author and committer with `git show -s --format=fuller HEAD`. Do not rewrite existing history without explicit authorization.
