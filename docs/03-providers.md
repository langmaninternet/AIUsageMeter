# 03. Providers

Mỗi AI CLI là một `IProvider`. Bảng dưới tóm tắt các nguồn dữ liệu đã biết. **Đây đều là định dạng/endpoint không chính thức, phải kiểm chứng lại trên máy thật trước khi code** và ghi phiên bản CLI vào mục "Đã kiểm chứng".

## Tổng hợp

| Provider | Window giới hạn | Nguồn số liệu chính thức | Nguồn dự phòng | Prime được? |
|----------|-----------------|--------------------------|----------------|-------------|
| Claude Code | 5h (tính từ tin nhắn đầu), tuần, tuần theo model | OAuth usage endpoint | Tự tính từ `~/.claude/projects/**/*.jsonl` | ✅ `claude -p` |
| Codex CLI | 5h (primary), tuần (secondary) | Sự kiện `rate_limits` trong session JSONL | — | ✅ `codex exec` |
| Gemini CLI | Theo ngày (reset giờ cố định) | ⚠️ cần xác minh | Đếm request trong log/telemetry local | ❌ không có lợi |
| GitHub Copilot CLI | Theo tháng (premium requests) | ⚠️ cần xác minh (API GitHub) | — | ❌ không có lợi |

"Prime không có lợi" nghĩa là reset rơi vào giờ cố định theo lịch, việc gửi `hi` sớm không dời được giờ reset.

## Claude Code

**Phát hiện cài đặt:** có thư mục `~/.claude/` hoặc `claude` nằm trong PATH.

**Credential (chỉ đọc):**
- Windows/Linux: `~/.claude/.credentials.json`, trường `claudeAiOauth.accessToken`, `expiresAt`, `subscriptionType`.
- macOS: Keychain, service `Claude Code-credentials`. ⚠️ cần xác minh tên service.
- Token hết hạn: **không tự refresh** (tránh ghi đè credential của CLI). Hiện trạng thái "Mở Claude Code để làm mới đăng nhập". Có thể xem xét lại sau.

**Nguồn chính: OAuth usage endpoint** ⚠️ cần xác minh
- `GET https://api.anthropic.com/api/oauth/usage`, header `Authorization: Bearer <token>`, `anthropic-beta: oauth-2025-04-20`.
- Response dự kiến có `five_hour`, `seven_day`, `seven_day_opus`/`seven_day_sonnet`, mỗi trường gồm `utilization` (%) và `resets_at` (ISO 8601). Đây cũng là nguồn dữ liệu của lệnh `/usage` trong Claude Code.
- Poll tối đa 1 lần/phút để tránh bị rate limit.

**Nguồn dự phòng: JSONL local** (không cần mạng, độ tin cậy `Estimated`)
- `~/.claude/projects/<project-slug>/<session-id>.jsonl`: mỗi dòng là một event; message của assistant có `timestamp` và `message.usage` (`input_tokens`, `output_tokens`, `cache_creation_input_tokens`, `cache_read_input_tokens`).
- Tái dựng window 5h: sắp xếp event theo thời gian; window mới bắt đầu ở event đầu tiên sau khi window trước hết hạn. ⚠️ Cần xác minh giờ bắt đầu có bị làm tròn xuống đầu giờ hay không.
- Không suy ra được % chính xác vì không biết hạn mức tuyệt đối của gói. Chỉ hiển thị token đã dùng và giờ reset ước tính.
- Đọc tăng dần: lưu offset của từng file, chỉ đọc phần mới thêm.

**Prime:** `claude -p "hi" --model haiku` (model rẻ nhất), timeout 60s. Sau khi xong, gọi lại usage endpoint để ghi nhận `resets_at` thực tế (xem phần calibration trong [04-scheduler.md](04-scheduler.md)).

**Process:** `claude.exe` (bản native) hoặc `node` có command line chứa `@anthropic-ai/claude-code`.

## Codex CLI

**Phát hiện cài đặt:** có thư mục `~/.codex/` (hoặc `$CODEX_HOME`).

**Nguồn chính: session JSONL** ⚠️ cần xác minh
- `~/.codex/sessions/YYYY/MM/DD/rollout-*.jsonl`. Event `token_count` chứa `rate_limits.primary` / `rate_limits.secondary`, mỗi cái có `used_percent`, `window_minutes`, `resets_in_seconds` (hoặc `resets_at`).
- Lấy event `token_count` mới nhất trên toàn bộ session. `resetsAt = timestamp_event + resets_in_seconds`.
- Số liệu chỉ mới bằng lần cuối Codex chạy. UI hiện "cập nhật X phút trước". Nếu `resetsAt` đã qua thì coi window đã reset (0%).

**Prime:** `codex exec "hi"` với model/reasoning effort thấp nhất. ⚠️ Cần xác minh cờ chọn model.

**Process:** `codex.exe` hoặc `node` có command line chứa `@openai/codex`.

## Gemini CLI ⚠️ cần nghiên cứu

- Dữ liệu ở `~/.gemini/`. Quota gói miễn phí/Code Assist tính theo request/ngày (và theo phút), reset theo giờ cố định.
- Hướng làm: đếm request từ log local hoặc OpenTelemetry local (nếu người dùng bật). Hiển thị dạng `Estimated`.
- Không hỗ trợ prime.

## Thêm provider mới

1. Tạo `Win/src/core/providers/<name>/`, hiện thực `IProvider`.
2. Khai báo `capabilities()` (có số chính thức? prime được không? loại window gì?).
3. Thêm fixture giả vào `Win/tests/fixtures/<name>/` và viết test parse.
4. Cập nhật bảng tổng hợp ở trên và mục "Đã kiểm chứng".

## Đã kiểm chứng

| Provider | Phiên bản CLI | Ngày | Ghi chú |
|----------|---------------|------|---------|
| _(chưa có)_ | | | |
