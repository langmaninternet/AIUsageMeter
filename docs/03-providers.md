# 03. Providers

Mỗi AI CLI là một `IProvider`. Bảng dưới tóm tắt các nguồn dữ liệu đã biết. **Đây đều là định dạng/endpoint không chính thức, phải kiểm chứng lại trên máy thật trước khi code** và ghi phiên bản CLI vào mục "Đã kiểm chứng".

## Tổng hợp

| Provider | Window giới hạn | Nguồn số liệu chính thức | Nguồn dự phòng | Prime được? |
|----------|-----------------|--------------------------|----------------|-------------|
| Claude Code | 5h (tính từ tin nhắn đầu), tuần, tuần theo model | OAuth usage endpoint ✅ | Cache `~/.claude.json` ✅, rồi tự tính từ `~/.claude/projects/**/*.jsonl` | ✅ `claude -p` |
| Codex CLI | 5h (primary), tuần (secondary) | Endpoint `wham/usage` ✅ | Sự kiện `rate_limits` trong session JSONL ✅ | ✅ `codex exec` |
| Gemini CLI | Theo ngày (reset giờ cố định) | ⚠️ cần xác minh | Đếm request trong log/telemetry local | ❌ không có lợi |
| GitHub Copilot CLI | Theo tháng (premium requests) | ⚠️ cần xác minh (API GitHub) | — | ❌ không có lợi |

"Prime không có lợi" nghĩa là reset rơi vào giờ cố định theo lịch, việc gửi `hi` sớm không dời được giờ reset.

## Claude Code

**Phát hiện cài đặt:** có thư mục `~/.claude/` hoặc `claude` nằm trong PATH.

**Credential (chỉ đọc):**
- Windows/Linux: `~/.claude/.credentials.json`, object `claudeAiOauth` gồm `accessToken`, `refreshToken`, `expiresAt` (**epoch mili giây**), `refreshTokenExpiresAt`, `scopes[]`, `subscriptionType` (ví dụ `pro`, `max`, `team`), `rateLimitTier`, `accountUuid`, `organizationUuid`. ✅ đã kiểm chứng (Win).
- macOS: Keychain, service `Claude Code-credentials`. ⚠️ cần xác minh tên service.
- Token hết hạn: **không tự refresh** (tránh ghi đè credential của CLI). Hiện trạng thái "Mở Claude Code để làm mới đăng nhập". Có thể xem xét lại sau.

**Nguồn chính: OAuth usage endpoint** ✅ đã kiểm chứng
- `GET https://api.anthropic.com/api/oauth/usage`, header `Authorization: Bearer <token>`, `anthropic-beta: oauth-2025-04-20`. Trả HTTP 200 + JSON.
- Các trường dùng được: `five_hour`, `seven_day`, `seven_day_opus`, `seven_day_sonnet` (có thể `null`), mỗi trường là object `{ "utilization": 50.0, "resets_at": "2026-11-28T07:50:00.668350+00:00", … }`. `utilization` là % (0..100), `resets_at` là ISO 8601 có phần lẻ giây (micro giây) và offset.
- Response còn nhiều trường khác (`extra_usage`, `limits[]`, `spend`, nhiều trường mã nội bộ luôn `null`). Parser **chỉ đọc 4 trường trên, bỏ qua mọi trường lạ**, trường `null` coi như window không áp dụng.
- `limits[]` (`kind`: `session`/`weekly_all`, `percent`, `resets_at`, `is_active`) là bản trùng lặp dạng mảng; chưa dùng.
- **Nhịp gọi** (học từ JProject): 5 phút/lần sau khi thành công hoặc khi không có token; lỗi (mạng, 401, 429, 5xx) thì chờ 5, 10, 20, 40, rồi 60 phút. Bấm "Refresh" được gọi ngay nhưng tối đa 1 lần/phút. Đã thấy HTTP 429 khi gọi 1 lần/phút (Claude Code và app khác cũng gọi endpoint này).
- Chỉ dùng token còn hạn > 60 giây.
- Thư mục dữ liệu: `$CLAUDE_CONFIG_DIR` nếu có, ngược lại `~/.claude` (credential, `projects/`); file `.claude.json` nằm ở `$CLAUDE_CONFIG_DIR/.claude.json` hoặc `~/.claude.json`.

**Nguồn dự phòng 1: cache `~/.claude.json`** ✅ đã kiểm chứng (cách JProject dùng)
- Claude Code tự ghi `cachedUsageUtilization = { "fetchedAtMs": …, "utilization": { "five_hour": {…}, "seven_day": {…} } }` (cùng dạng response của endpoint) mỗi khi nó đọc usage. Không cần mạng; độ tươi theo `fetchedAtMs`.
- `oauthAccount` cho tên gói chính xác hơn `subscriptionType`: `organizationType` (`claude_team`) + `seatTier` (`team_standard`) → "Team Standard"; `userRateLimitTier` kết thúc bằng `5x`/`20x` → "Max 5x"/"Max 20x". Không đọc/hiển thị email, tên.
- App lấy nguồn **mới hơn** giữa câu trả lời live và cache. Window có `resets_at` đã qua coi như đã reset.

**Nguồn dự phòng 2: JSONL local** (không cần mạng, độ tin cậy `Estimated`)
- `~/.claude/projects/<project-slug>/<session-id>.jsonl` (và `…/<session-id>/subagents/*.jsonl`): mỗi dòng là một event; dòng có `"type":"assistant"` có `timestamp` (ISO 8601, UTC, mili giây), `message.id`, `message.model` và `message.usage` (`input_tokens`, `output_tokens`, `cache_creation_input_tokens`, `cache_read_input_tokens`). ✅
- **Một message được ghi thành nhiều dòng** (mỗi content block một dòng, cùng `message.id`, cùng `usage`). Khi cộng token phải **dedup theo `message.id`**.
- JSONL chỉ thấy hoạt động **trên máy này**; quota 5h còn bị tiêu bởi claude.ai web/app và máy khác, nên số tự tính luôn chỉ là ước tính.
- Tái dựng window 5h: sắp xếp event theo thời gian; window mới bắt đầu ở event đầu tiên sau khi window trước hết hạn. ⚠️ Cần xác minh giờ bắt đầu có bị làm tròn xuống đầu giờ hay không.
- Không suy ra được % chính xác vì không biết hạn mức tuyệt đối của gói. Chỉ hiển thị token đã dùng và giờ reset ước tính.
- Đọc tăng dần: lưu offset của từng file, chỉ đọc phần mới thêm.

**Prime:** `claude -p "hi" --model haiku` (model rẻ nhất), timeout 60s. Sau khi xong, gọi lại usage endpoint để ghi nhận `resets_at` thực tế (xem phần calibration trong [04-scheduler.md](04-scheduler.md)).

**Process:** `claude.exe` (bản native) hoặc `node` có command line chứa `@anthropic-ai/claude-code`.

## Codex CLI

**Phát hiện cài đặt:** có thư mục `~/.codex/` (hoặc `$CODEX_HOME`).

**Nguồn chính: endpoint live** ✅ đã kiểm chứng (cách JProject dùng, cũng là nguồn của `/status` trong Codex)
- `GET https://chatgpt.com/backend-api/wham/usage`, header `Authorization: Bearer <tokens.access_token>` và `ChatGPT-Account-Id: <tokens.account_id>` từ `~/.codex/auth.json` (chỉ đọc). Chỉ khi `auth_mode` là ChatGPT và JWT còn hạn > 60 giây (đọc claim `exp`, không xác minh chữ ký). Không bao giờ tự refresh token.
- Response: `{ "plan_type": "plus", "rate_limit": { "primary_window": { "used_percent": 100, "limit_window_seconds": 18000, "reset_after_seconds": 924, "reset_at": 1795854778 }, "secondary_window": {…} }, "credits": {…}, … }`. `reset_at` là epoch giây.
- Nhịp gọi giống Claude (5 phút, back-off). App lấy nguồn mới hơn giữa endpoint và session JSONL.

**Nguồn dự phòng: session JSONL** ✅ đã kiểm chứng
- `~/.codex/sessions/YYYY/MM/DD/rollout-*.jsonl`. Dòng `{"timestamp": "...Z", "type": "event_msg", "payload": {"type": "token_count", "info": {...}, "rate_limits": {...}}}`.
- `rate_limits` = `{ "limit_id": "codex", "primary": {...}, "secondary": {...}, "plan_type": "plus", "credits": {...}, … }`. `primary`/`secondary` = `{ "used_percent": 64.0, "window_minutes": 300, "resets_at": 1795854778 }` với `resets_at` là **epoch giây** (bản cũ hơn có thể dùng `resets_in_seconds`, parser hỗ trợ cả hai: `resetsAt = timestamp_event + resets_in_seconds`).
- **Có event `limit_id` khác `"codex"`** (ví dụ `"premium"`) với `primary`/`secondary` = `null`. Chỉ nhận event có `limit_id == "codex"` (hoặc thiếu `limit_id`) và `primary` khác `null`.
- Phân loại window theo `window_minutes` (300 → 5h, 10080 → tuần), không theo tên `primary`/`secondary`.
- Lấy event hợp lệ có `timestamp` mới nhất trong các file session gần đây (theo mtime). Không cần đọc toàn bộ lịch sử.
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
| Claude Code | 2.1.332 (Win, VS Code extension) | 2026-11-28 | Credential file, OAuth usage endpoint, JSONL assistant event. Giờ reset quan sát `07:50:00` chẵn: nghi làm tròn giờ bắt đầu window xuống 10 phút, **mới 1 mẫu**, để calibration xác nhận |
| Codex CLI | 0.171.0-alpha.13.2 (Win) | 2026-11-28 | `token_count.rate_limits`; `resets_at` epoch giây, không thấy làm tròn (giá trị lệch ±1 giây giữa các event). Endpoint `wham/usage` trả HTTP 200 |
| Claude Code | 2.1.332 (Win) | 2026-11-28 | `~/.claude.json`: `cachedUsageUtilization`, `oauthAccount` |
