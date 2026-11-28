# 07. Roadmap

| Milestone | Nội dung | Tiêu chí hoàn thành |
|-----------|----------|---------------------|
| **M0: Thiết kế** | Bộ docs này; kiểm chứng định dạng dữ liệu của Claude Code và Codex trên máy thật | Bảng "Đã kiểm chứng" trong [03-providers.md](03-providers.md) có ít nhất 2 dòng; xong ADR 0001–0002 |
| **M1: Core + CLI** ✅ | CMake/vcpkg, `Win/src/core/` với provider Claude và Codex, `aum --status --json` | Unit test parse fixture pass; chạy `--status` trên máy thật ra số liệu đúng |
| **M2: Widget Windows** 🚧 (đã có widget desktop, tray động, toast ngưỡng, taskbar mini meter; còn kiểm chứng 24h và khởi động lại Explorer) | Taskbar mini meter, widget desktop Direct2D, tray, `DisplayManager` (chế độ hiển thị linh động), poll thích ứng, toast ngưỡng | Exe < 2 MB, RAM idle < 20 MB, chạy ổn 24h; mini meter vẫn hiện sau khi khởi động lại Explorer; tắt mọi widget thì tray icon tự hiện |
| **M2.5: Widgets Board** | `WidgetProvider` (Adaptive Cards, 3 kích thước), sparse MSIX | Widget xuất hiện trong bảng Win+W và tự cập nhật |
| **M3: Scheduler Windows** | Planner, reconcile với Task Scheduler, `--prime`, calibration, UI cài đặt lịch | 5 ngày làm việc liên tiếp có giờ reset lệch ≤ 5 phút so với kế hoạch |
| **M4: macOS** | Menu bar + WidgetKit + LaunchAgent | Tương đương M2 + M3 trên Mac |
| **M5: Provider mở rộng** | Gemini CLI, Copilot CLI (dạng `Estimated`) | — |
| **Sau này** | iOS, Android | Tính sau |

## Việc cần làm ngay (M0)

- [ ] Chốt tên sản phẩm ([01-overview.md](01-overview.md#tên-sản-phẩm))
- [x] Kiểm chứng response của Claude OAuth usage endpoint và cấu trúc JSONL
- [x] Kiểm chứng event `token_count` / `rate_limits` của Codex
- [ ] Kiểm chứng window 5h có làm tròn giờ bắt đầu hay không (Codex: không thấy làm tròn; Claude: nghi làm tròn 10 phút, mới 1 mẫu, để calibration ở M3 xác nhận)
- [x] Chọn thư viện JSON: tự viết, không dependency ([ADR 0002](adr/0002-json-test-cpp-standard.md))
