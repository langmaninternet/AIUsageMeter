# AGENTS.md

Guidance for AI coding agents (Claude Code, Codex, Gemini CLI, Copilot…) and newcomers working in this repo.

## What the project is

**AIUsageMeter** (code name; product name not final, see [docs/01-overview.md](docs/01-overview.md#product-name)) is a small desktop-widget-style app:

1. **Meter**: shows the usage/quota of the AI CLIs on the machine (Claude Code, Codex CLI, Gemini CLI…), together with the reset time of each limit window (5-hour, weekly, daily).
2. **Scheduler**: schedules a minimal prompt ("hi") to be sent at a precise time to "prime" the limit window, so that the reset lands at a pre-planned time.

## Current status

**The Windows version is in progress.** M0 (verification) and M1 (core + `aum --status`) are done; see progress in [docs/07-roadmap.md](docs/07-roadmap.md). All decisions live in [docs/](docs/). When given a task:

- Read [docs/README.md](docs/README.md) first to find the relevant documents.
- Design first, code second. Architecture changes must update the docs (or add an ADR in `docs/adr/`) in the same commit.

## Repository layout

```
Win/       Windows app: Win32 + Direct2D, tray, Task Scheduler (first priority)
  src/core/  OS-independent C++ logic (provider, model, scheduler, config)
Mac/       macOS app: menu bar + WidgetKit, reuses Win/src/core (later)
IOS/       Later
Android/   Later
docs/      Design documents, see docs/README.md
```

## Technical principles

- **Small footprint is the main requirement.** Targets: Windows exe < 2 MB, idle RAM < 20 MB, ~0% CPU when idle. No Qt/Electron/.NET. Every new dependency must be justified in the docs.
- **`Win/src/core/` is pure standard C++ and never calls operating-system APIs** (no `<windows.h>` include), so that Mac can reuse it. Everything OS-dependent (HTTP, reading credentials, listing processes, scheduling, UI) goes through interfaces declared in `core/platform/`, implemented in `Win/src/platform/`.
- **Build:** CMake ≥ 3.25, vcpkg manifest mode (no dependencies yet). **C++23** standard (for `std::expected`, see [ADR 0002](docs/adr/0002-json-test-cpp-standard.md)). Compilers: MSVC (Win), Apple Clang (Mac).
- **iOS/Android:** later. Do not design or code for these two platforms until asked.
- **Style:** `.clang-format` (based on LLVM, 4-space indent, 120-column limit). Types use `PascalCase`, functions/variables `camelCase`, members `m_` + camelCase, constants `kPascalCase`, namespace `aum`.
- **Errors:** no exceptions across module boundaries; return `std::expected<T, Error>`.
- **Time:** always stored internally as UTC (`std::chrono::sys_seconds`); convert to local time only in the UI layer.
- **Language:** all docs, code comments, UI text and commit messages are written in English.

## Security & privacy (mandatory)

- CLI credentials (e.g. `~/.claude/.credentials.json`, macOS Keychain, `~/.codex/auth.json`) **may only be read; never write, modify or copy them elsewhere.**
- Never log, display or send tokens anywhere. Logs may only contain the last 4 characters.
- No telemetry. The app only makes network calls to the official endpoints of the provider in question.
- Prompts sent by the scheduler must be minimal (default `hi`, cheapest model), and the user can view and disable them.
- Do not commit credentials, personal config files or real usage data. Test fixtures must be fake data.

## Unofficial endpoints and formats

Many data sources (CLI JSONL files, the OAuth usage endpoint) **are not officially documented and may change at any time**. Therefore:

- Every provider must be fault-tolerant: on a parse error, show an "unknown" state, never crash.
- Record the verified CLI version in [docs/03-providers.md](docs/03-providers.md).
- Do not guess formats. Any unverified information must be marked `⚠️ needs verification`.

## Build & test

Requirements: Visual Studio 2022/2026 with the C++ workload (MSVC x64). CMake and Ninja are the copies bundled with Visual Studio. No third-party dependencies ([ADR 0002](docs/adr/0002-json-test-cpp-standard.md)).

```powershell
cd Win
.\scripts\build.ps1                  # debug: configure + build + run tests
.\scripts\build.ps1 -Preset release  # release (size-optimized)
..\..\Build\AIUsageMeter\release\src\aum.exe --status          # print usage
..\..\Build\AIUsageMeter\release\src\aum.exe --status --json   # as JSON
```

- `build.ps1` locates Visual Studio via `vswhere` and loads `vcvars64`. In a Developer PowerShell you can call `cmake --preset debug`, `cmake --build --preset debug`, `ctest --preset debug` directly.
- VS Code: open the repo root and press **F5** (`.vscode/launch.json` builds the debug preset via `build.ps1 -NoTest`, then launches `aum.exe` under `cppvsdbg`). Needs the C/C++ extension (`ms-vscode.cpptools`).
- **All build output and intermediate files live outside the repo**, in `Build\AIUsageMeter\<preset>\` beside the repo folder (`D:\Work\Build\AIUsageMeter\` when the repo is `D:\Work\AIUsageMeter`; set by `binaryDir` in `Win/CMakePresets.json`). Delete that folder at any time to clean everything. Tests: `D:\Work\Build\AIUsageMeter\<preset>\tests\aum_tests.exe [filter]`.
- **Store package (MSIX):** `Win\MSIX\Build.cmd` (release build + tests + MSIX into `D:\Work\Build\MSIX\`), released to the Microsoft Store by Store Release Manager. Keep `Win/MSIX/Description.md` and `PrivacyPolicy.md` true to what the app does; see [docs/08-store-release.md](docs/08-store-release.md).
- Test fixtures live in `Win/tests/fixtures/` and **contain only fake data**.

## Git

- Main branch: `main`. Commit messages are written in English and follow Conventional Commits (`feat(core): …`, `docs: …`, `fix(win): …`).
- Suggested scopes: `core`, `win`, `mac`, `docs`, `build`.

### Automatic commit & push

AI agents **commit and push to `origin` on their own after each complete unit of work** (a feature, a bug fix, a docs update…), without asking the user again.

- Each commit is one meaningful, self-contained change; do not bundle unrelated work into one commit.
- Before committing: review the diff (`git status`, `git diff`) and `git add` only the relevant files. Do not blindly use `git add -A`.
- Once build/test exist: only commit when build and tests pass. If they fail, fix first, or stop and tell the user.
- Push to the current branch (`git push`). If the push is rejected (the remote has new commits), `git pull --rebase` and push again; if there is a conflict, stop and tell the user.
- **Never** `git push --force`, rewrite pushed history, skip hooks (`--no-verify`) or commit files containing credentials/real data (see [Security](#security--privacy-mandatory)).
- If a sensitive file is found among the changes, do not commit it and tell the user.
- After pushing, briefly report to the user: the commit message and hash.
