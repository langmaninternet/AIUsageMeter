# 05. UI / Widget

## Surfaces

| Surface | Windows | macOS |
|---------|---------|-------|
| Taskbar mini meter | Small tile on the taskbar, like the weather tile (see below) | Menu bar item: % + countdown |
| Widgets Board | Widget in the Win+W board, like the Weather widget | WidgetKit widget (desktop / Notification Center) |
| Desktop widget | Borderless, rounded window, Mica/Acrylic, pinned to the desktop or always-on-top | (WidgetKit above) |
| Tray | Dynamically drawn icon: % ring of the provider closest to its limit, tooltip with details | — |
| Settings | Settings window (plain Win32 dialog) | SwiftUI Settings |
| Notifications | Toast (WinRT `ToastNotificationManager`) | `UserNotifications` |

## Windows: display surfaces

```jsonc
"display": {
  "taskbarMeter": true,    // small tile on the taskbar (extra, when there is room)
  "widgetsBoard": true,    // widget in the Win+W board
  "desktopWidget": false   // widget window on the desktop
}
```

**Rule: the tray icon is always shown.** It is the one stable place to reach the app (click opens the widget, right-click opens the menu). There is no option to hide it.

The taskbar mini meter is an **extra** surface shown on top of that whenever it can be:

| Meter hidden when | How it is detected |
|-------------------|--------------------|
| The user turned it off | Config |
| Attaching to the taskbar failed (Explorer changed its structure, is restarting) | Attach result; `TaskbarCreated` message |
| No free gap on the taskbar is wide enough | UI Automation + `core/util/slot` |
| The taskbar auto-hides | `SHAppBarMessage(ABM_GETSTATE)`, `ABN_STATECHANGE` |
| A full-screen app (game, video, presentation) covers the taskbar | `ABN_FULLSCREENAPP`, `SHQueryUserNotificationState` |

Showing or hiding the meter never adds or removes the tray icon. (An earlier design toggled the tray icon whenever the meter appeared or disappeared; together with a meter that hid itself by mistake, the app kept flipping between the two, see the implementation notes.)

Note: the Widgets Board is **only a secondary surface**. It lives in the Win+W board and is not always visible.

Consequences for the code:

- `App` (in `Win/src/ui/app_ui.cpp`) adds the tray icon at start-up and re-adds it after `TaskbarCreated`; the meter is attached/detached independently.
- The right-click menu exists on **both** the tray icon and the taskbar meter.

## Windows: taskbar and Widgets Board

The weather tile at the left corner of the Windows 11 taskbar is **the Widgets Board button**, and its content is controlled by Microsoft. Third-party apps **cannot put their own content in that tile**. ⚠️ Needs verification against the latest Windows build. To get a similar experience, the app does two things:

**1. Taskbar mini meter** (similar to how TrafficMonitor does it):

```
┌───────────────────┐
│ ◔  C 68% · 1:42   │   ◔ = % ring, colored by level (green/yellow/red)
│    X 12% · 3:05   │   C = Claude, X = Codex; 1 or 2 lines depending on taskbar height
└───────────────────┘
```

- A small child window is attached to the taskbar (`Shell_TrayWnd`), placed in the empty area next to the system tray or at the left corner (user's choice). Hover shows a detailed tooltip, click opens the full widget.
- It must handle: centered/left-aligned taskbar, multiple monitors, DPI changes, Explorer restarts (catch the `TaskbarCreated` message to reattach), auto-hiding taskbar.
- Risk: this relies on Explorer's internal window structure and may break after a Windows update. A fallback is therefore needed: if attaching fails, switch to a floating always-on-top window placed right above the taskbar.

**2. Widget in the Widgets Board** (Win+W), the official way:

- Implement `IWidgetProvider` (Windows App SDK) in C++/WinRT, with the UI written as an Adaptive Cards template (JSON). Supports 3 sizes: small (1 provider), medium (2–3 providers), large (with the prime schedule).
- Requires package identity. Use a **sparse package** (MSIX pointing at the existing exe) so the exe still runs unpackaged and stays small.
- The Widgets Board decides on its own when to refresh, so the countdown on the widget is only accurate to within a few minutes.

## Widget layout (default size 320×auto)

```
┌──────────────────────────────────────┐
│ ● Claude Code   Max 5x          ⟳ 1m │   ● green = CLI running
│ 5h     ███████████░░░░░░  68%   1:42 │   countdown to reset
│ Week   ████░░░░░░░░░░░░░  24% Thu 09h│
│ ⏰ next prime: 06:00 tomorrow        │
├──────────────────────────────────────┤
│ ○ Codex         Plus           ⟳ 12m │
│ 5h     ██░░░░░░░░░░░░░░░  12%   3:05 │
│ Week   ██████░░░░░░░░░░░  35% Sun 14h│
├──────────────────────────────────────┤
│ ○ Gemini        ~estimated           │
│ Day    ███░░░░░░░░░░░░░░  ~18%  07:00│
└──────────────────────────────────────┘
```

- Bar colors: < 70% neutral, 70–90% yellow, > 90% red.
- `Estimated` figures get a `~` prefix and italics. `Unknown` figures show `—` with a tooltip explaining why.
- Compact mode: each provider is reduced to one line (the window closest to its limit).
- Clicking a provider: opens details (today's prime schedule, window timeline, latest error).

## Notifications

- A window reaches 80% and 95% (once per threshold per window).
- A window has just reset ("Claude: 5h quota has reset").
- A prime failed or drifted off plan.

## Rendering principles (Windows)

- Direct2D + DirectWrite, redraw only when the snapshot changes or when the countdown changes minute. No 60fps timer.
- Follow the system light/dark theme and per-monitor DPI (Per-Monitor V2).
- Save position, size and pin mode in the config.

## Implementation notes (M2)

- The desktop widget uses a **software** `ID2D1HwndRenderTarget`: the widget only redraws once a minute so CPU cost is negligible, and it avoids loading the GPU driver (measured on an Intel machine: hardware rendering grew the working set by ~70 MB due to driver DLLs). Measured private working set is ~7 MB.
- The whole widget is a drag area (`HTCAPTION`); right-click opens the menu. The position is saved to `config.json` on mouse release. The default position anchors to the bottom-right corner of the work area.
- Notifications use the `Shell_NotifyIcon` balloon (`NIF_INFO`, which Windows 10/11 shows as a toast). WinRT `ToastNotificationManager` is not used yet because it needs an AppUserModelID + shortcut/package identity; we will switch once the sparse package exists (M2.5).
- Notification rules live in `core/usage/alerts` (unit-tested): no alert the first time a window is seen; crossing several thresholds at once alerts only the highest one; a `resets_at` shift of under 2 minutes is not treated as a reset.
- **Taskbar mini meter on Windows 11** (verified 2026-11-28): a **child** window of `Shell_TrayWnd` cannot be shown, because the taskbar's XAML (DirectComposition) layer draws over every child window. The meter is therefore a **layered popup owned by `Shell_TrayWnd`** (owner), destroyed automatically when Explorer exits, drawn with `UpdateLayeredWindow` (per-pixel alpha).
  - Position, size and content are set in **one** `UpdateLayeredWindow` call, and the window is shown only after it has content.
  - Verified on build 26300 (2026-11-28): being owned by the taskbar is **not** enough to stay above it. Explorer raises the taskbar over its owned windows (foreground changes, clicks on the taskbar), which left the meter "shown" but invisible. The meter re-asserts `HWND_TOPMOST` on every draw and on `EVENT_SYSTEM_FOREGROUND`. It is still below Start, the flyouts and full-screen apps (and hides for the latter).
- The rects of `ReBarWindow32`/`MSTaskSwWClass` **do not reflect the app-button area** on Windows 11. The meter measures the actual positions of the buttons (Widgets, Start, Search, apps) via **UI Automation**, then picks a free slot (`core/util/slot`): it prefers the gap next to the system tray, otherwise the rightmost gap that is wide enough (e.g. on the left, next to Start), always right-aligned in the gap. If no room is left, the meter hides and the tray icon shows.
- The weather text next to the Widgets button is drawn **outside** the button's UIA rect. Its real extent is measured from the screen pixels between the Widgets button and the next button (`BitBlt`). With DWM the capture **includes** layered windows even without `CAPTUREBLT`, so the meter skips its own columns; before this fix it measured itself, concluded there was no room, hid, found room on the next pass, and so on, by looking for sharp local contrast (the Mica background changes smoothly). If the capture fails, 96 DIP are reserved instead.
- **Adaptive detail**: the meter picks the richest layout that fits the chosen gap, one line per provider, columns aligned across lines:
  1. `C  5h 42% 1:12  Wk 35% Mon 14:00`
  2. `C  5h 42% 1:12  Wk 35% Mon`
  3. `C  5h 42% 1:12  Wk 35%`
  4. `C 42% · 1:12` (the window closest to its limit; countdown only within 24h)
  5. `C 42%`
  Reset times use the secondary text color.
- **Native look**: the taskbar's own font (Segoe UI Variable Text, 12 px, falls back to Segoe UI) and text colors (TextFillColorPrimary/Secondary for the light/dark taskbar); a small usage ring per provider instead of a dot; the same rounded hover/pressed plate as taskbar buttons; a tooltip with the same text as the tray icon.
- **Stable position**: the meter stays in the gap it is in and only moves to another gap if that gap shows a richer detail level (`findSlot(..., stickTo)`), so it does not jump back and forth as windows open and close.
- **Limits** (no API exists for third-party taskbar content): the meter is an overlay, so taskbar buttons do not make room for it, it does not take part in taskbar animations, and when buttons slide under it there is a short delay (250 ms, then 1 s) before it moves. The official, fully integrated surface is the Widgets Board (M2.5).
- Re-measure when a top-level window is shown/hidden/destroyed (`SetWinEventHook`, 250 ms + 1 s debounce), on appbar notifications (`ABN_POSCHANGED`, `ABN_STATECHANGE`) and every minute. Auto-hiding taskbar or full-screen app: the meter hides (the tray icon is always there).
- Settings: currently a right-click menu (Show widget, Always on top, Compact, Start with Windows, Open config folder). The full Settings window comes with the schedule UI in M3.
