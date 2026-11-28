# 02. Kiến trúc

## Tổng thể

```
┌──────────────── Platform shell (Win/src/ui + Win/src/platform; sau này Mac/) ─────────────────────┐
│  UI (widget, tray, notification)        Platform services (hiện thực interface của core)          │
│        ▲                                 IHttpClient · ICredentialStore · IProcessScanner         │
│        │ snapshot                        IOsScheduler · IFileWatcher · ICommandRunner             │
└────────┼──────────────────────────────────────────────▲───────────────────────────────────────────┘
         │                                              │ inject
┌────────┴──────────────── Win/src/core (C++20, không phụ thuộc OS) ─────────────────────────────────┐
│  UsageService ──► IProvider[] (Claude, Codex, Gemini, …) ──► UsageSnapshot                         │
│  PrimeScheduler ──► PrimePlan ──► IOsScheduler / ICommandRunner                                    │
│  Config (JSON) · Logger · Clock                                                                    │
└────────────────────────────────────────────────────────────────────────────────────────────────────┘
```

**Vị trí code:** không có thư mục `Core/` riêng ở gốc repo. Phần logic dùng chung nằm ở `Win/src/core/`, vì Windows được làm trước. Khi làm Mac, `Mac/` sẽ tham chiếu thư mục này qua CMake. Chỉ tách thành thư mục riêng nếu sau này thật sự cần, và phải ghi lại bằng ADR.

**Quy tắc phụ thuộc:** `core/` không include header của OS. Shell phụ thuộc `core/`, không có chiều ngược lại.

## Module của `core/`

| Module | Trách nhiệm |
|--------|-------------|
| `model/` | `ProviderId`, `UsageWindow`, `UsageSnapshot`, `PrimePlan`. Struct thuần, có (de)serialize JSON |
| `providers/` | Mỗi CLI một class hiện thực `IProvider`. Xem [03-providers.md](03-providers.md) |
| `usage/` | `UsageService`: poll provider theo chu kỳ, gộp kết quả, phát sự kiện khi có thay đổi |
| `scheduler/` | `PrimeScheduler`: tính lịch prime, đồng bộ xuống OS scheduler. Xem [04-scheduler.md](04-scheduler.md) |
| `config/` | Đọc/ghi `config.json` (danh sách provider, lịch làm việc, giao diện) |
| `platform/` | Chỉ chứa interface (`IHttpClient`, …). Hiện thực nằm ở `Win/src/platform/` (sau này `Mac/`) |
| `util/` | Thời gian, JSONL reader dạng stream, log |

## Model dữ liệu chính

```cpp
namespace aum {

enum class WindowKind { Session5h, Weekly, WeeklyModel, Daily, Monthly };
enum class Confidence { Official, Estimated, Unknown };

struct UsageWindow {
    WindowKind kind;
    std::string label;                                 // "5h", "Tuần", "Tuần · Opus"
    std::optional<double> usedPercent;                 // 0..100
    std::optional<std::chrono::sys_seconds> resetsAt;  // UTC
    std::optional<std::chrono::sys_seconds> startedAt;
    Confidence confidence;
};

struct ProviderStatus {
    ProviderId id;
    bool installed;             // tìm thấy CLI / thư mục dữ liệu
    bool authenticated;
    int runningProcesses;       // số process CLI đang chạy
    std::string plan;           // "Max 5x", "Plus"… nếu biết
    std::vector<UsageWindow> windows;
    std::chrono::sys_seconds fetchedAt;
    std::optional<Error> lastError;
};

struct UsageSnapshot { std::vector<ProviderStatus> providers; };

struct IProvider {
    virtual ~IProvider() = default;
    virtual ProviderId id() const = 0;
    virtual std::expected<ProviderStatus, Error> fetch(const FetchContext&) = 0;
    virtual std::expected<void, Error> prime(const PrimeOptions&) = 0;  // gửi "hi" (thêm ở M3)
    virtual ProviderCapabilities capabilities() const = 0;              // hỗ trợ prime? có số chính thức?
    virtual ProcessQuery processQuery() const = 0;                      // cách nhận biết process của CLI
};

}  // namespace aum
```

## Luồng dữ liệu

1. **Khởi động:** shell tạo platform services, nạp `Config`, đăng ký các provider đang bật.
2. **Poll:** `UsageService` gọi `fetch()` trên luồng nền. Chu kỳ thích ứng: 60s khi có CLI đang chạy, 5 phút khi idle, và poll ngay khi file watcher thấy JSONL thay đổi (có debounce 2s).
3. **Hiển thị:** snapshot được đẩy lên UI thread (Win: `PostMessage`; Mac: main queue). UI chỉ render, không chứa logic.
4. **Scheduler:** khi config hoặc snapshot thay đổi, `PrimeScheduler` tính lại `PrimePlan` và đồng bộ các task xuống OS scheduler.
5. **Prime:** OS scheduler chạy `aum.exe --prime <provider>` (chế độ headless, không mở UI). Lệnh này gọi `IProvider::prime()`, ghi log, rồi thoát.

## Một binary, hai chế độ

`aum.exe` (Win) hoặc `aum` CLI helper (Mac):

- Không có tham số: chạy app widget (single instance, dùng named mutex).
- `--prime <provider>`: prime headless rồi thoát. OS scheduler gọi chế độ này.
- `--status [--json]`: in snapshot ra stdout, tiện debug và viết script.

## Dependency dự kiến

| Thư viện | Lý do | Ghi chú |
|----------|-------|---------|
| (không có) JSON lib | Tự viết `aum::json` tối giản | Xem [ADR 0002](adr/0002-json-test-cpp-standard.md) |
| (không có) test framework | Harness tối giản `Win/tests/test.h` | Xem [ADR 0002](adr/0002-json-test-cpp-standard.md) |
| (không có) HTTP lib | Dùng WinHTTP / NSURLSession / OkHttp qua `IHttpClient` | Giữ binary nhỏ, tự dùng TLS và proxy của hệ thống |

## Lưu trữ

| Nền tảng | Vị trí |
|----------|--------|
| Windows | `%APPDATA%\AIUsageMeter\config.json`, `%LOCALAPPDATA%\AIUsageMeter\logs\` |
| macOS | `~/Library/Application Support/AIUsageMeter/`, `~/Library/Logs/AIUsageMeter/` |

Lịch sử usage (để vẽ biểu đồ sau này) lưu dạng JSONL theo ngày, xoay vòng sau 90 ngày.

## Ghi chú hiện thực (M1)

- Interface platform hiện có trong `core/platform/platform.h`: `IHttpClient`, `ICredentialStore`, `IProcessScanner`, `IEnvironment`, `IClock`. `IOsScheduler`, `ICommandRunner` thêm ở M3; `IFileWatcher` thêm khi làm poll theo file ở M2.
- Đọc file JSONL dùng `std::filesystem`/`fstream` ngay trong core (C++ chuẩn, chạy được trên cả Win và Mac), không qua interface.
- `IProvider::fetch()` luôn trả `ProviderStatus` (lỗi nằm trong `lastError`), không trả `std::expected`, để UI vẫn hiện được phần dữ liệu còn lấy được (ví dụ số ước tính khi endpoint lỗi).
- Claude: endpoint live (5 phút/lần, back-off khi lỗi, `core/usage/live_gate.h`) → cache `~/.claude.json` → ước tính từ JSONL (`Estimated`); lấy nguồn mới nhất. Codex: endpoint `wham/usage` hoặc session JSONL, lấy nguồn mới hơn; với JSONL chỉ đọc phần cuối (1 MB) của tối đa 12 file session mới nhất trong 9 thư mục ngày gần nhất. Cách đọc `~/.claude.json` và endpoint Codex học từ dự án JProject.
- Process: Claude Code = `claude.exe` trừ bản Claude Desktop (đường dẫn chứa `AnthropicClaude`); Codex = `codex.exe` (không tính `codex-*.exe` phụ trợ); với `node.exe` thì xét command line.
