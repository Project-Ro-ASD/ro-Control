# Contributing to ro-Control

## Workflow

- branch from `main`
- keep changes focused
- open a pull request back to `main`
- avoid direct pushes to `main`

Recommended branch prefixes:

- `feat/`
- `fix/`
- `docs/`
- `chore/`

## Before Opening a PR

- build the project successfully
- run tests
- update translations if user-facing strings changed
- include screenshots for visible UI changes when relevant

Suggested commands:

```bash
cmake -S . -B build -DCMAKE_BUILD_TYPE=Release -DBUILD_TESTS=ON
cmake --build build --parallel
ctest --test-dir build --output-on-failure
```

See the [Fedora build guide](docs/BUILD.md) for Linux build dependencies and the D-Bus test session. Packaging integration tests require Fedora tools, including `flock`. Use the Fedora CI results for package validation when working from macOS.

Fedora contributors can use:

```bash
./scripts/fedora-bootstrap.sh
```

## Maintenance tools

- Run `cmake --build build --target check-format` with clang-format installed.
- Run `python3 tools/sync-theme.py --check` after changes to theme snapshots.
- Run `python3 packaging/scripts/run-packaging-tests.py` on Fedora before changing RPM packaging or the privileged helper.
- See the [release performance comparison](docs/roc-rc-001/FINAL-PERFORMANCE-COMPARISON.md) and [stability report](docs/roc-rc-001/LONG-RUNNING-STABILITY-REPORT.md) for the scope of the measurement tools in `tools/`.

## Style

- keep English as the source language in code
- use `qsTr(...)` in QML and `tr(...)` in C++
- prefer small, reviewable pull requests

## Issues

- use bug reports for defects
- use feature requests for product changes
- keep reproduction steps concrete
