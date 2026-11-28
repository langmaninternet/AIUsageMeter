#pragma once

// "Start with Windows" (docs/08-store-release.md#packaged-vs-plain-exe).
// Packaged (MSIX / Store): the manifest StartupTask "AIUsageMeterStartup"; Windows ignores HKCU\...\Run for packages.
// Plain exe: HKCU\Software\Microsoft\Windows\CurrentVersion\Run.

namespace aum::win {

// True when the process runs with package identity (installed from the MSIX).
bool isPackaged();

bool autoStartEnabled();
// False when Windows refused (e.g. the user turned the app off in Settings > Apps > Startup).
bool setAutoStart(bool enable);

} // namespace aum::win
