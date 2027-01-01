# Contributing

## Branches: git-flow

- `main` is what's released; `develop` is where work lands.
- New work starts on a feature branch: `git flow feature start <name>`, then `git flow feature finish <name>` to merge it into `develop`.
- Releases: `git flow release start <version>` / `finish`, which merges into `main` and `develop` and tags the version (no prefix, e.g. `0.1.0`). On the release branch, set the same version in `solis.json`: Settings shows it, and watches compare it. Publishing the release on GitHub attaches the firmware for watches to install (see [Updates](Updates.md)).

## Before merging

1. `tools/dev/sim.sh test` passes.
2. For changes that add C code, the AddressSanitizer build passes too (see [Testing](Testing.md)).
3. The firmware builds (`tools/dev/fw.sh build`), and anything board-specific was checked on the board.
4. New behaviour has a test, and the test was seen to fail with the code broken.
5. The docs in `docs/wiki/` match the change.

## Code

- C11. Public names start with the module (`solis_store_get_i32`, `face_model_step`); everything else is `static`.
- `ui/` never includes ESP-IDF, SDL or OS headers. New hardware or OS access goes through the platform seam (see [Architecture](Architecture.md)).
- Apps follow the lifecycle rules in [Apps](Apps.md): `destroy` undoes `create`, edges stay clear for gestures.
- Comments say why, not what; a comment that explains a non-obvious fix names the bug it prevents.

## Documentation

This wiki is generated from `docs/wiki/` in the repository. Edit the pages there, in the same change as the code they describe. When a pull request into `main` changes `docs/wiki/` (on opening it and on every push to it), the **Wiki** workflow (`.github/workflows/wiki.yml`) mirrors the folder into the GitHub wiki; it can also be run by hand from the Actions tab. Edits made directly in the GitHub wiki are overwritten by the next sync.

To publish docs with a release, open the release as a pull request into `main` (push the `release/<version>` branch and open the PR), let the workflow run, then finish the release.

- One topic per page; page names use `Words-With-Dashes.md`.
- Link to other pages as `[Title](Page-Name.md)`; the workflow strips the `.md` so links work in the wiki.
- New pages go in `_Sidebar.md` and, if they're a main topic, on `Home.md`.

## Commits

Short imperative subject; a body that says what changed and why, with numbers for anything measured.
