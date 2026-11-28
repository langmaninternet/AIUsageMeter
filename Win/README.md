# Win

App Windows (Win32 + Direct2D, tray, Task Scheduler). Đang làm: M1 xong, tiếp theo M2 (widget).

```
src/core/       Logic C++ chuẩn, không phụ thuộc OS: model, providers, usage, config, util (json, time, file).
                Không include <windows.h>, để Mac dùng lại được sau này.
src/platform/   Hiện thực interface cho Windows: WinHTTP, process scanner (Toolhelp), credential file, known folders
src/app/        main (wWinMain), --status, manifest/resource
src/ui/         Widget desktop (Direct2D), tray icon động, menu, thông báo
tests/          Unit test cho src/core, fixture giả trong tests/fixtures/
scripts/        build.ps1
```

Build & test: xem [AGENTS.md](../AGENTS.md#build--test). Thiết kế: [docs/02-architecture.md](../docs/02-architecture.md), [docs/06-platforms.md](../docs/06-platforms.md)
