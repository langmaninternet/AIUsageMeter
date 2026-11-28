# Win

Windows app (Win32 + Direct2D, tray, Task Scheduler). In progress: M1 done, M2 (widget) next.

```
src/core/       Standard C++ logic, OS-independent: model, providers, usage, config, util (json, time, file).
                Does not include <windows.h>, so Mac can reuse it later.
src/platform/   Windows interface implementations: WinHTTP, process scanner (Toolhelp), credential file, known folders
src/app/        main (wWinMain), --status, manifest/resource
src/ui/         Desktop widget (Direct2D), dynamic tray icon, menu, notifications
tests/          Unit tests for src/core, fake fixtures in tests/fixtures/
scripts/        build.ps1
```

Build & test: see [AGENTS.md](../AGENTS.md#build--test). Design: [docs/02-architecture.md](../docs/02-architecture.md), [docs/06-platforms.md](../docs/06-platforms.md)
