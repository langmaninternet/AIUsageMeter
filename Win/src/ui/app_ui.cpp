#include "ui/app_ui.h"

namespace aum::ui {

int runApp(HINSTANCE, UsageService&, IEnvironment&) {
    // Widget sẽ có ở M2 (docs/07-roadmap.md).
    MessageBoxW(nullptr, L"Widget chưa có (M2). Dùng: aum.exe --status [--json]", L"AIUsageMeter",
                MB_OK | MB_ICONINFORMATION);
    return 0;
}

} // namespace aum::ui
