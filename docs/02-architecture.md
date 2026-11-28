# 02. Architecture

## Overview

```
┌──────────────── Platform shell (Win/src/ui + Win/src/platform; later Mac/) ───────────────────────┐
│  UI (widget, tray, notification)        Platform services (implement the core interfaces)         │
│        ▲                                 IHttpClient · ICredentialStore · IProcessScanner         │
│        │ snapshot                        IOsScheduler · IFileWatcher · ICommandRunner             │
└────────┼──────────────────────────────────────────────▲───────────────────────────────────────────┘
         │                                              │ inject
┌────────┴──────────────── Win/src/core (C++20, OS-independent) ─────────────────────────────────────┐
│  UsageService ──► IProvider[] (Claude, Codex, Gemini, …) ──► UsageSnapshot                         │
│  PrimeScheduler ──► PrimePlan ──► IOsScheduler / ICommandRunner                                    │
│  Config (JSON) · Logger · Clock                                                                    │
└────────────────────────────────────────────────────────────────────────────────────────────────────┘
```

**Code location:** there is no separate `Core/` folder at the repo root. The shared logic lives in `Win/src/core/`, because Windows comes first. When Mac work starts, `Mac/` will reference this folder via CMake. Split it into its own folder only if that is really needed later, and record it with an ADR.

**Dependency rule:** `core/` does not include OS headers. The shell depends on `core/`, never the other way round.

## `core/` modules

| Module | Responsibility |
|--------|----------------|
| `model/` | `ProviderId`, `UsageWindow`, `UsageSnapshot`, `PrimePlan`. Plain structs with JSON (de)serialization |
| `providers/` | One class per CLI implementing `IProvider`. See [03-providers.md](03-providers.md) |
| `usage/` | `UsageService`: polls providers periodically, merges results, emits events on changes |
| `scheduler/` | `PrimeScheduler`: computes the prime schedule and syncs it to the OS scheduler. See [04-scheduler.md](04-scheduler.md) |
| `config/` | Reads/writes `config.json` (provider list, work schedule, appearance) |
| `platform/` | Interfaces only (`IHttpClient`, …). Implementations live in `Win/src/platform/` (later `Mac/`) |
| `util/` | Time, streaming JSONL reader, logging |

## Core data model

```cpp
namespace aum {

enum class WindowKind { Session5h, Weekly, WeeklyModel, Daily, Monthly };
enum class Confidence { Official, Estimated, Unknown };

struct UsageWindow {
    WindowKind kind;
    std::string label;                                 // "5h", "Week", "Week · Opus"
    std::optional<double> usedPercent;                 // 0..100
    std::optional<std::chrono::sys_seconds> resetsAt;  // UTC
    std::optional<std::chrono::sys_seconds> startedAt;
    Confidence confidence;
};

struct ProviderStatus {
    ProviderId id;
    bool installed;             // CLI / data folder found
    bool authenticated;
    int runningProcesses;       // number of running CLI processes
    std::string plan;           // "Max 5x", "Plus"… if known
    std::vector<UsageWindow> windows;
    std::chrono::sys_seconds fetchedAt;
    std::optional<Error> lastError;
};

struct UsageSnapshot { std::vector<ProviderStatus> providers; };

struct IProvider {
    virtual ~IProvider() = default;
    virtual ProviderId id() const = 0;
    virtual std::expected<ProviderStatus, Error> fetch(const FetchContext&) = 0;
    virtual std::expected<void, Error> prime(const PrimeOptions&) = 0;  // sends "hi" (added in M3)
    virtual ProviderCapabilities capabilities() const = 0;              // supports prime? has official figures?
    virtual ProcessQuery processQuery() const = 0;                      // how to recognize the CLI's processes
};

}  // namespace aum
```

## Data flow

1. **Startup:** the shell creates the platform services, loads `Config`, and registers the enabled providers.
2. **Poll:** `UsageService` calls `fetch()` on a background thread. Adaptive interval: 60s while a CLI is running, 5 minutes when idle, and an immediate poll when the file watcher sees a JSONL change (2s debounce).
3. **Display:** the snapshot is posted to the UI thread (Win: `PostMessage`; Mac: main queue). The UI only renders and contains no logic.
4. **Scheduler:** when the config or snapshot changes, `PrimeScheduler` recomputes the `PrimePlan` and syncs the tasks to the OS scheduler.
5. **Prime:** the OS scheduler runs `aum.exe --prime <provider>` (headless mode, no UI). This command calls `IProvider::prime()`, writes a log, then exits.

## One binary, two modes

`aum.exe` (Win) or the `aum` CLI helper (Mac):

- No arguments: runs the widget app (single instance, via a named mutex).
- `--prime <provider>`: primes headlessly, then exits. The OS scheduler calls this mode.
- `--status [--json]`: prints the snapshot to stdout, handy for debugging and scripting.

## Planned dependencies

| Library | Reason | Notes |
|---------|--------|-------|
| (none) JSON lib | Minimal hand-written `aum::json` | See [ADR 0002](adr/0002-json-test-cpp-standard.md) |
| (none) test framework | Minimal harness `Win/tests/test.h` | See [ADR 0002](adr/0002-json-test-cpp-standard.md) |
| (none) HTTP lib | Use WinHTTP / NSURLSession / OkHttp via `IHttpClient` | Keeps the binary small, uses the system TLS and proxy automatically |

## Storage

| Platform | Location |
|----------|----------|
| Windows | `%APPDATA%\AIUsageMeter\config.json`, `%LOCALAPPDATA%\AIUsageMeter\logs\` |
| macOS | `~/Library/Application Support/AIUsageMeter/`, `~/Library/Logs/AIUsageMeter/` |

Usage history (for future charts) is stored as daily JSONL, rotated after 90 days.

## Implementation notes (M1)

- Platform interfaces currently in `core/platform/platform.h`: `IHttpClient`, `ICredentialStore`, `IProcessScanner`, `IEnvironment`, `IClock`. `IOsScheduler` and `ICommandRunner` are added in M3; `IFileWatcher` is added with file-based polling in M2.
- JSONL files are read with `std::filesystem`/`fstream` directly in core (standard C++, works on both Win and Mac), not through an interface.
- `IProvider::fetch()` always returns a `ProviderStatus` (errors go in `lastError`), not a `std::expected`, so the UI can still show whatever data could be obtained (e.g. estimated figures when the endpoint fails).
- Claude: live endpoint (every 5 minutes, back-off on errors, `core/usage/live_gate.h`) → `~/.claude.json` cache → estimate from JSONL (`Estimated`); the freshest source wins. Codex: the `wham/usage` endpoint or session JSONL, whichever is newer; for JSONL only the tail (1 MB) of at most the 12 newest session files in the 9 most recent day folders is read. Reading `~/.claude.json` and the Codex endpoint was learned from the JProject project.
- Processes: Claude Code = `claude.exe` excluding Claude Desktop (path containing `AnthropicClaude`); Codex = `codex.exe` (auxiliary `codex-*.exe` not counted); for `node.exe` the command line is inspected.
