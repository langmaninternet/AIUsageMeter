# 06. Nền tảng

## Windows (ưu tiên 1): `Win/`

- **Stack:** C++20, Win32 API, Direct2D/DirectWrite, WinHTTP, COM Task Scheduler, WinRT toast (C++/WinRT, header-only).
- **Không dùng** MFC hay Qt. App chính không phụ thuộc Windows App SDK, để binary nhỏ và không phải cài runtime.
- **Widgets Board:** một module `WidgetProvider` riêng (C++/WinRT + Windows App SDK). Chỉ module này cần Windows App SDK runtime. Nếu máy không có runtime thì app chính vẫn chạy bình thường, chỉ thiếu widget trong bảng Win+W. Xem [05-ui-widget.md](05-ui-widget.md#windows-taskbar-và-widgets-board).
- **Taskbar mini meter:** cửa sổ con gắn vào `Shell_TrayWnd`, nằm trong `Win/src/ui/taskbar/`.
- **Đóng gói:** exe (static CRT) + bản cài đặt nhỏ (Inno Setup hoặc WiX) + sparse MSIX package để có package identity cho Widgets Board. Có thể lên Microsoft Store sau.
- **Auto-start:** registry `HKCU\Software\Microsoft\Windows\CurrentVersion\Run`.
- **Hiện thực platform services:** `WinHttpClient`, `WinCredentialReader` (đọc file JSON), `ToolhelpProcessScanner` (lấy command line qua `NtQueryInformationProcess` hoặc WMI), `TaskSchedulerAdapter`, `ReadDirectoryChangesW` watcher, `CreateProcess` runner.

## macOS (ưu tiên 2): `Mac/`

- **Stack:** Swift/SwiftUI cho menu bar app và WidgetKit extension. Logic C++ trong `Win/src/core/` được build qua CMake và gọi từ Swift bằng Swift ↔ C++ interop (Swift 5.9+).
- **Credential:** Claude Code lưu token trong Keychain; đọc bằng `SecItemCopyMatching` (lần đầu người dùng sẽ được hỏi quyền).
- **Sandbox:** app cần đọc `~/.claude`, `~/.codex`, nên **không bật App Sandbox**. Phát hành ngoài Mac App Store, ký bằng Developer ID và notarize.
- **WidgetKit:** widget không đọc trực tiếp dữ liệu. App chính ghi snapshot vào App Group container, widget đọc từ đó và được làm mới qua `WidgetCenter.reloadTimelines`.
- **Scheduler:** LaunchAgent. Xem giới hạn về đánh thức máy trong [04-scheduler.md](04-scheduler.md#thực-thi).

## iOS, Android

Tính sau. Thư mục `IOS/` và `Android/` đã có sẵn nhưng chưa có thiết kế.

## Ma trận tính năng

| Tính năng | Win | Mac |
|-----------|:---:|:---:|
| Đọc usage từ CLI local | ✅ | ✅ |
| Phát hiện CLI đang chạy | ✅ | ✅ |
| Prime theo lịch | ✅ | ✅ (giới hạn wake) |
| Widget | ✅ | ✅ |
