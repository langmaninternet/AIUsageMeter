# AGENTS.md

Hướng dẫn cho AI coding agent (Claude Code, Codex, Gemini CLI, Copilot…) và người mới làm việc với repo này.

## Dự án là gì

**AIUsageMeter** (tên mã; tên sản phẩm chưa chốt, xem [docs/01-overview.md](docs/01-overview.md#tên-sản-phẩm)) là một app nhỏ kiểu desktop widget:

1. **Meter**: hiển thị mức sử dụng (usage/quota) của các AI CLI trên máy: Claude Code, Codex CLI, Gemini CLI…, kèm thời điểm reset của từng cửa sổ giới hạn (5 giờ, tuần, ngày).
2. **Scheduler**: đặt lịch tự gửi một prompt tối thiểu ("hi") vào đúng giờ, để "mồi" (prime) cửa sổ giới hạn, giúp giờ reset rơi vào thời điểm đã tính trước.

## Trạng thái hiện tại

**Đang làm bản Windows.** M0 (kiểm chứng) và M1 (core + `aum --status`) đã xong; xem tiến độ ở [docs/07-roadmap.md](docs/07-roadmap.md). Mọi quyết định nằm trong [docs/](docs/). Khi được giao việc:

- Đọc [docs/README.md](docs/README.md) trước để biết tài liệu nào liên quan.
- Thiết kế trước, code sau. Thay đổi kiến trúc phải cập nhật docs (hoặc thêm ADR trong `docs/adr/`) trong cùng commit.

## Cấu trúc repo

```
Win/       App Windows: Win32 + Direct2D, tray, Task Scheduler (ưu tiên làm đầu tiên)
  src/core/  Logic C++ không phụ thuộc OS (provider, model, scheduler, config)
Mac/       App macOS: menu bar + WidgetKit, dùng lại Win/src/core (sau)
IOS/       Tính sau
Android/   Tính sau
docs/      Tài liệu thiết kế, xem docs/README.md
```

## Nguyên tắc kỹ thuật

- **Nhỏ gọn là yêu cầu chính.** Mục tiêu: file exe Windows < 2 MB, RAM lúc idle < 20 MB, CPU ~0% khi idle. Không dùng Qt/Electron/.NET. Mỗi dependency mới cần được nêu lý do trong docs.
- **`Win/src/core/` là C++ chuẩn thuần, không gọi API của hệ điều hành** (không include `<windows.h>`), để Mac dùng lại được. Mọi thứ phụ thuộc OS (HTTP, đọc credential, liệt kê process, lập lịch, UI) đi qua interface khai báo trong `core/platform/`, hiện thực ở `Win/src/platform/`.
- **Build:** CMake ≥ 3.25, vcpkg manifest mode (hiện chưa có dependency). Chuẩn **C++23** (để có `std::expected`, xem [ADR 0002](docs/adr/0002-json-test-cpp-standard.md)). Trình biên dịch: MSVC (Win), Apple Clang (Mac).
- **iOS/Android:** để sau. Không thiết kế hay code cho hai nền tảng này khi chưa được yêu cầu.
- **Style:** `.clang-format` (dựa trên LLVM, thụt lề 4 space, giới hạn 120 cột). Tên kiểu dùng `PascalCase`, hàm/biến `camelCase`, member `m_` + camelCase, hằng `kPascalCase`, namespace `aum`.
- **Lỗi:** không dùng exception băng qua ranh giới module; trả về `std::expected<T, Error>`.
- **Thời gian:** bên trong luôn lưu UTC (`std::chrono::sys_seconds`); chỉ đổi sang giờ địa phương ở tầng UI.

## Bảo mật & quyền riêng tư (bắt buộc)

- Credential của các CLI (ví dụ `~/.claude/.credentials.json`, macOS Keychain, `~/.codex/auth.json`) **chỉ được đọc, không bao giờ ghi, sửa hay copy đi nơi khác.**
- Không bao giờ log, hiển thị hay gửi token ra ngoài. Log chỉ được ghi 4 ký tự cuối.
- Không có telemetry. App chỉ gọi mạng tới endpoint chính thức của chính provider đó.
- Prompt do scheduler gửi phải tối thiểu (mặc định là `hi`, dùng model rẻ nhất) và người dùng có thể xem, tắt.
- Không commit credential, file cấu hình cá nhân hay dữ liệu usage thật. Test fixture phải là dữ liệu giả.

## Endpoint/định dạng không chính thức

Nhiều nguồn dữ liệu (file JSONL của CLI, endpoint OAuth usage) **không được công bố chính thức và có thể đổi bất kỳ lúc nào**. Vì vậy:

- Mỗi provider phải chịu lỗi tốt: parse lỗi thì hiện trạng thái "unknown", không crash.
- Ghi rõ phiên bản CLI đã kiểm chứng trong [docs/03-providers.md](docs/03-providers.md).
- Không đoán mò định dạng. Thông tin nào chưa kiểm chứng phải đánh dấu `⚠️ cần xác minh`.

## Build & test

Yêu cầu: Visual Studio 2022/2026 có workload C++ (MSVC x64). CMake và Ninja dùng bản đi kèm Visual Studio. Không có dependency bên thứ ba ([ADR 0002](docs/adr/0002-json-test-cpp-standard.md)).

```powershell
cd Win
.\scriptsuild.ps1                  # debug: configure + build + chạy test
.\scriptsuild.ps1 -Preset release  # release (tối ưu kích thước)
.uildelease\srcum.exe --status          # in usage
.uildelease\srcum.exe --status --json   # dạng JSON
```

- `build.ps1` tự tìm Visual Studio qua `vswhere` và nạp `vcvars64`. Trong Developer PowerShell có thể gọi thẳng `cmake --preset debug`, `cmake --build --preset debug`, `ctest --preset debug`.
- Output: `Win/build/<preset>/` (đã gitignore). Test: `Win/build/<preset>/tests/aum_tests.exe [filter]`.
- Test fixture nằm ở `Win/tests/fixtures/`, **chỉ chứa dữ liệu giả**.

## Git

- Nhánh chính: `main`. Commit message theo Conventional Commits (`feat(core): …`, `docs: …`, `fix(win): …`).
- Scope gợi ý: `core`, `win`, `mac`, `docs`, `build`.

### Tự động commit & push

AI agent **tự commit và push lên `origin` sau mỗi đơn vị công việc hoàn chỉnh** (một tính năng, một bản sửa lỗi, một lần cập nhật docs…), không cần hỏi lại người dùng.

- Mỗi commit là một thay đổi có ý nghĩa, tự đứng được; không gộp nhiều việc không liên quan vào một commit.
- Trước khi commit: rà lại diff (`git status`, `git diff`), chỉ `git add` đúng các file liên quan. Không dùng `git add -A` mù quáng.
- Khi đã có build/test: chỉ commit khi build và test pass. Nếu fail thì sửa trước, hoặc dừng lại và báo người dùng.
- Push lên nhánh hiện tại (`git push`). Nếu push bị từ chối (remote có commit mới) thì `git pull --rebase` rồi push lại; nếu có conflict thì dừng và báo người dùng.
- **Không bao giờ** `git push --force`, viết lại lịch sử đã push, bỏ qua hook (`--no-verify`) hay commit file chứa credential/dữ liệu thật (xem [Bảo mật](#bảo-mật--quyền-riêng-tư-bắt-buộc)).
- Nếu phát hiện file nhạy cảm trong thay đổi, không commit và báo người dùng.
- Sau khi push, báo ngắn gọn cho người dùng: commit message và hash.
