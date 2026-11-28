# 06. Platforms

## Windows (priority 1): `Win/`

- **Stack:** C++20, Win32 API, Direct2D/DirectWrite, WinHTTP, COM Task Scheduler, WinRT toast (C++/WinRT, header-only).
- **No** MFC or Qt. The main app does not depend on the Windows App SDK, to keep the binary small and avoid installing a runtime.
- **Widgets Board:** a separate `WidgetProvider` module (C++/WinRT + Windows App SDK). Only this module needs the Windows App SDK runtime. If the machine lacks the runtime, the main app still runs normally, just without the widget in the Win+W board. See [05-ui-widget.md](05-ui-widget.md#windows-taskbar-and-widgets-board).
- **Taskbar mini meter:** a child window attached to `Shell_TrayWnd`, located in `Win/src/ui/taskbar/`.
- **Packaging:** full MSIX published to the Microsoft Store and released with Store Release Manager ([ADR 0004](adr/0004-store-msix-distribution.md), [08-store-release.md](08-store-release.md)). The same `aum.exe` also runs unpackaged.
- **Auto-start:** packaged: manifest `StartupTask`; plain exe: registry `HKCU\Software\Microsoft\Windows\CurrentVersion\Run` (`platform/win_autostart.cpp`).
- **Platform service implementations:** `WinHttpClient`, `WinCredentialReader` (reads the JSON file), `ToolhelpProcessScanner` (gets the command line via `NtQueryInformationProcess` or WMI), `TaskSchedulerAdapter`, `ReadDirectoryChangesW` watcher, `CreateProcess` runner.

## macOS (priority 2): `Mac/`

- **Stack:** Swift/SwiftUI for the menu bar app and the WidgetKit extension. The C++ logic in `Win/src/core/` is built via CMake and called from Swift via Swift ↔ C++ interop (Swift 5.9+).
- **Credentials:** Claude Code stores its token in the Keychain; read it with `SecItemCopyMatching` (the user is asked for permission the first time).
- **Sandbox:** the app needs to read `~/.claude` and `~/.codex`, so **App Sandbox is not enabled**. Distributed outside the Mac App Store, signed with a Developer ID and notarized.
- **WidgetKit:** the widget does not read data directly. The main app writes the snapshot to an App Group container, the widget reads from there and is refreshed via `WidgetCenter.reloadTimelines`.
- **Scheduler:** LaunchAgent. See the machine-wake limitation in [04-scheduler.md](04-scheduler.md#execution).

## iOS, Android

Later. The `IOS/` and `Android/` folders exist but have no design yet.

## Feature matrix

| Feature | Win | Mac |
|---------|:---:|:---:|
| Read usage from local CLIs | ✅ | ✅ |
| Detect running CLIs | ✅ | ✅ |
| Scheduled prime | ✅ | ✅ (wake limited) |
| Widget | ✅ | ✅ |
