# Win

App Windows (Win32 + Direct2D, tray, Task Scheduler). Ưu tiên làm đầu tiên (M1–M3). Chưa có code.

Cấu trúc dự kiến:

```
src/core/       Logic C++20 không phụ thuộc OS: model, providers, usage, scheduler, config.
                Không include <windows.h>, để Mac dùng lại được sau này.
src/platform/   Hiện thực interface cho Windows: WinHTTP, Task Scheduler, process scanner…
src/ui/         Taskbar mini meter, widget Direct2D, tray, settings, toast
src/widgets/    Widgets Board provider (C++/WinRT, Adaptive Cards)
tests/          Unit test cho src/core (fixture giả)
```

Thiết kế: [docs/02-architecture.md](../docs/02-architecture.md), [docs/06-platforms.md](../docs/06-platforms.md)
