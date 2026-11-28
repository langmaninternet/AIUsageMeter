# 04. Scheduler: căn giờ reset theo kế hoạch

## Ý tưởng

Với Claude Code và Codex, window 5 giờ **bắt đầu từ request đầu tiên** sau khi window trước hết hạn. Gửi một request tối thiểu (`hi`) vào giờ đã chọn sẽ cố định giờ bắt đầu window, và vì vậy cố định giờ reset.

Ví dụ, làm việc 9:00–18:00, window L = 5h:

| | Các window | Số window chạm giờ làm |
|---|---|---|
| Không prime | 9:00–14:00, 14:00–19:00 | 2 |
| Prime lúc 6:00 | 6:00–11:00, 11:00–16:00, 16:00–21:00 | **3** |

Tổng quota không tăng. Người dùng chỉ được dùng quota của window đầu sớm hơn và nhận reset khi đang làm việc thay vì lúc đã nghỉ.

## Input

```jsonc
{
  "schedule": {
    "timezone": "Asia/Ho_Chi_Minh",
    "workdays": {
      "mon-fri": { "start": "09:00", "end": "18:00" },
      "sat": null                          // null = không prime
    },
    "providers": {
      "claude": {
        "enabled": true,
        "mode": "auto",                    // auto | manual
        "firstResetAfter": "02:00",        // auto: reset đầu tiên sau giờ bắt đầu làm bao lâu
        "manualResets": ["11:00", "16:00"],// manual: giờ reset mong muốn
        "chain": true,                     // prime tiếp ngay tại mỗi mốc reset trong giờ làm
        "model": "haiku",
        "prompt": "hi"
      }
    }
  }
}
```

## Thuật toán lập kế hoạch

Với mỗi ngày làm việc, mỗi provider có `capabilities().canPrime`:

```
L        = độ dài window (5h, đọc từ provider)
W0, W1   = giờ bắt đầu, kết thúc làm việc
T1       = (auto) W0 + firstResetAfter   |  (manual) manualResets[0]
Resets   = [T1, T1+L, T1+2L, …] cho tới khi < W1   (manual: lấy đúng danh sách người dùng nhập)

Prime đầu ngày:   P0 = T1 − L                  → mở window kết thúc tại T1
Prime nối (chain): Pk = Resets[k-1] + 1 phút   → mở window mới ngay khi reset,
                                                  kể cả khi người dùng đang nghỉ trưa
```

Ràng buộc và xử lý:

1. **P0 rơi vào lúc window cũ còn hiệu lực** (ví dụ làm khuya hôm trước): request `hi` sẽ chỉ tính vào window cũ, không mở window mới. Trước P0, nếu snapshot cho biết `resetsAt > P0` thì dời prime tới `resetsAt + 1 phút` và cảnh báo "lệch kế hoạch X phút".
2. **Chain khi người dùng vừa dùng xong:** nếu tại Pk đã có window mới (do người dùng tự gõ), bỏ qua lần prime đó. Prime khi đó vô hại nhưng không cần thiết.
3. **Quota tuần sắp hết** (> 95%): không prime, chỉ thông báo.
4. **Provider có reset cố định** (Gemini, Copilot): không lập lịch, UI ẩn tùy chọn prime.

## Calibration

Giờ bắt đầu window thực tế có thể bị làm tròn (ví dụ xuống đầu giờ). ⚠️ Cần xác minh cho từng provider. Sau mỗi lần prime:

1. Đọc lại `resetsAt` (Claude: usage endpoint; Codex: event `token_count` mới).
2. Ghi `observedStart = resetsAt − L` và độ lệch `observedStart − primeTime`.
3. Sau ≥ 3 mẫu, suy ra quy luật làm tròn (`none` / `floorHour` / …) và lưu vào `state.json`. Từ đó planner tính P0 theo quy luật này. Ví dụ với `floorHour`: muốn window 6:00–11:00 thì prime lúc 6:05 vẫn ra đúng kết quả, và tránh được rủi ro prime lúc 5:59 rơi sang 5:00.

## Thực thi

Lịch được **đồng bộ xuống scheduler của hệ điều hành** để vẫn chạy khi app đã đóng:

| Nền tảng | Cơ chế | Ghi chú |
|----------|--------|---------|
| Windows | Task Scheduler qua COM `ITaskService`, folder `\AIUsageMeter\` | `WakeToRun` + `StartWhenAvailable`; chạy với quyền user hiện tại, không cần admin |
| macOS | LaunchAgent `~/Library/LaunchAgents/…plist` với `StartCalendarInterval` | launchd không tự đánh thức máy; muốn đánh thức cần `pmset` (quyền root). Ghi rõ giới hạn này trên UI |

Mỗi task chạy `aum.exe --prime <provider> --plan-id <id>`. Chế độ headless:

1. Kiểm tra lại điều kiện (ràng buộc 1–3 ở trên) ngay lúc chạy.
2. Nếu trễ hơn `maxLateness` (mặc định 120 phút) so với giờ dự kiến, ví dụ do máy tắt, thì bỏ qua và ghi log.
3. Chạy lệnh prime qua `ICommandRunner`, timeout 60s, thử lại 3 lần (sau 1, 2, 4 phút) nếu lỗi mạng.
4. Calibration, ghi kết quả vào `prime-log.jsonl`, gửi notification nếu thất bại.

`PrimeScheduler` dùng chiến lược **reconcile**: mỗi lần tính lại kế hoạch thì so sánh với các task đang có trong folder `\AIUsageMeter\`, rồi thêm, sửa, xóa cho khớp. Không xóa task nằm ngoài folder này.

## Rủi ro

- **Máy ngủ hoặc wake timer bị tắt** (thường gặp khi laptop chạy pin): prime bị lỡ. Giảm thiểu: `StartWhenAvailable` và UI cảnh báo khi phát hiện wake timer bị tắt.
- **Điều khoản sử dụng:** prime là request hợp lệ, gửi bằng tài khoản của chính người dùng, với tần suất rất thấp (vài lần/ngày). Không chạy prime theo vòng lặp dày đặc. Planner giới hạn tối đa 6 lần prime/ngày/provider.
- **Định dạng CLI thay đổi:** lệnh prime được cấu hình được (template), người dùng sửa được mà không cần chờ bản cập nhật.
