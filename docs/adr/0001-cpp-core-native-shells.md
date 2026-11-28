# ADR 0001: Core C++20 dùng chung + UI native theo từng nền tảng

- **Trạng thái:** Đã chấp nhận
- **Ngày:** 2026-11-28

## Bối cảnh

App chạy nền thường trực nên cần rất nhẹ. Trước mắt hỗ trợ Windows và macOS; iOS/Android tính sau.

## Các phương án

| Phương án | Ưu | Nhược |
|-----------|----|-------|
| Electron / Tauri | Một codebase UI | Electron: 100+ MB RAM. Tauri: phụ thuộc WebView2, vẫn nặng hơn native |
| Qt | Đa nền tảng, C++ | Binary và runtime lớn (> 20 MB), giấy phép phức tạp |
| .NET / WinUI | Viết nhanh trên Windows | Cần runtime; không dùng lại được trên Mac |
| **Core C++ + UI native** | Nhỏ nhất, widget đúng chuẩn từng OS (Win32, WidgetKit) | Phải viết UI riêng cho từng nền tảng |

## Quyết định

Logic (provider, parse, scheduler, config) viết bằng C++20, không phụ thuộc OS, đặt tại `Win/src/core/` (không tạo thư mục `Core/` ở gốc để repo gọn). Mỗi nền tảng có một shell native mỏng: Win32/Direct2D, Swift/SwiftUI. Shell hiện thực các interface platform service do `core/` định nghĩa; `Mac/` tham chiếu `Win/src/core/` qua CMake.

## Hệ quả

- Phần UI phải viết lặp lại cho mỗi nền tảng, nhưng phần này mỏng và mỗi nơi chỉ có vài màn hình.
- `core/` phải test được độc lập (fake platform service), nên logic không được rò rỉ vào shell.
