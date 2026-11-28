# 05. UI / Widget

## Các bề mặt

| Bề mặt | Windows | macOS |
|--------|---------|-------|
| Taskbar mini meter | Ô nhỏ nằm trên taskbar, kiểu ô thời tiết (xem bên dưới) | Menu bar item: % + đếm ngược |
| Widgets Board | Widget trong bảng Win+W, giống widget Thời tiết | Widget WidgetKit (desktop / Notification Center) |
| Widget desktop | Cửa sổ borderless, bo góc, Mica/Acrylic, ghim desktop hoặc always-on-top | (WidgetKit ở trên) |
| Tray | Icon vẽ động: vòng tròn % của provider gần chạm giới hạn nhất, tooltip ghi chi tiết | — |
| Cài đặt | Cửa sổ Settings (Win32 dialog thuần) | SwiftUI Settings |
| Thông báo | Toast (WinRT `ToastNotificationManager`) | `UserNotifications` |

## Windows: chế độ hiển thị linh động

Người dùng bật/tắt từng bề mặt riêng trong Settings:

```jsonc
"display": {
  "taskbarMeter": true,    // ô nhỏ trên taskbar
  "widgetsBoard": true,    // widget trong bảng Win+W
  "desktopWidget": false,  // cửa sổ widget trên desktop
  "trayIcon": "auto"       // auto | always
}
```

**Quy tắc bắt buộc: luôn có ít nhất một chỗ nhìn thấy app trên taskbar.**

- Có widget hiện trên taskbar (taskbar meter đang bật và gắn thành công) → không hiện tray icon (trừ khi `trayIcon = "always"`).
- Không có widget nào hiện trên taskbar → **tự động hiện tray icon**.

"Không có widget hiện" gồm các trường hợp:

| Trường hợp | Cách phát hiện |
|------------|----------------|
| Người dùng tắt taskbar meter trong app | Config |
| Gắn mini meter vào taskbar thất bại (Explorer đổi cấu trúc, đang khởi động lại) | Kết quả gắn; message `TaskbarCreated` |
| Taskbar tự ẩn, hoặc màn hình chính đổi | `SHAppBarMessage(ABM_GETSTATE)`, `WM_DISPLAYCHANGE` |
| Người dùng chỉ bật Widgets Board nhưng **tắt nút Widgets của Windows** trên taskbar | Registry `HKCU\Software\Microsoft\Windows\CurrentVersion\Explorer\Advanced\TaskbarDa` = 0. ⚠️ Cần xác minh trên bản Windows mới |
| Máy không có Windows App SDK runtime / không đăng ký được Widgets Board | Lỗi khi đăng ký provider |

Lưu ý: Widgets Board **chỉ là màn hình phụ**. Nó nằm trong bảng Win+W, không luôn hiện, nên bật Widgets Board không thay thế được tray icon hay taskbar meter.

Hệ quả cho code:

- `DisplayManager` (nằm trong `Win/src/ui/`) giữ trạng thái thật của từng bề mặt (đang bật trong config và có hiển thị được không). Nó tính lại khi config đổi hoặc khi có sự kiện từ Explorer.
- Tray icon tạo và hủy động qua `Shell_NotifyIcon(NIM_ADD/NIM_DELETE)`.
- Menu chuột phải (Settings, Tạm dừng scheduler, Thoát) có ở **cả** tray icon và taskbar meter. Người dùng luôn mở được Settings, ở bất kỳ chế độ nào.
- Settings không cho tắt đồng thời mọi bề mặt. Nếu người dùng tắt hết, tray icon vẫn hiện.

## Windows: taskbar và Widgets Board

Ô thời tiết ở góc trái taskbar Windows 11 là **nút của Widgets Board**, và nội dung của nó do Microsoft kiểm soát. App bên thứ ba **không được đặt nội dung riêng vào ô đó**. ⚠️ Cần xác minh lại với bản Windows mới nhất. Để có trải nghiệm tương tự, app làm hai thứ:

**1. Taskbar mini meter** (giống cách TrafficMonitor làm):

```
┌───────────────────┐
│ ◔  C 68% · 1:42   │   ◔ = vòng tròn %, màu theo mức (xanh/vàng/đỏ)
│    X 12% · 3:05   │   C = Claude, X = Codex; 1 hoặc 2 dòng tùy chiều cao taskbar
└───────────────────┘
```

- Một cửa sổ con nhỏ được gắn vào taskbar (`Shell_TrayWnd`), đặt ở vùng trống cạnh khay hệ thống hoặc góc trái (người dùng chọn). Hover hiện tooltip chi tiết, click mở widget đầy đủ.
- Phải tự xử lý các trường hợp: taskbar căn giữa/căn trái, nhiều màn hình, đổi DPI, Explorer khởi động lại (bắt message `TaskbarCreated` để gắn lại), taskbar tự ẩn.
- Rủi ro: cách này dựa vào cấu trúc cửa sổ nội bộ của Explorer, có thể hỏng sau một bản cập nhật Windows. Vì vậy cần có cơ chế dự phòng: nếu gắn không được thì chuyển sang cửa sổ nổi always-on-top đặt sát trên taskbar.

**2. Widget trong Widgets Board** (Win+W), là cách chính thức:

- Hiện thực `IWidgetProvider` (Windows App SDK) bằng C++/WinRT, giao diện viết bằng Adaptive Cards template (JSON). Hỗ trợ 3 kích thước: small (1 provider), medium (2–3 provider), large (kèm lịch prime).
- Cần package identity. Dùng **sparse package** (MSIX trỏ tới exe sẵn có) để exe vẫn chạy kiểu unpacked và giữ nhỏ gọn.
- Widgets Board tự quyết định khi nào làm mới, nên đồng hồ đếm ngược trên widget chỉ chính xác tới vài phút.

## Bố cục widget (kích thước mặc định 320×auto)

```
┌──────────────────────────────────────┐
│ ● Claude Code   Max 5x          ⟳ 1m │   ● xanh = CLI đang chạy
│ 5h     ███████████░░░░░░  68%   1:42 │   đếm ngược tới reset
│ Tuần   ████░░░░░░░░░░░░░  24%  T5 09h│
│ ⏰ prime tiếp: 06:00 mai             │
├──────────────────────────────────────┤
│ ○ Codex         Plus           ⟳ 12m │
│ 5h     ██░░░░░░░░░░░░░░░  12%   3:05 │
│ Tuần   ██████░░░░░░░░░░░  35%  CN 14h│
├──────────────────────────────────────┤
│ ○ Gemini        ~ước tính            │
│ Ngày   ███░░░░░░░░░░░░░░  ~18%  07:00│
└──────────────────────────────────────┘
```

- Màu thanh: < 70% màu trung tính, 70–90% vàng, > 90% đỏ.
- Số liệu `Estimated` có dấu `~` và chữ nghiêng. Số liệu `Unknown` hiện `—` kèm tooltip giải thích lý do.
- Chế độ thu gọn: mỗi provider chỉ còn một dòng (window đang gần giới hạn nhất).
- Click provider: mở chi tiết (lịch prime trong ngày, timeline các window, lỗi gần nhất).

## Thông báo

- Window đạt 80% và 95% (mỗi ngưỡng một lần cho mỗi window).
- Window vừa reset ("Claude: quota 5h đã reset").
- Prime thất bại hoặc bị lệch kế hoạch.

## Nguyên tắc render (Windows)

- Direct2D + DirectWrite, chỉ vẽ lại khi snapshot đổi hoặc khi đồng hồ đếm ngược đổi phút. Không dùng timer 60fps.
- Theo theme sáng/tối của hệ thống và DPI theo từng màn hình (Per-Monitor V2).
- Lưu vị trí, kích thước, chế độ ghim vào config.

## Ghi chú hiện thực (M2)

- Widget desktop dùng `ID2D1HwndRenderTarget` loại **software**: widget chỉ vẽ lại mỗi phút nên CPU không đáng kể, và tránh nạp driver GPU (đo trên máy Intel: render phần cứng làm working set tăng ~70 MB do DLL driver). Private working set đo được ~7 MB.
- Toàn bộ widget là vùng kéo (`HTCAPTION`); chuột phải mở menu. Vị trí lưu vào `config.json` khi thả chuột. Vị trí mặc định neo góc dưới phải vùng làm việc.
- Thông báo dùng balloon của `Shell_NotifyIcon` (`NIF_INFO`, Windows 10/11 hiển thị thành toast). Chưa dùng WinRT `ToastNotificationManager` vì cần AppUserModelID + shortcut/package identity; sẽ chuyển khi có sparse package (M2.5).
- Quy tắc thông báo nằm ở `core/usage/alerts` (có unit test): lần đầu thấy một window thì không báo; vượt nhiều ngưỡng cùng lúc chỉ báo ngưỡng cao nhất; `resets_at` lệch dưới 2 phút không coi là reset.
- **Taskbar mini meter trên Windows 11** (đã kiểm chứng 2026-11-28): cửa sổ **con** của `Shell_TrayWnd` không hiện được, vì lớp XAML (DirectComposition) của taskbar vẽ đè lên mọi cửa sổ con. Vì vậy meter là **popup layered do `Shell_TrayWnd` sở hữu** (owner): owned window luôn nằm trên owner, tự bị hủy khi Explorer tắt; vẽ bằng `UpdateLayeredWindow` (alpha theo pixel).
- Rect của `ReBarWindow32`/`MSTaskSwWClass` **không phản ánh vùng nút ứng dụng** trên Windows 11. Meter đo vị trí thật của các nút (Widgets, Start, Search, ứng dụng) qua **UI Automation**, rồi chọn khoảng trống (`core/util/slot`): ưu tiên khe sát khay hệ thống, không đủ thì khe khác đủ rộng (ví dụ bên trái, sau nút Widgets). Không còn chỗ thì ẩn meter và hiện tray icon.
- Đo lại khi có cửa sổ top-level hiện/ẩn/hủy (`SetWinEventHook`, debounce 1s) và mỗi phút. Taskbar tự ẩn: meter ẩn, tray icon hiện.
- Settings: hiện là menu chuột phải (Hiện widget, Luôn nằm trên, Thu gọn, Khởi động cùng Windows, Mở thư mục cấu hình). Cửa sổ Settings đầy đủ làm cùng UI lịch ở M3.
