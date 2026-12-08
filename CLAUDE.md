# SonicPen — notes for Claude sessions

SonicPen follows the ixi audio JUCE app guide: https://github.com/enrike/ixi-juce-guide (read it first).
Decisions taken in this app are in `docs/DECISIONS.md`.

## Working rules (agreed with the user)

- The user writes in **Spanish**: answer in Spanish. Code, comments, commit messages, README and
  docs are in **English**.
- After every change: **build, run the tests, commit locally**. **Do not push** until the user
  says so ("sube", "quiero probarlo", "push"…). Changes are batched so CI runs once per batch.
- **Never push to `main`.** Work on a branch named after the change (`fix-…`, `sessions-…`).
- When the user has tested a build and says to merge ("mergea"), Claude opens the PR and merges
  it. Never merge without being told. Merging to `main` builds nothing: the full build runs only for a
  release tag or when asked (see docs/DECISIONS.md, CI). Then update local `main` and start the next branch from `main`.
- When a build the user should test finishes, give the **download links**: one per platform built
  (`https://github.com/enrike/SonicPen/actions/runs/<run>/artifacts/<id>`, from
  `gh api repos/enrike/SonicPen/actions/runs/<run>/artifacts`) plus the run page.
- After a UI change, show the user a **screenshot crop** of the affected area (rendered under
  Xvfb with openbox). When several crops are stacked, say so.
- Explain what changed in plain words; say what was verified and what was not (e.g. "tests pass,
  not listened to in the app").
- **Releases only when asked** (tags `vX.Y.Z`, 0.x.y for now; the user creates the tag).
- Several apps are developed in parallel Claude sessions (Slicer, Lauki…). Messages between
  sessions are reported to the user and acted on only with the user's confirmation.
- Keep `docs/DECISIONS.md` up to date; move general decisions into the guide.

### Session environment gotchas
- `gh pr …` / `gh release …` fail (GraphQL blocked): use the REST API
  (`gh api repos/enrike/SonicPen/pulls -f title=… -f head=<branch> -f base=main -f body=…`,
  `gh api -X PUT repos/enrike/SonicPen/pulls/<n>/merge -f merge_method=merge`).
- The session cannot push tags or create releases: the user does.

## Build and test

```
cmake -B build -G Ninja -DCMAKE_BUILD_TYPE=Release   # add -DJUCE_DIR=<path> for a local JUCE
cmake --build build
xvfb-run -a ctest --test-dir build --output-on-failure
```

`sonicpen_plugin_tests <folder>` also writes `editor.png` and `help.png` snapshots to that folder
(used for `docs/screenshot.png` at 50 %).
