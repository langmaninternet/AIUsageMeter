#pragma once

#include "platform/platform.h"
#include "usage/usage_service.h"

#include <windows.h>

namespace aum::ui {

// Chạy app widget (message loop). Trả exit code.
int runApp(HINSTANCE instance, UsageService& service, IEnvironment& env);

} // namespace aum::ui
