# Instructions for coding agents

## Start here

- Check the current worktree and read the repository's `CONTRIBUTING.md` before changing code. Use `README.md` for current build instructions and `.editorconfig` for file formatting. Follow any more specific `AGENTS.md` in the directory being changed.
- Keep each change focused. Match the surrounding implementation and established Telegram Desktop patterns; avoid broad cleanup or reformatting in this large upstream-derived codebase.
- The application is built with CMake, C++20 and Qt 6. Check the existing source and build configuration before choosing where a change belongs or assuming a platform-specific behavior.

## Code and dependencies

- Follow `CONTRIBUTING.md`: C++ uses tabs, same-line braces, `camelCase` for functions and variables, and `PascalCase` for types. Prefer consistency with nearby code when it differs.
- Do not add a repository-wide formatter or reformat unrelated files. There is intentionally no `.clang-format`; the pre-commit hooks only format/check the paths documented in `CONTRIBUTING.md`.
- Treat submodules, generated files, and vendored third-party code as separately maintained. Do not edit them or change pinned revisions unless the task specifically requires it.
- For changes under `Telegram/build/prepare/`, understand the platform tags and `filterByPlatform()` in `prepare.py`. An untagged command can run on every supported platform.
- Never commit API credentials, signing material, or other secrets. Use local build configuration for `TDESKTOP_API_ID` and `TDESKTOP_API_HASH` as described in `README.md`.

## Validation

- Run the relevant checks from `CONTRIBUTING.md`. For the full configured pre-commit suite, use `pre-commit run --all-files`; for a focused change, use `pre-commit run --files <changed paths>`.
- CI runs `.github/workflows/pr-checks.yml` for workflow, `prepare.py`, and build shell-script changes. It checks workflows with `actionlint`, Python syntax, and shell scripts with `shellcheck` (error severity).
- For application code, use the prerequisites in `README.md` and build on the platform you can validate. The documented commands are `cmake --build build --target Telegram` on Linux and `cmake --build out --config Release --target Telegram` on Windows. Platform build workflows do not run on every PR, so do not treat PR CI as proof that the app compiles.
- Do not claim a build or test passed unless it was run; state the OS/architecture and any checks you could not run in the PR description.

## Commits and pull requests

- Keep a PR focused on one change. Explain the problem and why the change is needed; for build or platform fixes, say what failed and where. Report the checks run and their platform, and mention unavailable platforms or hardware, following `CONTRIBUTING.md`.
- For new commits, prefer [Conventional Commits](https://www.conventionalcommits.org/en/v1.0.0/): `type(scope): short description`, for example `docs: add agent instructions`, `fix(settings): preserve default value`, or `build(mac): update dependency path`. Use `!` or a `BREAKING CHANGE:` footer for breaking changes. This is a recommendation for new work, not a requirement to rewrite existing history.
