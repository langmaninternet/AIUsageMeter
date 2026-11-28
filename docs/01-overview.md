# 01. Tổng quan

## Vấn đề

Người dùng nhiều AI CLI theo gói thuê bao (Claude Pro/Max, ChatGPT Plus/Pro cho Codex, Gemini…) gặp ba vấn đề:

1. **Không biết còn bao nhiêu quota.** Mỗi CLI có cách xem riêng (`/usage`, `/status`…), phải mở từng cái.
2. **Không biết khi nào reset.** Cửa sổ giới hạn 5 giờ của Claude/Codex bắt đầu tính **từ tin nhắn đầu tiên**, nên giờ reset trôi theo thời điểm bắt đầu làm việc.
3. **Giờ reset rơi vào lúc bất tiện.** Ví dụ: bắt đầu lúc 9:00, hết quota lúc 11:00, đến 14:00 mới reset, mất 3 tiếng giữa ngày làm việc.

## Giải pháp

Một widget nhỏ luôn hiện trên desktop:

- **Meter**: thanh % đã dùng cho từng provider và từng window (5h / tuần / ngày), đồng hồ đếm ngược tới giờ reset, chấm báo CLI nào đang chạy.
- **Scheduler**: tự gửi `hi` (model rẻ nhất) vào giờ đã tính, để mở window sớm và đặt giờ reset vào chỗ có lợi. Ví dụ: mồi lúc 6:00, window chạy 6:00–11:00; bắt đầu làm lúc 9:00, dùng hết quota tới 11:00 thì được reset ngay, có window mới 11:00–16:00.

## Mục tiêu

| Mục tiêu | Chỉ tiêu |
|----------|----------|
| Nhỏ gọn | Exe Windows < 2 MB, RAM idle < 20 MB, CPU idle ~0% |
| Chính xác | Ưu tiên số liệu chính thức từ provider; số ước tính phải ghi rõ "ước tính" |
| Riêng tư | Không telemetry, không server trung gian, token không rời khỏi máy |
| Tin cậy | Lịch prime vẫn chạy khi app đóng (nhờ scheduler của hệ điều hành) |

## Không làm (ít nhất ở v1)

- Không tính chi phí API (đã có ccusage và các công cụ khác làm việc này). Có thể thêm sau.
- Không proxy hay chặn request của CLI.
- Không lách giới hạn. Scheduler chỉ chọn **thời điểm bắt đầu** window bằng một request hợp lệ của chính người dùng, không tăng tổng quota.

## Người dùng mục tiêu

Developer dùng 1–3 AI CLI hằng ngày theo gói thuê bao, chủ yếu trên Windows và macOS.

## Tên sản phẩm

Tên mã trong code: **AIUsageMeter** (namespace `aum`). Các ứng viên cho tên sản phẩm:

| Tên | Ý nghĩa | Nhận xét |
|-----|---------|----------|
| **TokenTide** ⭐ | Thủy triều token: lên xuống theo chu kỳ, có "bảng con nước" dự báo trước | Hợp cả hai tính năng (meter + lịch reset), dễ nhớ, dễ làm logo |
| QuotaPulse | Nhịp đập của quota | Ngắn, gợi cảm giác real-time |
| ResetClock | Đồng hồ reset | Rất rõ nghĩa nhưng hơi khô |
| LimitLens | Ống kính soi giới hạn | Nhấn mạnh phần meter, không thể hiện scheduler |
| Cadence | Nhịp đều | Nhấn mạnh phần lập lịch, hơi chung chung |

Đề xuất: **TokenTide**. Trước khi chốt cần kiểm tra trùng tên trên GitHub, Microsoft Store, App Store, Google Play và tên miền.
