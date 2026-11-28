# ADR 0001: Shared C++20 core + native UI per platform

- **Status:** Accepted
- **Date:** 2026-11-28

## Context

The app runs permanently in the background, so it must be very lightweight. Windows and macOS are supported first; iOS/Android come later.

## Options

| Option | Pros | Cons |
|--------|------|------|
| Electron / Tauri | One UI codebase | Electron: 100+ MB RAM. Tauri: depends on WebView2, still heavier than native |
| Qt | Cross-platform, C++ | Large binary and runtime (> 20 MB), complicated licensing |
| .NET / WinUI | Fast to write on Windows | Needs a runtime; not reusable on Mac |
| **C++ core + native UI** | Smallest, widgets that follow each OS's standards (Win32, WidgetKit) | UI must be written separately for each platform |

## Decision

The logic (providers, parsing, scheduler, config) is written in OS-independent C++20 and lives in `Win/src/core/` (no `Core/` folder at the root, to keep the repo tidy). Each platform has a thin native shell: Win32/Direct2D, Swift/SwiftUI. The shell implements the platform service interfaces defined by `core/`; `Mac/` references `Win/src/core/` via CMake.

## Consequences

- The UI has to be written again for each platform, but it is thin and each platform has only a few screens.
- `core/` must be testable on its own (fake platform services), so logic must not leak into the shell.
