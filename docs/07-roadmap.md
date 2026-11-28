# 07. Roadmap

| Milestone | Contents | Done when |
|-----------|----------|-----------|
| **M0: Design** | This doc set; verify Claude Code and Codex data formats on a real machine | The "Verified" table in [03-providers.md](03-providers.md) has at least 2 rows; ADR 0001–0002 done |
| **M1: Core + CLI** ✅ | CMake/vcpkg, `Win/src/core/` with the Claude and Codex providers, `aum --status --json` | Fixture parse unit tests pass; running `--status` on a real machine gives correct figures |
| **M2: Windows widget** 🚧 (desktop widget, dynamic tray, threshold toasts and taskbar mini meter done; 24h run and Explorer restart still to verify) | Taskbar mini meter, Direct2D desktop widget, tray, `DisplayManager` (flexible display modes), adaptive polling, threshold toasts | Exe < 2 MB, idle RAM < 20 MB, stable for 24h; mini meter still shows after an Explorer restart; turning off every widget makes the tray icon appear automatically |
| **M2.5: Widgets Board** | `WidgetProvider` (Adaptive Cards, 3 sizes), sparse MSIX | The widget appears in the Win+W board and updates itself |
| **M3: Windows scheduler** | Planner, reconcile with Task Scheduler, `--prime`, calibration, schedule settings UI | 5 consecutive workdays with reset times within ≤ 5 minutes of the plan |
| **M4: macOS** | Menu bar + WidgetKit + LaunchAgent | Equivalent to M2 + M3 on Mac |
| **M5: More providers** | Gemini CLI, Copilot CLI (as `Estimated`) | — |
| **Later** | iOS, Android | Later |

## Immediate tasks (M0)

- [ ] Decide the product name ([01-overview.md](01-overview.md#product-name))
- [x] Verify the Claude OAuth usage endpoint response and the JSONL structure
- [x] Verify Codex `token_count` / `rate_limits` events
- [ ] Verify whether the 5h window start time is rounded (Codex: no rounding observed; Claude: suspected 10-minute rounding, only 1 sample so far, to be confirmed by calibration in M3)
- [x] Choose a JSON library: hand-written, no dependency ([ADR 0002](adr/0002-json-test-cpp-standard.md))
